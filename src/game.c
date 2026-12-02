#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void game_init(game_state *game)
{
    const pleb_area_def *area;
    int index;
    if (!game) return;
    (void)memset(game, 0, sizeof *game);
    game->area = 0;
    game->field_camera_area = game->area;
    game->field_camera_ready = false;
    area = pleb_area(game->area);
    if (area) {
        game->player_x = area->start_x;
        game->player_y = area->start_y;
        game->checkpoint_area = game->area;
        game->checkpoint_x = area->start_x;
        game->checkpoint_y = area->start_y;
    }
    game->cash = 18;
    game->rng = UINT32_C(0xb0a2d123);
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->joined_mask = UINT32_C(7);
    game->formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    game->formation[PLEB_ROLE_PAL] = PLEB_FORMATION_FRONT;
    game->formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_BACK;
    game->formation[PLEB_ROLE_INVENTOR] = PLEB_FORMATION_BACK;
    game->guest.kind = PLEB_GUEST_NONE;
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_item = 0;
    game->inventory_owner = 0;
    game->inventory_target = 1;
    game->inventory_verb = PLEB_INVENTORY_USE;
    game->inventory_sort = PLEB_INVENTORY_SORT_CATALOG;
    game->inventory_filter = PLEB_INVENTORY_FILTER_OWNED;
    game->service_object = -1;
    game->service_owner = 0;
    game->service_action = PLEB_SERVICE_PRIMARY;
    game->selected_destination = 0;
    game->encounter_group = -1;
    game->dialogue_object = -1;
    game->cinematic_index = -1;
    game->campaign_program = -1;
    game->scripted_battle_object = -1;
    game->battle_speed = PLEB_BATTLE_SPEED_NORMAL;
    game->rolling_hp_speed = PLEB_ROLLING_HP_SPEED_NORMAL;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_member_def *definition = pleb_member(index);
        game->selected_modifier[index] = -1;
        if (definition)
            (void)game_set_party_name(game, index, definition->name);
    }
    for (index = 0;
         index < PLEB_PERSONAL_PROMPT_COUNT; ++index)
        (void)game_set_personal_value(
            game, index, pb_personal_defaults[index]);
    pb_initialize_field_enemies(game);
    pb_rejoin_followers(game);
    pb_clear_battle_order(game);
    pb_clear_standard_attack(game);
    (void)pb_inventory_add(game, PLEB_ROLE_KID, 0, 3);
    (void)pb_inventory_add(game, PLEB_ROLE_KID, 1, 1);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        member->level = 1;
        member->max_hp = pb_member_max_hp(index, member->level);
        member->max_pp = pb_member_max_pp(index, member->level);
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        member->condition = PLEB_CONDITION_NONE;
        member->weapon = -1;
        member->body = -1;
        member->head = -1;
        member->charm = -1;
        member->bond = 0;
        game->selected_psi[index] = pleb_psi_for_member(index, 0);
        game->selected_role_technique[index] =
            pleb_role_technique_for_member(index, 0);
        pb_refresh_member_psi(game, index);
    }
    pb_discover_current_destination(game);
    pb_set_message(game, "Find Beryl. The neighborhood mailboxes are organizing.");
}

static void advance_rolling_hp(
    game_state *game, pleb_rolling_hp_phase phase)
{
    uint32_t interval;
    int index;
    if (!game || !game_rolling_hp_phase_advances(phase))
        return;
    if (game->rolling_hp_speed ==
            PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE &&
        phase == PLEB_ROLLING_HP_COMMAND)
        return;
    interval =
        game->rolling_hp_speed == PLEB_ROLLING_HP_SPEED_SLOW ?
            UINT32_C(4) :
        game->rolling_hp_speed == PLEB_ROLLING_HP_SPEED_FAST ?
            UINT32_C(1) :
            PLEB_ROLLING_HP_TICKS_PER_POINT;
    if (game->tick % interval != UINT32_C(0))
        return;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0))
            continue;
        if (member->hp > member->target_hp) member->hp--;
        else if (member->hp < member->target_hp) member->hp++;
    }
}

static int battle_timer_step(const game_state *game)
{
    if (!game || !pb_mode_is_battle(game->mode))
        return 1;
    if (game->battle_speed == PLEB_BATTLE_SPEED_FAST)
        return 2;
    if (game->battle_speed == PLEB_BATTLE_SPEED_RELAXED)
        return game->tick % UINT32_C(2) == UINT32_C(0) ? 1 : 0;
    return 1;
}

static void advance_timer(int *timer, int amount)
{
    if (!timer || *timer <= 0 || amount <= 0) return;
    *timer = pb_maximum_int(0, *timer - amount);
}

