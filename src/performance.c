#include "game.h"

#include "accessibility.h"
#include "cinematics.h"
#include "content.h"
#include "graphics.h"
#include "input.h"
#include "save_slots.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define PERFORMANCE_MAX_FRAMES 256
#define PERFORMANCE_HASH_BYTES (PERFORMANCE_MAX_FRAMES * 28)
#define PERFORMANCE_FRAME_BUDGET_NS INT64_C(33333333)
#define PERFORMANCE_AVERAGE_BUDGET_NS INT64_C(25000000)
#define PERFORMANCE_WORST_BUDGET_NS INT64_C(66666666)
#define PERFORMANCE_TIMING_ATTEMPTS 3

#define PERFORMANCE_SIZE_MINIMUM UINT32_C(1)
#define PERFORMANCE_SIZE_REFERENCE UINT32_C(2)
#define PERFORMANCE_SIZE_MAXIMUM UINT32_C(4)
#define PERFORMANCE_SIZE_ALL UINT32_C(7)

#define PERFORMANCE_SCALE_STANDARD UINT32_C(1)
#define PERFORMANCE_SCALE_COMPACT UINT32_C(2)
#define PERFORMANCE_SCALE_LARGE UINT32_C(4)
#define PERFORMANCE_SCALE_ALL UINT32_C(7)

#define PERFORMANCE_CLASS_WORLD UINT32_C(1)
#define PERFORMANCE_CLASS_BATTLE UINT32_C(2)
#define PERFORMANCE_CLASS_TEXT UINT32_C(4)
#define PERFORMANCE_CLASS_WINDOWS UINT32_C(8)
#define PERFORMANCE_CLASS_TRANSITION UINT32_C(16)
#define PERFORMANCE_CLASS_EFFECT UINT32_C(32)
#define PERFORMANCE_CLASS_CINEMATIC UINT32_C(64)
#define PERFORMANCE_CLASS_FRONTEND UINT32_C(128)
#define PERFORMANCE_CLASS_ALL UINT32_C(255)

#define PERFORMANCE_ACCESS_STANDARD UINT32_C(1)
#define PERFORMANCE_ACCESS_REDUCED UINT32_C(2)
#define PERFORMANCE_ACCESS_CONTRAST UINT32_C(4)
#define PERFORMANCE_ACCESS_COMBINED UINT32_C(8)
#define PERFORMANCE_ACCESS_ALL UINT32_C(15)

#define PERFORMANCE_EFFECT_WORLD_MOTION UINT32_C(1)
#define PERFORMANCE_EFFECT_ENEMY_MOTION UINT32_C(2)
#define PERFORMANCE_EFFECT_ATTACK UINT32_C(4)
#define PERFORMANCE_EFFECT_TRANSITION UINT32_C(8)
#define PERFORMANCE_EFFECT_CAMERA UINT32_C(16)
#define PERFORMANCE_EFFECT_FADE UINT32_C(32)
#define PERFORMANCE_EFFECT_PULSE UINT32_C(64)
#define PERFORMANCE_EFFECT_SHAKE_FLASH UINT32_C(128)
#define PERFORMANCE_EFFECT_ALL UINT32_C(255)

#define PERFORMANCE_ASSET_PACKAGED UINT32_C(1)
#define PERFORMANCE_ASSET_FALLBACK UINT32_C(2)
#define PERFORMANCE_ASSET_ALL UINT32_C(3)

#define PERFORMANCE_FAMILY_WORLD UINT32_C(1)
#define PERFORMANCE_FAMILY_BATTLE UINT32_C(2)
#define PERFORMANCE_FAMILY_INTERFACE UINT32_C(4)
#define PERFORMANCE_FAMILY_CINEMATIC UINT32_C(8)
#define PERFORMANCE_FAMILY_EFFECT UINT32_C(16)
#define PERFORMANCE_FAMILY_FALLBACK UINT32_C(32)

