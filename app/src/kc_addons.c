// KaosCine addon store and network worker. See kc_addons.h.
//
// The store (addons.json, cached manifests) lives in /data/kaoscine. Network
// work runs on one background thread: requests replace the pending batch and
// results are polled from the reply queue. URLs are never printed: an addon
// URL may carry a private token.
#include "kc_addons.h"
#include "kc_core.h"
#include "kc_json.h"
#include "aseg.h"
#include "tls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <orbis/libkernel.h>

/* Private builds drop kc_private_addons.h into app/src/ (gitignored here).
 * Format: #define KC_PRIVATE_ADDONS { "https://.../manifest.json", NULL } */
#if defined(__has_include)
#  if __has_include("kc_private_addons.h")
#    include "kc_private_addons.h"
#  endif
#endif
#ifndef KC_PRIVATE_ADDONS
#define KC_PRIVATE_ADDONS { NULL }
#endif

#define KC_BATCH_MAX     16                     // items in one request batch
#define KC_REPLY_MAX     32                     // queued worker results
#define KC_ADDONS_BYTES  (64 * 1024)            // addons.json is tiny
#define KC_MANIFEST_MAX  (2 * 1024 * 1024)      // per-manifest fetch cap
#define KC_NET_BUDGET_US (20ULL * 1000 * 1000)

typedef struct {
    int kind, addonIdx;
    char type[16];
    char url[KC_URL_MAX];
} KcItem;

static kc_addon_t g_addons[KC_MAX_ADDONS];
static int g_n;
static kc_manifest_t g_man[KC_MAX_ADDONS];
static uint8_t g_manOk[KC_MAX_ADDONS], g_online[KC_MAX_ADDONS];

static OrbisPthreadMutex g_mtx;
static KcItem g_batch[KC_BATCH_MAX];
static int g_batchN, g_batchPos, g_batchId;
static kc_reply_t g_reply[KC_REPLY_MAX];
static int g_replyHead, g_replyN;

static int g_inited;
static int g_ready;         // mutex initialised: public calls may lock

// ---- files (no PS4 headers elsewhere in the project need this) ----------------

static int write_all(const char *path, const uint8_t *buf, int len) {
    int fd = sceKernelOpen(path, 0x0201 | 0x0400, 0666);
    int off = 0;
    if (fd < 0) return -1;
    while (off < len) {
        int n = sceKernelWrite(fd, buf + off, (size_t)(len - off));
        if (n <= 0) break;
        off += n;
    }
    sceKernelClose(fd);
    return off == len ? 0 : -1;
}

// Write a small file through a temporary and a rename, so a crash mid-write
// never leaves a truncated store behind.
static void write_atomic(const char *path, const uint8_t *buf, int len) {
    char tmp[KC_URL_MAX + 8];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n > 0 && (size_t)n < sizeof(tmp)) {
        if (write_all(tmp, buf, len) == 0) {
            sceKernelUnlink(path);
            if (sceKernelRename(tmp, path) == 0) return;
        }
        sceKernelUnlink(tmp);
    }
    write_all(path, buf, len);
}

// Read at most maxBytes into a NUL-terminated malloc'd buffer; NULL on error.
static uint8_t *read_file(const char *path, int maxBytes, int *outLen) {
    int fd = sceKernelOpen(path, 0, 0);
    long size;
    uint8_t *buf;
    int off = 0;

    if (fd < 0) return NULL;
    size = (long)sceKernelLseek(fd, 0, 2 /*SEEK_END*/);
    if (size <= 0 || size > maxBytes) { sceKernelClose(fd); return NULL; }
    sceKernelLseek(fd, 0, 0 /*SEEK_SET*/);
    buf = malloc((size_t)size + 1);
    if (!buf) { sceKernelClose(fd); return NULL; }
    while (off < (int)size) {
        int n = sceKernelRead(fd, buf + off, (size_t)((int)size - off));
        if (n <= 0) break;
        off += n;
    }
    sceKernelClose(fd);
    if (off <= 0) { free(buf); return NULL; }
    buf[off] = '\0';
    *outLen = off;
    return buf;
}

static void save_addons_locked(void) {
    char *buf = malloc(KC_ADDONS_BYTES);
    int n;
    if (!buf) return;
    n = kc_addons_text_build(g_addons, g_n, buf, KC_ADDONS_BYTES);
    if (n >= 0) write_atomic(KC_ADDONS_PATH, (const uint8_t *)buf, n);
    free(buf);
}

