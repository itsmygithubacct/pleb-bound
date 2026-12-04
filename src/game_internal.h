#ifndef PLEB_BOUND_GAME_INTERNAL_H
#define PLEB_BOUND_GAME_INTERNAL_H

/* Private subsystem interfaces. Frontends use game.h instead. */
#include "game.h"
#include "content.h"
#include "cinematics.h"

#define GAME_FIELD_CELL_COUNT \
    ((size_t)GAME_WORLD_COLUMNS * (size_t)GAME_WORLD_ROWS)
#define GAME_STANDARD_ATTACK_TICKS 12
#define GAME_AUTO_STEP_TICKS 12u
#define GAME_AUTO_PP_RESERVE 4
#define GAME_ACTION_VARIANCE 3
#define GAME_ACTION_PRIORITY_SCALE 2048
#define GAME_ACTION_SPEED_SCALE 16
#define GAME_ACTION_SCORE_BASE_PRIORITY 3
#define GAME_FRONT_TARGET_WEIGHT 3
#define GAME_BACK_TARGET_WEIGHT 1
#define GAME_BACK_ROW_NUMERATOR 3
#define GAME_BACK_ROW_DENOMINATOR 4
#define GAME_MAX_DEFENSE_POWER 100000
#define PB_DISPEL_PHYSICAL_SHIELD UINT32_C(1)
#define PB_DISPEL_ABILITY_SHIELD UINT32_C(2)
#define PB_DISPEL_COUNTER UINT32_C(4)
#define PB_DISPEL_REFLECT UINT32_C(8)
#define PLEB_PARTY_MASK ((UINT32_C(1) << PLEB_PARTY_COUNT) - UINT32_C(1))

typedef struct field_encounter_plan {
    int source_index;
    int group_index;
    int enemy_kinds[PLEB_ENEMY_SLOTS];
    int enemy_count;
    int cash_reward;
    int xp_reward;
    uint32_t actor_mask;
    int actor_count;
    bool instant_victory;
} field_encounter_plan;

typedef struct field_collision_box {
    int left;
    int top;
    int right;
    int bottom;
} field_collision_box;

typedef enum field_move_kind {
    FIELD_MOVE_BLOCKED = 0,
    FIELD_MOVE_FULL,
    FIELD_MOVE_CORNER_NUDGE
} field_move_kind;

typedef struct field_move_result {
    int anchor_x;
    int anchor_y;
    int dx_pixels;
    int dy_pixels;
    int enemy_index;
    field_move_kind kind;
} field_move_result;

typedef struct bash_result {
    int base_damage;
    int variance;
    int damage;
    int hit_chance;
    int critical_chance;
    int hit_roll;
    int critical_roll;
    bool hit;
    bool critical;
} bash_result;

typedef enum enemy_ai_action {
    ENEMY_AI_STRIKE = 0,
    ENEMY_AI_MEND,
    ENEMY_AI_RALLY
} enemy_ai_action;

typedef struct enemy_attack_result {
    int hit_chance;
    int target_evasion;
    int status_chance;
    int target_resistance;
    int nerve_chance;
    int nerve_roll;
    int hit_roll;
    int status_roll;
    int hits_planned;
    int hits_attempted;
    int hits_landed;
    int misses;
    int incoming;
    int absorbed;
    int damage;
    int reflected;
    int countered;
    int nerve_attempts;
    int nerve_survivals;
    uint32_t dispelled_mask;
    bool status_attempted;
    bool status_applied;
    bool status_resisted;
    bool status_immune;
} enemy_attack_result;

typedef struct psi_target_masks {
    uint32_t party;
    uint32_t enemies;
} psi_target_masks;

typedef struct psi_application_result {
    int targets;
    int affected;
    int immune;
    int resisted;
    int attempted_hits;
    int landed_hits;
    int missed_hits;
    int amount;
    int chance;
    int roll;
} psi_application_result;

typedef struct save_decode_context {
    game_state *game;
    const uint8_t *payload;
    size_t payload_size;
} save_decode_context;

/* game_battle.c */
void pb_clear_member_defenses(pleb_party_member *member);
void pb_clear_battle_defenses(game_state *game);
void pb_clear_standard_attack(game_state *game);
void pb_clear_enemy_attack(game_state *game);
void pb_start_enemy_attack(game_state *game, int actor, int target,
                               int damage);