typedef struct performance_context {
    ki_td_soft_renderer renderer;
    game_graphics graphics;
    pleb_input_system input;
    pleb_render_performance_report *report;
    const pleb_render_allocation_probe *allocation_probe;
    uint8_t hash_bytes[PERFORMANCE_HASH_BYTES];
    int64_t timings[PERFORMANCE_MAX_FRAMES];
    size_t hash_offset;
    size_t timing_count;
    uint32_t next_tag;
    char *error;
    size_t error_size;
} performance_context;

typedef struct performance_size {
    int width;
    int height;
    uint32_t mask;
} performance_size;

static bool performance_fail(performance_context *context,
                             const char *message)
{
    if (context && context->error && context->error_size > 0u)
        (void)snprintf(
            context->error, context->error_size, "%s", message);
    return false;
}

static bool performance_now(int64_t *nanoseconds)
{
    struct timespec timestamp;
    if (!nanoseconds ||
        clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &timestamp) != 0)
        return false;
    *nanoseconds =
        (int64_t)timestamp.tv_sec * INT64_C(1000000000) +
        (int64_t)timestamp.tv_nsec;
    return true;
}

static bool performance_append_u32(performance_context *context,
                                   uint32_t value)
{
    if (!context ||
        context->hash_offset + 4u > sizeof context->hash_bytes)
        return false;
    context->hash_bytes[context->hash_offset++] = (uint8_t)value;
    context->hash_bytes[context->hash_offset++] = (uint8_t)(value >> 8);
    context->hash_bytes[context->hash_offset++] = (uint8_t)(value >> 16);
    context->hash_bytes[context->hash_offset++] = (uint8_t)(value >> 24);
    return true;
}

static bool performance_capture_frame(
    performance_context *context, uint32_t class_mask,
    uint32_t family_mask, uint32_t asset_mask,
    int64_t start, int64_t finish)
{
    static const size_t sample_numerators[4] = {0u, 1u, 2u, 3u};
    size_t pixels;
    size_t sample;
    int64_t elapsed;
    if (!context || !context->report || !context->renderer.rgba ||
        context->renderer.rgba_size < 4u ||
        context->timing_count >= PERFORMANCE_MAX_FRAMES ||
        finish < start)
        return performance_fail(
            context, "performance frame capture is invalid");
    elapsed = finish - start;
    context->timings[context->timing_count++] = elapsed;
    context->report->class_mask |= class_mask;
    context->report->asset_mask |= asset_mask;
    context->report->frames++;
    context->report->timing_samples++;
    if ((family_mask & PERFORMANCE_FAMILY_WORLD) != 0u)
        context->report->world_frames++;
    if ((family_mask & PERFORMANCE_FAMILY_BATTLE) != 0u)
        context->report->battle_frames++;
    if ((family_mask & PERFORMANCE_FAMILY_INTERFACE) != 0u)
        context->report->interface_frames++;
    if ((family_mask & PERFORMANCE_FAMILY_CINEMATIC) != 0u)
        context->report->cinematic_frames++;
    if ((family_mask & PERFORMANCE_FAMILY_EFFECT) != 0u)
        context->report->effect_frames++;
    if ((family_mask & PERFORMANCE_FAMILY_FALLBACK) != 0u)
        context->report->fallback_frames++;
    if (!performance_append_u32(context, context->next_tag++) ||
        !performance_append_u32(
            context, (uint32_t)context->renderer.width) ||
        !performance_append_u32(
            context, (uint32_t)context->renderer.height))
        return performance_fail(
            context, "performance hash buffer is full");
    pixels = context->renderer.rgba_size / 4u;
    for (sample = 0u; sample < 4u; ++sample) {
        size_t pixel =
            pixels > 1u ?
            (pixels - 1u) * sample_numerators[sample] / 3u : 0u;
        const uint8_t *rgba =
            context->renderer.rgba + pixel * 4u;
        uint32_t packed =
            (uint32_t)rgba[0] |
            (uint32_t)rgba[1] << 8 |
            (uint32_t)rgba[2] << 16 |
            (uint32_t)rgba[3] << 24;
        if (!performance_append_u32(context, packed))
            return performance_fail(
                context, "performance hash buffer is full");
    }
    return true;
}