static void save_manifest_cache(const char *url, const uint8_t *body, int len) {
    char path[KC_URL_MAX];
    if (!body || len <= 0) return;
    if (kc_manifest_path(url, path, (int)sizeof(path)) != 0) return;
    write_atomic(path, body, len);
}

// ---- batch and reply queues (caller holds g_mtx) -----------------------------

static int addon_is_private_preset_locked(int idx) {
    static const char *const priv[] = KC_PRIVATE_ADDONS;
    int k;
    if (idx < 0 || idx >= g_n) return 0;
    for (k = 0; priv[k]; k++) {
        char base[KC_URL_MAX];
        if (kc_manifest_base(priv[k], base, (int)sizeof(base)) != 0) continue;
        if (strcmp(g_addons[idx].base, base) == 0) return 1;
    }
    return 0;
}

int kc_addon_is_private_preset(int idx) {
    int v = 0;
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    v = addon_is_private_preset_locked(idx);
    scePthreadMutexUnlock(&g_mtx);
    return v;
}

static int addon_ready_locked(int idx) {
    return idx >= 0 && idx < g_n && g_addons[idx].enabled && g_manOk[idx] &&
           g_addons[idx].base[0] != '\0';
}

static int enqueue_locked(const KcItem *items, int n) {
    if (!items || n <= 0 || n > KC_BATCH_MAX) return 0;
    memcpy(g_batch, items, sizeof(KcItem) * (size_t)n);
    g_batchN = n;
    g_batchPos = 0;
    return ++g_batchId;
}

// A `last` reply must never be lost, so a full queue drops its oldest entry.
static void reply_push_locked(const kc_reply_t *r) {
    if (g_replyN >= KC_REPLY_MAX) {
        free(g_reply[g_replyHead].body);
        g_replyHead = (g_replyHead + 1) % KC_REPLY_MAX;
        g_replyN--;
    }
    g_reply[(g_replyHead + g_replyN) % KC_REPLY_MAX] = *r;
    g_replyN++;
}

// ---- worker ------------------------------------------------------------------

static void worker_manifest(const KcItem *item, uint8_t *body, int len, int batch, int last) {
    kc_manifest_t parsed;
    kc_reply_t rep;
    int parsedOk = 0, applied = 0;

    if (body && len > 0 && kc_manifest_parse((const char *)body, len, item->url, &parsed) == 0)
        parsedOk = 1;

    // Apply only if the addon at that index is still the one we fetched: it
    // may have been removed or reordered while the fetch was in flight.
    scePthreadMutexLock(&g_mtx);
    if (item->addonIdx >= 0 && item->addonIdx < g_n &&
        strcmp(g_addons[item->addonIdx].url, item->url) == 0) {
        int i = item->addonIdx;
        if (parsedOk) {
            g_man[i] = parsed;
            g_manOk[i] = 1;
            g_online[i] = 1;
            snprintf(g_addons[i].base, sizeof(g_addons[i].base), "%s", parsed.base);
            snprintf(g_addons[i].name, sizeof(g_addons[i].name), "%s", parsed.name);
            snprintf(g_addons[i].version, sizeof(g_addons[i].version), "%s", parsed.version);
            applied = 1;
        } else {
            g_online[i] = 0;    // keep the cached manifest and name
        }
    }
    if (applied) save_addons_locked();
    scePthreadMutexUnlock(&g_mtx);

    if (applied) save_manifest_cache(item->url, body, len);

    memset(&rep, 0, sizeof(rep));
    rep.kind = item->kind;
    rep.addonIdx = item->addonIdx;
    rep.batch = batch;
    rep.last = last;
    rep.ok = parsedOk;
    scePthreadMutexLock(&g_mtx);
    reply_push_locked(&rep);
    scePthreadMutexUnlock(&g_mtx);
}

static void worker_payload(const KcItem *item, uint8_t *body, int len, int fetchOk, int batch, int last) {
    kc_reply_t rep;

    memset(&rep, 0, sizeof(rep));
    rep.kind = item->kind;
    rep.addonIdx = item->addonIdx;
    rep.batch = batch;
    rep.last = last;
    rep.ok = fetchOk;
    rep.len = fetchOk ? len : 0;
    snprintf(rep.type, sizeof(rep.type), "%s", item->type);
    rep.body = fetchOk ? body : NULL;
    if (!fetchOk) free(body);
    scePthreadMutexLock(&g_mtx);
    reply_push_locked(&rep);
    scePthreadMutexUnlock(&g_mtx);
}

