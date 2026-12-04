#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool pb_story_flag_is_set(const game_state *game, int flag)
{
    kilix_story_state story;
    uint64_t flags;
    bool value = false;
    if (!game || flag < 0 || flag >= 64) return false;
    flags = game->object_flags;
    if (kilix_story_state_bind(&story, &flags, 1u, NULL, 0u) !=
        KILIX_STORY_OK)
        return false;
    return kilix_story_flag_get(&story, (uint32_t)flag, &value) ==
               KILIX_STORY_OK && value;
}

static bool object_condition_met(
    const game_state *game, const pleb_object_def *object)
{
    if (!game || !object) return false;
    if ((object->roles &
         PLEB_OBJECT_ROLE_CONDITIONAL) == UINT32_C(0))
        return true;
    return pb_story_flag_is_set(game, object->condition_flag) ==
           object->condition_set;
}

static bool apply_story_progress(game_state *game,
                                 const pleb_object_def *object)
{
    kilix_story_action actions[2];
    kilix_story_state story;
    uint64_t flags;
    int32_t stage;
    size_t action_count = 0u;
    if (!game || !object) return false;
    flags = game->object_flags;
    stage = game->story_stage;
    if (kilix_story_state_bind(&story, &flags, 1u, &stage, 1u) !=
        KILIX_STORY_OK)
        return false;
    if (object->flag >= 0) {
        actions[action_count++] = (kilix_story_action){
            KILIX_STORY_ACTION_SET_FLAG, (uint32_t)object->flag, 0
        };
    }
    if (object->set_stage > stage) {
        actions[action_count++] = (kilix_story_action){
            KILIX_STORY_ACTION_SET_COUNTER, 0u, object->set_stage
        };
    }
    if (kilix_story_apply_actions(&story, actions, action_count) !=
        KILIX_STORY_OK)
        return false;
    game->object_flags = flags;
    game->story_stage = stage;
    pb_refresh_party_psi(game);
    return true;
}

void pb_apply_script_completion(game_state *game)
{
    const pleb_object_def *object = pleb_object(game->scripted_battle_object);
    if (!object) return;
    (void)apply_story_progress(game, object);
    pb_discover_current_destination(game);
    game->scripted_battle_object = -1;
}

uint32_t pb_campaign_milestone_mask_all(void)
{
    return (UINT32_C(1) <<
            (unsigned int)PLEB_CAMPAIGN_MILESTONE_COUNT) -
           UINT32_C(1);
}

int game_campaign_next_milestone(const game_state *game)
{
    size_t index;
    if (!game) return -1;
    for (index = 0u; index < PLEB_CAMPAIGN_MILESTONE_COUNT; ++index) {
        const pleb_campaign_milestone_def *milestone =
            &PLEB_CAMPAIGN_MILESTONES[index];
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        if ((game->milestone_flags & bit) == UINT32_C(0) &&
            (game->milestone_flags & milestone->prerequisites) ==
                milestone->prerequisites)
            return (int)index;
    }
    return -1;
}

const char *game_campaign_objective(const game_state *game)
{
    int index = game_campaign_next_milestone(game);
    const pleb_campaign_milestone_def *milestone =
        pleb_campaign_milestone(index);
    if (milestone) return milestone->objective;
    return game && game->campaign_complete ?
        "The route is complete. The neighborhood remains explorable." :
        "No reachable objective is available.";
}

static bool campaign_story_action(
    game_state *game, kilix_story_action_op opcode, int index, int value)
{
    kilix_story_action action;
    kilix_story_state story;
    if (!game || index < 0) return false;
    if (kilix_story_state_bind(
            &story, &game->story_flags, 1u,
            game->campaign_variables,
            PLEB_CAMPAIGN_VARIABLE_COUNT) != KILIX_STORY_OK)
        return false;
    action.op = opcode;
    action.index = (uint32_t)index;
    action.value = (int32_t)value;
    return kilix_story_apply_actions(&story, &action, 1u) ==
           KILIX_STORY_OK;
}

static bool campaign_give_item(
    game_state *game, int item, int preferred_actor)
{
    int recipient;
    int selected;
    if (!game || !pleb_item(item) ||
        preferred_actor < 0 ||
        preferred_actor >= PLEB_PARTY_COUNT)
        return false;
    if (pb_inventory_item_group_owned(item)) {
        if (pb_inventory_add(game, preferred_actor, item, 1))
            return true;
        return game_inventory_quantity(
                   game, preferred_actor, item) > 0;
    }
    recipient = pb_inventory_recipient(
        game, preferred_actor, item, 1);
    if (recipient >= 0)
        return pb_inventory_add(game, recipient, item, 1);
    recipient =
        (game->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)preferred_actor)) != UINT32_C(0) ?
        preferred_actor : pb_first_joined(game);
    if (recipient < 0) return false;
    selected = game->selected_item;
    if (selected < 0 || selected >= PLEB_INVENTORY_COUNT ||
        game->personal_inventory[recipient][selected] < 1) {
        for (selected = 0;
             selected < PLEB_INVENTORY_COUNT;
             ++selected)
            if (game->personal_inventory[recipient][selected] > 0)
                break;
        if (selected >= PLEB_INVENTORY_COUNT) return false;
    }
    game->selected_party = recipient;
    game->selected_item = selected;
    game->inventory_owner = recipient;
    game->inventory_target = pb_next_joined(game, recipient, 1);
    game->inventory_verb = PLEB_INVENTORY_USE;
    game->return_mode = GAME_MODE_CAMPAIGN;
    game->mode = GAME_MODE_INVENTORY;
    pb_set_message(
        game,
        "Campaign delivery needs room. Use or drop one stack, then close.");
    return false;
}