void pb_reset_action_order(game_state *game);
void pb_clear_battle_order(game_state *game);
bool pb_enemy_active(const pleb_enemy_state *enemy);
int pb_first_active_enemy(const game_state *game);
int pb_resolved_enemy_count(const game_state *game);
void pb_update_timing_pattern(game_state *game);
bash_result pb_resolve_bash(const game_state *game, int party_index,
                                int enemy_index, int timing_grade,
                                uint32_t hit_random,
                                uint32_t variance_random,
                                uint32_t critical_random);
int pb_member_reward_xp(const game_state *game, int party_index,
                            int base_xp, int leader_level);
bool pb_grant_encounter_rewards(
    game_state *game, int base_cash, int base_xp, bool peaceful,
    int *cash_awarded, int *xp_awarded);
game_event pb_complete_instant_field_encounter(
    game_state *game, const field_encounter_plan *plan);
game_event pb_complete_battle(game_state *game);
int pb_action_token_speed(const game_state *game, int token);
int pb_action_score_with_variance(const game_state *game, int token,
                                      int variance);
void pb_build_action_order(game_state *game);
void pb_migrate_action_scores(game_state *game);
void pb_migrate_action_order(game_state *game);
void pb_finish_battle_round(game_state *game);
void pb_advance_action_order(game_state *game);
game_event pb_begin_composite_group(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage, const int *enemy_kinds,
    int enemy_count, int cash_reward, int xp_reward);
bool pb_begin_actor_turn(game_state *game, int actor_index);
int pb_next_battle_recovery(
    const game_state *game, int owner, int start);
void pb_maybe_surrender(game_state *game, int target);
game_event pb_escape_battle(game_state *game);
int pb_auto_surrender_target(const game_state *game, int actor_index);
pleb_command pb_choose_auto_command(game_state *game, int actor_index);
game_event pb_battle_command(game_state *game, pleb_command command,
                                 bool automatic);

/* game_collision.c */
bool pb_resolve_field_move(
    const game_state *game, int dx, int dy, field_move_result *result);
bool pb_field_boxes_intersect(
    field_collision_box left, field_collision_box right);
void pb_field_player_anchor(
    const game_state *game, int *anchor_x, int *anchor_y);
field_collision_box pb_field_player_box_at(
    int anchor_x, int anchor_y);
field_collision_box pb_field_character_box_at_cell(int x, int y);
bool pb_field_object_is_solid(const pleb_object_def *object);
bool pb_field_box_static_clear(
    const game_state *game, int area_index, field_collision_box box);
int pb_field_box_enemy_at(
    const game_state *game, int area_index, field_collision_box box,
    int except);
void pb_field_set_player_anchor(
    game_state *game, int anchor_x, int anchor_y);
void pb_field_reset_player_subcell(game_state *game);
int pb_field_step_to_next_center(int offset, int direction);

/* game_common.c */
bool pb_mode_is_battle(game_mode mode);
void pb_set_message(game_state *game, const char *message);
void pb_clear_battle_log(game_state *game);
void pb_push_battle_log(game_state *game);
bool pb_fail_test(char *error, size_t error_size, const char *message);
int pb_minimum_int(int left, int right);
int pb_maximum_int(int left, int right);
/* Difficulty scaling; identity at PLEB_DIFFICULTY_STANDARD. */
int pb_difficulty_enemy_hp(const game_state *game, int hp);
int pb_difficulty_incoming_damage(const game_state *game, int damage);
int pb_clamp_int(int value, int minimum, int maximum);
int pb_capped_add(int value, int addition, int maximum);
uint32_t pb_next_random(game_state *game);
bool pb_percent_roll_succeeds(int chance, uint32_t random);
extern const char *const pb_personal_prompt_names[
    PLEB_PERSONAL_PROMPT_COUNT];
extern const char *const pb_personal_defaults[
    PLEB_PERSONAL_PROMPT_COUNT];

/* game_enemy.c */
int pb_conscious_target_by_roll(const game_state *game, uint32_t roll);
const pleb_enemy_ai_def *pb_enemy_ai_profile_for_state(
    const game_state *game, int enemy_index);
enemy_ai_action pb_enemy_ai_action_for_roll(
    const pleb_enemy_ai_def *profile, uint32_t roll);
int pb_enemy_target_for_profile(
    const game_state *game, const pleb_enemy_ai_def *profile,
    uint32_t roll);
