#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

void game_autopilot(game_state *game)
{
    static const int directions[][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    unsigned int direction;
    unsigned int attempt;
    if (!game) return;
    if (game->mode == GAME_MODE_DIALOGUE) {
        (void)game_action(game);
        return;
    }
    if (game->mode == GAME_MODE_CINEMATIC) {
        (void)game_action(game);
        return;
    }
    if (game->mode == GAME_MODE_CAMPAIGN) {
        if (game->campaign_wait_ticks == 0)
            (void)game_action(game);
        return;
    }
    if (game->mode == GAME_MODE_INVENTORY) {
        (void)game_toggle_inventory(game);
        return;
    }
    if (game->mode == GAME_MODE_FORMATION) {
        (void)game_toggle_formation(game);
        return;
    }
    if (game->mode == GAME_MODE_TRAVEL) {
        (void)game_toggle_travel(game);
        return;
    }
    if (game->mode == GAME_MODE_SERVICE) {
        (void)pb_close_service(game);
        return;
    }
    if (game->mode == GAME_MODE_POWER) {
        (void)game_toggle_power(game);
        return;
    }
    if (game->mode == GAME_MODE_ROLE) {
        (void)game_toggle_role(game);
        return;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (game->auto_battle) return;
        if (game->transition_ticks == 0 && game->tick % UINT32_C(7) == 0u) {
            pleb_party_member *member = &game->party[game->active_member];
            if (game->battle_round % 6 == 0)
                (void)game_battle_command(game, PLEB_COMMAND_AUTO);
            else if (game->battle_round % 5 == 0)
                (void)game_battle_command(game, PLEB_COMMAND_ROLE);
            else if (game->battle_round % 4 == 0)
                (void)game_battle_command(game, PLEB_COMMAND_TALK);
            else if (member->pp >= 5)
                (void)game_battle_command(game, PLEB_COMMAND_PSI);
            else
                (void)game_battle_command(game, PLEB_COMMAND_BASH);
        }
        return;
    }
    if (game->mode == GAME_MODE_COMPLETE) return;
    direction = (unsigned int)((game->tick / UINT32_C(12)) % UINT32_C(4));
    for (attempt = 0u; attempt < 4u; ++attempt) {
        unsigned int selected = (direction + attempt) % 4u;
        int old_x = game->player_x;
        int old_y = game->player_y;
        (void)game_move(game, directions[selected][0], directions[selected][1]);
        if (old_x != game->player_x || old_y != game->player_y) break;
    }
    if (game->tick > 0u && game->tick % UINT32_C(190) == 0u)
        (void)game_begin_encounter(game);
}

bool game_genre_selftest(char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t legacy[GAME_LEGACY_BYTES] = {0};
    uint8_t v2[GAME_V2_BYTES] = {0};
    int old_value;
    int grade;
    size_t offset;

    if (!pleb_content_validate(error, error_size)) return false;
    game_init(&game);
    game.tick = UINT32_C(41);
    if (game_timing_grade(&game) != 0 ||
        game_toggle_accessibility(&game, 2) == GAME_EVENT_NONE ||
        game_timing_grade(&game) != 1 ||
        game_toggle_accessibility(&game, 0) == GAME_EVENT_NONE ||
        game_toggle_accessibility(&game, 1) == GAME_EVENT_NONE ||
        !game.reduced_motion || !game.high_contrast)
        return pb_fail_test(error, error_size, "accessibility options failed");
    game.timing_pattern = PLEB_TIMING_BOUNCE;
    game.tick = UINT32_C(12);
    if (game_timing_grade(&game) != 2)
        return pb_fail_test(error, error_size, "bounce timing pattern failed");
    game.timing_pattern = PLEB_TIMING_DOUBLE;
    game.tick = UINT32_C(18);
    if (game_timing_grade(&game) != 2)
        return pb_fail_test(error, error_size, "double timing pattern failed");

    game_init(&game);
    if (game_standard_attack(&game) != GAME_EVENT_HIT ||
        game.mode != GAME_MODE_WORLD ||
        game.standard_attack_ticks != GAME_STANDARD_ATTACK_TICKS ||
        game.standard_attack_actor != PLEB_ROLE_KID ||
        game.standard_attack_target != -1 ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "world Bent Bat practice swing failed");
    game_update(&game);
    if (game.standard_attack_ticks != GAME_STANDARD_ATTACK_TICKS - 1)
        return pb_fail_test(error, error_size,
                         "world Bent Bat swing did not animate");

    game_init(&game);
    game.party[PLEB_ROLE_KID].weapon = 3;
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size,
                         "Bent Bat damage setup failed");
    for (grade = 0; grade <= 2; ++grade) {
        int defense = pleb_enemy(game.enemies[0].kind)->defense;
        if (game_standard_bash_damage(
                &game, PLEB_ROLE_KID, 0, grade) !=
            18 + grade * 4 - defense)
            return pb_fail_test(error, error_size,
                             "Bent Bat standard-attack damage drifted");
    }
    old_value = 0;
    for (grade = 0; grade < PLEB_PARTY_COUNT; ++grade)
        old_value += game.party[grade].target_hp;
    pb_enemy_action(&game, 0);
    grade = 0;
    {
        int party_index;
        for (party_index = 0; party_index < PLEB_PARTY_COUNT; ++party_index)
            grade += game.party[party_index].target_hp;
    }
    if (game.enemy_attack_ticks != PLEB_ENEMY_ATTACK_TICKS ||
        game.enemy_attack_actor != 0 ||
        game.enemy_attack_target < 0 ||
        game.enemy_attack_target >= PLEB_PARTY_COUNT ||
        game.enemy_attack_damage < 1 ||
        grade >= old_value ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "enemy damage did not expose its attack and hit poses");
    old_value = game.enemy_attack_ticks;
    game_update(&game);
    if (game.enemy_attack_ticks != old_value - 1)
        return pb_fail_test(error, error_size,
                         "enemy-attack pose did not advance");

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game.joined_mask != PLEB_PARTY_MASK)
        return pb_fail_test(error, error_size, "fourth member join failed");
    game.party[PLEB_ROLE_INVENTOR].xp = 17;
    game.party[PLEB_ROLE_INVENTOR].bond = 2;
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.active_member = PLEB_ROLE_INVENTOR;
    if (!game_party_leave(&game, PLEB_ROLE_INVENTOR) ||
        !game_validate(&game, NULL, 0u) ||
        !game_party_leave(&game, PLEB_ROLE_ODDBALL) ||
        !game_validate(&game, NULL, 0u) ||
        !game_party_leave(&game, PLEB_ROLE_PAL) ||
        game.joined_mask != UINT32_C(1) ||
        !game_validate(&game, NULL, 0u) ||
        !game_party_join(&game, PLEB_ROLE_PAL) ||
        !game_party_join(&game, PLEB_ROLE_ODDBALL) ||
        !game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game.party[PLEB_ROLE_INVENTOR].xp != 17 ||
        game.party[PLEB_ROLE_INVENTOR].bond != 2)
        return pb_fail_test(error, error_size, "party lifecycle lost state");
    if (!game_guest_join(&game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return pb_fail_test(error, error_size, "guest join failed");
    game.guest.hp -= 9;
    game.guest.assists = 4u;
    if (!game_guest_leave(&game) ||
        !game_guest_join(&game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        game.guest.hp != game.guest.max_hp - 9 ||
        game.guest.assists != 4u ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !restored.guest.active ||
        restored.guest.hp != game.guest.hp ||
        restored.joined_mask != PLEB_PARTY_MASK ||
        restored.party[PLEB_ROLE_INVENTOR].xp != 17)
        return pb_fail_test(error, error_size, "guest/save lifecycle lost state");
    game_init(&game);
    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    if (!game_party_leave(&game, PLEB_ROLE_ODDBALL) ||
        game_party_leave(&game, PLEB_ROLE_PAL) ||
        game.joined_mask != UINT32_C(3) ||
        !game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "party allowed its last conscious member to leave");

    game_init(&game);
    old_value = game.cash;
    if (!pb_interact_object_for_test(&game, 7) ||
        game.mode != GAME_MODE_SERVICE ||
        game_apply_control(&game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CURSOR ||
        game_action(&game) != GAME_EVENT_CASH ||
        game_inventory_quantity(&game, PLEB_ROLE_KID, 1) != 2 ||
        game.cash != old_value - 7)
        return pb_fail_test(error, error_size, "authored shop script failed");
    game_init(&game);
    game.player_x = PLEB_OBJECTS[1].x;
    game.player_y = PLEB_OBJECTS[1].y;
    if (game_action(&game) != GAME_EVENT_DIALOGUE ||
        game_action(&game) != GAME_EVENT_PHONE ||
        game.mode != GAME_MODE_SERVICE ||
        game.service_object != 1 ||
        game.checkpoint_area != game.area ||
        game.checkpoint_x != game.player_x ||
        game.checkpoint_y != game.player_y)
        return pb_fail_test(error, error_size, "phone-save script failed");

    game_init(&game);
    game.story_stage = 3;
    if (game_begin_group(&game, 2, 14) != GAME_EVENT_ENCOUNTER) {
        return pb_fail_test(error, error_size, "scripted boss did not start");
    }
    game.transition_ticks = 0;
    if (game_back(&game) != GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.scripted_battle_object != 14) {
        return pb_fail_test(error, error_size, "scripted boss allowed escape");
    }
    game_init(&game);
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER) {
        return pb_fail_test(error, error_size, "ordinary encounter did not start");
    }
    game.transition_ticks = 0;
    game.rng = UINT32_C(1);
    if (game_back(&game) != GAME_EVENT_STATUS ||
        game.run_attempts != 1 || game.mode != GAME_MODE_ENCOUNTER) {
        return pb_fail_test(error, error_size, "failed escape attempt drifted");
    }
    game.run_attempts = 5;
    game.rng = UINT32_C(1);
    if (game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD || game.scripted_battle_object != -1) {
        return pb_fail_test(error, error_size, "ordinary escape cleanup failed");
    }
    if (pb_capped_add(PLEB_MAX_CASH - 1, 10, PLEB_MAX_CASH) !=
        PLEB_MAX_CASH) {
        return pb_fail_test(error, error_size, "reward saturation failed");
    }

    game_init(&game);
    if (!pb_interact_object_for_test(&game, 0) || game.story_stage != 1 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, 0) != 3 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_INVENTOR, 0) != 1 ||
        (game.joined_mask &
         (UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR)) == 0u)
        return pb_fail_test(error, error_size, "authored gift script failed");
    if (!pb_interact_object_for_test(&game, 5) || game.story_stage != 2 ||
        game.group_inventory[6] != 1)
        return pb_fail_test(error, error_size, "surreal campaign gate failed");
    if (!pb_interact_object_for_test(&game, 3) || game.party[0].bond != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 1)
        return pb_fail_test(error, error_size, "companion arc failed");
    game.party[0].level = 2;
    game.party[0].max_hp = pb_member_max_hp(0, 2);
    game.party[0].max_pp = pb_member_max_pp(0, 2);
    game.party[0].hp = game.party[0].max_hp;
    game.party[0].target_hp = game.party[0].max_hp;
    game.party[0].pp = game.party[0].max_pp;
    game.party[0].bond = 3;
    pb_refresh_member_psi(&game, 0);
    if ((game.party[0].learned_psi & (UINT32_C(1) << 2)) == 0u)
        return pb_fail_test(error, error_size, "bond PSI unlock failed");
    game.mode = GAME_MODE_WORLD;
    game.selected_item = 3;
    game.selected_party = 0;
    (void)game_toggle_inventory(&game);
    if (game_action(&game) != GAME_EVENT_EQUIP || game.party[0].weapon != 3)
        return pb_fail_test(error, error_size, "equipment menu failed");
    (void)game_toggle_inventory(&game);

    if (game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER ||
        game.enemy_count != 3)
        return pb_fail_test(error, error_size, "enemy group did not start");
    game.transition_ticks = 0;
    old_value = game.target_enemy;
    if (game_target_next(&game, 1) == GAME_EVENT_NONE ||
        game.target_enemy == old_value)
        return pb_fail_test(error, error_size, "battle targeting failed");
    game.party[game.active_member].condition = PLEB_CONDITION_NONE;
    for (game.tick = UINT32_C(0);
         game.tick < UINT32_C(72) && game_timing_grade(&game) != 2;
         ++game.tick)
        ;
    grade = game.active_member;
    old_value = game.enemies[game.target_enemy].hp;
    if (game_battle_command(&game, PLEB_COMMAND_BASH) == GAME_EVENT_NONE ||
        game.enemies[game.target_enemy].hp >= old_value ||
        game.standard_attack_ticks != 12 ||
        game.standard_attack_actor != grade)
        return pb_fail_test(error, error_size, "timed equipment attack failed");
    game_update(&game);
    if (game.standard_attack_ticks != 11)
        return pb_fail_test(error, error_size,
                         "standard-attack pose did not advance");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.standard_attack_ticks != game.standard_attack_ticks ||
        restored.standard_attack_actor != game.standard_attack_actor ||
        restored.standard_attack_target != game.standard_attack_target)
        return pb_fail_test(error, error_size,
                         "standard-attack pose did not survive save");

    if (!pb_run_authored_campaign(&game))
        return pb_fail_test(error, error_size, "end-to-end campaign path failed");

    if (game.cinematic_index != -1 ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 0 ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 1 ||
        game_back(&game) != GAME_EVENT_CANCEL ||
        game.cinematic_index != -1 || game.quit)
        return pb_fail_test(error, error_size, "cinematic gallery controls failed");
    if (game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 0)
        return pb_fail_test(error, error_size, "cinematic gallery did not reopen");
    for (old_value = 1; old_value < GAME_CINEMATIC_COUNT; ++old_value) {
        if (game_action(&game) != GAME_EVENT_CONFIRM ||
            game.cinematic_index != old_value)
            return pb_fail_test(error, error_size,
                             "cinematic gallery sequence failed");
    }
    if (game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != -1)
        return pb_fail_test(error, error_size, "cinematic gallery did not close");

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.object_flags != game.object_flags ||
        !restored.campaign_complete)
        return pb_fail_test(error, error_size, "current save round-trip failed");
    payload[4] = UINT8_C(99);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size, "unknown save version accepted");
    game_init(&game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be encoded");
    payload[GAME_SAVE_BYTES - 1u] = UINT8_C(1);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size, "noncanonical save padding accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES] = UINT8_C(0);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size, "empty party name was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES + 1u] = UINT8_C(1);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "unsafe party-name character was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES + 4u] = (uint8_t)'X';
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "noncanonical party-name tail was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    (void)memset(
        payload + GAME_V19_USED_BYTES, 'A',
        PLEB_PARTY_NAME_BYTES);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "unterminated party name was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + 20u, (uint32_t)PLEB_MAX_CASH + UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size, "unsafe cash value accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + GAME_V6_USED_BYTES,
            (uint32_t)PLEB_FORMATION_COUNT);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "invalid formation row was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    for (old_value = 0; old_value < PLEB_PARTY_COUNT; ++old_value)
        pb_put_u32(payload + GAME_V6_USED_BYTES +
                    (size_t)old_value * 4u,
                (uint32_t)PLEB_FORMATION_BACK);
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "frontless formation was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + GAME_V6_USED_BYTES +
                (size_t)PLEB_PARTY_COUNT * 4u,
            UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "world save retained battle AUTO");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + GAME_V7_USED_BYTES, UINT32_C(5));
    pb_put_u32(payload + GAME_V7_USED_BYTES + 4u, UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "world save retained battle defense");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + GAME_V8_USED_BYTES,
            PLEB_ROLE_TUTORIAL_ALL | UINT32_C(0x10));
    if (game_save_decode(&restored, payload, sizeof payload))
        return pb_fail_test(error, error_size,
                         "invalid role-practice mask was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "valid save could not be re-encoded");
    pb_put_u32(payload + 4u, GAME_V6_VERSION);
    pb_put_u32(payload + 68u, (uint32_t)GAME_MODE_FORMATION);
    (void)memset(payload + GAME_V6_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V6_USED_BYTES);
    if (game_save_decode(&restored, payload, GAME_V9_BYTES))
        return pb_fail_test(error, error_size,
                         "legacy save accepted a future game mode");

    pb_put_u32(legacy, GAME_LEGACY_MAGIC);
    pb_put_u32(legacy + 4u, UINT32_C(1));
    pb_put_u32(legacy + 8u, UINT32_C(2));
    pb_put_u32(legacy + 12u, UINT32_C(3));
    pb_put_u32(legacy + 16u, UINT32_C(70));
    pb_put_u32(legacy + 20u, UINT32_C(9));
    pb_put_u32(legacy + 24u, UINT32_C(25));
    pb_put_u32(legacy + 28u, UINT32_C(2));
    pb_put_u32(legacy + 32u, UINT32_C(16));
    pb_put_u32(legacy + 36u, UINT32_C(11));
    if (!game_save_decode(&restored, legacy, sizeof legacy) ||
        restored.cash != 25 || restored.story_stage != 2)
        return pb_fail_test(error, error_size, "version-1 migration failed");

    offset = 0u;
    pb_write_field(v2, &offset, GAME_SAVE_MAGIC);
    pb_write_field(v2, &offset, UINT32_C(2));
    pb_write_int(v2, &offset, 2);
    pb_write_int(v2, &offset, 3);
    pb_write_int(v2, &offset, 31);
    pb_write_int(v2, &offset, 2);
    pb_write_field(v2, &offset, UINT32_C(3));
    pb_write_field(v2, &offset, UINT32_C(42));
    pb_write_field(v2, &offset, UINT32_C(77));
    pb_write_field(v2, &offset, UINT32_C(12345));
    pb_write_int(v2, &offset, 0);
    pb_write_int(v2, &offset, 1);
    pb_write_int(v2, &offset, 6);
    pb_write_int(v2, &offset, 0);
    pb_write_int(v2, &offset, 0);
    pb_write_int(v2, &offset, 0);
    pb_write_int(v2, &offset, 0);
    pb_write_int(v2, &offset, 1);
    pb_write_int(v2, &offset, 0);
    for (old_value = 0; old_value < GAME_V2_PARTY_COUNT; ++old_value) {
        pleb_party_member *member;
        game_init(&restored);
        member = &restored.party[old_value];
        pb_write_int(v2, &offset, member->hp);
        pb_write_int(v2, &offset, member->target_hp);
        pb_write_int(v2, &offset, member->pp);
        pb_write_int(v2, &offset, member->level);
        pb_write_int(v2, &offset, member->xp);
        pb_write_int(v2, &offset, (int)member->condition);
        pb_write_int(v2, &offset, 0);
    }
    if (offset != GAME_V2_BYTES ||
        !game_save_decode(&restored, v2, sizeof v2) ||
        restored.cash != 31 ||
        game_inventory_quantity(
            &restored, PLEB_ROLE_KID, 0) != 6 ||
        restored.story_stage != 2)
        return pb_fail_test(error, error_size, "version-2 migration failed");
    if (!game_battle_replay_test(NULL, error, error_size) ||
        !game_field_replay_test(NULL, error, error_size) ||
        !game_inventory_replay_test(NULL, error, error_size) ||
        !game_service_replay_test(NULL, error, error_size) ||
        !game_progression_replay_test(NULL, error, error_size) ||
        !game_power_replay_test(NULL, error, error_size) ||
        !game_condition_replay_test(NULL, error, error_size) ||
        !game_role_replay_test(NULL, error, error_size) ||
        !game_balance_replay_test(NULL, error, error_size) ||
        !game_campaign_profile_replay_test(
            NULL, error, error_size) ||
        !game_campaign_replay_test(NULL, error, error_size) ||
        !game_side_story_replay_test(NULL, error, error_size) ||
        !game_enemy_ai_replay_test(NULL, error, error_size))
        return false;
    if (error && error_size) error[0] = '\0';
    return true;
}

bool game_long_campaign_test(uint32_t ticks, uint32_t *hash,
                             char *error, size_t error_size)
{
    game_state soak;
    game_state campaign;
    uint8_t payload[GAME_SAVE_BYTES * 2u];
    uint32_t index;
    game_init(&soak);
    for (index = 0u; index < ticks; ++index) {
        game_autopilot(&soak);
        game_update(&soak);
        if (!game_validate(&soak, error, error_size)) return false;
    }
    if (!pb_run_authored_campaign(&campaign) ||
        !game_validate(&campaign, error, error_size))
        return pb_fail_test(error, error_size, "long authored campaign failed");
    if (game_save_encode(&soak, payload) != GAME_SAVE_BYTES ||
        game_save_encode(&campaign, payload + GAME_SAVE_BYTES) !=
        GAME_SAVE_BYTES)
        return pb_fail_test(error, error_size, "long campaign saves failed");
    if (hash) *hash = kilixstate_crc32(payload, sizeof payload);
    if (error && error_size) error[0] = '\0';
    return true;
}
