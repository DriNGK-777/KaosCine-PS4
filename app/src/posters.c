// posters.c - KaosCine poster cache on /data/kaoscine/cache. See posters.h.
#include "posters.h"
#include "kc_core.h"
#include "kc_model.h"
#include "aseg.h"
#include "logo_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <orbis/libkernel.h>

#define POSTER_SLOTS      48
#define POSTER_W          300
#define POSTER_H          450
#define POSTER_MAX_BYTES  (4 * 1024 * 1024)
#define POSTER_BUDGET_US  (12ULL * 1000 * 1000)
#define POSTER_FILES_MAX  400
#define POSTER_RETRY_US   (60ULL * 1000 * 1000)
#define POSTER_QUEUE      64
#define POSTER_DONE       16

typedef struct {
    uint64_t  key;      /* 0 = empty */
    uint32_t *px;       /* NULL = failed/empty */
    int       w, h;
    uint32_t  id;
    uint64_t  used;
    uint64_t  retryAt;
} Slot;

static Slot     g_slot[POSTER_SLOTS];
static uint64_t g_frame;
static uint32_t g_idSeq;

typedef struct { uint64_t key; char url[KC_URL_MAX]; } Req;
typedef struct { uint64_t key; uint32_t *px; int w, h; } Done;

static OrbisPthreadMutex g_mtx;
static Req      g_q[POSTER_QUEUE];
static int      g_qn;
static Done     g_done[POSTER_DONE];
static int      g_dn;
static uint64_t g_busyKey;
static int      g_up;

/* Minimal FreeBSD dirent/stat for sceKernelGetdents/sceKernelStat. */
typedef struct {
    uint32_t d_fileno;
    uint16_t d_reclen;
    uint8_t  d_type;
    uint8_t  d_namlen;
    char     d_name[256];
} KcDirent;

typedef struct { int64_t tv_sec; int64_t tv_nsec; } KcTimespec;
typedef struct {
    uint32_t st_dev;
    uint32_t st_ino;
    uint16_t st_mode;
    uint16_t st_nlink;
    uint32_t st_uid;
    uint32_t st_gid;
    uint32_t st_rdev;
    KcTimespec st_atim;
    KcTimespec st_mtim;
    KcTimespec st_ctim;
    int64_t  st_size;
    int64_t  st_blocks;
    uint32_t st_blksize;
    uint32_t st_flags;
    uint32_t st_gen;
    int32_t  st_lspare;
    KcTimespec st_birthtim;
    unsigned int :(8 / 2) * (16 - (int)sizeof(KcTimespec));
    unsigned int :(8 / 2) * (16 - (int)sizeof(KcTimespec));
} KcStat;

int sceKernelGetdents(int fd, char *buf, int count);
int sceKernelStat(const char *path, KcStat *sb);

static uint64_t key_of(const char *url) {
    uint64_t k = kc_fnv64(url);
    return k ? k : 1;
}

static uint8_t *read_file(const char *path, int maxBytes, int *outLen) {
    int fd;
    int64_t size;
    uint8_t *buf;
    int got = 0;

    *outLen = 0;
    fd = sceKernelOpen(path, 0, 0);
    if (fd < 0) return NULL;
    size = sceKernelLseek(fd, 0, 2);
    sceKernelLseek(fd, 0, 0);
    if (size <= 0 || size > maxBytes) { sceKernelClose(fd); return NULL; }
    buf = (uint8_t *)malloc((size_t)size);
    if (!buf) { sceKernelClose(fd); return NULL; }
    while (got < (int)size) {
        int want = (int)size - got;
        int n = sceKernelRead(fd, buf + got, want);
        if (n <= 0) break;
        got += n;
    }
    sceKernelClose(fd);
    if (got != (int)size) { free(buf); return NULL; }
    *outLen = got;
    return buf;
}

static void write_file_atomic(const char *path, const uint8_t *buf, size_t len) {
    char tmp[KC_URL_MAX + 4];
    int fd;
    size_t off = 0;
    int ok = 0;

    if (!path || !buf || len == 0) return;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    fd = sceKernelOpen(tmp, 0x0201 | 0x0400, 0666);
    if (fd < 0) {
        fd = sceKernelOpen(path, 0x0201 | 0x0400, 0666);
        if (fd < 0) return;
        while (off < len) {
            int n = sceKernelWrite(fd, (void *)(buf + off), len - off);
            if (n <= 0) { sceKernelClose(fd); return; }
            off += (size_t)n;
        }
        sceKernelClose(fd);
        return;
    }
    while (off < len) {
        int n = sceKernelWrite(fd, (void *)(buf + off), len - off);
        if (n <= 0) break;
        off += (size_t)n;
    }
    ok = (off == len);
    sceKernelClose(fd);
    if (!ok) { sceKernelUnlink(tmp); return; }
    if (sceKernelRename(tmp, path) != 0) {
        fd = sceKernelOpen(path, 0x0201 | 0x0400, 0666);
        if (fd < 0) { sceKernelUnlink(tmp); return; }
        off = 0;
        while (off < len) {
            int n = sceKernelWrite(fd, (void *)(buf + off), len - off);
            if (n <= 0) break;
            off += (size_t)n;
        }
        sceKernelClose(fd);
        sceKernelUnlink(tmp);
    }
}

