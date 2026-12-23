#ifndef UI_KAOSCINE_H
#define UI_KAOSCINE_H

#include <stdint.h>
#include "gfx.h"
#include "kc_model.h"

#define KC_ORIGIN_IPTV   1
#define KC_ORIGIN_CINEMA 2

enum {
    KC_ACT_NONE = 0,
    KC_ACT_PLAY_CINEMA,
    KC_ACT_PLAY_IPTV,
    KC_ACT_TO_CHOOSE,
    KC_ACT_TO_CAST,
    KC_ACT_EXIT
};

#define KC_SPEC_MAX 1800

typedef struct {
    int  kind;
    char spec[KC_SPEC_MAX];
    int  chan;
    char title[160];
    char contentId[KC_ID_MAX];
    char videoId[KC_ID_MAX];
    char contentType[16];
    char contentName[160];
    char poster[KC_URL_MAX];
    double resumeSec;
    int  returnToDetails; /* series launched from library: back goes to details */
} KcAction;

void kc_ui_init(void);
void kc_ui_enter(void);
void kc_ui_show_live(void);
void kc_ui_tick(uint64_t nowUs);
void kc_ui_input(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act);
void kc_ui_draw(Gfx *g, uint64_t nowUs);

void kc_hud_draw(Gfx *g, int origin, uint64_t nowUs);
void kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs);
void kc_ui_note_play(const char *title);
void kc_ui_prepare_series_playback(int fromLibrary);
void kc_ui_open_series_details_by_id(const char *id, const char *name, const char *poster,
                                     const char *videoId, uint64_t nowUs);
int  kc_ui_series_next(const char *contentId, const char *videoId,
                       char *nextVideoId, int nextVideoIdSz,
                       char *label, int labelSz);
void kc_ui_set_next_prompt(const char *seriesId, const char *name, const char *poster,
                           const char *nextVideoId, const char *label);
int  kc_ui_pending_next(KcAction *act);
void kc_ui_open_next_episode_streams(uint64_t nowUs);
int  kc_ui_has_next_prompt(void);
void kc_ui_clear_next_prompt(void);
void kc_ui_next_prompt_draw(Gfx *g);
int  kc_ui_next_prompt_input(uint32_t pressed);

int  kc_ui_start_stream_refresh(const char *contentType, const char *streamId,
                                const char *contentId, const char *contentName,
                                const char *poster, const char *videoId);
int  kc_ui_take_refreshed_play(KcAction *act);
int  kc_ui_stream_refresh_pending(void);
int  kc_ui_stream_refresh_failed(void);
void kc_ui_clear_stream_refresh(void);

enum {
    KC_CHOOSE_NONE = 0,
    KC_CHOOSE_CINEMA,
    KC_CHOOSE_CAST,
    KC_CHOOSE_EXIT
};

void kc_choose_reset(void);
int kc_choose_input(uint32_t pressed);
void kc_choose_draw(Gfx *g, uint64_t nowUs);

void kc_cast_menu_show(void);
int kc_cast_menu_active(void);
int kc_cast_menu_input(uint32_t pressed);
void kc_cast_menu_draw(Gfx *g);

#endif
