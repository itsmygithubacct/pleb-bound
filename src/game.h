#ifndef PLEB_BOUND_GAME_H
#define PLEB_BOUND_GAME_H

#include "kilix_game_kit.h"
#include "kilix_story.h"
#include "kilix_top_down.h"
#include "kilix_world.h"
#include "kilix_world_top_down.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Twice the SNES 256x224 frame for readable UI, with three world pixels
 * per SNES pixel: sixteen 16px tiles across, fourteen down. Window size
 * changes presentation scale, never the amount of map or its aspect. */
#define GAME_NATIVE_WIDTH 256
#define GAME_NATIVE_HEIGHT 224
#define GAME_LOGICAL_WIDTH (GAME_NATIVE_WIDTH * 2)
#define GAME_LOGICAL_HEIGHT (GAME_NATIVE_HEIGHT * 2)
#define GAME_FIELD_VIEW_WIDTH (GAME_NATIVE_WIDTH * 3)
#define GAME_FIELD_VIEW_HEIGHT (GAME_NATIVE_HEIGHT * 3)
#define GAME_FIELD_TO_UI (2.0f / 3.0f)
#define GAME_HIGH_CONTRAST_BACKGROUND UINT32_C(0x07070a)
#define GAME_FIELD_TILE_PIXELS 48
#define GAME_UPDATE_HZ 30
#define GAME_PRESENT_HZ 60
#define GAME_FIELD_STRIDE_TICKS 6u
#define GAME_FIELD_FOOT_ANCHOR_X 24
#define GAME_FIELD_FOOT_ANCHOR_Y 41
#define GAME_FIELD_FEET_HALF_WIDTH 11
#define GAME_FIELD_FEET_HEIGHT 10
#define GAME_FIELD_SUBCELL_LIMIT (GAME_FIELD_TILE_PIXELS - 1)
#define GAME_FIELD_CAMERA_DEAD_ZONE_X 28
#define GAME_FIELD_CAMERA_DEAD_ZONE_Y 20
#define GAME_WORLD_COLUMNS 40
#define GAME_WORLD_ROWS 24
#define GAME_SAVE_VERSION 22u
#define GAME_SAVE_BYTES 2048u
#define GAME_AUDIO_CUE_COUNT 47u
#define GAME_CAMPAIGN_VARIABLE_SLOTS 8
#define GAME_NOTICE_TICKS 150
#define GAME_NOTICE_FADE_TICKS 20
#define PLEB_PARTY_COUNT 4
#define PLEB_PARTY_NAME_MAX 12
#define PLEB_PARTY_NAME_BYTES (PLEB_PARTY_NAME_MAX + 1)
#define PLEB_PERSONAL_PROMPT_COUNT 2
#define PLEB_PERSONAL_VALUE_MAX 12
#define PLEB_PERSONAL_VALUE_BYTES (PLEB_PERSONAL_VALUE_MAX + 1)
#define PLEB_FOLLOWER_SLOTS (PLEB_PARTY_COUNT + 1)
#define PLEB_GUEST_FOLLOWER_SLOT PLEB_PARTY_COUNT
#define PLEB_ROLE_TUTORIAL_ALL UINT32_C(0x0f)
#define PLEB_ROLE_TECHNIQUES_PER_MEMBER 3
#define PLEB_ROLE_TECHNIQUE_COUNT \
    (PLEB_PARTY_COUNT * PLEB_ROLE_TECHNIQUES_PER_MEMBER)
#define PLEB_ENEMY_SLOTS 3
#define PLEB_FIELD_ENEMY_SLOTS 24
#define PLEB_FIELD_JOIN_RADIUS 5
#define PLEB_FIELD_ENCOUNTER_ACTOR_CAP 2
#define PLEB_FIELD_INSTANT_LEVEL_MARGIN 3
#define PLEB_ACTION_SLOTS (PLEB_PARTY_COUNT + PLEB_ENEMY_SLOTS)
#define PLEB_INVENTORY_COUNT 80
#define PLEB_PERSONAL_INVENTORY_SLOTS 4
#define PLEB_STORAGE_SLOTS 8
#define PLEB_REMOTE_SERVICE_LIMIT 3u
#define PLEB_ITEM_STACK_LIMIT 99
#define PLEB_MAX_MOOD 140
#define PLEB_MAX_LEVEL 20
#define PLEB_MAX_CASH 999999
#define PLEB_MAX_XP 999999
#define PLEB_BATTLE_LOG_LINES 3
#define PLEB_BATTLE_LOG_BYTES 72
#define PLEB_ENEMY_ATTACK_TICKS 14
#define PLEB_ROLLING_HP_TICKS_PER_POINT UINT32_C(2)
#define PLEB_TIMING_OFFSET_MIN (-12)
#define PLEB_TIMING_OFFSET_MAX 12

#define GAME_EXPECTED_SELFTEST_CRC UINT32_C(0xd831e134)
#define GAME_EXPECTED_LONGTEST_CRC UINT32_C(0xd61b9260)
#define GAME_EXPECTED_ROLLING_HP_REPLAY_CRC UINT32_C(0x249742ad)
#define GAME_EXPECTED_FIELD_ACTION_REPLAY_CRC UINT32_C(0xb20fb16f)
#define GAME_EXPECTED_OBJECT_ROLE_REPLAY_CRC UINT32_C(0xb0ae94da)
#define GAME_EXPECTED_FIELD_REPLAY_CRC UINT32_C(0x88f091c5)
#define GAME_EXPECTED_INVENTORY_REPLAY_CRC UINT32_C(0xfd800115)
#define GAME_EXPECTED_SERVICE_REPLAY_CRC UINT32_C(0xe34f2114)
#define GAME_EXPECTED_PROGRESSION_REPLAY_CRC UINT32_C(0xdcc2235c)
#define GAME_EXPECTED_POWER_REPLAY_CRC UINT32_C(0xa2c72d2e)
#define GAME_EXPECTED_CONDITION_REPLAY_CRC UINT32_C(0x3c0d4d00)
#define GAME_EXPECTED_ROLE_REPLAY_CRC UINT32_C(0xd07eecdf)
#define GAME_EXPECTED_BALANCE_REPLAY_CRC UINT32_C(0xc5dc80ea)
#define GAME_EXPECTED_CAMPAIGN_PROFILE_CRC UINT32_C(0x74529e08)
#define GAME_EXPECTED_CAMPAIGN_REPLAY_CRC UINT32_C(0x755f8ceb)
#define GAME_EXPECTED_SIDE_STORY_REPLAY_CRC UINT32_C(0x5aaad36d)
#define GAME_EXPECTED_ENEMY_AI_REPLAY_CRC UINT32_C(0x412da2c0)
#define GAME_EXPECTED_SAVE_SLOT_REPLAY_CRC UINT32_C(0xab693661)
#define GAME_EXPECTED_AUDIO_REPLAY_CRC UINT32_C(0xc89e5951)
#define GAME_EXPECTED_RENDER_CRC UINT32_C(0x12065378)
#define GAME_EXPECTED_RENDER_SUITE_CRC UINT32_C(0x8a031b71)
#define GAME_EXPECTED_RENDER_PERFORMANCE_CRC UINT32_C(0xff80f753)
#define GAME_EXPECTED_ENVIRONMENT_NEIGHBORHOOD_CRC UINT32_C(0x2363ffe9)
#define GAME_EXPECTED_ENVIRONMENT_MERCANTILE_CRC UINT32_C(0xc67be402)
#define GAME_EXPECTED_ENVIRONMENT_CIVIC_CRC UINT32_C(0xfea79309)
#define GAME_EXPECTED_ENVIRONMENT_UNCANNY_CRC UINT32_C(0xbfcd9557)
#define GAME_EXPECTED_ENVIRONMENT_REPLAY_CRC UINT32_C(0x5e362227)