static uint32_t auto_step_interval(const game_state *game)
{
    if (!game) return GAME_AUTO_STEP_TICKS;
    if (game->battle_speed == PLEB_BATTLE_SPEED_RELAXED)
        return GAME_AUTO_STEP_TICKS * UINT32_C(2);
    if (game->battle_speed == PLEB_BATTLE_SPEED_FAST)
        return GAME_AUTO_STEP_TICKS / UINT32_C(2);
    return GAME_AUTO_STEP_TICKS;
}

static float clamp_camera_axis(float value, float maximum)
{
    if (value < 0.0f) return 0.0f;
    if (value > maximum) return maximum;
    return value;
}

static float approach_camera_axis(
    float current, float target, float maximum_step)
{
    if (target > current + maximum_step)
        return current + maximum_step;
    if (target < current - maximum_step)
        return current - maximum_step;
    return target;
}

static void update_field_camera(game_state *game)
{
    const pleb_area_def *area;
    float player_x;
    float player_y;
    float remaining;
    float focus_x;
    float focus_y;
    float desired_x;
    float desired_y;
    float maximum_x;
    float maximum_y;
    float center_x = (float)GAME_FIELD_VIEW_WIDTH * 0.5f;
    float center_y = (float)GAME_FIELD_VIEW_HEIGHT * 0.5f;
    float step;
    if (!game) return;
    area = pleb_area(game->area);
    if (!area) return;
    maximum_x =
        (float)(area->width * GAME_FIELD_TILE_PIXELS -
                GAME_FIELD_VIEW_WIDTH);
    maximum_y =
        (float)(area->height * GAME_FIELD_TILE_PIXELS -
                GAME_FIELD_VIEW_HEIGHT);
    step = game->reduced_motion ? 10000.0f : game->motion_ready ? 8.0f : 6.0f;
    player_x = (float)game->player_x +
               (float)game->player_offset_x /
                   (float)GAME_FIELD_TILE_PIXELS;
    player_y = (float)game->player_y +
               (float)game->player_offset_y /
                   (float)GAME_FIELD_TILE_PIXELS;
    if (game->walk_ticks > 0u && game->walk_ticks <= UINT32_C(12)) {
        remaining = (float)game->walk_ticks / 12.0f;
        if (game->walk_dx_pixels == 0 && game->walk_dy_pixels == 0) {
            if (game->player_facing == GAME_PLAYER_LEFT)
                player_x += remaining;
            else if (game->player_facing == GAME_PLAYER_RIGHT)
                player_x -= remaining;
            else if (game->player_facing == GAME_PLAYER_UP)
                player_y += remaining;
            else
                player_y -= remaining;
        } else {
            player_x -=
                (float)game->walk_dx_pixels /
                (float)GAME_FIELD_TILE_PIXELS * remaining;
            player_y -=
                (float)game->walk_dy_pixels /
                (float)GAME_FIELD_TILE_PIXELS * remaining;
        }
    }
    if (game->motion_ready && game->motion_area == game->area) {
        player_x = game->field_motion[PLEB_ROLE_KID].x;
        player_y = game->field_motion[PLEB_ROLE_KID].y;
    }
    game->camera_previous_x = game->field_camera_x;
    game->camera_previous_y = game->field_camera_y;
    focus_x = (player_x + 0.5f) * (float)GAME_FIELD_TILE_PIXELS;
    focus_y = (player_y + 0.78f) * (float)GAME_FIELD_TILE_PIXELS;
    if (maximum_x < 0.0f) maximum_x = 0.0f;
    if (maximum_y < 0.0f) maximum_y = 0.0f;
    if (!game->field_camera_ready ||
        game->field_camera_area != game->area) {
        game->field_camera_x = clamp_camera_axis(
            focus_x - center_x, maximum_x);
        game->field_camera_y = clamp_camera_axis(
            focus_y - center_y, maximum_y);
        game->field_camera_area = game->area;
        game->field_camera_ready = true;
        game->camera_previous_x = game->field_camera_x;
        game->camera_previous_y = game->field_camera_y;
        return;
    }
    desired_x = game->field_camera_x;
    desired_y = game->field_camera_y;
    if (focus_x - desired_x <
        center_x - (float)GAME_FIELD_CAMERA_DEAD_ZONE_X)
        desired_x =
            focus_x - center_x +
            (float)GAME_FIELD_CAMERA_DEAD_ZONE_X;
    else if (focus_x - desired_x >
             center_x + (float)GAME_FIELD_CAMERA_DEAD_ZONE_X)
        desired_x =
            focus_x - center_x -
            (float)GAME_FIELD_CAMERA_DEAD_ZONE_X;
    if (focus_y - desired_y <
        center_y - (float)GAME_FIELD_CAMERA_DEAD_ZONE_Y)
        desired_y =
            focus_y - center_y +
            (float)GAME_FIELD_CAMERA_DEAD_ZONE_Y;
    else if (focus_y - desired_y >
             center_y + (float)GAME_FIELD_CAMERA_DEAD_ZONE_Y)
        desired_y =
            focus_y - center_y -
            (float)GAME_FIELD_CAMERA_DEAD_ZONE_Y;
    desired_x = clamp_camera_axis(desired_x, maximum_x);
    desired_y = clamp_camera_axis(desired_y, maximum_y);
    game->field_camera_x = clamp_camera_axis(
        approach_camera_axis(
            game->field_camera_x, desired_x, step),
        maximum_x);
    game->field_camera_y = clamp_camera_axis(
        approach_camera_axis(
            game->field_camera_y, desired_y, step),
        maximum_y);
}

