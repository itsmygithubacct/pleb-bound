#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool game_destination_known(const game_state *game, int destination)
{
    const pleb_area_def *area = pleb_area(destination);
    return game && destination >= 0 &&
           (size_t)destination < PLEB_AREA_COUNT &&
           destination < 32 &&
           area && area->fast_travel &&
           (game->known_destinations &
            (UINT32_C(1) << (unsigned int)destination)) != UINT32_C(0);
}

char game_world_tile(const game_state *game, int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    char tile;
    size_t index;
    if (!area || x < 0 || x >= area->width ||
        y < 0 || y >= area->height)
        return '\0';
    tile = area->tiles[y][x];
    if (!game) return tile;
    for (index = 0u; index < PLEB_CAMPAIGN_OVERLAY_COUNT; ++index) {
        const pleb_campaign_overlay_def *overlay =
            &PLEB_CAMPAIGN_OVERLAYS[index];
        if (overlay->area == area_index &&
            overlay->x == x && overlay->y == y &&
            (game->milestone_flags & overlay->requires) ==
                overlay->requires &&
            (game->milestone_flags & overlay->forbids) == UINT32_C(0))
            tile = overlay->tile;
    }
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        if (object->area != area_index ||
            (object->roles & PLEB_OBJECT_ROLE_MOVEMENT) == UINT32_C(0) ||
            object->flag < 0 || object->flag >= 64 ||
            (game->object_flags &
             (UINT64_C(1) << (unsigned int)object->flag)) == UINT64_C(0))
            continue;
        if (object->x == x && object->y == y)
            tile = '.';
        else if (object->move_x == x && object->move_y == y)
            tile = PLEB_AREAS[area_index].tiles[object->y][object->x];
    }
    return tile;
}

bool pb_tile_walkable_for_game(
    const game_state *game, int area_index, int x, int y)
{
    char tile = game_world_tile(game, area_index, x, y);
    return tile != '\0' && tile != '#' && tile != '~' && tile != 'X' &&
           !game_field_vehicle_blocks_cell(area_index, x, y);
}

const pleb_hazard_def *pb_field_hazard_at(
    int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    if (!area || x < 0 || x >= area->width ||
        y < 0 || y >= area->height)
        return NULL;
    return pleb_hazard_for_tile(area->tiles[y][x]);
}

uint32_t pb_destination_mask_all(void)
{
    uint32_t mask = UINT32_C(0);
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT && index < 32u; ++index)
        if (PLEB_AREAS[index].fast_travel)
            mask |= UINT32_C(1) << (unsigned int)index;
    return mask;
}

int pb_fast_travel_destination_count(void)
{
    int count = 0;
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index)
        if (PLEB_AREAS[index].fast_travel) count++;
    return count;
}

int pb_fast_travel_destination_at(int ordinal)
{
    size_t index;
    if (ordinal < 0) return -1;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index) {
        if (!PLEB_AREAS[index].fast_travel) continue;
        if (ordinal == 0) return (int)index;
        ordinal--;
    }
    return -1;
}

void pb_discover_current_destination(game_state *game)
{
    const pleb_area_def *area;
    const pleb_area_def *region;
    int destination;
    uint32_t bit;
    if (!game) return;
    area = pleb_area(game->area);
    if (!area) return;
    destination = area->region;
    region = pleb_area(destination);
    if (!region || !region->fast_travel ||
        destination < 0 || destination >= 32 ||
        game->story_stage < region->destination_unlock_stage)
        return;
    bit = UINT32_C(1) << (unsigned int)destination;
    game->known_destinations |= bit;
    if (!game_destination_known(game, game->selected_destination))
        game->selected_destination = destination;
}

bool pb_movement_mode_eligible(
    const game_state *game, pleb_movement_mode mode)
{
    const pleb_movement_mode_def *definition =
        pleb_movement_mode_definition((int)mode);
    if (!game || !definition || game->area < 0 ||
        game->area >= PLEB_MAX_AREAS ||
        game->story_stage < definition->required_stage ||
        (definition->area_mask &
         (UINT64_C(1) << (unsigned int)game->area)) == UINT64_C(0) ||
        (definition->required_item >= 0 &&
         game_inventory_quantity(
             game, PLEB_ROLE_KID, definition->required_item) <= 0))
        return false;
    if (definition->kind == PLEB_MOVEMENT_KIND_MOUNT &&
        (game_member_vital_state(game, PLEB_ROLE_KID) != PLEB_VITAL_READY ||
         pb_condition_is_curable(
             game->party[PLEB_ROLE_KID].condition)))
        return false;
    return true;
}

