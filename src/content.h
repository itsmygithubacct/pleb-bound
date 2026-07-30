#ifndef PLEB_BOUND_CONTENT_H
#define PLEB_BOUND_CONTENT_H

#include "game.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PLEB_MAX_AREAS 64
#define PLEB_MAX_AREA_GROUPS 5
#define PLEB_FIELD_GROUP_POOL_LIMIT 4
#define PLEB_MAX_DIALOGUE_LINES 4
#define PLEB_MAX_STORE_STOCK 8
#define PLEB_MAX_SERVICE_HINTS 4
#define PLEB_CAMPAIGN_MILESTONE_LIMIT 8
#define PLEB_CAMPAIGN_FLAG_LIMIT 64
#define PLEB_CAMPAIGN_VARIABLE_LIMIT 8
#define PLEB_CAMPAIGN_INSTRUCTION_LIMIT 24

typedef struct pleb_growth_curve {
    int base;
    int gain;
    int bend;
} pleb_growth_curve;

typedef struct pleb_progression_def {
    int max_level;
    pleb_growth_curve xp;
    int unconscious_xp_percent;
    int catch_up_level_gap;
    int catch_up_xp_percent;
} pleb_progression_def;

typedef struct pleb_member_def {
    const char *id;
    const char *name;
    const char *role;
    const char *command;
    const char *field_trait;
    pleb_growth_curve stats[PLEB_STAT_COUNT];
    int hp_base;
    int hp_per_vitality;
    int pp_base;
    int pp_per_intellect;
    int evasion_bias;
} pleb_member_def;

typedef enum pleb_role_effect {
    PLEB_ROLE_EFFECT_CURVE_DAMAGE = 0,
    PLEB_ROLE_EFFECT_CURVE_GROUP,
    PLEB_ROLE_EFFECT_CURVE_MERCY,
    PLEB_ROLE_EFFECT_COVER,
    PLEB_ROLE_EFFECT_COVER_LINE,
    PLEB_ROLE_EFFECT_LAST_STAND,
    PLEB_ROLE_EFFECT_FORECAST_CONFUSE,
    PLEB_ROLE_EFFECT_FORECAST_SLEEP,
    PLEB_ROLE_EFFECT_FORECAST_INSPIRE,
    PLEB_ROLE_EFFECT_DIAGNOSE,
    PLEB_ROLE_EFFECT_DEBUG_PING,
    PLEB_ROLE_EFFECT_COURTESY_BEEPER,
    PLEB_ROLE_EFFECT_COUNT
} pleb_role_effect;

typedef struct pleb_role_technique_def {
    const char *id;
    const char *name;
    const char *description;
    int owner;
    const char *family;
    int tier;
    int unlock_level;
    int unlock_bond;
    int unlock_stage;
    pleb_role_effect effect;
    pleb_target_mode target;
    int power;
    int accuracy;
    int required_item;
} pleb_role_technique_def;

typedef enum pleb_item_kind {
    PLEB_ITEM_CONSUMABLE = 0,
    PLEB_ITEM_WEAPON,
    PLEB_ITEM_BODY,
    PLEB_ITEM_HEAD,
    PLEB_ITEM_CHARM,
    PLEB_ITEM_KEY
} pleb_item_kind;

typedef enum pleb_item_family {
    PLEB_ITEM_FAMILY_RECOVERY = 0,
    PLEB_ITEM_FAMILY_EQUIPMENT,
    PLEB_ITEM_FAMILY_KEY,
    PLEB_ITEM_FAMILY_MODIFIER,
    PLEB_ITEM_FAMILY_TRANSFORMING,
    PLEB_ITEM_FAMILY_GADGET,
    PLEB_ITEM_FAMILY_COUNT
} pleb_item_family;

typedef enum pleb_item_policy {
    PLEB_ITEM_FIELD_USE = UINT32_C(1) << 0,
    PLEB_ITEM_BATTLE_USE = UINT32_C(1) << 1,
    PLEB_ITEM_CONSUMES = UINT32_C(1) << 2,
    PLEB_ITEM_REUSABLE = UINT32_C(1) << 3,
    PLEB_ITEM_SELLABLE = UINT32_C(1) << 4,
    PLEB_ITEM_DROPPABLE = UINT32_C(1) << 5,
    PLEB_ITEM_DELIVERY_RESTRICTED = UINT32_C(1) << 6
} pleb_item_policy;

