#include "ui_kaoscine.h"
#include "kc_theme.h"
#include "ime.h"
#include "ui.h"
#include <orbis/Pad.h>

#include <string.h>
#include <stdio.h>

static const GfxColor KC_CAST_BLUE = { 0x5B, 0x8C, 0xFF };
static const GfxColor KC_CAST_TXT  = { 0xF3, 0xF6, 0xFF };

/* ---------- chooser ---------- */
static struct {
    int sel;        /* 0 cinema, 1 cast */
    int confirmExit;
} g_choose;

void kc_choose_reset(void) {
    g_choose.sel = 0;
    g_choose.confirmExit = 0;
}

int kc_choose_input(uint32_t pressed) {
    if (g_choose.confirmExit) {
        if (pressed & ORBIS_PAD_BUTTON_CROSS)  return KC_CHOOSE_EXIT;
        if (pressed & ORBIS_PAD_BUTTON_CIRCLE) { g_choose.confirmExit = 0; return KC_CHOOSE_NONE; }
        return KC_CHOOSE_NONE;
    }
    if (pressed & ORBIS_PAD_BUTTON_LEFT)  { g_choose.sel = 0; return KC_CHOOSE_NONE; }
    if (pressed & ORBIS_PAD_BUTTON_RIGHT) { g_choose.sel = 1; return KC_CHOOSE_NONE; }
    if (pressed & ORBIS_PAD_BUTTON_OPTIONS) { g_choose.confirmExit = 1; return KC_CHOOSE_NONE; }
    if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        return g_choose.sel == 0 ? KC_CHOOSE_CINEMA : KC_CHOOSE_CAST;
    }
    return KC_CHOOSE_NONE;
}

static void draw_icon_film(Gfx *g, int cx, int cy, GfxColor c) {
    int w = 120, h = 78;
    int x = cx - w / 2, y = cy - h / 2;
    gfx_round_a(g, x, y, w, h, 10, c, 255);
    gfx_round_a(g, x + 10, y + 10, w - 20, h - 20, 6, KC_BG, 255);
    for (int i = 0; i < 4; i++) {
        gfx_rect(g, x + 14, y + 10 + i * 16, 8, 8, c);
        gfx_rect(g, x + w - 22, y + 10 + i * 16, 8, 8, c);
    }
    /* play triangle */
    gfx_tri(g, cx - 10, cy - 14, cx - 10, cy + 14, cx + 18, cy, KC_ACCENT2);
}

static void draw_icon_cast(Gfx *g, int cx, int cy, GfxColor c) {
    int w = 120, h = 78;
    int x = cx - w / 2, y = cy - h / 2;
    gfx_round_a(g, x, y, w, h, 10, c, 255);
    gfx_round_a(g, x + 10, y + 10, w - 34, h - 26, 6, KC_BG, 255);
    gfx_circle_a(g, x + w - 20, y + h - 14, 5, KC_CAST_BLUE, 255);
    /* waves */
    gfx_round_a(g, x + w - 42, y + h - 24, 4, 16, 2, KC_CAST_BLUE, 140);
    gfx_round_a(g, x + w - 54, y + h - 32, 4, 24, 2, KC_CAST_BLUE, 90);
}

