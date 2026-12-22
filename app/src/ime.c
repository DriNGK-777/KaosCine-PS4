#include "ime.h"
#include "kc_core.h"
#include "kc_theme.h"
#include "ui.h"

#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <orbis/Pad.h>

#ifdef KC_USE_NATIVE_IME
#include <orbis/ImeDialog.h>
#include <orbis/libkernel.h>
#include <wchar.h>
static int g_native = 0;
static wchar_t g_wbuf[256];
static int g_done = 0; /* 0 open, 1 submit, -1 cancel */
#endif

typedef enum { IME_ABC = 0, IME_ABC_UP = 1, IME_SYM = 2 } ImeMode;

static int g_inited = 0;
static int g_active = 0;
static int g_doneState = 0; /* 0 none/open, 1 submit, -1 cancel */
static char g_title[96];
static KcText g_text;
static int g_row = 0;
static int g_col = 0;
static ImeMode g_mode = IME_ABC;
static uint64_t g_backspaceNextUs = 0;
static int g_backspaceHeld = 0;

static const char *ROW_ABC[3] = { "abcdefghij", "klmnopqrst", "uvwxyz0123" };
static const char *ROW_ABC_UP[3] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ0123" };
static const char *ROW_SYM[3] = { ":/.-_?=&%#", "+@,~()[]!*", "0123456789" };

static int row_cols(int row) { return row < 3 ? 10 : 6; }

static const char *row_str(int row) {
    if (row < 0 || row > 2) return "";
    if (g_mode == IME_SYM) return ROW_SYM[row];
    if (g_mode == IME_ABC_UP) return ROW_ABC_UP[row];
    return ROW_ABC[row];
}

static void clamp_col(void) {
    int cols = row_cols(g_row);
    if (g_col < 0) g_col = 0;
    if (g_col >= cols) g_col = cols - 1;
}

static void move_cursor(int drow, int dcol) {
    int oldCols = row_cols(g_row);
    int newRow = g_row + drow;
    if (newRow < 0) newRow = 3;
    if (newRow > 3) newRow = 0;
    if (dcol != 0) {
        int cols = row_cols(g_row);
        g_col = (g_col + dcol + cols) % cols;
        return;
    }
    g_row = newRow;
    {
        int newCols = row_cols(g_row);
        if (oldCols <= 0) oldCols = 1;
        g_col = g_col * newCols / oldCols;
        clamp_col();
    }
}

static void close_state(void) {
    g_active = 0;
#ifdef KC_USE_NATIVE_IME
    g_native = 0;
#endif
}

static void submit(void) {
    g_doneState = 1;
    close_state();
}

static void cancel(void) {
    g_doneState = -1;
    close_state();
}

static void insert_char(char c) {
    char s[2];
    s[0] = c;
    s[1] = '\0';
    kc_text_insert(&g_text, s);
}

static void activate_key(void) {
    if (g_row >= 0 && g_row <= 2) {
        const char *rs = row_str(g_row);
        if (g_col >= 0 && g_col < 10 && rs[g_col]) insert_char(rs[g_col]);
        return;
    }
    switch (g_col) {
        case 0: /* mode */
            if (g_mode == IME_ABC) g_mode = IME_ABC_UP;
            else if (g_mode == IME_ABC_UP) g_mode = IME_ABC;
            else g_mode = IME_ABC;
            break;
        case 1: /* sym/123 */
            if (g_mode == IME_SYM) g_mode = IME_ABC;
            else g_mode = IME_SYM;
            break;
        case 2: /* space */
            kc_text_insert(&g_text, " ");
            break;
        case 3: /* backspace */
            kc_text_backspace(&g_text);
            break;
        case 4: /* OK */
            submit();
            break;
        case 5: /* cancel */
            cancel();
            break;
        default:
            break;
    }
}

static const char *key_label(int row, int col, char *tmp, size_t cap) {
    if (row >= 0 && row <= 2) {
        const char *rs = row_str(row);
        if (col < 0 || col >= 10) return "";
        tmp[0] = rs[col];
        tmp[1] = '\0';
        (void)cap;
        return tmp;
    }
    switch (col) {
        case 0:
            if (g_mode == IME_ABC) return "Aa";
            if (g_mode == IME_ABC_UP) return "aA";
            return "abc";
        case 1: return g_mode == IME_SYM ? "abc" : "123";
        case 2: return "Espaco";
        case 3: return "Apagar";
        case 4: return "OK";
        case 5: return "Cancelar";
        default: return "";
    }
}