typedef enum game_mode {
    GAME_MODE_WORLD = 0,
    GAME_MODE_ENCOUNTER = 1,
    GAME_MODE_DIALOGUE = 2,
    GAME_MODE_INVENTORY = 3,
    GAME_MODE_COMPLETE = 4,
    GAME_MODE_FORMATION = 5,
    GAME_MODE_TRAVEL = 6,
    GAME_MODE_SERVICE = 7,
    GAME_MODE_POWER = 8,
    GAME_MODE_ROLE = 9,
    GAME_MODE_CAMPAIGN = 10,
    GAME_MODE_CINEMATIC = 11
} game_mode;

typedef enum game_player_facing {
    GAME_PLAYER_DOWN = 0,
    GAME_PLAYER_LEFT = 1,
    GAME_PLAYER_RIGHT = 2,
    GAME_PLAYER_UP = 3
} game_player_facing;

typedef enum pleb_movement_kind {
    PLEB_MOVEMENT_KIND_WALK = 0,
    PLEB_MOVEMENT_KIND_MOUNT,
    PLEB_MOVEMENT_KIND_TRAVEL,
    PLEB_MOVEMENT_KIND_COUNT
} pleb_movement_kind;

typedef enum pleb_movement_mode {
    PLEB_MOVEMENT_WALK = 0,
    PLEB_MOVEMENT_PARCEL_SCOOTER,
    PLEB_MOVEMENT_MOON_TOKEN_FOLD,
    PLEB_MOVEMENT_MODE_COUNT
} pleb_movement_mode;

typedef enum game_event {
    GAME_EVENT_NONE = 0,
    GAME_EVENT_CONFIRM,
    GAME_EVENT_ENCOUNTER,
    GAME_EVENT_SAVE,
    GAME_EVENT_CANCEL,
    GAME_EVENT_ERROR,
    GAME_EVENT_DIALOGUE,
    GAME_EVENT_ITEM,
    GAME_EVENT_EQUIP,
    GAME_EVENT_HEAL,
    GAME_EVENT_STATUS,
    GAME_EVENT_LEVEL,
    GAME_EVENT_PSI,
    GAME_EVENT_HIT,
    GAME_EVENT_CRITICAL,
    GAME_EVENT_VICTORY,
    GAME_EVENT_DOOR,
    GAME_EVENT_PHONE,
    GAME_EVENT_PARTY,
    GAME_EVENT_STRANGE,
    GAME_EVENT_MISS,
    GAME_EVENT_NOTICE,
    GAME_EVENT_PARTY_ADVANTAGE,
    GAME_EVENT_ENEMY_ADVANTAGE,
    GAME_EVENT_ENEMY_JOIN,
    GAME_EVENT_INSTANT_VICTORY,
    GAME_EVENT_STEP,
    GAME_EVENT_CURSOR,
    GAME_EVENT_CHECK,
    GAME_EVENT_CASH,
    GAME_EVENT_TEXT
} game_event;

typedef enum game_audio_cue {
    GAME_AUDIO_CONFIRM = 0,
    GAME_AUDIO_ENCOUNTER,
    GAME_AUDIO_SAVE,
    GAME_AUDIO_CANCEL,
    GAME_AUDIO_ERROR,
    GAME_AUDIO_DIALOGUE,
    GAME_AUDIO_ITEM,
    GAME_AUDIO_EQUIP,
    GAME_AUDIO_HEAL,
    GAME_AUDIO_STATUS,
    GAME_AUDIO_LEVEL,
    GAME_AUDIO_PSI,
    GAME_AUDIO_HIT,
    GAME_AUDIO_CRITICAL,
    GAME_AUDIO_VICTORY,
    GAME_AUDIO_DOOR,
    GAME_AUDIO_PHONE,
    GAME_AUDIO_PARTY,
    GAME_AUDIO_STRANGE,
    GAME_AUDIO_MISS,
    GAME_AUDIO_NOTICE,
    GAME_AUDIO_PARTY_ADVANTAGE,
    GAME_AUDIO_ENEMY_ADVANTAGE,
    GAME_AUDIO_ENEMY_JOIN,
    GAME_AUDIO_INSTANT_VICTORY,
    GAME_AUDIO_ENEMY_ATTACK,
    GAME_AUDIO_STEP,
    GAME_AUDIO_CURSOR,
    GAME_AUDIO_CHECK,
    GAME_AUDIO_CASH,
    GAME_AUDIO_TEXT,
    GAME_AUDIO_ROLLING_DANGER,
    GAME_AUDIO_SURRENDER,
    GAME_AUDIO_DEFEAT,
    GAME_AUDIO_MUSIC_WORLD,
    GAME_AUDIO_MUSIC_BATTLE,
    GAME_AUDIO_MUSIC_BOSS,
    GAME_AUDIO_MUSIC_UI,
    GAME_AUDIO_RECOVERY_STING,
    GAME_AUDIO_MILESTONE_STING,
    GAME_AUDIO_FINALE_STING,
    GAME_AUDIO_DEFEAT_STING,
    GAME_AUDIO_AMBIENCE_NEIGHBORHOOD,
    GAME_AUDIO_AMBIENCE_MERCANTILE,
    GAME_AUDIO_AMBIENCE_CIVIC,
    GAME_AUDIO_AMBIENCE_UNCANNY,
    GAME_AUDIO_AMBIENCE_MAPLE
} game_audio_cue;

typedef enum pleb_audio_state {
    PLEB_AUDIO_STATE_WORLD = 0,
    PLEB_AUDIO_STATE_BATTLE,
    PLEB_AUDIO_STATE_BOSS,
    PLEB_AUDIO_STATE_STRANGE,
    PLEB_AUDIO_STATE_UI,
    PLEB_AUDIO_STATE_RECOVERY,
    PLEB_AUDIO_STATE_MILESTONE,
    PLEB_AUDIO_STATE_DEFEAT,
    PLEB_AUDIO_STATE_COUNT
} pleb_audio_state;

typedef enum pleb_audio_scene {
    PLEB_AUDIO_SCENE_WORLD = 0,
    PLEB_AUDIO_SCENE_BATTLE,
    PLEB_AUDIO_SCENE_BOSS,
    PLEB_AUDIO_SCENE_STRANGE,
    PLEB_AUDIO_SCENE_UI,
    PLEB_AUDIO_SCENE_RECOVERY,
    PLEB_AUDIO_SCENE_MILESTONE,
    PLEB_AUDIO_SCENE_FINALE,
    PLEB_AUDIO_SCENE_DEFEAT,
    PLEB_AUDIO_SCENE_COUNT
} pleb_audio_scene;

typedef enum pleb_audio_ambience {
    PLEB_AUDIO_AMBIENCE_NONE = -1,
    PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD = 0,
    PLEB_AUDIO_AMBIENCE_MERCANTILE,
    PLEB_AUDIO_AMBIENCE_CIVIC,
    PLEB_AUDIO_AMBIENCE_UNCANNY,
    PLEB_AUDIO_AMBIENCE_MAPLE,
    PLEB_AUDIO_AMBIENCE_COUNT
} pleb_audio_ambience;

typedef enum pleb_role {
    PLEB_ROLE_KID = 0,
    PLEB_ROLE_PAL = 1,
    PLEB_ROLE_ODDBALL = 2,
    PLEB_ROLE_INVENTOR = 3
} pleb_role;

