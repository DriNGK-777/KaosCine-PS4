#include "urlopt.h"
#include "netpolicy.h"
#include <string.h>
#include <stdio.h>

static char g_hdrs[1024];
static char g_hdrsNoPage[1024];
// The same two sets without Cookie, for requests to a host outside the
// cookie's scope (a redirect or segment on an unrelated host). Precomputed so
// the fetch threads only ever read these buffers.
static char g_hdrsNoCookie[1024];
static char g_hdrsNoPageNoCookie[1024];
static char g_origin[256];        // host of the URL the options were given for
static char g_kind[16];
static int g_pageHeadersEnabled = 1;

// Host part of an http(s) URL (no port/userinfo), lower-cased as written.
static void url_host(const char *url, char *out, int cap) {
    out[0] = '\0';
    if (!url || cap <= 0) return;
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    const char *at = NULL;
    for (const char *q = p; *q && *q != '/' && *q != '?' && *q != '#'; q++) if (*q == '@') at = q;
    if (at) p = at + 1;
    int n = 0;
    while (p[n] && p[n] != '/' && p[n] != ':' && p[n] != '?' && p[n] != '#') n++;
    if (n >= cap) n = cap - 1;
    memcpy(out, p, (size_t)n);
    out[n] = '\0';
}

// Copy header lines except Cookie.
static void strip_cookie(const char *src, char *dst, size_t cap) {
    size_t o = 0;
    dst[0] = '\0';
    for (const char *p = src; *p;) {
        const char *eol = strstr(p, "\r\n");
        size_t len = eol ? (size_t)(eol - p) + 2 : strlen(p);
        if (strncmp(p, "Cookie:", 7) != 0 && o + len < cap) {
            memcpy(dst + o, p, len);
            o += len;
            dst[o] = '\0';
        }
        p += len;
    }
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Option values are percent-encoded by structured senders so URLs containing
// '&' cannot be mistaken for another option. Drop controls after decoding: the
// result is copied into an HTTP header and must never be able to inject a line.
static int decode_value(const char *src, int len, char *out, int cap) {
    int o = 0;
    for (int i = 0; i < len && o < cap - 1; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '%' && i + 2 < len) {
            int hi = hex_value(src[i + 1]), lo = hex_value(src[i + 2]);
            if (hi >= 0 && lo >= 0) { c = (unsigned char)((hi << 4) | lo); i += 2; }
        }
        if (c == '\r' || c == '\n' || c == 0 || c < 0x20 || c == 0x7f) continue;
        out[o++] = (char)c;
    }
    out[o] = '\0';
    return o;
}