static void draw_choose_card(Gfx *g, int x, int y, int w, int h, int focused,
                              const char *titleLeft, const char *titleRight,
                              GfxColor accent, const char *desc,
                              const char *chip1, const char *chip2, const char *chip3,
                              int cinemaIcon) {
    GfxColor bg = focused ? KC_CARD_HI : KC_CARD;
    gfx_round_a(g, x, y, w, h, 18, bg, 255);
    if (focused) {
        /* border 4px */
        gfx_rect(g, x, y, w, 4, accent);
        gfx_rect(g, x, y + h - 4, w, 4, accent);
        gfx_rect(g, x, y, 4, h, accent);
        gfx_rect(g, x + w - 4, y, 4, h, accent);
    } else {
        gfx_rect(g, x, y, w, 2, KC_LINE);
        gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
        gfx_rect(g, x, y, 2, h, KC_LINE);
        gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
    }

    if (cinemaIcon) draw_icon_film(g, x + w / 2, y + 110, KC_MUT);
    else draw_icon_cast(g, x + w / 2, y + 110, KC_MUT);

    /* title */
    {
        int tlw = gfx_text_w(titleLeft, 5);
        int trw = titleRight[0] ? gfx_text_w(titleRight, 5) : 0;
        int total = tlw + trw;
        int tx = x + (w - total) / 2;
        gfx_text(g, tx, y + 190, titleLeft, 5, KC_TXT);
        if (titleRight[0]) gfx_text(g, tx + tlw, y + 190, titleRight, 5, accent);
    }

    {
        int dw = gfx_text_w(desc, 2);
        gfx_text(g, x + (w - dw) / 2, y + 250, desc, 2, KC_MUT);
    }

    /* chips */
    {
        const char *chips[3] = { chip1, chip2, chip3 };
        int cx = x + 60;
        int cy = y + 320;
        for (int i = 0; i < 3; i++) {
            int cw = gfx_text_w(chips[i], 2) + 36;
            gfx_round_a(g, cx, cy, cw, 40, 8, KC_SIDE, 255);
            gfx_text(g, cx + 18, cy + 10, chips[i], 2, KC_MUT);
            cx += cw + 16;
        }
    }

    /* open pill */
    {
        const char *open = "X Abrir";
        int ow = gfx_text_w(open, 3) + 40;
        int ox = x + (w - ow) / 2;
        int oy = y + h - 86;
        gfx_round_a(g, ox, oy, ow, 52, 10, accent, focused ? 255 : 120);
        gfx_text(g, ox + 20, oy + 14, open, 3, focused ? KC_TXT : KC_MUT);
    }
}

void kc_choose_draw(Gfx *g, uint64_t nowUs) {
    (void)nowUs;
    if (!g) return;
    gfx_clear(g, KC_BG);
    /* subtle side accents */
    gfx_round_a(g, 0, 0, 960, 1080, 0, KC_ACCENT, 10);
    gfx_round_a(g, 960, 0, 960, 1080, 0, KC_CAST_BLUE, 10);

    {
        const char *k = "Escolha um modo";
        int kw = gfx_text_w(k, 2);
        gfx_text(g, (1920 - kw) / 2, 110, k, 2, KC_MUT);
    }
    {
        int kw = gfx_text_w("KAOSCINE PS4", 3);
        gfx_text(g, (1920 - kw) / 2, 150, "KAOSCINE PS4", 3, KC_MUT);
    }
    {
        const char *t = "O que voce quer fazer?";
        int tw = gfx_text_w(t, 5);
        gfx_text(g, (1920 - tw) / 2, 200, t, 5, KC_TXT);
    }

    {
        int cardW = 780, cardH = 560, gap = 72, top = 290;
        int total = cardW * 2 + gap;
        int x0 = (1920 - total) / 2;
        draw_choose_card(g, x0, top, cardW, cardH, g_choose.sel == 0,
                         "KAOS", "CINE", KC_ACCENT,
                         "Filmes, series e TV ao vivo",
                         "Filmes", "Series", "TV ao vivo", 1);
        draw_choose_card(g, x0 + cardW + gap, top, cardW, cardH, g_choose.sel == 1,
                         "PS4 Cast", "", KC_CAST_BLUE,
                         "Receba videos do celular ou PC",
                         "Cast", "DLNA", "Rede local", 0);
    }

    {
        UiHint h[3];
        h[0].b = UI_LEFTRIGHT; h[0].label = "Escolher";
        h[1].b = UI_CROSS;     h[1].label = "Abrir";
        h[2].b = UI_OPTIONS;   h[2].label = "Sair do aplicativo";
        ui_hints(g, 960, 980, h, 3, 2, KC_MUT, 1);
    }

    if (g_choose.confirmExit) {
        int w = 620, h = 230;
        int x = (1920 - w) / 2, y = (1080 - h) / 2;
        gfx_round_a(g, 0, 0, 1920, 1080, 0, KC_BG, 140);
        gfx_round_a(g, x, y, w, h, 16, KC_CARD, 255);
        gfx_rect(g, x, y, w, 2, KC_LINE);
        gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
        gfx_rect(g, x, y, 2, h, KC_LINE);
        gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
        {
            const char *t = "Sair do aplicativo?";
            int tw = gfx_text_w(t, 4);
            gfx_text(g, x + (w - tw) / 2, y + 54, t, 4, KC_TXT);
        }
        {
            UiHint h[2];
            h[0].b = UI_CROSS;  h[0].label = "Sim";
            h[1].b = UI_CIRCLE; h[1].label = "Nao";
            ui_hints(g, x + w / 2, y + 150, h, 2, 2, KC_MUT, 1);
        }
    }
}