typedef enum pleb_stat {
    PLEB_STAT_OFFENSE = 0,
    PLEB_STAT_DEFENSE,
    PLEB_STAT_SPEED,
    PLEB_STAT_NERVE,
    PLEB_STAT_VITALITY,
    PLEB_STAT_INTELLECT,
    PLEB_STAT_LUCK,
    PLEB_STAT_RESISTANCE,
    PLEB_STAT_COUNT
} pleb_stat;

typedef enum pleb_command {
    PLEB_COMMAND_BASH = 0,
    PLEB_COMMAND_PSI = 1,
    PLEB_COMMAND_ITEM = 2,
    PLEB_COMMAND_TALK = 3,
    PLEB_COMMAND_GUARD = 4,
    PLEB_COMMAND_ROLE = 5,
    PLEB_COMMAND_RUN = 6,
    PLEB_COMMAND_AUTO = 7,
    PLEB_COMMAND_COUNT
} pleb_command;

typedef enum pleb_target_mode {
    PLEB_TARGET_SELF = 0,
    PLEB_TARGET_ONE_ALLY,
    PLEB_TARGET_ALL_ALLIES,
    PLEB_TARGET_ONE_ENEMY,
    PLEB_TARGET_ENEMY_GROUP,
    PLEB_TARGET_ALL_ENEMIES,
    PLEB_TARGET_RANDOM,
    PLEB_TARGET_NONE,
    PLEB_TARGET_MODE_COUNT
} pleb_target_mode;

typedef enum pleb_vital_state {
    PLEB_VITAL_READY = 0,
    PLEB_VITAL_MORTAL,
    PLEB_VITAL_UNCONSCIOUS
} pleb_vital_state;

typedef enum pleb_rolling_hp_phase {
    PLEB_ROLLING_HP_OUTSIDE_BATTLE = 0,
    PLEB_ROLLING_HP_COMMAND,
    PLEB_ROLLING_HP_MESSAGE,
    PLEB_ROLLING_HP_ANIMATION,
    PLEB_ROLLING_HP_ENEMY,
    PLEB_ROLLING_HP_TRANSITION,
    PLEB_ROLLING_HP_PHASE_COUNT
} pleb_rolling_hp_phase;

/* Runtime challenge level chosen on the title Settings page. Standard is
 * the authored balance; it is not part of any save codec. */
typedef enum pleb_difficulty {
    PLEB_DIFFICULTY_STANDARD = 0,
    PLEB_DIFFICULTY_RELAXED,
    PLEB_DIFFICULTY_HARD,
    PLEB_DIFFICULTY_COUNT
} pleb_difficulty;

typedef enum pleb_battle_outcome {
    PLEB_BATTLE_OUTCOME_NONE = 0,
    PLEB_BATTLE_OUTCOME_VICTORY,
    PLEB_BATTLE_OUTCOME_SURRENDER,
    PLEB_BATTLE_OUTCOME_ESCAPE,
    PLEB_BATTLE_OUTCOME_DEFEAT,
    PLEB_BATTLE_OUTCOME_COUNT
} pleb_battle_outcome;

typedef enum pleb_encounter_advantage {
    PLEB_ADVANTAGE_NORMAL = 0,
    PLEB_ADVANTAGE_PARTY,
    PLEB_ADVANTAGE_ENEMY,
    PLEB_ADVANTAGE_COUNT
} pleb_encounter_advantage;

typedef enum pleb_field_enemy_mode {
    PLEB_FIELD_IDLE = 0,
    PLEB_FIELD_PATROL,
    PLEB_FIELD_NOTICE,
    PLEB_FIELD_CHASE,
    PLEB_FIELD_FLEE,
    PLEB_FIELD_RETURN,
    PLEB_FIELD_DESPAWN,
    PLEB_FIELD_MODE_COUNT
} pleb_field_enemy_mode;

typedef enum pleb_formation_row {
    PLEB_FORMATION_FRONT = 0,
    PLEB_FORMATION_BACK,
    PLEB_FORMATION_COUNT
} pleb_formation_row;

typedef enum pleb_inventory_verb {
    PLEB_INVENTORY_USE = 0,
    PLEB_INVENTORY_GIVE,
    PLEB_INVENTORY_DROP,
    PLEB_INVENTORY_HELP,
    PLEB_INVENTORY_VERB_COUNT
} pleb_inventory_verb;

typedef enum pleb_inventory_sort {
    PLEB_INVENTORY_SORT_CATALOG = 0,
    PLEB_INVENTORY_SORT_NAME,
    PLEB_INVENTORY_SORT_TYPE,
    PLEB_INVENTORY_SORT_QUANTITY,
    PLEB_INVENTORY_SORT_COUNT
} pleb_inventory_sort;

typedef enum pleb_inventory_filter {
    PLEB_INVENTORY_FILTER_OWNED = 0,
    PLEB_INVENTORY_FILTER_USABLE,
    PLEB_INVENTORY_FILTER_EQUIPMENT,
    PLEB_INVENTORY_FILTER_KEY_GOODS,
    PLEB_INVENTORY_FILTER_ALL,
    PLEB_INVENTORY_FILTER_COUNT
} pleb_inventory_filter;

typedef enum pleb_service_action {
    PLEB_SERVICE_PRIMARY = 0,
    PLEB_SERVICE_SECONDARY,
    PLEB_SERVICE_TERTIARY,
    PLEB_SERVICE_HELP,
    PLEB_SERVICE_ACTION_COUNT
} pleb_service_action;

typedef enum pleb_equipment_slot {
    PLEB_EQUIPMENT_NONE = -1,
    PLEB_EQUIPMENT_WEAPON = 0,
    PLEB_EQUIPMENT_BODY,
    PLEB_EQUIPMENT_HEAD,
    PLEB_EQUIPMENT_CHARM,
    PLEB_EQUIPMENT_SLOT_COUNT
} pleb_equipment_slot;

typedef enum pleb_control {
    PLEB_CONTROL_LEFT = 0,
    PLEB_CONTROL_RIGHT,
    PLEB_CONTROL_UP,
    PLEB_CONTROL_DOWN,
    PLEB_CONTROL_CONFIRM,
    PLEB_CONTROL_CANCEL,
    PLEB_CONTROL_INVENTORY,
    PLEB_CONTROL_USE,
    PLEB_CONTROL_GIVE,
    PLEB_CONTROL_DROP,
    PLEB_CONTROL_HELP,
    PLEB_CONTROL_ROLE,
    PLEB_CONTROL_CHECK,
    PLEB_CONTROL_POWER,
    PLEB_CONTROL_STATUS,
    PLEB_CONTROL_COUNT
} pleb_control;

typedef enum pleb_guest_kind {
    PLEB_GUEST_NONE = -1,
    PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER = 0,
    PLEB_GUEST_KIND_COUNT
} pleb_guest_kind;

typedef enum pleb_condition {
    PLEB_CONDITION_NONE = 0,
    PLEB_CONDITION_BLUE,
    PLEB_CONDITION_STRANGE,
    PLEB_CONDITION_HOMESICK,
    PLEB_CONDITION_DIZZY,
    PLEB_CONDITION_INSPIRED,
    PLEB_CONDITION_NAUSEOUS,
    PLEB_CONDITION_STUNNED,
    PLEB_CONDITION_DROWSY,
    PLEB_CONDITION_REROUTED,
    PLEB_CONDITION_CHILLED,
    PLEB_CONDITION_COUNT
} pleb_condition;

typedef enum pleb_enemy_condition {
    PLEB_ENEMY_NORMAL = 0,
    PLEB_ENEMY_CONFUSED,
    PLEB_ENEMY_ASLEEP,
    PLEB_ENEMY_SURRENDERED,
    PLEB_ENEMY_DEFEATED
} pleb_enemy_condition;

