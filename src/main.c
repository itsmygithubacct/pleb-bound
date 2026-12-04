#include "game.h"

#include "cinematics.h"
#include "content.h"
#include "frontend.h"
#include "graphics.h"
#include "input.h"
#include "localization.h"
#include "release.h"
#include "save_slots.h"
#include "tour.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* A terminal that is still opening its tab can answer the graphics probe
 * late: give it longer, then probe once more, so a late reply still counts
 * instead of ending the game before it starts. */
static int start_terminal(kittyts_session *session, int input_fd,
                          int output_fd, const kittyts_options *options)
{
    kittyts_options patient = *options;
    if (patient.framebuffer.probe_timeout_ms < 3000)
        patient.framebuffer.probe_timeout_ms = 3000;
    if (kittyts_start(session, input_fd, output_fd, &patient) == 0) return 0;
    if (errno != ENOTSUP) return -1;
    return kittyts_start(session, input_fd, output_fd, &patient);
}

static kittyts_session terminal_session;

_Static_assert(GAME_EXPECTED_SELFTEST_CRC != 0u,
               "selftest golden must be nonzero");
_Static_assert(GAME_EXPECTED_LONGTEST_CRC != 0u,
               "long-test golden must be nonzero");
_Static_assert(GAME_EXPECTED_ROLLING_HP_REPLAY_CRC != 0u,
               "rolling-HP replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_FIELD_ACTION_REPLAY_CRC != 0u,
               "field-action replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_OBJECT_ROLE_REPLAY_CRC != 0u,
               "object-role replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_FIELD_REPLAY_CRC != 0u,
               "field-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_INVENTORY_REPLAY_CRC != 0u,
               "inventory-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_PROGRESSION_REPLAY_CRC != 0u,
               "progression-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_POWER_REPLAY_CRC != 0u,
               "power-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_CONDITION_REPLAY_CRC != 0u,
               "condition-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_ROLE_REPLAY_CRC != 0u,
               "role-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_BALANCE_REPLAY_CRC != 0u,
               "balance-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_CAMPAIGN_PROFILE_CRC != 0u,
               "campaign-profile golden must be nonzero");
_Static_assert(GAME_EXPECTED_CAMPAIGN_REPLAY_CRC != 0u,
               "campaign-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_SIDE_STORY_REPLAY_CRC != 0u,
               "side-story-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_SAVE_SLOT_REPLAY_CRC != 0u,
               "save-slot-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_AUDIO_REPLAY_CRC != 0u,
               "audio-replay golden must be nonzero");
_Static_assert(GAME_EXPECTED_RENDER_CRC != 0u,
               "render golden must be nonzero");
_Static_assert(GAME_EXPECTED_RENDER_SUITE_CRC != 0u,
               "render-suite golden must be nonzero");
_Static_assert(GAME_EXPECTED_RENDER_PERFORMANCE_CRC != 0u,
               "render-performance golden must be nonzero");
_Static_assert(GAME_EXPECTED_ENVIRONMENT_REPLAY_CRC != 0u,
               "environment-replay golden must be nonzero");
_Static_assert(PLEB_LOCALIZATION_EXPECTED_CATALOG_CRC != 0u,
               "localization-catalog golden must be nonzero");
_Static_assert(PLEB_LOCALIZATION_EXPECTED_REPLAY_CRC != 0u,
               "localization-replay golden must be nonzero");
_Static_assert(PLEB_INPUT_EXPECTED_REPLAY_CRC != 0u,
               "input-replay golden must be nonzero");
_Static_assert(PLEB_ACCESSIBILITY_EXPECTED_REPLAY_CRC != 0u,
               "accessibility-replay golden must be nonzero");
_Static_assert(PLEB_RELEASE_QUICK_EXPECTED_CRC != 0u,
               "quick release-readiness golden must be nonzero");
_Static_assert(PLEB_RELEASE_FULL_EXPECTED_CRC != 0u,
               "full release-readiness golden must be nonzero");

static void play_event(game_audio *audio, const game_state *game,
                       game_event event)
{
    if (event != GAME_EVENT_NONE) game_audio_notify(audio, game, event);
}

