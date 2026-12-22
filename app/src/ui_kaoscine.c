#include "ui_kaoscine.h"
#include "kc_theme.h"
#include "ime.h"
#include "ui.h"
#include "wallclock.h"
#include "kc_core.h"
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


/* ---------- cinema shell (Task 9; tabs content in Tasks 10-14) ---------- */

#define KC_SIDE_W      300
#define KC_HEAD_X      356
#define KC_HEAD_Y      42
#define KC_HEAD_R      56
#define KC_GRID_TOP    176
#define KC_GRID_COLS   5
#define KC_GRID_ROWS   2
#define KC_POSTER_W    232
#define KC_POSTER_H    348
#define KC_POSTER_GAP_X 30
#define KC_POSTER_GAP_Y 22
#define KC_SIDE_ITEM_H 62
#define KC_SIDE_NAV_Y  176
#define KC_HINTS_Y     1032

typedef enum {
    KC_TAB_MOVIES = 0,
    KC_TAB_SERIES,
    KC_TAB_LIVE,
    KC_TAB_SEARCH,
    KC_TAB_ADDONS,
    KC_TAB_COUNT
} KcTab;

typedef enum {
    KC_VIEW_ROOT = 0,
    KC_VIEW_DETAILS,
    KC_VIEW_STREAMS
} KcView;

static struct {
    KcTab tab;
    int focus;      /* 0 content, 1 sidebar */
    int sideSel;    /* 0..5 (5 = PS4 Cast) */
    KcView view;
    int confirmExit;
} g_c;

static const char *TAB_NAMES[KC_TAB_COUNT] = {
    "Filmes", "Series", "TV ao Vivo", "Buscar", "Addons"
};

static void __attribute__((unused)) kc_text_shadow(Gfx *g, int x, int y, const char *s, int sc, GfxColor c) {
    gfx_text(g, x + 2, y + 2, s, sc, KC_INK);
    gfx_text(g, x, y, s, sc, c);
}

static void kc_text_center(Gfx *g, int cx, int y, const char *s, int sc, GfxColor c) {
    int w = gfx_text_w(s, sc);
    gfx_text(g, cx - w / 2, y, s, sc, c);
}

static void __attribute__((unused)) kc_clip(char *dst, int cap, int maxW, int sc) {
    int n;
    if (!dst || cap <= 0) return;
    dst[cap - 1] = '\0';
    if (gfx_text_w(dst, sc) <= maxW) return;
    n = (int)strlen(dst);
    while (n > 0) {
        char tmp[256];
        int k = n;
        if (k > (int)sizeof(tmp) - 3) k = (int)sizeof(tmp) - 3;
        memcpy(tmp, dst, (size_t)k);
        tmp[k] = '.';
        tmp[k + 1] = '.';
        tmp[k + 2] = '\0';
        if (gfx_text_w(tmp, sc) <= maxW || k == 1) {
            size_t room = (size_t)cap - 1;
            size_t need = (size_t)k + 2;
            if (need > room) need = room;
            if (need >= 2) {
                memcpy(dst, tmp, need - 2);
                dst[need - 2] = '.';
                dst[need - 1] = '.';
                dst[need] = '\0';
            } else {
                dst[0] = '\0';
            }
            return;
        }
        n--;
    }
}

static void __attribute__((unused)) kc_fmt_time(double sec, char *out, int cap) {
    int s, h, m;
    if (!out || cap <= 0) return;
    if (sec < 0) sec = 0;
    s = (int)(sec + 0.5);
    h = s / 3600;
    m = (s / 60) % 60;
    s %= 60;
    if (h > 0) snprintf(out, (size_t)cap, "%d:%02d:%02d", h, m, s);
    else snprintf(out, (size_t)cap, "%d:%02d", m, s);
}

static void kc_panel(Gfx *g, int x, int y, int w, int h, int r, GfxColor c) {
    gfx_round_a(g, x, y, w, h, r, c, 255);
}

static void kc_tab_enter(KcTab tab) {
    (void)tab;
    /* Tasks 10-14 fill per-tab state. */
}

static void kc_input_tab(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act) {
    (void)pressed; (void)held; (void)nowUs; (void)act;
    /* Tasks 10-14 handle per-tab input. */
}