static bool apply_campaign_mutation(
    game_state *game, const pleb_campaign_instruction *instruction)
{
    const pleb_campaign_milestone_def *milestone;
    uint32_t bit;
    int destination;
    if (!game || !instruction) return false;
    switch (instruction->opcode) {
    case PLEB_CAMPAIGN_JOIN_PARTY:
        return game_party_join(game, instruction->a);
    case PLEB_CAMPAIGN_LEAVE_PARTY:
        return game_party_leave(game, instruction->a);
    case PLEB_CAMPAIGN_SET_FLAG:
        return campaign_story_action(
            game, KILIX_STORY_ACTION_SET_FLAG,
            instruction->a, 0);
    case PLEB_CAMPAIGN_CLEAR_FLAG:
        return campaign_story_action(
            game, KILIX_STORY_ACTION_CLEAR_FLAG,
            instruction->a, 0);
    case PLEB_CAMPAIGN_SET_VARIABLE:
        return campaign_story_action(
            game, KILIX_STORY_ACTION_SET_COUNTER,
            instruction->a, instruction->b);
    case PLEB_CAMPAIGN_ADD_VARIABLE:
        return campaign_story_action(
            game, KILIX_STORY_ACTION_ADD_COUNTER,
            instruction->a, instruction->b);
    case PLEB_CAMPAIGN_SET_STAGE:
        if (instruction->a > game->story_stage) {
            game->story_stage = instruction->a;
            pb_refresh_party_psi(game);
        }
        return true;
    case PLEB_CAMPAIGN_MILESTONE:
        milestone = pleb_campaign_milestone(instruction->a);
        if (!milestone ||
            milestone->program != game->campaign_program ||
            (game->milestone_flags & milestone->prerequisites) !=
                milestone->prerequisites)
            return false;
        bit = UINT32_C(1) << (unsigned int)instruction->a;
        game->milestone_flags |= bit;
        return true;
    case PLEB_CAMPAIGN_DISCOVER_DESTINATION:
        destination = instruction->a;
        if (!pleb_area(destination) || destination < 0 ||
            destination >= 32 ||
            !PLEB_AREAS[destination].fast_travel)
            return false;
        game->known_destinations |=
            UINT32_C(1) << (unsigned int)destination;
        if (!game_destination_known(game, game->selected_destination))
            game->selected_destination = destination;
        return true;
    case PLEB_CAMPAIGN_GIVE_ITEM:
        return campaign_give_item(
            game, instruction->a, instruction->b);
    case PLEB_CAMPAIGN_SET_CONDITION:
        if (instruction->a < 0 ||
            instruction->a >= PLEB_PARTY_COUNT ||
            !pleb_condition_definition(
                (pleb_condition)instruction->b))
            return false;
        game->party[instruction->a].condition =
            (pleb_condition)instruction->b;
        return true;
    case PLEB_CAMPAIGN_MOVE:
        if (!pb_tile_walkable_for_game(
                game, game->area, instruction->a, instruction->b))
            return false;
        game->player_x = instruction->a;
        game->player_y = instruction->b;
        pb_field_reset_player_subcell(game);
        pb_rejoin_followers(game);
        return true;
    case PLEB_CAMPAIGN_TRANSITION:
        return pb_transition_party(
            game, instruction->a, instruction->b, instruction->c);
    case PLEB_CAMPAIGN_GIVE_CASH:
        game->cash = pb_capped_add(
            game->cash, instruction->a, PLEB_MAX_CASH);
        return true;
    case PLEB_CAMPAIGN_COMPLETE:
        if (game->milestone_flags != pb_campaign_milestone_mask_all())
            return false;
        game->campaign_complete = true;
        return true;
    case PLEB_CAMPAIGN_DIALOGUE:
    case PLEB_CAMPAIGN_CAMERA:
    case PLEB_CAMPAIGN_WAIT:
    case PLEB_CAMPAIGN_AUDIO:
    case PLEB_CAMPAIGN_EFFECT:
    case PLEB_CAMPAIGN_CINEMATIC:
    case PLEB_CAMPAIGN_CHOICE:
    case PLEB_CAMPAIGN_BATTLE:
    case PLEB_CAMPAIGN_END:
    case PLEB_CAMPAIGN_OPCODE_COUNT:
        return true;
    }
    return false;
}