static void *worker(void *arg) {
    (void)arg;
    for (;;) {
        KcItem item;
        int batch, last;
        uint8_t *body = NULL;
        int len = 0, fetchOk;

        scePthreadMutexLock(&g_mtx);
        if (g_batchPos >= g_batchN) {
            scePthreadMutexUnlock(&g_mtx);
            sceKernelUsleep(20 * 1000);
            continue;
        }
        item = g_batch[g_batchPos++];
        batch = g_batchId;
        last = (g_batchPos >= g_batchN);
        scePthreadMutexUnlock(&g_mtx);

        // Network fetch and JSON parse stay outside the lock.
        fetchOk = kc_net_fetch(item.url, KC_MANIFEST_MAX, &body, &len) == 0;
        if (item.kind == KC_REQ_MANIFEST) {
            worker_manifest(&item, body, len, batch, last);
            free(body);
        } else {
            worker_payload(&item, body, len, fetchOk, batch, last);
        }
    }
    return NULL;
}

// ---- store -------------------------------------------------------------------

void kc_addons_init(void) {
    OrbisPthreadAttr attr;
    OrbisPthreadAttr *pattr = NULL;
    int attrInit;
    OrbisPthread t;
    KcItem items[KC_BATCH_MAX];
    int cnt = 0;

    if (g_inited) return;
    g_inited = 1;

    sceKernelMkdir(KC_DATA_DIR, 0777);
    sceKernelMkdir(KC_MANIFEST_DIR, 0777);
    sceKernelMkdir(KC_CACHE_DIR, 0777);

    g_n = 0;
    {
        int len = 0;
        uint8_t *body = read_file(KC_ADDONS_PATH, KC_ADDONS_BYTES, &len);
        if (body) {
            if (kc_addons_text_parse((const char *)body, len, g_addons, KC_MAX_ADDONS, &g_n) != 0)
                g_n = 0;
            free(body);
        }
    }
    if (g_n < 0) g_n = 0;
    if (g_n > KC_MAX_ADDONS) g_n = KC_MAX_ADDONS;

    // Cached manifests: an offline start still has catalogs to show.
    for (int i = 0; i < g_n; i++) {
        char path[KC_URL_MAX];
        uint8_t *body;
        int len = 0;
        g_manOk[i] = 0;
        g_online[i] = 0;
        if (kc_manifest_path(g_addons[i].url, path, (int)sizeof(path)) != 0) continue;
        body = read_file(path, KC_MANIFEST_MAX, &len);
        if (!body) continue;
        if (kc_manifest_parse((const char *)body, len, g_addons[i].url, &g_man[i]) == 0) {
            g_manOk[i] = 1;
            g_online[i] = 1;
        }
        free(body);
    }

    scePthreadMutexInit(&g_mtx, NULL, "kaoscine_addons");
    g_ready = 1;

    attrInit = scePthreadAttrInit(&attr) == 0;
    if (attrInit && scePthreadAttrSetstacksize(&attr, 512 * 1024) == 0) pattr = &attr;
    if (scePthreadCreate(&t, pattr, worker, NULL, "kaoscine_addons") == 0) scePthreadDetach(t);
    if (attrInit) scePthreadAttrDestroy(&attr);

    // ---- Task 15 seed point ----
    // Private addon seeding goes here: the mutex exists (use the *_locked
    // helpers) and the refresh batch below has not been queued yet.
    {
        static const char *const priv[] = KC_PRIVATE_ADDONS;
        int changed = 0;
        int k;
        scePthreadMutexLock(&g_mtx);
        for (k = 0; priv[k]; k++) {
            char base[KC_URL_MAX];
            char manifestUrl[KC_URL_MAX];
            kc_addon_t *a;
            if (kc_manifest_base(priv[k], base, (int)sizeof(base)) != 0) continue;
            if (snprintf(manifestUrl, sizeof(manifestUrl), "%s/manifest.json", base) >= (int)sizeof(manifestUrl)) continue;
            /* never overwrite enabled/removal choice of existing entry */
            {
                int found = -1;
                int i;
                for (i = 0; i < g_n; i++) {
                    if (strcmp(g_addons[i].url, manifestUrl) == 0 || strcmp(g_addons[i].base, base) == 0) { found = i; break; }
                }
                if (found >= 0) continue;
            }
            if (g_n >= KC_MAX_ADDONS) break;
            a = &g_addons[g_n++];
            memset(a, 0, sizeof(*a));
            snprintf(a->url, sizeof(a->url), "%s", manifestUrl);
            snprintf(a->base, sizeof(a->base), "%s", base);
            a->enabled = 1;
            changed = 1;
        }
        /* Private build: also seed Cinemeta for catalog/meta (posters, seasons, episodes).
         * Streams still prefer private preset addon. Public build has no private preset -> no seed. */
        if (priv[0] != NULL) {
            static const char *const cinemeta = "https://v3-cinemeta.strem.io/manifest.json";
            char base[KC_URL_MAX];
            char manifestUrl[KC_URL_MAX];
            if (kc_manifest_base(cinemeta, base, (int)sizeof(base)) == 0 &&
                snprintf(manifestUrl, sizeof(manifestUrl), "%s/manifest.json", base) < (int)sizeof(manifestUrl)) {
                int found = -1;
                int i;
                for (i = 0; i < g_n; i++) {
                    if (strcmp(g_addons[i].url, manifestUrl) == 0 || strcmp(g_addons[i].base, base) == 0) { found = i; break; }
                }
                if (found < 0 && g_n < KC_MAX_ADDONS) {
                    kc_addon_t *a = &g_addons[g_n++];
                    memset(a, 0, sizeof(*a));
                    snprintf(a->url, sizeof(a->url), "%s", manifestUrl);
                    snprintf(a->base, sizeof(a->base), "%s", base);
                    snprintf(a->name, sizeof(a->name), "%s", "Cinemeta");
                    a->enabled = 1;
                    changed = 1;
                }
            }
        }
        if (changed) save_addons_locked();
        scePthreadMutexUnlock(&g_mtx);
    }

    for (int i = 0; i < g_n && cnt < KC_BATCH_MAX; i++) {
        KcItem *it;
        if (!g_addons[i].enabled) continue;
        it = &items[cnt++];
        memset(it, 0, sizeof(*it));
        it->kind = KC_REQ_MANIFEST;
        it->addonIdx = i;
        snprintf(it->url, sizeof(it->url), "%s", g_addons[i].url);
    }
    if (cnt > 0) {
        scePthreadMutexLock(&g_mtx);
        enqueue_locked(items, cnt);
        scePthreadMutexUnlock(&g_mtx);
    }
}

