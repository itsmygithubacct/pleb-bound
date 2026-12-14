#include "game_internal.h"
#include "graphics.h"
#include "input.h"
#include "localization.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool capture(ki_td_soft_renderer *renderer, const game_state *game,
                    const game_graphics *graphics,
                    const pleb_input_system *input, const char *name)
{
    char path[192];
    if (!game_render_with_input(renderer, game, graphics, input)) return false;
    (void)snprintf(path, sizeof path, "build/presentation/%s-%dx%d.ppm",
                   name, renderer->width, renderer->height);
    return sr_write_ppm(ki_td_soft_canvas(renderer), path);
}

static bool bus_silhouette(game_graphics *graphics)
{
    ki_td_soft_renderer with_bus = {0}, without_bus = {0};
    ki_td_rgba8 bus = game_graphics_cell(graphics, GAME_GRAPHICS_BUS, 0, 0);
    game_state game;
    game_init(&game);
    game.player_x = 22;
    game.player_y = 12;
    pb_rejoin_followers(&game);
    game_update(&game);
    bool ok = ki_td_soft_renderer_init(&with_bus, 768, 672) &&
              ki_td_soft_renderer_init(&without_bus, 768, 672);
    uint8_t *alpha = malloc((size_t)bus.width * (size_t)bus.height);
    if (!ok || !alpha) { free(alpha); goto done; }
    ok = game_render(&with_bus, &game, graphics);
    /* Hide only this in-memory fixture, preserving the real source file. */
    for (int y = 0; y < bus.height; ++y)
        for (int x = 0; x < bus.width; ++x) {
            uint8_t *pixel = (uint8_t *)bus.pixels + (size_t)y * bus.stride + (size_t)x * 4u;
            alpha[(size_t)y * (size_t)bus.width + (size_t)x] = pixel[3];
            pixel[3] = 0;
        }
    if (ok) ok = game_render(&without_bus, &game, graphics);
    for (int y = 0; y < bus.height; ++y)
        for (int x = 0; x < bus.width; ++x)
            ((uint8_t *)bus.pixels)[(size_t)y * bus.stride + (size_t)x * 4u + 3u] =
                alpha[(size_t)y * (size_t)bus.width + (size_t)x];
    free(alpha);
    /* These points cross the old gate-cell rectangles that erased the bus.
     * Sample opaque body pixels, away from characters and transparent edges. */
    for (int y = 442; ok && y < 476; y += 3)
        for (int x = 990; ok && x < 1095; x += 3) {
            int sx = (x - 974) * bus.width / 336;
            int sy = (y - 396) * bus.height / 120;
            if (bus.pixels[(size_t)sy * bus.stride + (size_t)sx * 4u + 3u] < 250u) continue;
            int px = x - (int)(game.field_camera_x + 0.5f);
            int py = y - (int)(game.field_camera_y + 0.5f);
            if (with_bus.canvas.px[py * 768 + px] == without_bus.canvas.px[py * 768 + px]) {
                fprintf(stderr, "FAIL bus silhouette erased at %d,%d\n", x, y);
                ok = false;
            }
        }
done:
    ki_td_soft_renderer_destroy(&with_bus);
    ki_td_soft_renderer_destroy(&without_bus);
    return ok;
}