typedef enum pleb_timing_pattern {
    PLEB_TIMING_CENTER = 0,
    PLEB_TIMING_BOUNCE,
    PLEB_TIMING_DOUBLE
} pleb_timing_pattern;

typedef enum pleb_battle_speed {
    PLEB_BATTLE_SPEED_NORMAL = 0,
    PLEB_BATTLE_SPEED_RELAXED,
    PLEB_BATTLE_SPEED_FAST,
    PLEB_BATTLE_SPEED_COUNT
} pleb_battle_speed;

typedef enum pleb_rolling_hp_speed {
    PLEB_ROLLING_HP_SPEED_NORMAL = 0,
    PLEB_ROLLING_HP_SPEED_SLOW,
    PLEB_ROLLING_HP_SPEED_FAST,
    PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE,
    PLEB_ROLLING_HP_SPEED_COUNT
} pleb_rolling_hp_speed;

typedef struct game_profile {
    const char *id;
    const char *title;
    const char *tagline;
    const char *audio_paths[GAME_AUDIO_CUE_COUNT];
    uint32_t background;
    uint32_t panel;
    uint32_t ground;
    uint32_t wall;
    uint32_t hazard;
    uint32_t accent;
    uint32_t player;
    uint32_t enemy;
    uint32_t text;
} game_profile;

typedef struct pleb_party_member {
    int hp;
    int target_hp;
    int max_hp;
    int pp;
    int max_pp;
    int level;
    int xp;
    pleb_condition condition;
    bool guarding;
    uint32_t learned_psi;
    int weapon;
    int body;
    int head;
    int charm;
    int bond;
    int physical_shield;
    int physical_shield_hits;
    int ability_shield;
    int ability_shield_rounds;
    int counter_power;
    int counter_hits;
    int reflect_hits;
} pleb_party_member;

typedef struct pleb_equipment_preview {
    pleb_equipment_slot slot;
    int equipped_item;
    bool owned;
    bool eligible;
    bool return_fits;
    int attack_before;
    int attack_after;
    int defense_before;
    int defense_after;
    int accuracy_before;
    int accuracy_after;
    int evasion_before;
    int evasion_after;
    int resistance_before;
    int resistance_after;
    uint32_t immunities_before;
    uint32_t immunities_after;
} pleb_equipment_preview;

typedef struct pleb_enemy_state {
    int kind;
    int hp;
    int max_hp;
    int mood;
    pleb_enemy_condition condition;
} pleb_enemy_state;

typedef struct pleb_guest_state {
    pleb_guest_kind kind;
    int hp;
    int max_hp;
    uint32_t assists;
    bool active;
} pleb_guest_state;

typedef struct pleb_field_enemy_state {
    int x;
    int y;
    game_player_facing facing;
    pleb_field_enemy_mode mode;
    int wait_steps;
    int respawn_steps;
} pleb_field_enemy_state;

typedef struct pleb_follower_state {
    int x;
    int y;
    game_player_facing facing;
} pleb_follower_state;

/* Presentation-only feedback derived from state changes each update:
 * floating numbers, hit sparks, shake, confetti, level-up banners and
 * footstep dust. Never saved and never read by game rules. */
#define PLEB_FX_POPUP_SLOTS 12
#define PLEB_FX_DUST_SLOTS 8
#define PLEB_FX_POPUP_LIFE 26u
#define PLEB_FX_DUST_LIFE 14u
#define PLEB_FX_CONFETTI_LIFE 54u
#define PLEB_FX_BANNER_LIFE 75u

typedef enum pleb_fx_kind {
    PLEB_FX_DAMAGE = 0,
    PLEB_FX_BIG_DAMAGE,
    PLEB_FX_HEAL,
    PLEB_FX_HURT,
    PLEB_FX_MISS
} pleb_fx_kind;

typedef struct pleb_fx_popup {
    int value;
    uint8_t kind;
    bool on_party;
    int8_t slot;
    uint8_t age;
    bool active;
} pleb_fx_popup;

typedef struct pleb_fx_dust {
    int16_t x;
    int16_t y;
    uint8_t age;
    bool active;
} pleb_fx_dust;

typedef struct pleb_fx_state {
    pleb_fx_popup popups[PLEB_FX_POPUP_SLOTS];
    pleb_fx_dust dust[PLEB_FX_DUST_SLOTS];
    int enemy_hp[PLEB_ENEMY_SLOTS];
    int party_hp[PLEB_PARTY_COUNT];
    int party_level[PLEB_PARTY_COUNT];
    int enemy_count;
    int mode;
    int area;
    int player_x;
    int player_y;
    int standard_ticks;
    int enemy_ticks;
    uint8_t shake;
    uint8_t confetti;
    uint8_t banner;
    int8_t banner_member;
    int banner_level;
    uint32_t serial;
    bool ready;
} pleb_fx_state;

typedef struct game_state {
    int area;
    int player_x;
    int player_y;
    int player_offset_x;
    int player_offset_y;
    int cash;
    int story_stage;
    uint64_t story_flags;
    uint32_t milestone_flags;
    int32_t campaign_variables[GAME_CAMPAIGN_VARIABLE_SLOTS];
    uint64_t campaign_seen;
    uint32_t cinematic_flags;
    uint64_t object_flags;
    uint32_t steps;
    uint32_t tick;
    game_player_facing player_facing;
    pleb_movement_mode movement_mode;
    uint32_t known_destinations;
    int selected_destination;
    uint32_t walk_ticks;
    uint32_t walk_phase;
    int walk_dx_pixels;
    int walk_dy_pixels;
    uint32_t rng;
    game_mode mode;
    game_mode return_mode;
    char party_names[PLEB_PARTY_COUNT][PLEB_PARTY_NAME_BYTES];
    char personal_values[PLEB_PERSONAL_PROMPT_COUNT]
                        [PLEB_PERSONAL_VALUE_BYTES];
    pleb_party_member party[PLEB_PARTY_COUNT];
    uint32_t joined_mask;
    pleb_formation_row formation[PLEB_PARTY_COUNT];
    pleb_guest_state guest;
    int active_member;
    int selected_party;
    int selected_item;
    int inventory_owner;
    int inventory_target;
    pleb_inventory_verb inventory_verb;
    pleb_inventory_sort inventory_sort;
    pleb_inventory_filter inventory_filter;
    int selected_psi[PLEB_PARTY_COUNT];
    int selected_role_technique[PLEB_PARTY_COUNT];
    int personal_inventory[PLEB_PARTY_COUNT][PLEB_INVENTORY_COUNT];
    int group_inventory[PLEB_INVENTORY_COUNT];
    int selected_modifier[PLEB_PARTY_COUNT];
    uint8_t item_age[PLEB_PARTY_COUNT][PLEB_INVENTORY_COUNT];
    uint8_t repair_progress[PLEB_PARTY_COUNT][PLEB_INVENTORY_COUNT];
    uint32_t rest_count;
    int bank_balance;
    int storage_inventory[PLEB_INVENTORY_COUNT];
    uint8_t storage_age[PLEB_INVENTORY_COUNT];
    uint8_t storage_repair_progress[PLEB_INVENTORY_COUNT];
    int checkpoint_area;
    int checkpoint_x;
    int checkpoint_y;
    uint32_t defeat_count;
    uint32_t remote_service_uses;
    bool auto_deposit;
    int service_object;
    int service_cursor;
    int service_owner;
    pleb_service_action service_action;
    pleb_enemy_state enemies[PLEB_ENEMY_SLOTS];
    int enemy_count;
    int target_enemy;
    int encounter_group;
    int battle_round;
    int action_order[PLEB_ACTION_SLOTS];
    int action_scores[PLEB_ACTION_SLOTS];
    int action_order_count;
    int action_order_cursor;
    int run_attempts;
    pleb_battle_outcome last_battle_outcome;
    pleb_encounter_advantage encounter_advantage;
    bool auto_battle;
    pleb_timing_pattern timing_pattern;
    int timing_grade;
    int transition_ticks;
    int dialogue_object;
    int dialogue_line;
    int cinematic_index;
    int campaign_program;
    int campaign_pc;
    int campaign_wait_ticks;
    int campaign_choice;
    int campaign_camera_x;
    int campaign_camera_y;
    int campaign_camera_ticks;
    int campaign_effect;
    int campaign_effect_ticks;
    int scripted_battle_object;
    int flash_ticks;
    int standard_attack_ticks;
    int standard_attack_actor;
    int standard_attack_target;
    int enemy_attack_ticks;
    int enemy_attack_actor;
    int enemy_attack_target;
    int enemy_attack_damage;
    uint32_t event_serial;
    uint32_t role_tutorial_mask;
    pleb_field_enemy_state field_enemies[PLEB_FIELD_ENEMY_SLOTS];
    int field_encounter_enemy;
    uint32_t field_encounter_mask;
    int encounter_cash_reward;
    int encounter_xp_reward;
    pleb_follower_state followers[PLEB_FOLLOWER_SLOTS];
    pleb_battle_speed battle_speed;
    pleb_rolling_hp_speed rolling_hp_speed;
    bool reduced_motion;
    bool high_contrast;
    bool timing_assist;
    int timing_offset_ticks;
    bool campaign_complete;
    bool quit;
    char message[128];
    char battle_log[PLEB_BATTLE_LOG_LINES][PLEB_BATTLE_LOG_BYTES];
    int battle_log_count;
    /* Runtime presentation state; deliberately excluded from save codecs. */
    char notice[128];
    char message_detail[160];
    int notice_ticks;
    bool notice_alert;
    float field_camera_x;
    float field_camera_y;
    int field_camera_area;
    bool field_camera_ready;
    /* Visual tracks do not change collision positions or the save format. */
    ki_td_motion field_motion[PLEB_FOLLOWER_SLOTS];
    ki_td_motion enemy_motion[PLEB_FIELD_ENEMY_SLOTS];
    float camera_previous_x, camera_previous_y;
    double render_alpha;
    int motion_area;
    bool motion_ready;
    pleb_difficulty difficulty;
    pleb_fx_state fx;
} game_state;