void ime_init(void) {
    if (g_inited) return;
    g_inited = 1;
    g_active = 0;
    g_doneState = 0;
    g_title[0] = '\0';
    kc_text_init(&g_text, KC_TEXT_MAX - 1, "");
    g_row = 0; g_col = 0; g_mode = IME_ABC;
    g_backspaceNextUs = 0; g_backspaceHeld = 0;
#ifdef KC_USE_NATIVE_IME
    g_native = 0;
    g_wbuf[0] = 0;
    g_done = 0;
#endif
}

int ime_open(const char *title, const char *initial, int maxLen) {
    if (!g_inited) ime_init();
    g_doneState = 0;
    memset(g_title, 0, sizeof(g_title));
    if (title) snprintf(g_title, sizeof(g_title), "%s", title);
    if (maxLen < 1) maxLen = 1;
    if (maxLen > KC_TEXT_MAX - 1) maxLen = KC_TEXT_MAX - 1;
    kc_text_init(&g_text, maxLen, initial ? initial : "");
    g_row = 0;
    g_col = 0;
    g_mode = IME_ABC;
    g_backspaceNextUs = 0;
    g_backspaceHeld = 0;
#ifdef KC_USE_NATIVE_IME
    /* Native IME path */
    memset(g_wbuf, 0, sizeof(g_wbuf));
    if (initial && initial[0]) {
        mbstowcs(g_wbuf, initial, 255);
        g_wbuf[255] = 0;
    }
    {
        OrbisImeDialogSetting setting;
        OrbisImeSettingExtended ext;
        memset(&setting, 0, sizeof(setting));
        memset(&ext, 0, sizeof(ext));
        setting.userId = 0xFE;
        setting.type = ORBIS_TYPE_TYPE_URL;
        setting.maxTextLength = (uint32_t)maxLen;
        setting.inputTextBuffer = g_wbuf;
        if (sceImeDialogInit(&setting, &ext) == 0) {
            g_native = 1;
            g_active = 1;
            g_done = 0;
            return 1;
        }
    }
    g_native = 0;
#endif
    g_active = 1;
    return 0;
}

int ime_active(void) {
#ifdef KC_USE_NATIVE_IME
    if (g_native) {
        OrbisDialogStatus st = sceImeDialogGetStatus();
        if (st == ORBIS_DIALOG_STATUS_STOPPED) {
            OrbisDialogResult res;
            memset(&res, 0, sizeof(res));
            sceImeDialogGetResult(&res);
            if (res.endstatus == ORBIS_DIALOG_OK) {
                char tmp[KC_TEXT_MAX];
                memset(tmp, 0, sizeof(tmp));
                wcstombs(tmp, g_wbuf, sizeof(tmp) - 1);
                tmp[sizeof(tmp) - 1] = '\0';
                kc_text_init(&g_text, KC_TEXT_MAX - 1, tmp);
                g_done = 1;
            } else {
                g_done = -1;
            }
            sceImeDialogTerm();
            g_native = 0;
            g_active = 0;
            g_doneState = g_done;
        }
        return g_active;
    }
#endif
    return g_active;
}

int ime_poll(char *out, int cap) {
#ifdef KC_USE_NATIVE_IME
    if (g_native) {
        (void)ime_active();
        if (g_native) return 0;
        /* native finished: fall through to report result */
    }
#endif
    if (g_doneState == 1) {
        if (out && cap > 0) {
            snprintf(out, (size_t)cap, "%s", g_text.buf);
        }
        g_doneState = 0;
        g_active = 0;
        return 1;
    }
    if (g_doneState == -1) {
        g_doneState = 0;
        g_active = 0;
        return -1;
    }
    return g_active ? 0 : 0;
}