int kc_addon_count(void) {
    int n;
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    n = g_n;
    scePthreadMutexUnlock(&g_mtx);
    return n;
}

const kc_addon_t *kc_addon_at(int idx) {
    const kc_addon_t *a = NULL;
    if (!g_ready) return NULL;
    scePthreadMutexLock(&g_mtx);
    if (idx >= 0 && idx < g_n) a = &g_addons[idx];
    scePthreadMutexUnlock(&g_mtx);
    return a;
}

const kc_manifest_t *kc_addon_manifest(int idx) {
    const kc_manifest_t *m = NULL;
    if (!g_ready) return NULL;
    scePthreadMutexLock(&g_mtx);
    if (idx >= 0 && idx < g_n) m = &g_man[idx];
    scePthreadMutexUnlock(&g_mtx);
    return m;
}

int kc_addon_online(int idx) {
    int v = 0;
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    if (idx >= 0 && idx < g_n) v = g_online[idx] ? 1 : 0;
    scePthreadMutexUnlock(&g_mtx);
    return v;
}

int kc_addon_validated(int idx) {
    int v = 0;
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    if (idx >= 0 && idx < g_n) v = g_manOk[idx] ? 1 : 0;
    scePthreadMutexUnlock(&g_mtx);
    return v;
}

int kc_addon_find(const char *url) {
    int found = -1;
    int i;
    if (!g_ready || !url || !url[0]) return -1;
    scePthreadMutexLock(&g_mtx);
    for (i = 0; i < g_n; i++) if (strcmp(g_addons[i].url, url) == 0) { found = i; break; }
    scePthreadMutexUnlock(&g_mtx);
    return found;
}