typedef enum pleb_modifier_kind {
    PLEB_MODIFIER_NONE = 0,
    PLEB_MODIFIER_SAVORY,
    PLEB_MODIFIER_KIND_COUNT
} pleb_modifier_kind;

typedef enum pleb_psi_effect {
    PLEB_PSI_DAMAGE = 0,
    PLEB_PSI_HEAL,
    PLEB_PSI_MOOD,
    PLEB_PSI_SLEEP,
    PLEB_PSI_CURE,
    PLEB_PSI_INSPIRE,
    PLEB_PSI_PHYSICAL_SHIELD,
    PLEB_PSI_ABILITY_SHIELD,
    PLEB_PSI_COUNTER,
    PLEB_PSI_REFLECT,
    PLEB_PSI_RESTORE_PP,
    PLEB_PSI_REVIVE,
    PLEB_PSI_RECALL,
    PLEB_PSI_TRAVEL,
    PLEB_PSI_EFFECT_COUNT
} pleb_psi_effect;

typedef enum pleb_power_category {
    PLEB_POWER_OFFENSE = 0,
    PLEB_POWER_RECOVERY,
    PLEB_POWER_STATUS,
    PLEB_POWER_DEFENSE,
    PLEB_POWER_ASSIST,
    PLEB_POWER_FIELD,
    PLEB_POWER_TELEPORT,
    PLEB_POWER_SPECIAL,
    PLEB_POWER_CATEGORY_COUNT
} pleb_power_category;

typedef enum pleb_power_resource {
    PLEB_POWER_RESOURCE_PP = 0,
    PLEB_POWER_RESOURCE_COUNT
} pleb_power_resource;

typedef enum pleb_power_consume {
    PLEB_POWER_CONSUME_ON_CAST = 0,
    PLEB_POWER_CONSUME_ON_EFFECT,
    PLEB_POWER_CONSUME_COUNT
} pleb_power_consume;

typedef enum pleb_power_context {
    PLEB_POWER_BATTLE = UINT32_C(1) << 0,
    PLEB_POWER_FIELD_USE = UINT32_C(1) << 1
} pleb_power_context;

typedef enum pleb_attack_kind {
    PLEB_ATTACK_PHYSICAL = 0,
    PLEB_ATTACK_ABILITY,
    PLEB_ATTACK_KIND_COUNT
} pleb_attack_kind;

typedef enum pleb_dispel_kind {
    PLEB_DISPEL_NONE = 0,
    PLEB_DISPEL_PHYSICAL,
    PLEB_DISPEL_ABILITY,
    PLEB_DISPEL_ALL,
    PLEB_DISPEL_KIND_COUNT
} pleb_dispel_kind;

typedef enum pleb_enemy_target_policy {
    PLEB_ENEMY_TARGET_RANDOM = 0,
    PLEB_ENEMY_TARGET_LOWEST_HP,
    PLEB_ENEMY_TARGET_HIGHEST_PP,
    PLEB_ENEMY_TARGET_FRONT,
    PLEB_ENEMY_TARGET_BACK,
    PLEB_ENEMY_TARGET_POLICY_COUNT
} pleb_enemy_target_policy;

typedef enum pleb_enemy_defeat_effect {
    PLEB_ENEMY_DEFEAT_NONE = 0,
    PLEB_ENEMY_DEFEAT_SOFTEN,
    PLEB_ENEMY_DEFEAT_FORTIFY,
    PLEB_ENEMY_DEFEAT_HARDEN,
    PLEB_ENEMY_DEFEAT_EFFECT_COUNT
} pleb_enemy_defeat_effect;