void game_fx_step(game_state *game);
void game_field_motion_reset(game_state *game);
void game_field_motion_sync(game_state *game);
void game_field_motion_step(game_state *game);
bool game_field_motion_busy(const game_state *game);
void game_field_actor_position(const game_state *game, int slot,
                               float *x, float *y);

typedef struct pleb_battle_replay_report {
    uint32_t command_mask;
    uint32_t role_mask;
    uint32_t target_mode_mask;
    uint32_t outcome_mask;
    uint32_t advantage_mask;
    uint32_t formation_mask;
    uint32_t defense_mask;
    uint32_t battle_log_mask;
    uint32_t tutorial_mask;
    uint32_t formula_mask;
    uint32_t resistance_mask;
    uint32_t interaction_mask;
    uint32_t usability_mask;
    uint32_t hash;
    int actions;
    int rounds;
    int order_samples;
    int auto_actions;
    int auto_interrupts;
    int usability_questions;
} pleb_battle_replay_report;

typedef struct pleb_rolling_hp_replay_report {
    uint32_t phase_mask;
    uint32_t boundary_mask;
    uint32_t hash;
    int phase_samples;
    int roll_steps;
    int mortal_samples;
} pleb_rolling_hp_replay_report;

typedef struct pleb_field_action_replay_report {
    uint32_t action_mask;
    uint32_t range_mask;
    uint32_t status_mask;
    uint32_t hash;
    int controller_steps;
    int conversations;
    int checks;
    int abilities;
    int goods;
    int equipment;
    int status_views;
} pleb_field_action_replay_report;

typedef struct pleb_object_role_replay_report {
    uint32_t fixture_mask;
    uint32_t behavior_mask;
    uint32_t hash;
    int fixtures;
    int interactions;
    int blocked_interactions;
    int roundtrips;
} pleb_object_role_replay_report;

typedef struct pleb_field_replay_report {
    uint32_t behavior_mask;
    uint32_t advantage_mask;
    uint32_t join_mask;
    uint32_t instant_mask;
    uint32_t follower_mask;
    uint32_t hazard_mask;
    uint32_t movement_mask;
    uint32_t regional_actor_mask;
    uint32_t hash;
    int contacts;
    int joins;
    int instant_victories;
    int follower_steps;
    int follower_transitions;
    int hazard_activations;
    int travels;
    int respawns;
    int safety_samples;
    int fuzz_seeds;
    int fuzz_actions;
    int fuzz_transitions;
    int fuzz_respawns;
    int fuzz_roundtrips;
    int spawn_deferrals;
    int trap_checks;
    int regional_roundtrips;
    int field_group_slots;
    int pooled_groups;
    int public_interiors;
    int interior_roundtrips;
    int interior_interactions;
    int interior_battles;
    int plate_collision_samples;
} pleb_field_replay_report;

typedef struct pleb_inventory_replay_report {
    uint32_t coverage_mask;
    uint32_t hash;
    int operations;
    int capacity_samples;
    int roundtrips;
    int controller_steps;
    int preview_samples;
    int codec_samples;
    int modifier_samples;
    int transform_samples;
    int repair_samples;
    int policy_samples;
    int rest_samples;
    int sort_samples;
    int filter_samples;
    int batch_transfers;
    int loadout_members;
} pleb_inventory_replay_report;

typedef struct pleb_service_replay_report {
    uint32_t coverage_mask;
    uint32_t hash;
    int operations;
    int catalog_items;
    int equipment_items;
    int service_points;
    int store_points;
    int stocked_goods;
    int catalog_transactions;
    int store_transactions;
    int bank_transactions;
    int storage_transfers;
    int treatments;
    int hints;
    int remote_calls;
    int defeats;
    int roundtrips;
    int economy_cycles;
} pleb_service_replay_report;

typedef struct pleb_progression_replay_report {
    uint32_t coverage_mask;
    uint32_t hash;
    int level_samples;
    int stat_samples;
    int derived_samples;
    int reward_samples;
    int unlock_samples;
    int nerve_samples;
    int roundtrips;
} pleb_progression_replay_report;

typedef struct pleb_power_replay_report {
    uint32_t coverage_mask;
    uint32_t hash;
    int powers;
    int categories;
    int families;
    int tier_samples;
    int unlock_samples;
    int battle_samples;
    int field_samples;
    int recovery_samples;
    int cost_samples;
    int roundtrips;
} pleb_power_replay_report;

typedef struct pleb_condition_replay_report {
    uint32_t coverage_mask;
    uint32_t hash;
    int conditions;
    int apply_samples;
    int resist_samples;
    int tick_samples;
    int ui_samples;
    int battle_samples;
    int field_samples;
    int cure_samples;
    int roundtrips;
    int vital_samples;
} pleb_condition_replay_report;

typedef struct pleb_role_replay_report {
    uint32_t coverage_mask;
    uint32_t owner_mask;
    uint32_t target_mask;
    uint32_t effect_mask;
    uint32_t hash;
    int techniques;
    int families;
    int unlock_samples;
    int target_samples;
    int effect_samples;
    int controller_steps;
    int invalidation_samples;
    int auto_samples;
    int roundtrips;
} pleb_role_replay_report;