static void finish_campaign_program(game_state *game)
{
    int completed_program;
    if (!game) return;
    completed_program = game->campaign_program;
    if (completed_program >= 0 && completed_program < 64)
        game->campaign_seen |=
            UINT64_C(1) << (unsigned int)completed_program;
    game->campaign_program = -1;
    game->campaign_pc = 0;
    game->campaign_wait_ticks = 0;
    game->campaign_choice = 0;
    game->cinematic_index = -1;
    game->mode = game->campaign_complete ?
        GAME_MODE_COMPLETE : GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    if (game->campaign_complete)
        pb_set_message(
            game,
            "The listening route remains open. Enter recalls each scene.");
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "MILESTONE COMPLETE // %s",
            game_campaign_objective(game));
}

game_event pb_continue_campaign(game_state *game)
{
    const pleb_campaign_program_def *program;
    game_event pending_event = GAME_EVENT_NONE;
    if (!game) return GAME_EVENT_NONE;
    program = pleb_campaign_program(game->campaign_program);
    if (!program) return GAME_EVENT_ERROR;
    while (game->campaign_pc >= 0 &&
           game->campaign_pc < program->instruction_count) {
        const pleb_campaign_instruction *instruction =
            &program->instructions[game->campaign_pc];
        uint64_t program_bit =
            UINT64_C(1) << (unsigned int)game->campaign_program;
        switch (instruction->opcode) {
        case PLEB_CAMPAIGN_DIALOGUE:
            game->campaign_pc++;
            game->campaign_seen |= program_bit;
            game->dialogue_object = -1;
            game->dialogue_line = 0;
            game->return_mode = GAME_MODE_CAMPAIGN;
            game->mode = GAME_MODE_DIALOGUE;
            pb_set_message(game, instruction->text);
            return GAME_EVENT_DIALOGUE;
        case PLEB_CAMPAIGN_CAMERA:
            if (game->reduced_motion) {
                game->campaign_camera_x = 0;
                game->campaign_camera_y = 0;
                game->campaign_camera_ticks = 0;
            } else {
                game->campaign_camera_x = instruction->a;
                game->campaign_camera_y = instruction->b;
                game->campaign_camera_ticks = instruction->c;
            }
            game->campaign_pc++;
            break;
        case PLEB_CAMPAIGN_WAIT:
            game->campaign_wait_ticks =
                game->reduced_motion ? 1 : instruction->a;
            game->campaign_pc++;
            game->mode = GAME_MODE_CAMPAIGN;
            return pending_event;
        case PLEB_CAMPAIGN_AUDIO:
            pending_event = (game_event)instruction->a;
            game->campaign_pc++;
            break;
        case PLEB_CAMPAIGN_EFFECT:
            game->campaign_effect = game->reduced_motion ?
                PLEB_CAMPAIGN_EFFECT_NONE : instruction->a;
            game->campaign_effect_ticks =
                game->reduced_motion ? 0 : instruction->b;
            game->campaign_pc++;
            break;
        case PLEB_CAMPAIGN_CINEMATIC:
            game->campaign_pc++;
            game->campaign_seen |= program_bit;
            game->cinematic_index = instruction->a;
            game->cinematic_flags |=
                UINT32_C(1) << (unsigned int)instruction->a;
            game->mode = GAME_MODE_CINEMATIC;
            return pending_event != GAME_EVENT_NONE ?
                pending_event : GAME_EVENT_CONFIRM;
        case PLEB_CAMPAIGN_CHOICE:
            game->campaign_choice = 0;
            game->campaign_seen |= program_bit;
            game->mode = GAME_MODE_CAMPAIGN;
            (void)snprintf(
                game->message, sizeof game->message,
                "> %s     %s", instruction->text,
                instruction->alternate);
            return pending_event;
        case PLEB_CAMPAIGN_BATTLE:
            game->campaign_pc++;
            game->mode = GAME_MODE_WORLD;
            return game_begin_group(game, instruction->a, -1);
        case PLEB_CAMPAIGN_END:
            game->campaign_pc++;
            finish_campaign_program(game);
            return pending_event;
        case PLEB_CAMPAIGN_JOIN_PARTY:
        case PLEB_CAMPAIGN_LEAVE_PARTY:
        case PLEB_CAMPAIGN_SET_FLAG:
        case PLEB_CAMPAIGN_CLEAR_FLAG:
        case PLEB_CAMPAIGN_SET_VARIABLE:
        case PLEB_CAMPAIGN_ADD_VARIABLE:
        case PLEB_CAMPAIGN_SET_STAGE:
        case PLEB_CAMPAIGN_MILESTONE:
        case PLEB_CAMPAIGN_DISCOVER_DESTINATION:
        case PLEB_CAMPAIGN_GIVE_ITEM:
        case PLEB_CAMPAIGN_SET_CONDITION:
        case PLEB_CAMPAIGN_MOVE:
        case PLEB_CAMPAIGN_TRANSITION:
        case PLEB_CAMPAIGN_GIVE_CASH:
        case PLEB_CAMPAIGN_COMPLETE:
            if (!apply_campaign_mutation(game, instruction)) {
                if (game->mode == GAME_MODE_INVENTORY)
                    return GAME_EVENT_CONFIRM;
                game->mode = GAME_MODE_CAMPAIGN;
                pb_set_message(
                    game,
                    "The event paused because its next state is not safe.");
                return GAME_EVENT_ERROR;
            }
            game->campaign_pc++;
            break;
        case PLEB_CAMPAIGN_OPCODE_COUNT:
            return GAME_EVENT_ERROR;
        }
    }
    return GAME_EVENT_ERROR;
}