const char *pb_enemy_defeat_effect_name(
    pleb_enemy_defeat_effect effect);
int pb_process_enemy_defeat_effects(game_state *game);
int pb_enemy_damage_against(const game_state *game,
                                const pleb_enemy_def *definition,
                                int party_index);
int pb_enemy_status_chance_against(const game_state *game,
                                       const pleb_enemy_def *definition,
                                       int party_index);
enemy_attack_result pb_resolve_enemy_hit(
    game_state *game, int enemy_index, int party_index,
    uint32_t hit_random, uint32_t variance_random,
    uint32_t status_random, uint32_t nerve_random);
void pb_merge_enemy_attack_result(enemy_attack_result *total,
                                      const enemy_attack_result *hit);
void pb_push_enemy_attack_log(game_state *game,
                                  const pleb_enemy_def *definition,
                                  int party_index,
                                  const enemy_attack_result *result);
void pb_enemy_action(game_state *game, int enemy_index);
bool pb_call_group_reinforcement(game_state *game);

/* game_field.c */
int pb_field_distance(int left_x, int left_y, int right_x, int right_y);
bool pb_field_cell_reserved(int area_index, int x, int y);
bool pb_field_enemy_active(const pleb_field_enemy_state *field);
bool pb_field_cells_visible(
    const game_state *game, int area_index, int start_x, int start_y,
    int end_x, int end_y);
bool pb_field_join_geometry(const game_state *game, int source_index,
                                int candidate_index);
void pb_keep_followers_clear_of_field_enemies(game_state *game);
game_player_facing pb_field_facing_from_step(
    game_player_facing fallback, int dx, int dy);
int pb_maximum_party_level(const game_state *game);
bool pb_group_allows_instant_victory(const pleb_group_def *group);
int pb_proportional_group_reward(int reward, int enemy_count);
void pb_reset_field_enemy(game_state *game, int field_index);
void pb_initialize_field_enemies(game_state *game);
void pb_defer_legacy_field_spawn_conflicts(game_state *game);
void pb_migrate_pre_expansion_maple_field_enemies(game_state *game);
void pb_migrate_maple_collision_revision(game_state *game);
void pb_clear_field_encounter(game_state *game);
pleb_encounter_advantage pb_field_player_contact_advantage(
    const pleb_field_enemy_state *field, int dx, int dy);
game_event pb_begin_field_encounter(
    game_state *game, int field_index, pleb_encounter_advantage advantage);
void pb_respawn_field_enemies(game_state *game);
game_event pb_advance_field_enemies(game_state *game);

/* game_inventory.c */
bool pb_inventory_item_group_owned(int item);
bool pb_item_has_policy(const pleb_item_def *item,
                            pleb_item_policy policy);
void pb_inventory_repair_selection(game_state *game);
bool pb_inventory_can_add(
    const game_state *game, int owner, int item, int quantity);
bool pb_inventory_add(
    game_state *game, int owner, int item, int quantity);
bool pb_inventory_remove(
    game_state *game, int owner, int item, int quantity);
int pb_object_item_owner(
    const game_state *game, const pleb_object_def *object);
int pb_advance_item_transformations(
    game_state *game, bool announce);
int pb_repair_intellect(const game_state *game);
int pb_advance_item_repairs(game_state *game);
int pb_inventory_recipient(
    const game_state *game, int preferred, int item, int quantity);
game_event pb_use_inventory_item(game_state *game, bool consumes_turn);
game_event pb_resolve_inventory_verb(game_state *game);

/* game_movement.c */
bool pb_adjust_field_movement(
    const game_state *game, int *dx, int *dy);
game_event pb_apply_field_hazard(
    game_state *game, const pleb_hazard_def *hazard);
game_event pb_apply_field_condition_ticks(game_state *game);

/* game_party.c */
bool pb_stored_personal_value_is_valid(
    const char value[PLEB_PERSONAL_VALUE_BYTES]);
bool pb_stored_party_name_is_valid(
    const char name[PLEB_PARTY_NAME_BYTES]);
bool pb_condition_has_effect(
    pleb_condition condition, pleb_condition_effect effect);
int pb_condition_magnitude_for(
    pleb_condition condition, pleb_condition_effect effect);