static int ends_with_img(const char *name) {
    size_t n;
    if (!name) return 0;
    n = strlen(name);
    return n > 4 && strcmp(name + n - 4, ".img") == 0;
}

static void prune_cache(void) {
    for (;;) {
        int fd;
        char dents[4096];
        int count = 0;
        char (*names)[32] = NULL;
        uint64_t *mtimes = NULL;
        uint8_t *used = NULL;
        int victims[32];
        int nv;
        int cap = POSTER_FILES_MAX + 64;

        names = (char (*)[32])malloc((size_t)cap * sizeof(*names));
        mtimes = (uint64_t *)malloc((size_t)cap * sizeof(*mtimes));
        used = (uint8_t *)malloc((size_t)cap * sizeof(*used));
        if (!names || !mtimes || !used) { free(names); free(mtimes); free(used); return; }

        fd = sceKernelOpen(KC_CACHE_DIR, 0x0000 | 0x00020000, 0); /* O_RDONLY|O_DIRECTORY */
        if (fd < 0) { free(names); free(mtimes); free(used); return; }

        for (;;) {
            int nread = sceKernelGetdents(fd, dents, (int)sizeof(dents));
            int off = 0;
            if (nread <= 0) break;
            while (off < nread) {
                KcDirent *de = (KcDirent *)(dents + off);
                if (de->d_reclen == 0 || de->d_reclen > (uint16_t)(nread - off)) { off = nread; break; }
                if (de->d_name[0] && strcmp(de->d_name, ".") != 0 && strcmp(de->d_name, "..") != 0 &&
                    ends_with_img(de->d_name) && count < cap) {
                    KcStat st;
                    char path[192];
                    snprintf(path, sizeof(path), "%s/%s", KC_CACHE_DIR, de->d_name);
                    memset(&st, 0, sizeof(st));
                    if (sceKernelStat(path, &st) == 0) {
                        snprintf(names[count], sizeof(names[count]), "%s", de->d_name);
                        mtimes[count] = (uint64_t)st.st_mtim.tv_sec;
                        used[count] = 0;
                        (void)st.st_size;
                        count++;
                    }
                }
                off += de->d_reclen;
            }
        }
        sceKernelClose(fd);

        if (count <= POSTER_FILES_MAX) { free(names); free(mtimes); free(used); return; }
        nv = kc_cache_victims(mtimes, used, count, POSTER_FILES_MAX, victims, 32);
        if (nv <= 0) { free(names); free(mtimes); free(used); return; }
        for (int i = 0; i < nv; i++) {
            char path[192];
            int vi = victims[i];
            if (vi < 0 || vi >= count) continue;
            snprintf(path, sizeof(path), "%s/%s", KC_CACHE_DIR, names[vi]);
            sceKernelUnlink(path);
        }
        free(names); free(mtimes); free(used);
        /* loop to re-scan until <= limit or nothing deleted */
    }
}

static void *poster_worker(void *arg) {
    (void)arg;
    for (;;) {
        Req r;
        int have = 0;
        scePthreadMutexLock(&g_mtx);
        if (g_qn > 0 && g_dn < POSTER_DONE) {
            r = g_q[--g_qn]; /* newest first */
            g_busyKey = r.key;
            have = 1;
        }
        scePthreadMutexUnlock(&g_mtx);
        if (!have) { sceKernelUsleep(100 * 1000); continue; }

        {
            Done d;
            uint8_t *buf = NULL;
            int len = 0;
            char path[128];
            memset(&d, 0, sizeof(d));
            d.key = r.key;

            if (kc_cache_path(r.url, path, (int)sizeof(path)) == 0)
                buf = read_file(path, POSTER_MAX_BYTES, &len);

            if (buf && len > 0) {
                d.px = logo_image_decode(buf, len, POSTER_W, POSTER_H, &d.w, &d.h);
                if (!d.px) {
                    free(buf);
                    buf = NULL;
                    len = 0;
                }
            }

            if (!buf) {
                AsegOpts o;
                memset(&o, 0, sizeof(o));
                o.maxBytes = POSTER_MAX_BYTES;
                o.budgetUs = POSTER_BUDGET_US;
                if (aseg_fetch_opts(ASEG_CH_IMG, r.url, &buf, &len, &o) == 0 && buf && len > 0) {
                    if (kc_cache_path(r.url, path, (int)sizeof(path)) == 0) {
                        sceKernelMkdir(KC_CACHE_DIR, 0777);
                        write_file_atomic(path, buf, (size_t)len);
                        prune_cache();
                    }
                    d.px = logo_image_decode(buf, len, POSTER_W, POSTER_H, &d.w, &d.h);
                } else {
                    free(buf);
                    buf = NULL;
                    len = 0;
                    d.px = NULL;
                    d.w = d.h = 0;
                }
            }

            free(buf);

            scePthreadMutexLock(&g_mtx);
            g_done[g_dn++] = d;
            g_busyKey = 0;
            scePthreadMutexUnlock(&g_mtx);
        }
    }
    return NULL;
}