bool game_campaign_start(game_state *game, int milestone_index)
{
    const pleb_campaign_milestone_def *milestone =
        pleb_campaign_milestone(milestone_index);
    uint32_t bit;
    if (!game || !milestone || game->mode != GAME_MODE_WORLD ||
        game->campaign_program >= 0)
        return false;
    bit = UINT32_C(1) << (unsigned int)milestone_index;
    if ((game->milestone_flags & bit) != UINT32_C(0) ||
        (game->milestone_flags & milestone->prerequisites) !=
            milestone->prerequisites)
        return false;
    pb_dismount_party(game);
    game->campaign_program = milestone->program;
    game->campaign_pc = 0;
    game->campaign_wait_ticks = 0;
    game->campaign_choice = 0;
    game->mode = GAME_MODE_CAMPAIGN;
    game->return_mode = GAME_MODE_WORLD;
    (void)pb_continue_campaign(game);
    return true;
}

game_event game_campaign_skip(game_state *game)
{
    const pleb_campaign_program_def *program;
    game_state staged;
    int pc;
    if (!game) return GAME_EVENT_NONE;
    program = pleb_campaign_program(game->campaign_program);
    if (!program || !program->skippable ||
        game->campaign_program < 0 || game->campaign_program >= 64 ||
        (game->campaign_seen &
         (UINT64_C(1) <<
          (unsigned int)game->campaign_program)) == UINT64_C(0))
        return GAME_EVENT_ERROR;
    staged = *game;
    for (pc = staged.campaign_pc;
         pc < program->instruction_count; ++pc) {
        const pleb_campaign_instruction *instruction =
            &program->instructions[pc];
        if (instruction->opcode == PLEB_CAMPAIGN_BATTLE)
            return GAME_EVENT_ERROR;
        if (instruction->opcode == PLEB_CAMPAIGN_CHOICE) {
            if (!campaign_story_action(
                    &staged, KILIX_STORY_ACTION_SET_COUNTER,
                    instruction->a,
                    staged.campaign_choice == 0 ?
                        instruction->b : instruction->c))
                return GAME_EVENT_ERROR;
        } else if (
            instruction->opcode == PLEB_CAMPAIGN_JOIN_PARTY ||
            instruction->opcode == PLEB_CAMPAIGN_LEAVE_PARTY ||
            instruction->opcode == PLEB_CAMPAIGN_SET_FLAG ||
            instruction->opcode == PLEB_CAMPAIGN_CLEAR_FLAG ||
            instruction->opcode == PLEB_CAMPAIGN_SET_VARIABLE ||
            instruction->opcode == PLEB_CAMPAIGN_ADD_VARIABLE ||
            instruction->opcode == PLEB_CAMPAIGN_SET_STAGE ||
            instruction->opcode == PLEB_CAMPAIGN_MILESTONE ||
            instruction->opcode == PLEB_CAMPAIGN_DISCOVER_DESTINATION ||
            instruction->opcode == PLEB_CAMPAIGN_GIVE_ITEM ||
            instruction->opcode == PLEB_CAMPAIGN_SET_CONDITION ||
            instruction->opcode == PLEB_CAMPAIGN_MOVE ||
            instruction->opcode == PLEB_CAMPAIGN_TRANSITION ||
            instruction->opcode == PLEB_CAMPAIGN_GIVE_CASH ||
            instruction->opcode == PLEB_CAMPAIGN_COMPLETE) {
            if (!apply_campaign_mutation(&staged, instruction))
                return GAME_EVENT_ERROR;
        }
    }
    staged.campaign_pc = program->instruction_count;
    finish_campaign_program(&staged);
    staged.event_serial++;
    *game = staged;
    return GAME_EVENT_CONFIRM;
}

bool pb_object_already_done(const game_state *game,
                                const pleb_object_def *object)
{
    return object->once && pb_story_flag_is_set(game, object->flag);
}

int pb_campaign_variable_named(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_CAMPAIGN_VARIABLE_COUNT; ++index)
        if (strcmp(PLEB_CAMPAIGN_VARIABLES[index], id) == 0)
            return (int)index;
    return -1;
}

