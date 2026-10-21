#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

typedef enum field_action_replay_verb {
    FIELD_ACTION_REPLAY_CONVERSE = 0,
    FIELD_ACTION_REPLAY_CHECK,
    FIELD_ACTION_REPLAY_ABILITY,
    FIELD_ACTION_REPLAY_GOODS,
    FIELD_ACTION_REPLAY_EQUIPMENT,
    FIELD_ACTION_REPLAY_STATUS,
    FIELD_ACTION_REPLAY_VERB_COUNT
} field_action_replay_verb;

static game_event field_action_control(
    pleb_field_action_replay_report *report, game_state *game,
    pleb_control control)
{
    game_event event = game_apply_control(game, control);
    uint32_t message_hash = kilixstate_crc32(
        (const uint8_t *)game->message, strlen(game->message));
    report->controller_steps++;
    report->hash = pb_replay_hash_step(
        report->hash,
        (uint32_t)control |
        (uint32_t)event << 8 |
        (uint32_t)game->mode << 16);
    report->hash = pb_replay_hash_step(report->hash, message_hash);
    return event;
}

static void field_action_record(
    pleb_field_action_replay_report *report, int range,
    field_action_replay_verb verb)
{
    uint32_t action_bit =
        UINT32_C(1) << (unsigned int)verb;
    unsigned int range_bit_index =
        (unsigned int)range * (unsigned int)FIELD_ACTION_REPLAY_VERB_COUNT +
        (unsigned int)verb;
    uint32_t range_bit = UINT32_C(1) << range_bit_index;
    report->action_mask |= action_bit;
    report->range_mask |= range_bit;
}

static bool field_action_place(
    game_state *game, bool in_range, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    const pleb_area_def *area;
    int x;
    int y;
    if (!game || !object) return false;
    area = pleb_area(object->area);
    if (!area) return false;
    if (in_range)
        return pb_relocate_party(
            game, object->area, object->x, object->y);
    for (y = 0; y < area->height; ++y)
        for (x = 0; x < area->width; ++x)
            if (pb_tile_walkable_for_game(
                    game, object->area, x, y) &&
                pleb_object_near(object->area, x, y) < 0)
                return pb_relocate_party(game, object->area, x, y);
    return false;
}