static bool performance_probe_begin(performance_context *context,
                                    size_t *before)
{
    if (!context || !before) return false;
    *before = 0u;
    if (!context->allocation_probe) return true;
    *before =
        context->allocation_probe->operation_count(
            context->allocation_probe->context);
    context->allocation_probe->set_active(
        context->allocation_probe->context, true);
    return true;
}

static bool performance_probe_end(performance_context *context,
                                  size_t before)
{
    size_t after;
    if (!context || !context->allocation_probe) return true;
    context->allocation_probe->set_active(
        context->allocation_probe->context, false);
    after =
        context->allocation_probe->operation_count(
            context->allocation_probe->context);
    if (after < before)
        return performance_fail(
            context, "render allocation counter moved backwards");
    context->report->allocation_operations += after - before;
    if (after != before)
        return performance_fail(
            context, "steady-state rendering performed allocation work");
    return true;
}

static bool performance_render_game(
    performance_context *context, const game_state *game,
    const game_graphics *graphics, const pleb_input_system *input,
    uint32_t class_mask, uint32_t family_mask, uint32_t asset_mask)
{
    int64_t start;
    int64_t finish;
    size_t allocations_before;
    bool rendered;
    int64_t best = INT64_MAX;
    int attempt;
    /* Rendering is deterministic, so the fastest of a few identical frames
     * measures the renderer rather than scheduler or cache contention on a
     * shared machine. */
    for (attempt = 0; attempt < PERFORMANCE_TIMING_ATTEMPTS; ++attempt) {
        if (!performance_now(&start) ||
            !performance_probe_begin(context, &allocations_before))
            return performance_fail(
                context, "cannot start performance frame timer");
        rendered = game_render_with_input(
            &context->renderer, game, graphics, input);
        if (!performance_probe_end(context, allocations_before))
            return false;
        if (!performance_now(&finish))
            return performance_fail(
                context, "cannot finish performance frame timer");
        if (!rendered)
            return performance_fail(
                context, "game performance frame did not render");
        if (finish - start < best) best = finish - start;
    }
    return performance_capture_frame(
        context, class_mask, family_mask, asset_mask, 0, best);
}

static bool performance_render_save(
    performance_context *context, const pleb_save_system *saves,
    const game_state *game, const game_graphics *graphics,
    const pleb_input_system *input)
{
    int64_t start;
    int64_t finish;
    size_t allocations_before;
    bool rendered;
    int64_t best = INT64_MAX;
    int attempt;
    for (attempt = 0; attempt < PERFORMANCE_TIMING_ATTEMPTS; ++attempt) {
        if (!performance_now(&start) ||
            !performance_probe_begin(context, &allocations_before))
            return performance_fail(
                context, "cannot start frontend performance frame timer");
        rendered = game_render_save_system_with_input(
            &context->renderer, saves, game, graphics, input);
        if (!performance_probe_end(context, allocations_before))
            return false;
        if (!performance_now(&finish))
            return performance_fail(
                context, "cannot finish frontend performance frame timer");
        if (!rendered)
            return performance_fail(
                context, "frontend performance frame did not render");
        if (finish - start < best) best = finish - start;
    }
    start = 0;
    finish = best;
    return performance_capture_frame(
        context,
        PERFORMANCE_CLASS_TEXT |
        PERFORMANCE_CLASS_WINDOWS |
        PERFORMANCE_CLASS_FRONTEND,
        PERFORMANCE_FAMILY_INTERFACE,
        PERFORMANCE_ASSET_PACKAGED, start, finish);
}

static bool performance_prepare_world(game_state *game, int area_index)
{
    const pleb_area_def *area = pleb_area(area_index);
    int member;
    if (!game || !area) return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return false;
    game->area = area_index;
    game->player_x = area->start_x;
    game->player_y = area->start_y;
    game->story_stage = 20;
    game->tick =
        (uint32_t)(unsigned int)(area_index * 23 + 11);
    game->walk_ticks = 8u;
    game->walk_phase =
        (uint32_t)(unsigned int)(area_index * 5 + 3);
    for (member = 0; member < PLEB_FOLLOWER_SLOTS; ++member) {
        game->followers[member].x = game->player_x;
        game->followers[member].y = game->player_y;
        game->followers[member].facing = game->player_facing;
    }
    game->field_enemies[0].mode = PLEB_FIELD_NOTICE;
    game->field_enemies[1].mode = PLEB_FIELD_CHASE;
    game->field_enemies[2].mode = PLEB_FIELD_FLEE;
    game->field_enemies[3].mode = PLEB_FIELD_RETURN;
    return true;
}