const char *pb_arc_callback_text(
    const game_state *game, const pleb_object_def *object,
    pleb_arc_callback_kind *selected_kind)
{
    pleb_arc_callback_kind kind = PLEB_ARC_CALLBACK_DEFAULT;
    int choice_variable;
    if (!game || !object || object->script != PLEB_SCRIPT_ARC ||
        object->callback_count != PLEB_ARC_CALLBACK_COUNT)
        return NULL;
    choice_variable = pb_campaign_variable_named("finale_route");
    if (choice_variable >= 0 &&
        game->campaign_variables[choice_variable] != 0) {
        kind = PLEB_ARC_CALLBACK_CHOICE;
    } else if (
        object->actor >= 0 && object->actor < PLEB_PARTY_COUNT &&
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)object->actor)) != UINT32_C(0) &&
        game->party[object->actor].condition != PLEB_CONDITION_NONE) {
        kind = PLEB_ARC_CALLBACK_CONDITION;
    } else if (game->milestone_flags != UINT32_C(0)) {
        kind = PLEB_ARC_CALLBACK_MILESTONE;
    } else if (game->joined_mask != PLEB_PARTY_MASK ||
               game->guest.active) {
        kind = PLEB_ARC_CALLBACK_PARTY;
    }
    if (selected_kind) *selected_kind = kind;
    return object->callbacks[kind];
}

int pb_field_door_at(const game_state *game, int area_index, int x, int y)
{
    size_t index;
    if (!game) return -1;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        int object_x;
        int object_y;
        if (object->area == area_index &&
            object->script == PLEB_SCRIPT_DOOR &&
            pleb_object_position(
                object, game->object_flags, &object_x, &object_y) &&
            object_x == x && object_y == y)
            return (int)index;
    }
    return -1;
}

/* Walking into a doorway uses the door directly: the same gates as talking
 * to it (chapter, authored condition), then the same transition. */
game_event pb_enter_door(game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    if (!game || !object || object->script != PLEB_SCRIPT_DOOR)
        return GAME_EVENT_NONE;
    if (game->story_stage < object->required_stage) {
        (void)snprintf(game->message, sizeof game->message,
                       "The plot requests chapter %d before proceeding.",
                       object->required_stage);
        return GAME_EVENT_ERROR;
    }
    if (!object_condition_met(game, object)) {
        pb_set_message(
            game,
            object->blocked_text ?
                object->blocked_text :
                "That door is waiting for another state.");
        return GAME_EVENT_ERROR;
    }
    pb_dismount_party(game);
    return pb_resolve_object(game, object_index);
}

/* Enter talks to what the leader faces first, then what the leader stands
 * on, and only then to anything else within one cell. Facing a door beside
 * a chatty neighbour now opens the door. */
static int field_interaction_object(const game_state *game)
{
    int facing_x = game->player_x;
    int facing_y = game->player_y;
    int index;
    if (game->player_facing == GAME_PLAYER_LEFT) facing_x--;
    else if (game->player_facing == GAME_PLAYER_RIGHT) facing_x++;
    else if (game->player_facing == GAME_PLAYER_UP) facing_y--;
    else facing_y++;
    for (index = 0; index < (int)PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        int object_x;
        int object_y;
        if (object->area == game->area &&
            pleb_object_position(
                object, game->object_flags, &object_x, &object_y) &&
            object_x == facing_x && object_y == facing_y)
            return index;
    }
    for (index = 0; index < (int)PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        int object_x;
        int object_y;
        if (object->area == game->area &&
            pleb_object_position(
                object, game->object_flags, &object_x, &object_y) &&
            object_x == game->player_x && object_y == game->player_y)
            return index;
    }
    return pleb_object_near_state(
        game->area, game->player_x, game->player_y, game->object_flags);
}