bool pb_condition_is_curable(pleb_condition condition);
int pb_member_max_hp(int index, int level);
int pb_member_max_pp(int index, int level);
int pb_member_attack_bonus(const pleb_party_member *member);
int pb_member_accuracy_bonus(const pleb_party_member *member);
int *pb_member_equipment_slot(pleb_party_member *member,
                                  pleb_equipment_slot slot);
void pb_refresh_member_psi(game_state *game, int member_index);
void pb_refresh_party_psi(game_state *game);
int pb_first_learned_power_for_context(
    const game_state *game, int member_index, pleb_power_context context);
bool pb_party_conscious(const game_state *game);
int pb_first_conscious(const game_state *game);
int pb_first_joined(const game_state *game);
int pb_next_joined(const game_state *game, int after, int direction);
int pb_joined_front_count(const game_state *game);
int pb_lowest_target_hp(const game_state *game);
int pb_first_unconscious(const game_state *game);
bool pb_level_member(pleb_party_member *member, int index);
void pb_recover_party(game_state *game);
game_event pb_set_selected_formation(game_state *game,
                                         pleb_formation_row row);

/* game_psi.c */
bool pb_psi_effect_targets_allies(pleb_psi_effect effect);
bool pb_psi_allows_context(const pleb_psi_def *power,
                               pleb_power_context context);
bool pb_enemy_immune_to_psi(const game_state *game, int enemy_index,
                                const pleb_psi_def *power);
psi_target_masks pb_resolve_psi_targets(game_state *game,
                                            const pleb_psi_def *power,
                                            int party_target,
                                            int enemy_target);
int pb_psi_technique_bonus(const game_state *game, int party_index,
                               int grade);
int pb_psi_accuracy_against(const game_state *game,
                                const pleb_psi_def *power,
                                int enemy_index, int grade);
psi_application_result pb_apply_psi_detailed(
    game_state *game, const pleb_psi_def *power,
    int party_target, int enemy_target, int grade);
int pb_apply_psi(game_state *game, const pleb_psi_def *power,
                     int party_target, int enemy_target, int grade);
bool pb_member_can_pay_power(const pleb_party_member *member,
                                 const pleb_psi_def *power);
void pb_pay_power_cost(pleb_party_member *member,
                           const pleb_psi_def *power);
void pb_set_psi_result_message(game_state *game,
                                   const pleb_psi_def *power,
                                   int actor_index,
                                   const psi_application_result *result);
game_event pb_use_field_power(game_state *game);

/* game_roles.c */
bool pb_role_target_is_legal(
    const game_state *game,
    const pleb_role_technique_def *technique);
void pb_select_default_role_target(
    game_state *game,
    const pleb_role_technique_def *technique);
bool pb_role_enemy_in_scope(
    const game_state *game,
    const pleb_role_technique_def *technique, int enemy_index);
game_event pb_apply_role_command(game_state *game, int actor_index,
                                     int grade);
game_event pb_confirm_role_technique(game_state *game);

/* game_save.c */
void pb_put_u32(uint8_t *bytes, uint32_t value);
uint32_t pb_get_u32(const uint8_t *bytes);
void pb_write_field(uint8_t *payload, size_t *offset, uint32_t value);
void pb_write_int(uint8_t *payload, size_t *offset, int value);
bool pb_read_int(const uint8_t *payload, size_t size, size_t *offset,
                     int *value);
bool pb_read_u32(const uint8_t *payload, size_t size, size_t *offset,
                     uint32_t *value);
bool pb_read_bool(const uint8_t *payload, size_t size, size_t *offset,
                      bool *value);
bool pb_read_byte(const uint8_t *payload, size_t size, size_t *offset,
                      uint8_t *value);
bool pb_read_sparse_inventory(
    const uint8_t *payload, size_t size, size_t *offset,
    int inventory[PLEB_INVENTORY_COUNT], size_t slot_count,
    bool group_owned, int item_limit);
int pb_equipment_item_from_ordinal(int ordinal, pleb_item_kind kind);

/* game_save_decode.c */
bool pb_migrate_legacy_inventory(
    game_state *restored,
    const int legacy_inventory[PLEB_INVENTORY_COUNT]);
