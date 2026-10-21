#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum {
    SIDE_STORY_REPLAY_CATALOG = UINT32_C(1),
    SIDE_STORY_REPLAY_REGIONS = UINT32_C(2),
    SIDE_STORY_REPLAY_CONTEXTS = UINT32_C(4),
    SIDE_STORY_REPLAY_REPEAT = UINT32_C(8),
    SIDE_STORY_REPLAY_SAVE = UINT32_C(16),
    SIDE_STORY_REPLAY_ALL =
        SIDE_STORY_REPLAY_CATALOG |
        SIDE_STORY_REPLAY_REGIONS |
        SIDE_STORY_REPLAY_CONTEXTS |
        SIDE_STORY_REPLAY_REPEAT |
        SIDE_STORY_REPLAY_SAVE
};

static bool campaign_replay_roundtrip(
    game_state *game, pleb_campaign_replay_report *report,
    uint32_t boundary, char *error, size_t error_size)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t encoded[GAME_SAVE_BYTES];
    game_state restored;
    if (!game || !report ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        game_save_encode(&restored, encoded) != GAME_SAVE_BYTES ||
        memcmp(payload, encoded, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "campaign event boundary did not round-trip exactly");
    *game = restored;
    report->roundtrips++;
    report->boundary_mask |= boundary;
    report->hash = pb_replay_hash_step(
        report->hash, kilixstate_crc32(payload, sizeof payload));
    return true;
}

static bool campaign_semantic_outcome_matches(
    const game_state *left, const game_state *right)
{
    int index;
    if (!left || !right ||
        left->area != right->area ||
        left->player_x != right->player_x ||
        left->player_y != right->player_y ||
        left->player_offset_x != right->player_offset_x ||
        left->player_offset_y != right->player_offset_y ||
        left->cash != right->cash ||
        left->story_stage != right->story_stage ||
        left->story_flags != right->story_flags ||
        left->milestone_flags != right->milestone_flags ||
        left->known_destinations != right->known_destinations ||
        left->joined_mask != right->joined_mask ||
        left->campaign_complete != right->campaign_complete ||
        left->campaign_program != right->campaign_program)
        return false;
    for (index = 0; index < GAME_CAMPAIGN_VARIABLE_SLOTS; ++index)
        if (left->campaign_variables[index] !=
            right->campaign_variables[index])
            return false;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if (left->party[index].condition !=
                right->party[index].condition ||
            memcmp(
                left->personal_inventory[index],
                right->personal_inventory[index],
                sizeof left->personal_inventory[index]) != 0)
            return false;
    }
    return true;
}

