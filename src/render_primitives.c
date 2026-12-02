#include "render_primitives.h"

#include <math.h>
#include <string.h>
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

/* Same destination-sampled nearest-neighbour mapping as the SDK's
 * ki_td_soft_rgba_nearest, so output is byte-identical, plus one shortcut:
 * when consecutive screen rows sample the same source row and the previous
 * row was written entirely with opaque pixels, the row is copied instead of
 * resampled. Upscaled painted plates and backdrops hit this on most rows. */
static bool render_image_fast(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, float x, float y,
                              const ki_td_rgba8 *image, int width,
                              int height, float alpha)
{
    enum { CHUNK = 2048 };
    int columns[CHUNK];
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int ox, oy, right, bottom, left, top;
    float opacity;
    if (!canvas || !canvas->px || !view || !ki_td_rgba8_is_valid(image) ||
        width <= 0 || height <= 0 || !isfinite(alpha) || alpha <= 0.0f ||
        !isfinite(view->scale) || view->scale <= 0.0f ||
        view->scale > 64.0f || !isfinite(x) || !isfinite(y) ||
        fabsf(x) > 65536.0f || fabsf(y) > 65536.0f ||
        width > 65536 || height > 65536 ||
        view->origin_x < -1048576 || view->origin_x > 1048576 ||
        view->origin_y < -1048576 || view->origin_y > 1048576 ||
        view->offset_x < -1048576 || view->offset_x > 1048576 ||
        view->offset_y < -1048576 || view->offset_y > 1048576 ||
        canvas->clip_x0 < 0 || canvas->clip_y0 < 0 ||
        canvas->clip_x1 > canvas->w || canvas->clip_y1 > canvas->h)
        return false;
    opacity = alpha > 1.0f ? 1.0f : alpha;
    ox = ki_td_screen_x(view, x);
    oy = ki_td_screen_y(view, y);
    right = ki_td_screen_x(view, x + (float)width);
    bottom = ki_td_screen_y(view, y + (float)height);
    left = ox < canvas->clip_x0 ? canvas->clip_x0 : ox;
    top = oy < canvas->clip_y0 ? canvas->clip_y0 : oy;
    if (right > canvas->clip_x1) right = canvas->clip_x1;
    if (bottom > canvas->clip_y1) bottom = canvas->clip_y1;
    if (right <= left || bottom <= top) return true;
    for (int start = left; start < right;) {
        int count = right - start > CHUNK ? CHUNK : right - start;
        int previous_sy = -1;
        bool previous_opaque = false;
        for (int i = 0; i < count; ++i) {
            double logical = floor(((double)start + i - ox) / view->scale);
            if (logical >= width) logical = width - 1;
            columns[i] = (int)(logical * image->width / width);
        }
        for (int py = top; py < bottom; ++py) {
            double logical = floor(((double)py - oy) / view->scale);
            if (logical >= height) logical = height - 1;
            int sy = (int)(logical * image->height / height);
            uint32_t *out = canvas->px + (size_t)py * (size_t)canvas->w +
                            (size_t)start;
            if (sy == previous_sy && previous_opaque) {
                (void)memcpy(out, out - canvas->w,
                             (size_t)count * sizeof *out);
                continue;
            }
            const uint8_t *row = image->pixels + (size_t)sy * image->stride;
            bool opaque = opacity == 1.0f;
            for (int i = 0; i < count; ++i) {
                const uint8_t *pixel = row + (size_t)columns[i] * 4u;
                if (pixel[3] == 0u) { opaque = false; continue; }
                uint32_t rgb = UINT32_C(0xff000000) |
                    (uint32_t)pixel[0] << 16 | (uint32_t)pixel[1] << 8 |
                    pixel[2];
                if (pixel[3] == 255u && opacity == 1.0f) out[i] = rgb;
                else {
                    unsigned int a = (unsigned int)(
                        opacity * ((float)pixel[3] / 255.0f) * 256.0f + 0.5f);
                    out[i] = blend(out[i], rgb, a);
                    opaque = false;
                }
            }
            previous_sy = sy;
            previous_opaque = opaque;
        }
        start += count;
    }
    return true;
}

void game_render_image(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, float x, float y,
                       const ki_td_rgba8 *image, int width, int height,
                       float alpha)
{
    if (!render_image_fast(renderer, view, x, y, image, width, height, alpha))
        ki_td_soft_rgba_nearest(renderer, view, x, y, image, width, height,
                                alpha);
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