static int performance_group_for_visual(int visual_index)
{
    size_t index;
    for (index = 0u; index < PLEB_GROUP_COUNT; ++index)
        if (PLEB_GROUPS[index].visual_profile == visual_index)
            return (int)index;
    return -1;
}

static bool performance_prepare_battle(game_state *game, int visual_index)
{
    int group_index = performance_group_for_visual(visual_index);
    if (!game || group_index < 0) return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    game->story_stage = 20;
    if (game_begin_group(game, group_index, -1) !=
        GAME_EVENT_ENCOUNTER)
        return false;
    game->transition_ticks = 0;
    game->tick =
        (uint32_t)(unsigned int)(visual_index * 29 + 17);
    return true;
}

static void performance_reset_input(performance_context *context)
{
    (void)memset(&context->input, 0, sizeof context->input);
    pleb_input_set_defaults(&context->input);
    pleb_accessibility_set_defaults(
        &context->input.accessibility.settings);
    context->input.controller_fd = -1;
}

static bool performance_size_scale_matrix(performance_context *context)
{
    static const performance_size sizes[] = {
        {640, 400, PERFORMANCE_SIZE_MINIMUM},
        {960, 540, PERFORMANCE_SIZE_REFERENCE},
        {1280, 800, PERFORMANCE_SIZE_MAXIMUM}
    };
    static const pleb_ui_scale scales[] = {
        PLEB_UI_SCALE_STANDARD,
        PLEB_UI_SCALE_COMPACT,
        PLEB_UI_SCALE_LARGE
    };
    size_t size_index;
    size_t scale_index;
    game_state game;
    if (!performance_prepare_world(&game, 0)) return false;
    for (size_index = 0u;
         size_index < sizeof sizes / sizeof sizes[0]; ++size_index) {
        if (!ki_td_soft_renderer_resize(
                &context->renderer, sizes[size_index].width,
                sizes[size_index].height))
            return performance_fail(
                context, "cannot resize performance renderer");
        context->report->size_mask |= sizes[size_index].mask;
        for (scale_index = 0u;
             scale_index < sizeof scales / sizeof scales[0];
             ++scale_index) {
            context->input.accessibility.settings.ui_scale =
                scales[scale_index];
            context->report->scale_mask |=
                UINT32_C(1) << (unsigned int)scales[scale_index];
            game.tick += UINT32_C(7);
            if (!performance_render_game(
                    context, &game, &context->graphics,
                    &context->input,
                    PERFORMANCE_CLASS_WORLD |
                    PERFORMANCE_CLASS_TEXT |
                    PERFORMANCE_CLASS_WINDOWS,
                    PERFORMANCE_FAMILY_WORLD,
                    PERFORMANCE_ASSET_PACKAGED))
                return false;
        }
    }
    performance_reset_input(context);
    return ki_td_soft_renderer_resize(
        &context->renderer, 960, 540);
}

static bool performance_area_matrix(performance_context *context)
{
    size_t area_index;
    for (area_index = 0u; area_index < PLEB_AREA_COUNT; ++area_index) {
        game_state game;
        if (!performance_prepare_world(&game, (int)area_index) ||
            !performance_render_game(
                context, &game, &context->graphics, &context->input,
                PERFORMANCE_CLASS_WORLD |
                PERFORMANCE_CLASS_TEXT |
                PERFORMANCE_CLASS_WINDOWS,
                PERFORMANCE_FAMILY_WORLD,
                PERFORMANCE_ASSET_PACKAGED))
            return performance_fail(
                context, "authored-area performance frame failed");
    }
    return true;
}