int kc_private_preset_count(void) {
    static const char *const priv[] = KC_PRIVATE_ADDONS;
    int n = 0;
    while (priv[n]) n++;
    return n;
}

int kc_private_preset_manifest(int idx, char *out, int cap) {
    static const char *const priv[] = KC_PRIVATE_ADDONS;
    char base[KC_URL_MAX];
    if (!out || cap <= 0 || idx < 0 || !priv[idx]) return -1;
    if (kc_manifest_base(priv[idx], base, (int)sizeof(base)) != 0) return -1;
    if (snprintf(out, (size_t)cap, "%s/manifest.json", base) >= cap) return -1;
    return 0;
}

int kc_private_preset_installed(int idx) {
    static const char *const priv[] = KC_PRIVATE_ADDONS;
    char base[KC_URL_MAX];
    char manifestUrl[KC_URL_MAX];
    int found = 0;
    if (idx < 0 || !priv[idx]) return 0;
    if (kc_manifest_base(priv[idx], base, (int)sizeof(base)) != 0) return 0;
    if (snprintf(manifestUrl, sizeof(manifestUrl), "%s/manifest.json", base) >= (int)sizeof(manifestUrl)) return 0;
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int i = 0; i < g_n; i++) {
        if (strcmp(g_addons[i].url, manifestUrl) == 0 || strcmp(g_addons[i].base, base) == 0) { found = 1; break; }
    }
    scePthreadMutexUnlock(&g_mtx);
    return found;
}

int kc_addon_add(const char *manifestUrl) {
    char url[KC_URL_MAX];
    char base[KC_URL_MAX];
    char *s, *e;
    size_t len;
    KcItem item;
    int rc = 0;

    if (!manifestUrl || !g_ready) return -1;
    len = strlen(manifestUrl);
    if (len == 0 || len >= sizeof(url)) return -1;
    memcpy(url, manifestUrl, len + 1);
    s = url;
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) *--e = '\0';
    if (!s[0]) return -1;
    if (s != url) memmove(url, s, strlen(s) + 1);
    if (kc_manifest_base(url, base, (int)sizeof(base)) != 0) return -1;
    /* Normalize: store the full manifest.json URL. */
    if (snprintf(url, sizeof(url), "%s/manifest.json", base) >= (int)sizeof(url)) return -1;

    scePthreadMutexLock(&g_mtx);
    if (g_n >= KC_MAX_ADDONS) {
        rc = -2;
    } else {
        int dup = 0;
        for (int i = 0; i < g_n; i++) {
            if (strcmp(g_addons[i].url, url) == 0) { dup = 1; break; }
        }
        if (dup) {
            rc = -2;
        } else {
            kc_addon_t *a = &g_addons[g_n];
            memset(a, 0, sizeof(*a));
            snprintf(a->url, sizeof(a->url), "%s", url);
            snprintf(a->base, sizeof(a->base), "%s", base);
            a->enabled = 1;
            memset(&g_man[g_n], 0, sizeof(g_man[g_n]));
            g_manOk[g_n] = 0;
            g_online[g_n] = 1;
            memset(&item, 0, sizeof(item));
            item.kind = KC_REQ_MANIFEST;
            item.addonIdx = g_n;
            snprintf(item.url, sizeof(item.url), "%s", url);
            g_n++;
            save_addons_locked();
            enqueue_locked(&item, 1);   // refresh only this addon
            rc = 0;
        }
    }
    scePthreadMutexUnlock(&g_mtx);
    return rc;
}

int kc_addon_remove(int idx) {
    if (!g_ready) return -1;
    scePthreadMutexLock(&g_mtx);
    if (idx < 0 || idx >= g_n) {
        scePthreadMutexUnlock(&g_mtx);
        return -1;
    }
    for (int i = idx; i + 1 < g_n; i++) {
        g_addons[i] = g_addons[i + 1];
        g_man[i] = g_man[i + 1];
        g_manOk[i] = g_manOk[i + 1];
        g_online[i] = g_online[i + 1];
    }
    g_n--;
    memset(&g_addons[g_n], 0, sizeof(g_addons[g_n]));
    memset(&g_man[g_n], 0, sizeof(g_man[g_n]));
    g_manOk[g_n] = 0;
    g_online[g_n] = 0;
    save_addons_locked();
    scePthreadMutexUnlock(&g_mtx);
    return 0;
}

