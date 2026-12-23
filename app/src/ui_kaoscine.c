#include "trace.h"
#include "ui_kaoscine.h"
#include "kc_theme.h"
#include "ime.h"
#include "ui.h"
#include "wallclock.h"
#include "kc_core.h"
#include "kc_json.h"
#include "kc_addons.h"
#include "posters.h"
#include "kc_library.h"
#include "httpd.h"
#include "httpd_channels.h"
#include "epg.h"
#include "logo.h"
#include "player.h"
#include <orbis/Pad.h>

#include <string.h>
#include <stdio.h>
#include <stdlib.h>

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
    KC_TAB_LIBRARY,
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
    int sideSel;    /* 0..KC_TAB_COUNT (KC_TAB_COUNT = PS4 Cast) */
    KcView view;
    int confirmExit;

    /* TV */
    int tvInChannels;
    int tvRailSel;
    int tvSel;
    int tvScroll;

    /* Catalog grid (Movies/Series/Live addon catalog) */
    kc_catalog_ref_t refs[32];
    int nrefs;
    int refSel;
    int catScroll;  /* TV category list scroll */
    int catFocus;   /* TV: 1=category list, 0=item grid */
    int batch; /* 0-based page index */
    int loading;
    int catalogBatch;
    kc_meta_t metas[KC_MAX_METAS];
    int nmetas;
    int col;
    int row;
    int scrollRow;
    char err[160];

    /* library */
    int libSel;
    int libScroll;

    /* toast */
    char toast[128];
    uint64_t toastUntilUs;
} g_c;

static char g_searchQuery[128];
static kc_meta_t g_searchResults[KC_MAX_METAS];
static kc_meta_t g_searchTmp[KC_MAX_METAS];
static int g_nsearch = 0;
static int g_searchCol = 0, g_searchRow = 0, g_searchScrollRow = 0;
static int g_searchLoading = 0;
static int g_searchBatch = 0;
static int g_searchNAddons = 0;
static int g_searchFailed = 0;
static char g_searchErr[160];
static int g_searchKb = 0;

static int g_addonSel = 0;      /* 0 = add line, 1..n = addon */
static int g_addonScroll = 0;
static int g_addonConfirm = -1;
static int g_addonAdding = 0;
static int g_addonPending = -1;
static char g_addonErr[160];

static int kc_addon_preset_available(char *urlOut, int cap) {
    int n = kc_private_preset_count();
    int i;
    for (i = 0; i < n; i++) {
        if (kc_private_preset_installed(i)) continue;
        if (kc_private_preset_manifest(i, urlOut, cap) == 0) return 1;
    }
    return 0;
}


static kc_meta_detail_t g_detail, g_detailTmp;
static int g_detailLoading, g_detailBatch;
static char g_detailErr[160];
static int g_seasons[64], g_nseasons, g_season;
static int g_epSel, g_epScroll;
static kc_stream_t g_streams[KC_MAX_STREAMS], g_streamTmp[KC_MAX_STREAMS];
static int g_nstreams, g_streamSel, g_streamScroll, g_streamLoading, g_streamBatch;
static int g_streamIgnored, g_streamFailed, g_streamNAddons;
static char g_streamErr[160], g_streamLabel[200], g_streamId[KC_ID_MAX], g_streamType[16];
static char g_streamContentId[KC_ID_MAX], g_streamVideoId[KC_ID_MAX], g_streamPoster[KC_URL_MAX];
static char g_playTitle[200];
static int g_libSel = 0, g_libScroll = 0;
static int g_playFromLibrary = 0;
static int g_nextPrompt = 0;
static int g_refreshBatch = 0;
static int g_refreshPending = 0;
static int g_refreshFailed = 0;
static char g_refreshType[16];
static char g_refreshStreamId[KC_ID_MAX];
static char g_refreshContentId[KC_ID_MAX];
static char g_refreshVideoId[KC_ID_MAX];
static char g_refreshName[200];
static char g_refreshPoster[KC_URL_MAX];
static int g_refreshReady = 0;
static KcAction g_refreshAction;
static char g_pendingSeriesId[KC_ID_MAX];
static char g_pendingSeriesName[200];
static char g_pendingSeriesPoster[KC_URL_MAX];
static char g_pendingVideoId[KC_ID_MAX];
static char g_nextVideoId[KC_ID_MAX];
static char g_nextLabel[220];