game_event pb_resolve_object(game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    const pleb_item_def *reward;
    const pleb_item_def *used_item;
    game_state previous_state;
    bool party_changed = false;
    int bond_gain = 0;
    int reward_owner = -1;
    int use_owner;
    if (!object) return GAME_EVENT_NONE;
    game->mode = GAME_MODE_WORLD;
    game->dialogue_object = -1;
    game->dialogue_line = 0;
    if (pb_object_already_done(game, object)) {
        pb_set_message(game, "That conversation has entered syndication.");
        return GAME_EVENT_DIALOGUE;
    }
    if (object->script == PLEB_SCRIPT_DOOR) {
        const pleb_area_def *area = pleb_area(object->target_area);
        if (!area || !pb_tile_walkable_for_game(
                game, object->target_area,
                object->target_x, object->target_y)) {
            pb_set_message(game, "That door leads to invalid municipal planning.");
            return GAME_EVENT_ERROR;
        }
        if (!pb_transition_party(
                game, object->target_area,
                object->target_x, object->target_y)) {
            pb_set_message(game, "That landing point is not safe.");
            return GAME_EVENT_ERROR;
        }
        (void)snprintf(game->message, sizeof game->message,
                       "Now entering %s.", area->name);
        return GAME_EVENT_DOOR;
    }
    if (object->script == PLEB_SCRIPT_PHONE) {
        game->checkpoint_area = game->area;
        game->checkpoint_x = game->player_x;
        game->checkpoint_y = game->player_y;
        game->event_serial++;
        if (pb_open_service(game, object_index) == GAME_EVENT_ERROR)
            return GAME_EVENT_ERROR;
        return GAME_EVENT_PHONE;
    }
    if (object->script == PLEB_SCRIPT_REST)
        return pb_use_rest_service(game, object);
    if (object->script == PLEB_SCRIPT_SHOP ||
        object->script == PLEB_SCRIPT_SERVICE)
        return pb_open_service(game, object_index);
    if (object->script == PLEB_SCRIPT_BOSS) {
        return game_begin_group(game, object->encounter_group, object_index);
    }
    used_item = pleb_item(object->use_item);
    use_owner = pb_object_item_owner(game, object);
    if ((object->roles & PLEB_OBJECT_ROLE_ITEM_USE) != UINT32_C(0) &&
        (!used_item || use_owner < 0)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is needed for this object.",
            used_item ? used_item->name : "The authored item");
        return GAME_EVENT_ERROR;
    }
    reward = pleb_item(object->reward_item);
    if (reward) {
        if (object->join_actor >= 0 &&
            object->join_actor < PLEB_PARTY_COUNT &&
            pb_inventory_can_add(
                game, object->join_actor, object->reward_item, 1))
            reward_owner = object->join_actor;
        else if (object->script == PLEB_SCRIPT_ARC &&
                 object->actor >= 0 &&
                 object->actor < PLEB_PARTY_COUNT &&
                 pb_inventory_can_add(
                     game, object->actor, object->reward_item, 1))
            reward_owner = object->actor;
        else
            reward_owner = pb_inventory_recipient(
                game,
                object->leave_actor == game->selected_party ?
                    pb_first_joined(game) : game->selected_party,
                object->reward_item, 1);
        if (reward_owner < 0) {
            pb_set_message(
                game,
                "The reward needs a free personal inventory slot.");
            return GAME_EVENT_ERROR;
        }
    }
    previous_state = *game;
    if (!apply_story_progress(game, object)) {
        *game = previous_state;
        pb_set_message(game, "The story state rejected an invalid transition.");
        return GAME_EVENT_ERROR;
    }
    pb_discover_current_destination(game);
    if (object->join_actor >= 0) {
        if (!game_party_join(game, object->join_actor)) {
            *game = previous_state;
            pb_set_message(game, "The party could not form safely.");
            return GAME_EVENT_ERROR;
        }
        party_changed = true;
    } else if (object->leave_actor >= 0) {
        if (!game_party_leave(game, object->leave_actor)) {
            *game = previous_state;
            pb_set_message(game, "That party member cannot leave right now.");
            return GAME_EVENT_ERROR;
        }
        party_changed = true;
    }
    if (used_item && object->consume_item &&
        !pb_inventory_remove(game, use_owner, object->use_item, 1)) {
        *game = previous_state;
        pb_set_message(
            game, "The required item could not be used safely.");
        return GAME_EVENT_ERROR;
    }
    if (object->reward_cash > 0)
        game->cash = pb_capped_add(game->cash, object->reward_cash,
                                PLEB_MAX_CASH);
    if (reward)
        (void)pb_inventory_add(
            game, reward_owner, object->reward_item, 1);
    if (object->script == PLEB_SCRIPT_ARC && object->actor >= 0 &&
        object->actor < PLEB_PARTY_COUNT) {
        int previous_bond = game->party[object->actor].bond;
        game->party[object->actor].bond = pb_minimum_int(
            10, game->party[object->actor].bond + 2);
        bond_gain =
            game->party[object->actor].bond - previous_bond;
        pb_refresh_member_psi(game, object->actor);
    }
    if (object->script == PLEB_SCRIPT_SURREAL) {
        int actor = object->actor >= 0 ? object->actor : PLEB_ROLE_ODDBALL;
        game->party[actor].condition = PLEB_CONDITION_STRANGE;
        pb_set_message(game, "Reality folds the receipt and puts it in its pocket.");
        return GAME_EVENT_STRANGE;
    }
    if (object->script == PLEB_SCRIPT_ENDING) {
        int milestone = game_campaign_next_milestone(game);
        if (milestone >= 0 && game_campaign_start(game, milestone))
            return GAME_EVENT_DIALOGUE;
        *game = previous_state;
        pb_set_message(
            game,
            "The finale remains gated until every reachable milestone closes.");
        return GAME_EVENT_ERROR;
    }
    if (object->script == PLEB_SCRIPT_ARC && reward)
        (void)snprintf(
            game->message, sizeof game->message,
            "%s receives %s; Bond +%d -> %d/10 cap.",
            game_custom_party_name(game, object->actor), reward->name,
            bond_gain, game->party[object->actor].bond);
    else if (object->script == PLEB_SCRIPT_ARC)
        (void)snprintf(
            game->message, sizeof game->message,
            "%s Bond +%d -> %d/10 cap.",
            game_custom_party_name(game, object->actor), bond_gain,
            game->party[object->actor].bond);
    else if (party_changed && reward)
        (void)snprintf(game->message, sizeof game->message,
                       "%s joins the party. Received %s.",
                       game_custom_party_name(
                           game, object->join_actor),
                       reward->name);
    else if (party_changed)
        (void)snprintf(game->message, sizeof game->message,
                       "%s changes the party formation.",
                       game_custom_party_name(
                           game,
                           object->join_actor >= 0 ?
                           object->join_actor :
                           object->leave_actor));
    else if (reward)
        (void)snprintf(game->message, sizeof game->message,
                       "Received %s. The plot thickens responsibly.", reward->name);
    else if (used_item)
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s the object safely.",
            used_item->name,
            object->consume_item ? "operates" : "unlocks");
    else
        pb_set_message(game, "The conversation changes something small but important.");
    return party_changed || object->script == PLEB_SCRIPT_ARC ?
           GAME_EVENT_PARTY : GAME_EVENT_ITEM;
}