/* ---------- cast menu ---------- */
static struct {
    int active;
    int sel;
} g_castMenu;

void kc_cast_menu_show(void) { g_castMenu.active = 1; g_castMenu.sel = 0; }
int kc_cast_menu_active(void) { return g_castMenu.active; }

int kc_cast_menu_input(uint32_t pressed) {
    if (!g_castMenu.active) return 0;
    if (pressed & ORBIS_PAD_BUTTON_UP)   { g_castMenu.sel = 0; return 0; }
    if (pressed & ORBIS_PAD_BUTTON_DOWN) { g_castMenu.sel = 1; return 0; }
    if (pressed & (ORBIS_PAD_BUTTON_CIRCLE | ORBIS_PAD_BUTTON_OPTIONS)) { g_castMenu.active = 0; return 0; }
    if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        int s = g_castMenu.sel;
        g_castMenu.active = 0;
        return s == 0 ? 1 : 2;
    }
    return 0;
}

void kc_cast_menu_draw(Gfx *g) {
    if (!g || !g_castMenu.active) return;
    {
        int w = 560, h = 230;
        int x = (1920 - w) / 2, y = (1080 - h) / 2;
        gfx_round_a(g, 0, 0, 1920, 1080, 0, KC_BG, 120);
        gfx_round_a(g, x, y, w, h, 16, KC_CARD, 255);
        gfx_rect(g, x, y, w, 2, KC_LINE);
        gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
        gfx_rect(g, x, y, 2, h, KC_LINE);
        gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
        gfx_text(g, x + 36, y + 30, "PS4 Cast", 4, KC_CAST_TXT);
        for (int i = 0; i < 2; i++) {
            const char *label = i == 0 ? "Voltar ao seletor" : "Sair do aplicativo";
            int iy = y + 86 + i * 58;
            if (g_castMenu.sel == i)
                gfx_round_a(g, x + 24, iy - 8, w - 48, 44, 8, KC_CAST_BLUE, 255);
            gfx_text(g, x + 44, iy + 2, label, 3, g_castMenu.sel == i ? KC_INK : KC_MUT);
        }
    }
}

/* ---------- cinema stubs (Tasks 9-14) ---------- */
void kc_ui_init(void) { g_castMenu.active = 0; kc_choose_reset(); }
void kc_ui_enter(void) { /* Task 9 */ }
void kc_ui_show_live(void) { /* Task 10 */ }
void kc_ui_tick(uint64_t nowUs) { (void)nowUs; }

void kc_ui_input(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act) {
    (void)held; (void)nowUs;
    if (!act) return;
    act->kind = KC_ACT_NONE;
    act->url[0] = '\0';
    act->chan = -1;
    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
        act->kind = KC_ACT_TO_CHOOSE;
    }
}

void kc_ui_draw(Gfx *g, uint64_t nowUs) {
    (void)nowUs;
    if (!g) return;
    gfx_clear(g, KC_BG);
    gfx_text(g, 356, 42, "KAOSCINE", 5, KC_TXT);
    gfx_text(g, 356, 100, "Carregando shell...", 3, KC_MUT);
}

void kc_hud_draw(Gfx *g, int origin, uint64_t nowUs) { (void)g; (void)origin; (void)nowUs; }
void kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs) { (void)g; (void)status; (void)nowUs; }
