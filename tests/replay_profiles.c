#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static const uint32_t CAMPAIGN_PROFILE_SEEDS[
    PLEB_CAMPAIGN_PROFILE_COUNT] = {
        UINT32_C(0x504c4201),
        UINT32_C(0x504c4202),
        UINT32_C(0x504c4203),
        UINT32_C(0x504c4204)
};

const char *game_campaign_profile_name(pleb_campaign_profile profile)
{
    switch (profile) {
    case PLEB_CAMPAIGN_PROFILE_ORDINARY:
        return "ordinary";
    case PLEB_CAMPAIGN_PROFILE_LOW_LEVEL:
        return "low_level";
    case PLEB_CAMPAIGN_PROFILE_COMPLETIONIST:
        return "completionist";
    case PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY:
        return "condition_heavy";
    default:
        return "invalid";
    }
}

static void campaign_profile_record_encounter(
    pleb_campaign_profile_metrics *metrics,
    pleb_encounter_advantage advantage)
{
    if (!metrics) return;
    metrics->encounters++;
    if (advantage == PLEB_ADVANTAGE_PARTY)
        metrics->party_openings++;
    else if (advantage == PLEB_ADVANTAGE_ENEMY)
        metrics->enemy_ambushes++;
    else
        metrics->normal_approaches++;
}

static bool campaign_profile_prefers_peace(
    pleb_campaign_profile profile, int encounter)
{
    if (profile == PLEB_CAMPAIGN_PROFILE_LOW_LEVEL)
        return true;
    if (profile == PLEB_CAMPAIGN_PROFILE_COMPLETIONIST)
        return encounter % 4 == 3;
    if (profile == PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY)
        return encounter % 2 == 1;
    return encounter % 3 == 1;
}

static bool settle_campaign_profile_battle(
    game_state *game, pleb_campaign_profile profile,
    pleb_campaign_profile_metrics *metrics)
{
    bool peaceful;
    game_event event;
    int enemy;
    if (!game || !metrics || game->mode != GAME_MODE_ENCOUNTER)
        return false;
    peaceful = campaign_profile_prefers_peace(
        profile, metrics->encounters);
    campaign_profile_record_encounter(
        metrics, game->encounter_advantage);
    for (enemy = 0; enemy < game->enemy_count; ++enemy) {
        if (peaceful) {
            game->enemies[enemy].mood = 0;
            game->enemies[enemy].condition =
                PLEB_ENEMY_SURRENDERED;
        } else {
            game->enemies[enemy].hp = 0;
            game->enemies[enemy].condition =
                PLEB_ENEMY_NORMAL;
        }
    }
    event = pb_complete_battle(game);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        game->mode == GAME_MODE_ENCOUNTER)
        return false;
    if (game->last_battle_outcome ==
            PLEB_BATTLE_OUTCOME_SURRENDER)
        metrics->surrenders++;
    else if (game->last_battle_outcome ==
             PLEB_BATTLE_OUTCOME_VICTORY)
        metrics->forceful_victories++;
    else
        return false;
    return true;
}

static bool campaign_profile_inventory_probe(
    const game_state *game, pleb_campaign_profile_metrics *metrics)
{
    game_state probe;
    int source_quantity;
    int item;
    if (!game || !metrics) return false;
    probe = *game;
    (void)memset(
        probe.personal_inventory[PLEB_ROLE_PAL], 0,
        sizeof probe.personal_inventory[PLEB_ROLE_PAL]);
    (void)memset(
        probe.item_age[PLEB_ROLE_PAL], 0,
        sizeof probe.item_age[PLEB_ROLE_PAL]);
    (void)memset(
        probe.repair_progress[PLEB_ROLE_PAL], 0,
        sizeof probe.repair_progress[PLEB_ROLE_PAL]);
    if (game_inventory_quantity(
            &probe, PLEB_ROLE_KID, 0) <= 0 &&
        !pb_inventory_add(&probe, PLEB_ROLE_KID, 0, 1))
        return false;
    for (item = 1;
         item <= PLEB_PERSONAL_INVENTORY_SLOTS;
         ++item)
        if (!pb_inventory_add(&probe, PLEB_ROLE_PAL, item, 1))
            return false;
    source_quantity = game_inventory_quantity(
        &probe, PLEB_ROLE_KID, 0);
    probe.mode = GAME_MODE_INVENTORY;
    probe.return_mode = GAME_MODE_WORLD;
    probe.inventory_owner = PLEB_ROLE_KID;
    probe.inventory_target = PLEB_ROLE_PAL;
    probe.selected_party = PLEB_ROLE_KID;
    probe.selected_item = 0;
    if (game_inventory_select_verb(
            &probe, PLEB_INVENTORY_GIVE) !=
                GAME_EVENT_CONFIRM ||
        game_action(&probe) != GAME_EVENT_ERROR ||
        game_inventory_quantity(
            &probe, PLEB_ROLE_KID, 0) != source_quantity ||
        game_inventory_quantity(
            &probe, PLEB_ROLE_PAL, 0) != 0)
        return false;
    metrics->inventory_rejections++;
    return true;
}