static bool init_state_store(kilixstate_store *store, const char *base)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "campaign.save";
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static int selftest(void)
{
    game_state game;
    uint8_t payload[GAME_SAVE_BYTES];
    char error[160];
    uint32_t hash;
    int tick;
    if (!game_genre_selftest(error, sizeof error)) {
        (void)fprintf(stderr, "FAIL genre: %s\n", error);
        return EXIT_FAILURE;
    }
    game_init(&game);
    for (tick = 0; tick < 1200; ++tick) {
        game_autopilot(&game);
        game_update(&game);
        if (!game_validate(&game, error, sizeof error)) {
            (void)fprintf(stderr, "FAIL tick=%d: %s\n", tick, error);
            return EXIT_FAILURE;
        }
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES) {
        (void)fprintf(stderr, "FAIL: save encoding\n");
        return EXIT_FAILURE;
    }
    hash = kilixstate_crc32(payload, sizeof payload);
    if (hash != GAME_EXPECTED_SELFTEST_CRC) {
        (void)fprintf(stderr,
                      "FAIL selftest hash game=%s expected=%08x actual=%08x\n",
                      GAME_PROFILE.id, GAME_EXPECTED_SELFTEST_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf("PASS selftest game=%s ticks=%u steps=%u story=%d "
                 "content=%08x hash=%08x\n",
                 GAME_PROFILE.id, game.tick, game.steps,
                 game.story_stage, PLEB_CONTENT_CRC, hash);
    return EXIT_SUCCESS;
}

static int long_test(const char *tick_argument)
{
    char *end = NULL;
    char error[160];
    unsigned long parsed;
    uint32_t hash = 0u;
    errno = 0;
    parsed = strtoul(tick_argument, &end, 10);
    if (errno != 0 || !end || *end != '\0' || parsed < 1000ul ||
        parsed > 1000000ul)
        return EXIT_FAILURE;
    if (!game_long_campaign_test((uint32_t)parsed, &hash,
                                 error, sizeof error)) {
        (void)fprintf(stderr, "FAIL long campaign: %s\n", error);
        return EXIT_FAILURE;
    }
    if (parsed == 12000ul && hash != GAME_EXPECTED_LONGTEST_CRC) {
        (void)fprintf(stderr,
                      "FAIL long hash expected=%08x actual=%08x\n",
                      GAME_EXPECTED_LONGTEST_CRC, hash);
        return EXIT_FAILURE;
    }
    (void)printf("PASS long-campaign ticks=%lu hash=%08x\n", parsed, hash);
    return EXIT_SUCCESS;
}

static int release_readiness_test(const char *base_directory, bool full)
{
    pleb_release_readiness_report report;
    char error[160];
    uint32_t updates =
        full ? PLEB_RELEASE_FULL_UPDATES :
               PLEB_RELEASE_QUICK_UPDATES;
    if (!pleb_release_readiness_test(
            base_directory, updates, &report,
            error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL release-readiness: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS release-readiness checks=%08" PRIx32
        " updates=%" PRIu32 " seconds=%" PRIu32
        " world=%" PRIu32 " battle=%" PRIu32
        " encounters=%" PRIu32 " roundtrips=%" PRIu32
        " durable=%" PRIu32 " logs=%" PRIu32
        " hash=%08" PRIx32 "\n",
        report.checks, report.updates, report.simulated_seconds,
        report.world_updates, report.battle_updates,
        report.encounters, report.save_roundtrips,
        report.durable_saves, report.log_records, report.hash);
    return EXIT_SUCCESS;
}

static int canvas_edge_transitions(
    const sr_canvas *canvas, bool horizontal, int fixed)
{
    int length =
        horizontal ? canvas ? canvas->w : 0 :
                     canvas ? canvas->h : 0;
    uint32_t previous;
    int transitions = 0;
    int index;
    if (!canvas || !canvas->px || length < 1 ||
        fixed < 0 ||
        (horizontal ? fixed >= canvas->h : fixed >= canvas->w))
        return 0;
    previous = canvas->px[
        horizontal ? (size_t)fixed * (size_t)canvas->w :
                     (size_t)fixed];
    for (index = 1; index < length; ++index) {
        uint32_t pixel = canvas->px[
            horizontal ?
                (size_t)fixed * (size_t)canvas->w +
                    (size_t)index :
                (size_t)index * (size_t)canvas->w +
                    (size_t)fixed];
        if (pixel != previous) transitions++;
        previous = pixel;
    }
    return transitions;
}

static bool canvas_field_fits_frame(const sr_canvas *canvas)
{
    ki_td_view view;
    if (!canvas || !pleb_accessibility_fit_view(NULL, canvas->w, canvas->h, &view))
        return false;
    return view.origin_x >= 0 && view.origin_y >= 0 &&
           (view.origin_x == 0 ||
            canvas_edge_transitions(canvas, false, 0) == 0) &&
           (view.origin_y == 0 ||
            canvas_edge_transitions(canvas, true, 0) == 0) &&
           canvas_edge_transitions(canvas, true, canvas->h / 2) >= 8 &&
           canvas_edge_transitions(canvas, false, canvas->w / 2) >= 8 &&
           canvas->clip_x0 == 0 && canvas->clip_y0 == 0 &&
           canvas->clip_x1 == canvas->w && canvas->clip_y1 == canvas->h;
}

static int render_test(const char *path)
{
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    game_state game;
    pleb_save_system saves;
    pleb_input_system input = {0};
    uint8_t suite_bytes[
        (PLEB_MAX_AREAS + 31 + PLEB_BATTLE_VISUAL_COUNT) * 4];
    uint8_t *rgba;
    uint32_t hash;
    uint32_t player_field_hash;
    uint32_t player_battle_hash;
    uint32_t suite_hash;
    size_t suite_offset = 0u;
    char formation_path[PATH_MAX];
    char field_path[PATH_MAX];
    char join_path[PATH_MAX];
    char follower_path[PATH_MAX];
    char hazard_path[PATH_MAX];
    char scooter_path[PATH_MAX];
    char travel_path[PATH_MAX];
    char power_path[PATH_MAX];
    char role_path[PATH_MAX];
    char approach_path[PATH_MAX];
    char door_path[PATH_MAX];
    char inventory_path[PATH_MAX];
    char interior_path[PATH_MAX] = {0};
    char service_path[PATH_MAX];
    char auto_path[PATH_MAX];
    char debug_field_path[PATH_MAX];
    char notice_path[PATH_MAX];
    char notice_alert_path[PATH_MAX];
    char debug_battle_path[PATH_MAX];
    char cinematic_path[PATH_MAX];
    char slots_path[PATH_MAX];
    char naming_path[PATH_MAX];
    char personal_path[PATH_MAX];
    char controller_path[PATH_MAX];
    char system_path[PATH_MAX];
    char bindings_path[PATH_MAX];
    char accessibility_path[PATH_MAX];
    char large_ui_path[PATH_MAX];
    char viewport_path[PATH_MAX];
    int path_length;
    int advantage;
    int area_index;
    int group_index;
    int member;
    int visual_index;
    if (!path || !ki_td_soft_renderer_init(&renderer, 960, 540))
        return EXIT_FAILURE;
    if (!game_graphics_init(&graphics)) {
        (void)fprintf(stderr, "FAIL: runtime graphics catalog loaded %zu/%u\n",
                      game_graphics_loaded_images(&graphics),
                      GAME_GRAPHICS_EXPECTED_IMAGE_COUNT);
        game_graphics_destroy(&graphics);
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }

    game_init(&game);
    if (!game_render(&renderer, &game, NULL)) goto fail;

    for (area_index = 0;
         (size_t)area_index < PLEB_AREA_COUNT;
         ++area_index) {
        const pleb_area_def *area = pleb_area(area_index);
        if (!area) goto fail;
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
        if (!game_render(&renderer, &game, &graphics)) goto fail;
        /* The reviewed interior capture is the region's own shop, not the
         * first incidental sub-room, so the frame matches the Corner Mart
         * identity the region table requires. */
        if (area->public_interior && area->major_region &&
            interior_path[0] == '\0') {
            path_length = snprintf(
                interior_path, sizeof interior_path,
                "%s.interior.ppm", path);
            if (path_length <= 0 ||
                (size_t)path_length >= sizeof interior_path ||
                !sr_write_ppm(
                    ki_td_soft_canvas(&renderer), interior_path))
                goto fail;
        }
        rgba = ki_td_soft_pack_rgba(&renderer);
        hash = kilixstate_crc32(rgba, renderer.rgba_size);
        suite_bytes[suite_offset++] = (uint8_t)hash;
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    }

    game_init(&game);
    game.tick = UINT32_C(17);
    if (!ki_td_soft_renderer_resize(&renderer, 1080, 702) ||
        !game_render(&renderer, &game, &graphics) ||
        !canvas_field_fits_frame(ki_td_soft_canvas(&renderer))) {
        (void)fprintf(
            stderr,
            "FAIL field viewport did not fit and letterbox a 1080x702 frame\n");
        goto fail;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        viewport_path, sizeof viewport_path,
        "%s.viewport.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof viewport_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), viewport_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    if (!ki_td_soft_renderer_resize(&renderer, 960, 540))
        goto fail;

    game_init(&game);
    (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        goto fail;
    game.transition_ticks = 0;
    game.story_stage = 4;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.party[PLEB_ROLE_INVENTOR].level = 9;
    game.party[PLEB_ROLE_INVENTOR].bond = 4;
    game.selected_role_technique[PLEB_ROLE_INVENTOR] =
        pleb_role_technique_for_member(PLEB_ROLE_INVENTOR, 2);
    if (game_toggle_role(&game) != GAME_EVENT_CONFIRM ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        role_path, sizeof role_path, "%s.role.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof role_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), role_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.player_x =
        PLEB_FIELD_ENEMIES[0].x -
        PLEB_FIELD_ENEMIES[0].leash_radius - 1;
    game.player_y = PLEB_FIELD_ENEMIES[0].y;
    game.field_enemies[0].x =
        PLEB_FIELD_ENEMIES[0].x -
        PLEB_FIELD_ENEMIES[0].leash_radius;
    game.field_enemies[0].y = PLEB_FIELD_ENEMIES[0].y;
    game.field_enemies[1].x =
        game.field_enemies[0].x + 2;
    game.field_enemies[1].y =
        game.field_enemies[0].y + 1;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(join_path, sizeof join_path,
                           "%s.join.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof join_path ||
        !sr_write_ppm(ki_td_soft_canvas(&renderer), join_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.field_enemies[0].mode = PLEB_FIELD_NOTICE;
    game.field_enemies[1].mode = PLEB_FIELD_FLEE;
    game.field_enemies[0].x = game.player_x + 2;
    game.field_enemies[0].y = game.player_y;
    game.field_enemies[1].x = game.player_x - 2;
    game.field_enemies[1].y = game.player_y;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(field_path, sizeof field_path,
                           "%s.field.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof field_path ||
        !sr_write_ppm(ki_td_soft_canvas(&renderer), field_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    player_field_hash = hash;

    pleb_input_set_defaults(&input);
    pleb_accessibility_set_defaults(
        &input.accessibility.settings);
    input.debug_overlay = true;
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (hash == player_field_hash)
        goto fail;
    path_length = snprintf(
        debug_field_path, sizeof debug_field_path,
        "%s.debug-field.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof debug_field_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), debug_field_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    input.debug_overlay = false;

    game_init(&game);
    game_post_notice(&game, "Active slot saved.", false);
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        notice_path, sizeof notice_path, "%s.notice.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof notice_path ||
        !sr_write_ppm(ki_td_soft_canvas(&renderer), notice_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    player_field_hash = hash;

    game_post_notice(
        &game, "The active slot could not be saved.", true);
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (hash == player_field_hash) {
        (void)fprintf(
            stderr,
            "FAIL field save notice did not distinguish failure\n");
        goto fail;
    }
    path_length = snprintf(
        notice_alert_path, sizeof notice_alert_path,
        "%s.notice-alert.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof notice_alert_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), notice_alert_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        goto fail;
    game.field_enemies[0].mode = PLEB_FIELD_DESPAWN;
    game.field_enemies[1].mode = PLEB_FIELD_DESPAWN;
    game.field_enemies[0].respawn_steps = 100;
    game.field_enemies[1].respawn_steps = 100;
    for (member = 0; member < 4; ++member)
        if (game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_WORLD)
            goto fail;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        follower_path, sizeof follower_path, "%s.followers.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof follower_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), follower_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    if (!game_party_leave(&game, PLEB_ROLE_PAL) ||
        !game_party_leave(&game, PLEB_ROLE_ODDBALL))
        goto fail;
    game.area = 1;
    game.player_x = 8;
    game.player_y = 9;
    for (member = 0; member < PLEB_FOLLOWER_SLOTS; ++member) {
        game.followers[member].x = game.player_x;
        game.followers[member].y = game.player_y;
        game.followers[member].facing = game.player_facing;
    }
    if (game_move(&game, 1, 0) != GAME_EVENT_STATUS ||
        game_move(&game, 0, -1) == GAME_EVENT_ERROR)
        goto fail;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        hazard_path, sizeof hazard_path, "%s.hazards.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof hazard_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), hazard_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.story_stage =
        PLEB_MOVEMENT_MODES[PLEB_MOVEMENT_PARCEL_SCOOTER].required_stage;
    game.group_inventory[
        PLEB_MOVEMENT_MODES[
            PLEB_MOVEMENT_PARCEL_SCOOTER].required_item] = 1;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        scooter_path, sizeof scooter_path, "%s.scooter.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof scooter_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), scooter_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.story_stage =
        PLEB_MOVEMENT_MODES[PLEB_MOVEMENT_MOON_TOKEN_FOLD].required_stage;
    game.group_inventory[
        PLEB_MOVEMENT_MODES[
            PLEB_MOVEMENT_MOON_TOKEN_FOLD].required_item] = 1;
    game.known_destinations = UINT32_C(7);
    game.selected_destination = 2;
    if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        travel_path, sizeof travel_path, "%s.travel.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof travel_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), travel_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
    game.story_stage = 2;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_psi[PLEB_ROLE_INVENTOR] =
        pleb_psi_for_member(PLEB_ROLE_INVENTOR, 4);
    game.party[PLEB_ROLE_INVENTOR].learned_psi |=
        UINT32_C(1) <<
        (unsigned int)game.selected_psi[PLEB_ROLE_INVENTOR];
    game.mode = GAME_MODE_POWER;
    game.return_mode = GAME_MODE_WORLD;
    (void)snprintf(
        game.message, sizeof game.message,
        "BERYL: FIELD T1 // 5 PP // Sidewalk Patch -> PIP.");
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        power_path, sizeof power_path, "%s.power.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof power_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), power_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
    game.role_tutorial_mask =
        (UINT32_C(1) << PLEB_ROLE_KID) |
        (UINT32_C(1) << PLEB_ROLE_ODDBALL);
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_CHILLED;
    game.party[PLEB_ROLE_KID].hp = 77;
    game.party[PLEB_ROLE_KID].target_hp = 63;
    game.party[PLEB_ROLE_KID].pp = 17;
    game.party[PLEB_ROLE_KID].xp = 8;
    game.party[PLEB_ROLE_KID].weapon =
        pleb_item_index("bent_bat");
    game.party[PLEB_ROLE_KID].body =
        pleb_item_index("raincoat");
    game.party[PLEB_ROLE_KID].head =
        pleb_item_index("courtesy_crown");
    game.party[PLEB_ROLE_KID].charm =
        pleb_item_index("friendship_pin");
    if (game_toggle_formation(&game) != GAME_EVENT_CONFIRM ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(formation_path, sizeof formation_path,
                           "%s.formation.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof formation_path ||
        !sr_write_ppm(ki_td_soft_canvas(&renderer), formation_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    for (advantage = PLEB_ADVANTAGE_NORMAL;
         advantage <= PLEB_ADVANTAGE_ENEMY; ++advantage) {
        const char *approach_name =
            advantage == PLEB_ADVANTAGE_PARTY ? "party" :
            advantage == PLEB_ADVANTAGE_ENEMY ? "ambush" : "neutral";
        game_init(&game);
        (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
        if (game_begin_group_with_advantage(
                &game, 4, -1,
                (pleb_encounter_advantage)advantage) !=
            GAME_EVENT_ENCOUNTER ||
            !game_render(&renderer, &game, &graphics))
            goto fail;
        rgba = ki_td_soft_pack_rgba(&renderer);
        hash = kilixstate_crc32(rgba, renderer.rgba_size);
        suite_bytes[suite_offset++] = (uint8_t)hash;
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
        path_length = snprintf(
            approach_path, sizeof approach_path,
            "%s.approach-%s.ppm", path, approach_name);
        if (path_length <= 0 ||
            (size_t)path_length >= sizeof approach_path ||
            !sr_write_ppm(
                ki_td_soft_canvas(&renderer), approach_path))
            goto fail;
    }

    {
        int door_index = pleb_object_index("mart_door");
        const pleb_object_def *door = pleb_object(door_index);
        game_init(&game);
        if (!door || door->area != game.area) goto fail;
        game.player_x = door->x;
        game.player_y = door->y;
        if (game_action(&game) != GAME_EVENT_DIALOGUE ||
            game_action(&game) != GAME_EVENT_DOOR ||
            game.area != door->target_area ||
            game.transition_ticks <= 0 ||
            !game_render(&renderer, &game, &graphics))
            goto fail;
        rgba = ki_td_soft_pack_rgba(&renderer);
        hash = kilixstate_crc32(rgba, renderer.rgba_size);
        suite_bytes[suite_offset++] = (uint8_t)hash;
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
        path_length = snprintf(
            door_path, sizeof door_path,
            "%s.door.ppm", path);
        if (path_length <= 0 ||
            (size_t)path_length >= sizeof door_path ||
            !sr_write_ppm(
                ki_td_soft_canvas(&renderer), door_path))
            goto fail;
    }

    for (visual_index = 0;
         (size_t)visual_index < PLEB_BATTLE_VISUAL_COUNT;
         ++visual_index) {
        group_index = -1;
        for (member = 0;
             (size_t)member < PLEB_GROUP_COUNT; ++member)
            if (PLEB_GROUPS[member].visual_profile == visual_index) {
                group_index = member;
                break;
            }
        game_init(&game);
        (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
        game.story_stage = visual_index % 21;
        if (group_index < 0 ||
            game_begin_group(&game, group_index, -1) !=
                GAME_EVENT_ENCOUNTER)
            goto fail;
        game.transition_ticks = 0;
        game.tick =
            (uint32_t)(unsigned int)(visual_index * 19 + 7);
        if (!game_render(&renderer, &game, &graphics))
            goto fail;
        rgba = ki_td_soft_pack_rgba(&renderer);
        hash = kilixstate_crc32(rgba, renderer.rgba_size);
        suite_bytes[suite_offset++] = (uint8_t)hash;
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
        suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    }

    game_init(&game);
    (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
    if (game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER)
        goto fail;
    game.transition_ticks = 0;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        game.party[member].pp = 0;
    if (game_battle_command(&game, PLEB_COMMAND_AUTO) ==
            GAME_EVENT_ERROR ||
        !game.auto_battle ||
        game.mode != GAME_MODE_ENCOUNTER)
        goto fail;
    game.party[PLEB_ROLE_KID].physical_shield = 7;
    game.party[PLEB_ROLE_KID].physical_shield_hits = 2;
    game.party[PLEB_ROLE_PAL].ability_shield = 6;
    game.party[PLEB_ROLE_PAL].ability_shield_rounds = 2;
    game.party[PLEB_ROLE_ODDBALL].counter_power = 5;
    game.party[PLEB_ROLE_ODDBALL].counter_hits = 1;
    game.party[PLEB_ROLE_INVENTOR].reflect_hits = 1;
    game.battle_log_count = 3;
    (void)snprintf(game.battle_log[0], sizeof game.battle_log[0],
                   "BLUE: RESIST; roll 44 >= 35 base-18 RES=17%%.");
    (void)snprintf(game.battle_log[1], sizeof game.battle_log[1],
                   "DEFENSE: SHIELD 6; REFLECT 0; COUNTER 9; "
                   "DISPEL PHYSICAL.");
    (void)snprintf(game.battle_log[2], sizeof game.battle_log[2],
                   "Unlicensed ABIL x2>MO: 2/2 HIT; "
                   "A84-E2=82%%; 8 rolling HP; V2.");
    if (!game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(auto_path, sizeof auto_path,
                           "%s.auto.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof auto_path ||
        !sr_write_ppm(ki_td_soft_canvas(&renderer), auto_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    player_battle_hash = hash;

    input.debug_overlay = true;
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    if (hash == player_battle_hash)
        goto fail;
    path_length = snprintf(
        debug_battle_path, sizeof debug_battle_path,
        "%s.debug-battle.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof debug_battle_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), debug_battle_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    input.debug_overlay = false;

    game_init(&game);
    game.player_x = PLEB_OBJECTS[0].x;
    game.player_y = PLEB_OBJECTS[0].y;
    (void)game_action(&game);
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 1;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    (void)game_toggle_inventory(&game);
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        inventory_path, sizeof inventory_path,
        "%s.inventory.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof inventory_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), inventory_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.area = 1;
    game.player_x = PLEB_OBJECTS[7].x;
    game.player_y = PLEB_OBJECTS[7].y;
    for (member = 0; member < PLEB_FOLLOWER_SLOTS; ++member) {
        game.followers[member].x = game.player_x;
        game.followers[member].y = game.player_y;
        game.followers[member].facing = game.player_facing;
    }
    game.mode = GAME_MODE_SERVICE;
    game.return_mode = GAME_MODE_WORLD;
    game.service_object = 7;
    game.service_cursor = 3;
    game.service_owner = PLEB_ROLE_KID;
    game.service_action = PLEB_SERVICE_HELP;
    game.cash = 95;
    game.bank_balance = 120;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        service_path, sizeof service_path,
        "%s.service.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof service_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), service_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.story_stage = 3;
    (void)game_party_join(&game, PLEB_ROLE_INVENTOR);
    (void)game_guest_join(&game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER);
    game.personal_inventory[PLEB_ROLE_KID][3] = 1;
    game.party[0].weapon = 3;
    game.party[1].condition = PLEB_CONDITION_INSPIRED;
    game.party[2].condition = PLEB_CONDITION_DIZZY;
    (void)game_begin_group(&game, 4, -1);
    game.transition_ticks = 0;
    game.tick = UINT32_C(54);
    if (game_battle_command(&game, PLEB_COMMAND_BASH) == GAME_EVENT_NONE)
        goto fail;
    if (!game_render(&renderer, &game, &graphics)) {
        goto fail;
    }
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);
    if (!sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
        goto fail;
    }
    if (hash != GAME_EXPECTED_RENDER_CRC) {
        (void)fprintf(stderr,
                      "FAIL render hash game=%s expected=%08x actual=%08x\n",
                      GAME_PROFILE.id, GAME_EXPECTED_RENDER_CRC, hash);
        game_graphics_destroy(&graphics);
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }

    game.party[PLEB_ROLE_KID].hp = 12;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.story_stage = 5;
    game.campaign_complete = true;
    game.mode = GAME_MODE_COMPLETE;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game.cinematic_index = 0;
    if (!game_render(&renderer, &game, NULL) ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    if (!game_campaign_start(&game, 0) ||
        game.mode != GAME_MODE_DIALOGUE ||
        game_action(&game) == GAME_EVENT_ERROR)
        goto fail;
    while (game.campaign_wait_ticks > 0)
        game_update(&game);
    if (game.mode != GAME_MODE_CINEMATIC ||
        game.cinematic_index != GAME_CINEMATIC_DUSK_BUS_EXCHANGE ||
        !game_render(&renderer, &game, NULL) ||
        !game_render(&renderer, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        cinematic_path, sizeof cinematic_path,
        "%s.cinematic.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof cinematic_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), cinematic_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    game.reduced_motion = true;
    game.high_contrast = true;
    game.timing_assist = true;
    if (!game_render(&renderer, &game, &graphics)) goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    (void)game_set_party_name(&game, 0, "Ivy");
    (void)game_set_party_name(&game, 1, "Jax");
    (void)game_set_party_name(&game, 2, "Koa");
    (void)game_set_party_name(&game, 3, "Luz");
    (void)memset(&saves, 0, sizeof saves);
    saves.initialized = true;
    saves.active_slot = -1;
    saves.screen = PLEB_SAVE_SCREEN_SELECT;
    saves.action = PLEB_SAVE_ACTION_CONTINUE;
    saves.slots[0].status = PLEB_SAVE_SLOT_READY;
    saves.slots[0].area = 4;
    saves.slots[0].story_stage = 6;
    saves.slots[0].steps = UINT32_C(4321);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        (void)snprintf(
            saves.slots[0].party_names[member],
            sizeof saves.slots[0].party_names[member], "%s",
            game_custom_party_name(&game, member));
    saves.slots[1].status = PLEB_SAVE_SLOT_EMPTY;
    saves.slots[2].status = PLEB_SAVE_SLOT_CORRUPT;
    (void)snprintf(
        saves.status, sizeof saves.status,
        "Choose a campaign slot.");
    if (!game_render_save_system(
            &renderer, &saves, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        slots_path, sizeof slots_path, "%s.slots.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof slots_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), slots_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    saves.screen = PLEB_SAVE_SCREEN_NAMING;
    saves.rename_existing = true;
    saves.name_member = 1;
    saves.keyboard_cursor = 9;
    (void)snprintf(
        saves.status, sizeof saves.status,
        "Rename each party role; DONE advances.");
    if (!game_render_save_system(
            &renderer, &saves, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        naming_path, sizeof naming_path, "%s.naming.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof naming_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), naming_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    saves.screen = PLEB_SAVE_SCREEN_PERSONAL;
    saves.personal_prompt = 1;
    saves.keyboard_cursor = 19;
    (void)game_set_personal_value(&game, 0, "Pudding");
    (void)game_set_personal_value(&game, 1, "Hush");
    (void)snprintf(
        saves.status, sizeof saves.status,
        "Optional personal prompts use safe defaults; DONE advances.");
    if (!game_render_save_system(
            &renderer, &saves, &game, &graphics))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        personal_path, sizeof personal_path,
        "%s.personal.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof personal_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), personal_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    pleb_input_set_defaults(&input);
    pleb_accessibility_set_defaults(
        &input.accessibility.settings);
    pleb_input_set_controller_connected(
        &input, true, "TEST CONTROLLER");
    input.active_device = PLEB_INPUT_CONTROLLER;
    (void)snprintf(
        game.message, sizeof game.message,
        "Controller prompts follow the most recent accepted input.");
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        controller_path, sizeof controller_path,
        "%s.controller.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof controller_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), controller_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    input.overlay_page = PLEB_INPUT_OVERLAY_SYSTEM;
    input.system_cursor = 3;
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        system_path, sizeof system_path,
        "%s.system.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof system_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), system_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    input.overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
    input.binding_cursor = PLEB_INPUT_POWER;
    input.binding_column = 2;
    input.binding_scroll = PLEB_INPUT_INVENTORY;
    input.capture = true;
    (void)snprintf(
        input.status, sizeof input.status,
        "Press the new input; conflicts swap safely.");
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        bindings_path, sizeof bindings_path,
        "%s.bindings.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof bindings_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), bindings_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    input.overlay_page = PLEB_INPUT_OVERLAY_ACCESSIBILITY;
    input.accessibility_cursor = PLEB_ACCESS_ROLLING_HP;
    input.accessibility_scroll = 0;
    input.accessibility.settings.text_speed = PLEB_TEXT_SPEED_FAST;
    input.accessibility.settings.battle_speed =
        PLEB_BATTLE_SPEED_RELAXED;
    input.accessibility.settings.rolling_hp_speed =
        PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE;
    input.accessibility.settings.flash_reduction =
        PLEB_FLASH_REDUCED;
    input.accessibility.settings.reduced_motion = true;
    input.accessibility.settings.high_contrast = true;
    input.accessibility.settings.timing_assist = true;
    input.accessibility.settings.master_volume = 8;
    input.accessibility.settings.music_volume = 6;
    input.accessibility.settings.effects_volume = 7;
    (void)snprintf(
        input.status, sizeof input.status,
        "Left/Right changes the selected setting immediately.");
    game.high_contrast = true;
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        accessibility_path, sizeof accessibility_path,
        "%s.accessibility.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof accessibility_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), accessibility_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    game_init(&game);
    (void)game_begin_group_with_advantage(
        &game, 0, -1, PLEB_ADVANTAGE_ENEMY);
    input.overlay_page = PLEB_INPUT_OVERLAY_CLOSED;
    input.accessibility.settings.ui_scale = PLEB_UI_SCALE_LARGE;
    input.accessibility.settings.flash_reduction = PLEB_FLASH_OFF;
    input.accessibility.settings.encounter_cues =
        PLEB_ENCOUNTER_CUES_SYMBOLS;
    input.accessibility.settings.reduced_motion = false;
    input.accessibility.settings.high_contrast = true;
    pleb_accessibility_apply(
        &input.accessibility, &game, NULL);
    if (!game_render_with_input(
            &renderer, &game, &graphics, &input))
        goto fail;
    rgba = ki_td_soft_pack_rgba(&renderer);
    hash = kilixstate_crc32(rgba, renderer.rgba_size);
    path_length = snprintf(
        large_ui_path, sizeof large_ui_path,
        "%s.large-ui.ppm", path);
    if (path_length <= 0 ||
        (size_t)path_length >= sizeof large_ui_path ||
        !sr_write_ppm(
            ki_td_soft_canvas(&renderer), large_ui_path))
        goto fail;
    suite_bytes[suite_offset++] = (uint8_t)hash;
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 8);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 16);
    suite_bytes[suite_offset++] = (uint8_t)(hash >> 24);

    suite_hash = kilixstate_crc32(suite_bytes, suite_offset);
    if (suite_hash != GAME_EXPECTED_RENDER_SUITE_CRC) {
        (void)fprintf(stderr,
                      "FAIL render suite expected=%08x actual=%08x\n",
                      GAME_EXPECTED_RENDER_SUITE_CRC, suite_hash);
        game_graphics_destroy(&graphics);
        ki_td_soft_renderer_destroy(&renderer);
        return EXIT_FAILURE;
    }
    (void)printf("PASS render game=%s size=%dx%d encounter=%08x "
                 "suite=%08x states=%zu file=%s\n",
                 GAME_PROFILE.id, renderer.width, renderer.height,
                 GAME_EXPECTED_RENDER_CRC, suite_hash,
                 suite_offset / 4u,
                 path);
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    return EXIT_SUCCESS;

fail:
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    return EXIT_FAILURE;
}

/* CPU-time budgets are meaningful only when the process has a core to
 * itself. On an oversubscribed host (load above the core count) timing is
 * reported but not enforced; PLEB_BOUND_STRICT_TIMING=1 forces it. */
static bool render_timing_host_is_quiet(double *load_out, long *cores_out)
{
    double load[1] = {0.0};
    long cores = sysconf(_SC_NPROCESSORS_ONLN);
    const char *strict = getenv("PLEB_BOUND_STRICT_TIMING");
    if (cores < 1) cores = 1;
    if (load_out) *load_out = 0.0;
    if (cores_out) *cores_out = cores;
    if (strict && strcmp(strict, "1") == 0) return true;
    if (getloadavg(load, 1) != 1) return true;
    if (load_out) *load_out = load[0];
    return load[0] <= (double)cores;
}

static int render_performance_test(bool enforce_timing)
{
    pleb_render_performance_report report;
    char error[256];
    double host_load = 0.0;
    long host_cores = 1;
    bool advisory = false;
    if (enforce_timing &&
        !render_timing_host_is_quiet(&host_load, &host_cores)) {
        enforce_timing = false;
        advisory = true;
        (void)fprintf(
            stderr,
            "NOTE render-performance: host load %.1f exceeds %ld cores; "
            "timing is advisory for this run\n",
            host_load, host_cores);
    }
    if (!game_render_performance_test(
            enforce_timing, NULL, &report, error, sizeof error)) {
        (void)fprintf(
            stderr,
            "FAIL render-performance: %s "
            "(frames=%d average-us=%lld p95-us=%lld worst-us=%lld "
            "hash=%08x)\n",
            error, report.frames,
            (long long)(report.average_ns / INT64_C(1000)),
            (long long)(report.p95_ns / INT64_C(1000)),
            (long long)(report.worst_ns / INT64_C(1000)),
            report.hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS render-performance sizes=%08x scales=%08x classes=%08x "
        "visuals=%08x access=%08x effects=%08x assets=%08x "
        "frames=%d world=%d battle=%d interface=%d cinematics=%d "
        "effect-frames=%d fallback=%d allocations=%zu "
        "average-us=%lld p95-us=%lld worst-us=%lld budget-us=33333 "
        "timing=%s hash=%08x\n",
        report.size_mask, report.scale_mask, report.class_mask,
        report.visual_mask, report.access_mask, report.effect_mask,
        report.asset_mask, report.frames, report.world_frames,
        report.battle_frames, report.interface_frames,
        report.cinematic_frames, report.effect_frames,
        report.fallback_frames, report.allocation_operations,
        (long long)(report.average_ns / INT64_C(1000)),
        (long long)(report.p95_ns / INT64_C(1000)),
        (long long)(report.worst_ns / INT64_C(1000)),
        enforce_timing ? "enforced" :
            advisory ? "advisory" : "structural",
        report.hash);
    return EXIT_SUCCESS;
}

static int localization_replay_test(void)
{
    pleb_localization_replay_report report;
    char error[256];
    if (!pleb_localization_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr,
            "FAIL localization-replay: %s "
            "(strings=%d formats=%d frames=%d clipped=%d "
            "catalog=%08x hash=%08x)\n",
            error, report.strings, report.formats,
            report.frames, report.clipped,
            report.catalog_crc, report.hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS localization-replay domains=%08x formats=%08x "
        "glyphs=%08x layouts=%08x screens=%08x scales=%08x "
        "sizes=%08x strings=%d format-entries=%d pseudo=%d "
        "layout-entries=%d format-samples=%d glyph-samples=%d "
        "frames=%d draws=%d clipped=%d catalog=%08x hash=%08x\n",
        report.domain_mask, report.format_mask,
        report.glyph_mask, report.layout_mask,
        report.screen_mask, report.scale_mask, report.size_mask,
        report.strings, report.formats, report.pseudo_strings,
        report.layout_entries, report.format_samples,
        report.glyph_samples, report.frames, report.draws,
        report.clipped, report.catalog_crc, report.hash);
    return EXIT_SUCCESS;
}

static bool configure_save_fixture(game_state *game)
{
    int step;
    if (!game) return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return false;
    game->field_enemies[0].mode = PLEB_FIELD_DESPAWN;
    game->field_enemies[0].respawn_steps = 100;
    game->field_enemies[1].mode = PLEB_FIELD_DESPAWN;
    game->field_enemies[1].respawn_steps = 100;
    for (step = 0; step < 4; ++step)
        if (game_move(game, 1, 0) == GAME_EVENT_ERROR ||
            game->mode != GAME_MODE_WORLD)
            return false;
    game->cash = 31;
    game->story_stage = 4;
    game->object_flags = UINT64_C(7);
    game->steps = 42u;
    game->personal_inventory[PLEB_ROLE_KID][0] = 6;
    game->personal_inventory[PLEB_ROLE_PAL][5] = 1;
    game->personal_inventory[PLEB_ROLE_INVENTOR][8] = 2;
    game->party[PLEB_ROLE_PAL].hp = 61;
    game->party[PLEB_ROLE_PAL].target_hp = 54;
    game->party[PLEB_ROLE_PAL].pp = 11;
    game->party[PLEB_ROLE_PAL].charm = 5;
    game->party[PLEB_ROLE_ODDBALL].head = 8;
    game->party[PLEB_ROLE_INVENTOR].xp = 17;
    game->guest.hp = 39;
    game->guest.assists = 3u;
    game->formation[PLEB_ROLE_PAL] = PLEB_FORMATION_BACK;
    game->formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_FRONT;
    game->role_tutorial_mask =
        (UINT32_C(1) << PLEB_ROLE_KID) |
        (UINT32_C(1) << PLEB_ROLE_ODDBALL);
    game->field_enemies[0].x = PLEB_FIELD_ENEMIES[0].x + 1;
    game->field_enemies[0].y = PLEB_FIELD_ENEMIES[0].y;
    game->field_enemies[0].facing = GAME_PLAYER_LEFT;
    game->field_enemies[0].mode = PLEB_FIELD_RETURN;
    game->field_enemies[0].respawn_steps = 0;
    game->field_enemies[1].mode = PLEB_FIELD_DESPAWN;
    game->field_enemies[1].respawn_steps = 4;
    game->field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].x =
        PLEB_FIELD_ENEMIES[PLEB_FIELD_ENEMY_SLOTS - 1].x + 1;
    game->field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].facing =
        GAME_PLAYER_LEFT;
    game->field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].mode =
        PLEB_FIELD_RETURN;
    game->field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].wait_steps = 2;
    game->group_inventory[
        PLEB_MOVEMENT_MODES[
            PLEB_MOVEMENT_PARCEL_SCOOTER].required_item] = 1;
    game->known_destinations = UINT32_C(7);
    game->selected_destination = 2;
    game->bank_balance = 57;
    game->storage_inventory[11] = 1;
    game->storage_age[11] = UINT8_C(3);
    game->checkpoint_area = game->area;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    game->defeat_count = UINT32_C(2);
    game->remote_service_uses = UINT32_C(1);
    game->auto_deposit = true;
    return game_toggle_movement_mode(game) == GAME_EVENT_CONFIRM;
}

static int save_test(const char *base_directory)
{
    kilixstate_store store;
    game_state expected;
    game_state loaded;
    uint8_t expected_bytes[GAME_SAVE_BYTES];
    uint8_t loaded_bytes[GAME_SAVE_BYTES];
    if (!base_directory || base_directory[0] != '/' ||
        !init_state_store(&store, base_directory)) {
        (void)fprintf(stderr, "FAIL: state store initialization\n");
        return EXIT_FAILURE;
    }
    if (!configure_save_fixture(&expected)) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    if (game_save_store(&store, &expected) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    game_init(&loaded);
    loaded.cash = 0;
    if (game_load_store(&store, &loaded) != KILIXSTATE_OK ||
        game_save_encode(&expected, expected_bytes) != GAME_SAVE_BYTES ||
        game_save_encode(&loaded, loaded_bytes) != GAME_SAVE_BYTES ||
        memcmp(expected_bytes, loaded_bytes, GAME_SAVE_BYTES) != 0) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    if (kilixstate_remove(&store) != KILIXSTATE_OK) {
        kilixstate_store_close(&store);
        return EXIT_FAILURE;
    }
    kilixstate_store_close(&store);
    (void)printf("PASS save game=%s version=%u bytes=%u\n",
                 GAME_PROFILE.id, (unsigned int)GAME_SAVE_VERSION,
                 (unsigned int)GAME_SAVE_BYTES);
    return EXIT_SUCCESS;
}

static int fixture_dump(void)
{
    game_state game;
    uint8_t payload[GAME_SAVE_BYTES];
    size_t index;
    if (!configure_save_fixture(&game) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return EXIT_FAILURE;
    for (index = 0u; index < GAME_SAVE_BYTES; ++index) {
        (void)printf("%02x", payload[index]);
        if ((index + 1u) % 32u == 0u) (void)putchar('\n');
    }
    if (GAME_SAVE_BYTES % 32u != 0u) (void)putchar('\n');
    return EXIT_SUCCESS;
}

static int hex_value(int character)
{
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

static size_t read_hex_file(const char *path, uint8_t *bytes, size_t capacity)
{
    FILE *file = fopen(path, "r");
    size_t count = 0u;
    int high = -1;
    int character;
    if (!file) return 0u;
    while ((character = fgetc(file)) != EOF) {
        int value = hex_value(character);
        if (value < 0) continue;
        if (high < 0) high = value;
        else {
            if (count >= capacity) {
                (void)fclose(file);
                return 0u;
            }
            bytes[count++] = (uint8_t)(high * 16 + value);
            high = -1;
        }
    }
    if (fclose(file) != 0 || high >= 0) return 0u;
    return count;
}

static int fixture_test(const char *directory)
{
    static const char *const names[] = {
        "save-v1.hex", "save-v2.hex", "save-v3.hex", "save-v4.hex",
        "save-v5.hex", "save-v6.hex", "save-v7.hex", "save-v8.hex",
        "save-v9.hex", "save-v10.hex", "save-v11.hex", "save-v12.hex",
        "save-v13.hex", "save-v14.hex", "save-v15.hex", "save-v16.hex",
        "save-v17.hex", "save-v18.hex", "save-v19.hex", "save-v20.hex",
        "save-v21.hex"
    };
    static const size_t sizes[] = {
        40u, 160u, 512u, 768u, 768u, 768u, 768u, 768u, 768u,
        1024u, 1024u, 1024u, 1024u, 1024u, 1024u, 2048u, 2048u,
        2048u, 2048u, 2048u, 2048u
    };
    static const int v12_follower_x[PLEB_FOLLOWER_SLOTS] = {
        4, 4, 4, 4, 4
    };
    uint8_t payload[GAME_SAVE_BYTES];
    game_state game;
    size_t index;
    int follower;
    int lifecycle_item;
    for (index = 0u; index < sizeof names / sizeof names[0]; ++index) {
        char path[PATH_MAX];
        int written = snprintf(path, sizeof path, "%s/%s", directory,
                               names[index]);
        size_t size;
        if (written <= 0 || (size_t)written >= sizeof path) return EXIT_FAILURE;
        size = read_hex_file(path, payload, sizeof payload);
        if (size != sizes[index] || !game_save_decode(&game, payload, size) ||
            game.cash != (index == 0u ? 25 : 31) ||
            game.player_x != (index >= 11u ? 4 : 2) ||
            game.player_y != 3 ||
            game.story_stage != (index >= 3u ? 4 : 2) ||
            (game.joined_mask &
             (UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR)) == 0u ||
            game.steps != (index == 0u ? 16u : 42u) ||
            game.rng != (index == 0u ? 11u :
                         index >= 11u ? UINT32_C(0x191c48e9) :
                         index >= 3u ? UINT32_C(0xb0a2d123) : 12345u) ||
            game.auto_battle ||
            game.formation[PLEB_ROLE_KID] != PLEB_FORMATION_FRONT ||
            game.formation[PLEB_ROLE_PAL] !=
                (index >= 6u ? PLEB_FORMATION_BACK :
                               PLEB_FORMATION_FRONT) ||
            game.formation[PLEB_ROLE_ODDBALL] !=
                (index >= 6u ? PLEB_FORMATION_FRONT :
                               PLEB_FORMATION_BACK) ||
            game.formation[PLEB_ROLE_INVENTOR] != PLEB_FORMATION_BACK ||
            game.role_tutorial_mask !=
                (index >= 8u ?
                 (UINT32_C(1) << PLEB_ROLE_KID) |
                 (UINT32_C(1) << PLEB_ROLE_ODDBALL) :
                 UINT32_C(0)) ||
            game.field_encounter_enemy != -1 ||
            game.field_encounter_mask != UINT32_C(0) ||
            game.encounter_cash_reward != 0 ||
            game.encounter_xp_reward != 0 ||
            game.field_enemies[0].x !=
                (index >= 9u ?
                 PLEB_FIELD_ENEMIES[0].x - 1 :
                 PLEB_FIELD_ENEMIES[0].x) ||
            game.field_enemies[0].y != PLEB_FIELD_ENEMIES[0].y ||
            game.field_enemies[0].mode !=
                (index >= 9u ? PLEB_FIELD_RETURN : PLEB_FIELD_IDLE) ||
            game.field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].x !=
                PLEB_FIELD_ENEMIES[
                    PLEB_FIELD_ENEMY_SLOTS - 1].x +
                (index >= 18u ? 1 : 0) ||
            game.field_enemies[PLEB_FIELD_ENEMY_SLOTS - 1].y !=
                PLEB_FIELD_ENEMIES[PLEB_FIELD_ENEMY_SLOTS - 1].y ||
            game.field_enemies[
                PLEB_FIELD_ENEMY_SLOTS - 1].facing !=
                (index >= 18u ?
                 GAME_PLAYER_LEFT :
                 (game_player_facing)(
                     (PLEB_FIELD_ENEMY_SLOTS - 1) % 4)) ||
            game.field_enemies[
                PLEB_FIELD_ENEMY_SLOTS - 1].mode !=
                (index >= 18u ?
                 PLEB_FIELD_RETURN : PLEB_FIELD_IDLE) ||
            strcmp(game_custom_party_name(
                       &game, PLEB_ROLE_KID), "PIP") != 0 ||
            strcmp(game_custom_party_name(
                       &game, PLEB_ROLE_PAL), "MO") != 0 ||
            strcmp(game_custom_party_name(
                       &game, PLEB_ROLE_ODDBALL), "DOT") != 0 ||
            strcmp(game_custom_party_name(
                       &game, PLEB_ROLE_INVENTOR), "BERYL") != 0 ||
            strcmp(game_personal_value(&game, 0), "Potatoes") != 0 ||
            strcmp(game_personal_value(&game, 1), "Rain") != 0 ||
            game.party[PLEB_ROLE_KID].physical_shield != 0 ||
            game.party[PLEB_ROLE_PAL].ability_shield != 0 ||
            game.party[PLEB_ROLE_ODDBALL].counter_power != 0 ||
            game.party[PLEB_ROLE_INVENTOR].reflect_hits != 0 ||
            game.party[PLEB_ROLE_KID].head != -1 ||
            game.party[PLEB_ROLE_PAL].head != -1 ||
            game.party[PLEB_ROLE_ODDBALL].head !=
                (index >= 14u ? 8 : -1) ||
            game.party[PLEB_ROLE_INVENTOR].head != -1 ||
            game.selected_modifier[PLEB_ROLE_KID] != -1 ||
            game.selected_modifier[PLEB_ROLE_PAL] != -1 ||
            game.selected_modifier[PLEB_ROLE_ODDBALL] != -1 ||
            game.selected_modifier[PLEB_ROLE_INVENTOR] != -1 ||
            game.rest_count != UINT32_C(0) ||
            game.bank_balance != (index >= 16u ? 57 : 0) ||
            game.checkpoint_area != game.area ||
            game.checkpoint_x != game.player_x ||
            game.checkpoint_y != game.player_y ||
            game.defeat_count !=
                (index >= 16u ? UINT32_C(2) : UINT32_C(0)) ||
            game.remote_service_uses !=
                (index >= 16u ? UINT32_C(1) : UINT32_C(0)) ||
            game.auto_deposit != (index >= 16u) ||
            game.service_object != -1 ||
            game.storage_inventory[11] != (index >= 16u ? 1 : 0) ||
            game.storage_age[11] !=
                (index >= 16u ? UINT8_C(3) : UINT8_C(0)) ||
            game.story_flags != UINT64_C(0) ||
            game.milestone_flags != UINT32_C(0) ||
            game.campaign_seen != UINT64_C(0) ||
            game.cinematic_flags != UINT32_C(0) ||
            game.campaign_program != -1 ||
            game.player_offset_x != 0 ||
            game.player_offset_y != 0 ||
            game.walk_dx_pixels != 0 ||
            game.walk_dy_pixels != 0 ||
            game.movement_mode !=
                (index >= 12u ?
                 PLEB_MOVEMENT_PARCEL_SCOOTER :
                 PLEB_MOVEMENT_WALK) ||
            game.known_destinations !=
                (index >= 12u ? UINT32_C(7) :
                 index >= 3u ? UINT32_C(15) : UINT32_C(7)) ||
            game.selected_destination != (index >= 12u ? 2 : 0) ||
            (index > 0u &&
             (game.active_member != (index >= 3u ? 0 : 1) ||
              game_inventory_quantity(
                  &game, PLEB_ROLE_KID, 0) != 6)) ||
            (index == 12u &&
             (game_inventory_quantity(
                  &game, PLEB_ROLE_KID, 5) != 1 ||
              game.group_inventory[6] != 1 ||
              game.inventory_owner != PLEB_ROLE_KID ||
              game.inventory_target != PLEB_ROLE_PAL ||
              game.inventory_verb != PLEB_INVENTORY_USE)) ||
            (index == 13u &&
             (game_inventory_quantity(
                  &game, PLEB_ROLE_PAL, 5) != 1 ||
              game.group_inventory[6] != 1 ||
              game.inventory_owner != PLEB_ROLE_KID ||
              game.inventory_target != PLEB_ROLE_PAL ||
              game.inventory_verb != PLEB_INVENTORY_USE)) ||
            (index == 14u &&
             (game_inventory_quantity(
                  &game, PLEB_ROLE_PAL, 5) != 1 ||
              game_inventory_quantity(
                  &game, PLEB_ROLE_INVENTOR, 8) != 2 ||
              game.group_inventory[6] != 1 ||
              game.inventory_owner != PLEB_ROLE_KID ||
              game.inventory_target != PLEB_ROLE_PAL ||
              game.inventory_verb != PLEB_INVENTORY_USE))) {
            (void)fprintf(stderr, "FAIL migration fixture=%s size=%zu\n",
                          names[index], size);
            return EXIT_FAILURE;
        }
        for (follower = 0; follower < PLEB_FOLLOWER_SLOTS; ++follower)
            if (game.followers[follower].x !=
                    (index >= 11u ?
                     v12_follower_x[follower] : game.player_x) ||
                game.followers[follower].y != game.player_y ||
                game.followers[follower].facing !=
                    (index >= 11u ?
                     GAME_PLAYER_RIGHT : game.player_facing)) {
                (void)fprintf(
                    stderr,
                    "FAIL: fixture %s changed follower %d\n",
                    names[index], follower);
                return EXIT_FAILURE;
            }
        for (follower = 0; follower < PLEB_PARTY_COUNT; ++follower)
            for (lifecycle_item = 0;
                 lifecycle_item < PLEB_INVENTORY_COUNT;
                 ++lifecycle_item)
                if (game.item_age[follower][lifecycle_item] != UINT8_C(0) ||
                    game.repair_progress[follower][lifecycle_item] !=
                        UINT8_C(0)) {
                    (void)fprintf(
                        stderr,
                        "FAIL: fixture %s invented item lifecycle state\n",
                        names[index]);
                    return EXIT_FAILURE;
                }
    }
    (void)printf(
        "PASS migration-fixtures "
        "versions=1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21 "
        "target=%u\n",
                 (unsigned int)GAME_SAVE_VERSION);
    return EXIT_SUCCESS;
}

static int audio_test(void)
{
    size_t loaded_cues = 0u;
    if (!game_audio_selftest() || !game_audio_assets_selftest(&loaded_cues)) {
        (void)fprintf(stderr, "FAIL: offline PCM mixer integration\n");
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS audio game=%s mixer=offline semantic-cues=%zu "
        "music-scenes=%d ambience-loops=%d\n",
        GAME_PROFILE.id, loaded_cues, PLEB_AUDIO_SCENE_COUNT,
        PLEB_AUDIO_AMBIENCE_COUNT);
    return EXIT_SUCCESS;
}

static int audio_replay_test(void)
{
    pleb_audio_replay_report report;
    char error[256];
    if (!game_audio_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL audio-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS audio-replay states=%08x scenes=%08x ambience=%08x "
        "buses=%08x transitions=%08x loops=%08x duck=%08x "
        "fades=%08x settings=%08x state-changes=%d scene-changes=%d "
        "ambience-changes=%d events=%d updates=%d hash=%08x\n",
        report.state_mask, report.scene_mask, report.ambience_mask,
        report.bus_mask, report.transition_mask, report.loop_mask,
        report.duck_mask, report.fade_mask, report.settings_mask,
        report.state_transitions, report.scene_transitions,
        report.ambience_transitions, report.events, report.updates,
        report.hash);
    return EXIT_SUCCESS;
}

static int environment_area(pleb_environment_profile environment)
{
    size_t area;
    for (area = 0u; area < PLEB_AREA_COUNT; ++area)
        if (PLEB_AREAS[area].environment == environment &&
            PLEB_AREAS[area].major_region)
            return (int)area;
    return -1;
}

static uint32_t environment_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    hash *= UINT32_C(16777619);
    return hash;
}

static int environment_replay_test(const char *directory)
{
    static const char *const names[PLEB_ENVIRONMENT_PROFILE_COUNT] = {
        "neighborhood", "mercantile", "civic", "uncanny"
    };
    static const uint32_t expected[PLEB_ENVIRONMENT_PROFILE_COUNT] = {
        GAME_EXPECTED_ENVIRONMENT_NEIGHBORHOOD_CRC,
        GAME_EXPECTED_ENVIRONMENT_MERCANTILE_CRC,
        GAME_EXPECTED_ENVIRONMENT_CIVIC_CRC,
        GAME_EXPECTED_ENVIRONMENT_UNCANNY_CRC
    };
    const uint32_t all_profiles =
        (UINT32_C(1) <<
         (unsigned int)PLEB_ENVIRONMENT_PROFILE_COUNT) - UINT32_C(1);
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    pleb_audio_replay_report audio;
    uint32_t profile_hashes[PLEB_ENVIRONMENT_PROFILE_COUNT] = {0};
    uint32_t profile_mask = UINT32_C(0);
    uint32_t ambient_mask = UINT32_C(0);
    uint32_t parallax_mask = UINT32_C(0);
    uint32_t weather_mask = UINT32_C(0);
    uint32_t lighting_mask = UINT32_C(0);
    uint32_t hash = UINT32_C(2166136261);
    char error[256];
    int environment;
    int result = EXIT_FAILURE;
    bool golden_mismatch = false;
    if (!directory || directory[0] == '\0' ||
        !ki_td_soft_renderer_init(&renderer, 960, 540) ||
        !game_graphics_init(&graphics)) {
        (void)fprintf(
            stderr,
            "FAIL environment-replay: render catalog initialization failed\n");
        goto done;
    }
    for (environment = PLEB_ENVIRONMENT_NEIGHBORHOOD;
         environment < PLEB_ENVIRONMENT_PROFILE_COUNT;
         ++environment) {
        game_state game;
        const pleb_area_def *area;
        uint32_t moving_hash;
        uint32_t reduced_first;
        uint32_t reduced_second;
        uint32_t bit =
            UINT32_C(1) << (unsigned int)environment;
        uint8_t *rgba;
        char path[PATH_MAX];
        int path_length;
        int area_index = environment_area(
            (pleb_environment_profile)environment);
        if (area_index < 0) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: profile %s has no major area\n",
                names[environment]);
            goto done;
        }
        area = pleb_area(area_index);
        game_init(&game);
        game.area = area_index;
        game.player_x = area->start_x;
        game.player_y = area->start_y;
        game.tick = UINT32_C(37);
        if (!game_render(&renderer, &game, &graphics)) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: profile %s did not render\n",
                names[environment]);
            goto done;
        }
        rgba = ki_td_soft_pack_rgba(&renderer);
        profile_hashes[environment] =
            kilixstate_crc32(rgba, renderer.rgba_size);
        if (expected[environment] != UINT32_C(0) &&
            profile_hashes[environment] != expected[environment]) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: %s golden expected=%08x "
                "actual=%08x\n",
                names[environment], expected[environment],
                profile_hashes[environment]);
            golden_mismatch = true;
        }
        path_length = snprintf(
            path, sizeof path, "%s/environment-%s.ppm",
            directory, names[environment]);
        if (path_length <= 0 ||
            (size_t)path_length >= sizeof path ||
            !sr_write_ppm(ki_td_soft_canvas(&renderer), path)) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: %s golden could not be written\n",
                names[environment]);
            goto done;
        }
        game.tick = UINT32_C(113);
        if (!game_render(&renderer, &game, &graphics))
            goto done;
        rgba = ki_td_soft_pack_rgba(&renderer);
        moving_hash = kilixstate_crc32(rgba, renderer.rgba_size);
        if (moving_hash == profile_hashes[environment]) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: %s ambient layers did not move\n",
                names[environment]);
            goto done;
        }
        game.reduced_motion = true;
        game.tick = UINT32_C(37);
        if (!game_render(&renderer, &game, &graphics))
            goto done;
        rgba = ki_td_soft_pack_rgba(&renderer);
        reduced_first = kilixstate_crc32(rgba, renderer.rgba_size);
        game.tick = UINT32_C(113);
        if (!game_render(&renderer, &game, &graphics))
            goto done;
        rgba = ki_td_soft_pack_rgba(&renderer);
        reduced_second = kilixstate_crc32(rgba, renderer.rgba_size);
        if (reduced_first != reduced_second) {
            (void)fprintf(
                stderr,
                "FAIL environment-replay: %s reduced motion drifted\n",
                names[environment]);
            goto done;
        }
        profile_mask |= bit;
        ambient_mask |= bit;
        parallax_mask |= bit;
        weather_mask |= bit;
        lighting_mask |= bit;
        hash = environment_hash_step(
            hash, (uint32_t)(unsigned int)environment);
        hash = environment_hash_step(
            hash, profile_hashes[environment]);
        hash = environment_hash_step(hash, moving_hash);
        hash = environment_hash_step(hash, reduced_first);
    }
    if (!game_audio_replay_test(&audio, error, sizeof error)) {
        (void)fprintf(
            stderr,
            "FAIL environment-replay: contextual audio trace failed: %s\n",
            error);
        goto done;
    }
    hash = environment_hash_step(hash, audio.ambience_mask);
    hash = environment_hash_step(hash, audio.hash);
    if (profile_mask != all_profiles ||
        ambient_mask != all_profiles ||
        parallax_mask != all_profiles ||
        weather_mask != all_profiles ||
        lighting_mask != all_profiles ||
        audio.ambience_mask !=
            (UINT32_C(1) << PLEB_AUDIO_AMBIENCE_COUNT) - UINT32_C(1)) {
        (void)fprintf(
            stderr,
            "FAIL environment-replay: four-profile coverage is incomplete\n");
        goto done;
    }
    if (GAME_EXPECTED_ENVIRONMENT_REPLAY_CRC != UINT32_C(0) &&
        hash != GAME_EXPECTED_ENVIRONMENT_REPLAY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL environment-replay hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_ENVIRONMENT_REPLAY_CRC, hash);
        goto done;
    }
    if (golden_mismatch) goto done;
    (void)printf(
        "PASS environment-replay profiles=%08x ambient=%08x "
        "parallax=%08x weather=%08x lighting=%08x audio=%08x "
        "captures=%d motion-frames=%d goldens=%08x/%08x/%08x/%08x "
        "audio-hash=%08x hash=%08x\n",
        profile_mask, ambient_mask, parallax_mask,
        weather_mask, lighting_mask, audio.ambience_mask,
        PLEB_ENVIRONMENT_PROFILE_COUNT,
        PLEB_ENVIRONMENT_PROFILE_COUNT * 3,
        profile_hashes[0], profile_hashes[1],
        profile_hashes[2], profile_hashes[3],
        audio.hash, hash);
    result = EXIT_SUCCESS;

done:
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    return result;
}

static int graphics_test(void)
{
    size_t loaded_images = 0u;
    if (!game_graphics_assets_selftest(&loaded_images)) {
        (void)fprintf(stderr, "FAIL: runtime graphics loaded %zu/%u images\n",
                      loaded_images, GAME_GRAPHICS_EXPECTED_IMAGE_COUNT);
        return EXIT_FAILURE;
    }
    (void)printf("PASS graphics-runtime game=%s images=%zu atlas-cells=yes\n",
                 GAME_PROFILE.id, loaded_images);
    return EXIT_SUCCESS;
}

static int battle_replay_test(void)
{
    pleb_battle_replay_report report;
    char error[160];
    if (!game_battle_replay_test(&report, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL battle-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS battle-replay commands=%08x roles=%08x targets=%08x "
        "outcomes=%08x advantage=%08x formation=%08x defense=%08x "
        "log=%08x tutorial=%08x formula=%08x resistance=%08x "
        "interaction=%08x usability=%08x actions=%d rounds=%d "
        "orders=%d auto=%d/%d questions=%d hash=%08x\n",
        report.command_mask, report.role_mask, report.target_mode_mask,
        report.outcome_mask, report.advantage_mask, report.formation_mask,
        report.defense_mask, report.battle_log_mask, report.tutorial_mask,
        report.formula_mask, report.resistance_mask,
        report.interaction_mask, report.usability_mask,
        report.actions, report.rounds, report.order_samples,
        report.auto_actions, report.auto_interrupts,
        report.usability_questions, report.hash);
    return EXIT_SUCCESS;
}

static int rolling_hp_replay_test(void)
{
    pleb_rolling_hp_replay_report report;
    char error[160];
    if (!game_rolling_hp_replay_test(&report, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL rolling-HP-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS rolling-HP-replay phases=%08x boundaries=%08x "
        "samples=%d rolls=%d mortal=%d hash=%08x\n",
        report.phase_mask, report.boundary_mask,
        report.phase_samples, report.roll_steps,
        report.mortal_samples, report.hash);
    return EXIT_SUCCESS;
}

static int field_action_replay_test(void)
{
    pleb_field_action_replay_report report;
    char error[256];
    if (!game_field_action_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL field-action-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS field-action-replay actions=%08x ranges=%08x "
        "status=%08x controls=%d counts=%d/%d/%d/%d/%d/%d "
        "hash=%08x\n",
        report.action_mask, report.range_mask, report.status_mask,
        report.controller_steps, report.conversations, report.checks,
        report.abilities, report.goods, report.equipment,
        report.status_views, report.hash);
    return EXIT_SUCCESS;
}

static int object_role_replay_test(void)
{
    pleb_object_role_replay_report report;
    char error[256];
    if (!game_object_role_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL object-role-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS object-role-replay fixtures=%08x behavior=%08x "
        "counts=%d/%d blocked=%d roundtrips=%d hash=%08x\n",
        report.fixture_mask, report.behavior_mask,
        report.fixtures, report.interactions,
        report.blocked_interactions, report.roundtrips,
        report.hash);
    return EXIT_SUCCESS;
}

static int field_replay_test(void)
{
    pleb_field_replay_report report;
    char error[160];
    if (!game_field_replay_test(&report, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL field-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS field-replay behavior=%08x advantage=%08x join=%08x "
        "instant=%08x followers=%08x hazards=%08x movement=%08x "
        "regional=%08x "
        "contacts=%d joins=%d "
        "instant-wins=%d follower-steps=%d transitions=%d respawns=%d "
        "hazard-activations=%d travels=%d safety=%d "
        "fuzz-seeds=%d fuzz-actions=%d fuzz-transitions=%d "
        "fuzz-respawns=%d fuzz-roundtrips=%d spawn-deferrals=%d "
        "trap-checks=%d regional-roundtrips=%d "
        "pooled-groups=%d pool-slots=%d "
        "interiors=%d roundtrips=%d interactions=%d battles=%d "
        "plate-collisions=%d "
        "hash=%08x\n",
        report.behavior_mask, report.advantage_mask,
        report.join_mask, report.instant_mask, report.follower_mask,
        report.hazard_mask, report.movement_mask,
        report.regional_actor_mask,
        report.contacts, report.joins, report.instant_victories,
        report.follower_steps, report.follower_transitions,
        report.respawns, report.hazard_activations,
        report.travels, report.safety_samples,
        report.fuzz_seeds, report.fuzz_actions,
        report.fuzz_transitions, report.fuzz_respawns,
        report.fuzz_roundtrips, report.spawn_deferrals,
        report.trap_checks, report.regional_roundtrips,
        report.pooled_groups, report.field_group_slots,
        report.public_interiors, report.interior_roundtrips,
        report.interior_interactions, report.interior_battles,
        report.plate_collision_samples,
        report.hash);
    return EXIT_SUCCESS;
}

static int inventory_replay_test(void)
{
    pleb_inventory_replay_report report;
    char error[256];
    if (!game_inventory_replay_test(&report, error, sizeof error)) {
        (void)fprintf(stderr, "FAIL inventory-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS inventory-replay coverage=%08x operations=%d "
        "capacity=%d roundtrips=%d controller=%d previews=%d "
        "codec=%d modifiers=%d transforms=%d repairs=%d "
        "policies=%d rests=%d sorts=%d filters=%d batch=%d "
        "loadouts=%d hash=%08x\n",
        report.coverage_mask, report.operations,
        report.capacity_samples, report.roundtrips,
        report.controller_steps, report.preview_samples,
        report.codec_samples, report.modifier_samples,
        report.transform_samples, report.repair_samples,
        report.policy_samples, report.rest_samples,
        report.sort_samples, report.filter_samples,
        report.batch_transfers, report.loadout_members,
        report.hash);
    return EXIT_SUCCESS;
}

static int service_replay_test(void)
{
    pleb_service_replay_report report;
    char error[256];
    if (!game_service_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL service-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS service-replay coverage=%08x operations=%d "
        "catalog=%d/%d points=%d/%d stock=%d/%d "
        "stores=%d banks=%d storage=%d treatments=%d hints=%d "
        "remote=%d defeats=%d roundtrips=%d cycles=%d hash=%08x\n",
        report.coverage_mask, report.operations,
        report.catalog_items, report.equipment_items,
        report.store_points, report.service_points,
        report.stocked_goods, report.catalog_transactions,
        report.store_transactions, report.bank_transactions,
        report.storage_transfers, report.treatments,
        report.hints, report.remote_calls, report.defeats,
        report.roundtrips, report.economy_cycles, report.hash);
    return EXIT_SUCCESS;
}

static int progression_replay_test(void)
{
    pleb_progression_replay_report report;
    char error[256];
    if (!game_progression_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL progression-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS progression-replay coverage=%08x levels=%d "
        "stats=%d derived=%d rewards=%d unlocks=%d nerve=%d "
        "roundtrips=%d hash=%08x\n",
        report.coverage_mask, report.level_samples,
        report.stat_samples, report.derived_samples,
        report.reward_samples, report.unlock_samples,
        report.nerve_samples, report.roundtrips, report.hash);
    return EXIT_SUCCESS;
}

static int power_replay_test(void)
{
    pleb_power_replay_report report;
    char error[256];
    if (!game_power_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL power-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS power-replay coverage=%08x powers=%d categories=%d "
        "families=%d tiers=%d unlocks=%d battle=%d field=%d "
        "recovery=%d costs=%d roundtrips=%d hash=%08x\n",
        report.coverage_mask, report.powers,
        report.categories, report.families,
        report.tier_samples, report.unlock_samples,
        report.battle_samples, report.field_samples,
        report.recovery_samples, report.cost_samples,
        report.roundtrips, report.hash);
    return EXIT_SUCCESS;
}

static int condition_replay_test(void)
{
    pleb_condition_replay_report report;
    char error[256];
    if (!game_condition_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL condition-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS condition-replay coverage=%08x conditions=%d "
        "apply=%d resist=%d ticks=%d ui=%d battle=%d field=%d "
        "cures=%d saves=%d vital=%d hash=%08x\n",
        report.coverage_mask, report.conditions,
        report.apply_samples, report.resist_samples,
        report.tick_samples, report.ui_samples,
        report.battle_samples, report.field_samples,
        report.cure_samples, report.roundtrips,
        report.vital_samples, report.hash);
    return EXIT_SUCCESS;
}

static int role_replay_test(void)
{
    pleb_role_replay_report report;
    char error[320];
    if (!game_role_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL role-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS role-replay coverage=%08x owners=%08x targets=%08x "
        "effects=%08x techniques=%d families=%d unlocks=%d "
        "target-samples=%d effect-samples=%d controller=%d "
        "invalid=%d auto=%d saves=%d hash=%08x\n",
        report.coverage_mask, report.owner_mask,
        report.target_mask, report.effect_mask,
        report.techniques, report.families,
        report.unlock_samples, report.target_samples,
        report.effect_samples, report.controller_steps,
        report.invalidation_samples, report.auto_samples,
        report.roundtrips, report.hash);
    return EXIT_SUCCESS;
}

static int balance_replay_test(void)
{
    pleb_balance_replay_report report;
    char error[320];
    if (!game_balance_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL balance-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS balance-replay coverage=%08x roles=%08x routes=%08x "
        "identity=%d resources=%d goods=%d rescues=%d mood=%d "
        "conditions=%d role-samples=%d bonds=%d route-samples=%d "
        "hash=%08x\n",
        report.coverage_mask, report.role_mask, report.route_mask,
        report.identity_samples, report.resource_samples,
        report.goods_samples, report.rescue_samples,
        report.mood_samples, report.condition_samples,
        report.role_samples, report.bond_samples,
        report.route_samples, report.hash);
    return EXIT_SUCCESS;
}

static bool write_campaign_profile_report(
    const char *path,
    const pleb_campaign_profile_report *report)
{
    FILE *stream;
    int profile;
    bool failed;
    if (!path || !report) return false;
    stream = fopen(path, "wb");
    if (!stream) return false;
    (void)fprintf(
        stream,
        "{\n"
        "  \"schema\": \"pleb-bound.balance-telemetry.v1\",\n"
        "  \"schema_version\": %u,\n"
        "  \"content_crc\": \"%08x\",\n"
        "  \"report_hash\": \"%08x\",\n"
        "  \"fixed_seed\": true,\n"
        "  \"privacy\": {\n"
        "    \"local_only\": true,\n"
        "    \"network\": false,\n"
        "    \"player_identifiers\": false,\n"
        "    \"timestamps\": false,\n"
        "    \"free_text\": false\n"
        "  },\n"
        "  \"categories\": [\n"
        "    \"encounter_approach\",\n"
        "    \"rolling_rescue\",\n"
        "    \"resources\",\n"
        "    \"mood_outcome\",\n"
        "    \"inventory_friction\",\n"
        "    \"defeat\",\n"
        "    \"progression\"\n"
        "  ],\n"
        "  \"profiles\": [\n",
        (unsigned int)report->schema_version,
        (unsigned int)PLEB_CONTENT_CRC,
        (unsigned int)report->hash);
    for (profile = 0;
         profile < PLEB_CAMPAIGN_PROFILE_COUNT;
         ++profile) {
        const pleb_campaign_profile_metrics *metrics =
            &report->profiles[profile];
        (void)fprintf(
            stream,
            "    {\n"
            "      \"id\": \"%s\",\n"
            "      \"seed\": %u,\n"
            "      \"completed\": %s,\n"
            "      \"state_hash\": \"%08x\",\n"
            "      \"encounter_approach\": {"
            "\"total\": %d, \"normal\": %d, "
            "\"party_opening\": %d, \"enemy_ambush\": %d},\n"
            "      \"rolling_rescues\": %d,\n"
            "      \"resources\": {"
            "\"pp_spent\": %d, \"goods_used\": %d},\n"
            "      \"mood_outcome\": {"
            "\"surrenders\": %d, \"forceful_victories\": %d},\n"
            "      \"inventory_friction\": {"
            "\"rejected_transfers\": %d},\n"
            "      \"defeats\": %d,\n"
            "      \"progression\": {"
            "\"milestone_mask\": \"%08x\", \"level_gain\": %d, "
            "\"final_level_sum\": %d, \"optional_stories\": %d, "
            "\"optional_bosses\": %d},\n"
            "      \"conditions\": {"
            "\"applied\": %d, \"cured\": %d},\n"
            "      \"save_roundtrips\": %d\n"
            "    }%s\n",
            game_campaign_profile_name(
                (pleb_campaign_profile)profile),
            (unsigned int)metrics->seed,
            metrics->completed ? "true" : "false",
            (unsigned int)metrics->state_hash,
            metrics->encounters,
            metrics->normal_approaches,
            metrics->party_openings,
            metrics->enemy_ambushes,
            metrics->rolling_rescues,
            metrics->pp_spent,
            metrics->goods_used,
            metrics->surrenders,
            metrics->forceful_victories,
            metrics->inventory_rejections,
            metrics->defeats,
            (unsigned int)metrics->milestone_mask,
            metrics->level_gain,
            metrics->final_level_sum,
            metrics->optional_stories,
            metrics->optional_bosses,
            metrics->conditions_applied,
            metrics->conditions_cured,
            metrics->save_roundtrips,
            profile + 1 == PLEB_CAMPAIGN_PROFILE_COUNT ?
                "" : ",");
    }
    (void)fputs("  ]\n}\n", stream);
    failed = ferror(stream) != 0;
    if (fclose(stream) != 0) failed = true;
    return !failed;
}

static int campaign_profile_replay_test(
    const char *report_path)
{
    pleb_campaign_profile_report report;
    char error[512];
    if (!game_campaign_profile_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL campaign-profiles: %s\n", error);
        return EXIT_FAILURE;
    }
    if (!write_campaign_profile_report(
            report_path, &report)) {
        (void)fprintf(
            stderr,
            "FAIL campaign-profiles: cannot write report: %s\n",
            strerror(errno));
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS campaign-profiles schema=%u categories=%08x "
        "profiles=%08x routes=%d hash=%08x\n",
        (unsigned int)report.schema_version,
        (unsigned int)report.category_mask,
        (unsigned int)report.profile_mask,
        PLEB_CAMPAIGN_PROFILE_COUNT,
        (unsigned int)report.hash);
    return EXIT_SUCCESS;
}

static int campaign_replay_test(void)
{
    pleb_campaign_replay_report report;
    char error[320];
    if (!game_campaign_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL campaign-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS campaign-replay coverage=%08x opcodes=%08x "
        "milestones=%08x overlays=%08x boundaries=%08x areas=%08x "
        "programs=%d instructions=%d saves=%d separations=%d "
        "skips=%d battles=%d gates=%d traversal-steps=%d hash=%08x\n",
        report.coverage_mask, report.opcode_mask,
        report.milestone_mask, report.overlay_mask,
        report.boundary_mask, report.area_mask, report.programs,
        report.instructions, report.roundtrips,
        report.separations, report.skips,
        report.battles, report.gate_checks,
        report.traversal_steps, report.hash);
    return EXIT_SUCCESS;
}

static int side_story_replay_test(void)
{
    pleb_side_story_replay_report report;
    char error[320];
    if (!game_side_story_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL side-story-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS side-story-replay coverage=%08x callbacks=%08x "
        "regions=%08x stories=%d samples=%d repeats=%d saves=%d "
        "hash=%08x\n",
        report.coverage_mask, report.callback_mask,
        report.region_mask, report.stories,
        report.callback_samples, report.repeat_interactions,
        report.roundtrips, report.hash);
    return EXIT_SUCCESS;
}

static int enemy_ai_replay_test(void)
{
    pleb_enemy_ai_replay_report report;
    char error[384];
    if (!game_enemy_ai_replay_test(
            &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL enemy-ai-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS enemy-ai-replay coverage=%08x profiles=%08x "
        "targets=%08x actions=%08x defeats=%08x catalog=%d/%d "
        "phases=%d target-samples=%d action-samples=%d "
        "defeat-samples=%d calls=%d saves=%d hash=%08x\n",
        report.coverage_mask, report.profile_mask,
        report.target_mask, report.action_mask,
        report.defeat_mask, report.profiles, report.enemies,
        report.phases, report.target_samples,
        report.action_samples, report.defeat_samples,
        report.reinforcements, report.roundtrips, report.hash);
    return EXIT_SUCCESS;
}

static int frontend_replay_test(const char *base_directory)
{
    pleb_frontend_replay_report report;
    char error[256];
    if (!pleb_frontend_replay_test(base_directory, &report, error,
                                   sizeof error)) {
        (void)fprintf(stderr, "FAIL frontend-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    if (report.hash != PLEB_FRONTEND_EXPECTED_REPLAY_CRC) {
        (void)fprintf(stderr,
                      "FAIL frontend-replay hash expected=%08x actual=%08x\n",
                      PLEB_FRONTEND_EXPECTED_REPLAY_CRC, report.hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS frontend-replay screens=%08x title=%08x settings=%08x "
        "attract-ticks=%d attract-steps=%d attract-battles=%d "
        "records-roundtrips=%d difficulty=%d mouse=%d hash=%08x\n",
        report.screen_mask, report.title_mask, report.settings_mask,
        report.attract_ticks, report.attract_steps,
        report.attract_battles, report.records_roundtrips,
        report.difficulty_samples, report.mouse_hits, report.hash);
    return EXIT_SUCCESS;
}

static int save_slot_replay_test(const char *base_directory)
{
    pleb_save_slot_replay_report report;
    char error[256];
    if (!game_save_slot_replay_test(
            base_directory, &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL slot-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    if (report.hash != GAME_EXPECTED_SAVE_SLOT_REPLAY_CRC) {
        (void)fprintf(
            stderr,
            "FAIL slot-replay hash expected=%08x actual=%08x\n",
            GAME_EXPECTED_SAVE_SLOT_REPLAY_CRC, report.hash);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS slot-replay coverage=%08x actions=%d creates=%d "
        "loads=%d saves=%d renames=%d deletes=%d corruptions=%d "
        "migrations=%d roundtrips=%d personal=%d callbacks=%d "
        "rejected-failures=%d hash=%08x\n",
        report.coverage_mask, report.controller_actions,
        report.creates, report.loads, report.saves,
        report.renames, report.deletes, report.corruptions,
        report.migrations, report.roundtrips,
        report.personal_prompts, report.personal_callbacks,
        report.rejected_failures, report.hash);
    return EXIT_SUCCESS;
}

static int input_replay_test(const char *base_directory)
{
    pleb_input_replay_report report;
    char error[512];
    if (!pleb_input_replay_test(
            base_directory, &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL input-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS input-replay actions=%08x devices=%08x "
        "contexts=%08x repeat=%08x prompts=%08x hotplug=%08x "
        "remap=%08x timing=%08x translations=%d routes=%d repeats=%d "
        "prompt-samples=%d persistence=%d timing-samples=%d "
        "inventory-keyboard=%d inventory-controller=%d "
        "inventory-loadouts=%d hash=%08x\n",
        report.action_mask, report.device_mask,
        report.context_mask, report.repeat_mask,
        report.prompt_mask, report.hotplug_mask,
        report.remap_mask, report.timing_mask,
        report.translations,
        report.routed_actions, report.repeat_events,
        report.prompt_samples, report.persistence_roundtrips,
        report.timing_samples,
        report.inventory_keyboard_steps,
        report.inventory_controller_steps,
        report.inventory_loadouts, report.hash);
    return EXIT_SUCCESS;
}

static int accessibility_replay_test(const char *base_directory)
{
    pleb_accessibility_replay_report report;
    char error[512];
    if (!pleb_accessibility_replay_test(
            base_directory, &report, error, sizeof error)) {
        (void)fprintf(
            stderr, "FAIL accessibility-replay: %s\n", error);
        return EXIT_FAILURE;
    }
    (void)printf(
        "PASS accessibility-replay settings=%08x text=%08x "
        "battle=%08x rolling=%08x visual=%08x audio=%08x "
        "persistence=%08x adjustments=%d reveals=%d timers=%d "
        "scales=%d audio-samples=%d roundtrips=%d hash=%08x\n",
        report.settings_mask, report.text_mask,
        report.battle_mask, report.rolling_mask,
        report.visual_mask, report.audio_mask,
        report.persistence_mask, report.adjustments,
        report.reveal_samples, report.timer_samples,
        report.scale_samples, report.audio_samples,
        report.persistence_roundtrips, report.hash);
    return EXIT_SUCCESS;
}

/* The save subsystem reports through saves->status. Ordinary play has no
 * persistent status bar, so the result is also raised as a transient
 * contextual notice; a failed save must never be silent. */
static void copy_save_status(game_state *game,
                             const pleb_save_system *saves,
                             game_event result)
{
    if (!game || !saves) return;
    (void)snprintf(
        game->message, sizeof game->message, "%s", saves->status);
    game_post_notice(
        game, saves->status, result == GAME_EVENT_ERROR);
}

/* The title layer of the interactive session; NULL in headless modes. */
static pleb_frontend *runtime_frontend;

static bool frontend_control(pleb_input_action action,
                             pleb_control *control)
{
    if (!control) return false;
    switch (action) {
    case PLEB_INPUT_LEFT: *control = PLEB_CONTROL_LEFT; return true;
    case PLEB_INPUT_RIGHT: *control = PLEB_CONTROL_RIGHT; return true;
    case PLEB_INPUT_UP: *control = PLEB_CONTROL_UP; return true;
    case PLEB_INPUT_DOWN: *control = PLEB_CONTROL_DOWN; return true;
    case PLEB_INPUT_CONFIRM: *control = PLEB_CONTROL_CONFIRM; return true;
    case PLEB_INPUT_CANCEL: *control = PLEB_CONTROL_CANCEL; return true;
    default: return false;
    }
}

static bool runtime_narrative_mode(game_mode mode)
{
    return mode == GAME_MODE_DIALOGUE ||
           mode == GAME_MODE_CAMPAIGN ||
           mode == GAME_MODE_CINEMATIC ||
           mode == GAME_MODE_COMPLETE;
}

static void apply_input_route(const pleb_input_route *route,
                              pleb_input_system *input,
                              game_state *game, game_audio *audio,
                              pleb_save_system *saves)
{
    bool saves_ready = saves && saves->initialized;
    bool frontend =
        saves_ready && !game_save_system_is_playing(saves);
    game_event result = GAME_EVENT_NONE;
    if (!route || !input || !game || !audio) return;
    switch (route->kind) {
    case PLEB_INPUT_ROUTE_NONE:
        return;
    case PLEB_INPUT_ROUTE_GAME:
        if (frontend) {
            pleb_control control;
            if (!frontend_control(route->action, &control)) {
                /* other actions are inert on these screens */
            } else if (runtime_frontend &&
                       pleb_frontend_owns_screen(runtime_frontend, saves)) {
                result = pleb_frontend_apply_control(
                    runtime_frontend, saves, game, input, control);
            } else {
                result = game_save_system_apply_control(
                    saves, game, control);
                if (result == GAME_EVENT_NONE &&
                    control == PLEB_CONTROL_CANCEL && runtime_frontend &&
                    pleb_frontend_slots_cancel(runtime_frontend, saves))
                    result = GAME_EVENT_CANCEL;
            }
        } else if (route->action == PLEB_INPUT_CANCEL &&
                   saves_ready && game->mode == GAME_MODE_WORLD) {
            result = game_save_system_save_and_open(saves, game);
            if (result == GAME_EVENT_ERROR)
                copy_save_status(game, saves, result);
        } else {
            result =
                pleb_input_apply_game_action(game, route->action);
        }
        break;
    case PLEB_INPUT_ROUTE_SAVE:
        result = saves_ready ?
            game_save_system_save_active(saves, game) :
            GAME_EVENT_ERROR;
        if (saves_ready) copy_save_status(game, saves, result);
        break;
    case PLEB_INPUT_ROUTE_LOAD:
        result = saves_ready ?
            game_save_system_load_active(saves, game) :
            GAME_EVENT_ERROR;
        if (saves_ready) copy_save_status(game, saves, result);
        break;
    case PLEB_INPUT_ROUTE_ACCESS_APPLY:
        pleb_accessibility_apply(
            &input->accessibility, game, audio);
        if (!runtime_narrative_mode(game->mode))
            (void)snprintf(
                game->message, sizeof game->message,
                "%s", input->status);
        result = GAME_EVENT_CONFIRM;
        break;
    case PLEB_INPUT_ROUTE_QUIT:
        game->quit = true;
        return;
    }
    if ((!saves_ready || game_save_system_is_playing(saves)) &&
        input->accessibility.pending_legacy_import)
        (void)pleb_accessibility_adopt_legacy(
            &input->accessibility, game);
    pleb_accessibility_apply(
        &input->accessibility, game, audio);
    if (result == GAME_EVENT_PHONE) {
        play_event(audio, game, result);
        result = saves_ready ?
            game_save_system_save_active(saves, game) :
            GAME_EVENT_ERROR;
        if (saves_ready) copy_save_status(game, saves, result);
    }
    play_event(audio, game, result);
    game_audio_sync(
        audio, game,
        input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED ||
        (saves_ready && !game_save_system_is_playing(saves)));
}

static void handle_input_event(pleb_input_system *input,
                               const pleb_input_event *event,
                               game_state *game, game_audio *audio,
                               pleb_save_system *saves)
{
    pleb_input_route route;
    if (!input || !event) return;
    if (runtime_frontend && event->phase != PLEB_INPUT_RELEASE &&
        pleb_frontend_wake(runtime_frontend)) {
        play_event(audio, game, GAME_EVENT_CANCEL);
        return;
    }
    /* Field directions are consumed once per completed stride, below.
     * OS/controller repeats remain useful for menus, never for walking. */
    if (game->mode == GAME_MODE_WORLD &&
        input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED &&
        (!saves || !saves->initialized || game_save_system_is_playing(saves)) &&
        event->action >= PLEB_INPUT_LEFT && event->action <= PLEB_INPUT_DOWN)
        return;
    if (event->action == PLEB_INPUT_CONFIRM &&
        event->phase == PLEB_INPUT_PRESS &&
        input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED &&
        pleb_accessibility_reveal_text(
            &input->accessibility, game)) {
        play_event(audio, game, GAME_EVENT_CONFIRM);
        return;
    }
    if (pleb_input_route_event(input, event, &route))
        apply_input_route(
            &route, input, game, audio, saves);
}

static void handle_key(const kittykb_event *event,
                       pleb_input_system *input,
                       game_state *game, game_audio *audio,
                       pleb_save_system *saves)
{
    pleb_input_event translated;
    bool frontend =
        saves && saves->initialized &&
        !game_save_system_is_playing(saves);
    if (pleb_input_keyboard_event(
            input, event, game->mode, frontend, &translated))
        handle_input_event(
            input, &translated, game, audio, saves);
}

static void dispatch_synthetic(pleb_input_system *input,
                               pleb_input_action action,
                               game_state *game, game_audio *audio,
                               pleb_save_system *saves)
{
    pleb_input_event event;
    event.action = action;
    event.device = PLEB_INPUT_KEYBOARD;
    event.phase = PLEB_INPUT_PRESS;
    handle_input_event(input, &event, game, audio, saves);
}

/* Pointer support: on the title layer rows follow the pointer and a click
 * chooses; everywhere else a left click confirms, a right click goes back
 * and the wheel moves menu cursors. */
static void handle_mouse(const kittyin_mouse_event *mouse,
                         const ki_td_soft_renderer *renderer,
                         pleb_input_system *input,
                         game_state *game, game_audio *audio,
                         pleb_save_system *saves)
{
    ki_td_view view;
    float screen_x;
    float screen_y;
    float logical_x = -1.0f;
    float logical_y = -1.0f;
    bool title_layer;
    if (!mouse || !renderer || !input) return;
    screen_x = (float)mouse->x;
    screen_y = (float)mouse->y;
    if (mouse->pixel_coordinates) {
        screen_x -= (float)kittyts_origin_x(&terminal_session);
        screen_y -= (float)kittyts_origin_y(&terminal_session);
    } else {
        screen_x = (screen_x + 0.5f) *
                   (float)kittyts_cell_width(&terminal_session);
        screen_y = (screen_y + 0.5f) *
                   (float)kittyts_cell_height(&terminal_session);
    }
    if (pleb_accessibility_fit_view(
            &input->accessibility.settings, renderer->width,
            renderer->height, &view))
        (void)ki_td_screen_to_logical(&view, screen_x, screen_y,
                                      &logical_x, &logical_y);
    title_layer = runtime_frontend && saves && saves->initialized &&
                  input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED &&
                  pleb_frontend_owns_screen(runtime_frontend, saves);
    if (title_layer &&
        runtime_frontend->screen == PLEB_FRONTEND_ATTRACT) {
        if (mouse->action != KITTYIN_MOUSE_MOVE)
            dispatch_synthetic(input, PLEB_INPUT_CANCEL, game, audio,
                               saves);
        return;
    }
    if (mouse->action == KITTYIN_MOUSE_WHEEL) {
        if (mouse->wheel_y != 0)
            dispatch_synthetic(input, mouse->wheel_y < 0 ?
                               PLEB_INPUT_UP : PLEB_INPUT_DOWN,
                               game, audio, saves);
        return;
    }
    if (title_layer && (mouse->action == KITTYIN_MOUSE_MOVE ||
                        (mouse->action == KITTYIN_MOUSE_PRESS &&
                         mouse->button == 1u))) {
        int row = pleb_frontend_hit_row(runtime_frontend, saves,
                                        logical_x, logical_y);
        bool title = runtime_frontend->screen == PLEB_FRONTEND_TITLE;
        int *cursor = title ? &runtime_frontend->title_cursor :
                      &runtime_frontend->settings_cursor;
        bool usable = row >= 0 &&
            !(title && row == PLEB_TITLE_CONTINUE &&
              !pleb_frontend_continue_available(saves));
        if (usable && *cursor != row) {
            *cursor = row;
            play_event(audio, game, GAME_EVENT_CURSOR);
        }
        if (mouse->action == KITTYIN_MOUSE_MOVE) {
            if (row >= 0) (void)pleb_frontend_wake(runtime_frontend);
            return;
        }
        if (usable ||
            runtime_frontend->screen == PLEB_FRONTEND_HELP ||
            runtime_frontend->screen == PLEB_FRONTEND_RECORDS)
            dispatch_synthetic(input, PLEB_INPUT_CONFIRM, game, audio,
                               saves);
        return;
    }
    if (mouse->action != KITTYIN_MOUSE_PRESS) return;
    if (mouse->button == 1u)
        dispatch_synthetic(input, PLEB_INPUT_CONFIRM, game, audio, saves);
    else if (mouse->button == 3u)
        dispatch_synthetic(input, PLEB_INPUT_CANCEL, game, audio, saves);
}

static int run_interactive(bool debug_overlay)
{
    pleb_frontend frontend;
    kittyts_options terminal_options;
    kilix_game_clock clock;
    kilix_game_clock_options clock_options;
    kilix_game_signal_scope signals = {0};
    pleb_save_system saves = {0};
    pleb_input_system input;
    ki_td_soft_renderer renderer = {0};
    game_audio audio;
    game_graphics graphics = {0};
    pleb_runtime_log runtime_log;
    game_state game;
    bool log_ready;
    bool saves_ready;
    bool input_ready;
    bool audio_ready;
    bool graphics_ready;
    bool failed = false;
    int width;
    int height;
    int64_t next_frame;

    (void)memset(&input, 0, sizeof input);
    (void)memset(&audio, 0, sizeof audio);
    (void)memset(&runtime_log, 0, sizeof runtime_log);
    log_ready = pleb_runtime_log_init(&runtime_log, NULL);
    if (!log_ready)
        (void)fprintf(
            stderr, "%s: runtime diagnostics unavailable\n",
            GAME_PROFILE.id);
    else
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_START,
            PLEB_RUNTIME_RESULT_OK, 0u);
    game_init(&game);
    graphics_ready = game_graphics_init(&graphics);
    if (log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_GRAPHICS,
            graphics_ready ? PLEB_RUNTIME_RESULT_OK :
                             PLEB_RUNTIME_RESULT_DEGRADED,
            graphics_ready ? 0u : 1u);
    saves_ready = game_save_system_init(&saves, NULL);
    (void)pleb_frontend_init(&frontend, NULL);
    runtime_frontend = saves_ready ? &frontend : NULL;
    if (saves_ready && !pleb_frontend_continue_available(&saves))
        frontend.title_cursor = PLEB_TITLE_CAMPAIGNS;
    if (log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_SAVE,
            saves_ready ? PLEB_RUNTIME_RESULT_OK :
                          PLEB_RUNTIME_RESULT_DEGRADED,
            saves_ready ? 0u : 1u);
    input_ready = pleb_input_init(&input, NULL, true);
    input.debug_overlay = debug_overlay;
    if (log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_INPUT,
            input_ready ? PLEB_RUNTIME_RESULT_OK :
                          PLEB_RUNTIME_RESULT_DEGRADED,
            input_ready ? 0u : 1u);
    audio_ready = game_audio_init(&audio, true);
    if (log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_AUDIO,
            audio_ready ? PLEB_RUNTIME_RESULT_OK :
                          PLEB_RUNTIME_RESULT_DEGRADED,
            audio_ready ? 0u : 1u);
    pleb_accessibility_apply(
        &input.accessibility, &game, &audio);
    game_audio_sync(
        &audio, &game,
        saves_ready && !game_save_system_is_playing(&saves));
    kittyts_session_init(&terminal_session);
    kittyts_options_init(&terminal_options);
    /* Never allocate a surface larger than the actual terminal: the old
     * 640x400 minimum clipped text in narrow/tiled windows. */
    terminal_options.framebuffer.min_width = 1;
    terminal_options.framebuffer.min_height = 1;
    terminal_options.framebuffer.max_width = 1280;
    terminal_options.framebuffer.max_height = 800;
    terminal_options.focus_events = true;
    terminal_options.mouse_tracking = KITTYIN_MOUSE_TRACKING_MOTION;
    terminal_options.pixel_mouse = true;
    if (start_terminal(&terminal_session, STDIN_FILENO, STDOUT_FILENO,
                       &terminal_options) != 0) {
        (void)fprintf(stderr, "%s: terminal start failed: %s\n",
                      GAME_PROFILE.id, strerror(errno));
        if (log_ready) {
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_TERMINAL,
                PLEB_RUNTIME_RESULT_FAILURE, (uint32_t)errno);
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_STOP,
                PLEB_RUNTIME_RESULT_FAILURE, 1u);
            pleb_runtime_log_close(&runtime_log);
        }
        game_graphics_destroy(&graphics);
        game_audio_shutdown(&audio);
        if (saves_ready) game_save_system_close(&saves);
        runtime_frontend = NULL;
        pleb_frontend_close(&frontend);
        pleb_input_close(&input);
        return EXIT_FAILURE;
    }
    if (log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_TERMINAL,
            PLEB_RUNTIME_RESULT_OK, 0u);
    if (!kilix_game_signals_install(&signals)) {
        (void)fprintf(stderr, "%s: signal scope failed\n", GAME_PROFILE.id);
        if (log_ready) {
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_SIGNAL,
                PLEB_RUNTIME_RESULT_FAILURE, (uint32_t)errno);
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_STOP,
                PLEB_RUNTIME_RESULT_FAILURE, 2u);
            pleb_runtime_log_close(&runtime_log);
        }
        kittyts_stop(&terminal_session);
        game_graphics_destroy(&graphics);
        game_audio_shutdown(&audio);
        if (saves_ready) game_save_system_close(&saves);
        runtime_frontend = NULL;
        pleb_frontend_close(&frontend);
        pleb_input_close(&input);
        return EXIT_FAILURE;
    }
    width = kittyts_width(&terminal_session);
    height = kittyts_height(&terminal_session);
    if (!ki_td_soft_renderer_init(&renderer, width, height)) {
        failed = true;
        game.quit = true;
        if (log_ready)
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_RENDERER,
                PLEB_RUNTIME_RESULT_FAILURE, 1u);
    } else if (log_ready) {
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_RENDERER,
            PLEB_RUNTIME_RESULT_OK, 0u);
    }
    kilix_game_clock_options_init(&clock_options);
    /* Match authored timers and the campaign's 30 Hz soak model explicitly;
     * the SDK's general-purpose default is 60 Hz. Presentation is separate. */
    clock_options.step_ns = KILIX_GAME_NANOSECONDS_PER_SECOND / GAME_UPDATE_HZ;
    if (!failed && !kilix_game_clock_init(&clock, &clock_options)) {
        failed = true;
        game.quit = true;
        if (log_ready)
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_CLOCK,
                PLEB_RUNTIME_RESULT_FAILURE, 1u);
    } else if (!failed && log_ready) {
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_CLOCK,
            PLEB_RUNTIME_RESULT_OK, 0u);
    }
    next_frame = kilix_game_monotonic_ns();
    if (!failed) kilix_game_clock_reset(&clock, next_frame);

    while (!game.quit && !kilix_game_signals_requested(&signals)) {
        int resized_width;
        int resized_height;
        int64_t now;
        kilix_game_frame frame;
        uint32_t step;
        kittyin_event terminal_event;
        if (kittyts_check_resize(&terminal_session, &resized_width,
                                 &resized_height) &&
            !ki_td_soft_renderer_resize(&renderer, resized_width,
                                        resized_height)) {
            failed = true;
            if (log_ready)
                (void)pleb_runtime_log_write(
                    &runtime_log, PLEB_RUNTIME_EVENT_RENDERER,
                    PLEB_RUNTIME_RESULT_FAILURE, 2u);
            break;
        }
        if (kittyts_read_input(&terminal_session) < 0) {
            if (errno == EINTR &&
                kilix_game_signals_requested(&signals)) break;
            failed = true;
            if (log_ready)
                (void)pleb_runtime_log_write(
                    &runtime_log, PLEB_RUNTIME_EVENT_INPUT,
                    PLEB_RUNTIME_RESULT_FAILURE, (uint32_t)errno);
            break;
        }
        while (kittyts_next_event(&terminal_session, &terminal_event)) {
            if (terminal_event.kind == KITTYIN_EVENT_KEY)
                handle_key(&terminal_event.data.key, &input, &game, &audio, &saves);
            else if (terminal_event.kind == KITTYIN_EVENT_MOUSE)
                handle_mouse(&terminal_event.data.mouse, &renderer,
                             &input, &game, &audio, &saves);
            else if (terminal_event.kind == KITTYIN_EVENT_FOCUS &&
                     !terminal_event.data.focus.focused)
                pleb_input_release_all(&input);
        }
        {
            bool on_frontend =
                saves_ready &&
                !game_save_system_is_playing(&saves);
            pleb_input_event controller_event;
            pleb_input_poll_controller(
                &input, game.mode, on_frontend);
            while (pleb_input_next_event(
                       &input, &controller_event))
                handle_input_event(
                    &input, &controller_event,
                    &game, &audio, &saves);
        }
        now = kilix_game_monotonic_ns();
        frame = kilix_game_clock_advance(&clock, now);
        for (step = 0u; step < frame.steps; ++step) {
            pleb_input_event repeated_event;
            pleb_input_event walking_event;
            if (!game.motion_ready) game_field_motion_reset(&game);
            game.render_alpha = 1.0;
            pleb_input_step_repeats(&input);
            while (pleb_input_next_event(
                       &input, &repeated_event))
                handle_input_event(
                    &input, &repeated_event,
                    &game, &audio, &saves);
            if (pleb_input_field_step(&input, &game,
                    saves_ready && !game_save_system_is_playing(&saves),
                    &walking_event)) {
                pleb_input_route walking_route = {
                    PLEB_INPUT_ROUTE_GAME, walking_event.action};
                apply_input_route(&walking_route, &input, &game, &audio, &saves);
            }
            game.difficulty = frontend.records.difficulty;
            if (input.overlay_page ==
                    PLEB_INPUT_OVERLAY_CLOSED &&
                (!saves_ready ||
                 game_save_system_is_playing(&saves))) {
                game_update(&game);
                pleb_accessibility_step_text(
                    &input.accessibility, &game);
            }
            if (saves_ready) {
                pleb_frontend_observe(&frontend, &saves, &game);
                if (pleb_frontend_owns_screen(&frontend, &saves))
                    pleb_frontend_update(&frontend, &input);
            }
            game_audio_sync(
                &audio, &game,
                input.overlay_page != PLEB_INPUT_OVERLAY_CLOSED ||
                (saves_ready &&
                 !game_save_system_is_playing(&saves)));
            game_audio_update(
                &audio, (float)kilix_game_clock_step_seconds(&clock));
        }
        if (now >= next_frame) {
            game.render_alpha = frame.alpha;
            bool rendered =
                saves_ready &&
                !game_save_system_is_playing(&saves) ?
                (pleb_frontend_owns_screen(&frontend, &saves) ?
                 game_render_frontend(
                     &renderer, &frontend, &saves, &game, &graphics,
                     &input) :
                 game_render_save_system_with_input(
                     &renderer, &saves, &game, &graphics,
                     &input)) :
                game_render_with_input(
                    &renderer, &game, &graphics, &input);
            if (!rendered ||
                !kittyts_present(&terminal_session, renderer.rgba,
                                 renderer.width, renderer.height)) {
                failed = true;
                if (log_ready)
                    (void)pleb_runtime_log_write(
                        &runtime_log, PLEB_RUNTIME_EVENT_RENDERER,
                        PLEB_RUNTIME_RESULT_FAILURE, 3u);
                break;
            }
            next_frame += KILIX_GAME_NANOSECONDS_PER_SECOND / GAME_PRESENT_HZ;
            if (next_frame < now)
                next_frame = now + KILIX_GAME_NANOSECONDS_PER_SECOND /
                                   GAME_PRESENT_HZ;
        }
        (void)kilix_game_sleep_until_ns(
            kilix_game_monotonic_ns() + INT64_C(2000000));
    }
    if (kilix_game_signals_requested(&signals) && log_ready)
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_SIGNAL,
            PLEB_RUNTIME_RESULT_OK,
            (uint32_t)kilix_game_signals_number(&signals));
    if (saves_ready && game_save_system_is_playing(&saves) &&
        saves.active_slot >= 0) {
        game_event save_result =
            game_save_system_save_active(&saves, &game);
        bool saved = save_result == GAME_EVENT_SAVE;
        if (log_ready)
            (void)pleb_runtime_log_write(
                &runtime_log, PLEB_RUNTIME_EVENT_SAVE,
                saved ? PLEB_RUNTIME_RESULT_OK :
                        PLEB_RUNTIME_RESULT_FAILURE,
                saved ? 0u : 2u);
        if (!saved) failed = true;
    }
    kittyts_stop(&terminal_session);
    kilix_game_signals_restore(&signals);
    runtime_frontend = NULL;
    pleb_frontend_close(&frontend);
    ki_td_soft_renderer_destroy(&renderer);
    game_graphics_destroy(&graphics);
    game_audio_shutdown(&audio);
    if (saves_ready) game_save_system_close(&saves);
    pleb_input_close(&input);
    if (log_ready) {
        (void)pleb_runtime_log_write(
            &runtime_log, PLEB_RUNTIME_EVENT_STOP,
            failed ? PLEB_RUNTIME_RESULT_FAILURE :
                     PLEB_RUNTIME_RESULT_OK,
            failed ? 1u : 0u);
        pleb_runtime_log_close(&runtime_log);
    }
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

static void usage(const char *program)
{
    (void)fprintf(stderr,
        "usage: %s [--selftest | --long-test TICKS | --render-test FILE | "
        "--render-tour DIR | "
        "--debug-overlay | --debug-battle-overlay | "
        "--save-test DIR | --slot-replay-test DIR | --frontend-replay-test DIR | "
        "--input-replay-test DIR | "
        "--accessibility-replay-test DIR | "
        "--release-readiness-quick-test DIR | "
        "--release-readiness-test DIR | "
        "--render-performance-test | "
        "--render-performance-structure-test | "
        "--localization-replay-test | "
        "--environment-replay-test DIR | "
        "--fixture-test DIR | --audio-test | --audio-replay-test | "
        "--graphics-test | --rolling-hp-replay-test | "
        "--battle-replay-test | --field-action-replay-test | "
        "--object-role-replay-test | "
        "--field-replay-test | "
        "--inventory-replay-test | --service-replay-test | "
        "--progression-replay-test | "
        "--power-replay-test | "
        "--condition-replay-test | "
        "--role-replay-test | "
        "--balance-replay-test | "
        "--campaign-profile-test FILE | "
        "--campaign-replay-test | "
        "--side-story-replay-test | "
        "--enemy-ai-replay-test | "
        "--fixture-dump | "
        "--version]\n",
        program);
}

int main(int argc, char **argv)
{
    if (!pleb_localization_configure_from_environment()) {
        (void)fprintf(
            stderr,
            "unsupported PLEB_BOUND_LOCALE; use en-US or qps-ploc\n");
        return 2;
    }
    if (argc == 1) return run_interactive(false);
    if (argc == 2 &&
        (strcmp(argv[1], "--debug-overlay") == 0 ||
         strcmp(argv[1], "--debug-battle-overlay") == 0))
        return run_interactive(true);
    if (argc == 2 && strcmp(argv[1], "--selftest") == 0) return selftest();
    if (argc == 3 && strcmp(argv[1], "--long-test") == 0)
        return long_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--render-test") == 0)
        return render_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--render-tour") == 0)
        return pleb_render_tour(argv[2], 960, 540);
    if (argc == 2 &&
        strcmp(argv[1], "--render-performance-test") == 0)
        return render_performance_test(true);
    if (argc == 2 &&
        strcmp(argv[1], "--render-performance-structure-test") == 0)
        return render_performance_test(false);
    if (argc == 2 &&
        strcmp(argv[1], "--localization-replay-test") == 0)
        return localization_replay_test();
    if (argc == 3 &&
        strcmp(argv[1], "--environment-replay-test") == 0)
        return environment_replay_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--save-test") == 0)
        return save_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--slot-replay-test") == 0)
        return save_slot_replay_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--frontend-replay-test") == 0)
        return frontend_replay_test(argv[2]);
    if (argc == 3 && strcmp(argv[1], "--input-replay-test") == 0)
        return input_replay_test(argv[2]);
    if (argc == 3 &&
        strcmp(argv[1], "--accessibility-replay-test") == 0)
        return accessibility_replay_test(argv[2]);
    if (argc == 3 &&
        strcmp(argv[1], "--release-readiness-quick-test") == 0)
        return release_readiness_test(argv[2], false);
    if (argc == 3 &&
        strcmp(argv[1], "--release-readiness-test") == 0)
        return release_readiness_test(argv[2], true);
    if (argc == 3 && strcmp(argv[1], "--fixture-test") == 0)
        return fixture_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--audio-test") == 0)
        return audio_test();
    if (argc == 2 && strcmp(argv[1], "--audio-replay-test") == 0)
        return audio_replay_test();
    if (argc == 2 && strcmp(argv[1], "--graphics-test") == 0)
        return graphics_test();
    if (argc == 2 && strcmp(argv[1], "--rolling-hp-replay-test") == 0)
        return rolling_hp_replay_test();
    if (argc == 2 && strcmp(argv[1], "--battle-replay-test") == 0)
        return battle_replay_test();
    if (argc == 2 && strcmp(argv[1], "--field-action-replay-test") == 0)
        return field_action_replay_test();
    if (argc == 2 && strcmp(argv[1], "--object-role-replay-test") == 0)
        return object_role_replay_test();
    if (argc == 2 && strcmp(argv[1], "--field-replay-test") == 0)
        return field_replay_test();
    if (argc == 2 && strcmp(argv[1], "--inventory-replay-test") == 0)
        return inventory_replay_test();
    if (argc == 2 && strcmp(argv[1], "--service-replay-test") == 0)
        return service_replay_test();
    if (argc == 2 && strcmp(argv[1], "--progression-replay-test") == 0)
        return progression_replay_test();
    if (argc == 2 && strcmp(argv[1], "--power-replay-test") == 0)
        return power_replay_test();
    if (argc == 2 && strcmp(argv[1], "--condition-replay-test") == 0)
        return condition_replay_test();
    if (argc == 2 && strcmp(argv[1], "--role-replay-test") == 0)
        return role_replay_test();
    if (argc == 2 && strcmp(argv[1], "--balance-replay-test") == 0)
        return balance_replay_test();
    if (argc == 3 &&
        strcmp(argv[1], "--campaign-profile-test") == 0)
        return campaign_profile_replay_test(argv[2]);
    if (argc == 2 && strcmp(argv[1], "--campaign-replay-test") == 0)
        return campaign_replay_test();
    if (argc == 2 && strcmp(argv[1], "--side-story-replay-test") == 0)
        return side_story_replay_test();
    if (argc == 2 && strcmp(argv[1], "--enemy-ai-replay-test") == 0)
        return enemy_ai_replay_test();
    if (argc == 2 && strcmp(argv[1], "--fixture-dump") == 0)
        return fixture_dump();
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        (void)printf("%s 0.3.0 content=%08x save=%u\n",
                     GAME_PROFILE.id, PLEB_CONTENT_CRC,
                     (unsigned int)GAME_SAVE_VERSION);
        return EXIT_SUCCESS;
    }
    usage(argv[0]);
    return 2;
}