static const char *TAB_NAMES[KC_TAB_COUNT] = {
    "Filmes", "Series", "TV ao Vivo", "Buscar", "Biblioteca", "Addons"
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

static void kc_toast(const char *msg, uint64_t nowUs) {
    if (!msg) return;
    snprintf(g_c.toast, sizeof(g_c.toast), "%s", msg);
    g_c.toastUntilUs = nowUs + 3000000ULL;
}

static int kc_tv_visible_rows(void) {
    /* reserve room for EPG strip when guide loaded */
    int top = 246;
    int bottom = epg_loaded() ? (1080 - 86 - 118 - 10) : (1080 - 86);
    int rowH = 84;
    int rows = (bottom - top) / rowH;
    if (rows < 3) rows = 3;
    return rows;
}

static void kc_tv_clamp_scroll(void) {
    int n = httpd_chan_filter_count();
    int rows = kc_tv_visible_rows();
    if (n <= 0) { g_c.tvSel = 0; g_c.tvScroll = 0; return; }
    if (g_c.tvSel < 0) g_c.tvSel = 0;
    if (g_c.tvSel >= n) g_c.tvSel = n - 1;
    if (g_c.tvScroll > g_c.tvSel) g_c.tvScroll = g_c.tvSel;
    if (g_c.tvScroll < g_c.tvSel - rows + 1) g_c.tvScroll = g_c.tvSel - rows + 1;
    if (g_c.tvScroll < 0) g_c.tvScroll = 0;
    if (g_c.tvScroll > n - rows) g_c.tvScroll = n - rows;
    if (g_c.tvScroll < 0) g_c.tvScroll = 0;
}

static const char *kc_tab_type(KcTab tab) {
    if (tab == KC_TAB_LIVE) return "tv";
    return (tab == KC_TAB_SERIES) ? "series" : "movie";
}

static void kc_grid_reset(void) {
    g_c.nmetas = 0;
    g_c.col = 0;
    g_c.row = 0;
    g_c.scrollRow = 0;
    g_c.err[0] = '\0';
    g_c.catalogBatch = 0;
}

#define KC_TV_CAT_X        KC_HEAD_X
#define KC_TV_CAT_Y        176
#define KC_TV_CAT_W        360
#define KC_TV_CAT_ROW_H    52
#define KC_TV_CAT_ROWS     15
#define KC_TV_GRID_X       (KC_HEAD_X + 390)
#define KC_TV_GRID_TOP     176
#define KC_TV_GRID_COLS    4
#define KC_TV_GRID_ROWS    2
#define KC_TV_POSTER_W     200
#define KC_TV_POSTER_H     300
#define KC_TV_POSTER_GAP_X 24
#define KC_TV_POSTER_GAP_Y 20

static void kc_tv_cat_clamp_scroll(void) {
    int rows = KC_TV_CAT_ROWS;
    int n = g_c.nrefs;
    if (n <= 0) { g_c.refSel = 0; g_c.catScroll = 0; return; }
    if (g_c.refSel < 0) g_c.refSel = 0;
    if (g_c.refSel >= n) g_c.refSel = n - 1;
    if (g_c.catScroll > g_c.refSel) g_c.catScroll = g_c.refSel;
    if (g_c.catScroll < g_c.refSel - rows + 1) g_c.catScroll = g_c.refSel - rows + 1;
    if (g_c.catScroll < 0) g_c.catScroll = 0;
    if (g_c.catScroll > n - rows) g_c.catScroll = n - rows;
    if (g_c.catScroll < 0) g_c.catScroll = 0;
}

static void kc_load_catalog(uint64_t nowUs) {
    const kc_catalog_ref_t *r;
    (void)nowUs;
    if (g_c.nrefs <= 0 || g_c.refSel < 0 || g_c.refSel >= g_c.nrefs) {
        g_c.loading = 0;
        return;
    }
    r = &g_c.refs[g_c.refSel];
    g_c.loading = 1;
    g_c.err[0] = '\0';
    trace_mark("kc catalog load tab=%d ref=%d/%d type=%s id=%s addon=%d", (int)g_c.tab, g_c.refSel, g_c.nrefs, r->type, r->id, r->addonIdx);
    g_c.catalogBatch = kc_request_catalog(r->addonIdx, r->type, r->id, "", g_c.batch * 100);
    if (g_c.catalogBatch <= 0) {
        g_c.loading = 0;
        snprintf(g_c.err, sizeof(g_c.err), "Falha ao pedir catalogo");
        trace_mark("kc catalog load enqueue fail");
    }
}

static void kc_tv_select_category(int newSel, uint64_t nowUs) {
    if (g_c.nrefs <= 0) return;
    if (newSel < 0) newSel = 0;
    if (newSel >= g_c.nrefs) newSel = g_c.nrefs - 1;
    if (newSel == g_c.refSel && g_c.catalogBatch != 0) return;
    g_c.refSel = newSel;
    g_c.batch = 0;
    kc_grid_reset();
    kc_tv_cat_clamp_scroll();
    kc_load_catalog(nowUs);
}

static void kc_catalog_enter(KcTab tab, uint64_t nowUs) {
    const char *type = kc_tab_type(tab);
    g_c.nrefs = kc_catalog_refs(type, g_c.refs, 32);
    g_c.refSel = 0;
    g_c.batch = 0;
    g_c.loading = 0;
    kc_grid_reset();
    if (g_c.nrefs > 0) {
        kc_load_catalog(nowUs);
    } else if (tab == KC_TAB_LIVE) {
        snprintf(g_c.err, sizeof(g_c.err), "Nenhum addon com TV/canais. Adicione um addon na aba Addons.");
    }
}

static void kc_search_run(void) {
    int idxs[KC_MAX_ADDONS];
    int n = kc_addons_search_capable(idxs, KC_MAX_ADDONS);
    g_searchNAddons = n;
    g_nsearch = 0;
    g_searchCol = g_searchRow = g_searchScrollRow = 0;
    g_searchFailed = 0;
    g_searchErr[0] = '\0';
    g_searchBatch = 0;
    g_searchLoading = 0;
    if (n == 0) {
        snprintf(g_searchErr, sizeof(g_searchErr), "Nenhum addon ativo tem catalogo de busca. Adicione um addon na aba Addons.");
        return;
    }
    g_searchBatch = kc_request_search(g_searchQuery, idxs, n);
    g_searchLoading = (g_searchBatch > 0);
    if (!g_searchBatch) snprintf(g_searchErr, sizeof(g_searchErr), "Addons offline ou sem manifest");
}

void kc_ui_start_search(void) {
    ime_open("Buscar", g_searchQuery, 64);
    g_searchKb = 1;
}

static void kc_tab_enter(KcTab tab) {
    if (tab == KC_TAB_MOVIES || tab == KC_TAB_SERIES || tab == KC_TAB_LIVE) {
        kc_catalog_enter(tab, 0);
        if (tab == KC_TAB_LIVE) {
            g_c.catScroll = 0;
            g_c.catFocus = (g_c.nrefs > 0) ? 1 : 0;
            if (g_c.nrefs <= 0) {
                /* no addon TV catalog: keep old iptv/freetv screen */
                int rc = httpd_chan_rail_count();
                if (g_c.tvRailSel < 0) g_c.tvRailSel = 0;
                if (rc > 0 && g_c.tvRailSel >= rc) g_c.tvRailSel = rc - 1;
                if (rc > 0) httpd_chan_rail_select(g_c.tvRailSel);
                if (httpd_chan_count() == 0) g_c.tvInChannels = 0;
                g_c.tvSel = 0;
                g_c.tvScroll = 0;
                kc_tv_clamp_scroll();
            }
        }
        return;
    }
    if (tab == KC_TAB_SEARCH) {
        g_searchErr[0] = '\0';
        /* keep query/results */
        return;
    }
    if (tab == KC_TAB_LIBRARY) {
        g_libSel = 0; g_libScroll = 0;
        kc_lib_load();
        return;
    }
    if (tab == KC_TAB_ADDONS) {
        g_addonSel = 0;
        g_addonScroll = 0;
        g_addonConfirm = -1;
        g_addonErr[0] = '\0';
        return;
    }
}


static void kc_input_live(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    /* Legacy free-IPTV path disabled. TV works only via addon catalogs/streams. */
    (void)nowUs; (void)act;
    if (pressed & ORBIS_PAD_BUTTON_LEFT) {
        g_c.focus = 1;
        g_c.sideSel = (int)g_c.tab;
    }
}

static void kc_tv_draw_grid(Gfx *g, const kc_meta_t *metas, int n, int col, int row, int scrollRow, int focused) {
    int startRow, endRow, i, x;
    if (!g || !metas || n <= 0) return;
    x = KC_TV_GRID_X;
    startRow = scrollRow;
    endRow = startRow + KC_TV_GRID_ROWS;
    for (i = 0; i < n; i++) {
        int r = i / KC_TV_GRID_COLS;
        int c = i % KC_TV_GRID_COLS;
        int px, py, isFocused;
        char line[180];
        const kc_meta_t *m;
        if (r < startRow || r >= endRow) continue;
        m = &metas[i];
        px = x + c * (KC_TV_POSTER_W + KC_TV_POSTER_GAP_X);
        py = KC_TV_GRID_TOP + (r - startRow) * (KC_TV_POSTER_H + KC_TV_POSTER_GAP_Y + 30);
        isFocused = (focused && g_c.focus == 0 && r == row && c == col);
        if (isFocused) {
            gfx_rect(g, px - 4, py - 4, KC_TV_POSTER_W + 8, 4, KC_ACCENT);
            gfx_rect(g, px - 4, py + KC_TV_POSTER_H, KC_TV_POSTER_W + 8, 4, KC_ACCENT);
            gfx_rect(g, px - 4, py - 4, 4, KC_TV_POSTER_H + 8, KC_ACCENT);
            gfx_rect(g, px + KC_TV_POSTER_W, py - 4, 4, KC_TV_POSTER_H + 8, KC_ACCENT);
        }
        kc_panel(g, px, py, KC_TV_POSTER_W, KC_TV_POSTER_H, 8, KC_CARD_HI);
        if (m->poster[0]) {
            poster_request(m->poster);
            poster_draw(g, px, py, KC_TV_POSTER_W, KC_TV_POSTER_H, m->poster);
        }
        snprintf(line, sizeof(line), "%s", m->name[0] ? m->name : m->id);
        kc_clip(line, (int)sizeof(line), KC_TV_POSTER_W - 8, 2);
        gfx_text(g, px, py + KC_TV_POSTER_H + 8, line, 2, isFocused ? KC_TXT : KC_MUT);
    }
}

static void kc_draw_tv_catalog(Gfx *g, uint64_t nowUs) {
    int x = KC_TV_CAT_X;
    int y = KC_TV_CAT_Y;
    int catFocused = (g_c.focus == 0 && g_c.catFocus);
    int gridFocused = (g_c.focus == 0 && !g_c.catFocus);
    char page[64];
    (void)nowUs;

    kc_tv_cat_clamp_scroll();

    gfx_text(g, x, 130, "Categorias", 3, catFocused ? KC_TXT : KC_MUT);
    for (int i = 0; i < KC_TV_CAT_ROWS && (g_c.catScroll + i) < g_c.nrefs; i++) {
        int idx = g_c.catScroll + i;
        int rowY = y + i * KC_TV_CAT_ROW_H;
        const kc_catalog_ref_t *r = &g_c.refs[idx];
        char name[120];
        int selected = (idx == g_c.refSel);
        int focused = (catFocused && selected);
        snprintf(name, sizeof(name), "%s", r->name[0] ? r->name : r->id);
        kc_clip(name, (int)sizeof(name), KC_TV_CAT_W - 36, 2);

        if (focused) {
            kc_panel(g, x, rowY, KC_TV_CAT_W, KC_TV_CAT_ROW_H - 6, 8, KC_ACCENT);
            gfx_text(g, x + 16, rowY + 12, name, 2, KC_TXT);
        } else if (selected) {
            kc_panel(g, x, rowY, KC_TV_CAT_W, KC_TV_CAT_ROW_H - 6, 8, KC_CARD_HI);
            gfx_rect(g, x, rowY + 6, 4, KC_TV_CAT_ROW_H - 18, KC_ACCENT);
            gfx_text(g, x + 16, rowY + 12, name, 2, KC_TXT);
        } else {
            gfx_text(g, x + 16, rowY + 12, name, 2, KC_MUT);
        }
    }

    /* divider */
    gfx_rect(g, KC_TV_GRID_X - 22, 120, 2, 860, KC_LINE);

    if (g_c.nrefs > 0 && g_c.refSel >= 0 && g_c.refSel < g_c.nrefs) {
        const kc_catalog_ref_t *r = &g_c.refs[g_c.refSel];
        char cname[120];
        snprintf(cname, sizeof(cname), "%s", r->name[0] ? r->name : r->id);
        kc_clip(cname, (int)sizeof(cname), 560, 3);
        gfx_text(g, KC_TV_GRID_X, 126, cname, 3, KC_TXT);
    }
    snprintf(page, sizeof(page), "Pagina %d", g_c.batch + 1);
    gfx_text(g, 1920 - 56 - gfx_text_w(page, 2), 132, page, 2, KC_ACCENT2);

    if (g_c.loading) {
        kc_text_center(g, KC_TV_GRID_X + (1920 - KC_TV_GRID_X - 56) / 2, 520, "Carregando...", 4, KC_TXT);
        return;
    }
    if (g_c.err[0]) {
        kc_text_center(g, KC_TV_GRID_X + (1920 - KC_TV_GRID_X - 56) / 2, 500, g_c.err, 3, KC_MUT);
        return;
    }
    if (g_c.nmetas <= 0) {
        kc_text_center(g, KC_TV_GRID_X + (1920 - KC_TV_GRID_X - 56) / 2, 500, "Nenhum item neste catalogo", 3, KC_MUT);
        return;
    }
    kc_tv_draw_grid(g, g_c.metas, g_c.nmetas, g_c.col, g_c.row, g_c.scrollRow, gridFocused);
}

static void kc_build_seasons(void) {
    int i, j;
    g_nseasons = 0;
    g_season = 0;
    g_epSel = 0;
    g_epScroll = 0;
    for (i = 0; i < g_detail.nvideos && g_nseasons < (int)(sizeof(g_seasons)/sizeof(g_seasons[0])); i++) {
        int s = g_detail.videos[i].season;
        int pos = g_nseasons;
        if (s <= 0) s = 1;
        for (j = 0; j < g_nseasons; j++) {
            if (g_seasons[j] == s) { pos = -1; break; }
            if (g_seasons[j] > s) { pos = j; break; }
        }
        if (pos < 0) continue;
        for (j = g_nseasons; j > pos; j--) g_seasons[j] = g_seasons[j - 1];
        g_seasons[pos] = s;
        g_nseasons++;
    }
    /* fallback: if videos exist but no season parsed, group as season 1 */
    if (g_nseasons == 0 && g_detail.nvideos > 0) {
        g_seasons[0] = 1; g_nseasons = 1;
    }
}

static int kc_season_eps(int *out, int max) {
    int n = 0, i;
    int want;
    if (g_nseasons <= 0 || g_season < 0 || g_season >= g_nseasons) return 0;
    want = g_seasons[g_season];
    for (i = 0; i < g_detail.nvideos && n < max; i++) {
        int s = g_detail.videos[i].season;
        if (s <= 0) s = 1;
        if (s == want) out[n++] = i;
    }
    return n;
}

static void kc_set_play_title(const char *title) {
    snprintf(g_playTitle, sizeof(g_playTitle), "%s", (title && title[0]) ? title : "Reproduzindo");
}

void kc_ui_note_play(const char *title) { kc_set_play_title(title); }



static void kc_clear_stream_refresh(void) {
    g_refreshBatch = 0;
    g_refreshPending = 0;
    g_refreshFailed = 0;
    g_refreshReady = 0;
    g_refreshType[0] = '\0';
    g_refreshStreamId[0] = '\0';
    g_refreshContentId[0] = '\0';
    g_refreshVideoId[0] = '\0';
    g_refreshName[0] = '\0';
    g_refreshPoster[0] = '\0';
    memset(&g_refreshAction, 0, sizeof(g_refreshAction));
}

void kc_ui_clear_stream_refresh(void) { kc_clear_stream_refresh(); }
int kc_ui_stream_refresh_pending(void) { return g_refreshPending ? 1 : 0; }
int kc_ui_stream_refresh_failed(void) { return g_refreshFailed ? 1 : 0; }

int kc_ui_take_refreshed_play(KcAction *act) {
    if (!act || !g_refreshReady) return 0;
    *act = g_refreshAction;
    kc_clear_stream_refresh();
    return 1;
}

int kc_ui_start_stream_refresh(const char *contentType, const char *streamId,
                               const char *contentId, const char *contentName,
                               const char *poster, const char *videoId) {
    int idxs[KC_MAX_ADDONS];
    int n;
    const char *type = (contentType && contentType[0]) ? contentType : "tv";
    if (!streamId || !streamId[0]) return 0;
    kc_clear_stream_refresh();
    snprintf(g_refreshType, sizeof(g_refreshType), "%s", type);
    snprintf(g_refreshStreamId, sizeof(g_refreshStreamId), "%s", streamId);
    snprintf(g_refreshContentId, sizeof(g_refreshContentId), "%s", contentId ? contentId : "");
    snprintf(g_refreshVideoId, sizeof(g_refreshVideoId), "%s", videoId ? videoId : "");
    snprintf(g_refreshName, sizeof(g_refreshName), "%s", contentName ? contentName : "");
    snprintf(g_refreshPoster, sizeof(g_refreshPoster), "%s", poster ? poster : "");
    n = kc_addons_stream_capable(type, streamId, idxs, KC_MAX_ADDONS);
    if (n <= 0) { g_refreshFailed = 1; return 0; }
    g_refreshBatch = kc_request_streams(type, streamId, idxs, n);
    g_refreshPending = (g_refreshBatch > 0) ? 1 : 0;
    g_refreshFailed = g_refreshPending ? 0 : 1;
    trace_mark("kc refresh stream req type=%s id=%s n=%d batch=%d", type, streamId, n, g_refreshBatch);
    return g_refreshPending;
}

static void kc_open_streams(const char *id, const char *label, uint64_t nowUs) {
    int idxs[KC_MAX_ADDONS];
    int n = 0;
    (void)nowUs;
    g_c.view = KC_VIEW_STREAMS;
    g_nstreams = 0;
    g_streamSel = 0;
    g_streamScroll = 0;
    g_streamIgnored = 0;
    g_streamFailed = 0;
    g_streamErr[0] = '\0';
    g_streamBatch = 0;
    g_streamLoading = 0;
    kc_clear_stream_refresh();
    snprintf(g_streamLabel, sizeof(g_streamLabel), "%s", label ? label : "");
    snprintf(g_streamId, sizeof(g_streamId), "%s", id ? id : "");
    snprintf(g_streamContentId, sizeof(g_streamContentId), "%s", g_detail.meta.id[0] ? g_detail.meta.id : g_pendingSeriesId);
    snprintf(g_streamVideoId, sizeof(g_streamVideoId), "%s", (strcmp(g_detail.meta.type, "series") == 0 || g_c.tab == KC_TAB_SERIES || g_pendingSeriesId[0]) ? (id ? id : "") : "");
    snprintf(g_streamPoster, sizeof(g_streamPoster), "%s", g_detail.meta.poster[0] ? g_detail.meta.poster : g_pendingSeriesPoster);
    if (g_detail.meta.type[0]) snprintf(g_streamType, sizeof(g_streamType), "%s", g_detail.meta.type);
    else if (g_pendingSeriesId[0]) snprintf(g_streamType, sizeof(g_streamType), "series");
    else if (g_c.tab == KC_TAB_LIVE) snprintf(g_streamType, sizeof(g_streamType), "tv");
    else snprintf(g_streamType, sizeof(g_streamType), "%s", (g_c.tab == KC_TAB_SERIES) ? "series" : "movie");
    n = kc_addons_stream_capable(g_streamType, g_streamId, idxs, KC_MAX_ADDONS);
    g_streamNAddons = n;
    if (n == 0) {
        snprintf(g_streamErr, sizeof(g_streamErr), "Nenhum addon ativo oferece streams para este titulo");
        return;
    }
    g_streamBatch = kc_request_streams(g_streamType, g_streamId, idxs, n);
    g_streamLoading = (g_streamBatch > 0);
    if (g_streamBatch <= 0) snprintf(g_streamErr, sizeof(g_streamErr), "Addon offline ou sem manifest");
}

void kc_ui_open_next_episode_streams(uint64_t nowUs) {
    kc_meta_t m;
    char vid[KC_ID_MAX];
    char label[220];
    if (!g_nextVideoId[0]) return;
    snprintf(vid, sizeof(vid), "%s", g_nextVideoId);
    snprintf(label, sizeof(label), "%s", g_nextLabel[0] ? g_nextLabel : "Proximo episodio");
    if (strcmp(g_detail.meta.type, "series") != 0 || strcmp(g_detail.meta.id, g_pendingSeriesId) != 0) {
        memset(&m, 0, sizeof(m));
        snprintf(m.type, sizeof(m.type), "series");
        snprintf(m.id, sizeof(m.id), "%s", g_pendingSeriesId);
        snprintf(m.name, sizeof(m.name), "%s", g_pendingSeriesName[0] ? g_pendingSeriesName : g_pendingSeriesId);
        snprintf(m.poster, sizeof(m.poster), "%s", g_pendingSeriesPoster);
        memset(&g_detail, 0, sizeof(g_detail));
        g_detail.meta = m;
        g_nseasons = 0; g_season = 0; g_epSel = 0; g_epScroll = 0;
    }
    snprintf(g_pendingVideoId, sizeof(g_pendingVideoId), "%s", vid);
    g_nextPrompt = 0;
    kc_open_streams(vid, label, nowUs);
}

static void kc_ui_open_details(const kc_meta_t *m, uint64_t nowUs) {
    int idxs[KC_MAX_ADDONS];
    int seen[KC_MAX_ADDONS];
    int n = 0, i;
    int preferred = -1;
    (void)nowUs;
    memset(&g_detail, 0, sizeof(g_detail));
    g_detail.meta = *m;
    g_c.view = KC_VIEW_DETAILS;
    g_detailLoading = 0;
    g_detailBatch = 0;
    g_detailErr[0] = '\0';
    g_nseasons = 0; g_season = 0; g_epSel = 0; g_epScroll = 0;
    for (i = 0; i < KC_MAX_ADDONS; i++) seen[i] = 0;

    /* Prefer the addon that produced this catalog item. */
    if ((g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES || g_c.tab == KC_TAB_LIVE) &&
        g_c.nrefs > 0 && g_c.refSel >= 0 && g_c.refSel < g_c.nrefs) {
        preferred = g_c.refs[g_c.refSel].addonIdx;
    }

    if (preferred >= 0) { idxs[n++] = preferred; seen[preferred] = 1; }

    /* Addons that declare meta for this type+id (idPrefix aware). */
    {
        int tmp[KC_MAX_ADDONS];
        int tn = kc_addons_meta_capable(m->type, m->id, tmp, KC_MAX_ADDONS);
        for (i = 0; i < tn && n < KC_MAX_ADDONS; i++) {
            int ai = tmp[i];
            if (ai < 0 || ai >= KC_MAX_ADDONS || seen[ai]) continue;
            idxs[n++] = ai; seen[ai] = 1;
        }
    }
    /* Fallback: first addon that declares meta (legacy). */
    if (n == 0) {
        int ai = kc_addon_for_resource("meta", m->type, m->id);
        if (ai >= 0 && !seen[ai]) { idxs[n++] = ai; seen[ai] = 1; }
    }
    /* Last fallback: any addon that declares meta for type, even if idPrefix didn't match. */
    if (n == 0) {
        for (i = 0; i < kc_addon_count() && n < KC_MAX_ADDONS; i++) {
            const kc_manifest_t *man = kc_addon_manifest(i);
            const kc_addon_t *ad = kc_addon_at(i);
            if (!ad || !ad->enabled || !man) continue;
            if (kc_manifest_has(man, "meta", m->type, "")) { idxs[n++] = i; seen[i] = 1; }
        }
    }

    if (n > 0) {
        g_detailBatch = kc_request_meta_multi(m->type, m->id, idxs, n);
        g_detailLoading = (g_detailBatch > 0);
        trace_mark("kc meta req id=%s type=%s addons=%d batch=%d pref=%d", m->id, m->type, n, g_detailBatch, preferred);
    } else {
        snprintf(g_detailErr, sizeof(g_detailErr), "Nenhum addon com meta para este titulo");
        trace_mark("kc meta no addon id=%s type=%s", m->id, m->type);
    }
}


static void kc_input_catalog(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    (void)act;
    if (g_c.nrefs > 0) {
        if (pressed & ORBIS_PAD_BUTTON_L2) {
            kc_tv_select_category((g_c.refSel + g_c.nrefs - 1) % g_c.nrefs, nowUs);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_R2) {
            kc_tv_select_category((g_c.refSel + 1) % g_c.nrefs, nowUs);
            return;
        }
        if (g_c.tab != KC_TAB_LIVE && (pressed & ORBIS_PAD_BUTTON_SQUARE)) {
            kc_tv_select_category((g_c.refSel + 1) % g_c.nrefs, nowUs);
            return;
        }
    }

    /* TV layout A: left category list, right item grid */
    if (g_c.tab == KC_TAB_LIVE && g_c.nrefs > 0) {
        int cols = KC_TV_GRID_COLS;
        int rowsVis = KC_TV_GRID_ROWS;
        if (g_c.catFocus) {
            if (pressed & ORBIS_PAD_BUTTON_UP) {
                if (g_c.refSel > 0) kc_tv_select_category(g_c.refSel - 1, nowUs);
                return;
            }
            if (pressed & ORBIS_PAD_BUTTON_DOWN) {
                if (g_c.refSel + 1 < g_c.nrefs) kc_tv_select_category(g_c.refSel + 1, nowUs);
                return;
            }
            if ((pressed & ORBIS_PAD_BUTTON_RIGHT) || (pressed & ORBIS_PAD_BUTTON_CROSS)) {
                g_c.catFocus = 0;
                return;
            }
            if (pressed & ORBIS_PAD_BUTTON_LEFT) {
                g_c.focus = 1;
                g_c.sideSel = (int)g_c.tab;
                return;
            }
            if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
                if (g_c.nmetas >= 100) { g_c.batch++; kc_grid_reset(); kc_load_catalog(nowUs); }
                return;
            }
            return;
        }

        if (g_c.nmetas <= 0) {
            if (pressed & ORBIS_PAD_BUTTON_LEFT) { g_c.catFocus = 1; return; }
            if ((pressed & ORBIS_PAD_BUTTON_TRIANGLE) && g_c.batch > 0) {
                g_c.batch--; kc_grid_reset(); kc_load_catalog(nowUs);
            }
            return;
        }

        if (pressed & ORBIS_PAD_BUTTON_LEFT) {
            if (g_c.col == 0) { g_c.catFocus = 1; return; }
            kc_grid_move(&g_c.col, &g_c.row, -1, 0, cols, g_c.nmetas);
            g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, rowsVis);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_RIGHT) {
            kc_grid_move(&g_c.col, &g_c.row, 1, 0, cols, g_c.nmetas);
            g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, rowsVis);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_UP) {
            if (g_c.row == 0 && g_c.batch > 0) {
                g_c.batch--; kc_grid_reset(); kc_load_catalog(nowUs); return;
            }
            kc_grid_move(&g_c.col, &g_c.row, 0, -1, cols, g_c.nmetas);
            g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, rowsVis);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_DOWN) {
            int maxRow = (g_c.nmetas - 1) / cols;
            if (g_c.row >= maxRow && g_c.nmetas >= 100) {
                g_c.batch++; kc_grid_reset(); kc_load_catalog(nowUs); return;
            }
            kc_grid_move(&g_c.col, &g_c.row, 0, 1, cols, g_c.nmetas);
            g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, rowsVis);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
            if (g_c.nmetas >= 100) { g_c.batch++; kc_grid_reset(); kc_load_catalog(nowUs); }
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            int idx = g_c.row * cols + g_c.col;
            if (idx >= 0 && idx < g_c.nmetas) kc_ui_open_details(&g_c.metas[idx], nowUs);
            return;
        }
        return;
    }

    if (g_c.nmetas <= 0) {
        if (pressed & ORBIS_PAD_BUTTON_LEFT) {
            g_c.focus = 1;
            g_c.sideSel = (int)g_c.tab;
        }
        if ((pressed & ORBIS_PAD_BUTTON_TRIANGLE) && g_c.batch > 0) {
            g_c.batch--;
            kc_grid_reset();
            kc_load_catalog(nowUs);
        }
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_LEFT) {
        if (g_c.col == 0) { g_c.focus = 1; g_c.sideSel = (int)g_c.tab; return; }
        kc_grid_move(&g_c.col, &g_c.row, -1, 0, KC_GRID_COLS, g_c.nmetas);
        g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, KC_GRID_ROWS);
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_RIGHT) {
        kc_grid_move(&g_c.col, &g_c.row, 1, 0, KC_GRID_COLS, g_c.nmetas);
        g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, KC_GRID_ROWS);
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_UP) {
        if (g_c.row == 0 && g_c.batch > 0) {
            g_c.batch--;
            kc_grid_reset();
            kc_load_catalog(nowUs);
            return;
        }
        kc_grid_move(&g_c.col, &g_c.row, 0, -1, KC_GRID_COLS, g_c.nmetas);
        g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, KC_GRID_ROWS);
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_DOWN) {
        {
            int maxRow = (g_c.nmetas - 1) / KC_GRID_COLS;
            if (g_c.row >= maxRow && g_c.nmetas >= 100) {
                g_c.batch++;
                kc_grid_reset();
                kc_load_catalog(nowUs);
                return;
            }
        }
        kc_grid_move(&g_c.col, &g_c.row, 0, 1, KC_GRID_COLS, g_c.nmetas);
        g_c.scrollRow = kc_grid_window(g_c.row, g_c.scrollRow, KC_GRID_ROWS);
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
        /* next page */
        if (g_c.nmetas >= 100) {
            g_c.batch++;
            kc_grid_reset();
            kc_load_catalog(nowUs);
        }
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        int idx = g_c.row * KC_GRID_COLS + g_c.col;
        if (idx >= 0 && idx < g_c.nmetas) kc_ui_open_details(&g_c.metas[idx], nowUs);
        return;
    }
}

