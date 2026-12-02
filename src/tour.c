/* Headless visual tour: writes one PPM per area, battle visual and
 * cinematic so presentation changes can be reviewed as images. */
#include "tour.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cinematics.h"
#include "content.h"
#include "frontend.h"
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

/* Title layer screens over a synthetic slot list (no files touched). */
static bool tour_frontend(ki_td_soft_renderer *renderer,
                          const game_graphics *graphics, const char *dir,
                          int *written)
{
    static pleb_frontend frontend;
    static pleb_save_system saves;
    static game_state game;
    static pleb_input_system input;
    static const char *const names[4] = {"Pip", "Mo", "Dot", "Beryl"};
    char name[64];
    bool ok = true;
    (void)memset(&frontend, 0, sizeof frontend);
    (void)memset(&saves, 0, sizeof saves);
    game_init(&game);
    (void)memset(&input, 0, sizeof input);
    pleb_input_set_defaults(&input);
    pleb_accessibility_set_defaults(&input.accessibility.settings);
    saves.initialized = true;
    saves.active_slot = -1;
    saves.slots[0].status = PLEB_SAVE_SLOT_READY;
    for (int member = 0; member < PLEB_PARTY_COUNT; ++member)
        (void)snprintf(saves.slots[0].party_names[member],
                       sizeof saves.slots[0].party_names[member], "%s",
                       names[member]);
    saves.slots[0].area = 3;
    saves.slots[0].story_stage = 4;
    saves.slots[0].steps = 1873u;
    frontend.records.last_slot = 0;
    frontend.records.battles_won = 42u;
    frontend.records.peaceful_wins = 9u;
    frontend.records.bosses_defeated = 3u;
    frontend.records.play_seconds = 9123u;
    frontend.records.slot_seconds[0] = 9123u;
    frontend.records.highest_level = 14u;
    frontend.records.most_steps = 1873u;
    frontend.tick = 40u;
    frontend.screen_ticks = 60u;
    frontend.screen = PLEB_FRONTEND_TITLE;
    ok = ok && game_render_frontend(renderer, &frontend, &saves, &game,
                                    graphics, &input) &&
         tour_write(renderer, dir, "front-title");
    *written += ok ? 1 : 0;
    frontend.screen = PLEB_FRONTEND_SETTINGS;
    frontend.settings_cursor = 0;
    ok = ok && game_render_frontend(renderer, &frontend, &saves, &game,
                                    graphics, &input) &&
         tour_write(renderer, dir, "front-settings");
    *written += ok ? 1 : 0;
    frontend.screen = PLEB_FRONTEND_RECORDS;
    ok = ok && game_render_frontend(renderer, &frontend, &saves, &game,
                                    graphics, &input) &&
         tour_write(renderer, dir, "front-records");
    *written += ok ? 1 : 0;
    frontend.screen = PLEB_FRONTEND_HELP;
    for (int page = 0; ok && page < PLEB_FRONTEND_HELP_PAGES; ++page) {
        frontend.help_page = page;
        (void)snprintf(name, sizeof name, "front-help-%d", page + 1);
        ok = game_render_frontend(renderer, &frontend, &saves, &game,
                                  graphics, &input) &&
             tour_write(renderer, dir, name);
        *written += ok ? 1 : 0;
    }
    if (ok) {
        pleb_frontend_begin_attract(&frontend);
        for (int tick = 0; tick < GAME_UPDATE_HZ * 16 &&
                           frontend.screen == PLEB_FRONTEND_ATTRACT; ++tick)
            pleb_frontend_update(&frontend, &input);
        ok = game_render_frontend(renderer, &frontend, &saves, &game,
                                  graphics, &input) &&
             tour_write(renderer, dir, "front-attract");
        *written += ok ? 1 : 0;
    }
    return ok;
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
    if (ok) {
        /* Feedback effects: a battle exchange and a victorious walk. */
        int ticks = 0;
        game_init(&game);
        (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
        game_update(&game);
        ok = game_begin_group(&game, 0, -1) == GAME_EVENT_ENCOUNTER;
        game.transition_ticks = 0;
        while (ok && ticks++ < 600) {
            if (game.mode != GAME_MODE_ENCOUNTER) break;
            if (game.tick % 9u == 0u)
                (void)game_battle_command(&game, PLEB_COMMAND_BASH);
            game_update(&game);
            bool popup = false;
            for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index)
                popup = popup || (game.fx.popups[index].active &&
                                  !game.fx.popups[index].on_party &&
                                  game.fx.popups[index].age == 3u);
            if (popup) break;
        }
        ok = ok && game_render(&renderer, &game, &graphics) &&
             tour_write(&renderer, dir, "fx-battle");
        written += ok ? 1 : 0;
        game_init(&game);
        game_update(&game);
        for (int step = 0; step < 3; ++step) {
            (void)game_move(&game, 0, -1);
            for (int tick = 0; tick < 4; ++tick) game_update(&game);
        }
        game.fx.confetti = 30u;
        game.fx.banner = PLEB_FX_BANNER_LIFE - 10u;
        game.fx.banner_member = 0;
        game.fx.banner_level = 5;
        ok = ok && game_render(&renderer, &game, &graphics) &&
             tour_write(&renderer, dir, "fx-field");
        written += ok ? 1 : 0;
    }
    if (ok) ok = tour_frontend(&renderer, &graphics, dir, &written);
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