void pb_dismount_party(game_state *game)
{
    if (game) game->movement_mode = PLEB_MOVEMENT_WALK;
}

bool pb_follower_slot_active(const game_state *game, int slot)
{
    if (!game || slot < 0 || slot >= PLEB_FOLLOWER_SLOTS) return false;
    if (slot == PLEB_ROLE_KID) return true;
    if (slot == PLEB_GUEST_FOLLOWER_SLOT) return game->guest.active;
    return (game->joined_mask &
            (UINT32_C(1) << (unsigned int)slot)) != 0u;
}

pleb_follower_state pb_follower_leader_state(const game_state *game)
{
    pleb_follower_state leader = {0, 0, GAME_PLAYER_DOWN};
    if (!game) return leader;
    leader.x = game->player_x;
    leader.y = game->player_y;
    leader.facing = game->player_facing;
    return leader;
}

void pb_rejoin_followers(game_state *game)
{
    pleb_follower_state leader;
    int slot;
    if (!game) return;
    leader = pb_follower_leader_state(game);
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        game->followers[slot] = leader;
}

bool pb_relocate_party(game_state *game, int area_index, int x, int y)
{
    if (!game || !pleb_area(area_index) ||
        !pb_tile_walkable_for_game(game, area_index, x, y))
        return false;
    game->area = area_index;
    game->player_x = x;
    game->player_y = y;
    pb_field_reset_player_subcell(game);
    pb_dismount_party(game);
    pb_rejoin_followers(game);
    pb_discover_current_destination(game);
    if (game->motion_ready) {
        game->field_camera_ready = false;
        game_field_motion_reset(game);
    }
    return true;
}

bool pb_transition_party(game_state *game, int area_index, int x, int y)
{
    if (!pb_relocate_party(game, area_index, x, y)) return false;
    /* Reduced motion replaces the wipe with a still card in the renderer;
     * the dwell itself is kept so the destination still announces itself
     * instead of the whole reveal disappearing. */
    game->transition_ticks = 12;
    game->event_serial++;
    return true;
}

void pb_ensure_follower_leader_synced(game_state *game)
{
    const pleb_follower_state *leader;
    if (!game) return;
    leader = &game->followers[PLEB_ROLE_KID];
    if (leader->x != game->player_x || leader->y != game->player_y ||
        leader->facing != game->player_facing)
        pb_rejoin_followers(game);
}

int pb_capture_follower_trail(
    const game_state *game,
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1])
{
    int count = 0;
    int slot;
    if (!game || !trail) return 0;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (pb_follower_slot_active(game, slot))
            trail[count++] = game->followers[slot];
    return count;
}

void pb_realign_follower_membership(
    game_state *game,
    const pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1],
    int trail_count)
{
    pleb_follower_state leader;
    int active_index = 0;
    int slot;
    if (!game) return;
    leader = pb_follower_leader_state(game);
    game->followers[PLEB_ROLE_KID] = leader;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        if (!pb_follower_slot_active(game, slot)) {
            game->followers[slot] = leader;
            continue;
        }
        if (trail && trail_count > 0) {
            int source = pb_minimum_int(active_index, trail_count - 1);
            game->followers[slot] = trail[source];
        } else {
            game->followers[slot] = leader;
        }
        active_index++;
    }
}

void pb_advance_followers(game_state *game, int previous_x,
                              int previous_y)
{
    pleb_follower_state predecessor;
    pleb_follower_state leader;
    int slot;
    if (!game) return;
    predecessor.x = previous_x;
    predecessor.y = previous_y;
    predecessor.facing = game->player_facing;
    leader = pb_follower_leader_state(game);
    game->followers[PLEB_ROLE_KID] = leader;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        if (pb_follower_slot_active(game, slot)) {
            pleb_follower_state previous = game->followers[slot];
            game->followers[slot] = predecessor;
            predecessor = previous;
        } else {
            game->followers[slot] = leader;
        }
    }
}

