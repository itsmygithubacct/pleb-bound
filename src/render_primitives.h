#ifndef PLEB_BOUND_RENDER_PRIMITIVES_H
#define PLEB_BOUND_RENDER_PRIMITIVES_H

#include "kilix_top_down.h"

/* Bounded, allocation-free scenery/sprite drawing. Unusual dimensions or
 * view scales retain the shared renderer's general path. */
void game_render_image(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, float x, float y,
                       const ki_td_rgba8 *image, int width, int height,
                       float alpha);

void game_render_rect(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      float x, float y, float width, float height,
                      uint32_t color, float alpha);

#endif
