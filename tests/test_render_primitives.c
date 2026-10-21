#include "render_primitives.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    enum { WIDTH = 150, HEIGHT = 130, STRIDE = 80 };
    const float scales[] = {0.75f, 9.0f, 1.0f, 1.009f, 1.011f, 1.48f, 2.0f, 2.962963f, 3.5f, 8.0f};
    const float alphas[] = {1.0f, 0.78f, 0.01f, 0.0f, 1.5f};
    const float positions[] = {-17.5f, -3.0f, 0.0f, 4.25f, 100.0f};
    uint8_t pixels[STRIDE * 13] = {0};
    ki_td_rgba8 image = {pixels, 17, 13, STRIDE};
    ki_td_soft_renderer reference = {0}, actual = {0};
    ki_td_fit_spec spec;
    ki_td_view view;
    unsigned int cases = 0u;
    if (!ki_td_soft_renderer_init(&reference, WIDTH, HEIGHT) ||
        !ki_td_soft_renderer_init(&actual, WIDTH, HEIGHT) ||
        !ki_td_fit_spec_init(&spec, WIDTH, HEIGHT, WIDTH, HEIGHT) ||
        !ki_td_view_fit(&view, &spec))
        return EXIT_FAILURE;
    for (int y = 0; y < 13; ++y)
        for (int x = 0; x < 17; ++x) {
            pixels[y * STRIDE + x * 4] = (uint8_t)(x * 17 + y * 11);
            pixels[y * STRIDE + x * 4 + 1] = (uint8_t)(x * 7 + y * 31);
            pixels[y * STRIDE + x * 4 + 2] = (uint8_t)(x * 41 + y * 5);
            pixels[y * STRIDE + x * 4 + 3] = (uint8_t)(x % 3 == 0 ? 255 : 8 + (x * 17 + y * 11) % 248);
        }
    for (size_t scale = 0; scale < sizeof scales / sizeof scales[0]; ++scale)
        for (size_t pos = 0; pos < sizeof positions / sizeof positions[0]; ++pos)
            for (size_t opacity = 0; opacity < sizeof alphas / sizeof alphas[0]; ++opacity)
            for (int resized = 0; resized < 2; ++resized)
            for (int clipped = 0; clipped < 2; ++clipped) {
                view.scale = scales[scale];
                view.offset_x = -5;
                view.offset_y = 7;
                for (int i = 0; i < WIDTH * HEIGHT; ++i)
                    actual.canvas.px[i] = reference.canvas.px[i] =
                        UINT32_C(0x12345678) + (uint32_t)i * UINT32_C(876123);
                sr_canvas_set_clip(&reference.canvas, clipped ? 3 : 0, clipped ? 4 : 0,
                                   clipped ? 51 : WIDTH, clipped ? 70 : HEIGHT);
                sr_canvas_set_clip(&actual.canvas, clipped ? 3 : 0, clipped ? 4 : 0,
                                   clipped ? 51 : WIDTH, clipped ? 70 : HEIGHT);
                float y = positions[(pos + 2u) % (sizeof positions / sizeof positions[0])];
                int width = resized ? 31 : image.width;
                int height = resized ? 7 : image.height;
                game_render_image(&actual, &view, positions[pos], y, &image,
                                  width, height, alphas[opacity]);
                ki_td_soft_rgba_resized(&reference, &view, positions[pos], y,
                                       &image, width, height, alphas[opacity]);
                if ((view.scale == 1.0f || view.scale == 2.0f || view.scale > 8.0f) &&
                    memcmp(actual.canvas.px, reference.canvas.px,
                           WIDTH * HEIGHT * sizeof(uint32_t)) != 0) {
                    fprintf(stderr, "FAIL image scale=%g position=%zu clipped=%d alpha=%g resized=%d\n",
                            (double)view.scale, pos, clipped, (double)alphas[opacity], resized);
                    return EXIT_FAILURE;
                }
                for (int i = 0; i < WIDTH * HEIGHT; ++i)
                    actual.canvas.px[i] = reference.canvas.px[i] =
                        UINT32_C(0x12345678) + (uint32_t)i * UINT32_C(876123);
                float rect_width = resized ? 31.25f : 0.35f;
                float rect_height = resized ? 6.75f : 0.72f;
                game_render_rect(&actual, &view, positions[pos], y, rect_width,
                                 rect_height, UINT32_C(0x3265a9), alphas[opacity]);
                ki_td_soft_fill_rect(&reference, &view, positions[pos], y, rect_width,
                                    rect_height, UINT32_C(0x3265a9), alphas[opacity]);
                if (memcmp(actual.canvas.px, reference.canvas.px,
                           WIDTH * HEIGHT * sizeof(uint32_t)) != 0) {
                    fprintf(stderr, "FAIL rectangle scale=%g position=%zu clipped=%d alpha=%g resized=%d\n",
                            (double)view.scale, pos, clipped, (double)alphas[opacity], resized);
                    return EXIT_FAILURE;
                }
                ++cases;
            }
    {
        uint8_t solid[16 * 16 * 4];
        for (size_t index = 0u; index < sizeof solid; index += 4u) {
            solid[index] = 0x34; solid[index + 1u] = 0x92;
            solid[index + 2u] = 0xc7; solid[index + 3u] = 255u;
        }
        ki_td_rgba8 tile = ki_td_rgba8_make(solid, 16, 16);
        for (int step = 3; step <= 40; ++step) {
            view.scale = (float)step / 12.0f;
            view.offset_x = 0; view.offset_y = 0;
            sr_canvas_set_clip(&actual.canvas, 0, 0, WIDTH, HEIGHT);
            ki_td_soft_clear(&actual, UINT32_C(0x241c38));
            for (int row = 0; row < 3; ++row)
                for (int col = 0; col < 3; ++col)
                    game_render_image(&actual, &view,
                                      (float)(col * 16), (float)(row * 16),
                                      &tile, 16, 16, 1.0f);
            int right = ki_td_screen_x(&view, 48.0f);
            int bottom = ki_td_screen_y(&view, 48.0f);
            if (right > WIDTH) right = WIDTH;
            if (bottom > HEIGHT) bottom = HEIGHT;
            for (int y = 0; y < bottom; ++y)
                for (int x = 0; x < right; ++x)
                    if (actual.canvas.px[y * WIDTH + x] != UINT32_C(0xff3492c7)) {
                        fprintf(stderr, "FAIL opaque fractional tiles have a seam at %d,%d scale=%g\n",
                                x, y, (double)view.scale);
                        return EXIT_FAILURE;
                    }
        }
    }
    ki_td_soft_renderer_destroy(&reference);
    ki_td_soft_renderer_destroy(&actual);
    printf("PASS drawing samples=%u rectangles=%u opaque-scales=38\n", cases, cases);
    return EXIT_SUCCESS;
}