static void kc_draw_icon(Gfx *g, int tab, int x, int y, GfxColor c) {
    /* 24x24 icons */
    switch (tab) {
        case KC_TAB_MOVIES:
            gfx_rect(g, x + 2, y + 4, 20, 14, c);
            gfx_rect(g, x + 4, y + 6, 16, 10, KC_SIDE);
            gfx_rect(g, x + 2, y + 5, 2, 2, c); gfx_rect(g, x + 2, y + 9, 2, 2, c);
            gfx_rect(g, x + 2, y + 13, 2, 2, c); gfx_rect(g, x + 20, y + 5, 2, 2, c);
            gfx_rect(g, x + 20, y + 9, 2, 2, c); gfx_rect(g, x + 20, y + 13, 2, 2, c);
            break;
        case KC_TAB_SERIES:
            gfx_rect(g, x + 2, y + 4, 20, 14, c);
            gfx_rect(g, x + 4, y + 6, 16, 10, KC_SIDE);
            gfx_rect(g, x + 4, y + 17, 16, 2, c);
            break;
        case KC_TAB_LIVE:
            gfx_rect(g, x + 2, y + 4, 20, 13, c);
            gfx_rect(g, x + 4, y + 6, 16, 9, KC_SIDE);
            gfx_rect(g, x + 10, y + 17, 4, 2, c);
            gfx_rect(g, x + 7, y + 19, 10, 2, c);
            break;
        case KC_TAB_SEARCH:
            gfx_round_a(g, x + 8, y + 9, 11, 11, 5, c, 255);
            gfx_round_a(g, x + 10, y + 11, 7, 7, 3, KC_SIDE, 255);
            gfx_rect(g, x + 15, y + 15, 7, 3, c);
            break;
        case KC_TAB_ADDONS:
            gfx_rect(g, x + 2, y + 4, 8, 8, c);
            gfx_rect(g, x + 14, y + 4, 8, 8, c);
            gfx_rect(g, x + 2, y + 14, 8, 8, c);
            gfx_rect(g, x + 17, y + 14, 2, 8, c);
            gfx_rect(g, x + 14, y + 17, 8, 2, c);
            break;
        default:
            break;
    }
}

static void kc_draw_cast_icon(Gfx *g, int x, int y, GfxColor c) {
    gfx_rect(g, x + 2, y + 4, 14, 10, c);
    gfx_rect(g, x + 4, y + 6, 10, 6, KC_SIDE);
    gfx_circle_a(g, x + 18, y + 17, 2, c, 255);
    gfx_rect(g, x + 12, y + 16, 2, 4, c);
    gfx_rect(g, x + 9, y + 18, 2, 2, c);
}

static void draw_sidebar(Gfx *g) {
    int i;
    char clock[8];
    int64_t utc = wallclock_utc();

    gfx_rect(g, 0, 0, KC_SIDE_W, 1080, KC_SIDE);
    gfx_rect(g, KC_SIDE_W - 1, 0, 1, 1080, KC_LINE);

    /* wordmark */
    gfx_text_tr(g, 30, 54, "KAOS", 4, KC_TXT, 2);
    gfx_text_tr(g, 30 + gfx_text_tr_w("KAOS", 4, 2) + 4, 54, "CINE", 4, KC_ACCENT, 2);
    gfx_text_tr(g, 32, 96, "CINEMA", 1, KC_DIM, 6);

    for (i = 0; i < KC_TAB_COUNT; i++) {
        int y = KC_SIDE_NAV_Y + i * KC_SIDE_ITEM_H;
        int active = (g_c.tab == (KcTab)i);
        int focused = (g_c.focus == 1 && g_c.sideSel == i);
        GfxColor tc = active ? KC_TXT : KC_MUT;
        GfxColor ic = active ? KC_ACCENT2 : KC_MUT;
        if (active) {
            gfx_rect(g, 0, y, KC_SIDE_W - 1, KC_SIDE_ITEM_H - 6, KC_CARD);
            gfx_rect(g, 0, y, 6, KC_SIDE_ITEM_H - 6, KC_ACCENT);
        }
        if (focused) {
            gfx_rect(g, 10, y, KC_SIDE_W - 22, 2, KC_ACCENT);
            gfx_rect(g, 10, y + KC_SIDE_ITEM_H - 8, KC_SIDE_W - 22, 2, KC_ACCENT);
            gfx_rect(g, 10, y, 2, KC_SIDE_ITEM_H - 6, KC_ACCENT);
            gfx_rect(g, KC_SIDE_W - 14, y, 2, KC_SIDE_ITEM_H - 6, KC_ACCENT);
        }
        kc_draw_icon(g, i, 28, y + 18, ic);
        gfx_text(g, 72, y + 18, TAB_NAMES[i], 3, tc);
    }

    /* footer */
    gfx_rect(g, 20, 980, KC_SIDE_W - 40, 1, KC_LINE);
    if (utc == 0) snprintf(clock, sizeof(clock), "--:--");
    else wallclock_hhmm(utc + (int64_t)wallclock_offset(), clock, (int)sizeof(clock));
    gfx_text(g, 30, 1008, clock, 2, KC_DIM);

    {
        int y = 938;
        int focused = (g_c.focus == 1 && g_c.sideSel == 5);
        GfxColor c = focused ? KC_TXT : KC_MUT;
        if (focused) {
            gfx_rect(g, 10, y, KC_SIDE_W - 22, 2, KC_CAST_BLUE);
            gfx_rect(g, 10, y + 38, KC_SIDE_W - 22, 2, KC_CAST_BLUE);
            gfx_rect(g, 10, y, 2, 40, KC_CAST_BLUE);
            gfx_rect(g, KC_SIDE_W - 14, y, 2, 40, KC_CAST_BLUE);
        }
        kc_draw_cast_icon(g, 28, y + 8, focused ? KC_CAST_BLUE : KC_MUT);
        gfx_text(g, 72, y + 10, "PS4 Cast", 2, c);
    }
}