static bool performance_battle_matrix(performance_context *context)
{
    size_t visual_index;
    int access_index;
    for (visual_index = 0u;
         visual_index < PLEB_BATTLE_VISUAL_COUNT; ++visual_index) {
        context->report->visual_mask |=
            UINT32_C(1) << (unsigned int)visual_index;
        for (access_index = 0; access_index < 4; ++access_index) {
            game_state game;
            bool reduced = (access_index & 1) != 0;
            bool contrast = (access_index & 2) != 0;
            if (!performance_prepare_battle(
                    &game, (int)visual_index))
                return performance_fail(
                    context, "battle-profile performance setup failed");
            game.reduced_motion = reduced;
            game.high_contrast = contrast;
            context->input.accessibility.settings.reduced_motion =
                reduced;
            context->input.accessibility.settings.high_contrast =
                contrast;
            context->report->access_mask |=
                UINT32_C(1) << (unsigned int)access_index;
            if (!performance_render_game(
                    context, &game, &context->graphics,
                    &context->input,
                    PERFORMANCE_CLASS_BATTLE |
                    PERFORMANCE_CLASS_TEXT |
                    PERFORMANCE_CLASS_WINDOWS |
                    PERFORMANCE_CLASS_EFFECT,
                    PERFORMANCE_FAMILY_BATTLE,
                    PERFORMANCE_ASSET_PACKAGED))
                return false;
        }
    }
    performance_reset_input(context);
    return true;
}

static bool performance_interface_matrix(performance_context *context)
{
    game_state game;
    pleb_save_system saves;
    int member;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_DIALOGUE;
    game.dialogue_object = 0;
    (void)snprintf(
        game.message, sizeof game.message,
        "The performance matrix keeps dialogue typography visible.");
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 1;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_FORMATION;
    game.return_mode = GAME_MODE_WORLD;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_TRAVEL;
    game.return_mode = GAME_MODE_WORLD;
    game.known_destinations = UINT32_C(4095);
    game.selected_destination = 5;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 1)) return false;
    game.mode = GAME_MODE_SERVICE;
    game.return_mode = GAME_MODE_WORLD;
    game.service_object = 7;
    game.service_cursor = 3;
    game.service_owner = PLEB_ROLE_KID;
    game.service_action = PLEB_SERVICE_HELP;
    game.cash = 95;
    game.bank_balance = 120;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_POWER;
    game.return_mode = GAME_MODE_WORLD;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_psi[PLEB_ROLE_INVENTOR] =
        pleb_psi_for_member(PLEB_ROLE_INVENTOR, 4);
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_battle(&game, 3)) return false;
    game.mode = GAME_MODE_ROLE;
    game.return_mode = GAME_MODE_ENCOUNTER;
    game.selected_role_technique[PLEB_ROLE_INVENTOR] =
        pleb_role_technique_for_member(PLEB_ROLE_INVENTOR, 2);
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_BATTLE |
            PERFORMANCE_CLASS_TEXT |
            PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_BATTLE |
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_CAMPAIGN;
    game.return_mode = GAME_MODE_WORLD;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD |
            PERFORMANCE_CLASS_TEXT |
            PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_WORLD |
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_COMPLETE;
    game.campaign_complete = true;
    game.cinematic_index = -1;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    context->input.overlay_page = PLEB_INPUT_OVERLAY_SYSTEM;
    context->input.system_cursor = 3;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;
    context->input.overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
    context->input.binding_cursor = PLEB_INPUT_POWER;
    context->input.binding_column = 2;
    context->input.binding_scroll = PLEB_INPUT_INVENTORY;
    context->input.capture = true;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;
    context->input.overlay_page = PLEB_INPUT_OVERLAY_ACCESSIBILITY;
    context->input.accessibility_cursor = PLEB_ACCESS_ROLLING_HP;
    context->input.capture = false;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_TEXT | PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_INTERFACE,
            PERFORMANCE_ASSET_PACKAGED))
        return false;
    performance_reset_input(context);

    (void)memset(&saves, 0, sizeof saves);
    saves.initialized = true;
    saves.active_slot = -1;
    saves.selected_slot = 0;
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
    if (!performance_render_save(
            context, &saves, &game, &context->graphics,
            &context->input))
        return false;
    saves.screen = PLEB_SAVE_SCREEN_NAMING;
    saves.rename_existing = true;
    saves.name_member = 1;
    saves.keyboard_cursor = 9;
    if (!performance_render_save(
            context, &saves, &game, &context->graphics,
            &context->input))
        return false;
    saves.screen = PLEB_SAVE_SCREEN_PERSONAL;
    saves.personal_prompt = 1;
    saves.keyboard_cursor = 19;
    (void)game_set_personal_value(&game, 0, "Pudding");
    (void)game_set_personal_value(&game, 1, "Hush");
    if (!performance_render_save(
            context, &saves, &game, &context->graphics,
            &context->input))
        return false;
    saves.screen = PLEB_SAVE_SCREEN_DELETE_CONFIRM;
    if (!performance_render_save(
            context, &saves, &game, &context->graphics,
            &context->input))
        return false;
    return true;
}

