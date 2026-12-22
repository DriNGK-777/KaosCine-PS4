// KaosCine pure core logic. Standard C library only (string.h, stdio.h,
// stdint.h, stddef.h); no PS4 headers so host tests can link it directly.
#include "kc_core.h"
#include "kc_model.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int kc_lower(int c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A' + 'a';
    return c;
}

static int kc_ci_starts_with(const char *s, const char *prefix)
{
    size_t i;
    if (!s || !prefix) return 0;
    for (i = 0; prefix[i]; i++) {
        if (!s[i]) return 0;
        if (kc_lower((unsigned char)s[i]) != kc_lower((unsigned char)prefix[i]))
            return 0;
    }
    return 1;
}

// Returns the scheme length (7 for http://, 8 for https://) or 0.
static int kc_scheme_len(const char *url)
{
    if (kc_ci_starts_with(url, "https://")) return 8;
    if (kc_ci_starts_with(url, "http://")) return 7;
    return 0;
}

uint64_t kc_fnv64(const char *s)
{
    uint64_t h = 14695981039346656037ull;
    const unsigned char *p = (const unsigned char *)s;
    if (!p) return h;
    while (*p) {
        h ^= (uint64_t)*p++;
        h *= 1099511628211ull;
    }
    return h;
}

int kc_manifest_base(const char *url, char *out, int cap)
{
    static const char suffix[] = "/manifest.json";
    const size_t suffix_len = sizeof(suffix) - 1;
    int sl;
    size_t len;
    size_t i;

    if (!url || !out || cap <= 0) return -1;
    sl = kc_scheme_len(url);
    if (!sl) return -1;

    // Drop query string and fragment before checking the suffix.
    len = strlen(url);
    for (i = (size_t)sl; i < len; i++) {
        if (url[i] == '?' || url[i] == '#') {
            len = i;
            break;
        }
    }
    while (len > (size_t)sl && url[len - 1] == '/') len--;

    if (len >= (size_t)sl + suffix_len && memcmp(url + len - suffix_len, suffix, suffix_len) == 0) {
        len -= suffix_len;
    } else if (len >= 5 && memcmp(url + len - 5, ".json", 5) == 0) {
        /* Some other JSON document is not a Stremio addon manifest. */
        return -1;
    }
    /* Accept addon base URL too (e.g. https://host/addon) for convenience. */

    // Host part must be non-empty: at least one char after scheme, not '/'.
    if (len <= (size_t)sl || url[sl] == '/') return -1;
    if (len + 1 > (size_t)cap) return -1;

    memcpy(out, url, len);
    out[len] = '\0';
    return 0;
}

int kc_url_join(const char *base, const char *path, char *out, int cap)
{
    int sl;
    size_t blen, plen, total;

    if (!base || !path || !out || cap <= 0) return -1;
    sl = kc_scheme_len(base);
    if (!sl || !path[0]) return -1;

    blen = strlen(base);
    plen = strlen(path);
    if (blen <= (size_t)sl || base[sl] == '/') return -1;
    while (blen > (size_t)sl && base[blen - 1] == '/') blen--;
    while (plen > 0 && path[0] == '/') {
        path++;
        plen--;
    }
    if (plen == 0) return -1;

    total = blen + 1 + plen;
    if (total + 1 > (size_t)cap) return -1;

    memcpy(out, base, blen);
    out[blen] = '/';
    memcpy(out + blen + 1, path, plen);
    out[total] = '\0';
    return 0;
}

static int kc_enc_char(char *out, int cap, int *len, unsigned char c)
{
    static const char hex[] = "0123456789ABCDEF";
    int need;

    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
        need = 1;
    } else {
        need = 3;
    }
    if (*len + need + 1 > cap) return -1;
    if (need == 1) {
        out[(*len)++] = (char)c;
    } else {
        out[(*len)++] = '%';
        out[(*len)++] = hex[(c >> 4) & 0xF];
        out[(*len)++] = hex[c & 0xF];
    }
    return 0;
}

int kc_url_encode(const char *in, char *out, int cap)
{
    int len = 0;

    if (!in || !out || cap <= 0) return -1;
    while (*in) {
        if (kc_enc_char(out, cap, &len, (unsigned char)*in++) != 0) {
            out[0] = '\0';
            return -1;
        }
    }
    out[len] = '\0';
    return 0;
}

static int kc_append_lit(char *out, int cap, int *len, const char *s)
{
    int n = (int)strlen(s);
    if (*len + n + 1 > cap) return -1;
    memcpy(out + *len, s, (size_t)n);
    *len += n;
    return 0;
}