typedef enum pleb_object_kind {
    PLEB_OBJECT_NPC = 0,
    PLEB_OBJECT_DOOR,
    PLEB_OBJECT_PHONE,
    PLEB_OBJECT_PROP,
    PLEB_OBJECT_SHOP,
    PLEB_OBJECT_SERVICE,
    PLEB_OBJECT_BOSS,
    PLEB_OBJECT_ENDING
} pleb_object_kind;

typedef enum pleb_object_role {
    PLEB_OBJECT_ROLE_TALK = 1 << 0,
    PLEB_OBJECT_ROLE_CHECK = 1 << 1,
    PLEB_OBJECT_ROLE_ITEM_USE = 1 << 2,
    PLEB_OBJECT_ROLE_CONDITIONAL = 1 << 3,
    PLEB_OBJECT_ROLE_MOVEMENT = 1 << 4,
    PLEB_OBJECT_ROLE_CONTAINER = 1 << 5,
    PLEB_OBJECT_ROLE_DOOR = 1 << 6,
    PLEB_OBJECT_ROLE_SWITCH = 1 << 7,
    PLEB_OBJECT_ROLE_SEQUENCE = 1 << 8,
    PLEB_OBJECT_ROLE_ALL = (1 << 9) - 1
} pleb_object_role;

typedef enum pleb_script_kind {
    PLEB_SCRIPT_DIALOGUE = 0,
    PLEB_SCRIPT_GIFT,
    PLEB_SCRIPT_DOOR,
    PLEB_SCRIPT_PHONE,
    PLEB_SCRIPT_SHOP,
    PLEB_SCRIPT_REST,
    PLEB_SCRIPT_SURREAL,
    PLEB_SCRIPT_ARC,
    PLEB_SCRIPT_BOSS,
    PLEB_SCRIPT_ENDING,
    PLEB_SCRIPT_SERVICE
} pleb_script_kind;

typedef enum pleb_arc_callback_kind {
    PLEB_ARC_CALLBACK_DEFAULT = 0,
    PLEB_ARC_CALLBACK_PARTY,
    PLEB_ARC_CALLBACK_MILESTONE,
    PLEB_ARC_CALLBACK_CONDITION,
    PLEB_ARC_CALLBACK_CHOICE,
    PLEB_ARC_CALLBACK_COUNT
} pleb_arc_callback_kind;

typedef enum pleb_service_kind {
    PLEB_SERVICE_NONE = 0,
    PLEB_SERVICE_CHECKPOINT,
    PLEB_SERVICE_STORE,
    PLEB_SERVICE_BANK,
    PLEB_SERVICE_STORAGE,
    PLEB_SERVICE_LODGING,
    PLEB_SERVICE_CLINIC,
    PLEB_SERVICE_SPECIALIST,
    PLEB_SERVICE_HINT,
    PLEB_SERVICE_KIND_COUNT
} pleb_service_kind;

typedef enum pleb_hazard_effect {
    PLEB_HAZARD_DAMAGE = 0,
    PLEB_HAZARD_CONDITION,
    PLEB_HAZARD_CURE,
    PLEB_HAZARD_DAMAGE_CONDITION,
    PLEB_HAZARD_EFFECT_COUNT
} pleb_hazard_effect;

typedef enum pleb_condition_context {
    PLEB_CONDITION_BATTLE = UINT32_C(1) << 0,
    PLEB_CONDITION_FIELD = UINT32_C(1) << 1
} pleb_condition_context;

typedef enum pleb_condition_tick {
    PLEB_CONDITION_TICK_TURN = UINT32_C(1) << 0,
    PLEB_CONDITION_TICK_ROUND = UINT32_C(1) << 1,
    PLEB_CONDITION_TICK_STEP = UINT32_C(1) << 2,
    PLEB_CONDITION_TICK_ACTION = UINT32_C(1) << 3
} pleb_condition_tick;