bool pb_follower_at(const game_state *game, int area_index, int x, int y)
{
    int slot;
    if (!game || game->area != area_index) return false;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        if (!pb_follower_slot_active(game, slot)) continue;
        if (slot == PLEB_ROLE_KID) {
            int player_anchor_x =
                game->player_x * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_X + game->player_offset_x;
            int player_anchor_y =
                game->player_y * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_Y + game->player_offset_y;
            int cell_anchor_x =
                x * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_X;
            int cell_anchor_y =
                y * GAME_FIELD_TILE_PIXELS +
                GAME_FIELD_FOOT_ANCHOR_Y;
            int distance_x = player_anchor_x - cell_anchor_x;
            int distance_y = player_anchor_y - cell_anchor_y;
            if (distance_x < 0) distance_x = -distance_x;
            if (distance_y < 0) distance_y = -distance_y;
            if (distance_x < GAME_FIELD_FEET_HALF_WIDTH * 2 &&
                distance_y < GAME_FIELD_FEET_HEIGHT)
                return true;
        } else if (game->followers[slot].x == x &&
                   game->followers[slot].y == y) {
            return true;
        }
    }
    return false;
}

bool pb_follower_train_valid(const game_state *game)
{
    pleb_follower_state leader;
    pleb_follower_state predecessor;
    int slot;
    if (!game) return false;
    leader = pb_follower_leader_state(game);
    predecessor = leader;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        const pleb_follower_state *follower = &game->followers[slot];
        bool active = pb_follower_slot_active(game, slot);
        if (follower->facing < GAME_PLAYER_DOWN ||
            follower->facing > GAME_PLAYER_UP)
            return false;
        if (!active) {
            if (follower->x != leader.x || follower->y != leader.y ||
                follower->facing != leader.facing)
                return false;
            continue;
        }
        if (!pb_tile_walkable_for_game(
                game, game->area, follower->x, follower->y))
            return false;
        if (slot == PLEB_ROLE_KID) {
            if (follower->x != leader.x || follower->y != leader.y ||
                follower->facing != leader.facing)
                return false;
        } else if (pb_field_distance(
                       predecessor.x, predecessor.y,
                       follower->x, follower->y) > 1) {
            return false;
        }
        predecessor = *follower;
    }
    return true;
}

bool pb_travel_is_interrupted(const game_state *game)
{
    size_t index;
    if (!game) return true;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area == game->area &&
            pb_field_enemy_active(field) &&
            (field->mode == PLEB_FIELD_NOTICE ||
             field->mode == PLEB_FIELD_CHASE))
            return true;
    }
    return false;
}

int pb_next_known_destination(
    const game_state *game, int current, int direction)
{
    int offset;
    int count = (int)PLEB_AREA_COUNT;
    if (!game || count <= 0) return -1;
    for (offset = 1; offset <= count; ++offset) {
        int candidate =
            (current + (direction >= 0 ? offset : -offset)) % count;
        if (candidate < 0) candidate += count;
        if (game_destination_known(game, candidate))
            return candidate;
    }
    return -1;
}

game_event game_toggle_movement_mode(game_state *game)
{
    const pleb_movement_mode_def *mount =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_item_def *item;
    if (!game || game->mode != GAME_MODE_WORLD || !mount ||
        mount->kind != PLEB_MOVEMENT_KIND_MOUNT)
        return GAME_EVENT_NONE;
    if (game->movement_mode == PLEB_MOVEMENT_PARCEL_SCOOTER) {
        pb_dismount_party(game);
        pb_set_message(game, "The borrowed Parcel Scooter is parked safely.");
        return GAME_EVENT_CANCEL;
    }
    item = pleb_item(mount->required_item);
    if (!pb_movement_mode_eligible(
            game, PLEB_MOVEMENT_PARCEL_SCOOTER)) {
        if (game->story_stage < mount->required_stage)
            pb_set_message(game, "The Parcel Scooter is not available yet.");
        else if (mount->required_item < 0 ||
                 game_inventory_quantity(
                     game, PLEB_ROLE_KID,
                     mount->required_item) <= 0)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s is required to borrow the Parcel Scooter.",
                item ? item->name : "A valid pass");
        else if (game->area < 0 || game->area >= PLEB_MAX_AREAS ||
                 (mount->area_mask &
                  (UINT64_C(1) <<
                   (unsigned int)game->area)) == UINT64_C(0))
            pb_set_message(
                game, "The Parcel Scooter is only parked on Maple Loop.");
        else
            pb_set_message(
                game,
                "Pip must be steady and ready before borrowing the scooter.");
        return GAME_EVENT_ERROR;
    }
    game->movement_mode = PLEB_MOVEMENT_PARCEL_SCOOTER;
    game->walk_ticks = 0u;
    game->walk_phase = 0u;
    game->walk_dx_pixels = 0;
    game->walk_dy_pixels = 0;
    pb_set_message(
        game,
        "Parcel Scooter mounted: each direction checks up to two cells.");
    return GAME_EVENT_CONFIRM;
}