int kc_addon_toggle(int idx) {
    int st;
    if (!g_ready) return -1;
    scePthreadMutexLock(&g_mtx);
    if (idx < 0 || idx >= g_n) {
        scePthreadMutexUnlock(&g_mtx);
        return -1;
    }
    g_addons[idx].enabled = g_addons[idx].enabled ? 0 : 1;
    st = g_addons[idx].enabled;
    save_addons_locked();
    scePthreadMutexUnlock(&g_mtx);
    return st;
}

// ---- request builders --------------------------------------------------------

int kc_request_catalog(int addonIdx, const char *type, const char *catId, const char *genre, int skip) {
    char extra[KC_URL_MAX];
    KcItem item;
    int id = 0;

    if (!g_ready || !type || !type[0] || !catId || !catId[0]) return 0;
    if (kc_extra_build(NULL, genre, skip, extra, (int)sizeof(extra)) != 0) return 0;

    memset(&item, 0, sizeof(item));
    item.kind = KC_REQ_CATALOG;
    item.addonIdx = addonIdx;
    snprintf(item.type, sizeof(item.type), "%s", type);

    scePthreadMutexLock(&g_mtx);
    if (addon_ready_locked(addonIdx) &&
        kc_catalog_url(g_addons[addonIdx].base, type, catId, extra, item.url, (int)sizeof(item.url)) == 0)
        id = enqueue_locked(&item, 1);
    scePthreadMutexUnlock(&g_mtx);
    return id;
}

int kc_request_search(const char *query, const int *addonIdxs, int n) {
    KcItem items[KC_BATCH_MAX];
    int cnt = 0, id = 0;

    if (!g_ready || !addonIdxs || n <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int k = 0; k < n && cnt < KC_BATCH_MAX; k++) {
        int idx = addonIdxs[k];
        if (!addon_ready_locked(idx)) continue;
        for (int t = 0; t < 2 && cnt < KC_BATCH_MAX; t++) {
            const char *type = t == 0 ? "movie" : "series";
            char catId[64];
            char extra[KC_URL_MAX];
            KcItem *it = &items[cnt];
            if (kc_manifest_search_catalog(&g_man[idx], type, catId, (int)sizeof(catId)) != 1) continue;
            if (kc_extra_build(query, NULL, 0, extra, (int)sizeof(extra)) != 0) continue;
            memset(it, 0, sizeof(*it));
            if (kc_catalog_url(g_addons[idx].base, type, catId, extra, it->url, (int)sizeof(it->url)) != 0)
                continue;
            it->kind = KC_REQ_SEARCH;
            it->addonIdx = idx;
            snprintf(it->type, sizeof(it->type), "%s", type);
            cnt++;
        }
    }
    if (cnt > 0) id = enqueue_locked(items, cnt);
    scePthreadMutexUnlock(&g_mtx);
    return id;
}

int kc_request_meta(int addonIdx, const char *type, const char *id) {
    int idxs[1];
    idxs[0] = addonIdx;
    return kc_request_meta_multi(type, id, idxs, 1);
}

int kc_request_meta_multi(const char *type, const char *id, const int *addonIdxs, int n) {
    KcItem items[KC_BATCH_MAX];
    int cnt = 0, batchId = 0;

    if (!g_ready || !type || !type[0] || !id || !id[0] || !addonIdxs || n <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int k = 0; k < n && cnt < KC_BATCH_MAX; k++) {
        int idx = addonIdxs[k];
        char path[KC_URL_MAX];
        int plen;
        KcItem *it;
        if (!addon_ready_locked(idx)) continue;
        if (!kc_manifest_has(&g_man[idx], "meta", type, id)) {
            /* Some manifests declare meta for type but idPrefix doesn't match; still try. */
            if (!kc_manifest_has(&g_man[idx], "meta", type, "")) continue;
        }
        plen = snprintf(path, sizeof(path), "meta/%s/%s.json", type, id);
        if (plen <= 0 || (size_t)plen >= sizeof(path)) continue;
        it = &items[cnt];
        memset(it, 0, sizeof(*it));
        if (kc_url_join(g_addons[idx].base, path, it->url, (int)sizeof(it->url)) != 0) continue;
        it->kind = KC_REQ_META;
        it->addonIdx = idx;
        snprintf(it->type, sizeof(it->type), "%s", type);
        cnt++;
    }
    if (cnt > 0) batchId = enqueue_locked(items, cnt);
    scePthreadMutexUnlock(&g_mtx);
    return batchId;
}

