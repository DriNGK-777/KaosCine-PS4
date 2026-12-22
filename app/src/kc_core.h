// KaosCine pure core logic: URLs, hashing, cache paths, text input, grid and
// stick repeat. Standard C only; no PS4 headers.
#ifndef KC_CORE_H
#define KC_CORE_H

#include <stdint.h>

uint64_t kc_fnv64(const char *s);
int kc_manifest_base(const char *url, char *out, int cap);
int kc_url_join(const char *base, const char *path, char *out, int cap);
int kc_url_encode(const char *in, char *out, int cap);
int kc_extra_build(const char *search, const char *genre, int skip, char *out, int cap);
int kc_catalog_url(const char *base, const char *type, const char *id, const char *extra, char *out, int cap);
int kc_episode_id(const char *seriesId, int season, int episode, char *out, int cap);
int kc_is_direct_url(const char *url);
int kc_cache_path(const char *url, char *out, int cap);
int kc_manifest_path(const char *url, char *out, int cap);
int kc_cache_victims(const uint64_t *mtimes, const uint8_t *used, int n, int limit, int *victims, int maxVictims);

/* Host (and optional :port) from http/https URL. No userinfo/path/query.
 * 0 ok, -1 invalid/overflow. */
int kc_url_host(const char *url, char *out, int cap);

#define KC_TEXT_MAX 512
typedef struct {
    char buf[KC_TEXT_MAX];
    int len;
    int cap;
} KcText;

void kc_text_init(KcText *t, int cap, const char *initial);
int kc_text_insert(KcText *t, const char *utf8);
int kc_text_backspace(KcText *t);

void kc_grid_move(int *col, int *row, int dx, int dy, int cols, int count);
int kc_grid_window(int row, int scrollRow, int rowsVisible);

#define KC_DIR_LEFT 1
#define KC_DIR_RIGHT 2
#define KC_DIR_UP 4
#define KC_DIR_DOWN 8

typedef struct {
    int active, dx, dy;
    uint64_t nextAt;
} KcStickRepeat;

int kc_stick_repeat(KcStickRepeat *s, int x, int y, uint64_t nowUs);

#endif