game_event game_toggle_travel(game_state *game)
{
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    const pleb_item_def *item;
    int selected;
    if (!game || !travel || travel->kind != PLEB_MOVEMENT_KIND_TRAVEL)
        return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_TRAVEL) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        pb_set_message(game, "The destination fold closes without moving.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    item = pleb_item(travel->required_item);
    if (!pb_movement_mode_eligible(
            game, PLEB_MOVEMENT_MOON_TOKEN_FOLD)) {
        if (game->story_stage < travel->required_stage)
            pb_set_message(game, "The destination fold remains late-game paperwork.");
        else if (travel->required_item < 0 ||
                 game_inventory_quantity(
                     game, PLEB_ROLE_KID,
                     travel->required_item) <= 0)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s is required to fold a destination.",
                item ? item->name : "A lunar token");
        else
            pb_set_message(game, "The destination fold cannot open from here.");
        return GAME_EVENT_ERROR;
    }
    if (pb_travel_is_interrupted(game)) {
        pb_set_message(
            game,
            "An alerted field enemy interrupts the destination signal.");
        return GAME_EVENT_NOTICE;
    }
    pb_discover_current_destination(game);
    selected = game_destination_known(game, game->selected_destination) ?
        game->selected_destination :
        pb_next_known_destination(game, game->area, 1);
    if (selected < 0) {
        pb_set_message(game, "No visited destination answers the fold.");
        return GAME_EVENT_ERROR;
    }
    pb_dismount_party(game);
    game->selected_destination = selected;
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_TRAVEL;
    pb_set_message(
        game,
        "Choose a visited destination. Unknown places stay folded away.");
    return GAME_EVENT_CONFIRM;
}

game_event game_travel_move(game_state *game, int direction)
{
    int next;
    if (!game || game->mode != GAME_MODE_TRAVEL || direction == 0)
        return GAME_EVENT_NONE;
    next = pb_next_known_destination(
        game, game->selected_destination, direction);
    if (next < 0) return GAME_EVENT_ERROR;
    game->selected_destination = next;
    (void)snprintf(
        game->message, sizeof game->message,
        "Destination selected: %s.",
        PLEB_AREAS[next].name);
    return GAME_EVENT_CONFIRM;
}

game_event pb_confirm_travel(game_state *game)
{
    const pleb_area_def *destination;
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (!game || game->mode != GAME_MODE_TRAVEL || !travel ||
        !game_destination_known(game, game->selected_destination))
        return GAME_EVENT_ERROR;
    if (!pb_movement_mode_eligible(
            game, PLEB_MOVEMENT_MOON_TOKEN_FOLD) ||
        pb_travel_is_interrupted(game)) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        pb_set_message(
            game,
            "The destination signal is interrupted; everyone stays put.");
        return GAME_EVENT_NOTICE;
    }
    destination = pleb_area(game->selected_destination);
    if (!destination) return GAME_EVENT_ERROR;
    if (game->area == game->selected_destination &&
        game->player_x == destination->destination_x &&
        game->player_y == destination->destination_y) {
        pb_set_message(game, "The party is already standing at that destination.");
        return GAME_EVENT_ERROR;
    }
    if (!pb_transition_party(
            game, game->selected_destination,
            destination->destination_x,
            destination->destination_y)) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        pb_set_message(game, "The selected landing point is no longer safe.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    (void)snprintf(
        game->message, sizeof game->message,
        "Moon-Token Fold lands the whole party at %s.",
        destination->name);
    return GAME_EVENT_DOOR;
}