static bool performance_cinematic_matrix(performance_context *context)
{
    int cinematic_index;
    for (cinematic_index = 0;
         cinematic_index < GAME_CINEMATIC_COUNT; ++cinematic_index) {
        game_state game;
        if (!performance_prepare_world(&game, 0)) return false;
        game.mode = GAME_MODE_CINEMATIC;
        game.cinematic_index = cinematic_index;
        game.campaign_wait_ticks = cinematic_index * 3;
        if (!performance_render_game(
                context, &game, &context->graphics, &context->input,
                PERFORMANCE_CLASS_TEXT |
                PERFORMANCE_CLASS_WINDOWS |
                PERFORMANCE_CLASS_CINEMATIC,
                PERFORMANCE_FAMILY_CINEMATIC,
                PERFORMANCE_ASSET_PACKAGED))
            return false;
    }
    return true;
}

static bool performance_effect_matrix(performance_context *context)
{
    game_state game;

    if (!performance_prepare_world(&game, 0)) return false;
    game.walk_ticks = 12u;
    game.walk_phase = 9u;
    context->report->effect_mask |= PERFORMANCE_EFFECT_WORLD_MOTION;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_battle(&game, 5)) return false;
    game.tick = UINT32_C(73);
    context->report->effect_mask |= PERFORMANCE_EFFECT_ENEMY_MOTION;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_BATTLE | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_BATTLE | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    game.enemy_attack_ticks = PLEB_ENEMY_ATTACK_TICKS;
    game.enemy_attack_actor = 0;
    game.enemy_attack_target = PLEB_ROLE_KID;
    game.enemy_attack_damage = 19;
    context->report->effect_mask |= PERFORMANCE_EFFECT_ATTACK;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_BATTLE | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_BATTLE | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    game.transition_ticks = 12;
    context->report->effect_mask |= PERFORMANCE_EFFECT_TRANSITION;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_BATTLE |
            PERFORMANCE_CLASS_TRANSITION |
            PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_BATTLE | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    if (!performance_prepare_world(&game, 0)) return false;
    game.campaign_camera_x = 1;
    game.campaign_camera_y = -1;
    game.campaign_camera_ticks = 8;
    context->report->effect_mask |= PERFORMANCE_EFFECT_CAMERA;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD |
            PERFORMANCE_CLASS_TRANSITION |
            PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    game.campaign_effect = PLEB_CAMPAIGN_EFFECT_FADE;
    game.campaign_effect_ticks = 7;
    context->report->effect_mask |= PERFORMANCE_EFFECT_FADE;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    game.campaign_effect = PLEB_CAMPAIGN_EFFECT_PULSE;
    game.campaign_effect_ticks = 6;
    context->report->effect_mask |= PERFORMANCE_EFFECT_PULSE;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;

    game.campaign_effect = PLEB_CAMPAIGN_EFFECT_SHAKE;
    game.campaign_effect_ticks = 5;
    game.flash_ticks = 5;
    context->report->effect_mask |=
        PERFORMANCE_EFFECT_SHAKE_FLASH;
    if (!performance_render_game(
            context, &game, &context->graphics, &context->input,
            PERFORMANCE_CLASS_WORLD | PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_EFFECT,
            PERFORMANCE_ASSET_PACKAGED))
        return false;
    return true;
}