bool pb_migrate_v1(kilixstate_reader *reader, void *context);
bool pb_migrate_v2(kilixstate_reader *reader, void *context);
bool pb_migrate_v3(kilixstate_reader *reader, void *context);
bool pb_migrate_v4(kilixstate_reader *reader, void *context);
bool pb_migrate_v5(kilixstate_reader *reader, void *context);
bool pb_migrate_v6(kilixstate_reader *reader, void *context);
bool pb_migrate_v7(kilixstate_reader *reader, void *context);
bool pb_migrate_v8(kilixstate_reader *reader, void *context);
bool pb_migrate_v9(kilixstate_reader *reader, void *context);
bool pb_migrate_v10(kilixstate_reader *reader, void *context);
bool pb_migrate_v11(kilixstate_reader *reader, void *context);
bool pb_migrate_v12(kilixstate_reader *reader, void *context);
bool pb_migrate_v13(kilixstate_reader *reader, void *context);
bool pb_migrate_v14(kilixstate_reader *reader, void *context);
bool pb_migrate_v15(kilixstate_reader *reader, void *context);
bool pb_migrate_v16(kilixstate_reader *reader, void *context);
bool pb_migrate_v17(kilixstate_reader *reader, void *context);
bool pb_migrate_v18(kilixstate_reader *reader, void *context);
bool pb_migrate_v19(kilixstate_reader *reader, void *context);
bool pb_migrate_v20(kilixstate_reader *reader, void *context);
bool pb_migrate_v21(kilixstate_reader *reader, void *context);
bool pb_migrate_v22(kilixstate_reader *reader, void *context);

/* game_services.c */
game_event pb_use_rest_service(
    game_state *game, const pleb_object_def *object);
game_event pb_open_service(
    game_state *game, int object_index);
game_event pb_close_service(game_state *game);
game_event pb_service_store(game_state *game);
game_event pb_service_bank(game_state *game);
game_event pb_service_storage(game_state *game);
void pb_apply_member_care(
    pleb_party_member *member, bool specialist);
game_event pb_service_care(game_state *game);
game_event pb_service_remote(game_state *game);
game_event pb_resolve_service_action(game_state *game);
game_event pb_service_menu_move(
    game_state *game, int dx, int dy);

/* game_story.c */
bool pb_story_flag_is_set(const game_state *game, int flag);
void pb_apply_script_completion(game_state *game);
uint32_t pb_campaign_milestone_mask_all(void);
game_event pb_continue_campaign(game_state *game);
bool pb_object_already_done(const game_state *game,
                                const pleb_object_def *object);
int pb_campaign_variable_named(const char *id);
const char *pb_arc_callback_text(
    const game_state *game, const pleb_object_def *object,
    pleb_arc_callback_kind *selected_kind);
game_event pb_resolve_object(game_state *game, int object_index);
int pb_field_door_at(const game_state *game, int area_index, int x, int y);
game_event pb_enter_door(game_state *game, int object_index);

/* game_validate.c */
bool pb_equipment_valid(const pleb_party_member *member,
                            int member_index);
bool pb_member_defenses_clear(const pleb_party_member *member);
bool pb_unused_field_enemy_clear(
    const pleb_field_enemy_state *field);

/* game_world.c */
bool pb_tile_walkable_for_game(
    const game_state *game, int area_index, int x, int y);
const pleb_hazard_def *pb_field_hazard_at(
    int area_index, int x, int y);
uint32_t pb_destination_mask_all(void);
int pb_fast_travel_destination_count(void);
int pb_fast_travel_destination_at(int ordinal);
void pb_discover_current_destination(game_state *game);
bool pb_movement_mode_eligible(
    const game_state *game, pleb_movement_mode mode);
void pb_dismount_party(game_state *game);
bool pb_follower_slot_active(const game_state *game, int slot);
pleb_follower_state pb_follower_leader_state(const game_state *game);
void pb_rejoin_followers(game_state *game);
void pb_settle_saved_positions(game_state *game);
bool pb_relocate_party(game_state *game, int area_index, int x, int y);
bool pb_transition_party(game_state *game, int area_index, int x, int y);
void pb_ensure_follower_leader_synced(game_state *game);
int pb_capture_follower_trail(
    const game_state *game,
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1]);
void pb_realign_follower_membership(
    game_state *game,
    const pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1],
    int trail_count);
void pb_advance_followers(game_state *game, int previous_x,
                              int previous_y);
bool pb_follower_at(const game_state *game, int area_index, int x, int y);
bool pb_follower_train_valid(const game_state *game);
bool pb_travel_is_interrupted(const game_state *game);
int pb_next_known_destination(
    const game_state *game, int current, int direction);
game_event pb_confirm_travel(game_state *game);

#endif