typedef enum pleb_condition_effect {
    PLEB_CONDITION_EFFECT_NONE = 0,
    PLEB_CONDITION_EFFECT_HESITATE,
    PLEB_CONDITION_EFFECT_STRANGE,
    PLEB_CONDITION_EFFECT_FIELD_CONTROL,
    PLEB_CONDITION_EFFECT_INSPIRE,
    PLEB_CONDITION_EFFECT_DAMAGE_OVER_TIME,
    PLEB_CONDITION_EFFECT_STUN,
    PLEB_CONDITION_EFFECT_SLEEP,
    PLEB_CONDITION_EFFECT_CONTROL,
    PLEB_CONDITION_EFFECT_CHILL,
    PLEB_CONDITION_EFFECT_COUNT
} pleb_condition_effect;

typedef enum pleb_condition_cure {
    PLEB_CONDITION_CURE_NONE = 0,
    PLEB_CONDITION_CURE_ORDINARY,
    PLEB_CONDITION_CURE_SPECIALIST,
    PLEB_CONDITION_CURE_COUNT
} pleb_condition_cure;

typedef struct pleb_condition_def {
    const char *id;
    const char *name;
    const char *description;
    uint32_t contexts;
    uint32_t ticks;
    pleb_condition_effect effect;
    pleb_condition_cure cure;
    bool resistible;
    int magnitude;
    int period;
} pleb_condition_def;

typedef enum pleb_area_kind {
    PLEB_AREA_TOWN = 0,
    PLEB_AREA_ROAD,
    PLEB_AREA_INTERIOR,
    PLEB_AREA_DUNGEON,
    PLEB_AREA_SPECIAL,
    PLEB_AREA_KIND_COUNT
} pleb_area_kind;

typedef enum pleb_environment_profile {
    PLEB_ENVIRONMENT_NEIGHBORHOOD = 0,
    PLEB_ENVIRONMENT_MERCANTILE,
    PLEB_ENVIRONMENT_CIVIC,
    PLEB_ENVIRONMENT_UNCANNY,
    PLEB_ENVIRONMENT_PROFILE_COUNT
} pleb_environment_profile;

typedef enum pleb_area_ambience {
    PLEB_AREA_AMBIENCE_NEIGHBORHOOD = 0,
    PLEB_AREA_AMBIENCE_MERCANTILE,
    PLEB_AREA_AMBIENCE_CIVIC,
    PLEB_AREA_AMBIENCE_UNCANNY,
    PLEB_AREA_AMBIENCE_MAPLE,
    PLEB_AREA_AMBIENCE_COUNT
} pleb_area_ambience;

typedef enum pleb_area_music {
    PLEB_AREA_MUSIC_TOWN = 0,
    PLEB_AREA_MUSIC_STRANGE,
    PLEB_AREA_MUSIC_COUNT
} pleb_area_music;

typedef enum pleb_battle_motif {
    PLEB_BATTLE_MOTIF_RINGS = 0,
    PLEB_BATTLE_MOTIF_RAILS,
    PLEB_BATTLE_MOTIF_FORMS,
    PLEB_BATTLE_MOTIF_WEATHER,
    PLEB_BATTLE_MOTIF_SIGNAL,
    PLEB_BATTLE_MOTIF_TIDE,
    PLEB_BATTLE_MOTIF_COUNT
} pleb_battle_motif;

typedef struct pleb_battle_visual_def {
    const char *id;
    const char *name;
    pleb_environment_profile environment;
    pleb_battle_motif motif;
} pleb_battle_visual_def;

typedef struct pleb_area_def {
    const char *id;
    const char *name;
    const char *location;
    pleb_area_kind kind;
    pleb_environment_profile environment;
    pleb_area_ambience ambience;
    pleb_area_music music;
    int region;
    bool major_region;
    bool public_interior;
    bool fast_travel;
    int width;
    int height;
    const char *tiles[GAME_WORLD_ROWS];
    int start_x;
    int start_y;
    int destination_x;
    int destination_y;
    int destination_unlock_stage;
    int encounter_stride;
    int encounter_groups[PLEB_MAX_AREA_GROUPS];
    int encounter_group_count;
} pleb_area_def;