static bool performance_fallback_matrix(performance_context *context)
{
    game_state game;
    if (!performance_prepare_world(&game, 0) ||
        !performance_render_game(
            context, &game, NULL, &context->input,
            PERFORMANCE_CLASS_WORLD |
            PERFORMANCE_CLASS_TEXT |
            PERFORMANCE_CLASS_WINDOWS,
            PERFORMANCE_FAMILY_WORLD | PERFORMANCE_FAMILY_FALLBACK,
            PERFORMANCE_ASSET_FALLBACK))
        return false;
    if (!performance_prepare_battle(&game, 11) ||
        !performance_render_game(
            context, &game, NULL, &context->input,
            PERFORMANCE_CLASS_BATTLE |
            PERFORMANCE_CLASS_TEXT |
            PERFORMANCE_CLASS_WINDOWS |
            PERFORMANCE_CLASS_EFFECT,
            PERFORMANCE_FAMILY_BATTLE | PERFORMANCE_FAMILY_FALLBACK,
            PERFORMANCE_ASSET_FALLBACK))
        return false;
    if (!performance_prepare_world(&game, 0)) return false;
    game.mode = GAME_MODE_CINEMATIC;
    game.cinematic_index = GAME_CINEMATIC_DINNER_CODA;
    return performance_render_game(
        context, &game, NULL, &context->input,
        PERFORMANCE_CLASS_TEXT |
        PERFORMANCE_CLASS_WINDOWS |
        PERFORMANCE_CLASS_CINEMATIC,
        PERFORMANCE_FAMILY_CINEMATIC | PERFORMANCE_FAMILY_FALLBACK,
        PERFORMANCE_ASSET_FALLBACK);
}

static void performance_sort_timings(int64_t *timings, size_t count)
{
    size_t index;
    for (index = 1u; index < count; ++index) {
        int64_t value = timings[index];
        size_t cursor = index;
        while (cursor > 0u && timings[cursor - 1u] > value) {
            timings[cursor] = timings[cursor - 1u];
            --cursor;
        }
        timings[cursor] = value;
    }
}

