/* Headless visual tour: writes one PPM per area, battle visual and
 * cinematic so presentation changes can be reviewed as images. */
#include "tour.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinematics.h"
#include "content.h"
#include "game.h"
#include "graphics.h"

static bool tour_write(ki_td_soft_renderer *renderer, const char *dir,
                       const char *name)
{
    char path[PATH_MAX];
    int length = snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    if (length <= 0 || (size_t)length >= sizeof path) return false;
    return sr_write_ppm(ki_td_soft_canvas(renderer), path);
}

int pleb_render_tour(const char *dir, int width, int height)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    char name[96];
    int area_index;
    int visual_index;
    int member;
    int written = 0;
    bool ok = true;
    if (!dir || width < 64 || height < 64 ||
        !ki_td_soft_renderer_init(&renderer, width, height))
        return EXIT_FAILURE;
    if (!game_graphics_init(&graphics)) {
        (void)fprintf(stderr, "FAIL tour: graphics catalog unavailable\n");
        game_graphics_destroy(&graphics);
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    for (area_index = 0;
         ok && (size_t)area_index < PLEB_AREA_COUNT; ++area_index) {
        const pleb_area_def *area = pleb_area(area_index);
        if (!area) { ok = false; break; }
        game_init(&game);
        game.area = area_index;
        game.player_x = area->start_x;
        game.player_y = area->start_y;
        game.story_stage = area->destination_unlock_stage;
        game.tick = (uint32_t)(unsigned int)(area_index * 17);
        for (member = 0; member < PLEB_FOLLOWER_SLOTS; ++member) {
            game.followers[member].x = game.player_x;
            game.followers[member].y = game.player_y;
            game.followers[member].facing = game.player_facing;
        }
        game_field_motion_reset(&game);
        (void)snprintf(name, sizeof name, "area-%02d-%s",
                       area_index, area->id);
        ok = game_render(&renderer, &game, &graphics) &&
             tour_write(&renderer, dir, name);
        written += ok ? 1 : 0;
    }
    for (visual_index = 0;
         ok && (size_t)visual_index < PLEB_BATTLE_VISUAL_COUNT;
         ++visual_index) {
        int group_index = -1;
        size_t group;
        for (group = 0u; group < PLEB_GROUP_COUNT; ++group)
            if (PLEB_GROUPS[group].visual_profile == visual_index) {
                group_index = (int)group;
                break;
            }
        if (group_index < 0) continue;
        game_init(&game);
        (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
        game.story_stage = visual_index % 21;
        if (game_begin_group(&game, group_index, -1) !=
            GAME_EVENT_ENCOUNTER) { ok = false; break; }
        game.transition_ticks = 0;
        game.tick = (uint32_t)(unsigned int)(visual_index * 19 + 7);
        (void)snprintf(name, sizeof name, "battle-%02d", visual_index);
        ok = game_render(&renderer, &game, &graphics) &&
             tour_write(&renderer, dir, name);
        written += ok ? 1 : 0;
    }
    if (ok) {
        game_init(&game);
        game.story_stage = 5;
        game.campaign_complete = true;
        game.mode = GAME_MODE_COMPLETE;
        ok = game_render(&renderer, &game, &graphics) &&
             tour_write(&renderer, dir, "complete");
        written += ok ? 1 : 0;
    }
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    if (!ok) {
        (void)fprintf(stderr, "FAIL tour after %d frames\n", written);
        return EXIT_FAILURE;
    }
    (void)printf("PASS tour frames=%d size=%dx%d dir=%s\n",
                 written, width, height, dir);
    return EXIT_SUCCESS;
}