static int campaign_profile_condition_changes(
    const game_state *game,
    const pleb_condition previous[PLEB_PARTY_COUNT],
    bool cures)
{
    int changes = 0;
    int member;
    if (!game || !previous) return 0;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        pleb_condition current;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) ==
                UINT32_C(0))
            continue;
        current = game->party[member].condition;
        if (cures) {
            if (previous[member] != PLEB_CONDITION_NONE &&
                current == PLEB_CONDITION_NONE)
                changes++;
        } else if (current != PLEB_CONDITION_NONE &&
                   current != previous[member]) {
            changes++;
        }
    }
    return changes;
}

static void campaign_profile_copy_conditions(
    const game_state *game,
    pleb_condition conditions[PLEB_PARTY_COUNT])
{
    int member;
    if (!game || !conditions) return;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        conditions[member] = game->party[member].condition;
}

static bool campaign_profile_condition_probe(
    game_state *game, pleb_campaign_profile_metrics *metrics)
{
    pleb_condition previous[PLEB_PARTY_COUNT];
    const pleb_hazard_def *chill = pleb_hazard_for_tile('!');
    const pleb_hazard_def *dizzy = pleb_hazard_for_tile('?');
    const pleb_hazard_def *cure = pleb_hazard_for_tile('+');
    int socks = pleb_item_index("smelling_socks");
    int quantity;
    if (!game || !metrics || !chill || !dizzy || !cure ||
        socks < 0)
        return false;
    campaign_profile_copy_conditions(game, previous);
    if (pb_apply_field_hazard(game, chill) == GAME_EVENT_NONE)
        return false;
    metrics->conditions_applied +=
        campaign_profile_condition_changes(
            game, previous, false);
    campaign_profile_copy_conditions(game, previous);
    if (pb_apply_field_hazard(game, dizzy) == GAME_EVENT_NONE)
        return false;
    metrics->conditions_applied +=
        campaign_profile_condition_changes(
            game, previous, false);

    if (!pb_inventory_add(game, PLEB_ROLE_KID, socks, 1))
        return false;
    quantity = game_inventory_quantity(
        game, PLEB_ROLE_KID, socks);
    campaign_profile_copy_conditions(game, previous);
    game->inventory_owner = PLEB_ROLE_KID;
    game->selected_party = PLEB_ROLE_KID;
    game->selected_item = socks;
    if (pb_use_inventory_item(game, false) != GAME_EVENT_HEAL ||
        game_inventory_quantity(
            game, PLEB_ROLE_KID, socks) != quantity - 1)
        return false;
    metrics->goods_used++;
    metrics->conditions_cured +=
        campaign_profile_condition_changes(
            game, previous, true);

    campaign_profile_copy_conditions(game, previous);
    if (pb_apply_field_hazard(game, cure) == GAME_EVENT_NONE)
        return false;
    metrics->conditions_cured +=
        campaign_profile_condition_changes(
            game, previous, true);
    return true;
}