int main(void)
{
    static const int sizes[][2] = {
        {256, 224}, {512, 448}, {540, 477}, {960, 540}, {1280, 800}
    };
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    pleb_input_system input = {0};
    game_state game;
    size_t frames = 0u;
    bool ok = game_graphics_init(&graphics);
    pleb_input_set_defaults(&input);
    input.accessibility.settings.text_speed = PLEB_TEXT_SPEED_INSTANT;
    for (size_t size = 0u; ok && size < sizeof sizes / sizeof sizes[0]; ++size) {
        ki_td_view view;
        ok = ki_td_soft_renderer_resize(&renderer, sizes[size][0], sizes[size][1]) &&
             pleb_accessibility_fit_view(NULL, sizes[size][0], sizes[size][1], &view);
        if (!ok) break;
        if (view.origin_x < 0 || view.origin_y < 0 ||
            (float)view.origin_x + (float)view.logical_width * view.scale >
                (float)sizes[size][0] + 1.0f ||
            (float)view.origin_y + (float)view.logical_height * view.scale >
                (float)sizes[size][1] + 1.0f ||
            view.logical_width * 7 != view.logical_height * 8) {
            (void)fprintf(stderr, "FAIL presentation: cropped or distorted viewport\n");
            ok = false;
            break;
        }
        game_init(&game);
        game.player_x = 17;
        game.player_y = 10;
        game.tick = 180u;
        pb_rejoin_followers(&game);
        game_update(&game);
        if (!capture(&renderer, &game, &graphics, &input, "street")) { ok = false; break; }
        frames++;
        game.mode = GAME_MODE_DIALOGUE;
        game.dialogue_object = 0;
        /* Include an unbroken word and the longest legal message. Both must
         * wrap; drawing an unbounded fallback line recreated the old bug. */
        for (int locale = 0; ok && locale < PLEB_LOCALE_MODE_COUNT; ++locale) {
            pleb_localization_set_mode((pleb_locale_mode)locale);
            for (int sample = 0; ok && sample < 3; ++sample) {
                pleb_localization_layout_audit audit;
                if (sample == 0)
                    (void)snprintf(game.message, sizeof game.message,
                        "Beryl: The bus is back. Talk to the neighbors, visit the corner shop, and meet me by the crossing when you're ready.");
                else if (sample == 1) {
                    (void)memset(game.message, 'W', sizeof game.message - 1u);
                    game.message[sizeof game.message - 1u] = '\0';
                } else {
                    size_t longest = 0u;
                    for (size_t object = 0u; object < PLEB_OBJECT_COUNT; ++object)
                        for (int line = 0; line < PLEB_OBJECTS[object].dialogue_count; ++line) {
                            const char *message = PLEB_OBJECTS[object].dialogue[line];
                            if (strlen(message) > longest) {
                                longest = strlen(message);
                                (void)snprintf(game.message, sizeof game.message, "%s", message);
                            }
                        }
                }
                pleb_localization_audit_begin(&audit);
                ok = capture(&renderer, &game, &graphics, &input,
                             locale == PLEB_LOCALE_EN_US ? "dialogue" : "dialogue-pseudo");
                pleb_localization_audit_end();
                frames++;
                if (audit.clipped > 0) {
                    (void)fprintf(stderr, "FAIL presentation %dx%d dialogue: %s at %d,%d\n",
                        sizes[size][0], sizes[size][1], audit.clipped_text,
                        audit.clipped_x, audit.clipped_y);
                    ok = false;
                }
            }
        }
        pleb_localization_set_mode(PLEB_LOCALE_EN_US);
        game_init(&game);
        (void)game_begin_group(&game, 0, -1);
        game.transition_ticks = 0;
        if (ok) ok = capture(&renderer, &game, &graphics, &input, "battle");
        frames++;
        game_init(&game);
        (void)game_toggle_inventory(&game);
        if (ok) ok = capture(&renderer, &game, &graphics, &input, "goods");
        frames++;
    }
    /* Every party member, including the fourth recruit, has all walk poses. */
    for (int member = 0; ok && member < PLEB_PARTY_COUNT; ++member)
        for (int pose = 0; pose < GAME_HERO_MOTION_VARIANT_COUNT; ++pose) {
            ki_td_rgba8 cell = game_graphics_hero_motion_cell(
                &graphics, member, (game_hero_motion_variant)pose);
            if (!ki_td_rgba8_is_valid(&cell)) ok = false;
        }
    if (ok) ok = bus_silhouette(&graphics);
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    if (ok) (void)printf("PASS presentation sizes=5 dialogue=30 poses=20 frames=%zu\n", frames);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
