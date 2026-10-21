#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static uint32_t balance_state_hash(const game_state *game)
{
    uint32_t hash = UINT32_C(2166136261);
    int index;
    if (!game) return 0u;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        hash = pb_replay_hash_step(hash, (uint32_t)member->hp);
        hash = pb_replay_hash_step(hash, (uint32_t)member->target_hp);
        hash = pb_replay_hash_step(hash, (uint32_t)member->pp);
        hash = pb_replay_hash_step(hash, (uint32_t)member->condition);
        hash = pb_replay_hash_step(
            hash,
            (uint32_t)member->physical_shield_hits |
            (uint32_t)member->ability_shield_rounds << 8 |
            (uint32_t)member->guarding << 16);
    }
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_state *enemy = &game->enemies[index];
        hash = pb_replay_hash_step(hash, (uint32_t)enemy->hp);
        hash = pb_replay_hash_step(hash, (uint32_t)enemy->mood);
        hash = pb_replay_hash_step(hash, (uint32_t)enemy->condition);
    }
    return hash;
}

void pb_balance_set_actor(game_state *game, int actor)
{
    int index;
    if (!game || actor < 0 || actor >= PLEB_PARTY_COUNT) return;
    pb_reset_action_order(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int token = (actor + index) % PLEB_PARTY_COUNT;
        game->action_order[index] = token;
        game->action_scores[index] = 10000 - index;
    }
    game->action_order_count = PLEB_PARTY_COUNT;
    game->action_order_cursor = 1;
    game->active_member = actor;
    game->transition_ticks = 0;
    game->flash_ticks = 0;
}

static bool prepare_balance_battle(
    game_state *game, int group, int level, int bond, int stage)
{
    int index;
    if (!game || !pb_replay_prepare_four(game, group))
        return false;
    game->story_stage = stage;
    (void)memset(
        game->personal_inventory, 0,
        sizeof game->personal_inventory);
    (void)memset(
        game->group_inventory, 0,
        sizeof game->group_inventory);
    (void)memset(game->item_age, 0, sizeof game->item_age);
    (void)memset(
        game->repair_progress, 0,
        sizeof game->repair_progress);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pb_configure_progression_member(
            game, index, level, 0, bond);
        game->selected_modifier[index] = -1;
    }
    for (index = 0; index < game->enemy_count; ++index) {
        game->enemies[index].max_hp = 500;
        game->enemies[index].hp = 500;
        game->enemies[index].mood = PLEB_MAX_MOOD;
        game->enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    game->target_enemy = 0;
    game->selected_party = PLEB_ROLE_KID;
    game->rng = UINT32_C(3);
    return true;
}

static bool balance_role_boundary(
    const pleb_role_technique_def *technique,
    uint32_t *signature, char *error, size_t error_size)
{
    game_state game;
    uint32_t before;
    uint32_t after;
    int item_quantity = 0;
    int index;
    if (!technique || !signature ||
        !pb_prepare_role_replay(
            &game, technique->owner,
            (int)(technique - PLEB_ROLE_TECHNIQUES), false))
        return pb_fail_test(
            error, error_size,
            "balance role-boundary setup failed");
    game.story_stage = technique->unlock_stage;
    pb_configure_progression_member(
        &game, technique->owner,
        technique->unlock_level, 0,
        technique->unlock_bond);
    game.party[technique->owner].pp = 0;
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    if (technique->required_item >= 0) {
        if (!pb_inventory_add(
                &game, technique->owner,
                technique->required_item, 1))
            return pb_fail_test(
                error, error_size,
                "balance role gadget setup failed");
        item_quantity = 1;
    }
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
        game.enemies[index].mood = PLEB_MAX_MOOD;
        game.enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    game.target_enemy = 0;
    game.selected_party =
        (technique->owner + 1) % PLEB_PARTY_COUNT;
    game.selected_role_technique[technique->owner] =
        (int)(technique - PLEB_ROLE_TECHNIQUES);
    if (technique->effect == PLEB_ROLE_EFFECT_COVER)
        game.party[game.selected_party].target_hp =
            pb_maximum_int(
                1, game.party[game.selected_party].max_hp - 40);
    else if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        game.party[game.selected_party].hp = 0;
        game.party[game.selected_party].target_hp = 0;
        game.party[game.selected_party].condition =
            PLEB_CONDITION_BLUE;
    } else if (technique->effect ==
               PLEB_ROLE_EFFECT_CURVE_MERCY)
        game.enemies[0].hp = 8;
    if (!game_role_technique_unlocked(
            &game, (int)(technique - PLEB_ROLE_TECHNIQUES)) ||
        !game_role_technique_usable(
            &game, (int)(technique - PLEB_ROLE_TECHNIQUES)))
        return pb_fail_test(
            error, error_size,
            "role technique was unavailable at its balance boundary");
    before = balance_state_hash(&game);
    if (pb_apply_role_command(
            &game, technique->owner, 1) == GAME_EVENT_ERROR)
        return pb_fail_test(
            error, error_size,
            "zero-PP role technique failed at its unlock boundary");
    after = balance_state_hash(&game);
    if (before == after ||
        game.party[technique->owner].pp != 0 ||
        (technique->required_item >= 0 &&
         game_inventory_quantity(
             &game, technique->owner,
             technique->required_item) != item_quantity))
        return pb_fail_test(
            error, error_size,
            "role boundary lacked an effect or spent a protected resource");
    *signature = pb_replay_hash_step(*signature, after);
    return true;
}

