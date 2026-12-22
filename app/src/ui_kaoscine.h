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