bool game_campaign_replay_test(
    pleb_campaign_replay_report *report,
    char *error, size_t error_size)
{
    pleb_campaign_replay_report result = {0};
    game_state game;
    game_state normal;
    game_state skipped;
    game_state traversed;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t encoded[GAME_SAVE_BYTES];
    game_state restored;
    uint32_t expected_opcodes =
        (UINT32_C(1) <<
         (unsigned int)PLEB_CAMPAIGN_OPCODE_COUNT) -
        UINT32_C(1);
    uint32_t dot_bit =
        UINT32_C(1) << (unsigned int)PLEB_ROLE_ODDBALL;
    int dot_item = 2;
    int dot_quantity;
    pleb_condition dot_condition = PLEB_CONDITION_DROWSY;
    size_t program_index;
    size_t object_index;
    uint64_t arc_flag_mask = UINT64_C(0);
    int owner;
    int next;

    result.hash = UINT32_C(2166136261);
    if (!pleb_content_validate(NULL, 0u) ||
        PLEB_CAMPAIGN_MILESTONE_COUNT !=
            PLEB_CAMPAIGN_MILESTONE_LIMIT ||
        PLEB_CAMPAIGN_PROGRAM_COUNT !=
            PLEB_CAMPAIGN_MILESTONE_LIMIT ||
        PLEB_CAMPAIGN_VARIABLE_COUNT != 4u ||
        PLEB_CAMPAIGN_FLAG_COUNT != 9u ||
        PLEB_CAMPAIGN_OVERLAY_COUNT != 8u)
        return pb_fail_test(
            error, error_size,
            "campaign catalog does not match the bounded runtime ABI");
    if (!pb_audit_premature_campaign_gates(
            &result.gate_checks, error, error_size) ||
        !pb_run_authored_campaign_route(
            &traversed, &result.area_mask,
            &result.traversal_steps))
        return pb_fail_test(
            error, error_size,
            "authored world traversal did not reach the finale");
    if (result.area_mask != pb_destination_mask_all() ||
        result.gate_checks != 7 ||
        result.traversal_steps < 1)
        return pb_fail_test(
            error, error_size,
            "authored world traversal coverage is incomplete");
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT;
         ++object_index) {
        const pleb_object_def *object =
            &PLEB_OBJECTS[object_index];
        if (object->script == PLEB_SCRIPT_ARC)
            arc_flag_mask |=
                UINT64_C(1) << (unsigned int)object->flag;
    }
    if ((traversed.object_flags & arc_flag_mask) != UINT64_C(0))
        return pb_fail_test(
            error, error_size,
            "authored critical traversal completed an optional arc");
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_TRAVERSAL;
    for (program_index = 0u;
         program_index < PLEB_CAMPAIGN_PROGRAM_COUNT;
         ++program_index) {
        const pleb_campaign_program_def *program =
            &PLEB_CAMPAIGN_PROGRAMS[program_index];
        const pleb_campaign_milestone_def *milestone =
            &PLEB_CAMPAIGN_MILESTONES[program_index];
        int instruction_index;
        if (milestone->program < 0 ||
            (size_t)milestone->program >=
                PLEB_CAMPAIGN_PROGRAM_COUNT)
            return pb_fail_test(
                error, error_size,
                "campaign milestone points outside the program catalog");
        result.programs++;
        for (instruction_index = 0;
             instruction_index < program->instruction_count;
             ++instruction_index) {
            pleb_campaign_opcode opcode =
                program->instructions[instruction_index].opcode;
            if (opcode < PLEB_CAMPAIGN_END ||
                opcode >= PLEB_CAMPAIGN_OPCODE_COUNT)
                return pb_fail_test(
                    error, error_size,
                    "campaign replay found an invalid opcode");
            result.opcode_mask |=
                UINT32_C(1) << (unsigned int)opcode;
            result.instructions++;
        }
    }
    if (result.opcode_mask != expected_opcodes ||
        result.programs != PLEB_CAMPAIGN_MILESTONE_LIMIT ||
        result.instructions != 80)
        return pb_fail_test(
            error, error_size,
            "campaign opcode fixture does not cover the full catalog");
    result.coverage_mask |=
        GAME_REPLAY_CAMPAIGN_CATALOG |
        GAME_REPLAY_CAMPAIGN_OPCODES;

    game_init(&game);
    if (strcmp(
            game_campaign_objective(&game),
            PLEB_CAMPAIGN_MILESTONES[0].objective) != 0 ||
        game_campaign_start(&game, 1) ||
        game_world_tile(
            &game, PLEB_CAMPAIGN_OVERLAYS[0].area,
            PLEB_CAMPAIGN_OVERLAYS[0].x,
            PLEB_CAMPAIGN_OVERLAYS[0].y) != '#')
        return pb_fail_test(
            error, error_size,
            "campaign root gate, objective, or base overlay is invalid");
    result.overlay_mask |= UINT32_C(1);
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_OBJECTIVE;

    if (!game_campaign_start(&game, 0) ||
        game.mode != GAME_MODE_DIALOGUE ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_DIALOGUE,
            error, error_size))
        return false;
    if (game_action(&game) != GAME_EVENT_DIALOGUE ||
        game.mode != GAME_MODE_CAMPAIGN ||
        game.campaign_wait_ticks != 3 ||
        game.campaign_camera_ticks != 4 ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_WAIT,
            error, error_size))
        return pb_fail_test(
            error, error_size,
            "campaign audio, camera, or wait boundary failed");
    while (game.mode == GAME_MODE_CAMPAIGN &&
           game.campaign_wait_ticks > 0)
        game_update(&game);
    if (game.mode != GAME_MODE_CINEMATIC ||
        game.cinematic_index !=
            GAME_CINEMATIC_DUSK_BUS_EXCHANGE ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_CINEMATIC,
            error, error_size) ||
        game_action(&game) == GAME_EVENT_ERROR ||
        game.campaign_program != -1 ||
        (game.milestone_flags & UINT32_C(1)) == UINT32_C(0) ||
        game_world_tile(
            &game, PLEB_CAMPAIGN_OVERLAYS[0].area,
            PLEB_CAMPAIGN_OVERLAYS[0].x,
            PLEB_CAMPAIGN_OVERLAYS[0].y) != 'X')
        return pb_fail_test(
            error, error_size,
            "dusk milestone did not produce its closed route variant");
    result.overlay_mask |= UINT32_C(2);

    restored = game;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        if ((restored.joined_mask &
             (UINT32_C(1) << (unsigned int)owner)) == UINT32_C(0))
            continue;
        (void)memset(
            restored.personal_inventory[owner], 0,
            sizeof restored.personal_inventory[owner]);
        (void)memset(
            restored.item_age[owner], 0,
            sizeof restored.item_age[owner]);
        (void)memset(
            restored.repair_progress[owner], 0,
            sizeof restored.repair_progress[owner]);
        for (next = 0; next < PLEB_PERSONAL_INVENTORY_SLOTS; ++next)
            if (!pb_inventory_add(&restored, owner, next, 1))
                return pb_fail_test(
                    error, error_size,
                    "campaign delivery capacity setup failed");
    }
    if (!game_campaign_start(&restored, 1) ||
        game_action(&restored) == GAME_EVENT_ERROR ||
        game_action(&restored) == GAME_EVENT_ERROR ||
        restored.mode != GAME_MODE_INVENTORY ||
        restored.return_mode != GAME_MODE_CAMPAIGN ||
        game_save_encode(&restored, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        game_save_encode(&restored, encoded) != GAME_SAVE_BYTES ||
        memcmp(payload, encoded, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "full campaign delivery did not pause and resume canonically");
    restored.inventory_verb = PLEB_INVENTORY_DROP;
    if (game_action(&restored) == GAME_EVENT_ERROR ||
        game_toggle_inventory(&restored) != GAME_EVENT_CANCEL ||
        game_action(&restored) == GAME_EVENT_ERROR ||
        !pb_settle_campaign_event_for_test(&restored, true) ||
        (restored.milestone_flags &
         (UINT32_C(1) << 1)) == UINT32_C(0))
        return pb_fail_test(
            error, error_size,
            "campaign delivery did not recover after making room");

    if (game_campaign_next_milestone(&game) != 1 ||
        !game_campaign_start(&game, 2))
        return pb_fail_test(
            error, error_size,
            "independent prerequisite branches lost order flexibility");
    if (!pb_inventory_add(
            &game, PLEB_ROLE_ODDBALL, dot_item, 1))
        return pb_fail_test(
            error, error_size,
            "party separation inventory setup failed");
    game.party[PLEB_ROLE_ODDBALL].condition = dot_condition;
    dot_quantity = game_inventory_quantity(
        &game, PLEB_ROLE_ODDBALL, dot_item);
    if (game_action(&game) == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_CAMPAIGN ||
        game.campaign_wait_ticks != 4 ||
        (game.joined_mask & dot_bit) != UINT32_C(0) ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_SEPARATION,
            error, error_size))
        return pb_fail_test(
            error, error_size,
            "temporary party separation did not persist safely");
    if (!pb_settle_campaign_event_for_test(&game, true) ||
        (game.joined_mask & dot_bit) == UINT32_C(0) ||
        game_inventory_quantity(
            &game, PLEB_ROLE_ODDBALL, dot_item) != dot_quantity ||
        game.party[PLEB_ROLE_ODDBALL].condition != dot_condition)
        return pb_fail_test(
            error, error_size,
            "party reunion changed personal inventory or condition state");
    result.separations++;
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_SEPARATION;

    normal = game;
    skipped = game;
    if (!game_campaign_start(&normal, 1) ||
        !game_campaign_start(&skipped, 1) ||
        normal.mode != GAME_MODE_DIALOGUE ||
        skipped.mode != GAME_MODE_DIALOGUE ||
        game_action(&normal) == GAME_EVENT_ERROR ||
        game_action(&skipped) == GAME_EVENT_ERROR ||
        normal.mode != GAME_MODE_CAMPAIGN ||
        skipped.mode != GAME_MODE_CAMPAIGN ||
        !campaign_replay_roundtrip(
            &normal, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_CHOICE,
            error, error_size) ||
        game_apply_control(
            &normal, PLEB_CONTROL_RIGHT) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &skipped, PLEB_CONTROL_RIGHT) != GAME_EVENT_CONFIRM ||
        game_action(&normal) == GAME_EVENT_ERROR ||
        normal.campaign_variables[2] != 1 ||
        !pb_settle_campaign_event_for_test(&normal, true) ||
        game_campaign_skip(&skipped) != GAME_EVENT_CONFIRM ||
        !campaign_semantic_outcome_matches(&normal, &skipped))
        return pb_fail_test(
            error, error_size,
            "selected-choice skip or item/condition program failed");
    game = normal;
    result.skips++;
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_SKIP;
    if (game_campaign_next_milestone(&game) != 3)
        return pb_fail_test(
            error, error_size,
            "campaign prerequisite merge did not unlock open route");
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_GRAPH;

    if (!game_campaign_start(&game, 3) ||
        game_action(&game) == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_CINEMATIC ||
        game.area != 9 || game.player_x != 2 || game.player_y != 9 ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_CINEMATIC,
            error, error_size) ||
        !pb_settle_campaign_event_for_test(&game, true) ||
        game_world_tile(
            &game, PLEB_CAMPAIGN_OVERLAYS[0].area,
            PLEB_CAMPAIGN_OVERLAYS[0].x,
            PLEB_CAMPAIGN_OVERLAYS[0].y) != '=')
        return pb_fail_test(
            error, error_size,
            "scripted travel or open route overlay failed");
    result.overlay_mask |= UINT32_C(4);
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_OVERLAYS;

    if (!game_campaign_start(&game, 4) ||
        game_action(&game) == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER ||
        !campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_BATTLE,
            error, error_size) ||
        !pb_settle_campaign_event_for_test(&game, true))
        return pb_fail_test(
            error, error_size,
            "scripted campaign battle did not resume its event");
    result.battles++;
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_BATTLE;

    if (!game_campaign_start(&game, 5) ||
        game.mode != GAME_MODE_DIALOGUE ||
        !pb_settle_campaign_event_for_test(&game, true))
        return pb_fail_test(
            error, error_size,
            "public-comment event did not complete");
    if (!campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_COMPLETE,
            error, error_size))
        return false;

    if (!game_campaign_start(&game, 6) ||
        !pb_settle_campaign_event_for_test(&game, true) ||
        game.party[PLEB_ROLE_INVENTOR].condition !=
            PLEB_CONDITION_BLUE ||
        game.campaign_variables[3] != 1)
        return pb_fail_test(
            error, error_size,
            "dead-letter callback state did not persist");

    if (!game_campaign_start(&game, 7) ||
        game_action(&game) == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_CAMPAIGN ||
        game_apply_control(
            &game, PLEB_CONTROL_RIGHT) != GAME_EVENT_CONFIRM ||
        game_action(&game) == GAME_EVENT_ERROR ||
        !pb_settle_campaign_event_for_test(&game, true) ||
        !game.campaign_complete ||
        game.mode != GAME_MODE_COMPLETE ||
        game.milestone_flags != pb_campaign_milestone_mask_all() ||
        game.story_flags != UINT64_C(0x00000000000000ff) ||
        game.campaign_seen != UINT64_C(0x00000000000000ff) ||
        game.story_stage != 13 ||
        game.campaign_variables[0] != 3 ||
        game.campaign_variables[1] != 2 ||
        game.campaign_variables[2] != 2 ||
        game.campaign_variables[3] != 1 ||
        strcmp(
            game_campaign_objective(&game),
            "The route is complete. The neighborhood remains explorable.") !=
            0)
        return pb_fail_test(
            error, error_size,
            "critical path did not satisfy the data-defined finale gate");
    result.milestone_mask = game.milestone_flags;
    result.coverage_mask |=
        GAME_REPLAY_CAMPAIGN_STATE |
        GAME_REPLAY_CAMPAIGN_FINALE;

    if (!campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_COMPLETE,
            error, error_size) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !restored.campaign_complete ||
        restored.milestone_flags != pb_campaign_milestone_mask_all() ||
        restored.mode != GAME_MODE_COMPLETE)
        return pb_fail_test(
            error, error_size,
            "final campaign save did not reload as concluded");
    restored.milestone_flags &= ~UINT32_C(1);
    if (game_validate(&restored, NULL, 0u) ||
        game_save_encode(&restored, payload) != 0u)
        return pb_fail_test(
            error, error_size,
            "finale state accepted a missing required milestone");
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_RESUME;

    for (next = 0; next < GAME_CAMPAIGN_VARIABLE_SLOTS; ++next)
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)game.campaign_variables[next]);
    result.hash = pb_replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = pb_replay_hash_step(result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(result.hash, result.opcode_mask);
    result.hash = pb_replay_hash_step(result.hash, result.milestone_mask);
    result.hash = pb_replay_hash_step(result.hash, result.overlay_mask);
    result.hash = pb_replay_hash_step(result.hash, result.boundary_mask);
    result.hash = pb_replay_hash_step(result.hash, result.area_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.programs);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.instructions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.separations);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.skips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.battles);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.gate_checks);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.traversal_steps);

    if (result.coverage_mask != GAME_REPLAY_CAMPAIGN_ALL ||
        result.opcode_mask != expected_opcodes ||
        result.milestone_mask != UINT32_C(0xff) ||
        result.overlay_mask != UINT32_C(7) ||
        result.boundary_mask != GAME_REPLAY_CAMPAIGN_BOUNDARY_ALL ||
        result.programs != 8 ||
        result.instructions != 80 ||
        result.roundtrips != 9 ||
        result.separations != 1 ||
        result.skips != 1 ||
        result.battles != 1 ||
        result.area_mask != pb_destination_mask_all() ||
        result.gate_checks != 7 ||
        result.traversal_steps < 1 ||
        result.hash != GAME_EXPECTED_CAMPAIGN_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "campaign replay mismatch coverage=%08" PRIx32
                " opcodes=%08" PRIx32
                " milestones=%08" PRIx32
                " overlays=%08" PRIx32
                " boundaries=%08" PRIx32
                " areas=%08" PRIx32
                " programs=%d instructions=%d saves=%d "
                "separations=%d skips=%d battles=%d gates=%d "
                "traversal=%d hash=%08" PRIx32,
                result.coverage_mask, result.opcode_mask,
                result.milestone_mask, result.overlay_mask,
                result.boundary_mask, result.area_mask,
                result.programs,
                result.instructions, result.roundtrips,
                result.separations, result.skips,
                result.battles, result.gate_checks,
                result.traversal_steps, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static uint32_t replay_hash_text(uint32_t hash, const char *text)
{
    if (!text) return pb_replay_hash_step(hash, UINT32_MAX);
    while (*text != '\0') {
        hash = pb_replay_hash_step(
            hash, (uint32_t)(unsigned char)*text);
        text++;
    }
    return pb_replay_hash_step(hash, UINT32_C(0));
}

static bool configure_arc_callback_probe(
    game_state *game, const pleb_object_def *object,
    pleb_arc_callback_kind kind)
{
    int choice_variable;
    int absent;
    if (!game || !object || object->script != PLEB_SCRIPT_ARC ||
        object->actor < 0 || object->actor >= PLEB_PARTY_COUNT ||
        object->flag < 0 || object->flag >= 64 ||
        kind < PLEB_ARC_CALLBACK_DEFAULT ||
        kind >= PLEB_ARC_CALLBACK_COUNT)
        return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    game->object_flags |=
        UINT64_C(1) << (unsigned int)object->flag;
    switch (kind) {
    case PLEB_ARC_CALLBACK_DEFAULT:
        break;
    case PLEB_ARC_CALLBACK_PARTY:
        absent = object->actor == PLEB_ROLE_PAL ?
                 PLEB_ROLE_ODDBALL : PLEB_ROLE_PAL;
        game->joined_mask &=
            ~(UINT32_C(1) << (unsigned int)absent);
        pb_rejoin_followers(game);
        break;
    case PLEB_ARC_CALLBACK_MILESTONE:
        game->milestone_flags = UINT32_C(1);
        break;
    case PLEB_ARC_CALLBACK_CONDITION:
        game->party[object->actor].condition =
            PLEB_CONDITION_DIZZY;
        break;
    case PLEB_ARC_CALLBACK_CHOICE:
        choice_variable = pb_campaign_variable_named("finale_route");
        if (choice_variable < 0) return false;
        game->campaign_variables[choice_variable] = 2;
        break;
    default:
        return false;
    }
    return true;
}

bool game_side_story_replay_test(
    pleb_side_story_replay_report *report,
    char *error, size_t error_size)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state persistent;
    game_state restored;
    pleb_side_story_replay_report result = {0};
    uint64_t expected_arc_flags = UINT64_C(0);
    uint32_t expected_regions = pb_destination_mask_all();
    size_t object_index;
    int variable_index;
    result.hash = UINT32_C(2166136261);
    game_init(&persistent);
    if (!game_party_join(&persistent, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "side-story replay could not assemble the full party");
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT; ++object_index) {
        const pleb_object_def *object =
            &PLEB_OBJECTS[object_index];
        pleb_arc_callback_kind kind;
        int bond_before;
        if (object->script != PLEB_SCRIPT_ARC) continue;
        if (object->callback_count != PLEB_ARC_CALLBACK_COUNT ||
            object->flag < 0 || object->flag >= 64 ||
            (expected_arc_flags &
             (UINT64_C(1) << (unsigned int)object->flag)) !=
                UINT64_C(0))
            return pb_fail_test(
                error, error_size,
                "side-story catalog has invalid callback metadata");
        expected_arc_flags |=
            UINT64_C(1) << (unsigned int)object->flag;
        result.region_mask |=
            UINT32_C(1) <<
            (unsigned int)PLEB_AREAS[object->area].region;
        bond_before = persistent.party[object->actor].bond;
        if (!pb_interact_object_for_test(
                &persistent, (int)object_index) ||
            !pb_story_flag_is_set(&persistent, object->flag) ||
            persistent.party[object->actor].bond !=
                pb_minimum_int(10, bond_before + 2) ||
            persistent.milestone_flags != UINT32_C(0) ||
            persistent.campaign_complete)
            return pb_fail_test(
                error, error_size,
                "optional story changed critical progression or failed");
        result.stories++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)(unsigned int)object_index << 16 |
            (uint32_t)(unsigned int)object->area << 8 |
            (uint32_t)(unsigned int)object->actor);
        for (kind = PLEB_ARC_CALLBACK_DEFAULT;
             kind < PLEB_ARC_CALLBACK_COUNT;
             kind = (pleb_arc_callback_kind)((int)kind + 1)) {
            game_state probe;
            pleb_party_member party_before[PLEB_PARTY_COUNT];
            pleb_arc_callback_kind selected =
                PLEB_ARC_CALLBACK_COUNT;
            const char *expected;
            char expected_message[sizeof probe.message];
            uint64_t object_flags_before;
            uint32_t milestones_before;
            uint32_t joined_before;
            int campaign_variables_before[
                GAME_CAMPAIGN_VARIABLE_SLOTS];
            int story_stage_before;
            int cash_before;
            bool complete_before;
            if (!configure_arc_callback_probe(
                    &probe, object, kind))
                return pb_fail_test(
                    error, error_size,
                    "side-story callback probe setup failed");
            expected = pb_arc_callback_text(
                &probe, object, &selected);
            if (!expected || selected != kind ||
                strcmp(expected, object->callbacks[kind]) != 0) {
                return pb_fail_test(
                    error, error_size,
                    "side-story callback context selected the wrong line");
            }
            pb_set_message(&probe, expected);
            (void)snprintf(
                expected_message, sizeof expected_message,
                "%s", probe.message);
            memcpy(
                party_before, probe.party,
                sizeof party_before);
            memcpy(
                campaign_variables_before,
                probe.campaign_variables,
                sizeof campaign_variables_before);
            object_flags_before = probe.object_flags;
            milestones_before = probe.milestone_flags;
            joined_before = probe.joined_mask;
            story_stage_before = probe.story_stage;
            cash_before = probe.cash;
            complete_before = probe.campaign_complete;
            if (!pb_interact_object_for_test(
                    &probe, (int)object_index) ||
                probe.mode != GAME_MODE_WORLD ||
                strcmp(probe.message, expected_message) != 0 ||
                probe.object_flags != object_flags_before ||
                probe.milestone_flags != milestones_before ||
                probe.joined_mask != joined_before ||
                probe.story_stage != story_stage_before ||
                probe.cash != cash_before ||
                probe.campaign_complete != complete_before ||
                memcmp(
                    probe.party, party_before,
                    sizeof party_before) != 0 ||
                memcmp(
                    probe.campaign_variables,
                    campaign_variables_before,
                    sizeof campaign_variables_before) != 0)
                return pb_fail_test(
                    error, error_size,
                    "side-story callback replay mutated one-shot state");
            result.callback_mask |=
                UINT32_C(1) << (unsigned int)kind;
            result.callback_samples++;
            result.repeat_interactions++;
            result.hash = pb_replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)object_index << 8 |
                (uint32_t)(unsigned int)kind);
            result.hash = replay_hash_text(
                result.hash, expected_message);
        }
    }
    result.coverage_mask |=
        SIDE_STORY_REPLAY_CATALOG |
        SIDE_STORY_REPLAY_CONTEXTS |
        SIDE_STORY_REPLAY_REPEAT;
    if (result.region_mask == expected_regions)
        result.coverage_mask |= SIDE_STORY_REPLAY_REGIONS;
    if ((persistent.object_flags & expected_arc_flags) !=
            expected_arc_flags ||
        persistent.story_stage != 0 ||
        game_save_encode(&persistent, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        (restored.object_flags & expected_arc_flags) !=
            expected_arc_flags ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return pb_fail_test(
            error, error_size,
            "side-story completion state did not round-trip exactly");
    result.roundtrips = 1;
    result.coverage_mask |= SIDE_STORY_REPLAY_SAVE;
    for (variable_index = 0;
         variable_index < GAME_CAMPAIGN_VARIABLE_SLOTS;
         ++variable_index)
        if (persistent.campaign_variables[variable_index] != 0)
            return pb_fail_test(
                error, error_size,
                "optional stories changed a critical campaign variable");
    result.hash = pb_replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = pb_replay_hash_step(result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(result.hash, result.callback_mask);
    result.hash = pb_replay_hash_step(result.hash, result.region_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.stories);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.callback_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.repeat_interactions);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != SIDE_STORY_REPLAY_ALL ||
        result.callback_mask !=
            (UINT32_C(1) << PLEB_ARC_CALLBACK_COUNT) -
                UINT32_C(1) ||
        result.region_mask != expected_regions ||
        result.stories != 20 ||
        result.callback_samples !=
            20 * PLEB_ARC_CALLBACK_COUNT ||
        result.repeat_interactions !=
            result.callback_samples ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_SIDE_STORY_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "side-story replay mismatch coverage=%08" PRIx32
                " callbacks=%08" PRIx32
                " regions=%08" PRIx32
                " stories=%d samples=%d repeats=%d saves=%d "
                "hash=%08" PRIx32,
                result.coverage_mask, result.callback_mask,
                result.region_mask, result.stories,
                result.callback_samples,
                result.repeat_interactions,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
