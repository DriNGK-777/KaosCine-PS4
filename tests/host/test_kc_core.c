// Host tests for KaosCine pure core logic (app/src/kc_core.c).
#include "../../app/src/kc_core.h"
#include "../../app/src/kc_model.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main(void) {
    char out[600], p1[128], p2[128];

    CHECK(kc_fnv64("") == 0xcbf29ce484222325ull);
    CHECK(kc_fnv64("a") == 0xaf63dc4c8601ec8cull);
    CHECK(kc_fnv64("foobar") == 0x85944171f73967e8ull);

    CHECK(kc_manifest_base("https://host/manifest.json", out, sizeof out) == 0 && strcmp(out, "https://host") == 0);
    CHECK(kc_manifest_base("http://h:7000/addon/manifest.json?t=1", out, sizeof out) == 0 && strcmp(out, "http://h:7000/addon") == 0);
    CHECK(kc_manifest_base("https://host/addon", out, sizeof out) == 0 && strcmp(out, "https://host/addon") == 0);
    CHECK(kc_manifest_base("https://host/addon/", out, sizeof out) == 0 && strcmp(out, "https://host/addon") == 0);
    CHECK(kc_manifest_base("https://host/addon?t=1", out, sizeof out) == 0 && strcmp(out, "https://host/addon") == 0);
    CHECK(kc_manifest_base("https://host/", out, sizeof out) == 0 && strcmp(out, "https://host") == 0);
    CHECK(kc_manifest_base("https://host", out, sizeof out) == 0 && strcmp(out, "https://host") == 0);
    CHECK(kc_manifest_base("https://host/x.json", out, sizeof out) == -1);
    CHECK(kc_manifest_base("https://", out, sizeof out) == -1);
    CHECK(kc_manifest_base("ftp://host/manifest.json", out, sizeof out) == -1);
    CHECK(kc_manifest_base("https://host/manifest.json", out, 10) == -1);

    CHECK(kc_url_join("https://h/addon", "/catalog/movie/top.json", out, sizeof out) == 0 && strcmp(out, "https://h/addon/catalog/movie/top.json") == 0);
    CHECK(kc_url_join("https://h/addon/", "meta/movie/tt1.json", out, sizeof out) == 0 && strcmp(out, "https://h/addon/meta/movie/tt1.json") == 0);
    CHECK(kc_url_join("", "x", out, sizeof out) == -1);
    CHECK(kc_url_join("https://h", "", out, sizeof out) == -1);
    CHECK(kc_url_join("https://h", "/catalog/movie/top.json", out, 12) == -1);

    CHECK(kc_url_encode("a b&c/d", out, sizeof out) == 0 && strcmp(out, "a%20b%26c%2Fd") == 0);
    CHECK(kc_url_encode("A\xC3\xA7\xC3\xA3o_1-2.~", out, sizeof out) == 0 && strcmp(out, "A%C3%A7%C3%A3o_1-2.~") == 0);
    CHECK(kc_url_encode("abc", out, 3) == -1);

    CHECK(kc_extra_build("cidade de vidro", NULL, 0, out, sizeof out) == 0 && strcmp(out, "search=cidade%20de%20vidro") == 0);
    CHECK(kc_extra_build("", "A\xC3\xA7\xC3\xA3o", 100, out, sizeof out) == 0 && strcmp(out, "genre=A%C3%A7%C3%A3o&skip=100") == 0);
    CHECK(kc_extra_build(NULL, NULL, 0, out, sizeof out) == 0 && out[0] == '\0');
    CHECK(kc_catalog_url("https://h", "movie", "top", "", out, sizeof out) == 0 && strcmp(out, "https://h/catalog/movie/top.json") == 0);
    CHECK(kc_catalog_url("https://h", "movie", "top", "search=x", out, sizeof out) == 0 && strcmp(out, "https://h/catalog/movie/top/search=x.json") == 0);

    CHECK(kc_episode_id("tt123", 1, 2, out, sizeof out) == 0 && strcmp(out, "tt123:1:2") == 0);
    CHECK(kc_episode_id("tt123", -1, 2, out, sizeof out) == -1);

    CHECK(kc_is_direct_url("http://x/y.mp4") == 1);
    CHECK(kc_is_direct_url("https://x/y.m3u8?t=1") == 1);
    CHECK(kc_is_direct_url("HTTP://X/Y") == 1);
    CHECK(kc_is_direct_url("https://") == 0);
    CHECK(kc_is_direct_url("https:// x/y") == 0);
    CHECK(kc_is_direct_url("magnet:?xt=urn:btih:abc") == 0);
    CHECK(kc_is_direct_url("ftp://x/y") == 0);
    CHECK(kc_is_direct_url("") == 0);
    CHECK(kc_is_direct_url(NULL) == 0);

    CHECK(kc_cache_path("https://img/x.jpg", p1, sizeof p1) == 0 && strncmp(p1, "/data/kaoscine/cache/", 21) == 0 && strcmp(p1 + strlen(p1) - 4, ".img") == 0);
    CHECK(kc_cache_path("https://img/y.jpg", p2, sizeof p2) == 0 && strcmp(p1, p2) != 0);
    CHECK(kc_manifest_path("https://h/manifest.json", p1, sizeof p1) == 0 && strncmp(p1, "/data/kaoscine/manifests/", 25) == 0 && strcmp(p1 + strlen(p1) - 5, ".json") == 0);

    CHECK(kc_url_host("https://img.example/x/manifest.json", out, sizeof out) == 0 && strcmp(out, "img.example") == 0);
    CHECK(kc_url_host("HTTP://H.Example:7000/addon/manifest.json?t=1", out, sizeof out) == 0 && strcmp(out, "H.Example:7000") == 0);
    CHECK(kc_url_host("https://user:pw@host/a", out, sizeof out) == 0 && strcmp(out, "host") == 0);
    CHECK(kc_url_host("ftp://h/x", out, sizeof out) == -1);
    CHECK(kc_url_host("https:///x", out, sizeof out) == -1);
    CHECK(kc_url_host("https://h/a", out, 1) == -1);
    CHECK(kc_url_host(NULL, out, sizeof out) == -1);


    { uint64_t mt[5] = {10, 50, 30, 40, 20}; uint8_t used[5] = {0,0,0,0,0}; int v[5] = {-1,-1,-1,-1,-1};
      uint8_t used2[5] = {1,0,0,0,0};
      CHECK(kc_cache_victims(mt, used, 5, 3, v, 5) == 2 && v[0] == 0 && v[1] == 4);
      CHECK(kc_cache_victims(mt, used2, 5, 3, v, 5) == 2 && v[0] == 4 && v[1] == 2);
      CHECK(kc_cache_victims(mt, used, 3, 3, v, 5) == 0); }

    { KcText t; kc_text_init(&t, 5, "A\xC3\xA7\xC3\xA3o");
      CHECK(strcmp(t.buf, "A\xC3\xA7\xC3\xA3") == 0 && t.len == 5);
      CHECK(kc_text_backspace(&t) == 1 && strcmp(t.buf, "A\xC3\xA7") == 0);
      CHECK(kc_text_insert(&t, "bcd") == 1 && strcmp(t.buf, "A\xC3\xA7" "bc") == 0);
      CHECK(kc_text_insert(&t, "e") == 0 && strcmp(t.buf, "A\xC3\xA7" "bc") == 0);
      kc_text_init(&t, 8, "");
      CHECK(kc_text_insert(&t, "A\xC3\xA7\xC3\xA3o") == 1 && strcmp(t.buf, "A\xC3\xA7\xC3\xA3o") == 0);
      CHECK(kc_text_backspace(&t) == 1 && strcmp(t.buf, "A\xC3\xA7\xC3\xA3") == 0); }

    { int c = 4, r = 0; kc_grid_move(&c, &r, 1, 0, 5, 12); CHECK(c == 4 && r == 0);
      kc_grid_move(&c, &r, 0, 1, 5, 12); CHECK(c == 4 && r == 1);
      kc_grid_move(&c, &r, 0, 1, 5, 12); CHECK(c == 1 && r == 2);
      kc_grid_move(&c, &r, 0, -1, 5, 12); CHECK(c == 1 && r == 1);
      c = 0; r = 0; kc_grid_move(&c, &r, -1, 0, 5, 12); CHECK(c == 0 && r == 0);
      kc_grid_move(&c, &r, 0, 1, 5, 0); CHECK(c == 0 && r == 0); }
    CHECK(kc_grid_window(0, 0, 2) == 0);
    CHECK(kc_grid_window(2, 0, 2) == 1);
    CHECK(kc_grid_window(1, 1, 2) == 1);
    CHECK(kc_grid_window(1, 0, 2) == 0);
    CHECK(kc_grid_window(3, 1, 2) == 2);

    { KcStickRepeat s; memset(&s, 0, sizeof s);
      CHECK(kc_stick_repeat(&s, 128, 128, 1000) == 0);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 349999) == 0);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 350000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 470000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 60, 128, 2000 + 470001) == 0);
      CHECK(kc_stick_repeat(&s, 128, 128, 2000 + 500000) == 0);
      CHECK(kc_stick_repeat(&s, 200, 128, 3000) == KC_DIR_RIGHT);
      CHECK(kc_stick_repeat(&s, 128, 30, 4000) == KC_DIR_UP);
      CHECK(kc_stick_repeat(&s, 128, 220, 5000) == KC_DIR_DOWN);
      CHECK(kc_stick_repeat(&s, 40, 200, 6000) == KC_DIR_LEFT);
      CHECK(kc_stick_repeat(&s, 100, 20, 7000) == KC_DIR_UP); }

    if (failures) { printf("%d failure(s)\n", failures); return 1; }
    printf("test_kc_core: ok\n");
    return 0;
}