static void draw_header(Gfx *g) {
    const char *title = TAB_NAMES[g_c.tab];
    gfx_text(g, KC_HEAD_X, KC_HEAD_Y, title, 5, KC_TXT);
    gfx_text(g, KC_HEAD_X, KC_HEAD_Y + 54, "KaosCine", 2, KC_MUT);
}

static void draw_placeholder(Gfx *g, const char *msg) {
    int w = 900, h = 220;
    int x = KC_HEAD_X + ((1920 - KC_HEAD_X - 56) - w) / 2;
    int y = 360;
    kc_panel(g, x, y, w, h, 16, KC_CARD);
    gfx_rect(g, x, y, w, 2, KC_LINE);
    gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
    gfx_rect(g, x, y, 2, h, KC_LINE);
    gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
    kc_text_center(g, x + w / 2, y + 72, msg, 4, KC_TXT);
    kc_text_center(g, x + w / 2, y + 130, "Em breve nesta versao", 2, KC_MUT);
}

static void draw_hints(Gfx *g) {
    UiHint h[5];
    int n = 0;
    if (g_c.focus == 1) {
        h[n].b = UI_CROSS;  h[n++].label = "Abrir";
        h[n].b = UI_CIRCLE; h[n++].label = "Voltar";
        h[n].b = UI_UPDOWN; h[n++].label = "Navegar";
    } else {
        h[n].b = UI_CROSS;      h[n++].label = "Abrir";
        h[n].b = UI_CIRCLE;     h[n++].label = "Voltar";
        h[n].b = UI_L1;         h[n++].label = "Aba";
        h[n].b = UI_R1;         h[n++].label = "Aba";
        h[n].b = UI_LEFTRIGHT;  h[n++].label = "Mover";
    }
    ui_hints(g, 1920 - 56, KC_HINTS_Y, h, n, 2, KC_MUT, 2);
}

static void draw_confirm_exit(Gfx *g) {
    int w = 620, h = 230;
    int x = (1920 - w) / 2, y = (1080 - h) / 2;
    UiHint btns[2];
    gfx_round_a(g, 0, 0, 1920, 1080, 0, KC_BG, 140);
    kc_panel(g, x, y, w, h, 16, KC_CARD);
    gfx_rect(g, x, y, w, 2, KC_LINE);
    gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
    gfx_rect(g, x, y, 2, h, KC_LINE);
    gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
    kc_text_center(g, x + w / 2, y + 54, "Sair do aplicativo?", 4, KC_TXT);
    btns[0].b = UI_CROSS;  btns[0].label = "Sim";
    btns[1].b = UI_CIRCLE; btns[1].label = "Nao";
    ui_hints(g, x + w / 2, y + 150, btns, 2, 2, KC_MUT, 1);
}

static void kc_draw_root(Gfx *g) {
    switch (g_c.tab) {
        case KC_TAB_MOVIES:
            draw_placeholder(g, "Filmes");
            break;
        case KC_TAB_SERIES:
            draw_placeholder(g, "Series");
            break;
        case KC_TAB_LIVE:
            draw_placeholder(g, "TV ao Vivo");
            break;
        case KC_TAB_SEARCH:
            draw_placeholder(g, "Buscar");
            break;
        case KC_TAB_ADDONS:
            draw_placeholder(g, "Addons");
            break;
        default:
            break;
    }
}