static int hdr_eq(const char *k, int klen, const char *lit) {
    int i, llen = (int)strlen(lit);
    if (klen != llen) return 0;
    for (i = 0; i < klen; i++) {
        char a = k[i], b = lit[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

// Only safe per-source headers. Unknown safe names are normalized (Title-Case)
// and allowed; hop-by-hop / dangerous headers are denied.
static const char *canon_header(const char *k, int klen) {
    static char out[64];
    int i, o = 0, up = 1;
    if (!k || klen <= 0 || klen >= (int)sizeof(out)) return 0;
    if (hdr_eq(k, klen, "referer") || hdr_eq(k, klen, "referrer")) return "Referer";
    if (hdr_eq(k, klen, "origin")) return "Origin";
    if (hdr_eq(k, klen, "user-agent")) return "User-Agent";
    if (hdr_eq(k, klen, "cookie")) return "Cookie";
    if (hdr_eq(k, klen, "accept")) return "Accept";
    if (hdr_eq(k, klen, "accept-language")) return "Accept-Language";
    /* deny hop-by-hop / dangerous headers */
    if (hdr_eq(k, klen, "host") || hdr_eq(k, klen, "content-length") ||
        hdr_eq(k, klen, "transfer-encoding") || hdr_eq(k, klen, "connection") ||
        hdr_eq(k, klen, "upgrade") || hdr_eq(k, klen, "proxy-authorization") ||
        hdr_eq(k, klen, "proxy-connection") || hdr_eq(k, klen, "keep-alive") ||
        hdr_eq(k, klen, "te") || hdr_eq(k, klen, "trailer") ||
        hdr_eq(k, klen, "expect")) return 0;
    for (i = 0; i < klen; i++) {
        char c = k[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return 0;
        if (o >= (int)sizeof(out) - 1) return 0;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (up && c >= 'a' && c <= 'z') out[o++] = (char)(c - 'a' + 'A');
        else out[o++] = c;
        up = (c == '-');
    }
    out[o] = '\0';
    return out[0] ? out : 0;
}

void urlopt_apply(const char *in, char *urlOut, int urlCap) {
    g_hdrs[0] = '\0';
    g_hdrsNoPage[0] = '\0';
    g_hdrsNoCookie[0] = '\0';
    g_hdrsNoPageNoCookie[0] = '\0';
    g_origin[0] = '\0';
    g_kind[0] = '\0';
    g_pageHeadersEnabled = 1;
    if (!in || !urlOut || urlCap <= 0) return;

    const char *bar = strchr(in, '|');
    int ulen = bar ? (int)(bar - in) : (int)strlen(in);
    if (ulen >= urlCap) ulen = urlCap - 1;
    memcpy(urlOut, in, (size_t)ulen);
    urlOut[ulen] = '\0';
    url_host(urlOut, g_origin, sizeof(g_origin));
    if (!bar) return;

    int used = 0, safeUsed = 0;
    const char *p = bar + 1;
    while (*p) {
        const char *amp = strchr(p, '&');
        const char *end = amp ? amp : p + strlen(p);
        const char *eq  = memchr(p, '=', (size_t)(end - p));
        if (eq) {
            int klen = (int)(eq - p);
            if ((klen == 4 && strncasecmp(p, "type", 4) == 0) ||
                (klen == 4 && strncasecmp(p, "kind", 4) == 0)) {
                decode_value(eq + 1, (int)(end - (eq + 1)), g_kind, sizeof(g_kind));
                goto next_option;
            }
            const char *name = canon_header(p, (int)(eq - p));
            int vlen = (int)(end - (eq + 1));
            if (name && vlen > 0 && vlen < 700) {
                char value[700];
                int decoded = decode_value(eq + 1, vlen, value, sizeof(value));
                if (decoded <= 0) goto next_option;
                int n = snprintf(g_hdrs + used, sizeof(g_hdrs) - (size_t)used,
                                 "%s: %s\r\n", name, value);
                if (n > 0 && used + n < (int)sizeof(g_hdrs)) used += n;
                if (strcmp(name, "Referer") != 0 && strcmp(name, "Origin") != 0) {
                    n = snprintf(g_hdrsNoPage + safeUsed,
                                 sizeof(g_hdrsNoPage) - (size_t)safeUsed,
                                 "%s: %s\r\n", name, value);
                    if (n > 0 && safeUsed + n < (int)sizeof(g_hdrsNoPage)) safeUsed += n;
                }
            }
        }
next_option:
        if (!amp) break;
        p = amp + 1;
    }

    // A CDN that checks Referer usually checks Origin too; derive it when only one
    // was given, since IPTV lists in the wild almost always carry just the referer.
    if (strstr(g_hdrs, "Referer:") && !strstr(g_hdrs, "Origin:")) {
        const char *r = strstr(g_hdrs, "Referer: ") + 9;
        const char *scheme = strstr(r, "://");
        if (scheme) {
            const char *host_end = strchr(scheme + 3, '/');
            int olen = host_end ? (int)(host_end - r) : (int)strcspn(r, "\r\n");
            int n = snprintf(g_hdrs + used, sizeof(g_hdrs) - (size_t)used,
                             "Origin: %.*s\r\n", olen, r);
            if (n > 0 && used + n < (int)sizeof(g_hdrs)) used += n;
        }
    }
    strip_cookie(g_hdrs, g_hdrsNoCookie, sizeof(g_hdrsNoCookie));
    strip_cookie(g_hdrsNoPage, g_hdrsNoPageNoCookie, sizeof(g_hdrsNoPageNoCookie));
}

const char *urlopt_headers(void) {
    return g_pageHeadersEnabled ? g_hdrs : g_hdrsNoPage;
}

const char *urlopt_headers_for(const char *host) {
    // A Cookie given for one site must not follow a redirect (or a segment
    // URL) to an unrelated host: that hands the session to whoever runs it.
    int cookieOk = !g_origin[0] || netpol_cookie_host_ok(g_origin, host ? host : "");
    if (g_pageHeadersEnabled) return cookieOk ? g_hdrs : g_hdrsNoCookie;
    return cookieOk ? g_hdrsNoPage : g_hdrsNoPageNoCookie;
}

const char *urlopt_headers_for_url(const char *url) {
    char host[256];
    url_host(url, host, sizeof(host));
    return urlopt_headers_for(host);
}
int urlopt_has_page_headers(void) {
    return strstr(g_hdrs, "Referer:") != NULL || strstr(g_hdrs, "Origin:") != NULL;
}
void urlopt_set_page_headers_enabled(int enabled) { g_pageHeadersEnabled = enabled ? 1 : 0; }
const char *urlopt_kind(void) { return g_kind; }