typedef struct pleb_item_def {
    const char *id;
    const char *name;
    const char *description;
    pleb_item_kind kind;
    pleb_item_family family;
    uint32_t policies;
    int price;
    int power;
    int defense;
    int accuracy;
    int evasion;
    int resistance;
    int heal_hp;
    int heal_pp;
    uint32_t condition_immunities;
    uint32_t eligible_members;
    int icon_row;
    int icon_column;
    pleb_modifier_kind accepted_modifier;
    pleb_modifier_kind modifier_kind;
    int modifier_percent[PLEB_PARTY_COUNT];
    int transform_result;
    int transform_steps;
    int repair_result;
    int repair_threshold;
    bool cures_condition;
} pleb_item_def;

typedef struct pleb_psi_def {
    const char *id;
    const char *name;
    const char *description;
    int owner;
    int unlock_level;
    int unlock_bond;
    int unlock_stage;
    pleb_power_resource resource;
    int cost;
    pleb_power_consume consume;
    pleb_power_category category;
    const char *family;
    int tier;
    uint32_t contexts;
    int power;
    int accuracy;
    int hits;
    int charges;
    int duration;
    pleb_psi_effect effect;
    pleb_target_mode target;
} pleb_psi_def;

typedef struct pleb_enemy_ai_def {
    const char *id;
    pleb_enemy_target_policy target;
    int strike_weight;
    int mend_weight;
    int rally_weight;
} pleb_enemy_ai_def;

typedef struct pleb_enemy_def {
    const char *id;
    const char *name;
    int max_hp;
    int mood;
    int attack;
    int defense;
    int speed;
    int accuracy;
    int evasion;
    int damage_variance;
    int hits;
    uint32_t psi_immunities;
    pleb_attack_kind attack_kind;
    pleb_dispel_kind dispel;
    pleb_timing_pattern timing;
    pleb_condition inflicts;
    int status_chance;
    int status_resistance;
    int surrender_threshold;
    int ai_profile;
    int phase_profile;
    int phase_hp_percent;
    int support_power;
    pleb_enemy_defeat_effect defeat_effect;
    int defeat_power;
} pleb_enemy_def;

typedef struct pleb_group_def {
    const char *id;
    const char *join_family;
    int enemies[PLEB_ENEMY_SLOTS];
    int enemy_count;
    int cash;
    int xp;
    bool boss;
    bool dangerous;
    bool status_critical;
    int visual_profile;
    int reinforcement_enemy;
    int reinforcement_round;
} pleb_group_def;

typedef struct pleb_field_enemy_def {
    const char *id;
    int area;
    int x;
    int y;
    int groups[PLEB_FIELD_GROUP_POOL_LIMIT];
    int group_count;
    int patrol_radius;
    int notice_radius;
    int leash_radius;
    int pace;
    int flee_level;
    int respawn_steps;
} pleb_field_enemy_def;

typedef struct pleb_movement_mode_def {
    const char *id;
    const char *name;
    pleb_movement_kind kind;
    int steps_per_input;
    int required_stage;
    int required_item;
    uint64_t area_mask;
} pleb_movement_mode_def;

typedef struct pleb_hazard_def {
    const char *id;
    const char *name;
    char tile;
    pleb_hazard_effect effect;
    int power;
    pleb_condition condition;
    int protection_item;
} pleb_hazard_def;

typedef struct pleb_store_entry {
    int item;
    int buy_price;
    int sell_price;
} pleb_store_entry;

typedef struct pleb_object_def {
    const char *id;
    int area;
    int x;
    int y;
    pleb_object_kind kind;
    pleb_script_kind script;
    uint32_t roles;
    const char *check_text;
    int use_item;
    bool consume_item;
    int condition_flag;
    bool condition_set;
    const char *blocked_text;
    int move_x;
    int move_y;
    int required_stage;
    int set_stage;
    int flag;
    bool once;
    int target_area;
    int target_x;
    int target_y;
    int reward_item;
    int reward_cash;
    int actor;
    int join_actor;
    int leave_actor;
    int encounter_group;
    const char *service_id;
    pleb_service_kind service;
    int service_price;
    pleb_store_entry stock[PLEB_MAX_STORE_STOCK];
    int stock_count;
    const char *hints[PLEB_MAX_SERVICE_HINTS];
    int hint_count;
    const char *dialogue[PLEB_MAX_DIALOGUE_LINES];
    int dialogue_count;
    const char *callbacks[PLEB_ARC_CALLBACK_COUNT];
    int callback_count;
} pleb_object_def;