void kc_ui_init(void) {
    memset(&g_c, 0, sizeof(g_c));
    g_c.tab = KC_TAB_MOVIES;
    g_c.focus = 0;
    g_c.sideSel = 0;
    g_c.view = KC_VIEW_ROOT;
    g_c.confirmExit = 0;
    g_castMenu.active = 0;
    kc_choose_reset();
}

void kc_ui_enter(void) {
    g_c.tab = KC_TAB_MOVIES;
    g_c.sideSel = 0;
    g_c.focus = 0;
    g_c.view = KC_VIEW_ROOT;
    g_c.confirmExit = 0;
    kc_tab_enter(g_c.tab);
}

void kc_ui_show_live(void) {
    g_c.tab = KC_TAB_LIVE;
    g_c.sideSel = 2;
    g_c.focus = 0;
    g_c.view = KC_VIEW_ROOT;
    g_c.confirmExit = 0;
    kc_tab_enter(g_c.tab);
}

void kc_ui_tick(uint64_t nowUs) {
    (void)nowUs;
}

void kc_ui_input(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act) {
    (void)held;
    if (!act) return;
    act->kind = KC_ACT_NONE;
    act->url[0] = '\0';
    act->chan = -1;

    if (ime_active()) {
        ime_input(pressed, held, nowUs);
        return;
    }

    if (g_c.confirmExit) {
        if (pressed & ORBIS_PAD_BUTTON_CROSS) { act->kind = KC_ACT_EXIT; return; }
        if (pressed & ORBIS_PAD_BUTTON_CIRCLE) { g_c.confirmExit = 0; return; }
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_OPTIONS) {
        g_c.confirmExit = 1;
        return;
    }

    if (g_c.focus == 1) {
        if (pressed & ORBIS_PAD_BUTTON_UP) {
            g_c.sideSel = (g_c.sideSel + 6 - 1) % 6;
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_DOWN) {
            g_c.sideSel = (g_c.sideSel + 1) % 6;
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            if (g_c.sideSel == 5) {
                act->kind = KC_ACT_TO_CAST;
            } else {
                g_c.tab = (KcTab)g_c.sideSel;
                g_c.sideSel = (int)g_c.tab;
                g_c.focus = 0;
                g_c.view = KC_VIEW_ROOT;
                kc_tab_enter(g_c.tab);
            }
            return;
        }
        if ((pressed & ORBIS_PAD_BUTTON_RIGHT) || (pressed & ORBIS_PAD_BUTTON_CIRCLE)) {
            g_c.focus = 0;
            return;
        }
        return;
    }

    /* content focus */
    if ((pressed & ORBIS_PAD_BUTTON_L1) || (pressed & ORBIS_PAD_BUTTON_R1)) {
        int dir = (pressed & ORBIS_PAD_BUTTON_R1) ? 1 : -1;
        g_c.tab = (KcTab)((g_c.tab + KC_TAB_COUNT + dir) % KC_TAB_COUNT);
        g_c.sideSel = (int)g_c.tab;
        g_c.view = KC_VIEW_ROOT;
        kc_tab_enter(g_c.tab);
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
        if (g_c.view != KC_VIEW_ROOT) {
            g_c.view = KC_VIEW_ROOT; /* Task 12 refines per-view back */
            return;
        }
        act->kind = KC_ACT_TO_CHOOSE;
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_LEFT) {
        if (g_c.view == KC_VIEW_ROOT) {
            /* Tasks 10/11 refine edge rules; safe default: go sidebar from root. */
            if (g_c.tab == KC_TAB_ADDONS || g_c.tab == KC_TAB_SEARCH ||
                g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES || g_c.tab == KC_TAB_LIVE) {
                g_c.focus = 1;
                g_c.sideSel = (int)g_c.tab;
                return;
            }
        }
    }

    kc_input_tab(pressed, held, nowUs, act);
}

void kc_ui_draw(Gfx *g, uint64_t nowUs) {
    (void)nowUs;
    if (!g) return;
    gfx_clear(g, KC_BG);

    draw_sidebar(g);
    draw_header(g);

    if (g_c.view == KC_VIEW_ROOT) kc_draw_root(g);
    else kc_draw_root(g); /* Tasks 12+ draw details/streams */

    draw_hints(g);
    if (ime_active()) ime_draw(g, nowUs);
    if (g_c.confirmExit) draw_confirm_exit(g);
}

void kc_hud_draw(Gfx *g, int origin, uint64_t nowUs) { (void)g; (void)origin; (void)nowUs; }
void kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs) { (void)g; (void)status; (void)nowUs; }
