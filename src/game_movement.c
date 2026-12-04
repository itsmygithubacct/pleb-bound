#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void face_movement(game_state *game, int dx, int dy)
{
    game_player_facing facing = game->player_facing;
    int slot;
    if (dx < 0) facing = GAME_PLAYER_LEFT;
    else if (dx > 0) facing = GAME_PLAYER_RIGHT;
    else if (dy < 0) facing = GAME_PLAYER_UP;
    else if (dy > 0) facing = GAME_PLAYER_DOWN;
    if (facing != game->player_facing) {
        game->player_facing = facing;
        game->walk_ticks = 0u;
        if (!game->motion_ready) game->walk_phase = 0u;
        game->walk_dx_pixels = 0;
        game->walk_dy_pixels = 0;
    }
    game->followers[PLEB_ROLE_KID] = pb_follower_leader_state(game);
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (!pb_follower_slot_active(game, slot))
            game->followers[slot] =
                game->followers[PLEB_ROLE_KID];
}

bool pb_adjust_field_movement(
    const game_state *game, int *dx, int *dy)
{
    int requested_x;
    if (!game || !dx || !dy ||
        !pb_condition_has_effect(
            game->party[PLEB_ROLE_KID].condition,
            PLEB_CONDITION_EFFECT_FIELD_CONTROL) ||
        !(((*dx == -1 || *dx == 1) && *dy == 0) ||
          ((*dy == -1 || *dy == 1) && *dx == 0)))
        return false;
    requested_x = *dx;
    *dx = -*dy;
    *dy = requested_x;
    return true;
}

static bool hazard_protects_member(
    const game_state *game, const pleb_hazard_def *hazard,
    int member_index)
{
    const pleb_item_def *item;
    const pleb_party_member *member;
    if (!game || !hazard || hazard->protection_item < 0)
        return false;
    item = pleb_item(hazard->protection_item);
    if (!item) return false;
    if (item->kind == PLEB_ITEM_KEY)
        return game_inventory_quantity(
            game, PLEB_ROLE_KID, hazard->protection_item) > 0;
    if (member_index < 0 || member_index >= PLEB_PARTY_COUNT)
        return false;
    member = &game->party[member_index];
    return member->weapon == hazard->protection_item ||
           member->body == hazard->protection_item ||
           member->head == hazard->protection_item ||
           member->charm == hazard->protection_item;
}

game_event pb_apply_field_hazard(
    game_state *game, const pleb_hazard_def *hazard)
{
    int affected = 0;
    int condition_affected = 0;
    int protected_count = 0;
    int amount = 0;
    int index;
    if (!game || !hazard) return GAME_EVENT_NONE;
    if (hazard->effect == PLEB_HAZARD_DAMAGE ||
        hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            int previous;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            if (hazard_protects_member(game, hazard, index)) {
                protected_count++;
                continue;
            }
            member = &game->party[index];
            previous = member->target_hp;
            if (previous > 1)
                member->target_hp =
                    pb_maximum_int(1, previous - hazard->power);
            if (member->target_hp < previous) {
                amount += previous - member->target_hp;
                affected++;
            }
            if (hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION &&
                !game_member_condition_immune(
                    game, index, hazard->condition) &&
                member->condition != hazard->condition) {
                member->condition = hazard->condition;
                condition_affected++;
            }
        }
        if (game->guest.active) {
            int previous = game->guest.hp;
            if (hazard_protects_member(game, hazard, -1)) {
                protected_count++;
            } else {
                if (previous > 1)
                    game->guest.hp =
                        pb_maximum_int(1, previous - hazard->power);
                if (game->guest.hp < previous) {
                    amount += previous - game->guest.hp;
                    affected++;
                }
            }
        }
        game->flash_ticks = pb_maximum_int(game->flash_ticks, 6);
        if (hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s drains %d HP and leaves %d %s; %d protected.",
                hazard->name, amount, condition_affected,
                game_condition_name(hazard->condition),
                protected_count);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s drains %d HP across %d traveler%s; %d protected.",
                hazard->name, amount, affected,
                affected == 1 ? "" : "s", protected_count);
        return amount > 0 ? GAME_EVENT_HIT :
               condition_affected > 0 ? GAME_EVENT_STATUS :
               GAME_EVENT_CONFIRM;
    }
    if (hazard->effect == PLEB_HAZARD_CONDITION) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            if (hazard_protects_member(game, hazard, index) ||
                game_member_condition_immune(
                    game, index, hazard->condition)) {
                protected_count++;
                continue;
            }
            member = &game->party[index];
            if (member->condition != hazard->condition) {
                member->condition = hazard->condition;
                affected++;
            }
        }
        game->flash_ticks = pb_maximum_int(game->flash_ticks, 4);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s leaves %d traveler%s %s; %d protected.",
            hazard->name, affected, affected == 1 ? "" : "s",
            game_condition_name(hazard->condition), protected_count);
        return affected > 0 ? GAME_EVENT_STATUS : GAME_EVENT_STEP;
    }
    if (hazard->effect == PLEB_HAZARD_CURE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            member = &game->party[index];
            if (pb_condition_is_curable(member->condition)) {
                member->condition = PLEB_CONDITION_NONE;
                affected++;
            }
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%s clears %d troublesome condition%s.",
            hazard->name, affected, affected == 1 ? "" : "s");
        return affected > 0 ? GAME_EVENT_HEAL : GAME_EVENT_STEP;
    }
    return GAME_EVENT_NONE;
}