typedef enum pleb_campaign_opcode {
    PLEB_CAMPAIGN_END = 0,
    PLEB_CAMPAIGN_DIALOGUE,
    PLEB_CAMPAIGN_CAMERA,
    PLEB_CAMPAIGN_WAIT,
    PLEB_CAMPAIGN_AUDIO,
    PLEB_CAMPAIGN_EFFECT,
    PLEB_CAMPAIGN_CINEMATIC,
    PLEB_CAMPAIGN_JOIN_PARTY,
    PLEB_CAMPAIGN_LEAVE_PARTY,
    PLEB_CAMPAIGN_SET_FLAG,
    PLEB_CAMPAIGN_CLEAR_FLAG,
    PLEB_CAMPAIGN_SET_VARIABLE,
    PLEB_CAMPAIGN_ADD_VARIABLE,
    PLEB_CAMPAIGN_SET_STAGE,
    PLEB_CAMPAIGN_MILESTONE,
    PLEB_CAMPAIGN_DISCOVER_DESTINATION,
    PLEB_CAMPAIGN_CHOICE,
    PLEB_CAMPAIGN_GIVE_ITEM,
    PLEB_CAMPAIGN_SET_CONDITION,
    PLEB_CAMPAIGN_MOVE,
    PLEB_CAMPAIGN_TRANSITION,
    PLEB_CAMPAIGN_BATTLE,
    PLEB_CAMPAIGN_GIVE_CASH,
    PLEB_CAMPAIGN_COMPLETE,
    PLEB_CAMPAIGN_OPCODE_COUNT
} pleb_campaign_opcode;

typedef enum pleb_campaign_effect {
    PLEB_CAMPAIGN_EFFECT_NONE = 0,
    PLEB_CAMPAIGN_EFFECT_FADE,
    PLEB_CAMPAIGN_EFFECT_PULSE,
    PLEB_CAMPAIGN_EFFECT_SHAKE,
    PLEB_CAMPAIGN_EFFECT_COUNT
} pleb_campaign_effect;

typedef struct pleb_campaign_instruction {
    pleb_campaign_opcode opcode;
    int a;
    int b;
    int c;
    const char *text;
    const char *alternate;
} pleb_campaign_instruction;

typedef struct pleb_campaign_program_def {
    const char *id;
    bool skippable;
    pleb_campaign_instruction
        instructions[PLEB_CAMPAIGN_INSTRUCTION_LIMIT];
    int instruction_count;
} pleb_campaign_program_def;

typedef struct pleb_campaign_milestone_def {
    const char *id;
    const char *name;
    const char *objective;
    uint32_t prerequisites;
    int program;
} pleb_campaign_milestone_def;

typedef struct pleb_campaign_overlay_def {
    const char *id;
    int area;
    int x;
    int y;
    char base_tile;
    char tile;
    uint32_t requires;
    uint32_t forbids;
} pleb_campaign_overlay_def;

