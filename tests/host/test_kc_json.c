// Host tests for KaosCine JSON parsing/building (app/src/kc_json.c + cJSON).
#include "../../app/src/kc_json.h"
#include "../../app/src/kc_model.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

static const char *MANIFEST_OBJ =
  "{\"id\":\"org.cine.br\",\"name\":\"CineAddon BR\",\"version\":\"1.2.0\","
  "\"resources\":[\"catalog\",{\"name\":\"meta\",\"types\":[\"movie\",\"series\"],\"idPrefixes\":[\"tt\"]},{\"name\":\"stream\",\"types\":[\"movie\",\"series\"]}],"
  "\"types\":[\"movie\",\"series\"],"
  "\"catalogs\":[{\"type\":\"movie\",\"id\":\"top\",\"name\":\"Em alta\",\"extra\":[{\"name\":\"genre\",\"options\":[\"A\xC3\xA7\xC3\xA3o\",\"Drama\"]},{\"name\":\"search\",\"isRequired\":true},{\"name\":\"skip\"}]},"
  "{\"type\":\"series\",\"id\":\"series\",\"name\":\"S\xC3\xA9ries\"},{\"type\":\"movie\"}]}";

static const char *CATALOG =
  "{\"metas\":[{\"id\":\"tt1\",\"type\":\"movie\",\"name\":\"Horizonte Vermelho\",\"poster\":\"https://img/1.jpg\",\"background\":\"https://img/b.jpg\",\"description\":\"Sinopse\",\"releaseInfo\":\"2026\",\"genres\":[\"A\xC3\xA7\xC3\xA3o\",\"Drama\"],\"imdbRating\":\"8.4\",\"runtime\":\"2h 10min\"},"
  "{\"id\":\"tt2\",\"type\":\"movie\",\"name\":\"Sem P\xC3\xB4ster\"}]}";

static const char *META =
  "{\"meta\":{\"id\":\"tt9\",\"type\":\"series\",\"name\":\"A \xC3\x9Altima Esta\xC3\xA7\xC3\xA3o\",\"poster\":\"https://img/9.jpg\",\"description\":\"Sinopse\",\"releaseInfo\":\"2026\",\"genres\":[\"Suspense\"],\"imdbRating\":\"8.4\",\"videos\":["
  "{\"id\":\"tt9:1:1\",\"season\":1,\"episode\":1,\"title\":\"O Trem das 23h\",\"thumbnail\":\"https://img/e1.jpg\"},"
  "{\"id\":\"tt9:1:2\",\"season\":1,\"episode\":2,\"title\":\"Plataforma Vazia\"},"
  "{\"id\":\"tt9:2:1\",\"season\":2,\"episode\":1,\"title\":\"Volta\"},"
  "{\"season\":1,\"episode\":9}]}}";

static const char *STREAMS =
  "{\"streams\":["
  "{\"name\":\"CineAddon BR\",\"title\":\"1080p H.264 Dublado\",\"url\":\"https://cdn.x/a.mp4\"},"
  "{\"name\":\"T\",\"infoHash\":\"abc\"},"
  "{\"name\":\"M\",\"url\":\"magnet:?xt=urn:btih:1\"},"
  "{\"name\":\"E\",\"externalUrl\":\"https://y/ext\"},"
  "{\"name\":\"Bad\",\"url\":\"\"},"
  "{\"name\":\"HLS\",\"title\":\"Canal\",\"description\":\"Ao vivo\",\"url\":\"http://x/l.m3u8\",\"behaviorHints\":{\"proxyHeaders\":{\"request\":{\"Referer\":\"https://r\"}}}}"
  "]}";