void game_post_notice(game_state *game, const char *text, bool alert)
{
    if (!game) return;
    if (!text || text[0] == '\0') {
        game->notice[0] = '\0';
        game->notice_ticks = 0;
        game->notice_alert = false;
        return;
    }
    (void)snprintf(game->notice, sizeof game->notice, "%s", text);
    game->notice_ticks = GAME_NOTICE_TICKS;
    game->notice_alert = alert;
}

void game_update(game_state *game)
{
    pleb_rolling_hp_phase rolling_phase;
    int timer_step;
    if (!game) return;
    rolling_phase = game_rolling_hp_phase(game);
    game->tick++;
    if (game->notice_ticks > 0) {
        game->notice_ticks--;
        if (game->notice_ticks == 0) {
            game->notice[0] = '\0';
            game->notice_alert = false;
        }
    }
    timer_step = battle_timer_step(game);
    advance_timer(&game->flash_ticks, timer_step);
    if (game->standard_attack_ticks > 0) {
        advance_timer(&game->standard_attack_ticks, timer_step);
        if (game->standard_attack_ticks == 0)
            pb_clear_standard_attack(game);
    }
    if (game->enemy_attack_ticks > 0) {
        advance_timer(&game->enemy_attack_ticks, timer_step);
        if (game->enemy_attack_ticks == 0)
            pb_clear_enemy_attack(game);
    }
    advance_timer(&game->transition_ticks, timer_step);
    if (game->campaign_camera_ticks > 0) {
        game->campaign_camera_ticks--;
        if (game->campaign_camera_ticks == 0) {
            game->campaign_camera_x = 0;
            game->campaign_camera_y = 0;
        }
    }
    if (game->campaign_effect_ticks > 0) {
        game->campaign_effect_ticks--;
        if (game->campaign_effect_ticks == 0)
            game->campaign_effect = PLEB_CAMPAIGN_EFFECT_NONE;
    }
    if (game->mode == GAME_MODE_CAMPAIGN &&
        game->campaign_wait_ticks > 0) {
        game->campaign_wait_ticks--;
        if (game->campaign_wait_ticks == 0)
            (void)pb_continue_campaign(game);
    }
    if (game->walk_ticks > 0u) {
        game->walk_ticks--;
        game->walk_phase++;
        if (game->walk_ticks == 0u) {
            game->walk_dx_pixels = 0;
            game->walk_dy_pixels = 0;
        }
    }
    game_field_motion_step(game);
    update_field_camera(game);
    advance_rolling_hp(game, rolling_phase);
    game_fx_step(game);
    if (!pb_party_conscious(game)) {
        pb_recover_party(game);
    } else if (game->mode == GAME_MODE_ROLE &&
               game->active_member >= 0 &&
               game->active_member < PLEB_PARTY_COUNT &&
               game->party[game->active_member].hp <= 0) {
        game->mode = GAME_MODE_ENCOUNTER;
        game->return_mode = GAME_MODE_WORLD;
        pb_advance_action_order(game);
    } else if (game->mode == GAME_MODE_ENCOUNTER &&
               game->active_member >= 0 &&
               game->active_member < PLEB_PARTY_COUNT &&
               game->party[game->active_member].hp <= 0) {
        pb_advance_action_order(game);
    }
    if (game->mode == GAME_MODE_ENCOUNTER && game->auto_battle &&
        game->transition_ticks == 0 && game->flash_ticks == 0 &&
        game->standard_attack_ticks == 0 &&
        game->tick % auto_step_interval(game) == 0u) {
        pleb_command command =
            pb_choose_auto_command(game, game->active_member);
        (void)pb_battle_command(game, command, true);
    }
}