static void kc_view_back(void) {
    if (g_c.view == KC_VIEW_STREAMS) {
        g_c.view = KC_VIEW_DETAILS;
        return;
    }
    if (g_c.view == KC_VIEW_DETAILS) {
        g_c.view = KC_VIEW_ROOT;
        return;
    }
    g_c.view = KC_VIEW_ROOT;
}

static void kc_input_details(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    int isSeries = (strcmp(g_detail.meta.type, "series") == 0);
    (void)act;
    if (!isSeries) {
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            kc_open_streams(g_detail.meta.id, g_detail.meta.name[0] ? g_detail.meta.name : g_detail.meta.id, nowUs);
        }
        return;
    }
    if (g_nseasons <= 0) {
        /* No episode list from addon meta. Don't guess seasons/episodes. */
        if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
            /* reload meta */
            kc_ui_open_details(&g_detail.meta, nowUs);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            /* fallback: request streams for series title/id */
            kc_open_streams(g_detail.meta.id, g_detail.meta.name[0] ? g_detail.meta.name : g_detail.meta.id, nowUs);
        }
        return;
    }

    if ((pressed & ORBIS_PAD_BUTTON_LEFT) || (pressed & ORBIS_PAD_BUTTON_L1)) {
        g_season = (g_season + g_nseasons - 1) % g_nseasons;
        g_epSel = 0; g_epScroll = 0;
        return;
    }
    if ((pressed & ORBIS_PAD_BUTTON_RIGHT) || (pressed & ORBIS_PAD_BUTTON_R1)) {
        g_season = (g_season + 1) % g_nseasons;
        g_epSel = 0; g_epScroll = 0;
        return;
    }

    {
        int eps[KC_MAX_VIDEOS];
        int n = kc_season_eps(eps, KC_MAX_VIDEOS);
        if (n <= 0) return;
        if (pressed & ORBIS_PAD_BUTTON_UP) {
            g_epSel = (g_epSel + n - 1) % n;
        } else if (pressed & ORBIS_PAD_BUTTON_DOWN) {
            g_epSel = (g_epSel + 1) % n;
        } else if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            const kc_video_t *v = &g_detail.videos[eps[g_epSel]];
            char id[KC_ID_MAX];
            char label[220];
            const char *vid = v->id;
            int vs = v->season > 0 ? v->season : ((g_season >= 0 && g_season < g_nseasons && g_seasons[g_season] > 0) ? g_seasons[g_season] : 1);
            int ve = v->episode > 0 ? v->episode : (g_epSel + 1);
            if (!vid || !vid[0]) {
                if (kc_episode_id(g_detail.meta.id, vs, ve, id, (int)sizeof(id)) == 0) vid = id;
                else vid = g_detail.meta.id;
            }
            snprintf(label, sizeof(label), "%s  T%dE%d", g_detail.meta.name[0] ? g_detail.meta.name : g_detail.meta.id, vs, ve);
            kc_open_streams(vid, label, nowUs);
            return;
        } else {
            return;
        }
        if (g_epScroll > g_epSel) g_epScroll = g_epSel;
        if (g_epSel >= g_epScroll + 7) g_epScroll = g_epSel - 6;
        if (g_epScroll < 0) g_epScroll = 0;
    }
}

static void kc_input_streams(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    (void)nowUs;
    if (g_nstreams <= 0) return;
    if (pressed & ORBIS_PAD_BUTTON_UP) {
        g_streamSel = (g_streamSel + g_nstreams - 1) % g_nstreams;
    } else if (pressed & ORBIS_PAD_BUTTON_DOWN) {
        g_streamSel = (g_streamSel + 1) % g_nstreams;
    } else if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        const kc_stream_t *st = &g_streams[g_streamSel];
        char spec[KC_SPEC_MAX];
        const char *q;
        size_t n;
        int ishls;
        const kc_continue_t *saved;
        act->kind = KC_ACT_PLAY_CINEMA;
        spec[0] = '\0';
        snprintf(spec, sizeof(spec), "%s", st->url);
        if (st->headers[0]) snprintf(spec + strlen(spec), sizeof(spec) - strlen(spec), "|%s", st->headers);
        q = strchr(st->url, '?'); n = q ? (size_t)(q - st->url) : strlen(st->url);
        ishls = (n >= 5 && strncmp(st->url + n - 5, ".m3u8", 5) == 0) ||
                (n >= 4 && strncmp(st->url + n - 4, ".m3u", 4) == 0) ||
                (strstr(st->url, ".m3u8") != NULL) || (strstr(st->url, ".m3u?") != NULL);
        if (ishls && !strstr(spec, "Type=hls") && !strstr(spec, "type=hls"))
            snprintf(spec + strlen(spec), sizeof(spec) - strlen(spec), "%sType=hls", strchr(spec, '|') ? "&" : "|");
        snprintf(act->spec, sizeof(act->spec), "%s", spec);
        snprintf(act->title, sizeof(act->title), "%s", g_streamLabel[0] ? g_streamLabel : (g_detail.meta.name[0] ? g_detail.meta.name : "Reproduzindo"));
        snprintf(act->contentType, sizeof(act->contentType), "%s", g_streamType);
        snprintf(act->contentId, sizeof(act->contentId), "%s", g_streamContentId[0] ? g_streamContentId : g_detail.meta.id);
        snprintf(act->videoId, sizeof(act->videoId), "%s", g_streamVideoId);
        snprintf(act->contentName, sizeof(act->contentName), "%s", g_detail.meta.name[0] ? g_detail.meta.name : act->title);
        snprintf(act->poster, sizeof(act->poster), "%s", g_streamPoster);
        kc_lib_save_progress(act->contentType, act->contentId, act->videoId, act->contentName, act->poster, act->spec, 0, 0);
        saved = kc_lib_find(act->contentType, act->contentId, act->videoId);
        act->resumeSec = (saved && saved->posSec > 10) ? (double)saved->posSec : 0.0;
        act->returnToDetails = (strcmp(act->contentType, "series") == 0 && g_playFromLibrary) ? 1 : 0;
        trace_mark("kc play type=%s id=%s vid=%s hls=%d hdr=%d fromLib=%d", act->contentType, act->contentId, act->videoId, ishls, st->headers[0]?1:0, act->returnToDetails);
        return;
    } else {
        return;
    }
    if (g_streamScroll > g_streamSel) g_streamScroll = g_streamSel;
    if (g_streamSel >= g_streamScroll + 7) g_streamScroll = g_streamSel - 6;
    if (g_streamScroll < 0) g_streamScroll = 0;
}

static int kc_grid_nav(uint32_t pressed, int count, int *col, int *row, int *scrollRow);

static void kc_input_search(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    (void)act;
    if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
        kc_ui_start_search();
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_SQUARE) {
        g_searchQuery[0] = '\0';
        g_nsearch = 0;
        g_searchErr[0] = '\0';
        g_searchLoading = 0;
        g_searchBatch = 0;
        g_searchCol = g_searchRow = g_searchScrollRow = 0;
        return;
    }

    if (g_nsearch > 0) {
        if (pressed & ORBIS_PAD_BUTTON_LEFT && g_searchCol == 0) {
            g_c.focus = 1; g_c.sideSel = (int)g_c.tab;
            return;
        }
        if (kc_grid_nav(pressed, g_nsearch, &g_searchCol, &g_searchRow, &g_searchScrollRow)) return;
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            int idx = g_searchRow * KC_GRID_COLS + g_searchCol;
            if (idx >= 0 && idx < g_nsearch) kc_ui_open_details(&g_searchResults[idx], nowUs);
            return;
        }
    } else {
        if (pressed & ORBIS_PAD_BUTTON_CROSS) { kc_ui_start_search(); return; }
        if (pressed & ORBIS_PAD_BUTTON_LEFT) { g_c.focus = 1; g_c.sideSel = (int)g_c.tab; return; }
    }
}

static void kc_input_addons(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    int n = kc_addon_count();
    (void)act;
    if (g_addonConfirm >= 0) {
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            kc_addon_t snap;
            const kc_addon_t *a = kc_addon_at(g_addonConfirm);
            if (a) {
                snap = *a;
                kc_addon_remove(g_addonConfirm);
                kc_toast("Addon removido", nowUs);
                (void)snap;
            }
            g_addonConfirm = -1;
            if (g_addonSel > n) g_addonSel = n; /* n changed after remove */
            if (g_addonSel < 0) g_addonSel = 0;
        } else if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
            g_addonConfirm = -1;
        }
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_UP) {
        if (g_addonSel > 0) g_addonSel--;
    } else if (pressed & ORBIS_PAD_BUTTON_DOWN) {
        if (g_addonSel < n) g_addonSel++;
    } else if (pressed & ORBIS_PAD_BUTTON_LEFT) {
        g_c.focus = 1; g_c.sideSel = (int)g_c.tab;
        return;
    } else if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        if (g_addonSel == 0) {
            char presetUrl[KC_URL_MAX];
            if (kc_addon_preset_available(presetUrl, (int)sizeof(presetUrl))) {
                int rc = kc_addon_add(presetUrl);
                g_addonErr[0] = '\0';
                if (rc == 0) {
                    int cnt = kc_addon_count();
                    int k;
                    g_addonPending = -1;
                    for (k = 0; k < cnt; k++) {
                        const kc_addon_t *a = kc_addon_at(k);
                        if (a && strcmp(a->url, presetUrl) == 0) { g_addonPending = k; break; }
                    }
                    kc_toast("Instalando addon...", nowUs);
                } else if (rc == -2) {
                    snprintf(g_addonErr, sizeof(g_addonErr), "Addon ja adicionado ou limite de 16 addons atingido");
                } else {
                    snprintf(g_addonErr, sizeof(g_addonErr), "Falha ao instalar addon incluido");
                }
                return;
            }
            ime_open("URL do manifest", "https://", KC_URL_MAX - 1);
            g_addonAdding = 1;
            g_addonErr[0] = '\0';
            return;
        } else {
            int idx = g_addonSel - 1;
            if (idx >= 0 && idx < n) g_addonConfirm = idx;
            return;
        }
    } else if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
        int idx = g_addonSel - 1;
        if (idx >= 0 && idx < n) {
            kc_addon_t before;
            const kc_addon_t *a = kc_addon_at(idx);
            if (a) {
                before = *a;
                kc_addon_toggle(idx);
                kc_toast(before.enabled ? "Addon desativado" : "Addon ativado", nowUs);
            }
        }
        return;
    } else if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
        act->kind = KC_ACT_TO_CHOOSE;
        return;
    }

    /* keep selection in range */
    if (g_addonSel > n) g_addonSel = n;
    if (g_addonSel < 0) g_addonSel = 0;
    if (g_addonSel <= 0) g_addonScroll = 0;
    else {
        int idx = g_addonSel - 1;
        if (idx < g_addonScroll) g_addonScroll = idx;
        if (idx >= g_addonScroll + 6) g_addonScroll = idx - 5;
        if (g_addonScroll < 0) g_addonScroll = 0;
    }
}

static void kc_draw_library(Gfx *g, uint64_t nowUs);
static void kc_input_library(uint32_t pressed, uint64_t nowUs, KcAction *act);