int main(void) {
    char buf[4096];
    int n = 0;

    // ---- manifest ----
    kc_manifest_t m;
    memset(&m, 0, sizeof m);
    CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ), "https://addon.example/manifest.json", &m) == 0);
    CHECK(strcmp(m.id, "org.cine.br") == 0 && strcmp(m.name, "CineAddon BR") == 0 && strcmp(m.version, "1.2.0") == 0);
    CHECK(strcmp(m.base, "https://addon.example") == 0);
    CHECK(m.types == (KC_TYPE_MOVIE | KC_TYPE_SERIES));
    CHECK(m.nresources == 3 && m.ncatalogs == 2);
    CHECK(strcmp(m.catalogs[0].name, "Em alta") == 0 && m.catalogs[0].nextra == 3);
    CHECK(m.catalogs[0].extra[0].noptions == 2 && strcmp(m.catalogs[0].extra[0].options[0], "A\xC3\xA7\xC3\xA3o") == 0);
    CHECK(m.catalogs[0].extra[1].isRequired == 1 && m.catalogs[1].type[0] && strcmp(m.catalogs[1].id, "series") == 0);
    CHECK(kc_manifest_has(&m, "catalog", "movie", "qualquer") == 1);
    CHECK(kc_manifest_has(&m, "catalog", "series", "x") == 1);
    CHECK(kc_manifest_has(&m, "meta", "movie", "tt1") == 1);
    CHECK(kc_manifest_has(&m, "meta", "movie", "xx1") == 0);
    CHECK(kc_manifest_has(&m, "meta", "series", "tt1") == 1);
    CHECK(kc_manifest_has(&m, "stream", "movie", "xx1") == 1);
    CHECK(kc_manifest_has(&m, "subtitles", "movie", "tt1") == 0);
    { char cid[64] = ""; CHECK(kc_manifest_search_catalog(&m, "movie", cid, sizeof cid) == 1 && strcmp(cid, "top") == 0); }
    { char cid[64] = ""; CHECK(kc_manifest_search_catalog(&m, "series", cid, sizeof cid) == 0); }

    // manifest-level idPrefixes fallback
    {
        const char *J = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":[\"stream\"],\"types\":[\"movie\"],\"idPrefixes\":[\"tt\"]}";
        kc_manifest_t mm; memset(&mm, 0, sizeof mm);
        CHECK(kc_manifest_parse(J, (int)strlen(J), "https://h/manifest.json", &mm) == 0);
        CHECK(kc_manifest_has(&mm, "stream", "movie", "tt9") == 1);
        CHECK(kc_manifest_has(&mm, "stream", "movie", "zz9") == 0);
    }
    // invalid / malformed / truncated manifests
    {
        kc_manifest_t bad;
        const char *J1 = "not json";
        const char *J2 = "{\"name\":\"X\",\"version\":\"1\",\"resources\":[]}";
        const char *J3 = "{\"id\":\"x\",\"name\":\"X\",\"resources\":[]}";
        const char *J4 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\"}";
        const char *J5 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":\"catalog\"}";
        const char *J6 = "{\"id\":\"x\",\"name\":\"X\",\"version\":\"1\",\"resources\":[],\"catalogs\":{}}";
        const char *J7 = "<html><body>404</body></html>";
        CHECK(kc_manifest_parse(J1, (int)strlen(J1), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J2, (int)strlen(J2), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J3, (int)strlen(J3), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J4, (int)strlen(J4), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J5, (int)strlen(J5), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(J6, (int)strlen(J6), "https://h/manifest.json", &bad) == 0 && bad.ncatalogs == 0);
        CHECK(kc_manifest_parse(J7, (int)strlen(J7), "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ) - 10, "https://h/manifest.json", &bad) < 0);
        CHECK(kc_manifest_parse(MANIFEST_OBJ, (int)strlen(MANIFEST_OBJ), "https://h/x.json", &bad) < 0);
    }

    // ---- catalog ----
    {
        kc_meta_t metas[4]; memset(metas, 0, sizeof metas);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG), metas, 4, &n) == 0 && n == 2);
        CHECK(strcmp(metas[0].id, "tt1") == 0 && strcmp(metas[0].name, "Horizonte Vermelho") == 0);
        CHECK(strcmp(metas[0].poster, "https://img/1.jpg") == 0 && strcmp(metas[0].releaseInfo, "2026") == 0);
        CHECK(metas[0].ngenres == 2 && strcmp(metas[0].genres[0], "A\xC3\xA7\xC3\xA3o") == 0);
        CHECK(fabsf(metas[0].imdbRating - 8.4f) < 0.01f && strcmp(metas[0].runtime, "2h 10min") == 0);
        CHECK(metas[1].poster[0] == '\0' && metas[1].ngenres == 0);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG), metas, 1, &n) == 0 && n == 1);
        const char *B1 = "{\"metas\":\"oops\"}", *B2 = "{}", *B3 = "[]", *B4 = "{\"metas\":[]}", *B5 = "{\"metas\":[{\"name\":\"sem id\"}]}";
        CHECK(kc_catalog_parse(B1, (int)strlen(B1), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B2, (int)strlen(B2), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B3, (int)strlen(B3), metas, 4, &n) < 0);
        CHECK(kc_catalog_parse(B4, (int)strlen(B4), metas, 4, &n) == 0 && n == 0);
        CHECK(kc_catalog_parse(B5, (int)strlen(B5), metas, 4, &n) == 0 && n == 0);
        CHECK(kc_catalog_parse(CATALOG, (int)strlen(CATALOG) - 20, metas, 4, &n) < 0);
    }

    // ---- meta + videos ----
    {
        kc_meta_detail_t d; memset(&d, 0, sizeof d);
        CHECK(kc_meta_parse(META, (int)strlen(META), &d) == 0);
        CHECK(strcmp(d.meta.id, "tt9") == 0 && strcmp(d.meta.type, "series") == 0 && d.nvideos == 3);
        CHECK(d.videos[1].season == 1 && d.videos[1].episode == 2 && strcmp(d.videos[1].title, "Plataforma Vazia") == 0);
        CHECK(strcmp(d.videos[0].thumbnail, "https://img/e1.jpg") == 0 && d.videos[2].season == 2);
        CHECK(fabsf(d.meta.imdbRating - 8.4f) < 0.01f);
        const char *M1 = "{\"meta\":{\"id\":\"tt1\",\"type\":\"movie\",\"name\":\"Filme\"}}";
        const char *M2 = "{\"meta\":[]}", *M3 = "{}";
        CHECK(kc_meta_parse(M1, (int)strlen(M1), &d) == 0 && d.nvideos == 0 && strcmp(d.meta.name, "Filme") == 0);
        CHECK(kc_meta_parse(M2, (int)strlen(M2), &d) < 0);
        CHECK(kc_meta_parse(M3, (int)strlen(M3), &d) < 0);
        CHECK(kc_meta_parse(META, (int)strlen(META) - 15, &d) < 0);
    }

    // ---- streams ----
    {
        kc_stream_t st[8]; int cnt = 0, ign = 0; memset(st, 0, sizeof st);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS), 3, st, 8, &cnt, &ign) == 0);
        CHECK(cnt == 2 && ign == 4);
        CHECK(strcmp(st[0].url, "https://cdn.x/a.mp4") == 0 && strcmp(st[0].title, "1080p H.264 Dublado") == 0 && st[0].addonIdx == 3);
        CHECK(strcmp(st[1].url, "http://x/l.m3u8") == 0 && strcmp(st[1].description, "Ao vivo") == 0);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS), 0, st, 1, &cnt, &ign) == 0 && cnt == 1);
        const char *S1 = "{\"streams\":{}}", *S2 = "{\"streams\":[]}";
        CHECK(kc_streams_parse(S1, (int)strlen(S1), 0, st, 8, &cnt, &ign) < 0);
        CHECK(kc_streams_parse(S2, (int)strlen(S2), 0, st, 8, &cnt, &ign) == 0 && cnt == 0 && ign == 0);
        CHECK(kc_streams_parse(STREAMS, (int)strlen(STREAMS) - 12, 0, st, 8, &cnt, &ign) < 0);
    }

    // ---- addons.json text ----
    {
        kc_addon_t a[2], b[16]; int c = 0; memset(a, 0, sizeof a);
        strcpy(a[0].url, "https://a/manifest.json"); strcpy(a[0].base, "https://a");
        strcpy(a[0].name, "CineAddon BR"); strcpy(a[0].version, "1.2.0"); a[0].enabled = 1;
        strcpy(a[1].url, "http://b:7000/manifest.json"); a[1].enabled = 0;
        int blen = kc_addons_text_build(a, 2, buf, (int)sizeof buf);
        CHECK(blen > 0 && blen == (int)strlen(buf));
        memset(b, 0, sizeof b);
        CHECK(kc_addons_text_parse(buf, blen, b, 16, &c) == 0 && c == 2);
        CHECK(strcmp(b[0].url, a[0].url) == 0 && strcmp(b[0].base, "https://a") == 0 && strcmp(b[0].name, "CineAddon BR") == 0 && strcmp(b[0].version, "1.2.0") == 0 && b[0].enabled == 1);
        CHECK(strcmp(b[1].url, a[1].url) == 0 && b[1].base[0] == '\0' && b[1].name[0] == '\0' && b[1].enabled == 0);
        const char *A1 = "{\"addons\":[]}", *A2 = "lixo", *A3 = "{\"addons\":[{\"url\":\"https://x/manifest.json\"},{\"base\":\"sem url\"}]}";
        CHECK(kc_addons_text_parse(A1, (int)strlen(A1), b, 16, &c) == 0 && c == 0);
        CHECK(kc_addons_text_parse(A2, (int)strlen(A2), b, 16, &c) < 0);
        CHECK(kc_addons_text_parse(A3, (int)strlen(A3), b, 16, &c) == 0 && c == 1 && b[0].enabled == 1);
        // cap at max and at KC_MAX_ADDONS
        CHECK(kc_addons_text_parse(buf, blen, b, 1, &c) == 0 && c == 1);
        char big[8192]; int p = snprintf(big, sizeof big, "{\"addons\":[");
        for (int i = 0; i < 20; i++) p += snprintf(big + p, sizeof big - p, "%s{\"url\":\"https://h%d/manifest.json\",\"enabled\":true}", i ? "," : "", i);
        snprintf(big + p, sizeof big - p, "]}");
        CHECK(kc_addons_text_parse(big, (int)strlen(big), b, 16, &c) == 0 && c == 16);
        CHECK(kc_addons_text_build(b, 2, buf, 8) == -1);
    }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("test_kc_json: ok\n");
    return 0;
}
