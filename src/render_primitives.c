#include "render_primitives.h"

#include <math.h>
#include <stdint.h>

/* Two independent 16-bit lanes reproduce the renderer's integer blend,
 * including destination alpha, without per-channel floating-point work. */
static uint32_t blend(uint32_t destination, uint32_t source, unsigned int alpha)
{
    const uint32_t mask = UINT32_C(0x00ff00ff);
    uint32_t inverse = 256u - alpha;
    uint32_t rb = ((source & mask) * alpha +
                   (destination & mask) * inverse) >> 8;
    uint32_t ag = (((source >> 8) & mask) * alpha +
                   ((destination >> 8) & mask) * inverse) >> 8;
    return (rb & mask) | ((ag & mask) << 8);
}

void game_render_image(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, float x, float y,
                       const ki_td_rgba8 *image, int width, int height,
                       float alpha)
{
    ki_td_soft_rgba_nearest(renderer, view, x, y, image, width, height, alpha);
}

static bool fill_rect(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      float x, float y, float width, float height,
                      uint32_t color, float alpha)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    if (!canvas || !canvas->px || !view || view->logical_width <= 0 ||
        view->logical_height <= 0 || !isfinite(view->scale) ||
        view->scale <= 0.0f || view->scale > 8.0f ||
        !isfinite(x) || !isfinite(y) || fabsf(x) > 8192.0f || fabsf(y) > 8192.0f ||
        !isfinite(width) || !isfinite(height) || width <= 0.0f || height <= 0.0f ||
        width > 4096.0f || height > 4096.0f || !isfinite(alpha) || alpha <= 0.0f ||
        view->origin_x < -1048576 || view->origin_x > 1048576 ||
        view->origin_y < -1048576 || view->origin_y > 1048576 ||
        view->offset_x < -1048576 || view->offset_x > 1048576 ||
        view->offset_y < -1048576 || view->offset_y > 1048576 ||
        canvas->clip_x0 < 0 || canvas->clip_y0 < 0 ||
        canvas->clip_x1 > canvas->w || canvas->clip_y1 > canvas->h)
        return false;
    if (alpha > 1.0f) alpha = 1.0f;
    int left = ki_td_screen_x(view, x);
    int top = ki_td_screen_y(view, y);
    float right = (float)left + width * view->scale;
    float bottom = (float)top + height * view->scale;
    int edge_x = (int)floorf(right);
    int edge_y = (int)floorf(bottom);
    float coverage_x = right - (float)edge_x;
    float coverage_y = bottom - (float)edge_y;
    int last_x = (int)ceilf(right);
    int last_y = (int)ceilf(bottom);
    if (left < canvas->clip_x0) left = canvas->clip_x0;
    if (top < canvas->clip_y0) top = canvas->clip_y0;
    if (last_x > canvas->clip_x1) last_x = canvas->clip_x1;
    if (last_y > canvas->clip_y1) last_y = canvas->clip_y1;
    int solid_end = last_x < edge_x ? last_x : edge_x;
    uint32_t source = UINT32_C(0xff000000) | (color & UINT32_C(0x00ffffff));
    for (int py = top; py < last_y; ++py) {
        float cy = py == edge_y ? coverage_y : 1.0f;
        unsigned int row_alpha = (unsigned int)(alpha * cy * 256.0f + 0.5f);
        unsigned int final_alpha = (unsigned int)(alpha * coverage_x * cy * 256.0f + 0.5f);
        uint32_t *destination = canvas->px + (size_t)py * (size_t)canvas->w;
        if (row_alpha == 256u) {
            for (int px = left; px < solid_end; ++px) destination[px] = source;
        } else {
            for (int px = left; px < solid_end; ++px)
                destination[px] = blend(destination[px], source, row_alpha);
        }
        if (edge_x >= left && edge_x < last_x)
            destination[edge_x] = blend(destination[edge_x], source, final_alpha);
    }
    return true;
}

void game_render_rect(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      float x, float y, float width, float height,
                      uint32_t color, float alpha)
{
    if (!fill_rect(renderer, view, x, y, width, height, color, alpha))
        ki_td_soft_fill_rect(renderer, view, x, y, width, height, color, alpha);
}