void ime_input(uint32_t pressed, uint32_t held, uint64_t nowUs) {
#ifdef KC_USE_NATIVE_IME
    if (g_native) { (void)pressed; (void)held; (void)nowUs; return; }
#endif
    if (!g_active) return;

    if (pressed & ORBIS_PAD_BUTTON_LEFT)  move_cursor(0, -1);
    if (pressed & ORBIS_PAD_BUTTON_RIGHT) move_cursor(0, 1);
    if (pressed & ORBIS_PAD_BUTTON_UP)    move_cursor(-1, 0);
    if (pressed & ORBIS_PAD_BUTTON_DOWN)  move_cursor(1, 0);

    if (pressed & ORBIS_PAD_BUTTON_CROSS) {
        activate_key();
        return;
    }
    if (pressed & ORBIS_PAD_BUTTON_CIRCLE) {
        cancel();
        return;
    }

    /* Square = backspace, hold repeats after 400ms every 150ms */
    if (pressed & ORBIS_PAD_BUTTON_SQUARE) {
        kc_text_backspace(&g_text);
        g_backspaceHeld = 1;
        g_backspaceNextUs = nowUs + 400000ULL;
        return;
    }
    if (held & ORBIS_PAD_BUTTON_SQUARE) {
        if (g_backspaceHeld && nowUs >= g_backspaceNextUs) {
            kc_text_backspace(&g_text);
            g_backspaceNextUs = nowUs + 150000ULL;
        }
    } else {
        g_backspaceHeld = 0;
    }
}

static void draw_key(Gfx *g, int x, int y, int w, int h, const char *label, int focused) {
    GfxColor bg = focused ? KC_ACCENT : KC_CARD_HI;
    GfxColor fg = KC_TXT;
    int tw, tx, ty, scale;
    scale = (strlen(label) > 1) ? 3 : 4;
    gfx_round_a(g, x, y, w, h, 12, bg, 255);
    tw = gfx_text_w(label, scale);
    tx = x + (w - tw) / 2;
    ty = y + (h - scale * 8) / 2;
    gfx_text(g, tx, ty, label, scale, fg);
}

void ime_draw(Gfx *g, uint64_t nowUs) {
#ifdef KC_USE_NATIVE_IME
    if (g_native) return;
#endif
    if (!g_active || !g) return;

    {
        int panelX = 140;
        int panelY = 250;
        int panelW = 1640;
        int panelH = 760;
        int pad = 36;
        int gap = 14;
        int keyH = 108;
        int gridX = panelX + pad;
        int gridW = panelW - pad * 2;
        int keyW = (gridW - gap * 9) / 10;
        int row3W = (gridW - gap * 5) / 6;
        int fieldY = panelY + 92;
        int fieldH = 84;
        int rowsY = fieldY + fieldH + 34;
        char tmp[2];
        UiHint hints[3];

        gfx_round_a(g, panelX, panelY, panelW, panelH, 28, KC_CARD, 245);
        gfx_text(g, panelX + pad, panelY + 30, g_title[0] ? g_title : "Teclado", 4, KC_MUT);

        /* text field */
        gfx_round_a(g, gridX, fieldY, gridW, fieldH, 12, KC_SIDE, 255);
        gfx_text(g, gridX + 20, fieldY + 28, g_text.buf, 3, KC_TXT);
        /* cursor blink */
        if (((nowUs / 500000ULL) % 2ULL) == 0ULL) {
            int cx = gridX + 20 + gfx_text_w(g_text.buf, 3);
            gfx_rect(g, cx + 4, fieldY + 20, 5, 44, KC_ACCENT2);
        }

        for (int row = 0; row < 3; row++) {
            for (int col = 0; col < 10; col++) {
                int x = gridX + col * (keyW + gap);
                int y = rowsY + row * (keyH + gap);
                const char *lab = key_label(row, col, tmp, sizeof(tmp));
                draw_key(g, x, y, keyW, keyH, lab, (g_row == row && g_col == col));
            }
        }
        for (int col = 0; col < 6; col++) {
            int x = gridX + col * (row3W + gap);
            int y = rowsY + 3 * (keyH + gap);
            const char *lab = key_label(3, col, tmp, sizeof(tmp));
            draw_key(g, x, y, row3W, keyH, lab, (g_row == 3 && g_col == col));
        }

        hints[0].b = UI_CROSS; hints[0].label = "Selecionar";
        hints[1].b = UI_CIRCLE; hints[1].label = "Cancelar";
        hints[2].b = UI_SQUARE; hints[2].label = "Apagar";
        ui_hints(g, panelX + pad, panelY + panelH - 56, hints, 3, 3, KC_MUT, 0);
    }
}