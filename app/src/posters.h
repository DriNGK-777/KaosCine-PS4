#ifndef KAOSCINE_POSTERS_H
#define KAOSCINE_POSTERS_H

#include "gfx.h"

void poster_init(void);
void poster_tick(void);
void poster_request(const char *url);
int poster_draw(Gfx *g, int x, int y, int w, int h, const char *url);

#endif