static bool campaign_profile_probe_battle(
    game_state *game, pleb_campaign_profile profile,
    pleb_campaign_profile_metrics *metrics,
    pleb_encounter_advantage advantage, bool use_resources)
{
    int power;
    int pp_before;
    int hero = pleb_item_index("hero_sandwich");
    int quantity;
    if (!game || !metrics || hero < 0 ||
        game_begin_group_with_advantage(
            game, 0, -1, advantage) !=
                GAME_EVENT_ENCOUNTER)
        return false;
    if (use_resources) {
        power = pleb_psi_for_member(PLEB_ROLE_KID, 0);
        pb_balance_set_actor(game, PLEB_ROLE_KID);
        game->selected_psi[PLEB_ROLE_KID] = power;
        pp_before = game->party[PLEB_ROLE_KID].pp;
        if (power < 0 ||
            game_battle_command(
                game, PLEB_COMMAND_PSI) != GAME_EVENT_PSI ||
            game->party[PLEB_ROLE_KID].pp >= pp_before)
            return false;
        metrics->pp_spent +=
            pp_before - game->party[PLEB_ROLE_KID].pp;

        pb_balance_set_actor(game, PLEB_ROLE_KID);
        if (!pb_inventory_add(
                game, PLEB_ROLE_KID, hero, 1))
            return false;
        quantity = game_inventory_quantity(
            game, PLEB_ROLE_KID, hero);
        game->party[PLEB_ROLE_PAL].hp = 5;
        game->party[PLEB_ROLE_PAL].target_hp = 0;
        game->selected_party = PLEB_ROLE_PAL;
        game->selected_item = hero;
        if (game_member_vital_state(
                game, PLEB_ROLE_PAL) !=
                    PLEB_VITAL_MORTAL ||
            pb_use_inventory_item(game, true) !=
                GAME_EVENT_HEAL ||
            game->party[PLEB_ROLE_PAL].target_hp <= 0 ||
            game_inventory_quantity(
                game, PLEB_ROLE_KID, hero) != quantity - 1)
            return false;
        metrics->goods_used++;
        metrics->rolling_rescues++;
    }
    return settle_campaign_profile_battle(
        game, profile, metrics);
}

static int campaign_profile_arc_limit(
    pleb_campaign_profile profile)
{
    if (profile == PLEB_CAMPAIGN_PROFILE_ORDINARY)
        return 6;
    if (profile == PLEB_CAMPAIGN_PROFILE_COMPLETIONIST)
        return 20;
    if (profile == PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY)
        return 2;
    return 0;
}

static bool campaign_profile_complete_arcs(
    game_state *game, pleb_campaign_profile profile,
    pleb_campaign_profile_metrics *metrics)
{
    int limit = campaign_profile_arc_limit(profile);
    size_t object_index;
    if (!game || !metrics) return false;
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT &&
         metrics->optional_stories < limit;
         ++object_index) {
        const pleb_object_def *object =
            &PLEB_OBJECTS[object_index];
        if (object->script != PLEB_SCRIPT_ARC) continue;
        if (!pb_interact_object_for_test(
                game, (int)object_index) ||
            !pb_story_flag_is_set(game, object->flag))
            return false;
        metrics->optional_stories++;
    }
    return metrics->optional_stories == limit;
}

static bool campaign_profile_complete_available_bosses(
    game_state *game, pleb_campaign_profile profile,
    pleb_campaign_profile_metrics *metrics)
{
    size_t object_index;
    int return_area;
    int return_x;
    int return_y;
    if (!game || !metrics ||
        profile != PLEB_CAMPAIGN_PROFILE_COMPLETIONIST)
        return game && metrics;
    return_area = game->area;
    return_x = game->player_x;
    return_y = game->player_y;
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT; ++object_index) {
        const pleb_object_def *object =
            &PLEB_OBJECTS[object_index];
        if (object->script != PLEB_SCRIPT_BOSS ||
            strcmp(object->id, "mall_cop") == 0 ||
            strcmp(object->id, "moon_principal") == 0 ||
            object->required_stage > game->story_stage ||
            pb_object_already_done(game, object))
            continue;
        if (!pb_interact_object_for_test(
                game, (int)object_index) ||
            game->mode != GAME_MODE_ENCOUNTER ||
            !settle_campaign_profile_battle(
                game, profile, metrics) ||
            !pb_story_flag_is_set(game, object->flag))
            return false;
        metrics->optional_bosses++;
    }
    return pb_relocate_party(
        game, return_area, return_x, return_y);
}