int kc_request_streams(const char *type, const char *id, const int *addonIdxs, int n) {
    KcItem items[KC_BATCH_MAX];
    int cnt = 0, batchId = 0;

    if (!g_ready || !type || !type[0] || !id || !id[0] || !addonIdxs || n <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int k = 0; k < n && cnt < KC_BATCH_MAX; k++) {
        int idx = addonIdxs[k];
        char path[KC_URL_MAX];
        int plen;
        KcItem *it;
        if (!addon_ready_locked(idx)) continue;
        if (!kc_manifest_has(&g_man[idx], "stream", type, id)) continue;
        plen = snprintf(path, sizeof(path), "stream/%s/%s.json", type, id);
        if (plen <= 0 || (size_t)plen >= sizeof(path)) continue;
        it = &items[cnt];
        memset(it, 0, sizeof(*it));
        if (kc_url_join(g_addons[idx].base, path, it->url, (int)sizeof(it->url)) != 0) continue;
        it->kind = KC_REQ_STREAMS;
        it->addonIdx = idx;
        snprintf(it->type, sizeof(it->type), "%s", type);
        cnt++;
    }
    if (cnt > 0) batchId = enqueue_locked(items, cnt);
    scePthreadMutexUnlock(&g_mtx);
    return batchId;
}

int kc_poll_reply(kc_reply_t *out) {
    int got = 0;
    if (!out) return 0;
    memset(out, 0, sizeof(*out));
    if (!g_ready) return 0;
    scePthreadMutexLock(&g_mtx);
    if (g_replyN > 0) {
        *out = g_reply[g_replyHead];
        g_replyHead = (g_replyHead + 1) % KC_REPLY_MAX;
        g_replyN--;
        got = 1;
    }
    scePthreadMutexUnlock(&g_mtx);
    return got;
}

// ---- manifest queries --------------------------------------------------------

static void kc_catalog_ref_push(kc_catalog_ref_t *out, int *n, int max,
                                int addonIdx, const char *type, const char *id,
                                const char *name, const char *genre, const kc_catalog_t *cat)
{
    kc_catalog_ref_t *r;
    if (*n >= max) return;
    r = &out[(*n)++];
    memset(r, 0, sizeof(*r));
    r->addonIdx = addonIdx;
    snprintf(r->type, sizeof(r->type), "%s", type ? type : "");
    snprintf(r->id, sizeof(r->id), "%s", id ? id : "");
    snprintf(r->name, sizeof(r->name), "%s", name && name[0] ? name : (id ? id : ""));
    snprintf(r->genre, sizeof(r->genre), "%s", genre ? genre : "");
    if (!cat) return;
    for (int e = 0; e < cat->nextra && e < 4; e++) {
        if (strcmp(cat->extra[e].name, "search") == 0) r->hasSearch = 1;
        if (strcmp(cat->extra[e].name, "genre") == 0 && cat->extra[e].noptions > 0)
            r->hasGenre = 1;
    }
}

int kc_catalog_refs(const char *type, kc_catalog_ref_t *out, int max) {
    int n = 0;
    if (!g_ready || !type || !out || max <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int i = 0; i < g_n && n < max; i++) {
        if (!g_addons[i].enabled || !g_manOk[i]) continue;
        for (int c = 0; c < g_man[i].ncatalogs && n < max; c++) {
            const kc_catalog_t *cat = &g_man[i].catalogs[c];
            const kc_extra_t *genre = NULL;
            if (strcmp(cat->type, type) != 0) continue;
            if (strcmp(type, "tv") == 0) {
                for (int e = 0; e < cat->nextra && e < 4; e++) {
                    if (strcmp(cat->extra[e].name, "genre") == 0 && cat->extra[e].noptions > 0) {
                        genre = &cat->extra[e];
                        break;
                    }
                }
            }
            if (genre) {
                int hasTodos = 0;
                for (int o = 0; o < genre->noptions; o++) {
                    const char *g = genre->options[o];
                    if (g && (!strcmp(g, "Todos") || !strcmp(g, "todos") || !strcmp(g, "All") || !strcmp(g, "all"))) { hasTodos = 1; break; }
                }
                if (!hasTodos)
                    kc_catalog_ref_push(out, &n, max, i, cat->type, cat->id, "Todos os canais", "", cat);
                for (int o = 0; o < genre->noptions && n < max; o++) {
                    const char *gname = genre->options[o];
                    const char *gval = gname;
                    if (gname && (!strcmp(gname, "Todos") || !strcmp(gname, "todos") || !strcmp(gname, "All") || !strcmp(gname, "all")))
                        gval = "";
                    kc_catalog_ref_push(out, &n, max, i, cat->type, cat->id, gname, gval, cat);
                }
            } else {
                kc_catalog_ref_push(out, &n, max, i, cat->type, cat->id, cat->name, "", cat);
            }
        }
    }
    scePthreadMutexUnlock(&g_mtx);
    return n;
}