game_event game_apply_control(game_state *game, pleb_control control)
{
    int dx = 0;
    int dy = 0;
    if (!game || control < PLEB_CONTROL_LEFT ||
        control >= PLEB_CONTROL_COUNT)
        return GAME_EVENT_NONE;
    switch (control) {
    case PLEB_CONTROL_LEFT: dx = -1; break;
    case PLEB_CONTROL_RIGHT: dx = 1; break;
    case PLEB_CONTROL_UP: dy = -1; break;
    case PLEB_CONTROL_DOWN: dy = 1; break;
    case PLEB_CONTROL_CONFIRM: return game_action(game);
    case PLEB_CONTROL_CANCEL: return game_back(game);
    case PLEB_CONTROL_INVENTORY: return game_toggle_inventory(game);
    case PLEB_CONTROL_USE:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_PRIMARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_USE) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_GIVE:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_SECONDARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_GIVE) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_DROP:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_TERTIARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_DROP) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_HELP:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_HELP) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_HELP) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_ROLE:
        return game->mode == GAME_MODE_INVENTORY ?
            game_inventory_distribute_selected(game) :
            game_toggle_role(game);
    case PLEB_CONTROL_CHECK:
        return game->mode == GAME_MODE_INVENTORY ?
            game_inventory_cycle_filter(game, 1) :
            game_check(game);
    case PLEB_CONTROL_POWER:
        return game->mode == GAME_MODE_POWER ?
            game_power_cycle_owner(game, 1) :
            game_toggle_power(game);
    case PLEB_CONTROL_STATUS:
        return game->mode == GAME_MODE_INVENTORY ?
            game_inventory_cycle_sort(game, 1) :
            game_toggle_formation(game);
    case PLEB_CONTROL_COUNT:
        return GAME_EVENT_NONE;
    }
    if (game->mode == GAME_MODE_INVENTORY)
        return game_menu_move(game, dx, dy);
    if (game->mode == GAME_MODE_FORMATION)
        return game_formation_move(game, dx, dy);
    if (game->mode == GAME_MODE_TRAVEL)
        return game_travel_move(game, dy != 0 ? dy : dx);
    if (game->mode == GAME_MODE_SERVICE)
        return pb_service_menu_move(game, dx, dy);
    if (game->mode == GAME_MODE_POWER)
        return game_power_move(game, dx, dy);
    if (game->mode == GAME_MODE_ROLE)
        return game_role_move(game, dx, dy);
    if (game->mode == GAME_MODE_CAMPAIGN) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if (program && game->campaign_pc >= 0 &&
            game->campaign_pc < program->instruction_count &&
            program->instructions[game->campaign_pc].opcode ==
                PLEB_CAMPAIGN_CHOICE && dx != 0) {
            const pleb_campaign_instruction *instruction =
                &program->instructions[game->campaign_pc];
            game->campaign_choice = dx < 0 ? 0 : 1;
            (void)snprintf(
                game->message, sizeof game->message,
                "%c %s     %c %s",
                game->campaign_choice == 0 ? '>' : ' ',
                instruction->text,
                game->campaign_choice == 1 ? '>' : ' ',
                instruction->alternate);
            return GAME_EVENT_CONFIRM;
        }
        return GAME_EVENT_NONE;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (dx != 0) return game_target_next(game, dx);
        if (dy != 0) return game_cycle_psi(game, dy);
        return GAME_EVENT_NONE;
    }
    return game_move(game, dx, dy);
}

game_event game_back(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_DIALOGUE) {
        if (game->campaign_program >= 0)
            return game_campaign_skip(game);
        game->mode = game->return_mode;
        game->dialogue_object = -1;
        pb_set_message(game, "Conversation paused before it became a podcast.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_INVENTORY)
        return game_toggle_inventory(game);
    if (game->mode == GAME_MODE_FORMATION)
        return game_toggle_formation(game);
    if (game->mode == GAME_MODE_TRAVEL)
        return game_toggle_travel(game);
    if (game->mode == GAME_MODE_SERVICE)
        return pb_close_service(game);
    if (game->mode == GAME_MODE_POWER)
        return game_toggle_power(game);
    if (game->mode == GAME_MODE_ROLE)
        return game_toggle_role(game);
    if (game->mode == GAME_MODE_CAMPAIGN ||
        game->mode == GAME_MODE_CINEMATIC)
        return game_campaign_skip(game);
    if (game->mode == GAME_MODE_COMPLETE && game->cinematic_index >= 0) {
        game->cinematic_index = -1;
        pb_set_message(game, "THE END? The mailboxes have filed an appeal.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_RUN);
    game->quit = true;
    return GAME_EVENT_NONE;
}
