#ifndef PLEB_BOUND_REPLAY_INTERNAL_H
#define PLEB_BOUND_REPLAY_INTERNAL_H

/* Deterministic replay fixtures; never called by the interactive runtime. */
#include "../src/game_internal.h"
#include "../src/game_save_layout.h"

enum {
    FIELD_FUZZ_SEED_COUNT = 256,
    FIELD_FUZZ_ACTIONS_PER_SEED = 512,
    FIELD_FUZZ_TRANSITION_CYCLES = 256,
    FIELD_FUZZ_TRANSITION_INTERVAL = 97,
    FIELD_FUZZ_ROUNDTRIP_INTERVAL = 64,
    FIELD_FUZZ_TRAP_INTERVAL = 16,
    FIELD_FUZZ_EXPECTED_DEFERRALS = 118
};

#define GAME_REPLAY_LOG_DAMAGE UINT32_C(1)
#define GAME_REPLAY_LOG_SHIELD UINT32_C(2)
#define GAME_REPLAY_LOG_REFLECT UINT32_C(4)
#define GAME_REPLAY_LOG_IMMUNITY UINT32_C(8)
#define GAME_REPLAY_LOG_RESIST UINT32_C(16)
#define GAME_REPLAY_LOG_MISS UINT32_C(32)
#define GAME_REPLAY_LOG_DISPEL UINT32_C(64)
#define GAME_REPLAY_LOG_MULTI_HIT UINT32_C(128)
#define GAME_REPLAY_FORMULA_ACCURACY UINT32_C(1)
#define GAME_REPLAY_FORMULA_EVASION UINT32_C(2)
#define GAME_REPLAY_FORMULA_VARIANCE UINT32_C(4)
#define GAME_REPLAY_FORMULA_CRITICAL UINT32_C(8)
#define GAME_REPLAY_RESISTANCE_STAT UINT32_C(1)
#define GAME_REPLAY_RESISTANCE_EQUIPMENT UINT32_C(2)
#define GAME_REPLAY_RESISTANCE_EFFECT UINT32_C(4)
#define GAME_REPLAY_RESISTANCE_IMMUNITY UINT32_C(8)
#define GAME_REPLAY_RESISTANCE_ENEMY UINT32_C(16)
#define GAME_REPLAY_INTERACTION_MULTI_HIT UINT32_C(1)
#define GAME_REPLAY_INTERACTION_DISPEL UINT32_C(2)
#define GAME_REPLAY_INTERACTION_COUNTER UINT32_C(4)
#define GAME_REPLAY_INTERACTION_STATUS UINT32_C(8)
#define GAME_REPLAY_USABILITY_DAMAGE UINT32_C(1)
#define GAME_REPLAY_USABILITY_RESISTANCE UINT32_C(2)
#define GAME_REPLAY_USABILITY_IMMUNITY UINT32_C(4)
#define GAME_REPLAY_USABILITY_DEFENSE UINT32_C(8)
#define GAME_REPLAY_USABILITY_ROLLING_HP UINT32_C(16)
#define GAME_REPLAY_USABILITY_STATUS UINT32_C(32)
#define GAME_REPLAY_USABILITY_MOOD UINT32_C(64)
#define GAME_REPLAY_USABILITY_SURRENDER UINT32_C(128)
#define GAME_REPLAY_USABILITY_REWARDS UINT32_C(256)
#define GAME_REPLAY_USABILITY_HISTORY UINT32_C(512)
#define GAME_REPLAY_USABILITY_ALL UINT32_C(1023)
#define GAME_REPLAY_JOIN_RANGE UINT32_C(1)
#define GAME_REPLAY_JOIN_WALL UINT32_C(2)
#define GAME_REPLAY_JOIN_CAP UINT32_C(4)
#define GAME_REPLAY_JOIN_INCOMPATIBLE UINT32_C(8)
#define GAME_REPLAY_JOIN_CLEANUP UINT32_C(16)
#define GAME_REPLAY_INSTANT_ELIGIBLE UINT32_C(1)
#define GAME_REPLAY_INSTANT_LOW_LEVEL UINT32_C(2)
#define GAME_REPLAY_INSTANT_DANGEROUS UINT32_C(4)
#define GAME_REPLAY_INSTANT_STATUS UINT32_C(8)
#define GAME_REPLAY_INSTANT_BOSS UINT32_C(16)
#define GAME_REPLAY_INSTANT_AMBUSH UINT32_C(32)
#define GAME_REPLAY_INSTANT_REWARDS UINT32_C(64)
#define GAME_REPLAY_FOLLOWER_TRAIN UINT32_C(1)
#define GAME_REPLAY_FOLLOWER_NARROW UINT32_C(2)
#define GAME_REPLAY_FOLLOWER_LIFECYCLE UINT32_C(4)
#define GAME_REPLAY_FOLLOWER_TRANSITION UINT32_C(8)
#define GAME_REPLAY_FOLLOWER_SAVE UINT32_C(16)
#define GAME_REPLAY_FOLLOWER_COLLISION UINT32_C(32)
#define GAME_REPLAY_HAZARD_DAMAGE UINT32_C(1)
#define GAME_REPLAY_HAZARD_CONTROL UINT32_C(2)
#define GAME_REPLAY_HAZARD_PROTECTION UINT32_C(4)
#define GAME_REPLAY_HAZARD_CURE UINT32_C(8)
#define GAME_REPLAY_HAZARD_ENCOUNTER UINT32_C(16)
#define GAME_REPLAY_HAZARD_SAFETY UINT32_C(32)
#define GAME_REPLAY_HAZARD_SAVE UINT32_C(64)
#define GAME_REPLAY_MOVEMENT_ELIGIBILITY UINT32_C(1)
#define GAME_REPLAY_MOVEMENT_FAST_STEP UINT32_C(2)
#define GAME_REPLAY_MOVEMENT_COLLISION UINT32_C(4)
#define GAME_REPLAY_MOVEMENT_DISMOUNT UINT32_C(8)
#define GAME_REPLAY_MOVEMENT_DISCOVERY UINT32_C(16)
#define GAME_REPLAY_MOVEMENT_TRAVEL UINT32_C(32)
#define GAME_REPLAY_MOVEMENT_INTERRUPT UINT32_C(64)
#define GAME_REPLAY_MOVEMENT_SAVE UINT32_C(128)
#define GAME_REPLAY_MOVEMENT_CAMERA UINT32_C(256)
#define GAME_REPLAY_INVENTORY_CAPACITY UINT32_C(1)
#define GAME_REPLAY_INVENTORY_GIVE UINT32_C(2)
#define GAME_REPLAY_INVENTORY_DROP UINT32_C(4)
#define GAME_REPLAY_INVENTORY_HELP UINT32_C(8)
#define GAME_REPLAY_INVENTORY_USE UINT32_C(16)
#define GAME_REPLAY_INVENTORY_EQUIP UINT32_C(32)
#define GAME_REPLAY_INVENTORY_KEY UINT32_C(64)
#define GAME_REPLAY_INVENTORY_LIFECYCLE UINT32_C(128)
#define GAME_REPLAY_INVENTORY_SAVE UINT32_C(256)
#define GAME_REPLAY_INVENTORY_MIGRATION UINT32_C(512)
#define GAME_REPLAY_INVENTORY_CONTROLLER UINT32_C(1024)
#define GAME_REPLAY_INVENTORY_PREVIEW UINT32_C(2048)
#define GAME_REPLAY_INVENTORY_CODEC UINT32_C(4096)
#define GAME_REPLAY_INVENTORY_MODIFIER UINT32_C(8192)
#define GAME_REPLAY_INVENTORY_TRANSFORM UINT32_C(16384)
#define GAME_REPLAY_INVENTORY_REPAIR UINT32_C(32768)
#define GAME_REPLAY_INVENTORY_POLICY UINT32_C(65536)
#define GAME_REPLAY_INVENTORY_REST UINT32_C(131072)
#define GAME_REPLAY_INVENTORY_SORT UINT32_C(262144)
#define GAME_REPLAY_INVENTORY_FILTER UINT32_C(524288)
#define GAME_REPLAY_INVENTORY_BATCH UINT32_C(1048576)
#define GAME_REPLAY_INVENTORY_LOADOUT UINT32_C(2097152)
#define GAME_REPLAY_INVENTORY_ALL UINT32_C(4194303)
#define GAME_REPLAY_SERVICE_STORE UINT32_C(1)
#define GAME_REPLAY_SERVICE_BANK UINT32_C(2)
#define GAME_REPLAY_SERVICE_STORAGE UINT32_C(4)
#define GAME_REPLAY_SERVICE_CARE UINT32_C(8)
#define GAME_REPLAY_SERVICE_HINT UINT32_C(16)
#define GAME_REPLAY_SERVICE_REMOTE UINT32_C(32)
#define GAME_REPLAY_SERVICE_DEFEAT UINT32_C(64)
#define GAME_REPLAY_SERVICE_SAVE UINT32_C(128)
#define GAME_REPLAY_SERVICE_ECONOMY UINT32_C(256)
#define GAME_REPLAY_SERVICE_ALL UINT32_C(511)
#define GAME_REPLAY_PROGRESSION_CURVES UINT32_C(1)
#define GAME_REPLAY_PROGRESSION_DERIVED UINT32_C(2)
#define GAME_REPLAY_PROGRESSION_STATS UINT32_C(4)
#define GAME_REPLAY_PROGRESSION_REWARDS UINT32_C(8)
#define GAME_REPLAY_PROGRESSION_LEVELS UINT32_C(16)
#define GAME_REPLAY_PROGRESSION_UNLOCKS UINT32_C(32)
#define GAME_REPLAY_PROGRESSION_NERVE UINT32_C(64)
#define GAME_REPLAY_PROGRESSION_SAVE UINT32_C(128)
#define GAME_REPLAY_PROGRESSION_UI UINT32_C(256)
#define GAME_REPLAY_PROGRESSION_ALL UINT32_C(511)
#define GAME_REPLAY_POWER_CATALOG UINT32_C(1)
#define GAME_REPLAY_POWER_CATEGORIES UINT32_C(2)
#define GAME_REPLAY_POWER_FAMILIES UINT32_C(4)
#define GAME_REPLAY_POWER_UNLOCKS UINT32_C(8)
#define GAME_REPLAY_POWER_BATTLE UINT32_C(16)
#define GAME_REPLAY_POWER_FIELD UINT32_C(32)
#define GAME_REPLAY_POWER_RECOVERY UINT32_C(64)
#define GAME_REPLAY_POWER_COST UINT32_C(128)
#define GAME_REPLAY_POWER_SAVE UINT32_C(256)
#define GAME_REPLAY_POWER_UI UINT32_C(512)
#define GAME_REPLAY_POWER_ALL UINT32_C(1023)
#define GAME_REPLAY_CONDITION_CATALOG UINT32_C(1)
#define GAME_REPLAY_CONDITION_APPLY UINT32_C(2)
#define GAME_REPLAY_CONDITION_RESIST UINT32_C(4)
#define GAME_REPLAY_CONDITION_TICK UINT32_C(8)
#define GAME_REPLAY_CONDITION_UI UINT32_C(16)
#define GAME_REPLAY_CONDITION_BATTLE UINT32_C(32)
#define GAME_REPLAY_CONDITION_FIELD UINT32_C(64)
#define GAME_REPLAY_CONDITION_CURE UINT32_C(128)
#define GAME_REPLAY_CONDITION_SAVE UINT32_C(256)
#define GAME_REPLAY_CONDITION_VITAL UINT32_C(512)
#define GAME_REPLAY_CONDITION_ALL UINT32_C(1023)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_DIALOGUE UINT32_C(1)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_WAIT UINT32_C(2)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_CHOICE UINT32_C(4)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_CINEMATIC UINT32_C(8)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_BATTLE UINT32_C(16)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_SEPARATION UINT32_C(32)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_COMPLETE UINT32_C(64)
#define GAME_REPLAY_CAMPAIGN_BOUNDARY_ALL UINT32_C(127)