static uint32_t field_status_information(
    const game_state *game, int party_index)
{
    const pleb_member_def *definition = pleb_member(party_index);
    const pleb_party_member *member;
    uint32_t mask = UINT32_C(0);
    int equipment[PLEB_EQUIPMENT_SLOT_COUNT];
    int index;
    bool stats_valid = true;
    bool pb_equipment_valid = true;
    if (!game || !definition ||
        party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return UINT32_C(0);
    member = &game->party[party_index];
    if (member->level >= 1 && member->level <= PLEB_MAX_LEVEL)
        mask |= GAME_REPLAY_STATUS_LEVEL;
    if (pleb_condition_definition(member->condition))
        mask |= GAME_REPLAY_STATUS_CONDITION;
    if (member->max_hp > 0 && member->hp >= 0 &&
        member->hp <= member->max_hp && member->target_hp >= 0 &&
        member->target_hp <= member->max_hp)
        mask |= GAME_REPLAY_STATUS_HP;
    if (member->max_pp > 0 && member->pp >= 0 &&
        member->pp <= member->max_pp)
        mask |= GAME_REPLAY_STATUS_PP;
    if (member->xp >= 0 && game_member_xp_to_next(
            game, party_index) >= 0)
        mask |= GAME_REPLAY_STATUS_XP;
    for (index = PLEB_STAT_OFFENSE;
         index < PLEB_STAT_COUNT; ++index)
        if (game_member_stat(
                game, party_index, (pleb_stat)index) <= 0)
            stats_valid = false;
    if (stats_valid) mask |= GAME_REPLAY_STATUS_STATS;
    if (game_member_offense(game, party_index) > 0 &&
        game_member_defense(game, party_index) >= 0 &&
        game_member_speed(game, party_index) > 0 &&
        game_member_accuracy(game, party_index) >= 25 &&
        game_member_evasion(game, party_index) >= 0 &&
        game_member_resistance(game, party_index) >= 0 &&
        game_member_critical_chance(game, party_index, 0) >= 5 &&
        game_member_survival_chance(game, party_index) >= 0)
        mask |= GAME_REPLAY_STATUS_DERIVED;
    equipment[PLEB_EQUIPMENT_WEAPON] = member->weapon;
    equipment[PLEB_EQUIPMENT_BODY] = member->body;
    equipment[PLEB_EQUIPMENT_HEAD] = member->head;
    equipment[PLEB_EQUIPMENT_CHARM] = member->charm;
    for (index = 0; index < PLEB_EQUIPMENT_SLOT_COUNT; ++index)
        if (equipment[index] < -1 ||
            ((size_t)equipment[index] >= PLEB_ITEM_COUNT &&
             equipment[index] != -1) ||
            (equipment[index] >= 0 &&
             !pleb_item(equipment[index])))
            pb_equipment_valid = false;
    if (pb_equipment_valid)
        mask |= GAME_REPLAY_STATUS_EQUIPMENT;
    if (definition->role && definition->role[0] != '\0' &&
        definition->command && definition->command[0] != '\0')
        mask |= GAME_REPLAY_STATUS_ROLE;
    if (definition->field_trait &&
        definition->field_trait[0] != '\0')
        mask |= GAME_REPLAY_STATUS_TRAIT;
    return mask;
}

static bool field_action_walk(
    pleb_field_action_replay_report *report, bool in_range,
    int object_index, int equipment_item,
    char *error, size_t error_size)
{
    game_state game;
    const pleb_object_def *object = pleb_object(object_index);
    int range = in_range ? 0 : 1;
    int step;
    int previous_target;
    int previous_pp;
    if (!report || !object || equipment_item < 0)
        return false;
    game_init(&game);
    if (!field_action_place(&game, in_range, object_index) ||
        (pleb_object_near(
             game.area, game.player_x, game.player_y) >= 0) != in_range)
        return pb_fail_test(
            error, error_size,
            "field-action range fixture could not be placed");
    report->hash = pb_replay_hash_step(
        report->hash,
        (uint32_t)(unsigned int)range << 24 |
        (uint32_t)(unsigned int)game.area << 16 |
        (uint32_t)(unsigned int)game.player_x << 8 |
        (uint32_t)(unsigned int)game.player_y);

    if (field_action_control(
            report, &game, PLEB_CONTROL_CONFIRM) !=
            (in_range ? GAME_EVENT_DIALOGUE : GAME_EVENT_CONFIRM) ||
        game.mode != (in_range ? GAME_MODE_DIALOGUE : GAME_MODE_WORLD))
        return pb_fail_test(
            error, error_size,
            "controller converse action did not respect interaction range");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_CONVERSE);
    report->conversations++;
    if (in_range &&
        (field_action_control(
             report, &game, PLEB_CONTROL_CANCEL) != GAME_EVENT_CANCEL ||
         game.mode != GAME_MODE_WORLD))
        return pb_fail_test(
            error, error_size,
            "controller converse action could not return to the field");

    if (field_action_control(
            report, &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CHECK ||
        game.mode != GAME_MODE_WORLD ||
        game.dialogue_object != -1 ||
        (in_range &&
         strstr(game.message, "within reach") == NULL) ||
        (!in_range &&
         strstr(game.message, "no object within reach") == NULL))
        return pb_fail_test(
            error, error_size,
            "controller check action did not report its range");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_CHECK);
    report->checks++;

    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "field-action ability setup could not join its user");
    game.story_stage = 2;
    game.party[PLEB_ROLE_INVENTOR].level = 5;
    game.party[PLEB_ROLE_INVENTOR].bond = 2;
    game.party[PLEB_ROLE_INVENTOR].max_hp =
        pb_member_max_hp(PLEB_ROLE_INVENTOR, 5);
    game.party[PLEB_ROLE_INVENTOR].max_pp =
        pb_member_max_pp(PLEB_ROLE_INVENTOR, 5);
    game.party[PLEB_ROLE_INVENTOR].hp =
        game.party[PLEB_ROLE_INVENTOR].max_hp;
    game.party[PLEB_ROLE_INVENTOR].target_hp =
        game.party[PLEB_ROLE_INVENTOR].max_hp;
    game.party[PLEB_ROLE_INVENTOR].pp =
        game.party[PLEB_ROLE_INVENTOR].max_pp;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_KID;
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    previous_target = game.party[PLEB_ROLE_KID].target_hp;
    previous_pp = game.party[PLEB_ROLE_INVENTOR].pp;
    if (field_action_control(
            report, &game, PLEB_CONTROL_POWER) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_POWER ||
        game.active_member != PLEB_ROLE_INVENTOR ||
        field_action_control(
            report, &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp <= previous_target ||
        game.party[PLEB_ROLE_INVENTOR].pp >= previous_pp ||
        field_action_control(
            report, &game, PLEB_CONTROL_CANCEL) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "controller field-ability action did not resolve and close");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_ABILITY);
    report->abilities++;

    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    previous_target = game.party[PLEB_ROLE_KID].target_hp;
    if (field_action_control(
            report, &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_INVENTORY ||
        field_action_control(
            report, &game, PLEB_CONTROL_USE) != GAME_EVENT_CONFIRM ||
        field_action_control(
            report, &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp <= previous_target ||
        field_action_control(
            report, &game, PLEB_CONTROL_CANCEL) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "controller goods action did not resolve and close");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_GOODS);
    report->goods++;

    if (!pb_inventory_add(
            &game, PLEB_ROLE_KID, equipment_item, 1)) {
        return pb_fail_test(
            error, error_size,
            "field-action equipment setup exceeded personal capacity");
    }
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    if (field_action_control(
            report, &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_INVENTORY)
        return pb_fail_test(
            error, error_size,
            "controller equipment action could not open goods");
    for (step = 0;
         step < PLEB_INVENTORY_COUNT &&
         game.selected_item != equipment_item; ++step)
        if (field_action_control(
                report, &game, PLEB_CONTROL_DOWN) !=
                GAME_EVENT_CURSOR)
            return pb_fail_test(
                error, error_size,
                "controller equipment action could not reach its good");
    if (game.selected_item != equipment_item ||
        field_action_control(
            report, &game, PLEB_CONTROL_USE) != GAME_EVENT_CONFIRM ||
        field_action_control(
            report, &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != equipment_item ||
        field_action_control(
            report, &game, PLEB_CONTROL_CANCEL) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "controller equipment action did not equip and close");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_EQUIPMENT);
    report->equipment++;

    game.selected_party = PLEB_ROLE_KID;
    if (field_action_control(
            report, &game, PLEB_CONTROL_STATUS) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_FORMATION)
        return pb_fail_test(
            error, error_size,
            "controller status action did not open");
    report->status_mask |= field_status_information(
        &game, game.selected_party);
    if (field_action_control(
            report, &game, PLEB_CONTROL_DOWN) != GAME_EVENT_CONFIRM ||
        game.selected_party != PLEB_ROLE_PAL)
        return pb_fail_test(
            error, error_size,
            "controller status action could not change member");
    report->status_mask |= field_status_information(
        &game, game.selected_party);
    if (field_action_control(
            report, &game, PLEB_CONTROL_CANCEL) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "controller status action could not close");
    field_action_record(
        report, range, FIELD_ACTION_REPLAY_STATUS);
    report->status_views++;

    if ((pleb_object_near(
             game.area, game.player_x, game.player_y) >= 0) != in_range ||
        !game_validate(&game, error, error_size))
        return pb_fail_test(
            error, error_size,
            "field-action walk changed range or produced invalid state");
    return true;
}

bool game_field_action_replay_test(
    pleb_field_action_replay_report *report,
    char *error, size_t error_size)
{
    pleb_field_action_replay_report result = {0};
    int object_index = pleb_object_index("beryl");
    int equipment_item = pleb_item_index("bent_bat");
    int expected_steps = 33 + 2 * 2;
    result.hash = UINT32_C(2166136261);
    if (object_index < 0 || equipment_item < 0 ||
        !field_action_walk(
            &result, true, object_index, equipment_item,
            error, error_size) ||
        !field_action_walk(
            &result, false, object_index, equipment_item,
            error, error_size))
        return false;
    result.hash = pb_replay_hash_step(result.hash, result.action_mask);
    result.hash = pb_replay_hash_step(result.hash, result.range_mask);
    result.hash = pb_replay_hash_step(result.hash, result.status_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.controller_steps);
    if (result.action_mask != GAME_REPLAY_FIELD_ACTION_ALL ||
        result.range_mask != GAME_REPLAY_FIELD_ACTION_RANGE_ALL ||
        result.status_mask != GAME_REPLAY_STATUS_ALL ||
        result.controller_steps != expected_steps ||
        result.conversations != 2 || result.checks != 2 ||
        result.abilities != 2 || result.goods != 2 ||
        result.equipment != 2 || result.status_views != 2 ||
        result.hash != GAME_EXPECTED_FIELD_ACTION_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "field-action replay mismatch actions=%08" PRIx32
                " ranges=%08" PRIx32 " status=%08" PRIx32
                " steps=%d counts=%d/%d/%d/%d/%d/%d hash=%08" PRIx32,
                result.action_mask, result.range_mask,
                result.status_mask, result.controller_steps,
                result.conversations, result.checks,
                result.abilities, result.goods, result.equipment,
                result.status_views, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static int object_role_fixture(uint32_t role)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if ((PLEB_OBJECTS[index].roles & role) != UINT32_C(0))
            return (int)index;
    return -1;
}

static bool stage_object_role_fixture(
    game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    int x;
    int y;
    if (!game || !object ||
        !pleb_object_position(
            object, game->object_flags, &x, &y))
        return false;
    game->story_stage = 20;
    return pb_relocate_party(game, object->area, x, y);
}

static void record_object_role_behavior(
    pleb_object_role_replay_report *report,
    uint32_t role, int object_index, const game_state *game)
{
    uint32_t message_hash = game ?
        kilixstate_crc32(
            (const uint8_t *)game->message,
            strlen(game->message)) : UINT32_C(0);
    report->behavior_mask |= role;
    report->interactions++;
    report->hash = pb_replay_hash_step(
        report->hash,
        role |
        (uint32_t)(unsigned int)object_index << 12);
    report->hash = pb_replay_hash_step(report->hash, message_hash);
}

bool game_object_role_replay_test(
    pleb_object_role_replay_report *report,
    char *error, size_t error_size)
{
    pleb_object_role_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    const pleb_object_def *object;
    uint32_t role;
    int fixture[9];
    int fixture_count = 0;
    int index;
    int before;
    int after;
    int x;
    int y;
    result.hash = UINT32_C(2166136261);

    for (role = GAME_REPLAY_OBJECT_TALK;
         role <= GAME_REPLAY_OBJECT_SEQUENCE;
         role <<= 1) {
        index = object_role_fixture(role);
        if (index < 0 || fixture_count >= 9)
            return pb_fail_test(
                error, error_size,
                "object-role catalog is missing a fixture");
        fixture[fixture_count++] = index;
        result.fixture_mask |= role;
        result.hash = pb_replay_hash_step(
            result.hash,
            role | (uint32_t)(unsigned int)index << 12);
    }
    result.fixtures = fixture_count;

    index = fixture[0];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_DIALOGUE ||
        game.mode != GAME_MODE_DIALOGUE ||
        strcmp(game.message, object->dialogue[0]) != 0 ||
        game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "object talk role did not converse and cancel safely");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_TALK, index, &game);

    index = fixture[1];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !object->check_text ||
        !stage_object_role_fixture(&game, index) ||
        game_check(&game) != GAME_EVENT_CHECK ||
        game.mode != GAME_MODE_WORLD ||
        strstr(game.message, object->check_text) == NULL)
        return pb_fail_test(
            error, error_size,
            "object check role did not expose authored inspection text");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_CHECK, index, &game);

    index = fixture[2];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_ERROR ||
        strstr(game.message, pleb_item(object->use_item)->name) == NULL)
        return pb_fail_test(
            error, error_size,
            "object item-use role did not reject a missing item");
    result.blocked_interactions++;
    if (!pb_inventory_add(
            &game, PLEB_ROLE_KID, object->use_item, 1))
        return pb_fail_test(
            error, error_size,
            "object item-use fixture could not receive its item");
    before = game_inventory_quantity(
        &game, PLEB_ROLE_KID, object->use_item);
    if (game_action(&game) != GAME_EVENT_DIALOGUE) {
        return pb_fail_test(
            error, error_size,
            "object item-use role did not accept its authored item");
    }
    pb_finish_dialogue(&game);
    after = game_inventory_quantity(
        &game, PLEB_ROLE_KID, object->use_item);
    if (game.mode != GAME_MODE_WORLD ||
        after != before - (object->consume_item ? 1 : 0) ||
        (object->flag >= 0 &&
         !pb_story_flag_is_set(&game, object->flag)))
        return pb_fail_test(
            error, error_size,
            "object item-use role resolved the wrong state");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_ITEM_USE, index, &game);

    index = fixture[3];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_ERROR ||
        strcmp(game.message, object->blocked_text) != 0)
        return pb_fail_test(
            error, error_size,
            "conditional object did not enforce its authored state");
    result.blocked_interactions++;
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_CONDITIONAL, index, &game);

    index = fixture[7];
    object = pleb_object(index);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object switch role did not begin");
    pb_finish_dialogue(&game);
    if (!pb_story_flag_is_set(&game, object->flag))
        return pb_fail_test(
            error, error_size,
            "object switch role did not set its authored state");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_SWITCH, index, &game);

    index = fixture[3];
    object = pleb_object(index);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "conditional object did not open after its switch");
    pb_finish_dialogue(&game);
    if (game.mode != GAME_MODE_WORLD)
        return pb_fail_test(
            error, error_size,
            "conditional object did not finish safely");

    index = fixture[4];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        !pleb_object_position(
            object, game.object_flags, &x, &y) ||
        x != object->x || y != object->y ||
        game_world_tile(
            &game, object->area, object->move_x,
            object->move_y) != '.' ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object movement role did not begin at its base position");
    pb_finish_dialogue(&game);
    if (!pleb_object_position(
            object, game.object_flags, &x, &y) ||
        x != object->move_x || y != object->move_y ||
        game_world_tile(
            &game, object->area, object->x, object->y) != '.' ||
        game_world_tile(
            &game, object->area, object->move_x,
            object->move_y) !=
            PLEB_AREAS[object->area].tiles[object->y][object->x] ||
        pleb_object_near_state(
            object->area, x, y, game.object_flags) != index)
        return pb_fail_test(
            error, error_size,
            "object movement role did not move through state");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !pleb_object_position(
            object, restored.object_flags, &x, &y) ||
        x != object->move_x || y != object->move_y ||
        !game_validate(&restored, error, error_size))
        return pb_fail_test(
            error, error_size,
            "object movement state did not round-trip");
    result.roundtrips++;
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_MOVEMENT, index, &restored);

    index = fixture[5];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index))
        return pb_fail_test(
            error, error_size,
            "object container fixture could not be staged");
    before = game_inventory_quantity(
        &game, PLEB_ROLE_KID, object->reward_item);
    if (game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object container did not open");
    pb_finish_dialogue(&game);
    after = game_inventory_quantity(
        &game, PLEB_ROLE_KID, object->reward_item);
    if (after != before + 1 ||
        !pb_story_flag_is_set(&game, object->flag) ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object container did not grant one bounded reward");
    pb_finish_dialogue(&game);
    if (game_inventory_quantity(
            &game, PLEB_ROLE_KID, object->reward_item) != after)
        return pb_fail_test(
            error, error_size,
            "object container duplicated its one-shot reward");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_CONTAINER, index, &game);

    index = fixture[6];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object door role did not begin");
    pb_finish_dialogue(&game);
    if (game.area != object->target_area ||
        game.player_x != object->target_x ||
        game.player_y != object->target_y)
        return pb_fail_test(
            error, error_size,
            "object door role did not use its authored target");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_DOOR, index, &game);

    index = fixture[8];
    object = pleb_object(index);
    game_init(&game);
    if (!object || !stage_object_role_fixture(&game, index) ||
        game_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "object sequence role did not begin");
    for (x = 0; x < object->dialogue_count; ++x)
        (void)game_action(&game);
    if (game.campaign_program < 0 ||
        game.mode == GAME_MODE_WORLD ||
        !pb_story_flag_is_set(&game, object->flag))
        return pb_fail_test(
            error, error_size,
            "object sequence role did not start authored campaign data");
    record_object_role_behavior(
        &result, GAME_REPLAY_OBJECT_SEQUENCE, index, &game);

    result.hash = pb_replay_hash_step(
        result.hash, result.fixture_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.behavior_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.fixtures);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.interactions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.blocked_interactions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.fixture_mask != GAME_REPLAY_OBJECT_ALL ||
        result.behavior_mask != GAME_REPLAY_OBJECT_ALL ||
        result.fixtures != 9 ||
        result.interactions != 9 ||
        result.blocked_interactions != 2 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_OBJECT_ROLE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "object-role replay mismatch fixtures=%08" PRIx32
                " behavior=%08" PRIx32
                " counts=%d/%d/%d/%d hash=%08" PRIx32,
                result.fixture_mask, result.behavior_mask,
                result.fixtures, result.interactions,
                result.blocked_interactions, result.roundtrips,
                result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