int kc_extra_build(const char *search, const char *genre, int skip, char *out, int cap)
{
    int len = 0;
    int first = 1;

    if (!out || cap <= 0) return -1;
    out[0] = '\0';

    if (search && search[0]) {
        if (kc_append_lit(out, cap, &len, "search=") != 0) goto fail;
        for (; *search; search++) {
            if (kc_enc_char(out, cap, &len, (unsigned char)*search) != 0) goto fail;
        }
        first = 0;
    }
    if (genre && genre[0]) {
        if (!first && kc_append_lit(out, cap, &len, "&") != 0) goto fail;
        if (kc_append_lit(out, cap, &len, "genre=") != 0) goto fail;
        for (; *genre; genre++) {
            if (kc_enc_char(out, cap, &len, (unsigned char)*genre) != 0) goto fail;
        }
        first = 0;
    }
    if (skip > 0) {
        char num[24];
        if (!first && kc_append_lit(out, cap, &len, "&") != 0) goto fail;
        snprintf(num, sizeof(num), "skip=%d", skip);
        if (kc_append_lit(out, cap, &len, num) != 0) goto fail;
    }
    out[len] = '\0';
    return 0;

fail:
    out[0] = '\0';
    return -1;
}

int kc_catalog_url(const char *base, const char *type, const char *id,
                   const char *extra, char *out, int cap)
{
    char path[1024];
    int n;

    if (!base || !type || !id || !out || cap <= 0) return -1;
    if (!type[0] || !id[0]) return -1;

    if (extra && extra[0]) {
        n = snprintf(path, sizeof(path), "catalog/%s/%s/%s.json", type, id, extra);
    } else {
        n = snprintf(path, sizeof(path), "catalog/%s/%s.json", type, id);
    }
    if (n < 0 || (size_t)n >= sizeof(path)) return -1;
    return kc_url_join(base, path, out, cap);
}

int kc_episode_id(const char *seriesId, int season, int episode, char *out, int cap)
{
    int n;

    if (!seriesId || !out || cap <= 0) return -1;
    if (!seriesId[0] || season < 0 || episode < 0) return -1;
    n = snprintf(out, (size_t)cap, "%s:%d:%d", seriesId, season, episode);
    if (n < 0 || n >= cap) return -1;
    return 0;
}

int kc_is_direct_url(const char *url)
{
    int sl;
    const char *p;
    int host = 0;

    if (!url) return 0;
    sl = kc_scheme_len(url);
    if (!sl) return 0;

    for (p = url; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c <= 0x20 || c == 0x7F) return 0;
    }

    for (p = url + sl; *p; p++) {
        if (*p == '/' || *p == '?' || *p == '#') break;
        host++;
    }
    return host > 0;
}

int kc_cache_path(const char *url, char *out, int cap)
{
    int n;
    if (!url || !out || cap <= 0) return -1;
    n = snprintf(out, (size_t)cap, "%s/%016llx.img", KC_CACHE_DIR,
                 (unsigned long long)kc_fnv64(url));
    if (n < 0 || n >= cap) return -1;
    return 0;
}

int kc_manifest_path(const char *url, char *out, int cap)
{
    int n;
    if (!url || !out || cap <= 0) return -1;
    n = snprintf(out, (size_t)cap, "%s/%016llx.json", KC_MANIFEST_DIR,
                 (unsigned long long)kc_fnv64(url));
    if (n < 0 || n >= cap) return -1;
    return 0;
}

static int kc_ascii_lower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}

static int kc_starts_http(const char *url) {
    if (!url) return 0;
    if ((kc_ascii_lower((unsigned char)url[0]) == 'h') &&
        (kc_ascii_lower((unsigned char)url[1]) == 't') &&
        (kc_ascii_lower((unsigned char)url[2]) == 't') &&
        (kc_ascii_lower((unsigned char)url[3]) == 'p')) {
        if (url[4] == ':' && url[5] == '/' && url[6] == '/') return 7;
        if (kc_ascii_lower((unsigned char)url[4]) == 's' &&
            url[5] == ':' && url[6] == '/' && url[7] == '/') return 8;
    }
    return 0;
}

int kc_url_host(const char *url, char *out, int cap) {
    const char *p, *end, *host, *at;
    int n;
    int off = kc_starts_http(url);
    if (off <= 0 || !out || cap <= 0) return -1;
    p = url + off;
    end = p;
    while (*end && *end != '/' && *end != '?' && *end != '#') end++;
    host = p;
    for (at = p; at < end; at++) { if (*at == '@') host = at + 1; }
    n = (int)(end - host);
    if (n <= 0 || n >= cap) return -1;
    memcpy(out, host, (size_t)n);
    out[n] = '\0';
    return 0;
}


int kc_cache_victims(const uint64_t *mtimes, const uint8_t *used, int n,
                     int limit, int *victims, int maxVictims)
{
    int need, picked = 0, slot;

    if (!mtimes || !used || !victims || n <= 0 || maxVictims <= 0) return 0;
    if (n <= limit) return 0;
    need = n - limit;

    for (slot = 0; slot < maxVictims && picked < need; slot++) {
        int best = -1;
        int i;
        for (i = 0; i < n; i++) {
            int j, already = 0;
            if (used[i]) continue;
            for (j = 0; j < picked; j++) {
                if (victims[j] == i) {
                    already = 1;
                    break;
                }
            }
            if (already) continue;
            if (best < 0 || mtimes[i] < mtimes[best])
                best = i;
        }
        if (best < 0) break;
        victims[picked++] = best;
    }
    return picked;
}