int kc_addon_for_resource(const char *resource, const char *type, const char *id) {
    int found = -1;
    if (!g_ready || !resource || !type) return -1;
    scePthreadMutexLock(&g_mtx);
    for (int i = 0; i < g_n; i++) {
        if (!g_addons[i].enabled || !g_manOk[i]) continue;
        if (kc_manifest_has(&g_man[i], resource, type, id)) { found = i; break; }
    }
    scePthreadMutexUnlock(&g_mtx);
    return found;
}

int kc_addons_meta_capable(const char *type, const char *id, int *out, int max) {
    int n = 0;
    int i;
    if (!g_ready || !type || !id || !out || max <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (i = 0; i < g_n && n < max; i++) {
        if (!g_addons[i].enabled || !g_manOk[i]) continue;
        if (kc_manifest_has(&g_man[i], "meta", type, id)) out[n++] = i;
    }
    scePthreadMutexUnlock(&g_mtx);
    return n;
}

int kc_addons_stream_capable(const char *type, const char *id, int *out, int max) {
    int n = 0;
    int i;
    int priv[KC_MAX_ADDONS];
    int other[KC_MAX_ADDONS];
    int np = 0, no = 0;
    if (!g_ready || !type || !id || !out || max <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (i = 0; i < g_n; i++) {
        if (!g_addons[i].enabled || !g_manOk[i]) continue;
        if (!kc_manifest_has(&g_man[i], "stream", type, id)) continue;
        if (addon_is_private_preset_locked(i)) { if (np < KC_MAX_ADDONS) priv[np++] = i; }
        else { if (no < KC_MAX_ADDONS) other[no++] = i; }
    }
    for (i = 0; i < np && n < max; i++) out[n++] = priv[i];
    for (i = 0; i < no && n < max; i++) out[n++] = other[i];
    scePthreadMutexUnlock(&g_mtx);
    return n;
}


int kc_addons_search_capable(int *out, int max) {
    int n = 0;
    if (!g_ready || !out || max <= 0) return 0;
    scePthreadMutexLock(&g_mtx);
    for (int i = 0; i < g_n && n < max; i++) {
        char cid[64];
        if (!g_addons[i].enabled || !g_manOk[i]) continue;
        if (kc_manifest_search_catalog(&g_man[i], "movie", cid, (int)sizeof(cid)) == 1 ||
            kc_manifest_search_catalog(&g_man[i], "series", cid, (int)sizeof(cid)) == 1)
            out[n++] = i;
    }
    scePthreadMutexUnlock(&g_mtx);
    return n;
}

// ---- network -----------------------------------------------------------------

int kc_net_fetch(const char *url, int maxBytes, uint8_t **buf, int *len) {
    AsegOpts o;
    uint8_t *b = NULL;
    int blen = 0;
    int prev, rc;

    if (!buf || !len) return -1;
    *buf = NULL;
    *len = 0;
    if (!url || maxBytes <= 0) return -1;

    prev = tls_verify_enabled();
    tls_set_verify(0);
    memset(&o, 0, sizeof(o));
    o.maxBytes = maxBytes + 1;
    o.budgetUs = KC_NET_BUDGET_US;
    rc = aseg_fetch_opts(ASEG_CH_BG, url, &b, &blen, &o);
    tls_set_verify(prev);

    if (rc == 0 && b && blen > 0 && blen <= maxBytes) {
        *buf = b;
        *len = blen;
        return 0;
    }
    free(b);
    return -1;
}