extern const pleb_area_def PLEB_AREAS[];
extern const size_t PLEB_AREA_COUNT;
extern const pleb_progression_def PLEB_PROGRESSION;
extern const pleb_member_def PLEB_MEMBERS[];
extern const size_t PLEB_MEMBER_COUNT;
extern const pleb_role_technique_def PLEB_ROLE_TECHNIQUES[];
extern const size_t PLEB_ROLE_TECHNIQUE_DATA_COUNT;
extern const pleb_condition_def PLEB_CONDITIONS[];
extern const size_t PLEB_CONDITION_DATA_COUNT;
extern const pleb_item_def PLEB_ITEMS[];
extern const size_t PLEB_ITEM_COUNT;
extern const pleb_psi_def PLEB_PSI[];
extern const size_t PLEB_PSI_COUNT;
extern const pleb_enemy_ai_def PLEB_ENEMY_AI_PROFILES[];
extern const size_t PLEB_ENEMY_AI_PROFILE_COUNT;
extern const pleb_enemy_def PLEB_ENEMIES[];
extern const size_t PLEB_ENEMY_COUNT;
extern const pleb_battle_visual_def PLEB_BATTLE_VISUALS[];
extern const size_t PLEB_BATTLE_VISUAL_COUNT;
extern const pleb_group_def PLEB_GROUPS[];
extern const size_t PLEB_GROUP_COUNT;
extern const pleb_field_enemy_def PLEB_FIELD_ENEMIES[];
extern const size_t PLEB_FIELD_ENEMY_COUNT;
extern const pleb_movement_mode_def PLEB_MOVEMENT_MODES[];
extern const size_t PLEB_MOVEMENT_MODE_DATA_COUNT;
extern const pleb_hazard_def PLEB_HAZARDS[];
extern const size_t PLEB_HAZARD_COUNT;
extern const pleb_object_def PLEB_OBJECTS[];
extern const size_t PLEB_OBJECT_COUNT;
extern const char *const PLEB_CAMPAIGN_FLAGS[];
extern const size_t PLEB_CAMPAIGN_FLAG_COUNT;
extern const char *const PLEB_CAMPAIGN_VARIABLES[];
extern const size_t PLEB_CAMPAIGN_VARIABLE_COUNT;
extern const pleb_campaign_milestone_def PLEB_CAMPAIGN_MILESTONES[];
extern const size_t PLEB_CAMPAIGN_MILESTONE_COUNT;
extern const pleb_campaign_program_def PLEB_CAMPAIGN_PROGRAMS[];
extern const size_t PLEB_CAMPAIGN_PROGRAM_COUNT;
extern const pleb_campaign_overlay_def PLEB_CAMPAIGN_OVERLAYS[];
extern const size_t PLEB_CAMPAIGN_OVERLAY_COUNT;
extern const uint32_t PLEB_CONTENT_CRC;

const pleb_area_def *pleb_area(int index);
const pleb_member_def *pleb_member(int index);
const pleb_role_technique_def *pleb_role_technique(int index);
int pleb_role_technique_for_member(int member, int ordinal);
int pleb_role_technique_count_for_member(int member);
const pleb_condition_def *pleb_condition_definition(
    pleb_condition condition);
int pleb_growth_value(const pleb_growth_curve *curve, int level);
int pleb_xp_for_level(int level);
const pleb_item_def *pleb_item(int index);
int pleb_item_index(const char *id);
const pleb_psi_def *pleb_psi(int index);
const pleb_enemy_ai_def *pleb_enemy_ai_profile(int index);
const pleb_enemy_def *pleb_enemy(int index);
const pleb_battle_visual_def *pleb_battle_visual(int index);
const pleb_group_def *pleb_group(int index);
const pleb_field_enemy_def *pleb_field_enemy(int index);
int pleb_field_enemy_group(int index, int story_stage);
bool pleb_field_enemy_offers_group(int index, int group_index);
const pleb_movement_mode_def *pleb_movement_mode_definition(int index);
const pleb_hazard_def *pleb_hazard_for_tile(char tile);
const pleb_object_def *pleb_object(int index);
int pleb_object_index(const char *id);
int pleb_object_near(int area, int x, int y);
int pleb_object_near_state(
    int area, int x, int y, uint64_t object_flags);
bool pleb_object_position(
    const pleb_object_def *object, uint64_t object_flags,
    int *x, int *y);
const pleb_campaign_milestone_def *pleb_campaign_milestone(int index);
int pleb_campaign_milestone_index(const char *id);
const pleb_campaign_program_def *pleb_campaign_program(int index);
int pleb_campaign_program_index(const char *id);
const pleb_campaign_overlay_def *pleb_campaign_overlay(int index);
int pleb_psi_for_member(int member, int ordinal);
int pleb_psi_count_for_member(int member);
const char *pleb_attack_kind_name(pleb_attack_kind kind);
const char *pleb_dispel_kind_name(pleb_dispel_kind kind);
bool pleb_content_validate(char *error, size_t error_size);

#endif