static bool settle_balance_battle(game_state *game, bool peaceful)
{
    int index;
    game_event event;
    if (!game || game->mode != GAME_MODE_ENCOUNTER)
        return false;
    for (index = 0; index < game->enemy_count; ++index) {
        if (peaceful) {
            game->enemies[index].mood = 0;
            game->enemies[index].condition =
                PLEB_ENEMY_SURRENDERED;
        } else {
            game->enemies[index].hp = 0;
            game->enemies[index].condition =
                PLEB_ENEMY_NORMAL;
        }
    }
    event = pb_complete_battle(game);
    return event == GAME_EVENT_VICTORY &&
           game->mode != GAME_MODE_ENCOUNTER &&
           game->last_battle_outcome ==
               (peaceful ?
                PLEB_BATTLE_OUTCOME_SURRENDER :
                PLEB_BATTLE_OUTCOME_VICTORY);
}

static bool run_balance_route(game_state *game, int style)
{
    bool first_peaceful = style >= 1;
    bool second_peaceful = style >= 2;
    if (!game || style < 0 || style > 2) return false;
    game_init(game);
    if (!pb_interact_object_for_test(
            game, pleb_object_index("beryl")))
        return false;
    if (style > 0 &&
        (!pb_interact_object_for_test(
             game, pleb_object_index("dog_walker")) ||
         !pb_interact_object_for_test(
             game, pleb_object_index("coupon_sage")) ||
         !pb_interact_object_for_test(
             game, pleb_object_index("dots_pen_pal")) ||
         !pb_interact_object_for_test(
             game, pleb_object_index("beryl_beeper"))))
        return false;
    if (!pb_interact_object_for_test(
            game, pleb_object_index("voting_hydrant")) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mall_door")) ||
        (style > 0 &&
         !pb_interact_object_for_test(
             game, pleb_object_index("mos_cousin"))) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mall_cop")) ||
        !settle_balance_battle(game, first_peaceful) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("moon_escalator")) ||
        (style > 0 &&
         !pb_interact_object_for_test(
             game, pleb_object_index("lunar_laundress"))) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("moon_principal")) ||
        !settle_balance_battle(game, second_peaceful) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("laundry_console")))
        return false;
    while (game->campaign_program >= 0 ||
           game_campaign_next_milestone(game) >= 0) {
        int next = game_campaign_next_milestone(game);
        if (game->campaign_program < 0 &&
            !game_campaign_start(game, next))
            return false;
        if (!pb_settle_campaign_event_for_test(
                game, style >= 2))
            return false;
    }
    if (!game->campaign_complete ||
        game->mode != GAME_MODE_COMPLETE)
        return false;
    return true;
}