/* replay_balance.c */
void pb_balance_set_actor(game_state *game, int actor);

/* replay_battle.c */
int pb_replay_psi_with_effect(int member, pleb_psi_effect effect);
bool pb_battle_log_contains(const game_state *game,
                                const char *needle);
bool pb_replay_prepare_four(game_state *game, int group);

/* replay_combat.c */
bool pb_role_tutorial_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size);
bool pb_combat_formula_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size);
bool pb_resistance_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size);
bool pb_combat_interaction_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size);
bool pb_defense_log_replay_test(pleb_battle_replay_report *report,
                                    char *error, size_t error_size);
bool pb_battle_usability_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size);

/* replay_field.c */
void pb_field_replay_record_mode(
    pleb_field_replay_report *report, const pleb_field_enemy_state *field);
void pb_field_replay_record_contact(
    pleb_field_replay_report *report, const game_state *game);
void pb_isolate_field_enemy(game_state *game, int field_index);
void pb_set_field_replay_level(game_state *game, int level);
bool pb_followers_regrouped(const game_state *game);

/* replay_field_fuzz.c */
bool pb_field_spawn_loop_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size);
bool pb_field_transition_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size);
bool pb_field_simulation_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size);

/* replay_movement.c */
bool pb_follower_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size);
bool pb_field_hazard_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size);
bool pb_field_movement_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size);

/* replay_progression.c */
void pb_configure_progression_member(
    game_state *game, int member_index, int level, int xp, int bond);

/* replay_roles.c */
bool pb_prepare_role_replay(
    game_state *game, int owner, int technique_index,
    bool include_gadget);

/* replay_support.c */
void pb_finish_dialogue(game_state *game);
bool pb_interact_object_for_test(game_state *game, int object_index);
bool pb_settle_test_battle(game_state *game);
bool pb_settle_campaign_event_for_test(
    game_state *game, bool peaceful_battles);
bool pb_audit_premature_campaign_gates(
    int *gate_checks, char *error, size_t error_size);
bool pb_run_authored_campaign_route(
    game_state *game, uint32_t *area_mask, int *traversal_steps);
bool pb_run_authored_campaign(game_state *game);
uint32_t pb_replay_hash_step(uint32_t hash, uint32_t value);

/* replay_timing.c */
void pb_replay_record_outcome(pleb_battle_replay_report *report,
                                  pleb_battle_outcome outcome);

#endif