static bool settle_campaign_profile_event(
    game_state *game, pleb_campaign_profile profile,
    pleb_campaign_profile_metrics *metrics,
    bool *defeat_injected)
{
    int guard = 0;
    if (!game || !metrics || !defeat_injected)
        return false;
    while (game->campaign_program >= 0 && guard++ < 1024) {
        if (game->mode == GAME_MODE_DIALOGUE ||
            game->mode == GAME_MODE_CINEMATIC) {
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_CAMPAIGN) {
            if (game->campaign_wait_ticks > 0)
                game_update(game);
            else
                (void)game_action(game);
        } else if (game->mode == GAME_MODE_ENCOUNTER) {
            if (profile ==
                    PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY &&
                !*defeat_injected) {
                int member;
                uint32_t previous_defeats =
                    game->defeat_count;
                campaign_profile_record_encounter(
                    metrics, game->encounter_advantage);
                for (member = 0;
                     member < PLEB_PARTY_COUNT;
                     ++member)
                    if ((game->joined_mask &
                         (UINT32_C(1) <<
                          (unsigned int)member)) !=
                            UINT32_C(0)) {
                        game->party[member].hp = 0;
                        game->party[member].target_hp = 0;
                    }
                pb_recover_party(game);
                if (game->defeat_count !=
                        previous_defeats + UINT32_C(1) ||
                    game->last_battle_outcome !=
                        PLEB_BATTLE_OUTCOME_DEFEAT)
                    return false;
                metrics->defeats++;
                *defeat_injected = true;
            } else if (!settle_campaign_profile_battle(
                           game, profile, metrics)) {
                return false;
            }
        } else if (game->mode == GAME_MODE_ROLE) {
            (void)game_back(game);
        } else if (game->mode == GAME_MODE_INVENTORY &&
                   game->return_mode == GAME_MODE_CAMPAIGN) {
            game->inventory_verb = PLEB_INVENTORY_DROP;
            if (game_action(game) == GAME_EVENT_ERROR ||
                game_toggle_inventory(game) !=
                    GAME_EVENT_CANCEL)
                return false;
        } else {
            return false;
        }
    }
    return game->campaign_program == -1;
}

static uint32_t campaign_profile_state_hash(
    const game_state *game,
    const pleb_campaign_profile_metrics *metrics)
{
    uint32_t hash = UINT32_C(2166136261);
    int member;
    if (!game || !metrics) return 0u;
    hash = pb_replay_hash_step(hash, metrics->seed);
    hash = pb_replay_hash_step(hash, game->rng);
    hash = pb_replay_hash_step(hash, game->milestone_flags);
    hash = pb_replay_hash_step(
        hash, (uint32_t)game->story_stage);
    hash = pb_replay_hash_step(
        hash, (uint32_t)(game->story_flags & UINT64_C(0xffffffff)));
    hash = pb_replay_hash_step(
        hash, (uint32_t)(game->story_flags >> 32));
    hash = pb_replay_hash_step(
        hash, (uint32_t)(game->object_flags & UINT64_C(0xffffffff)));
    hash = pb_replay_hash_step(
        hash, (uint32_t)(game->object_flags >> 32));
    hash = pb_replay_hash_step(hash, game->defeat_count);
    hash = pb_replay_hash_step(hash, (uint32_t)game->cash);
    hash = pb_replay_hash_step(
        hash, (uint32_t)game->bank_balance);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        hash = pb_replay_hash_step(
            hash, (uint32_t)game->party[member].level);
        hash = pb_replay_hash_step(
            hash, (uint32_t)game->party[member].xp);
        hash = pb_replay_hash_step(
            hash, (uint32_t)game->party[member].bond);
        hash = pb_replay_hash_step(
            hash, (uint32_t)game->party[member].condition);
    }
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->encounters);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->normal_approaches);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->party_openings);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->enemy_ambushes);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->rolling_rescues);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->pp_spent);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->goods_used);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->surrenders);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->forceful_victories);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->inventory_rejections);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->defeats);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->level_gain);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->final_level_sum);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->optional_stories);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->optional_bosses);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->conditions_applied);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->conditions_cured);
    hash = pb_replay_hash_step(
        hash, (uint32_t)metrics->save_roundtrips);
    return hash;
}