static void kc_input_tab(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act) {
    (void)held;
    if (g_c.view == KC_VIEW_DETAILS) { kc_input_details(pressed, nowUs, act); return; }
    if (g_c.view == KC_VIEW_STREAMS) { kc_input_streams(pressed, nowUs, act); return; }
    if (g_c.tab == KC_TAB_LIVE) {
        if (g_c.nrefs > 0) kc_input_catalog(pressed, nowUs, act);
        else kc_input_live(pressed, nowUs, act);
        return;
    }
    if (g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES) { kc_input_catalog(pressed, nowUs, act); return; }
    if (g_c.tab == KC_TAB_SEARCH) { kc_input_search(pressed, nowUs, act); return; }
    if (g_c.tab == KC_TAB_LIBRARY) { kc_input_library(pressed, nowUs, act); return; }
    if (g_c.tab == KC_TAB_ADDONS) { kc_input_addons(pressed, nowUs, act); return; }
    (void)pressed; (void)nowUs; (void)act;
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
        case KC_TAB_LIBRARY:
            gfx_rect(g, x + 4, y + 3, 16, 18, c);
            gfx_rect(g, x + 7, y + 6, 10, 2, KC_SIDE);
            gfx_rect(g, x + 7, y + 10, 10, 2, KC_SIDE);
            gfx_rect(g, x + 7, y + 14, 7, 2, KC_SIDE);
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

static void kc_draw_lib_row(Gfx *g, int x, int y, int w, int h, int focused, const kc_continue_t *e) {
    char line[240];
    char sub[120];
    int pct = 0;
    const char *when = "";
    if (focused) { kc_panel(g, x, y, w, h, 10, KC_CARD_HI); gfx_rect(g, x, y, 6, h, KC_ACCENT); }
    else kc_panel(g, x, y, w, h, 10, KC_CARD);
    if (!e) return;
    snprintf(line, sizeof(line), "%s", e->name[0] ? e->name : e->id);
    kc_clip(line, (int)sizeof(line), w - 260, 3);
    gfx_text(g, x + 24, y + 14, line, 3, KC_TXT);
    if (e->durSec > 0) pct = (e->posSec * 100) / e->durSec;
    if (pct < 0) pct = 0; if (pct > 100) pct = 100;
    snprintf(sub, sizeof(sub), "%d%%  %d:%02d", pct, e->posSec / 60, e->posSec % 60);
    gfx_text(g, x + 24, y + 54, sub, 2, KC_MUT);
    when = (e->type[0] && strcmp(e->type, "series") == 0) ? "Serie" : "Filme";
    gfx_text(g, x + w - gfx_text_w(when, 2) - 24, y + 18, when, 2, KC_DIM);
    gfx_rect(g, x + 24, y + h - 16, w - 48, 4, KC_LINE);
    if (pct > 0) gfx_rect(g, x + 24, y + h - 16, ((w - 48) * pct) / 100, 4, KC_ACCENT);
}

static void kc_draw_library(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = 132;
    int w = 1508;
    int rowH = 96;
    int shown = 7;
    int n = kc_lib_count();
    int i;
    (void)nowUs;
    gfx_text(g, x, y, "Continuar assistindo", 4, KC_TXT);
    gfx_text(g, x, y + 48, "Progresso e ultima fonte salvos no PS4", 2, KC_MUT);
    if (n <= 0) {
        kc_panel(g, x + 120, 360, 1000, 220, 16, KC_CARD);
        gfx_text(g, x + 170, 430, "Nada salvo ainda", 3, KC_TXT);
        gfx_text(g, x + 170, 500, "Abra um filme/serie e assista um pouco", 2, KC_MUT);
        return;
    }
    if (g_libSel >= n) g_libSel = n - 1;
    if (g_libSel < 0) g_libSel = 0;
    if (g_libScroll > g_libSel) g_libScroll = g_libSel;
    if (g_libSel >= g_libScroll + shown) g_libScroll = g_libSel - shown + 1;
    if (g_libScroll < 0) g_libScroll = 0;
    for (i = 0; i < shown && (g_libScroll + i) < n; i++) {
        const kc_continue_t *e = kc_lib_get(g_libScroll + i);
        int idx = g_libScroll + i;
        kc_draw_lib_row(g, x, 240 + i * (rowH + 10), w, rowH, idx == g_libSel, e);
    }
    if (n > shown) {
        char sc[64]; snprintf(sc, sizeof(sc), "%d/%d", g_libSel + 1, n);
        gfx_text(g, x + w - gfx_text_w(sc, 2), y + 48, sc, 2, KC_MUT);
    }
}

static void kc_input_library(uint32_t pressed, uint64_t nowUs, KcAction *act) {
    int n = kc_lib_count();
    (void)nowUs;
    if (pressed & ORBIS_PAD_BUTTON_LEFT) { g_c.focus = 1; g_c.sideSel = (int)g_c.tab; return; }
    if (n <= 0) return;
    if (g_libSel >= n) g_libSel = n - 1;
    if (pressed & ORBIS_PAD_BUTTON_UP) {
        g_libSel = (g_libSel + n - 1) % n;
    } else if (pressed & ORBIS_PAD_BUTTON_DOWN) {
        g_libSel = (g_libSel + 1) % n;
    } else if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
        const kc_continue_t *e = kc_lib_get(g_libSel);
        if (e) { kc_lib_remove(e->type, e->id, e->videoId); if (g_libSel >= kc_lib_count() && g_libSel > 0) g_libSel--; }
        return;
    } else if (pressed & ORBIS_PAD_BUTTON_SQUARE) {
        const kc_continue_t *e = kc_lib_get(g_libSel);
        if (!e) return;
        if (strcmp(e->type, "series") == 0) {
            act->kind = KC_ACT_TO_CHOOSE; /* marker: open series details via main */
            snprintf(act->contentType, sizeof(act->contentType), "series_details");
            snprintf(act->contentId, sizeof(act->contentId), "%s", e->id);
            snprintf(act->videoId, sizeof(act->videoId), "%s", e->videoId);
            snprintf(act->contentName, sizeof(act->contentName), "%s", e->name);
            snprintf(act->poster, sizeof(act->poster), "%s", e->poster);
            return;
        }
    } else if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        const kc_continue_t *e = kc_lib_get(g_libSel);
        if (!e) return;
        act->kind = KC_ACT_PLAY_CINEMA;
        snprintf(act->spec, sizeof(act->spec), "%s", e->spec);
        snprintf(act->title, sizeof(act->title), "%s", e->name[0] ? e->name : "Continuar");
        snprintf(act->contentType, sizeof(act->contentType), "%s", e->type);
        snprintf(act->contentId, sizeof(act->contentId), "%s", e->id);
        snprintf(act->videoId, sizeof(act->videoId), "%s", e->videoId);
        snprintf(act->contentName, sizeof(act->contentName), "%s", e->name);
        snprintf(act->poster, sizeof(act->poster), "%s", e->poster);
        act->resumeSec = (e->posSec > 10) ? (double)e->posSec : 0.0;
        act->returnToDetails = (strcmp(e->type, "series") == 0) ? 1 : 0;
        return;
    } else {
        return;
    }
    if (g_libScroll > g_libSel) g_libScroll = g_libSel;
    if (g_libSel >= g_libScroll + 7) g_libScroll = g_libSel - 6;
    if (g_libScroll < 0) g_libScroll = 0;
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
        int focused = (g_c.focus == 1 && g_c.sideSel == KC_TAB_COUNT);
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