static const char *field_check_object_text(pleb_object_kind kind)
{
    switch (kind) {
    case PLEB_OBJECT_NPC:
        return "A neighbor is within reach and ready to converse.";
    case PLEB_OBJECT_DOOR:
        return "A doorway is within reach.";
    case PLEB_OBJECT_PHONE:
        return "A checkpoint phone is within reach.";
    case PLEB_OBJECT_PROP:
        return "A noteworthy object is within reach.";
    case PLEB_OBJECT_SHOP:
        return "A shop counter is within reach.";
    case PLEB_OBJECT_SERVICE:
        return "A service desk is within reach.";
    case PLEB_OBJECT_BOSS:
        return "A dangerous presence is within reach.";
    case PLEB_OBJECT_ENDING:
        return "A final route is within reach.";
    }
    return "Something noteworthy is within reach.";
}

static const char *field_check_tile_text(char tile)
{
    switch (tile) {
    case '=': return "An opened route continues underfoot.";
    case '!': return "Freezer runoff is underfoot.";
    case '?': return "A coupon carousel is underfoot.";
    case '+': return "A courtesy reset mat is underfoot.";
    case 'D': return "A doorway marker is nearby, but not within reach.";
    case 'N': return "A neighbor is visible, but not within reach.";
    case 'P': return "A phone is visible, but not within reach.";
    case 'O': return "An object is visible, but not within reach.";
    case 'X': return "A marked route is still closed.";
    case '#': return "A solid boundary blocks this direction.";
    case '~': return "Deep water blocks this direction.";
    default: return "Open ground has no object within reach.";
    }
}

game_event game_check(game_state *game)
{
    const pleb_hazard_def *hazard;
    const pleb_object_def *object;
    int object_index;
    if (!game || game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0)
        return GAME_EVENT_NONE;
    pb_ensure_follower_leader_synced(game);
    object_index = pleb_object_near_state(
        game->area, game->player_x, game->player_y,
        game->object_flags);
    object = pleb_object(object_index);
    if (object) {
        if (game->story_stage < object->required_stage) {
            (void)snprintf(
                game->message, sizeof game->message,
                "CHECK // Visible now; usable from chapter %d.",
                object->required_stage);
        } else if (!object_condition_met(game, object)) {
            (void)snprintf(
                game->message, sizeof game->message,
                "CHECK // %s",
                object->blocked_text ?
                    object->blocked_text :
                    "Its current state prevents interaction.");
        } else if (pb_object_already_done(game, object)) {
            (void)snprintf(
                game->message, sizeof game->message,
                "CHECK // %.70s Its earlier result is already recorded.",
                object->check_text ?
                    object->check_text :
                    field_check_object_text(object->kind));
        } else {
            (void)snprintf(
                game->message, sizeof game->message,
                "CHECK // %s",
                object->check_text ?
                    object->check_text :
                    field_check_object_text(object->kind));
        }
        return GAME_EVENT_CHECK;
    }
    hazard = pb_field_hazard_at(
        game->area, game->player_x, game->player_y);
    if (hazard) {
        (void)snprintf(
            game->message, sizeof game->message,
            "CHECK // %s is underfoot.", hazard->name);
    } else {
        (void)snprintf(
            game->message, sizeof game->message,
            "CHECK // %s: %s", game_area_name(game),
            field_check_tile_text(game_world_tile(
                game, game->area, game->player_x, game->player_y)));
    }
    return GAME_EVENT_CHECK;
}