static bool run_campaign_profile(
    pleb_campaign_profile profile, game_state *game,
    pleb_campaign_profile_metrics *metrics)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state restored;
    bool defeat_injected = false;
    int initial_levels[PLEB_PARTY_COUNT];
    int next;
    int member;
    int guard = 0;
    if (!game || !metrics ||
        profile < PLEB_CAMPAIGN_PROFILE_ORDINARY ||
        profile >= PLEB_CAMPAIGN_PROFILE_COUNT)
        return false;
    (void)memset(metrics, 0, sizeof *metrics);
    game_init(game);
    metrics->seed = CAMPAIGN_PROFILE_SEEDS[profile];
    game->rng = metrics->seed;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        initial_levels[member] = game->party[member].level;

    if (!pb_interact_object_for_test(
            game, pleb_object_index("beryl")) ||
        !campaign_profile_complete_arcs(
            game, profile, metrics) ||
        !campaign_profile_inventory_probe(game, metrics))
        return false;
    if (profile ==
            PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY &&
        !campaign_profile_condition_probe(game, metrics))
        return false;
    if (profile != PLEB_CAMPAIGN_PROFILE_LOW_LEVEL) {
        pleb_encounter_advantage advantage =
            profile == PLEB_CAMPAIGN_PROFILE_COMPLETIONIST ?
                PLEB_ADVANTAGE_PARTY :
            profile == PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY ?
                PLEB_ADVANTAGE_ENEMY :
                PLEB_ADVANTAGE_NORMAL;
        bool resources =
            profile == PLEB_CAMPAIGN_PROFILE_ORDINARY ||
            profile ==
                PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY;
        if (!campaign_profile_probe_battle(
                game, profile, metrics,
                advantage, resources))
            return false;
    }

    if (!pb_interact_object_for_test(
            game, pleb_object_index("mart_door")) ||
        game->area != 1 ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mart_exit")) ||
        game->area != 0 ||
        !pb_interact_object_for_test(
            game, pleb_object_index("voting_hydrant")) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mall_door")) ||
        game->area != 2 ||
        !pb_interact_object_for_test(
            game, pleb_object_index("mall_cop")) ||
        !settle_campaign_profile_battle(
            game, profile, metrics) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("moon_escalator")) ||
        game->area != 3 ||
        !pb_interact_object_for_test(
            game, pleb_object_index("moon_principal")) ||
        !settle_campaign_profile_battle(
            game, profile, metrics) ||
        !pb_interact_object_for_test(
            game, pleb_object_index("laundry_console")) ||
        !settle_campaign_profile_event(
            game, profile, metrics, &defeat_injected))
        return false;

    while (!game->campaign_complete && guard++ < 32) {
        if (!campaign_profile_complete_available_bosses(
                game, profile, metrics))
            return false;
        next = game_campaign_next_milestone(game);
        if (next < 0 ||
            (game->campaign_program < 0 &&
             !game_campaign_start(game, next)) ||
            !settle_campaign_profile_event(
                game, profile, metrics,
                &defeat_injected))
            return false;
    }
    if (!game->campaign_complete ||
        game->mode != GAME_MODE_COMPLETE ||
        game->milestone_flags !=
            pb_campaign_milestone_mask_all() ||
        (profile ==
             PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY &&
         !defeat_injected))
        return false;

    metrics->completed = 1;
    metrics->milestone_mask = game->milestone_flags;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        metrics->level_gain +=
            game->party[member].level -
            initial_levels[member];
        metrics->final_level_sum +=
            game->party[member].level;
    }
    if (!game_validate(game, NULL, 0u) ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(
            &restored, payload, sizeof payload) ||
        !game_validate(&restored, NULL, 0u) ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return false;
    *game = restored;
    metrics->save_roundtrips = 1;
    metrics->state_hash =
        campaign_profile_state_hash(game, metrics);
    return true;
}

static uint32_t campaign_profile_report_hash(
    const pleb_campaign_profile_report *report)
{
    uint32_t hash = UINT32_C(2166136261);
    int profile;
    if (!report) return 0u;
    hash = pb_replay_hash_step(hash, report->schema_version);
    hash = pb_replay_hash_step(hash, report->category_mask);
    hash = pb_replay_hash_step(hash, report->profile_mask);
    hash = pb_replay_hash_step(hash, PLEB_CONTENT_CRC);
    for (profile = 0;
         profile < PLEB_CAMPAIGN_PROFILE_COUNT;
         ++profile) {
        const pleb_campaign_profile_metrics *metrics =
            &report->profiles[profile];
        hash = pb_replay_hash_step(hash, metrics->seed);
        hash = pb_replay_hash_step(hash, metrics->state_hash);
        hash = pb_replay_hash_step(hash, metrics->milestone_mask);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->completed);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->encounters);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->normal_approaches);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->party_openings);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->enemy_ambushes);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->rolling_rescues);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->pp_spent);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->goods_used);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->surrenders);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->forceful_victories);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->inventory_rejections);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->defeats);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->level_gain);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->final_level_sum);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->optional_stories);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->optional_bosses);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->conditions_applied);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->conditions_cured);
        hash = pb_replay_hash_step(
            hash, (uint32_t)metrics->save_roundtrips);
    }
    return hash;
}