typedef struct pleb_balance_replay_report {
    uint32_t coverage_mask;
    uint32_t role_mask;
    uint32_t route_mask;
    uint32_t hash;
    int identity_samples;
    int resource_samples;
    int goods_samples;
    int rescue_samples;
    int mood_samples;
    int condition_samples;
    int role_samples;
    int bond_samples;
    int route_samples;
} pleb_balance_replay_report;

typedef enum pleb_campaign_profile {
    PLEB_CAMPAIGN_PROFILE_ORDINARY = 0,
    PLEB_CAMPAIGN_PROFILE_LOW_LEVEL = 1,
    PLEB_CAMPAIGN_PROFILE_COMPLETIONIST = 2,
    PLEB_CAMPAIGN_PROFILE_CONDITION_HEAVY = 3,
    PLEB_CAMPAIGN_PROFILE_COUNT = 4
} pleb_campaign_profile;

typedef struct pleb_campaign_profile_metrics {
    uint32_t seed;
    uint32_t state_hash;
    uint32_t milestone_mask;
    int completed;
    int encounters;
    int normal_approaches;
    int party_openings;
    int enemy_ambushes;
    int rolling_rescues;
    int pp_spent;
    int goods_used;
    int surrenders;
    int forceful_victories;
    int inventory_rejections;
    int defeats;
    int level_gain;
    int final_level_sum;
    int optional_stories;
    int optional_bosses;
    int conditions_applied;
    int conditions_cured;
    int save_roundtrips;
} pleb_campaign_profile_metrics;

typedef struct pleb_campaign_profile_report {
    uint32_t schema_version;
    uint32_t category_mask;
    uint32_t profile_mask;
    uint32_t hash;
    pleb_campaign_profile_metrics profiles[
        PLEB_CAMPAIGN_PROFILE_COUNT];
} pleb_campaign_profile_report;

typedef struct pleb_campaign_replay_report {
    uint32_t coverage_mask;
    uint32_t opcode_mask;
    uint32_t milestone_mask;
    uint32_t overlay_mask;
    uint32_t boundary_mask;
    uint32_t area_mask;
    uint32_t hash;
    int programs;
    int instructions;
    int roundtrips;
    int separations;
    int skips;
    int battles;
    int gate_checks;
    int traversal_steps;
} pleb_campaign_replay_report;

typedef struct pleb_side_story_replay_report {
    uint32_t coverage_mask;
    uint32_t callback_mask;
    uint32_t region_mask;
    uint32_t hash;
    int stories;
    int callback_samples;
    int repeat_interactions;
    int roundtrips;
} pleb_side_story_replay_report;

typedef struct pleb_enemy_ai_replay_report {
    uint32_t coverage_mask;
    uint32_t profile_mask;
    uint32_t target_mask;
    uint32_t action_mask;
    uint32_t defeat_mask;
    uint32_t hash;
    int profiles;
    int enemies;
    int phases;
    int target_samples;
    int action_samples;
    int defeat_samples;
    int reinforcements;
    int roundtrips;
} pleb_enemy_ai_replay_report;

#define GAME_REPLAY_ROLE_CATALOG UINT32_C(1)
#define GAME_REPLAY_ROLE_UNLOCKS UINT32_C(2)
#define GAME_REPLAY_ROLE_TARGETS UINT32_C(4)
#define GAME_REPLAY_ROLE_CANCEL UINT32_C(8)
#define GAME_REPLAY_ROLE_INVALIDATION UINT32_C(16)
#define GAME_REPLAY_ROLE_EFFECTS UINT32_C(32)
#define GAME_REPLAY_ROLE_ITEM UINT32_C(64)
#define GAME_REPLAY_ROLE_AUTO UINT32_C(128)
#define GAME_REPLAY_ROLE_SAVE UINT32_C(256)
#define GAME_REPLAY_ROLE_UI UINT32_C(512)
#define GAME_REPLAY_ROLE_ALL UINT32_C(1023)

#define GAME_REPLAY_BALANCE_IDENTITY UINT32_C(1)
#define GAME_REPLAY_BALANCE_RESOURCE UINT32_C(2)
#define GAME_REPLAY_BALANCE_GOODS UINT32_C(4)
#define GAME_REPLAY_BALANCE_RESCUE UINT32_C(8)
#define GAME_REPLAY_BALANCE_MOOD UINT32_C(16)
#define GAME_REPLAY_BALANCE_CONDITION UINT32_C(32)
#define GAME_REPLAY_BALANCE_ROLE UINT32_C(64)
#define GAME_REPLAY_BALANCE_BOND UINT32_C(128)
#define GAME_REPLAY_BALANCE_ROUTE UINT32_C(256)
#define GAME_REPLAY_BALANCE_UI UINT32_C(512)
#define GAME_REPLAY_BALANCE_ALL UINT32_C(1023)

#define GAME_REPLAY_ROLLING_CADENCE UINT32_C(1)
#define GAME_REPLAY_ROLLING_PRECEDENCE UINT32_C(2)
#define GAME_REPLAY_ROLLING_ROLE_MENU UINT32_C(4)
#define GAME_REPLAY_ROLLING_RESCUE UINT32_C(8)
#define GAME_REPLAY_ROLLING_MULTI_HIT UINT32_C(16)
#define GAME_REPLAY_ROLLING_FAILURE UINT32_C(32)
#define GAME_REPLAY_ROLLING_HEAL_CAP UINT32_C(64)
#define GAME_REPLAY_ROLLING_BATTLE_END UINT32_C(128)
#define GAME_REPLAY_ROLLING_ALL UINT32_C(255)

#define GAME_REPLAY_FIELD_ACTION_CONVERSE UINT32_C(1)
#define GAME_REPLAY_FIELD_ACTION_CHECK UINT32_C(2)
#define GAME_REPLAY_FIELD_ACTION_ABILITY UINT32_C(4)
#define GAME_REPLAY_FIELD_ACTION_GOODS UINT32_C(8)
#define GAME_REPLAY_FIELD_ACTION_EQUIPMENT UINT32_C(16)
#define GAME_REPLAY_FIELD_ACTION_STATUS UINT32_C(32)
#define GAME_REPLAY_FIELD_ACTION_ALL UINT32_C(63)
#define GAME_REPLAY_FIELD_ACTION_RANGE_ALL UINT32_C(4095)

#define GAME_REPLAY_OBJECT_TALK UINT32_C(1)
#define GAME_REPLAY_OBJECT_CHECK UINT32_C(2)
#define GAME_REPLAY_OBJECT_ITEM_USE UINT32_C(4)
#define GAME_REPLAY_OBJECT_CONDITIONAL UINT32_C(8)
#define GAME_REPLAY_OBJECT_MOVEMENT UINT32_C(16)
#define GAME_REPLAY_OBJECT_CONTAINER UINT32_C(32)
#define GAME_REPLAY_OBJECT_DOOR UINT32_C(64)
#define GAME_REPLAY_OBJECT_SWITCH UINT32_C(128)
#define GAME_REPLAY_OBJECT_SEQUENCE UINT32_C(256)
#define GAME_REPLAY_OBJECT_ALL UINT32_C(511)

#define GAME_REPLAY_STATUS_LEVEL UINT32_C(1)
#define GAME_REPLAY_STATUS_CONDITION UINT32_C(2)
#define GAME_REPLAY_STATUS_HP UINT32_C(4)
#define GAME_REPLAY_STATUS_PP UINT32_C(8)
#define GAME_REPLAY_STATUS_XP UINT32_C(16)
#define GAME_REPLAY_STATUS_STATS UINT32_C(32)
#define GAME_REPLAY_STATUS_DERIVED UINT32_C(64)
#define GAME_REPLAY_STATUS_EQUIPMENT UINT32_C(128)
#define GAME_REPLAY_STATUS_ROLE UINT32_C(256)
#define GAME_REPLAY_STATUS_TRAIT UINT32_C(512)
#define GAME_REPLAY_STATUS_ALL UINT32_C(1023)