game_event pb_apply_field_condition_ticks(game_state *game)
{
    int affected = 0;
    int amount = 0;
    int index;
    if (!game || game->steps == UINT32_C(0)) return GAME_EVENT_NONE;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member;
        const pleb_condition_def *condition;
        int previous;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member = &game->party[index];
        condition = pleb_condition_definition(member->condition);
        if (!condition ||
            (condition->contexts & PLEB_CONDITION_FIELD) == UINT32_C(0) ||
            (condition->ticks & PLEB_CONDITION_TICK_STEP) == UINT32_C(0) ||
            condition->effect != PLEB_CONDITION_EFFECT_CHILL ||
            condition->period < 1 ||
            game->steps % (uint32_t)condition->period != UINT32_C(0))
            continue;
        previous = member->target_hp;
        if (previous > 1)
            member->target_hp =
                pb_maximum_int(
                    1, previous - condition->magnitude);
        if (member->target_hp < previous) {
            amount += previous - member->target_hp;
            affected++;
        }
    }
    if (amount <= 0) return GAME_EVENT_NONE;
    game->flash_ticks = pb_maximum_int(game->flash_ticks, 3);
    (void)snprintf(
        game->message, sizeof game->message,
        "CHILLED drains %d rolling HP across %d traveler%s.",
        amount, affected, affected == 1 ? "" : "s");
    return GAME_EVENT_HIT;
}