void poster_init(void) {
    if (g_up) return;
    scePthreadMutexInit(&g_mtx, NULL, "kaoscine_posters");
    {
        OrbisPthreadAttr attr;
        OrbisPthreadAttr *pattr = NULL;
        int attrInit = scePthreadAttrInit(&attr) == 0;
        if (attrInit && scePthreadAttrSetstacksize(&attr, 512 * 1024) == 0) pattr = &attr;
        {
            OrbisPthread t;
            if (scePthreadCreate(&t, pattr, poster_worker, NULL, "kaoscine_posters") == 0) {
                scePthreadDetach(t);
                g_up = 1;
            }
        }
        if (attrInit) scePthreadAttrDestroy(&attr);
    }
}

void poster_tick(void) {
    Done got[POSTER_DONE];
    int n;
    uint64_t now;

    if (!g_up) return;
    g_frame++;
    scePthreadMutexLock(&g_mtx);
    n = g_dn;
    memcpy(got, g_done, sizeof(Done) * (size_t)n);
    g_dn = 0;
    scePthreadMutexUnlock(&g_mtx);
    now = sceKernelGetProcessTime();

    for (int i = 0; i < n; i++) {
        Slot *v = NULL;
        for (int k = 0; k < POSTER_SLOTS && !v; k++) if (g_slot[k].key == got[i].key) v = &g_slot[k];
        for (int k = 0; k < POSTER_SLOTS && !v; k++) if (!g_slot[k].key) v = &g_slot[k];
        if (!v) {
            v = &g_slot[0];
            for (int k = 1; k < POSTER_SLOTS; k++) if (g_slot[k].used < v->used) v = &g_slot[k];
        }
        free(v->px);
        v->key = got[i].key;
        v->px = got[i].px;
        v->w = got[i].w;
        v->h = got[i].h;
        v->id = ++g_idSeq | 0x50000000u;
        v->used = g_frame;
        v->retryAt = v->px ? 0 : now + POSTER_RETRY_US;
    }
}

void poster_request(const char *url) {
    uint64_t key;
    if (!g_up || !url || !url[0]) return;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) return;
    key = key_of(url);

    for (int k = 0; k < POSTER_SLOTS; k++) {
        if (g_slot[k].key == key) {
            if (g_slot[k].px) return;
            if (sceKernelGetProcessTime() < g_slot[k].retryAt) return;
            break;
        }
    }

    scePthreadMutexLock(&g_mtx);
    {
        int known = (g_busyKey == key);
        for (int i = 0; i < g_qn && !known; i++) known = (g_q[i].key == key);
        for (int i = 0; i < g_dn && !known; i++) known = (g_done[i].key == key);
        if (!known) {
            if (g_qn == POSTER_QUEUE) {
                memmove(g_q, g_q + 1, sizeof(Req) * (POSTER_QUEUE - 1));
                g_qn--;
            }
            g_q[g_qn].key = key;
            snprintf(g_q[g_qn].url, sizeof(g_q[g_qn].url), "%s", url);
            g_qn++;
        }
    }
    scePthreadMutexUnlock(&g_mtx);
}

int poster_draw(Gfx *g, int x, int y, int w, int h, const char *url) {
    uint64_t key;
    Slot *s = NULL;

    if (!g_up || !g || !url || !url[0] || w <= 0 || h <= 0) return 0;
    if (strncmp(url, "http://", 7) != 0 && strncmp(url, "https://", 8) != 0) return 0;
    key = key_of(url);

    for (int k = 0; k < POSTER_SLOTS; k++) {
        if (g_slot[k].key == key) { s = &g_slot[k]; break; }
    }
    if (!s) { poster_request(url); return 0; }
    s->used = g_frame;
    if (!s->px) {
        if (sceKernelGetProcessTime() >= s->retryAt) poster_request(url);
        return 0;
    }

    {
        int dw = w;
        int dh = (int)((int64_t)s->h * w / s->w);
        if (dh > h) { dh = h; dw = (int)((int64_t)s->w * h / s->h); }
        if (dw < 1 || dh < 1) return 0;
        gfx_image(g, x + (w - dw) / 2, y + (h - dh) / 2, dw, dh, s->px, s->w, s->h, s->id);
    }
    return 1;
}