game_event game_action(game_state *game)
{
    const pleb_object_def *object;
    int object_index;
    if (!game) return GAME_EVENT_NONE;
    pb_ensure_follower_leader_synced(game);
    if (game->mode == GAME_MODE_ROLE)
        return pb_confirm_role_technique(game);
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_BASH);
    if (game->mode == GAME_MODE_INVENTORY)
        return pb_resolve_inventory_verb(game);
    if (game->mode == GAME_MODE_FORMATION)
        return pb_set_selected_formation(
            game, game->formation[game->selected_party] ==
                  PLEB_FORMATION_FRONT ?
                  PLEB_FORMATION_BACK : PLEB_FORMATION_FRONT);
    if (game->mode == GAME_MODE_TRAVEL)
        return pb_confirm_travel(game);
    if (game->mode == GAME_MODE_SERVICE)
        return pb_resolve_service_action(game);
    if (game->mode == GAME_MODE_POWER)
        return pb_use_field_power(game);
    if (game->mode == GAME_MODE_CINEMATIC) {
        game->cinematic_index = -1;
        game->mode = GAME_MODE_CAMPAIGN;
        return pb_continue_campaign(game);
    }
    if (game->mode == GAME_MODE_CAMPAIGN) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if (game->campaign_wait_ticks > 0)
            return GAME_EVENT_NONE;
        if (program && game->campaign_pc >= 0 &&
            game->campaign_pc < program->instruction_count) {
            const pleb_campaign_instruction *instruction =
                &program->instructions[game->campaign_pc];
            if (instruction->opcode == PLEB_CAMPAIGN_CHOICE) {
                int value = game->campaign_choice == 0 ?
                    instruction->b : instruction->c;
                if (!campaign_story_action(
                        game, KILIX_STORY_ACTION_SET_COUNTER,
                        instruction->a, value))
                    return GAME_EVENT_ERROR;
                game->campaign_pc++;
            }
        }
        return pb_continue_campaign(game);
    }
    if (game->mode == GAME_MODE_COMPLETE) {
        const game_cinematic_def *cinematic;
        if (game->cinematic_index + 1 >= GAME_CINEMATIC_COUNT) {
            game->cinematic_index = -1;
            pb_set_message(game, "THE END? The mailboxes have filed an appeal.");
            return GAME_EVENT_CONFIRM;
        }
        game->cinematic_index++;
        cinematic = game_cinematic(game->cinematic_index);
        pb_set_message(game, cinematic ? cinematic->caption :
                    "The recollection has temporarily misplaced its picture.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_DIALOGUE) {
        if (game->campaign_program >= 0 &&
            game->dialogue_object == -1) {
            game->mode = GAME_MODE_CAMPAIGN;
            return pb_continue_campaign(game);
        }
        object = pleb_object(game->dialogue_object);
        if (!object) {
            game->mode = GAME_MODE_WORLD;
            return GAME_EVENT_ERROR;
        }
        game->dialogue_line++;
        if (game->dialogue_line < object->dialogue_count) {
            pb_set_message(game, object->dialogue[game->dialogue_line]);
            return GAME_EVENT_TEXT;
        }
        return pb_resolve_object(game, game->dialogue_object);
    }
    object_index = field_interaction_object(game);
    object = pleb_object(object_index);
    if (!object) {
        pb_set_message(game, "Nobody nearby has useful gossip.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->story_stage < object->required_stage) {
        (void)snprintf(game->message, sizeof game->message,
                       "The plot requests chapter %d before proceeding.",
                       object->required_stage);
        return GAME_EVENT_ERROR;
    }
    if (!object_condition_met(game, object)) {
        pb_set_message(
            game,
            object->blocked_text ?
                object->blocked_text :
                "That object is waiting for another state.");
        return GAME_EVENT_ERROR;
    }
    if ((object->roles & PLEB_OBJECT_ROLE_ITEM_USE) != UINT32_C(0) &&
        pb_object_item_owner(game, object) < 0) {
        const pleb_item_def *required = pleb_item(object->use_item);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is needed before this object will respond.",
            required ? required->name : "The authored item");
        return GAME_EVENT_ERROR;
    }
    if (object->script == PLEB_SCRIPT_ARC &&
        pb_object_already_done(game, object)) {
        const char *callback =
            pb_arc_callback_text(game, object, NULL);
        if (!callback) {
            pb_set_message(game, "That callback misplaced its next line.");
            return GAME_EVENT_ERROR;
        }
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        game->dialogue_object = -1;
        game->dialogue_line = 0;
        pb_dismount_party(game);
        pb_set_message(game, callback);
        return GAME_EVENT_DIALOGUE;
    }
    game->dialogue_object = object_index;
    game->dialogue_line = 0;
    game->return_mode = GAME_MODE_WORLD;
    pb_dismount_party(game);
    game->mode = GAME_MODE_DIALOGUE;
    pb_set_message(game, object->dialogue[0]);
    return GAME_EVENT_DIALOGUE;
}