static void draw_hints(Gfx *g) {
    UiHint h[6];
    int n = 0;
    if (g_c.view == KC_VIEW_DETAILS) {
        h[n].b = UI_CROSS; h[n++].label = "Assistir";
        h[n].b = UI_CIRCLE; h[n++].label = "Voltar";
        if (strcmp(g_detail.meta.type, "series") == 0 && g_nseasons > 0) { h[n].b = UI_LEFTRIGHT; h[n++].label = "Temporada"; }
    } else if (g_c.view == KC_VIEW_STREAMS) {
        h[n].b = UI_CROSS; h[n++].label = "Reproduzir";
        h[n].b = UI_CIRCLE; h[n++].label = "Voltar";
        h[n].b = UI_UPDOWN; h[n++].label = "Streams";
    } else if (g_c.focus == 1) {
        h[n].b = UI_CROSS;  h[n++].label = "Abrir";
        h[n].b = UI_CIRCLE; h[n++].label = "Voltar";
        h[n].b = UI_UPDOWN; h[n++].label = "Navegar";
    } else if (g_c.tab == KC_TAB_LIVE && g_c.nrefs > 0) {
        if (g_c.catFocus) {
            h[n].b = UI_CROSS;    h[n++].label = "Canais";
            h[n].b = UI_UPDOWN;   h[n++].label = "Categoria";
        } else {
            h[n].b = UI_CROSS;    h[n++].label = "Abrir";
            h[n].b = UI_UPDOWN;   h[n++].label = "Navegar";
        }
        h[n].b = UI_LEFTRIGHT; h[n++].label = "Categorias/Canais";
        h[n].b = UI_TRIANGLE;  h[n++].label = "Prox. pagina";
        h[n].b = UI_L2;        h[n++].label = "Categoria";
        h[n].b = UI_R2;        h[n++].label = "Categoria";
        h[n].b = UI_CIRCLE;    h[n++].label = "Voltar";
    } else if (g_c.tab == KC_TAB_LIVE) {
        h[n].b = UI_CIRCLE;     h[n++].label = "Voltar";
        h[n].b = UI_L1;         h[n++].label = "Aba";
        h[n].b = UI_R1;         h[n++].label = "Aba";
    } else if (g_c.tab == KC_TAB_LIBRARY) {
        h[n].b = UI_CROSS;  h[n++].label = "Continuar";
        h[n].b = UI_SQUARE; h[n++].label = "Detalhes serie";
        h[n].b = UI_TRIANGLE; h[n++].label = "Remover";
        h[n].b = UI_CIRCLE; h[n++].label = "Voltar";
        h[n].b = UI_L1;     h[n++].label = "Aba";
        h[n].b = UI_R1;     h[n++].label = "Aba";
    } else if (g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES) {
        h[n].b = UI_CROSS;      h[n++].label = "Detalhes";
        h[n].b = UI_SQUARE;     h[n++].label = "Catalogo";
        h[n].b = UI_TRIANGLE;   h[n++].label = "Buscar";
        h[n].b = UI_CIRCLE;     h[n++].label = "Voltar";
        h[n].b = UI_L1;         h[n++].label = "Aba";
        h[n].b = UI_R1;         h[n++].label = "Aba";
    } else if (g_c.tab == KC_TAB_SEARCH) {
        if (g_nsearch > 0) h[n].b = UI_CROSS, h[n++].label = "Abrir";
        else h[n].b = UI_CROSS, h[n++].label = "Digitar";
        h[n].b = UI_TRIANGLE; h[n++].label = "Digitar";
        h[n].b = UI_SQUARE;   h[n++].label = "Limpar";
        h[n].b = UI_CIRCLE;   h[n++].label = "Voltar";
    } else if (g_c.tab == KC_TAB_LIBRARY) {
        h[n].b = UI_CROSS;    h[n++].label = "Continuar";
        h[n].b = UI_TRIANGLE; h[n++].label = "Remover";
        h[n].b = UI_CIRCLE;   h[n++].label = "Voltar";
        h[n].b = UI_L1;       h[n++].label = "Aba";
        h[n].b = UI_R1;       h[n++].label = "Aba";
    } else if (g_c.tab == KC_TAB_ADDONS) {
        h[n].b = UI_CROSS;    h[n++].label = (g_addonSel == 0) ? "Adicionar" : "Remover";
        h[n].b = UI_TRIANGLE; h[n++].label = "Ativar/Desativar";
        h[n].b = UI_CIRCLE;   h[n++].label = "Voltar";
        h[n].b = UI_L1;       h[n++].label = "Aba";
        h[n].b = UI_R1;       h[n++].label = "Aba";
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

static void kc_draw_live(Gfx *g, uint64_t nowUs) {
    int rc = httpd_chan_rail_count();
    (void)nowUs;
    int x = KC_HEAD_X;
    int y = 130;
    int chipH = 40;
    int chipX = x;
    int maxX = 1920 - 56 - 170;

    /* rail chips */
    if (rc <= 0) {
        kc_panel(g, chipX, y, 180, chipH, 8, KC_CARD);
        gfx_text(g, chipX + 14, y + 10, "Todos", 2, KC_MUT);
    } else {
        for (int i = 0; i < rc && chipX < maxX; i++) {
            char name[48];
            int cw;
            httpd_chan_rail_name(i, name, (int)sizeof(name));
            kc_clip(name, (int)sizeof(name), 180, 2);
            cw = gfx_text_w(name, 2) + 28;
            if (chipX + cw > maxX) break;
            if (i == g_c.tvRailSel && !g_c.tvInChannels) {
                kc_panel(g, chipX, y, cw, chipH, 8, KC_ACCENT);
                gfx_text(g, chipX + 14, y + 10, name, 2, KC_TXT);
            } else if (i == g_c.tvRailSel) {
                kc_panel(g, chipX, y, cw, chipH, 8, KC_CARD_HI);
                gfx_text(g, chipX + 14, y + 10, name, 2, KC_TXT);
                gfx_rect(g, chipX, y + chipH - 4, cw, 4, KC_ACCENT);
            } else {
                kc_panel(g, chipX, y, cw, chipH, 8, KC_CARD);
                gfx_text(g, chipX + 14, y + 10, name, 2, KC_MUT);
            }
            chipX += cw + 10;
        }
    }
    gfx_text(g, 1920 - 56 - 150, y + 10, "L2 R2 bouquet", 2, KC_MUT);

    /* no legacy free IPTV. TV is addon-only. */
    {
        int cw = 980, ch = 220;
        int cx = x + ((1920 - x - 56) - cw) / 2;
        int cy = 360;
        kc_panel(g, cx, cy, cw, ch, 16, KC_CARD);
        gfx_rect(g, cx, cy, cw, 2, KC_LINE); gfx_rect(g, cx, cy + ch - 2, cw, 2, KC_LINE);
        gfx_rect(g, cx, cy, 2, ch, KC_LINE); gfx_rect(g, cx + cw - 2, cy, 2, ch, KC_LINE);
        kc_text_center(g, cx + cw / 2, cy + 56, "TV ao vivo por addon", 4, KC_TXT);
        kc_text_center(g, cx + cw / 2, cy + 126, "Adicione um addon com canais/TV na aba Addons", 2, KC_MUT);
        return;
    }

    {
        int n = httpd_chan_filter_count();
        int rows = kc_tv_visible_rows();
        int rowH = 84;
        int listY = 246;
        int listW = 1920 - x - 56;
        int64_t utc = wallclock_utc();

        kc_tv_clamp_scroll();
        for (int i = 0; i < rows && (g_c.tvScroll + i) < n; i++) {
            int idx = g_c.tvScroll + i;
            int abs = httpd_chan_filter_abs(idx);
            int rowY = listY + i * rowH;
            int focused = g_c.tvInChannels && idx == g_c.tvSel;
            char name[96];
            char num[12];

            if (abs < 0) continue;
            if (!httpd_chan_get(abs, name, (int)sizeof(name), NULL, 0)) name[0] = '\0';
            snprintf(num, sizeof(num), "%d", abs + 1);

            if (focused) {
                kc_panel(g, x, rowY, listW, rowH - 8, 10, KC_CARD);
                gfx_rect(g, x, rowY + 6, 6, rowH - 20, KC_ACCENT);
            }

            gfx_text(g, x + 18, rowY + 26, num, 2, KC_DIM);

            /* logo or initial box */
            if (httpd_chan_has_logos()) {
                logo_draw(g, abs, x + 70, rowY + 10, 56, 56);
            } else {
                kc_panel(g, x + 70, rowY + 10, 56, 56, 8, KC_CARD_HI);
                if (name[0]) {
                    char ini[2]; ini[0] = name[0]; ini[1] = '\0';
                    gfx_text(g, x + 90, rowY + 28, ini, 3, KC_MUT);
                }
            }

            kc_clip(name, (int)sizeof(name), 330, 3);
            gfx_text(g, x + 146, rowY + 14, name, 3, focused ? KC_TXT : KC_MUT);

            /* EPG now */
            if (utc > 0) {
                EpgProgramme on, nx;
                int got = epg_now_next(abs, utc, &on, &nx);
                if (got & 1) {
                    char line[220];
                    char a[8], b[8];
                    wallclock_hhmm(on.start + (int64_t)wallclock_offset(), a, (int)sizeof(a));
                    wallclock_hhmm(on.stop + (int64_t)wallclock_offset(), b, (int)sizeof(b));
                    snprintf(line, sizeof(line), "%s  %s-%s", on.title, a, b);
                    kc_clip(line, (int)sizeof(line), 760, 2);
                    gfx_text(g, x + 146, rowY + 48, line, 2, focused ? KC_MUT : KC_DIM);
                }
            }

            if (httpd_chan_is_fav(abs)) gfx_text(g, x + listW - 170, rowY + 28, "FAV", 2, KC_GOLD);
            if (abs == httpd_chan_current()) {
                gfx_circle_a(g, x + listW - 70, rowY + 38, 5, KC_GREEN, 255);
                gfx_text(g, x + listW - 56, rowY + 28, "LIVE", 2, KC_GREEN);
            }
        }

        /* EPG strip */
        if (epg_loaded() && n > 0) {
            int abs = httpd_chan_filter_abs(g_c.tvSel);
            EpgProgramme on, nx;
            int got = (abs >= 0 && utc > 0) ? epg_now_next(abs, utc, &on, &nx) : 0;
            int sy = 1080 - 86 - 118;
            int sw = 1920 - x - 56;
            kc_panel(g, x, sy, sw, 118, 12, KC_CARD);
            gfx_text(g, x + 18, sy + 18, "TV", 2, KC_ACCENT2);
            if (got & 1) {
                char line[280], a[8], b[8];
                int pct = 0;
                int64_t len = on.stop - on.start;
                wallclock_hhmm(on.start + (int64_t)wallclock_offset(), a, (int)sizeof(a));
                wallclock_hhmm(on.stop + (int64_t)wallclock_offset(), b, (int)sizeof(b));
                snprintf(line, sizeof(line), "Agora  %s-%s  %s", a, b, on.title);
                kc_clip(line, (int)sizeof(line), sw - 80, 3);
                gfx_text(g, x + 70, sy + 16, line, 3, KC_TXT);
                if (len > 0) {
                    pct = (int)((utc - on.start) * 100 / len);
                    if (pct < 0) pct = 0; if (pct > 100) pct = 100;
                }
                gfx_rect(g, x + 70, sy + 56, sw - 120, 6, KC_LINE);
                gfx_rect(g, x + 70, sy + 56, (sw - 120) * pct / 100, 6, KC_ACCENT);
            } else {
                gfx_text(g, x + 70, sy + 16, "Sem guia para este canal", 3, KC_MUT);
            }
            if (got & 2) {
                char line[240], a[8];
                wallclock_hhmm(nx.start + (int64_t)wallclock_offset(), a, (int)sizeof(a));
                snprintf(line, sizeof(line), "Depois  %s  %s", a, nx.title);
                kc_clip(line, (int)sizeof(line), sw - 80, 2);
                gfx_text(g, x + 70, sy + 78, line, 2, KC_MUT);
            }
        }
    }
}

static int kc_grid_nav(uint32_t pressed, int count, int *col, int *row, int *scrollRow) {
    int c0, r0, s0;
    if (!col || !row || !scrollRow) return 0;
    if (count <= 0) { *col = 0; *row = 0; *scrollRow = 0; return 0; }
    c0 = *col; r0 = *row; s0 = *scrollRow;
    if (pressed & ORBIS_PAD_BUTTON_LEFT)  kc_grid_move(col, row, -1, 0, KC_GRID_COLS, count);
    if (pressed & ORBIS_PAD_BUTTON_RIGHT) kc_grid_move(col, row,  1, 0, KC_GRID_COLS, count);
    if (pressed & ORBIS_PAD_BUTTON_UP)    kc_grid_move(col, row,  0,-1, KC_GRID_COLS, count);
    if (pressed & ORBIS_PAD_BUTTON_DOWN)  kc_grid_move(col, row,  0, 1, KC_GRID_COLS, count);
    *scrollRow = kc_grid_window(*row, *scrollRow, KC_GRID_ROWS);
    return (*col != c0 || *row != r0 || *scrollRow != s0) ? 1 : 0;
}

static void kc_grid_draw(Gfx *g, const kc_meta_t *metas, int n, int col, int row, int scrollRow, uint64_t nowUs) {
    int startRow, endRow, i, x;
    (void)nowUs;
    if (!g || !metas || n <= 0) return;
    x = KC_HEAD_X;
    startRow = scrollRow;
    endRow = startRow + KC_GRID_ROWS;
    for (i = 0; i < n; i++) {
        int r = i / KC_GRID_COLS;
        int c = i % KC_GRID_COLS;
        int px, py, focused;
        char line[180];
        const kc_meta_t *m;
        if (r < startRow || r >= endRow) continue;
        m = &metas[i];
        px = x + c * (KC_POSTER_W + KC_POSTER_GAP_X);
        py = KC_GRID_TOP + (r - startRow) * (KC_POSTER_H + KC_POSTER_GAP_Y + 34);
        focused = (g_c.focus == 0 && r == row && c == col);
        if (focused) {
            gfx_rect(g, px - 4, py - 4, KC_POSTER_W + 8, 4, KC_ACCENT);
            gfx_rect(g, px - 4, py + KC_POSTER_H, KC_POSTER_W + 8, 4, KC_ACCENT);
            gfx_rect(g, px - 4, py - 4, 4, KC_POSTER_H + 8, KC_ACCENT);
            gfx_rect(g, px + KC_POSTER_W, py - 4, 4, KC_POSTER_H + 8, KC_ACCENT);
        }
        kc_panel(g, px, py, KC_POSTER_W, KC_POSTER_H, 8, KC_CARD_HI);
        if (m->poster[0]) {
            poster_request(m->poster);
            poster_draw(g, px, py, KC_POSTER_W, KC_POSTER_H, m->poster);
        }
        snprintf(line, sizeof(line), "%s", m->name[0] ? m->name : m->id);
        kc_clip(line, (int)sizeof(line), KC_POSTER_W - 8, 2);
        gfx_text(g, px, py + KC_POSTER_H + 8, line, 2, focused ? KC_TXT : KC_MUT);
    }
}

static void kc_draw_catalog(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = 132;
    (void)nowUs;

    if (g_c.nrefs > 0 && g_c.refSel >= 0 && g_c.refSel < g_c.nrefs) {
        const kc_catalog_ref_t *r = &g_c.refs[g_c.refSel];
        char cname[80];
        char page[48];
        snprintf(cname, sizeof(cname), "%s", r->name[0] ? r->name : r->id);
        kc_clip(cname, (int)sizeof(cname), 360, 2);
        kc_panel(g, x, y, 420, 40, 8, KC_CARD);
        gfx_text(g, x + 16, y + 10, cname, 2, KC_TXT);
        snprintf(page, sizeof(page), "Pagina %d", g_c.batch + 1);
        gfx_text(g, x + 440, y + 12, page, 2, KC_ACCENT2);
        gfx_text(g, x + 560, y + 12, "L2/R2 troca catalogo  |  Triangulo proxima pagina", 2, KC_MUT);
    } else {
        gfx_text(g, x, y + 12, "Catalogo indisponivel", 2, KC_MUT);
    }

    if (g_c.loading) {
        kc_text_center(g, x + (1920 - x - 56) / 2, 520, "Carregando...", 4, KC_TXT);
        return;
    }

    if (g_c.err[0]) {
        kc_text_center(g, x + (1920 - x - 56) / 2, 500, g_c.err, 3, KC_MUT);
        return;
    }

    if (g_c.nmetas <= 0) {
        const char *msg = (g_c.nrefs == 0 && kc_addon_count() == 0)
            ? "Nenhum addon ativo - abra Addons"
            : (g_c.nrefs == 0 ? "Addons ativos sem catalogo" : "Nenhum item neste catalogo");
        kc_text_center(g, x + (1920 - x - 56) / 2, 500, msg, 3, KC_MUT);
        return;
    }

    kc_grid_draw(g, g_c.metas, g_c.nmetas, g_c.col, g_c.row, g_c.scrollRow, nowUs);
}


static void kc_draw_wrapped(Gfx *g, int x, int y, int maxW, int maxLines, int scale, GfxColor c, const char *text) {
    char line[256];
    const char *p = text ? text : "";
    int lineNo = 0;
    while (*p && lineNo < maxLines) {
        int n = 0;
        int lastSpace = -1;
        line[0] = '\0';
        while (*p == ' ') p++;
        if (!*p) break;
        while (*p && *p != '\n' && *p != '\r' && n < (int)sizeof(line) - 2) {
            char ch = *p;
            line[n] = ch;
            line[n + 1] = '\0';
            if (ch == ' ') lastSpace = n;
            if (gfx_text_w(line, scale) > maxW) {
                line[n] = '\0';
                if (lastSpace >= 0) {
                    line[lastSpace] = '\0';
                    p = p - (n - lastSpace) + 1;
                }
                /* else keep p at current char */
                break;
            }
            n++;
            p++;
            if (*p == '\n' || *p == '\r') break;
        }
        if (*p == '\n' || *p == '\r') { while (*p == '\n' || *p == '\r') p++; }
        while (n > 0 && line[n - 1] == ' ') line[--n] = '\0';
        if (n > 0) {
            gfx_text(g, x, y + lineNo * (scale * 10 + 8), line, scale, c);
            lineNo++;
        } else if (*p && *p != '\n' && *p != '\r') {
            p++; /* safety */
        }
    }
}

static int kc_find_episode_index(const char *videoId) {
    int i;
    if (!videoId || !videoId[0]) return -1;
    for (i = 0; i < g_detail.nvideos; i++) {
        const kc_video_t *v = &g_detail.videos[i];
        if (v->id[0] && strcmp(v->id, videoId) == 0) return i;
    }
    return -1;
}

static void kc_focus_episode(const char *videoId) {
    int idx = kc_find_episode_index(videoId);
    int i;
    if (idx < 0 || g_nseasons <= 0) return;
    for (i = 0; i < g_nseasons; i++) {
        int eps[KC_MAX_VIDEOS];
        int n = 0, k;
        if (g_season != i) {
            int old = g_season;
            g_season = i;
            n = kc_season_eps(eps, KC_MAX_VIDEOS);
            g_season = old;
        } else {
            n = kc_season_eps(eps, KC_MAX_VIDEOS);
        }
        for (k = 0; k < n; k++) {
            if (eps[k] == idx) {
                g_season = i;
                g_epSel = k;
                g_epScroll = (k > 3) ? (k - 3) : 0;
                return;
            }
        }
    }
}

static int kc_pick_episode_id(int season, int episode, int fallbackIndex,
                              char *out, int outsz) {
    int i;
    if (!out || outsz <= 0) return -1;
    out[0] = '\0';
    for (i = 0; i < g_detail.nvideos; i++) {
        const kc_video_t *v = &g_detail.videos[i];
        int s = v->season > 0 ? v->season : 1;
        int e = v->episode > 0 ? v->episode : (i + 1);
        if (s == season && e == episode) {
            if (v->id[0]) snprintf(out, outsz, "%s", v->id);
            else kc_episode_id(g_detail.meta.id, season, episode, out, outsz);
            return i;
        }
    }
    if (fallbackIndex >= 0 && fallbackIndex < g_detail.nvideos) {
        const kc_video_t *v = &g_detail.videos[fallbackIndex];
        int s = v->season > 0 ? v->season : season;
        int e = v->episode > 0 ? v->episode : episode;
        if (v->id[0]) snprintf(out, outsz, "%s", v->id);
        else kc_episode_id(g_detail.meta.id, s, e, out, outsz);
        return fallbackIndex;
    }
    return -1;
}

static void kc_make_episode_label(const kc_video_t *v, int season, int episode, char *out, int outsz) {
    int s = (v && v->season > 0) ? v->season : season;
    int e = (v && v->episode > 0) ? v->episode : episode;
    const char *name = g_detail.meta.name[0] ? g_detail.meta.name : g_detail.meta.id;
    if (v && v->title[0])
        snprintf(out, outsz, "%s  T%dE%d - %s", name, s, e, v->title);
    else
        snprintf(out, outsz, "%s  T%dE%d", name, s, e);
}

static int kc_next_episode_for(const char *videoId, char *nextId, int nextIdSz,
                               char *label, int labelSz) {
    int idx = kc_find_episode_index(videoId);
    int season = 1, episode = 1, nextIdx = -1;
    const kc_video_t *cur = NULL;
    const kc_video_t *next = NULL;
    if (nextId && nextIdSz > 0) nextId[0] = '\0';
    if (label && labelSz > 0) label[0] = '\0';
    if (idx < 0 || g_detail.nvideos <= 0) return 0;
    cur = &g_detail.videos[idx];
    season = cur->season > 0 ? cur->season : 1;
    episode = cur->episode > 0 ? cur->episode : (idx + 1);
    nextIdx = kc_pick_episode_id(season, episode + 1, idx + 1, nextId, nextIdSz);
    if (nextIdx < 0 || nextIdx == idx) {
        if (nextId && nextIdSz > 0) nextId[0] = '\0';
        return 0;
    }
    next = &g_detail.videos[nextIdx];
    if (!nextId || !nextId[0]) return 0;
    kc_make_episode_label(next,
                          next->season > 0 ? next->season : season,
                          next->episode > 0 ? next->episode : (episode + 1),
                          label, labelSz);
    return 1;
}

void kc_ui_prepare_series_playback(int fromLibrary) {
    g_playFromLibrary = fromLibrary ? 1 : 0;
    g_nextPrompt = 0;
    g_nextVideoId[0] = '\0';
    g_nextLabel[0] = '\0';
    if (strcmp(g_detail.meta.type, "series") == 0) {
        snprintf(g_pendingSeriesId, sizeof(g_pendingSeriesId), "%s", g_detail.meta.id);
        snprintf(g_pendingSeriesName, sizeof(g_pendingSeriesName), "%s", g_detail.meta.name);
        snprintf(g_pendingSeriesPoster, sizeof(g_pendingSeriesPoster), "%s", g_detail.meta.poster);
        snprintf(g_pendingVideoId, sizeof(g_pendingVideoId), "%s", g_streamVideoId);
    } else if (!fromLibrary) {
        g_pendingSeriesId[0] = '\0';
        g_pendingSeriesName[0] = '\0';
        g_pendingSeriesPoster[0] = '\0';
        g_pendingVideoId[0] = '\0';
    }
}

static int kc_guess_next_from_videoid(const char *contentId, const char *videoId,
                                      char *nextVideoId, int nextVideoIdSz,
                                      char *label, int labelSz) {
    const char *p;
    char base[KC_ID_MAX];
    int season = 0, episode = 0, n = 0;
    size_t len;
    if (!contentId || !contentId[0] || !videoId || !nextVideoId || nextVideoIdSz <= 0) return 0;
    nextVideoId[0] = '\0';
    if (label && labelSz > 0) label[0] = '\0';
    p = strrchr(videoId, ':');
    if (!p) return 0;
    /* expect ...:season:episode */
    {
        const char *q = p + 1;
        const char *mid = NULL;
        const char *r;
        for (r = q; *r; r++) if (*r < '0' || *r > '9') return 0;
        episode = atoi(q);
        /* find previous ':' */
        for (r = p - 1; r >= videoId; r--) { if (*r == ':') { mid = r; break; } }
        if (!mid) return 0;
        for (r = mid + 1; r < p; r++) if (*r < '0' || *r > '9') return 0;
        season = atoi(mid + 1);
        len = (size_t)(mid - videoId);
        if (len == 0 || len >= sizeof(base)) return 0;
        memcpy(base, videoId, len); base[len] = '\0';
        /* base should match contentId (common case) */
        if (strcmp(base, contentId) != 0) {
            /* still allow if id starts with contentId */
            /* fall through */
        }
    }
    if (season <= 0 || episode <= 0) return 0;
    n = snprintf(nextVideoId, nextVideoIdSz, "%s:%d:%d", base, season, episode + 1);
    if (n <= 0 || n >= nextVideoIdSz) { nextVideoId[0] = '\0'; return 0; }
    if (label && labelSz > 0) snprintf(label, labelSz, "Proximo episodio  T%dE%d", season, episode + 1);
    return 1;
}

int kc_ui_series_next(const char *contentId, const char *videoId,
                      char *nextVideoId, int nextVideoIdSz,
                      char *label, int labelSz) {
    if (!contentId || !contentId[0] || !videoId || !videoId[0]) return 0;
    if (strcmp(g_detail.meta.type, "series") == 0 && strcmp(g_detail.meta.id, contentId) == 0 && g_detail.nvideos > 0) {
        if (kc_next_episode_for(videoId, nextVideoId, nextVideoIdSz, label, labelSz)) return 1;
    }
    return kc_guess_next_from_videoid(contentId, videoId, nextVideoId, nextVideoIdSz, label, labelSz);
}

void kc_ui_open_series_details_by_id(const char *id, const char *name, const char *poster,
                                     const char *videoId, uint64_t nowUs) {
    kc_meta_t m;
    memset(&m, 0, sizeof(m));
    snprintf(m.type, sizeof(m.type), "series");
    snprintf(m.id, sizeof(m.id), "%s", id ? id : "");
    snprintf(m.name, sizeof(m.name), "%s", (name && name[0]) ? name : (id ? id : "Serie"));
    snprintf(m.poster, sizeof(m.poster), "%s", poster ? poster : "");
    kc_ui_open_details(&m, nowUs);
    snprintf(g_pendingVideoId, sizeof(g_pendingVideoId), "%s", videoId ? videoId : "");
}

void kc_ui_set_next_prompt(const char *seriesId, const char *name, const char *poster,
                           const char *nextVideoId, const char *label) {
    g_nextPrompt = (nextVideoId && nextVideoId[0]) ? 1 : 0;
    snprintf(g_pendingSeriesId, sizeof(g_pendingSeriesId), "%s", seriesId ? seriesId : g_detail.meta.id);
    snprintf(g_pendingSeriesName, sizeof(g_pendingSeriesName), "%s", name ? name : g_detail.meta.name);
    snprintf(g_pendingSeriesPoster, sizeof(g_pendingSeriesPoster), "%s", poster ? poster : g_detail.meta.poster);
    snprintf(g_nextVideoId, sizeof(g_nextVideoId), "%s", nextVideoId ? nextVideoId : "");
    snprintf(g_nextLabel, sizeof(g_nextLabel), "%s", label ? label : "Proximo episodio");
}

int kc_ui_has_next_prompt(void) { return g_nextPrompt && g_nextVideoId[0]; }

void kc_ui_clear_next_prompt(void) { g_nextPrompt = 0; g_nextVideoId[0] = '\0'; g_nextLabel[0] = '\0'; }

void kc_ui_next_prompt_draw(Gfx *g) {
    int w = 760, h = 250;
    int x = (1920 - w) / 2, y = (1080 - h) / 2;
    UiHint btns[2];
    char line[260];
    if (!kc_ui_has_next_prompt()) return;
    gfx_round_a(g, 0, 0, 1920, 1080, 0, KC_BG, 140);
    kc_panel(g, x, y, w, h, 16, KC_CARD);
    gfx_rect(g, x, y, w, 2, KC_LINE);
    gfx_rect(g, x, y + h - 2, w, 2, KC_LINE);
    gfx_rect(g, x, y, 2, h, KC_LINE);
    gfx_rect(g, x + w - 2, y, 2, h, KC_LINE);
    gfx_text(g, x + 36, y + 44, "Episodio terminou", 4, KC_TXT);
    snprintf(line, sizeof(line), "%s", g_nextLabel[0] ? g_nextLabel : "Proximo episodio");
    kc_clip(line, (int)sizeof(line), w - 72, 2);
    gfx_text(g, x + 36, y + 104, line, 2, KC_MUT);
    btns[0].b = UI_CROSS;  btns[0].label = "Proximo episodio";
    btns[1].b = UI_CIRCLE; btns[1].label = "Fechar";
    ui_hints(g, x + w / 2, y + 180, btns, 2, 2, KC_MUT, 1);
}

int kc_ui_next_prompt_input(uint32_t pressed) {
    if (!kc_ui_has_next_prompt()) return 0;
    if (pressed & ORBIS_PAD_BUTTON_CROSS) return 1;
    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) { kc_ui_clear_next_prompt(); return -1; }
    return 0;
}

int kc_ui_pending_next(KcAction *act) {
    if (!act || !kc_ui_has_next_prompt()) return 0;
    memset(act, 0, sizeof(*act));
    act->kind = KC_ACT_PLAY_CINEMA;
    snprintf(act->contentType, sizeof(act->contentType), "series_next");
    snprintf(act->contentId, sizeof(act->contentId), "%s", g_pendingSeriesId);
    snprintf(act->contentName, sizeof(act->contentName), "%s", g_pendingSeriesName);
    snprintf(act->poster, sizeof(act->poster), "%s", g_pendingSeriesPoster);
    snprintf(act->videoId, sizeof(act->videoId), "%s", g_nextVideoId);
    snprintf(act->title, sizeof(act->title), "%s", g_nextLabel[0] ? g_nextLabel : "Proximo episodio");
    return 1;
}

static void kc_draw_details(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = KC_GRID_TOP;
    int posterW = 300, posterH = 450;
    int rightX = x + posterW + 44;
    int rightW = 1920 - rightX - 56;
    const char *title = g_detail.meta.name[0] ? g_detail.meta.name : g_detail.meta.id;
    const char *type = g_detail.meta.type[0] ? g_detail.meta.type : ((g_c.tab == KC_TAB_SERIES) ? "series" : "movie");
    (void)nowUs;

    kc_panel(g, x, y, posterW, posterH, 10, KC_CARD_HI);
    if (g_detail.meta.poster[0]) {
        poster_request(g_detail.meta.poster);
        poster_draw(g, x, y, posterW, posterH, g_detail.meta.poster);
    } else {
        kc_text_center(g, x + posterW / 2, y + posterH / 2 - 10, "SEM POSTER", 2, KC_MUT);
    }

    gfx_text(g, rightX, y, title, 5, KC_TXT);
    {
        char meta[256];
        meta[0] = '\0';
        if (g_detail.meta.releaseInfo[0]) snprintf(meta, sizeof(meta), "%s", g_detail.meta.releaseInfo);
        if (g_detail.meta.runtime[0]) {
            char tmp[256]; snprintf(tmp, sizeof(tmp), "%s%s%s", meta, meta[0] ? "  |  " : "", g_detail.meta.runtime); snprintf(meta, sizeof(meta), "%s", tmp);
        }
        if (g_detail.meta.imdbRating > 0.1f) {
            char tmp[256]; snprintf(tmp, sizeof(tmp), "%s%sIMDb %.1f", meta, meta[0] ? "  |  " : "", g_detail.meta.imdbRating); snprintf(meta, sizeof(meta), "%s", tmp);
        }
        if (g_detail.meta.genres[0][0]) {
            char tmp[256]; snprintf(tmp, sizeof(tmp), "%s%s%s", meta, meta[0] ? "  |  " : "", g_detail.meta.genres[0]); snprintf(meta, sizeof(meta), "%s", tmp);
        }
        if (meta[0]) gfx_text(g, rightX, y + 62, meta, 2, KC_MUT);
    }

    if (g_detailErr[0]) gfx_text(g, rightX, y + 92, g_detailErr, 2, KC_GOLD);
    if (g_detailLoading) gfx_text(g, rightX, y + 122, "Carregando detalhes...", 2, KC_MUT);
    if (g_detail.meta.description[0]) kc_draw_wrapped(g, rightX, y + 150, rightW, 7, 2, KC_MUT, g_detail.meta.description);

    if (strcmp(type, "series") == 0 && g_nseasons > 0) {
        int i;
        int sx = rightX;
        int maxShow = 10;
        int startS = 0;
        char seasonHdr[96];
        if (g_season >= maxShow) startS = g_season - (maxShow - 1);
        if (startS < 0) startS = 0;
        if (startS > g_nseasons - maxShow) startS = g_nseasons - maxShow;
        if (startS < 0) startS = 0;
        snprintf(seasonHdr, sizeof(seasonHdr), "Selecione a temporada (%d disponiveis)", g_nseasons);
        gfx_text(g, rightX, y + 320, seasonHdr, 2, KC_MUT);
        for (i = startS; i < g_nseasons && i < startS + maxShow; i++) {
            char lab[24]; int cw;
            snprintf(lab, sizeof(lab), "T%d", g_seasons[i]);
            cw = gfx_text_w(lab, 2) + 28;
            if (i == g_season) { kc_panel(g, sx, y + 350, cw, 36, 8, KC_ACCENT); gfx_text(g, sx + 14, y + 359, lab, 2, KC_TXT); }
            else { kc_panel(g, sx, y + 350, cw, 36, 8, KC_CARD); gfx_text(g, sx + 14, y + 359, lab, 2, KC_MUT); }
            sx += cw + 10;
        }
        {
            int eps[KC_MAX_VIDEOS];
            int n = kc_season_eps(eps, KC_MAX_VIDEOS);
            int shown = 7;
            int start = g_epScroll;
            int rowH = 56;
            int ly = y + 410;
            char hint[260];
            int curSeason = (g_season >= 0 && g_season < g_nseasons) ? g_seasons[g_season] : 1;
            snprintf(hint, sizeof(hint), "Temporada %d/%d  |  L1/R1 troca  |  Cima/Baixo episodio  |  X abrir fontes", curSeason, g_nseasons);
            gfx_text(g, rightX, y + 392, hint, 2, KC_MUT);
            if (n <= 0) {
                gfx_text(g, rightX, ly, "Nenhum episodio nesta temporada", 2, KC_MUT);
            }
            for (i = 0; i < shown && (start + i) < n; i++) {
                const kc_video_t *v = &g_detail.videos[eps[start + i]];
                int idx = start + i;
                int ry = ly + i * (rowH + 6);
                char left[48], name[180];
                int focused = (idx == g_epSel);
                if (focused) { kc_panel(g, rightX - 8, ry - 4, rightW, rowH, 8, KC_CARD); gfx_rect(g, rightX - 8, ry - 4, 6, rowH, KC_ACCENT); }
                snprintf(left, sizeof(left), "T%dE%d", v->season > 0 ? v->season : g_seasons[g_season], v->episode > 0 ? v->episode : (idx + 1));
                gfx_text(g, rightX + 10, ry + 14, left, 2, KC_ACCENT2);
                snprintf(name, sizeof(name), "%s", v->title[0] ? v->title : "Episodio");
                kc_clip(name, (int)sizeof(name), rightW - 140, 2);
                gfx_text(g, rightX + 120, ry + 14, name, 2, focused ? KC_TXT : KC_MUT);
            }
            if (n > shown) {
                char more[64];
                snprintf(more, sizeof(more), "%d/%d", g_epSel + 1, n);
                gfx_text(g, rightX + rightW - 70, y + 392, more, 2, KC_MUT);
            }
        }
    } else {
        kc_panel(g, rightX, y + 360, 220, 54, 10, KC_ACCENT);
        gfx_text(g, rightX + 28, y + 376, "X  Assistir", 3, KC_TXT);
        if (strcmp(type, "series") == 0) {
            char msg[320];
            snprintf(msg, sizeof(msg), "Este addon nao enviou lista de temporadas/episodios (videos=%d).", g_detail.nvideos);
            gfx_text(g, rightX, y + 430, msg, 2, KC_MUT);
            gfx_text(g, rightX, y + 460, "Nao vou inventar temporadas. Use um addon que forneca meta com episodios.", 2, KC_MUT);
            gfx_text(g, rightX, y + 500, "Triangulo: recarregar detalhes   |   X: tentar abrir streams do titulo", 2, KC_ACCENT2);
        }
    }
}

static void kc_draw_streams(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = 150;
    int w = 1920 - x - 56;
    (void)nowUs;
    gfx_text(g, x, y, "Streams", 4, KC_TXT);
    gfx_text(g, x, y + 48, g_streamLabel[0] ? g_streamLabel : "Selecione um stream", 2, KC_MUT);

    if (g_streamLoading) {
        const char *dots = ((nowUs / 300000ULL) % 3 == 0) ? "." : (((nowUs / 300000ULL) % 3 == 1) ? ".." : "...");
        char msg[180];
        snprintf(msg, sizeof(msg), "Buscando streams em %d addons%s", g_streamNAddons, dots);
        kc_text_center(g, x + w / 2, 500, msg, 3, KC_MUT);
        return;
    }
    if (g_streamErr[0] && g_nstreams == 0) {
        kc_panel(g, x + 120, 360, 1000, 220, 16, KC_CARD);
        gfx_text(g, x + 170, 430, g_streamErr, 3, KC_TXT);
        gfx_text(g, x + 170, 500, "O Voltar", 2, KC_MUT);
        return;
    }

    {
        int i;
        int rowH = 96;
        int shown = 7;
        int start = g_streamScroll;
        int ly = 240;
        for (i = 0; i < shown && (start + i) < g_nstreams; i++) {
            const kc_stream_t *st = &g_streams[start + i];
            int idx = start + i;
            int ry = ly + i * (rowH + 10);
            int focused = (idx == g_streamSel);
            char host[128]; host[0] = '\0';
            const char *addonName = "Addon";
            if (st->addonIdx >= 0 && kc_addon_at(st->addonIdx)) addonName = kc_addon_at(st->addonIdx)->name;
            kc_url_host(st->url, host, (int)sizeof(host));

            if (focused) { kc_panel(g, x, ry, w, rowH, 10, KC_CARD_HI); gfx_rect(g, x, ry, 6, rowH, KC_ACCENT); }
            else kc_panel(g, x, ry, w, rowH, 10, KC_CARD);

            gfx_text(g, x + 24, ry + 12, addonName, 2, KC_MUT);
            gfx_text(g, x + 24 + gfx_text_w(addonName, 2) + 20, ry + 12, "Direto", 2, KC_GREEN);
            if (host[0]) gfx_text(g, x + w - gfx_text_w(host, 2) - 24, ry + 12, host, 2, KC_DIM);

            {
                char line[220]; snprintf(line, sizeof(line), "%s", st->title[0] ? st->title : (st->name[0] ? st->name : "Stream"));
                kc_clip(line, (int)sizeof(line), w - 60, 3);
                gfx_text(g, x + 24, ry + 40, line, 3, KC_TXT);
            }
            if (st->description[0]) {
                char d[220]; snprintf(d, sizeof(d), "%s", st->description); kc_clip(d, (int)sizeof(d), w - 60, 2);
                gfx_text(g, x + 24, ry + 72, d, 2, KC_MUT);
            }
        }
        if (g_nstreams > shown) {
            char sc[64]; snprintf(sc, sizeof(sc), "%d/%d", g_streamSel + 1, g_nstreams);
            gfx_text(g, x + w - gfx_text_w(sc, 2), y + 48, sc, 2, KC_MUT);
        }
    }
}

static void kc_draw_search(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = 132;
    int boxW = 1508;
    int boxH = 96;
    char sub[220];

    if (g_searchQuery[0]) snprintf(sub, sizeof(sub), "%d resultado(s) para \"%s\"", g_nsearch, g_searchQuery);
    else snprintf(sub, sizeof(sub), "Busque em todos os addons com catalogo de busca");
    kc_clip(sub, (int)sizeof(sub), 1200, 2);
    gfx_text(g, x, y, sub, 2, KC_MUT);

    kc_panel(g, x, y + 28, boxW, boxH, 18, KC_CARD);
    gfx_rect(g, x, y + 28, boxW, 2, KC_LINE);
    gfx_rect(g, x, y + 28 + boxH - 2, boxW, 2, KC_LINE);
    gfx_rect(g, x, y + 28, 2, boxH, KC_LINE);
    gfx_rect(g, x + boxW - 2, y + 28, 2, boxH, KC_LINE);
    gfx_text(g, x + 28, y + 60, "?", 4, KC_MUT);
    if (g_searchQuery[0]) gfx_text(g, x + 78, y + 58, g_searchQuery, 4, KC_TXT);
    else gfx_text(g, x + 78, y + 62, "Digite o nome de um filme ou serie", 3, KC_DIM);
    gfx_text(g, x + boxW - 180, y + 66, "X  Digitar", 2, KC_MUT);

    if (g_searchLoading) {
        char msg[120];
        snprintf(msg, sizeof(msg), "Buscando em %d addons...", g_searchNAddons);
        kc_text_center(g, x + (1920 - x - 56) / 2, 520, msg, 3, KC_MUT);
        return;
    }
    if (g_searchErr[0] && g_nsearch == 0) {
        kc_panel(g, x + 120, 380, 1000, 220, 16, KC_CARD);
        gfx_text(g, x + 170, 440, g_searchErr, 3, KC_TXT);
        gfx_text(g, x + 170, 520, g_searchQuery[0] ? "Triangulo: Digitar de novo   Quadrado: Limpar" : "X: Digitar", 2, KC_MUT);
        return;
    }
    if (g_nsearch > 0) {
        int startRow = g_searchScrollRow;
        int endRow = startRow + KC_GRID_ROWS;
        int i;
        int gridY = 290;
        for (i = 0; i < g_nsearch; i++) {
            int r = i / KC_GRID_COLS;
            int c = i % KC_GRID_COLS;
            int px, py, focused;
            char line[180];
            const kc_meta_t *m;
            if (r < startRow || r >= endRow) continue;
            m = &g_searchResults[i];
            px = x + c * (KC_POSTER_W + KC_POSTER_GAP_X);
            py = gridY + (r - startRow) * (KC_POSTER_H + KC_POSTER_GAP_Y + 34);
            focused = (g_c.focus == 0 && r == g_searchRow && c == g_searchCol);
            if (focused) {
                gfx_rect(g, px - 4, py - 4, KC_POSTER_W + 8, 4, KC_ACCENT);
                gfx_rect(g, px - 4, py + KC_POSTER_H, KC_POSTER_W + 8, 4, KC_ACCENT);
                gfx_rect(g, px - 4, py - 4, 4, KC_POSTER_H + 8, KC_ACCENT);
                gfx_rect(g, px + KC_POSTER_W, py - 4, 4, KC_POSTER_H + 8, KC_ACCENT);
            }
            kc_panel(g, px, py, KC_POSTER_W, KC_POSTER_H, 8, KC_CARD_HI);
            if (m->poster[0]) {
                poster_request(m->poster);
                poster_draw(g, px, py, KC_POSTER_W, KC_POSTER_H, m->poster);
            }
            snprintf(line, sizeof(line), "%s", m->name[0] ? m->name : m->id);
            kc_clip(line, (int)sizeof(line), KC_POSTER_W - 8, 2);
            gfx_text(g, px, py + KC_POSTER_H + 8, line, 2, focused ? KC_TXT : KC_MUT);
        }
        (void)nowUs;
    }
}

static void kc_draw_addons(Gfx *g, uint64_t nowUs) {
    int x = KC_HEAD_X;
    int y = 150;
    int w = 1508;
    int rowH = 84;
    int n = kc_addon_count();
    int i;
    (void)nowUs;

    /* add line */
    {
        int focused = (g_c.focus == 0 && g_addonSel == 0);
        char presetUrl[KC_URL_MAX];
        char presetHost[128];
        int hasPreset = kc_addon_preset_available(presetUrl, (int)sizeof(presetUrl));
        presetHost[0] = '\0';
        if (hasPreset) kc_url_host(presetUrl, presetHost, (int)sizeof(presetHost));
        kc_panel(g, x, y, w, rowH, 16, focused ? KC_CARD_HI : KC_CARD);
        if (focused) {
            gfx_rect(g, x, y, 6, rowH, KC_ACCENT);
            gfx_rect(g, x, y, w, 3, KC_ACCENT);
            gfx_rect(g, x, y + rowH - 3, w, 3, KC_ACCENT);
            gfx_rect(g, x + w - 3, y, 3, rowH, KC_ACCENT);
        } else {
            gfx_rect(g, x, y, w, 2, KC_LINE);
            gfx_rect(g, x, y + rowH - 2, w, 2, KC_LINE);
            gfx_rect(g, x, y, 2, rowH, KC_LINE);
            gfx_rect(g, x + w - 2, y, 2, rowH, KC_LINE);
        }
        gfx_round_a(g, x + 24, y + 24, 36, 36, 18, KC_ACCENT, 255);
        if (hasPreset) gfx_text(g, x + 35, y + 28, "v", 3, KC_BG);
        else gfx_text(g, x + 35, y + 28, "+", 3, KC_BG);
        if (hasPreset) {
            char line[200];
            snprintf(line, sizeof(line), "Instalar addon incluido (%s)", presetHost[0] ? presetHost : "addon");
            kc_clip(line, (int)sizeof(line), w - 520, 3);
            gfx_text(g, x + 82, y + 28, line, 3, KC_TXT);
            gfx_text(g, x + w - 300, y + 34, "X  Instalar agora", 2, KC_ACCENT);
        } else {
            gfx_text(g, x + 82, y + 28, "Adicionar addon", 3, KC_TXT);
            gfx_text(g, x + w - 300, y + 34, "X  Informar URL do manifest", 2, KC_MUT);
        }
    }

    if (g_addonErr[0]) {
        gfx_text(g, x, 246, g_addonErr, 2, KC_GOLD);
    }

    if (n <= 0) {
        char presetUrl[KC_URL_MAX];
        int hasPreset = kc_addon_preset_available(presetUrl, (int)sizeof(presetUrl));
        kc_panel(g, x, 330, 1100, 220, 16, KC_CARD);
        gfx_text(g, x + 42, 386, "Nenhum addon instalado", 4, KC_TXT);
        if (hasPreset)
            gfx_text(g, x + 42, 454, "Pressione X em \"Instalar addon incluido\" para instalar", 2, KC_MUT);
        else
            gfx_text(g, x + 42, 454, "Pressione X em \"Adicionar addon\" e informe a URL do addon ou manifest.json", 2, KC_MUT);
    } else {
        int listY = 296;
        int itemH = 104;
        int gap = 10;
        int shown = 6;
        int start = g_addonScroll;
        if (start < 0) start = 0;
        if (start > n - 1) start = n - 1;
        for (i = 0; i < shown && (start + i) < n; i++) {
            int idx = start + i;
            int iy = listY + i * (itemH + gap);
            int focused = (g_c.focus == 0 && g_addonSel == idx + 1);
            const kc_addon_t *a = kc_addon_at(idx);
            char host[128]; char ver[96]; char name[160];
            host[0] = '\0'; ver[0] = '\0'; name[0] = '\0';
            if (!a) continue;
            kc_url_host(a->url, host, (int)sizeof(host));
            if (a->name[0]) snprintf(name, sizeof(name), "%s", a->name);
            else snprintf(name, sizeof(name), "Addon sem nome");
            if (a->version[0]) snprintf(ver, sizeof(ver), "v%s", a->version);
            else snprintf(ver, sizeof(ver), "versao desconhecida");

            kc_panel(g, x, iy, w, itemH, 12, focused ? KC_CARD_HI : KC_CARD);
            if (focused) {
                gfx_rect(g, x, iy, 6, itemH, KC_ACCENT);
                gfx_rect(g, x, iy, w, 3, KC_ACCENT);
                gfx_rect(g, x, iy + itemH - 3, w, 3, KC_ACCENT);
                gfx_rect(g, x + w - 3, iy, 3, itemH, KC_ACCENT);
            } else {
                gfx_rect(g, x, iy, w, 2, KC_LINE);
                gfx_rect(g, x, iy + itemH - 2, w, 2, KC_LINE);
                gfx_rect(g, x, iy, 2, itemH, KC_LINE);
                gfx_rect(g, x + w - 2, iy, 2, itemH, KC_LINE);
            }

            kc_clip(name, (int)sizeof(name), 900, 3);
            gfx_text(g, x + 24, iy + 18, name, 3, a->enabled ? KC_TXT : KC_MUT);
            gfx_text(g, x + 24, iy + 58, ver, 2, KC_DIM);
            gfx_text(g, x + 220, iy + 58, host[0] ? host : "host invalido", 2, KC_MUT);

            if (!kc_addon_online(idx)) gfx_text(g, x + w - 330, iy + 42, "Offline", 2, KC_GOLD);
            gfx_text(g, x + w - 180, iy + 42, a->enabled ? "Ativo" : "Desativado", 2, a->enabled ? KC_GREEN : KC_DIM);
        }

        if (n > shown) {
            int barX = x + w + 12;
            int barY = listY;
            int barH = shown * (itemH + gap) - gap;
            int knobH = (barH * shown) / n;
            int knobY;
            if (knobH < 28) knobH = 28;
            knobY = barY + ((barH - knobH) * g_addonScroll) / (n - shown);
            gfx_rect(g, barX, barY, 4, barH, KC_LINE);
            gfx_rect(g, barX, knobY, 4, knobH, KC_ACCENT);
        }
    }

    if (g_addonConfirm >= 0 && g_addonConfirm < n) {
        const kc_addon_t *a = kc_addon_at(g_addonConfirm);
        char nm[160];
        int bx = 630, by = 390, bw = 660, bh = 230;
        nm[0] = '\0';
        if (a && a->name[0]) snprintf(nm, sizeof(nm), "%s", a->name); else snprintf(nm, sizeof(nm), "Addon sem nome");
        kc_clip(nm, (int)sizeof(nm), bw - 80, 3);
        gfx_rect_a(g, 0, 0, 1920, 1080, KC_BG, 170);
        kc_panel(g, bx, by, bw, bh, 16, KC_CARD);
        gfx_rect(g, bx, by, bw, 3, KC_LINE);
        gfx_rect(g, bx, by + bh - 3, bw, 3, KC_LINE);
        gfx_rect(g, bx, by, 3, bh, KC_LINE);
        gfx_rect(g, bx + bw - 3, by, 3, bh, KC_LINE);
        gfx_text(g, bx + 40, by + 36, "Remover addon?", 4, KC_TXT);
        gfx_text(g, bx + 40, by + 104, nm, 3, KC_MUT);
        {
            UiHint hh[2]; hh[0].b = UI_CROSS; hh[0].label = "Remover"; hh[1].b = UI_CIRCLE; hh[1].label = "Cancelar";
            ui_hints(g, bx + 120, by + 172, hh, 2, 2, KC_MUT, 0);
        }
    }
}

static void kc_draw_root(Gfx *g, uint64_t nowUs) {
    switch (g_c.tab) {
        case KC_TAB_MOVIES:
        case KC_TAB_SERIES:
            kc_draw_catalog(g, nowUs);
            break;
        case KC_TAB_LIVE:
            if (g_c.nrefs > 0) kc_draw_tv_catalog(g, nowUs);
            else kc_draw_live(g, nowUs);
            break;
        case KC_TAB_SEARCH:
            kc_draw_search(g, nowUs);
            break;
        case KC_TAB_LIBRARY:
            kc_draw_library(g, nowUs);
            break;
        case KC_TAB_ADDONS:
            kc_draw_addons(g, nowUs);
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
    g_c.tvInChannels = 1;
    g_c.tvRailSel = 0;
    kc_tab_enter(g_c.tab);
}

static void kc_trim(char *s) {
    char *p, *e;
    if (!s) return;
    p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\n' || e[-1] == '\r')) { e--; *e = '\0'; }
}

void kc_ui_tick(uint64_t nowUs) {
    kc_reply_t rep;
    poster_tick();

    if (g_addonAdding) {
        char buf[KC_URL_MAX];
        int ir = ime_poll(buf, (int)sizeof(buf));
        if (ir == 1) {
            g_addonAdding = 0;
            {
                int rc = kc_addon_add(buf);
                if (rc == 0) {
                    g_addonPending = kc_addon_find(buf);
                    g_addonErr[0] = '\0';
                    kc_toast("Adicionando addon...", nowUs);
                } else if (rc == -2) {
                    snprintf(g_addonErr, sizeof(g_addonErr), "Addon ja adicionado ou limite de 16 addons atingido");
                } else {
                    snprintf(g_addonErr, sizeof(g_addonErr), "URL invalida. Use http(s)://host/addon ou .../manifest.json");
                }
            }
        } else if (ir == -1) {
            g_addonAdding = 0;
        }
    }

    if (g_searchKb && !g_addonAdding) {
        char buf[256];
        int ir = ime_poll(buf, (int)sizeof(buf));
        if (ir == 1) {
            g_searchKb = 0;
            snprintf(g_searchQuery, sizeof(g_searchQuery), "%s", buf);
            kc_trim(g_searchQuery);
            if (!g_searchQuery[0]) {
                g_nsearch = 0;
                g_searchErr[0] = '\0';
                snprintf(g_searchErr, sizeof(g_searchErr), "Digite um titulo para buscar");
            } else {
                kc_search_run();
            }
        } else if (ir == -1) {
            g_searchKb = 0;
        }
    }

    while (kc_poll_reply(&rep)) {
        if (rep.kind == KC_REQ_CATALOG) {
            if (g_c.catalogBatch == 0 || rep.batch != g_c.catalogBatch) {
                trace_mark("kc catalog drop batch=%d want=%d", rep.batch, g_c.catalogBatch);
                if (rep.body) free(rep.body);
                continue;
            }
            g_c.loading = 0;
            if (rep.ok && rep.body) {
                int count = 0;
                if (kc_catalog_parse((const char *)rep.body, rep.len, g_c.metas, KC_MAX_METAS, &count) == 0) {
                    if (count == 0 && g_c.batch > 0) {
                        g_c.batch--;
                        g_c.catalogBatch = 0;
                        g_c.err[0] = '\0';
                        trace_mark("kc catalog empty page back batch=%d", g_c.batch);
                        if (rep.body) free(rep.body);
                        kc_load_catalog(nowUs);
                        continue;
                    }
                    g_c.nmetas = count;
                    g_c.col = 0; g_c.row = 0; g_c.scrollRow = 0;
                    g_c.err[0] = '\0';
                    if (count == 0) snprintf(g_c.err, sizeof(g_c.err), "Catalogo vazio");
                    trace_mark("kc catalog ok count=%d tab=%d batch=%d", count, (int)g_c.tab, g_c.batch);
                } else {
                    g_c.nmetas = 0;
                    snprintf(g_c.err, sizeof(g_c.err), "Falha ao ler catalogo");
                    trace_mark("kc catalog parse fail len=%d", rep.len);
                }
            } else {
                g_c.nmetas = 0;
                snprintf(g_c.err, sizeof(g_c.err), "Falha ao carregar catalogo");
                trace_mark("kc catalog fetch fail ok=%d len=%d", rep.ok, rep.len);
            }
            if (rep.body) free(rep.body);
        } else if (rep.kind == KC_REQ_META && g_detailBatch > 0 && rep.batch == g_detailBatch) {
            if (rep.ok && rep.body) {
                if (kc_meta_parse((const char *)rep.body, rep.len, &g_detailTmp) == 0) {
                    kc_meta_t fb = g_detail.meta;
                    int haveVideos = (g_detail.nvideos > 0);
                    int newVideos = (g_detailTmp.nvideos > 0);
                    if (!haveVideos && newVideos) {
                        g_detail = g_detailTmp;
                    } else if (haveVideos && !newVideos) {
                        /* keep existing videos/season data; merge missing scalars only */
                        kc_meta_t *dst = &g_detail.meta;
                        kc_meta_t *src = &g_detailTmp.meta;
                        if (!dst->name[0] && src->name[0]) snprintf(dst->name, sizeof(dst->name), "%s", src->name);
                        if (!dst->poster[0] && src->poster[0]) snprintf(dst->poster, sizeof(dst->poster), "%s", src->poster);
                        if (!dst->background[0] && src->background[0]) snprintf(dst->background, sizeof(dst->background), "%s", src->background);
                        if (!dst->description[0] && src->description[0]) snprintf(dst->description, sizeof(dst->description), "%s", src->description);
                        if (!dst->releaseInfo[0] && src->releaseInfo[0]) snprintf(dst->releaseInfo, sizeof(dst->releaseInfo), "%s", src->releaseInfo);
                        if (!dst->runtime[0] && src->runtime[0]) snprintf(dst->runtime, sizeof(dst->runtime), "%s", src->runtime);
                        if (dst->ngenres == 0 && src->ngenres > 0) { dst->ngenres = src->ngenres; memcpy(dst->genres, src->genres, sizeof(src->genres)); }
                        if (dst->imdbRating <= 0 && src->imdbRating > 0) dst->imdbRating = src->imdbRating;
                    } else {
                        /* both empty or both have videos: prefer richer one */
                        if (newVideos && g_detailTmp.nvideos >= g_detail.nvideos) g_detail = g_detailTmp;
                        else if (!haveVideos) g_detail = g_detailTmp;
                    }
                    /* always backfill missing identity fields from original card */
                    if (!g_detail.meta.name[0] && fb.name[0]) snprintf(g_detail.meta.name, sizeof(g_detail.meta.name), "%s", fb.name);
                    if (!g_detail.meta.poster[0] && fb.poster[0]) snprintf(g_detail.meta.poster, sizeof(g_detail.meta.poster), "%s", fb.poster);
                    if (!g_detail.meta.background[0] && fb.background[0]) snprintf(g_detail.meta.background, sizeof(g_detail.meta.background), "%s", fb.background);
                    if (!g_detail.meta.description[0] && fb.description[0]) snprintf(g_detail.meta.description, sizeof(g_detail.meta.description), "%s", fb.description);
                    if (!g_detail.meta.releaseInfo[0] && fb.releaseInfo[0]) snprintf(g_detail.meta.releaseInfo, sizeof(g_detail.meta.releaseInfo), "%s", fb.releaseInfo);
                    if (!g_detail.meta.runtime[0] && fb.runtime[0]) snprintf(g_detail.meta.runtime, sizeof(g_detail.meta.runtime), "%s", fb.runtime);
                    if (g_detail.meta.ngenres == 0 && fb.ngenres > 0) { g_detail.meta.ngenres = fb.ngenres; memcpy(g_detail.meta.genres, fb.genres, sizeof(fb.genres)); }
                    if (g_detail.meta.imdbRating <= 0 && fb.imdbRating > 0) g_detail.meta.imdbRating = fb.imdbRating;
                    kc_build_seasons();
                    if (g_pendingVideoId[0]) kc_focus_episode(g_pendingVideoId);
                    trace_mark("kc meta videos=%d seasons=%d type=%s addon=%d", g_detail.nvideos, g_nseasons, g_detail.meta.type, rep.addonIdx);
                    if (g_detail.nvideos > 0 || strcmp(g_detail.meta.type, "series") != 0) g_detailErr[0] = '\0';
                    else if (rep.last) snprintf(g_detailErr, sizeof(g_detailErr), "Meta sem lista de episodios (videos=0)");
                } else {
                    if (g_detail.nvideos <= 0 && rep.last) snprintf(g_detailErr, sizeof(g_detailErr), "Detalhes indisponiveis (resposta invalida)");
                }
            } else {
                if (g_detail.nvideos <= 0 && rep.last) snprintf(g_detailErr, sizeof(g_detailErr), "Detalhes indisponiveis (addon offline)");
            }
            if (rep.last) g_detailLoading = 0;
            if (rep.body) free(rep.body);
        } else if (rep.kind == KC_REQ_STREAMS && g_streamBatch > 0 && rep.batch == g_streamBatch) {
            if (rep.ok && rep.body) {
                int cnt = 0, ign = 0;
                if (kc_streams_parse((const char *)rep.body, rep.len, rep.addonIdx, g_streamTmp, KC_MAX_STREAMS, &cnt, &ign) == 0) {
                    int i;
                    for (i = 0; i < cnt && g_nstreams < KC_MAX_STREAMS; i++) g_streams[g_nstreams++] = g_streamTmp[i];
                    g_streamIgnored += ign;
                } else {
                    g_streamFailed++;
                }
            } else {
                g_streamFailed++;
            }
            if (rep.last) {
                g_streamLoading = 0;
                if (g_nstreams == 0) {
                    if (g_streamFailed > 0) snprintf(g_streamErr, sizeof(g_streamErr), "Falha ao buscar streams (addon offline?)");
                    else snprintf(g_streamErr, sizeof(g_streamErr), "Nenhum link direto disponivel (torrents/P2P sao ignorados)");
                }
            }
            if (rep.body) free(rep.body);
        } else if (rep.kind == KC_REQ_STREAMS && g_refreshBatch > 0 && rep.batch == g_refreshBatch) {
            if (rep.ok && rep.body && !g_refreshReady) {
                int cnt = 0, ign = 0;
                if (kc_streams_parse((const char *)rep.body, rep.len, rep.addonIdx, g_streamTmp, KC_MAX_STREAMS, &cnt, &ign) == 0) {
                    int i;
                    for (i = 0; i < cnt; i++) {
                        const kc_stream_t *st = &g_streamTmp[i];
                        char spec[KC_SPEC_MAX]; const char *q; size_t n; int ishls;
                        if (!st->url[0]) continue;
                        spec[0] = '\0';
                        snprintf(spec, sizeof(spec), "%s", st->url);
                        if (st->headers[0]) snprintf(spec + strlen(spec), sizeof(spec) - strlen(spec), "|%s", st->headers);
                        q = strchr(st->url, '?'); n = q ? (size_t)(q - st->url) : strlen(st->url);
                        ishls = (n >= 5 && strncmp(st->url + n - 5, ".m3u8", 5) == 0) || (n >= 4 && strncmp(st->url + n - 4, ".m3u", 4) == 0);
                        if (ishls && !strstr(spec, "|Type=") && !strstr(spec, "&Type=") && !strstr(spec, "|type=") && !strstr(spec, "&type="))
                            snprintf(spec + strlen(spec), sizeof(spec) - strlen(spec), "|Type=hls");
                        memset(&g_refreshAction, 0, sizeof(g_refreshAction));
                        g_refreshAction.kind = KC_ACT_PLAY_CINEMA;
                        snprintf(g_refreshAction.spec, sizeof(g_refreshAction.spec), "%s", spec);
                        snprintf(g_refreshAction.title, sizeof(g_refreshAction.title), "%s", g_refreshName[0] ? g_refreshName : "Reproduzindo");
                        snprintf(g_refreshAction.contentType, sizeof(g_refreshAction.contentType), "%s", g_refreshType[0] ? g_refreshType : "tv");
                        snprintf(g_refreshAction.contentId, sizeof(g_refreshAction.contentId), "%s", g_refreshContentId);
                        snprintf(g_refreshAction.videoId, sizeof(g_refreshAction.videoId), "%s", g_refreshVideoId);
                        snprintf(g_refreshAction.contentName, sizeof(g_refreshAction.contentName), "%s", g_refreshName);
                        snprintf(g_refreshAction.poster, sizeof(g_refreshAction.poster), "%s", g_refreshPoster);
                        g_refreshReady = 1;
                        g_refreshPending = 0;
                        trace_mark("kc refresh stream ready id=%s vid=%s", g_refreshContentId, g_refreshVideoId);
                        break;
                    }
                } else {
                    g_refreshFailed = 1;
                }
            } else if (!rep.ok) {
                g_refreshFailed = 1;
            }
            if (rep.last && !g_refreshReady) {
                g_refreshPending = 0;
                g_refreshFailed = 1;
            }
            if (rep.body) free(rep.body);
        } else if (rep.kind == KC_REQ_SEARCH && g_searchBatch > 0 && rep.batch == g_searchBatch) {
            if (rep.ok && rep.body) {
                int cnt = 0;
                if (kc_catalog_parse((const char *)rep.body, rep.len, g_searchTmp, KC_MAX_METAS, &cnt) == 0) {
                    int i;
                    for (i = 0; i < cnt && g_nsearch < KC_MAX_METAS; i++) {
                        int j, dup = 0;
                        for (j = 0; j < g_nsearch; j++) {
                            if (strcmp(g_searchResults[j].id, g_searchTmp[i].id) == 0 && strcmp(g_searchResults[j].type, g_searchTmp[i].type) == 0) { dup = 1; break; }
                        }
                        if (!dup) g_searchResults[g_nsearch++] = g_searchTmp[i];
                    }
                } else {
                    g_searchFailed++;
                }
            } else {
                g_searchFailed++;
            }
            if (rep.last) {
                g_searchLoading = 0;
                if (g_nsearch == 0) {
                    if (g_searchFailed > 0 && g_searchFailed == g_searchNAddons) snprintf(g_searchErr, sizeof(g_searchErr), "Falha na busca (addons offline?)");
                    else snprintf(g_searchErr, sizeof(g_searchErr), "Nenhum resultado encontrado");
                }
            }
            if (rep.body) free(rep.body);
        } else if (rep.kind == KC_REQ_MANIFEST) {
            if (rep.addonIdx == g_addonPending) {
                g_addonPending = -1;
                {
                    const kc_addon_t *a = kc_addon_at(rep.addonIdx);
                    if (rep.ok) {
                        char msg[160];
                        snprintf(msg, sizeof(msg), "Addon \"%s\" adicionado", (a && a->name[0]) ? a->name : "sem nome");
                        kc_toast(msg, nowUs);
                    } else {
                        kc_toast("Falha ao carregar o manifest (URL ou rede)", nowUs);
                    }
                }
            }
            if (rep.ok && g_c.view == KC_VIEW_ROOT &&
                (g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES || g_c.tab == KC_TAB_LIVE) && g_c.nrefs <= 0) {
                kc_catalog_enter(g_c.tab, nowUs);
            }
            if (rep.body) free(rep.body);
        } else {
            if (rep.body) free(rep.body);
        }
    }
    (void)nowUs;
}


void kc_ui_input(uint32_t pressed, uint32_t held, uint64_t nowUs, KcAction *act) {
    (void)held;
    if (!act) return;
    act->kind = KC_ACT_NONE;
    act->spec[0] = '\0';
    act->chan = -1;
    act->title[0] = '\0';
    act->contentId[0] = '\0';
    act->videoId[0] = '\0';
    act->contentType[0] = '\0';
    act->contentName[0] = '\0';
    act->poster[0] = '\0';
    act->resumeSec = 0.0;

    if (ime_active()) {
        ime_input(pressed, held, nowUs);
        return;
    }

    if (g_c.confirmExit) {
        if (pressed & ORBIS_PAD_BUTTON_CROSS) { act->kind = KC_ACT_EXIT; return; }
        if (pressed & ORBIS_PAD_BUTTON_CIRCLE) { g_c.confirmExit = 0; return; }
        return;
    }

    if (g_c.tab == KC_TAB_ADDONS && g_addonConfirm >= 0) {
        kc_input_addons(pressed, nowUs, act);
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_OPTIONS) {
        g_c.confirmExit = 1;
        return;
    }

    if (g_c.focus == 1) {
        if (pressed & ORBIS_PAD_BUTTON_UP) {
            g_c.sideSel = (g_c.sideSel + (KC_TAB_COUNT + 1) - 1) % (KC_TAB_COUNT + 1);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_DOWN) {
            g_c.sideSel = (g_c.sideSel + 1) % (KC_TAB_COUNT + 1);
            return;
        }
        if (pressed & ORBIS_PAD_BUTTON_CROSS) {
            if (g_c.sideSel == KC_TAB_COUNT) {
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
        /* Task 12: let series detail/streams own L1/R1 when needed */
        if (g_c.view == KC_VIEW_ROOT && !(g_c.tab == KC_TAB_ADDONS && g_addonConfirm >= 0)) {
            int dir = (pressed & ORBIS_PAD_BUTTON_R1) ? 1 : -1;
            g_c.tab = (KcTab)((g_c.tab + KC_TAB_COUNT + dir) % KC_TAB_COUNT);
            g_c.sideSel = (int)g_c.tab;
            g_c.view = KC_VIEW_ROOT;
            kc_tab_enter(g_c.tab);
            return;
        }
    }

    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
        if (g_c.view != KC_VIEW_ROOT) {
            kc_view_back();
            return;
        }
        if (g_c.tab == KC_TAB_LIVE && g_c.tvInChannels) {
            g_c.tvInChannels = 0;
            return;
        }
        act->kind = KC_ACT_TO_CHOOSE;
        return;
    }

    if (pressed & ORBIS_PAD_BUTTON_LEFT) {
        if (g_c.view == KC_VIEW_ROOT) {
            if (g_c.tab == KC_TAB_LIVE) {
                /* kc_input_catalog handles LEFT for TV categories/grid. */
            } else if (g_c.tab == KC_TAB_MOVIES || g_c.tab == KC_TAB_SERIES) {
                /* kc_input_catalog handles left edge (col 0 -> sidebar). */
            } else if (g_c.tab == KC_TAB_SEARCH) {
                /* kc_input_search handles left edge (col 0 -> sidebar). */
            } else {
                g_c.focus = 1;
                g_c.sideSel = (int)g_c.tab;
                return;
            }
        }
    }

    kc_input_tab(pressed, held, nowUs, act);
}

static void kc_draw_toast(Gfx *g, uint64_t nowUs) {
    int w, x, y;
    if (!g || !g_c.toast[0]) return;
    if (nowUs >= g_c.toastUntilUs) return;
    w = gfx_text_w(g_c.toast, 2) + 56;
    if (w < 260) w = 260;
    x = (1920 - w) / 2;
    y = 980;
    kc_panel(g, x, y, w, 54, 12, KC_CARD);
    gfx_rect(g, x, y, w, 2, KC_LINE);
    gfx_rect(g, x, y + 52, w, 2, KC_LINE);
    gfx_rect(g, x, y, 2, 54, KC_LINE);
    gfx_rect(g, x + w - 2, y, 2, 54, KC_LINE);
    gfx_text(g, x + 28, y + 18, g_c.toast, 2, KC_TXT);
}

void kc_ui_draw(Gfx *g, uint64_t nowUs) {
    if (!g) return;
    gfx_clear(g, KC_BG);

    draw_sidebar(g);
    draw_header(g);

    if (g_c.view == KC_VIEW_ROOT) kc_draw_root(g, nowUs);
    else if (g_c.view == KC_VIEW_DETAILS) kc_draw_details(g, nowUs);
    else if (g_c.view == KC_VIEW_STREAMS) kc_draw_streams(g, nowUs);
    else kc_draw_root(g, nowUs);

    kc_draw_toast(g, nowUs);
    draw_hints(g);
    if (ime_active()) ime_draw(g, nowUs);
    if (g_c.confirmExit) draw_confirm_exit(g);
}

void kc_hud_draw(Gfx *g, int origin, uint64_t nowUs) {
    int W, H;
    double cur = 0, dur = 0;
    int paused;
    int vw = 0, vh = 0, vhw = 0;
    char title[160];
    const char *state;
    GfxColor stc;
    (void)nowUs;
    if (!g) return;
    W = g->width; H = g->height;
    player_progress(&cur, &dur);
    paused = player_is_paused();

    gfx_rect_a(g, 0, H - 210, W, 210, KC_INK, 150);
    gfx_rect_a(g, 0, H - 140, W, 140, KC_INK, 170);

    if (origin == KC_ORIGIN_IPTV) {
        if (!httpd_chan_get(httpd_chan_current(), title, (int)sizeof(title), NULL, 0)) snprintf(title, sizeof(title), "TV ao Vivo");
        state = "AO VIVO";
        stc = KC_GREEN;
    } else {
        snprintf(title, sizeof(title), "%s", g_playTitle[0] ? g_playTitle : "Reproduzindo");
        state = paused ? "Pausado" : "Reproduzindo";
        stc = paused ? KC_GOLD : KC_TXT;
    }
    kc_clip(title, (int)sizeof(title), W - 160, 4);
    kc_text_shadow(g, 80, H - 190, title, 4, KC_TXT);
    gfx_circle_a(g, 86, H - 118, 6, stc, 255);
    gfx_text(g, 104, H - 128, state, 3, stc);

    if (player_video_info(&vw, &vh, &vhw)) {
        char q[64];
        const char *tier = vh >= 1000 ? "1080p" : (vh >= 700 ? "720p" : (vh >= 470 ? "480p" : "SD"));
        snprintf(q, sizeof(q), "%s %s", tier, vhw ? "HW" : "SW");
        gfx_text(g, 280, H - 128, q, 2, KC_MUT);
    }

    {
        UiHint h[7]; int n = 0;
        h[n].b = UI_CROSS; h[n++].label = paused ? "Continuar" : "Pausar";
        h[n].b = UI_CIRCLE; h[n++].label = "Parar";
        if (origin == KC_ORIGIN_IPTV) {
            h[n].b = UI_UPDOWN; h[n++].label = "Canal";
            h[n].b = UI_SQUARE; h[n++].label = "Favorito";
        } else {
            h[n].b = UI_LEFTRIGHT; h[n++].label = "15s";
            h[n].b = UI_L1; h[n++].label = "-60s";
            h[n].b = UI_R1; h[n++].label = "+60s";
        }
        h[n].b = UI_OPTIONS; h[n++].label = "Mais";
        ui_hints(g, W - 80, H - 128, h, n, 2, KC_MUT, 2);
    }

    {
        int barX = 80, barW = W - 160, barY = H - 70, barH = 8;
        if (dur > 0) {
            float p = (float)(cur / dur); if (p < 0) p = 0; if (p > 1) p = 1;
            int fw = (int)(barW * p);
            char curS[24], durS[24];
            gfx_round_a(g, barX, barY, barW, barH, barH / 2, KC_LINE, 255);
            if (fw > barH) gfx_round_a(g, barX, barY, fw, barH, barH / 2, KC_ACCENT, 255);
            gfx_circle_a(g, barX + fw, barY + barH / 2, 10, KC_TXT, 255);
            gfx_circle_a(g, barX + fw, barY + barH / 2, 4, KC_ACCENT, 255);
            kc_fmt_time(cur, curS, (int)sizeof(curS));
            kc_fmt_time(dur, durS, (int)sizeof(durS));
            kc_text_shadow(g, barX, barY + 20, curS, 3, KC_TXT);
            kc_text_shadow(g, barX + barW - gfx_text_w(durS, 3), barY + 20, durS, 3, KC_MUT);
        } else if (!player_opening()) {
            gfx_round_a(g, barX, barY, barW, barH, barH / 2, KC_ACCENT, 255);
            gfx_text(g, barX, barY + 20, "AO VIVO", 3, KC_GREEN);
        }
    }

    if (player_buffering()) {
        int pw = 560, ph = 150, px = (W - pw) / 2, py = (H - ph) / 2 - 40;
        char b[80];
        gfx_round_a(g, px, py, pw, ph, 22, KC_CARD, 245);
        gfx_rect(g, px, py, pw, 2, KC_LINE); gfx_rect(g, px, py + ph - 2, pw, 2, KC_LINE);
        gfx_rect(g, px, py, 2, ph, KC_LINE); gfx_rect(g, px + pw - 2, py, 2, ph, KC_LINE);
        snprintf(b, sizeof(b), "Bufferizando  %d%%", player_buffer_pct());
        kc_text_center(g, px + pw / 2, py + 34, b, 4, KC_TXT);
        {
            int gx = px + 50, gy = py + 96, gw = pw - 100;
            int fillw = gw * player_buffer_pct() / 100;
            if (fillw < 0) fillw = 0; if (fillw > gw) fillw = gw;
            gfx_round_a(g, gx, gy, gw, 10, 5, KC_LINE, 255);
            if (fillw > 0) gfx_round_a(g, gx, gy, fillw, 10, 5, KC_ACCENT, 255);
        }
    }
}

void kc_connecting_draw(Gfx *g, const char *status, uint64_t nowUs) {
    int phase;
    char msg[220];
    if (!g) return;
    gfx_clear(g, KC_BG);
    {
        int cx = g->width / 2;
        gfx_text_tr(g, cx - 170, 280, "KAOS", 6, KC_TXT, 3);
        gfx_text_tr(g, cx - 170 + gfx_text_tr_w("KAOS", 6, 3) + 12, 280, "CINE", 6, KC_ACCENT, 3);
    }
    kc_panel(g, 550, 420, 820, 250, 24, KC_CARD);
    kc_text_center(g, 960, 470, "Conectando ao stream...", 4, KC_TXT);
    snprintf(msg, sizeof(msg), "%s", (status && status[0]) ? status : "Preparando reproducao");
    kc_clip(msg, (int)sizeof(msg), 740, 2);
    kc_text_center(g, 960, 540, msg, 2, KC_MUT);
    phase = (int)((nowUs / 300000ULL) % 3);
    gfx_circle_a(g, 930, 610, 7, phase == 0 ? KC_ACCENT : KC_LINE, 255);
    gfx_circle_a(g, 960, 610, 7, phase == 1 ? KC_ACCENT : KC_LINE, 255);
    gfx_circle_a(g, 990, 610, 7, phase == 2 ? KC_ACCENT : KC_LINE, 255);
    {
        UiHint h; h.b = UI_CIRCLE; h.label = "Cancelar";
        ui_hints(g, 960, 700, &h, 1, 2, KC_MUT, 1);
    }
}