static game_event move_one_field_cell(game_state *game, int dx, int dy)
{
    const pleb_area_def *area;
    const pleb_hazard_def *hazard;
    field_move_result movement = {0};
    int previous_x;
    int previous_y;
    int previous_offset_x;
    int previous_offset_y;
    int field_index;
    char tile;
    game_event field_event;
    game_event hazard_event;
    game_event condition_event;
    bool control_disrupted;
    bool transformed = false;
    bool door_blocked = false;
    int door;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    pb_ensure_follower_leader_synced(game);
    control_disrupted = pb_adjust_field_movement(game, &dx, &dy);
    previous_x = game->player_x;
    previous_y = game->player_y;
    previous_offset_x = game->player_offset_x;
    previous_offset_y = game->player_offset_y;
    face_movement(game, dx, dy);
    area = pleb_area(game->area);
    if (!area) return GAME_EVENT_NONE;
    /* Standing in a doorway and pushing into its wall goes through. */
    door = pb_field_door_at(
        game, game->area, game->player_x, game->player_y);
    if (door >= 0 && game->player_offset_x == 0 &&
        game->player_offset_y == 0 &&
        !pb_tile_walkable_for_game(
            game, game->area, game->player_x + dx, game->player_y + dy))
        return pb_enter_door(game, door);
    if (!pb_resolve_field_move(game, dx, dy, &movement)) {
        pb_set_message(
            game, control_disrupted ?
            "DIZZY turns that step into extremely normal architecture." :
            "That route is blocked by extremely normal architecture.");
        return GAME_EVENT_ERROR;
    }
    pb_field_set_player_anchor(game, movement.anchor_x, movement.anchor_y);
    game->steps++;
    /* Reduced motion halves the stride rather than removing it: zero ticks
     * turned every step into a whole-tile jump, which is a larger visual
     * displacement than the interpolation it was meant to spare. */
    game->walk_ticks = game->reduced_motion ? 6u : 12u;
    game->walk_dx_pixels = movement.dx_pixels;
    game->walk_dy_pixels = movement.dy_pixels;
    field_index = movement.enemy_index;
    if (field_index >= 0) {
        game_event encounter_event = pb_begin_field_encounter(
            game, field_index,
            pb_field_player_contact_advantage(
                &game->field_enemies[field_index], dx, dy));
        if (game->mode != GAME_MODE_ENCOUNTER &&
            encounter_event != GAME_EVENT_INSTANT_VICTORY) {
            game->player_x = previous_x;
            game->player_y = previous_y;
            game->player_offset_x = previous_offset_x;
            game->player_offset_y = previous_offset_y;
            game->steps--;
            game->walk_ticks = 0u;
            game->walk_phase = 0u;
            game->walk_dx_pixels = 0;
            game->walk_dy_pixels = 0;
            game->followers[PLEB_ROLE_KID] =
                pb_follower_leader_state(game);
        } else {
            if (previous_x != game->player_x ||
                previous_y != game->player_y)
                pb_advance_followers(game, previous_x, previous_y);
            else
                game->followers[PLEB_ROLE_KID] =
                    pb_follower_leader_state(game);
            pb_keep_followers_clear_of_field_enemies(game);
            (void)pb_advance_item_transformations(game, false);
        }
        return encounter_event;
    }
    if (previous_x != game->player_x || previous_y != game->player_y)
        pb_advance_followers(game, previous_x, previous_y);
    else
        game->followers[PLEB_ROLE_KID] = pb_follower_leader_state(game);
    pb_keep_followers_clear_of_field_enemies(game);
    /* Stepping onto a doorway toward its wall (up the porch steps, down onto
     * an interior exit mat) enters it; walking across a doorway sideways
     * only points it out. */
    door = movement.kind == FIELD_MOVE_FULL ?
        pb_field_door_at(
            game, game->area, game->player_x, game->player_y) : -1;
    if (door >= 0 &&
        !pb_tile_walkable_for_game(
            game, game->area, game->player_x + dx, game->player_y + dy)) {
        game_event door_event = pb_enter_door(game, door);
        if (door_event == GAME_EVENT_DOOR) return door_event;
        door_blocked = true;
    }
    transformed =
        pb_advance_item_transformations(game, true) > 0;
    condition_event = pb_apply_field_condition_ticks(game);
    tile = game_world_tile(
        game, game->area, game->player_x, game->player_y);
    hazard = pb_field_hazard_at(
        game->area, game->player_x, game->player_y);
    hazard_event = pb_apply_field_hazard(game, hazard);
    if (hazard_event == GAME_EVENT_NONE &&
        condition_event == GAME_EVENT_NONE && !door_blocked) {
        if (tile == 'D') {
            pb_set_message(
                game, "A doorway. Walk into it, or press Enter.");
        } else if (tile == 'N' || tile == 'P' || tile == 'O') {
            pb_set_message(
                game, "Something nearby seems interactable. Press Enter.");
        } else if (transformed) {
            /* The lifecycle helper already supplied the useful message. */
        } else if (control_disrupted) {
            pb_set_message(game, "DIZZY turns the requested step clockwise.");
        } else {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // sidewalk step %u", area->location, game->steps);
        }
    }
    field_event = pb_advance_field_enemies(game);
    if (field_event != GAME_EVENT_NONE) return field_event;
    if (area->encounter_stride > 0 && game->steps > 0u &&
        game->steps % (uint32_t)area->encounter_stride == 0u)
        return game_begin_encounter(game);
    return hazard_event != GAME_EVENT_NONE ?
           hazard_event :
           condition_event != GAME_EVENT_NONE ?
           condition_event : GAME_EVENT_STEP;
}

game_event game_move(game_state *game, int dx, int dy)
{
    const pleb_movement_mode_def *mode;
    game_event result = GAME_EVENT_NONE;
    bool mounted;
    int step_count;
    int step;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    mode = pleb_movement_mode_definition((int)game->movement_mode);
    mounted = mode && mode->kind == PLEB_MOVEMENT_KIND_MOUNT;
    if (!mode || !pb_movement_mode_eligible(game, game->movement_mode)) {
        pb_dismount_party(game);
        mode = pleb_movement_mode_definition(PLEB_MOVEMENT_WALK);
        mounted = false;
    }
    step_count = mounted ? mode->steps_per_input : 1;
    for (step = 0; step < step_count; ++step) {
        result = move_one_field_cell(game, dx, dy);
        if (result == GAME_EVENT_ERROR) {
            if (mounted) {
                pb_dismount_party(game);
                pb_set_message(
                    game,
                    "The Parcel Scooter meets architecture and safely dismounts.");
            }
            return result;
        }
        if (mounted &&
            (game->mode != GAME_MODE_WORLD ||
             pb_field_hazard_at(
                 game->area, game->player_x, game->player_y) ||
             result != GAME_EVENT_STEP)) {
            pb_dismount_party(game);
            return result;
        }
    }
    if (mounted)
        (void)snprintf(
            game->message, sizeof game->message,
            "Parcel Scooter // %d checked cells // step %u.",
            step_count, game->steps);
    return result;
}