bool game_campaign_profile_replay_test(
    pleb_campaign_profile_report *report,
    char *error, size_t error_size)
{
    pleb_campaign_profile_report result = {0};
    game_state game;
    int profile;
    int normal_approaches = 0;
    int party_openings = 0;
    int enemy_ambushes = 0;
    int rescues = 0;
    int pp_spent = 0;
    int goods_used = 0;
    int surrenders = 0;
    int forceful_victories = 0;
    int inventory_rejections = 0;
    int defeats = 0;
    result.schema_version = UINT32_C(1);
    result.category_mask = GAME_TELEMETRY_ALL;
    for (profile = 0;
         profile < PLEB_CAMPAIGN_PROFILE_COUNT;
         ++profile) {
        pleb_campaign_profile_metrics *metrics =
            &result.profiles[profile];
        if (!run_campaign_profile(
                (pleb_campaign_profile)profile,
                &game, metrics)) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "%s campaign profile failed before the ending "
                    "stage=%d mode=%d program=%d next=%d "
                    "stories=%d bosses=%d encounters=%d",
                    game_campaign_profile_name(
                        (pleb_campaign_profile)profile),
                    game.story_stage, (int)game.mode,
                    game.campaign_program,
                    game_campaign_next_milestone(&game),
                    metrics->optional_stories,
                    metrics->optional_bosses,
                    metrics->encounters);
            return false;
        }
        result.profile_mask |=
            UINT32_C(1) << (unsigned int)profile;
        normal_approaches += metrics->normal_approaches;
        party_openings += metrics->party_openings;
        enemy_ambushes += metrics->enemy_ambushes;
        rescues += metrics->rolling_rescues;
        pp_spent += metrics->pp_spent;
        goods_used += metrics->goods_used;
        surrenders += metrics->surrenders;
        forceful_victories += metrics->forceful_victories;
        inventory_rejections +=
            metrics->inventory_rejections;
        defeats += metrics->defeats;
    }
    result.hash = campaign_profile_report_hash(&result);
    if (result.schema_version != UINT32_C(1) ||
        result.category_mask != GAME_TELEMETRY_ALL ||
        result.profile_mask !=
            (UINT32_C(1) <<
             PLEB_CAMPAIGN_PROFILE_COUNT) -
                UINT32_C(1) ||
        normal_approaches < PLEB_CAMPAIGN_PROFILE_COUNT ||
        party_openings < 1 ||
        enemy_ambushes < 1 ||
        rescues < 2 ||
        pp_spent < 1 ||
        goods_used < 3 ||
        surrenders < 1 ||
        forceful_victories < 1 ||
        inventory_rejections !=
            PLEB_CAMPAIGN_PROFILE_COUNT ||
        defeats != 1 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_ORDINARY].
                optional_stories != 6 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_LOW_LEVEL].
                optional_stories != 0 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_COMPLETIONIST].
                optional_stories != 20 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_COMPLETIONIST].
                optional_bosses != 10 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY].
                optional_stories != 2 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY].
                conditions_applied < 8 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY].
                conditions_cured < 4 ||
        result.profiles[
            PLEB_CAMPAIGN_PROFILE_LOW_LEVEL].
                final_level_sum >=
            result.profiles[
                PLEB_CAMPAIGN_PROFILE_COMPLETIONIST].
                    final_level_sum ||
        result.hash != GAME_EXPECTED_CAMPAIGN_PROFILE_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "campaign profile mismatch hash=%08" PRIx32
                " profiles=%08" PRIx32
                " bosses=%d conditions=%d/%d "
                "approaches=%d/%d/%d rescues=%d pp=%d goods=%d "
                "outcomes=%d/%d inventory=%d defeats=%d "
                "levels=%d/%d stories=%d/%d/%d/%d",
                result.hash,
                result.profile_mask,
                result.profiles[
                    PLEB_CAMPAIGN_PROFILE_COMPLETIONIST].
                        optional_bosses,
                result.profiles[
                    PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY].
                        conditions_applied,
                result.profiles[
                    PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY].
                        conditions_cured,
                normal_approaches, party_openings,
                enemy_ambushes, rescues, pp_spent,
                goods_used, surrenders,
                forceful_victories,
                inventory_rejections, defeats,
                result.profiles[
                    PLEB_CAMPAIGN_PROFILE_LOW_LEVEL].
                        final_level_sum,
                result.profiles[
                    PLEB_CAMPAIGN_PROFILE_COMPLETIONIST].
                        final_level_sum,
                result.profiles[0].optional_stories,
                result.profiles[1].optional_stories,
                result.profiles[2].optional_stories,
                result.profiles[3].optional_stories);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