void kc_text_init(KcText *t, int cap, const char *initial)
{
    if (!t) return;
    if (cap > KC_TEXT_MAX - 1) cap = KC_TEXT_MAX - 1;
    if (cap < 0) cap = 0;
    t->cap = cap;
    t->len = 0;
    t->buf[0] = '\0';
    if (initial && cap > 0) (void)kc_text_insert(t, initial);
}

// Length of a complete UTF-8 sequence at p, or 0 if invalid/truncated.
static int kc_utf8_seq(const unsigned char *p, int avail)
{
    int need, i;
    unsigned char c;

    if (avail <= 0 || !p || !p[0]) return 0;
    c = p[0];
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) {
        if (c < 0xC2) return 0;
        need = 2;
    } else if ((c & 0xF0) == 0xE0) {
        need = 3;
    } else if ((c & 0xF8) == 0xF0) {
        if (c > 0xF4) return 0;
        need = 4;
    } else {
        return 0;
    }
    if (need > avail) return 0;
    for (i = 1; i < need; i++) {
        if ((p[i] & 0xC0) != 0x80) return 0;
    }
    return need;
}

int kc_text_insert(KcText *t, const char *utf8)
{
    const unsigned char *p = (const unsigned char *)utf8;
    int changed = 0;

    if (!t || !p) return 0;
    while (*p) {
        int avail = t->cap - t->len;
        int seq = kc_utf8_seq(p, avail);
        if (seq <= 0) break;
        memcpy(t->buf + t->len, p, (size_t)seq);
        t->len += seq;
        p += seq;
        changed = 1;
    }
    t->buf[t->len] = '\0';
    return changed;
}

int kc_text_backspace(KcText *t)
{
    int i;

    if (!t || t->len <= 0) return 0;
    i = t->len - 1;
    while (i > 0 && ((unsigned char)t->buf[i] & 0xC0) == 0x80) i--;
    t->len = i;
    t->buf[i] = '\0';
    return 1;
}

static int kc_row_last_col(int row, int cols, int count)
{
    int remaining = count - row * cols;
    return remaining >= cols ? cols - 1 : remaining - 1;
}

void kc_grid_move(int *col, int *row, int dx, int dy, int cols, int count)
{
    int c, r, rows, last;

    if (!col || !row || cols <= 0 || count <= 0) return;
    c = *col;
    r = *row;
    rows = (count + cols - 1) / cols;
    if (r < 0) r = 0;
    if (r >= rows) r = rows - 1;
    last = kc_row_last_col(r, cols, count);
    if (c < 0) c = 0;
    if (c > last) c = last;

    if (dx != 0) {
        c += dx > 0 ? 1 : -1;
        if (c < 0) c = 0;
        if (c > last) c = last;
    }
    if (dy != 0) {
        int nr = r + (dy > 0 ? 1 : -1);
        if (nr >= 0 && nr < rows) {
            int nlast = kc_row_last_col(nr, cols, count);
            r = nr;
            if (c > nlast) c = nlast;
        }
    }
    *col = c;
    *row = r;
}

int kc_grid_window(int row, int scrollRow, int rowsVisible)
{
    if (rowsVisible < 1) rowsVisible = 1;
    if (row < scrollRow) return row;
    if (row >= scrollRow + rowsVisible) return row - rowsVisible + 1;
    return scrollRow;
}

#define KC_STICK_THRESHOLD 64
#define KC_STICK_DELAY_US 350000ull
#define KC_STICK_REPEAT_US 120000ull

int kc_stick_repeat(KcStickRepeat *s, int x, int y, uint64_t nowUs)
{
    int vx, vy, ax, ay, dx = 0, dy = 0, dir;

    if (!s) return 0;
    vx = x - 128;
    vy = y - 128;
    ax = vx < 0 ? -vx : vx;
    ay = vy < 0 ? -vy : vy;

    if (ax < KC_STICK_THRESHOLD && ay < KC_STICK_THRESHOLD) {
        s->active = 0;
        s->dx = 0;
        s->dy = 0;
        return 0;
    }
    if (ax >= ay) {
        dx = vx > 0 ? KC_DIR_RIGHT : KC_DIR_LEFT;
    } else {
        dy = vy > 0 ? KC_DIR_DOWN : KC_DIR_UP;
    }
    dir = dx | dy;

    if (s->active && s->dx == dx && s->dy == dy) {
        if (nowUs < s->nextAt) return 0;
        s->nextAt = nowUs + KC_STICK_REPEAT_US;
        return dir;
    }
    s->active = 1;
    s->dx = dx;
    s->dy = dy;
    s->nextAt = nowUs + KC_STICK_DELAY_US;
    return dir;
}