#define GAME_TELEMETRY_ENCOUNTER_APPROACH UINT32_C(1)
#define GAME_TELEMETRY_ROLLING_RESCUE UINT32_C(2)
#define GAME_TELEMETRY_RESOURCES UINT32_C(4)
#define GAME_TELEMETRY_MOOD_OUTCOME UINT32_C(8)
#define GAME_TELEMETRY_INVENTORY_FRICTION UINT32_C(16)
#define GAME_TELEMETRY_DEFEAT UINT32_C(32)
#define GAME_TELEMETRY_PROGRESSION UINT32_C(64)
#define GAME_TELEMETRY_ALL UINT32_C(127)

#define GAME_REPLAY_CAMPAIGN_CATALOG UINT32_C(1)
#define GAME_REPLAY_CAMPAIGN_GRAPH UINT32_C(2)
#define GAME_REPLAY_CAMPAIGN_OPCODES UINT32_C(4)
#define GAME_REPLAY_CAMPAIGN_STATE UINT32_C(8)
#define GAME_REPLAY_CAMPAIGN_OVERLAYS UINT32_C(16)
#define GAME_REPLAY_CAMPAIGN_SEPARATION UINT32_C(32)
#define GAME_REPLAY_CAMPAIGN_SKIP UINT32_C(64)
#define GAME_REPLAY_CAMPAIGN_RESUME UINT32_C(128)
#define GAME_REPLAY_CAMPAIGN_BATTLE UINT32_C(256)
#define GAME_REPLAY_CAMPAIGN_FINALE UINT32_C(512)
#define GAME_REPLAY_CAMPAIGN_OBJECTIVE UINT32_C(1024)
#define GAME_REPLAY_CAMPAIGN_TRAVERSAL UINT32_C(2048)
#define GAME_REPLAY_CAMPAIGN_ALL UINT32_C(4095)

#define GAME_REPLAY_ENEMY_AI_CATALOG UINT32_C(1)
#define GAME_REPLAY_ENEMY_AI_TARGETS UINT32_C(2)
#define GAME_REPLAY_ENEMY_AI_ACTIONS UINT32_C(4)
#define GAME_REPLAY_ENEMY_AI_PHASES UINT32_C(8)
#define GAME_REPLAY_ENEMY_AI_DEFEATS UINT32_C(16)
#define GAME_REPLAY_ENEMY_AI_CALLS UINT32_C(32)
#define GAME_REPLAY_ENEMY_AI_SAVE UINT32_C(64)
#define GAME_REPLAY_ENEMY_AI_UI UINT32_C(128)
#define GAME_REPLAY_ENEMY_AI_ALL UINT32_C(255)

typedef struct pleb_audio_replay_report {
    uint32_t state_mask;
    uint32_t scene_mask;
    uint32_t ambience_mask;
    uint32_t bus_mask;
    uint32_t transition_mask;
    uint32_t loop_mask;
    uint32_t duck_mask;
    uint32_t fade_mask;
    uint32_t settings_mask;
    int state_transitions;
    int scene_transitions;
    int ambience_transitions;
    int events;
    int updates;
    uint32_t hash;
} pleb_audio_replay_report;

typedef struct pleb_render_allocation_probe {
    void *context;
    void (*set_active)(void *context, bool active);
    size_t (*operation_count)(void *context);
} pleb_render_allocation_probe;

typedef struct pleb_render_performance_report {
    uint32_t size_mask;
    uint32_t scale_mask;
    uint32_t class_mask;
    uint32_t visual_mask;
    uint32_t access_mask;
    uint32_t effect_mask;
    uint32_t asset_mask;
    uint32_t hash;
    int frames;
    int world_frames;
    int battle_frames;
    int interface_frames;
    int cinematic_frames;
    int effect_frames;
    int fallback_frames;
    int timing_samples;
    int64_t average_ns;
    int64_t p95_ns;
    int64_t worst_ns;
    size_t allocation_operations;
} pleb_render_performance_report;

typedef struct game_audio {
    kilix_game_audio runtime;
    pleb_audio_state state;
    pleb_audio_state persistent_state;
    pleb_audio_scene scene;
    pleb_audio_ambience ambience;
    pleb_audio_ambience persistent_ambience;
    pleb_audio_ambience pending_ambience;
    int ambience_voice;
    float master_gain;
    float music_gain;
    float effects_gain;
    float ambience_gain;
    float ambience_target;
    float duck_gain;
    float transient_seconds;
    float duck_seconds;
    uint32_t observed_milestones;
    uint32_t state_transitions;
    uint32_t scene_transitions;
    uint32_t ambience_transitions;
    int observed_enemy_attack_ticks;
    uint32_t observed_defeat_count;
    uint32_t observed_surrender_mask;
    game_audio_cue last_cue;
    kilix_game_audio_bus last_bus;
    bool observed_complete;
    bool observed_rolling_danger;
    bool area_strange_music;
    bool ambience_fading_out;
    bool synced;
} game_audio;

struct pleb_input_system;

typedef struct game_graphics game_graphics;

extern const game_profile GAME_PROFILE;

const char *game_party_name(int index);
const char *game_custom_party_name(const game_state *game, int index);
bool game_set_party_name(game_state *game, int index, const char *name);
bool game_party_name_is_valid(const char *name);
const char *game_personal_prompt_name(int index);
const char *game_personal_value(const game_state *game, int index);
bool game_set_personal_value(
    game_state *game, int index, const char *value);
bool game_personal_value_is_valid(const char *value);
const char *game_role_name(int index);
const char *game_role_command_name(int index);
const char *game_role_tutorial_prompt(int index);
const char *game_selected_role_technique_name(const game_state *game);
const char *game_stat_name(pleb_stat stat);
const char *game_power_category_name(int category);
bool game_role_tutorial_seen(const game_state *game, int index);
bool game_role_technique_unlocked(
    const game_state *game, int technique_index);
bool game_role_technique_usable(
    const game_state *game, int technique_index);
const char *game_guest_name(pleb_guest_kind kind);
const char *game_condition_name(pleb_condition condition);
const char *game_enemy_condition_name(pleb_enemy_condition condition);
const char *game_target_mode_name(pleb_target_mode mode);
const char *game_vital_state_name(pleb_vital_state state);
const char *game_rolling_hp_phase_name(pleb_rolling_hp_phase phase);
const char *game_encounter_advantage_name(pleb_encounter_advantage advantage);
const char *game_field_enemy_mode_name(pleb_field_enemy_mode mode);
const char *game_formation_name(pleb_formation_row row);
const char *game_movement_mode_name(pleb_movement_mode mode);
const char *game_service_action_name(pleb_service_action action);
const char *game_campaign_profile_name(pleb_campaign_profile profile);
const char *game_area_name(const game_state *game);
const char *game_selected_psi_name(const game_state *game);
pleb_vital_state game_member_vital_state(const game_state *game,
                                         int party_index);
pleb_rolling_hp_phase game_rolling_hp_phase(const game_state *game);
bool game_rolling_hp_phase_advances(pleb_rolling_hp_phase phase);
int game_escape_chance(const game_state *game);
int game_timing_phase(const game_state *game, int period);
int game_timing_grade(const game_state *game);
int game_standard_bash_damage(const game_state *game, int party_index,
                              int enemy_index, int timing_grade);
int game_member_accuracy(const game_state *game, int party_index);
int game_member_evasion(const game_state *game, int party_index);
int game_member_stat_at_level(int party_index, pleb_stat stat, int level);
int game_member_stat(const game_state *game, int party_index,
                     pleb_stat stat);