static bool performance_finalize(performance_context *context,
                                 bool enforce_timing)
{
    int64_t sorted[PERFORMANCE_MAX_FRAMES];
    int64_t total = 0;
    size_t expected_battle_frames;
    size_t expected_cinematic_frames;
    size_t expected_frames;
    size_t expected_world_frames;
    size_t index;
    size_t p95_index;
    uint32_t expected_visual_mask;
    char message[192];
    if (!context || !context->report || context->timing_count == 0u)
        return performance_fail(
            context, "performance matrix produced no timing samples");
    expected_visual_mask =
        PLEB_BATTLE_VISUAL_COUNT == 32u ?
        UINT32_MAX :
        (UINT32_C(1) <<
         (unsigned int)PLEB_BATTLE_VISUAL_COUNT) - UINT32_C(1);
    expected_frames =
        9u + PLEB_AREA_COUNT +
        PLEB_BATTLE_VISUAL_COUNT * 4u +
        16u + (size_t)GAME_CINEMATIC_COUNT + 8u + 3u;
    expected_world_frames = PLEB_AREA_COUNT + 16u;
    expected_battle_frames = PLEB_BATTLE_VISUAL_COUNT * 4u + 5u;
    expected_cinematic_frames = (size_t)GAME_CINEMATIC_COUNT + 1u;
    if (context->report->size_mask != PERFORMANCE_SIZE_ALL ||
        context->report->scale_mask != PERFORMANCE_SCALE_ALL ||
        context->report->class_mask != PERFORMANCE_CLASS_ALL ||
        context->report->visual_mask != expected_visual_mask ||
        context->report->access_mask != PERFORMANCE_ACCESS_ALL ||
        context->report->effect_mask != PERFORMANCE_EFFECT_ALL ||
        context->report->asset_mask != PERFORMANCE_ASSET_ALL ||
        (size_t)context->report->frames != expected_frames ||
        (size_t)context->report->world_frames != expected_world_frames ||
        (size_t)context->report->battle_frames != expected_battle_frames ||
        context->report->interface_frames != 16 ||
        (size_t)context->report->cinematic_frames !=
            expected_cinematic_frames ||
        context->report->effect_frames != 8 ||
        context->report->fallback_frames != 3 ||
        (size_t)context->report->timing_samples != expected_frames)
        return performance_fail(
            context, "performance matrix coverage is incomplete");
    (void)memcpy(
        sorted, context->timings,
        context->timing_count * sizeof context->timings[0]);
    performance_sort_timings(sorted, context->timing_count);
    for (index = 0u; index < context->timing_count; ++index)
        total += context->timings[index];
    p95_index =
        (context->timing_count * 95u + 99u) / 100u - 1u;
    context->report->average_ns =
        total / (int64_t)context->timing_count;
    context->report->p95_ns = sorted[p95_index];
    context->report->worst_ns =
        sorted[context->timing_count - 1u];
    context->report->hash =
        kilixstate_crc32(
            context->hash_bytes, context->hash_offset);
    if (GAME_EXPECTED_RENDER_PERFORMANCE_CRC != 0u &&
        context->report->hash !=
            GAME_EXPECTED_RENDER_PERFORMANCE_CRC) {
        (void)snprintf(
            message, sizeof message,
            "performance matrix hash changed: expected %08x actual %08x",
            GAME_EXPECTED_RENDER_PERFORMANCE_CRC,
            context->report->hash);
        return performance_fail(context, message);
    }
    if (enforce_timing &&
        (context->report->average_ns >
             PERFORMANCE_AVERAGE_BUDGET_NS ||
         context->report->p95_ns >
             PERFORMANCE_FRAME_BUDGET_NS ||
         context->report->worst_ns >
             PERFORMANCE_WORST_BUDGET_NS)) {
        (void)snprintf(
            message, sizeof message,
            "render budget exceeded: average=%lldns p95=%lldns worst=%lldns",
            (long long)context->report->average_ns,
            (long long)context->report->p95_ns,
            (long long)context->report->worst_ns);
        return performance_fail(context, message);
    }
    return true;
}

bool game_render_performance_test(
    bool enforce_timing,
    const pleb_render_allocation_probe *allocation_probe,
    pleb_render_performance_report *report,
    char *error, size_t error_size)
{
    performance_context context;
    bool passed = false;
    if (!report || !error || error_size == 0u)
        return false;
    (void)memset(report, 0, sizeof *report);
    error[0] = '\0';
    if (allocation_probe &&
        (!allocation_probe->set_active ||
         !allocation_probe->operation_count)) {
        (void)snprintf(
            error, error_size, "%s",
            "render allocation probe is incomplete");
        return false;
    }
    (void)memset(&context, 0, sizeof context);
    context.report = report;
    context.allocation_probe = allocation_probe;
    context.error = error;
    context.error_size = error_size;
    context.next_tag = UINT32_C(1);
    performance_reset_input(&context);
    if (!ki_td_soft_renderer_init(&context.renderer, 960, 540)) {
        (void)snprintf(
            error, error_size, "%s",
            "cannot initialize performance renderer");
        return false;
    }
    if (!game_graphics_init(&context.graphics)) {
        (void)snprintf(
            error, error_size, "%s",
            "cannot load complete packaged graphics for performance matrix");
        goto done;
    }
    if (!performance_size_scale_matrix(&context) ||
        !performance_area_matrix(&context) ||
        !performance_battle_matrix(&context) ||
        !performance_interface_matrix(&context) ||
        !performance_cinematic_matrix(&context) ||
        !performance_effect_matrix(&context) ||
        !performance_fallback_matrix(&context) ||
        !performance_finalize(&context, enforce_timing))
        goto done;
    passed = true;

done:
    if (allocation_probe)
        allocation_probe->set_active(
            allocation_probe->context, false);
    game_graphics_destroy(&context.graphics);
    ki_td_soft_renderer_destroy(&context.renderer);
    return passed;
}