bool game_balance_replay_test(
    pleb_balance_replay_report *report,
    char *error, size_t error_size)
{
    static const int levels[] = {1, 5, 9, PLEB_MAX_LEVEL};
    static const uint32_t expected_field_effects[PLEB_PARTY_COUNT] = {
        UINT32_C(1) << PLEB_PSI_RECALL,
        UINT32_C(1) << PLEB_PSI_REVIVE,
        UINT32_C(1) << PLEB_PSI_TRAVEL,
        (UINT32_C(1) << PLEB_PSI_HEAL) |
        (UINT32_C(1) << PLEB_PSI_CURE)
    };
    static const int expected_route_bonds[3][PLEB_PARTY_COUNT] = {
        {0, 0, 0, 0},
        {3, 5, 5, 3},
        {5, 7, 7, 5}
    };
    pleb_balance_replay_report result = {0};
    game_state game;
    game_state forceful;
    game_state peaceful;
    const pleb_item_def *hero;
    const pleb_item_def *bread;
    const pleb_psi_def *power;
    const pleb_role_technique_def *technique;
    const pleb_enemy_def *enemy;
    uint32_t field_effects[PLEB_PARTY_COUNT] = {0};
    int ability_counts[PLEB_PARTY_COUNT] = {0};
    int hero_index = pleb_item_index("hero_sandwich");
    int juice_index = pleb_item_index("fizzy_juice");
    int socks_index = pleb_item_index("smelling_socks");
    int bread_index = pleb_item_index("pocket_bread");
    int raincoat_index = pleb_item_index("raincoat");
    int cap_index = pleb_item_index("forecast_cap");
    int crown_index = pleb_item_index("courtesy_crown");
    int index;
    int other_index;

    result.hash = UINT32_C(2166136261);
    if (!pleb_content_validate(NULL, 0u) ||
        hero_index < 0 || juice_index < 0 ||
        socks_index < 0 || bread_index < 0 ||
        raincoat_index < 0 || cap_index < 0 ||
        crown_index < 0)
        return pb_fail_test(
            error, error_size,
            "balance catalog setup failed");

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "balance identity setup failed");
    for (index = 0;
         (size_t)index < sizeof levels / sizeof levels[0];
         ++index) {
        int member;
        int level = levels[index];
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            pb_configure_progression_member(
                &game, member, level, 0, 0);
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            for (other_index = member + 1;
                 other_index < PLEB_PARTY_COUNT;
                 ++other_index) {
                bool distinct = false;
                int stat;
                for (stat = 0; stat < PLEB_STAT_COUNT; ++stat) {
                    int value = game_member_stat(
                        &game, member, (pleb_stat)stat);
                    int other_value = game_member_stat(
                        &game, other_index, (pleb_stat)stat);
                    if (value != other_value) distinct = true;
                    result.hash = pb_replay_hash_step(
                        result.hash, (uint32_t)value);
                    result.hash = pb_replay_hash_step(
                        result.hash, (uint32_t)other_value);
                }
                if (!distinct)
                    return pb_fail_test(
                        error, error_size,
                        "same-level member vectors became cosmetic clones");
                result.identity_samples++;
            }
        if (game.party[PLEB_ROLE_PAL].max_hp <=
                game.party[PLEB_ROLE_KID].max_hp ||
            game.party[PLEB_ROLE_PAL].max_hp <=
                game.party[PLEB_ROLE_ODDBALL].max_hp ||
            game.party[PLEB_ROLE_PAL].max_hp <=
                game.party[PLEB_ROLE_INVENTOR].max_hp ||
            game_member_stat(
                &game, PLEB_ROLE_PAL, PLEB_STAT_DEFENSE) <=
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_DEFENSE) ||
            game_member_stat(
                &game, PLEB_ROLE_PAL, PLEB_STAT_NERVE) <=
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_NERVE) ||
            game.party[PLEB_ROLE_ODDBALL].max_pp <=
                game.party[PLEB_ROLE_KID].max_pp ||
            game.party[PLEB_ROLE_ODDBALL].max_pp <=
                game.party[PLEB_ROLE_INVENTOR].max_pp ||
            game_member_stat(
                &game, PLEB_ROLE_ODDBALL, PLEB_STAT_SPEED) <=
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_SPEED) ||
            game_member_stat(
                &game, PLEB_ROLE_ODDBALL, PLEB_STAT_INTELLECT) <=
                game_member_stat(
                    &game, PLEB_ROLE_INVENTOR,
                    PLEB_STAT_INTELLECT) ||
            game_member_stat(
                &game, PLEB_ROLE_INVENTOR,
                PLEB_STAT_RESISTANCE) <=
                game_member_stat(
                    &game, PLEB_ROLE_PAL,
                    PLEB_STAT_RESISTANCE) ||
            (level == PLEB_MAX_LEVEL &&
             game_member_stat(
                 &game, PLEB_ROLE_KID, PLEB_STAT_OFFENSE) <=
                 game_member_stat(
                     &game, PLEB_ROLE_PAL,
                     PLEB_STAT_OFFENSE)))
            return pb_fail_test(
                error, error_size,
                "authored party identity anchors drifted");
        result.identity_samples++;
    }
    if (pleb_item(cap_index)->eligible_members !=
            ((UINT32_C(1) << PLEB_ROLE_ODDBALL) |
             (UINT32_C(1) << PLEB_ROLE_INVENTOR)) ||
        pleb_item(crown_index)->eligible_members !=
            PLEB_PARTY_MASK)
        return pb_fail_test(
            error, error_size,
            "equipment eligibility lost its party tradeoff");
    result.identity_samples += 2;
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        power = pleb_psi(index);
        if (!power || power->owner < 0 ||
            power->owner >= PLEB_PARTY_COUNT)
            return pb_fail_test(
                error, error_size,
                "balance ability owner is invalid");
        ability_counts[power->owner]++;
        if ((power->contexts & PLEB_POWER_FIELD_USE) != UINT32_C(0))
            field_effects[power->owner] |=
                UINT32_C(1) << (unsigned int)power->effect;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if (ability_counts[index] != 8 ||
            field_effects[index] != expected_field_effects[index])
            return pb_fail_test(
                error, error_size,
                "member ability access or field utility drifted");
        result.identity_samples++;
        result.hash = pb_replay_hash_step(
            result.hash, field_effects[index]);
    }
    if (!strstr(
            pleb_member(PLEB_ROLE_KID)->field_trait,
            "Balanced offense") ||
        !pleb_member(PLEB_ROLE_PAL)->field_trait[0] ||
        !pleb_member(PLEB_ROLE_ODDBALL)->field_trait[0] ||
        !pleb_member(PLEB_ROLE_INVENTOR)->field_trait[0])
        return pb_fail_test(
            error, error_size,
            "public party-trait explanation is stale");
    result.coverage_mask |=
        GAME_REPLAY_BALANCE_IDENTITY |
        GAME_REPLAY_BALANCE_UI;

    for (index = 0;
         index < PLEB_ROLE_TECHNIQUE_COUNT; ++index) {
        technique = pleb_role_technique(index);
        if (!balance_role_boundary(
                technique, &result.hash,
                error, error_size))
            return false;
        result.role_mask |=
            UINT32_C(1) << (unsigned int)index;
        result.role_samples++;
    }
    result.coverage_mask |= GAME_REPLAY_BALANCE_ROLE;

    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if (!prepare_balance_battle(
                &game, 3, 9, 4, 4))
            return pb_fail_test(
                error, error_size,
                "zero-PP fallback setup failed");
        game.party[index].pp = 0;
        if (pb_choose_auto_command(&game, index) !=
                PLEB_COMMAND_ROLE ||
            !game_role_technique_usable(
                &game,
                game.selected_role_technique[index]))
            return pb_fail_test(
                error, error_size,
                "zero-PP fallback lost a legal role action");
        result.resource_samples++;
        result.hash = pb_replay_hash_step(
            result.hash,
            (uint32_t)game.selected_role_technique[index]);
    }
    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "PP reserve setup failed");
    game.party[PLEB_ROLE_KID].pp = 9;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_PSI ||
        game.selected_psi[PLEB_ROLE_KID] !=
            pleb_psi_for_member(PLEB_ROLE_KID, 0))
        return pb_fail_test(
            error, error_size,
            "Auto failed the exact four-PP reserve boundary");
    result.resource_samples++;
    game.party[PLEB_ROLE_KID].pp = 8;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_ROLE)
        return pb_fail_test(
            error, error_size,
            "Auto crossed the non-emergency PP reserve");
    result.resource_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "emergency PSI setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_PAL);
    game.party[PLEB_ROLE_KID].hp = 5;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.party[PLEB_ROLE_PAL].pp = 4;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_PSI ||
        pleb_psi(
            game.selected_psi[PLEB_ROLE_PAL])->effect !=
                PLEB_PSI_HEAL ||
        game_battle_command(
            &game, PLEB_COMMAND_PSI) != GAME_EVENT_PSI ||
        game.party[PLEB_ROLE_KID].target_hp <= 0 ||
        game.party[PLEB_ROLE_PAL].pp != 0)
        return pb_fail_test(
            error, error_size,
            "emergency PSI did not cross the reserve to rescue MORTAL");
    result.resource_samples++;
    result.rescue_samples++;
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "paid/free resource comparison setup failed");
    enemy = pleb_enemy(game.enemies[0].kind);
    hero = pleb_item(hero_index);
    bread = pleb_item(bread_index);
    power = pleb_psi(
        pleb_psi_for_member(PLEB_ROLE_KID, 0));
    technique = pleb_role_technique(
        pleb_role_technique_for_member(
            PLEB_ROLE_KID, 0));
    if (!enemy || !hero || !bread || !power || !technique ||
        power->power +
            game_member_stat(
                &game, PLEB_ROLE_KID,
                PLEB_STAT_INTELLECT) / 2 <=
            pb_maximum_int(
                1, technique->power +
                game_member_stat(
                    &game, PLEB_ROLE_KID,
                    PLEB_STAT_OFFENSE) / 2 -
                enemy->defense / 2))
        return pb_fail_test(
            error, error_size,
            "Pip's paid offense lost its zero-PP tradeoff");
    result.resource_samples++;
    power = pleb_psi(
        pleb_psi_for_member(PLEB_ROLE_PAL, 0));
    technique = pleb_role_technique(
        pleb_role_technique_for_member(
            PLEB_ROLE_PAL, 0));
    if (!power || !technique ||
        hero->heal_hp <=
            power->power +
            game_member_stat(
                &game, PLEB_ROLE_PAL,
                PLEB_STAT_INTELLECT) / 2 ||
        power->power +
            game_member_stat(
                &game, PLEB_ROLE_PAL,
                PLEB_STAT_INTELLECT) / 2 <= bread->heal_hp ||
        power->power +
            game_member_stat(
                &game, PLEB_ROLE_PAL,
                PLEB_STAT_INTELLECT) / 2 <=
            technique->power +
            game_member_stat(
                &game, PLEB_ROLE_PAL,
                PLEB_STAT_VITALITY) / 2)
        return pb_fail_test(
            error, error_size,
            "healing good, PSI, and role bands collapsed");
    result.resource_samples++;
    power = pleb_psi(
        pleb_psi_for_member(PLEB_ROLE_ODDBALL, 0));
    technique = pleb_role_technique(
        pleb_role_technique_for_member(
            PLEB_ROLE_ODDBALL, 0));
    if (!power || !technique ||
        power->power +
            game_member_stat(
                &game, PLEB_ROLE_ODDBALL,
                PLEB_STAT_INTELLECT) / 2 <=
            technique->power +
            game_member_stat(
                &game, PLEB_ROLE_ODDBALL,
                PLEB_STAT_INTELLECT) / 4)
        return pb_fail_test(
            error, error_size,
            "Dot's paid Mood pressure lost its zero-PP tradeoff");
    result.resource_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_RESOURCE;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !pb_inventory_add(
            &game, PLEB_ROLE_KID, hero_index, 1))
        return pb_fail_test(
            error, error_size,
            "emergency good setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_KID);
    game.party[PLEB_ROLE_PAL].hp = 5;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_ITEM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game.selected_item != hero_index ||
        pb_use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].target_hp != 40 ||
        game.party[PLEB_ROLE_PAL].hp != 5 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, hero_index) != 0)
        return pb_fail_test(
            error, error_size,
            "emergency good failed to rescue rolling HP exactly once");
    game_update(&game);
    game_update(&game);
    if (game.party[PLEB_ROLE_PAL].hp != 6)
        return pb_fail_test(
            error, error_size,
            "rescued displayed HP did not resume rolling upward");
    result.goods_samples++;
    result.rescue_samples++;
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !pb_inventory_add(
            &game, PLEB_ROLE_INVENTOR,
            juice_index, 1))
        return pb_fail_test(
            error, error_size,
            "PP good setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_INVENTOR);
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.selected_item = juice_index;
    game.party[PLEB_ROLE_INVENTOR].pp = 0;
    if (pb_use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_INVENTOR].pp != 18 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_INVENTOR,
            juice_index) != 0)
        return pb_fail_test(
            error, error_size,
            "PP recovery good lost its exact consumable effect");
    result.goods_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !pb_inventory_add(
            &game, PLEB_ROLE_PAL, socks_index, 1))
        return pb_fail_test(
            error, error_size,
            "condition good setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_PAL);
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = socks_index;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_NAUSEOUS;
    if (pb_use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_NONE ||
        game_inventory_quantity(
            &game, PLEB_ROLE_PAL, socks_index) != 0)
        return pb_fail_test(
            error, error_size,
            "condition good failed its cure/consume tradeoff");
    result.goods_samples++;
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !pb_inventory_add(
            &game, PLEB_ROLE_ODDBALL, bread_index, 1))
        return pb_fail_test(
            error, error_size,
            "small recovery good setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_ODDBALL);
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = bread_index;
    game.party[PLEB_ROLE_ODDBALL].target_hp =
        game.party[PLEB_ROLE_ODDBALL].max_hp - 40;
    if (pb_use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_ODDBALL].target_hp !=
            game.party[PLEB_ROLE_ODDBALL].max_hp - 12)
        return pb_fail_test(
            error, error_size,
            "small recovery good lost its lower healing band");
    result.goods_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_GOODS;

    if (!prepare_balance_battle(
            &game, 3, 5, 2, 2))
        return pb_fail_test(
            error, error_size,
            "condition rescue setup failed");
    game.party[PLEB_ROLE_KID].hp = 8;
    game.party[PLEB_ROLE_KID].target_hp = 2;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NAUSEOUS;
    pb_finish_battle_round(&game);
    if (game_member_vital_state(
            &game, PLEB_ROLE_KID) != PLEB_VITAL_MORTAL)
        return pb_fail_test(
            error, error_size,
            "round condition failed to expose a rescue window");
    game.selected_party = PLEB_ROLE_KID;
    game.selected_role_technique[PLEB_ROLE_PAL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_PAL, 0);
    if (pb_apply_role_command(
            &game, PLEB_ROLE_PAL, 0) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp <= 0 ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NAUSEOUS)
        return pb_fail_test(
            error, error_size,
            "Cover failed to stabilize condition-driven MORTAL");
    result.rescue_samples++;
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 9, 4, 4))
        return pb_fail_test(
            error, error_size,
            "rolling failure/revival setup failed");
    game.party[PLEB_ROLE_KID].hp = 3;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    for (index = 0; index < 6; ++index)
        game_update(&game);
    if (game_member_vital_state(
            &game, PLEB_ROLE_KID) !=
                PLEB_VITAL_UNCONSCIOUS)
        return pb_fail_test(
            error, error_size,
            "unrescued rolling HP did not reach unconsciousness");
    result.rescue_samples++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_role_technique[PLEB_ROLE_PAL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_PAL, 2);
    if (pb_apply_role_command(
            &game, PLEB_ROLE_PAL, 0) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].hp != 1 ||
        game.party[PLEB_ROLE_KID].target_hp <= 1 ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE)
        return pb_fail_test(
            error, error_size,
            "Last Stand failed after the rescue window closed");
    result.rescue_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_RESCUE;
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &forceful, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "Mood reward comparison setup failed");
    peaceful = forceful;
    if (!settle_balance_battle(&forceful, false) ||
        !settle_balance_battle(&peaceful, true) ||
        forceful.cash != peaceful.cash ||
        forceful.last_battle_outcome !=
            PLEB_BATTLE_OUTCOME_VICTORY ||
        peaceful.last_battle_outcome !=
            PLEB_BATTLE_OUTCOME_SURRENDER ||
        strstr(peaceful.message, "+1 Bond") == NULL ||
        strstr(peaceful.message, "cap 10") == NULL)
        return pb_fail_test(
            error, error_size,
            "HP and Mood rewards lost their explicit policy");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (forceful.party[index].xp !=
                peaceful.party[index].xp ||
            forceful.party[index].bond != 0 ||
            peaceful.party[index].bond != 1)
            return pb_fail_test(
                error, error_size,
                "surrender changed XP or missed its Bond reward");
    result.mood_samples += 2;
    result.bond_samples++;
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&forceful));
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&peaceful));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "ordinary Mood threshold setup failed");
    pb_balance_set_actor(&game, PLEB_ROLE_KID);
    enemy = pleb_enemy(game.enemies[0].kind);
    if (!enemy)
        return pb_fail_test(
            error, error_size,
            "ordinary Mood enemy is unavailable");
    game.enemies[0].mood =
        enemy->surrender_threshold + 12;
    if (game_battle_command(
            &game, PLEB_COMMAND_TALK) !=
                GAME_EVENT_DIALOGUE ||
        game.enemies[0].condition !=
            PLEB_ENEMY_SURRENDERED)
        return pb_fail_test(
            error, error_size,
            "Talk lost its visible surrender threshold");
    result.mood_samples++;

    if (!prepare_balance_battle(
            &game, 5, PLEB_MAX_LEVEL, 10, 5))
        return pb_fail_test(
            error, error_size,
            "boss Mood policy setup failed");
    game.active_member = PLEB_ROLE_ODDBALL;
    power = pleb_psi(
        pb_replay_psi_with_effect(
            PLEB_ROLE_ODDBALL, PLEB_PSI_MOOD));
    if (!power)
        return pb_fail_test(
            error, error_size,
            "boss Mood PSI fixture is unavailable");
    {
        int before_mood = game.enemies[0].mood;
        psi_application_result application =
            pb_apply_psi_detailed(
                &game, power, PLEB_ROLE_ODDBALL, 0, 0);
        if (application.immune != 1 ||
            application.affected != 0 ||
            game.enemies[0].mood != before_mood)
            return pb_fail_test(
                error, error_size,
                "boss authored Mood immunity drifted");
    }
    result.mood_samples++;
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    pb_balance_set_actor(&game, PLEB_ROLE_KID);
    enemy = pleb_enemy(game.enemies[0].kind);
    game.enemies[0].mood =
        enemy->surrender_threshold + 12;
    if (game_battle_command(
            &game, PLEB_COMMAND_TALK) !=
                GAME_EVENT_DIALOGUE ||
        game.enemies[0].condition !=
            PLEB_ENEMY_SURRENDERED)
        return pb_fail_test(
            error, error_size,
            "boss non-PSI de-escalation policy drifted");
    result.mood_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_MOOD;

    if (!prepare_balance_battle(
            &game, 0, 5, 0, 0))
        return pb_fail_test(
            error, error_size,
            "Inspired interaction setup failed");
    {
        int accuracy = game_member_accuracy(
            &game, PLEB_ROLE_KID);
        int evasion = game_member_evasion(
            &game, PLEB_ROLE_KID);
        int resistance = game_member_resistance(
            &game, PLEB_ROLE_KID);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_INSPIRED;
        if (game_member_accuracy(
                &game, PLEB_ROLE_KID) != accuracy + 5 ||
            game_member_evasion(
                &game, PLEB_ROLE_KID) != evasion + 5 ||
            game_member_resistance(
                &game, PLEB_ROLE_KID) != resistance + 10)
            return pb_fail_test(
                error, error_size,
                "Inspired lost its offense/defense tradeoff");
    }
    pb_balance_set_actor(&game, PLEB_ROLE_KID);
    game.selected_role_technique[PLEB_ROLE_KID] =
        pleb_role_technique_for_member(
            PLEB_ROLE_KID, 0);
    if (game_battle_command(
            &game, PLEB_COMMAND_ROLE) ==
                GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE)
        return pb_fail_test(
            error, error_size,
            "Inspired did not expire after a role action");
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 9, 4, 4))
        return pb_fail_test(
            error, error_size,
            "Bright Spell interaction setup failed");
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NAUSEOUS;
    game.selected_role_technique[PLEB_ROLE_ODDBALL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_ODDBALL, 2);
    if (pb_apply_role_command(
            &game, PLEB_ROLE_ODDBALL, 0) !=
                GAME_EVENT_STATUS ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NAUSEOUS ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_INSPIRED ||
        game.party[PLEB_ROLE_INVENTOR].condition !=
            PLEB_CONDITION_INSPIRED)
        return pb_fail_test(
            error, error_size,
            "Bright Spell overwrote harm or missed clean allies");
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 5, 3, 2))
        return pb_fail_test(
            error, error_size,
            "condition Auto setup failed");
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_PSI ||
        pleb_psi(
            game.selected_psi[PLEB_ROLE_PAL])->effect !=
                PLEB_PSI_CURE)
        return pb_fail_test(
            error, error_size,
            "Auto missed affordable condition counterplay");
    game.party[PLEB_ROLE_PAL].pp = 0;
    if (pb_choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_ROLE)
        return pb_fail_test(
            error, error_size,
            "condition pressure left no zero-PP action");
    result.condition_samples++;

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "hazard/equipment balance setup failed");
    game.party[PLEB_ROLE_KID].body = raincoat_index;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NONE;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_NONE;
    if (pb_apply_field_hazard(
            &game, pleb_hazard_for_tile('!')) ==
                GAME_EVENT_NONE ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_CHILLED ||
        game.party[PLEB_ROLE_PAL].target_hp >=
            game.party[PLEB_ROLE_PAL].max_hp)
        return pb_fail_test(
            error, error_size,
            "equipment failed its field condition tradeoff");
    result.condition_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_CONDITION;
    result.hash = pb_replay_hash_step(
        result.hash, balance_state_hash(&game));

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR) ||
        !pb_interact_object_for_test(
            &game, pleb_object_index("dog_walker")) ||
        game.party[PLEB_ROLE_KID].bond != 2 ||
        strstr(game.message, "Bond +2") == NULL ||
        strstr(game.message, "/10 cap") == NULL)
        return pb_fail_test(
            error, error_size,
            "character arc did not expose its bounded Bond gain");
    result.bond_samples++;

    for (index = 0; index < 3; ++index) {
        int member;
        if (!run_balance_route(&game, index))
            return pb_fail_test(
                error, error_size,
                "authored Bond route did not reach the ending");
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            if (game.party[member].bond !=
                    expected_route_bonds[index][member])
                return pb_fail_test(
                    error, error_size,
                    "authored play style missed its Bond band");
            result.bond_samples++;
            result.hash = pb_replay_hash_step(
                result.hash,
                (uint32_t)game.party[member].bond);
        }
        result.route_mask |=
            UINT32_C(1) << (unsigned int)index;
        result.route_samples++;
        result.hash = pb_replay_hash_step(
            result.hash, balance_state_hash(&game));
    }

    if (!prepare_balance_battle(
            &game, 0, 1, 10, 0) ||
        !settle_balance_battle(&game, true) ||
        strstr(game.message, "0 below cap 10") == NULL)
        return pb_fail_test(
            error, error_size,
            "Bond cap feedback setup failed");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if (game.party[index].bond != 10)
            return pb_fail_test(
                error, error_size,
                "peaceful reward exceeded the Bond cap");
        result.bond_samples++;
    }

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "Bond effect setup failed");
    pb_configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    {
        int speed = game_member_speed(
            &game, PLEB_ROLE_KID);
        int accuracy = game_member_accuracy(
            &game, PLEB_ROLE_KID);
        int evasion = game_member_evasion(
            &game, PLEB_ROLE_KID);
        int resistance = game_member_resistance(
            &game, PLEB_ROLE_KID);
        int critical = game_member_critical_chance(
            &game, PLEB_ROLE_KID, 0);
        int psi_bonus = pb_psi_technique_bonus(
            &game, PLEB_ROLE_KID, 0);
        game.party[PLEB_ROLE_KID].bond = 10;
        if (game_member_speed(
                &game, PLEB_ROLE_KID) != speed + 5 ||
            game_member_accuracy(
                &game, PLEB_ROLE_KID) != accuracy + 5 ||
            game_member_evasion(
                &game, PLEB_ROLE_KID) != evasion + 5 ||
            game_member_resistance(
                &game, PLEB_ROLE_KID) != resistance + 10 ||
            game_member_critical_chance(
                &game, PLEB_ROLE_KID, 0) != critical + 10 ||
            pb_psi_technique_bonus(
                &game, PLEB_ROLE_KID, 0) != psi_bonus + 5)
            return pb_fail_test(
                error, error_size,
                "Bond lost a documented derived-stat effect");
    }
    result.bond_samples += 6;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return pb_fail_test(
            error, error_size,
            "Bond Talk-range setup failed");
    enemy = pleb_enemy(game.enemies[0].kind);
    game.enemies[0].mood =
        enemy->surrender_threshold + 22;
    if (pb_auto_surrender_target(
            &game, PLEB_ROLE_KID) >= 0)
        return pb_fail_test(
            error, error_size,
            "zero Bond reached the high-Bond Talk range");
    game.party[PLEB_ROLE_KID].bond = 10;
    if (pb_auto_surrender_target(
            &game, PLEB_ROLE_KID) != 0)
        return pb_fail_test(
            error, error_size,
            "high Bond failed to extend Talk range");
    result.bond_samples++;

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "Bond repair setup failed");
    pb_configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, 1, 0, 0);
    index = pb_repair_intellect(&game);
    game.party[PLEB_ROLE_INVENTOR].bond = 10;
    if (pb_repair_intellect(&game) != index + 10)
        return pb_fail_test(
            error, error_size,
            "Bond lost its repair-progress effect");
    result.bond_samples++;

    game_init(&game);
    game.story_stage = 4;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int tier_three =
            pleb_role_technique_for_member(index, 2);
        pb_configure_progression_member(
            &game, index, 9, 0, 3);
        if (game_role_technique_unlocked(
                &game, tier_three))
            return pb_fail_test(
                error, error_size,
                "tier-three role unlocked below its Bond band");
        game.party[index].bond = 4;
        if (!game_role_technique_unlocked(
                &game, tier_three))
            return pb_fail_test(
                error, error_size,
                "tier-three role missed its natural Bond band");
        result.bond_samples++;
    }
    result.coverage_mask |=
        GAME_REPLAY_BALANCE_BOND |
        GAME_REPLAY_BALANCE_ROUTE;

    result.hash = pb_replay_hash_step(
        result.hash, PLEB_CONTENT_CRC);
    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.role_mask);
    result.hash = pb_replay_hash_step(
        result.hash, result.route_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.identity_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.resource_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.goods_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.rescue_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.mood_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.condition_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.role_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.bond_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.route_samples);
    if (result.coverage_mask != GAME_REPLAY_BALANCE_ALL ||
        result.role_mask !=
            (UINT32_C(1) << PLEB_ROLE_TECHNIQUE_COUNT) -
                UINT32_C(1) ||
        result.route_mask != UINT32_C(7) ||
        result.identity_samples != 34 ||
        result.resource_samples != 10 ||
        result.goods_samples != 4 ||
        result.rescue_samples != 5 ||
        result.mood_samples != 5 ||
        result.condition_samples != 6 ||
        result.role_samples != PLEB_ROLE_TECHNIQUE_COUNT ||
        result.bond_samples != 30 ||
        result.route_samples != 3 ||
        result.hash != GAME_EXPECTED_BALANCE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "balance replay mismatch mask=%08" PRIx32
                " roles=%08" PRIx32 " routes=%08" PRIx32
                " identity=%d resources=%d goods=%d rescues=%d "
                "mood=%d conditions=%d role-samples=%d bonds=%d "
                "route-samples=%d hash=%08" PRIx32,
                result.coverage_mask, result.role_mask,
                result.route_mask, result.identity_samples,
                result.resource_samples, result.goods_samples,
                result.rescue_samples, result.mood_samples,
                result.condition_samples, result.role_samples,
                result.bond_samples, result.route_samples,
                result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