int game_member_offense(const game_state *game, int party_index);
int game_member_defense(const game_state *game, int party_index);
int game_member_speed(const game_state *game, int party_index);
int game_member_resistance(const game_state *game, int party_index);
int game_member_critical_chance(const game_state *game, int party_index,
                                int timing_grade);
int game_member_survival_chance(const game_state *game, int party_index);
int game_member_xp_to_next(const game_state *game, int party_index);
bool game_member_condition_immune(const game_state *game, int party_index,
                                  pleb_condition condition);
bool game_field_enemies_can_join(const game_state *game, int source_index,
                                 int candidate_index);
bool game_field_instant_victory_eligible(
    const game_state *game, int field_index,
    pleb_encounter_advantage advantage);
bool game_destination_known(const game_state *game, int destination);
char game_world_tile(const game_state *game, int area, int x, int y);

/* Parked vehicles painted over Maple Loop. Each one is drawn from its own
 * sprite at draw_* (world pixels) and blocks movement over solid_*, the
 * sprite's opaque bounds, so the party walks around it rather than through
 * it. Cells whose standing feet box overlaps a solid footprint are not
 * walkable for anyone (player, followers, field enemies, landings). */
typedef struct game_field_vehicle {
    int area;
    int sprite; /* 0 = bus, 1 = car */
    int draw_x;
    int draw_bottom;
    int draw_width;
    int draw_height;
    int solid_left;
    int solid_top;
    int solid_right;
    int solid_bottom;
} game_field_vehicle;

size_t game_field_vehicle_count(void);
const game_field_vehicle *game_field_vehicle_at(size_t index);
bool game_field_vehicle_blocks_cell(int area, int x, int y);
int game_campaign_next_milestone(const game_state *game);
const char *game_campaign_objective(const game_state *game);
int game_inventory_quantity(const game_state *game, int owner, int item);
int game_inventory_used_slots(const game_state *game, int owner);
const char *game_inventory_sort_name(pleb_inventory_sort sort);
const char *game_inventory_filter_name(pleb_inventory_filter filter);
int game_inventory_visible_items(
    const game_state *game, int items[PLEB_INVENTORY_COUNT]);
int game_storage_used_slots(const game_state *game);
const char *game_equipment_slot_name(pleb_equipment_slot slot);
bool game_equipment_preview(const game_state *game, int owner, int item,
                            pleb_equipment_preview *preview);

void game_init(game_state *game);
void game_update(game_state *game);
/* Raise a transient, contextual notice for the ordinary field presentation.
 * Alert notices report a failure the player must act on; the rest confirm
 * that something succeeded. */
void game_post_notice(game_state *game, const char *text, bool alert);
game_event game_move(game_state *game, int dx, int dy);
game_event game_action(game_state *game);
game_event game_check(game_state *game);
game_event game_battle_command(game_state *game, pleb_command command);
game_event game_standard_attack(game_state *game);
game_event game_begin_encounter(game_state *game);
game_event game_begin_group(game_state *game, int group_index,
                            int scripted_object);
game_event game_begin_group_with_advantage(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage);
game_event game_back(game_state *game);
game_event game_target_next(game_state *game, int direction);
game_event game_cycle_psi(game_state *game, int direction);
game_event game_toggle_role(game_state *game);
game_event game_role_move(game_state *game, int dx, int dy);
game_event game_toggle_power(game_state *game);
game_event game_power_cycle_owner(game_state *game, int direction);
game_event game_power_move(game_state *game, int dx, int dy);
game_event game_toggle_inventory(game_state *game);
game_event game_menu_move(game_state *game, int dx, int dy);
game_event game_inventory_select_verb(
    game_state *game, pleb_inventory_verb verb);
game_event game_inventory_cycle_sort(game_state *game, int direction);
game_event game_inventory_cycle_filter(game_state *game, int direction);
game_event game_inventory_distribute_selected(game_state *game);
game_event game_service_select_action(
    game_state *game, pleb_service_action action);
game_event game_apply_control(game_state *game, pleb_control control);
game_event game_toggle_movement_mode(game_state *game);
game_event game_toggle_travel(game_state *game);
game_event game_travel_move(game_state *game, int direction);
game_event game_toggle_formation(game_state *game);
game_event game_formation_move(game_state *game, int dx, int dy);
game_event game_toggle_accessibility(game_state *game, int option);
bool game_campaign_start(game_state *game, int milestone);
game_event game_campaign_skip(game_state *game);
bool game_party_join(game_state *game, int member_index);
bool game_party_leave(game_state *game, int member_index);
bool game_guest_join(game_state *game, pleb_guest_kind kind);
bool game_guest_leave(game_state *game);
void game_autopilot(game_state *game);
bool game_validate(const game_state *game, char *error, size_t error_size);
bool game_genre_selftest(char *error, size_t error_size);
bool game_long_campaign_test(uint32_t ticks, uint32_t *hash,
                             char *error, size_t error_size);
bool game_battle_replay_test(pleb_battle_replay_report *report,
                             char *error, size_t error_size);
bool game_rolling_hp_replay_test(
    pleb_rolling_hp_replay_report *report,
    char *error, size_t error_size);
bool game_field_action_replay_test(
    pleb_field_action_replay_report *report,
    char *error, size_t error_size);
bool game_object_role_replay_test(
    pleb_object_role_replay_report *report,
    char *error, size_t error_size);
bool game_field_replay_test(pleb_field_replay_report *report,
                            char *error, size_t error_size);
bool game_inventory_replay_test(pleb_inventory_replay_report *report,
                                char *error, size_t error_size);
bool game_service_replay_test(pleb_service_replay_report *report,
                              char *error, size_t error_size);
bool game_progression_replay_test(
    pleb_progression_replay_report *report,
    char *error, size_t error_size);
bool game_power_replay_test(
    pleb_power_replay_report *report,
    char *error, size_t error_size);
bool game_condition_replay_test(
    pleb_condition_replay_report *report,
    char *error, size_t error_size);
bool game_role_replay_test(
    pleb_role_replay_report *report,
    char *error, size_t error_size);
bool game_balance_replay_test(
    pleb_balance_replay_report *report,
    char *error, size_t error_size);
bool game_campaign_profile_replay_test(
    pleb_campaign_profile_report *report,
    char *error, size_t error_size);
bool game_campaign_replay_test(
    pleb_campaign_replay_report *report,
    char *error, size_t error_size);
bool game_side_story_replay_test(
    pleb_side_story_replay_report *report,
    char *error, size_t error_size);
bool game_enemy_ai_replay_test(
    pleb_enemy_ai_replay_report *report,
    char *error, size_t error_size);

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES]);
bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size);
kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game);
kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game);

bool game_audio_init(game_audio *audio, bool live);
void game_audio_set_levels(game_audio *audio, int master, int music,
                           int effects);
void game_audio_play(game_audio *audio, game_audio_cue cue);
void game_audio_notify(game_audio *audio, const game_state *game,
                       game_event event);
void game_audio_sync(game_audio *audio, const game_state *game,
                     bool ui_open);
void game_audio_update(game_audio *audio, float seconds);
void game_audio_shutdown(game_audio *audio);
bool game_audio_selftest(void);
bool game_audio_assets_selftest(size_t *loaded_cues);
bool game_audio_replay_test(pleb_audio_replay_report *report,
                            char *error, size_t error_size);

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics);
bool game_render_with_input(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics,
    const struct pleb_input_system *input);
bool game_render_performance_test(
    bool enforce_timing,
    const pleb_render_allocation_probe *allocation_probe,
    pleb_render_performance_report *report,
    char *error, size_t error_size);

#endif
