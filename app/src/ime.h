#ifndef KC_IME_H
#define KC_IME_H

#include <stdint.h>
#include "gfx.h"

void ime_init(void);
int ime_open(const char *title, const char *initial, int maxLen);
int ime_active(void);
int ime_poll(char *out, int cap);
void ime_input(uint32_t pressed, uint32_t held, uint64_t nowUs);
void ime_draw(Gfx *g, uint64_t nowUs);

#endif
