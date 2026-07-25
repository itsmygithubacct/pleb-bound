#include "game.h"

#include "cinematics.h"
#include "content.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

#define GAME_SAVE_MAGIC UINT32_C(0x42454c50)
#define GAME_V2_BYTES 160u
#define GAME_V2_PARTY_COUNT 3
#define GAME_V3_VERSION UINT32_C(3)
#define GAME_V3_BYTES 512u
#define GAME_V3_PARTY_COUNT 3
#define GAME_V4_VERSION UINT32_C(4)
#define GAME_V4_BYTES 768u
#define GAME_V4_USED_BYTES 492u
#define GAME_V5_VERSION UINT32_C(5)
#define GAME_V5_USED_BYTES \
    (GAME_V4_USED_BYTES + (PLEB_ACTION_SLOTS + 4u) * 4u)
#define GAME_V6_VERSION UINT32_C(6)
#define GAME_V6_USED_BYTES \
    (GAME_V5_USED_BYTES + (PLEB_ACTION_SLOTS + 1u) * 4u)
#define GAME_V7_VERSION UINT32_C(7)
#define GAME_V7_USED_BYTES \
    (GAME_V6_USED_BYTES + (PLEB_PARTY_COUNT + 1u) * 4u)
#define GAME_DEFENSE_FIELDS_PER_MEMBER 7u
#define GAME_V8_VERSION UINT32_C(8)
#define GAME_V8_USED_BYTES \
    (GAME_V7_USED_BYTES + \
     PLEB_PARTY_COUNT * GAME_DEFENSE_FIELDS_PER_MEMBER * 4u)
#define GAME_V9_VERSION UINT32_C(9)
#define GAME_V9_USED_BYTES (GAME_V8_USED_BYTES + 4u)
#define GAME_V9_BYTES GAME_V4_BYTES
#define GAME_FIELD_FIELDS_PER_ENEMY 6u
#define GAME_LEGACY_FIELD_ENEMY_SLOTS 8u
#define GAME_V10_VERSION UINT32_C(10)
#define GAME_V10_BYTES 1024u
#define GAME_V10_FIELD_ENEMY_COUNT 7
#define GAME_V10_USED_BYTES \
    (GAME_V9_USED_BYTES + \
     GAME_LEGACY_FIELD_ENEMY_SLOTS * \
         GAME_FIELD_FIELDS_PER_ENEMY * 4u + 4u)
#define GAME_V11_VERSION UINT32_C(11)
#define GAME_V11_BYTES 1024u
#define GAME_V11_USED_BYTES (GAME_V10_USED_BYTES + 3u * 4u)
#define GAME_FOLLOWER_FIELDS_PER_SLOT 3u
#define GAME_V12_VERSION UINT32_C(12)
#define GAME_V12_BYTES 1024u
#define GAME_V12_USED_BYTES \
    (GAME_V11_USED_BYTES + \
     PLEB_FOLLOWER_SLOTS * GAME_FOLLOWER_FIELDS_PER_SLOT * 4u)
#define GAME_V13_VERSION UINT32_C(13)
#define GAME_V13_BYTES 1024u
#define GAME_V13_USED_BYTES (GAME_V12_USED_BYTES + 3u * 4u)
#define GAME_V14_VERSION UINT32_C(14)
#define GAME_V14_BYTES 1024u
#define GAME_V14_INVENTORY_COUNT 8
#define GAME_V14_PERSONAL_BYTES \
    (PLEB_PARTY_COUNT * GAME_V14_INVENTORY_COUNT)
#define GAME_V14_USED_BYTES \
    (GAME_V13_USED_BYTES + GAME_V14_PERSONAL_BYTES + 3u)
#define GAME_V15_VERSION UINT32_C(15)
#define GAME_V15_BYTES 1024u
#define GAME_V15_INVENTORY_COUNT 10
#define GAME_V15_GROUP_STACK_SLOTS \
    (GAME_V14_INVENTORY_COUNT * 4u / 2u)
#define GAME_V15_PERSONAL_BYTES \
    (PLEB_PARTY_COUNT * PLEB_PERSONAL_INVENTORY_SLOTS * 2u)
#define GAME_V15_USED_BYTES \
    (GAME_V13_USED_BYTES + GAME_V15_PERSONAL_BYTES + 3u)
#define GAME_V16_VERSION UINT32_C(16)
#define GAME_V16_LIFECYCLE_SLOTS \
    (PLEB_PARTY_COUNT * PLEB_PERSONAL_INVENTORY_SLOTS)
#define GAME_V16_LIFECYCLE_BYTES \
    (GAME_V16_LIFECYCLE_SLOTS * 4u)
#define GAME_V16_USED_BYTES \
    (GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + \
     GAME_V16_LIFECYCLE_BYTES)
#define GAME_V17_VERSION UINT32_C(17)
#define GAME_V17_STORAGE_BYTES (PLEB_STORAGE_SLOTS * 4u)
#define GAME_V17_USED_BYTES \
    (GAME_V16_USED_BYTES + 11u * 4u + GAME_V17_STORAGE_BYTES)
#define GAME_V18_VERSION UINT32_C(18)
#define GAME_V18_CAMPAIGN_FIELDS 13u
#define GAME_V18_USED_BYTES \
    (GAME_V17_USED_BYTES + \
     GAME_CAMPAIGN_VARIABLE_SLOTS * 4u + \
     GAME_V18_CAMPAIGN_FIELDS * 4u)
#define GAME_V19_VERSION UINT32_C(19)
#define GAME_V19_USED_BYTES \
    (GAME_V18_USED_BYTES + \
     (PLEB_FIELD_ENEMY_SLOTS - GAME_LEGACY_FIELD_ENEMY_SLOTS) * \
         GAME_FIELD_FIELDS_PER_ENEMY * 4u)
#define GAME_V20_VERSION UINT32_C(20)
#define GAME_V20_NAME_BYTES \
    (PLEB_PARTY_COUNT * PLEB_PARTY_NAME_BYTES)
#define GAME_V20_USED_BYTES \
    (GAME_V19_USED_BYTES + GAME_V20_NAME_BYTES)
#define GAME_MODERN_PARTY_OFFSET 192u
#define GAME_MODERN_MEMBER_BYTES 52u
#define GAME_MODERN_MEMBER_XP_OFFSET 16u
#define GAME_FIELD_CELL_COUNT \
    ((size_t)GAME_WORLD_COLUMNS * (size_t)GAME_WORLD_ROWS)
#define GAME_LEGACY_MAGIC UINT32_C(0x3147524b)
#define GAME_LEGACY_BYTES 40u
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
#define GAME_REPLAY_PHYSICAL_SHIELD UINT32_C(1)
#define GAME_REPLAY_ABILITY_SHIELD UINT32_C(2)
#define GAME_REPLAY_COUNTER UINT32_C(4)
#define GAME_REPLAY_REFLECT UINT32_C(8)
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
#define GAME_REPLAY_INVENTORY_ALL UINT32_C(262143)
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
#define PLEB_PARTY_MASK ((UINT32_C(1) << PLEB_PARTY_COUNT) - UINT32_C(1))

_Static_assert(
    (uint32_t)GAME_SAVE_VERSION == GAME_V20_VERSION,
    "current save version must match the v20 codec");
_Static_assert(
    GAME_V17_USED_BYTES <= GAME_SAVE_BYTES,
    "v17 save metadata must fit the fixed save payload");
_Static_assert(
    GAME_V18_USED_BYTES <= GAME_SAVE_BYTES,
    "v18 save metadata must fit the fixed save payload");
_Static_assert(
    GAME_V19_USED_BYTES <= GAME_SAVE_BYTES,
    "v19 save metadata must fit the fixed save payload");
_Static_assert(
    GAME_V20_USED_BYTES <= GAME_SAVE_BYTES,
    "v20 save metadata must fit the fixed save payload");
_Static_assert(
    PLEB_FIELD_ENEMY_SLOTS == 24,
    "v19 field actor count is part of the frozen save layout");
_Static_assert(
    GAME_CAMPAIGN_VARIABLE_SLOTS == PLEB_CAMPAIGN_VARIABLE_LIMIT,
    "campaign variable save slots must match the content ABI");
_Static_assert(
    GAME_V15_USED_BYTES <= GAME_V15_BYTES,
    "v15 save metadata must fit its legacy payload");
_Static_assert(
    PLEB_INVENTORY_COUNT < UINT8_MAX,
    "v16 sparse inventory ids must fit one byte");

static const char *const ROLE_TUTORIAL_PROMPTS[PLEB_PARTY_COUNT] = {
    "R CURVEBALL: pierce half DEF; timing boosts HP damage.",
    "R COVER: heal weakest rolling HP; MO GUARDS.",
    "R FORECAST: lower Mood; test CONFUSED against RES.",
    "R DIAGNOSE: reveal HP, EVA, RES, immunity; lower Mood."
};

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

static void maybe_surrender(game_state *game, int target);
static void advance_action_order(game_state *game);
static pleb_command choose_auto_command(game_state *game, int actor_index);
static game_event battle_command(game_state *game, pleb_command command,
                                 bool automatic);
static bool replay_prepare_four(game_state *game, int group);
static void initialize_field_enemies(game_state *game);
static void clear_field_encounter(game_state *game);
static game_event begin_composite_group(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage, const int *enemy_kinds,
    int enemy_count, int cash_reward, int xp_reward);
static game_event complete_instant_field_encounter(
    game_state *game, const field_encounter_plan *plan);
static bool battle_log_contains(const game_state *game,
                                const char *needle);
static bool psi_allows_context(const pleb_psi_def *power,
                               pleb_power_context context);
static game_event use_field_power(game_state *game);
static void select_default_power_target(
    game_state *game, const pleb_psi_def *power);
static bool role_target_is_legal(
    const game_state *game,
    const pleb_role_technique_def *technique);
static void select_default_role_target(
    game_state *game,
    const pleb_role_technique_def *technique);
static void select_auto_role_technique(
    game_state *game, int actor_index);
static game_event confirm_role_technique(game_state *game);
static game_event continue_campaign(game_state *game);

static bool mode_is_battle(game_mode mode)
{
    return mode == GAME_MODE_ENCOUNTER || mode == GAME_MODE_ROLE;
}

static bool ascii_letter(char value)
{
    return (value >= 'A' && value <= 'Z') ||
           (value >= 'a' && value <= 'z');
}

static char ascii_upper(char value)
{
    return value >= 'a' && value <= 'z' ?
           (char)(value - 'a' + 'A') : value;
}

static bool default_name_at(const char *text, size_t offset,
                            const char *name)
{
    size_t index;
    size_t length;
    if (!text || !name) return false;
    length = strlen(name);
    if (offset > 0u && ascii_letter(text[offset - 1u]))
        return false;
    for (index = 0u; index < length; ++index)
        if (text[offset + index] == '\0' ||
            ascii_upper(text[offset + index]) !=
                ascii_upper(name[index]))
            return false;
    if (text[offset + length] != '\0' &&
        ascii_letter(text[offset + length]))
        return false;
    return true;
}

static void set_message(game_state *game, const char *message)
{
    size_t source = 0u;
    size_t destination = 0u;
    if (!game) return;
    if (!message) message = "";
    while (message[source] != '\0' &&
           destination + 1u < sizeof game->message) {
        int member;
        int matched = -1;
        size_t matched_length = 0u;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            const pleb_member_def *definition = pleb_member(member);
            const char *custom =
                game_custom_party_name(game, member);
            size_t length;
            if (!definition ||
                strcmp(custom, definition->name) == 0 ||
                !default_name_at(
                    message, source, definition->name))
                continue;
            length = strlen(definition->name);
            if (length > matched_length) {
                matched = member;
                matched_length = length;
            }
        }
        if (matched >= 0) {
            const char *custom =
                game_custom_party_name(game, matched);
            size_t index;
            for (index = 0u;
                 custom[index] != '\0' &&
                 destination + 1u < sizeof game->message;
                 ++index)
                game->message[destination++] = custom[index];
            source += matched_length;
        } else {
            game->message[destination++] = message[source++];
        }
    }
    game->message[destination] = '\0';
}

static void clear_battle_log(game_state *game)
{
    if (!game) return;
    (void)memset(game->battle_log, 0, sizeof game->battle_log);
    game->battle_log_count = 0;
}

static void push_battle_log(game_state *game)
{
    int index;
    if (!game || game->message[0] == '\0') return;
    if (game->battle_log_count < PLEB_BATTLE_LOG_LINES)
        game->battle_log_count++;
    for (index = game->battle_log_count - 1; index > 0; --index)
        (void)snprintf(game->battle_log[index],
                       sizeof game->battle_log[index], "%s",
                       game->battle_log[index - 1]);
    (void)snprintf(
        game->battle_log[0], sizeof game->battle_log[0],
        "%.*s", (int)sizeof game->battle_log[0] - 1, game->message);
}

static void clear_member_defenses(pleb_party_member *member)
{
    if (!member) return;
    member->physical_shield = 0;
    member->physical_shield_hits = 0;
    member->ability_shield = 0;
    member->ability_shield_rounds = 0;
    member->counter_power = 0;
    member->counter_hits = 0;
    member->reflect_hits = 0;
}

static void clear_battle_defenses(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        clear_member_defenses(&game->party[index]);
}

static void clear_standard_attack(game_state *game)
{
    if (!game) return;
    game->standard_attack_ticks = 0;
    game->standard_attack_actor = -1;
    game->standard_attack_target = -1;
}

static void clear_enemy_attack(game_state *game)
{
    if (!game) return;
    game->enemy_attack_ticks = 0;
    game->enemy_attack_actor = -1;
    game->enemy_attack_target = -1;
    game->enemy_attack_damage = 0;
}

static void start_enemy_attack(game_state *game, int actor, int target,
                               int damage)
{
    if (!game) return;
    game->enemy_attack_ticks = PLEB_ENEMY_ATTACK_TICKS;
    game->enemy_attack_actor = actor;
    game->enemy_attack_target = target;
    game->enemy_attack_damage = damage > 0 ? damage : 0;
}

static void reset_action_order(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index) {
        game->action_order[index] = -1;
        game->action_scores[index] = -1;
    }
    game->action_order_count = 0;
    game->action_order_cursor = 0;
}

static void clear_battle_order(game_state *game)
{
    if (!game) return;
    reset_action_order(game);
    game->run_attempts = 0;
    game->encounter_advantage = PLEB_ADVANTAGE_NORMAL;
    game->auto_battle = false;
    clear_enemy_attack(game);
}

static bool fail_test(char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static int minimum_int(int left, int right)
{
    return left < right ? left : right;
}

static int maximum_int(int left, int right)
{
    return left > right ? left : right;
}

static int clamp_int(int value, int minimum, int maximum)
{
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

static int capped_add(int value, int addition, int maximum)
{
    if (value < 0 || addition < 0) return value;
    if (value >= maximum || addition >= maximum - value) return maximum;
    return value + addition;
}

static uint32_t next_random(game_state *game)
{
    uint32_t value = game->rng;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    game->rng = value ? value : UINT32_C(0x6d2b79f5);
    return game->rng;
}

static bool percent_roll_succeeds(int chance, uint32_t random)
{
    return chance > 0 &&
           (int)(random % UINT32_C(100)) < chance;
}

static bool party_name_character_valid(char value)
{
    return (value >= 'A' && value <= 'Z') ||
           (value >= 'a' && value <= 'z') ||
           value == '-' || value == '\'';
}

bool game_party_name_is_valid(const char *name)
{
    size_t length;
    size_t index;
    if (!name) return false;
    length = strnlen(name, PLEB_PARTY_NAME_BYTES);
    if (length == 0u || length > PLEB_PARTY_NAME_MAX ||
        name[length] != '\0')
        return false;
    for (index = 0u; index < length; ++index)
        if (!party_name_character_valid(name[index]))
            return false;
    return true;
}

static bool stored_party_name_is_valid(
    const char name[PLEB_PARTY_NAME_BYTES])
{
    size_t length;
    size_t index;
    if (!game_party_name_is_valid(name)) return false;
    length = strlen(name);
    for (index = length + 1u; index < PLEB_PARTY_NAME_BYTES; ++index)
        if (name[index] != '\0') return false;
    return true;
}

bool game_set_party_name(game_state *game, int index, const char *name)
{
    size_t length;
    if (!game || index < 0 || index >= PLEB_PARTY_COUNT ||
        !game_party_name_is_valid(name))
        return false;
    length = strlen(name);
    (void)memset(
        game->party_names[index], 0,
        sizeof game->party_names[index]);
    (void)memcpy(game->party_names[index], name, length);
    return true;
}

const char *game_custom_party_name(const game_state *game, int index)
{
    const pleb_member_def *member = pleb_member(index);
    if (!member) return "?";
    return game &&
           stored_party_name_is_valid(game->party_names[index]) ?
           game->party_names[index] : member->name;
}

const char *game_party_name(int index)
{
    return game_custom_party_name(NULL, index);
}

const char *game_role_name(int index)
{
    const pleb_member_def *member = pleb_member(index);
    return member ? member->role : "?";
}

const char *game_role_command_name(int index)
{
    const pleb_member_def *member = pleb_member(index);
    return member ? member->command : "?";
}

const char *game_role_tutorial_prompt(int index)
{
    return index >= 0 && index < PLEB_PARTY_COUNT ?
           ROLE_TUTORIAL_PROMPTS[index] : "?";
}

const char *game_stat_name(pleb_stat stat)
{
    switch (stat) {
    case PLEB_STAT_OFFENSE: return "OFFENSE";
    case PLEB_STAT_DEFENSE: return "DEFENSE";
    case PLEB_STAT_SPEED: return "SPEED";
    case PLEB_STAT_NERVE: return "NERVE";
    case PLEB_STAT_VITALITY: return "VITALITY";
    case PLEB_STAT_INTELLECT: return "INTELLECT";
    case PLEB_STAT_LUCK: return "LUCK";
    case PLEB_STAT_RESISTANCE: return "RESISTANCE";
    case PLEB_STAT_COUNT: break;
    }
    return "?";
}

const char *game_power_category_name(int category)
{
    switch (category) {
    case PLEB_POWER_OFFENSE: return "OFFENSE";
    case PLEB_POWER_RECOVERY: return "RECOVERY";
    case PLEB_POWER_STATUS: return "STATUS";
    case PLEB_POWER_DEFENSE: return "DEFENSE";
    case PLEB_POWER_ASSIST: return "ASSIST";
    case PLEB_POWER_FIELD: return "FIELD";
    case PLEB_POWER_TELEPORT: return "TELEPORT";
    case PLEB_POWER_SPECIAL: return "SPECIAL";
    case PLEB_POWER_CATEGORY_COUNT: break;
    }
    return "?";
}

bool game_role_tutorial_seen(const game_state *game, int index)
{
    return game && index >= 0 && index < PLEB_PARTY_COUNT &&
           (game->role_tutorial_mask &
            (UINT32_C(1) << (unsigned int)index)) != 0u;
}

const char *game_guest_name(pleb_guest_kind kind)
{
    return kind == PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ?
           "NEIGHBORHOOD VOLUNTEER" : "NO GUEST";
}

const char *game_condition_name(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition ? definition->name : "?";
}

static bool condition_has_effect(
    pleb_condition condition, pleb_condition_effect effect)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition && definition->effect == effect;
}

static int condition_magnitude_for(
    pleb_condition condition, pleb_condition_effect effect)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition && definition->effect == effect ?
           definition->magnitude : 0;
}

static bool condition_is_curable(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition &&
           definition->cure != PLEB_CONDITION_CURE_NONE;
}

const char *game_enemy_condition_name(pleb_enemy_condition condition)
{
    switch (condition) {
    case PLEB_ENEMY_NORMAL: return "READY";
    case PLEB_ENEMY_CONFUSED: return "CONFUSED";
    case PLEB_ENEMY_ASLEEP: return "ASLEEP";
    case PLEB_ENEMY_SURRENDERED: return "SURRENDER";
    case PLEB_ENEMY_DEFEATED: return "DEFEATED";
    }
    return "?";
}

const char *game_target_mode_name(pleb_target_mode mode)
{
    switch (mode) {
    case PLEB_TARGET_SELF: return "SELF";
    case PLEB_TARGET_ONE_ALLY: return "ONE ALLY";
    case PLEB_TARGET_ALL_ALLIES: return "ALL ALLIES";
    case PLEB_TARGET_ONE_ENEMY: return "ONE ENEMY";
    case PLEB_TARGET_ENEMY_GROUP: return "ENEMY GROUP";
    case PLEB_TARGET_ALL_ENEMIES: return "ALL ENEMIES";
    case PLEB_TARGET_RANDOM: return "RANDOM";
    case PLEB_TARGET_NONE: return "NO TARGET";
    case PLEB_TARGET_MODE_COUNT: break;
    }
    return "?";
}

const char *game_vital_state_name(pleb_vital_state state)
{
    switch (state) {
    case PLEB_VITAL_READY: return "READY";
    case PLEB_VITAL_MORTAL: return "MORTAL";
    case PLEB_VITAL_UNCONSCIOUS: return "UNCONSCIOUS";
    }
    return "?";
}

const char *game_encounter_advantage_name(pleb_encounter_advantage advantage)
{
    switch (advantage) {
    case PLEB_ADVANTAGE_NORMAL: return "EVEN OPENING";
    case PLEB_ADVANTAGE_PARTY: return "PARTY OPENING";
    case PLEB_ADVANTAGE_ENEMY: return "ENEMY AMBUSH";
    case PLEB_ADVANTAGE_COUNT: break;
    }
    return "?";
}

const char *game_field_enemy_mode_name(pleb_field_enemy_mode mode)
{
    switch (mode) {
    case PLEB_FIELD_IDLE: return "IDLE";
    case PLEB_FIELD_PATROL: return "PATROL";
    case PLEB_FIELD_NOTICE: return "NOTICE";
    case PLEB_FIELD_CHASE: return "CHASE";
    case PLEB_FIELD_FLEE: return "FLEE";
    case PLEB_FIELD_RETURN: return "RETURN";
    case PLEB_FIELD_DESPAWN: return "DESPAWN";
    case PLEB_FIELD_MODE_COUNT: break;
    }
    return "?";
}

const char *game_formation_name(pleb_formation_row row)
{
    switch (row) {
    case PLEB_FORMATION_FRONT: return "FRONT";
    case PLEB_FORMATION_BACK: return "BACK";
    case PLEB_FORMATION_COUNT: break;
    }
    return "?";
}

const char *game_movement_mode_name(pleb_movement_mode mode)
{
    const pleb_movement_mode_def *definition =
        pleb_movement_mode_definition((int)mode);
    return definition ? definition->name : "?";
}

const char *game_service_action_name(pleb_service_action action)
{
    switch (action) {
    case PLEB_SERVICE_PRIMARY: return "PRIMARY";
    case PLEB_SERVICE_SECONDARY: return "SECONDARY";
    case PLEB_SERVICE_TERTIARY: return "TERTIARY";
    case PLEB_SERVICE_HELP: return "HELP";
    case PLEB_SERVICE_ACTION_COUNT: break;
    }
    return "?";
}

static bool inventory_item_group_owned(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition && definition->kind == PLEB_ITEM_KEY;
}

static bool item_has_policy(const pleb_item_def *item,
                            pleb_item_policy policy)
{
    return item &&
           (item->policies & (uint32_t)policy) != UINT32_C(0);
}

int game_inventory_quantity(const game_state *game, int owner, int item)
{
    if (!game || !pleb_item(item)) return 0;
    if (inventory_item_group_owned(item))
        return game->group_inventory[item];
    if (owner < 0 || owner >= PLEB_PARTY_COUNT) return 0;
    return game->personal_inventory[owner][item];
}

int game_inventory_used_slots(const game_state *game, int owner)
{
    int item;
    int used = 0;
    if (!game || owner < 0 || owner >= PLEB_PARTY_COUNT) return 0;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item)
        if (!inventory_item_group_owned(item) &&
            game->personal_inventory[owner][item] > 0)
            used++;
    return used;
}

int game_storage_used_slots(const game_state *game)
{
    int item;
    int used = 0;
    if (!game) return 0;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item)
        if (game->storage_inventory[item] > 0) used++;
    return used;
}

static bool inventory_can_add(
    const game_state *game, int owner, int item, int quantity)
{
    int current;
    if (!game || !pleb_item(item) || quantity < 1) return false;
    current = game_inventory_quantity(game, owner, item);
    if (current < 0 || current > PLEB_ITEM_STACK_LIMIT - quantity)
        return false;
    if (inventory_item_group_owned(item)) return true;
    return owner >= 0 && owner < PLEB_PARTY_COUNT &&
           (current > 0 ||
            game_inventory_used_slots(game, owner) <
                PLEB_PERSONAL_INVENTORY_SLOTS);
}

static bool inventory_add(
    game_state *game, int owner, int item, int quantity)
{
    const pleb_item_def *definition = pleb_item(item);
    int previous;
    if (!inventory_can_add(game, owner, item, quantity)) return false;
    if (inventory_item_group_owned(item))
        game->group_inventory[item] += quantity;
    else {
        previous = game->personal_inventory[owner][item];
        game->personal_inventory[owner][item] += quantity;
        if (previous == 0) {
            game->item_age[owner][item] =
                definition && definition->transform_steps > 0 ?
                (uint8_t)definition->transform_steps : UINT8_C(0);
            game->repair_progress[owner][item] = UINT8_C(0);
        }
    }
    return true;
}

static bool inventory_remove(
    game_state *game, int owner, int item, int quantity)
{
    int *count;
    if (!game || !pleb_item(item) || quantity < 1) return false;
    if (inventory_item_group_owned(item))
        count = &game->group_inventory[item];
    else if (owner >= 0 && owner < PLEB_PARTY_COUNT)
        count = &game->personal_inventory[owner][item];
    else
        return false;
    if (*count < quantity) return false;
    *count -= quantity;
    if (!inventory_item_group_owned(item) && *count == 0) {
        game->item_age[owner][item] = UINT8_C(0);
        game->repair_progress[owner][item] = UINT8_C(0);
        if (game->selected_modifier[owner] == item)
            game->selected_modifier[owner] = -1;
    }
    return true;
}

static bool transform_inventory_item(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    game_state staged;
    if (!game || !definition ||
        definition->family != PLEB_ITEM_FAMILY_TRANSFORMING ||
        definition->transform_result < 0 ||
        game_inventory_quantity(game, owner, item) < 1)
        return false;
    staged = *game;
    if (!inventory_remove(&staged, owner, item, 1) ||
        !inventory_add(
            &staged, owner, definition->transform_result, 1))
        return false;
    if (game_inventory_quantity(&staged, owner, item) > 0)
        staged.item_age[owner][item] =
            (uint8_t)definition->transform_steps;
    *game = staged;
    return true;
}

static int advance_item_transformations(
    game_state *game, bool announce)
{
    int transformed = 0;
    int owner;
    int item;
    if (!game) return 0;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            const pleb_item_def *definition = pleb_item(item);
            const pleb_item_def *result;
            if (!definition ||
                definition->family != PLEB_ITEM_FAMILY_TRANSFORMING ||
                game->personal_inventory[owner][item] < 1)
                continue;
            if (game->item_age[owner][item] > UINT8_C(0))
                game->item_age[owner][item]--;
            if (game->item_age[owner][item] != UINT8_C(0) ||
                !transform_inventory_item(game, owner, item))
                continue;
            result = pleb_item(definition->transform_result);
            transformed++;
            if (announce)
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s's %s became %s exactly once.",
                    game_custom_party_name(game, owner), definition->name,
                    result ? result->name : "something fresher");
        }
    }
    return transformed;
}

static int repair_intellect(const game_state *game)
{
    const pleb_member_def *definition;
    const pleb_party_member *beryl;
    if (!game ||
        (game->joined_mask &
         (UINT32_C(1) << PLEB_ROLE_INVENTOR)) == UINT32_C(0))
        return 0;
    beryl = &game->party[PLEB_ROLE_INVENTOR];
    if (beryl->hp <= 0) return 0;
    definition = pleb_member(PLEB_ROLE_INVENTOR);
    if (!definition) return 0;
    return minimum_int(
        20,
        maximum_int(
            1,
            3 +
            (game_member_stat(
                 game, PLEB_ROLE_INVENTOR,
                 PLEB_STAT_INTELLECT) -
             definition->stats[PLEB_STAT_INTELLECT].base) / 3 +
            beryl->bond));
}

static int advance_item_repairs(game_state *game)
{
    int repaired = 0;
    int intellect = repair_intellect(game);
    int owner;
    int item;
    if (!game || intellect < 1) return 0;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            const pleb_item_def *definition = pleb_item(item);
            int progress;
            int chance;
            bool success;
            game_state staged;
            if (!definition || definition->repair_result < 0 ||
                game->personal_inventory[owner][item] < 1)
                continue;
            progress = minimum_int(
                definition->repair_threshold,
                (int)game->repair_progress[owner][item] + intellect);
            game->repair_progress[owner][item] = (uint8_t)progress;
            chance = minimum_int(
                75, 10 + intellect * 4 +
                    progress * 30 /
                    maximum_int(1, definition->repair_threshold));
            success =
                progress >= definition->repair_threshold ||
                (int)(next_random(game) % UINT32_C(100)) < chance;
            if (!success) continue;
            staged = *game;
            if (!inventory_remove(&staged, owner, item, 1) ||
                !inventory_add(
                    &staged, owner, definition->repair_result, 1))
                continue;
            if (game_inventory_quantity(&staged, owner, item) > 0)
                staged.repair_progress[owner][item] = UINT8_C(0);
            *game = staged;
            repaired++;
        }
    }
    return repaired;
}

static int inventory_recipient(
    const game_state *game, int preferred, int item, int quantity)
{
    int owner;
    if (!game) return -1;
    if (inventory_item_group_owned(item))
        return inventory_can_add(game, 0, item, quantity) ? 0 : -1;
    if (preferred >= 0 && preferred < PLEB_PARTY_COUNT &&
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)preferred)) != 0u &&
        inventory_can_add(game, preferred, item, quantity))
        return preferred;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)owner)) != 0u &&
            inventory_can_add(game, owner, item, quantity))
            return owner;
    return -1;
}

bool game_destination_known(const game_state *game, int destination)
{
    const pleb_area_def *area = pleb_area(destination);
    return game && destination >= 0 &&
           (size_t)destination < PLEB_AREA_COUNT &&
           destination < 32 &&
           area && area->fast_travel &&
           (game->known_destinations &
            (UINT32_C(1) << (unsigned int)destination)) != UINT32_C(0);
}

pleb_vital_state game_member_vital_state(const game_state *game,
                                         int party_index)
{
    const pleb_party_member *member;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return PLEB_VITAL_UNCONSCIOUS;
    member = &game->party[party_index];
    if (member->hp <= 0) return PLEB_VITAL_UNCONSCIOUS;
    if (member->target_hp <= 0) return PLEB_VITAL_MORTAL;
    return PLEB_VITAL_READY;
}

const char *game_area_name(const game_state *game)
{
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    return area ? area->name : "NOWHERE";
}

int game_member_stat_at_level(int party_index, pleb_stat stat, int level)
{
    const pleb_member_def *definition = pleb_member(party_index);
    if (!definition || stat < PLEB_STAT_OFFENSE ||
        stat >= PLEB_STAT_COUNT || level < 1 ||
        level > PLEB_PROGRESSION.max_level)
        return 0;
    return pleb_growth_value(&definition->stats[stat], level);
}

int game_member_stat(const game_state *game, int party_index,
                     pleb_stat stat)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return game_member_stat_at_level(
        party_index, stat, game->party[party_index].level);
}

static int member_max_hp(int index, int level)
{
    const pleb_member_def *definition = pleb_member(index);
    int vitality =
        game_member_stat_at_level(index, PLEB_STAT_VITALITY, level);
    if (!definition || vitality < 1) return 0;
    return definition->hp_base +
           definition->hp_per_vitality * vitality;
}

static int member_max_pp(int index, int level)
{
    const pleb_member_def *definition = pleb_member(index);
    int intellect =
        game_member_stat_at_level(index, PLEB_STAT_INTELLECT, level);
    if (!definition || intellect < 1) return 0;
    return definition->pp_base +
           definition->pp_per_intellect * intellect;
}

static int item_attack(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->power : 0;
}

static int item_defense(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->defense : 0;
}

static int item_accuracy(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->accuracy : 0;
}

static int item_evasion(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->evasion : 0;
}

static int item_resistance(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->resistance : 0;
}

static uint32_t item_condition_immunities(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->condition_immunities : UINT32_C(0);
}

static int member_attack_bonus(const pleb_party_member *member)
{
    return item_attack(member->weapon) + item_attack(member->body) +
           item_attack(member->head) + item_attack(member->charm);
}

static int member_defense_bonus(const pleb_party_member *member)
{
    return item_defense(member->weapon) + item_defense(member->body) +
           item_defense(member->head) + item_defense(member->charm);
}

static int member_accuracy_bonus(const pleb_party_member *member)
{
    return item_accuracy(member->weapon) +
           item_accuracy(member->body) +
           item_accuracy(member->head) +
           item_accuracy(member->charm);
}

static int member_evasion_bonus(const pleb_party_member *member)
{
    return item_evasion(member->weapon) +
           item_evasion(member->body) +
           item_evasion(member->head) +
           item_evasion(member->charm);
}

static int member_resistance_bonus(const pleb_party_member *member)
{
    return item_resistance(member->weapon) +
           item_resistance(member->body) +
           item_resistance(member->head) +
           item_resistance(member->charm);
}

static uint32_t member_condition_immunities(
    const pleb_party_member *member)
{
    if (!member) return UINT32_C(0);
    return item_condition_immunities(member->weapon) |
           item_condition_immunities(member->body) |
           item_condition_immunities(member->head) |
           item_condition_immunities(member->charm);
}

int game_member_accuracy(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    result = 75 +
             game_member_stat(game, party_index, PLEB_STAT_LUCK) +
             member->bond / 2 +
             member_accuracy_bonus(member);
    result += condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return clamp_int(result, 25, 100);
}

int game_member_evasion(const game_state *game, int party_index)
{
    const pleb_member_def *definition;
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    definition = pleb_member(party_index);
    if (!definition) return 0;
    member = &game->party[party_index];
    result =
             game_member_stat(game, party_index, PLEB_STAT_LUCK) / 2 +
             game_member_stat(game, party_index, PLEB_STAT_SPEED) / 8 +
             definition->evasion_bias + member->bond / 2 +
             member_evasion_bonus(member);
    result += condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return clamp_int(result, 0, 75);
}

int game_member_defense(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return maximum_int(
        0,
        game_member_stat(game, party_index, PLEB_STAT_DEFENSE) +
        member_defense_bonus(&game->party[party_index]));
}

int game_member_speed(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    const pleb_condition_def *condition;
    int speed;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    speed =
        game_member_stat(game, party_index, PLEB_STAT_SPEED) +
        member->bond / 2;
    condition = pleb_condition_definition(member->condition);
    if (condition &&
        (condition->effect == PLEB_CONDITION_EFFECT_FIELD_CONTROL ||
         condition->effect == PLEB_CONDITION_EFFECT_CHILL))
        speed -= condition->magnitude;
    return maximum_int(1, speed);
}

int game_member_resistance(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int result;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    result =
             game_member_stat(game, party_index, PLEB_STAT_RESISTANCE) +
             member->bond +
             member_resistance_bonus(member);
    result += condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE) * 2;
    return clamp_int(result, 0, 90);
}

int game_member_critical_chance(const game_state *game, int party_index,
                                int timing_grade)
{
    const pleb_party_member *member;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        timing_grade < 0 || timing_grade > 2)
        return 0;
    if (timing_grade == 2) return 100;
    member = &game->party[party_index];
    return clamp_int(
        5 +
        game_member_stat(game, party_index, PLEB_STAT_NERVE) / 2 +
        member->bond + member_accuracy_bonus(member) / 2 +
        timing_grade * 8,
        5, 35);
}

int game_member_survival_chance(const game_state *game, int party_index)
{
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    return clamp_int(
        game_member_stat(game, party_index, PLEB_STAT_NERVE) / 2,
        0, 30);
}

int game_member_xp_to_next(const game_state *game, int party_index)
{
    const pleb_party_member *member;
    int required;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    if (member->level >= PLEB_PROGRESSION.max_level) return 0;
    required = pleb_xp_for_level(member->level);
    return maximum_int(0, required - member->xp);
}

bool game_member_condition_immune(const game_state *game, int party_index,
                                  pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    uint32_t bit;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        !definition || !definition->resistible)
        return false;
    bit = UINT32_C(1) << (unsigned int)condition;
    return (member_condition_immunities(&game->party[party_index]) & bit) != 0u;
}

static pleb_equipment_slot equipment_slot_for_kind(pleb_item_kind kind)
{
    switch (kind) {
    case PLEB_ITEM_WEAPON: return PLEB_EQUIPMENT_WEAPON;
    case PLEB_ITEM_BODY: return PLEB_EQUIPMENT_BODY;
    case PLEB_ITEM_HEAD: return PLEB_EQUIPMENT_HEAD;
    case PLEB_ITEM_CHARM: return PLEB_EQUIPMENT_CHARM;
    case PLEB_ITEM_CONSUMABLE:
    case PLEB_ITEM_KEY:
        break;
    }
    return PLEB_EQUIPMENT_NONE;
}

static int *member_equipment_slot(pleb_party_member *member,
                                  pleb_equipment_slot slot)
{
    if (!member) return NULL;
    switch (slot) {
    case PLEB_EQUIPMENT_WEAPON: return &member->weapon;
    case PLEB_EQUIPMENT_BODY: return &member->body;
    case PLEB_EQUIPMENT_HEAD: return &member->head;
    case PLEB_EQUIPMENT_CHARM: return &member->charm;
    case PLEB_EQUIPMENT_NONE:
    case PLEB_EQUIPMENT_SLOT_COUNT:
        break;
    }
    return NULL;
}

const char *game_equipment_slot_name(pleb_equipment_slot slot)
{
    switch (slot) {
    case PLEB_EQUIPMENT_WEAPON: return "WEAPON";
    case PLEB_EQUIPMENT_BODY: return "BODY";
    case PLEB_EQUIPMENT_HEAD: return "HEAD";
    case PLEB_EQUIPMENT_CHARM: return "CHARM";
    case PLEB_EQUIPMENT_NONE: return "NONE";
    case PLEB_EQUIPMENT_SLOT_COUNT: break;
    }
    return "?";
}

bool game_equipment_preview(const game_state *game, int owner, int item,
                            pleb_equipment_preview *preview)
{
    const pleb_item_def *definition = pleb_item(item);
    pleb_equipment_slot slot;
    game_state simulated;
    int *simulated_slot;
    if (!game || !preview || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT)
        return false;
    slot = equipment_slot_for_kind(definition->kind);
    if (slot == PLEB_EQUIPMENT_NONE) return false;
    (void)memset(preview, 0, sizeof *preview);
    preview->slot = slot;
    simulated = *game;
    simulated_slot = member_equipment_slot(
        &simulated.party[owner], slot);
    if (!simulated_slot) return false;
    preview->equipped_item = *simulated_slot;
    preview->owned =
        game_inventory_quantity(game, owner, item) > 0;
    preview->eligible =
        (definition->eligible_members &
         (UINT32_C(1) << (unsigned int)owner)) != 0u;
    preview->attack_before =
        game_member_stat(game, owner, PLEB_STAT_OFFENSE) +
        member_attack_bonus(&game->party[owner]);
    preview->defense_before =
        game_member_defense(game, owner);
    preview->accuracy_before =
        game_member_accuracy(game, owner);
    preview->evasion_before =
        game_member_evasion(game, owner);
    preview->resistance_before =
        game_member_resistance(game, owner);
    preview->immunities_before =
        member_condition_immunities(&game->party[owner]);
    *simulated_slot = item;
    preview->attack_after =
        game_member_stat(&simulated, owner, PLEB_STAT_OFFENSE) +
        member_attack_bonus(&simulated.party[owner]);
    preview->defense_after =
        game_member_defense(&simulated, owner);
    preview->accuracy_after =
        game_member_accuracy(&simulated, owner);
    preview->evasion_after =
        game_member_evasion(&simulated, owner);
    preview->resistance_after =
        game_member_resistance(&simulated, owner);
    preview->immunities_after =
        member_condition_immunities(&simulated.party[owner]);
    if (preview->owned &&
        inventory_remove(&simulated, owner, item, 1) &&
        (preview->equipped_item < 0 ||
         inventory_add(
             &simulated, owner, preview->equipped_item, 1)))
        preview->return_fits = true;
    return true;
}

static bool psi_unlocked(const game_state *game,
                         const pleb_party_member *member,
                         const pleb_psi_def *power)
{
    return game && member && power &&
           member->level >= power->unlock_level &&
           member->bond >= power->unlock_bond &&
           game->story_stage >= power->unlock_stage;
}

bool game_role_technique_unlocked(
    const game_state *game, int technique_index)
{
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    const pleb_party_member *member;
    if (!game || !technique ||
        technique->owner < 0 ||
        technique->owner >= PLEB_PARTY_COUNT)
        return false;
    member = &game->party[technique->owner];
    return member->level >= technique->unlock_level &&
           member->bond >= technique->unlock_bond &&
           game->story_stage >= technique->unlock_stage;
}

bool game_role_technique_usable(
    const game_state *game, int technique_index)
{
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    return technique &&
           game_role_technique_unlocked(game, technique_index) &&
           (technique->required_item < 0 ||
            game_inventory_quantity(
                game, technique->owner,
                technique->required_item) > 0);
}

const char *game_selected_role_technique_name(const game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return "?";
    index = game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    return technique && technique->owner == game->active_member ?
           technique->name : "?";
}

static void refresh_member_psi(game_state *game, int member_index)
{
    pleb_party_member *member;
    size_t index;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT) return;
    member = &game->party[member_index];
    for (index = 0u; index < PLEB_PSI_COUNT && index < 32u; ++index)
        if (PLEB_PSI[index].owner == member_index &&
            psi_unlocked(game, member, &PLEB_PSI[index]))
            member->learned_psi |= UINT32_C(1) << (unsigned int)index;
    if (game->selected_psi[member_index] < 0 ||
        (size_t)game->selected_psi[member_index] >= PLEB_PSI_COUNT ||
        (member->learned_psi &
         (UINT32_C(1) << (unsigned int)game->selected_psi[member_index])) == 0u)
        game->selected_psi[member_index] = pleb_psi_for_member(member_index, 0);
}

static void refresh_party_psi(game_state *game)
{
    int index;
    if (!game) return;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        refresh_member_psi(game, index);
}

static int first_learned_power_for_context(
    const game_state *game, int member_index, pleb_power_context context)
{
    size_t index;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT)
        return -1;
    for (index = 0u; index < PLEB_PSI_COUNT && index < 32u; ++index)
        if (PLEB_PSI[index].owner == member_index &&
            psi_allows_context(&PLEB_PSI[index], context) &&
            (game->party[member_index].learned_psi &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0))
            return (int)index;
    return -1;
}

const char *game_selected_psi_name(const game_state *game)
{
    const pleb_psi_def *power;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return "NO PSI";
    power = pleb_psi(game->selected_psi[game->active_member]);
    return power ? power->name : "NO PSI";
}

static bool area_cell_walkable(void *context, kilix_world_cell cell)
{
    const pleb_area_def *area = context;
    char tile = area->tiles[cell.y][cell.x];
    return tile != '#' && tile != '~';
}

static bool area_world_grid_init(int area_index, kilix_world_grid *grid)
{
    const pleb_area_def *area = pleb_area(area_index);
    return area && grid &&
           kilix_world_grid_init(
               grid, GAME_WORLD_COLUMNS, GAME_WORLD_ROWS, (void *)area,
               area_cell_walkable, NULL, NULL) == KILIX_WORLD_OK;
}

char game_world_tile(const game_state *game, int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    char tile;
    size_t index;
    if (!area || x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS)
        return '\0';
    tile = area->tiles[y][x];
    if (!game) return tile;
    for (index = 0u; index < PLEB_CAMPAIGN_OVERLAY_COUNT; ++index) {
        const pleb_campaign_overlay_def *overlay =
            &PLEB_CAMPAIGN_OVERLAYS[index];
        if (overlay->area == area_index &&
            overlay->x == x && overlay->y == y &&
            (game->milestone_flags & overlay->requires) ==
                overlay->requires &&
            (game->milestone_flags & overlay->forbids) == UINT32_C(0))
            tile = overlay->tile;
    }
    return tile;
}

static bool tile_walkable_for_game(
    const game_state *game, int area_index, int x, int y)
{
    char tile = game_world_tile(game, area_index, x, y);
    return tile != '\0' && tile != '#' && tile != '~' && tile != 'X';
}

static const pleb_hazard_def *field_hazard_at(
    int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    if (!area || x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS)
        return NULL;
    return pleb_hazard_for_tile(area->tiles[y][x]);
}

static uint32_t destination_mask_all(void)
{
    uint32_t mask = UINT32_C(0);
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT && index < 32u; ++index)
        if (PLEB_AREAS[index].fast_travel)
            mask |= UINT32_C(1) << (unsigned int)index;
    return mask;
}

static int fast_travel_destination_count(void)
{
    int count = 0;
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index)
        if (PLEB_AREAS[index].fast_travel) count++;
    return count;
}

static int fast_travel_destination_at(int ordinal)
{
    size_t index;
    if (ordinal < 0) return -1;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index) {
        if (!PLEB_AREAS[index].fast_travel) continue;
        if (ordinal == 0) return (int)index;
        ordinal--;
    }
    return -1;
}

static void discover_current_destination(game_state *game)
{
    const pleb_area_def *area;
    const pleb_area_def *region;
    int destination;
    uint32_t bit;
    if (!game) return;
    area = pleb_area(game->area);
    if (!area) return;
    destination = area->region;
    region = pleb_area(destination);
    if (!region || !region->fast_travel ||
        destination < 0 || destination >= 32 ||
        game->story_stage < region->destination_unlock_stage)
        return;
    bit = UINT32_C(1) << (unsigned int)destination;
    game->known_destinations |= bit;
    if (!game_destination_known(game, game->selected_destination))
        game->selected_destination = destination;
}

static bool movement_mode_eligible(
    const game_state *game, pleb_movement_mode mode)
{
    const pleb_movement_mode_def *definition =
        pleb_movement_mode_definition((int)mode);
    if (!game || !definition || game->area < 0 ||
        game->area >= PLEB_MAX_AREAS ||
        game->story_stage < definition->required_stage ||
        (definition->area_mask &
         (UINT64_C(1) << (unsigned int)game->area)) == UINT64_C(0) ||
        (definition->required_item >= 0 &&
         game_inventory_quantity(
             game, PLEB_ROLE_KID, definition->required_item) <= 0))
        return false;
    if (definition->kind == PLEB_MOVEMENT_KIND_MOUNT &&
        (game_member_vital_state(game, PLEB_ROLE_KID) != PLEB_VITAL_READY ||
         condition_is_curable(
             game->party[PLEB_ROLE_KID].condition)))
        return false;
    return true;
}

static void dismount_party(game_state *game)
{
    if (game) game->movement_mode = PLEB_MOVEMENT_WALK;
}

static int field_distance(int left_x, int left_y, int right_x, int right_y);

static bool follower_slot_active(const game_state *game, int slot)
{
    if (!game || slot < 0 || slot >= PLEB_FOLLOWER_SLOTS) return false;
    if (slot == PLEB_ROLE_KID) return true;
    if (slot == PLEB_GUEST_FOLLOWER_SLOT) return game->guest.active;
    return (game->joined_mask &
            (UINT32_C(1) << (unsigned int)slot)) != 0u;
}

static pleb_follower_state follower_leader_state(const game_state *game)
{
    pleb_follower_state leader = {0, 0, GAME_PLAYER_DOWN};
    if (!game) return leader;
    leader.x = game->player_x;
    leader.y = game->player_y;
    leader.facing = game->player_facing;
    return leader;
}

static void rejoin_followers(game_state *game)
{
    pleb_follower_state leader;
    int slot;
    if (!game) return;
    leader = follower_leader_state(game);
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        game->followers[slot] = leader;
}

static bool relocate_party(game_state *game, int area_index, int x, int y)
{
    if (!game || !pleb_area(area_index) ||
        !tile_walkable_for_game(game, area_index, x, y))
        return false;
    game->area = area_index;
    game->player_x = x;
    game->player_y = y;
    dismount_party(game);
    rejoin_followers(game);
    discover_current_destination(game);
    return true;
}

static bool transition_party(game_state *game, int area_index, int x, int y)
{
    if (!relocate_party(game, area_index, x, y)) return false;
    game->transition_ticks = game->reduced_motion ? 0 : 12;
    game->event_serial++;
    return true;
}

static void ensure_follower_leader_synced(game_state *game)
{
    const pleb_follower_state *leader;
    if (!game) return;
    leader = &game->followers[PLEB_ROLE_KID];
    if (leader->x != game->player_x || leader->y != game->player_y ||
        leader->facing != game->player_facing)
        rejoin_followers(game);
}

static int capture_follower_trail(
    const game_state *game,
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1])
{
    int count = 0;
    int slot;
    if (!game || !trail) return 0;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (follower_slot_active(game, slot))
            trail[count++] = game->followers[slot];
    return count;
}

static void realign_follower_membership(
    game_state *game,
    const pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1],
    int trail_count)
{
    pleb_follower_state leader;
    int active_index = 0;
    int slot;
    if (!game) return;
    leader = follower_leader_state(game);
    game->followers[PLEB_ROLE_KID] = leader;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        if (!follower_slot_active(game, slot)) {
            game->followers[slot] = leader;
            continue;
        }
        if (trail && trail_count > 0) {
            int source = minimum_int(active_index, trail_count - 1);
            game->followers[slot] = trail[source];
        } else {
            game->followers[slot] = leader;
        }
        active_index++;
    }
}

static void advance_followers(game_state *game, int previous_x,
                              int previous_y)
{
    pleb_follower_state predecessor;
    pleb_follower_state leader;
    int slot;
    if (!game) return;
    predecessor.x = previous_x;
    predecessor.y = previous_y;
    predecessor.facing = game->player_facing;
    leader = follower_leader_state(game);
    game->followers[PLEB_ROLE_KID] = leader;
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        if (follower_slot_active(game, slot)) {
            pleb_follower_state previous = game->followers[slot];
            game->followers[slot] = predecessor;
            predecessor = previous;
        } else {
            game->followers[slot] = leader;
        }
    }
}

static bool follower_at(const game_state *game, int area_index, int x, int y)
{
    int slot;
    if (!game || game->area != area_index) return false;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (follower_slot_active(game, slot) &&
            game->followers[slot].x == x &&
            game->followers[slot].y == y)
            return true;
    return false;
}

static bool follower_train_valid(const game_state *game)
{
    pleb_follower_state leader;
    pleb_follower_state predecessor;
    int slot;
    if (!game) return false;
    leader = follower_leader_state(game);
    predecessor = leader;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot) {
        const pleb_follower_state *follower = &game->followers[slot];
        bool active = follower_slot_active(game, slot);
        if (follower->facing < GAME_PLAYER_DOWN ||
            follower->facing > GAME_PLAYER_UP)
            return false;
        if (!active) {
            if (follower->x != leader.x || follower->y != leader.y ||
                follower->facing != leader.facing)
                return false;
            continue;
        }
        if (!tile_walkable_for_game(
                game, game->area, follower->x, follower->y))
            return false;
        if (slot == PLEB_ROLE_KID) {
            if (follower->x != leader.x || follower->y != leader.y ||
                follower->facing != leader.facing)
                return false;
        } else if (field_distance(
                       predecessor.x, predecessor.y,
                       follower->x, follower->y) > 1) {
            return false;
        }
        predecessor = *follower;
    }
    return true;
}

typedef struct field_navigation_context {
    const game_state *game;
    int field_index;
    int goal_x;
    int goal_y;
    bool allow_goal;
} field_navigation_context;

static int field_distance(int left_x, int left_y, int right_x, int right_y)
{
    int dx = left_x - right_x;
    int dy = left_y - right_y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return dx + dy;
}

static bool field_cell_reserved(int area_index, int x, int y)
{
    const pleb_area_def *area = pleb_area(area_index);
    size_t index;
    if (!area) return true;
    if (area->start_x == x && area->start_y == y) return true;
    if (area->destination_x == x && area->destination_y == y) return true;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = &PLEB_OBJECTS[index];
        if (object->area == area_index &&
            object->x == x && object->y == y)
            return true;
        if (object->script == PLEB_SCRIPT_DOOR &&
            object->target_area == area_index &&
            object->target_x == x && object->target_y == y)
            return true;
    }
    return false;
}

static bool field_enemy_active(const pleb_field_enemy_state *field)
{
    return field && field->mode != PLEB_FIELD_DESPAWN;
}

static bool field_cells_visible(
    const game_state *game, int area_index, int start_x, int start_y,
    int end_x, int end_y)
{
    int delta_x = start_x < end_x ? end_x - start_x : start_x - end_x;
    int step_x = start_x < end_x ? 1 : -1;
    int delta_y = start_y < end_y ? start_y - end_y : end_y - start_y;
    int step_y = start_y < end_y ? 1 : -1;
    int error = delta_x + delta_y;
    int x = start_x;
    int y = start_y;
    for (;;) {
        int doubled_error;
        if (x == end_x && y == end_y) return true;
        doubled_error = error * 2;
        if (doubled_error >= delta_y) {
            error += delta_y;
            x += step_x;
        }
        if (doubled_error <= delta_x) {
            error += delta_x;
            y += step_y;
        }
        if (x == end_x && y == end_y) return true;
        if (!tile_walkable_for_game(game, area_index, x, y) ||
            field_cell_reserved(area_index, x, y))
            return false;
    }
}

static bool field_join_geometry(const game_state *game, int source_index,
                                int candidate_index)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_field_enemy_def *candidate = pleb_field_enemy(candidate_index);
    const pleb_field_enemy_state *source_state;
    const pleb_field_enemy_state *candidate_state;
    if (!game || !source || !candidate || source_index == candidate_index ||
        source->area != candidate->area)
        return false;
    source_state = &game->field_enemies[source_index];
    candidate_state = &game->field_enemies[candidate_index];
    return field_distance(
               source_state->x, source_state->y,
               candidate_state->x, candidate_state->y) <=
           PLEB_FIELD_JOIN_RADIUS &&
           field_cells_visible(
               game, source->area, source_state->x, source_state->y,
               candidate_state->x, candidate_state->y);
}

bool game_field_enemies_can_join(const game_state *game, int source_index,
                                 int candidate_index)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_field_enemy_def *candidate = pleb_field_enemy(candidate_index);
    const pleb_group_def *source_group;
    const pleb_group_def *candidate_group;
    const pleb_field_enemy_state *source_state;
    const pleb_field_enemy_state *candidate_state;
    if (!game || !source || !candidate || source_index == candidate_index)
        return false;
    source_group = pleb_group(
        pleb_field_enemy_group(source_index, game->story_stage));
    candidate_group = pleb_group(
        pleb_field_enemy_group(candidate_index, game->story_stage));
    source_state = &game->field_enemies[source_index];
    candidate_state = &game->field_enemies[candidate_index];
    return source_group && candidate_group &&
           source_group->enemy_count < PLEB_ENEMY_SLOTS &&
           candidate_group->enemy_count > 0 &&
           source_group->join_family && candidate_group->join_family &&
           strcmp(source_group->join_family,
                  candidate_group->join_family) == 0 &&
           field_enemy_active(source_state) &&
           field_enemy_active(candidate_state) &&
           candidate_state->mode != PLEB_FIELD_FLEE &&
           field_join_geometry(game, source_index, candidate_index);
}

static int field_enemy_at(const game_state *game, int area_index, int x, int y,
                          int except)
{
    size_t index;
    if (!game) return -1;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if ((int)index == except || definition->area != area_index ||
            !field_enemy_active(field))
            continue;
        if (field->x == x && field->y == y) return (int)index;
    }
    return -1;
}

static bool field_navigation_walkable(void *context, kilix_world_cell cell)
{
    const field_navigation_context *navigation = context;
    const pleb_field_enemy_def *definition;
    if (!navigation || !navigation->game) return false;
    definition = pleb_field_enemy(navigation->field_index);
    if (!definition ||
        !tile_walkable_for_game(
            navigation->game, definition->area,
            (int)cell.x, (int)cell.y))
        return false;
    if (field_hazard_at(
            definition->area, (int)cell.x, (int)cell.y))
        return false;
    if (field_cell_reserved(definition->area, (int)cell.x, (int)cell.y))
        return false;
    if (navigation->allow_goal &&
        (int)cell.x == navigation->goal_x &&
        (int)cell.y == navigation->goal_y)
        return true;
    if (field_enemy_at(navigation->game, definition->area,
                       (int)cell.x, (int)cell.y,
                       navigation->field_index) >= 0)
        return false;
    return !follower_at(
        navigation->game, definition->area, (int)cell.x, (int)cell.y);
}

static bool field_path_step(const game_state *game, int field_index,
                            int goal_x, int goal_y, bool allow_goal,
                            int *next_x, int *next_y)
{
    field_navigation_context context = {
        game, field_index, goal_x, goal_y, allow_goal
    };
    const pleb_field_enemy_state *field;
    kilix_world_grid grid;
    kilix_world_search search;
    uint32_t heap[GAME_FIELD_CELL_COUNT];
    size_t positions[GAME_FIELD_CELL_COUNT];
    uint32_t distance[GAME_FIELD_CELL_COUNT];
    size_t previous[GAME_FIELD_CELL_COUNT];
    uint8_t closed[GAME_FIELD_CELL_COUNT];
    kilix_world_cell path[GAME_FIELD_CELL_COUNT];
    size_t path_count = 0u;
    if (!game || !next_x || !next_y ||
        field_index < 0 ||
        (size_t)field_index >= PLEB_FIELD_ENEMY_COUNT)
        return false;
    field = &game->field_enemies[field_index];
    if (kilix_world_grid_init(
            &grid, GAME_WORLD_COLUMNS, GAME_WORLD_ROWS, &context,
            field_navigation_walkable, NULL, NULL) != KILIX_WORLD_OK ||
        kilix_world_search_bind(
            &search, heap, positions, distance, previous, closed,
            GAME_FIELD_CELL_COUNT) != KILIX_WORLD_OK ||
        kilix_world_find_path(
            &grid,
            (kilix_world_cell){(int32_t)field->x, (int32_t)field->y},
            (kilix_world_cell){(int32_t)goal_x, (int32_t)goal_y},
            &search, path, GAME_FIELD_CELL_COUNT, &path_count, NULL) !=
            KILIX_WORLD_OK ||
        path_count < 2u)
        return false;
    *next_x = (int)path[1].x;
    *next_y = (int)path[1].y;
    return true;
}

static void field_facing_vector(game_player_facing facing, int *dx, int *dy)
{
    *dx = 0;
    *dy = 0;
    if (facing == GAME_PLAYER_LEFT) *dx = -1;
    else if (facing == GAME_PLAYER_RIGHT) *dx = 1;
    else if (facing == GAME_PLAYER_UP) *dy = -1;
    else if (facing == GAME_PLAYER_DOWN) *dy = 1;
}

static game_player_facing field_facing_from_step(
    game_player_facing fallback, int dx, int dy)
{
    if (dx < 0) return GAME_PLAYER_LEFT;
    if (dx > 0) return GAME_PLAYER_RIGHT;
    if (dy < 0) return GAME_PLAYER_UP;
    if (dy > 0) return GAME_PLAYER_DOWN;
    return fallback;
}

static int maximum_party_level(const game_state *game)
{
    int level = 1;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            level = maximum_int(level, game->party[index].level);
    return level;
}

static bool party_safe_for_instant_victory(const game_state *game)
{
    bool joined = false;
    int index;
    if (!game) return false;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        joined = true;
        member = &game->party[index];
        if (game_member_vital_state(game, index) != PLEB_VITAL_READY ||
            condition_is_curable(member->condition))
            return false;
    }
    return joined;
}

static bool group_allows_instant_victory(const pleb_group_def *group)
{
    return group && !group->boss && !group->dangerous &&
           !group->status_critical;
}

bool game_field_instant_victory_eligible(
    const game_state *game, int field_index,
    pleb_encounter_advantage advantage)
{
    const pleb_field_enemy_def *field = pleb_field_enemy(field_index);
    const pleb_group_def *group;
    if (!game || !field || game->mode != GAME_MODE_WORLD ||
        advantage < PLEB_ADVANTAGE_NORMAL ||
        advantage >= PLEB_ADVANTAGE_COUNT ||
        advantage == PLEB_ADVANTAGE_ENEMY ||
        !field_enemy_active(&game->field_enemies[field_index]) ||
        !party_safe_for_instant_victory(game))
        return false;
    group = pleb_group(
        pleb_field_enemy_group(field_index, game->story_stage));
    return group_allows_instant_victory(group) &&
           maximum_party_level(game) >=
               field->flee_level + PLEB_FIELD_INSTANT_LEVEL_MARGIN;
}

static int proportional_group_reward(int reward, int enemy_count)
{
    if (reward <= 0 || enemy_count <= 0) return 0;
    return (reward + enemy_count - 1) / enemy_count;
}

static bool build_field_encounter_plan(
    const game_state *game, int source_index,
    pleb_encounter_advantage advantage, field_encounter_plan *plan)
{
    const pleb_field_enemy_def *source = pleb_field_enemy(source_index);
    const pleb_group_def *source_group;
    size_t index;
    int enemy;
    int source_group_index;
    if (!game || !source || !plan) return false;
    source_group_index =
        pleb_field_enemy_group(source_index, game->story_stage);
    source_group = pleb_group(source_group_index);
    if (!source_group || source_group->enemy_count < 1 ||
        source_group->enemy_count > PLEB_ENEMY_SLOTS)
        return false;
    (void)memset(plan, 0, sizeof *plan);
    for (enemy = 0; enemy < PLEB_ENEMY_SLOTS; ++enemy)
        plan->enemy_kinds[enemy] = -1;
    plan->source_index = source_index;
    plan->group_index = source_group_index;
    plan->enemy_count = source_group->enemy_count;
    for (enemy = 0; enemy < source_group->enemy_count; ++enemy)
        plan->enemy_kinds[enemy] = source_group->enemies[enemy];
    plan->cash_reward = source_group->cash;
    plan->xp_reward = source_group->xp;
    plan->actor_mask =
        UINT32_C(1) << (unsigned int)source_index;
    plan->actor_count = 1;
    plan->instant_victory =
        game_field_instant_victory_eligible(
            game, source_index, advantage);
    for (index = 0u;
         index < PLEB_FIELD_ENEMY_COUNT &&
         plan->actor_count < PLEB_FIELD_ENCOUNTER_ACTOR_CAP &&
         plan->enemy_count < PLEB_ENEMY_SLOTS;
         ++index) {
        const pleb_group_def *candidate_group;
        int contribution;
        if ((int)index == source_index ||
            !game_field_enemies_can_join(
                game, source_index, (int)index))
            continue;
        candidate_group = pleb_group(
            pleb_field_enemy_group((int)index, game->story_stage));
        if (!candidate_group) return false;
        contribution = candidate_group->enemies[0];
        if (!pleb_enemy(contribution)) return false;
        plan->enemy_kinds[plan->enemy_count++] = contribution;
        plan->cash_reward = capped_add(
            plan->cash_reward,
            proportional_group_reward(
                candidate_group->cash, candidate_group->enemy_count),
            PLEB_MAX_CASH);
        plan->xp_reward = capped_add(
            plan->xp_reward,
            proportional_group_reward(
                candidate_group->xp, candidate_group->enemy_count),
            PLEB_MAX_XP);
        plan->actor_mask |=
            UINT32_C(1) << (unsigned int)index;
        plan->actor_count++;
        if (!game_field_instant_victory_eligible(
                game, (int)index, advantage))
            plan->instant_victory = false;
    }
    return true;
}

static void despawn_field_encounter_actors(
    game_state *game, const field_encounter_plan *plan)
{
    size_t index;
    if (!game || !plan) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        pleb_field_enemy_state *field;
        if ((plan->actor_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        field = &game->field_enemies[index];
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps =
            PLEB_FIELD_ENEMIES[index].respawn_steps;
    }
}

static void reset_field_enemy(game_state *game, int field_index)
{
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field;
    if (!game || !definition || field_index < 0 ||
        field_index >= PLEB_FIELD_ENEMY_SLOTS)
        return;
    field = &game->field_enemies[field_index];
    (void)memset(field, 0, sizeof *field);
    field->x = definition->x;
    field->y = definition->y;
    field->facing = (game_player_facing)(field_index % 4);
    field->mode = PLEB_FIELD_IDLE;
}

static void initialize_field_enemies(game_state *game)
{
    size_t index;
    if (!game) return;
    (void)memset(game->field_enemies, 0, sizeof game->field_enemies);
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index)
        reset_field_enemy(game, (int)index);
    game->field_encounter_enemy = -1;
    game->field_encounter_mask = UINT32_C(0);
}

static void defer_legacy_field_spawn_conflicts(game_state *game)
{
    size_t index;
    if (!game) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area != game->area ||
            field->x != game->player_x || field->y != game->player_y)
            continue;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = 1;
    }
}

static void clear_field_encounter(game_state *game)
{
    if (!game) return;
    game->field_encounter_enemy = -1;
    game->field_encounter_mask = UINT32_C(0);
    game->encounter_cash_reward = 0;
    game->encounter_xp_reward = 0;
}

static pleb_encounter_advantage field_player_contact_advantage(
    const pleb_field_enemy_state *field, int dx, int dy)
{
    int facing_x;
    int facing_y;
    if (!field) return PLEB_ADVANTAGE_NORMAL;
    field_facing_vector(field->facing, &facing_x, &facing_y);
    return dx == facing_x && dy == facing_y ?
           PLEB_ADVANTAGE_PARTY : PLEB_ADVANTAGE_NORMAL;
}

static pleb_encounter_advantage field_enemy_contact_advantage(
    const game_state *game, int dx, int dy)
{
    int facing_x;
    int facing_y;
    if (!game) return PLEB_ADVANTAGE_NORMAL;
    field_facing_vector(game->player_facing, &facing_x, &facing_y);
    return dx == facing_x && dy == facing_y ?
           PLEB_ADVANTAGE_ENEMY : PLEB_ADVANTAGE_NORMAL;
}

static game_event begin_field_encounter(
    game_state *game, int field_index, pleb_encounter_advantage advantage)
{
    field_encounter_plan plan;
    game_state previous;
    game_event event;
    size_t index;
    int joined_index = -1;
    if (!game || game->mode != GAME_MODE_WORLD ||
        !build_field_encounter_plan(
            game, field_index, advantage, &plan))
        return GAME_EVENT_NONE;
    previous = *game;
    despawn_field_encounter_actors(game, &plan);
    if (plan.instant_victory) {
        event = complete_instant_field_encounter(game, &plan);
        if (event != GAME_EVENT_INSTANT_VICTORY) *game = previous;
        return event;
    }
    event = begin_composite_group(
        game, plan.group_index, -1, advantage,
        plan.enemy_kinds, plan.enemy_count,
        plan.cash_reward, plan.xp_reward);
    if (event != GAME_EVENT_ENCOUNTER) {
        *game = previous;
        return event;
    }
    game->field_encounter_enemy = field_index;
    game->field_encounter_mask = plan.actor_mask;
    game->encounter_cash_reward = plan.cash_reward;
    game->encounter_xp_reward = plan.xp_reward;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index)
        if ((int)index != field_index &&
            (plan.actor_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u) {
            joined_index = (int)index;
            break;
        }
    if (joined_index >= 0) {
        const pleb_group_def *joined_group = pleb_group(
            pleb_field_enemy_group(joined_index, game->story_stage));
        const pleb_enemy_def *joined_enemy =
            joined_group && joined_group->enemy_count > 0 ?
            pleb_enemy(joined_group->enemies[0]) : NULL;
        const char *opening =
            advantage == PLEB_ADVANTAGE_PARTY ? "PARTY OPENING" :
            advantage == PLEB_ADVANTAGE_ENEMY ? "ENEMY AMBUSH" :
                                                "EVEN OPENING";
        (void)snprintf(
            game->message, sizeof game->message,
            "ENEMY JOIN! %s joins the %s (%d complaints).",
            joined_enemy ? joined_enemy->name : "A nearby grievance",
            opening, game->enemy_count);
        clear_battle_log(game);
        push_battle_log(game);
        return GAME_EVENT_ENEMY_JOIN;
    }
    if (advantage == PLEB_ADVANTAGE_PARTY)
        return GAME_EVENT_PARTY_ADVANTAGE;
    if (advantage == PLEB_ADVANTAGE_ENEMY)
        return GAME_EVENT_ENEMY_ADVANTAGE;
    return GAME_EVENT_ENCOUNTER;
}

static game_event move_field_enemy(game_state *game, int field_index,
                                   int next_x, int next_y)
{
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    int dx = next_x - field->x;
    int dy = next_y - field->y;
    field->facing = field_facing_from_step(field->facing, dx, dy);
    if (game->area == PLEB_FIELD_ENEMIES[field_index].area &&
        next_x == game->player_x && next_y == game->player_y)
        return begin_field_encounter(
            game, field_index,
            field_enemy_contact_advantage(game, dx, dy));
    field->x = next_x;
    field->y = next_y;
    return GAME_EVENT_NONE;
}

static bool field_neighbor_available(const game_state *game, int field_index,
                                     int x, int y)
{
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    return definition &&
           tile_walkable_for_game(game, definition->area, x, y) &&
           !field_hazard_at(definition->area, x, y) &&
           !field_cell_reserved(definition->area, x, y) &&
           field_enemy_at(game, definition->area, x, y, field_index) < 0 &&
           !follower_at(game, definition->area, x, y);
}

static void patrol_field_enemy(game_state *game, int field_index)
{
    static const int directions[4][2] = {
        {0, -1}, {-1, 0}, {1, 0}, {0, 1}
    };
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    unsigned int start = next_random(game) % UINT32_C(4);
    unsigned int offset;
    for (offset = 0u; offset < 4u; ++offset) {
        unsigned int direction = (start + offset) % 4u;
        int next_x = field->x + directions[direction][0];
        int next_y = field->y + directions[direction][1];
        if (field_distance(next_x, next_y,
                           definition->x, definition->y) >
                definition->patrol_radius ||
            !field_neighbor_available(game, field_index, next_x, next_y))
            continue;
        (void)move_field_enemy(game, field_index, next_x, next_y);
        break;
    }
    field->mode = PLEB_FIELD_IDLE;
    field->wait_steps = 0;
}

static void flee_field_enemy(game_state *game, int field_index)
{
    static const int directions[4][2] = {
        {0, -1}, {-1, 0}, {1, 0}, {0, 1}
    };
    const pleb_field_enemy_def *definition = pleb_field_enemy(field_index);
    pleb_field_enemy_state *field = &game->field_enemies[field_index];
    unsigned int start = next_random(game) % UINT32_C(4);
    int best_x = field->x;
    int best_y = field->y;
    int best_distance =
        field_distance(field->x, field->y, game->player_x, game->player_y);
    unsigned int offset;
    for (offset = 0u; offset < 4u; ++offset) {
        unsigned int direction = (start + offset) % 4u;
        int next_x = field->x + directions[direction][0];
        int next_y = field->y + directions[direction][1];
        int distance;
        if (field_distance(next_x, next_y,
                           definition->x, definition->y) >
                definition->leash_radius ||
            !field_neighbor_available(game, field_index, next_x, next_y))
            continue;
        distance =
            field_distance(next_x, next_y, game->player_x, game->player_y);
        if (distance > best_distance) {
            best_x = next_x;
            best_y = next_y;
            best_distance = distance;
        }
    }
    if (best_x == field->x && best_y == field->y) {
        field->mode = PLEB_FIELD_RETURN;
        field->wait_steps = 0;
    } else {
        (void)move_field_enemy(game, field_index, best_x, best_y);
    }
}

static void respawn_field_enemies(game_state *game)
{
    size_t index;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        pleb_field_enemy_state *field = &game->field_enemies[index];
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        if (field->mode != PLEB_FIELD_DESPAWN) continue;
        if (field->respawn_steps > 0) field->respawn_steps--;
        if (field->respawn_steps > 0) continue;
        if (field_enemy_at(game, definition->area,
                           definition->x, definition->y, (int)index) >= 0 ||
            follower_at(
                game, definition->area, definition->x, definition->y)) {
            field->respawn_steps = 1;
            continue;
        }
        reset_field_enemy(game, (int)index);
    }
}

static game_event advance_field_enemies(game_state *game)
{
    game_event notice_event = GAME_EVENT_NONE;
    size_t index;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    ensure_follower_leader_synced(game);
    respawn_field_enemies(game);
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        pleb_field_enemy_state *field = &game->field_enemies[index];
        int distance;
        int next_x;
        int next_y;
        game_event event;
        if (definition->area != game->area || !field_enemy_active(field))
            continue;
        distance = field_distance(
            field->x, field->y, game->player_x, game->player_y);
        if ((field->mode == PLEB_FIELD_IDLE ||
             field->mode == PLEB_FIELD_PATROL ||
             field->mode == PLEB_FIELD_RETURN) &&
            distance <= definition->notice_radius) {
            field->wait_steps = 0;
            field->facing = field_facing_from_step(
                field->facing, game->player_x - field->x,
                game->player_y - field->y);
            if (maximum_party_level(game) >= definition->flee_level) {
                field->mode = PLEB_FIELD_FLEE;
                if (notice_event == GAME_EVENT_NONE)
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s notices the party and decides elsewhere is safer.",
                        pleb_enemy(
                            PLEB_GROUPS[pleb_field_enemy_group(
                                (int)index, game->story_stage)]
                                .enemies[0])->name);
            } else {
                field->mode = PLEB_FIELD_NOTICE;
                if (notice_event == GAME_EVENT_NONE)
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s notices the party!",
                        pleb_enemy(
                            PLEB_GROUPS[pleb_field_enemy_group(
                                (int)index, game->story_stage)]
                                .enemies[0])->name);
            }
            notice_event = GAME_EVENT_NOTICE;
            continue;
        }
        if (field->mode == PLEB_FIELD_IDLE) {
            field->wait_steps++;
            if (field->wait_steps >= definition->pace) {
                field->mode = PLEB_FIELD_PATROL;
                field->wait_steps = 0;
            }
        } else if (field->mode == PLEB_FIELD_PATROL) {
            patrol_field_enemy(game, (int)index);
        } else if (field->mode == PLEB_FIELD_NOTICE) {
            field->mode = PLEB_FIELD_CHASE;
            field->wait_steps = 0;
        } else if (field->mode == PLEB_FIELD_CHASE) {
            if (field_distance(field->x, field->y,
                               definition->x, definition->y) >=
                    definition->leash_radius) {
                field->mode = PLEB_FIELD_RETURN;
                field->wait_steps = 0;
                continue;
            }
            if (field_path_step(
                    game, (int)index, game->player_x, game->player_y,
                    true, &next_x, &next_y)) {
                event = move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (event != GAME_EVENT_NONE) return event;
            }
            if (game->mode == GAME_MODE_WORLD &&
                field_distance(field->x, field->y,
                               definition->x, definition->y) <
                    definition->leash_radius &&
                field_path_step(
                    game, (int)index, game->player_x, game->player_y,
                    true, &next_x, &next_y)) {
                event = move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (event != GAME_EVENT_NONE) return event;
            }
        } else if (field->mode == PLEB_FIELD_FLEE) {
            if (distance > definition->notice_radius + 1 ||
                field_distance(field->x, field->y,
                               definition->x, definition->y) >=
                    definition->leash_radius) {
                field->mode = PLEB_FIELD_RETURN;
                field->wait_steps = 0;
            } else {
                flee_field_enemy(game, (int)index);
            }
        } else if (field->mode == PLEB_FIELD_RETURN) {
            if (field->x == definition->x &&
                field->y == definition->y) {
                field->mode = PLEB_FIELD_IDLE;
                field->wait_steps = 0;
            } else if (field_path_step(
                           game, (int)index,
                           definition->x, definition->y,
                           false, &next_x, &next_y)) {
                (void)move_field_enemy(
                    game, (int)index, next_x, next_y);
                if (field->x == definition->x &&
                    field->y == definition->y) {
                    field->mode = PLEB_FIELD_IDLE;
                    field->wait_steps = 0;
                }
            }
        }
    }
    return notice_event;
}

static bool party_conscious(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            return true;
    return false;
}

static int first_conscious(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            return index;
    return -1;
}

static int first_joined(const game_state *game)
{
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            return index;
    return -1;
}

static int next_joined(const game_state *game, int after, int direction)
{
    int offset;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int index =
            (after + direction * offset) % PLEB_PARTY_COUNT;
        if (index < 0) index += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            return index;
    }
    return after;
}

static int joined_front_count(const game_state *game)
{
    int count = 0;
    int index;
    if (!game) return 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->formation[index] == PLEB_FORMATION_FRONT)
            count++;
    return count;
}

static void ensure_joined_front(game_state *game)
{
    int member;
    if (!game || joined_front_count(game) > 0) return;
    member = first_joined(game);
    if (member >= 0) game->formation[member] = PLEB_FORMATION_FRONT;
}

bool game_party_join(game_state *game, int member_index)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    uint32_t member_bit;
    int trail_count;
    if (!game || member_index < 0 || member_index >= PLEB_PARTY_COUNT ||
        mode_is_battle(game->mode))
        return false;
    ensure_follower_leader_synced(game);
    member_bit = UINT32_C(1) << (unsigned int)member_index;
    if ((game->joined_mask & member_bit) != 0u) return true;
    trail_count = capture_follower_trail(game, trail);
    game->joined_mask |= member_bit;
    ensure_joined_front(game);
    realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_party_leave(game_state *game, int member_index)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    uint32_t member_bit;
    int replacement;
    int trail_count;
    if (!game || member_index <= PLEB_ROLE_KID ||
        member_index >= PLEB_PARTY_COUNT ||
        mode_is_battle(game->mode))
        return false;
    ensure_follower_leader_synced(game);
    member_bit = UINT32_C(1) << (unsigned int)member_index;
    if ((game->joined_mask & member_bit) == 0u) return false;
    trail_count = capture_follower_trail(game, trail);
    game->joined_mask &= ~member_bit;
    replacement = first_joined(game);
    if (replacement < 0 || first_conscious(game) < 0) {
        game->joined_mask |= member_bit;
        return false;
    }
    if (game->active_member == member_index)
        game->active_member = first_conscious(game);
    if (game->active_member < 0) game->active_member = replacement;
    if (game->selected_party == member_index)
        game->selected_party = replacement;
    if (game->inventory_owner == member_index)
        game->inventory_owner = replacement;
    if (game->inventory_target == member_index)
        game->inventory_target = replacement;
    if (game->service_owner == member_index)
        game->service_owner = replacement;
    if (game->inventory_verb == PLEB_INVENTORY_GIVE &&
        game->inventory_target == game->inventory_owner)
        game->inventory_target =
            next_joined(game, game->inventory_owner, 1);
    ensure_joined_front(game);
    realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_guest_join(game_state *game, pleb_guest_kind kind)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    int trail_count;
    if (!game || kind < PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ||
        kind >= PLEB_GUEST_KIND_COUNT ||
        mode_is_battle(game->mode))
        return false;
    ensure_follower_leader_synced(game);
    trail_count = capture_follower_trail(game, trail);
    if (game->guest.kind != kind) {
        game->guest.kind = kind;
        game->guest.max_hp = 48 + (int)kind * 8;
        game->guest.hp = game->guest.max_hp;
        game->guest.assists = 0u;
    }
    game->guest.active = true;
    realign_follower_membership(game, trail, trail_count);
    return true;
}

bool game_guest_leave(game_state *game)
{
    pleb_follower_state trail[PLEB_FOLLOWER_SLOTS - 1];
    int trail_count;
    if (!game || !game->guest.active ||
        mode_is_battle(game->mode))
        return false;
    ensure_follower_leader_synced(game);
    trail_count = capture_follower_trail(game, trail);
    game->guest.active = false;
    realign_follower_membership(game, trail, trail_count);
    return true;
}

static int lowest_target_hp(const game_state *game)
{
    int result = -1;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) == 0u ||
            member->hp <= 0)
            continue;
        if (result < 0 || member->target_hp * game->party[result].max_hp <
                          game->party[result].target_hp * member->max_hp)
            result = index;
    }
    return result;
}

static int first_unconscious(const game_state *game)
{
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp <= 0)
            return index;
    return -1;
}

static bool enemy_active(const pleb_enemy_state *enemy)
{
    return enemy && enemy->hp > 0 &&
           enemy->condition != PLEB_ENEMY_SURRENDERED &&
           enemy->condition != PLEB_ENEMY_DEFEATED;
}

static int first_active_enemy(const game_state *game)
{
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (enemy_active(&game->enemies[index])) return index;
    return -1;
}

static int resolved_enemy_count(const game_state *game)
{
    int count = 0;
    int index;
    for (index = 0; index < game->enemy_count; ++index)
        if (!enemy_active(&game->enemies[index])) count++;
    return count;
}

static void update_timing_pattern(game_state *game)
{
    const pleb_enemy_def *definition;
    if (!game || game->target_enemy < 0 ||
        game->target_enemy >= game->enemy_count)
        return;
    definition = pleb_enemy(game->enemies[game->target_enemy].kind);
    if (definition) game->timing_pattern = definition->timing;
}

int game_timing_grade(const game_state *game)
{
    int phase;
    int distance;
    int perfect;
    int good;
    if (!game) return 0;
    perfect = game->timing_assist ? 6 : 3;
    good = game->timing_assist ? 15 : 10;
    if (game->timing_pattern == PLEB_TIMING_BOUNCE) {
        phase = (int)(game->tick % UINT32_C(48));
        if (phase > 24) phase = 48 - phase;
        distance = phase > 12 ? phase - 12 : 12 - phase;
    } else if (game->timing_pattern == PLEB_TIMING_DOUBLE) {
        int first;
        int second;
        phase = (int)(game->tick % UINT32_C(72));
        first = phase > 18 ? phase - 18 : 18 - phase;
        second = phase > 54 ? phase - 54 : 54 - phase;
        distance = minimum_int(first, second);
    } else {
        phase = (int)(game->tick % UINT32_C(60));
        distance = phase > 30 ? phase - 30 : 30 - phase;
    }
    if (distance <= perfect) return 2;
    if (distance <= good) return 1;
    return 0;
}

int game_standard_bash_damage(const game_state *game, int party_index,
                              int enemy_index, int timing_grade)
{
    const pleb_party_member *member;
    const pleb_enemy_def *enemy;
    int damage;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        enemy_index < 0 || enemy_index >= game->enemy_count ||
        timing_grade < 0 || timing_grade > 2)
        return 0;
    member = &game->party[party_index];
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return 0;
    damage =
             game_member_stat(game, party_index, PLEB_STAT_OFFENSE) +
             member_attack_bonus(member) + timing_grade * 4 -
             enemy->defense;
    damage += maximum_int(
        0,
        condition_magnitude_for(
            member->condition,
            PLEB_CONDITION_EFFECT_INSPIRE) - 1);
    damage = maximum_int(1, damage);
    if (game->formation[party_index] == PLEB_FORMATION_BACK)
        damage = maximum_int(
            1, damage * GAME_BACK_ROW_NUMERATOR /
                   GAME_BACK_ROW_DENOMINATOR);
    return damage;
}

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

static bash_result resolve_bash(const game_state *game, int party_index,
                                int enemy_index, int timing_grade,
                                uint32_t hit_random,
                                uint32_t variance_random,
                                uint32_t critical_random)
{
    bash_result result = {0};
    const pleb_enemy_def *enemy;
    int varied;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        enemy_index < 0 || enemy_index >= game->enemy_count ||
        timing_grade < 0 || timing_grade > 2)
        return result;
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return result;
    result.base_damage = game_standard_bash_damage(
        game, party_index, enemy_index, timing_grade);
    result.hit_chance = timing_grade == 2 ? 100 :
        clamp_int(game_member_accuracy(game, party_index) +
                  timing_grade * 6 - enemy->evasion, 35, 100);
    result.hit_roll = (int)(hit_random % UINT32_C(100));
    result.hit = result.hit_roll < result.hit_chance;
    if (!result.hit) return result;
    result.variance =
        (int)(variance_random % UINT32_C(5)) - 2;
    varied = maximum_int(1, result.base_damage + result.variance);
    result.critical_chance =
        game_member_critical_chance(game, party_index, timing_grade);
    result.critical_roll =
        (int)(critical_random % UINT32_C(100));
    result.critical =
        result.critical_roll < result.critical_chance;
    result.damage = result.critical ?
        maximum_int(1, varied * 3 / 2) : varied;
    return result;
}

game_event game_standard_attack(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_BASH);
    if (game->mode != GAME_MODE_WORLD || game->transition_ticks > 0 ||
        game->standard_attack_ticks > 0 ||
        game->party[PLEB_ROLE_KID].hp <= 0)
        return GAME_EVENT_NONE;
    game->standard_attack_ticks = GAME_STANDARD_ATTACK_TICKS;
    game->standard_attack_actor = PLEB_ROLE_KID;
    game->standard_attack_target = -1;
    game->active_member = PLEB_ROLE_KID;
    set_message(game, "Pip swings the Bent Bat through a full practice arc.");
    return GAME_EVENT_HIT;
}

static bool level_member(pleb_party_member *member, int index)
{
    bool leveled = false;
    while (member->level < PLEB_PROGRESSION.max_level) {
        int required = pleb_xp_for_level(member->level);
        int old_hp = member->max_hp;
        int old_pp = member->max_pp;
        if (required < 1 || member->xp < required) break;
        member->xp -= required;
        member->level++;
        member->max_hp = member_max_hp(index, member->level);
        member->max_pp = member_max_pp(index, member->level);
        member->target_hp = minimum_int(member->max_hp,
                                        member->target_hp +
                                        member->max_hp - old_hp + 7);
        member->hp = minimum_int(member->max_hp,
                                 member->hp + member->max_hp - old_hp + 7);
        member->pp = minimum_int(member->max_pp,
                                 member->pp + member->max_pp - old_pp + 3);
        leveled = true;
    }
    if (member->level >= PLEB_PROGRESSION.max_level)
        member->xp = 0;
    return leveled;
}

static void recover_party(game_state *game)
{
    const pleb_area_def *area;
    bool defeated =
        game->mode == GAME_MODE_ENCOUNTER || !party_conscious(game);
    int lost_cash = defeated ? game->cash / 2 : 0;
    int index;
    if (defeated && game->campaign_program >= 0 &&
        game->campaign_pc > 0) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if (program && game->campaign_pc <= program->instruction_count &&
            program->instructions[
                game->campaign_pc - 1].opcode == PLEB_CAMPAIGN_BATTLE)
            game->campaign_pc--;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member->hp = maximum_int(1, member->max_hp / 2);
        member->target_hp = member->hp;
        member->pp = member->max_pp / 2;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
    }
    if (game->guest.active)
        game->guest.hp = maximum_int(1, game->guest.max_hp / 2);
    game->active_member = first_conscious(game);
    game->selected_party = game->active_member;
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->encounter_group = -1;
    game->scripted_battle_object = -1;
    clear_field_encounter(game);
    clear_battle_order(game);
    clear_battle_defenses(game);
    clear_battle_log(game);
    clear_standard_attack(game);
    if (defeated) {
        game->last_battle_outcome = PLEB_BATTLE_OUTCOME_DEFEAT;
        game->cash -= lost_cash;
        game->defeat_count++;
    }
    area = pleb_area(game->checkpoint_area);
    if (area &&
        tile_walkable_for_game(
            game, game->checkpoint_area,
            game->checkpoint_x, game->checkpoint_y))
        (void)transition_party(
            game, game->checkpoint_area,
            game->checkpoint_x, game->checkpoint_y);
    else {
        area = pleb_area(game->area);
        if (area)
            (void)transition_party(
                game, game->area, area->start_x, area->start_y);
        else
            rejoin_followers(game);
    }
    if (!area)
        rejoin_followers(game);
    if (defeated)
        (void)snprintf(
            game->message, sizeof game->message,
            "Mom restores the party at its checkpoint; $%d cash is lost. Bank and stored goods stay safe.",
            lost_cash);
    else
        set_message(game, "The party regroups at its last safe checkpoint.");
    if (defeated && game->campaign_program >= 0) {
        game->mode = GAME_MODE_CAMPAIGN;
        set_message(
            game,
            "The party regroups. Enter retries the unfinished event battle.");
    }
}

static bool story_flag_is_set(const game_state *game, int flag)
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
    refresh_party_psi(game);
    return true;
}

static void apply_script_completion(game_state *game)
{
    const pleb_object_def *object = pleb_object(game->scripted_battle_object);
    if (!object) return;
    (void)apply_story_progress(game, object);
    discover_current_destination(game);
    game->scripted_battle_object = -1;
}

static int member_reward_xp(const game_state *game, int party_index,
                            int base_xp, int leader_level)
{
    const pleb_party_member *member;
    int64_t percent = 100;
    int64_t reward;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        base_xp < 0 ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)party_index)) == UINT32_C(0))
        return 0;
    member = &game->party[party_index];
    if (member->level >= PLEB_PROGRESSION.max_level) return 0;
    if (member->hp <= 0)
        percent = PLEB_PROGRESSION.unconscious_xp_percent;
    if (member->level + PLEB_PROGRESSION.catch_up_level_gap <=
        leader_level)
        percent =
            percent * PLEB_PROGRESSION.catch_up_xp_percent / 100;
    reward = (int64_t)base_xp * percent / 100;
    return reward > PLEB_MAX_XP ? PLEB_MAX_XP : (int)reward;
}

static bool grant_encounter_rewards(
    game_state *game, int base_cash, int base_xp, bool peaceful,
    int *cash_awarded, int *xp_awarded)
{
    bool leveled = false;
    int cash;
    int xp;
    int leader_level;
    int index;
    if (!game || base_cash < 0 || base_xp < 0) return false;
    cash = capped_add(base_cash, game->story_stage * 2, PLEB_MAX_CASH);
    xp = capped_add(base_xp, game->story_stage, PLEB_MAX_XP);
    leader_level = maximum_party_level(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        int member_xp;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member_xp = member_reward_xp(
            game, index, xp, leader_level);
        member->xp = capped_add(
            member->xp, member_xp, PLEB_MAX_XP);
        if (member->hp <= 0) member->hp = 1;
        if (member->target_hp <= 0) member->target_hp = 1;
        if (peaceful && member->bond < 10) member->bond++;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
        if (level_member(member, index)) leveled = true;
        refresh_member_psi(game, index);
    }
    if (game->auto_deposit) {
        int deposited = minimum_int(
            cash, PLEB_MAX_CASH - game->bank_balance);
        game->bank_balance += deposited;
        game->cash = capped_add(
            game->cash, cash - deposited, PLEB_MAX_CASH);
    } else {
        game->cash = capped_add(game->cash, cash, PLEB_MAX_CASH);
    }
    if ((game->event_serial & UINT32_C(1)) == 0u) {
        int recipient = inventory_recipient(
            game, game->active_member, 0, 1);
        if (recipient >= 0)
            (void)inventory_add(game, recipient, 0, 1);
    }
    if (cash_awarded) *cash_awarded = cash;
    if (xp_awarded) *xp_awarded = xp;
    return leveled;
}

static game_event complete_instant_field_encounter(
    game_state *game, const field_encounter_plan *plan)
{
    bool leveled;
    int cash;
    int xp;
    if (!game || !plan || game->mode != GAME_MODE_WORLD ||
        !plan->instant_victory || plan->actor_mask == UINT32_C(0))
        return GAME_EVENT_NONE;
    leveled = grant_encounter_rewards(
        game, plan->cash_reward, plan->xp_reward, false, &cash, &xp);
    clear_field_encounter(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_VICTORY;
    game->flash_ticks = game->reduced_motion ? 0 : 7;
    game->transition_ticks = game->reduced_motion ? 0 : 5;
    game->event_serial++;
    if (leveled)
        (void)snprintf(
            game->message, sizeof game->message,
            "INSTANT WIN! LEVEL UP; base %d XP, $%d. Down %d%%; %d-level catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_level_gap,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "INSTANT WIN! Base %d XP, $%d. Down %d%%; %d-level catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_level_gap,
            PLEB_PROGRESSION.catch_up_xp_percent);
    return GAME_EVENT_INSTANT_VICTORY;
}

static game_event complete_battle(game_state *game)
{
    const pleb_group_def *group = pleb_group(game->encounter_group);
    bool peaceful = true;
    bool leveled;
    int bond_recipients = 0;
    int index;
    int cash;
    int xp;
    if (!group || game->encounter_cash_reward < 0 ||
        game->encounter_xp_reward < 0)
        return GAME_EVENT_NONE;
    for (index = 0; index < game->enemy_count; ++index)
        if (game->enemies[index].condition != PLEB_ENEMY_SURRENDERED)
            peaceful = false;
    if (peaceful)
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].bond < 10)
                bond_recipients++;
    leveled = grant_encounter_rewards(
        game, game->encounter_cash_reward, game->encounter_xp_reward,
        peaceful, &cash, &xp);
    apply_script_completion(game);
    game->mode = game->campaign_complete ? GAME_MODE_COMPLETE : GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->target_enemy = 0;
    game->encounter_group = -1;
    clear_field_encounter(game);
    game->transition_ticks = 0;
    clear_battle_order(game);
    clear_battle_defenses(game);
    clear_battle_log(game);
    clear_standard_attack(game);
    game->last_battle_outcome = peaceful ?
        PLEB_BATTLE_OUTCOME_SURRENDER : PLEB_BATTLE_OUTCOME_VICTORY;
    game->event_serial++;
    (void)advance_item_transformations(game, false);
    if (peaceful)
        (void)snprintf(
            game->message, sizeof game->message,
            "BACK DOWN: base %d XP, $%d; +1 Bond for %d below cap 10. "
            "Down %d%%; catch-up %d%%.",
            xp, cash, bond_recipients,
            PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else if (leveled)
        (void)snprintf(
            game->message, sizeof game->message,
            "VICTORY! LEVEL UP; base %d XP, $%d. Down %d%%; catch-up %d%%.",
            xp, cash, PLEB_PROGRESSION.unconscious_xp_percent,
            PLEB_PROGRESSION.catch_up_xp_percent);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "VICTORY: base %d XP, $%d. Down %d%%; catch-up %d%%.",
                       xp, cash,
                       PLEB_PROGRESSION.unconscious_xp_percent,
                       PLEB_PROGRESSION.catch_up_xp_percent);
    if (game->campaign_program >= 0) {
        game_event event = continue_campaign(game);
        return event == GAME_EVENT_NONE ? GAME_EVENT_VICTORY : event;
    }
    return GAME_EVENT_VICTORY;
}

static uint32_t campaign_milestone_mask_all(void)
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
    if (inventory_item_group_owned(item)) {
        if (inventory_add(game, preferred_actor, item, 1))
            return true;
        return game_inventory_quantity(
                   game, preferred_actor, item) > 0;
    }
    recipient = inventory_recipient(
        game, preferred_actor, item, 1);
    if (recipient >= 0)
        return inventory_add(game, recipient, item, 1);
    recipient =
        (game->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)preferred_actor)) != UINT32_C(0) ?
        preferred_actor : first_joined(game);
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
    game->inventory_target = next_joined(game, recipient, 1);
    game->inventory_verb = PLEB_INVENTORY_USE;
    game->return_mode = GAME_MODE_CAMPAIGN;
    game->mode = GAME_MODE_INVENTORY;
    set_message(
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
            refresh_party_psi(game);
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
        if (!tile_walkable_for_game(
                game, game->area, instruction->a, instruction->b))
            return false;
        game->player_x = instruction->a;
        game->player_y = instruction->b;
        rejoin_followers(game);
        return true;
    case PLEB_CAMPAIGN_TRANSITION:
        return transition_party(
            game, instruction->a, instruction->b, instruction->c);
    case PLEB_CAMPAIGN_GIVE_CASH:
        game->cash = capped_add(
            game->cash, instruction->a, PLEB_MAX_CASH);
        return true;
    case PLEB_CAMPAIGN_COMPLETE:
        if (game->milestone_flags != campaign_milestone_mask_all())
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
        set_message(
            game,
            "The listening route remains open. Enter recalls each scene.");
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "MILESTONE COMPLETE // %s",
            game_campaign_objective(game));
}

static game_event continue_campaign(game_state *game)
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
            set_message(game, instruction->text);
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
                set_message(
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
    dismount_party(game);
    game->campaign_program = milestone->program;
    game->campaign_pc = 0;
    game->campaign_wait_ticks = 0;
    game->campaign_choice = 0;
    game->mode = GAME_MODE_CAMPAIGN;
    game->return_mode = GAME_MODE_WORLD;
    (void)continue_campaign(game);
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

static int conscious_target_by_roll(const game_state *game, uint32_t roll)
{
    int total_weight = 0;
    int index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask & (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            total_weight +=
                game->formation[index] == PLEB_FORMATION_FRONT ?
                GAME_FRONT_TARGET_WEIGHT : GAME_BACK_TARGET_WEIGHT;
    if (total_weight == 0) return -1;
    roll %= (uint32_t)total_weight;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int weight;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            game->party[index].hp <= 0)
            continue;
        weight = game->formation[index] == PLEB_FORMATION_FRONT ?
                 GAME_FRONT_TARGET_WEIGHT : GAME_BACK_TARGET_WEIGHT;
        if (roll < (uint32_t)weight) return index;
        roll -= (uint32_t)weight;
    }
    return -1;
}

typedef enum enemy_ai_action {
    ENEMY_AI_STRIKE = 0,
    ENEMY_AI_MEND,
    ENEMY_AI_RALLY
} enemy_ai_action;

static const pleb_enemy_ai_def *enemy_ai_profile_for_state(
    const game_state *game, int enemy_index)
{
    const pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    int profile;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return NULL;
    enemy = &game->enemies[enemy_index];
    definition = pleb_enemy(enemy->kind);
    if (!definition) return NULL;
    profile = definition->ai_profile;
    if (definition->phase_hp_percent > 0 &&
        enemy->hp * 100 <=
            enemy->max_hp * definition->phase_hp_percent)
        profile = definition->phase_profile;
    return pleb_enemy_ai_profile(profile);
}

static enemy_ai_action enemy_ai_action_for_roll(
    const pleb_enemy_ai_def *profile, uint32_t roll)
{
    int choice;
    if (!profile) return ENEMY_AI_STRIKE;
    choice = (int)(roll % UINT32_C(100));
    if (choice < profile->strike_weight)
        return ENEMY_AI_STRIKE;
    choice -= profile->strike_weight;
    if (choice < profile->mend_weight)
        return ENEMY_AI_MEND;
    return ENEMY_AI_RALLY;
}

static int enemy_row_target(
    const game_state *game, pleb_formation_row row, uint32_t roll)
{
    int candidates = 0;
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            game->formation[index] == row)
            candidates++;
    if (candidates == 0) return -1;
    candidates = (int)(roll % (uint32_t)candidates);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            game->formation[index] == row &&
            candidates-- == 0)
            return index;
    return -1;
}

static int highest_pp_target(const game_state *game)
{
    int result = -1;
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
            game->party[index].hp > 0 &&
            (result < 0 ||
             game->party[index].pp > game->party[result].pp))
            result = index;
    return result;
}

static int enemy_target_for_profile(
    const game_state *game, const pleb_enemy_ai_def *profile,
    uint32_t roll)
{
    int target = -1;
    if (!profile) return conscious_target_by_roll(game, roll);
    switch (profile->target) {
    case PLEB_ENEMY_TARGET_LOWEST_HP:
        target = lowest_target_hp(game);
        break;
    case PLEB_ENEMY_TARGET_HIGHEST_PP:
        target = highest_pp_target(game);
        break;
    case PLEB_ENEMY_TARGET_FRONT:
        target = enemy_row_target(game, PLEB_FORMATION_FRONT, roll);
        break;
    case PLEB_ENEMY_TARGET_BACK:
        target = enemy_row_target(game, PLEB_FORMATION_BACK, roll);
        break;
    case PLEB_ENEMY_TARGET_RANDOM:
    case PLEB_ENEMY_TARGET_POLICY_COUNT:
        break;
    }
    return target >= 0 ? target :
        conscious_target_by_roll(game, roll);
}

static int enemy_authored_max_mood(
    const game_state *game, const pleb_enemy_state *enemy)
{
    const pleb_enemy_def *definition =
        enemy ? pleb_enemy(enemy->kind) : NULL;
    return definition ?
        minimum_int(
            PLEB_MAX_MOOD, definition->mood + game->story_stage) : 0;
}

static bool enemy_group_needs_rally(const game_state *game)
{
    int index;
    if (!game) return false;
    for (index = 0; index < game->enemy_count; ++index)
        if (enemy_active(&game->enemies[index]) &&
            game->enemies[index].mood <
                enemy_authored_max_mood(game, &game->enemies[index]))
            return true;
    return false;
}

static const char *enemy_defeat_effect_name(
    pleb_enemy_defeat_effect effect)
{
    switch (effect) {
    case PLEB_ENEMY_DEFEAT_NONE: return "QUIET";
    case PLEB_ENEMY_DEFEAT_SOFTEN: return "SOFTEN";
    case PLEB_ENEMY_DEFEAT_FORTIFY: return "FORTIFY";
    case PLEB_ENEMY_DEFEAT_HARDEN: return "HARDEN";
    case PLEB_ENEMY_DEFEAT_EFFECT_COUNT: break;
    }
    return "?";
}

static int process_enemy_defeat_effects(game_state *game)
{
    int processed = 0;
    int source;
    if (!game) return 0;
    for (source = 0; source < game->enemy_count; ++source) {
        pleb_enemy_state *defeated = &game->enemies[source];
        const pleb_enemy_def *definition;
        int affected = 0;
        int target;
        if (defeated->hp > 0 ||
            defeated->condition == PLEB_ENEMY_SURRENDERED ||
            defeated->condition == PLEB_ENEMY_DEFEATED)
            continue;
        definition = pleb_enemy(defeated->kind);
        if (!definition) continue;
        defeated->condition = PLEB_ENEMY_DEFEATED;
        for (target = 0; target < game->enemy_count; ++target) {
            pleb_enemy_state *other = &game->enemies[target];
            const pleb_enemy_def *other_definition;
            int previous;
            if (target == source || !enemy_active(other))
                continue;
            other_definition = pleb_enemy(other->kind);
            if (!other_definition) continue;
            previous = definition->defeat_effect ==
                PLEB_ENEMY_DEFEAT_FORTIFY ?
                other->hp : other->mood;
            if (definition->defeat_effect ==
                PLEB_ENEMY_DEFEAT_SOFTEN) {
                other->mood = maximum_int(
                    0, other->mood - definition->defeat_power);
                if (other->mood <=
                    other_definition->surrender_threshold)
                    other->condition = PLEB_ENEMY_SURRENDERED;
            } else if (definition->defeat_effect ==
                       PLEB_ENEMY_DEFEAT_FORTIFY) {
                other->hp = minimum_int(
                    other->max_hp,
                    other->hp + definition->defeat_power);
            } else if (definition->defeat_effect ==
                       PLEB_ENEMY_DEFEAT_HARDEN) {
                other->mood = minimum_int(
                    enemy_authored_max_mood(game, other),
                    other->mood + definition->defeat_power);
            }
            if (previous !=
                (definition->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_FORTIFY ?
                 other->hp : other->mood))
                affected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s defeat: %s %d remaining complaint%s.",
            definition->name,
            enemy_defeat_effect_name(definition->defeat_effect),
            affected, affected == 1 ? "" : "s");
        push_battle_log(game);
        processed++;
    }
    return processed;
}

static void guest_phase(game_state *game)
{
    int target;
    pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    if (!game->guest.active || game->guest.hp <= 0) return;
    target = first_active_enemy(game);
    if (target < 0) return;
    enemy = &game->enemies[target];
    definition = pleb_enemy(enemy->kind);
    if (!definition) return;
    if ((game->guest.assists & UINT32_C(1)) == 0u) {
        enemy->mood = maximum_int(
            definition->surrender_threshold + 1, enemy->mood - 7);
    } else {
        enemy->hp = maximum_int(1, enemy->hp - 5);
    }
    game->guest.assists++;
}

static int action_token_speed(const game_state *game, int token)
{
    if (token >= 0 && token < PLEB_PARTY_COUNT)
        return game_member_speed(game, token);
    if (token >= PLEB_PARTY_COUNT && token < PLEB_ACTION_SLOTS) {
        int enemy_index = token - PLEB_PARTY_COUNT;
        const pleb_enemy_def *definition =
            enemy_index < game->enemy_count ?
            pleb_enemy(game->enemies[enemy_index].kind) : NULL;
        return definition ? definition->speed + game->story_stage / 2 : 0;
    }
    return 0;
}

static int action_token_priority(const game_state *game, int token)
{
    int priority = 0;
    bool party_token;
    if (!game || token < 0 || token >= PLEB_ACTION_SLOTS) return 0;
    party_token = token < PLEB_PARTY_COUNT;
    if (game->battle_round == 1) {
        if (game->encounter_advantage == PLEB_ADVANTAGE_PARTY)
            priority += party_token ? 2 : 0;
        else if (game->encounter_advantage == PLEB_ADVANTAGE_ENEMY)
            priority += party_token ? 0 : 2;
    }
    if (party_token) {
        const pleb_party_member *member = &game->party[token];
        if (condition_has_effect(
                member->condition, PLEB_CONDITION_EFFECT_INSPIRE))
            priority++;
        else if (condition_has_effect(
                     member->condition,
                     PLEB_CONDITION_EFFECT_FIELD_CONTROL))
            priority--;
        else if (condition_has_effect(
                     member->condition, PLEB_CONDITION_EFFECT_STUN))
            priority -= 2;
    } else {
        int enemy_index = token - PLEB_PARTY_COUNT;
        if (enemy_index < game->enemy_count &&
            game->enemies[enemy_index].condition == PLEB_ENEMY_ASLEEP)
            priority--;
    }
    return priority;
}

static int action_score_with_variance(const game_state *game, int token,
                                      int variance)
{
    int priority = action_token_priority(game, token);
    return (priority + GAME_ACTION_SCORE_BASE_PRIORITY) *
               GAME_ACTION_PRIORITY_SCALE +
           action_token_speed(game, token) * GAME_ACTION_SPEED_SCALE +
           variance;
}

static int roll_action_score(game_state *game, int token)
{
    int variance =
        (int)(next_random(game) %
              (uint32_t)(GAME_ACTION_VARIANCE * 2 + 1)) -
        GAME_ACTION_VARIANCE;
    return action_score_with_variance(game, token, variance);
}

static void build_action_order(game_state *game)
{
    int token;
    int count = 0;
    reset_action_order(game);
    for (token = 0; token < PLEB_PARTY_COUNT; ++token)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)token)) != 0u &&
            game->party[token].hp > 0) {
            game->action_order[count++] = token;
            game->action_scores[count - 1] =
                roll_action_score(game, token);
        }
    for (token = 0; token < game->enemy_count; ++token)
        if (enemy_active(&game->enemies[token])) {
            game->action_order[count++] = PLEB_PARTY_COUNT + token;
            game->action_scores[count - 1] =
                roll_action_score(game, PLEB_PARTY_COUNT + token);
        }
    for (token = 1; token < count; ++token) {
        int candidate = game->action_order[token];
        int candidate_score = game->action_scores[token];
        int position = token;
        while (position > 0) {
            int previous = game->action_order[position - 1];
            int previous_score = game->action_scores[position - 1];
            if (previous_score > candidate_score ||
                (previous_score == candidate_score && previous < candidate))
                break;
            game->action_order[position] = previous;
            game->action_scores[position] = previous_score;
            position--;
        }
        game->action_order[position] = candidate;
        game->action_scores[position] = candidate_score;
    }
    game->action_order_count = count;
    game->action_order_cursor = 0;
}

static void migrate_action_scores(game_state *game)
{
    int index;
    if (!game) return;
    game->encounter_advantage = PLEB_ADVANTAGE_NORMAL;
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        game->action_scores[index] =
            index < game->action_order_count ? 10000 - index : -1;
}

static void migrate_action_order(game_state *game)
{
    int index;
    if (!game) return;
    clear_battle_order(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_NONE;
    if (game->mode != GAME_MODE_ENCOUNTER) return;
    if (game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)game->active_member)) == 0u ||
        game->party[game->active_member].hp <= 0)
        game->active_member = first_conscious(game);
    if (game->active_member >= 0)
        game->action_order[game->action_order_count++] =
            game->active_member;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (index != game->active_member &&
            (game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0)
            game->action_order[game->action_order_count++] = index;
    for (index = 0; index < game->enemy_count; ++index)
        if (enemy_active(&game->enemies[index]))
            game->action_order[game->action_order_count++] =
                PLEB_PARTY_COUNT + index;
    game->action_order_cursor =
        game->action_order_count > 0 ? 1 : 0;
    migrate_action_scores(game);
}

static int enemy_damage_against(const game_state *game,
                                const pleb_enemy_def *definition,
                                int party_index)
{
    const pleb_party_member *member;
    int defense;
    int damage;
    if (!game || !definition || party_index < 0 ||
        party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    defense = game_member_defense(game, party_index);
    if (definition->attack_kind == PLEB_ATTACK_ABILITY)
        defense /= 2;
    damage = definition->attack + game->story_stage / 3 -
             defense;
    damage -=
        condition_magnitude_for(
            member->condition,
            PLEB_CONDITION_EFFECT_INSPIRE) / 2;
    damage = maximum_int(1, damage);
    if (member->guarding)
        damage = maximum_int(1, (damage + 1) / 2);
    if (game->formation[party_index] == PLEB_FORMATION_BACK)
        damage = maximum_int(
            1, (damage * GAME_BACK_ROW_NUMERATOR +
                GAME_BACK_ROW_DENOMINATOR - 1) /
               GAME_BACK_ROW_DENOMINATOR);
    return damage;
}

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

static int enemy_hit_chance_against(const game_state *game,
                                    const pleb_enemy_def *definition,
                                    int party_index)
{
    if (!game || !definition) return 0;
    return clamp_int(definition->accuracy -
                     game_member_evasion(game, party_index), 25, 100);
}

static int enemy_status_chance_against(const game_state *game,
                                       const pleb_enemy_def *definition,
                                       int party_index)
{
    if (!game || !definition || definition->status_chance <= 0 ||
        definition->inflicts == PLEB_CONDITION_NONE)
        return 0;
    return clamp_int(definition->status_chance -
                     game_member_resistance(game, party_index), 0, 95);
}

static uint32_t dispel_member_defenses(pleb_party_member *member,
                                       pleb_dispel_kind dispel)
{
    uint32_t mask = UINT32_C(0);
    bool physical = dispel == PLEB_DISPEL_PHYSICAL ||
                    dispel == PLEB_DISPEL_ALL;
    bool ability = dispel == PLEB_DISPEL_ABILITY ||
                   dispel == PLEB_DISPEL_ALL;
    if (!member) return mask;
    if (physical && member->physical_shield_hits > 0) {
        mask |= GAME_REPLAY_PHYSICAL_SHIELD;
        member->physical_shield = 0;
        member->physical_shield_hits = 0;
    }
    if (physical && member->counter_hits > 0) {
        mask |= GAME_REPLAY_COUNTER;
        member->counter_power = 0;
        member->counter_hits = 0;
    }
    if (ability && member->ability_shield_rounds > 0) {
        mask |= GAME_REPLAY_ABILITY_SHIELD;
        member->ability_shield = 0;
        member->ability_shield_rounds = 0;
    }
    if (ability && member->reflect_hits > 0) {
        mask |= GAME_REPLAY_REFLECT;
        member->reflect_hits = 0;
    }
    return mask;
}

static enemy_attack_result resolve_enemy_hit(
    game_state *game, int enemy_index, int party_index,
    uint32_t hit_random, uint32_t variance_random,
    uint32_t status_random, uint32_t nerve_random)
{
    enemy_attack_result result = {0};
    pleb_enemy_state *enemy;
    pleb_party_member *member;
    const pleb_enemy_def *definition;
    int shield;
    int previous_target;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count ||
        party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return result;
    enemy = &game->enemies[enemy_index];
    member = &game->party[party_index];
    definition = pleb_enemy(enemy->kind);
    if (!definition || !enemy_active(enemy) || member->hp <= 0)
        return result;
    result.hits_planned = 1;
    result.hits_attempted = 1;
    result.hit_chance =
        enemy_hit_chance_against(game, definition, party_index);
    result.target_evasion = game_member_evasion(game, party_index);
    result.hit_roll = (int)(hit_random % UINT32_C(100));
    if (!percent_roll_succeeds(result.hit_chance, hit_random)) {
        result.misses = 1;
        return result;
    }
    result.hits_landed = 1;
    result.incoming = enemy_damage_against(game, definition, party_index);
    if (definition->damage_variance > 0) {
        uint32_t width =
            (uint32_t)(definition->damage_variance * 2 + 1);
        int variance =
            (int)(variance_random % width) - definition->damage_variance;
        result.incoming = maximum_int(1, result.incoming + variance);
    }
    if (definition->attack_kind == PLEB_ATTACK_ABILITY &&
        member->reflect_hits > 0) {
        member->reflect_hits--;
        result.reflected = result.incoming;
        enemy->hp = maximum_int(0, enemy->hp - result.reflected);
        return result;
    }
    shield = 0;
    if (definition->attack_kind == PLEB_ATTACK_PHYSICAL &&
        member->physical_shield_hits > 0) {
        shield = member->physical_shield;
        member->physical_shield_hits--;
        if (member->physical_shield_hits == 0)
            member->physical_shield = 0;
    } else if (definition->attack_kind == PLEB_ATTACK_ABILITY &&
               member->ability_shield_rounds > 0) {
        shield = member->ability_shield;
    }
    result.absorbed = minimum_int(result.incoming, shield);
    result.damage = result.incoming - result.absorbed;
    previous_target = member->target_hp;
    member->target_hp =
        maximum_int(0, member->target_hp - result.damage);
    if (result.damage > 0 && previous_target > 0 &&
        member->target_hp == 0) {
        result.nerve_attempts = 1;
        result.nerve_chance =
            game_member_survival_chance(game, party_index);
        result.nerve_roll =
            (int)(nerve_random % UINT32_C(100));
        if (percent_roll_succeeds(
                result.nerve_chance, nerve_random)) {
            member->target_hp = 1;
            result.nerve_survivals = 1;
        }
    }
    if (result.damage > 0 && definition->status_chance > 0 &&
        definition->inflicts != PLEB_CONDITION_NONE) {
        result.status_attempted = true;
        result.target_resistance =
            game_member_resistance(game, party_index);
        result.status_chance =
            enemy_status_chance_against(game, definition, party_index);
        result.status_roll =
            (int)(status_random % UINT32_C(100));
        if (game_member_condition_immune(
                game, party_index, definition->inflicts)) {
            result.status_immune = true;
        } else if (percent_roll_succeeds(
                       result.status_chance, status_random)) {
            member->condition = definition->inflicts;
            result.status_applied = true;
        } else {
            result.status_resisted = true;
        }
    }
    if (result.damage > 0 &&
        definition->attack_kind == PLEB_ATTACK_PHYSICAL &&
        member->counter_hits > 0) {
        member->counter_hits--;
        result.countered =
            member->counter_power + result.damage / 2;
        enemy->hp = maximum_int(0, enemy->hp - result.countered);
        if (member->counter_hits == 0)
            member->counter_power = 0;
    }
    if (result.damage > 0 && definition->dispel != PLEB_DISPEL_NONE)
        result.dispelled_mask =
            dispel_member_defenses(member, definition->dispel);
    return result;
}

static void merge_enemy_attack_result(enemy_attack_result *total,
                                      const enemy_attack_result *hit)
{
    bool adopt_status;
    if (!total || !hit) return;
    adopt_status =
        hit->status_attempted &&
        (!total->status_attempted ||
         (hit->status_immune && !total->status_immune) ||
         (hit->status_applied && !total->status_immune &&
          !total->status_applied));
    total->hit_chance = hit->hit_chance;
    total->target_evasion = hit->target_evasion;
    total->hit_roll = hit->hit_roll;
    if (adopt_status) {
        total->status_chance = hit->status_chance;
        total->target_resistance = hit->target_resistance;
        total->status_roll = hit->status_roll;
    }
    total->hits_attempted += hit->hits_attempted;
    total->hits_landed += hit->hits_landed;
    total->misses += hit->misses;
    total->incoming += hit->incoming;
    total->absorbed += hit->absorbed;
    total->damage += hit->damage;
    total->reflected += hit->reflected;
    total->countered += hit->countered;
    total->nerve_attempts += hit->nerve_attempts;
    total->nerve_survivals += hit->nerve_survivals;
    total->dispelled_mask |= hit->dispelled_mask;
    if (hit->nerve_attempts > 0) {
        total->nerve_chance = hit->nerve_chance;
        total->nerve_roll = hit->nerve_roll;
    }
    total->status_attempted =
        total->status_attempted || hit->status_attempted;
    total->status_applied =
        total->status_applied || hit->status_applied;
    total->status_resisted =
        total->status_resisted || hit->status_resisted;
    total->status_immune =
        total->status_immune || hit->status_immune;
}

static enemy_attack_result resolve_enemy_attack(
    game_state *game, int enemy_index, int party_index)
{
    enemy_attack_result total = {0};
    const pleb_enemy_def *definition;
    int hit;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return total;
    definition = pleb_enemy(game->enemies[enemy_index].kind);
    if (!definition) return total;
    total.hits_planned = definition->hits;
    for (hit = 0; hit < definition->hits; ++hit) {
        enemy_attack_result one;
        uint32_t hit_random;
        uint32_t variance_random;
        uint32_t status_random;
        uint32_t nerve_random;
        if (!enemy_active(&game->enemies[enemy_index])) break;
        hit_random = next_random(game);
        variance_random = next_random(game);
        status_random = next_random(game);
        nerve_random = next_random(game);
        one = resolve_enemy_hit(
            game, enemy_index, party_index,
            hit_random, variance_random, status_random, nerve_random);
        merge_enemy_attack_result(&total, &one);
    }
    return total;
}

static void push_enemy_attack_log(game_state *game,
                                  const pleb_enemy_def *definition,
                                  int party_index,
                                  const enemy_attack_result *result)
{
    const char *attack_label;
    if (!game || !definition || !result) return;
    attack_label = definition->attack_kind == PLEB_ATTACK_PHYSICAL ?
                   "PHYS" : "ABIL";
    (void)snprintf(
        game->message, sizeof game->message,
        "%.10s %s x%d>%.8s: %d/%d HIT; A%d-E%d=%d%%; "
        "%d rolling HP; V%d.",
        definition->name, attack_label, result->hits_planned,
        game_custom_party_name(game, party_index), result->hits_landed,
        result->hits_attempted, definition->accuracy,
        result->target_evasion, result->hit_chance, result->damage,
        definition->damage_variance);
    if (result->hits_landed == 0)
        (void)snprintf(
            game->message, sizeof game->message,
            "%.12s %s x%d>%.8s: MISS %d/%d; ACC %d-EVA %d=%d%%.",
            definition->name, attack_label, result->hits_planned,
            game_custom_party_name(game, party_index), result->misses,
            result->hits_attempted, definition->accuracy,
            result->target_evasion, result->hit_chance);
    push_battle_log(game);
    if (result->absorbed > 0 || result->reflected > 0 ||
        result->countered > 0 || result->dispelled_mask != 0u) {
        (void)snprintf(
            game->message, sizeof game->message,
            "DEFENSE: SHIELD %d; REFLECT %d; COUNTER %d; DISPEL %s.",
            result->absorbed, result->reflected, result->countered,
            result->dispelled_mask != 0u ?
            pleb_dispel_kind_name(definition->dispel) : "NONE");
        push_battle_log(game);
    }
    if (result->nerve_attempts > 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "NERVE: %d/%d HELD at 1 rolling HP; last roll %d, chance %d%%.",
            result->nerve_survivals, result->nerve_attempts,
            result->nerve_roll,
            result->nerve_chance);
        push_battle_log(game);
    }
    if (result->status_attempted) {
        if (result->status_immune)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: IMMUNE (equipment); %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                definition->status_chance, result->target_resistance,
                result->status_chance);
        else if (result->status_applied)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: APPLIED; roll %d < %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                result->status_roll, definition->status_chance,
                result->target_resistance, result->status_chance);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s: RESIST; roll %d >= %d base-%d RES=%d%%.",
                game_condition_name(definition->inflicts),
                result->status_roll, definition->status_chance,
                result->target_resistance, result->status_chance);
        push_battle_log(game);
    }
}

static void enemy_action(game_state *game, int enemy_index)
{
    pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    const pleb_enemy_ai_def *profile;
    enemy_ai_action action;
    enemy_attack_result result;
    uint32_t roll;
    int party_index;
    int damage;
    if (!game || enemy_index < 0 || enemy_index >= game->enemy_count)
        return;
    enemy = &game->enemies[enemy_index];
    if (!enemy_active(enemy)) return;
    definition = pleb_enemy(enemy->kind);
    if (!definition) return;
    profile = enemy_ai_profile_for_state(game, enemy_index);
    roll = next_random(game);
    if (enemy->condition == PLEB_ENEMY_ASLEEP) {
        if (roll % UINT32_C(3) == 0u)
            enemy->condition = PLEB_ENEMY_NORMAL;
        (void)snprintf(game->message, sizeof game->message,
                       "%s sleeps through its token%s.",
                       definition->name,
                       enemy->condition == PLEB_ENEMY_NORMAL ?
                       ", then wakes" : "");
        push_battle_log(game);
        return;
    }
    if (enemy->condition == PLEB_ENEMY_CONFUSED &&
        roll % UINT32_C(2) == 0u) {
        enemy->hp = maximum_int(0, enemy->hp - definition->attack);
        (void)snprintf(game->message, sizeof game->message,
                       "%s is CONFUSED and takes %d self-damage.",
                       definition->name, definition->attack);
        push_battle_log(game);
        (void)process_enemy_defeat_effects(game);
        if (resolved_enemy_count(game) == game->enemy_count)
            (void)complete_battle(game);
        return;
    }
    if (game->guest.active && game->guest.hp > 0 &&
        roll % UINT32_C(5) == 0u) {
        int hit;
        damage = 0;
        for (hit = 0; hit < definition->hits; ++hit) {
            int variance = 0;
            uint32_t hit_random = next_random(game);
            uint32_t variance_random = next_random(game);
            if (!percent_roll_succeeds(
                    clamp_int(definition->accuracy - 5, 25, 100),
                    hit_random))
                continue;
            if (definition->damage_variance > 0) {
                uint32_t width =
                    (uint32_t)(definition->damage_variance * 2 + 1);
                variance =
                    (int)(variance_random % width) -
                    definition->damage_variance;
            }
            damage += maximum_int(
                1, definition->attack / 2 + variance);
        }
        game->guest.hp = maximum_int(0, game->guest.hp - damage);
        start_enemy_attack(game, enemy_index, -2, damage);
        (void)snprintf(
            game->message, sizeof game->message,
            "%.15s x%d > GUEST: %d HP.",
            definition->name, definition->hits, damage);
        push_battle_log(game);
        return;
    }
    action = enemy_ai_action_for_roll(profile, roll);
    if (action == ENEMY_AI_MEND && enemy->hp < enemy->max_hp) {
        int previous = enemy->hp;
        enemy->hp = minimum_int(
            enemy->max_hp, enemy->hp + definition->support_power);
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s uses %s MEND: +%d HP.",
            definition->name, profile ? profile->id : "fallback",
            enemy->hp - previous);
        push_battle_log(game);
        return;
    }
    if (action == ENEMY_AI_RALLY && enemy_group_needs_rally(game)) {
        int restored = 0;
        int target;
        for (target = 0; target < game->enemy_count; ++target) {
            pleb_enemy_state *other = &game->enemies[target];
            int previous;
            if (!enemy_active(other)) continue;
            previous = other->mood;
            other->mood = minimum_int(
                enemy_authored_max_mood(game, other),
                other->mood + definition->support_power);
            restored += other->mood - previous;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%.16s uses %s RALLY: +%d group Mood.",
            definition->name, profile ? profile->id : "fallback",
            restored);
        push_battle_log(game);
        return;
    }
    party_index = enemy_target_for_profile(game, profile, roll);
    if (party_index < 0) {
        recover_party(game);
        return;
    }
    result = resolve_enemy_attack(game, enemy_index, party_index);
    start_enemy_attack(game, enemy_index, party_index, result.damage);
    push_enemy_attack_log(game, definition, party_index, &result);
    (void)process_enemy_defeat_effects(game);
    if (resolved_enemy_count(game) == game->enemy_count)
        (void)complete_battle(game);
}

static bool call_group_reinforcement(game_state *game)
{
    const pleb_group_def *group;
    const pleb_enemy_def *definition;
    pleb_enemy_state *enemy;
    int scale;
    if (!game || game->mode != GAME_MODE_ENCOUNTER)
        return false;
    group = pleb_group(game->encounter_group);
    if (!group || group->reinforcement_enemy < 0 ||
        game->battle_round < group->reinforcement_round ||
        game->enemy_count != group->enemy_count ||
        game->enemy_count >= PLEB_ENEMY_SLOTS)
        return false;
    definition = pleb_enemy(group->reinforcement_enemy);
    if (!definition) return false;
    enemy = &game->enemies[game->enemy_count];
    (void)memset(enemy, 0, sizeof *enemy);
    scale = game->story_stage * 2;
    enemy->kind = group->reinforcement_enemy;
    enemy->max_hp = definition->max_hp + scale;
    enemy->hp = enemy->max_hp;
    enemy->mood = minimum_int(
        PLEB_MAX_MOOD, definition->mood + game->story_stage);
    enemy->condition = PLEB_ENEMY_NORMAL;
    game->enemy_count++;
    (void)snprintf(
        game->message, sizeof game->message,
        "CALL: %.18s joins on round %d.",
        definition->name, game->battle_round);
    push_battle_log(game);
    return true;
}

static void finish_battle_round(game_state *game)
{
    bool shield_expired = false;
    int party_index;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return;
    guest_phase(game);
    for (party_index = 0; party_index < PLEB_PARTY_COUNT; ++party_index) {
        pleb_party_member *member = &game->party[party_index];
        const pleb_condition_def *condition =
            pleb_condition_definition(member->condition);
        member->guarding = false;
        if (member->ability_shield_rounds > 0) {
            member->ability_shield_rounds--;
            if (member->ability_shield_rounds == 0) {
                member->ability_shield = 0;
                shield_expired = true;
            }
        }
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)party_index)) != UINT32_C(0) &&
            condition &&
            (condition->ticks & PLEB_CONDITION_TICK_ROUND) !=
                UINT32_C(0) &&
            (condition->effect ==
                 PLEB_CONDITION_EFFECT_DAMAGE_OVER_TIME ||
             condition->effect == PLEB_CONDITION_EFFECT_CHILL))
            member->target_hp =
                maximum_int(
                    0, member->target_hp - condition->magnitude);
    }
    if (!party_conscious(game)) {
        recover_party(game);
        return;
    }
    game->battle_round++;
    (void)call_group_reinforcement(game);
    game->flash_ticks = game->reduced_motion ? 0 : 5;
    if (shield_expired) {
        set_message(game, "ROUND END: an ABILITY SHIELD expires by duration.");
        push_battle_log(game);
    }
    build_action_order(game);
}

static void advance_action_order(game_state *game)
{
    int guard = 0;
    if (!game || game->mode != GAME_MODE_ENCOUNTER) return;
    while (game->mode == GAME_MODE_ENCOUNTER &&
           guard++ < PLEB_ACTION_SLOTS * 3) {
        int token;
        if (game->action_order_cursor >= game->action_order_count) {
            finish_battle_round(game);
            if (game->mode != GAME_MODE_ENCOUNTER) return;
        }
        if (game->action_order_cursor >= game->action_order_count) {
            recover_party(game);
            return;
        }
        token = game->action_order[game->action_order_cursor++];
        if (token >= 0 && token < PLEB_PARTY_COUNT) {
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)token)) != 0u &&
                game->party[token].hp > 0) {
                if (condition_has_effect(
                        game->party[token].condition,
                        PLEB_CONDITION_EFFECT_STUN)) {
                    game->party[token].condition = PLEB_CONDITION_NONE;
                    (void)snprintf(
                        game->message, sizeof game->message,
                        "%s is STUNNED, misses one turn, then recovers.",
                        game_custom_party_name(game, token));
                    push_battle_log(game);
                    continue;
                }
                game->active_member = token;
                if ((game->joined_mask &
                     (UINT32_C(1) <<
                      (unsigned int)game->selected_party)) == 0u ||
                    game->party[game->selected_party].hp <= 0)
                    game->selected_party = token;
                return;
            }
        } else if (token >= PLEB_PARTY_COUNT &&
                   token < PLEB_ACTION_SLOTS) {
            enemy_action(game, token - PLEB_PARTY_COUNT);
        }
    }
    if (game->mode == GAME_MODE_ENCOUNTER)
        recover_party(game);
}

void game_init(game_state *game)
{
    const pleb_area_def *area;
    int index;
    if (!game) return;
    (void)memset(game, 0, sizeof *game);
    game->area = 0;
    area = pleb_area(game->area);
    if (area) {
        game->player_x = area->start_x;
        game->player_y = area->start_y;
        game->checkpoint_area = game->area;
        game->checkpoint_x = area->start_x;
        game->checkpoint_y = area->start_y;
    }
    game->cash = 18;
    game->rng = UINT32_C(0xb0a2d123);
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->joined_mask = UINT32_C(7);
    game->formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    game->formation[PLEB_ROLE_PAL] = PLEB_FORMATION_FRONT;
    game->formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_BACK;
    game->formation[PLEB_ROLE_INVENTOR] = PLEB_FORMATION_BACK;
    game->guest.kind = PLEB_GUEST_NONE;
    game->active_member = 0;
    game->selected_party = 0;
    game->selected_item = 0;
    game->inventory_owner = 0;
    game->inventory_target = 1;
    game->inventory_verb = PLEB_INVENTORY_USE;
    game->service_object = -1;
    game->service_owner = 0;
    game->service_action = PLEB_SERVICE_PRIMARY;
    game->selected_destination = 0;
    game->encounter_group = -1;
    game->dialogue_object = -1;
    game->cinematic_index = -1;
    game->campaign_program = -1;
    game->scripted_battle_object = -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_member_def *definition = pleb_member(index);
        game->selected_modifier[index] = -1;
        if (definition)
            (void)game_set_party_name(game, index, definition->name);
    }
    initialize_field_enemies(game);
    rejoin_followers(game);
    clear_battle_order(game);
    clear_standard_attack(game);
    (void)inventory_add(game, PLEB_ROLE_KID, 0, 3);
    (void)inventory_add(game, PLEB_ROLE_KID, 1, 1);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        member->level = 1;
        member->max_hp = member_max_hp(index, member->level);
        member->max_pp = member_max_pp(index, member->level);
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        member->condition = PLEB_CONDITION_NONE;
        member->weapon = -1;
        member->body = -1;
        member->head = -1;
        member->charm = -1;
        member->bond = 0;
        game->selected_psi[index] = pleb_psi_for_member(index, 0);
        game->selected_role_technique[index] =
            pleb_role_technique_for_member(index, 0);
        refresh_member_psi(game, index);
    }
    discover_current_destination(game);
    set_message(game, "Find Beryl. The neighborhood mailboxes are organizing.");
}

void game_update(game_state *game)
{
    int index;
    if (!game) return;
    game->tick++;
    if (game->flash_ticks > 0) game->flash_ticks--;
    if (game->standard_attack_ticks > 0) {
        game->standard_attack_ticks--;
        if (game->standard_attack_ticks == 0)
            clear_standard_attack(game);
    }
    if (game->enemy_attack_ticks > 0) {
        game->enemy_attack_ticks--;
        if (game->enemy_attack_ticks == 0)
            clear_enemy_attack(game);
    }
    if (game->transition_ticks > 0) game->transition_ticks--;
    if (game->campaign_camera_ticks > 0) {
        game->campaign_camera_ticks--;
        if (game->campaign_camera_ticks == 0) {
            game->campaign_camera_x = 0;
            game->campaign_camera_y = 0;
        }
    }
    if (game->campaign_effect_ticks > 0) {
        game->campaign_effect_ticks--;
        if (game->campaign_effect_ticks == 0)
            game->campaign_effect = PLEB_CAMPAIGN_EFFECT_NONE;
    }
    if (game->mode == GAME_MODE_CAMPAIGN &&
        game->campaign_wait_ticks > 0) {
        game->campaign_wait_ticks--;
        if (game->campaign_wait_ticks == 0)
            (void)continue_campaign(game);
    }
    if (game->walk_ticks > 0u) {
        game->walk_ticks--;
        game->walk_phase++;
    }
    if (game->tick % UINT32_C(2) == 0u) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member = &game->party[index];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            if (member->hp > member->target_hp) member->hp--;
            else if (member->hp < member->target_hp) member->hp++;
        }
    }
    if (!party_conscious(game)) {
        recover_party(game);
    } else if (game->mode == GAME_MODE_ROLE &&
               game->active_member >= 0 &&
               game->active_member < PLEB_PARTY_COUNT &&
               game->party[game->active_member].hp <= 0) {
        game->mode = GAME_MODE_ENCOUNTER;
        game->return_mode = GAME_MODE_WORLD;
        advance_action_order(game);
    } else if (game->mode == GAME_MODE_ENCOUNTER &&
               game->active_member >= 0 &&
               game->active_member < PLEB_PARTY_COUNT &&
               game->party[game->active_member].hp <= 0) {
        advance_action_order(game);
    }
    if (game->mode == GAME_MODE_ENCOUNTER && game->auto_battle &&
        game->transition_ticks == 0 && game->flash_ticks == 0 &&
        game->standard_attack_ticks == 0 &&
        game->tick % GAME_AUTO_STEP_TICKS == 0u) {
        pleb_command command =
            choose_auto_command(game, game->active_member);
        (void)battle_command(game, command, true);
    }
}

static game_event begin_composite_group(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage, const int *enemy_kinds,
    int enemy_count, int cash_reward, int xp_reward)
{
    const pleb_group_def *group = pleb_group(group_index);
    int index;
    if (!game || !group || !enemy_kinds ||
        enemy_count < 1 || enemy_count > PLEB_ENEMY_SLOTS ||
        cash_reward < 0 || cash_reward > PLEB_MAX_CASH ||
        xp_reward < 0 || xp_reward > PLEB_MAX_XP ||
        mode_is_battle(game->mode) ||
        !party_conscious(game) ||
        advantage < PLEB_ADVANTAGE_NORMAL ||
        advantage >= PLEB_ADVANTAGE_COUNT)
        return GAME_EVENT_NONE;
    clear_field_encounter(game);
    game->enemy_count = enemy_count;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &game->enemies[index];
        (void)memset(enemy, 0, sizeof *enemy);
        if (index < enemy_count) {
            const pleb_enemy_def *definition = pleb_enemy(enemy_kinds[index]);
            int scale = game->story_stage * 2;
            if (!definition) return GAME_EVENT_NONE;
            enemy->kind = enemy_kinds[index];
            enemy->max_hp = definition->max_hp + scale;
            enemy->hp = enemy->max_hp;
            enemy->mood = minimum_int(PLEB_MAX_MOOD,
                                      definition->mood + game->story_stage);
            enemy->condition = PLEB_ENEMY_NORMAL;
        }
    }
    game->encounter_group = group_index;
    game->encounter_cash_reward = cash_reward;
    game->encounter_xp_reward = xp_reward;
    game->scripted_battle_object = scripted_object;
    game->target_enemy = first_active_enemy(game);
    game->battle_round = 1;
    game->timing_grade = 0;
    game->active_member = first_conscious(game);
    dismount_party(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_psi_def *selected =
            pleb_psi(game->selected_psi[index]);
        if (!selected ||
            !psi_allows_context(selected, PLEB_POWER_BATTLE))
            game->selected_psi[index] =
                first_learned_power_for_context(
                    game, index, PLEB_POWER_BATTLE);
    }
    game->mode = GAME_MODE_ENCOUNTER;
    clear_battle_order(game);
    clear_battle_defenses(game);
    clear_battle_log(game);
    game->encounter_advantage = advantage;
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_NONE;
    clear_standard_attack(game);
    game->return_mode = GAME_MODE_WORLD;
    game->transition_ticks = game->reduced_motion ? 3 : 12;
    game->flash_ticks = game->reduced_motion ? 0 : 6;
    update_timing_pattern(game);
    if (advantage == PLEB_ADVANTAGE_PARTY)
        (void)snprintf(
            game->message, sizeof game->message,
            "PARTY OPENING! %s is caught reorganizing its complaint.",
            pleb_enemy(game->enemies[0].kind)->name);
    else if (advantage == PLEB_ADVANTAGE_ENEMY)
        (void)snprintf(
            game->message, sizeof game->message,
            "ENEMY AMBUSH! %s arrives ready to complain.",
            pleb_enemy(game->enemies[0].kind)->name);
    else
        (void)snprintf(game->message, sizeof game->message,
                       "%s arrives with %d unresolved complaint%s.",
                       pleb_enemy(game->enemies[0].kind)->name,
                       game->enemy_count,
                       game->enemy_count == 1 ? "" : "s");
    push_battle_log(game);
    build_action_order(game);
    advance_action_order(game);
    return GAME_EVENT_ENCOUNTER;
}

game_event game_begin_group_with_advantage(
    game_state *game, int group_index, int scripted_object,
    pleb_encounter_advantage advantage)
{
    const pleb_group_def *group = pleb_group(group_index);
    if (!group) return GAME_EVENT_NONE;
    return begin_composite_group(
        game, group_index, scripted_object, advantage,
        group->enemies, group->enemy_count, group->cash, group->xp);
}

game_event game_begin_group(game_state *game, int group_index,
                            int scripted_object)
{
    return game_begin_group_with_advantage(
        game, group_index, scripted_object, PLEB_ADVANTAGE_NORMAL);
}

game_event game_begin_encounter(game_state *game)
{
    const pleb_area_def *area;
    int slot;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    area = pleb_area(game->area);
    if (!area || area->encounter_group_count <= 0) {
        set_message(game, "Nothing here is currently picking a fight.");
        return GAME_EVENT_ERROR;
    }
    slot = (int)(next_random(game) % (uint32_t)area->encounter_group_count);
    return game_begin_group(game, area->encounter_groups[slot], -1);
}

static void face_movement(game_state *game, int dx, int dy)
{
    game_player_facing facing = game->player_facing;
    int slot;
    if (dx < 0) facing = GAME_PLAYER_LEFT;
    else if (dx > 0) facing = GAME_PLAYER_RIGHT;
    else if (dy < 0) facing = GAME_PLAYER_UP;
    else if (dy > 0) facing = GAME_PLAYER_DOWN;
    if (facing != game->player_facing) {
        game->player_facing = facing;
        game->walk_ticks = 0u;
        game->walk_phase = 0u;
    }
    game->followers[PLEB_ROLE_KID] = follower_leader_state(game);
    for (slot = 1; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (!follower_slot_active(game, slot))
            game->followers[slot] =
                game->followers[PLEB_ROLE_KID];
}

static bool adjust_field_movement(
    const game_state *game, int *dx, int *dy)
{
    int requested_x;
    if (!game || !dx || !dy ||
        !condition_has_effect(
            game->party[PLEB_ROLE_KID].condition,
            PLEB_CONDITION_EFFECT_FIELD_CONTROL) ||
        !(((*dx == -1 || *dx == 1) && *dy == 0) ||
          ((*dy == -1 || *dy == 1) && *dx == 0)))
        return false;
    requested_x = *dx;
    *dx = -*dy;
    *dy = requested_x;
    return true;
}

static bool hazard_protects_member(
    const game_state *game, const pleb_hazard_def *hazard,
    int member_index)
{
    const pleb_item_def *item;
    const pleb_party_member *member;
    if (!game || !hazard || hazard->protection_item < 0)
        return false;
    item = pleb_item(hazard->protection_item);
    if (!item) return false;
    if (item->kind == PLEB_ITEM_KEY)
        return game_inventory_quantity(
            game, PLEB_ROLE_KID, hazard->protection_item) > 0;
    if (member_index < 0 || member_index >= PLEB_PARTY_COUNT)
        return false;
    member = &game->party[member_index];
    return member->weapon == hazard->protection_item ||
           member->body == hazard->protection_item ||
           member->head == hazard->protection_item ||
           member->charm == hazard->protection_item;
}

static game_event apply_field_hazard(
    game_state *game, const pleb_hazard_def *hazard)
{
    int affected = 0;
    int condition_affected = 0;
    int protected_count = 0;
    int amount = 0;
    int index;
    if (!game || !hazard) return GAME_EVENT_NONE;
    if (hazard->effect == PLEB_HAZARD_DAMAGE ||
        hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            int previous;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            if (hazard_protects_member(game, hazard, index)) {
                protected_count++;
                continue;
            }
            member = &game->party[index];
            previous = member->target_hp;
            if (previous > 1)
                member->target_hp =
                    maximum_int(1, previous - hazard->power);
            if (member->target_hp < previous) {
                amount += previous - member->target_hp;
                affected++;
            }
            if (hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION &&
                !game_member_condition_immune(
                    game, index, hazard->condition) &&
                member->condition != hazard->condition) {
                member->condition = hazard->condition;
                condition_affected++;
            }
        }
        if (game->guest.active) {
            int previous = game->guest.hp;
            if (hazard_protects_member(game, hazard, -1)) {
                protected_count++;
            } else {
                if (previous > 1)
                    game->guest.hp =
                        maximum_int(1, previous - hazard->power);
                if (game->guest.hp < previous) {
                    amount += previous - game->guest.hp;
                    affected++;
                }
            }
        }
        game->flash_ticks = maximum_int(game->flash_ticks, 6);
        if (hazard->effect == PLEB_HAZARD_DAMAGE_CONDITION)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s drains %d HP and leaves %d %s; %d protected.",
                hazard->name, amount, condition_affected,
                game_condition_name(hazard->condition),
                protected_count);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s drains %d HP across %d traveler%s; %d protected.",
                hazard->name, amount, affected,
                affected == 1 ? "" : "s", protected_count);
        return amount > 0 ? GAME_EVENT_HIT :
               condition_affected > 0 ? GAME_EVENT_STATUS :
               GAME_EVENT_CONFIRM;
    }
    if (hazard->effect == PLEB_HAZARD_CONDITION) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            if (hazard_protects_member(game, hazard, index) ||
                game_member_condition_immune(
                    game, index, hazard->condition)) {
                protected_count++;
                continue;
            }
            member = &game->party[index];
            if (member->condition != hazard->condition) {
                member->condition = hazard->condition;
                affected++;
            }
        }
        game->flash_ticks = maximum_int(game->flash_ticks, 4);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s leaves %d traveler%s %s; %d protected.",
            hazard->name, affected, affected == 1 ? "" : "s",
            game_condition_name(hazard->condition), protected_count);
        return affected > 0 ? GAME_EVENT_STATUS : GAME_EVENT_CONFIRM;
    }
    if (hazard->effect == PLEB_HAZARD_CURE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member;
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            member = &game->party[index];
            if (condition_is_curable(member->condition)) {
                member->condition = PLEB_CONDITION_NONE;
                affected++;
            }
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%s clears %d troublesome condition%s.",
            hazard->name, affected, affected == 1 ? "" : "s");
        return affected > 0 ? GAME_EVENT_HEAL : GAME_EVENT_CONFIRM;
    }
    return GAME_EVENT_NONE;
}

static game_event apply_field_condition_ticks(game_state *game)
{
    int affected = 0;
    int amount = 0;
    int index;
    if (!game || game->steps == UINT32_C(0)) return GAME_EVENT_NONE;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member;
        const pleb_condition_def *condition;
        int previous;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        member = &game->party[index];
        condition = pleb_condition_definition(member->condition);
        if (!condition ||
            (condition->contexts & PLEB_CONDITION_FIELD) == UINT32_C(0) ||
            (condition->ticks & PLEB_CONDITION_TICK_STEP) == UINT32_C(0) ||
            condition->effect != PLEB_CONDITION_EFFECT_CHILL ||
            condition->period < 1 ||
            game->steps % (uint32_t)condition->period != UINT32_C(0))
            continue;
        previous = member->target_hp;
        if (previous > 1)
            member->target_hp =
                maximum_int(
                    1, previous - condition->magnitude);
        if (member->target_hp < previous) {
            amount += previous - member->target_hp;
            affected++;
        }
    }
    if (amount <= 0) return GAME_EVENT_NONE;
    game->flash_ticks = maximum_int(game->flash_ticks, 3);
    (void)snprintf(
        game->message, sizeof game->message,
        "CHILLED drains %d rolling HP across %d traveler%s.",
        amount, affected, affected == 1 ? "" : "s");
    return GAME_EVENT_HIT;
}

static game_event move_one_field_cell(game_state *game, int dx, int dy)
{
    const pleb_area_def *area;
    const pleb_hazard_def *hazard;
    int previous_x;
    int previous_y;
    int next_x;
    int next_y;
    int field_index;
    char tile;
    game_event field_event;
    game_event hazard_event;
    game_event condition_event;
    bool control_disrupted;
    bool transformed = false;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    ensure_follower_leader_synced(game);
    control_disrupted = adjust_field_movement(game, &dx, &dy);
    previous_x = game->player_x;
    previous_y = game->player_y;
    face_movement(game, dx, dy);
    area = pleb_area(game->area);
    if (!area) return GAME_EVENT_NONE;
    next_x = game->player_x + dx;
    next_y = game->player_y + dy;
    if (!tile_walkable_for_game(game, game->area, next_x, next_y)) {
        set_message(
            game, control_disrupted ?
            "DIZZY turns that step into extremely normal architecture." :
            "That route is blocked by extremely normal architecture.");
        return GAME_EVENT_ERROR;
    }
    game->player_x = next_x;
    game->player_y = next_y;
    game->steps++;
    game->walk_ticks = game->reduced_motion ? 0u : 12u;
    field_index = field_enemy_at(
        game, game->area, game->player_x, game->player_y, -1);
    if (field_index >= 0) {
        game_event encounter_event = begin_field_encounter(
            game, field_index,
            field_player_contact_advantage(
                &game->field_enemies[field_index], dx, dy));
        if (game->mode != GAME_MODE_ENCOUNTER &&
            encounter_event != GAME_EVENT_INSTANT_VICTORY) {
            game->player_x -= dx;
            game->player_y -= dy;
            game->steps--;
            game->walk_ticks = 0u;
            game->walk_phase = 0u;
            game->followers[PLEB_ROLE_KID] =
                follower_leader_state(game);
        } else {
            advance_followers(game, previous_x, previous_y);
            (void)advance_item_transformations(game, false);
        }
        return encounter_event;
    }
    advance_followers(game, previous_x, previous_y);
    transformed =
        advance_item_transformations(game, true) > 0;
    condition_event = apply_field_condition_ticks(game);
    tile = game_world_tile(game, game->area, next_x, next_y);
    hazard = field_hazard_at(game->area, next_x, next_y);
    hazard_event = apply_field_hazard(game, hazard);
    if (hazard_event == GAME_EVENT_NONE &&
        condition_event == GAME_EVENT_NONE) {
        if (tile == 'N' || tile == 'D' || tile == 'P' || tile == 'O') {
            set_message(
                game, "Something nearby seems interactable. Press Enter.");
        } else if (transformed) {
            /* The lifecycle helper already supplied the useful message. */
        } else if (control_disrupted) {
            set_message(game, "DIZZY turns the requested step clockwise.");
        } else {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // sidewalk step %u", area->location, game->steps);
        }
    }
    field_event = advance_field_enemies(game);
    if (field_event != GAME_EVENT_NONE) return field_event;
    if (area->encounter_stride > 0 && game->steps > 0u &&
        game->steps % (uint32_t)area->encounter_stride == 0u)
        return game_begin_encounter(game);
    return hazard_event != GAME_EVENT_NONE ?
           hazard_event :
           condition_event != GAME_EVENT_NONE ?
           condition_event : GAME_EVENT_CONFIRM;
}

game_event game_move(game_state *game, int dx, int dy)
{
    const pleb_movement_mode_def *mode;
    game_event result = GAME_EVENT_NONE;
    bool mounted;
    int step_count;
    int step;
    if (!game || game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    mode = pleb_movement_mode_definition((int)game->movement_mode);
    mounted = mode && mode->kind == PLEB_MOVEMENT_KIND_MOUNT;
    if (!mode || !movement_mode_eligible(game, game->movement_mode)) {
        dismount_party(game);
        mode = pleb_movement_mode_definition(PLEB_MOVEMENT_WALK);
        mounted = false;
    }
    step_count = mounted ? mode->steps_per_input : 1;
    for (step = 0; step < step_count; ++step) {
        result = move_one_field_cell(game, dx, dy);
        if (result == GAME_EVENT_ERROR) {
            if (mounted) {
                dismount_party(game);
                set_message(
                    game,
                    "The Parcel Scooter meets architecture and safely dismounts.");
            }
            return result;
        }
        if (mounted &&
            (game->mode != GAME_MODE_WORLD ||
             field_hazard_at(
                 game->area, game->player_x, game->player_y) ||
             result != GAME_EVENT_CONFIRM)) {
            dismount_party(game);
            return result;
        }
    }
    if (mounted)
        (void)snprintf(
            game->message, sizeof game->message,
            "Parcel Scooter // %d checked cells // step %u.",
            step_count, game->steps);
    return result;
}

static bool begin_actor_turn(game_state *game, int actor_index)
{
    pleb_party_member *actor = &game->party[actor_index];
    const pleb_condition_def *condition =
        pleb_condition_definition(actor->condition);
    uint32_t roll;
    if (!condition ||
        condition->effect == PLEB_CONDITION_EFFECT_NONE ||
        condition->effect == PLEB_CONDITION_EFFECT_INSPIRE)
        return true;
    roll = next_random(game);
    if (condition->effect == PLEB_CONDITION_EFFECT_HESITATE &&
        roll % (uint32_t)condition->period == UINT32_C(0)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is %s and loses the thread.",
            game_custom_party_name(game, actor_index), condition->name);
        push_battle_log(game);
        advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_STRANGE &&
        roll % (uint32_t)condition->period == UINT32_C(0)) {
        actor->target_hp =
            maximum_int(
                0, actor->target_hp - condition->magnitude);
        actor->condition = PLEB_CONDITION_NONE;
        (void)snprintf(game->message, sizeof game->message,
                       "%s argues with an imaginary mailbox.",
                       game_custom_party_name(game, actor_index));
        push_battle_log(game);
        advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_SLEEP) {
        if (roll % (uint32_t)condition->period == UINT32_C(0)) {
            actor->condition = PLEB_CONDITION_NONE;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s wakes from DROWSY and can act.",
                game_custom_party_name(game, actor_index));
            push_battle_log(game);
            return true;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is DROWSY and sleeps through the turn.",
            game_custom_party_name(game, actor_index));
        push_battle_log(game);
        advance_action_order(game);
        return false;
    }
    if (condition->effect == PLEB_CONDITION_EFFECT_CONTROL) {
        int target_index = conscious_target_by_roll(game, roll);
        int index;
        int damage;
        if (target_index == actor_index)
            for (index = 0; index < PLEB_PARTY_COUNT; ++index)
                if (index != actor_index &&
                    (game->joined_mask &
                     (UINT32_C(1) << (unsigned int)index)) != 0u &&
                    game->party[index].hp > 0) {
                    target_index = index;
                    break;
                }
        if (target_index < 0) target_index = actor_index;
        damage =
            condition->magnitude +
            game_member_stat(
                game, actor_index, PLEB_STAT_OFFENSE) / 4 -
            game_member_defense(game, target_index) / 8;
        damage = maximum_int(1, damage);
        game->party[target_index].target_hp =
            maximum_int(
                0,
                game->party[target_index].target_hp - damage);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s is REROUTED into %s for %d rolling HP.",
            game_custom_party_name(game, actor_index),
            game_custom_party_name(game, target_index), damage);
        push_battle_log(game);
        advance_action_order(game);
        return false;
    }
    return true;
}

static int next_battle_recovery(
    const game_state *game, int owner, int start)
{
    int offset;
    for (offset = 0; offset < PLEB_INVENTORY_COUNT; ++offset) {
        int candidate = (start + offset) % PLEB_INVENTORY_COUNT;
        const pleb_item_def *definition = pleb_item(candidate);
        if (definition &&
            definition->family == PLEB_ITEM_FAMILY_RECOVERY &&
            item_has_policy(definition, PLEB_ITEM_BATTLE_USE) &&
            game_inventory_quantity(game, owner, candidate) > 0)
            return candidate;
    }
    return -1;
}

static game_event use_inventory_item(game_state *game, bool consumes_turn)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    const pleb_item_def *modifier = NULL;
    pleb_party_member *member;
    int *equipment_slot = NULL;
    pleb_equipment_preview preview;
    pleb_item_policy required_policy =
        consumes_turn ? PLEB_ITEM_BATTLE_USE : PLEB_ITEM_FIELD_USE;
    int owner =
        consumes_turn ? game->active_member : game->inventory_owner;
    int target = consumes_turn ? game->selected_party : owner;
    int modifier_item = -1;
    int modifier_percent = 100;
    int next_hp;
    int next_pp;
    pleb_condition next_condition;
    int previous_item;
    bool useful;
    if (!item || owner < 0 || owner >= PLEB_PARTY_COUNT ||
        target < 0 || target >= PLEB_PARTY_COUNT ||
        game_inventory_quantity(game, owner, game->selected_item) <= 0) {
        set_message(game, "That inventory slot contains only potential.");
        return GAME_EVENT_ERROR;
    }
    if (!item_has_policy(item, required_policy)) {
        set_message(
            game,
            consumes_turn ?
            "That item's policy forbids battle use." :
            "That item's policy forbids field use.");
        return GAME_EVENT_ERROR;
    }
    if (item->family == PLEB_ITEM_FAMILY_MODIFIER) {
        if (game->selected_modifier[owner] == game->selected_item) {
            game->selected_modifier[owner] = -1;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s puts %s away.",
                game_custom_party_name(game, owner), item->name);
        } else {
            int recovery;
            game->selected_modifier[owner] = game->selected_item;
            recovery = consumes_turn ?
                next_battle_recovery(
                    game, owner, game->selected_item + 1) : -1;
            if (recovery >= 0) game->selected_item = recovery;
            (void)snprintf(
                game->message, sizeof game->message,
                "%s arms %s for the next compatible food.",
                game_custom_party_name(game, owner), item->name);
        }
        if (consumes_turn) {
            push_battle_log(game);
            advance_action_order(game);
        }
        return GAME_EVENT_ITEM;
    }
    member = &game->party[target];
    if (item->family == PLEB_ITEM_FAMILY_RECOVERY) {
        modifier_item = game->selected_modifier[owner];
        if (modifier_item >= 0) {
            modifier = pleb_item(modifier_item);
            if (!modifier ||
                modifier->family != PLEB_ITEM_FAMILY_MODIFIER ||
                game_inventory_quantity(
                    game, owner, modifier_item) <= 0) {
                game->selected_modifier[owner] = -1;
                set_message(
                    game,
                    "The armed modifier is depleted and cannot combine.");
                return GAME_EVENT_ERROR;
            }
            if (item->accepted_modifier == PLEB_MODIFIER_NONE ||
                item->accepted_modifier != modifier->modifier_kind ||
                modifier->modifier_percent[target] <= 0) {
                (void)snprintf(
                    game->message, sizeof game->message,
                    "%s finds %s incompatible with %s.",
                    game_custom_party_name(game, target),
                    modifier->name, item->name);
                return GAME_EVENT_ERROR;
            }
            modifier_percent = modifier->modifier_percent[target];
        }
        next_hp = member->target_hp;
        next_pp = member->pp;
        next_condition = member->condition;
        if (item->heal_hp > 0)
            next_hp = minimum_int(
                member->max_hp,
                member->target_hp +
                    item->heal_hp * modifier_percent / 100);
        if (item->heal_pp > 0)
            next_pp = minimum_int(
                member->max_pp,
                member->pp +
                    item->heal_pp * modifier_percent / 100);
        if (item->cures_condition &&
            condition_is_curable(next_condition))
            next_condition = PLEB_CONDITION_NONE;
        useful =
            next_hp != member->target_hp ||
            next_pp != member->pp ||
            next_condition != member->condition;
        if (!useful) {
            set_message(game, "That item would accomplish almost nothing.");
            return GAME_EVENT_ERROR;
        }
        if (item_has_policy(item, PLEB_ITEM_CONSUMES) &&
            !inventory_remove(game, owner, game->selected_item, 1))
            return GAME_EVENT_ERROR;
        if (modifier &&
            item_has_policy(modifier, PLEB_ITEM_CONSUMES) &&
            !inventory_remove(game, owner, modifier_item, 1))
            return GAME_EVENT_ERROR;
        member->target_hp = next_hp;
        member->pp = next_pp;
        member->condition = next_condition;
        if (modifier)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s combines %s + %s for %d%% recovery.",
                game_custom_party_name(game, target),
                item->name, modifier->name,
                modifier_percent);
        else if (owner == target)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s uses %s.",
                game_custom_party_name(game, owner), item->name);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s gives %s to %s.",
                game_custom_party_name(game, owner), item->name,
                game_custom_party_name(game, target));
        if (consumes_turn) {
            push_battle_log(game);
            advance_action_order(game);
        }
        return GAME_EVENT_HEAL;
    }
    if (item->family != PLEB_ITEM_FAMILY_EQUIPMENT) {
        set_message(game, "That item's use policy has no runtime effect.");
        return GAME_EVENT_ERROR;
    }
    if (consumes_turn) {
        set_message(game, "Equipment changes wait until the field.");
        return GAME_EVENT_ERROR;
    }
    if (!game_equipment_preview(
            game, target, game->selected_item, &preview)) {
        set_message(game, "That good does not fit an equipment slot.");
        return GAME_EVENT_ERROR;
    }
    if (!preview.eligible) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s cannot equip %s.",
            game_custom_party_name(game, target), item->name);
        return GAME_EVENT_ERROR;
    }
    if (!preview.return_fits) {
        set_message(
            game,
            "No personal slot is free for the equipment being replaced.");
        return GAME_EVENT_ERROR;
    }
    equipment_slot = member_equipment_slot(member, preview.slot);
    if (!equipment_slot) return GAME_EVENT_ERROR;
    previous_item = *equipment_slot;
    if (!inventory_remove(game, owner, game->selected_item, 1))
        return GAME_EVENT_ERROR;
    if (previous_item >= 0 &&
        !inventory_add(game, owner, previous_item, 1)) {
        (void)inventory_add(game, owner, game->selected_item, 1);
        set_message(
            game,
            "No personal slot is free for the equipment being replaced.");
        return GAME_EVENT_ERROR;
    }
    *equipment_slot = game->selected_item;
    (void)snprintf(game->message, sizeof game->message,
                   "%s equips %s in %s.",
                   game_custom_party_name(game, target), item->name,
                   game_equipment_slot_name(preview.slot));
    return GAME_EVENT_EQUIP;
}

static game_event give_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    game_state previous;
    uint8_t source_age;
    uint8_t source_progress;
    uint8_t target_age;
    uint8_t target_progress;
    int target_quantity;
    int owner;
    int target;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    target = game->inventory_target;
    if (inventory_item_group_owned(game->selected_item)) {
        set_message(game, "Group key goods stay with the whole party.");
        return GAME_EVENT_ERROR;
    }
    if (owner < 0 || owner >= PLEB_PARTY_COUNT ||
        target < 0 || target >= PLEB_PARTY_COUNT ||
        owner == target ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)target)) == 0u ||
        game_inventory_quantity(game, owner, game->selected_item) <= 0 ||
        !inventory_can_add(game, target, game->selected_item, 1)) {
        set_message(game, "That handoff has no safe destination slot.");
        return GAME_EVENT_ERROR;
    }
    previous = *game;
    source_age = game->item_age[owner][game->selected_item];
    source_progress =
        game->repair_progress[owner][game->selected_item];
    target_age = game->item_age[target][game->selected_item];
    target_progress =
        game->repair_progress[target][game->selected_item];
    target_quantity =
        game->personal_inventory[target][game->selected_item];
    if (!inventory_remove(game, owner, game->selected_item, 1))
        return GAME_EVENT_ERROR;
    if (!inventory_add(game, target, game->selected_item, 1)) {
        *game = previous;
        set_message(game, "The handoff rolls back without losing the item.");
        return GAME_EVENT_ERROR;
    }
    if (item->family == PLEB_ITEM_FAMILY_TRANSFORMING) {
        game->item_age[target][game->selected_item] =
            target_quantity > 0 ?
            (uint8_t)minimum_int((int)target_age, (int)source_age) :
            source_age;
    }
    if (item->repair_result >= 0)
        game->repair_progress[target][game->selected_item] =
            (uint8_t)maximum_int(
                (int)target_progress, (int)source_progress);
    (void)snprintf(
        game->message, sizeof game->message,
        "%s gives %s to %s.",
        game_custom_party_name(game, owner), item->name,
        game_custom_party_name(game, target));
    return GAME_EVENT_ITEM;
}

static game_event drop_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    int owner;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    if (!item_has_policy(item, PLEB_ITEM_DROPPABLE)) {
        set_message(game, "That item's policy forbids dropping it.");
        return GAME_EVENT_ERROR;
    }
    if (!inventory_remove(game, owner, game->selected_item, 1)) {
        set_message(game, "There is nothing there to drop.");
        return GAME_EVENT_ERROR;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "%s drops %s.", game_custom_party_name(game, owner), item->name);
    return GAME_EVENT_ITEM;
}

static game_event help_inventory_item(game_state *game)
{
    const pleb_item_def *item = pleb_item(game->selected_item);
    int owner;
    if (!game || !item) return GAME_EVENT_ERROR;
    owner = game->inventory_owner;
    if (item->family == PLEB_ITEM_FAMILY_TRANSFORMING &&
        game_inventory_quantity(game, owner, game->selected_item) > 0) {
        uint8_t age = game->item_age[owner][game->selected_item];
        if (age > UINT8_C(0))
            (void)snprintf(
                game->message, sizeof game->message,
                "HELP // %s // changes in %u accepted step%s.",
                item->description, (unsigned int)age,
                age == UINT8_C(1) ? "" : "s");
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "HELP // %s // ready; transformation waits for space.",
                item->description);
    } else if (
        item->repair_result >= 0 &&
        game_inventory_quantity(game, owner, game->selected_item) > 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "HELP // %s // repair %u/%d at rest.",
            item->description,
            (unsigned int)game->repair_progress[
                owner][game->selected_item],
            item->repair_threshold);
    } else
        (void)snprintf(
            game->message, sizeof game->message,
            "HELP // %s", item->description);
    return GAME_EVENT_CONFIRM;
}

static game_event resolve_inventory_verb(game_state *game)
{
    if (!game || game->mode != GAME_MODE_INVENTORY)
        return GAME_EVENT_NONE;
    switch (game->inventory_verb) {
    case PLEB_INVENTORY_USE:
        return use_inventory_item(game, false);
    case PLEB_INVENTORY_GIVE:
        return give_inventory_item(game);
    case PLEB_INVENTORY_DROP:
        return drop_inventory_item(game);
    case PLEB_INVENTORY_HELP:
        return help_inventory_item(game);
    case PLEB_INVENTORY_VERB_COUNT:
        break;
    }
    return GAME_EVENT_ERROR;
}

static void maybe_surrender(game_state *game, int target)
{
    pleb_enemy_state *enemy = &game->enemies[target];
    const pleb_enemy_def *definition = pleb_enemy(enemy->kind);
    if (definition && enemy->mood <= definition->surrender_threshold) {
        enemy->mood = maximum_int(0, enemy->mood);
        enemy->condition = PLEB_ENEMY_SURRENDERED;
    }
}

typedef struct psi_target_masks {
    uint32_t party;
    uint32_t enemies;
} psi_target_masks;

static bool psi_effect_targets_allies(pleb_psi_effect effect)
{
    return effect == PLEB_PSI_HEAL || effect == PLEB_PSI_CURE ||
           effect == PLEB_PSI_INSPIRE ||
           effect == PLEB_PSI_PHYSICAL_SHIELD ||
           effect == PLEB_PSI_ABILITY_SHIELD ||
           effect == PLEB_PSI_COUNTER ||
           effect == PLEB_PSI_REFLECT ||
           effect == PLEB_PSI_RESTORE_PP ||
           effect == PLEB_PSI_REVIVE;
}

static bool psi_allows_context(const pleb_psi_def *power,
                               pleb_power_context context)
{
    return power && (power->contexts & (uint32_t)context) != UINT32_C(0);
}

static bool enemy_immune_to_psi(const game_state *game, int enemy_index,
                                const pleb_psi_def *power)
{
    const pleb_enemy_def *definition;
    if (!game || !power || enemy_index < 0 ||
        enemy_index >= game->enemy_count ||
        power->effect < PLEB_PSI_DAMAGE ||
        power->effect >= PLEB_PSI_EFFECT_COUNT)
        return true;
    definition = pleb_enemy(game->enemies[enemy_index].kind);
    return !definition ||
           (definition->psi_immunities &
            (UINT32_C(1) << (unsigned int)power->effect)) != 0u;
}

static uint32_t random_mask_bit(game_state *game, uint32_t mask, int count)
{
    uint32_t roll;
    int ordinal;
    int index;
    if (!game || mask == 0u || count <= 0) return 0u;
    roll = next_random(game);
    ordinal = (int)(roll % (uint32_t)count);
    for (index = 0; index < 32; ++index) {
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        if ((mask & bit) == 0u) continue;
        if (ordinal-- == 0) return bit;
    }
    return 0u;
}

static psi_target_masks resolve_psi_targets(game_state *game,
                                            const pleb_psi_def *power,
                                            int party_target,
                                            int enemy_target)
{
    psi_target_masks result = {0u, 0u};
    uint32_t party_candidates = 0u;
    uint32_t enemy_candidates = 0u;
    int party_count = 0;
    int enemy_count = 0;
    int index;
    if (!game || !power) return result;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        bool eligible =
            power->effect == PLEB_PSI_REVIVE ?
            game->party[index].hp <= 0 :
            game->party[index].hp > 0;
        if ((game->joined_mask & bit) != 0u && eligible) {
            party_candidates |= bit;
            party_count++;
        }
    }
    for (index = 0; index < game->enemy_count; ++index) {
        if (enemy_active(&game->enemies[index])) {
            enemy_candidates |= UINT32_C(1) << (unsigned int)index;
            enemy_count++;
        }
    }
    if (power->target == PLEB_TARGET_SELF) {
        if (game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT)
            result.party =
                party_candidates &
                (UINT32_C(1) << (unsigned int)game->active_member);
    } else if (power->target == PLEB_TARGET_ONE_ALLY) {
        if (party_target < 0 || party_target >= PLEB_PARTY_COUNT ||
            (party_candidates &
             (UINT32_C(1) << (unsigned int)party_target)) == 0u) {
            if (power->effect == PLEB_PSI_REVIVE) {
                party_target = -1;
                for (index = 0; index < PLEB_PARTY_COUNT; ++index)
                    if ((party_candidates &
                         (UINT32_C(1) <<
                          (unsigned int)index)) != UINT32_C(0)) {
                        party_target = index;
                        break;
                    }
            } else {
                party_target = lowest_target_hp(game);
            }
        }
        if (party_target >= 0)
            result.party =
                UINT32_C(1) << (unsigned int)party_target;
    } else if (power->target == PLEB_TARGET_ALL_ALLIES) {
        result.party = party_candidates;
    } else if (power->target == PLEB_TARGET_ONE_ENEMY) {
        if (enemy_target < 0 || enemy_target >= game->enemy_count ||
            (enemy_candidates &
             (UINT32_C(1) << (unsigned int)enemy_target)) == 0u)
            enemy_target = first_active_enemy(game);
        if (enemy_target >= 0)
            result.enemies =
                UINT32_C(1) << (unsigned int)enemy_target;
    } else if (power->target == PLEB_TARGET_ENEMY_GROUP) {
        if (enemy_target < 0 || enemy_target >= game->enemy_count ||
            !enemy_active(&game->enemies[enemy_target]))
            enemy_target = first_active_enemy(game);
        if (enemy_target >= 0) {
            int kind = game->enemies[enemy_target].kind;
            for (index = 0; index < game->enemy_count; ++index)
                if (enemy_active(&game->enemies[index]) &&
                    game->enemies[index].kind == kind)
                    result.enemies |=
                        UINT32_C(1) << (unsigned int)index;
        }
    } else if (power->target == PLEB_TARGET_ALL_ENEMIES) {
        result.enemies = enemy_candidates;
    } else if (power->target == PLEB_TARGET_RANDOM) {
        if (psi_effect_targets_allies(power->effect))
            result.party =
                random_mask_bit(game, party_candidates, party_count);
        else
            result.enemies =
                random_mask_bit(game, enemy_candidates, enemy_count);
    }
    return result;
}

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

static int psi_technique_bonus(const game_state *game, int party_index,
                               int grade)
{
    const pleb_party_member *member;
    int bonus;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT)
        return 0;
    member = &game->party[party_index];
    bonus =
            game_member_stat(game, party_index, PLEB_STAT_INTELLECT) / 3 +
            game_member_stat(game, party_index, PLEB_STAT_LUCK) / 4 +
            member->bond / 2 +
            member_accuracy_bonus(member) + grade * 4;
    bonus += condition_magnitude_for(
        member->condition, PLEB_CONDITION_EFFECT_INSPIRE);
    return bonus;
}

static int psi_accuracy_against(const game_state *game,
                                const pleb_psi_def *power,
                                int enemy_index, int grade)
{
    const pleb_enemy_def *enemy;
    int defense;
    if (!game || !power || enemy_index < 0 ||
        enemy_index >= game->enemy_count)
        return 0;
    enemy = pleb_enemy(game->enemies[enemy_index].kind);
    if (!enemy) return 0;
    defense = power->effect == PLEB_PSI_DAMAGE ?
              enemy->evasion : enemy->status_resistance;
    return clamp_int(
        power->accuracy +
        psi_technique_bonus(game, game->active_member, grade) -
        defense,
        power->effect == PLEB_PSI_DAMAGE ? 5 : 0,
        power->effect == PLEB_PSI_DAMAGE ? 100 : 95);
}

static int psi_hit_amount(int amount, int hits, int hit)
{
    int quotient;
    int remainder;
    if (amount <= 0 || hits <= 0 || hit < 0 || hit >= hits) return 0;
    quotient = amount / hits;
    remainder = amount % hits;
    return quotient + (hit < remainder ? 1 : 0);
}

static psi_application_result apply_psi_detailed(
    game_state *game, const pleb_psi_def *power,
    int party_target, int enemy_target, int grade)
{
    const pleb_member_def *actor_definition =
        pleb_member(game->active_member);
    psi_target_masks targets =
        resolve_psi_targets(game, power, party_target, enemy_target);
    psi_application_result result = {0};
    int amount =
        power->power +
        game_member_stat(
            game, game->active_member, PLEB_STAT_INTELLECT) / 2 +
        grade * 3;
    int defense_growth =
        actor_definition ?
        maximum_int(
            0,
            game_member_stat(
                game, game->active_member, PLEB_STAT_INTELLECT) -
            actor_definition->stats[PLEB_STAT_INTELLECT].base) / 4 :
        0;
    int index;
    for (index = 0; index < game->enemy_count; ++index) {
        pleb_enemy_state *enemy = &game->enemies[index];
        const pleb_enemy_def *definition;
        if ((targets.enemies &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        result.targets++;
        definition = pleb_enemy(enemy->kind);
        if (!definition) continue;
        if (enemy_immune_to_psi(game, index, power)) {
            result.immune++;
            continue;
        }
        if (power->effect == PLEB_PSI_DAMAGE) {
            bool target_hit = false;
            int hit;
            for (hit = 0; hit < power->hits; ++hit) {
                int hit_amount;
                uint32_t random = next_random(game);
                result.chance =
                    psi_accuracy_against(game, power, index, grade);
                result.roll =
                    (int)(random % UINT32_C(100));
                result.attempted_hits++;
                if (!percent_roll_succeeds(result.chance, random)) {
                    result.missed_hits++;
                    continue;
                }
                result.landed_hits++;
                target_hit = true;
                hit_amount = psi_hit_amount(amount, power->hits, hit);
                hit_amount = minimum_int(hit_amount, enemy->hp);
                enemy->hp = maximum_int(0, enemy->hp - hit_amount);
                result.amount += hit_amount;
                if (!enemy_active(enemy)) break;
            }
            if (target_hit) result.affected++;
        } else if (power->effect == PLEB_PSI_MOOD) {
            uint32_t random = next_random(game);
            int old_mood = enemy->mood;
            result.chance =
                psi_accuracy_against(game, power, index, grade);
            result.roll =
                (int)(random % UINT32_C(100));
            result.attempted_hits++;
            if (!percent_roll_succeeds(result.chance, random)) {
                result.resisted++;
                continue;
            }
            result.landed_hits++;
            enemy->mood = maximum_int(0, enemy->mood - amount);
            result.amount += old_mood - enemy->mood;
            if (power->target == PLEB_TARGET_ALL_ENEMIES)
                enemy->condition = PLEB_ENEMY_CONFUSED;
            maybe_surrender(game, index);
            result.affected++;
        } else if (power->effect == PLEB_PSI_SLEEP) {
            uint32_t random = next_random(game);
            result.chance =
                psi_accuracy_against(game, power, index, grade);
            result.roll =
                (int)(random % UINT32_C(100));
            result.attempted_hits++;
            if (!percent_roll_succeeds(result.chance, random)) {
                result.resisted++;
                continue;
            }
            result.landed_hits++;
            enemy->condition = PLEB_ENEMY_ASLEEP;
            result.affected++;
        }
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((targets.party &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        result.targets++;
        if (power->effect == PLEB_PSI_HEAL) {
            int old_target = member->target_hp;
            member->target_hp =
                minimum_int(member->max_hp, member->target_hp + amount);
            result.amount += member->target_hp - old_target;
            if (member->target_hp != old_target) result.affected++;
        } else if (power->effect == PLEB_PSI_CURE) {
            pleb_condition old_condition = member->condition;
            if (condition_is_curable(member->condition))
                member->condition = PLEB_CONDITION_NONE;
            if (member->condition != old_condition) result.affected++;
        } else if (power->effect == PLEB_PSI_INSPIRE) {
            pleb_condition old_condition = member->condition;
            member->condition = PLEB_CONDITION_INSPIRED;
            if (member->condition != old_condition) result.affected++;
        } else if (power->effect == PLEB_PSI_PHYSICAL_SHIELD) {
            member->physical_shield =
                power->power + defense_growth + grade;
            member->physical_shield_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_ABILITY_SHIELD) {
            member->ability_shield =
                power->power + defense_growth + grade;
            member->ability_shield_rounds = power->duration;
            result.affected++;
        } else if (power->effect == PLEB_PSI_COUNTER) {
            member->counter_power =
                power->power + defense_growth + grade;
            member->counter_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_REFLECT) {
            member->reflect_hits = power->charges;
            result.affected++;
        } else if (power->effect == PLEB_PSI_RESTORE_PP) {
            int old_pp = member->pp;
            member->pp = minimum_int(member->max_pp,
                                     member->pp + power->power);
            result.amount += member->pp - old_pp;
            if (member->pp != old_pp) result.affected++;
        } else if (power->effect == PLEB_PSI_REVIVE) {
            int restored_hp = minimum_int(member->max_hp, amount);
            if (member->hp <= 0 && restored_hp > 0) {
                member->hp = 1;
                member->target_hp = maximum_int(1, restored_hp);
                member->condition = PLEB_CONDITION_NONE;
                result.amount += member->target_hp;
                result.affected++;
            }
        }
    }
    return result;
}

static int apply_psi(game_state *game, const pleb_psi_def *power,
                     int party_target, int enemy_target, int grade)
{
    return apply_psi_detailed(
        game, power, party_target, enemy_target, grade).affected;
}

static bool member_can_pay_power(const pleb_party_member *member,
                                 const pleb_psi_def *power)
{
    return member && power &&
           power->resource == PLEB_POWER_RESOURCE_PP &&
           member->pp >= power->cost;
}

static void pay_power_cost(pleb_party_member *member,
                           const pleb_psi_def *power)
{
    if (member_can_pay_power(member, power))
        member->pp -= power->cost;
}

static void set_psi_result_message(game_state *game,
                                   const pleb_psi_def *power,
                                   int actor_index,
                                   const psi_application_result *result)
{
    if (!game || !power || !result) return;
    if (!psi_effect_targets_allies(power->effect) &&
        result->affected == 0 && result->immune > 0 &&
        result->resisted == 0 && result->missed_hits == 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: IMMUNE on %d target%s (authored immunity).",
            game_custom_party_name(game, actor_index), power->name,
            result->immune, result->immune == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_DAMAGE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d/%d HIT; %d HP; ACC %d%%; %d IMMUNE.",
            game_custom_party_name(game, actor_index), power->name,
            result->landed_hits, result->attempted_hits,
            result->amount, result->chance, result->immune);
    } else if (power->effect == PLEB_PSI_MOOD) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: Mood -%d on %d; %d RESIST; %d IMMUNE (%d%%).",
            game_custom_party_name(game, actor_index), power->name,
            result->amount, result->affected,
            result->resisted, result->immune, result->chance);
    } else if (power->effect == PLEB_PSI_SLEEP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: SLEEP %d; %d RESIST; %d IMMUNE (%d%%).",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->resisted,
            result->immune, result->chance);
    } else if (power->effect == PLEB_PSI_HEAL) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s gain %d rolling HP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else if (power->effect == PLEB_PSI_CURE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: cured %d target%s.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_INSPIRE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s INSPIRED (+ACC/EVA/RES).",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s");
    } else if (power->effect == PLEB_PSI_RESTORE_PP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s recover %d PP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else if (power->effect == PLEB_PSI_REVIVE) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d friend%s revived with %d rolling HP.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            result->amount);
    } else {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s %s: %d target%s protected; power %d.",
            game_custom_party_name(game, actor_index), power->name,
            result->affected, result->affected == 1 ? "" : "s",
            power->power);
    }
}

static const char *enemy_immunity_summary(
    const pleb_enemy_def *definition)
{
    bool damage;
    bool mood;
    bool sleep;
    if (!definition) return "?";
    damage = (definition->psi_immunities &
              (UINT32_C(1) << PLEB_PSI_DAMAGE)) != 0u;
    mood = (definition->psi_immunities &
            (UINT32_C(1) << PLEB_PSI_MOOD)) != 0u;
    sleep = (definition->psi_immunities &
             (UINT32_C(1) << PLEB_PSI_SLEEP)) != 0u;
    if (damage && mood && sleep) return "DAMAGE+MOOD+SLEEP";
    if (damage && mood) return "DAMAGE+MOOD";
    if (damage && sleep) return "DAMAGE+SLEEP";
    if (mood && sleep) return "MOOD+SLEEP";
    if (damage) return "DAMAGE";
    if (mood) return "MOOD";
    if (sleep) return "SLEEP";
    return "NONE";
}

static bool role_target_is_legal(
    const game_state *game,
    const pleb_role_technique_def *technique)
{
    int index;
    if (!game || !technique || game->enemy_count < 1)
        return false;
    if (technique->target == PLEB_TARGET_ONE_ENEMY ||
        technique->target == PLEB_TARGET_ENEMY_GROUP)
        return game->target_enemy >= 0 &&
               game->target_enemy < game->enemy_count &&
               enemy_active(&game->enemies[game->target_enemy]);
    if (technique->target == PLEB_TARGET_ALL_ENEMIES) {
        for (index = 0; index < game->enemy_count; ++index)
            if (enemy_active(&game->enemies[index]))
                return true;
        return false;
    }
    if (technique->target == PLEB_TARGET_ONE_ALLY) {
        if (game->selected_party < 0 ||
            game->selected_party >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->selected_party)) == UINT32_C(0))
            return false;
        return technique->effect == PLEB_ROLE_EFFECT_LAST_STAND ||
               game->party[game->selected_party].hp > 0;
    }
    if (technique->target == PLEB_TARGET_ALL_ALLIES) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0)
                return true;
    }
    return false;
}

static void select_default_role_target(
    game_state *game,
    const pleb_role_technique_def *technique)
{
    int target;
    if (!game || !technique) return;
    if (technique->target == PLEB_TARGET_ONE_ENEMY ||
        technique->target == PLEB_TARGET_ENEMY_GROUP) {
        if (game->target_enemy < 0 ||
            game->target_enemy >= game->enemy_count ||
            !enemy_active(&game->enemies[game->target_enemy]))
            game->target_enemy = first_active_enemy(game);
        return;
    }
    if (technique->target != PLEB_TARGET_ONE_ALLY)
        return;
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        target = first_unconscious(game);
        if (target < 0) target = lowest_target_hp(game);
    } else {
        target = lowest_target_hp(game);
    }
    if (target >= 0) game->selected_party = target;
}

static bool role_enemy_in_scope(
    const game_state *game,
    const pleb_role_technique_def *technique, int enemy_index)
{
    if (!game || !technique || enemy_index < 0 ||
        enemy_index >= game->enemy_count ||
        !enemy_active(&game->enemies[enemy_index]))
        return false;
    if (technique->target == PLEB_TARGET_ALL_ENEMIES)
        return true;
    if (technique->target == PLEB_TARGET_ONE_ENEMY)
        return enemy_index == game->target_enemy;
    return technique->target == PLEB_TARGET_ENEMY_GROUP &&
           game->target_enemy >= 0 &&
           game->target_enemy < game->enemy_count &&
           game->enemies[enemy_index].kind ==
               game->enemies[game->target_enemy].kind;
}

static game_event apply_role_command(game_state *game, int actor_index,
                                     int grade)
{
    int technique_index =
        game->selected_role_technique[actor_index];
    const pleb_role_technique_def *technique =
        pleb_role_technique(technique_index);
    pleb_party_member *actor = &game->party[actor_index];
    pleb_enemy_state *target =
        game->target_enemy >= 0 &&
        game->target_enemy < game->enemy_count ?
        &game->enemies[game->target_enemy] : NULL;
    const pleb_enemy_def *definition =
        target ? pleb_enemy(target->kind) : NULL;
    int amount;
    if (!technique || technique->owner != actor_index ||
        !game_role_technique_usable(game, technique_index) ||
        !role_target_is_legal(game, technique))
        return GAME_EVENT_ERROR;
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_DAMAGE) {
        if (!definition || !target) return GAME_EVENT_ERROR;
        amount = maximum_int(
            1, technique->power +
            game_member_stat(game, actor_index, PLEB_STAT_OFFENSE) / 2 +
            grade * 5 - definition->defense / 2);
        target->hp = maximum_int(0, target->hp - amount);
        (void)snprintf(game->message, sizeof game->message,
                       "CURVEBALL: %d HP through half DEF; timing +%d%s.",
                       amount, grade * 5,
                       grade == 2 ? " PERFECT" : "");
        return grade == 2 ? GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_GROUP) {
        int hits = 0;
        int total = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            if (!role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            amount = maximum_int(
                1, technique->power +
                game_member_stat(
                    game, actor_index, PLEB_STAT_OFFENSE) / 3 +
                grade * 3 - enemy_definition->defense / 3);
            enemy->hp = maximum_int(0, enemy->hp - amount);
            total += amount;
            hits++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "SPLIT CURVE: %d complaint%s take %d HP total.",
            hits, hits == 1 ? "" : "s", total);
        return grade == 2 ? GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_MERCY) {
        int mood;
        if (!definition || !target) return GAME_EVENT_ERROR;
        amount = maximum_int(
            1, technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_OFFENSE) / 2 +
            grade * 3 - definition->defense / 2);
        amount = minimum_int(amount, maximum_int(0, target->hp - 1));
        target->hp -= amount;
        mood = technique->power +
               game_member_stat(
                   game, actor_index, PLEB_STAT_LUCK) / 2 +
               grade * 3;
        target->mood = maximum_int(0, target->mood - mood);
        maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "MERCY CURVE: %d HP, Mood -%d; never takes the final HP.",
            amount, mood);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        int ally = game->selected_party;
        amount =
            technique->power +
            game_member_stat(game, actor_index, PLEB_STAT_VITALITY) / 2;
        actor->guarding = true;
        if (ally >= 0 && ally < PLEB_PARTY_COUNT) {
            int previous_target = game->party[ally].target_hp;
            game->party[ally].target_hp = minimum_int(
                game->party[ally].max_hp,
                game->party[ally].target_hp + amount);
            amount = game->party[ally].target_hp - previous_target;
        } else {
            amount = 0;
        }
        (void)snprintf(game->message, sizeof game->message,
                       "COVER: %s +%d rolling HP; MO GUARDS.",
                       ally >= 0 ?
                       game_custom_party_name(game, ally) : "nobody",
                       amount);
        return GAME_EVENT_HEAL;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER_LINE) {
        int protected = 0;
        int ally;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_VITALITY) / 4;
        actor->guarding = true;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0)
                continue;
            member->physical_shield =
                maximum_int(member->physical_shield, amount);
            member->physical_shield_hits =
                maximum_int(
                    member->physical_shield_hits,
                    grade == 2 ? 2 : 1);
            protected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "BRACE LINE: %d friend%s gain P-SHIELD %d; MO GUARDS.",
            protected, protected == 1 ? "" : "s", amount);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        int ally = game->selected_party;
        pleb_party_member *member = &game->party[ally];
        bool revived = member->hp <= 0;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_NERVE) / 2;
        actor->guarding = true;
        if (revived) {
            clear_member_defenses(member);
            member->condition = PLEB_CONDITION_NONE;
            member->hp = 1;
            member->target_hp =
                minimum_int(member->max_hp, amount);
        } else {
            member->target_hp = minimum_int(
                member->max_hp, member->target_hp + amount);
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "LAST STAND: %s %s at %d rolling HP; MO GUARDS.",
            game_custom_party_name(game, ally),
            revived ? "REVIVED" : "STABILIZED",
            member->target_hp);
        return revived ? GAME_EVENT_HEAL : GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_CONFUSE) {
        uint32_t random = next_random(game);
        bool confused;
        int chance = clamp_int(
            technique->accuracy +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 2 +
            game_member_stat(
                game, actor_index, PLEB_STAT_LUCK) / 2 +
            actor->bond + grade * 5 -
            definition->status_resistance, 0, 95);
        int roll = (int)(random % UINT32_C(100));
        amount =
            technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 4 +
            grade * 2;
        target->mood = maximum_int(0, target->mood - amount);
        confused = percent_roll_succeeds(chance, random);
        if (confused)
            target->condition = PLEB_ENEMY_CONFUSED;
        maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "FORECAST: Mood -%d; CONFUSED %s (roll %d %s %d%% RES check).",
            amount,
            confused ? "APPLIED" : "RESISTED",
            roll,
            confused ? "<" : ">=",
            chance);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_SLEEP) {
        int affected = 0;
        int resisted = 0;
        int total_mood = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            uint32_t random;
            int chance;
            if (!role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            amount = technique->power +
                     game_member_stat(
                         game, actor_index, PLEB_STAT_INTELLECT) / 4 +
                     grade * 2;
            enemy->mood = maximum_int(0, enemy->mood - amount);
            total_mood += amount;
            random = next_random(game);
            chance = clamp_int(
                technique->accuracy +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 2 +
                game_member_stat(
                    game, actor_index, PLEB_STAT_LUCK) / 3 +
                actor->bond + grade * 5 -
                enemy_definition->status_resistance, 0, 95);
            if (percent_roll_succeeds(chance, random)) {
                enemy->condition = PLEB_ENEMY_ASLEEP;
                affected++;
            } else {
                resisted++;
            }
            maybe_surrender(game, enemy_index);
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "SLEEPING FRONT: Mood -%d; ASLEEP %d, RESIST %d.",
            total_mood, affected, resisted);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_INSPIRE) {
        int inspired = 0;
        int ally;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0 ||
                (member->condition != PLEB_CONDITION_NONE &&
                 member->condition != PLEB_CONDITION_INSPIRED))
                continue;
            member->condition = PLEB_CONDITION_INSPIRED;
            inspired++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "BRIGHT SPELL: %d friend%s INSPIRED for the next action.",
            inspired, inspired == 1 ? "" : "s");
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_DIAGNOSE) {
        int old_mood = target->mood;
        amount =
            technique->power +
            game_member_stat(
                game, actor_index, PLEB_STAT_INTELLECT) / 2 +
            grade * 2;
        target->mood = maximum_int(0, target->mood - amount);
        maybe_surrender(game, game->target_enemy);
        (void)snprintf(
            game->message, sizeof game->message,
            "DIAGNOSE %.8s: HP %d/%d Mood %d>%d; IMM %s; "
            "%.4s x%d EVA%d RES%d.",
            definition->name,
            target->hp, target->max_hp, old_mood, target->mood,
            enemy_immunity_summary(definition),
            pleb_attack_kind_name(definition->attack_kind),
            definition->hits, definition->evasion,
            definition->status_resistance);
        return GAME_EVENT_STATUS;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_DEBUG_PING) {
        int hits = 0;
        int misses = 0;
        int total = 0;
        int enemy_index;
        for (enemy_index = 0;
             enemy_index < game->enemy_count; ++enemy_index) {
            pleb_enemy_state *enemy = &game->enemies[enemy_index];
            const pleb_enemy_def *enemy_definition;
            int chance;
            if (!role_enemy_in_scope(game, technique, enemy_index))
                continue;
            enemy_definition = pleb_enemy(enemy->kind);
            if (!enemy_definition) continue;
            chance = clamp_int(
                technique->accuracy +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 3 +
                grade * 4 - enemy_definition->evasion, 35, 100);
            if (!percent_roll_succeeds(chance, next_random(game))) {
                misses++;
                continue;
            }
            amount = maximum_int(
                1, technique->power +
                game_member_stat(
                    game, actor_index, PLEB_STAT_INTELLECT) / 2 +
                grade * 3 - enemy_definition->defense / 3);
            enemy->hp = maximum_int(0, enemy->hp - amount);
            total += amount;
            hits++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "DEBUG PING: %d hit%s, %d miss; %d technical HP.",
            hits, hits == 1 ? "" : "s", misses, total);
        return GAME_EVENT_HIT;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COURTESY_BEEPER) {
        int protected = 0;
        int ally;
        int rounds = grade == 2 ? 3 : 2;
        amount = technique->power +
                 game_member_stat(
                     game, actor_index, PLEB_STAT_INTELLECT) / 4;
        for (ally = 0; ally < PLEB_PARTY_COUNT; ++ally) {
            pleb_party_member *member = &game->party[ally];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)ally)) == UINT32_C(0) ||
                member->hp <= 0)
                continue;
            member->ability_shield =
                maximum_int(member->ability_shield, amount);
            member->ability_shield_rounds =
                maximum_int(member->ability_shield_rounds, rounds);
            protected++;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "COURTESY BEEPER: %d friend%s gain A-SHIELD %d/%dR; reusable.",
            protected, protected == 1 ? "" : "s", amount, rounds);
        return GAME_EVENT_STATUS;
    }
    return GAME_EVENT_ERROR;
}

int game_escape_chance(const game_state *game)
{
    const pleb_group_def *group;
    int party_speed_total = 0;
    int enemy_speed_total = 0;
    int party_count = 0;
    int enemy_count = 0;
    int index;
    int chance;
    if (!game || !mode_is_battle(game->mode)) return 0;
    group = pleb_group(game->encounter_group);
    if (!group || group->boss || game->scripted_battle_object >= 0) return 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->party[index].hp > 0) {
            party_speed_total += game_member_speed(game, index);
            party_count++;
        }
    for (index = 0; index < game->enemy_count; ++index)
        if (enemy_active(&game->enemies[index])) {
            const pleb_enemy_def *definition =
                pleb_enemy(game->enemies[index].kind);
            if (definition) {
                enemy_speed_total +=
                    definition->speed + game->story_stage / 2;
                enemy_count++;
            }
        }
    if (party_count == 0 || enemy_count == 0) return 0;
    chance = 30 +
             (party_speed_total / party_count -
              enemy_speed_total / enemy_count) * 4 +
             game->run_attempts * 15;
    if (game->encounter_advantage == PLEB_ADVANTAGE_PARTY)
        chance += 20;
    else if (game->encounter_advantage == PLEB_ADVANTAGE_ENEMY)
        chance -= 20;
    return clamp_int(chance, 5, 100);
}

static game_event escape_battle(game_state *game)
{
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->enemy_count = 0;
    game->target_enemy = 0;
    game->encounter_group = -1;
    game->scripted_battle_object = -1;
    clear_field_encounter(game);
    game->transition_ticks = 0;
    clear_battle_order(game);
    clear_battle_defenses(game);
    clear_battle_log(game);
    clear_standard_attack(game);
    game->last_battle_outcome = PLEB_BATTLE_OUTCOME_ESCAPE;
    set_message(game, "The party escapes with its dignity and dollars intact.");
    return GAME_EVENT_CANCEL;
}

static bool member_needs_defense(const pleb_party_member *member,
                                 pleb_psi_effect effect)
{
    if (!member || member->hp <= 0) return false;
    if (effect == PLEB_PSI_PHYSICAL_SHIELD)
        return member->physical_shield_hits == 0;
    if (effect == PLEB_PSI_ABILITY_SHIELD)
        return member->ability_shield_rounds == 0;
    if (effect == PLEB_PSI_COUNTER)
        return member->counter_hits == 0;
    if (effect == PLEB_PSI_REFLECT)
        return member->reflect_hits == 0;
    return false;
}

static bool active_enemy_uses(const game_state *game,
                              pleb_attack_kind kind)
{
    int index;
    if (!game) return false;
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_def *definition =
            pleb_enemy(game->enemies[index].kind);
        if (definition && enemy_active(&game->enemies[index]) &&
            definition->attack_kind == kind)
            return true;
    }
    return false;
}

static int auto_defense_target(const game_state *game,
                               pleb_psi_effect effect)
{
    int index;
    if (!game) return -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            game->formation[index] == PLEB_FORMATION_FRONT &&
            member_needs_defense(&game->party[index], effect))
            return index;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u &&
            member_needs_defense(&game->party[index], effect))
            return index;
    return -1;
}

static bool auto_psi_is_useful(const game_state *game,
                               const pleb_psi_def *power, int ally)
{
    int index;
    if (!game || !power) return false;
    if (power->effect == PLEB_PSI_HEAL)
        return ally >= 0 &&
               game->party[ally].target_hp < game->party[ally].max_hp;
    if (power->effect == PLEB_PSI_CURE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                condition_is_curable(
                    game->party[index].condition))
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_INSPIRE) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                game->party[index].condition != PLEB_CONDITION_INSPIRED)
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_RESTORE_PP) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                game->party[index].hp > 0 &&
                game->party[index].pp < game->party[index].max_pp)
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_REVIVE)
        return first_unconscious(game) >= 0;
    if (power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
        power->effect == PLEB_PSI_ABILITY_SHIELD ||
        power->effect == PLEB_PSI_COUNTER ||
        power->effect == PLEB_PSI_REFLECT) {
        pleb_attack_kind needed_kind =
            power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
            power->effect == PLEB_PSI_COUNTER ?
            PLEB_ATTACK_PHYSICAL : PLEB_ATTACK_ABILITY;
        if (!active_enemy_uses(game, needed_kind)) return false;
        if (power->target == PLEB_TARGET_SELF ||
            power->target == PLEB_TARGET_ONE_ALLY)
            return ally >= 0 &&
                   member_needs_defense(&game->party[ally],
                                        power->effect);
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != 0u &&
                member_needs_defense(&game->party[index],
                                     power->effect))
                return true;
        return false;
    }
    if (power->effect == PLEB_PSI_DAMAGE ||
        power->effect == PLEB_PSI_MOOD ||
        power->effect == PLEB_PSI_SLEEP) {
        int selected_kind =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            game->enemies[game->target_enemy].kind : -1;
        for (index = 0; index < game->enemy_count; ++index) {
            if (!enemy_active(&game->enemies[index]) ||
                (power->target == PLEB_TARGET_ONE_ENEMY &&
                 index != game->target_enemy) ||
                (power->target == PLEB_TARGET_ENEMY_GROUP &&
                 game->enemies[index].kind != selected_kind) ||
                enemy_immune_to_psi(game, index, power) ||
                ((power->effect == PLEB_PSI_MOOD ||
                  power->effect == PLEB_PSI_SLEEP) &&
                 psi_accuracy_against(game, power, index, 0) == 0) ||
                (power->effect == PLEB_PSI_SLEEP &&
                 game->enemies[index].condition == PLEB_ENEMY_ASLEEP))
                continue;
            return power->target != PLEB_TARGET_NONE;
        }
    }
    return false;
}

static int auto_surrender_target(const game_state *game, int actor_index)
{
    int calm;
    int index;
    if (!game || actor_index < 0 || actor_index >= PLEB_PARTY_COUNT)
        return -1;
    calm = 12 + game->party[actor_index].bond;
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_def *definition =
            pleb_enemy(game->enemies[index].kind);
        if (definition && enemy_active(&game->enemies[index]) &&
            game->enemies[index].mood <=
                definition->surrender_threshold + calm)
            return index;
    }
    return -1;
}

static bool auto_role_technique_useful(
    const game_state *game,
    const pleb_role_technique_def *technique)
{
    int index;
    if (!game || !technique) return false;
    if (technique->effect == PLEB_ROLE_EFFECT_CURVE_MERCY) {
        const pleb_enemy_state *enemy =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            &game->enemies[game->target_enemy] : NULL;
        return enemy && enemy_active(enemy) &&
               enemy->hp * 3 <= enemy->max_hp &&
               enemy->mood > 0;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_LAST_STAND) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                (game->party[index].hp <= 0 ||
                 game->party[index].target_hp * 2 <
                     game->party[index].max_hp))
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].target_hp <
                    game->party[index].max_hp)
                return true;
        return true;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COVER_LINE) {
        if (!active_enemy_uses(game, PLEB_ATTACK_PHYSICAL))
            return false;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].physical_shield_hits == 0)
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_INSPIRE) {
        int candidates = 0;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].condition == PLEB_CONDITION_NONE)
                candidates++;
        return candidates >= 2;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_FORECAST_SLEEP) {
        for (index = 0; index < game->enemy_count; ++index)
            if (role_enemy_in_scope(game, technique, index) &&
                game->enemies[index].condition != PLEB_ENEMY_ASLEEP)
                return true;
        return false;
    }
    if (technique->effect == PLEB_ROLE_EFFECT_COURTESY_BEEPER) {
        if (!active_enemy_uses(game, PLEB_ATTACK_ABILITY))
            return false;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) != UINT32_C(0) &&
                game->party[index].hp > 0 &&
                game->party[index].ability_shield_rounds == 0)
                return true;
        return false;
    }
    return true;
}

static void select_auto_role_technique(
    game_state *game, int actor_index)
{
    int ordinal;
    int fallback;
    if (!game || actor_index < 0 ||
        actor_index >= PLEB_PARTY_COUNT)
        return;
    fallback = pleb_role_technique_for_member(actor_index, 0);
    for (ordinal = PLEB_ROLE_TECHNIQUES_PER_MEMBER - 1;
         ordinal >= 0; --ordinal) {
        int index =
            pleb_role_technique_for_member(actor_index, ordinal);
        const pleb_role_technique_def *technique =
            pleb_role_technique(index);
        if (!technique ||
            !game_role_technique_usable(game, index))
            continue;
        if (fallback < 0) fallback = index;
        game->selected_role_technique[actor_index] = index;
        select_default_role_target(game, technique);
        if (role_target_is_legal(game, technique) &&
            auto_role_technique_useful(game, technique))
            return;
    }
    if (fallback >= 0) {
        game->selected_role_technique[actor_index] = fallback;
        select_default_role_target(
            game, pleb_role_technique(fallback));
    }
}

static pleb_command choose_auto_command(game_state *game, int actor_index)
{
    pleb_party_member *actor = &game->party[actor_index];
    int ally = lowest_target_hp(game);
    int surrender_target;
    int index;
    bool urgent_heal =
        ally >= 0 &&
        (game_member_vital_state(game, ally) == PLEB_VITAL_MORTAL ||
         game->party[ally].target_hp * 4 <
             game->party[ally].max_hp);
    if (urgent_heal) {
        for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
            const pleb_item_def *item = pleb_item(index);
            if (item && item->kind == PLEB_ITEM_CONSUMABLE &&
                item->heal_hp > 0 &&
                game_inventory_quantity(game, actor_index, index) > 0) {
                game->selected_party = ally;
                game->selected_item = index;
                return PLEB_COMMAND_ITEM;
            }
        }
    }
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = pleb_psi(index);
        if (!power || power->owner != actor_index ||
            !psi_allows_context(power, PLEB_POWER_BATTLE) ||
            power->effect != PLEB_PSI_HEAL ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            !member_can_pay_power(actor, power) ||
            (!urgent_heal &&
             actor->pp - power->cost < GAME_AUTO_PP_RESERVE) ||
            !auto_psi_is_useful(game, power, ally))
            continue;
        game->selected_party = ally;
        game->selected_psi[actor_index] = index;
        return PLEB_COMMAND_PSI;
    }
    surrender_target = auto_surrender_target(game, actor_index);
    if (surrender_target >= 0) {
        game->target_enemy = surrender_target;
        return PLEB_COMMAND_TALK;
    }
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = pleb_psi(index);
        int power_ally;
        if (!power || power->owner != actor_index ||
            !psi_allows_context(power, PLEB_POWER_BATTLE) ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) == 0u ||
            !member_can_pay_power(actor, power) ||
            actor->pp - power->cost < GAME_AUTO_PP_RESERVE)
            continue;
        power_ally =
            power->effect == PLEB_PSI_REVIVE ?
            first_unconscious(game) :
            power->effect == PLEB_PSI_PHYSICAL_SHIELD ||
            power->effect == PLEB_PSI_ABILITY_SHIELD ||
            power->effect == PLEB_PSI_COUNTER ||
            power->effect == PLEB_PSI_REFLECT ?
            auto_defense_target(game, power->effect) : ally;
        if (!auto_psi_is_useful(game, power, power_ally))
            continue;
        if (psi_effect_targets_allies(power->effect) &&
            power_ally >= 0)
            game->selected_party = power_ally;
        game->selected_psi[actor_index] = index;
        return PLEB_COMMAND_PSI;
    }
    select_auto_role_technique(game, actor_index);
    return PLEB_COMMAND_ROLE;
}

static game_event battle_command(game_state *game, pleb_command command,
                                 bool automatic)
{
    pleb_party_member *actor;
    pleb_enemy_state *target;
    const pleb_enemy_def *enemy_definition;
    int actor_index;
    int grade;
    bool manual_role;
    game_event event = GAME_EVENT_CONFIRM;
    if (!game || command < PLEB_COMMAND_BASH ||
        command >= PLEB_COMMAND_COUNT ||
        game->mode != GAME_MODE_ENCOUNTER)
        return GAME_EVENT_NONE;
    manual_role = !automatic && command == PLEB_COMMAND_ROLE;
    if (command == PLEB_COMMAND_AUTO && game->auto_battle) {
        game->auto_battle = false;
        set_message(game, "AUTO interrupted. Manual commands restored.");
        return GAME_EVENT_CANCEL;
    }
    if (!automatic && command != PLEB_COMMAND_AUTO &&
        game->auto_battle)
        game->auto_battle = false;
    if (game->transition_ticks > 0 || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    if (game->target_enemy < 0 || game->target_enemy >= game->enemy_count ||
        !enemy_active(&game->enemies[game->target_enemy]))
        game->target_enemy = first_active_enemy(game);
    if (game->target_enemy < 0) return complete_battle(game);
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    target = &game->enemies[game->target_enemy];
    enemy_definition = pleb_enemy(target->kind);
    if (!enemy_definition || actor->hp <= 0) {
        advance_action_order(game);
        return GAME_EVENT_NONE;
    }
    if (command == PLEB_COMMAND_AUTO) {
        game->auto_battle = true;
        command = choose_auto_command(game, game->active_member);
    }
    if (command == PLEB_COMMAND_RUN && game_escape_chance(game) <= 0) {
        set_message(game, "This encounter blocks the escape route.");
        return GAME_EVENT_ERROR;
    }
    if (command == PLEB_COMMAND_ROLE) {
        int technique_index =
            game->selected_role_technique[actor_index];
        const pleb_role_technique_def *technique =
            pleb_role_technique(technique_index);
        if (!technique || technique->owner != actor_index) {
            technique_index =
                pleb_role_technique_for_member(actor_index, 0);
            game->selected_role_technique[actor_index] =
                technique_index;
            technique = pleb_role_technique(technique_index);
        }
        if (!technique ||
            !game_role_technique_unlocked(game, technique_index)) {
            set_message(
                game,
                "That role technique is still locked; no turn spent.");
            return GAME_EVENT_ERROR;
        }
        if (!game_role_technique_usable(game, technique_index)) {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s needs %s in %s's inventory; no turn spent.",
                technique->name,
                pleb_item(technique->required_item)->name,
                game_custom_party_name(game, actor_index));
            return GAME_EVENT_ERROR;
        }
        if (!role_target_is_legal(game, technique))
            select_default_role_target(game, technique);
        if (!role_target_is_legal(game, technique)) {
            set_message(
                game,
                "That role target is no longer legal; no turn spent.");
            return GAME_EVENT_ERROR;
        }
    }
    if (!begin_actor_turn(game, actor_index)) return GAME_EVENT_STATUS;
    grade = game_timing_grade(game);
    if (condition_has_effect(
            actor->condition, PLEB_CONDITION_EFFECT_FIELD_CONTROL) &&
        grade > 0)
        grade--;
    game->timing_grade = grade;
    if (command == PLEB_COMMAND_PSI) {
        const pleb_psi_def *power = pleb_psi(game->selected_psi[actor_index]);
        psi_application_result result;
        if (!power || power->owner != actor_index ||
            !psi_allows_context(power, PLEB_POWER_BATTLE) ||
            (actor->learned_psi &
             (UINT32_C(1) << (unsigned int)game->selected_psi[actor_index])) == 0u ||
            !member_can_pay_power(actor, power)) {
            set_message(game, "That PSI is unavailable or needs more PP.");
            return GAME_EVENT_ERROR;
        }
        if (power->consume == PLEB_POWER_CONSUME_ON_CAST)
            pay_power_cost(actor, power);
        result = apply_psi_detailed(
            game, power, game->selected_party,
            game->target_enemy, grade);
        if (power->consume == PLEB_POWER_CONSUME_ON_EFFECT &&
            result.affected > 0)
            pay_power_cost(actor, power);
        set_psi_result_message(
            game, power, actor_index, &result);
        event = GAME_EVENT_PSI;
    } else if (command == PLEB_COMMAND_ITEM) {
        int start = game->selected_item;
        int offset;
        for (offset = 0; offset < PLEB_INVENTORY_COUNT; ++offset) {
            int candidate = (start + offset) % PLEB_INVENTORY_COUNT;
            const pleb_item_def *item = pleb_item(candidate);
            if (item &&
                item_has_policy(item, PLEB_ITEM_BATTLE_USE) &&
                game_inventory_quantity(
                    game, actor_index, candidate) > 0) {
                game->selected_item = candidate;
                return use_inventory_item(game, true);
            }
        }
        set_message(game, "No policy-approved battle item is available.");
        return GAME_EVENT_ERROR;
    } else if (command == PLEB_COMMAND_TALK) {
        int calm = 12 + actor->bond + grade * 5;
        target->mood = maximum_int(0, target->mood - calm);
        maybe_surrender(game, game->target_enemy);
        (void)snprintf(game->message, sizeof game->message,
                       "%s tries basic manners. Mood -%d.",
                       game_custom_party_name(game, actor_index), calm);
        event = GAME_EVENT_DIALOGUE;
    } else if (command == PLEB_COMMAND_GUARD) {
        actor->guarding = true;
        (void)snprintf(game->message, sizeof game->message,
                       "%s assumes a surprisingly sturdy pose.",
                       game_custom_party_name(game, actor_index));
    } else if (command == PLEB_COMMAND_ROLE) {
        event = apply_role_command(game, actor_index, grade);
        if (manual_role && event != GAME_EVENT_ERROR)
            game->role_tutorial_mask |=
                UINT32_C(1) << (unsigned int)actor_index;
    } else if (command == PLEB_COMMAND_RUN) {
        int chance = game_escape_chance(game);
        uint32_t roll;
        roll = next_random(game) % UINT32_C(100);
        if ((int)roll < chance) return escape_battle(game);
        game->run_attempts++;
        (void)snprintf(game->message, sizeof game->message,
                       "Escape misses: rolled %u against %d%%. Next try improves.",
                       (unsigned int)roll, chance);
        event = GAME_EVENT_STATUS;
    } else if (command == PLEB_COMMAND_BASH) {
        uint32_t hit_random = next_random(game);
        uint32_t variance_random = next_random(game);
        uint32_t critical_random = next_random(game);
        bash_result result = resolve_bash(
            game, actor_index, game->target_enemy, grade,
            hit_random, variance_random, critical_random);
        game->standard_attack_ticks = GAME_STANDARD_ATTACK_TICKS;
        game->standard_attack_actor = actor_index;
        game->standard_attack_target = game->target_enemy;
        if (!result.hit) {
            (void)snprintf(
                game->message, sizeof game->message,
                "%s BASH > %.18s: MISS; roll %d >= ACC %d%%.",
                game_custom_party_name(game, actor_index),
                enemy_definition->name,
                result.hit_roll, result.hit_chance);
            event = GAME_EVENT_MISS;
        } else {
            target->hp = maximum_int(0, target->hp - result.damage);
            (void)snprintf(
                game->message, sizeof game->message,
                "%s BASH > %.18s: (%d%+d VAR)%s=%d HP; ACC %d%%.",
                game_custom_party_name(game, actor_index),
                enemy_definition->name,
                result.base_damage, result.variance,
                result.critical ? "x1.5 CRIT" : "",
                result.damage, result.hit_chance);
            event = result.critical ?
                    GAME_EVENT_CRITICAL : GAME_EVENT_HIT;
        }
    } else {
        set_message(game, "That battle command is not part of the plan.");
        return GAME_EVENT_ERROR;
    }
    push_battle_log(game);
    (void)process_enemy_defeat_effects(game);
    if (resolved_enemy_count(game) == game->enemy_count)
        return complete_battle(game);
    if (!enemy_active(&game->enemies[game->target_enemy]))
        game->target_enemy = first_active_enemy(game);
    update_timing_pattern(game);
    game->flash_ticks = game->reduced_motion ? 0 : (grade == 2 ? 7 : 4);
    if (condition_has_effect(
            actor->condition, PLEB_CONDITION_EFFECT_INSPIRE))
        actor->condition = PLEB_CONDITION_NONE;
    advance_action_order(game);
    return event;
}

game_event game_battle_command(game_state *game, pleb_command command)
{
    return battle_command(game, command, false);
}

static bool object_already_done(const game_state *game,
                                const pleb_object_def *object)
{
    return object->once && story_flag_is_set(game, object->flag);
}

static int campaign_variable_named(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_CAMPAIGN_VARIABLE_COUNT; ++index)
        if (strcmp(PLEB_CAMPAIGN_VARIABLES[index], id) == 0)
            return (int)index;
    return -1;
}

static const char *arc_callback_text(
    const game_state *game, const pleb_object_def *object,
    pleb_arc_callback_kind *selected_kind)
{
    pleb_arc_callback_kind kind = PLEB_ARC_CALLBACK_DEFAULT;
    int choice_variable;
    if (!game || !object || object->script != PLEB_SCRIPT_ARC ||
        object->callback_count != PLEB_ARC_CALLBACK_COUNT)
        return NULL;
    choice_variable = campaign_variable_named("finale_route");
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

static game_event use_rest_service(
    game_state *game, const pleb_object_def *object)
{
    game_state previous;
    int transformed;
    int repaired;
    int index;
    if (!game || !object || object->script != PLEB_SCRIPT_REST ||
        !object->service_id || object->service_price < 1)
        return GAME_EVENT_ERROR;
    if (game->cash < object->service_price) {
        (void)snprintf(
            game->message, sizeof game->message,
            "Lodging costs $%d; the party has $%d.",
            object->service_price, game->cash);
        return GAME_EVENT_ERROR;
    }
    previous = *game;
    game->cash -= object->service_price;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &game->party[index];
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0))
            continue;
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        member->condition = PLEB_CONDITION_NONE;
        member->guarding = false;
    }
    if (game->guest.active)
        game->guest.hp = game->guest.max_hp;
    game->rest_count++;
    game->remote_service_uses = 0u;
    game->checkpoint_area = game->area;
    game->checkpoint_x = game->player_x;
    game->checkpoint_y = game->player_y;
    game->event_serial++;
    transformed = advance_item_transformations(game, false);
    repaired = advance_item_repairs(game);
    if (!game_validate(game, NULL, 0u)) {
        *game = previous;
        set_message(
            game,
            "The lodging transaction rolled back without charging anyone.");
        return GAME_EVENT_ERROR;
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "REST #%u // HP/PP restored; $%d paid; %d transformed, %d repaired.",
        game->rest_count, object->service_price, transformed, repaired);
    return GAME_EVENT_HEAL;
}

static const pleb_object_def *active_service(
    const game_state *game)
{
    const pleb_object_def *object;
    if (!game || game->mode != GAME_MODE_SERVICE) return NULL;
    object = pleb_object(game->service_object);
    return object && object->service > PLEB_SERVICE_NONE &&
           object->service < PLEB_SERVICE_KIND_COUNT ?
           object : NULL;
}

static game_event open_service(
    game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    int owner;
    if (!game || !object ||
        object->service <= PLEB_SERVICE_NONE ||
        object->service >= PLEB_SERVICE_KIND_COUNT)
        return GAME_EVENT_ERROR;
    owner = game->selected_party;
    if (owner < 0 || owner >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)owner)) == UINT32_C(0))
        owner = first_joined(game);
    if (owner < 0) return GAME_EVENT_ERROR;
    game->mode = GAME_MODE_SERVICE;
    game->return_mode = GAME_MODE_WORLD;
    game->service_object = object_index;
    game->service_cursor = 0;
    game->service_owner = owner;
    game->service_action = PLEB_SERVICE_PRIMARY;
    set_message(
        game,
        "Service desk: arrows select, 1-4 choose an action, Enter confirms.");
    return GAME_EVENT_CONFIRM;
}

static game_event close_service(game_state *game)
{
    if (!game || game->mode != GAME_MODE_SERVICE)
        return GAME_EVENT_NONE;
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    game->service_object = -1;
    game->service_cursor = 0;
    game->service_owner = game->selected_party;
    game->service_action = PLEB_SERVICE_PRIMARY;
    set_message(game, "Service desk closed. No transaction is pending.");
    return GAME_EVENT_CANCEL;
}

static const char *objective_hint(const game_state *game)
{
    size_t object_index;
    if (!game) return "The objective signal is unavailable.";
    if (game->campaign_program >= 0 ||
        game->milestone_flags != UINT32_C(0) ||
        game->story_stage >= 6)
        return game_campaign_objective(game);
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT; ++object_index) {
        const pleb_object_def *object = &PLEB_OBJECTS[object_index];
        int hint_index;
        if (object->service != PLEB_SERVICE_HINT ||
            object->hint_count < 1)
            continue;
        hint_index =
            game->story_stage <= 0 ? 0 :
            game->story_stage <= 2 ? 1 :
            game->story_stage <= 3 ? 2 :
                                     3;
        if (hint_index >= object->hint_count)
            hint_index = object->hint_count - 1;
        return object->hints[hint_index];
    }
    return "The objective signal is unavailable.";
}

static bool storage_can_add(
    const game_state *game, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    if (!game || !definition ||
        inventory_item_group_owned(item) ||
        item_has_policy(
            definition, PLEB_ITEM_DELIVERY_RESTRICTED))
        return false;
    if (game->storage_inventory[item] > 0)
        return game->storage_inventory[item] <
               PLEB_ITEM_STACK_LIMIT;
    return game_storage_used_slots(game) < PLEB_STORAGE_SLOTS;
}

static bool storage_put_one(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    uint8_t source_age;
    uint8_t source_progress;
    int previous_quantity;
    if (!game || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT ||
        game_inventory_quantity(game, owner, item) < 1 ||
        !storage_can_add(game, item))
        return false;
    source_age = game->item_age[owner][item];
    source_progress = game->repair_progress[owner][item];
    previous_quantity = game->storage_inventory[item];
    if (!inventory_remove(game, owner, item, 1)) return false;
    game->storage_inventory[item]++;
    if (definition->family == PLEB_ITEM_FAMILY_TRANSFORMING)
        game->storage_age[item] =
            previous_quantity > 0 ?
            (uint8_t)minimum_int(
                (int)game->storage_age[item], (int)source_age) :
            source_age;
    if (definition->repair_result >= 0)
        game->storage_repair_progress[item] =
            previous_quantity > 0 ?
            (uint8_t)maximum_int(
                (int)game->storage_repair_progress[item],
                (int)source_progress) :
            source_progress;
    return true;
}

static bool storage_get_one(
    game_state *game, int owner, int item)
{
    const pleb_item_def *definition = pleb_item(item);
    uint8_t stored_age;
    uint8_t stored_progress;
    uint8_t target_age;
    uint8_t target_progress;
    int target_quantity;
    if (!game || !definition ||
        owner < 0 || owner >= PLEB_PARTY_COUNT ||
        game->storage_inventory[item] < 1 ||
        !inventory_can_add(game, owner, item, 1))
        return false;
    stored_age = game->storage_age[item];
    stored_progress = game->storage_repair_progress[item];
    target_age = game->item_age[owner][item];
    target_progress = game->repair_progress[owner][item];
    target_quantity = game->personal_inventory[owner][item];
    if (!inventory_add(game, owner, item, 1)) return false;
    game->storage_inventory[item]--;
    if (definition->family == PLEB_ITEM_FAMILY_TRANSFORMING)
        game->item_age[owner][item] =
            target_quantity > 0 ?
            (uint8_t)minimum_int(
                (int)target_age, (int)stored_age) :
            stored_age;
    if (definition->repair_result >= 0)
        game->repair_progress[owner][item] =
            target_quantity > 0 ?
            (uint8_t)maximum_int(
                (int)target_progress, (int)stored_progress) :
            stored_progress;
    if (game->storage_inventory[item] == 0) {
        game->storage_age[item] = UINT8_C(0);
        game->storage_repair_progress[item] = UINT8_C(0);
    }
    return true;
}

static game_event service_store(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_store_entry *entry;
    const pleb_item_def *item;
    game_state staged;
    game_event equipped;
    int owner;
    if (!object || object->service != PLEB_SERVICE_STORE ||
        object->stock_count < 1)
        return GAME_EVENT_ERROR;
    entry = &object->stock[game->service_cursor];
    item = pleb_item(entry->item);
    owner = game->service_owner;
    if (!item || owner < 0 || owner >= PLEB_PARTY_COUNT)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        pleb_equipment_preview preview;
        if (game_equipment_preview(game, owner, entry->item, &preview))
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // BUY $%d SELL $%d // ATK %+d DEF %+d RES %+d.",
                item->name, entry->buy_price, entry->sell_price,
                preview.attack_after - preview.attack_before,
                preview.defense_after - preview.defense_before,
                preview.resistance_after - preview.resistance_before);
        else
            (void)snprintf(
                game->message, sizeof game->message,
                "%s // BUY $%d SELL $%d // %s",
                item->name, entry->buy_price, entry->sell_price,
                item->description);
        return GAME_EVENT_CONFIRM;
    }
    if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (!item_has_policy(item, PLEB_ITEM_SELLABLE) ||
            game_inventory_quantity(game, owner, entry->item) < 1) {
            set_message(
                game,
                "The store only buys configured, sellable goods actually carried.");
            return GAME_EVENT_ERROR;
        }
        if (game->cash > PLEB_MAX_CASH - entry->sell_price) {
            set_message(game, "Cash is at its cap; the sale is not applied.");
            return GAME_EVENT_ERROR;
        }
        staged = *game;
        if (!inventory_remove(&staged, owner, entry->item, 1))
            return GAME_EVENT_ERROR;
        staged.cash += entry->sell_price;
        staged.event_serial++;
        if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
        *game = staged;
        (void)snprintf(
            game->message, sizeof game->message,
            "Sold %s from %s for the posted $%d refund.",
            item->name, game_custom_party_name(game, owner),
            entry->sell_price);
        return GAME_EVENT_ITEM;
    }
    if (game->service_action != PLEB_SERVICE_PRIMARY &&
        game->service_action != PLEB_SERVICE_TERTIARY)
        return GAME_EVENT_ERROR;
    if (game->cash < entry->buy_price) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s costs $%d; only $%d is carried.",
            item->name, entry->buy_price, game->cash);
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (!inventory_add(&staged, owner, entry->item, 1)) {
        set_message(
            game,
            "Purchase rejected: that personal inventory has four occupied stacks.");
        return GAME_EVENT_ERROR;
    }
    staged.cash -= entry->buy_price;
    if (game->service_action == PLEB_SERVICE_TERTIARY) {
        staged.selected_item = entry->item;
        staged.inventory_owner = owner;
        staged.inventory_target = owner;
        equipped = use_inventory_item(&staged, false);
        if (equipped != GAME_EVENT_EQUIP) {
            set_message(
                game,
                "Equip-now rolled back: eligibility or return-space check failed.");
            return GAME_EVENT_ERROR;
        }
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    if (game->service_action == PLEB_SERVICE_TERTIARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Bought and equipped %s for %s at $%d.",
            item->name, game_custom_party_name(game, owner),
            entry->buy_price);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "Bought %s for $%d; %s carries it.",
            item->name, entry->buy_price,
            game_custom_party_name(game, owner));
    return game->service_action == PLEB_SERVICE_TERTIARY ?
           GAME_EVENT_EQUIP : GAME_EVENT_ITEM;
}

static int service_bank_amount(const game_state *game, bool withdraw)
{
    static const int amounts[] = {10, 50, 100};
    if (!game) return 0;
    if (game->service_cursor >= 3)
        return withdraw ? game->bank_balance : game->cash;
    return amounts[game->service_cursor];
}

static game_event service_bank(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    game_state staged;
    int amount;
    bool withdraw;
    if (!object || object->service != PLEB_SERVICE_BANK)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "BANK // CASH $%d // BALANCE $%d // battle routing %s.",
            game->cash, game->bank_balance,
            game->auto_deposit ? "ON" : "OFF");
        return GAME_EVENT_CONFIRM;
    }
    if (game->service_action == PLEB_SERVICE_TERTIARY) {
        game->auto_deposit = !game->auto_deposit;
        game->event_serial++;
        (void)snprintf(
            game->message, sizeof game->message,
            "Remote battle-income deposit is now %s.",
            game->auto_deposit ? "ON" : "OFF");
        return GAME_EVENT_CONFIRM;
    }
    withdraw = game->service_action == PLEB_SERVICE_SECONDARY;
    if (!withdraw && game->service_action != PLEB_SERVICE_PRIMARY)
        return GAME_EVENT_ERROR;
    amount = service_bank_amount(game, withdraw);
    if (amount < 1) {
        set_message(game, "That account side has nothing to transfer.");
        return GAME_EVENT_ERROR;
    }
    if ((!withdraw &&
         (game->cash < amount ||
          game->bank_balance > PLEB_MAX_CASH - amount)) ||
        (withdraw &&
         (game->bank_balance < amount ||
          game->cash > PLEB_MAX_CASH - amount))) {
        set_message(
            game,
            "Bank transfer rejected: insufficient funds or destination cap.");
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (withdraw) {
        staged.bank_balance -= amount;
        staged.cash += amount;
    } else {
        staged.cash -= amount;
        staged.bank_balance += amount;
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s $%d // CASH $%d // BANK $%d.",
        withdraw ? "WITHDREW" : "DEPOSITED",
        amount, game->cash, game->bank_balance);
    return GAME_EVENT_CONFIRM;
}

static game_event service_storage(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_item_def *item = pleb_item(game->service_cursor);
    game_state staged;
    int owner = game->service_owner;
    if (!object || object->service != PLEB_SERVICE_STORAGE ||
        !item)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s // %s HAS %d // STORAGE %d // %d/%d stacks.",
            item->name, game_custom_party_name(game, owner),
            game_inventory_quantity(game, owner, game->service_cursor),
            game->storage_inventory[game->service_cursor],
            game_storage_used_slots(game), PLEB_STORAGE_SLOTS);
        return GAME_EVENT_CONFIRM;
    }
    staged = *game;
    if (game->service_action == PLEB_SERVICE_PRIMARY) {
        if (!storage_put_one(
                &staged, owner, game->service_cursor)) {
            set_message(
                game,
                "Storage rejected that item: capacity, ownership, or delivery policy.");
            return GAME_EVENT_ERROR;
        }
    } else if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (!storage_get_one(
                &staged, owner, game->service_cursor)) {
            set_message(
                game,
                "Retrieval rejected: nothing stored or no personal slot fits.");
            return GAME_EVENT_ERROR;
        }
    } else {
        set_message(
            game,
            "Storage uses 1 STORE, 2 RETRIEVE, and 4 HELP.");
        return GAME_EVENT_CONFIRM;
    }
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s one %s %s %s.",
        game->service_action == PLEB_SERVICE_PRIMARY ?
        "Stored" : "Retrieved",
        item->name,
        game->service_action == PLEB_SERVICE_PRIMARY ?
        "from" : "for",
        game_custom_party_name(game, owner));
    return GAME_EVENT_ITEM;
}

static bool condition_is_unusual(pleb_condition condition)
{
    const pleb_condition_def *definition =
        pleb_condition_definition(condition);
    return definition &&
           definition->cure == PLEB_CONDITION_CURE_SPECIALIST;
}

static bool member_needs_care(
    const pleb_party_member *member, bool specialist)
{
    if (!member) return false;
    if (specialist)
        return condition_is_unusual(member->condition);
    if (condition_is_unusual(member->condition)) return false;
    return member->hp < member->max_hp ||
           member->target_hp < member->max_hp ||
           member->pp < member->max_pp ||
           condition_is_curable(member->condition);
}

static void apply_member_care(
    pleb_party_member *member, bool specialist)
{
    const pleb_condition_def *condition;
    if (!member) return;
    condition = pleb_condition_definition(member->condition);
    if (specialist) {
        if (condition &&
            condition->cure == PLEB_CONDITION_CURE_SPECIALIST)
            member->condition = PLEB_CONDITION_NONE;
        member->hp = maximum_int(1, member->hp);
        member->target_hp = maximum_int(1, member->target_hp);
    } else {
        member->hp = member->max_hp;
        member->target_hp = member->max_hp;
        member->pp = member->max_pp;
        if (condition &&
            condition->cure == PLEB_CONDITION_CURE_ORDINARY)
            member->condition = PLEB_CONDITION_NONE;
    }
    member->guarding = false;
}

static game_event service_care(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    game_state staged;
    bool specialist;
    bool all;
    int count = 0;
    int index;
    int total;
    if (!object ||
        (object->service != PLEB_SERVICE_CLINIC &&
         object->service != PLEB_SERVICE_SPECIALIST))
        return GAME_EVENT_ERROR;
    specialist = object->service == PLEB_SERVICE_SPECIALIST;
    if (game->service_action == PLEB_SERVICE_HELP ||
        game->service_action == PLEB_SERVICE_TERTIARY) {
        set_message(
            game,
            specialist ?
            "SPECIALIST // STRANGE, DIZZY, REROUTED, CHILLED // 1 one, 2 all." :
            "CLINIC // revives, restores HP/PP, cures ordinary conditions // 1 one, 2 all.");
        return GAME_EVENT_CONFIRM;
    }
    all = game->service_action == PLEB_SERVICE_SECONDARY;
    if (!all && game->service_action != PLEB_SERVICE_PRIMARY)
        return GAME_EVENT_ERROR;
    staged = *game;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if ((staged.joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0) ||
            (!all && index != staged.service_owner) ||
            !member_needs_care(&staged.party[index], specialist))
            continue;
        apply_member_care(&staged.party[index], specialist);
        count++;
    }
    if (count < 1) {
        set_message(
            game,
            specialist ?
            "No selected patient has an unusual condition." :
            condition_is_unusual(
                game->party[game->service_owner].condition) ?
            "That condition requires the lunar specialist." :
            "No selected patient needs ordinary clinic care.");
        return GAME_EVENT_ERROR;
    }
    total = object->service_price * count;
    if (game->cash < total) {
        (void)snprintf(
            game->message, sizeof game->message,
            "Care costs $%d for %d patient%s; only $%d is carried.",
            total, count, count == 1 ? "" : "s", game->cash);
        return GAME_EVENT_ERROR;
    }
    staged.cash -= total;
    staged.checkpoint_area = staged.area;
    staged.checkpoint_x = staged.player_x;
    staged.checkpoint_y = staged.player_y;
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s treated %d patient%s for $%d.",
        specialist ? "Specialist" : "Clinic",
        count, count == 1 ? "" : "s", total);
    return GAME_EVENT_HEAL;
}

static game_event service_remote(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    const pleb_item_def *item = pleb_item(game->service_cursor);
    game_state staged;
    int amount;
    if (!object || object->service != PLEB_SERVICE_CHECKPOINT ||
        !item)
        return GAME_EVENT_ERROR;
    if (game->service_action == PLEB_SERVICE_HELP) {
        (void)snprintf(
            game->message, sizeof game->message,
            "PHONE // %u/%u remote calls used // 1 DEPOSIT, 2 DELIVER $%d, 3 CONTACT.",
            game->remote_service_uses,
            (unsigned int)PLEB_REMOTE_SERVICE_LIMIT,
            object->service_price);
        return GAME_EVENT_CONFIRM;
    }
    if (game->remote_service_uses >=
        PLEB_REMOTE_SERVICE_LIMIT) {
        set_message(
            game,
            "Remote call limit reached. Lodging refreshes the service allowance.");
        return GAME_EVENT_ERROR;
    }
    staged = *game;
    if (game->service_action == PLEB_SERVICE_PRIMARY) {
        amount = minimum_int(
            staged.cash,
            PLEB_MAX_CASH - staged.bank_balance);
        if (amount < 1) {
            set_message(
                game,
                "Remote deposit has no cash or bank capacity to move.");
            return GAME_EVENT_ERROR;
        }
        staged.cash -= amount;
        staged.bank_balance += amount;
    } else if (game->service_action == PLEB_SERVICE_SECONDARY) {
        if (staged.cash < object->service_price ||
            !storage_get_one(
                &staged, staged.service_owner,
                staged.service_cursor)) {
            set_message(
                game,
                "Delivery failed safely: check fee, storage, policy, and personal capacity.");
            return GAME_EVENT_ERROR;
        }
        staged.cash -= object->service_price;
        amount = object->service_price;
    } else if (game->service_action == PLEB_SERVICE_TERTIARY) {
        amount = 0;
    } else {
        return GAME_EVENT_ERROR;
    }
    staged.remote_service_uses++;
    staged.event_serial++;
    if (!game_validate(&staged, NULL, 0u)) return GAME_EVENT_ERROR;
    *game = staged;
    if (game->service_action == PLEB_SERVICE_PRIMARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Remote deposit moved $%d; bank balance is $%d.",
            amount, game->bank_balance);
    else if (game->service_action == PLEB_SERVICE_SECONDARY)
        (void)snprintf(
            game->message, sizeof game->message,
            "Delivered %s to %s for $%d.",
            item->name,
            game_custom_party_name(game, game->service_owner), amount);
    else
        (void)snprintf(
            game->message, sizeof game->message,
            "CONTACT // %s", objective_hint(game));
    return game->service_action == PLEB_SERVICE_SECONDARY ?
           GAME_EVENT_ITEM : GAME_EVENT_CONFIRM;
}

static game_event resolve_service_action(game_state *game)
{
    const pleb_object_def *object = active_service(game);
    if (!object) return GAME_EVENT_ERROR;
    switch (object->service) {
    case PLEB_SERVICE_CHECKPOINT:
        return service_remote(game);
    case PLEB_SERVICE_STORE:
        return service_store(game);
    case PLEB_SERVICE_BANK:
        return service_bank(game);
    case PLEB_SERVICE_STORAGE:
        return service_storage(game);
    case PLEB_SERVICE_CLINIC:
    case PLEB_SERVICE_SPECIALIST:
        return service_care(game);
    case PLEB_SERVICE_HINT:
        (void)snprintf(
            game->message, sizeof game->message,
            "OBJECTIVE // %s", objective_hint(game));
        return GAME_EVENT_DIALOGUE;
    case PLEB_SERVICE_LODGING:
    case PLEB_SERVICE_NONE:
    case PLEB_SERVICE_KIND_COUNT:
        break;
    }
    return GAME_EVENT_ERROR;
}

game_event game_service_select_action(
    game_state *game, pleb_service_action action)
{
    if (!active_service(game) ||
        action < PLEB_SERVICE_PRIMARY ||
        action >= PLEB_SERVICE_ACTION_COUNT)
        return GAME_EVENT_NONE;
    game->service_action = action;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s service action selected. Enter confirms.",
        game_service_action_name(action));
    return GAME_EVENT_CONFIRM;
}

static game_event service_menu_move(
    game_state *game, int dx, int dy)
{
    const pleb_object_def *object = active_service(game);
    int cursor_count;
    if (!object) return GAME_EVENT_NONE;
    if (dx != 0 &&
        (object->service == PLEB_SERVICE_STORE ||
         object->service == PLEB_SERVICE_STORAGE ||
         object->service == PLEB_SERVICE_CLINIC ||
         object->service == PLEB_SERVICE_SPECIALIST ||
         object->service == PLEB_SERVICE_CHECKPOINT)) {
        game->service_owner = next_joined(
            game, game->service_owner, dx > 0 ? 1 : -1);
        game->selected_party = game->service_owner;
    }
    if (object->service == PLEB_SERVICE_STORE)
        cursor_count = object->stock_count;
    else if (object->service == PLEB_SERVICE_BANK)
        cursor_count = 4;
    else if (object->service == PLEB_SERVICE_STORAGE ||
             object->service == PLEB_SERVICE_CHECKPOINT)
        cursor_count = PLEB_INVENTORY_COUNT;
    else
        cursor_count = 1;
    if (dy != 0 && cursor_count > 1) {
        game->service_cursor =
            (game->service_cursor +
             (dy > 0 ? 1 : cursor_count - 1)) %
            cursor_count;
    } else if (dy != 0 &&
               (object->service == PLEB_SERVICE_CLINIC ||
                object->service == PLEB_SERVICE_SPECIALIST)) {
        game->service_owner = next_joined(
            game, game->service_owner, dy > 0 ? 1 : -1);
        game->selected_party = game->service_owner;
    }
    return GAME_EVENT_CONFIRM;
}

static game_event resolve_object(game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    const pleb_item_def *reward;
    bool party_changed = false;
    uint64_t previous_object_flags;
    int bond_gain = 0;
    int previous_story_stage;
    int reward_owner = -1;
    if (!object) return GAME_EVENT_NONE;
    game->mode = GAME_MODE_WORLD;
    game->dialogue_object = -1;
    game->dialogue_line = 0;
    if (object_already_done(game, object)) {
        set_message(game, "That conversation has entered syndication.");
        return GAME_EVENT_DIALOGUE;
    }
    if (object->script == PLEB_SCRIPT_DOOR) {
        const pleb_area_def *area = pleb_area(object->target_area);
        if (!area || !tile_walkable_for_game(
                game, object->target_area,
                object->target_x, object->target_y)) {
            set_message(game, "That door leads to invalid municipal planning.");
            return GAME_EVENT_ERROR;
        }
        if (!transition_party(
                game, object->target_area,
                object->target_x, object->target_y)) {
            set_message(game, "That landing point is not safe.");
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
        if (open_service(game, object_index) == GAME_EVENT_ERROR)
            return GAME_EVENT_ERROR;
        return GAME_EVENT_PHONE;
    }
    if (object->script == PLEB_SCRIPT_REST)
        return use_rest_service(game, object);
    if (object->script == PLEB_SCRIPT_SHOP ||
        object->script == PLEB_SCRIPT_SERVICE)
        return open_service(game, object_index);
    if (object->script == PLEB_SCRIPT_BOSS) {
        return game_begin_group(game, object->encounter_group, object_index);
    }
    reward = pleb_item(object->reward_item);
    if (reward) {
        if (object->join_actor >= 0 &&
            object->join_actor < PLEB_PARTY_COUNT &&
            inventory_can_add(
                game, object->join_actor, object->reward_item, 1))
            reward_owner = object->join_actor;
        else if (object->script == PLEB_SCRIPT_ARC &&
                 object->actor >= 0 &&
                 object->actor < PLEB_PARTY_COUNT &&
                 inventory_can_add(
                     game, object->actor, object->reward_item, 1))
            reward_owner = object->actor;
        else
            reward_owner = inventory_recipient(
                game,
                object->leave_actor == game->selected_party ?
                    first_joined(game) : game->selected_party,
                object->reward_item, 1);
        if (reward_owner < 0) {
            set_message(
                game,
                "The reward needs a free personal inventory slot.");
            return GAME_EVENT_ERROR;
        }
    }
    previous_object_flags = game->object_flags;
    previous_story_stage = game->story_stage;
    if (!apply_story_progress(game, object)) {
        set_message(game, "The story state rejected an invalid transition.");
        return GAME_EVENT_ERROR;
    }
    discover_current_destination(game);
    if (object->join_actor >= 0) {
        if (!game_party_join(game, object->join_actor)) {
            game->object_flags = previous_object_flags;
            game->story_stage = previous_story_stage;
            set_message(game, "The party could not form safely.");
            return GAME_EVENT_ERROR;
        }
        party_changed = true;
    } else if (object->leave_actor >= 0) {
        if (!game_party_leave(game, object->leave_actor)) {
            game->object_flags = previous_object_flags;
            game->story_stage = previous_story_stage;
            set_message(game, "That party member cannot leave right now.");
            return GAME_EVENT_ERROR;
        }
        party_changed = true;
    }
    if (object->reward_cash > 0)
        game->cash = capped_add(game->cash, object->reward_cash,
                                PLEB_MAX_CASH);
    if (reward)
        (void)inventory_add(
            game, reward_owner, object->reward_item, 1);
    if (object->script == PLEB_SCRIPT_ARC && object->actor >= 0 &&
        object->actor < PLEB_PARTY_COUNT) {
        int previous_bond = game->party[object->actor].bond;
        game->party[object->actor].bond = minimum_int(
            10, game->party[object->actor].bond + 2);
        bond_gain =
            game->party[object->actor].bond - previous_bond;
        refresh_member_psi(game, object->actor);
    }
    if (object->script == PLEB_SCRIPT_SURREAL) {
        int actor = object->actor >= 0 ? object->actor : PLEB_ROLE_ODDBALL;
        game->party[actor].condition = PLEB_CONDITION_STRANGE;
        set_message(game, "Reality folds the receipt and puts it in its pocket.");
        return GAME_EVENT_STRANGE;
    }
    if (object->script == PLEB_SCRIPT_ENDING) {
        int milestone = game_campaign_next_milestone(game);
        if (milestone >= 0 && game_campaign_start(game, milestone))
            return GAME_EVENT_DIALOGUE;
        set_message(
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
    else
        set_message(game, "The conversation changes something small but important.");
    return party_changed || object->script == PLEB_SCRIPT_ARC ?
           GAME_EVENT_PARTY : GAME_EVENT_ITEM;
}

static game_event set_selected_formation(game_state *game,
                                         pleb_formation_row row)
{
    int member;
    if (!game || game->mode != GAME_MODE_FORMATION ||
        row < PLEB_FORMATION_FRONT || row >= PLEB_FORMATION_COUNT)
        return GAME_EVENT_NONE;
    member = game->selected_party;
    if (member < 0 || member >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)member)) == 0u)
        return GAME_EVENT_NONE;
    if (game->formation[member] == row) {
        (void)snprintf(game->message, sizeof game->message,
                       "%s remains in %s.",
                       game_custom_party_name(game, member),
                       game_formation_name(row));
        return GAME_EVENT_CONFIRM;
    }
    if (row == PLEB_FORMATION_BACK &&
        game->formation[member] == PLEB_FORMATION_FRONT &&
        joined_front_count(game) <= 1) {
        set_message(game, "At least one joined friend must hold the FRONT.");
        return GAME_EVENT_ERROR;
    }
    game->formation[member] = row;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s moves to %s: %s.",
        game_custom_party_name(game, member), game_formation_name(row),
        row == PLEB_FORMATION_FRONT ?
        "full Bash, three shares of enemy attention" :
        "three-quarter Bash, three-quarter incoming damage");
    return GAME_EVENT_PARTY;
}

static bool travel_is_interrupted(const game_state *game)
{
    size_t index;
    if (!game) return true;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if (definition->area == game->area &&
            field_enemy_active(field) &&
            (field->mode == PLEB_FIELD_NOTICE ||
             field->mode == PLEB_FIELD_CHASE))
            return true;
    }
    return false;
}

static int next_known_destination(
    const game_state *game, int current, int direction)
{
    int offset;
    int count = (int)PLEB_AREA_COUNT;
    if (!game || count <= 0) return -1;
    for (offset = 1; offset <= count; ++offset) {
        int candidate =
            (current + (direction >= 0 ? offset : -offset)) % count;
        if (candidate < 0) candidate += count;
        if (game_destination_known(game, candidate))
            return candidate;
    }
    return -1;
}

game_event game_toggle_movement_mode(game_state *game)
{
    const pleb_movement_mode_def *mount =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_item_def *item;
    if (!game || game->mode != GAME_MODE_WORLD || !mount ||
        mount->kind != PLEB_MOVEMENT_KIND_MOUNT)
        return GAME_EVENT_NONE;
    if (game->movement_mode == PLEB_MOVEMENT_PARCEL_SCOOTER) {
        dismount_party(game);
        set_message(game, "The borrowed Parcel Scooter is parked safely.");
        return GAME_EVENT_CANCEL;
    }
    item = pleb_item(mount->required_item);
    if (!movement_mode_eligible(
            game, PLEB_MOVEMENT_PARCEL_SCOOTER)) {
        if (game->story_stage < mount->required_stage)
            set_message(game, "The Parcel Scooter is not available yet.");
        else if (mount->required_item < 0 ||
                 game_inventory_quantity(
                     game, PLEB_ROLE_KID,
                     mount->required_item) <= 0)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s is required to borrow the Parcel Scooter.",
                item ? item->name : "A valid pass");
        else if (game->area < 0 || game->area >= PLEB_MAX_AREAS ||
                 (mount->area_mask &
                  (UINT64_C(1) <<
                   (unsigned int)game->area)) == UINT64_C(0))
            set_message(
                game, "The Parcel Scooter is only parked on Maple Loop.");
        else
            set_message(
                game,
                "Pip must be steady and ready before borrowing the scooter.");
        return GAME_EVENT_ERROR;
    }
    game->movement_mode = PLEB_MOVEMENT_PARCEL_SCOOTER;
    game->walk_ticks = 0u;
    game->walk_phase = 0u;
    set_message(
        game,
        "Parcel Scooter mounted: each direction checks up to two cells.");
    return GAME_EVENT_CONFIRM;
}

game_event game_toggle_travel(game_state *game)
{
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    const pleb_item_def *item;
    int selected;
    if (!game || !travel || travel->kind != PLEB_MOVEMENT_KIND_TRAVEL)
        return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_TRAVEL) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        set_message(game, "The destination fold closes without moving.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD) return GAME_EVENT_NONE;
    item = pleb_item(travel->required_item);
    if (!movement_mode_eligible(
            game, PLEB_MOVEMENT_MOON_TOKEN_FOLD)) {
        if (game->story_stage < travel->required_stage)
            set_message(game, "The destination fold remains late-game paperwork.");
        else if (travel->required_item < 0 ||
                 game_inventory_quantity(
                     game, PLEB_ROLE_KID,
                     travel->required_item) <= 0)
            (void)snprintf(
                game->message, sizeof game->message,
                "%s is required to fold a destination.",
                item ? item->name : "A lunar token");
        else
            set_message(game, "The destination fold cannot open from here.");
        return GAME_EVENT_ERROR;
    }
    if (travel_is_interrupted(game)) {
        set_message(
            game,
            "An alerted field enemy interrupts the destination signal.");
        return GAME_EVENT_NOTICE;
    }
    discover_current_destination(game);
    selected = game_destination_known(game, game->selected_destination) ?
        game->selected_destination :
        next_known_destination(game, game->area, 1);
    if (selected < 0) {
        set_message(game, "No visited destination answers the fold.");
        return GAME_EVENT_ERROR;
    }
    dismount_party(game);
    game->selected_destination = selected;
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_TRAVEL;
    set_message(
        game,
        "Choose a visited destination. Unknown places stay folded away.");
    return GAME_EVENT_CONFIRM;
}

game_event game_travel_move(game_state *game, int direction)
{
    int next;
    if (!game || game->mode != GAME_MODE_TRAVEL || direction == 0)
        return GAME_EVENT_NONE;
    next = next_known_destination(
        game, game->selected_destination, direction);
    if (next < 0) return GAME_EVENT_ERROR;
    game->selected_destination = next;
    (void)snprintf(
        game->message, sizeof game->message,
        "Destination selected: %s.",
        PLEB_AREAS[next].name);
    return GAME_EVENT_CONFIRM;
}

static game_event confirm_travel(game_state *game)
{
    const pleb_area_def *destination;
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (!game || game->mode != GAME_MODE_TRAVEL || !travel ||
        !game_destination_known(game, game->selected_destination))
        return GAME_EVENT_ERROR;
    if (!movement_mode_eligible(
            game, PLEB_MOVEMENT_MOON_TOKEN_FOLD) ||
        travel_is_interrupted(game)) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        set_message(
            game,
            "The destination signal is interrupted; everyone stays put.");
        return GAME_EVENT_NOTICE;
    }
    destination = pleb_area(game->selected_destination);
    if (!destination) return GAME_EVENT_ERROR;
    if (game->area == game->selected_destination &&
        game->player_x == destination->destination_x &&
        game->player_y == destination->destination_y) {
        set_message(game, "The party is already standing at that destination.");
        return GAME_EVENT_ERROR;
    }
    if (!transition_party(
            game, game->selected_destination,
            destination->destination_x,
            destination->destination_y)) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        set_message(game, "The selected landing point is no longer safe.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_WORLD;
    game->return_mode = GAME_MODE_WORLD;
    (void)snprintf(
        game->message, sizeof game->message,
        "Moon-Token Fold lands the whole party at %s.",
        destination->name);
    return GAME_EVENT_DOOR;
}

game_event game_action(game_state *game)
{
    const pleb_object_def *object;
    int object_index;
    if (!game) return GAME_EVENT_NONE;
    ensure_follower_leader_synced(game);
    if (game->mode == GAME_MODE_ROLE)
        return confirm_role_technique(game);
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_BASH);
    if (game->mode == GAME_MODE_INVENTORY)
        return resolve_inventory_verb(game);
    if (game->mode == GAME_MODE_FORMATION)
        return set_selected_formation(
            game, game->formation[game->selected_party] ==
                  PLEB_FORMATION_FRONT ?
                  PLEB_FORMATION_BACK : PLEB_FORMATION_FRONT);
    if (game->mode == GAME_MODE_TRAVEL)
        return confirm_travel(game);
    if (game->mode == GAME_MODE_SERVICE)
        return resolve_service_action(game);
    if (game->mode == GAME_MODE_POWER)
        return use_field_power(game);
    if (game->mode == GAME_MODE_CINEMATIC) {
        game->cinematic_index = -1;
        game->mode = GAME_MODE_CAMPAIGN;
        return continue_campaign(game);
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
        return continue_campaign(game);
    }
    if (game->mode == GAME_MODE_COMPLETE) {
        const game_cinematic_def *cinematic;
        if (game->cinematic_index + 1 >= GAME_CINEMATIC_COUNT) {
            game->cinematic_index = -1;
            set_message(game, "THE END? The mailboxes have filed an appeal.");
            return GAME_EVENT_CONFIRM;
        }
        game->cinematic_index++;
        cinematic = game_cinematic(game->cinematic_index);
        set_message(game, cinematic ? cinematic->caption :
                    "The recollection has temporarily misplaced its picture.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_DIALOGUE) {
        if (game->campaign_program >= 0 &&
            game->dialogue_object == -1) {
            game->mode = GAME_MODE_CAMPAIGN;
            return continue_campaign(game);
        }
        object = pleb_object(game->dialogue_object);
        if (!object) {
            game->mode = GAME_MODE_WORLD;
            return GAME_EVENT_ERROR;
        }
        game->dialogue_line++;
        if (game->dialogue_line < object->dialogue_count) {
            set_message(game, object->dialogue[game->dialogue_line]);
            return GAME_EVENT_DIALOGUE;
        }
        return resolve_object(game, game->dialogue_object);
    }
    object_index = pleb_object_near(game->area, game->player_x,
                                    game->player_y);
    object = pleb_object(object_index);
    if (!object) {
        set_message(game, "Nobody nearby has useful gossip.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->story_stage < object->required_stage) {
        (void)snprintf(game->message, sizeof game->message,
                       "The plot requests chapter %d before proceeding.",
                       object->required_stage);
        return GAME_EVENT_ERROR;
    }
    if (object->script == PLEB_SCRIPT_ARC &&
        object_already_done(game, object)) {
        const char *callback =
            arc_callback_text(game, object, NULL);
        if (!callback) {
            set_message(game, "That callback misplaced its next line.");
            return GAME_EVENT_ERROR;
        }
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        game->dialogue_object = -1;
        game->dialogue_line = 0;
        dismount_party(game);
        set_message(game, callback);
        return GAME_EVENT_DIALOGUE;
    }
    game->dialogue_object = object_index;
    game->dialogue_line = 0;
    game->return_mode = GAME_MODE_WORLD;
    dismount_party(game);
    game->mode = GAME_MODE_DIALOGUE;
    set_message(game, object->dialogue[0]);
    return GAME_EVENT_DIALOGUE;
}

game_event game_target_next(game_state *game, int direction)
{
    const pleb_psi_def *power;
    int offset;
    int start;
    if (!game || game->mode != GAME_MODE_ENCOUNTER ||
        game->enemy_count <= 0)
        return GAME_EVENT_NONE;
    game->auto_battle = false;
    power = game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_psi(game->selected_psi[game->active_member]) : NULL;
    if (power && (power->target == PLEB_TARGET_ONE_ALLY ||
                  power->target == PLEB_TARGET_SELF)) {
        if (power->target == PLEB_TARGET_SELF) {
            game->selected_party = game->active_member;
        } else {
            start = game->selected_party;
            for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
                int index =
                    (start + direction * offset) % PLEB_PARTY_COUNT;
                if (index < 0) index += PLEB_PARTY_COUNT;
                if ((game->joined_mask &
                     (UINT32_C(1) << (unsigned int)index)) != 0u &&
                    ((power->effect == PLEB_PSI_REVIVE &&
                      game->party[index].hp <= 0) ||
                     (power->effect != PLEB_PSI_REVIVE &&
                      game->party[index].hp > 0))) {
                    game->selected_party = index;
                    break;
                }
            }
        }
        (void)snprintf(game->message, sizeof game->message,
                       "PSI target: %s (%s).",
                       game_custom_party_name(
                           game, game->selected_party),
                       game_target_mode_name(power->target));
        return GAME_EVENT_CONFIRM;
    }
    start = game->target_enemy;
    for (offset = 1; offset <= game->enemy_count; ++offset) {
        int index = (start + direction * offset) % game->enemy_count;
        if (index < 0) index += game->enemy_count;
        if (enemy_active(&game->enemies[index])) {
            game->target_enemy = index;
            update_timing_pattern(game);
            (void)snprintf(game->message, sizeof game->message,
                           "Target: %s.", pleb_enemy(game->enemies[index].kind)->name);
            return GAME_EVENT_CONFIRM;
        }
    }
    return GAME_EVENT_NONE;
}

game_event game_cycle_psi(game_state *game, int direction)
{
    pleb_party_member *member;
    int current;
    int offset;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ENCOUNTER)
        game->auto_battle = false;
    member = &game->party[game->active_member];
    current = game->selected_psi[game->active_member];
    for (offset = 1; offset <= (int)PLEB_PSI_COUNT; ++offset) {
        int index = (current + direction * offset) % (int)PLEB_PSI_COUNT;
        const pleb_psi_def *power;
        if (index < 0) index += (int)PLEB_PSI_COUNT;
        power = pleb_psi(index);
        if (power && power->owner == game->active_member &&
            psi_allows_context(power, PLEB_POWER_BATTLE) &&
            (member->learned_psi &
             (UINT32_C(1) << (unsigned int)index)) != 0u) {
            game->selected_psi[game->active_member] = index;
            select_default_power_target(game, power);
            (void)snprintf(game->message, sizeof game->message,
                           "PSI selected: %s (%s).", power->name,
                           game_target_mode_name(power->target));
            return GAME_EVENT_CONFIRM;
        }
    }
    return GAME_EVENT_NONE;
}

static void set_role_selection_message(game_state *game)
{
    const pleb_role_technique_def *technique;
    const char *state = "READY";
    const char *target = "";
    int index;
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return;
    if (!game_role_technique_unlocked(game, index))
        state = "LOCKED";
    else if (!game_role_technique_usable(game, index))
        state = "ITEM NEEDED";
    if (technique->target == PLEB_TARGET_ONE_ALLY)
        target =
            game_custom_party_name(game, game->selected_party);
    else if (technique->target == PLEB_TARGET_ONE_ENEMY ||
             technique->target == PLEB_TARGET_ENEMY_GROUP) {
        const pleb_enemy_def *enemy =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            pleb_enemy(game->enemies[game->target_enemy].kind) : NULL;
        target = enemy ? enemy->name : "NO TARGET";
    } else {
        target = game_target_mode_name(technique->target);
    }
    (void)snprintf(
        game->message, sizeof game->message,
        "%s T%d // %s // %s -> %.24s.",
        technique->name, technique->tier, state,
        game_target_mode_name(technique->target), target);
}

game_event game_toggle_role(game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_ROLE) {
        game->mode = GAME_MODE_ENCOUNTER;
        game->return_mode = GAME_MODE_WORLD;
        set_message(
            game,
            "Role techniques closed; no turn or item was spent.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_ENCOUNTER ||
        game->transition_ticks > 0 ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT ||
        game->party[game->active_member].hp <= 0)
        return GAME_EVENT_NONE;
    game->auto_battle = false;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member) {
        index = pleb_role_technique_for_member(
            game->active_member, 0);
        game->selected_role_technique[game->active_member] =
            index;
        technique = pleb_role_technique(index);
    }
    if (!technique) return GAME_EVENT_ERROR;
    select_default_role_target(game, technique);
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_ROLE;
    set_role_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

static int next_role_ally(
    const game_state *game, int after, int direction,
    bool allow_unconscious)
{
    int offset;
    if (!game || direction == 0) return -1;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int member =
            (after + (direction > 0 ? offset : -offset)) %
            PLEB_PARTY_COUNT;
        if (member < 0) member += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            (allow_unconscious || game->party[member].hp > 0))
            return member;
    }
    return -1;
}

game_event game_role_move(game_state *game, int dx, int dy)
{
    const pleb_role_technique_def *technique;
    int index;
    if (!game || game->mode != GAME_MODE_ROLE ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return GAME_EVENT_ERROR;
    if (dy != 0) {
        int ordinal =
            (technique->tier - 1 +
             (dy > 0 ? 1 : PLEB_ROLE_TECHNIQUES_PER_MEMBER - 1)) %
            PLEB_ROLE_TECHNIQUES_PER_MEMBER;
        index = pleb_role_technique_for_member(
            game->active_member, ordinal);
        technique = pleb_role_technique(index);
        if (!technique) return GAME_EVENT_ERROR;
        game->selected_role_technique[game->active_member] =
            index;
        select_default_role_target(game, technique);
        set_role_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    if (dx == 0) return GAME_EVENT_NONE;
    if (technique->target == PLEB_TARGET_ONE_ALLY) {
        int ally = next_role_ally(
            game, game->selected_party, dx,
            technique->effect == PLEB_ROLE_EFFECT_LAST_STAND);
        if (ally < 0) return GAME_EVENT_ERROR;
        game->selected_party = ally;
    } else if (technique->target == PLEB_TARGET_ONE_ENEMY ||
               technique->target == PLEB_TARGET_ENEMY_GROUP) {
        int start = game->target_enemy;
        int offset;
        for (offset = 1; offset <= game->enemy_count; ++offset) {
            int enemy =
                (start + (dx > 0 ? offset : -offset)) %
                game->enemy_count;
            if (enemy < 0) enemy += game->enemy_count;
            if (enemy_active(&game->enemies[enemy])) {
                game->target_enemy = enemy;
                update_timing_pattern(game);
                break;
            }
        }
    } else {
        return GAME_EVENT_NONE;
    }
    set_role_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

static game_event confirm_role_technique(game_state *game)
{
    const pleb_role_technique_def *technique;
    int index;
    game_event event;
    if (!game || game->mode != GAME_MODE_ROLE ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    index =
        game->selected_role_technique[game->active_member];
    technique = pleb_role_technique(index);
    if (!technique || technique->owner != game->active_member)
        return GAME_EVENT_ERROR;
    if (!game_role_technique_unlocked(game, index)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s unlocks at L%d B%d CH%d; no turn spent.",
            technique->name, technique->unlock_level,
            technique->unlock_bond, technique->unlock_stage);
        return GAME_EVENT_ERROR;
    }
    if (!game_role_technique_usable(game, index)) {
        const pleb_item_def *item =
            pleb_item(technique->required_item);
        (void)snprintf(
            game->message, sizeof game->message,
            "%s needs %s in %s's inventory; no turn spent.",
            technique->name, item ? item->name : "its gadget",
            game_custom_party_name(game, game->active_member));
        return GAME_EVENT_ERROR;
    }
    if (!role_target_is_legal(game, technique)) {
        set_message(
            game,
            "That role target changed and is no longer legal; no turn spent.");
        return GAME_EVENT_ERROR;
    }
    game->mode = GAME_MODE_ENCOUNTER;
    game->return_mode = GAME_MODE_WORLD;
    event = battle_command(game, PLEB_COMMAND_ROLE, false);
    if (event == GAME_EVENT_ERROR &&
        game->mode == GAME_MODE_ENCOUNTER) {
        game->mode = GAME_MODE_ROLE;
        game->return_mode = GAME_MODE_WORLD;
    }
    return event;
}

static bool member_knows_power(const game_state *game, int member_index,
                               int power_index)
{
    const pleb_psi_def *power = pleb_psi(power_index);
    return game && power &&
           member_index >= 0 && member_index < PLEB_PARTY_COUNT &&
           power_index >= 0 && power_index < 32 &&
           power->owner == member_index &&
           (game->party[member_index].learned_psi &
            (UINT32_C(1) <<
             (unsigned int)power_index)) != UINT32_C(0);
}

static void select_default_power_target(game_state *game,
                                        const pleb_psi_def *power)
{
    int target;
    if (!game || !power) return;
    if (power->effect == PLEB_PSI_REVIVE) {
        target = first_unconscious(game);
        if (target >= 0) game->selected_party = target;
    } else if (power->target == PLEB_TARGET_SELF) {
        game->selected_party = game->active_member;
    } else if (power->target == PLEB_TARGET_ONE_ALLY &&
               (game->selected_party < 0 ||
                game->selected_party >= PLEB_PARTY_COUNT ||
                (game->joined_mask &
                 (UINT32_C(1) <<
                  (unsigned int)game->selected_party)) == UINT32_C(0) ||
                game->party[game->selected_party].hp <= 0)) {
        game->selected_party = game->active_member;
    }
}

static void set_power_selection_message(game_state *game)
{
    const pleb_psi_def *power;
    const char *target = "";
    if (!game || game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return;
    power = pleb_psi(game->selected_psi[game->active_member]);
    if (!power) return;
    if (power->target == PLEB_TARGET_ONE_ALLY)
        target =
            game_custom_party_name(game, game->selected_party);
    else if (power->effect == PLEB_PSI_TRAVEL &&
             game_destination_known(game, game->selected_destination))
        target = PLEB_AREAS[game->selected_destination].name;
    (void)snprintf(
        game->message, sizeof game->message,
        "%s: %s T%d // %d PP // %s%s%s.",
        game_custom_party_name(game, game->active_member),
        game_power_category_name((int)power->category),
        power->tier, power->cost, power->name,
        target[0] != '\0' ? " -> " : "", target);
}

game_event game_toggle_power(game_state *game)
{
    int start;
    int offset;
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_POWER) {
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        set_message(game, "Field powers closed without spending PP.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0)
        return GAME_EVENT_NONE;
    refresh_party_psi(game);
    start =
        game->active_member >= 0 &&
        game->active_member < PLEB_PARTY_COUNT ?
        game->active_member : first_conscious(game);
    for (offset = 0; offset < PLEB_PARTY_COUNT; ++offset) {
        int member = (start + offset) % PLEB_PARTY_COUNT;
        int selected;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) == UINT32_C(0) ||
            game->party[member].hp <= 0)
            continue;
        selected = first_learned_power_for_context(
            game, member, PLEB_POWER_FIELD_USE);
        if (selected < 0) continue;
        game->active_member = member;
        if (!member_knows_power(
                game, member, game->selected_psi[member]) ||
            !psi_allows_context(
                pleb_psi(game->selected_psi[member]),
                PLEB_POWER_FIELD_USE))
            game->selected_psi[member] = selected;
        dismount_party(game);
        discover_current_destination(game);
        game->return_mode = GAME_MODE_WORLD;
        game->mode = GAME_MODE_POWER;
        select_default_power_target(
            game, pleb_psi(game->selected_psi[member]));
        set_power_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    set_message(
        game,
        "Nobody conscious has learned a field or teleport power yet.");
    return GAME_EVENT_ERROR;
}

game_event game_power_cycle_owner(game_state *game, int direction)
{
    int offset;
    int start;
    if (!game || game->mode != GAME_MODE_POWER || direction == 0)
        return GAME_EVENT_NONE;
    start = game->active_member;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int member =
            (start + (direction > 0 ? offset : -offset)) %
            PLEB_PARTY_COUNT;
        int power;
        if (member < 0) member += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) == UINT32_C(0) ||
            game->party[member].hp <= 0)
            continue;
        power = first_learned_power_for_context(
            game, member, PLEB_POWER_FIELD_USE);
        if (power < 0) continue;
        game->active_member = member;
        if (!member_knows_power(
                game, member, game->selected_psi[member]) ||
            !psi_allows_context(
                pleb_psi(game->selected_psi[member]),
                PLEB_POWER_FIELD_USE))
            game->selected_psi[member] = power;
        select_default_power_target(
            game, pleb_psi(game->selected_psi[member]));
        set_power_selection_message(game);
        return GAME_EVENT_CONFIRM;
    }
    set_message(game, "No other conscious field-power user is available.");
    return GAME_EVENT_ERROR;
}

static int next_power_target(const game_state *game, int after,
                             int direction, bool unconscious)
{
    int offset;
    if (!game || direction == 0) return -1;
    for (offset = 1; offset <= PLEB_PARTY_COUNT; ++offset) {
        int member =
            (after + (direction > 0 ? offset : -offset)) %
            PLEB_PARTY_COUNT;
        if (member < 0) member += PLEB_PARTY_COUNT;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            (game->party[member].hp <= 0) == unconscious)
            return member;
    }
    return -1;
}

game_event game_power_move(game_state *game, int dx, int dy)
{
    pleb_party_member *member;
    const pleb_psi_def *power;
    if (!game || game->mode != GAME_MODE_POWER)
        return GAME_EVENT_NONE;
    member = &game->party[game->active_member];
    if (dy != 0) {
        int current = game->selected_psi[game->active_member];
        int offset;
        for (offset = 1; offset <= (int)PLEB_PSI_COUNT; ++offset) {
            int index =
                (current + (dy > 0 ? offset : -offset)) %
                (int)PLEB_PSI_COUNT;
            if (index < 0) index += (int)PLEB_PSI_COUNT;
            power = pleb_psi(index);
            if (power && power->owner == game->active_member &&
                psi_allows_context(power, PLEB_POWER_FIELD_USE) &&
                (member->learned_psi &
                 (UINT32_C(1) <<
                  (unsigned int)index)) != UINT32_C(0)) {
                game->selected_psi[game->active_member] = index;
                select_default_power_target(game, power);
                set_power_selection_message(game);
                return GAME_EVENT_CONFIRM;
            }
        }
        return GAME_EVENT_ERROR;
    }
    power = pleb_psi(game->selected_psi[game->active_member]);
    if (!power || dx == 0) return GAME_EVENT_NONE;
    if (power->effect == PLEB_PSI_TRAVEL) {
        int destination = next_known_destination(
            game, game->selected_destination, dx);
        if (destination < 0) return GAME_EVENT_ERROR;
        game->selected_destination = destination;
    } else if (power->target == PLEB_TARGET_ONE_ALLY) {
        int target = next_power_target(
            game, game->selected_party, dx,
            power->effect == PLEB_PSI_REVIVE);
        if (target < 0) return GAME_EVENT_ERROR;
        game->selected_party = target;
    } else {
        return GAME_EVENT_NONE;
    }
    set_power_selection_message(game);
    return GAME_EVENT_CONFIRM;
}

static game_event use_field_power(game_state *game)
{
    pleb_party_member *actor;
    const pleb_psi_def *power;
    psi_application_result result = {0};
    int actor_index;
    if (!game || game->mode != GAME_MODE_POWER ||
        game->active_member < 0 ||
        game->active_member >= PLEB_PARTY_COUNT)
        return GAME_EVENT_NONE;
    actor_index = game->active_member;
    actor = &game->party[actor_index];
    power = pleb_psi(game->selected_psi[actor_index]);
    if (!power || !member_knows_power(
            game, actor_index, game->selected_psi[actor_index]) ||
        !psi_allows_context(power, PLEB_POWER_FIELD_USE)) {
        set_message(
            game, "That power is not legal in the field; no PP spent.");
        return GAME_EVENT_ERROR;
    }
    if (!member_can_pay_power(actor, power)) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s needs %d PP; no PP spent.", power->name, power->cost);
        return GAME_EVENT_ERROR;
    }
    if (power->target == PLEB_TARGET_ONE_ALLY &&
        (game->selected_party < 0 ||
         game->selected_party >= PLEB_PARTY_COUNT ||
         (game->joined_mask &
          (UINT32_C(1) <<
           (unsigned int)game->selected_party)) == UINT32_C(0) ||
         (game->party[game->selected_party].hp <= 0) !=
             (power->effect == PLEB_PSI_REVIVE))) {
        set_message(
            game, "The selected target is not legal; no PP spent.");
        return GAME_EVENT_ERROR;
    }
    if (power->effect == PLEB_PSI_RECALL ||
        power->effect == PLEB_PSI_TRAVEL) {
        const pleb_area_def *destination;
        int destination_area =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_area : game->selected_destination;
        int destination_x;
        int destination_y;
        if (power->effect == PLEB_PSI_TRAVEL &&
            !game_destination_known(game, destination_area)) {
            set_message(
                game,
                "The selected landing is not known; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        if (travel_is_interrupted(game)) {
            set_message(
                game,
                "An alerted field enemy interrupts the power; no PP spent.");
            return GAME_EVENT_NOTICE;
        }
        destination = pleb_area(destination_area);
        if (!destination) {
            set_message(
                game,
                "The selected landing is unknown; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        destination_x =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_x : destination->destination_x;
        destination_y =
            power->effect == PLEB_PSI_RECALL ?
            game->checkpoint_y : destination->destination_y;
        if (game->area == destination_area &&
            game->player_x == destination_x &&
            game->player_y == destination_y) {
            set_message(
                game,
                "The party is already at that safe landing; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        if (!transition_party(
                game, destination_area, destination_x, destination_y)) {
            set_message(
                game,
                "The selected landing is not safe; no PP spent.");
            return GAME_EVENT_ERROR;
        }
        pay_power_cost(actor, power);
        game->mode = GAME_MODE_WORLD;
        game->return_mode = GAME_MODE_WORLD;
        (void)snprintf(
            game->message, sizeof game->message,
            "%s spends %d PP and lands the whole party at %s.",
            power->name, power->cost, destination->name);
        return GAME_EVENT_DOOR;
    }
    result = apply_psi_detailed(
        game, power, game->selected_party, -1, 0);
    if (result.affected <= 0) {
        (void)snprintf(
            game->message, sizeof game->message,
            "%s has no legal effect here; no PP spent.", power->name);
        return GAME_EVENT_ERROR;
    }
    pay_power_cost(actor, power);
    set_psi_result_message(game, power, actor_index, &result);
    return power->effect == PLEB_PSI_HEAL ||
           power->effect == PLEB_PSI_REVIVE ?
           GAME_EVENT_HEAL : GAME_EVENT_STATUS;
}

game_event game_toggle_inventory(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_INVENTORY) {
        game->mode = game->return_mode;
        set_message(game, "Inventory closed with minimal paperwork.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_WORLD) {
        if (game->selected_party < 0 ||
            game->selected_party >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->selected_party)) == 0u)
            game->selected_party = first_joined(game);
        if (game->selected_party < 0) return GAME_EVENT_ERROR;
        game->inventory_owner = game->selected_party;
        game->inventory_target =
            next_joined(game, game->inventory_owner, 1);
        game->inventory_verb = PLEB_INVENTORY_USE;
        game->return_mode = GAME_MODE_WORLD;
        game->mode = GAME_MODE_INVENTORY;
        set_message(
            game,
            "Inventory: arrows select, 1 USE, 2 GIVE, 3 DROP, 4 HELP.");
        return GAME_EVENT_CONFIRM;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        int offset;
        game->auto_battle = false;
        for (offset = 1; offset <= PLEB_INVENTORY_COUNT; ++offset) {
            int index = (game->selected_item + offset) % PLEB_INVENTORY_COUNT;
            const pleb_item_def *item = pleb_item(index);
            if (item && item->kind == PLEB_ITEM_CONSUMABLE &&
                game_inventory_quantity(
                    game, game->active_member, index) > 0) {
                game->selected_item = index;
                (void)snprintf(game->message, sizeof game->message,
                               "Battle item: %s.", item->name);
                return GAME_EVENT_CONFIRM;
            }
        }
        return GAME_EVENT_ERROR;
    }
    return GAME_EVENT_NONE;
}

game_event game_menu_move(game_state *game, int dx, int dy)
{
    if (!game || game->mode != GAME_MODE_INVENTORY) return GAME_EVENT_NONE;
    if (dx != 0) {
        int direction = dx > 0 ? 1 : -1;
        if (game->inventory_verb == PLEB_INVENTORY_GIVE) {
            game->inventory_target = next_joined(
                game, game->inventory_target, direction);
            if (game->inventory_target == game->inventory_owner)
                game->inventory_target = next_joined(
                    game, game->inventory_target, direction);
        } else {
            game->inventory_owner = next_joined(
                game, game->inventory_owner, direction);
            game->selected_party = game->inventory_owner;
            game->inventory_target = game->inventory_owner;
        }
    }
    if (dy != 0) {
        game->selected_item =
            (game->selected_item +
             (dy > 0 ? 1 : PLEB_INVENTORY_COUNT - 1)) %
            PLEB_INVENTORY_COUNT;
    }
    return GAME_EVENT_CONFIRM;
}

game_event game_inventory_select_verb(
    game_state *game, pleb_inventory_verb verb)
{
    static const char *const names[PLEB_INVENTORY_VERB_COUNT] = {
        "USE", "GIVE", "DROP", "HELP"
    };
    if (!game || game->mode != GAME_MODE_INVENTORY ||
        verb < PLEB_INVENTORY_USE ||
        verb >= PLEB_INVENTORY_VERB_COUNT)
        return GAME_EVENT_NONE;
    game->inventory_verb = verb;
    if (verb == PLEB_INVENTORY_GIVE) {
        if (game->inventory_target == game->inventory_owner ||
            game->inventory_target < 0 ||
            game->inventory_target >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->inventory_target)) == 0u)
            game->inventory_target =
                next_joined(game, game->inventory_owner, 1);
        if (game->inventory_target == game->inventory_owner) {
            set_message(game, "GIVE needs another joined party member.");
            return GAME_EVENT_ERROR;
        }
        (void)snprintf(
            game->message, sizeof game->message,
            "GIVE selected: recipient %s.",
            game_custom_party_name(game, game->inventory_target));
    } else {
        game->inventory_target = game->inventory_owner;
        (void)snprintf(
            game->message, sizeof game->message,
            "%s selected for %s.",
            names[verb],
            game_custom_party_name(game, game->inventory_owner));
    }
    return GAME_EVENT_CONFIRM;
}

game_event game_apply_control(game_state *game, pleb_control control)
{
    int dx = 0;
    int dy = 0;
    if (!game || control < PLEB_CONTROL_LEFT ||
        control >= PLEB_CONTROL_COUNT)
        return GAME_EVENT_NONE;
    switch (control) {
    case PLEB_CONTROL_LEFT: dx = -1; break;
    case PLEB_CONTROL_RIGHT: dx = 1; break;
    case PLEB_CONTROL_UP: dy = -1; break;
    case PLEB_CONTROL_DOWN: dy = 1; break;
    case PLEB_CONTROL_CONFIRM: return game_action(game);
    case PLEB_CONTROL_CANCEL: return game_back(game);
    case PLEB_CONTROL_INVENTORY: return game_toggle_inventory(game);
    case PLEB_CONTROL_USE:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_PRIMARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_USE) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_GIVE:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_SECONDARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_GIVE) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_DROP:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_TERTIARY) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_DROP) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_HELP:
        return game->mode == GAME_MODE_SERVICE ?
            game_service_select_action(
                game, PLEB_SERVICE_HELP) :
            game->mode == GAME_MODE_INVENTORY ?
            game_inventory_select_verb(
                game, PLEB_INVENTORY_HELP) :
            GAME_EVENT_NONE;
    case PLEB_CONTROL_ROLE:
        return game_toggle_role(game);
    case PLEB_CONTROL_COUNT:
        return GAME_EVENT_NONE;
    }
    if (game->mode == GAME_MODE_INVENTORY)
        return game_menu_move(game, dx, dy);
    if (game->mode == GAME_MODE_FORMATION)
        return game_formation_move(game, dx, dy);
    if (game->mode == GAME_MODE_TRAVEL)
        return game_travel_move(game, dy != 0 ? dy : dx);
    if (game->mode == GAME_MODE_SERVICE)
        return service_menu_move(game, dx, dy);
    if (game->mode == GAME_MODE_POWER)
        return game_power_move(game, dx, dy);
    if (game->mode == GAME_MODE_ROLE)
        return game_role_move(game, dx, dy);
    if (game->mode == GAME_MODE_CAMPAIGN) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if (program && game->campaign_pc >= 0 &&
            game->campaign_pc < program->instruction_count &&
            program->instructions[game->campaign_pc].opcode ==
                PLEB_CAMPAIGN_CHOICE && dx != 0) {
            const pleb_campaign_instruction *instruction =
                &program->instructions[game->campaign_pc];
            game->campaign_choice = dx < 0 ? 0 : 1;
            (void)snprintf(
                game->message, sizeof game->message,
                "%c %s     %c %s",
                game->campaign_choice == 0 ? '>' : ' ',
                instruction->text,
                game->campaign_choice == 1 ? '>' : ' ',
                instruction->alternate);
            return GAME_EVENT_CONFIRM;
        }
        return GAME_EVENT_NONE;
    }
    if (game->mode == GAME_MODE_ENCOUNTER) {
        if (dx != 0) return game_target_next(game, dx);
        if (dy != 0) return game_cycle_psi(game, dy);
        return GAME_EVENT_NONE;
    }
    return game_move(game, dx, dy);
}

game_event game_toggle_formation(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_FORMATION) {
        game->mode = game->return_mode;
        set_message(game, "Formation locked in for the next complaint.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode != GAME_MODE_WORLD ||
        game->standard_attack_ticks > 0)
        return GAME_EVENT_NONE;
    if (game->selected_party < 0 ||
        game->selected_party >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)game->selected_party)) == 0u)
        game->selected_party = first_joined(game);
    if (game->selected_party < 0) return GAME_EVENT_ERROR;
    game->return_mode = GAME_MODE_WORLD;
    game->mode = GAME_MODE_FORMATION;
    set_message(game, "UP/DOWN friend, LEFT FRONT, RIGHT BACK, ENTER swaps.");
    return GAME_EVENT_CONFIRM;
}

game_event game_formation_move(game_state *game, int dx, int dy)
{
    if (!game || game->mode != GAME_MODE_FORMATION)
        return GAME_EVENT_NONE;
    if (dy != 0) {
        const pleb_member_def *definition;
        game->selected_party = next_joined(
            game, game->selected_party, dy > 0 ? 1 : -1);
        definition = pleb_member(game->selected_party);
        (void)snprintf(game->message, sizeof game->message,
                       "%s in %s // %s",
                       game_custom_party_name(
                           game, game->selected_party),
                       game_formation_name(
                           game->formation[game->selected_party]),
                       definition ? definition->field_trait :
                       "No field trait.");
        return GAME_EVENT_CONFIRM;
    }
    if (dx != 0)
        return set_selected_formation(
            game, dx < 0 ? PLEB_FORMATION_FRONT : PLEB_FORMATION_BACK);
    return GAME_EVENT_NONE;
}

game_event game_toggle_accessibility(game_state *game, int option)
{
    if (!game) return GAME_EVENT_NONE;
    if (option == 0) {
        game->reduced_motion = !game->reduced_motion;
        set_message(game, game->reduced_motion ?
                    "Reduced motion enabled." : "Reduced motion disabled.");
    } else if (option == 1) {
        game->high_contrast = !game->high_contrast;
        set_message(game, game->high_contrast ?
                    "High contrast enabled." : "High contrast disabled.");
    } else if (option == 2) {
        game->timing_assist = !game->timing_assist;
        set_message(game, game->timing_assist ?
                    "Timing assist enabled." : "Timing assist disabled.");
    } else {
        return GAME_EVENT_NONE;
    }
    return GAME_EVENT_CONFIRM;
}

game_event game_back(game_state *game)
{
    if (!game) return GAME_EVENT_NONE;
    if (game->mode == GAME_MODE_DIALOGUE) {
        if (game->campaign_program >= 0)
            return game_campaign_skip(game);
        game->mode = game->return_mode;
        game->dialogue_object = -1;
        set_message(game, "Conversation paused before it became a podcast.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_INVENTORY)
        return game_toggle_inventory(game);
    if (game->mode == GAME_MODE_FORMATION)
        return game_toggle_formation(game);
    if (game->mode == GAME_MODE_TRAVEL)
        return game_toggle_travel(game);
    if (game->mode == GAME_MODE_SERVICE)
        return close_service(game);
    if (game->mode == GAME_MODE_POWER)
        return game_toggle_power(game);
    if (game->mode == GAME_MODE_ROLE)
        return game_toggle_role(game);
    if (game->mode == GAME_MODE_CAMPAIGN ||
        game->mode == GAME_MODE_CINEMATIC)
        return game_campaign_skip(game);
    if (game->mode == GAME_MODE_COMPLETE && game->cinematic_index >= 0) {
        game->cinematic_index = -1;
        set_message(game, "THE END? The mailboxes have filed an appeal.");
        return GAME_EVENT_CANCEL;
    }
    if (game->mode == GAME_MODE_ENCOUNTER)
        return game_battle_command(game, PLEB_COMMAND_RUN);
    game->quit = true;
    return GAME_EVENT_NONE;
}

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
        (void)close_service(game);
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

static bool equipment_entry_valid(int item_index, pleb_item_kind kind,
                                  int member_index)
{
    const pleb_item_def *item;
    if (item_index == -1) return true;
    item = pleb_item(item_index);
    return item &&
           item->kind == kind &&
            (item->eligible_members &
             (UINT32_C(1) << (unsigned int)member_index)) != 0u;
}

static bool equipment_valid(const pleb_party_member *member,
                            int member_index)
{
    return equipment_entry_valid(
               member->weapon, PLEB_ITEM_WEAPON, member_index) &&
           equipment_entry_valid(
               member->body, PLEB_ITEM_BODY, member_index) &&
           equipment_entry_valid(
               member->head, PLEB_ITEM_HEAD, member_index) &&
           equipment_entry_valid(
               member->charm, PLEB_ITEM_CHARM, member_index);
}

static bool member_defenses_valid(const pleb_party_member *member)
{
    if (!member ||
        member->physical_shield < 0 ||
        member->physical_shield > GAME_MAX_DEFENSE_POWER ||
        member->physical_shield_hits < 0 ||
        member->physical_shield_hits > 8 ||
        member->ability_shield < 0 ||
        member->ability_shield > GAME_MAX_DEFENSE_POWER ||
        member->ability_shield_rounds < 0 ||
        member->ability_shield_rounds > 8 ||
        member->counter_power < 0 ||
        member->counter_power > GAME_MAX_DEFENSE_POWER ||
        member->counter_hits < 0 ||
        member->counter_hits > 8 ||
        member->reflect_hits < 0 ||
        member->reflect_hits > 8)
        return false;
    return (member->physical_shield == 0) ==
               (member->physical_shield_hits == 0) &&
           (member->ability_shield == 0) ==
               (member->ability_shield_rounds == 0) &&
           (member->counter_power == 0) ==
               (member->counter_hits == 0);
}

static bool member_defenses_clear(const pleb_party_member *member)
{
    return member && member->physical_shield == 0 &&
           member->physical_shield_hits == 0 &&
           member->ability_shield == 0 &&
           member->ability_shield_rounds == 0 &&
           member->counter_power == 0 &&
           member->counter_hits == 0 &&
           member->reflect_hits == 0;
}

static bool unused_field_enemy_clear(
    const pleb_field_enemy_state *field)
{
    return field && field->x == 0 && field->y == 0 &&
           field->facing == GAME_PLAYER_DOWN &&
           field->mode == PLEB_FIELD_IDLE &&
           field->wait_steps == 0 && field->respawn_steps == 0;
}

static bool encounter_metadata_valid(const game_state *game)
{
    const pleb_group_def *base_group;
    int expected_kinds[PLEB_ENEMY_SLOTS] = {-1, -1, -1};
    int expected_count;
    int expected_cash;
    int expected_xp;
    int index;
    int actor_count = 0;
    uint32_t valid_field_mask =
        PLEB_FIELD_ENEMY_COUNT >= 32u ?
        UINT32_MAX :
        (UINT32_C(1) << (unsigned int)PLEB_FIELD_ENEMY_COUNT) -
            UINT32_C(1);
    if (!game) return false;
    if (!mode_is_battle(game->mode))
        return game->field_encounter_enemy == -1 &&
               game->field_encounter_mask == UINT32_C(0) &&
               game->encounter_cash_reward == 0 &&
               game->encounter_xp_reward == 0;
    base_group = pleb_group(game->encounter_group);
    if (!base_group || game->encounter_cash_reward < 0 ||
        game->encounter_cash_reward > PLEB_MAX_CASH ||
        game->encounter_xp_reward < 0 ||
        game->encounter_xp_reward > PLEB_MAX_XP ||
        (game->field_encounter_mask & ~valid_field_mask) != UINT32_C(0))
        return false;
    expected_count = base_group->enemy_count;
    expected_cash = base_group->cash;
    expected_xp = base_group->xp;
    for (index = 0; index < expected_count; ++index)
        expected_kinds[index] = base_group->enemies[index];
    if (game->field_encounter_enemy < 0) {
        return game->field_encounter_mask == UINT32_C(0) &&
               game->encounter_cash_reward == expected_cash &&
               game->encounter_xp_reward == expected_xp;
    } else {
        const pleb_field_enemy_def *source =
            pleb_field_enemy(game->field_encounter_enemy);
        uint32_t source_bit =
            UINT32_C(1) <<
            (unsigned int)game->field_encounter_enemy;
        if (!source ||
            !pleb_field_enemy_offers_group(
                game->field_encounter_enemy,
                game->encounter_group) ||
            game->scripted_battle_object >= 0 ||
            (game->field_encounter_mask & source_bit) == UINT32_C(0))
            return false;
        for (index = 0;
             (size_t)index < PLEB_FIELD_ENEMY_COUNT; ++index) {
            const pleb_field_enemy_def *candidate;
            const pleb_group_def *candidate_group = NULL;
            int slot;
            if ((game->field_encounter_mask &
                 (UINT32_C(1) << (unsigned int)index)) == UINT32_C(0))
                continue;
            actor_count++;
            if (game->field_enemies[index].mode !=
                PLEB_FIELD_DESPAWN)
                return false;
            if (index == game->field_encounter_enemy) continue;
            candidate = pleb_field_enemy(index);
            if (!candidate ||
                expected_count >= PLEB_ENEMY_SLOTS ||
                expected_count >= game->enemy_count ||
                !base_group->join_family ||
                !field_join_geometry(
                    game, game->field_encounter_enemy, index))
                return false;
            for (slot = 0; slot < candidate->group_count; ++slot) {
                const pleb_group_def *offered =
                    pleb_group(candidate->groups[slot]);
                if (offered && offered->enemy_count > 0 &&
                    offered->join_family &&
                    strcmp(base_group->join_family,
                           offered->join_family) == 0 &&
                    game->enemies[expected_count].kind ==
                        offered->enemies[0] &&
                    game->encounter_cash_reward ==
                        capped_add(
                            expected_cash,
                            proportional_group_reward(
                                offered->cash,
                                offered->enemy_count),
                            PLEB_MAX_CASH) &&
                    game->encounter_xp_reward ==
                        capped_add(
                            expected_xp,
                            proportional_group_reward(
                                offered->xp,
                                offered->enemy_count),
                            PLEB_MAX_XP)) {
                    candidate_group = offered;
                    break;
                }
            }
            if (!candidate_group) return false;
            expected_kinds[expected_count++] =
                candidate_group->enemies[0];
            expected_cash = capped_add(
                expected_cash,
                proportional_group_reward(
                    candidate_group->cash,
                    candidate_group->enemy_count),
                PLEB_MAX_CASH);
            expected_xp = capped_add(
                expected_xp,
                proportional_group_reward(
                    candidate_group->xp,
                    candidate_group->enemy_count),
                PLEB_MAX_XP);
        }
        if (actor_count < 1 ||
            actor_count > PLEB_FIELD_ENCOUNTER_ACTOR_CAP)
            return false;
    }
    if (game->enemy_count != expected_count ||
        game->encounter_cash_reward != expected_cash ||
        game->encounter_xp_reward != expected_xp)
        return false;
    for (index = 0; index < expected_count; ++index)
        if (game->enemies[index].kind != expected_kinds[index])
            return false;
    return true;
}

bool game_validate(const game_state *game, char *error, size_t error_size)
{
    const char *message = NULL;
    uint32_t order_mask = 0u;
    int group_stack_count = 0;
    int storage_stack_count = 0;
    int index;
    if (!game) message = "state pointer is null";
    if (!message && !pleb_content_validate(NULL, 0u))
        message = "compiled campaign data is invalid";
    if (!message && !pleb_area(game->area)) message = "area is invalid";
    if (!message && !tile_walkable_for_game(
            game, game->area, game->player_x, game->player_y))
        message = "player occupies a blocked tile";
    if (!message && (game->cash < 0 || game->cash > PLEB_MAX_CASH ||
                     game->bank_balance < 0 ||
                     game->bank_balance > PLEB_MAX_CASH ||
                     game->story_stage < 0 ||
                     game->story_stage > 20 || game->joined_mask == 0u ||
                     (game->joined_mask & ~PLEB_PARTY_MASK) != 0u ||
                     (game->role_tutorial_mask &
                      ~PLEB_ROLE_TUTORIAL_ALL) != 0u ||
                     (game->joined_mask & UINT32_C(1)) == 0u))
        message = "campaign progression is invalid";
    if (!message &&
        (!pleb_area(game->checkpoint_area) ||
         !tile_walkable_for_game(
             game, game->checkpoint_area,
             game->checkpoint_x, game->checkpoint_y) ||
         game->remote_service_uses >
             PLEB_REMOTE_SERVICE_LIMIT))
        message = "checkpoint or remote service state is invalid";
    if (!message &&
        (game->movement_mode < PLEB_MOVEMENT_WALK ||
         game->movement_mode > PLEB_MOVEMENT_PARCEL_SCOOTER ||
         (game->known_destinations & ~destination_mask_all()) !=
             UINT32_C(0) ||
         game->known_destinations == UINT32_C(0) ||
         game->selected_destination < 0 ||
         (size_t)game->selected_destination >= PLEB_AREA_COUNT ||
         !game_destination_known(game, game->selected_destination)))
        message = "movement or destination state is invalid";
    if (!message &&
        game->movement_mode != PLEB_MOVEMENT_WALK &&
        !movement_mode_eligible(game, game->movement_mode))
        message = "active movement mode is no longer eligible";
    if (!message && !follower_train_valid(game))
        message = "party follower train is invalid";
    for (index = 0; !message && index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        if ((size_t)index >= PLEB_FIELD_ENEMY_COUNT) {
            if (!unused_field_enemy_clear(field))
                message = "unused field enemy state is not canonical";
            continue;
        }
        {
            const pleb_field_enemy_def *definition =
                &PLEB_FIELD_ENEMIES[index];
            int other;
            if (field->facing < GAME_PLAYER_DOWN ||
                field->facing > GAME_PLAYER_UP ||
                field->mode < PLEB_FIELD_IDLE ||
                field->mode >= PLEB_FIELD_MODE_COUNT ||
                field->wait_steps < 0 || field->wait_steps > 99 ||
                field->respawn_steps < 0 ||
                field->respawn_steps > definition->respawn_steps ||
                !tile_walkable_for_game(
                    game, definition->area, field->x, field->y) ||
                field_distance(
                    field->x, field->y, definition->x, definition->y) >
                    definition->leash_radius ||
                (field->mode == PLEB_FIELD_DESPAWN &&
                 (field->wait_steps != 0 ||
                  field->respawn_steps < 1)) ||
                (field->mode != PLEB_FIELD_DESPAWN &&
                 (field->respawn_steps != 0 ||
                  field_hazard_at(
                      definition->area, field->x, field->y) ||
                  field_cell_reserved(
                      definition->area, field->x, field->y))))
                message = "field enemy state is invalid";
            if (!message && field_enemy_active(field) &&
                follower_at(
                    game, definition->area, field->x, field->y))
                message = "party train overlaps a visible field enemy";
            for (other = 0; !message && other < index; ++other) {
                const pleb_field_enemy_def *other_definition =
                    pleb_field_enemy(other);
                const pleb_field_enemy_state *other_field =
                    &game->field_enemies[other];
                if (other_definition &&
                    field_enemy_active(field) &&
                    field_enemy_active(other_field) &&
                    definition->area == other_definition->area &&
                    field->x == other_field->x &&
                    field->y == other_field->y)
                    message = "visible field enemies overlap";
            }
        }
    }
    if (!message &&
        (game->field_encounter_enemy < -1 ||
         (game->field_encounter_enemy >= 0 &&
          (size_t)game->field_encounter_enemy >=
              PLEB_FIELD_ENEMY_COUNT)))
        message = "field encounter link is invalid";
    if (!message && game->field_encounter_enemy >= 0) {
        const pleb_field_enemy_def *definition =
            pleb_field_enemy(game->field_encounter_enemy);
        if (!mode_is_battle(game->mode) || !definition ||
            game->field_enemies[game->field_encounter_enemy].mode !=
                PLEB_FIELD_DESPAWN ||
            !pleb_field_enemy_offers_group(
                game->field_encounter_enemy,
                game->encounter_group))
            message = "field encounter link is inconsistent";
    }
    if (!message && !mode_is_battle(game->mode) &&
        game->field_encounter_enemy != -1)
        message = "inactive field encounter link was not cleared";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (!stored_party_name_is_valid(game->party_names[index]))
            message = "party name is invalid or noncanonical";
    if (!message && (game->active_member < 0 ||
                     game->active_member >= PLEB_PARTY_COUNT ||
                     game->selected_party < 0 ||
                     game->selected_party >= PLEB_PARTY_COUNT ||
                     game->selected_item < 0 ||
                     game->selected_item >= PLEB_INVENTORY_COUNT ||
                     game->inventory_owner < 0 ||
                     game->inventory_owner >= PLEB_PARTY_COUNT ||
                     game->inventory_target < 0 ||
                     game->inventory_target >= PLEB_PARTY_COUNT ||
                     game->inventory_verb < PLEB_INVENTORY_USE ||
                     game->inventory_verb >=
                         PLEB_INVENTORY_VERB_COUNT))
        message = "party or menu selection is invalid";
    if (!message &&
        ((game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->active_member)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->selected_party)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->inventory_owner)) == 0u ||
         (game->joined_mask &
          (UINT32_C(1) << (unsigned int)game->inventory_target)) == 0u))
        message = "selected party member has not joined";
    for (index = 0; !message && index < PLEB_INVENTORY_COUNT; ++index) {
        int owner;
        const pleb_item_def *definition = pleb_item(index);
        bool group_owned = inventory_item_group_owned(index);
        if (game->group_inventory[index] < 0 ||
            game->group_inventory[index] > PLEB_ITEM_STACK_LIMIT ||
            (!group_owned && game->group_inventory[index] != 0))
            message = "group inventory quantity is invalid";
        if (group_owned && game->group_inventory[index] > 0)
            group_stack_count++;
        for (owner = 0; !message && owner < PLEB_PARTY_COUNT; ++owner)
            if (game->personal_inventory[owner][index] < 0 ||
                game->personal_inventory[owner][index] >
                    PLEB_ITEM_STACK_LIMIT ||
                (group_owned &&
                 game->personal_inventory[owner][index] != 0) ||
                (game->personal_inventory[owner][index] == 0 &&
                 (game->item_age[owner][index] != UINT8_C(0) ||
                  game->repair_progress[owner][index] !=
                      UINT8_C(0))) ||
                (pleb_item(index)->family ==
                     PLEB_ITEM_FAMILY_TRANSFORMING ?
                 game->item_age[owner][index] >
                     (uint8_t)pleb_item(index)->transform_steps :
                 game->item_age[owner][index] != UINT8_C(0)) ||
                (pleb_item(index)->repair_result >= 0 ?
                 game->repair_progress[owner][index] >
                     (uint8_t)pleb_item(index)->repair_threshold :
                 game->repair_progress[owner][index] != UINT8_C(0)))
                message = "personal inventory quantity is invalid";
        if (game->storage_inventory[index] < 0 ||
            game->storage_inventory[index] >
                PLEB_ITEM_STACK_LIMIT ||
            (game->storage_inventory[index] > 0 &&
             (group_owned ||
              item_has_policy(
                  definition,
                  PLEB_ITEM_DELIVERY_RESTRICTED))) ||
            (game->storage_inventory[index] == 0 &&
             (game->storage_age[index] != UINT8_C(0) ||
              game->storage_repair_progress[index] !=
                  UINT8_C(0))) ||
            (definition->family ==
                 PLEB_ITEM_FAMILY_TRANSFORMING ?
             game->storage_age[index] >
                 (uint8_t)definition->transform_steps :
             game->storage_age[index] != UINT8_C(0)) ||
            (definition->repair_result >= 0 ?
             game->storage_repair_progress[index] >
                 (uint8_t)definition->repair_threshold :
             game->storage_repair_progress[index] !=
                 UINT8_C(0)))
            message = "storage inventory state is invalid";
        if (game->storage_inventory[index] > 0)
            storage_stack_count++;
    }
    if (!message &&
        group_stack_count > (int)GAME_V15_GROUP_STACK_SLOTS)
        message = "group inventory exceeds its save slot capacity";
    if (!message && storage_stack_count > PLEB_STORAGE_SLOTS)
        message = "storage inventory exceeds its stack capacity";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (game_inventory_used_slots(game, index) >
            PLEB_PERSONAL_INVENTORY_SLOTS)
            message = "personal inventory exceeds its slot capacity";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index) {
        const pleb_item_def *modifier =
            pleb_item(game->selected_modifier[index]);
        if (game->selected_modifier[index] < -1 ||
            (game->selected_modifier[index] >= 0 &&
             (!modifier ||
              modifier->family != PLEB_ITEM_FAMILY_MODIFIER ||
              game->personal_inventory[index][
                  game->selected_modifier[index]] < 1)))
            message = "armed item modifier is invalid";
    }
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        int required_xp = pleb_xp_for_level(member->level);
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            member->xp < 0 || member->xp > PLEB_MAX_XP ||
            member->bond < 0 || member->bond > 10 ||
            (member->level < PLEB_MAX_LEVEL &&
             (required_xp < 1 || member->xp >= required_xp)) ||
            (member->level == PLEB_MAX_LEVEL && member->xp != 0))
            message = "party progression is invalid";
        else if (member->max_hp != member_max_hp(index, member->level) ||
                 member->max_pp != member_max_pp(index, member->level) ||
                 member->hp < 0 || member->hp > member->max_hp ||
                 member->target_hp < 0 || member->target_hp > member->max_hp ||
                 member->pp < 0 || member->pp > member->max_pp)
            message = "rolling HP or PP is invalid";
        else if (member->condition < PLEB_CONDITION_NONE ||
                 member->condition >= PLEB_CONDITION_COUNT ||
                 game->formation[index] < PLEB_FORMATION_FRONT ||
                 game->formation[index] >= PLEB_FORMATION_COUNT ||
                 !equipment_valid(member, index) ||
                 !member_defenses_valid(member))
            message =
                "party condition, formation, defense, or equipment is invalid";
        else if (game->selected_psi[index] < 0 ||
                 (size_t)game->selected_psi[index] >= PLEB_PSI_COUNT ||
                 PLEB_PSI[game->selected_psi[index]].owner != index ||
                 (member->learned_psi &
                  (UINT32_C(1) <<
                  (unsigned int)game->selected_psi[index])) == 0u)
            message = "selected PSI is invalid";
        else if (game->selected_role_technique[index] < 0 ||
                 (size_t)game->selected_role_technique[index] >=
                     PLEB_ROLE_TECHNIQUE_DATA_COUNT ||
                 PLEB_ROLE_TECHNIQUES[
                     game->selected_role_technique[index]].owner != index)
            message = "selected role technique is invalid";
    }
    if (!message && joined_front_count(game) < 1)
        message = "formation has no joined front member";
    if (!message &&
        (game->battle_log_count < 0 ||
         game->battle_log_count > PLEB_BATTLE_LOG_LINES))
        message = "battle log count is invalid";
    for (index = 0; !message && index < PLEB_BATTLE_LOG_LINES; ++index) {
        bool active = index < game->battle_log_count;
        if ((active &&
             (game->battle_log[index][0] == '\0' ||
              !memchr(game->battle_log[index], '\0',
                      sizeof game->battle_log[index]))) ||
            (!active && game->battle_log[index][0] != '\0'))
            message = "battle log entry is invalid";
    }
    if (!message &&
        ((game->guest.kind == PLEB_GUEST_NONE &&
          (game->guest.active || game->guest.hp != 0 ||
           game->guest.max_hp != 0 || game->guest.assists != 0u)) ||
         (game->guest.kind != PLEB_GUEST_NONE &&
          (game->guest.kind < PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER ||
           game->guest.kind >= PLEB_GUEST_KIND_COUNT ||
           game->guest.max_hp < 1 || game->guest.hp < 0 ||
           game->guest.hp > game->guest.max_hp))))
        message = "temporary guest state is invalid";
    if (!message && !party_conscious(game)) message = "the party is unconscious";
    if (!message && (game->mode < GAME_MODE_WORLD ||
                     game->mode > GAME_MODE_CINEMATIC))
        message = "game mode is invalid";
    if (!message) {
        uint32_t valid_milestones = campaign_milestone_mask_all();
        uint64_t valid_programs =
            (UINT64_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_PROGRAM_COUNT) -
            UINT64_C(1);
        uint64_t valid_flags =
            PLEB_CAMPAIGN_FLAG_COUNT == 64u ?
            UINT64_MAX :
            (UINT64_C(1) <<
             (unsigned int)PLEB_CAMPAIGN_FLAG_COUNT) -
                UINT64_C(1);
        uint32_t valid_cinematics =
            (UINT32_C(1) <<
             (unsigned int)GAME_CINEMATIC_COUNT) -
            UINT32_C(1);
        const pleb_campaign_program_def *program =
            pleb_campaign_program(game->campaign_program);
        if ((game->milestone_flags & ~valid_milestones) != UINT32_C(0) ||
            (game->story_flags & ~valid_flags) != UINT64_C(0) ||
            (game->campaign_seen & ~valid_programs) != UINT64_C(0) ||
            (game->cinematic_flags & ~valid_cinematics) != UINT32_C(0))
            message = "campaign masks contain unknown stable ids";
        for (index = 0;
             !message && index < GAME_CAMPAIGN_VARIABLE_SLOTS;
             ++index)
            if (game->campaign_variables[index] < -PLEB_MAX_CASH ||
                game->campaign_variables[index] > PLEB_MAX_CASH ||
                ((size_t)index >= PLEB_CAMPAIGN_VARIABLE_COUNT &&
                 game->campaign_variables[index] != 0))
                message = "campaign variable state is invalid";
        if (!message &&
            (game->campaign_choice < 0 ||
             game->campaign_choice > 1 ||
             game->campaign_wait_ticks < 0 ||
             game->campaign_wait_ticks > 600 ||
             game->campaign_camera_x < -8 ||
             game->campaign_camera_x > 8 ||
             game->campaign_camera_y < -8 ||
             game->campaign_camera_y > 8 ||
             game->campaign_camera_ticks < 0 ||
             game->campaign_camera_ticks > 600 ||
             game->campaign_effect < PLEB_CAMPAIGN_EFFECT_NONE ||
             game->campaign_effect >= PLEB_CAMPAIGN_EFFECT_COUNT ||
             game->campaign_effect_ticks < 0 ||
             game->campaign_effect_ticks > 600 ||
             (game->campaign_camera_ticks == 0 &&
              (game->campaign_camera_x != 0 ||
               game->campaign_camera_y != 0)) ||
             (game->campaign_effect_ticks == 0 &&
              game->campaign_effect != PLEB_CAMPAIGN_EFFECT_NONE)))
            message = "campaign presentation state is invalid";
        if (!message && game->campaign_program < 0) {
            if (game->campaign_program != -1 ||
                game->campaign_pc != 0 ||
                game->campaign_wait_ticks != 0 ||
                game->mode == GAME_MODE_CAMPAIGN ||
                game->mode == GAME_MODE_CINEMATIC)
                message = "inactive campaign program state is invalid";
        } else if (!message) {
            bool active_mode =
                game->mode == GAME_MODE_DIALOGUE ||
                game->mode == GAME_MODE_CAMPAIGN ||
                game->mode == GAME_MODE_CINEMATIC ||
                game->mode == GAME_MODE_INVENTORY ||
                mode_is_battle(game->mode);
            if (!program || game->campaign_pc < 0 ||
                game->campaign_pc >= program->instruction_count ||
                !active_mode ||
                (game->mode == GAME_MODE_DIALOGUE &&
                 game->dialogue_object != -1) ||
                (game->mode == GAME_MODE_CINEMATIC &&
                 game->cinematic_index < 0) ||
                (game->campaign_wait_ticks > 0 &&
                 game->mode != GAME_MODE_CAMPAIGN))
                message = "active campaign program state is invalid";
            if (!message) {
                const pleb_campaign_instruction *previous =
                    game->campaign_pc > 0 ?
                    &program->instructions[game->campaign_pc - 1] :
                    NULL;
                const pleb_campaign_instruction *current =
                    &program->instructions[game->campaign_pc];
                if ((game->mode == GAME_MODE_DIALOGUE &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_DIALOGUE)) ||
                    (game->mode == GAME_MODE_CINEMATIC &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_CINEMATIC ||
                      previous->a != game->cinematic_index)) ||
                    (game->mode == GAME_MODE_CAMPAIGN &&
                     ((game->campaign_wait_ticks > 0 &&
                       (!previous ||
                        previous->opcode != PLEB_CAMPAIGN_WAIT)) ||
                      (game->campaign_wait_ticks == 0 &&
                       current->opcode != PLEB_CAMPAIGN_CHOICE))) ||
                    (game->mode == GAME_MODE_INVENTORY &&
                     (game->return_mode != GAME_MODE_CAMPAIGN ||
                      current->opcode != PLEB_CAMPAIGN_GIVE_ITEM)) ||
                    (mode_is_battle(game->mode) &&
                     (!previous ||
                      previous->opcode != PLEB_CAMPAIGN_BATTLE ||
                      previous->a != game->encounter_group)))
                    message =
                        "campaign mode does not match its instruction boundary";
            }
        }
    }
    if (!message && game->mode == GAME_MODE_POWER) {
        const pleb_psi_def *power =
            game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_psi(game->selected_psi[game->active_member]) : NULL;
        if (game->return_mode != GAME_MODE_WORLD ||
            !power ||
            !psi_allows_context(power, PLEB_POWER_FIELD_USE) ||
            game->party[game->active_member].hp <= 0)
            message = "field power selection state is invalid";
    }
    if (!message && game->mode == GAME_MODE_ROLE) {
        const pleb_role_technique_def *technique =
            game->active_member >= 0 &&
            game->active_member < PLEB_PARTY_COUNT ?
            pleb_role_technique(
                game->selected_role_technique[
                    game->active_member]) : NULL;
        if (game->return_mode != GAME_MODE_WORLD ||
            game->transition_ticks != 0 ||
            game->auto_battle ||
            game->party[game->active_member].hp <= 0 ||
            !technique ||
            technique->owner != game->active_member)
            message = "role technique selection state is invalid";
    }
    if (!message && game->mode == GAME_MODE_TRAVEL &&
        (game->return_mode != GAME_MODE_WORLD ||
         game->movement_mode != PLEB_MOVEMENT_WALK ||
         !movement_mode_eligible(
             game, PLEB_MOVEMENT_MOON_TOKEN_FOLD) ||
         travel_is_interrupted(game)))
        message = "travel selection state is invalid";
    if (!message) {
        const pleb_object_def *service =
            pleb_object(game->service_object);
        bool active = game->mode == GAME_MODE_SERVICE;
        int cursor_limit = 1;
        if (active && service) {
            if (service->service == PLEB_SERVICE_STORE)
                cursor_limit = service->stock_count;
            else if (service->service == PLEB_SERVICE_BANK)
                cursor_limit = 4;
            else if (service->service == PLEB_SERVICE_STORAGE ||
                     service->service == PLEB_SERVICE_CHECKPOINT)
                cursor_limit = PLEB_INVENTORY_COUNT;
        }
        if ((active &&
             (!service ||
              service->service <= PLEB_SERVICE_NONE ||
              service->service >= PLEB_SERVICE_KIND_COUNT ||
              service->service == PLEB_SERVICE_LODGING ||
              service->area != game->area ||
              game->return_mode != GAME_MODE_WORLD ||
              game->service_cursor < 0 ||
              game->service_cursor >= cursor_limit)) ||
            (!active &&
             (game->service_object != -1 ||
              game->service_cursor != 0 ||
              game->service_action != PLEB_SERVICE_PRIMARY)) ||
            game->service_owner < 0 ||
            game->service_owner >= PLEB_PARTY_COUNT ||
            (game->joined_mask &
             (UINT32_C(1) <<
              (unsigned int)game->service_owner)) == UINT32_C(0) ||
            game->service_action < PLEB_SERVICE_PRIMARY ||
            game->service_action >= PLEB_SERVICE_ACTION_COUNT)
            message = "service menu state is invalid";
    }
    if (!message &&
        (game->last_battle_outcome < PLEB_BATTLE_OUTCOME_NONE ||
         game->last_battle_outcome >= PLEB_BATTLE_OUTCOME_COUNT ||
         game->encounter_advantage < PLEB_ADVANTAGE_NORMAL ||
         game->encounter_advantage >= PLEB_ADVANTAGE_COUNT ||
         game->run_attempts < 0 || game->run_attempts > 99 ||
         game->action_order_count < 0 ||
         game->action_order_count > PLEB_ACTION_SLOTS ||
         game->action_order_cursor < 0 ||
         game->action_order_cursor > game->action_order_count))
        message = "battle sequence metadata is invalid";
    for (index = 0; !message && index < PLEB_ACTION_SLOTS; ++index) {
        int token = game->action_order[index];
        int score = game->action_scores[index];
        if (index < game->action_order_count) {
            uint32_t bit;
            if (token < 0 || token >= PLEB_ACTION_SLOTS || score < 1) {
                message = "battle action token is invalid";
                break;
            }
            bit = UINT32_C(1) << (unsigned int)token;
            if ((order_mask & bit) != 0u)
                message = "battle action order contains a duplicate";
            order_mask |= bit;
            if (index > 0 &&
                (game->action_scores[index - 1] < score ||
                 (game->action_scores[index - 1] == score &&
                  game->action_order[index - 1] > token)))
                message = "battle action order is not stable";
        } else if (token != -1 || score != -1) {
            message = "unused battle action token is not empty";
        }
    }
    if (!message && mode_is_battle(game->mode) &&
        (game->action_order_count < 1 ||
         game->action_order_cursor < 1 ||
         game->action_order[game->action_order_cursor - 1] !=
             game->active_member))
        message = "encounter action cursor is inconsistent";
    if (!message && !mode_is_battle(game->mode) &&
        (game->action_order_count != 0 || game->action_order_cursor != 0 ||
         game->run_attempts != 0 ||
         game->encounter_advantage != PLEB_ADVANTAGE_NORMAL ||
         game->auto_battle))
        message = "inactive battle sequence was not cleared";
    for (index = 0; !message && index < PLEB_PARTY_COUNT; ++index)
        if (!mode_is_battle(game->mode) &&
            !member_defenses_clear(&game->party[index]))
            message = "inactive battle defense was not cleared";
    if (!message && !mode_is_battle(game->mode) &&
        game->battle_log_count != 0)
        message = "inactive battle log was not cleared";
    if (!message &&
        (game->player_facing < GAME_PLAYER_DOWN ||
         game->player_facing > GAME_PLAYER_UP ||
         game->walk_ticks > 12u))
        message = "player movement presentation is invalid";
    if (!message && (game->cinematic_index < -1 ||
                     game->cinematic_index >= GAME_CINEMATIC_COUNT))
        message = "cinematic selection is invalid";
    if (!message && game->cinematic_index >= 0 &&
        !((game->campaign_complete &&
           game->mode == GAME_MODE_COMPLETE) ||
          (game->campaign_program >= 0 &&
           game->mode == GAME_MODE_CINEMATIC)))
        message = "cinematic state is inconsistent";
    if (!message && (game->return_mode < GAME_MODE_WORLD ||
                     game->return_mode > GAME_MODE_CINEMATIC ||
                     game->timing_pattern < PLEB_TIMING_CENTER ||
                     game->timing_pattern > PLEB_TIMING_DOUBLE ||
                     game->timing_grade < 0 ||
                     game->timing_grade > 2 ||
                     game->flash_ticks < 0 ||
                     game->flash_ticks > 7 ||
                     game->transition_ticks < 0 ||
                     game->transition_ticks > 12))
        message = "return mode or timing state is invalid";
    if (!message &&
        (game->standard_attack_ticks < 0 ||
         game->standard_attack_ticks > GAME_STANDARD_ATTACK_TICKS ||
         (game->standard_attack_ticks == 0 &&
          (game->standard_attack_actor != -1 ||
           game->standard_attack_target != -1)) ||
         (game->standard_attack_ticks > 0 &&
          (game->standard_attack_actor < 0 ||
           game->standard_attack_actor >= PLEB_PARTY_COUNT ||
           (game->joined_mask &
            (UINT32_C(1) <<
             (unsigned int)game->standard_attack_actor)) == 0u ||
           !((game->mode == GAME_MODE_WORLD &&
              game->standard_attack_actor == PLEB_ROLE_KID &&
              game->standard_attack_target == -1) ||
             (mode_is_battle(game->mode) &&
              game->standard_attack_target >= 0 &&
              game->standard_attack_target < game->enemy_count))))))
        message = "standard attack presentation is invalid";
    if (!message &&
        (game->enemy_attack_ticks < 0 ||
         game->enemy_attack_ticks > PLEB_ENEMY_ATTACK_TICKS ||
         (game->enemy_attack_ticks == 0 &&
          (game->enemy_attack_actor != -1 ||
           game->enemy_attack_target != -1 ||
           game->enemy_attack_damage != 0)) ||
         (game->enemy_attack_ticks > 0 &&
          (!mode_is_battle(game->mode) ||
           game->enemy_attack_actor < 0 ||
           game->enemy_attack_actor >= game->enemy_count ||
           !((game->enemy_attack_target >= 0 &&
              game->enemy_attack_target < PLEB_PARTY_COUNT &&
              (game->joined_mask &
               (UINT32_C(1) <<
                (unsigned int)game->enemy_attack_target)) != 0u) ||
             (game->enemy_attack_target == -2 &&
              game->guest.active)) ||
           game->enemy_attack_damage < 0))))
        message = "enemy attack presentation is invalid";
    if (!message && game->mode == GAME_MODE_DIALOGUE) {
        const pleb_object_def *dialogue =
            pleb_object(game->dialogue_object);
        if (game->campaign_program >= 0) {
            if (game->dialogue_object != -1 ||
                game->return_mode != GAME_MODE_CAMPAIGN)
                message = "campaign dialogue state is invalid";
        } else if (!dialogue || game->dialogue_line < 0 ||
                   game->dialogue_line >= dialogue->dialogue_count) {
            message = "dialogue state is invalid";
        }
    }
    if (!message && mode_is_battle(game->mode)) {
        if (!pleb_group(game->encounter_group) || game->enemy_count < 1 ||
            game->enemy_count > PLEB_ENEMY_SLOTS || game->target_enemy < 0 ||
            game->target_enemy >= game->enemy_count)
            message = "encounter group is invalid";
        for (index = 0; !message && index < game->enemy_count; ++index) {
            const pleb_enemy_state *enemy = &game->enemies[index];
            if (!pleb_enemy(enemy->kind) || enemy->max_hp < 1 ||
                enemy->hp < 0 || enemy->hp > enemy->max_hp ||
                enemy->mood < 0 || enemy->mood > PLEB_MAX_MOOD ||
                enemy->condition < PLEB_ENEMY_NORMAL ||
                enemy->condition > PLEB_ENEMY_DEFEATED ||
                (enemy->condition == PLEB_ENEMY_DEFEATED &&
                 enemy->hp != 0))
                message = "enemy state is invalid";
        }
    }
    if (!message && !encounter_metadata_valid(game))
        message = "encounter source or reward metadata is invalid";
    if (!message && game->campaign_complete &&
        (game->story_stage < 5 ||
         game->mode != GAME_MODE_COMPLETE ||
         game->milestone_flags != campaign_milestone_mask_all()))
        message = "campaign ended before its final chapter";
    if (!message && !game->campaign_complete &&
        game->mode == GAME_MODE_COMPLETE)
        message = "campaign completion state is inconsistent";
    if (message && error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    else if (!message && error && error_size)
        error[0] = '\0';
    return message == NULL;
}

static void put_u32(uint8_t *bytes, uint32_t value)
{
    bytes[0] = (uint8_t)value;
    bytes[1] = (uint8_t)(value >> 8);
    bytes[2] = (uint8_t)(value >> 16);
    bytes[3] = (uint8_t)(value >> 24);
}

static uint32_t get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
           (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

static void write_field(uint8_t *payload, size_t *offset, uint32_t value)
{
    put_u32(payload + *offset, value);
    *offset += 4u;
}

static void write_int(uint8_t *payload, size_t *offset, int value)
{
    write_field(payload, offset, (uint32_t)value);
}

static void write_byte(uint8_t *payload, size_t *offset, uint8_t value)
{
    payload[*offset] = value;
    *offset += 1u;
}

static bool read_int(const uint8_t *payload, size_t size, size_t *offset,
                     int *value)
{
    uint32_t raw;
    if (*offset > size || size - *offset < 4u) return false;
    raw = get_u32(payload + *offset);
    *offset += 4u;
    if (raw <= (uint32_t)INT_MAX) {
        *value = (int)raw;
        return true;
    }
    if (raw >= UINT32_C(0x80000000)) {
        uint32_t magnitude = UINT32_MAX - raw;
        if (magnitude > (uint32_t)INT_MAX) return false;
        *value = -1 - (int)magnitude;
        return true;
    }
    return false;
}

static bool read_u32(const uint8_t *payload, size_t size, size_t *offset,
                     uint32_t *value)
{
    if (*offset > size || size - *offset < 4u) return false;
    *value = get_u32(payload + *offset);
    *offset += 4u;
    return true;
}

static bool read_bool(const uint8_t *payload, size_t size, size_t *offset,
                      bool *value)
{
    int raw;
    if (!read_int(payload, size, offset, &raw) || (raw != 0 && raw != 1))
        return false;
    *value = raw != 0;
    return true;
}

static bool read_byte(const uint8_t *payload, size_t size, size_t *offset,
                      uint8_t *value)
{
    if (*offset >= size) return false;
    *value = payload[*offset];
    *offset += 1u;
    return true;
}

static bool write_sparse_inventory(
    uint8_t *payload, size_t *offset,
    const int inventory[PLEB_INVENTORY_COUNT], size_t slot_count)
{
    size_t written = 0u;
    int item;
    if (!payload || !offset || !inventory) return false;
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
        int quantity = inventory[item];
        if (quantity <= 0) continue;
        if (written >= slot_count ||
            quantity > PLEB_ITEM_STACK_LIMIT ||
            item + 1 > (int)UINT8_MAX)
            return false;
        write_byte(payload, offset, (uint8_t)(item + 1));
        write_byte(payload, offset, (uint8_t)quantity);
        written++;
    }
    while (written < slot_count) {
        write_byte(payload, offset, UINT8_C(0));
        write_byte(payload, offset, UINT8_C(0));
        written++;
    }
    return true;
}

static bool read_sparse_inventory(
    const uint8_t *payload, size_t size, size_t *offset,
    int inventory[PLEB_INVENTORY_COUNT], size_t slot_count,
    bool group_owned, int item_limit)
{
    bool empty_seen = false;
    int previous_item = -1;
    size_t slot;
    if (!payload || !offset || !inventory) return false;
    (void)memset(
        inventory, 0,
        sizeof(int) * (size_t)PLEB_INVENTORY_COUNT);
    for (slot = 0u; slot < slot_count; ++slot) {
        uint8_t encoded_item;
        uint8_t encoded_count;
        int item;
        if (!read_byte(payload, size, offset, &encoded_item) ||
            !read_byte(payload, size, offset, &encoded_count))
            return false;
        if (encoded_item == UINT8_C(0) ||
            encoded_count == UINT8_C(0)) {
            if (encoded_item != UINT8_C(0) ||
                encoded_count != UINT8_C(0))
                return false;
            empty_seen = true;
            continue;
        }
        item = (int)encoded_item - 1;
        if (empty_seen || item <= previous_item ||
            item < 0 || item >= item_limit ||
            item >= PLEB_INVENTORY_COUNT ||
            encoded_count > PLEB_ITEM_STACK_LIMIT ||
            inventory_item_group_owned(item) != group_owned)
            return false;
        inventory[item] = (int)encoded_count;
        previous_item = item;
    }
    return true;
}

static int equipment_kind_ordinal(int item, pleb_item_kind kind)
{
    int ordinal = 0;
    int candidate;
    for (candidate = 0;
         candidate < PLEB_INVENTORY_COUNT; ++candidate) {
        const pleb_item_def *definition = pleb_item(candidate);
        if (!definition || definition->kind != kind) continue;
        ordinal++;
        if (candidate == item) return ordinal;
    }
    return item == -1 ? 0 : -1;
}

static int equipment_item_from_ordinal(int ordinal, pleb_item_kind kind)
{
    int candidate;
    if (ordinal == 0) return -1;
    for (candidate = 0;
         candidate < PLEB_INVENTORY_COUNT; ++candidate) {
        const pleb_item_def *definition = pleb_item(candidate);
        if (!definition || definition->kind != kind) continue;
        ordinal--;
        if (ordinal == 0) return candidate;
    }
    return -2;
}

size_t game_save_encode(const game_state *game,
                        uint8_t payload[GAME_SAVE_BYTES])
{
    size_t offset = 0u;
    uint16_t encoded_heads = UINT16_C(0);
    uint8_t inventory_state;
    size_t lifecycle_written = 0u;
    size_t storage_written = 0u;
    int owner;
    int index;
    game_mode encoded_mode;
    game_mode encoded_return_mode;
    if (!game || !payload || !game_validate(game, NULL, 0u)) return 0u;
    encoded_mode =
        game->mode == GAME_MODE_POWER ?
        GAME_MODE_WORLD :
        game->mode == GAME_MODE_ROLE ?
        GAME_MODE_ENCOUNTER : game->mode;
    encoded_return_mode =
        game->mode == GAME_MODE_POWER ||
        game->mode == GAME_MODE_ROLE ?
        GAME_MODE_WORLD : game->return_mode;
    (void)memset(payload, 0, GAME_SAVE_BYTES);
    write_field(payload, &offset, GAME_SAVE_MAGIC);
    write_field(payload, &offset, GAME_SAVE_VERSION);
    write_int(payload, &offset, game->area);
    write_int(payload, &offset, game->player_x);
    write_int(payload, &offset, game->player_y);
    write_int(payload, &offset, game->cash);
    write_int(payload, &offset, game->story_stage);
    write_field(payload, &offset, (uint32_t)game->story_flags);
    write_field(payload, &offset, (uint32_t)(game->story_flags >> 32));
    write_field(payload, &offset, (uint32_t)game->object_flags);
    write_field(payload, &offset, (uint32_t)(game->object_flags >> 32));
    write_field(payload, &offset, game->steps);
    write_field(payload, &offset, game->tick);
    write_field(payload, &offset, game->rng);
    write_int(payload, &offset, (int)game->player_facing);
    write_field(payload, &offset, game->walk_ticks);
    write_field(payload, &offset, game->walk_phase);
    write_int(payload, &offset, (int)encoded_mode);
    write_int(payload, &offset, (int)encoded_return_mode);
    write_field(payload, &offset, game->joined_mask);
    write_int(payload, &offset, game->active_member);
    write_int(payload, &offset, game->selected_party);
    write_int(payload, &offset, game->selected_item);
    write_int(payload, &offset, game->enemy_count);
    write_int(payload, &offset, game->target_enemy);
    write_int(payload, &offset, game->encounter_group);
    write_int(payload, &offset, game->battle_round);
    write_int(payload, &offset, (int)game->timing_pattern);
    write_int(payload, &offset, game->transition_ticks);
    write_int(payload, &offset, game->dialogue_object);
    write_int(payload, &offset, game->dialogue_line);
    write_int(payload, &offset, game->cinematic_index);
    write_int(payload, &offset, game->scripted_battle_object);
    write_int(payload, &offset, game->timing_grade);
    write_int(payload, &offset, game->flash_ticks);
    write_int(payload, &offset, game->standard_attack_ticks);
    write_int(payload, &offset, game->standard_attack_actor);
    write_int(payload, &offset, game->standard_attack_target);
    write_field(payload, &offset, game->event_serial);
    write_int(payload, &offset, game->reduced_motion ? 1 : 0);
    write_int(payload, &offset, game->high_contrast ? 1 : 0);
    write_int(payload, &offset, game->timing_assist ? 1 : 0);
    write_int(payload, &offset, game->campaign_complete ? 1 : 0);
    write_int(payload, &offset, (int)game->guest.kind);
    write_int(payload, &offset, game->guest.hp);
    write_int(payload, &offset, game->guest.max_hp);
    write_field(payload, &offset, game->guest.assists);
    write_int(payload, &offset, game->guest.active ? 1 : 0);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        write_int(payload, &offset, member->hp);
        write_int(payload, &offset, member->target_hp);
        write_int(payload, &offset, member->pp);
        write_int(payload, &offset, member->level);
        write_int(payload, &offset, member->xp);
        write_int(payload, &offset, (int)member->condition);
        write_int(payload, &offset, member->guarding ? 1 : 0);
        write_field(payload, &offset, member->learned_psi);
        write_int(payload, &offset, member->weapon);
        write_int(payload, &offset, member->body);
        write_int(payload, &offset, member->charm);
        write_int(payload, &offset, member->bond);
        write_int(payload, &offset, game->selected_psi[index]);
    }
    if (!write_sparse_inventory(
            payload, &offset, game->group_inventory,
            GAME_V15_GROUP_STACK_SLOTS))
        return 0u;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        const pleb_enemy_state *enemy = &game->enemies[index];
        write_int(payload, &offset, enemy->kind);
        write_int(payload, &offset, enemy->hp);
        write_int(payload, &offset, enemy->max_hp);
        write_int(payload, &offset, enemy->mood);
        write_int(payload, &offset, (int)enemy->condition);
    }
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        write_int(payload, &offset, game->action_order[index]);
    write_int(payload, &offset, game->action_order_count);
    write_int(payload, &offset, game->action_order_cursor);
    write_int(payload, &offset, game->run_attempts);
    write_int(payload, &offset, (int)game->last_battle_outcome);
    for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
        write_int(payload, &offset, game->action_scores[index]);
    write_int(payload, &offset, (int)game->encounter_advantage);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        write_int(payload, &offset, (int)game->formation[index]);
    write_int(payload, &offset, game->auto_battle ? 1 : 0);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        write_int(payload, &offset, member->physical_shield);
        write_int(payload, &offset, member->physical_shield_hits);
        write_int(payload, &offset, member->ability_shield);
        write_int(payload, &offset, member->ability_shield_rounds);
        write_int(payload, &offset, member->counter_power);
        write_int(payload, &offset, member->counter_hits);
        write_int(payload, &offset, member->reflect_hits);
    }
    write_field(payload, &offset, game->role_tutorial_mask);
    for (index = 0;
         (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        write_int(payload, &offset, field->x);
        write_int(payload, &offset, field->y);
        write_int(payload, &offset, (int)field->facing);
        write_int(payload, &offset, (int)field->mode);
        write_int(payload, &offset, field->wait_steps);
        write_int(payload, &offset, field->respawn_steps);
    }
    write_int(payload, &offset, game->field_encounter_enemy);
    write_field(payload, &offset, game->field_encounter_mask);
    write_int(payload, &offset, game->encounter_cash_reward);
    write_int(payload, &offset, game->encounter_xp_reward);
    for (index = 0; index < PLEB_FOLLOWER_SLOTS; ++index) {
        const pleb_follower_state *follower = &game->followers[index];
        write_int(payload, &offset, follower->x);
        write_int(payload, &offset, follower->y);
        write_int(payload, &offset, (int)follower->facing);
    }
    write_int(payload, &offset, (int)game->movement_mode);
    write_field(payload, &offset, game->known_destinations);
    write_int(payload, &offset, game->selected_destination);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if (!write_sparse_inventory(
                payload, &offset, game->personal_inventory[owner],
                PLEB_PERSONAL_INVENTORY_SLOTS))
            return 0u;
    inventory_state =
        (uint8_t)game->inventory_owner |
        (uint8_t)((unsigned int)game->inventory_target << 2) |
        (uint8_t)((unsigned int)game->inventory_verb << 4);
    write_byte(payload, &offset, inventory_state);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        int ordinal = equipment_kind_ordinal(
            game->party[owner].head, PLEB_ITEM_HEAD);
        if (ordinal < 0 || ordinal > 15) return 0u;
        encoded_heads |=
            (uint16_t)((uint16_t)(unsigned int)ordinal <<
                       (unsigned int)(owner * 4));
    }
    write_byte(payload, &offset, (uint8_t)encoded_heads);
    write_byte(payload, &offset, (uint8_t)(encoded_heads >> 8));
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        int modifier = game->selected_modifier[owner];
        write_byte(
            payload, &offset,
            modifier < 0 ? UINT8_C(0) : (uint8_t)(modifier + 1));
    }
    write_field(payload, &offset, game->rest_count);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
            uint8_t age = game->item_age[owner][index];
            uint8_t progress = game->repair_progress[owner][index];
            if (age == UINT8_C(0) && progress == UINT8_C(0))
                continue;
            if (lifecycle_written >= GAME_V16_LIFECYCLE_SLOTS)
                return 0u;
            write_byte(payload, &offset, (uint8_t)(owner + 1));
            write_byte(payload, &offset, (uint8_t)(index + 1));
            write_byte(payload, &offset, age);
            write_byte(payload, &offset, progress);
            lifecycle_written++;
        }
    }
    while (lifecycle_written < GAME_V16_LIFECYCLE_SLOTS) {
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        lifecycle_written++;
    }
    write_int(payload, &offset, game->bank_balance);
    write_int(payload, &offset, game->checkpoint_area);
    write_int(payload, &offset, game->checkpoint_x);
    write_int(payload, &offset, game->checkpoint_y);
    write_field(payload, &offset, game->defeat_count);
    write_field(payload, &offset, game->remote_service_uses);
    write_int(payload, &offset, game->auto_deposit ? 1 : 0);
    write_int(payload, &offset, game->service_object);
    write_int(payload, &offset, game->service_cursor);
    write_int(payload, &offset, game->service_owner);
    write_int(payload, &offset, (int)game->service_action);
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        if (game->storage_inventory[index] < 1) continue;
        if (storage_written >= PLEB_STORAGE_SLOTS) return 0u;
        write_byte(payload, &offset, (uint8_t)(index + 1));
        write_byte(
            payload, &offset,
            (uint8_t)game->storage_inventory[index]);
        write_byte(payload, &offset, game->storage_age[index]);
        write_byte(
            payload, &offset,
            game->storage_repair_progress[index]);
        storage_written++;
    }
    while (storage_written < PLEB_STORAGE_SLOTS) {
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        write_byte(payload, &offset, UINT8_C(0));
        storage_written++;
    }
    write_field(payload, &offset, game->milestone_flags);
    for (index = 0; index < GAME_CAMPAIGN_VARIABLE_SLOTS; ++index)
        write_int(
            payload, &offset, (int)game->campaign_variables[index]);
    write_field(payload, &offset, (uint32_t)game->campaign_seen);
    write_field(
        payload, &offset, (uint32_t)(game->campaign_seen >> 32));
    write_field(payload, &offset, game->cinematic_flags);
    write_int(payload, &offset, game->campaign_program);
    write_int(payload, &offset, game->campaign_pc);
    write_int(payload, &offset, game->campaign_wait_ticks);
    write_int(payload, &offset, game->campaign_choice);
    write_int(payload, &offset, game->campaign_camera_x);
    write_int(payload, &offset, game->campaign_camera_y);
    write_int(payload, &offset, game->campaign_camera_ticks);
    write_int(payload, &offset, game->campaign_effect);
    write_int(payload, &offset, game->campaign_effect_ticks);
    for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
         index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        write_int(payload, &offset, field->x);
        write_int(payload, &offset, field->y);
        write_int(payload, &offset, (int)field->facing);
        write_int(payload, &offset, (int)field->mode);
        write_int(payload, &offset, field->wait_steps);
        write_int(payload, &offset, field->respawn_steps);
    }
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        for (index = 0; index < PLEB_PARTY_NAME_BYTES; ++index)
            write_byte(
                payload, &offset,
                (uint8_t)(unsigned char)game->party_names[owner][index]);
    return offset == GAME_V20_USED_BYTES ? GAME_SAVE_BYTES : 0u;
}

static void apply_v4_migration_defaults(game_state *restored)
{
    pleb_party_member *beryl;
    int total_level;
    int level;
    if (!restored ||
        (restored->story_stage < 1 &&
         (restored->object_flags & UINT64_C(1)) == 0u))
        return;
    total_level = restored->party[0].level +
                  restored->party[1].level +
                  restored->party[2].level;
    level = clamp_int((total_level + 1) / GAME_V3_PARTY_COUNT,
                      1, PLEB_MAX_LEVEL);
    beryl = &restored->party[PLEB_ROLE_INVENTOR];
    beryl->level = level;
    beryl->xp = 0;
    beryl->max_hp = member_max_hp(PLEB_ROLE_INVENTOR, level);
    beryl->max_pp = member_max_pp(PLEB_ROLE_INVENTOR, level);
    beryl->hp = beryl->max_hp;
    beryl->target_hp = beryl->max_hp;
    beryl->pp = beryl->max_pp;
    beryl->bond = minimum_int(3, restored->story_stage / 2);
    beryl->condition = PLEB_CONDITION_NONE;
    beryl->guarding = false;
    beryl->weapon = -1;
    beryl->body = -1;
    beryl->head = -1;
    beryl->charm = -1;
    restored->joined_mask |=
        UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR;
    refresh_member_psi(restored, PLEB_ROLE_INVENTOR);
}

static void migrate_encounter_reward_defaults(game_state *restored)
{
    const pleb_group_def *group;
    if (!restored || restored->mode != GAME_MODE_ENCOUNTER) return;
    group = pleb_group(restored->encounter_group);
    if (!group) return;
    restored->encounter_cash_reward = group->cash;
    restored->encounter_xp_reward = group->xp;
}

static void migrate_movement_defaults(game_state *restored)
{
    const pleb_area_def *current;
    int destination = 0;
    size_t index;
    if (!restored) return;
    restored->movement_mode = PLEB_MOVEMENT_WALK;
    restored->known_destinations = UINT32_C(0);
    for (index = 0u; index < PLEB_AREA_COUNT && index < 32u; ++index)
        if (PLEB_AREAS[index].fast_travel &&
            PLEB_AREAS[index].destination_unlock_stage <=
            restored->story_stage)
            restored->known_destinations |=
                UINT32_C(1) << (unsigned int)index;
    current = pleb_area(restored->area);
    if (current) destination = current->region;
    if (destination >= 0 && destination < 32 &&
        (size_t)destination < PLEB_AREA_COUNT &&
        PLEB_AREAS[destination].fast_travel)
        restored->known_destinations |=
            UINT32_C(1) << (unsigned int)destination;
    restored->selected_destination = destination;
}

static void migrate_campaign_defaults(game_state *restored)
{
    if (!restored) return;
    restored->story_flags = UINT64_C(0);
    restored->milestone_flags = restored->campaign_complete ?
        campaign_milestone_mask_all() : UINT32_C(0);
    (void)memset(
        restored->campaign_variables, 0,
        sizeof restored->campaign_variables);
    restored->campaign_seen = UINT64_C(0);
    restored->cinematic_flags = UINT32_C(0);
    restored->campaign_program = -1;
    restored->campaign_pc = 0;
    restored->campaign_wait_ticks = 0;
    restored->campaign_choice = 0;
    restored->campaign_camera_x = 0;
    restored->campaign_camera_y = 0;
    restored->campaign_camera_ticks = 0;
    restored->campaign_effect = PLEB_CAMPAIGN_EFFECT_NONE;
    restored->campaign_effect_ticks = 0;
}

static bool migrate_legacy_inventory(
    game_state *restored,
    const int legacy_inventory[PLEB_INVENTORY_COUNT])
{
    int item;
    if (!restored || !legacy_inventory) return false;
    (void)memset(
        restored->personal_inventory, 0,
        sizeof restored->personal_inventory);
    (void)memset(
        restored->group_inventory, 0,
        sizeof restored->group_inventory);
    for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
        int owner;
        int quantity = legacy_inventory[item];
        if (quantity < 0 || quantity > PLEB_ITEM_STACK_LIMIT)
            return false;
        if (quantity == 0) continue;
        if (inventory_item_group_owned(item)) {
            restored->group_inventory[item] = quantity;
            continue;
        }
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
            if (inventory_can_add(restored, owner, item, quantity))
                break;
        if (owner >= PLEB_PARTY_COUNT ||
            !inventory_add(restored, owner, item, quantity))
            return false;
    }
    restored->inventory_owner =
        restored->selected_party >= 0 &&
        restored->selected_party < PLEB_PARTY_COUNT &&
        (restored->joined_mask &
         (UINT32_C(1) <<
          (unsigned int)restored->selected_party)) != 0u ?
        restored->selected_party : first_joined(restored);
    if (restored->inventory_owner < 0) return false;
    restored->inventory_target =
        next_joined(restored, restored->inventory_owner, 1);
    restored->inventory_verb = PLEB_INVENTORY_USE;
    return true;
}

static bool decode_legacy(game_state *game, const uint8_t *payload,
                          size_t payload_size)
{
    game_state restored;
    int hp;
    int pp;
    if (payload_size != GAME_LEGACY_BYTES ||
        get_u32(payload) != GAME_LEGACY_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(1) ||
        get_u32(payload + 8u) > (uint32_t)INT_MAX ||
        get_u32(payload + 12u) > (uint32_t)INT_MAX ||
        get_u32(payload + 16u) > (uint32_t)INT_MAX ||
        get_u32(payload + 20u) > (uint32_t)INT_MAX ||
        get_u32(payload + 24u) > (uint32_t)INT_MAX ||
        get_u32(payload + 28u) > (uint32_t)INT_MAX)
        return false;
    game_init(&restored);
    restored.player_x = (int)get_u32(payload + 8u);
    restored.player_y = (int)get_u32(payload + 12u);
    hp = (int)get_u32(payload + 16u);
    pp = (int)get_u32(payload + 20u);
    restored.party[0].hp = minimum_int(hp, restored.party[0].max_hp);
    restored.party[0].target_hp = restored.party[0].hp;
    restored.party[0].pp = minimum_int(pp, restored.party[0].max_pp);
    restored.cash = (int)get_u32(payload + 24u);
    restored.story_stage = (int)get_u32(payload + 28u);
    restored.steps = get_u32(payload + 32u);
    restored.rng = get_u32(payload + 36u);
    apply_v4_migration_defaults(&restored);
    migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    defer_legacy_field_spawn_conflicts(&restored);
    set_message(&restored, "Version-1 save migrated into campaign version 20.");
    if (!game_validate(&restored, NULL, 0u)) return false;
    *game = restored;
    return true;
}

static bool decode_v2(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    game_state restored;
    size_t offset = 8u;
    int old_mode;
    int old_active;
    int old_snacks;
    int enemy_hp;
    int enemy_max_hp;
    int enemy_mood;
    int enemy_kind;
    int battle_round;
    int ignored_flash;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int index;
    if (payload_size != GAME_V2_BYTES || get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != UINT32_C(2))
        return false;
    game_init(&restored);
    if (!read_int(payload, payload_size, &offset, &restored.player_x) ||
        !read_int(payload, payload_size, &offset, &restored.player_y) ||
        !read_int(payload, payload_size, &offset, &restored.cash) ||
        !read_int(payload, payload_size, &offset, &restored.story_stage))
        return false;
    restored.object_flags = get_u32(payload + offset); offset += 4u;
    restored.steps = get_u32(payload + offset); offset += 4u;
    restored.tick = get_u32(payload + offset); offset += 4u;
    restored.rng = get_u32(payload + offset); offset += 4u;
    if (!read_int(payload, payload_size, &offset, &old_mode) ||
        !read_int(payload, payload_size, &offset, &old_active) ||
        !read_int(payload, payload_size, &offset, &old_snacks) ||
        !read_int(payload, payload_size, &offset, &enemy_hp) ||
        !read_int(payload, payload_size, &offset, &enemy_max_hp) ||
        !read_int(payload, payload_size, &offset, &enemy_mood) ||
        !read_int(payload, payload_size, &offset, &enemy_kind) ||
        !read_int(payload, payload_size, &offset, &battle_round) ||
        !read_int(payload, payload_size, &offset, &ignored_flash))
        return false;
    restored.active_member =
        clamp_int(old_active, 0, GAME_V2_PARTY_COUNT - 1);
    restored.selected_party = restored.active_member;
    legacy_inventory[0] =
        clamp_int(old_snacks, 0, PLEB_ITEM_STACK_LIMIT);
    for (index = 0; index < GAME_V2_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!read_int(payload, payload_size, &offset, &member->hp) ||
            !read_int(payload, payload_size, &offset, &member->target_hp) ||
            !read_int(payload, payload_size, &offset, &member->pp) ||
            !read_int(payload, payload_size, &offset, &member->level) ||
            !read_int(payload, payload_size, &offset, &member->xp) ||
            !read_int(payload, payload_size, &offset, &condition) ||
            !read_int(payload, payload_size, &offset, &guarding))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            guarding < 0 || guarding > 1)
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = member_max_hp(index, member->level);
        member->max_pp = member_max_pp(index, member->level);
        member->condition = condition == 1 ? PLEB_CONDITION_BLUE :
                            condition == 2 ? PLEB_CONDITION_STRANGE :
                                             PLEB_CONDITION_NONE;
        member->guarding = guarding != 0;
        refresh_member_psi(&restored, index);
    }
    if (old_mode == 1 && enemy_hp > 0 && enemy_max_hp >= enemy_hp) {
        restored.mode = GAME_MODE_ENCOUNTER;
        restored.encounter_group = 0;
        restored.enemy_count = 1;
        restored.target_enemy = 0;
        restored.enemies[0].kind = clamp_int(enemy_kind, 0, 2);
        restored.enemies[0].hp = enemy_hp;
        restored.enemies[0].max_hp = enemy_max_hp;
        restored.enemies[0].mood = clamp_int(enemy_mood, 1, PLEB_MAX_MOOD);
        restored.enemies[0].condition = PLEB_ENEMY_NORMAL;
        restored.battle_round = maximum_int(1, battle_round);
        update_timing_pattern(&restored);
    }
    restored.flash_ticks = 0;
    apply_v4_migration_defaults(&restored);
    migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    if (!migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    defer_legacy_field_spawn_conflicts(&restored);
    set_message(&restored, "Version-2 party save migrated to campaign version 20.");
    if (restored.mode == GAME_MODE_ENCOUNTER)
        push_battle_log(&restored);
    if (offset != GAME_V2_BYTES || !game_validate(&restored, NULL, 0u))
        return false;
    *game = restored;
    return true;
}

static bool decode_v3(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    game_state restored;
    size_t offset = 8u;
    uint32_t low;
    uint32_t high;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int value;
    int index;
    size_t padding;
    if (!game || !payload) return false;
    if (payload_size != GAME_V3_BYTES ||
        get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != GAME_V3_VERSION)
        return false;
    game_init(&restored);
    if (!read_int(payload, payload_size, &offset, &restored.area) ||
        !read_int(payload, payload_size, &offset, &restored.player_x) ||
        !read_int(payload, payload_size, &offset, &restored.player_y) ||
        !read_int(payload, payload_size, &offset, &restored.cash) ||
        !read_int(payload, payload_size, &offset, &restored.story_stage) ||
        !read_u32(payload, payload_size, &offset, &low) ||
        !read_u32(payload, payload_size, &offset, &high))
        return false;
    restored.story_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!read_u32(payload, payload_size, &offset, &low) ||
        !read_u32(payload, payload_size, &offset, &high) ||
        !read_u32(payload, payload_size, &offset, &restored.steps) ||
        !read_u32(payload, payload_size, &offset, &restored.tick) ||
        !read_u32(payload, payload_size, &offset, &restored.rng))
        return false;
    restored.object_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!read_int(payload, payload_size, &offset, &value)) return false;
    restored.mode = (game_mode)value;
    if (!read_int(payload, payload_size, &offset, &value)) return false;
    restored.return_mode = (game_mode)value;
    if (restored.mode < GAME_MODE_WORLD ||
        restored.mode > GAME_MODE_COMPLETE ||
        restored.return_mode < GAME_MODE_WORLD ||
        restored.return_mode > GAME_MODE_COMPLETE)
        return false;
    if (!read_u32(payload, payload_size, &offset, &restored.joined_mask) ||
        !read_int(payload, payload_size, &offset, &restored.active_member) ||
        !read_int(payload, payload_size, &offset, &restored.selected_party) ||
        !read_int(payload, payload_size, &offset, &restored.selected_item) ||
        !read_int(payload, payload_size, &offset, &restored.enemy_count) ||
        !read_int(payload, payload_size, &offset, &restored.target_enemy) ||
        !read_int(payload, payload_size, &offset, &restored.encounter_group) ||
        !read_int(payload, payload_size, &offset, &restored.battle_round) ||
        !read_int(payload, payload_size, &offset, &value))
        return false;
    restored.timing_pattern = (pleb_timing_pattern)value;
    if (!read_int(payload, payload_size, &offset, &restored.transition_ticks) ||
        !read_int(payload, payload_size, &offset, &restored.dialogue_object) ||
        !read_int(payload, payload_size, &offset, &restored.dialogue_line) ||
        !read_int(payload, payload_size, &offset,
                  &restored.scripted_battle_object) ||
        !read_u32(payload, payload_size, &offset, &restored.event_serial))
        return false;
    if (!read_bool(payload, payload_size, &offset,
                   &restored.reduced_motion) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.high_contrast) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.timing_assist) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.campaign_complete))
        return false;
    for (index = 0; index < GAME_V3_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!read_int(payload, payload_size, &offset, &member->hp) ||
            !read_int(payload, payload_size, &offset, &member->target_hp) ||
            !read_int(payload, payload_size, &offset, &member->pp) ||
            !read_int(payload, payload_size, &offset, &member->level) ||
            !read_int(payload, payload_size, &offset, &member->xp) ||
            !read_int(payload, payload_size, &offset, &condition) ||
            !read_int(payload, payload_size, &offset, &guarding) ||
            !read_u32(payload, payload_size, &offset, &member->learned_psi) ||
            !read_int(payload, payload_size, &offset, &member->weapon) ||
            !read_int(payload, payload_size, &offset, &member->body) ||
            !read_int(payload, payload_size, &offset, &member->charm) ||
            !read_int(payload, payload_size, &offset, &member->bond) ||
            !read_int(payload, payload_size, &offset,
                      &restored.selected_psi[index]))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            (guarding != 0 && guarding != 1))
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = member_max_hp(index, member->level);
        member->max_pp = member_max_pp(index, member->level);
        member->condition = (pleb_condition)condition;
        member->guarding = guarding != 0;
    }
    for (index = 0;
         index < GAME_V14_INVENTORY_COUNT; ++index)
        if (!read_int(payload, payload_size, &offset,
                      &legacy_inventory[index]))
            return false;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &restored.enemies[index];
        int condition;
        if (!read_int(payload, payload_size, &offset, &enemy->kind) ||
            !read_int(payload, payload_size, &offset, &enemy->hp) ||
            !read_int(payload, payload_size, &offset, &enemy->max_hp) ||
            !read_int(payload, payload_size, &offset, &enemy->mood) ||
            !read_int(payload, payload_size, &offset, &condition))
            return false;
        enemy->condition = (pleb_enemy_condition)condition;
    }
    restored.timing_grade = 0;
    restored.flash_ticks = 0;
    restored.quit = false;
    if ((restored.joined_mask & ~UINT32_C(7)) != 0u) return false;
    apply_v4_migration_defaults(&restored);
    migrate_action_order(&restored);
    migrate_encounter_reward_defaults(&restored);
    rejoin_followers(&restored);
    migrate_movement_defaults(&restored);
    migrate_campaign_defaults(&restored);
    if (!migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    defer_legacy_field_spawn_conflicts(&restored);
    if (offset > GAME_V3_BYTES) return false;
    for (padding = offset; padding < GAME_V3_BYTES; ++padding)
        if (payload[padding] != 0u) return false;
    if (!game_validate(&restored, NULL, 0u)) return false;
    if (restored.mode == GAME_MODE_DIALOGUE) {
        const pleb_object_def *object = pleb_object(restored.dialogue_object);
        set_message(&restored, object->dialogue[restored.dialogue_line]);
    } else if (restored.mode == GAME_MODE_ENCOUNTER) {
        set_message(&restored, "The unresolved encounter resumes.");
        push_battle_log(&restored);
    } else if (restored.mode == GAME_MODE_COMPLETE) {
        set_message(&restored, "THE END? The mailboxes have filed an appeal.");
    } else {
        set_message(&restored,
                    "Campaign version 3 migrated exactly where it got odd.");
    }
    *game = restored;
    return true;
}

static bool decode_modern(game_state *game, const uint8_t *payload,
                          size_t payload_size, uint32_t expected_version,
                          size_t expected_size,
                          bool has_battle_sequence,
                          bool has_initiative_metadata,
                          bool has_tactics_metadata,
                          bool has_defense_metadata,
                          bool has_tutorial_metadata,
                          bool has_field_metadata,
                          bool has_join_metadata,
                          bool has_follower_metadata,
                          bool has_movement_metadata,
                          bool has_personal_inventory_metadata,
                          bool has_sparse_inventory_metadata)
{
    game_state restored;
    size_t offset = 8u;
    uint32_t low;
    uint32_t high;
    int legacy_inventory[PLEB_INVENTORY_COUNT] = {0};
    int value;
    int owner;
    int index;
    size_t padding;
    bool has_lifecycle_metadata =
        expected_version >= GAME_V16_VERSION;
    bool has_service_metadata =
        expected_version >= GAME_V17_VERSION;
    bool has_campaign_metadata =
        expected_version >= GAME_V18_VERSION;
    bool has_extended_field_metadata =
        expected_version >= GAME_V19_VERSION;
    bool has_name_metadata =
        expected_version >= GAME_V20_VERSION;
    if (!game || !payload ||
        payload_size != expected_size ||
        get_u32(payload) != GAME_SAVE_MAGIC ||
        get_u32(payload + 4u) != expected_version)
        return false;
    game_init(&restored);
    if (!read_int(payload, payload_size, &offset, &restored.area) ||
        !read_int(payload, payload_size, &offset, &restored.player_x) ||
        !read_int(payload, payload_size, &offset, &restored.player_y) ||
        !read_int(payload, payload_size, &offset, &restored.cash) ||
        !read_int(payload, payload_size, &offset, &restored.story_stage) ||
        !read_u32(payload, payload_size, &offset, &low) ||
        !read_u32(payload, payload_size, &offset, &high))
        return false;
    restored.story_flags = (uint64_t)low | (uint64_t)high << 32;
    if (!read_u32(payload, payload_size, &offset, &low) ||
        !read_u32(payload, payload_size, &offset, &high) ||
        !read_u32(payload, payload_size, &offset, &restored.steps) ||
        !read_u32(payload, payload_size, &offset, &restored.tick) ||
        !read_u32(payload, payload_size, &offset, &restored.rng) ||
        !read_int(payload, payload_size, &offset, &value))
        return false;
    restored.object_flags = (uint64_t)low | (uint64_t)high << 32;
    restored.player_facing = (game_player_facing)value;
    if (!read_u32(payload, payload_size, &offset, &restored.walk_ticks) ||
        !read_u32(payload, payload_size, &offset, &restored.walk_phase) ||
        !read_int(payload, payload_size, &offset, &value))
        return false;
    restored.mode = (game_mode)value;
    if (!read_int(payload, payload_size, &offset, &value)) return false;
    restored.return_mode = (game_mode)value;
    if (!has_tactics_metadata &&
        (restored.mode < GAME_MODE_WORLD ||
         restored.mode > GAME_MODE_COMPLETE ||
         restored.return_mode < GAME_MODE_WORLD ||
         restored.return_mode > GAME_MODE_COMPLETE))
        return false;
    if (!has_movement_metadata &&
        (restored.mode > GAME_MODE_FORMATION ||
         restored.return_mode > GAME_MODE_COMPLETE))
        return false;
    if (!read_u32(payload, payload_size, &offset, &restored.joined_mask) ||
        !read_int(payload, payload_size, &offset, &restored.active_member) ||
        !read_int(payload, payload_size, &offset, &restored.selected_party) ||
        !read_int(payload, payload_size, &offset, &restored.selected_item) ||
        !read_int(payload, payload_size, &offset, &restored.enemy_count) ||
        !read_int(payload, payload_size, &offset, &restored.target_enemy) ||
        !read_int(payload, payload_size, &offset, &restored.encounter_group) ||
        !read_int(payload, payload_size, &offset, &restored.battle_round) ||
        !read_int(payload, payload_size, &offset, &value))
        return false;
    restored.timing_pattern = (pleb_timing_pattern)value;
    if (!read_int(payload, payload_size, &offset,
                  &restored.transition_ticks) ||
        !read_int(payload, payload_size, &offset,
                  &restored.dialogue_object) ||
        !read_int(payload, payload_size, &offset, &restored.dialogue_line) ||
        !read_int(payload, payload_size, &offset,
                  &restored.cinematic_index) ||
        !read_int(payload, payload_size, &offset,
                  &restored.scripted_battle_object) ||
        !read_int(payload, payload_size, &offset, &restored.timing_grade) ||
        !read_int(payload, payload_size, &offset, &restored.flash_ticks) ||
        !read_int(payload, payload_size, &offset,
                  &restored.standard_attack_ticks) ||
        !read_int(payload, payload_size, &offset,
                  &restored.standard_attack_actor) ||
        !read_int(payload, payload_size, &offset,
                  &restored.standard_attack_target) ||
        !read_u32(payload, payload_size, &offset, &restored.event_serial))
        return false;
    if (!read_bool(payload, payload_size, &offset,
                   &restored.reduced_motion) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.high_contrast) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.timing_assist) ||
        !read_bool(payload, payload_size, &offset,
                   &restored.campaign_complete) ||
        !read_int(payload, payload_size, &offset, &value))
        return false;
    restored.guest.kind = (pleb_guest_kind)value;
    if (!read_int(payload, payload_size, &offset, &restored.guest.hp) ||
        !read_int(payload, payload_size, &offset, &restored.guest.max_hp) ||
        !read_u32(payload, payload_size, &offset, &restored.guest.assists) ||
        !read_bool(payload, payload_size, &offset, &restored.guest.active))
        return false;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        pleb_party_member *member = &restored.party[index];
        int condition;
        int guarding;
        if (!read_int(payload, payload_size, &offset, &member->hp) ||
            !read_int(payload, payload_size, &offset, &member->target_hp) ||
            !read_int(payload, payload_size, &offset, &member->pp) ||
            !read_int(payload, payload_size, &offset, &member->level) ||
            !read_int(payload, payload_size, &offset, &member->xp) ||
            !read_int(payload, payload_size, &offset, &condition) ||
            !read_int(payload, payload_size, &offset, &guarding) ||
            !read_u32(payload, payload_size, &offset, &member->learned_psi) ||
            !read_int(payload, payload_size, &offset, &member->weapon) ||
            !read_int(payload, payload_size, &offset, &member->body) ||
            !read_int(payload, payload_size, &offset, &member->charm) ||
            !read_int(payload, payload_size, &offset, &member->bond) ||
            !read_int(payload, payload_size, &offset,
                      &restored.selected_psi[index]))
            return false;
        if (member->level < 1 || member->level > PLEB_MAX_LEVEL ||
            (guarding != 0 && guarding != 1))
            return false;
        if (member->level == PLEB_MAX_LEVEL)
            member->xp = 0;
        member->max_hp = member_max_hp(index, member->level);
        member->max_pp = member_max_pp(index, member->level);
        member->condition = (pleb_condition)condition;
        member->guarding = guarding != 0;
    }
    if (has_sparse_inventory_metadata) {
        if (!read_sparse_inventory(
                payload, payload_size, &offset,
                restored.group_inventory,
                GAME_V15_GROUP_STACK_SLOTS, true,
                expected_version == GAME_V15_VERSION ?
                    GAME_V15_INVENTORY_COUNT :
                    PLEB_INVENTORY_COUNT))
            return false;
    } else
        for (index = 0;
             index < GAME_V14_INVENTORY_COUNT; ++index) {
            int *quantity = has_personal_inventory_metadata ?
                &restored.group_inventory[index] :
                &legacy_inventory[index];
            if (!read_int(
                    payload, payload_size, &offset, quantity))
                return false;
        }
    if (!has_personal_inventory_metadata &&
        !migrate_legacy_inventory(&restored, legacy_inventory))
        return false;
    for (index = 0; index < PLEB_ENEMY_SLOTS; ++index) {
        pleb_enemy_state *enemy = &restored.enemies[index];
        int condition;
        if (!read_int(payload, payload_size, &offset, &enemy->kind) ||
            !read_int(payload, payload_size, &offset, &enemy->hp) ||
            !read_int(payload, payload_size, &offset, &enemy->max_hp) ||
            !read_int(payload, payload_size, &offset, &enemy->mood) ||
            !read_int(payload, payload_size, &offset, &condition))
            return false;
        enemy->condition = (pleb_enemy_condition)condition;
    }
    if (has_battle_sequence) {
        for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
            if (!read_int(payload, payload_size, &offset,
                          &restored.action_order[index]))
                return false;
        if (!read_int(payload, payload_size, &offset,
                      &restored.action_order_count) ||
            !read_int(payload, payload_size, &offset,
                      &restored.action_order_cursor) ||
            !read_int(payload, payload_size, &offset,
                      &restored.run_attempts) ||
            !read_int(payload, payload_size, &offset, &value))
            return false;
        restored.last_battle_outcome = (pleb_battle_outcome)value;
        if (has_initiative_metadata) {
            for (index = 0; index < PLEB_ACTION_SLOTS; ++index)
                if (!read_int(payload, payload_size, &offset,
                              &restored.action_scores[index]))
                    return false;
            if (!read_int(payload, payload_size, &offset, &value))
                return false;
            restored.encounter_advantage =
                (pleb_encounter_advantage)value;
        } else {
            migrate_action_scores(&restored);
        }
    } else {
        migrate_action_order(&restored);
    }
    if (has_tactics_metadata) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            if (!read_int(payload, payload_size, &offset, &value))
                return false;
            restored.formation[index] = (pleb_formation_row)value;
        }
        if (!read_bool(payload, payload_size, &offset,
                       &restored.auto_battle))
            return false;
    }
    if (has_defense_metadata) {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            pleb_party_member *member = &restored.party[index];
            if (!read_int(payload, payload_size, &offset,
                          &member->physical_shield) ||
                !read_int(payload, payload_size, &offset,
                          &member->physical_shield_hits) ||
                !read_int(payload, payload_size, &offset,
                          &member->ability_shield) ||
                !read_int(payload, payload_size, &offset,
                          &member->ability_shield_rounds) ||
                !read_int(payload, payload_size, &offset,
                          &member->counter_power) ||
                !read_int(payload, payload_size, &offset,
                          &member->counter_hits) ||
                !read_int(payload, payload_size, &offset,
                          &member->reflect_hits))
                return false;
        }
    }
    if (has_tutorial_metadata &&
        !read_u32(payload, payload_size, &offset,
                  &restored.role_tutorial_mask))
        return false;
    if (has_field_metadata) {
        for (index = 0;
             (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS; ++index) {
            pleb_field_enemy_state *field = &restored.field_enemies[index];
            if (!read_int(payload, payload_size, &offset, &field->x) ||
                !read_int(payload, payload_size, &offset, &field->y) ||
                !read_int(payload, payload_size, &offset, &value))
                return false;
            field->facing = (game_player_facing)value;
            if (!read_int(payload, payload_size, &offset, &value) ||
                !read_int(payload, payload_size, &offset,
                          &field->wait_steps) ||
                !read_int(payload, payload_size, &offset,
                          &field->respawn_steps))
                return false;
            field->mode = (pleb_field_enemy_mode)value;
        }
        if (!read_int(payload, payload_size, &offset,
                      &restored.field_encounter_enemy))
            return false;
        if (!has_extended_field_metadata &&
            restored.field_encounter_enemy >=
                (int)GAME_LEGACY_FIELD_ENEMY_SLOTS)
            return false;
        if (expected_version == GAME_V10_VERSION) {
            for (index = GAME_V10_FIELD_ENEMY_COUNT;
                 (size_t)index < GAME_LEGACY_FIELD_ENEMY_SLOTS;
                 ++index) {
                if (!unused_field_enemy_clear(
                        &restored.field_enemies[index]))
                    return false;
                reset_field_enemy(&restored, index);
            }
        }
    }
    if (has_join_metadata) {
        if (!read_u32(payload, payload_size, &offset,
                      &restored.field_encounter_mask) ||
            !read_int(payload, payload_size, &offset,
                      &restored.encounter_cash_reward) ||
            !read_int(payload, payload_size, &offset,
                      &restored.encounter_xp_reward))
            return false;
        if (!has_extended_field_metadata &&
            (restored.field_encounter_mask &
             ~((UINT32_C(1) <<
                (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS) -
               UINT32_C(1))) != UINT32_C(0))
            return false;
    } else {
        const pleb_group_def *group =
            restored.mode == GAME_MODE_ENCOUNTER ?
            pleb_group(restored.encounter_group) : NULL;
        restored.field_encounter_mask =
            restored.field_encounter_enemy >= 0 &&
            (size_t)restored.field_encounter_enemy <
                PLEB_FIELD_ENEMY_COUNT ?
            UINT32_C(1) <<
                (unsigned int)restored.field_encounter_enemy :
            UINT32_C(0);
        restored.encounter_cash_reward = group ? group->cash : 0;
        restored.encounter_xp_reward = group ? group->xp : 0;
    }
    if (has_follower_metadata) {
        for (index = 0; index < PLEB_FOLLOWER_SLOTS; ++index) {
            pleb_follower_state *follower = &restored.followers[index];
            if (!read_int(payload, payload_size, &offset, &follower->x) ||
                !read_int(payload, payload_size, &offset, &follower->y) ||
                !read_int(payload, payload_size, &offset, &value))
                return false;
            follower->facing = (game_player_facing)value;
        }
    } else {
        rejoin_followers(&restored);
    }
    if (has_movement_metadata) {
        if (!read_int(payload, payload_size, &offset, &value) ||
            !read_u32(payload, payload_size, &offset,
                      &restored.known_destinations) ||
            !read_int(payload, payload_size, &offset,
                      &restored.selected_destination))
            return false;
        restored.movement_mode = (pleb_movement_mode)value;
    } else {
        migrate_movement_defaults(&restored);
    }
    if (has_personal_inventory_metadata) {
        uint8_t raw;
        if (has_sparse_inventory_metadata) {
            uint8_t heads_low;
            uint8_t heads_high;
            uint16_t encoded_heads;
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
                if (!read_sparse_inventory(
                        payload, payload_size, &offset,
                        restored.personal_inventory[owner],
                        PLEB_PERSONAL_INVENTORY_SLOTS, false,
                        expected_version == GAME_V15_VERSION ?
                            GAME_V15_INVENTORY_COUNT :
                            PLEB_INVENTORY_COUNT))
                    return false;
            if (!read_byte(payload, payload_size, &offset, &raw) ||
                (raw & UINT8_C(0xc0)) != UINT8_C(0))
                return false;
            restored.inventory_owner = (int)(raw & UINT8_C(0x03));
            restored.inventory_target =
                (int)((raw >> 2) & UINT8_C(0x03));
            restored.inventory_verb =
                (pleb_inventory_verb)(
                    (raw >> 4) & UINT8_C(0x03));
            if (!read_byte(
                    payload, payload_size, &offset, &heads_low) ||
                !read_byte(
                    payload, payload_size, &offset, &heads_high))
                return false;
            encoded_heads =
                (uint16_t)heads_low |
                (uint16_t)((uint16_t)heads_high << 8);
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
                int ordinal =
                    (int)((encoded_heads >>
                           (unsigned int)(owner * 4)) &
                          UINT16_C(0x000f));
                restored.party[owner].head =
                    equipment_item_from_ordinal(
                        ordinal, PLEB_ITEM_HEAD);
                if (restored.party[owner].head < -1)
                    return false;
            }
        } else {
            for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
                for (index = 0;
                     index < GAME_V14_INVENTORY_COUNT; ++index) {
                    if (!read_byte(
                            payload, payload_size, &offset, &raw))
                        return false;
                    restored.personal_inventory[owner][index] =
                        (int)raw;
                }
            if (!read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_owner = (int)raw;
            if (!read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_target = (int)raw;
            if (!read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.inventory_verb = (pleb_inventory_verb)raw;
        }
    }
    if (has_lifecycle_metadata) {
        bool empty_seen = false;
        int previous_key = -1;
        size_t slot;
        uint8_t raw;
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
            if (!read_byte(payload, payload_size, &offset, &raw))
                return false;
            restored.selected_modifier[owner] =
                raw == UINT8_C(0) ? -1 : (int)raw - 1;
        }
        if (!read_u32(
                payload, payload_size, &offset,
                &restored.rest_count))
            return false;
        for (slot = 0u;
             slot < GAME_V16_LIFECYCLE_SLOTS; ++slot) {
            uint8_t encoded_owner;
            uint8_t encoded_item;
            uint8_t age;
            uint8_t progress;
            int key;
            if (!read_byte(
                    payload, payload_size, &offset, &encoded_owner) ||
                !read_byte(
                    payload, payload_size, &offset, &encoded_item) ||
                !read_byte(payload, payload_size, &offset, &age) ||
                !read_byte(payload, payload_size, &offset, &progress))
                return false;
            if (encoded_owner == UINT8_C(0) ||
                encoded_item == UINT8_C(0)) {
                if (encoded_owner != UINT8_C(0) ||
                    encoded_item != UINT8_C(0) ||
                    age != UINT8_C(0) ||
                    progress != UINT8_C(0))
                    return false;
                empty_seen = true;
                continue;
            }
            owner = (int)encoded_owner - 1;
            index = (int)encoded_item - 1;
            key = owner * (int)UINT8_MAX + index;
            if (empty_seen || owner < 0 ||
                owner >= PLEB_PARTY_COUNT ||
                index < 0 || index >= PLEB_INVENTORY_COUNT ||
                key <= previous_key ||
                (age == UINT8_C(0) &&
                 progress == UINT8_C(0)) ||
                restored.personal_inventory[owner][index] < 1 ||
                inventory_item_group_owned(index))
                return false;
            restored.item_age[owner][index] = age;
            restored.repair_progress[owner][index] = progress;
            previous_key = key;
        }
    }
    if (has_service_metadata) {
        bool empty_seen = false;
        int previous_item = -1;
        size_t slot;
        if (!read_int(
                payload, payload_size, &offset,
                &restored.bank_balance) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_area) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_x) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.checkpoint_y) ||
            !read_u32(
                payload, payload_size, &offset,
                &restored.defeat_count) ||
            !read_u32(
                payload, payload_size, &offset,
                &restored.remote_service_uses) ||
            !read_bool(
                payload, payload_size, &offset,
                &restored.auto_deposit) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.service_object) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.service_cursor) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.service_owner) ||
            !read_int(payload, payload_size, &offset, &value))
            return false;
        restored.service_action = (pleb_service_action)value;
        for (slot = 0u; slot < PLEB_STORAGE_SLOTS; ++slot) {
            uint8_t encoded_item;
            uint8_t quantity;
            uint8_t age;
            uint8_t progress;
            if (!read_byte(
                    payload, payload_size, &offset,
                    &encoded_item) ||
                !read_byte(
                    payload, payload_size, &offset,
                    &quantity) ||
                !read_byte(payload, payload_size, &offset, &age) ||
                !read_byte(
                    payload, payload_size, &offset, &progress))
                return false;
            if (encoded_item == UINT8_C(0)) {
                if (quantity != UINT8_C(0) ||
                    age != UINT8_C(0) ||
                    progress != UINT8_C(0))
                    return false;
                empty_seen = true;
                continue;
            }
            index = (int)encoded_item - 1;
            if (empty_seen ||
                index < 0 || index >= PLEB_INVENTORY_COUNT ||
                index <= previous_item ||
                quantity == UINT8_C(0))
                return false;
            restored.storage_inventory[index] = (int)quantity;
            restored.storage_age[index] = age;
            restored.storage_repair_progress[index] = progress;
            previous_item = index;
        }
    } else {
        restored.checkpoint_area = restored.area;
        restored.checkpoint_x = restored.player_x;
        restored.checkpoint_y = restored.player_y;
        restored.service_object = -1;
        restored.service_cursor = 0;
        restored.service_owner =
            restored.selected_party >= 0 &&
            restored.selected_party < PLEB_PARTY_COUNT ?
            restored.selected_party : first_joined(&restored);
        restored.service_action = PLEB_SERVICE_PRIMARY;
    }
    if (has_campaign_metadata) {
        if (!read_u32(
                payload, payload_size, &offset,
                &restored.milestone_flags))
            return false;
        for (index = 0;
             index < GAME_CAMPAIGN_VARIABLE_SLOTS; ++index) {
            if (!read_int(payload, payload_size, &offset, &value))
                return false;
            restored.campaign_variables[index] = (int32_t)value;
        }
        if (!read_u32(payload, payload_size, &offset, &low) ||
            !read_u32(payload, payload_size, &offset, &high) ||
            !read_u32(
                payload, payload_size, &offset,
                &restored.cinematic_flags) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_program) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_pc) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_wait_ticks) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_choice) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_x) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_y) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_camera_ticks) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_effect) ||
            !read_int(
                payload, payload_size, &offset,
                &restored.campaign_effect_ticks))
            return false;
        restored.campaign_seen =
            (uint64_t)low | (uint64_t)high << 32;
    } else {
        migrate_campaign_defaults(&restored);
    }
    if (has_extended_field_metadata) {
        for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
             index < PLEB_FIELD_ENEMY_SLOTS; ++index) {
            pleb_field_enemy_state *field =
                &restored.field_enemies[index];
            if (!read_int(payload, payload_size, &offset, &field->x) ||
                !read_int(payload, payload_size, &offset, &field->y) ||
                !read_int(payload, payload_size, &offset, &value))
                return false;
            field->facing = (game_player_facing)value;
            if (!read_int(payload, payload_size, &offset, &value) ||
                !read_int(
                    payload, payload_size, &offset,
                    &field->wait_steps) ||
                !read_int(
                    payload, payload_size, &offset,
                    &field->respawn_steps))
                return false;
            field->mode = (pleb_field_enemy_mode)value;
        }
    }
    if (has_name_metadata) {
        for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
            for (index = 0; index < PLEB_PARTY_NAME_BYTES; ++index) {
                uint8_t raw;
                if (!read_byte(
                        payload, payload_size, &offset, &raw))
                    return false;
                restored.party_names[owner][index] = (char)raw;
            }
            if (!stored_party_name_is_valid(
                    restored.party_names[owner]))
                return false;
        }
    }
    restored.quit = false;
    if (!has_field_metadata) {
        defer_legacy_field_spawn_conflicts(&restored);
    } else if (!has_extended_field_metadata) {
        for (index = (int)GAME_LEGACY_FIELD_ENEMY_SLOTS;
             (size_t)index < PLEB_FIELD_ENEMY_COUNT; ++index) {
            const pleb_field_enemy_def *definition =
                &PLEB_FIELD_ENEMIES[index];
            pleb_field_enemy_state *field =
                &restored.field_enemies[index];
            if (definition->area != restored.area ||
                field->x != restored.player_x ||
                field->y != restored.player_y)
                continue;
            field->mode = PLEB_FIELD_DESPAWN;
            field->wait_steps = 0;
            field->respawn_steps = 1;
        }
    }
    if (offset != (has_name_metadata ?
                       GAME_V20_USED_BYTES :
                   has_extended_field_metadata ?
                       GAME_V19_USED_BYTES :
                   has_campaign_metadata ?
                       GAME_V18_USED_BYTES :
                   has_service_metadata ?
                       GAME_V17_USED_BYTES :
                   has_lifecycle_metadata ?
                       GAME_V16_USED_BYTES :
                   has_sparse_inventory_metadata ?
                       GAME_V15_USED_BYTES :
                   has_personal_inventory_metadata ?
                       GAME_V14_USED_BYTES :
                   has_movement_metadata ? GAME_V13_USED_BYTES :
                   has_follower_metadata ? GAME_V12_USED_BYTES :
                   has_join_metadata ? GAME_V11_USED_BYTES :
                   has_field_metadata ? GAME_V10_USED_BYTES :
                   has_tutorial_metadata ? GAME_V9_USED_BYTES :
                   has_defense_metadata ? GAME_V8_USED_BYTES :
                   has_tactics_metadata ? GAME_V7_USED_BYTES :
                   has_initiative_metadata ? GAME_V6_USED_BYTES :
                   has_battle_sequence ? GAME_V5_USED_BYTES :
                                         GAME_V4_USED_BYTES))
        return false;
    for (padding = offset; padding < payload_size; ++padding)
        if (payload[padding] != 0u) return false;
    if (!game_validate(&restored, NULL, 0u)) return false;
    if (restored.mode == GAME_MODE_DIALOGUE) {
        if (restored.campaign_program >= 0) {
            const pleb_campaign_program_def *program =
                pleb_campaign_program(restored.campaign_program);
            const pleb_campaign_instruction *instruction =
                program && restored.campaign_pc > 0 ?
                &program->instructions[restored.campaign_pc - 1] : NULL;
            set_message(
                &restored,
                instruction &&
                instruction->opcode == PLEB_CAMPAIGN_DIALOGUE ?
                    instruction->text :
                    "The campaign conversation resumes.");
        } else {
            const pleb_object_def *object =
                pleb_object(restored.dialogue_object);
            set_message(
                &restored,
                object->dialogue[restored.dialogue_line]);
        }
    } else if (restored.mode == GAME_MODE_ENCOUNTER) {
        set_message(&restored, "The unresolved encounter resumes.");
        push_battle_log(&restored);
    } else if (restored.mode == GAME_MODE_CINEMATIC) {
        const game_cinematic_def *cinematic =
            game_cinematic(restored.cinematic_index);
        set_message(
            &restored,
            cinematic ? cinematic->caption :
            "The campaign cinematic resumes.");
    } else if (restored.mode == GAME_MODE_CAMPAIGN) {
        const pleb_campaign_program_def *program =
            pleb_campaign_program(restored.campaign_program);
        const pleb_campaign_instruction *instruction =
            program && restored.campaign_pc >= 0 &&
            restored.campaign_pc < program->instruction_count ?
            &program->instructions[restored.campaign_pc] : NULL;
        if (restored.campaign_wait_ticks > 0)
            set_message(&restored, "The campaign wait resumes.");
        else if (instruction &&
                 instruction->opcode == PLEB_CAMPAIGN_CHOICE)
            (void)snprintf(
                restored.message, sizeof restored.message,
                "%c %s     %c %s",
                restored.campaign_choice == 0 ? '>' : ' ',
                instruction->text,
                restored.campaign_choice == 1 ? '>' : ' ',
                instruction->alternate);
        else
            set_message(&restored, "The campaign event resumes.");
    } else if (restored.mode == GAME_MODE_INVENTORY &&
               restored.campaign_program >= 0) {
        set_message(
            &restored,
            "Campaign delivery still needs room. Use or drop one stack.");
    } else if (restored.mode == GAME_MODE_COMPLETE) {
        set_message(&restored, "THE END? The mailboxes have filed an appeal.");
    } else if (restored.mode == GAME_MODE_TRAVEL) {
        set_message(
            &restored,
            "Destination Fold restored with the selected route intact.");
    } else if (restored.mode == GAME_MODE_SERVICE) {
        set_message(
            &restored,
            "Service desk restored with no transaction repeated.");
    } else {
        set_message(&restored,
                    has_name_metadata ?
                    "Campaign version 20 restored with party names." :
                    has_extended_field_metadata ?
                    "Campaign version 19 restored with regional field actors." :
                    has_campaign_metadata ?
                    "Campaign version 18 restored at an exact event boundary." :
                    has_service_metadata ?
                    "Campaign version 17 restored with service economy state." :
                    has_lifecycle_metadata ?
                    "Campaign version 16 restored with item lifecycles." :
                    has_sparse_inventory_metadata ?
                    "Campaign version 15 restored with complete equipment." :
                    has_personal_inventory_metadata ?
                    "Campaign version 14 restored with personal inventory." :
                    has_movement_metadata ?
                    "Campaign version 13 restored with movement and travel." :
                    has_follower_metadata ?
                    "Campaign version 12 restored with a safe party train." :
                    has_join_metadata ?
                    "Campaign version 11 restored with linked field groups." :
                    has_field_metadata ?
                    "Campaign version 10 restored with visible field enemies." :
                    has_tutorial_metadata ?
                    "Campaign version 9 restored with role practice." :
                    has_defense_metadata ?
                    "Campaign version 8 restored with battle defenses." :
                    has_tactics_metadata ?
                    "Campaign version 7 restored with formation and AUTO." :
                    has_initiative_metadata ?
                    "Campaign version 6 migrated with role formation." :
                    has_battle_sequence ?
                    "Campaign version 5 migrated with stable readiness." :
                    "Campaign version 4 migrated with a fresh action order.");
    }
    *game = restored;
    return true;
}

static bool decode_v4(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V4_VERSION, GAME_V4_BYTES,
                         false, false, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v5(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V5_VERSION, GAME_V9_BYTES,
                         true, false, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v6(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V6_VERSION, GAME_V9_BYTES,
                         true, true, false, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v7(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V7_VERSION, GAME_V9_BYTES,
                         true, true, true, false, false, false, false,
                         false, false, false, false);
}

static bool decode_v8(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V8_VERSION, GAME_V9_BYTES,
                         true, true, true, true, false, false, false,
                         false, false, false, false);
}

static bool decode_v9(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V9_VERSION, GAME_V9_BYTES,
                         true, true, true, true, true, false, false,
                         false, false, false, false);
}

static bool decode_v10(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V10_VERSION, GAME_V10_BYTES,
                         true, true, true, true, true, true, false,
                         false, false, false, false);
}

static bool decode_v11(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V11_VERSION, GAME_V11_BYTES,
                         true, true, true, true, true, true, true,
                         false, false, false, false);
}

static bool decode_v12(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V12_VERSION, GAME_V12_BYTES,
                         true, true, true, true, true, true, true,
                         true, false, false, false);
}

static bool decode_v13(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V13_VERSION, GAME_V13_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, false, false);
}

static bool decode_v14(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V14_VERSION, GAME_V14_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, false);
}

static bool decode_v15(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V15_VERSION, GAME_V15_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v16(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V16_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v17(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V17_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v18(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V18_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v19(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V19_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

static bool decode_v20(game_state *game, const uint8_t *payload,
                       size_t payload_size)
{
    return decode_modern(game, payload, payload_size,
                         GAME_V20_VERSION, GAME_SAVE_BYTES,
                         true, true, true, true, true, true, true,
                         true, true, true, true);
}

typedef struct save_decode_context {
    game_state *game;
    const uint8_t *payload;
    size_t payload_size;
} save_decode_context;

static bool finish_migration(kilixstate_reader *reader, bool decoded)
{
    return decoded &&
           kilixstate_skip(reader, kilixstate_reader_remaining(reader));
}

static bool migrate_v1(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_legacy(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v2(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v2(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v3(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v3(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v4(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v4(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v5(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v5(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v6(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v6(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v7(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v7(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v8(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v8(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v9(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v9(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v10(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v10(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v11(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v11(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v12(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v12(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v13(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v13(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v14(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v14(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v15(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v15(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v16(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v16(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v17(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v17(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v18(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v18(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v19(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v19(decode->game, decode->payload, decode->payload_size));
}

static bool migrate_v20(kilixstate_reader *reader, void *context)
{
    save_decode_context *decode = context;
    return finish_migration(reader,
        decode_v20(decode->game, decode->payload, decode->payload_size));
}

bool game_save_decode(game_state *game, const uint8_t *payload,
                      size_t payload_size)
{
    static const kilixstate_migration migrations[] = {
        {UINT32_C(1), GAME_LEGACY_BYTES - 4u, false, migrate_v1},
        {UINT32_C(2), GAME_V2_BYTES - 4u, false, migrate_v2},
        {GAME_V3_VERSION, GAME_V3_BYTES - 4u, false, migrate_v3},
        {GAME_V4_VERSION, GAME_V4_BYTES - 4u, false, migrate_v4},
        {GAME_V5_VERSION, GAME_V9_BYTES - 4u, false, migrate_v5},
        {GAME_V6_VERSION, GAME_V9_BYTES - 4u, false, migrate_v6},
        {GAME_V7_VERSION, GAME_V9_BYTES - 4u, false, migrate_v7},
        {GAME_V8_VERSION, GAME_V9_BYTES - 4u, false, migrate_v8},
        {GAME_V9_VERSION, GAME_V9_BYTES - 4u, false, migrate_v9},
        {GAME_V10_VERSION, GAME_V10_BYTES - 4u, false, migrate_v10},
        {GAME_V11_VERSION, GAME_V11_BYTES - 4u, false, migrate_v11},
        {GAME_V12_VERSION, GAME_V12_BYTES - 4u, false, migrate_v12},
        {GAME_V13_VERSION, GAME_V13_BYTES - 4u, false, migrate_v13},
        {GAME_V14_VERSION, GAME_V14_BYTES - 4u, false, migrate_v14},
        {GAME_V15_VERSION, GAME_V15_BYTES - 4u, false, migrate_v15},
        {GAME_V16_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v16},
        {GAME_V17_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v17},
        {GAME_V18_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v18},
        {GAME_V19_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v19},
        {GAME_V20_VERSION, GAME_SAVE_BYTES - 4u, false, migrate_v20}
    };
    save_decode_context context = {game, payload, payload_size};
    kilixstate_codec_result result;
    if (!game || !payload || payload_size < 8u) return false;
    result = kilixstate_migrate(
        payload + 4u, payload_size - 4u,
        migrations, sizeof migrations / sizeof migrations[0],
        &context, NULL);
    if (result != KILIXSTATE_CODEC_OK) return false;
    refresh_party_psi(game);
    return game_validate(game, NULL, 0u);
}

kilixstate_result game_save_store(kilixstate_store *store,
                                  const game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = game_save_encode(game, payload);
    if (size != GAME_SAVE_BYTES) return KILIXSTATE_INVALID;
    return kilixstate_save(store, payload, size);
}

kilixstate_result game_load_store(kilixstate_store *store,
                                  game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    size_t size = 0u;
    kilixstate_result result = kilixstate_load(store, payload,
                                               sizeof payload, &size);
    if (result != KILIXSTATE_OK) return result;
    return game_save_decode(game, payload, size) ?
           KILIXSTATE_OK : KILIXSTATE_CORRUPT;
}

static void finish_dialogue(game_state *game)
{
    int guard = 0;
    while (game->mode == GAME_MODE_DIALOGUE && guard++ < 8)
        (void)game_action(game);
}

static bool interact_object_for_test(game_state *game, int object_index)
{
    const pleb_object_def *object = pleb_object(object_index);
    if (!object ||
        !relocate_party(
            game, object->area, object->x, object->y))
        return false;
    if (game_action(game) == GAME_EVENT_ERROR) return false;
    finish_dialogue(game);
    return game->mode != GAME_MODE_DIALOGUE;
}

static bool settle_test_battle(game_state *game)
{
    int guard = 0;
    while (game->mode == GAME_MODE_ENCOUNTER && guard++ < 64) {
        int target;
        game->transition_ticks = 0;
        target = first_active_enemy(game);
        if (target < 0) break;
        game->target_enemy = target;
        game->enemies[target].mood = 0;
        (void)game_battle_command(game, PLEB_COMMAND_TALK);
    }
    return game->mode != GAME_MODE_ENCOUNTER;
}

static bool settle_campaign_event_for_test(
    game_state *game, bool peaceful_battles)
{
    int guard = 0;
    while (game && game->campaign_program >= 0 && guard++ < 512) {
        if (game->mode == GAME_MODE_DIALOGUE ||
            game->mode == GAME_MODE_CINEMATIC) {
            (void)game_action(game);
        } else if (game->mode == GAME_MODE_CAMPAIGN) {
            if (game->campaign_wait_ticks > 0)
                game_update(game);
            else
                (void)game_action(game);
        } else if (game->mode == GAME_MODE_ENCOUNTER) {
            game->transition_ticks = 0;
            if (peaceful_battles) {
                int target = first_active_enemy(game);
                if (target < 0) return false;
                game->target_enemy = target;
                game->enemies[target].mood = 0;
                (void)game_battle_command(
                    game, PLEB_COMMAND_TALK);
            } else {
                int enemy;
                game_event event;
                for (enemy = 0; enemy < game->enemy_count; ++enemy) {
                    game->enemies[enemy].hp = 0;
                    game->enemies[enemy].condition =
                        PLEB_ENEMY_NORMAL;
                }
                event = complete_battle(game);
                if (event == GAME_EVENT_NONE ||
                    event == GAME_EVENT_ERROR)
                    return false;
            }
        } else if (game->mode == GAME_MODE_ROLE) {
            (void)game_back(game);
        } else {
            return false;
        }
    }
    return game && game->campaign_program == -1;
}

static bool walk_to_cell_for_test(
    game_state *game, int x, int y, int *steps)
{
    static const int dx[4] = {1, 0, -1, 0};
    static const int dy[4] = {0, 1, 0, -1};
    int parent[GAME_WORLD_ROWS][GAME_WORLD_COLUMNS];
    int queue_x[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int queue_y[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int path[GAME_WORLD_ROWS * GAME_WORLD_COLUMNS];
    int head = 0;
    int tail = 0;
    int length = 0;
    int current_x;
    int current_y;
    int row;
    int column;
    if (!game || game->mode != GAME_MODE_WORLD ||
        x < 0 || x >= GAME_WORLD_COLUMNS ||
        y < 0 || y >= GAME_WORLD_ROWS ||
        !tile_walkable_for_game(game, game->area, x, y))
        return false;
    for (row = 0; row < GAME_WORLD_ROWS; ++row)
        for (column = 0; column < GAME_WORLD_COLUMNS; ++column)
            parent[row][column] = -2;
    current_x = game->player_x;
    current_y = game->player_y;
    parent[current_y][current_x] = -1;
    queue_x[tail] = current_x;
    queue_y[tail++] = current_y;
    while (head < tail && parent[y][x] == -2) {
        int direction;
        current_x = queue_x[head];
        current_y = queue_y[head++];
        for (direction = 0; direction < 4; ++direction) {
            int next_x = current_x + dx[direction];
            int next_y = current_y + dy[direction];
            if (next_x < 0 || next_x >= GAME_WORLD_COLUMNS ||
                next_y < 0 || next_y >= GAME_WORLD_ROWS ||
                parent[next_y][next_x] != -2 ||
                !tile_walkable_for_game(
                    game, game->area, next_x, next_y))
                continue;
            parent[next_y][next_x] = direction;
            queue_x[tail] = next_x;
            queue_y[tail++] = next_y;
        }
    }
    if (parent[y][x] == -2) return false;
    current_x = x;
    current_y = y;
    while (parent[current_y][current_x] >= 0) {
        int direction = parent[current_y][current_x];
        if (length >= GAME_WORLD_ROWS * GAME_WORLD_COLUMNS)
            return false;
        path[length++] = direction;
        current_x -= dx[direction];
        current_y -= dy[direction];
    }
    while (length > 0) {
        int direction = path[length - 1];
        int old_x = game->player_x;
        int old_y = game->player_y;
        game_event event = game_move(
            game, dx[direction], dy[direction]);
        if (event == GAME_EVENT_ERROR)
            return false;
        if (game->mode == GAME_MODE_ENCOUNTER &&
            !settle_test_battle(game))
            return false;
        if (game->mode != GAME_MODE_WORLD)
            return false;
        if (game->player_x == old_x && game->player_y == old_y)
            continue;
        length--;
        if (steps) (*steps)++;
    }
    return game->player_x == x && game->player_y == y;
}

static bool walk_and_interact_for_test(
    game_state *game, const char *id, int *steps)
{
    int object_index = pleb_object_index(id);
    const pleb_object_def *object = pleb_object(object_index);
    if (!game || !object || game->area != object->area ||
        !walk_to_cell_for_test(game, object->x, object->y, steps) ||
        game_action(game) == GAME_EVENT_ERROR)
        return false;
    finish_dialogue(game);
    return game->campaign_program < 0 ||
           settle_campaign_event_for_test(game, true);
}

static bool audit_premature_campaign_gates(
    int *gate_checks, char *error, size_t error_size)
{
    size_t index;
    int checks = 0;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *door = &PLEB_OBJECTS[index];
        game_state probe;
        int source_area;
        if (door->script != PLEB_SCRIPT_DOOR ||
            door->required_stage <= 0)
            continue;
        game_init(&probe);
        probe.story_stage = door->required_stage - 1;
        if (!relocate_party(
                &probe, door->area, door->x, door->y))
            return fail_test(
                error, error_size,
                "campaign gate audit could not stage a gated door");
        source_area = probe.area;
        if (game_action(&probe) != GAME_EVENT_ERROR ||
            probe.area != source_area ||
            probe.mode != GAME_MODE_WORLD)
            return fail_test(
                error, error_size,
                "campaign gate opened before its required chapter");
        checks++;
    }
    if (gate_checks) *gate_checks = checks;
    return checks > 0;
}

static bool run_authored_campaign_route(
    game_state *game, uint32_t *area_mask, int *traversal_steps)
{
    uint32_t visited = UINT32_C(1);
    int steps = 0;
    if (!game) return false;
    game_init(game);
    if (!interact_object_for_test(
            game, pleb_object_index("beryl")) ||
        !interact_object_for_test(
            game, pleb_object_index("mart_door")) ||
        game->area != 1)
        return false;
    visited |= UINT32_C(1) << 1;
    if (!interact_object_for_test(
            game, pleb_object_index("mart_exit")) ||
        game->area != 0 ||
        !interact_object_for_test(
            game, pleb_object_index("voting_hydrant")) ||
        !interact_object_for_test(
            game, pleb_object_index("mall_door")) ||
        game->area != 2)
        return false;
    visited |= UINT32_C(1) << 2;
    if (!interact_object_for_test(
            game, pleb_object_index("mall_cop")) ||
        !settle_test_battle(game) ||
        !interact_object_for_test(
            game, pleb_object_index("moon_escalator")) ||
        game->area != 3)
        return false;
    visited |= UINT32_C(1) << 3;
    if (!interact_object_for_test(
            game, pleb_object_index("moon_principal")) ||
        !settle_test_battle(game) ||
        !interact_object_for_test(
            game, pleb_object_index("laundry_console")) ||
        !settle_campaign_event_for_test(game, true) ||
        game->area != 4 || game->story_stage != 6)
        return false;
    visited |= UINT32_C(1) << 4;

    if (!walk_and_interact_for_test(
            game, "raincheck_bus", &steps) ||
        game->area != 5)
        return false;
    visited |= UINT32_C(1) << 5;
    if (!walk_and_interact_for_test(
            game, "raincheck_ledger", &steps) ||
        game->story_stage != 7 ||
        !walk_and_interact_for_test(
            game, "glasshouse_gate", &steps) ||
        game->area != 6)
        return false;
    visited |= UINT32_C(1) << 6;
    if (!walk_and_interact_for_test(
            game, "plain_forecast_console", &steps) ||
        game->story_stage != 8 ||
        !walk_and_interact_for_test(
            game, "dead_air_path", &steps) ||
        game->area != 7)
        return false;
    visited |= UINT32_C(1) << 7;
    if (!walk_and_interact_for_test(
            game, "library_road", &steps) ||
        game->area != 8)
        return false;
    visited |= UINT32_C(1) << 8;
    if (!walk_and_interact_for_test(
            game, "overdue_slot", &steps) ||
        game->area != 9 || game->story_stage != 9)
        return false;
    visited |= UINT32_C(1) << 9;
    if (!walk_and_interact_for_test(
            game, "second_plan_booth", &steps) ||
        game->story_stage != 10 ||
        !walk_and_interact_for_test(
            game, "office_gate", &steps) ||
        game->area != 10)
        return false;
    visited |= UINT32_C(1) << 10;
    if (!walk_and_interact_for_test(
            game, "public_comment_terminal", &steps) ||
        game->area != 11 || game->story_stage != 11)
        return false;
    visited |= UINT32_C(1) << 11;
    if (!walk_and_interact_for_test(
            game, "dead_letter_sorter", &steps) ||
        game->story_stage != 12 ||
        !walk_and_interact_for_test(
            game, "listening_machine", &steps))
        return false;
    if (!game->campaign_complete ||
        game->mode != GAME_MODE_COMPLETE ||
        game->milestone_flags != campaign_milestone_mask_all())
        return false;
    if (area_mask) *area_mask = visited;
    if (traversal_steps) *traversal_steps = steps;
    return true;
}

static bool run_authored_campaign(game_state *game)
{
    return run_authored_campaign_route(game, NULL, NULL);
}

static uint32_t replay_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    return hash * UINT32_C(16777619);
}

static void field_replay_record_mode(
    pleb_field_replay_report *report, const pleb_field_enemy_state *field)
{
    if (!report || !field || field->mode < PLEB_FIELD_IDLE ||
        field->mode >= PLEB_FIELD_MODE_COUNT)
        return;
    report->behavior_mask |=
        UINT32_C(1) << (unsigned int)field->mode;
    report->hash = replay_hash_step(
        report->hash,
        (uint32_t)field->mode |
        (uint32_t)(unsigned int)(field->x & 0xff) << 8 |
        (uint32_t)(unsigned int)(field->y & 0xff) << 16);
}

static void field_replay_record_contact(
    pleb_field_replay_report *report, const game_state *game)
{
    if (!report || !game ||
        game->encounter_advantage < PLEB_ADVANTAGE_NORMAL ||
        game->encounter_advantage >= PLEB_ADVANTAGE_COUNT)
        return;
    report->advantage_mask |=
        UINT32_C(1) << (unsigned int)game->encounter_advantage;
    report->contacts++;
    report->hash = replay_hash_step(
        report->hash,
        UINT32_C(0xc0000000) |
        (uint32_t)game->encounter_advantage);
}

static void isolate_field_enemy(game_state *game, int field_index)
{
    size_t index;
    if (!game) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        reset_field_enemy(game, (int)index);
        if ((int)index == field_index) continue;
        game->field_enemies[index].mode = PLEB_FIELD_DESPAWN;
        game->field_enemies[index].wait_steps = 0;
        game->field_enemies[index].respawn_steps =
            PLEB_FIELD_ENEMIES[index].respawn_steps;
    }
    game->field_encounter_enemy = -1;
}

static void set_field_replay_level(game_state *game, int level)
{
    pleb_party_member *member;
    if (!game) return;
    member = &game->party[PLEB_ROLE_KID];
    member->level = level;
    member->xp = 0;
    member->max_hp = member_max_hp(PLEB_ROLE_KID, level);
    member->max_pp = member_max_pp(PLEB_ROLE_KID, level);
    member->hp = member->max_hp;
    member->target_hp = member->max_hp;
    member->pp = member->max_pp;
    refresh_member_psi(game, PLEB_ROLE_KID);
}

static bool field_replay_safety(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    uint32_t seed = UINT32_C(0x51ee7ed);
    int area_index;
    for (area_index = 0; (size_t)area_index < PLEB_AREA_COUNT;
         ++area_index) {
        const pleb_area_def *area = pleb_area(area_index);
        game_state game;
        int sample;
        if (!area) return false;
        game_init(&game);
        game.area = area_index;
        game.player_x = area->start_x;
        game.player_y = area->start_y;
        for (sample = 0; sample < 128; ++sample) {
            unsigned int start;
            unsigned int attempt;
            seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
            start = seed % UINT32_C(4);
            for (attempt = 0u; attempt < 4u; ++attempt) {
                unsigned int direction = (start + attempt) % 4u;
                int old_x = game.player_x;
                int old_y = game.player_y;
                game_event event = game_move(
                    &game, directions[direction][0],
                    directions[direction][1]);
                if (game.mode == GAME_MODE_ENCOUNTER) {
                    field_replay_record_contact(report, &game);
                    (void)escape_battle(&game);
                }
                if (event != GAME_EVENT_ERROR ||
                    old_x != game.player_x || old_y != game.player_y)
                    break;
            }
            {
                size_t field_index;
                for (field_index = 0u;
                     field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
                    const pleb_field_enemy_def *definition =
                        &PLEB_FIELD_ENEMIES[field_index];
                    const pleb_field_enemy_state *field =
                        &game.field_enemies[field_index];
                    field_replay_record_mode(report, field);
                    if (field_enemy_active(field) &&
                        field_cell_reserved(
                            definition->area, field->x, field->y))
                        return fail_test(
                            error, error_size,
                            "field enemy occupied a transition or object cell");
                }
            }
            if (!game_validate(&game, error, error_size))
                return false;
            report->safety_samples++;
        }
    }
    return true;
}

static bool followers_regrouped(const game_state *game)
{
    int slot;
    if (!game) return false;
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (follower_slot_active(game, slot) &&
            (game->followers[slot].x != game->player_x ||
             game->followers[slot].y != game->player_y))
            return false;
    return true;
}

enum {
    FIELD_FUZZ_SEED_COUNT = 256,
    FIELD_FUZZ_ACTIONS_PER_SEED = 512,
    FIELD_FUZZ_TRANSITION_CYCLES = 256,
    FIELD_FUZZ_TRANSITION_INTERVAL = 97,
    FIELD_FUZZ_ROUNDTRIP_INTERVAL = 64,
    FIELD_FUZZ_TRAP_INTERVAL = 16,
    FIELD_FUZZ_EXPECTED_DEFERRALS = 118
};

static uint32_t field_fuzz_random(uint32_t *state)
{
    if (!state) return UINT32_C(0);
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static bool field_fuzz_roundtrip(
    game_state *game, pleb_field_replay_report *report,
    char *error, size_t error_size)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    game_state restored;
    if (!game || !report ||
        game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !game_validate(&restored, error, error_size) ||
        game_save_encode(&restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(payload, restored_payload, sizeof payload) != 0)
        return fail_test(
            error, error_size,
            "field fuzz state did not round-trip atomically");
    *game = restored;
    report->fuzz_roundtrips++;
    report->hash = replay_hash_step(
        report->hash, kilixstate_crc32(payload, sizeof payload));
    return true;
}

static bool field_fuzz_escape_available(const game_state *game)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    int direction;
    if (!game || game->mode != GAME_MODE_WORLD) return false;
    for (direction = 0; direction < 4; ++direction) {
        game_state probe = *game;
        int old_x = probe.player_x;
        int old_y = probe.player_y;
        game_event event = game_move(
            &probe, directions[direction][0], directions[direction][1]);
        if (event != GAME_EVENT_ERROR ||
            probe.player_x != old_x || probe.player_y != old_y ||
            probe.mode != GAME_MODE_WORLD)
            return true;
    }
    return false;
}

static bool field_spawn_loop_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    int field_index;
    if (!report) return false;
    for (field_index = 0;
         (size_t)field_index < PLEB_FIELD_ENEMY_COUNT;
         ++field_index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[field_index];
        game_state game;
        pleb_field_enemy_state *field;
        int initial_timer;
        int blocked_cycles;
        int sample;
        game_init(&game);
        isolate_field_enemy(&game, field_index);
        field = &game.field_enemies[field_index];
        initial_timer =
            1 + field_index % definition->respawn_steps;
        blocked_cycles = 3 + field_index % 5;
        field->mode = PLEB_FIELD_DESPAWN;
        field->wait_steps = 0;
        field->respawn_steps = initial_timer;
        if (!relocate_party(
                &game, definition->area,
                definition->x, definition->y) ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "field fuzz could not occupy a deferred spawn home");
        for (sample = 0;
             sample < initial_timer + blocked_cycles - 1;
             ++sample) {
            int previous_timer = field->respawn_steps;
            respawn_field_enemies(&game);
            if (previous_timer == 1) {
                if (field->mode != PLEB_FIELD_DESPAWN ||
                    field->respawn_steps != 1)
                    return fail_test(
                        error, error_size,
                        "occupied field spawn did not remain deferred");
                report->spawn_deferrals++;
            }
            if (!game_validate(&game, error, error_size))
                return false;
        }
        if (field->mode != PLEB_FIELD_DESPAWN ||
            field->respawn_steps != 1 ||
            !relocate_party(
                &game, definition->area,
                PLEB_AREAS[definition->area].start_x,
                PLEB_AREAS[definition->area].start_y))
            return fail_test(
                error, error_size,
                "field fuzz could not clear a deferred spawn home");
        respawn_field_enemies(&game);
        if (field->mode != PLEB_FIELD_IDLE ||
            field->respawn_steps != 0 ||
            field->x != definition->x || field->y != definition->y ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "field enemy did not recover after a blocked spawn loop");
        report->fuzz_respawns++;
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0x5a000000) |
            (uint32_t)(unsigned int)field_index << 8 |
            (uint32_t)(unsigned int)blocked_cycles);
    }
    return true;
}

static int field_fuzz_door_count(void)
{
    int count = 0;
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if (PLEB_OBJECTS[index].script == PLEB_SCRIPT_DOOR)
            count++;
    return count;
}

static int field_fuzz_door_at(int ordinal)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        if (PLEB_OBJECTS[index].script != PLEB_SCRIPT_DOOR)
            continue;
        if (ordinal == 0) return (int)index;
        ordinal--;
    }
    return -1;
}

static bool field_fuzz_prepare_party(game_state *game, int variant)
{
    const pleb_movement_mode_def *scooter =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (!game || !scooter || !travel) return false;
    game->story_stage = 5;
    if (scooter && scooter->required_item >= 0)
        game->group_inventory[scooter->required_item] = 1;
    if (travel && travel->required_item >= 0)
        game->group_inventory[travel->required_item] = 1;
    game->known_destinations = destination_mask_all();
    game->selected_destination = 0;
    game->reduced_motion = (variant & 8) != 0;
    if ((variant & 1) != 0 &&
        !game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    if ((variant & 2) != 0 &&
        !game_guest_join(
            game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return false;
    if ((variant & 4) != 0 &&
        !game_party_leave(game, PLEB_ROLE_ODDBALL))
        return false;
    return
        (((game->joined_mask &
           (UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR)) != 0u) ==
         ((variant & 1) != 0)) &&
        (game->guest.active == ((variant & 2) != 0)) &&
        (((game->joined_mask &
           (UINT32_C(1) << (unsigned int)PLEB_ROLE_ODDBALL)) != 0u) ==
         ((variant & 4) == 0));
}

static bool field_transition_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    int door_count = field_fuzz_door_count();
    int cycle;
    if (!report || door_count < 1) return false;
    for (cycle = 0; cycle < FIELD_FUZZ_TRANSITION_CYCLES; ++cycle) {
        game_state game;
        const pleb_area_def *landing = NULL;
        uint32_t previous_serial;
        int expected_area = -1;
        int expected_x = -1;
        int expected_y = -1;
        int kind = cycle % 3;
        int update;
        game_init(&game);
        if (!field_fuzz_prepare_party(&game, cycle))
            return fail_test(
                error, error_size,
                "field transition fuzz could not prepare a party shape");
        if (kind == 0) {
            int door_index =
                field_fuzz_door_at((cycle / 3) % door_count);
            const pleb_object_def *door = pleb_object(door_index);
            if (!door ||
                !relocate_party(
                    &game, door->area, door->x, door->y))
                return fail_test(
                    error, error_size,
                    "field transition fuzz could not stage a door");
            if (door->area == 0 && (cycle & 16) != 0 &&
                game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
                return fail_test(
                    error, error_size,
                    "field transition fuzz could not mount before a door");
            previous_serial = game.event_serial;
            if (resolve_object(&game, door_index) != GAME_EVENT_DOOR)
                return fail_test(
                    error, error_size,
                    "field transition fuzz door did not resolve");
            expected_area = door->target_area;
            expected_x = door->target_x;
            expected_y = door->target_y;
        } else if (kind == 1) {
            int source =
                cycle % (int)PLEB_AREA_COUNT;
            int destination_count = fast_travel_destination_count();
            int destination = destination_count > 0 ?
                fast_travel_destination_at(
                    (cycle / 3 + source + 1) % destination_count) :
                -1;
            const pleb_area_def *source_area = pleb_area(source);
            if (!source_area || destination_count < 1 ||
                destination < 0 ||
                !relocate_party(
                    &game, source,
                    source_area->start_x, source_area->start_y))
                return fail_test(
                    error, error_size,
                    "field transition fuzz could not stage travel");
            if (source == 0 && (cycle & 16) != 0 &&
                game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
                return fail_test(
                    error, error_size,
                    "field transition fuzz could not mount before travel");
            game.selected_destination = destination;
            previous_serial = game.event_serial;
            if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
                game_action(&game) != GAME_EVENT_DOOR)
                return fail_test(
                    error, error_size,
                    "field transition fuzz destination did not resolve");
            landing = pleb_area(destination);
            expected_area = destination;
            expected_x = landing ? landing->destination_x : -1;
            expected_y = landing ? landing->destination_y : -1;
        } else {
            int source =
                cycle % (int)PLEB_AREA_COUNT;
            const pleb_area_def *source_area = pleb_area(source);
            int member;
            if (!source_area ||
                !relocate_party(
                    &game, source,
                    source_area->destination_x,
                    source_area->destination_y) ||
                game_begin_group(&game, 0, -1) !=
                    GAME_EVENT_ENCOUNTER)
                return fail_test(
                    error, error_size,
                    "field transition fuzz could not stage recovery");
            game.checkpoint_area = source;
            game.checkpoint_x = source_area->start_x;
            game.checkpoint_y = source_area->start_y;
            previous_serial = game.event_serial;
            for (member = 0; member < PLEB_PARTY_COUNT; ++member)
                if ((game.joined_mask &
                     (UINT32_C(1) << (unsigned int)member)) != 0u) {
                    game.party[member].hp = 0;
                    game.party[member].target_hp = 0;
                }
            if (game.guest.active) game.guest.hp = 0;
            recover_party(&game);
            expected_area = source;
            expected_x = source_area->start_x;
            expected_y = source_area->start_y;
        }
        if (game.mode != GAME_MODE_WORLD ||
            game.return_mode != GAME_MODE_WORLD ||
            game.area != expected_area ||
            game.player_x != expected_x || game.player_y != expected_y ||
            game.movement_mode != PLEB_MOVEMENT_WALK ||
            game.event_serial != previous_serial + UINT32_C(1) ||
            game.transition_ticks != (game.reduced_motion ? 0 : 12) ||
            !followers_regrouped(&game) ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "field transition fuzz produced a corrupt landing");
        report->fuzz_transitions++;
        if (!field_fuzz_roundtrip(
                &game, report, error, error_size))
            return false;
        for (update = 0; update < 12; ++update)
            game_update(&game);
        if (game.transition_ticks != 0 ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "field transition fuzz did not settle safely");
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0x74000000) |
            (uint32_t)(unsigned int)kind << 20 |
            (uint32_t)(unsigned int)expected_area << 16 |
            (uint32_t)(unsigned int)(expected_x & 0xff) << 8 |
            (uint32_t)(unsigned int)(expected_y & 0xff));
    }
    return true;
}

static bool field_simulation_fuzz(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {0, 1}, {-1, 0}, {0, -1}
    };
    int seed_index;
    if (!report) return false;
    for (seed_index = 0;
         seed_index < FIELD_FUZZ_SEED_COUNT;
         ++seed_index) {
        game_state game;
        uint32_t decision =
            UINT32_C(0x9e3779b9) ^
            (uint32_t)(unsigned int)(seed_index + 1) *
                UINT32_C(0x85ebca6b);
        int initial_area =
            seed_index % (int)PLEB_AREA_COUNT;
        const pleb_area_def *area = pleb_area(initial_area);
        int action;
        game_init(&game);
        game.story_stage = seed_index % 6;
        game.rng = field_fuzz_random(&decision);
        game.reduced_motion = (seed_index & 1) != 0;
        if (((seed_index & 2) != 0 &&
             !game_party_join(&game, PLEB_ROLE_INVENTOR)) ||
            ((seed_index & 4) != 0 &&
             !game_guest_join(
                 &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER)) ||
            ((seed_index & 8) != 0 &&
             !game_party_leave(&game, PLEB_ROLE_ODDBALL)))
            return fail_test(
                error, error_size,
                "field fuzz could not prepare a party shape");
        if ((seed_index & 16) != 0)
            set_field_replay_level(&game, PLEB_MAX_LEVEL);
        if ((seed_index & 32) != 0)
            game.party[PLEB_ROLE_KID].condition =
                PLEB_CONDITION_DIZZY;
        if (!area ||
            !relocate_party(
                &game, initial_area, area->start_x, area->start_y) ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "field fuzz seed could not initialize");
        report->fuzz_seeds++;
        for (action = 0;
             action < FIELD_FUZZ_ACTIONS_PER_SEED;
             ++action) {
            bool was_despawn[PLEB_FIELD_ENEMY_SLOTS] = {false};
            unsigned int start;
            unsigned int attempt;
            size_t field_index;
            bool moved = false;
            if ((action + 1) % FIELD_FUZZ_TRANSITION_INTERVAL == 0) {
                uint32_t choice = field_fuzz_random(&decision);
                int destination =
                    (int)(choice % (uint32_t)PLEB_AREA_COUNT);
                const pleb_area_def *destination_area =
                    pleb_area(destination);
                int landing_x;
                int landing_y;
                if (!destination_area)
                    return fail_test(
                        error, error_size,
                        "field fuzz selected an invalid transition area");
                if ((choice & UINT32_C(0x100)) != 0u) {
                    landing_x = destination_area->destination_x;
                    landing_y = destination_area->destination_y;
                } else {
                    landing_x = destination_area->start_x;
                    landing_y = destination_area->start_y;
                }
                if (!transition_party(
                        &game, destination, landing_x, landing_y) ||
                    !followers_regrouped(&game))
                    return fail_test(
                        error, error_size,
                        "field fuzz transition failed to regroup the party");
                report->fuzz_transitions++;
            }
            if (action % FIELD_FUZZ_TRAP_INTERVAL == 0) {
                if (!field_fuzz_escape_available(&game))
                    return fail_test(
                        error, error_size,
                        "field fuzz found a trapped walkable cell");
                report->trap_checks++;
            }
            for (field_index = 0u;
                 field_index < PLEB_FIELD_ENEMY_COUNT;
                 ++field_index)
                was_despawn[field_index] =
                    game.field_enemies[field_index].mode ==
                    PLEB_FIELD_DESPAWN;
            start = field_fuzz_random(&decision) % UINT32_C(4);
            for (attempt = 0u; attempt < 4u; ++attempt) {
                unsigned int direction = (start + attempt) % 4u;
                int old_x = game.player_x;
                int old_y = game.player_y;
                game_event event = game_move(
                    &game, directions[direction][0],
                    directions[direction][1]);
                if (game.mode == GAME_MODE_ENCOUNTER) {
                    field_replay_record_contact(report, &game);
                    (void)escape_battle(&game);
                }
                if (event != GAME_EVENT_ERROR ||
                    old_x != game.player_x || old_y != game.player_y) {
                    moved = true;
                    break;
                }
            }
            if (!moved)
                return fail_test(
                    error, error_size,
                    "field fuzz could not leave a walkable cell");
            for (field_index = 0u;
                 field_index < PLEB_FIELD_ENEMY_COUNT;
                 ++field_index) {
                const pleb_field_enemy_state *field =
                    &game.field_enemies[field_index];
                if (was_despawn[field_index] &&
                    field_enemy_active(field))
                    report->fuzz_respawns++;
                field_replay_record_mode(report, field);
            }
            game_update(&game);
            if (!game_validate(&game, error, error_size))
                return false;
            report->fuzz_actions++;
            if ((action + 1) % FIELD_FUZZ_ROUNDTRIP_INTERVAL == 0 &&
                !field_fuzz_roundtrip(
                    &game, report, error, error_size))
                return false;
        }
        report->hash = replay_hash_step(
            report->hash,
            (uint32_t)(unsigned int)game.area << 24 |
            (uint32_t)(unsigned int)(game.player_x & 0xff) << 16 |
            (uint32_t)(unsigned int)(game.player_y & 0xff) << 8 |
            (game.rng & UINT32_C(0xff)));
    }
    return true;
}

static bool follower_replay_walk_to(
    game_state *game, int target_x, int target_y,
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    kilix_world_grid grid;
    kilix_world_search search;
    uint32_t heap[GAME_FIELD_CELL_COUNT];
    size_t positions[GAME_FIELD_CELL_COUNT];
    uint32_t distance[GAME_FIELD_CELL_COUNT];
    size_t previous[GAME_FIELD_CELL_COUNT];
    uint8_t closed[GAME_FIELD_CELL_COUNT];
    kilix_world_cell path[GAME_FIELD_CELL_COUNT];
    size_t path_count = 0u;
    size_t step;
    if (!game || !report ||
        !area_world_grid_init(game->area, &grid) ||
        kilix_world_search_bind(
            &search, heap, positions, distance, previous, closed,
            GAME_FIELD_CELL_COUNT) != KILIX_WORLD_OK ||
        kilix_world_find_path(
            &grid,
            (kilix_world_cell){
                (int32_t)game->player_x, (int32_t)game->player_y
            },
            (kilix_world_cell){(int32_t)target_x, (int32_t)target_y},
            &search, path, GAME_FIELD_CELL_COUNT, &path_count, NULL) !=
            KILIX_WORLD_OK ||
        path_count < 1u)
        return fail_test(error, error_size,
                         "follower stress path could not be built");
    for (step = 1u; step < path_count; ++step) {
        int dx = (int)path[step].x - game->player_x;
        int dy = (int)path[step].y - game->player_y;
        game_event event = game_move(game, dx, dy);
        if (event == GAME_EVENT_ERROR ||
            game->mode != GAME_MODE_WORLD ||
            !follower_train_valid(game) ||
            !game_validate(game, NULL, 0u))
            return fail_test(error, error_size,
                             "follower train failed on a narrow path");
        report->follower_steps++;
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0xf1000000) |
            (uint32_t)(unsigned int)(game->player_x & 0xff) << 8 |
            (uint32_t)(unsigned int)(game->player_y & 0xff));
    }
    return true;
}

static bool follower_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int waypoints[][2] = {
        {18, 9}, {18, 4}, {10, 4}, {10, 2},
        {2, 2}, {2, 7}, {10, 7}, {18, 7}, {2, 9}
    };
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int cycle;
    int slot;
    size_t waypoint;
    if (!report) return false;

    game_init(&game);
    game.area = 1;
    game.player_x = 2;
    game.player_y = 9;
    rejoin_followers(&game);
    {
        const pleb_hazard_def *condition_hazard =
            pleb_hazard_for_tile('?');
        if (!condition_hazard ||
            condition_hazard->protection_item < 0)
            return fail_test(error, error_size,
                             "follower route hazard protection is missing");
        game.group_inventory[condition_hazard->protection_item] = 1;
    }
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return fail_test(error, error_size,
                         "full follower train could not form");
    for (cycle = 0; cycle < 4; ++cycle) {
        if (game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_WORLD)
            return fail_test(error, error_size,
                             "follower train could not spread");
        report->follower_steps++;
    }
    if (game.player_x != 6 || game.player_y != 9 ||
        game.followers[PLEB_ROLE_PAL].x != 5 ||
        game.followers[PLEB_ROLE_ODDBALL].x != 4 ||
        game.followers[PLEB_ROLE_INVENTOR].x != 3 ||
        game.followers[PLEB_GUEST_FOLLOWER_SLOT].x != 2 ||
        !follower_train_valid(&game))
        return fail_test(error, error_size,
                         "followers did not form an ordered train");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_TRAIN;

    for (cycle = 0; cycle < 3; ++cycle)
        for (waypoint = 0u;
             waypoint < sizeof waypoints / sizeof waypoints[0];
             ++waypoint)
            if (!follower_replay_walk_to(
                    &game, waypoints[waypoint][0],
                    waypoints[waypoint][1],
                    report, error, error_size))
                return false;
    if (report->follower_steps < 128)
        return fail_test(error, error_size,
                         "follower narrow-path stress was incomplete");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_NARROW;

    if (!game_party_leave(&game, PLEB_ROLE_PAL) ||
        !follower_train_valid(&game) ||
        !game_party_join(&game, PLEB_ROLE_PAL) ||
        !follower_train_valid(&game) ||
        !game_guest_leave(&game) ||
        !follower_train_valid(&game) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        !follower_train_valid(&game) ||
        game.joined_mask != PLEB_PARTY_MASK)
        return fail_test(error, error_size,
                         "party changes broke follower ordering");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_LIFECYCLE;

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        get_u32(payload + 4u) != (uint32_t)GAME_SAVE_VERSION ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !follower_train_valid(&restored))
        return fail_test(error, error_size,
                         "follower train did not survive save/load");
    for (slot = 0; slot < PLEB_FOLLOWER_SLOTS; ++slot)
        if (restored.followers[slot].x != game.followers[slot].x ||
            restored.followers[slot].y != game.followers[slot].y ||
            restored.followers[slot].facing !=
                game.followers[slot].facing)
            return fail_test(error, error_size,
                             "follower save changed a trail cell");
    put_u32(payload + GAME_V11_USED_BYTES, UINT32_C(0));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "blocked follower save cell was accepted");
    report->follower_mask |= GAME_REPLAY_FOLLOWER_SAVE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return fail_test(error, error_size,
                         "transition follower train could not form");
    game.player_x = 4;
    game.player_y = 4;
    rejoin_followers(&game);
    for (cycle = 0; cycle < 32; ++cycle) {
        if (game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
            game_action(&game) != GAME_EVENT_DIALOGUE ||
            game_action(&game) != GAME_EVENT_DOOR ||
            game.area != 1 || game.player_x != 2 || game.player_y != 9 ||
            game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
            !followers_regrouped(&game) ||
            !game_validate(&game, NULL, 0u))
            return fail_test(error, error_size,
                             "followers failed an interior transition");
        report->follower_steps++;
        report->follower_transitions++;
        if (game_move(&game, 0, 1) == GAME_EVENT_ERROR ||
            game_action(&game) != GAME_EVENT_DIALOGUE ||
            game_action(&game) != GAME_EVENT_DOOR ||
            game.area != 0 || game.player_x != 4 || game.player_y != 4 ||
            game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
            !followers_regrouped(&game) ||
            !game_validate(&game, NULL, 0u))
            return fail_test(error, error_size,
                             "followers failed an exterior transition");
        report->follower_steps++;
        report->follower_transitions++;
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0xf2000000) |
            (uint32_t)(unsigned int)report->follower_transitions);
    }
    report->follower_mask |= GAME_REPLAY_FOLLOWER_TRANSITION;

    game_init(&game);
    isolate_field_enemy(&game, -1);
    game.field_enemies[0].respawn_steps = 2;
    game.player_x = 18;
    game.player_y = 3;
    rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game.followers[PLEB_ROLE_PAL].x !=
            PLEB_FIELD_ENEMIES[0].x ||
        game.followers[PLEB_ROLE_PAL].y !=
            PLEB_FIELD_ENEMIES[0].y ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_enemies[0].respawn_steps != 1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "field actor collided with a follower trail");
    report->follower_steps += 2;
    report->follower_mask |= GAME_REPLAY_FOLLOWER_COLLISION;
    return true;
}

static bool field_hazard_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    const pleb_hazard_def *damage = pleb_hazard_for_tile('!');
    const pleb_hazard_def *condition = pleb_hazard_for_tile('?');
    const pleb_hazard_def *cure = pleb_hazard_for_tile('+');
    game_state game;
    game_state restored;
    game_state clear;
    uint8_t payload[GAME_SAVE_BYTES];
    game_event event;
    int index;
    int step;
    if (!report || !damage || !condition || !cure ||
        damage->effect != PLEB_HAZARD_DAMAGE_CONDITION ||
        damage->condition != PLEB_CONDITION_CHILLED ||
        condition->effect != PLEB_HAZARD_CONDITION ||
        condition->condition != PLEB_CONDITION_DIZZY ||
        cure->effect != PLEB_HAZARD_CURE ||
        damage->protection_item < 0 ||
        condition->protection_item < 0)
        return fail_test(error, error_size,
                         "authored field hazard definitions are incomplete");

    game_init(&game);
    game.area = 1;
    game.player_x = 4;
    game.player_y = 9;
    rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER) ||
        game_move(&game, 1, 0) != GAME_EVENT_HIT)
        return fail_test(error, error_size,
                         "field damage hazard did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp !=
                game.party[index].max_hp - damage->power ||
            game.party[index].condition != PLEB_CONDITION_CHILLED)
            return fail_test(error, error_size,
                             "freezer runoff missed damage or CHILLED");
    if (game.guest.hp != game.guest.max_hp - damage->power ||
        !follower_train_valid(&game) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "field damage corrupted the traveling party");
    report->hazard_mask |= GAME_REPLAY_HAZARD_DAMAGE;

    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "party could not leave a field hazard");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].target_hp = game.party[index].max_hp;
        game.party[index].condition = PLEB_CONDITION_NONE;
    }
    game.guest.hp = game.guest.max_hp;
    game.party[PLEB_ROLE_KID].body = damage->protection_item;
    if (game_move(&game, 1, 0) != GAME_EVENT_HIT ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        !strstr(game.message, "1 protected"))
        return fail_test(error, error_size,
                         "equipped hazard protection was ignored");
    report->hazard_activations++;
    for (index = 1; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp !=
                game.party[index].max_hp - damage->power ||
            game.party[index].condition != PLEB_CONDITION_CHILLED)
            return fail_test(error, error_size,
                             "hazard protection leaked to another member");
    if (game.party[PLEB_ROLE_KID].condition != PLEB_CONDITION_NONE)
        return fail_test(error, error_size,
                         "Raincoat failed to block CHILLED");
    report->hazard_mask |= GAME_REPLAY_HAZARD_PROTECTION;

    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "protected party could not leave a hazard");
    game.party[PLEB_ROLE_KID].body = -1;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].target_hp = 2;
        game.party[index].condition = PLEB_CONDITION_NONE;
    }
    game.guest.hp = 2;
    if (game_move(&game, 1, 0) != GAME_EVENT_HIT ||
        game.guest.hp != 1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "field damage crossed the one-HP safety floor");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].target_hp != 1)
            return fail_test(error, error_size,
                             "core member crossed the hazard safety floor");
    report->hazard_mask |= GAME_REPLAY_HAZARD_SAFETY;

    game_init(&game);
    game.area = 1;
    game.player_x = 8;
    game.player_y = 9;
    rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_move(&game, 1, 0) != GAME_EVENT_STATUS)
        return fail_test(error, error_size,
                         "condition hazard did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition != PLEB_CONDITION_DIZZY)
            return fail_test(error, error_size,
                             "condition hazard missed a joined member");

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.player_x != 9 || restored.player_y != 9)
        return fail_test(error, error_size,
                         "field condition did not survive save/load");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (restored.party[index].condition != PLEB_CONDITION_DIZZY)
            return fail_test(error, error_size,
                             "saved field condition changed");
    report->hazard_mask |= GAME_REPLAY_HAZARD_SAVE;

    clear = restored;
    clear.area = 0;
    clear.player_x = 15;
    clear.player_y = 3;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        clear.party[index].condition = PLEB_CONDITION_NONE;
    rejoin_followers(&clear);
    isolate_field_enemy(&clear, 0);
    clear.field_enemies[0].x = 16;
    clear.field_enemies[0].y = 3;
    clear.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    set_field_replay_level(
        &clear,
        PLEB_FIELD_ENEMIES[0].flee_level +
        PLEB_FIELD_INSTANT_LEVEL_MARGIN);
    if (!game_field_instant_victory_eligible(
            &clear, 0, PLEB_ADVANTAGE_PARTY))
        return fail_test(error, error_size,
                         "safe encounter baseline was not instant");
    game = clear;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        game.party[index].condition = PLEB_CONDITION_DIZZY;
    if (game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_PARTY) ||
        game_move(&game, 0, -1) != GAME_EVENT_PARTY_ADVANTAGE ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_PARTY)
        return fail_test(error, error_size,
                         "field condition did not change encounter policy");
    report->hazard_mask |= GAME_REPLAY_HAZARD_ENCOUNTER;

    game = restored;
    game.party[PLEB_ROLE_PAL].condition = PLEB_CONDITION_INSPIRED;
    for (step = 0; step < 4; ++step) {
        event = game_move(&game, 0, -1);
        if (event == GAME_EVENT_ERROR)
            return fail_test(error, error_size,
                             "DIZZY control could not reach its cure route");
        if (step == 0 &&
            (game.player_x != 10 || game.player_y != 9))
            return fail_test(error, error_size,
                             "DIZZY did not rotate field control");
    }
    report->hazard_activations++;
    if (event != GAME_EVENT_HEAL ||
        game.player_x != 13 || game.player_y != 9)
        return fail_test(error, error_size,
                         "walking cure tile did not activate");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition !=
            (index == PLEB_ROLE_PAL ?
             PLEB_CONDITION_INSPIRED : PLEB_CONDITION_NONE))
            return fail_test(error, error_size,
                             "walking cure missed a joined member");
    if (game_move(&game, -1, 0) == GAME_EVENT_ERROR ||
        game.player_x != 12 || game.player_y != 9 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "cured controls did not return to normal");
    report->hazard_mask |=
        GAME_REPLAY_HAZARD_CONTROL | GAME_REPLAY_HAZARD_CURE;

    game_init(&game);
    game.area = 1;
    game.player_x = 8;
    game.player_y = 9;
    game.group_inventory[condition->protection_item] = 1;
    rejoin_followers(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_move(&game, 1, 0) != GAME_EVENT_CONFIRM)
        return fail_test(error, error_size,
                         "carried hazard protection did not activate");
    report->hazard_activations++;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (game.party[index].condition != PLEB_CONDITION_NONE)
            return fail_test(error, error_size,
                             "carried protection missed a joined member");

    report->hash = replay_hash_step(
        report->hash,
        UINT32_C(0xf3000000) |
        (uint32_t)(unsigned int)report->hazard_activations);
    return true;
}

static bool field_movement_replay_test(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    const pleb_movement_mode_def *walk =
        pleb_movement_mode_definition(PLEB_MOVEMENT_WALK);
    const pleb_movement_mode_def *mount =
        pleb_movement_mode_definition(PLEB_MOVEMENT_PARCEL_SCOOTER);
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    uint32_t old_steps;
    int old_area;
    int old_x;
    int old_y;
    if (!report || !walk || !mount || !travel ||
        walk->kind != PLEB_MOVEMENT_KIND_WALK ||
        walk->steps_per_input != 1 ||
        mount->kind != PLEB_MOVEMENT_KIND_MOUNT ||
        mount->steps_per_input != 2 ||
        mount->required_item < 0 ||
        travel->kind != PLEB_MOVEMENT_KIND_TRAVEL ||
        travel->steps_per_input != 0 ||
        travel->required_item < 0)
        return fail_test(error, error_size,
                         "authored movement modes are incomplete");

    game_init(&game);
    isolate_field_enemy(&game, -1);
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "scooter ignored its story eligibility");
    game.story_stage = mount->required_stage;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "scooter ignored its required item");
    game.group_inventory[mount->required_item] = 1;
    if (!relocate_party(
            &game, 1, PLEB_AREAS[1].destination_x,
            PLEB_AREAS[1].destination_y) ||
        game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "scooter ignored its authored area");
    if (!relocate_party(
            &game, 0, PLEB_AREAS[0].destination_x,
            PLEB_AREAS[0].destination_y))
        return fail_test(error, error_size,
                         "scooter eligibility could not return home");
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_DIZZY;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_ERROR)
        return fail_test(error, error_size,
                         "unsteady rider mounted the scooter");
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM ||
        game.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER)
        return fail_test(error, error_size,
                         "eligible rider could not mount the scooter");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_ELIGIBILITY;

    old_steps = game.steps;
    if (game_move(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game.player_x != 4 || game.player_y != 3 ||
        game.steps != old_steps + 2u ||
        game.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER ||
        !follower_train_valid(&game))
        return fail_test(error, error_size,
                         "scooter did not resolve two safe field cells");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_FAST_STEP;

    if (game_toggle_movement_mode(&game) != GAME_EVENT_CANCEL ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM)
        return fail_test(error, error_size,
                         "manual scooter dismount was not reversible");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_DISMOUNT;
    game.player_x = 17;
    game.player_y = 3;
    rejoin_followers(&game);
    old_steps = game.steps;
    if (game_move(&game, 1, 0) != GAME_EVENT_ERROR ||
        game.player_x != 18 || game.player_y != 3 ||
        game.steps != old_steps + 1u ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        !follower_train_valid(&game))
        return fail_test(error, error_size,
                         "scooter collision did not stop and dismount safely");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_COLLISION;

    game_init(&game);
    isolate_field_enemy(&game, -1);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !game_guest_join(
            &game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return fail_test(error, error_size,
                         "travel party could not assemble");
    game.story_stage = travel->required_stage;
    game.group_inventory[travel->required_item] = 1;
    if (game.known_destinations != UINT32_C(1) ||
        !relocate_party(
            &game, 1, PLEB_AREAS[1].destination_x,
            PLEB_AREAS[1].destination_y) ||
        !relocate_party(
            &game, 2, PLEB_AREAS[2].destination_x,
            PLEB_AREAS[2].destination_y) ||
        game.known_destinations != UINT32_C(7) ||
        game_destination_known(&game, 3))
        return fail_test(error, error_size,
                         "destination discovery did not require a visit");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_DISCOVERY;
    game.selected_destination = 2;
    if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_TRAVEL ||
        game_travel_move(&game, 1) != GAME_EVENT_CONFIRM ||
        game.selected_destination != 0 ||
        game_action(&game) != GAME_EVENT_DOOR ||
        game.mode != GAME_MODE_WORLD || game.area != 0 ||
        game.player_x != PLEB_AREAS[0].destination_x ||
        game.player_y != PLEB_AREAS[0].destination_y ||
        game.joined_mask != PLEB_PARTY_MASK || !game.guest.active ||
        !followers_regrouped(&game) ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "known destination travel did not land safely");
    report->travels++;
    report->movement_mask |= GAME_REPLAY_MOVEMENT_TRAVEL;

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.story_stage = travel->required_stage;
    game.group_inventory[travel->required_item] = 1;
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    old_area = game.area;
    old_x = game.player_x;
    old_y = game.player_y;
    if (game_toggle_travel(&game) != GAME_EVENT_NOTICE ||
        game.mode != GAME_MODE_WORLD ||
        game.area != old_area || game.player_x != old_x ||
        game.player_y != old_y)
        return fail_test(error, error_size,
                         "alerted enemy did not interrupt travel setup");
    game.field_enemies[0].mode = PLEB_FIELD_IDLE;
    if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM)
        return fail_test(error, error_size,
                         "safe destination fold did not open");
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    if (game_action(&game) != GAME_EVENT_NOTICE ||
        game.mode != GAME_MODE_WORLD ||
        game.area != old_area || game.player_x != old_x ||
        game.player_y != old_y)
        return fail_test(error, error_size,
                         "new threat did not interrupt open travel");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_INTERRUPT;

    game_init(&game);
    isolate_field_enemy(&game, -1);
    game.story_stage = travel->required_stage;
    game.group_inventory[mount->required_item] = 1;
    game.group_inventory[travel->required_item] = 1;
    game.known_destinations = UINT32_C(7);
    game.selected_destination = 2;
    if (game_toggle_movement_mode(&game) != GAME_EVENT_CONFIRM ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.movement_mode != PLEB_MOVEMENT_PARCEL_SCOOTER ||
        restored.known_destinations != UINT32_C(7) ||
        restored.selected_destination != 2 ||
        game_save_encode(&restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(payload, restored_payload, sizeof payload) != 0)
        return fail_test(error, error_size,
                         "mounted movement state did not round-trip");
    restored.selected_destination = 0;
    if (game_toggle_travel(&restored) != GAME_EVENT_CONFIRM ||
        game_travel_move(&restored, 1) != GAME_EVENT_CONFIRM ||
        restored.selected_destination != 1 ||
        game_save_encode(&restored, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&game, payload, sizeof payload) ||
        game.mode != GAME_MODE_TRAVEL ||
        game.movement_mode != PLEB_MOVEMENT_WALK ||
        game.known_destinations != UINT32_C(7) ||
        game.selected_destination != 1)
        return fail_test(error, error_size,
                         "open destination selection did not round-trip");
    put_u32(
        payload + GAME_V12_USED_BYTES,
        (uint32_t)PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    if (game_save_decode(&game, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid active travel movement was accepted");
    if (game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size,
                         "travel corruption fixture could not reset");
    put_u32(payload + GAME_V12_USED_BYTES + 4u, UINT32_C(0));
    if (game_save_decode(&game, payload, sizeof payload))
        return fail_test(error, error_size,
                         "empty destination discovery was accepted");
    if (game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size,
                         "destination corruption fixture could not reset");
    put_u32(payload + GAME_V12_USED_BYTES + 8u, UINT32_C(3));
    if (game_save_decode(&game, payload, sizeof payload))
        return fail_test(error, error_size,
                         "unknown selected destination was accepted");
    report->movement_mask |= GAME_REPLAY_MOVEMENT_SAVE;

    report->hash = replay_hash_step(
        report->hash,
        UINT32_C(0xf4000000) |
        (uint32_t)(unsigned int)report->travels);
    return true;
}

static bool field_regional_actor_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    static const int directions[4][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}
    };
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    size_t field_index;
    if (!report) return false;
    for (field_index = GAME_LEGACY_FIELD_ENEMY_SLOTS;
         field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[field_index];
        game_state game;
        game_state restored;
        uint32_t source_bit =
            UINT32_C(1) << (unsigned int)field_index;
        int direction;
        int dx = 0;
        int dy = 0;
        bool staged = false;
        game_event contact;
        game_init(&game);
        isolate_field_enemy(&game, (int)field_index);
        for (direction = 0; direction < 4; ++direction) {
            int candidate_x =
                definition->x - directions[direction][0];
            int candidate_y =
                definition->y - directions[direction][1];
            if (!tile_walkable_for_game(
                    &game, definition->area,
                    candidate_x, candidate_y) ||
                field_hazard_at(
                    definition->area,
                    candidate_x, candidate_y) ||
                field_cell_reserved(
                    definition->area,
                    candidate_x, candidate_y) ||
                !relocate_party(
                    &game, definition->area,
                    candidate_x, candidate_y))
                continue;
            dx = directions[direction][0];
            dy = directions[direction][1];
            staged = true;
            break;
        }
        if (!staged || !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "regional field actor has no safe contact approach");
        game.field_enemies[field_index].facing =
            field_facing_from_step(
                game.field_enemies[field_index].facing, -dx, -dy);
        contact = game_move(&game, dx, dy);
        if (contact == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER ||
            game.field_encounter_enemy != (int)field_index ||
            game.field_encounter_mask != source_bit ||
            game.encounter_group != pleb_field_enemy_group(
                (int)field_index, game.story_stage) ||
            game.field_enemies[field_index].mode !=
                PLEB_FIELD_DESPAWN ||
            game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.field_encounter_enemy != (int)field_index ||
            restored.field_encounter_mask != source_bit ||
            restored.encounter_group != pleb_field_enemy_group(
                (int)field_index, restored.story_stage) ||
            memcmp(
                restored.field_enemies, game.field_enemies,
                sizeof game.field_enemies) != 0 ||
            game_save_encode(&restored, roundtrip) !=
                GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "regional field actor %s contact=%d mode=%d "
                    "area=%d group=%d expected=%d mask=%08" PRIx32,
                    definition->id, contact, game.mode, game.area,
                    game.encounter_group,
                    pleb_field_enemy_group(
                        (int)field_index, game.story_stage),
                    game.field_encounter_mask);
            return false;
        }
        report->regional_actor_mask |= source_bit;
        report->regional_roundtrips++;
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0xe5000000) |
            (uint32_t)(unsigned int)field_index << 8 |
            (uint32_t)(unsigned int)definition->area << 4 |
            (uint32_t)(unsigned int)pleb_field_enemy_group(
                (int)field_index, game.story_stage));
    }
    return true;
}

static bool field_group_pool_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    bool represented[PLEB_GROUP_COUNT];
    size_t field_index;
    size_t group_index;
    int ordinary_groups = 0;
    if (!report || PLEB_GROUP_COUNT == 0u) return false;
    (void)memset(represented, 0, sizeof represented);
    for (field_index = 0u;
         field_index < PLEB_FIELD_ENEMY_COUNT; ++field_index) {
        const pleb_field_enemy_def *field =
            &PLEB_FIELD_ENEMIES[field_index];
        int slot;
        for (slot = 0; slot < field->group_count; ++slot) {
            int selected = pleb_field_enemy_group(
                (int)field_index, slot);
            const pleb_group_def *group = pleb_group(selected);
            if (selected != field->groups[slot] || !group ||
                group->boss) {
                if (error && error_size)
                    (void)snprintf(
                        error, error_size,
                        "field actor %s pool slot %d is invalid",
                        field->id, slot);
                return false;
            }
            represented[selected] = true;
            report->field_group_slots++;
            report->hash = replay_hash_step(
                report->hash,
                UINT32_C(0xe6000000) |
                (uint32_t)(unsigned int)field_index << 12 |
                (uint32_t)(unsigned int)slot << 8 |
                (uint32_t)(unsigned int)selected);
        }
    }
    for (group_index = 0u;
         group_index < PLEB_GROUP_COUNT; ++group_index) {
        if (PLEB_GROUPS[group_index].boss) continue;
        ordinary_groups++;
        if (!represented[group_index]) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "ordinary group %s is absent from field pools",
                    PLEB_GROUPS[group_index].id);
            return false;
        }
        report->pooled_groups++;
    }
    return report->pooled_groups == ordinary_groups;
}

static bool field_interior_replay(
    pleb_field_replay_report *report, char *error, size_t error_size)
{
    const pleb_movement_mode_def *travel =
        pleb_movement_mode_definition(PLEB_MOVEMENT_MOON_TOKEN_FOLD);
    size_t area_index;
    if (!report || !travel || travel->required_item < 0) return false;
    for (area_index = 0u; area_index < PLEB_AREA_COUNT; ++area_index) {
        const pleb_area_def *area = &PLEB_AREAS[area_index];
        const pleb_object_def *entry = NULL;
        const pleb_object_def *exit = NULL;
        game_state game;
        game_state restored;
        uint8_t payload[GAME_SAVE_BYTES];
        uint8_t roundtrip[GAME_SAVE_BYTES];
        uint32_t expected_destinations;
        int entry_index = -1;
        int exit_index = -1;
        int room_interactions = 0;
        size_t object_index;
        if (!area->public_interior) continue;
        report->public_interiors++;
        if (area->major_region) continue;
        for (object_index = 0u;
             object_index < PLEB_OBJECT_COUNT; ++object_index) {
            const pleb_object_def *object = &PLEB_OBJECTS[object_index];
            if (object->script == PLEB_SCRIPT_DOOR &&
                object->target_area == (int)area_index &&
                object->area == area->region) {
                if (entry) return fail_test(
                    error, error_size,
                    "public interior has more than one exterior entrance");
                entry = object;
                entry_index = (int)object_index;
            }
            if (object->area != (int)area_index) continue;
            room_interactions++;
            if (object->script == PLEB_SCRIPT_DOOR &&
                object->target_area == area->region) {
                if (exit) return fail_test(
                    error, error_size,
                    "public interior has more than one regional exit");
                exit = object;
                exit_index = (int)object_index;
            }
        }
        if (!entry || !exit || entry_index < 0 || exit_index < 0 ||
            room_interactions < 6)
            return fail_test(
                error, error_size,
                "public interior is missing a door or interaction set");

        game_init(&game);
        game.story_stage = 20;
        game.group_inventory[travel->required_item] = 1;
        if (!relocate_party(
                &game, entry->area, exit->target_x, exit->target_y) ||
            game_action(&game) == GAME_EVENT_ERROR) {
            return fail_test(
                error, error_size,
                "public interior entrance could not be approached");
        }
        finish_dialogue(&game);
        expected_destinations =
            UINT32_C(1) |
            (UINT32_C(1) << (unsigned int)area->region);
        if (game.mode != GAME_MODE_WORLD ||
            game.area != (int)area_index ||
            game.player_x != entry->target_x ||
            game.player_y != entry->target_y ||
            game.known_destinations != expected_destinations ||
            game_destination_known(&game, (int)area_index) ||
            !followers_regrouped(&game)) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "public interior %s entrance identity "
                    "area=%d position=%d,%d known=%08" PRIx32,
                    area->id, game.area, game.player_x, game.player_y,
                    game.known_destinations);
            return false;
        }
        report->interior_interactions++;

        for (object_index = 0u;
             object_index < PLEB_OBJECT_COUNT; ++object_index) {
            const pleb_object_def *object = &PLEB_OBJECTS[object_index];
            if (object->area != (int)area_index ||
                object->script == PLEB_SCRIPT_DOOR)
                continue;
            if (!interact_object_for_test(
                    &game, (int)object_index) ||
                (game.mode == GAME_MODE_ENCOUNTER &&
                 !settle_test_battle(&game)) ||
                game.mode != GAME_MODE_WORLD ||
                game.area != (int)area_index)
                return fail_test(
                    error, error_size,
                    "public interior interaction did not resolve");
            if (object->script == PLEB_SCRIPT_BOSS)
                report->interior_battles++;
            report->interior_interactions++;
        }

        game.selected_destination = area->region;
        if (game_toggle_travel(&game) != GAME_EVENT_CONFIRM ||
            game.mode != GAME_MODE_TRAVEL ||
            game_toggle_travel(&game) != GAME_EVENT_CANCEL ||
            game.mode != GAME_MODE_WORLD ||
            game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            !game_validate(&restored, error, error_size) ||
            game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0)
            return fail_test(
                error, error_size,
                "public interior travel or save round-trip failed");
        game = restored;
        if (!interact_object_for_test(&game, exit_index) ||
            game.mode != GAME_MODE_WORLD ||
            game.area != area->region ||
            game.player_x != exit->target_x ||
            game.player_y != exit->target_y ||
            !followers_regrouped(&game) ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "public interior exit did not restore its region");
        report->interior_interactions++;
        report->interior_roundtrips++;
        report->hash = replay_hash_step(
            report->hash,
            UINT32_C(0x1a000000) |
            (uint32_t)(unsigned int)area_index << 8 |
            (uint32_t)(unsigned int)room_interactions);
        report->hash = replay_hash_step(
            report->hash, kilixstate_crc32(payload, sizeof payload));
    }
    return true;
}

bool game_field_replay_test(pleb_field_replay_report *report,
                            char *error, size_t error_size)
{
    const uint32_t expected_behaviors =
        (UINT32_C(1) << PLEB_FIELD_MODE_COUNT) - UINT32_C(1);
    const uint32_t expected_advantages =
        (UINT32_C(1) << PLEB_ADVANTAGE_COUNT) - UINT32_C(1);
    const uint32_t expected_joins =
        GAME_REPLAY_JOIN_RANGE | GAME_REPLAY_JOIN_WALL |
        GAME_REPLAY_JOIN_CAP | GAME_REPLAY_JOIN_INCOMPATIBLE |
        GAME_REPLAY_JOIN_CLEANUP;
    const uint32_t expected_instants =
        GAME_REPLAY_INSTANT_ELIGIBLE |
        GAME_REPLAY_INSTANT_LOW_LEVEL |
        GAME_REPLAY_INSTANT_DANGEROUS |
        GAME_REPLAY_INSTANT_STATUS |
        GAME_REPLAY_INSTANT_BOSS |
        GAME_REPLAY_INSTANT_AMBUSH |
        GAME_REPLAY_INSTANT_REWARDS;
    const uint32_t expected_regional_actors =
        ((UINT32_C(1) << (unsigned int)PLEB_FIELD_ENEMY_COUNT) -
         UINT32_C(1)) &
        ~((UINT32_C(1) <<
           (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS) -
          UINT32_C(1));
    const uint32_t expected_followers =
        GAME_REPLAY_FOLLOWER_TRAIN |
        GAME_REPLAY_FOLLOWER_NARROW |
        GAME_REPLAY_FOLLOWER_LIFECYCLE |
        GAME_REPLAY_FOLLOWER_TRANSITION |
        GAME_REPLAY_FOLLOWER_SAVE |
        GAME_REPLAY_FOLLOWER_COLLISION;
    const uint32_t expected_hazards =
        GAME_REPLAY_HAZARD_DAMAGE |
        GAME_REPLAY_HAZARD_CONTROL |
        GAME_REPLAY_HAZARD_PROTECTION |
        GAME_REPLAY_HAZARD_CURE |
        GAME_REPLAY_HAZARD_ENCOUNTER |
        GAME_REPLAY_HAZARD_SAFETY |
        GAME_REPLAY_HAZARD_SAVE;
    const uint32_t expected_movement =
        GAME_REPLAY_MOVEMENT_ELIGIBILITY |
        GAME_REPLAY_MOVEMENT_FAST_STEP |
        GAME_REPLAY_MOVEMENT_COLLISION |
        GAME_REPLAY_MOVEMENT_DISMOUNT |
        GAME_REPLAY_MOVEMENT_DISCOVERY |
        GAME_REPLAY_MOVEMENT_TRAVEL |
        GAME_REPLAY_MOVEMENT_INTERRUPT |
        GAME_REPLAY_MOVEMENT_SAVE;
    pleb_field_replay_report result = {0};
    game_state game;
    game_state legacy;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int old_x;
    int old_y;
    int old_distance;
    int old_cash;
    int old_xp;
    int old_item;
    int guard;
    game_event event;
    result.hash = UINT32_C(2166136261);

    game_init(&game);
    isolate_field_enemy(&game, 0);
    field_replay_record_mode(&result, &game.field_enemies[0]);
    (void)advance_field_enemies(&game);
    (void)advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_PATROL)
        return fail_test(error, error_size,
                         "idle field enemy did not enter patrol");
    field_replay_record_mode(&result, &game.field_enemies[0]);
    old_x = game.field_enemies[0].x;
    old_y = game.field_enemies[0].y;
    (void)advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_IDLE ||
        (game.field_enemies[0].x == old_x &&
         game.field_enemies[0].y == old_y))
        return fail_test(error, error_size,
                         "field patrol did not take a deterministic step");

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 14;
    game.player_y = 3;
    event = advance_field_enemies(&game);
    if (event != GAME_EVENT_NOTICE ||
        game.field_enemies[0].mode != PLEB_FIELD_NOTICE)
        return fail_test(error, error_size,
                         "field notice tell did not trigger");
    field_replay_record_mode(&result, &game.field_enemies[0]);
    (void)advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_CHASE)
        return fail_test(error, error_size,
                         "field notice did not become a chase");
    field_replay_record_mode(&result, &game.field_enemies[0]);
    old_distance = field_distance(
        game.field_enemies[0].x, game.field_enemies[0].y,
        game.player_x, game.player_y);
    (void)advance_field_enemies(&game);
    if (field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.player_x, game.player_y) >= old_distance)
        return fail_test(error, error_size,
                         "field chase did not close path distance");

    game_init(&game);
    isolate_field_enemy(&game, 0);
    set_field_replay_level(&game, PLEB_FIELD_ENEMIES[0].flee_level);
    game.player_x = 14;
    game.player_y = 3;
    if (advance_field_enemies(&game) != GAME_EVENT_NOTICE ||
        game.field_enemies[0].mode != PLEB_FIELD_FLEE)
        return fail_test(error, error_size,
                         "strong party did not trigger field avoidance");
    field_replay_record_mode(&result, &game.field_enemies[0]);
    old_distance = field_distance(
        game.field_enemies[0].x, game.field_enemies[0].y,
        game.player_x, game.player_y);
    (void)advance_field_enemies(&game);
    if (field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.player_x, game.player_y) <= old_distance)
        return fail_test(error, error_size,
                         "fleeing field enemy did not increase distance");
    game.player_x = 2;
    game.player_y = 3;
    (void)advance_field_enemies(&game);
    if (game.field_enemies[0].mode != PLEB_FIELD_RETURN)
        return fail_test(error, error_size,
                         "field enemy did not return after losing notice");
    field_replay_record_mode(&result, &game.field_enemies[0]);
    for (guard = 0; guard < 32 &&
         (game.field_enemies[0].mode != PLEB_FIELD_IDLE ||
          game.field_enemies[0].x != PLEB_FIELD_ENEMIES[0].x ||
          game.field_enemies[0].y != PLEB_FIELD_ENEMIES[0].y); ++guard)
        (void)advance_field_enemies(&game);
    if (guard >= 32)
        return fail_test(error, error_size,
                         "returning field enemy did not reach its home");

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    event = game_move(&game, 1, 0);
    if (event != GAME_EVENT_PARTY_ADVANTAGE ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_PARTY ||
        game.field_encounter_enemy != 0 ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN)
        return fail_test(error, error_size,
                         "rear player contact did not grant party opening");
    field_replay_record_contact(&result, &game);
    field_replay_record_mode(&result, &game.field_enemies[0]);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_encounter_enemy != 0 ||
        restored.field_encounter_mask != UINT32_C(1) ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.encounter_advantage != PLEB_ADVANTAGE_PARTY ||
        restored.encounter_cash_reward != PLEB_GROUPS[0].cash ||
        restored.encounter_xp_reward != PLEB_GROUPS[0].xp ||
        game_save_encode(&restored, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size,
                         "field encounter did not round-trip atomically");
    (void)escape_battle(&restored);
    restored.player_x = 2;
    restored.player_y = 3;
    restored.field_enemies[0].respawn_steps = 1;
    (void)advance_field_enemies(&restored);
    if (restored.field_enemies[0].mode != PLEB_FIELD_IDLE ||
        restored.field_enemies[0].x != PLEB_FIELD_ENEMIES[0].x ||
        restored.field_enemies[0].y != PLEB_FIELD_ENEMIES[0].y ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0)
        return fail_test(error, error_size,
                         "despawned field enemy did not safely respawn");
    result.respawns++;

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[0].facing = GAME_PLAYER_LEFT;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_NORMAL)
        return fail_test(error, error_size,
                         "front field contact did not produce even opening");
    field_replay_record_contact(&result, &game);

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[0].facing = GAME_PLAYER_UP;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENCOUNTER ||
        game.encounter_advantage != PLEB_ADVANTAGE_NORMAL)
        return fail_test(error, error_size,
                         "side field contact did not produce even opening");
    field_replay_record_contact(&result, &game);

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 17;
    game.player_y = 3;
    game.player_facing = GAME_PLAYER_RIGHT;
    game.field_enemies[0].x = 15;
    game.field_enemies[0].y = 3;
    game.field_enemies[0].facing = GAME_PLAYER_RIGHT;
    game.field_enemies[0].mode = PLEB_FIELD_CHASE;
    if (advance_field_enemies(&game) != GAME_EVENT_ENEMY_ADVANTAGE ||
        game.encounter_advantage != PLEB_ADVANTAGE_ENEMY ||
        game.field_encounter_enemy != 0)
        return fail_test(error, error_size,
                         "rear enemy contact did not grant enemy opening");
    field_replay_record_contact(&result, &game);

    game_init(&game);
    isolate_field_enemy(&game, 0);
    reset_field_enemy(&game, 1);
    set_field_replay_level(&game, 2);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[1].x = 13;
    game.field_enemies[1].y = 3;
    if (!game_field_enemies_can_join(&game, 0, 1) ||
        game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.enemy_count != PLEB_ENEMY_SLOTS ||
        game.enemies[0].kind != PLEB_GROUPS[0].enemies[0] ||
        game.enemies[1].kind != PLEB_GROUPS[0].enemies[1] ||
        game.enemies[2].kind != PLEB_GROUPS[1].enemies[0] ||
        game.field_encounter_enemy != 0 ||
        game.field_encounter_mask != UINT32_C(3) ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_enemies[1].mode != PLEB_FIELD_DESPAWN ||
        game.encounter_cash_reward !=
            PLEB_GROUPS[0].cash +
            proportional_group_reward(
                PLEB_GROUPS[1].cash, PLEB_GROUPS[1].enemy_count) ||
        game.encounter_xp_reward !=
            PLEB_GROUPS[0].xp +
            proportional_group_reward(
                PLEB_GROUPS[1].xp, PLEB_GROUPS[1].enemy_count))
        return fail_test(error, error_size,
                         "compatible nearby field enemy did not join");
    result.join_mask |= GAME_REPLAY_JOIN_RANGE;
    result.joins++;
    field_replay_record_contact(&result, &game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_encounter_mask != UINT32_C(3) ||
        restored.enemy_count != PLEB_ENEMY_SLOTS ||
        restored.encounter_cash_reward != game.encounter_cash_reward ||
        restored.encounter_xp_reward != game.encounter_xp_reward)
        return fail_test(error, error_size,
                         "joined field encounter did not round-trip");
    legacy = game;
    legacy.story_stage = 1;
    if (!game_validate(&legacy, error, error_size) ||
        game_save_encode(&legacy, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&legacy, payload, sizeof payload) ||
        legacy.story_stage != 1 ||
        legacy.encounter_group != 0 ||
        legacy.enemies[PLEB_ENEMY_SLOTS - 1].kind !=
            PLEB_GROUPS[1].enemies[0])
        return fail_test(
            error, error_size,
            "pre-pool joined field encounter did not remain loadable");
    old_cash = restored.cash;
    old_xp = restored.party[PLEB_ROLE_KID].xp;
    old_item = game_inventory_quantity(
        &restored, restored.active_member, 0);
    for (guard = 0; guard < restored.enemy_count; ++guard) {
        restored.enemies[guard].hp = 0;
        restored.enemies[guard].condition = PLEB_ENEMY_NORMAL;
    }
    if (complete_battle(&restored) != GAME_EVENT_VICTORY ||
        restored.mode != GAME_MODE_WORLD ||
        restored.cash != old_cash + 23 ||
        restored.party[PLEB_ROLE_KID].xp != old_xp + 24 ||
        game_inventory_quantity(
            &restored, restored.active_member, 0) != old_item + 1 ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0 ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.field_enemies[1].mode != PLEB_FIELD_DESPAWN ||
        !game_validate(&restored, error, error_size))
        return fail_test(error, error_size,
                         "joined field encounter cleanup or rewards failed");
    result.join_mask |= GAME_REPLAY_JOIN_CLEANUP;

    game_init(&game);
    game.field_enemies[0].x = 17;
    game.field_enemies[0].y = 3;
    game.field_enemies[1].x = 11;
    game.field_enemies[1].y = 3;
    if (field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) <=
            PLEB_FIELD_JOIN_RADIUS ||
        !field_cells_visible(
            &game, 0, game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) ||
        game_field_enemies_can_join(&game, 0, 1))
        return fail_test(error, error_size,
                         "out-of-range field enemy was allowed to join");
    result.join_mask |= GAME_REPLAY_JOIN_RANGE;

    game_init(&game);
    game.field_enemies[0].x = 4;
    game.field_enemies[0].y = 1;
    game.field_enemies[1].x = 4;
    game.field_enemies[1].y = 3;
    if (field_distance(
            game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) >
            PLEB_FIELD_JOIN_RADIUS ||
        field_cells_visible(
            &game, 0, game.field_enemies[0].x, game.field_enemies[0].y,
            game.field_enemies[1].x, game.field_enemies[1].y) ||
        game_field_enemies_can_join(&game, 0, 1))
        return fail_test(error, error_size,
                         "wall did not block field enemy joining");
    result.join_mask |= GAME_REPLAY_JOIN_WALL;

    game_init(&game);
    game.field_enemies[4].x = 13;
    game.field_enemies[4].y = 9;
    game.field_enemies[7].x = 17;
    game.field_enemies[7].y = 9;
    if (!field_join_geometry(&game, 4, 7) ||
        strcmp(
            PLEB_GROUPS[pleb_field_enemy_group(4, game.story_stage)]
                .join_family,
            PLEB_GROUPS[pleb_field_enemy_group(7, game.story_stage)]
                .join_family) != 0 ||
        PLEB_GROUPS[4].enemy_count != PLEB_ENEMY_SLOTS ||
        game_field_enemies_can_join(&game, 4, 7))
        return fail_test(error, error_size,
                         "full encounter ignored the joining cap");
    result.join_mask |= GAME_REPLAY_JOIN_CAP;

    game_init(&game);
    game.field_enemies[2].x = 5;
    game.field_enemies[2].y = 5;
    game.field_enemies[4].x = 9;
    game.field_enemies[4].y = 5;
    if (!field_join_geometry(&game, 2, 4) ||
        strcmp(PLEB_GROUPS[2].join_family,
               PLEB_GROUPS[4].join_family) == 0 ||
        game_field_enemies_can_join(&game, 2, 4))
        return fail_test(error, error_size,
                         "incompatible field groups were allowed to join");
    result.join_mask |= GAME_REPLAY_JOIN_INCOMPATIBLE;

    game_init(&game);
    isolate_field_enemy(&game, 0);
    set_field_replay_level(
        &game, PLEB_FIELD_ENEMIES[0].flee_level +
                   PLEB_FIELD_INSTANT_LEVEL_MARGIN - 1);
    if (game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_NORMAL))
        return fail_test(error, error_size,
                         "underleveled party received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_LOW_LEVEL;

    set_field_replay_level(
        &game, PLEB_FIELD_ENEMIES[0].flee_level +
                   PLEB_FIELD_INSTANT_LEVEL_MARGIN);
    if (!game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_NORMAL) ||
        game_field_instant_victory_eligible(
            &game, 0, PLEB_ADVANTAGE_ENEMY))
        return fail_test(error, error_size,
                         "instant victory level or ambush formula failed");
    result.instant_mask |=
        GAME_REPLAY_INSTANT_ELIGIBLE |
        GAME_REPLAY_INSTANT_AMBUSH;
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    old_cash = game.cash;
    old_xp = game.party[PLEB_ROLE_KID].xp;
    old_item = game_inventory_quantity(
        &game, PLEB_ROLE_KID, 0);
    if (game_move(&game, 1, 0) !=
            GAME_EVENT_INSTANT_VICTORY ||
        game.mode != GAME_MODE_WORLD ||
        game.player_x != 16 || game.player_y != 3 ||
        game.steps != 1u ||
        game.cash != old_cash + PLEB_GROUPS[0].cash ||
        game.party[PLEB_ROLE_KID].xp !=
            old_xp + PLEB_GROUPS[0].xp ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, 0) != old_item + 1 ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_VICTORY ||
        game.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        game.field_encounter_enemy != -1 ||
        game.field_encounter_mask != UINT32_C(0) ||
        game.encounter_group != -1 ||
        !game_validate(&game, error, error_size))
        return fail_test(error, error_size,
                         "instant field victory did not grant safe rewards");
    result.instant_mask |= GAME_REPLAY_INSTANT_REWARDS;
    result.instant_victories++;

    game_init(&game);
    set_field_replay_level(&game, PLEB_MAX_LEVEL);
    if (game_field_instant_victory_eligible(
            &game, 2, PLEB_ADVANTAGE_NORMAL))
        return fail_test(error, error_size,
                         "dangerous group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_DANGEROUS;
    if (game_field_instant_victory_eligible(
            &game, 1, PLEB_ADVANTAGE_NORMAL))
        return fail_test(error, error_size,
                         "status-critical group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_STATUS;
    if (group_allows_instant_victory(pleb_group(5)))
        return fail_test(error, error_size,
                         "boss group received instant victory");
    result.instant_mask |= GAME_REPLAY_INSTANT_BOSS;

    game_init(&game);
    isolate_field_enemy(&game, 0);
    reset_field_enemy(&game, 1);
    set_field_replay_level(&game, PLEB_MAX_LEVEL);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[1].x = 13;
    game.field_enemies[1].y = 3;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.field_encounter_mask != UINT32_C(3))
        return fail_test(error, error_size,
                         "status-critical join did not block instant victory");
    result.joins++;
    (void)escape_battle(&game);

    game_init(&game);
    game.field_enemies[0].x = PLEB_AREAS[0].start_x;
    game.field_enemies[0].y = PLEB_AREAS[0].start_y;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "reserved transition accepted a field enemy");
    game_init(&game);
    game.player_x = 2;
    game.player_y = 3;
    game.field_enemies[0].x = 10;
    game.field_enemies[0].y = 3;
    game.field_enemies[1].x = 10;
    game.field_enemies[1].y = 3;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "overlapping field enemies were accepted");
    game_init(&game);
    game.field_encounter_enemy = 0;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "inactive field encounter link was accepted");
    game_init(&game);
    isolate_field_enemy(&game, 0);
    reset_field_enemy(&game, 1);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    game.field_enemies[1].x = 13;
    game.field_enemies[1].y = 3;
    if (game_move(&game, 1, 0) != GAME_EVENT_ENEMY_JOIN)
        return fail_test(error, error_size,
                         "joined-link corruption setup failed");
    game.field_encounter_mask = UINT32_C(1);
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "partial joined encounter link was accepted");
    game_init(&game);
    game.field_enemies[0].x = 1;
    game.field_enemies[0].y = 10;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "field enemy outside its leash was accepted");

    game_init(&game);
    isolate_field_enemy(&game, 0);
    game.player_x = 15;
    game.player_y = 3;
    game.field_enemies[0].x = 16;
    game.field_enemies[0].y = 3;
    old_x = game.player_x;
    old_y = game.player_y;
    for (guard = 0; guard < PLEB_PARTY_COUNT; ++guard)
        if ((game.joined_mask &
             (UINT32_C(1) << (unsigned int)guard)) != 0u) {
            game.party[guard].hp = 0;
            game.party[guard].target_hp = 0;
        }
    if (game_move(&game, 1, 0) != GAME_EVENT_NONE ||
        game.player_x != old_x || game.player_y != old_y ||
        game.field_enemies[0].mode == PLEB_FIELD_DESPAWN)
        return fail_test(error, error_size,
                         "failed field encounter did not roll back contact");

    game_init(&game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size,
                         "legacy overlap migration setup failed");
    put_u32(payload + 4u, GAME_V9_VERSION);
    put_u32(payload + 12u, (uint32_t)PLEB_FIELD_ENEMIES[0].x);
    put_u32(payload + 16u, (uint32_t)PLEB_FIELD_ENEMIES[0].y);
    (void)memset(payload + GAME_V9_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V9_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.player_x != PLEB_FIELD_ENEMIES[0].x ||
        restored.player_y != PLEB_FIELD_ENEMIES[0].y ||
        restored.field_enemies[0].mode != PLEB_FIELD_DESPAWN ||
        restored.field_enemies[0].respawn_steps != 1 ||
        restored.field_encounter_enemy != -1 ||
        restored.field_encounter_mask != UINT32_C(0) ||
        restored.encounter_cash_reward != 0 ||
        restored.encounter_xp_reward != 0)
        return fail_test(error, error_size,
                         "legacy field-home overlap was not deferred");

    game_init(&game);
    if (!relocate_party(
            &game,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].area,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].x,
            PLEB_FIELD_ENEMIES[GAME_LEGACY_FIELD_ENEMY_SLOTS].y))
        return fail_test(
            error, error_size,
            "v18 regional actor migration could not stage its landing");
    game.field_enemies[GAME_LEGACY_FIELD_ENEMY_SLOTS].mode =
        PLEB_FIELD_DESPAWN;
    game.field_enemies[GAME_LEGACY_FIELD_ENEMY_SLOTS].respawn_steps = 1;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "v18 regional actor migration could not encode its prefix");
    put_u32(payload + 4u, GAME_V18_VERSION);
    (void)memset(
        payload + GAME_V18_USED_BYTES, 0,
        GAME_SAVE_BYTES - GAME_V18_USED_BYTES);
    if (!game_save_decode(&restored, payload, sizeof payload) ||
        restored.field_enemies[
            GAME_LEGACY_FIELD_ENEMY_SLOTS].mode !=
            PLEB_FIELD_DESPAWN ||
        restored.field_enemies[
            GAME_LEGACY_FIELD_ENEMY_SLOTS].respawn_steps != 1)
        return fail_test(
            error, error_size,
            "v18 regional actor home overlap was not deferred");
    put_u32(
        payload + GAME_V10_USED_BYTES,
        UINT32_C(1) <<
            (unsigned int)GAME_LEGACY_FIELD_ENEMY_SLOTS);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(
            error, error_size,
            "v18 accepted a participant outside its actor prefix");
    result.hash = replay_hash_step(
        result.hash, UINT32_C(0xe4180008));

    if (!follower_replay_test(&result, error, error_size) ||
        !field_hazard_replay_test(&result, error, error_size) ||
        !field_movement_replay_test(&result, error, error_size) ||
        !field_group_pool_replay(&result, error, error_size) ||
        !field_regional_actor_replay(&result, error, error_size) ||
        !field_interior_replay(&result, error, error_size) ||
        !field_replay_safety(&result, error, error_size) ||
        !field_spawn_loop_fuzz(&result, error, error_size) ||
        !field_transition_fuzz(&result, error, error_size) ||
        !field_simulation_fuzz(&result, error, error_size))
        return false;
    result.hash = replay_hash_step(result.hash, result.behavior_mask);
    result.hash = replay_hash_step(result.hash, result.advantage_mask);
    result.hash = replay_hash_step(result.hash, result.join_mask);
    result.hash = replay_hash_step(result.hash, result.instant_mask);
    result.hash = replay_hash_step(result.hash, result.follower_mask);
    result.hash = replay_hash_step(result.hash, result.hazard_mask);
    result.hash = replay_hash_step(result.hash, result.movement_mask);
    result.hash = replay_hash_step(
        result.hash, result.regional_actor_mask);
    result.hash = replay_hash_step(result.hash, (uint32_t)result.contacts);
    result.hash = replay_hash_step(result.hash, (uint32_t)result.joins);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.instant_victories);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.follower_steps);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.follower_transitions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.hazard_activations);
    result.hash = replay_hash_step(result.hash, (uint32_t)result.travels);
    result.hash = replay_hash_step(result.hash, (uint32_t)result.respawns);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.safety_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.fuzz_seeds);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.fuzz_actions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.fuzz_transitions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.fuzz_respawns);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.fuzz_roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.spawn_deferrals);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.trap_checks);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.regional_roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.field_group_slots);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.pooled_groups);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.public_interiors);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.interior_roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.interior_interactions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.interior_battles);
    if (result.behavior_mask != expected_behaviors ||
        result.advantage_mask != expected_advantages ||
        result.join_mask != expected_joins ||
        result.instant_mask != expected_instants ||
        result.follower_mask != expected_followers ||
        result.hazard_mask != expected_hazards ||
        result.movement_mask != expected_movement ||
        result.regional_actor_mask != expected_regional_actors ||
        result.contacts < 5 || result.joins != 2 ||
        result.instant_victories != 1 || result.respawns != 1 ||
        result.follower_steps < 128 ||
        result.follower_transitions != 64 ||
        result.hazard_activations != 6 ||
        result.travels != 1 ||
        result.safety_samples != (int)(PLEB_AREA_COUNT * 128u) ||
        result.fuzz_seeds != FIELD_FUZZ_SEED_COUNT ||
        result.fuzz_actions !=
            FIELD_FUZZ_SEED_COUNT * FIELD_FUZZ_ACTIONS_PER_SEED ||
        result.fuzz_transitions !=
            FIELD_FUZZ_TRANSITION_CYCLES +
            FIELD_FUZZ_SEED_COUNT *
                (FIELD_FUZZ_ACTIONS_PER_SEED /
                 FIELD_FUZZ_TRANSITION_INTERVAL) ||
        result.fuzz_respawns < (int)PLEB_FIELD_ENEMY_COUNT ||
        result.fuzz_roundtrips !=
            FIELD_FUZZ_TRANSITION_CYCLES +
            FIELD_FUZZ_SEED_COUNT *
                (FIELD_FUZZ_ACTIONS_PER_SEED /
                 FIELD_FUZZ_ROUNDTRIP_INTERVAL) ||
        result.spawn_deferrals != FIELD_FUZZ_EXPECTED_DEFERRALS ||
        result.regional_roundtrips !=
            (int)(PLEB_FIELD_ENEMY_COUNT -
                  GAME_LEGACY_FIELD_ENEMY_SLOTS) ||
        result.field_group_slots != 92 ||
        result.pooled_groups != 89 ||
        result.public_interiors != 30 ||
        result.interior_roundtrips != 27 ||
        result.interior_interactions != 201 ||
        result.interior_battles != 8 ||
        result.trap_checks !=
            FIELD_FUZZ_SEED_COUNT *
                ((FIELD_FUZZ_ACTIONS_PER_SEED +
                  FIELD_FUZZ_TRAP_INTERVAL - 1) /
                 FIELD_FUZZ_TRAP_INTERVAL) ||
        result.hash != GAME_EXPECTED_FIELD_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "field replay mismatch hash=%08" PRIx32
                " contacts=%d joins=%d instant=%d followers=%d/%d "
                "hazards=%d travel=%d respawns=%d fuzz=%d/%d/%d "
                "deferrals=%d traps=%d regional=%08" PRIx32 "/%d "
                "pools=%d/%d interiors=%d/%d/%d battles=%d",
                result.hash, result.contacts, result.joins,
                result.instant_victories, result.follower_steps,
                result.follower_transitions, result.hazard_activations,
                result.travels, result.respawns, result.fuzz_actions,
                result.fuzz_roundtrips, result.fuzz_respawns,
                result.spawn_deferrals, result.trap_checks,
                result.regional_actor_mask,
                result.regional_roundtrips,
                result.pooled_groups,
                result.field_group_slots,
                result.public_interiors,
                result.interior_roundtrips,
                result.interior_interactions,
                result.interior_battles);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

bool game_inventory_replay_test(pleb_inventory_replay_report *report,
                                char *error, size_t error_size)
{
    pleb_inventory_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    int legacy[PLEB_INVENTORY_COUNT] = {
        11, 12, 13, 14, 15, 16, 17, 18
    };
    int mustard = pleb_item_index("pocket_mustard");
    int dough = pleb_item_index("pocket_dough");
    int bread = pleb_item_index("pocket_bread");
    int broken = pleb_item_index("busted_beeper");
    int repaired = pleb_item_index("courtesy_beeper");
    int final_head = pleb_item_index("listening_crown");
    int rest_object = pleb_object_index("receipt_motel");
    int owner;
    int item;

    result.hash = UINT32_C(0x811c9dc5);
    if (mustard < 0 || dough < 0 || bread < 0 ||
        broken < 0 || repaired < 0 || final_head < 0 ||
        rest_object < 0)
        return fail_test(error, error_size,
                         "item lifecycle stable ids are missing");
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(error, error_size,
                         "inventory capacity setup could not join Beryl");
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
            if (!inventory_add(&game, owner, item, 1))
                return fail_test(error, error_size,
                                 "personal slot fill was rejected");
        result.operations += PLEB_PERSONAL_INVENTORY_SLOTS;
        result.capacity_samples++;
        if (game_inventory_used_slots(&game, owner) !=
                PLEB_PERSONAL_INVENTORY_SLOTS ||
            inventory_can_add(
                &game, owner, PLEB_PERSONAL_INVENTORY_SLOTS, 1))
            return fail_test(error, error_size,
                             "distinct personal stack exceeded capacity");
        result.capacity_samples++;
        if (!inventory_add(
                &game, owner, 0, PLEB_ITEM_STACK_LIMIT - 1) ||
            game_inventory_quantity(&game, owner, 0) !=
                PLEB_ITEM_STACK_LIMIT)
            return fail_test(error, error_size,
                             "existing stack did not use its remaining room");
        result.operations++;
        result.capacity_samples++;
        if (inventory_add(&game, owner, 0, 1))
            return fail_test(error, error_size,
                             "personal stack exceeded its quantity limit");
        (void)memset(
            game.personal_inventory[owner], 0,
            sizeof game.personal_inventory[owner]);
    }
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CAPACITY;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    game.personal_inventory[PLEB_ROLE_KID][0] = 2;
    game.personal_inventory[PLEB_ROLE_PAL][0] = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_GIVE) != GAME_EVENT_CONFIRM)
        return fail_test(error, error_size,
                         "GIVE verb could not select a recipient");
    if (game_menu_move(&game, 1, 0) != GAME_EVENT_CONFIRM ||
        game.inventory_target != PLEB_ROLE_ODDBALL ||
        game_menu_move(&game, -1, 0) != GAME_EVENT_CONFIRM ||
        game.inventory_target != PLEB_ROLE_PAL ||
        game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 1)
        return fail_test(error, error_size,
                         "personal item handoff was not atomic");
    result.operations += 4;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_PAL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_PAL]);
    for (item = 1; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 0)
        return fail_test(error, error_size,
                         "full-recipient handoff did not roll back");
    result.operations++;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_PAL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_PAL]);
    for (item = 0; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 0 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 2)
        return fail_test(error, error_size,
                         "full recipient rejected an existing stack");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_GIVE;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_DROP) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "DROP did not remove exactly one item");
    result.operations += 2;
    game.selected_item = 6;
    game.group_inventory[6] = 1;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.group_inventory[6] != 1)
        return fail_test(error, error_size,
                         "DROP mutated a protected group good");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_DROP;

    game.selected_item = 5;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_HELP) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "HELP changed inventory ownership");
    result.operations += 2;
    if (game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "inventory cancellation changed ownership");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_HELP;

    game_init(&game);
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_GIVE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 1)
        return fail_test(error, error_size,
                         "controller GIVE path did not transfer one item");
    result.controller_steps += 3;
    result.operations += 3;
    game.personal_inventory[PLEB_ROLE_PAL][0] = 0;
    for (item = 1; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 0)
        return fail_test(
            error, error_size,
            "controller full-recipient GIVE was not atomic");
    result.controller_steps++;
    result.operations++;
    game.group_inventory[6] = 1;
    if (game_apply_control(
            &game, PLEB_CONTROL_DROP) !=
            GAME_EVENT_CONFIRM)
        return fail_test(error, error_size,
                         "controller DROP verb was not selectable");
    result.controller_steps++;
    for (item = 0; item < 6; ++item) {
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) !=
                GAME_EVENT_CONFIRM)
            return fail_test(error, error_size,
                             "controller could not reach protected goods");
        result.controller_steps++;
    }
    if (game.selected_item != 6 ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.group_inventory[6] != 1)
        return fail_test(error, error_size,
                         "controller DROP mutated protected goods");
    result.controller_steps++;
    result.operations++;
    if (game_apply_control(
            &game, PLEB_CONTROL_HELP) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "controller HELP/cancel path changed inventory");
    result.controller_steps += 3;
    result.operations += 3;

    game_init(&game);
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game_apply_control(
            &game, PLEB_CONTROL_DROP) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game_apply_control(
            &game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return fail_test(error, error_size,
                         "controller USE/DROP path drifted");
    result.controller_steps += 6;
    result.operations += 6;

    game_init(&game);
    game.personal_inventory[PLEB_ROLE_KID][3] = 1;
    game.selected_item = 3;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != 3 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 0)
        return fail_test(error, error_size,
                         "controller EQUIP path drifted");
    result.controller_steps += 3;
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CONTROLLER;

    game_init(&game);
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_USE) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "USE did not consume and apply a healing item");
    result.operations += 2;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "no-effect USE consumed an item");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_USE;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 3;
    game.personal_inventory[PLEB_ROLE_KID][3] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 3, &preview) ||
            preview.slot != PLEB_EQUIPMENT_WEAPON ||
            !preview.owned || !preview.eligible ||
            !preview.return_fits ||
            preview.attack_after != preview.attack_before + 6 ||
            preview.accuracy_after !=
                preview.accuracy_before + 7)
            return fail_test(error, error_size,
                             "weapon compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != 3 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 0)
        return fail_test(error, error_size,
                         "equipment did not leave carried inventory");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 4;
    game.personal_inventory[PLEB_ROLE_KID][4] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 4, &preview) ||
            preview.slot != PLEB_EQUIPMENT_BODY ||
            !preview.eligible || !preview.return_fits ||
            preview.defense_after != preview.defense_before + 4 ||
            preview.evasion_after != preview.evasion_before + 2 ||
            preview.resistance_after !=
                preview.resistance_before + 10 ||
            (preview.immunities_after &
             (UINT32_C(1) << PLEB_CONDITION_BLUE)) == 0u)
            return fail_test(error, error_size,
                             "body compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].body != 4)
        return fail_test(error, error_size,
                         "body equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = 5;
    game.personal_inventory[PLEB_ROLE_PAL][5] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_PAL, 5, &preview) ||
            preview.slot != PLEB_EQUIPMENT_CHARM ||
            !preview.eligible || !preview.return_fits ||
            preview.attack_after != preview.attack_before + 1 ||
            preview.defense_after != preview.defense_before + 1 ||
            preview.accuracy_after !=
                preview.accuracy_before + 2 ||
            preview.evasion_after != preview.evasion_before + 3 ||
            preview.resistance_after !=
                preview.resistance_before + 8)
            return fail_test(error, error_size,
                             "charm compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_PAL].charm != 5)
        return fail_test(error, error_size,
                         "charm equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_ODDBALL, 8, &preview) ||
            preview.slot != PLEB_EQUIPMENT_HEAD ||
            !preview.eligible || !preview.return_fits ||
            preview.defense_after != preview.defense_before + 2 ||
            preview.accuracy_after !=
                preview.accuracy_before + 3 ||
            preview.resistance_after !=
                preview.resistance_before + 6 ||
            (preview.immunities_after &
             (UINT32_C(1) << PLEB_CONDITION_DIZZY)) == 0u)
            return fail_test(error, error_size,
                             "head compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_ODDBALL].head != 8 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][8] != 0)
        return fail_test(error, error_size,
                         "head equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 8;
    game.personal_inventory[PLEB_ROLE_KID][8] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 8, &preview) ||
            preview.eligible || !preview.owned)
            return fail_test(error, error_size,
                             "member restriction preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_KID].head != -1 ||
        game.personal_inventory[PLEB_ROLE_KID][8] != 1)
        return fail_test(error, error_size,
                         "restricted head equipment was not rejected");
    result.operations++;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_ODDBALL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_ODDBALL]);
    game.personal_inventory[PLEB_ROLE_ODDBALL][0] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][1] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][2] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 2;
    game.party[PLEB_ROLE_ODDBALL].head = 9;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_ODDBALL, 8, &preview) ||
            !preview.eligible || preview.return_fits ||
            preview.equipped_item != 9)
            return fail_test(error, error_size,
                             "full replacement preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_ODDBALL].head != 9 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][8] != 2 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][9] != 0)
        return fail_test(error, error_size,
                         "equipment replacement did not roll back at capacity");
    result.operations++;
    game_init(&game);
    game.party[PLEB_ROLE_KID].head = 8;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "validator accepted ineligible equipment");
    result.operations++;
    result.coverage_mask |=
        GAME_REPLAY_INVENTORY_EQUIP |
        GAME_REPLAY_INVENTORY_PREVIEW;

    game_init(&game);
    game.group_inventory[6] = 2;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if (game_inventory_quantity(&game, owner, 6) != 2)
            return fail_test(error, error_size,
                             "group good was not visible to every member");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_item = 6;
    game.inventory_verb = PLEB_INVENTORY_GIVE;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.group_inventory[6] != 2)
        return fail_test(error, error_size,
                         "GIVE mutated a protected group good");
    result.operations += PLEB_PARTY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_KEY;

    game_init(&game);
    game.personal_inventory[PLEB_ROLE_PAL][2] = 7;
    if (!game_party_leave(&game, PLEB_ROLE_PAL) ||
        game.personal_inventory[PLEB_ROLE_PAL][2] != 7 ||
        !game_party_join(&game, PLEB_ROLE_PAL) ||
        game.personal_inventory[PLEB_ROLE_PAL][2] != 7)
        return fail_test(error, error_size,
                         "leave and rejoin lost personal inventory");
    game.party[PLEB_ROLE_PAL].hp = 0;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    if (game.personal_inventory[PLEB_ROLE_PAL][2] != 7 ||
        !game_validate(&game, error, error_size))
        return fail_test(error, error_size,
                         "knockout changed personal inventory");
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_LIFECYCLE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(error, error_size,
                         "inventory save setup could not join Beryl");
    game.personal_inventory[PLEB_ROLE_PAL][2] = 4;
    game.personal_inventory[PLEB_ROLE_ODDBALL][3] = 2;
    game.personal_inventory[PLEB_ROLE_INVENTOR][4] = 1;
    game.personal_inventory[PLEB_ROLE_INVENTOR][8] = 2;
    if (!inventory_add(&game, PLEB_ROLE_PAL, mustard, 2) ||
        !inventory_add(&game, PLEB_ROLE_INVENTOR, dough, 1) ||
        !inventory_add(&game, PLEB_ROLE_INVENTOR, broken, 1))
        return fail_test(error, error_size,
                         "v16 lifecycle save setup exceeded capacity");
    game.selected_modifier[PLEB_ROLE_PAL] = mustard;
    game.item_age[PLEB_ROLE_INVENTOR][dough] = UINT8_C(3);
    game.repair_progress[PLEB_ROLE_INVENTOR][broken] = UINT8_C(6);
    game.rest_count = UINT32_C(7);
    game.group_inventory[6] = 3;
    game.group_inventory[7] = 1;
    game.party[PLEB_ROLE_KID].head = final_head;
    game.party[PLEB_ROLE_PAL].head = 9;
    game.party[PLEB_ROLE_ODDBALL].head = 8;
    game.party[PLEB_ROLE_INVENTOR].head = 8;
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = 2;
    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.inventory_verb = PLEB_INVENTORY_GIVE;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_INVENTORY ||
        restored.inventory_owner != PLEB_ROLE_PAL ||
        restored.inventory_target != PLEB_ROLE_ODDBALL ||
        restored.inventory_verb != PLEB_INVENTORY_GIVE ||
        restored.personal_inventory[PLEB_ROLE_PAL][2] != 4 ||
        restored.personal_inventory[PLEB_ROLE_ODDBALL][3] != 2 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][4] != 1 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][8] != 2 ||
        restored.personal_inventory[PLEB_ROLE_PAL][mustard] != 2 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][dough] != 1 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][broken] != 1 ||
        restored.selected_modifier[PLEB_ROLE_PAL] != mustard ||
        restored.item_age[PLEB_ROLE_INVENTOR][dough] != UINT8_C(3) ||
        restored.repair_progress[PLEB_ROLE_INVENTOR][broken] !=
            UINT8_C(6) ||
        restored.rest_count != UINT32_C(7) ||
        restored.group_inventory[6] != 3 ||
        restored.group_inventory[7] != 1 ||
        restored.party[PLEB_ROLE_KID].head != final_head ||
        restored.party[PLEB_ROLE_PAL].head != 9 ||
        restored.party[PLEB_ROLE_ODDBALL].head != 8 ||
        restored.party[PLEB_ROLE_INVENTOR].head != 8 ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return fail_test(error, error_size,
                         "v16 item lifecycles did not round-trip exactly");
    result.operations += 2;
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_SAVE;

    roundtrip[GAME_V13_USED_BYTES] = UINT8_C(7);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted a personal key-item count");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES +
              GAME_V15_PERSONAL_BYTES] |= UINT8_C(0x80);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted reserved inventory-state bits");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES +
              GAME_V15_PERSONAL_BYTES + 1u] =
        (uint8_t)((roundtrip[
            GAME_V13_USED_BYTES +
            GAME_V15_PERSONAL_BYTES + 1u] &
            UINT8_C(0xf0)) | UINT8_C(0x0f));
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted an unknown head ordinal");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES] = UINT8_C(0);
    roundtrip[GAME_V13_USED_BYTES + 1u] = UINT8_C(0);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted a sparse inventory gap");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES + 2u] =
        roundtrip[GAME_V13_USED_BYTES];
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted duplicate sparse item ids");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V15_USED_BYTES] = (uint8_t)(dough + 1);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder armed a non-modifier item");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 2u] =
        (uint8_t)(PLEB_ITEMS[dough].transform_steps + 1);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted an oversized item deadline");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u] =
        UINT8_C(0);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted a partial lifecycle record");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 4u] =
        roundtrip[
            GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u];
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 5u] =
        roundtrip[
            GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 1u];
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted duplicate lifecycle records");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    (void)memset(
        roundtrip + GAME_V15_USED_BYTES +
            PLEB_PARTY_COUNT + 4u,
        0, 4u);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted a lifecycle record gap");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_SAVE_BYTES - 1u] = 1u;
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return fail_test(error, error_size,
                         "decoder accepted nonzero v16 padding");
    result.operations += 11;
    result.codec_samples += 12;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CODEC;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !migrate_legacy_inventory(&game, legacy))
        return fail_test(error, error_size,
                         "legacy shared inventory did not migrate");
    for (item = 0; item < 4; ++item)
        if (game.personal_inventory[PLEB_ROLE_KID][item] !=
            legacy[item])
            return fail_test(error, error_size,
                             "legacy first-owner distribution drifted");
    for (item = 4; item < 6; ++item)
        if (game.personal_inventory[PLEB_ROLE_PAL][item] !=
            legacy[item])
            return fail_test(error, error_size,
                             "legacy overflow distribution drifted");
    if (game.group_inventory[6] != legacy[6] ||
        game.group_inventory[7] != legacy[7] ||
        game_inventory_used_slots(
            &game, PLEB_ROLE_KID) !=
            PLEB_PERSONAL_INVENTORY_SLOTS ||
        game_inventory_used_slots(&game, PLEB_ROLE_PAL) != 2 ||
        !game_validate(&game, error, error_size))
        return fail_test(error, error_size,
                         "legacy inventory ownership was not lossless");
    legacy[0] = PLEB_ITEM_STACK_LIMIT + 1;
    if (migrate_legacy_inventory(&game, legacy))
        return fail_test(error, error_size,
                         "legacy migration accepted an oversized stack");
    result.operations += PLEB_INVENTORY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_MIGRATION;

    game_init(&game);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        game.personal_inventory[owner][0] =
            PLEB_ITEM_STACK_LIMIT;
        for (item = 1; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
            game.personal_inventory[owner][item] = 1;
    }
    if (!interact_object_for_test(&game, 0) ||
        game.story_stage != 0 ||
        game.object_flags != UINT64_C(0) ||
        (game.joined_mask &
         (UINT32_C(1) <<
          (unsigned int)PLEB_ROLE_INVENTOR)) != 0u ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][0] !=
            PLEB_ITEM_STACK_LIMIT)
        return fail_test(error, error_size,
                         "full mandatory reward consumed story progress");
    result.operations++;

    game_init(&game);
    for (item = 0; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_KID][item] = 1;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "validator accepted five personal stacks");
    game_init(&game);
    game.group_inventory[0] = 1;
    if (game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "validator accepted a personal item as group goods");
    result.operations += 2;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, mustard, 1))
        return fail_test(error, error_size,
                         "preferred modifier setup exceeded capacity");
    game.party[PLEB_ROLE_KID].target_hp -= 70;
    game.selected_item = mustard;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ITEM ||
        game.selected_modifier[PLEB_ROLE_KID] != mustard ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 1)
        return fail_test(error, error_size,
                         "controller could not arm a food modifier");
    result.controller_steps += 3;
    for (item = mustard; item < PLEB_INVENTORY_COUNT; ++item) {
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) != GAME_EVENT_CONFIRM)
            return fail_test(error, error_size,
                             "controller could not reach modified food");
        result.controller_steps++;
    }
    if (game.selected_item != 0 ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp - 10 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 0 ||
        game.selected_modifier[PLEB_ROLE_KID] != -1)
        return fail_test(error, error_size,
                         "preferred modifier did not apply 150 percent");
    result.controller_steps++;
    game.selected_item = mustard;
    if (game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return fail_test(error, error_size,
                         "depleted modifier was accepted");
    result.controller_steps++;
    result.modifier_samples += 3;
    result.operations += 10;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_PAL, mustard, 1) ||
        !inventory_add(&game, PLEB_ROLE_PAL, 0, 1))
        return fail_test(error, error_size,
                         "neutral modifier setup exceeded capacity");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_PAL].target_hp -= 60;
    if (use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return fail_test(error, error_size,
                         "neutral modifier could not arm");
    game.selected_item = 0;
    if (use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].target_hp !=
            game.party[PLEB_ROLE_PAL].max_hp - 20 ||
        game.personal_inventory[PLEB_ROLE_PAL][mustard] != 0)
        return fail_test(error, error_size,
                         "neutral modifier did not apply 100 percent");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_ODDBALL, mustard, 1) ||
        !inventory_add(&game, PLEB_ROLE_ODDBALL, 0, 1))
        return fail_test(error, error_size,
                         "reduced modifier setup exceeded capacity");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_ODDBALL].target_hp -= 60;
    if (use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return fail_test(error, error_size,
                         "reduced modifier could not arm");
    game.selected_item = 0;
    if (use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_ODDBALL].target_hp !=
            game.party[PLEB_ROLE_ODDBALL].max_hp - 30 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][mustard] != 0)
        return fail_test(error, error_size,
                         "reduced modifier did not apply 75 percent");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !inventory_add(&game, PLEB_ROLE_INVENTOR, mustard, 1) ||
        !inventory_add(&game, PLEB_ROLE_INVENTOR, 0, 1))
        return fail_test(error, error_size,
                         "incompatible modifier setup failed");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_INVENTOR;
    game.inventory_target = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_INVENTOR].target_hp -= 50;
    if (use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return fail_test(error, error_size,
                         "incompatible modifier could not arm");
    game.selected_item = 0;
    if (use_inventory_item(&game, false) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_INVENTOR].target_hp !=
            game.party[PLEB_ROLE_INVENTOR].max_hp - 50 ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][mustard] != 1)
        return fail_test(error, error_size,
                         "incompatible modifier mutated recovery goods");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, mustard, 1) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "battle modifier setup failed");
    game.transition_ticks = 0;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = mustard;
    if (use_inventory_item(&game, true) != GAME_EVENT_ITEM ||
        game.selected_modifier[PLEB_ROLE_KID] != mustard ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 1)
        return fail_test(error, error_size,
                         "battle-use modifier policy was not honored");
    result.modifier_samples++;
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_MODIFIER;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, dough, 1) ||
        game.item_age[PLEB_ROLE_KID][dough] !=
            (uint8_t)PLEB_ITEMS[dough].transform_steps)
        return fail_test(error, error_size,
                         "transforming item did not start its counter");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(2);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.item_age[PLEB_ROLE_KID][dough] != UINT8_C(2) ||
        restored.personal_inventory[PLEB_ROLE_KID][dough] != 1)
        return fail_test(error, error_size,
                         "transform counter did not survive save/load");
    result.roundtrips++;
    result.transform_samples += 2;
    restored.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    if (game_move(&restored, 1, 0) == GAME_EVENT_ERROR ||
        restored.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        restored.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return fail_test(error, error_size,
                         "accepted field step did not transform goods");
    if (game_move(&restored, 1, 0) == GAME_EVENT_ERROR ||
        restored.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return fail_test(error, error_size,
                         "transformed goods duplicated on a later step");
    result.transform_samples += 2;
    result.operations += 4;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, dough, 2) ||
        !inventory_add(&game, PLEB_ROLE_KID, 2, 1))
        return fail_test(error, error_size,
                         "capacity-bound transformation setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    if (game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 0 ||
        game.item_age[PLEB_ROLE_KID][dough] != UINT8_C(0))
        return fail_test(error, error_size,
                         "blocked transformation lost goods or deadline");
    if (!inventory_remove(&game, PLEB_ROLE_KID, 2, 1) ||
        game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 1 ||
        game.item_age[PLEB_ROLE_KID][dough] !=
            (uint8_t)PLEB_ITEMS[dough].transform_steps)
        return fail_test(error, error_size,
                         "due transformation did not retry atomically");
    result.transform_samples += 2;
    result.operations += 3;

    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, dough, 1) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "battle transformation setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    for (item = 0; item < game.enemy_count; ++item)
        game.enemies[item].hp = 0;
    if (complete_battle(&game) != GAME_EVENT_VICTORY ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return fail_test(error, error_size,
                         "battle completion did not advance item time");
    result.transform_samples++;
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_TRANSFORM;

    {
        uint32_t family_mask = UINT32_C(0);
        uint32_t policy_mask = UINT32_C(0);
        const uint32_t all_policies =
            PLEB_ITEM_FIELD_USE |
            PLEB_ITEM_BATTLE_USE |
            PLEB_ITEM_CONSUMES |
            PLEB_ITEM_REUSABLE |
            PLEB_ITEM_SELLABLE |
            PLEB_ITEM_DROPPABLE |
            PLEB_ITEM_DELIVERY_RESTRICTED;
        if (!pleb_content_validate(NULL, 0u))
            return fail_test(error, error_size,
                             "compiled item policy schema is invalid");
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            family_mask |=
                UINT32_C(1) <<
                (unsigned int)PLEB_ITEMS[item].family;
            policy_mask |= PLEB_ITEMS[item].policies;
            result.policy_samples++;
        }
        if (family_mask !=
                ((UINT32_C(1) << PLEB_ITEM_FAMILY_COUNT) -
                 UINT32_C(1)) ||
            policy_mask != all_policies ||
            (PLEB_ITEMS[broken].policies &
             PLEB_ITEM_DELIVERY_RESTRICTED) == UINT32_C(0) ||
            (PLEB_ITEMS[broken].policies &
             PLEB_ITEM_DROPPABLE) == UINT32_C(0) ||
            (PLEB_ITEMS[6].policies &
             PLEB_ITEM_DROPPABLE) != UINT32_C(0))
            return fail_test(error, error_size,
                             "explicit item policy families are incomplete");
    }
    game_init(&game);
    if (!inventory_add(&game, PLEB_ROLE_KID, dough, 1))
        return fail_test(error, error_size,
                         "forbidden-use policy setup failed");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.selected_item = dough;
    if (use_inventory_item(&game, false) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1)
        return fail_test(error, error_size,
                         "non-usable transforming goods were consumed");
    result.policy_samples++;
    result.operations += PLEB_INVENTORY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_POLICY;

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        uint32_t previous_event;
        if (!lodging)
            return fail_test(error, error_size,
                             "lodging service definition is missing");
        game_init(&game);
        game.cash = 300;
        if (!inventory_add(&game, PLEB_ROLE_KID, broken, 1))
            return fail_test(error, error_size,
                             "repair eligibility setup exceeded capacity");
        game.party[PLEB_ROLE_KID].hp = 1;
        game.party[PLEB_ROLE_KID].target_hp = 7;
        game.party[PLEB_ROLE_KID].pp = 0;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_NAUSEOUS;
        previous_event = game.event_serial;
        if (use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.cash != 300 - lodging->service_price ||
            game.party[PLEB_ROLE_KID].hp !=
                game.party[PLEB_ROLE_KID].max_hp ||
            game.party[PLEB_ROLE_KID].target_hp !=
                game.party[PLEB_ROLE_KID].max_hp ||
            game.party[PLEB_ROLE_KID].pp !=
                game.party[PLEB_ROLE_KID].max_pp ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.rest_count != UINT32_C(1) ||
            game.event_serial != previous_event + UINT32_C(1) ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(0))
            return fail_test(error, error_size,
                             "rest recovery or repair eligibility drifted");
        result.rest_samples += 2;
        result.repair_samples++;
        if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
            return fail_test(error, error_size,
                             "Beryl could not join repair test");
        game.rng = UINT32_C(1);
        if (use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(3) ||
            use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(6) ||
            use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(9) ||
            use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 0 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 1)
            return fail_test(error, error_size,
                             "bounded repair progress did not finish exactly");
        result.rest_samples += 4;
        result.repair_samples += 4;
        result.operations += 6;
    }

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        int cash;
        int hp;
        int pp;
        pleb_condition condition;
        uint32_t rests;
        uint32_t event;
        uint32_t rng;
        game_init(&game);
        game.cash = lodging->service_price - 1;
        game.party[PLEB_ROLE_KID].hp = 4;
        game.party[PLEB_ROLE_KID].target_hp = 5;
        game.party[PLEB_ROLE_KID].pp = 1;
        game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_BLUE;
        cash = game.cash;
        hp = game.party[PLEB_ROLE_KID].hp;
        pp = game.party[PLEB_ROLE_KID].pp;
        condition = game.party[PLEB_ROLE_KID].condition;
        rests = game.rest_count;
        event = game.event_serial;
        rng = game.rng;
        if (use_rest_service(&game, lodging) != GAME_EVENT_ERROR ||
            game.cash != cash ||
            game.party[PLEB_ROLE_KID].hp != hp ||
            game.party[PLEB_ROLE_KID].pp != pp ||
            game.party[PLEB_ROLE_KID].condition != condition ||
            game.rest_count != rests ||
            game.event_serial != event ||
            game.rng != rng)
            return fail_test(error, error_size,
                             "unaffordable rest was not atomic");
        result.rest_samples++;
        result.operations++;
    }

    {
        game_init(&game);
        game.cash = 100;
        if (!inventory_add(&game, PLEB_ROLE_KID, dough, 1))
            return fail_test(error, error_size,
                             "rest transformation setup failed");
        game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
        if (!interact_object_for_test(&game, rest_object) ||
            game.rest_count != UINT32_C(1) ||
            game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
            game.personal_inventory[PLEB_ROLE_KID][bread] != 1)
            return fail_test(error, error_size,
                             "authored rest did not advance transforming goods");
        result.rest_samples++;
        result.transform_samples++;
        result.operations++;
    }

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        game_init(&game);
        game.cash = 100;
        if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
            return fail_test(error, error_size,
                             "capacity repair setup could not join Beryl");
        (void)memset(
            game.personal_inventory[PLEB_ROLE_KID], 0,
            sizeof game.personal_inventory[PLEB_ROLE_KID]);
        (void)memset(
            game.item_age[PLEB_ROLE_KID], 0,
            sizeof game.item_age[PLEB_ROLE_KID]);
        (void)memset(
            game.repair_progress[PLEB_ROLE_KID], 0,
            sizeof game.repair_progress[PLEB_ROLE_KID]);
        if (!inventory_add(&game, PLEB_ROLE_KID, broken, 2) ||
            !inventory_add(&game, PLEB_ROLE_KID, 0, 1) ||
            !inventory_add(&game, PLEB_ROLE_KID, 1, 1) ||
            !inventory_add(&game, PLEB_ROLE_KID, 2, 1))
            return fail_test(error, error_size,
                             "capacity repair inventory setup failed");
        game.repair_progress[PLEB_ROLE_KID][broken] =
            (uint8_t)(PLEB_ITEMS[broken].repair_threshold -
                      repair_intellect(&game));
        if (use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 2 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 0 ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                (uint8_t)PLEB_ITEMS[broken].repair_threshold)
            return fail_test(error, error_size,
                             "blocked repair lost or duplicated a gadget");
        if (!inventory_remove(&game, PLEB_ROLE_KID, 2, 1) ||
            use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 1 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 1 ||
            game.repair_progress[PLEB_ROLE_KID][broken] != UINT8_C(0))
            return fail_test(error, error_size,
                             "blocked repair did not retry without duplication");
        result.repair_samples += 2;
        result.rest_samples += 2;
        result.operations += 3;
    }
    result.coverage_mask |=
        GAME_REPLAY_INVENTORY_REPAIR |
        GAME_REPLAY_INVENTORY_REST;

    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.operations);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.capacity_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.controller_steps);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.preview_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.codec_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.modifier_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.transform_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.repair_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.policy_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.rest_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)PLEB_PERSONAL_INVENTORY_SLOTS);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)PLEB_ITEM_STACK_LIMIT);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)PLEB_INVENTORY_COUNT);
    if (result.coverage_mask != GAME_REPLAY_INVENTORY_ALL ||
        result.operations != PLEB_INVENTORY_COUNT * 2 + 121 ||
        result.capacity_samples != PLEB_PARTY_COUNT * 3 ||
        result.roundtrips != 2 ||
        result.controller_steps != PLEB_INVENTORY_COUNT + 19 ||
        result.preview_samples != 6 ||
        result.codec_samples != 12 ||
        result.modifier_samples != 10 ||
        result.transform_samples != 8 ||
        result.repair_samples != 7 ||
        result.policy_samples != PLEB_INVENTORY_COUNT + 1 ||
        result.rest_samples != 10 ||
        result.hash != GAME_EXPECTED_INVENTORY_REPLAY_CRC) {
        if (error && error_size) {
            (void)snprintf(
                error, error_size,
                "inventory replay mismatch: mask=%" PRIu32
                " operations=%d capacity=%d roundtrips=%d controller=%d "
                "previews=%d codec=%d modifiers=%d transforms=%d "
                "repairs=%d policies=%d rests=%d hash=%08" PRIx32,
                result.coverage_mask, result.operations,
                result.capacity_samples, result.roundtrips,
                result.controller_steps, result.preview_samples,
                result.codec_samples, result.modifier_samples,
                result.transform_samples, result.repair_samples,
                result.policy_samples, result.rest_samples,
                result.hash);
        }
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static int service_stock_index(
    const pleb_object_def *object, int item)
{
    int index;
    if (!object || object->service != PLEB_SERVICE_STORE)
        return -1;
    for (index = 0; index < object->stock_count; ++index)
        if (object->stock[index].item == item) return index;
    return -1;
}

bool game_service_replay_test(pleb_service_replay_report *report,
                              char *error, size_t error_size)
{
    pleb_service_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    char hint_zero[128];
    char hint_two[128];
    char hint_four[128];
    int cashier = pleb_object_index("cashier");
    int condiment = pleb_object_index("condiment_counter");
    int bank = pleb_object_index("neighborhood_atm");
    int storage = pleb_object_index("parcel_counter");
    int clinic = pleb_object_index("condition_clinic");
    int specialist = pleb_object_index("lunar_specialist");
    int hint = pleb_object_index("hint_lantern");
    int phone = pleb_object_index("maple_phone");
    int lodging = pleb_object_index("receipt_motel");
    int hero = pleb_item_index("hero_sandwich");
    int juice = pleb_item_index("fizzy_juice");
    int bat = pleb_item_index("bent_bat");
    int bus_pass = pleb_item_index("bus_pass");
    int dough = pleb_item_index("pocket_dough");
    int bread = pleb_item_index("pocket_bread");
    int broken = pleb_item_index("busted_beeper");
    bool stocked[PLEB_INVENTORY_COUNT] = {false};
    int sellable_goods = 0;
    int object_index;
    int index;
    int before;

    result.hash = UINT32_C(0x811c9dc5);
    if (cashier < 0 || condiment < 0 || bank < 0 ||
        storage < 0 || clinic < 0 || specialist < 0 ||
        hint < 0 || phone < 0 || lodging < 0 ||
        hero < 0 || juice < 0 || bat < 0 || bus_pass < 0 ||
        dough < 0 || bread < 0 || broken < 0)
        return fail_test(
            error, error_size,
            "service replay stable ids are incomplete");

    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        if (!item)
            return fail_test(
                error, error_size,
                "service replay found a missing catalog item");
        result.catalog_items++;
        if (item->kind >= PLEB_ITEM_WEAPON &&
            item->kind <= PLEB_ITEM_CHARM)
            result.equipment_items++;
        if ((item->policies & PLEB_ITEM_SELLABLE) != UINT32_C(0))
            sellable_goods++;
    }
    for (object_index = 0;
         (size_t)object_index < PLEB_OBJECT_COUNT;
         ++object_index) {
        const pleb_object_def *object = pleb_object(object_index);
        if (!object) continue;
        if (object->script == PLEB_SCRIPT_SHOP ||
            object->script == PLEB_SCRIPT_REST ||
            object->script == PLEB_SCRIPT_SERVICE)
            result.service_points++;
        if (object->service != PLEB_SERVICE_STORE) continue;
        result.store_points++;
        for (index = 0; index < object->stock_count; ++index) {
            const pleb_store_entry *entry = &object->stock[index];
            const pleb_item_def *item = pleb_item(entry->item);
            if (!item ||
                (item->policies & PLEB_ITEM_SELLABLE) == UINT32_C(0))
                return fail_test(
                    error, error_size,
                    "regional store contains unavailable goods");
            if (!stocked[entry->item]) {
                stocked[entry->item] = true;
                result.stocked_goods++;
            }
            game_init(&game);
            (void)memset(
                game.personal_inventory, 0,
                sizeof game.personal_inventory);
            (void)memset(game.item_age, 0, sizeof game.item_age);
            (void)memset(
                game.repair_progress, 0,
                sizeof game.repair_progress);
            game.cash = PLEB_MAX_CASH;
            if (!interact_object_for_test(&game, object_index) ||
                game.mode != GAME_MODE_SERVICE ||
                game.service_object != object_index)
                return fail_test(
                    error, error_size,
                    "regional store could not open through interaction");
            game.service_cursor = index;
            game.service_action = PLEB_SERVICE_PRIMARY;
            before = game.cash;
            if (service_store(&game) != GAME_EVENT_ITEM ||
                game.personal_inventory[
                    PLEB_ROLE_KID][entry->item] != 1 ||
                game.cash != before - entry->buy_price)
                return fail_test(
                    error, error_size,
                    "regional stock purchase did not reach inventory");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (service_store(&game) != GAME_EVENT_ITEM ||
                game.personal_inventory[
                    PLEB_ROLE_KID][entry->item] != 0 ||
                game.cash != before - entry->buy_price +
                             entry->sell_price)
                return fail_test(
                    error, error_size,
                    "regional stock refund did not preserve friction");
            result.catalog_transactions += 2;
            result.operations += 2;
            result.hash = replay_hash_step(
                result.hash, (uint32_t)(unsigned int)entry->item);
            result.hash = replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)entry->buy_price);
            result.hash = replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)entry->sell_price);
        }
    }
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        if (item &&
            (item->policies & PLEB_ITEM_SELLABLE) != UINT32_C(0) &&
            !stocked[index])
            return fail_test(
                error, error_size,
                "sellable catalog item has no regional stock");
    }
    if (result.catalog_items != 80 ||
        result.equipment_items != 48 ||
        result.service_points != 25 ||
        result.store_points != 11 ||
        result.stocked_goods != sellable_goods ||
        result.catalog_transactions != 160)
        return fail_test(
            error, error_size,
            "regional goods or service production count drifted");

    game_init(&game);
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    game.cash = 100;
    if (!interact_object_for_test(&game, cashier) ||
        game.mode != GAME_MODE_SERVICE ||
        game.service_object != cashier ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][hero] != 1 ||
        game.cash != 92)
        return fail_test(
            error, error_size,
            "multi-stock purchase path failed");
    result.store_transactions++;
    result.operations++;
    if (game_apply_control(
            &game, PLEB_CONTROL_GIVE) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][hero] != 0 ||
        game.cash != 96)
        return fail_test(
            error, error_size,
            "posted-price refund path failed");
    result.store_transactions++;
    result.operations += 2;
    for (index = 0; index < 3; ++index)
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CONFIRM)
            return fail_test(
                error, error_size,
                "store controller could not reach equipment");
    if (game.service_cursor !=
            service_stock_index(pleb_object(cashier), bat) ||
        game_apply_control(
            &game, PLEB_CONTROL_DROP) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != bat ||
        game.personal_inventory[PLEB_ROLE_KID][bat] != 0 ||
        game.cash != 78)
        return fail_test(
            error, error_size,
            "transactional equip-now path failed");
    result.store_transactions++;
    result.operations += 5;
    game.service_cursor =
        service_stock_index(pleb_object(cashier), juice);
    game.service_action = PLEB_SERVICE_PRIMARY;
    game.cash = 0;
    before = game.personal_inventory[PLEB_ROLE_KID][juice];
    if (service_store(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][juice] != before)
        return fail_test(
            error, error_size,
            "unaffordable purchase changed state");
    result.operations++;
    game.cash = 100;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_KID], 0,
        sizeof game.personal_inventory[PLEB_ROLE_KID]);
    (void)memset(
        game.item_age[PLEB_ROLE_KID], 0,
        sizeof game.item_age[PLEB_ROLE_KID]);
    (void)memset(
        game.repair_progress[PLEB_ROLE_KID], 0,
        sizeof game.repair_progress[PLEB_ROLE_KID]);
    for (index = 0; index < PLEB_PERSONAL_INVENTORY_SLOTS;
         ++index)
        if (!inventory_add(
                &game, PLEB_ROLE_KID,
                index == 1 ? 10 : index, 1))
            return fail_test(
                error, error_size,
                "full-purchase setup exceeded capacity");
    if (service_store(&game) != GAME_EVENT_ERROR ||
        game_inventory_used_slots(
            &game, PLEB_ROLE_KID) !=
            PLEB_PERSONAL_INVENTORY_SLOTS ||
        service_stock_index(
            pleb_object(cashier), bus_pass) != -1)
        return fail_test(
            error, error_size,
            "full or restricted purchase policy failed");
    if (pleb_object(cashier)->stock[
            service_stock_index(
                pleb_object(cashier), hero)].buy_price != 8 ||
        pleb_object(condiment)->stock[
            service_stock_index(
                pleb_object(condiment), hero)].buy_price != 9)
        return fail_test(
            error, error_size,
            "multiple store inventories lost authored prices");
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_SERVICE_STORE;

    game_init(&game);
    game.cash = 200;
    if (!interact_object_for_test(&game, bank) ||
        game.mode != GAME_MODE_SERVICE ||
        service_bank(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 190 || game.bank_balance != 10)
        return fail_test(
            error, error_size,
            "bank deposit failed");
    result.bank_transactions++;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_bank(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 200 || game.bank_balance != 0)
        return fail_test(
            error, error_size,
            "bank withdrawal failed");
    result.bank_transactions++;
    game.service_action = PLEB_SERVICE_PRIMARY;
    game.cash = 5;
    if (service_bank(&game) != GAME_EVENT_ERROR ||
        game.cash != 5 || game.bank_balance != 0)
        return fail_test(
            error, error_size,
            "bank accepted an insufficient transfer");
    game.cash = 10;
    game.bank_balance = PLEB_MAX_CASH - 5;
    if (service_bank(&game) != GAME_EVENT_ERROR ||
        game.cash != 10 ||
        game.bank_balance != PLEB_MAX_CASH - 5)
        return fail_test(
            error, error_size,
            "bank cap did not reject an exact transfer");
    game.cash = 0;
    game.bank_balance = 0;
    game.service_action = PLEB_SERVICE_TERTIARY;
    if (service_bank(&game) != GAME_EVENT_CONFIRM ||
        !game.auto_deposit)
        return fail_test(
            error, error_size,
            "battle-income routing toggle failed");
    before = game.bank_balance;
    if (grant_encounter_rewards(
            &game, 10, 0, false, NULL, NULL) ||
        game.bank_balance != before + 10 ||
        game.cash != 0)
        return fail_test(
            error, error_size,
            "battle income did not reach the bank");
    result.bank_transactions += 2;
    result.operations += 6;
    result.coverage_mask |= GAME_REPLAY_SERVICE_BANK;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "storage setup could not join Beryl");
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    if (!inventory_add(
            &game, PLEB_ROLE_KID, dough, 1))
        return fail_test(
            error, error_size,
            "storage lifecycle setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(3);
    if (!interact_object_for_test(&game, storage))
        return fail_test(
            error, error_size,
            "parcel storage could not open");
    game.service_cursor = dough;
    if (service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        game.storage_inventory[dough] != 1 ||
        game.storage_age[dough] != UINT8_C(3))
        return fail_test(
            error, error_size,
            "storage did not preserve a paused lifecycle");
    result.storage_transfers++;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1 ||
        game.item_age[PLEB_ROLE_KID][dough] != UINT8_C(3) ||
        game.storage_inventory[dough] != 0)
        return fail_test(
            error, error_size,
            "storage retrieval lost lifecycle state");
    result.storage_transfers++;
    if (!inventory_add(
            &game, PLEB_ROLE_KID, broken, 1))
        return fail_test(
            error, error_size,
            "restricted storage setup failed");
    game.service_cursor = broken;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (service_storage(&game) != GAME_EVENT_ERROR ||
        game.storage_inventory[broken] != 0)
        return fail_test(
            error, error_size,
            "delivery-restricted gadget entered storage");
    (void)memset(
        game.storage_inventory, 0,
        sizeof game.storage_inventory);
    (void)memset(
        game.storage_age, 0, sizeof game.storage_age);
    (void)memset(
        game.storage_repair_progress, 0,
        sizeof game.storage_repair_progress);
    for (index = 0; index < PLEB_STORAGE_SLOTS; ++index)
        game.storage_inventory[
            (int[]){0, 1, 2, 3, 4, 5, 8, 9}[index]] = 1;
    if (!inventory_add(
            &game, PLEB_ROLE_KID, 10, 1)) {
        return fail_test(
            error, error_size,
            "full storage source setup failed");
    }
    game.service_cursor = 10;
    if (service_storage(&game) != GAME_EVENT_ERROR ||
        game_storage_used_slots(&game) != PLEB_STORAGE_SLOTS)
        return fail_test(
            error, error_size,
            "ninth storage stack was accepted");
    (void)memset(
        game.storage_inventory, 0,
        sizeof game.storage_inventory);
    (void)memset(
        game.personal_inventory[PLEB_ROLE_KID], 0,
        sizeof game.personal_inventory[PLEB_ROLE_KID]);
    (void)memset(
        game.item_age[PLEB_ROLE_KID], 0,
        sizeof game.item_age[PLEB_ROLE_KID]);
    (void)memset(
        game.repair_progress[PLEB_ROLE_KID], 0,
        sizeof game.repair_progress[PLEB_ROLE_KID]);
    for (index = 0; index < PLEB_PERSONAL_INVENTORY_SLOTS;
         ++index)
        if (!inventory_add(
                &game, PLEB_ROLE_KID, index, 1))
            return fail_test(
                error, error_size,
                "full retrieval recipient setup failed");
    game.storage_inventory[bread] = 1;
    game.service_cursor = bread;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_storage(&game) != GAME_EVENT_ERROR ||
        game.storage_inventory[bread] != 1)
        return fail_test(
            error, error_size,
            "full recipient accepted a storage retrieval");
    (void)memset(
        game.personal_inventory[PLEB_ROLE_INVENTOR], 0,
        sizeof game.personal_inventory[PLEB_ROLE_INVENTOR]);
    if (!inventory_add(
            &game, PLEB_ROLE_INVENTOR, juice, 1))
        return fail_test(
            error, error_size,
            "join/leave storage setup failed");
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_cursor = juice;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (service_storage(&game) != GAME_EVENT_ITEM ||
        close_service(&game) != GAME_EVENT_CANCEL ||
        !game_party_leave(&game, PLEB_ROLE_INVENTOR) ||
        game.storage_inventory[juice] != 1 ||
        !game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !interact_object_for_test(&game, storage))
        return fail_test(
            error, error_size,
            "stored goods did not survive party leave/rejoin");
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_cursor = juice;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][juice] != 1)
        return fail_test(
            error, error_size,
            "rejoined member could not retrieve stored goods");
    result.storage_transfers += 2;
    result.operations += 10;
    result.coverage_mask |= GAME_REPLAY_SERVICE_STORAGE;

    game_init(&game);
    game.cash = 100;
    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.party[PLEB_ROLE_KID].pp = 0;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    if (!interact_object_for_test(&game, clinic) ||
        service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.party[PLEB_ROLE_KID].pp !=
            game.party[PLEB_ROLE_KID].max_pp ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 92)
        return fail_test(
            error, error_size,
            "ordinary clinic care failed");
    result.treatments++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_STRANGE;
    before = game.cash;
    if (service_care(&game) != GAME_EVENT_ERROR ||
        game.cash != before ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_STRANGE)
        return fail_test(
            error, error_size,
            "ordinary clinic changed an unusual condition");
    if (close_service(&game) != GAME_EVENT_CANCEL ||
        !interact_object_for_test(&game, specialist) ||
        service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 78)
        return fail_test(
            error, error_size,
            "specialist care failed");
    result.treatments++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_DIZZY;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_STRANGE;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 50)
        return fail_test(
            error, error_size,
            "atomic all-party specialist care failed");
    result.treatments += 2;
    result.operations += 4;
    result.coverage_mask |= GAME_REPLAY_SERVICE_CARE;

    game_init(&game);
    if (!interact_object_for_test(&game, hint))
        return fail_test(
            error, error_size,
            "objective hint service could not open");
    game.story_stage = 0;
    if (resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return fail_test(
            error, error_size,
            "early objective hint failed");
    (void)snprintf(hint_zero, sizeof hint_zero, "%s", game.message);
    game.story_stage = 2;
    if (resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return fail_test(
            error, error_size,
            "middle objective hint failed");
    (void)snprintf(hint_two, sizeof hint_two, "%s", game.message);
    game.story_stage = 4;
    if (resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return fail_test(
            error, error_size,
            "late objective hint failed");
    (void)snprintf(hint_four, sizeof hint_four, "%s", game.message);
    if (strcmp(hint_zero, hint_two) == 0 ||
        strcmp(hint_two, hint_four) == 0 ||
        strcmp(hint_zero, hint_four) == 0)
        return fail_test(
            error, error_size,
            "progressive hints were stale across objectives");
    game.story_stage = 3;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_SERVICE ||
        restored.story_stage != 3 ||
        resolve_service_action(&restored) !=
            GAME_EVENT_DIALOGUE ||
        strcmp(restored.message, hint_two) == 0)
        return fail_test(
            error, error_size,
            "saved hint state did not restore its exact objective");
    result.hints = 4;
    result.operations += 4;
    result.coverage_mask |= GAME_REPLAY_SERVICE_HINT;

    game_init(&game);
    game.cash = 20;
    game.storage_inventory[hero] = 1;
    if (!interact_object_for_test(&game, phone) ||
        game.mode != GAME_MODE_SERVICE ||
        game.checkpoint_area != game.area ||
        game.checkpoint_x != game.player_x ||
        game.checkpoint_y != game.player_y ||
        service_remote(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 0 || game.bank_balance != 20 ||
        game.remote_service_uses != UINT32_C(1))
        return fail_test(
            error, error_size,
            "phone checkpoint or remote deposit failed");
    result.remote_calls++;
    game.cash = 10;
    game.service_cursor = hero;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (service_remote(&game) != GAME_EVENT_ITEM ||
        game.storage_inventory[hero] != 0 ||
        game.cash != 8 ||
        game.remote_service_uses != UINT32_C(2))
        return fail_test(
            error, error_size,
            "paid remote delivery failed");
    result.remote_calls++;
    game.service_action = PLEB_SERVICE_TERTIARY;
    if (service_remote(&game) != GAME_EVENT_CONFIRM ||
        game.remote_service_uses != UINT32_C(3) ||
        strstr(game.message, "CONTACT") == NULL)
        return fail_test(
            error, error_size,
            "remote contact failed");
    result.remote_calls++;
    game.cash = 5;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (service_remote(&game) != GAME_EVENT_ERROR ||
        game.cash != 5 ||
        game.remote_service_uses != UINT32_C(3))
        return fail_test(
            error, error_size,
            "exhausted remote service changed state");
    if (close_service(&game) != GAME_EVENT_CANCEL)
        return fail_test(
            error, error_size,
            "remote service could not close");
    game.cash = 100;
    if (!interact_object_for_test(&game, lodging) ||
        game.remote_service_uses != UINT32_C(0))
        return fail_test(
            error, error_size,
            "lodging did not refresh remote calls");
    result.operations += 5;
    result.coverage_mask |= GAME_REPLAY_SERVICE_REMOTE;

    for (index = 0; index <= 5; ++index) {
        uint32_t joined;
        int quantity;
        int member;
        game_init(&game);
        if (!game_party_join(
                &game, PLEB_ROLE_INVENTOR) ||
            !game_guest_join(
                &game,
                PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
            return fail_test(
                error, error_size,
                "defeat policy party setup failed");
        game.story_stage = index;
        game.cash = 101;
        game.bank_balance = 77;
        game.storage_inventory[juice] = 2;
        joined = game.joined_mask;
        if (game_begin_group(
                &game, 0, -1) != GAME_EVENT_ENCOUNTER ||
            !inventory_remove(
                &game, PLEB_ROLE_KID, hero, 1))
            return fail_test(
                error, error_size,
                "defeat consumed-item setup failed");
        quantity = game.personal_inventory[
            PLEB_ROLE_KID][hero];
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            if ((game.joined_mask &
                 (UINT32_C(1) <<
                  (unsigned int)member)) != UINT32_C(0)) {
                game.party[member].hp = 0;
                game.party[member].target_hp = 0;
                game.party[member].condition =
                    PLEB_CONDITION_NAUSEOUS;
            }
        game.guest.hp = 0;
        recover_party(&game);
        if (game.mode != GAME_MODE_WORLD ||
            game.last_battle_outcome !=
                PLEB_BATTLE_OUTCOME_DEFEAT ||
            game.cash != 51 ||
            game.bank_balance != 77 ||
            game.storage_inventory[juice] != 2 ||
            game.story_stage != index ||
            game.joined_mask != joined ||
            game.personal_inventory[
                PLEB_ROLE_KID][hero] != quantity ||
            game.area != game.checkpoint_area ||
            game.player_x != game.checkpoint_x ||
            game.player_y != game.checkpoint_y ||
            game.defeat_count != UINT32_C(1) ||
            !game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "defeat recovery policy drifted across story phases");
        result.defeats++;
        result.operations++;
    }
    result.coverage_mask |= GAME_REPLAY_SERVICE_DEFEAT;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !interact_object_for_test(&game, bank))
        return fail_test(
            error, error_size,
            "service save setup failed");
    game.cash = 123;
    game.bank_balance = 456;
    game.auto_deposit = true;
    game.defeat_count = UINT32_C(3);
    game.remote_service_uses = UINT32_C(2);
    game.storage_inventory[dough] = 2;
    game.storage_age[dough] = UINT8_C(4);
    game.service_cursor = 2;
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0 ||
        restored.bank_balance != game.bank_balance ||
        restored.storage_inventory[dough] != 2 ||
        restored.storage_age[dough] != UINT8_C(4) ||
        restored.defeat_count != UINT32_C(3) ||
        restored.remote_service_uses != UINT32_C(2) ||
        !restored.auto_deposit ||
        restored.mode != GAME_MODE_SERVICE ||
        restored.service_object != bank ||
        restored.service_cursor != 2 ||
        restored.service_owner != PLEB_ROLE_INVENTOR ||
        restored.service_action != PLEB_SERVICE_SECONDARY)
        return fail_test(
            error, error_size,
            "version-17 service state did not round-trip exactly");
    result.roundtrips++;
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    put_u32(
        roundtrip + GAME_V16_USED_BYTES + 5u * 4u,
        PLEB_REMOTE_SERVICE_LIMIT + UINT32_C(1));
    if (game_save_decode(
            &restored, roundtrip, sizeof roundtrip))
        return fail_test(
            error, error_size,
            "service codec accepted excess remote calls");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V16_USED_BYTES + 11u * 4u + 4u] =
        roundtrip[
            GAME_V16_USED_BYTES + 11u * 4u];
    if (game_save_decode(
            &restored, roundtrip, sizeof roundtrip))
        return fail_test(
            error, error_size,
            "service codec accepted duplicate storage records");
    result.roundtrips += 2;
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_SERVICE_SAVE;

    game_init(&game);
    game.cash = 5000;
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    if (!interact_object_for_test(&game, cashier))
        return fail_test(
            error, error_size,
            "economy simulation could not open a store");
    for (index = 0; index < 256; ++index) {
        game.service_cursor =
            service_stock_index(pleb_object(cashier), hero);
        game.service_action = PLEB_SERVICE_PRIMARY;
        if (service_store(&game) != GAME_EVENT_ITEM)
            return fail_test(
                error, error_size,
                "economy simulation purchase failed");
        if ((index % 8) == 0) {
            if (close_service(&game) != GAME_EVENT_CANCEL ||
                !interact_object_for_test(&game, storage))
                return fail_test(
                    error, error_size,
                    "economy simulation could not enter storage");
            game.service_cursor = hero;
            game.service_action = PLEB_SERVICE_PRIMARY;
            if (service_storage(&game) != GAME_EVENT_ITEM)
                return fail_test(
                    error, error_size,
                    "economy simulation store transfer failed");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (service_storage(&game) != GAME_EVENT_ITEM ||
                close_service(&game) != GAME_EVENT_CANCEL ||
                !interact_object_for_test(&game, cashier))
                return fail_test(
                    error, error_size,
                    "economy simulation retrieval failed");
        }
        game.service_cursor =
            service_stock_index(pleb_object(cashier), hero);
        game.service_action = PLEB_SERVICE_SECONDARY;
        if (service_store(&game) != GAME_EVENT_ITEM)
            return fail_test(
                error, error_size,
                "economy simulation refund failed");
        if ((index % 16) == 0) {
            if (close_service(&game) != GAME_EVENT_CANCEL ||
                !interact_object_for_test(&game, bank))
                return fail_test(
                    error, error_size,
                    "economy simulation could not enter bank");
            game.service_cursor = 0;
            game.service_action = PLEB_SERVICE_PRIMARY;
            if (service_bank(&game) != GAME_EVENT_CONFIRM)
                return fail_test(
                    error, error_size,
                    "economy simulation deposit failed");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (service_bank(&game) != GAME_EVENT_CONFIRM ||
                close_service(&game) != GAME_EVENT_CANCEL ||
                !interact_object_for_test(&game, cashier))
                return fail_test(
                    error, error_size,
                    "economy simulation withdrawal failed");
        }
        if (!game_validate(&game, error, error_size))
            return fail_test(
                error, error_size,
                "economy simulation violated a state invariant");
        result.economy_cycles++;
    }
    if (game.cash != 3976 ||
        game.bank_balance != 0 ||
        game.personal_inventory[
            PLEB_ROLE_KID][hero] != 0 ||
        game_storage_used_slots(&game) != 0)
        return fail_test(
            error, error_size,
            "economy simulation lost conservation or refund friction");
    result.operations += 256 * 2 + 32 * 2 + 16 * 2;
    result.coverage_mask |= GAME_REPLAY_SERVICE_ECONOMY;

    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.operations);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.catalog_items);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.equipment_items);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.service_points);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.store_points);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.stocked_goods);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.catalog_transactions);
    result.hash = replay_hash_step(
        result.hash,
        (uint32_t)result.store_transactions);
    result.hash = replay_hash_step(
        result.hash,
        (uint32_t)result.bank_transactions);
    result.hash = replay_hash_step(
        result.hash,
        (uint32_t)result.storage_transfers);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.treatments);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.hints);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.remote_calls);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.defeats);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.economy_cycles);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)game.cash);
    if (result.coverage_mask != GAME_REPLAY_SERVICE_ALL ||
        result.catalog_items != 80 ||
        result.equipment_items != 48 ||
        result.service_points != 25 ||
        result.store_points != 11 ||
        result.stocked_goods != 78 ||
        result.catalog_transactions != 160 ||
        result.store_transactions != 3 ||
        result.bank_transactions != 4 ||
        result.storage_transfers != 4 ||
        result.treatments != 4 ||
        result.hints != 4 ||
        result.remote_calls != 3 ||
        result.defeats != 6 ||
        result.roundtrips != 3 ||
        result.economy_cycles != 256 ||
        result.hash != GAME_EXPECTED_SERVICE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "service replay mismatch mask=%08" PRIx32
                " ops=%d catalog=%d/%d points=%d/%d stock=%d/%d "
                "store=%d bank=%d storage=%d care=%d "
                "hints=%d remote=%d defeats=%d saves=%d cycles=%d "
                "hash=%08" PRIx32,
                result.coverage_mask, result.operations,
                result.catalog_items, result.equipment_items,
                result.store_points, result.service_points,
                result.stocked_goods, result.catalog_transactions,
                result.store_transactions,
                result.bank_transactions,
                result.storage_transfers, result.treatments,
                result.hints, result.remote_calls,
                result.defeats, result.roundtrips,
                result.economy_cycles, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static void configure_progression_member(
    game_state *game, int member_index, int level, int xp, int bond)
{
    pleb_party_member *member;
    if (!game || member_index < 0 ||
        member_index >= PLEB_PARTY_COUNT ||
        level < 1 || level > PLEB_MAX_LEVEL)
        return;
    member = &game->party[member_index];
    member->level = level;
    member->xp = level == PLEB_MAX_LEVEL ? 0 : xp;
    member->max_hp = member_max_hp(member_index, level);
    member->max_pp = member_max_pp(member_index, level);
    member->hp = member->max_hp;
    member->target_hp = member->max_hp;
    member->pp = member->max_pp;
    member->bond = bond;
    member->condition = PLEB_CONDITION_NONE;
    member->guarding = false;
    member->learned_psi = UINT32_C(0);
    member->weapon = -1;
    member->body = -1;
    member->head = -1;
    member->charm = -1;
    clear_member_defenses(member);
    game->selected_psi[member_index] =
        pleb_psi_for_member(member_index, 0);
    refresh_member_psi(game, member_index);
}

bool game_progression_replay_test(
    pleb_progression_replay_report *report,
    char *error, size_t error_size)
{
    static const int prior_hp_base[PLEB_PARTY_COUNT] = {
        82, 96, 74, 88
    };
    static const int prior_hp_gain[PLEB_PARTY_COUNT] = {
        8, 9, 7, 8
    };
    static const int prior_pp_base[PLEB_PARTY_COUNT] = {
        20, 12, 28, 24
    };
    static const int prior_pp_gain[PLEB_PARTY_COUNT] = {
        4, 3, 5, 4
    };
    pleb_progression_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    char content_error[128];
    int previous_xp = 0;
    int member_index;
    int level;
    int stat;

    result.hash = UINT32_C(0x811c9dc5);
    if (!pleb_content_validate(
            content_error, sizeof content_error))
        return fail_test(error, error_size, content_error);
    if (PLEB_MEMBER_COUNT != PLEB_PARTY_COUNT ||
        PLEB_PROGRESSION.max_level != PLEB_MAX_LEVEL ||
        PLEB_PROGRESSION.unconscious_xp_percent != 50 ||
        PLEB_PROGRESSION.catch_up_level_gap != 2 ||
        PLEB_PROGRESSION.catch_up_xp_percent != 150)
        return fail_test(
            error, error_size,
            "authored progression policy drifted");

    for (level = 1; level <= PLEB_MAX_LEVEL; ++level) {
        int required = pleb_xp_for_level(level);
        if (required <= previous_xp ||
            (level == 1 &&
             required != PLEB_PROGRESSION.xp.base) ||
            (level == PLEB_MAX_LEVEL &&
             required != PLEB_PROGRESSION.xp.base +
                         PLEB_PROGRESSION.xp.gain))
            return fail_test(
                error, error_size,
                "XP growth curve endpoint or monotonicity failed");
        previous_xp = required;
        result.level_samples++;
        result.hash = replay_hash_step(
            result.hash, (uint32_t)required);
    }

    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        const pleb_member_def *definition =
            pleb_member(member_index);
        int previous[PLEB_STAT_COUNT] = {0};
        if (!definition ||
            strcmp(game_party_name(member_index),
                   definition->name) != 0 ||
            strcmp(game_role_name(member_index),
                   definition->role) != 0 ||
            strcmp(game_role_command_name(member_index),
                   definition->command) != 0 ||
            !definition->field_trait[0])
            return fail_test(
                error, error_size,
                "authored party identity did not reach runtime");
        for (level = 1; level <= PLEB_MAX_LEVEL; ++level) {
            int hp;
            int pp;
            for (stat = 0; stat < PLEB_STAT_COUNT; ++stat) {
                const pleb_growth_curve *curve =
                    &definition->stats[stat];
                int value = game_member_stat_at_level(
                    member_index, (pleb_stat)stat, level);
                if (value < previous[stat] ||
                    (level == 1 && value != curve->base) ||
                    (level == PLEB_MAX_LEVEL &&
                     value != curve->base + curve->gain))
                    return fail_test(
                        error, error_size,
                        "member stat growth endpoint or monotonicity failed");
                previous[stat] = value;
                result.stat_samples++;
                result.hash = replay_hash_step(
                    result.hash, (uint32_t)value);
            }
            hp = member_max_hp(member_index, level);
            pp = member_max_pp(member_index, level);
            if (hp !=
                    definition->hp_base +
                    definition->hp_per_vitality *
                    game_member_stat_at_level(
                        member_index, PLEB_STAT_VITALITY, level) ||
                pp !=
                    definition->pp_base +
                    definition->pp_per_intellect *
                    game_member_stat_at_level(
                        member_index, PLEB_STAT_INTELLECT, level) ||
                hp <
                    prior_hp_base[member_index] +
                    prior_hp_gain[member_index] * level ||
                pp <
                    prior_pp_base[member_index] +
                    prior_pp_gain[member_index] * level)
                return fail_test(
                    error, error_size,
                    "resource derivation or v17 ceiling compatibility failed");
            result.derived_samples += 2;
            result.level_samples++;
            result.hash = replay_hash_step(
                result.hash, (uint32_t)hp);
            result.hash = replay_hash_step(
                result.hash, (uint32_t)pp);
        }
    }
    result.coverage_mask |=
        GAME_REPLAY_PROGRESSION_CURVES |
        GAME_REPLAY_PROGRESSION_DERIVED;

    if (!replay_prepare_four(&game, 3))
        return fail_test(
            error, error_size,
            "progression mechanic setup failed");
    game.party[PLEB_ROLE_KID].bond = 0;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    game.party[PLEB_ROLE_KID].weapon = -1;
    game.party[PLEB_ROLE_KID].body = -1;
    game.party[PLEB_ROLE_KID].head = -1;
    game.party[PLEB_ROLE_KID].charm = -1;
    {
        const pleb_enemy_def *enemy =
            pleb_enemy(game.enemies[0].kind);
        const pleb_member_def *pip =
            pleb_member(PLEB_ROLE_KID);
        int offense = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_OFFENSE);
        int speed = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_SPEED);
        int nerve = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_NERVE);
        int luck = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_LUCK);
        int resistance = game_member_stat(
            &game, PLEB_ROLE_KID, PLEB_STAT_RESISTANCE);
        if (!enemy || !pip ||
            game_standard_bash_damage(
                &game, PLEB_ROLE_KID, 0, 0) !=
                maximum_int(1, offense - enemy->defense) ||
            enemy_damage_against(
                &game, enemy, PLEB_ROLE_KID) !=
                maximum_int(
                    1, enemy->attack -
                    (enemy->attack_kind == PLEB_ATTACK_ABILITY ?
                     game_member_defense(
                         &game, PLEB_ROLE_KID) / 2 :
                     game_member_defense(
                         &game, PLEB_ROLE_KID))) ||
            game_member_speed(&game, PLEB_ROLE_KID) != speed ||
            action_token_speed(&game, PLEB_ROLE_KID) != speed ||
            game_member_critical_chance(
                &game, PLEB_ROLE_KID, 0) !=
                clamp_int(5 + nerve / 2, 5, 35) ||
            game_member_survival_chance(
                &game, PLEB_ROLE_KID) !=
                clamp_int(nerve / 2, 0, 30) ||
            game.party[PLEB_ROLE_KID].max_hp !=
                pip->hp_base +
                pip->hp_per_vitality *
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_VITALITY) ||
            game.party[PLEB_ROLE_KID].max_pp !=
                pip->pp_base +
                pip->pp_per_intellect *
                game_member_stat(
                    &game, PLEB_ROLE_KID, PLEB_STAT_INTELLECT) ||
            game_member_accuracy(&game, PLEB_ROLE_KID) !=
                clamp_int(75 + luck, 25, 100) ||
            game_member_evasion(&game, PLEB_ROLE_KID) !=
                clamp_int(
                    luck / 2 + speed / 8 +
                    pip->evasion_bias, 0, 75) ||
            game_member_resistance(&game, PLEB_ROLE_KID) !=
                clamp_int(resistance, 0, 90))
            return fail_test(
                error, error_size,
                "a visible stat lost its documented mechanic");
    }
    result.derived_samples += PLEB_STAT_COUNT;
    result.coverage_mask |=
        GAME_REPLAY_PROGRESSION_STATS |
        GAME_REPLAY_PROGRESSION_UI;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "reward matrix could not join the full party");
    configure_progression_member(
        &game, PLEB_ROLE_KID, 10, 0, 0);
    configure_progression_member(
        &game, PLEB_ROLE_PAL, 10, 0, 0);
    configure_progression_member(
        &game, PLEB_ROLE_ODDBALL, 8, 0, 0);
    configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, 8, 0, 0);
    game.party[PLEB_ROLE_PAL].hp = 0;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    game.party[PLEB_ROLE_INVENTOR].hp = 0;
    game.party[PLEB_ROLE_INVENTOR].target_hp = 0;
    if (member_reward_xp(&game, PLEB_ROLE_KID, 40, 10) != 40 ||
        member_reward_xp(&game, PLEB_ROLE_PAL, 40, 10) != 20 ||
        member_reward_xp(
            &game, PLEB_ROLE_ODDBALL, 40, 10) != 60 ||
        member_reward_xp(
            &game, PLEB_ROLE_INVENTOR, 40, 10) != 30)
        return fail_test(
            error, error_size,
            "conscious, unconscious, or catch-up XP policy failed");
    result.reward_samples += 4;
    game.joined_mask &=
        ~(UINT32_C(1) << PLEB_ROLE_INVENTOR);
    if (member_reward_xp(
            &game, PLEB_ROLE_INVENTOR, 40, 10) != 0)
        return fail_test(
            error, error_size,
            "absent member received battle XP");
    result.reward_samples++;
    game.joined_mask |= UINT32_C(1) << PLEB_ROLE_INVENTOR;
    configure_progression_member(
        &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL, 0, 0);
    if (member_reward_xp(
            &game, PLEB_ROLE_KID, 40, PLEB_MAX_LEVEL) != 0)
        return fail_test(
            error, error_size,
            "maximum-level member retained battle XP");
    result.reward_samples++;
    configure_progression_member(
        &game, PLEB_ROLE_KID, 10, 0, 0);
    game.event_serial = UINT32_C(1);
    if (grant_encounter_rewards(
            &game, 0, 40, false, NULL, NULL) ||
        game.party[PLEB_ROLE_KID].xp != 40 ||
        game.party[PLEB_ROLE_PAL].xp != 20 ||
        game.party[PLEB_ROLE_ODDBALL].xp != 60 ||
        game.party[PLEB_ROLE_INVENTOR].xp != 30 ||
        game.party[PLEB_ROLE_PAL].hp != 1 ||
        game.party[PLEB_ROLE_INVENTOR].hp != 1)
        return fail_test(
            error, error_size,
            "reward policy did not integrate atomically");
    result.reward_samples += PLEB_PARTY_COUNT;
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_REWARDS;

    game_init(&game);
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        int required = pleb_xp_for_level(1);
        configure_progression_member(
            &game, member_index, 1, required - 1, 0);
        game.party[member_index].xp++;
        if (!level_member(
                &game.party[member_index], member_index) ||
            game.party[member_index].level != 2 ||
            game.party[member_index].xp != 0 ||
            game.party[member_index].max_hp !=
                member_max_hp(member_index, 2) ||
            game.party[member_index].max_pp !=
                member_max_pp(member_index, 2))
            return fail_test(
                error, error_size,
                "single-level boundary failed");
        refresh_member_psi(&game, member_index);
        result.reward_samples++;
    }
    configure_progression_member(
        &game, PLEB_ROLE_KID, 1,
        pleb_xp_for_level(1) + pleb_xp_for_level(2) + 5,
        10);
    if (!level_member(
            &game.party[PLEB_ROLE_KID], PLEB_ROLE_KID) ||
        game.party[PLEB_ROLE_KID].level != 3 ||
        game.party[PLEB_ROLE_KID].xp != 5)
        return fail_test(
            error, error_size,
            "multi-level XP rollover failed");
    configure_progression_member(
        &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL - 1,
        pleb_xp_for_level(PLEB_MAX_LEVEL - 1) + 99, 10);
    if (!level_member(
            &game.party[PLEB_ROLE_KID], PLEB_ROLE_KID) ||
        game.party[PLEB_ROLE_KID].level != PLEB_MAX_LEVEL ||
        game.party[PLEB_ROLE_KID].xp != 0)
        return fail_test(
            error, error_size,
            "maximum-level XP canonicalization failed");
    result.reward_samples += 2;
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_LEVELS;

    game_init(&game);
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        int bond;
        for (level = 1; level <= PLEB_MAX_LEVEL; ++level)
            for (bond = 0; bond <= 10; ++bond) {
                uint32_t expected = UINT32_C(0);
                size_t power_index;
                configure_progression_member(
                    &game, member_index, level, 0, bond);
                for (power_index = 0u;
                     power_index < PLEB_PSI_COUNT;
                     ++power_index)
                    if (PLEB_PSI[power_index].owner == member_index &&
                        level >= PLEB_PSI[power_index].unlock_level &&
                        bond >= PLEB_PSI[power_index].unlock_bond &&
                        game.story_stage >=
                            PLEB_PSI[power_index].unlock_stage)
                        expected |=
                            UINT32_C(1) <<
                            (unsigned int)power_index;
                if (game.party[member_index].learned_psi != expected)
                    return fail_test(
                        error, error_size,
                        "level/bond ability unlock matrix failed");
                result.unlock_samples++;
                result.hash = replay_hash_step(
                    result.hash, expected);
            }
    }
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_UNLOCKS;

    if (!replay_prepare_four(&game, 3))
        return fail_test(
            error, error_size,
            "Nerve boundary setup failed");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        static const int levels[] = {1, PLEB_MAX_LEVEL};
        size_t level_index;
        for (level_index = 0u;
             level_index < sizeof levels / sizeof levels[0];
             ++level_index) {
            int chance;
            int survivals = 0;
            int roll;
            configure_progression_member(
                &game, member_index, levels[level_index], 0, 0);
            chance = game_member_survival_chance(
                &game, member_index);
            for (roll = 0; roll < 100; ++roll) {
                enemy_attack_result attack;
                game.party[member_index].hp =
                    game.party[member_index].max_hp;
                game.party[member_index].target_hp = 1;
                game.party[member_index].condition =
                    PLEB_CONDITION_NONE;
                clear_member_defenses(
                    &game.party[member_index]);
                attack = resolve_enemy_hit(
                    &game, 0, member_index,
                    UINT32_C(0), UINT32_C(0),
                    UINT32_C(99), (uint32_t)roll);
                if (attack.damage < 1 ||
                    attack.nerve_attempts != 1 ||
                    attack.nerve_chance != chance ||
                    attack.nerve_roll != roll ||
                    (attack.nerve_survivals == 1) !=
                        (roll < chance) ||
                    game.party[member_index].target_hp !=
                        (roll < chance ? 1 : 0))
                    return fail_test(
                        error, error_size,
                        "Nerve probability or lethal boundary failed");
                survivals += attack.nerve_survivals;
                result.nerve_samples++;
            }
            if (survivals != chance)
                return fail_test(
                    error, error_size,
                    "Nerve 0-99 probability fixture drifted");
            result.hash = replay_hash_step(
                result.hash, (uint32_t)chance);
        }
    }
    clear_battle_log(&game);
    configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    game.party[PLEB_ROLE_KID].target_hp = 1;
    {
        const pleb_enemy_def *enemy =
            pleb_enemy(game.enemies[0].kind);
        enemy_attack_result attack = resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(99), UINT32_C(0));
        push_enemy_attack_log(
            &game, enemy, PLEB_ROLE_KID, &attack);
        if (!enemy || attack.nerve_survivals != 1 ||
            !battle_log_contains(&game, "NERVE:") ||
            !battle_log_contains(&game, "chance"))
            return fail_test(
                error, error_size,
                "Nerve cause was absent from the battle log");
    }
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_NERVE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "progression save setup could not join party");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        static const int levels[PLEB_PARTY_COUNT] = {
            3, 7, 11, 15
        };
        int saved_level = levels[member_index];
        configure_progression_member(
            &game, member_index, saved_level,
            pleb_xp_for_level(saved_level) / 2,
            member_index + 1);
    }
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(
            &restored, payload, sizeof payload) ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return fail_test(
            error, error_size,
            "progression save round trip was not canonical");
    for (member_index = 0;
         member_index < PLEB_PARTY_COUNT;
         ++member_index) {
        for (stat = 0; stat < PLEB_STAT_COUNT; ++stat)
            if (game_member_stat(
                    &game, member_index, (pleb_stat)stat) !=
                game_member_stat(
                    &restored, member_index, (pleb_stat)stat))
                return fail_test(
                    error, error_size,
                    "derived stat changed across save/load");
        if (game_member_xp_to_next(&game, member_index) !=
            game_member_xp_to_next(
                &restored, member_index))
            return fail_test(
                error, error_size,
                "XP-to-next changed across save/load");
    }
    configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, PLEB_MAX_LEVEL, 0, 10);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "level-cap compatibility save could not encode");
    put_u32(
        payload + GAME_MODERN_PARTY_OFFSET +
            (size_t)PLEB_ROLE_INVENTOR * GAME_MODERN_MEMBER_BYTES +
            GAME_MODERN_MEMBER_XP_OFFSET,
        UINT32_C(77));
    if (!game_save_decode(
            &restored, payload, sizeof payload) ||
        restored.party[PLEB_ROLE_INVENTOR].level != PLEB_MAX_LEVEL ||
        restored.party[PLEB_ROLE_INVENTOR].xp != 0 ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES)
        return fail_test(
            error, error_size,
            "prior v17 level-cap XP did not canonicalize");
    result.roundtrips++;
    result.hash = replay_hash_step(
        result.hash,
        kilixstate_crc32(payload, sizeof payload));
    result.coverage_mask |= GAME_REPLAY_PROGRESSION_SAVE;

    for (stat = 0; stat < PLEB_STAT_COUNT; ++stat)
        if (strcmp(game_stat_name((pleb_stat)stat), "?") == 0)
            return fail_test(
                error, error_size,
                "visible stat label is missing");

    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.level_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.stat_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.derived_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.reward_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.nerve_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_PROGRESSION_ALL ||
        result.level_samples != 100 ||
        result.stat_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * PLEB_STAT_COUNT ||
        result.derived_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * 2 +
            PLEB_STAT_COUNT ||
        result.reward_samples != 16 ||
        result.unlock_samples !=
            PLEB_PARTY_COUNT * PLEB_MAX_LEVEL * 11 ||
        result.nerve_samples !=
            PLEB_PARTY_COUNT * 2 * 100 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_PROGRESSION_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "progression replay mismatch mask=%08" PRIx32
                " levels=%d stats=%d derived=%d rewards=%d "
                "unlocks=%d nerve=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.level_samples,
                result.stat_samples, result.derived_samples,
                result.reward_samples, result.unlock_samples,
                result.nerve_samples, result.roundtrips,
                result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static int replay_power_index(const char *id)
{
    size_t index;
    if (!id) return -1;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index)
        if (strcmp(PLEB_PSI[index].id, id) == 0)
            return (int)index;
    return -1;
}

static bool prepare_power_world(game_state *game)
{
    int member;
    if (!game) return false;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR))
        return false;
    game->story_stage = 20;
    game->known_destinations = destination_mask_all();
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        configure_progression_member(
            game, member, PLEB_MAX_LEVEL, 0, 10);
        game->party[member].pp = game->party[member].max_pp;
        game->party[member].condition = PLEB_CONDITION_NONE;
    }
    game->active_member = PLEB_ROLE_KID;
    game->selected_party = PLEB_ROLE_KID;
    return true;
}

static bool replay_battle_power_fixture(
    const pleb_psi_def *power, uint32_t *signature,
    char *error, size_t error_size)
{
    game_state game;
    psi_application_result application;
    int actor;
    int target;
    int index;
    if (!power || !signature ||
        !psi_allows_context(power, PLEB_POWER_BATTLE) ||
        !replay_prepare_four(&game, 3))
        return fail_test(
            error, error_size,
            "battle power fixture setup failed");
    game.story_stage = 20;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        configure_progression_member(
            &game, index, PLEB_MAX_LEVEL, 0, 10);
        game.party[index].pp = game.party[index].max_pp;
        game.party[index].condition = PLEB_CONDITION_BLUE;
        game.party[index].target_hp =
            maximum_int(1, game.party[index].max_hp / 2);
    }
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].kind = 3;
        game.enemies[index].max_hp = 1000;
        game.enemies[index].hp = 1000;
        game.enemies[index].mood = 100;
        game.enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    actor = power->owner;
    target = (actor + 1) % PLEB_PARTY_COUNT;
    game.active_member = actor;
    game.selected_party = target;
    game.target_enemy = 0;
    game.rng = UINT32_C(1);
    if (power->effect == PLEB_PSI_REVIVE) {
        game.party[target].hp = 0;
        game.party[target].target_hp = 0;
    } else {
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            game.party[index].hp = game.party[index].target_hp;
    }
    if (power->effect == PLEB_PSI_RESTORE_PP)
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (index != actor)
                game.party[index].pp = 0;
    application = apply_psi_detailed(
        &game, power, target, 0, 2);
    if (application.targets < 1 ||
        (psi_effect_targets_allies(power->effect) &&
         application.affected < 1) ||
        (!psi_effect_targets_allies(power->effect) &&
         application.attempted_hits < 1) ||
        ((power->effect == PLEB_PSI_DAMAGE ||
          power->effect == PLEB_PSI_MOOD) &&
         application.amount < 1))
        return fail_test(
            error, error_size,
            "authored battle power did not resolve its category");
    *signature = replay_hash_step(
        *signature, (uint32_t)application.targets);
    *signature = replay_hash_step(
        *signature, (uint32_t)application.affected);
    *signature = replay_hash_step(
        *signature, (uint32_t)application.amount);
    return true;
}

bool game_power_replay_test(
    pleb_power_replay_report *report,
    char *error, size_t error_size)
{
    pleb_power_replay_report result = {0};
    int category_counts[PLEB_POWER_CATEGORY_COUNT] = {0};
    int category_fixtures[PLEB_POWER_CATEGORY_COUNT] = {0};
    int owner_counts[PLEB_PARTY_COUNT] = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    int family_count = 0;
    int member;
    int index;
    result.hash = UINT32_C(2166136261);
    if (PLEB_PSI_COUNT != 32u ||
        !pleb_content_validate(NULL, 0u))
        return fail_test(
            error, error_size,
            "the 32-record power catalog is invalid");
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        bool first_family = true;
        int other;
        if (power->owner < 0 || power->owner >= PLEB_PARTY_COUNT ||
            power->category < PLEB_POWER_OFFENSE ||
            power->category >= PLEB_POWER_CATEGORY_COUNT ||
            power->resource != PLEB_POWER_RESOURCE_PP ||
            power->cost < 1 || power->tier < 1 || power->tier > 4 ||
            power->unlock_stage < 0 || power->unlock_stage > 20 ||
            power->contexts == UINT32_C(0) ||
            strcmp(
                game_power_category_name((int)power->category), "?") == 0)
            return fail_test(
                error, error_size,
                "power catalog lost explicit runtime metadata");
        owner_counts[power->owner]++;
        category_counts[power->category]++;
        for (other = 0; other < index; ++other)
            if (strcmp(PLEB_PSI[other].family, power->family) == 0) {
                first_family = false;
                break;
            }
        if (first_family) family_count++;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)power->owner |
            (uint32_t)power->category << 4 |
            (uint32_t)power->tier << 8 |
            power->contexts << 12);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)power->power |
            (uint32_t)power->accuracy << 16);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)power->cost |
            (uint32_t)power->unlock_level << 12 |
            (uint32_t)power->unlock_bond << 20 |
            (uint32_t)power->unlock_stage << 24);
        result.powers++;
    }
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (owner_counts[member] != 8)
            return fail_test(
                error, error_size,
                "power ownership is not eight records per member");
    for (index = 0; index < PLEB_POWER_CATEGORY_COUNT; ++index) {
        if (category_counts[index] < 2)
            return fail_test(
                error, error_size,
                "a required power category has fewer than two records");
        result.categories++;
    }
    result.families = family_count;
    result.coverage_mask |=
        GAME_REPLAY_POWER_CATALOG |
        GAME_REPLAY_POWER_CATEGORIES |
        GAME_REPLAY_POWER_UI;

    {
        static const char *const tier_ids[4] = {
            "pulse_a", "pulse_b", "pulse_c", "pulse_d"
        };
        static const pleb_target_mode expected_targets[4] = {
            PLEB_TARGET_ONE_ENEMY,
            PLEB_TARGET_ENEMY_GROUP,
            PLEB_TARGET_ALL_ENEMIES,
            PLEB_TARGET_ALL_ENEMIES
        };
        static const int expected_target_counts[4] = {1, 2, 3, 3};
        const pleb_psi_def *previous = NULL;
        for (index = 0; index < 4; ++index) {
            int power_index = replay_power_index(tier_ids[index]);
            const pleb_psi_def *power = pleb_psi(power_index);
            psi_application_result application;
            int enemy;
            if (!power || power->tier != index + 1 ||
                power->target != expected_targets[index] ||
                strcmp(power->family, "curb_pulse") != 0 ||
                (previous &&
                 (power->power <= previous->power ||
                  power->accuracy <= previous->accuracy ||
                  power->cost <= previous->cost)))
                return fail_test(
                    error, error_size,
                    "four-tier power family metadata regressed");
            if (!replay_prepare_four(&game, 3))
                return fail_test(
                    error, error_size,
                    "four-tier runtime setup failed");
            game.story_stage = 20;
            configure_progression_member(
                &game, PLEB_ROLE_KID, PLEB_MAX_LEVEL, 0, 10);
            game.active_member = PLEB_ROLE_KID;
            game.target_enemy = 0;
            game.enemy_count = 3;
            for (enemy = 0; enemy < 3; ++enemy) {
                game.enemies[enemy].kind = enemy < 2 ? 3 : 4;
                game.enemies[enemy].max_hp = 2000;
                game.enemies[enemy].hp = 2000;
                game.enemies[enemy].mood = 100;
                game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
            }
            game.rng = UINT32_C(1);
            application = apply_psi_detailed(
                &game, power, PLEB_ROLE_KID, 0, 2);
            if (application.targets != expected_target_counts[index] ||
                application.amount < 1)
                return fail_test(
                    error, error_size,
                    "four-tier target breadth or effect did not grow");
            result.hash = replay_hash_step(
                result.hash,
                (uint32_t)application.targets |
                (uint32_t)application.amount << 8);
            result.tier_samples++;
            previous = power;
        }
    }
    result.coverage_mask |= GAME_REPLAY_POWER_FAMILIES;

    if (!prepare_power_world(&game))
        return fail_test(
            error, error_size,
            "power unlock matrix setup failed");
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        uint32_t bit = UINT32_C(1) << (unsigned int)index;
        game.story_stage = power->unlock_stage;
        configure_progression_member(
            &game, power->owner, power->unlock_level,
            0, power->unlock_bond);
        if ((game.party[power->owner].learned_psi & bit) == UINT32_C(0))
            return fail_test(
                error, error_size,
                "power failed its exact unlock boundary");
        result.unlock_samples++;
        if (power->unlock_level > 1) {
            configure_progression_member(
                &game, power->owner, power->unlock_level - 1,
                0, power->unlock_bond);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return fail_test(
                    error, error_size,
                    "power ignored its level prerequisite");
            result.unlock_samples++;
        }
        if (power->unlock_bond > 0) {
            configure_progression_member(
                &game, power->owner, power->unlock_level,
                0, power->unlock_bond - 1);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return fail_test(
                    error, error_size,
                    "power ignored its Bond prerequisite");
            result.unlock_samples++;
        }
        if (power->unlock_stage > 0) {
            game.story_stage = power->unlock_stage - 1;
            configure_progression_member(
                &game, power->owner, power->unlock_level,
                0, power->unlock_bond);
            if ((game.party[power->owner].learned_psi & bit) != UINT32_C(0))
                return fail_test(
                    error, error_size,
                    "power ignored its story-stage prerequisite");
            result.unlock_samples++;
        }
        result.hash = replay_hash_step(
            result.hash,
            bit ^ (uint32_t)result.unlock_samples);
    }
    result.coverage_mask |= GAME_REPLAY_POWER_UNLOCKS;

    for (index = 0; index < PLEB_POWER_CATEGORY_COUNT; ++index) {
        int power_index;
        if (index == PLEB_POWER_FIELD ||
            index == PLEB_POWER_TELEPORT)
            continue;
        for (power_index = 0;
             (size_t)power_index < PLEB_PSI_COUNT &&
             category_fixtures[index] < 2;
             ++power_index) {
            const pleb_psi_def *power = &PLEB_PSI[power_index];
            if ((int)power->category != index ||
                !psi_allows_context(power, PLEB_POWER_BATTLE))
                continue;
            if (!replay_battle_power_fixture(
                    power, &result.hash, error, error_size))
                return false;
            category_fixtures[index]++;
            result.battle_samples++;
        }
        if (category_fixtures[index] != 2)
            return fail_test(
                error, error_size,
                "battle category lacks two runtime fixtures");
    }
    result.coverage_mask |= GAME_REPLAY_POWER_BATTLE;

    {
        int sidewalk = replay_power_index("sidewalk_patch");
        int weather = replay_power_index("weather_break");
        int revival = replay_power_index("revival_receipt");
        int recall = replay_power_index("curb_recall");
        int route = replay_power_index("route_fold");
        int open_channel = replay_power_index("open_channel");
        int pulse = replay_power_index("pulse_a");
        int quiet = replay_power_index("hypnosis");
        int before_pp;
        int before_target;
        int before_area;
        psi_application_result application;
        if (sidewalk < 0 || weather < 0 || revival < 0 ||
            recall < 0 || route < 0 || open_channel < 0 ||
            pulse < 0 || quiet < 0)
            return fail_test(
                error, error_size,
                "power behavior fixtures are unavailable");

        if (!prepare_power_world(&game) ||
            game_toggle_power(&game) != GAME_EVENT_CONFIRM ||
            game.mode != GAME_MODE_POWER ||
            !strstr(game.message, "TELEPORT") ||
            !strstr(game.message, "T1"))
            return fail_test(
                error, error_size,
                "field power menu did not expose category and tier");
        result.field_samples++;
        game.active_member = PLEB_ROLE_INVENTOR;
        game.selected_psi[PLEB_ROLE_INVENTOR] = sidewalk;
        game.selected_party = PLEB_ROLE_KID;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != before_pp ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "no-effect field healing spent PP");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp - 30;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].hp;
        before_target = game.party[PLEB_ROLE_KID].target_hp;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (use_field_power(&game) != GAME_EVENT_HEAL ||
            game.party[PLEB_ROLE_KID].target_hp <= before_target ||
            game.party[PLEB_ROLE_INVENTOR].pp !=
                before_pp - PLEB_PSI[sidewalk].cost)
            return fail_test(
                error, error_size,
                "field healing effect or PP cost failed");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_FIELD]++;

        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp - 20;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].hp;
        game.party[PLEB_ROLE_INVENTOR].pp = 0;
        before_target = game.party[PLEB_ROLE_KID].target_hp;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != 0 ||
            game.party[PLEB_ROLE_KID].target_hp != before_target ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "zero-PP field recovery changed its target or resource");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        game.party[PLEB_ROLE_INVENTOR].pp =
            game.party[PLEB_ROLE_INVENTOR].max_pp;

        game.selected_psi[PLEB_ROLE_INVENTOR] = weather;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            game.party[member].condition = PLEB_CONDITION_BLUE;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (use_field_power(&game) != GAME_EVENT_STATUS ||
            game.party[PLEB_ROLE_INVENTOR].pp !=
                before_pp - PLEB_PSI[weather].cost)
            return fail_test(
                error, error_size,
                "field all-party cure failed");
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            if (game.party[member].condition != PLEB_CONDITION_NONE)
                return fail_test(
                    error, error_size,
                    "field cure left a joined condition");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_FIELD]++;

        game.active_member = PLEB_ROLE_PAL;
        game.selected_psi[PLEB_ROLE_PAL] = revival;
        game.selected_party = PLEB_ROLE_ODDBALL;
        game.party[PLEB_ROLE_ODDBALL].hp = 0;
        game.party[PLEB_ROLE_ODDBALL].target_hp = 0;
        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (use_field_power(&game) != GAME_EVENT_HEAL ||
            game.party[PLEB_ROLE_ODDBALL].hp != 1 ||
            game.party[PLEB_ROLE_ODDBALL].target_hp <= 1 ||
            game.party[PLEB_ROLE_PAL].pp !=
                before_pp - PLEB_PSI[revival].cost)
            return fail_test(
                error, error_size,
                "field revival boundary failed");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_PAL].pp != before_pp ||
            !strstr(game.message, "target is not legal") ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "invalid revival target spent PP or hid its cause");
        result.field_samples++;
        result.recovery_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return fail_test(
                error, error_size,
                "field recall setup failed");
        if (!transition_party(
                &game, 1, PLEB_AREAS[1].destination_x,
                PLEB_AREAS[1].destination_y))
            return fail_test(
                error, error_size,
                "field recall could not leave its checkpoint");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = recall;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (use_field_power(&game) != GAME_EVENT_DOOR ||
            game.area != game.checkpoint_area ||
            game.player_x != game.checkpoint_x ||
            game.player_y != game.checkpoint_y ||
            game.party[PLEB_ROLE_KID].pp !=
                before_pp - PLEB_PSI[recall].cost)
            return fail_test(
                error, error_size,
                "checkpoint recall did not land atomically");
        result.field_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_TELEPORT]++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = recall;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].pp != before_pp ||
            !strstr(game.message, "already at") ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "same-landing recall spent PP or hid its cause");
        result.field_samples++;
        result.cost_samples++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = 2;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        if (use_field_power(&game) != GAME_EVENT_DOOR ||
            game.area != 2 ||
            game.party[PLEB_ROLE_ODDBALL].pp !=
                before_pp - PLEB_PSI[route].cost)
            return fail_test(
                error, error_size,
                "visited-route power did not land atomically");
        result.field_samples++;
        result.cost_samples++;
        category_fixtures[PLEB_POWER_TELEPORT]++;

        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = (int)PLEB_AREA_COUNT;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        before_area = game.area;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.area != before_area ||
            game.party[PLEB_ROLE_ODDBALL].pp != before_pp ||
            !strstr(game.message, "not known") ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "unknown-route power moved, spent PP, or hid its cause");
        result.field_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return fail_test(
                error, error_size,
                "interrupted route setup failed");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = route;
        game.selected_destination = 1;
        game.field_enemies[0].mode = PLEB_FIELD_NOTICE;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        before_area = game.area;
        if (use_field_power(&game) != GAME_EVENT_NOTICE ||
            game.area != before_area ||
            game.party[PLEB_ROLE_ODDBALL].pp != before_pp ||
            !strstr(game.message, "no PP spent"))
            return fail_test(
                error, error_size,
                "interrupted teleport moved or spent PP");
        result.field_samples++;
        result.cost_samples++;

        if (!prepare_power_world(&game))
            return fail_test(
                error, error_size,
                "field context rejection setup failed");
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_ROLE_KID;
        game.selected_psi[PLEB_ROLE_KID] = pulse;
        before_pp = game.party[PLEB_ROLE_KID].pp;
        if (use_field_power(&game) != GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].pp != before_pp)
            return fail_test(
                error, error_size,
                "battle-only power resolved in the field");
        result.field_samples++;
        result.cost_samples++;

        if (!replay_prepare_four(&game, 3))
            return fail_test(
                error, error_size,
                "battle context rejection setup failed");
        game.story_stage = 20;
        configure_progression_member(
            &game, PLEB_ROLE_INVENTOR, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_INVENTOR].pp =
            game.party[PLEB_ROLE_INVENTOR].max_pp;
        game.active_member = PLEB_ROLE_INVENTOR;
        game.selected_psi[PLEB_ROLE_INVENTOR] = sidewalk;
        before_pp = game.party[PLEB_ROLE_INVENTOR].pp;
        if (battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_INVENTOR].pp != before_pp)
            return fail_test(
                error, error_size,
                "field-only power resolved in battle");
        result.battle_samples++;
        result.cost_samples++;

        if (!replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "on-cast power cost setup failed");
        game.story_stage = 20;
        configure_progression_member(
            &game, PLEB_ROLE_ODDBALL, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_ODDBALL].pp =
            game.party[PLEB_ROLE_ODDBALL].max_pp;
        game.active_member = PLEB_ROLE_ODDBALL;
        game.selected_psi[PLEB_ROLE_ODDBALL] = quiet;
        game.target_enemy = 0;
        before_pp = game.party[PLEB_ROLE_ODDBALL].pp;
        if (battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_PSI ||
            game.party[PLEB_ROLE_ODDBALL].pp !=
                before_pp - PLEB_PSI[quiet].cost)
            return fail_test(
                error, error_size,
                "on-cast PP policy did not charge an immune cast");
        result.battle_samples++;
        result.cost_samples++;

        if (!replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "on-effect battle cost setup failed");
        game.story_stage = 20;
        configure_progression_member(
            &game, PLEB_ROLE_PAL, PLEB_MAX_LEVEL, 0, 10);
        game.party[PLEB_ROLE_PAL].pp =
            game.party[PLEB_ROLE_PAL].max_pp;
        game.active_member = PLEB_ROLE_PAL;
        game.selected_psi[PLEB_ROLE_PAL] = 3;
        game.selected_party = PLEB_ROLE_KID;
        game.party[PLEB_ROLE_KID].hp =
            game.party[PLEB_ROLE_KID].max_hp;
        game.party[PLEB_ROLE_KID].target_hp =
            game.party[PLEB_ROLE_KID].max_hp;
        before_pp = game.party[PLEB_ROLE_PAL].pp;
        if (battle_command(&game, PLEB_COMMAND_PSI, false) !=
                GAME_EVENT_PSI ||
            game.party[PLEB_ROLE_PAL].pp != before_pp)
            return fail_test(
                error, error_size,
                "on-effect battle no-op spent PP");
        result.battle_samples++;
        result.cost_samples++;

        if (!replay_prepare_four(&game, 3))
            return fail_test(
                error, error_size,
                "PP recovery setup failed");
        game.story_stage = 20;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            configure_progression_member(
                &game, member, PLEB_MAX_LEVEL, 0, 10);
            game.party[member].pp =
                member == PLEB_ROLE_ODDBALL ?
                game.party[member].max_pp : 0;
        }
        game.active_member = PLEB_ROLE_ODDBALL;
        application = apply_psi_detailed(
            &game, &PLEB_PSI[open_channel],
            PLEB_ROLE_KID, 0, 0);
        if (application.affected != 3 ||
            application.amount != 3 * PLEB_PSI[open_channel].power)
            return fail_test(
                error, error_size,
                "all-party PP recovery did not respect its cap");
        result.battle_samples++;
        result.recovery_samples++;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)application.amount |
            (uint32_t)application.affected << 16);
    }
    if (category_fixtures[PLEB_POWER_FIELD] != 2 ||
        category_fixtures[PLEB_POWER_TELEPORT] != 2)
        return fail_test(
            error, error_size,
            "field categories lack two runtime fixtures");
    result.coverage_mask |=
        GAME_REPLAY_POWER_FIELD |
        GAME_REPLAY_POWER_RECOVERY |
        GAME_REPLAY_POWER_COST;

    if (!prepare_power_world(&game))
        return fail_test(
            error, error_size,
            "power save normalization setup failed");
    game.mode = GAME_MODE_POWER;
    game.return_mode = GAME_MODE_WORLD;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_psi[PLEB_ROLE_INVENTOR] =
        replay_power_index("sidewalk_patch");
    game.selected_party = PLEB_ROLE_KID;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_WORLD ||
        restored.return_mode != GAME_MODE_WORLD ||
        restored.selected_psi[PLEB_ROLE_INVENTOR] !=
            game.selected_psi[PLEB_ROLE_INVENTOR] ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return fail_test(
            error, error_size,
            "transient power menu did not normalize in v17");
    result.roundtrips++;
    result.hash = replay_hash_step(
        result.hash, kilixstate_crc32(payload, sizeof payload));
    result.coverage_mask |= GAME_REPLAY_POWER_SAVE;

    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.powers);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.categories);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.families);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.tier_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.battle_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.field_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.recovery_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.cost_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_POWER_ALL ||
        result.powers != 32 ||
        result.categories != PLEB_POWER_CATEGORY_COUNT ||
        result.families != 28 ||
        result.tier_samples != 4 ||
        result.unlock_samples != 104 ||
        result.battle_samples != 16 ||
        result.field_samples != 13 ||
        result.recovery_samples != 7 ||
        result.cost_samples != 15 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_POWER_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "power replay mismatch mask=%08" PRIx32
                " powers=%d categories=%d families=%d tiers=%d "
                "unlocks=%d battle=%d field=%d recovery=%d "
                "costs=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.powers,
                result.categories, result.families,
                result.tier_samples, result.unlock_samples,
                result.battle_samples, result.field_samples,
                result.recovery_samples, result.cost_samples,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static void replay_record_outcome(pleb_battle_replay_report *report,
                                  pleb_battle_outcome outcome)
{
    if (!report || outcome <= PLEB_BATTLE_OUTCOME_NONE ||
        outcome >= PLEB_BATTLE_OUTCOME_COUNT)
        return;
    report->outcome_mask |=
        UINT32_C(1) << (unsigned int)outcome;
    report->hash = replay_hash_step(report->hash, (uint32_t)outcome);
}

static bool mortal_boundary_test(char *error, size_t error_size)
{
    game_state game;
    int guard;
    game_init(&game);
    if (!game_party_leave(&game, PLEB_ROLE_ODDBALL) ||
        !game_party_leave(&game, PLEB_ROLE_PAL) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "mortal-state setup failed");
    game.transition_ticks = 0;
    game.party[0].hp = 5;
    game.party[0].target_hp = 0;
    if (game_member_vital_state(&game, 0) != PLEB_VITAL_MORTAL)
        return fail_test(error, error_size, "rolling HP did not enter MORTAL");
    game.selected_party = 0;
    game.selected_item = 0;
    game.personal_inventory[PLEB_ROLE_KID][0] = 2;
    if (use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_READY ||
        game.party[0].hp != 5 || game.party[0].target_hp <= 0)
        return fail_test(error, error_size, "MORTAL rescue boundary failed");
    game.party[0].target_hp = game.party[0].max_hp - 1;
    if (use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[0].target_hp != game.party[0].max_hp)
        return fail_test(error, error_size, "rolling HP heal cap failed");
    game.party[0].hp = 5;
    game.party[0].target_hp = 3;
    enemy_action(&game, 0);
    enemy_action(&game, 1);
    if (game.party[0].target_hp != 0 ||
        game.party[0].hp != 5 ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_MORTAL)
        return fail_test(error, error_size, "multi-hit MORTAL boundary failed");
    for (guard = 0; guard < 12 &&
                    game.mode == GAME_MODE_ENCOUNTER; ++guard)
        game_update(&game);
    if (game.mode != GAME_MODE_WORLD ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_DEFEAT ||
        game_member_vital_state(&game, 0) != PLEB_VITAL_READY)
        return fail_test(error, error_size, "MORTAL failure boundary failed");

    game_init(&game);
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "battle-end MORTAL setup failed");
    game.party[0].hp = 5;
    game.party[0].target_hp = 0;
    game.enemies[0].condition = PLEB_ENEMY_SURRENDERED;
    game.enemies[1].condition = PLEB_ENEMY_SURRENDERED;
    if (complete_battle(&game) != GAME_EVENT_VICTORY ||
        game.party[0].target_hp != 1 ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_SURRENDER)
        return fail_test(error, error_size,
                         "battle-end MORTAL stabilization failed");
    return true;
}

static bool target_mode_replay_test(pleb_battle_replay_report *report,
                                    char *error, size_t error_size)
{
    game_state game;
    pleb_psi_def power = {
        .id = "replay",
        .name = "Replay PSI",
        .description = "Exercises target masks.",
        .owner = PLEB_ROLE_KID,
        .unlock_level = 1,
        .power = 1,
        .effect = PLEB_PSI_DAMAGE,
        .target = PLEB_TARGET_NONE
    };
    int mode;
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(&game, 5, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "target-mode replay setup failed");
    game.transition_ticks = 0;
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.target_enemy = 1;
    for (mode = PLEB_TARGET_SELF; mode < PLEB_TARGET_MODE_COUNT; ++mode) {
        psi_target_masks masks;
        uint32_t expected_party = 0u;
        uint32_t expected_enemies = 0u;
        power.target = (pleb_target_mode)mode;
        power.effect =
            mode <= PLEB_TARGET_ALL_ALLIES ?
            PLEB_PSI_HEAL : PLEB_PSI_DAMAGE;
        if (mode == PLEB_TARGET_SELF)
            expected_party =
                UINT32_C(1) << (unsigned int)game.active_member;
        else if (mode == PLEB_TARGET_ONE_ALLY)
            expected_party =
                UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR;
        else if (mode == PLEB_TARGET_ALL_ALLIES)
            expected_party = PLEB_PARTY_MASK;
        else if (mode == PLEB_TARGET_ONE_ENEMY)
            expected_enemies = UINT32_C(2);
        else if (mode == PLEB_TARGET_ENEMY_GROUP)
            expected_enemies = UINT32_C(6);
        else if (mode == PLEB_TARGET_ALL_ENEMIES)
            expected_enemies = UINT32_C(7);
        masks = resolve_psi_targets(
            &game, &power, game.selected_party, game.target_enemy);
        if (mode == PLEB_TARGET_RANDOM) {
            if (masks.enemies == 0u ||
                (masks.enemies & (masks.enemies - UINT32_C(1))) != 0u ||
                (masks.enemies & UINT32_C(7)) == 0u)
                return fail_test(error, error_size,
                                 "random target mode was not singular");
        } else if (masks.party != expected_party ||
                   masks.enemies != expected_enemies) {
            return fail_test(error, error_size,
                             "explicit PSI target mask drifted");
        }
        report->target_mode_mask |=
            UINT32_C(1) << (unsigned int)mode;
        report->hash = replay_hash_step(
            report->hash, masks.party | (masks.enemies << 8));
    }
    power.target = PLEB_TARGET_RANDOM;
    power.effect = PLEB_PSI_HEAL;
    {
        psi_target_masks masks = resolve_psi_targets(
            &game, &power, game.selected_party, game.target_enemy);
        if (masks.party == 0u ||
            (masks.party & (masks.party - UINT32_C(1))) != 0u ||
            (masks.party & PLEB_PARTY_MASK) == 0u)
            return fail_test(error, error_size,
                             "random ally target mode was not singular");
    }
    return true;
}

static bool action_order_is_stable(const game_state *game)
{
    uint32_t token_mask = 0u;
    int index;
    if (!game || game->action_order_count < 1 ||
        game->action_order_count > PLEB_ACTION_SLOTS)
        return false;
    for (index = 0; index < game->action_order_count; ++index) {
        int token = game->action_order[index];
        uint32_t bit;
        if (token < 0 || token >= PLEB_ACTION_SLOTS ||
            game->action_scores[index] < 1)
            return false;
        bit = UINT32_C(1) << (unsigned int)token;
        if ((token_mask & bit) != 0u) return false;
        token_mask |= bit;
        if (index > 0 &&
            (game->action_scores[index - 1] <
                 game->action_scores[index] ||
             (game->action_scores[index - 1] ==
                  game->action_scores[index] &&
              game->action_order[index - 1] > token)))
            return false;
    }
    return true;
}

static bool action_order_replay_test(pleb_battle_replay_report *report,
                                     char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    game_state repeated;
    uint8_t payload[GAME_SAVE_BYTES];
    uint32_t variance_mask = 0u;
    bool tie_seen = false;
    int sample;
    int index;
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size, "action-order replay setup failed");
    game.transition_ticks = 0;
    if (game.action_order_count != PLEB_ACTION_SLOTS ||
        game.action_order_cursor < 1 ||
        game.action_order[game.action_order_cursor - 1] !=
            game.active_member ||
        !action_order_is_stable(&game))
        return fail_test(error, error_size, "action-order cursor is invalid");

    for (sample = 0; sample < 100000; ++sample) {
        game.battle_round = 2;
        game.encounter_advantage = PLEB_ADVANTAGE_NORMAL;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            game.party[index].hp = game.party[index].max_hp;
            game.party[index].target_hp = game.party[index].max_hp;
            game.party[index].condition = PLEB_CONDITION_NONE;
        }
        for (index = 0; index < game.enemy_count; ++index) {
            game.enemies[index].hp = game.enemies[index].max_hp;
            game.enemies[index].condition = PLEB_ENEMY_NORMAL;
        }
        build_action_order(&game);
        if (game.action_order_count != PLEB_ACTION_SLOTS ||
            !action_order_is_stable(&game))
            return fail_test(error, error_size,
                             "seeded action-order property failed");
        for (index = 1; index < game.action_order_count; ++index)
            if (game.action_scores[index - 1] ==
                game.action_scores[index])
                tie_seen = true;
        for (index = 0; index < game.action_order_count; ++index) {
            int token = game.action_order[index];
            int variance =
                game.action_scores[index] -
                action_score_with_variance(&game, token, 0);
            if (variance < -GAME_ACTION_VARIANCE ||
                variance > GAME_ACTION_VARIANCE)
                return fail_test(error, error_size,
                                 "action variance escaped its bound");
            variance_mask |= UINT32_C(1) <<
                (unsigned int)(variance + GAME_ACTION_VARIANCE);
        }
    }
    if (variance_mask != UINT32_C(0x7f) || !tie_seen)
        return fail_test(error, error_size,
                         "action variance or stable ties lacked coverage");

    repeated = game;
    build_action_order(&game);
    build_action_order(&repeated);
    if (game.rng != repeated.rng ||
        memcmp(game.action_order, repeated.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(game.action_scores, repeated.action_scores,
               sizeof game.action_scores) != 0)
        return fail_test(error, error_size,
                         "same-seed action order was not reproducible");

    for (index = PLEB_ADVANTAGE_NORMAL;
         index < PLEB_ADVANTAGE_COUNT; ++index) {
        game_state opening;
        int position;
        game_init(&opening);
        opening.rng = UINT32_C(0x51a7e123);
        if (!game_party_join(&opening, PLEB_ROLE_INVENTOR) ||
            game_begin_group_with_advantage(
                &opening, 4, -1,
                (pleb_encounter_advantage)index) !=
                GAME_EVENT_ENCOUNTER ||
            opening.encounter_advantage !=
                (pleb_encounter_advantage)index ||
            !action_order_is_stable(&opening))
            return fail_test(error, error_size,
                             "advantage encounter setup was not stable");
        if (index == PLEB_ADVANTAGE_PARTY) {
            for (position = 0; position < PLEB_PARTY_COUNT; ++position)
                if (opening.action_order[position] >= PLEB_PARTY_COUNT)
                    return fail_test(error, error_size,
                                     "party opening lost readiness priority");
        } else if (index == PLEB_ADVANTAGE_ENEMY) {
            for (position = 0; position < PLEB_ENEMY_SLOTS; ++position)
                if (opening.action_order[position] < PLEB_PARTY_COUNT)
                    return fail_test(error, error_size,
                                     "enemy ambush lost readiness priority");
        }
        if (report)
            report->advantage_mask |=
                UINT32_C(1) << (unsigned int)index;
    }
    {
        game_state invalid;
        game_init(&invalid);
        if (game_begin_group_with_advantage(
                &invalid, 0, -1, PLEB_ADVANTAGE_COUNT) !=
            GAME_EVENT_NONE)
            return fail_test(error, error_size,
                             "invalid advantage setup was accepted");
    }

    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_STUNNED;
    reset_action_order(&game);
    game.action_order[0] = PLEB_ROLE_KID;
    game.action_scores[0] = 10000;
    game.action_order[1] = PLEB_ROLE_PAL;
    game.action_scores[1] = 9999;
    game.action_order_count = 2;
    game.action_order_cursor = 0;
    advance_action_order(&game);
    if (game.party[PLEB_ROLE_KID].condition != PLEB_CONDITION_NONE ||
        game.active_member != PLEB_ROLE_PAL ||
        game.action_order_cursor != 2)
        return fail_test(error, error_size,
                         "STUNNED actor did not lose exactly one token");

    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    reset_action_order(&game);
    game.action_order[0] = PLEB_ROLE_KID;
    game.action_scores[0] = 10000;
    game.action_order[1] = PLEB_ROLE_PAL;
    game.action_scores[1] = 9999;
    game.action_order_count = 2;
    game.action_order_cursor = 0;
    game.active_member = PLEB_ROLE_KID;
    advance_action_order(&game);
    if (game.active_member != PLEB_ROLE_PAL ||
        game.action_order_cursor != 2)
        return fail_test(error, error_size,
                         "newly unconscious actor kept its token");
    game.party[PLEB_ROLE_KID].hp =
        game.party[PLEB_ROLE_KID].max_hp;
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp;

    game.battle_round = 1;
    game.encounter_advantage = PLEB_ADVANTAGE_PARTY;
    game.rng = UINT32_C(0x51a7e123);
    build_action_order(&game);
    advance_action_order(&game);
    game.run_attempts = 2;
    game.formation[PLEB_ROLE_PAL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_FRONT;
    game.auto_battle = true;
    game.party[PLEB_ROLE_KID].physical_shield = 7;
    game.party[PLEB_ROLE_KID].physical_shield_hits = 2;
    game.party[PLEB_ROLE_PAL].ability_shield = 6;
    game.party[PLEB_ROLE_PAL].ability_shield_rounds = 2;
    game.party[PLEB_ROLE_ODDBALL].counter_power = 5;
    game.party[PLEB_ROLE_ODDBALL].counter_hits = 1;
    game.party[PLEB_ROLE_INVENTOR].reflect_hits = 1;
    game.role_tutorial_mask =
        (UINT32_C(1) << PLEB_ROLE_KID) |
        (UINT32_C(1) << PLEB_ROLE_ODDBALL);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.action_order_count != game.action_order_count ||
        restored.action_order_cursor != game.action_order_cursor ||
        restored.run_attempts != game.run_attempts ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.party[PLEB_ROLE_KID].physical_shield != 7 ||
        restored.party[PLEB_ROLE_KID].physical_shield_hits != 2 ||
        restored.party[PLEB_ROLE_PAL].ability_shield != 6 ||
        restored.party[PLEB_ROLE_PAL].ability_shield_rounds != 2 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_power != 5 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_hits != 1 ||
        restored.party[PLEB_ROLE_INVENTOR].reflect_hits != 1 ||
        restored.role_tutorial_mask != game.role_tutorial_mask ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return fail_test(error, error_size,
                         "version-10 role practice did not survive save");
    put_u32(payload + 4u, GAME_V9_VERSION);
    (void)memset(payload + GAME_V9_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V9_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.role_tutorial_mask != game.role_tutorial_mask ||
        restored.field_encounter_enemy != -1 ||
        memcmp(restored.field_enemies, game.field_enemies,
               sizeof game.field_enemies) != 0)
        return fail_test(error, error_size,
                         "version-9 field-enemy migration failed");
    put_u32(payload + 4u, GAME_V8_VERSION);
    (void)memset(payload + GAME_V8_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V8_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.role_tutorial_mask != 0u ||
        restored.party[PLEB_ROLE_KID].physical_shield != 7 ||
        restored.party[PLEB_ROLE_KID].physical_shield_hits != 2 ||
        restored.party[PLEB_ROLE_PAL].ability_shield != 6 ||
        restored.party[PLEB_ROLE_PAL].ability_shield_rounds != 2 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_power != 5 ||
        restored.party[PLEB_ROLE_ODDBALL].counter_hits != 1 ||
        restored.party[PLEB_ROLE_INVENTOR].reflect_hits != 1 ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return fail_test(error, error_size,
                         "version-8 role-practice migration failed");
    put_u32(payload + 4u, GAME_V7_VERSION);
    (void)memset(payload + GAME_V7_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V7_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle != game.auto_battle ||
        restored.role_tutorial_mask != 0u ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0 ||
        !member_defenses_clear(&restored.party[PLEB_ROLE_KID]) ||
        !member_defenses_clear(&restored.party[PLEB_ROLE_PAL]) ||
        !member_defenses_clear(&restored.party[PLEB_ROLE_ODDBALL]) ||
        !member_defenses_clear(&restored.party[PLEB_ROLE_INVENTOR]) ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return fail_test(error, error_size,
                         "version-7 defense migration failed");
    put_u32(payload + 4u, GAME_V6_VERSION);
    (void)memset(payload + GAME_V6_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V6_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != game.encounter_advantage ||
        restored.auto_battle ||
        restored.formation[PLEB_ROLE_KID] != PLEB_FORMATION_FRONT ||
        restored.formation[PLEB_ROLE_PAL] != PLEB_FORMATION_FRONT ||
        restored.formation[PLEB_ROLE_ODDBALL] != PLEB_FORMATION_BACK ||
        restored.formation[PLEB_ROLE_INVENTOR] != PLEB_FORMATION_BACK ||
        memcmp(restored.action_order, game.action_order,
               sizeof game.action_order) != 0 ||
        memcmp(restored.action_scores, game.action_scores,
               sizeof game.action_scores) != 0)
        return fail_test(error, error_size,
                         "version-6 tactics migration failed");
    put_u32(payload + 4u, GAME_V5_VERSION);
    (void)memset(payload + GAME_V5_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V5_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V9_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.encounter_advantage != PLEB_ADVANTAGE_NORMAL ||
        !action_order_is_stable(&restored))
        return fail_test(error, error_size,
                         "version-5 initiative migration failed");
    put_u32(payload + 4u, GAME_V4_VERSION);
    (void)memset(payload + GAME_V4_USED_BYTES, 0,
                 GAME_V4_BYTES - GAME_V4_USED_BYTES);
    if (!game_save_decode(&restored, payload, GAME_V4_BYTES) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.action_order_count < 1 ||
        restored.action_order_cursor != 1 ||
        restored.action_order[0] != restored.active_member)
        return fail_test(error, error_size,
                         "version-4 encounter order migration failed");
    if (report) {
        report->order_samples = 100000;
        report->hash = replay_hash_step(report->hash, variance_mask);
        report->hash = replay_hash_step(report->hash, game.rng);
    }
    return true;
}

static int replay_psi_with_effect(int member, pleb_psi_effect effect)
{
    size_t index;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index)
        if (PLEB_PSI[index].owner == member &&
            PLEB_PSI[index].effect == effect)
            return (int)index;
    return -1;
}

static bool battle_log_contains(const game_state *game,
                                const char *needle)
{
    int index;
    if (!game || !needle) return false;
    for (index = 0; index < game->battle_log_count; ++index)
        if (strstr(game->battle_log[index], needle))
            return true;
    return false;
}

static bool role_tutorial_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    game_state automatic;
    const pleb_enemy_def *definition;
    int before;
    int expected;
    int grade;
    int index;

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "role tutorial setup failed");
    game.target_enemy = 0;
    definition = pleb_enemy(game.enemies[game.target_enemy].kind);
    if (!definition)
        return fail_test(error, error_size,
                         "role tutorial enemy is unavailable");
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
        game.enemies[index].mood = PLEB_MAX_MOOD;
        game.enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp - 30;
    reset_action_order(&game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.action_order[index] = index;
        game.action_scores[index] = 10000 - index;
    }
    game.action_order_count = PLEB_PARTY_COUNT;
    game.action_order_cursor = 1;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;

    grade = game_timing_grade(&game);
    before = game.enemies[0].hp;
    expected = maximum_int(
        1, 6 +
           game_member_stat(
               &game, PLEB_ROLE_KID, PLEB_STAT_OFFENSE) / 2 +
           grade * 5 -
           definition->defense / 2);
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) ==
            GAME_EVENT_ERROR ||
        game.enemies[0].hp != before - expected ||
        game.enemies[0].mood != PLEB_MAX_MOOD ||
        game.active_member != PLEB_ROLE_PAL ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_KID) ||
        strstr(game.message, "half DEF") == NULL)
        return fail_test(error, error_size,
                         "CURVEBALL tutorial vector drifted");

    before = game.party[PLEB_ROLE_KID].target_hp;
    expected = minimum_int(
        game.party[PLEB_ROLE_KID].max_hp,
        before + 8 +
        game_member_stat(
            &game, PLEB_ROLE_PAL, PLEB_STAT_VITALITY) / 2);
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp != expected ||
        !game.party[PLEB_ROLE_PAL].guarding ||
        game.active_member != PLEB_ROLE_ODDBALL ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_PAL) ||
        strstr(game.message, "MO GUARDS") == NULL)
        return fail_test(error, error_size,
                         "COVER tutorial vector drifted");

    game.rng = UINT32_C(3);
    grade = game_timing_grade(&game);
    before = game.enemies[0].mood;
    expected =
        4 +
        game_member_stat(
            &game, PLEB_ROLE_ODDBALL, PLEB_STAT_INTELLECT) / 4 +
        grade * 2;
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_STATUS ||
        game.enemies[0].mood != before - expected ||
        game.enemies[0].condition != PLEB_ENEMY_CONFUSED ||
        game.active_member != PLEB_ROLE_INVENTOR ||
        !game_role_tutorial_seen(&game, PLEB_ROLE_ODDBALL) ||
        strstr(game.message, "CONFUSED") == NULL)
        return fail_test(error, error_size,
                         "FORECAST tutorial vector drifted");

    grade = game_timing_grade(&game);
    before = game.enemies[0].mood;
    expected =
        4 +
        game_member_stat(
            &game, PLEB_ROLE_INVENTOR, PLEB_STAT_INTELLECT) / 2 +
        grade * 2;
    if (game_battle_command(&game, PLEB_COMMAND_ROLE) !=
            GAME_EVENT_STATUS ||
        game.enemies[0].mood != before - expected ||
        game.role_tutorial_mask != PLEB_ROLE_TUTORIAL_ALL ||
        !battle_log_contains(&game, "DIAGNOSE") ||
        !battle_log_contains(&game, "IMM NONE"))
        return fail_test(error, error_size,
                         "DIAGNOSE tutorial vector drifted");

    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (!strstr(game_role_tutorial_prompt(index),
                    game_role_command_name(index)))
            return fail_test(error, error_size,
                             "role tutorial prompt lost its command");

    if (!replay_prepare_four(&automatic, 3))
        return fail_test(error, error_size,
                         "automatic tutorial setup failed");
    for (index = 0; index < automatic.enemy_count; ++index) {
        automatic.enemies[index].max_hp = 500;
        automatic.enemies[index].hp = 500;
        automatic.enemies[index].mood = PLEB_MAX_MOOD;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        automatic.party[index].pp = 0;
    {
        game_event event =
            game_battle_command(&automatic, PLEB_COMMAND_AUTO);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            !automatic.auto_battle ||
            automatic.role_tutorial_mask != 0u)
            return fail_test(error, error_size,
                             "AUTO incorrectly granted role practice");
    }

    if (report) {
        report->tutorial_mask = game.role_tutorial_mask;
        report->hash = replay_hash_step(
            report->hash, report->tutorial_mask);
    }
    return true;
}

static bool combat_formula_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    bash_result miss;
    bash_result low;
    bash_result high;
    bash_result critical;
    bash_result perfect;
    const pleb_enemy_def *definition;
    int accuracy;
    int base;

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "combat formula setup failed");
    game.target_enemy = 0;
    game.party[PLEB_ROLE_KID].weapon = -1;
    game.party[PLEB_ROLE_KID].body = -1;
    game.party[PLEB_ROLE_KID].head = -1;
    game.party[PLEB_ROLE_KID].charm = -1;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition)
        return fail_test(error, error_size,
                         "combat formula enemy is unavailable");
    base = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 0);
    accuracy = game_member_accuracy(&game, PLEB_ROLE_KID);
    miss = resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(99), UINT32_C(2), UINT32_C(99));
    low = resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(0), UINT32_C(99));
    high = resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(4), UINT32_C(99));
    critical = resolve_bash(
        &game, PLEB_ROLE_KID, 0, 0,
        UINT32_C(0), UINT32_C(2), UINT32_C(0));
    perfect = resolve_bash(
        &game, PLEB_ROLE_KID, 0, 2,
        UINT32_C(99), UINT32_C(2), UINT32_C(99));
    if (miss.hit ||
        miss.hit_chance !=
            clamp_int(accuracy - definition->evasion, 35, 100) ||
        low.variance != -2 || low.damage != maximum_int(1, base - 2) ||
        high.variance != 2 || high.damage != base + 2 ||
        !critical.critical ||
        critical.damage != maximum_int(1, base * 3 / 2) ||
        !perfect.hit || !perfect.critical ||
        perfect.hit_chance != 100 || perfect.critical_chance != 100)
        return fail_test(error, error_size,
                         "Bash golden formula vectors drifted");
    game.party[PLEB_ROLE_KID].weapon = 3;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) != accuracy + 7)
        return fail_test(error, error_size,
                         "equipment accuracy vector drifted");
    if (report) {
        report->formula_mask =
            GAME_REPLAY_FORMULA_ACCURACY |
            GAME_REPLAY_FORMULA_EVASION |
            GAME_REPLAY_FORMULA_VARIANCE |
            GAME_REPLAY_FORMULA_CRITICAL;
        report->hash = replay_hash_step(
            report->hash, (uint32_t)low.damage);
        report->hash = replay_hash_step(
            report->hash, (uint32_t)high.damage);
        report->hash = replay_hash_step(
            report->hash, (uint32_t)critical.damage);
    }
    return true;
}

static bool resistance_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result attack;
    psi_application_result psi_result;
    const pleb_enemy_def *definition;
    const pleb_psi_def *sleep;
    pleb_party_member *pip;
    int base_accuracy;
    int base_evasion;
    int base_resistance;
    int chance;
    int applied = 0;
    int original_enemy_kind;
    int successes = 0;
    int roll;

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "resistance replay setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->weapon = -1;
    pip->body = -1;
    pip->head = -1;
    pip->charm = -1;
    pip->condition = PLEB_CONDITION_NONE;
    base_accuracy = game_member_accuracy(&game, PLEB_ROLE_KID);
    base_evasion = game_member_evasion(&game, PLEB_ROLE_KID);
    base_resistance = game_member_resistance(&game, PLEB_ROLE_KID);
    pip->level++;
    if (game_member_resistance(&game, PLEB_ROLE_KID) !=
        base_resistance + 1)
        return fail_test(error, error_size,
                         "level resistance vector drifted");
    pip->level--;
    pip->bond++;
    if (game_member_resistance(&game, PLEB_ROLE_KID) !=
        base_resistance + 1)
        return fail_test(error, error_size,
                         "bond resistance vector drifted");
    pip->bond--;
    pip->body = 4;
    if (game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 2 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 10 ||
        !game_member_condition_immune(
            &game, PLEB_ROLE_KID, PLEB_CONDITION_BLUE))
        return fail_test(error, error_size,
                         "Raincoat resistance vector drifted");
    pip->charm = 5;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) !=
            base_accuracy + 2 ||
        game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 5 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 18 ||
        !game_member_condition_immune(
            &game, PLEB_ROLE_KID, PLEB_CONDITION_HOMESICK))
        return fail_test(error, error_size,
                         "Friendship Pin resistance vector drifted");
    pip->condition = PLEB_CONDITION_INSPIRED;
    if (game_member_accuracy(&game, PLEB_ROLE_KID) !=
            base_accuracy + 7 ||
        game_member_evasion(&game, PLEB_ROLE_KID) !=
            base_evasion + 10 ||
        game_member_resistance(&game, PLEB_ROLE_KID) !=
            base_resistance + 28)
        return fail_test(error, error_size,
                         "Inspired combat-stat vector drifted");

    for (chance = 0; chance <= 100; ++chance) {
        successes = 0;
        for (roll = 0; roll < 100; ++roll)
            if (percent_roll_succeeds(chance, (uint32_t)roll))
                successes++;
        if (successes != chance)
            return fail_test(error, error_size,
                             "percent probability boundary drifted");
    }

    pip->body = -1;
    pip->head = -1;
    pip->charm = -1;
    pip->condition = PLEB_CONDITION_NONE;
    original_enemy_kind = game.enemies[1].kind;
    game.enemies[1].kind = 1;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return fail_test(error, error_size,
                         "resistance enemy is unavailable");
    chance = enemy_status_chance_against(
        &game, definition, PLEB_ROLE_KID);
    game.enemies[1].max_hp = 500;
    game.enemies[1].hp = 500;
    for (roll = 0; roll < 100; ++roll) {
        pip->target_hp = pip->max_hp;
        pip->condition = PLEB_CONDITION_NONE;
        attack = resolve_enemy_hit(
            &game, 1, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(1), (uint32_t)roll,
            UINT32_C(99));
        if (!attack.status_attempted)
            return fail_test(error, error_size,
                             "party resistance attempt disappeared");
        if (attack.status_applied) applied++;
    }
    if (applied != chance)
        return fail_test(error, error_size,
                         "party resistance probability drifted");
    pip->target_hp = pip->max_hp;
    pip->condition = PLEB_CONDITION_NONE;
    pip->charm = 5;
    attack = resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(0), UINT32_C(99));
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &attack);
    if (!attack.status_immune || attack.status_applied ||
        pip->condition != PLEB_CONDITION_NONE ||
        !battle_log_contains(&game, "IMMUNE (equipment)"))
        return fail_test(error, error_size,
                         "equipment immunity did not bypass probability");
    game.enemies[1].kind = original_enemy_kind;

    sleep = pleb_psi(7);
    if (!sleep || sleep->effect != PLEB_PSI_SLEEP)
        return fail_test(error, error_size,
                         "enemy resistance PSI is unavailable");
    pip->charm = -1;
    game.active_member = PLEB_ROLE_ODDBALL;
    game.target_enemy = 1;
    game.enemies[1].condition = PLEB_ENEMY_NORMAL;
    chance = psi_accuracy_against(&game, sleep, 1, 0);
    successes = 0;
    for (roll = 0; roll < 100; ++roll)
        if (percent_roll_succeeds(chance, (uint32_t)roll))
            successes++;
    if (successes != chance)
        return fail_test(error, error_size,
                         "enemy resistance probability drifted");
    game.rng = UINT32_C(1);
    psi_result = apply_psi_detailed(
        &game, sleep, game.selected_party, 1, 0);
    set_psi_result_message(
        &game, sleep, PLEB_ROLE_ODDBALL, &psi_result);
    push_battle_log(&game);
    if (psi_result.resisted != 1 ||
        !battle_log_contains(&game, "RESIST"))
        return fail_test(error, error_size,
                         "enemy resistance log drifted");
    game.enemies[1].condition = PLEB_ENEMY_NORMAL;
    game.rng = UINT32_C(3);
    psi_result = apply_psi_detailed(
        &game, sleep, game.selected_party, 1, 0);
    if (psi_result.affected != 1 ||
        game.enemies[1].condition != PLEB_ENEMY_ASLEEP)
        return fail_test(error, error_size,
                         "enemy resistance success boundary drifted");

    if (report) {
        report->resistance_mask =
            GAME_REPLAY_RESISTANCE_STAT |
            GAME_REPLAY_RESISTANCE_EQUIPMENT |
            GAME_REPLAY_RESISTANCE_EFFECT |
            GAME_REPLAY_RESISTANCE_IMMUNITY |
            GAME_REPLAY_RESISTANCE_ENEMY;
        report->battle_log_mask |= GAME_REPLAY_LOG_RESIST;
        report->hash = replay_hash_step(
            report->hash, (uint32_t)chance);
        report->hash = replay_hash_step(
            report->hash, (uint32_t)applied);
    }
    return true;
}

static bool combat_interaction_replay_test(
    pleb_battle_replay_report *report,
    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result first;
    enemy_attack_result second;
    enemy_attack_result total = {0};
    enemy_attack_result status_total = {0};
    psi_application_result psi_result;
    pleb_party_member *pip;
    const pleb_enemy_def *definition;
    const pleb_psi_def *ping;

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "multi-hit interaction setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->ability_shield = 6;
    pip->ability_shield_rounds = 2;
    pip->reflect_hits = 1;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition || definition->hits != 2 ||
        definition->dispel != PLEB_DISPEL_ABILITY)
        return fail_test(error, error_size,
                         "multi-hit authored vector drifted");
    first = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    second = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    total.hits_planned = 2;
    merge_enemy_attack_result(&total, &first);
    merge_enemy_attack_result(&total, &second);
    if (first.reflected <= 0 || first.damage != 0 ||
        second.absorbed != 6 || second.damage <= 0 ||
        (second.dispelled_mask &
         GAME_REPLAY_ABILITY_SHIELD) == 0u ||
        pip->ability_shield_rounds != 0 ||
        total.hits_attempted != 2 || total.hits_landed != 2)
        return fail_test(error, error_size,
                         "reflect/shield/dispel multi-hit order drifted");
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &total);
    if (!battle_log_contains(&game, "x2") ||
        !battle_log_contains(&game, "REFLECT") ||
        !battle_log_contains(&game, "SHIELD") ||
        !battle_log_contains(&game, "DISPEL ABILITY"))
        return fail_test(error, error_size,
                         "multi-hit defense explanation drifted");

    clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    pip->target_hp = pip->max_hp;
    game.enemies[0].hp = 500;
    first = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    second = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    status_total.hits_planned = 2;
    merge_enemy_attack_result(&status_total, &first);
    merge_enemy_attack_result(&status_total, &second);
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &status_total);
    if (!status_total.status_applied || !status_total.status_resisted ||
        !battle_log_contains(&game, "APPLIED; roll 0 <"))
        return fail_test(error, error_size,
                         "multi-hit status explanation lost its causal roll");

    pip->ability_shield = 6;
    pip->ability_shield_rounds = 2;
    pip->reflect_hits = 1;
    first = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(99), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &first);
    if (first.misses != 1 || pip->reflect_hits != 1 ||
        pip->ability_shield_rounds != 2 ||
        !battle_log_contains(&game, "MISS"))
        return fail_test(error, error_size,
                         "miss incorrectly consumed a defense");

    if (!replay_prepare_four(&game, 2))
        return fail_test(error, error_size,
                         "physical dispel setup failed");
    pip = &game.party[PLEB_ROLE_KID];
    pip->physical_shield = 7;
    pip->physical_shield_hits = 2;
    pip->counter_power = 5;
    pip->counter_hits = 2;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    first = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (!definition ||
        definition->dispel != PLEB_DISPEL_PHYSICAL ||
        first.countered != 5 + first.damage / 2 ||
        (first.dispelled_mask & GAME_REPLAY_PHYSICAL_SHIELD) == 0u ||
        (first.dispelled_mask & GAME_REPLAY_COUNTER) == 0u ||
        pip->physical_shield_hits != 0 || pip->counter_hits != 0)
        return fail_test(error, error_size,
                         "counter-before-dispel ordering drifted");
    pip->physical_shield = GAME_MAX_DEFENSE_POWER;
    pip->physical_shield_hits = 2;
    pip->counter_power = 5;
    pip->counter_hits = 2;
    pip->condition = PLEB_CONDITION_NONE;
    first = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    if (first.damage != 0 || first.status_attempted ||
        first.countered != 0 || first.dispelled_mask != 0u ||
        pip->physical_shield_hits != 1 || pip->counter_hits != 2)
        return fail_test(error, error_size,
                         "full shield interaction ordering drifted");

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "multi-hit PSI setup failed");
    ping = pleb_psi(9);
    if (!ping || ping->effect != PLEB_PSI_DAMAGE || ping->hits != 2)
        return fail_test(error, error_size,
                         "multi-hit PSI authored vector drifted");
    game.active_member = PLEB_ROLE_INVENTOR;
    game.party[PLEB_ROLE_INVENTOR].level = PLEB_MAX_LEVEL;
    game.party[PLEB_ROLE_INVENTOR].bond = 10;
    game.target_enemy = 0;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    psi_result = apply_psi_detailed(
        &game, ping, game.selected_party, 0, 2);
    if (psi_result.attempted_hits != 2 ||
        psi_result.landed_hits != 2 ||
        psi_result.amount !=
            ping->power +
            game_member_stat(
                &game, PLEB_ROLE_INVENTOR,
                PLEB_STAT_INTELLECT) / 2 +
            2 * 3 ||
        game.enemies[0].hp != 500 - psi_result.amount)
        return fail_test(error, error_size,
                         "multi-hit PSI split vector drifted");

    if (report) {
        report->interaction_mask =
            GAME_REPLAY_INTERACTION_MULTI_HIT |
            GAME_REPLAY_INTERACTION_DISPEL |
            GAME_REPLAY_INTERACTION_COUNTER |
            GAME_REPLAY_INTERACTION_STATUS;
        report->battle_log_mask |=
            GAME_REPLAY_LOG_MISS |
            GAME_REPLAY_LOG_DISPEL |
            GAME_REPLAY_LOG_MULTI_HIT;
        report->hash = replay_hash_step(
            report->hash, (uint32_t)total.damage);
        report->hash = replay_hash_step(
            report->hash, (uint32_t)psi_result.amount);
    }
    return true;
}

static bool defense_log_replay_test(pleb_battle_replay_report *report,
                                    char *error, size_t error_size)
{
    game_state game;
    enemy_attack_result result;
    pleb_party_member *pip;
    const pleb_enemy_def *definition;
    int physical_psi;
    int ability_psi;
    int counter_psi;
    int reflect_psi;
    int defense_psis[PLEB_PARTY_COUNT];
    int sleep_psi;
    int before_target;
    int before_enemy;
    int expected;
    int index;

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "defense interaction setup failed");
    physical_psi = replay_psi_with_effect(
        PLEB_ROLE_KID, PLEB_PSI_PHYSICAL_SHIELD);
    counter_psi = replay_psi_with_effect(
        PLEB_ROLE_PAL, PLEB_PSI_COUNTER);
    ability_psi = replay_psi_with_effect(
        PLEB_ROLE_ODDBALL, PLEB_PSI_ABILITY_SHIELD);
    reflect_psi = replay_psi_with_effect(
        PLEB_ROLE_INVENTOR, PLEB_PSI_REFLECT);
    if (physical_psi < 0 || counter_psi < 0 ||
        ability_psi < 0 || reflect_psi < 0)
        return fail_test(error, error_size,
                         "defense PSI fixture is unavailable");
    defense_psis[PLEB_ROLE_KID] = physical_psi;
    defense_psis[PLEB_ROLE_PAL] = counter_psi;
    defense_psis[PLEB_ROLE_ODDBALL] = ability_psi;
    defense_psis[PLEB_ROLE_INVENTOR] = reflect_psi;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].learned_psi =
            UINT32_C(1) << (unsigned int)defense_psis[index];
        game.party[index].pp = game.party[index].max_pp;
        game.active_member = index;
        game.selected_party = PLEB_ROLE_INVENTOR;
        if (choose_auto_command(&game, index) != PLEB_COMMAND_PSI ||
            game.selected_psi[index] != defense_psis[index] ||
            game.selected_party != PLEB_ROLE_KID)
            return fail_test(error, error_size,
                             "AUTO missed a matching defensive PSI");
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].physical_shield = 1;
        game.party[index].physical_shield_hits = 1;
    }
    game.active_member = PLEB_ROLE_KID;
    if (choose_auto_command(&game, PLEB_ROLE_KID) !=
        PLEB_COMMAND_ROLE)
        return fail_test(error, error_size,
                         "AUTO refreshed a fully protected party");
    clear_battle_defenses(&game);
    game.enemies[0].hp = 0;
    game.active_member = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_INVENTOR;
    if (choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        game.selected_party != PLEB_ROLE_INVENTOR)
        return fail_test(error, error_size,
                         "AUTO chose reflection without an ability attack");

    game.active_member = PLEB_ROLE_KID;
    if (apply_psi(&game, pleb_psi(physical_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) !=
        PLEB_PARTY_COUNT)
        return fail_test(error, error_size,
                         "physical shield target application failed");
    game.active_member = PLEB_ROLE_PAL;
    if (apply_psi(&game, pleb_psi(counter_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) != 1)
        return fail_test(error, error_size,
                         "counter target application failed");
    game.active_member = PLEB_ROLE_ODDBALL;
    if (apply_psi(&game, pleb_psi(ability_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) !=
        PLEB_PARTY_COUNT)
        return fail_test(error, error_size,
                         "ability shield target application failed");
    game.active_member = PLEB_ROLE_INVENTOR;
    if (apply_psi(&game, pleb_psi(reflect_psi),
                  PLEB_ROLE_KID, game.target_enemy, 0) != 1)
        return fail_test(error, error_size,
                         "reflection target application failed");
    pip = &game.party[PLEB_ROLE_KID];
    if (pip->physical_shield != 7 ||
        pip->physical_shield_hits != 2 ||
        pip->ability_shield != 6 ||
        pip->ability_shield_rounds != 2 ||
        pip->counter_power != 5 || pip->counter_hits != 1 ||
        pip->reflect_hits != 1)
        return fail_test(error, error_size,
                         "defense PSI metadata drifted");

    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
    }
    before_target = pip->target_hp;
    before_enemy = game.enemies[1].hp;
    result = resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    expected = minimum_int(result.incoming, 7);
    if (result.incoming <= 7 || result.absorbed != expected ||
        result.damage != result.incoming - expected ||
        result.countered != 5 + result.damage / 2 ||
        pip->target_hp != before_target - result.damage ||
        pip->physical_shield_hits != 1 ||
        pip->counter_hits != 0 || pip->counter_power != 0 ||
        game.enemies[1].hp != before_enemy - result.countered)
        return fail_test(error, error_size,
                         "physical shield or counter ordering drifted");
    result = resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    if (result.absorbed != minimum_int(result.incoming, 7) ||
        pip->physical_shield != 0 ||
        pip->physical_shield_hits != 0 || result.countered != 0)
        return fail_test(error, error_size,
                         "hit-count shield did not expire exactly");

    before_target = pip->target_hp;
    before_enemy = game.enemies[0].hp;
    result = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (result.reflected != result.incoming ||
        result.damage != 0 || result.absorbed != 0 ||
        pip->target_hp != before_target ||
        pip->reflect_hits != 0 ||
        pip->ability_shield_rounds != 2 ||
        game.enemies[0].hp != before_enemy - result.reflected)
        return fail_test(error, error_size,
                         "ability reflection ordering drifted");
    result = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    if (result.absorbed != minimum_int(result.incoming, 6) ||
        result.damage != result.incoming - result.absorbed ||
        (result.dispelled_mask & GAME_REPLAY_ABILITY_SHIELD) == 0u ||
        pip->ability_shield_rounds != 0)
        return fail_test(error, error_size,
                         "ability shield dispel ordering drifted");
    pip->ability_shield = GAME_MAX_DEFENSE_POWER;
    pip->ability_shield_rounds = 2;
    pip->condition = PLEB_CONDITION_NONE;
    result = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(0), UINT32_C(99));
    if (result.damage != 0 || result.status_applied ||
        pip->condition != PLEB_CONDITION_NONE)
        return fail_test(error, error_size,
                         "full shield did not block attached status");
    finish_battle_round(&game);
    if (pip->ability_shield_rounds != 1)
        return fail_test(error, error_size,
                         "duration shield expired too early");
    finish_battle_round(&game);
    if (pip->ability_shield != 0 ||
        pip->ability_shield_rounds != 0)
        return fail_test(error, error_size,
                         "duration shield did not expire on schedule");

    if (!replay_prepare_four(&game, 3))
        return fail_test(error, error_size,
                         "battle log setup failed");
    for (index = 1; index < PLEB_PARTY_COUNT; ++index) {
        game.party[index].hp = 0;
        game.party[index].target_hp = 0;
    }
    pip = &game.party[PLEB_ROLE_KID];
    pip->physical_shield = 7;
    pip->physical_shield_hits = 1;
    pip->counter_power = 5;
    pip->counter_hits = 1;
    game.enemies[1].max_hp = 500;
    game.enemies[1].hp = 500;
    definition = pleb_enemy(game.enemies[1].kind);
    if (!definition)
        return fail_test(error, error_size,
                         "physical log enemy is unavailable");
    result = resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(99), UINT32_C(99));
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!battle_log_contains(&game, "SHIELD") ||
        !battle_log_contains(&game, "COUNTER"))
        return fail_test(error, error_size,
                         "battle log omitted shield or counter cause");
    pip->reflect_hits = 1;
    game.enemies[0].max_hp = 500;
    game.enemies[0].hp = 500;
    definition = pleb_enemy(game.enemies[0].kind);
    if (!definition)
        return fail_test(error, error_size,
                         "ability log enemy is unavailable");
    result = resolve_enemy_hit(
        &game, 0, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(2), UINT32_C(99), UINT32_C(99));
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!battle_log_contains(&game, "REFLECT") ||
        !battle_log_contains(&game, "0 rolling HP"))
        return fail_test(error, error_size,
                         "battle log omitted reflection result");
    clear_member_defenses(pip);
    pip->condition = PLEB_CONDITION_NONE;
    definition = pleb_enemy(game.enemies[1].kind);
    result = resolve_enemy_hit(
        &game, 1, PLEB_ROLE_KID,
        UINT32_C(0), UINT32_C(1), UINT32_C(0), UINT32_C(99));
    push_enemy_attack_log(
        &game, definition, PLEB_ROLE_KID, &result);
    if (!battle_log_contains(&game, "rolling HP") ||
        !battle_log_contains(&game, "APPLIED") ||
        pip->condition != definition->inflicts)
        return fail_test(error, error_size,
                         "battle log omitted rolling damage or status cause");

    if (!replay_prepare_four(&game, 0))
        return fail_test(error, error_size,
                         "immunity log setup failed");
    sleep_psi = replay_psi_with_effect(
        PLEB_ROLE_ODDBALL, PLEB_PSI_SLEEP);
    if (sleep_psi < 0)
        return fail_test(error, error_size,
                         "immunity log PSI is unavailable");
    game.active_member = PLEB_ROLE_ODDBALL;
    game.target_enemy = 0;
    game.selected_psi[PLEB_ROLE_ODDBALL] = sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].learned_psi |=
        UINT32_C(1) << (unsigned int)sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].pp =
        game.party[PLEB_ROLE_ODDBALL].max_pp;
    if (battle_command(&game, PLEB_COMMAND_PSI, false) !=
            GAME_EVENT_PSI ||
        !battle_log_contains(&game, "IMMUNE"))
        return fail_test(error, error_size,
                         "battle log omitted authored immunity");

    if (report) {
        report->defense_mask |=
            GAME_REPLAY_PHYSICAL_SHIELD |
            GAME_REPLAY_ABILITY_SHIELD |
            GAME_REPLAY_COUNTER |
            GAME_REPLAY_REFLECT;
        report->battle_log_mask |=
            GAME_REPLAY_LOG_DAMAGE |
            GAME_REPLAY_LOG_SHIELD |
            GAME_REPLAY_LOG_REFLECT |
            GAME_REPLAY_LOG_IMMUNITY;
    }
    return true;
}

static bool formation_auto_replay_test(pleb_battle_replay_report *report,
                                       char *error, size_t error_size)
{
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    int target_counts[PLEB_PARTY_COUNT] = {0};
    int front_bash;
    int back_bash;
    int front_damage;
    int back_damage;
    int index;
    int cursor;
    int sleep_psi;
    const pleb_enemy_def *enemy;
    pleb_command command;
    game_event event;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game_toggle_formation(&game) != GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_FORMATION ||
        game_formation_move(&game, 1, 0) != GAME_EVENT_PARTY ||
        game.formation[PLEB_ROLE_KID] != PLEB_FORMATION_BACK ||
        game_formation_move(&game, 0, 1) != GAME_EVENT_CONFIRM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game_formation_move(&game, 1, 0) != GAME_EVENT_ERROR ||
        game.formation[PLEB_ROLE_PAL] != PLEB_FORMATION_FRONT ||
        game_action(&game) != GAME_EVENT_ERROR ||
        game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "formation menu or front-line invariant failed");
    if (report)
        report->formation_mask =
            (UINT32_C(1) << PLEB_FORMATION_FRONT) |
            (UINT32_C(1) << PLEB_FORMATION_BACK);

    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    game.formation[PLEB_ROLE_PAL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_ODDBALL] = PLEB_FORMATION_BACK;
    game.formation[PLEB_ROLE_INVENTOR] = PLEB_FORMATION_BACK;
    if (game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "formation battle setup failed");
    enemy = pleb_enemy(2);
    if (!enemy) return fail_test(error, error_size,
                                 "formation enemy definition missing");
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    front_bash = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 1);
    front_damage = enemy_damage_against(
        &game, enemy, PLEB_ROLE_KID);
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_BACK;
    back_bash = game_standard_bash_damage(
        &game, PLEB_ROLE_KID, 0, 1);
    back_damage = enemy_damage_against(
        &game, enemy, PLEB_ROLE_KID);
    game.formation[PLEB_ROLE_KID] = PLEB_FORMATION_FRONT;
    for (index = 0; index < 6000; ++index) {
        int target = conscious_target_by_roll(
            &game, (uint32_t)index);
        if (target < 0 || target >= PLEB_PARTY_COUNT)
            return fail_test(error, error_size,
                             "formation targeting produced no actor");
        target_counts[target]++;
    }
    if (back_bash != maximum_int(
            1, front_bash * GAME_BACK_ROW_NUMERATOR /
               GAME_BACK_ROW_DENOMINATOR) ||
        back_bash >= front_bash ||
        back_damage != maximum_int(
            1, (front_damage * GAME_BACK_ROW_NUMERATOR +
                GAME_BACK_ROW_DENOMINATOR - 1) /
               GAME_BACK_ROW_DENOMINATOR) ||
        back_damage >= front_damage ||
        target_counts[PLEB_ROLE_KID] != 3000 ||
        target_counts[PLEB_ROLE_PAL] != 1000 ||
        target_counts[PLEB_ROLE_ODDBALL] != 1000 ||
        target_counts[PLEB_ROLE_INVENTOR] != 1000)
        return fail_test(error, error_size,
                         "formation tradeoff vectors drifted");

    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    game.personal_inventory[PLEB_ROLE_KID][0] = 1;
    game.active_member = PLEB_ROLE_KID;
    game.party[PLEB_ROLE_PAL].target_hp = 1;
    command = choose_auto_command(&game, PLEB_ROLE_KID);
    if (command != PLEB_COMMAND_ITEM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game.selected_item != 0)
        return fail_test(error, error_size,
                         "AUTO missed emergency healing");

    game.personal_inventory[PLEB_ROLE_KID][0] = 0;
    game.group_inventory[6] = 1;
    game.party[PLEB_ROLE_PAL].target_hp =
        game.party[PLEB_ROLE_PAL].max_hp - 12;
    game.party[PLEB_ROLE_PAL].hp =
        game.party[PLEB_ROLE_PAL].target_hp;
    game.party[PLEB_ROLE_PAL].pp =
        game.party[PLEB_ROLE_PAL].max_pp;
    command = choose_auto_command(&game, PLEB_ROLE_PAL);
    if (command != PLEB_COMMAND_PSI ||
        pleb_psi(game.selected_psi[PLEB_ROLE_PAL])->effect !=
            PLEB_PSI_HEAL)
        return fail_test(error, error_size,
                         "AUTO missed affordable healing PSI");

    game.party[PLEB_ROLE_PAL].target_hp =
        game.party[PLEB_ROLE_PAL].max_hp;
    game.party[PLEB_ROLE_PAL].hp =
        game.party[PLEB_ROLE_PAL].max_hp;
    game.party[PLEB_ROLE_KID].pp = 5;
    game.enemies[game.target_enemy].mood = PLEB_MAX_MOOD;
    command = choose_auto_command(&game, PLEB_ROLE_KID);
    if (command != PLEB_COMMAND_ROLE ||
        game.group_inventory[6] != 1)
        return fail_test(error, error_size,
                         "AUTO spent its PP reserve or protected key");

    game.enemies[game.target_enemy].mood =
        pleb_enemy(game.enemies[game.target_enemy].kind)
            ->surrender_threshold + 12;
    if (choose_auto_command(&game, PLEB_ROLE_KID) !=
        PLEB_COMMAND_TALK)
        return fail_test(error, error_size,
                         "AUTO missed a surrender opportunity");

    game.enemies[game.target_enemy].mood = PLEB_MAX_MOOD;
    game.enemies[game.target_enemy].kind = 0;
    game.enemies[game.target_enemy].condition = PLEB_ENEMY_NORMAL;
    sleep_psi = pleb_psi_for_member(PLEB_ROLE_ODDBALL, 1);
    if (sleep_psi < 0 || (size_t)sleep_psi >= PLEB_PSI_COUNT)
        return fail_test(error, error_size,
                         "AUTO sleep fixture is unavailable");
    game.party[PLEB_ROLE_ODDBALL].learned_psi =
        UINT32_C(1) << (unsigned int)sleep_psi;
    game.party[PLEB_ROLE_ODDBALL].pp =
        game.party[PLEB_ROLE_ODDBALL].max_pp;
    game.active_member = PLEB_ROLE_ODDBALL;
    game.selected_psi[PLEB_ROLE_ODDBALL] = sleep_psi;
    if ((pleb_enemy(game.enemies[game.target_enemy].kind)
             ->psi_immunities &
         (UINT32_C(1) << PLEB_PSI_SLEEP)) == 0u ||
        choose_auto_command(&game, PLEB_ROLE_ODDBALL) !=
            PLEB_COMMAND_ROLE ||
        apply_psi(&game, pleb_psi(sleep_psi),
                  game.selected_party, game.target_enemy, 0) != 0 ||
        game.enemies[game.target_enemy].condition != PLEB_ENEMY_NORMAL)
        return fail_test(error, error_size,
                         "AUTO or PSI ignored authored immunity");

    if (!replay_prepare_four(&game, 4))
        return fail_test(error, error_size,
                         "persistent AUTO setup failed");
    game.transition_ticks = 0;
    for (index = 0; index < game.enemy_count; ++index) {
        game.enemies[index].max_hp = 500;
        game.enemies[index].hp = 500;
        game.enemies[index].mood = PLEB_MAX_MOOD;
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        game.party[index].pp = 0;
    event = game_battle_command(&game, PLEB_COMMAND_AUTO);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        !game.auto_battle ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !restored.auto_battle ||
        memcmp(restored.formation, game.formation,
               sizeof game.formation) != 0)
        return fail_test(error, error_size,
                         "persistent AUTO did not start or save");
    if (report) report->auto_actions++;

    restored.tick = GAME_AUTO_STEP_TICKS - 1u;
    restored.transition_ticks = 0;
    restored.flash_ticks = 0;
    clear_standard_attack(&restored);
    cursor = restored.action_order_cursor;
    game_update(&restored);
    if (!restored.auto_battle ||
        (restored.action_order_cursor == cursor &&
         restored.battle_round == game.battle_round))
        return fail_test(error, error_size,
                         "persistent AUTO did not advance itself");
    if (report) report->auto_actions++;

    cursor = restored.action_order_cursor;
    restored.transition_ticks = 1;
    if (game_battle_command(&restored, PLEB_COMMAND_AUTO) !=
            GAME_EVENT_CANCEL ||
        restored.auto_battle ||
        restored.action_order_cursor != cursor)
        return fail_test(error, error_size,
                         "AUTO toggle did not interrupt without a turn");
    if (report) report->auto_interrupts++;

    restored.transition_ticks = 0;
    event = game_battle_command(&restored, PLEB_COMMAND_AUTO);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        !restored.auto_battle)
        return fail_test(error, error_size,
                         "AUTO could not resume after interruption");
    if (report) report->auto_actions++;
    if (game_target_next(&restored, 1) == GAME_EVENT_NONE ||
        restored.auto_battle)
        return fail_test(error, error_size,
                         "manual targeting did not interrupt AUTO");
    if (report) report->auto_interrupts++;
    return true;
}

static bool replay_prepare_four(game_state *game, int group)
{
    int index;
    game_init(game);
    if (!game_party_join(game, PLEB_ROLE_INVENTOR) ||
        game_begin_group(game, group, -1) != GAME_EVENT_ENCOUNTER)
        return false;
    game->transition_ticks = 0;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        game->party[index].hp = game->party[index].max_hp;
        game->party[index].target_hp = game->party[index].max_hp;
        game->party[index].pp = game->party[index].max_pp;
        game->party[index].condition = PLEB_CONDITION_NONE;
    }
    return true;
}

bool game_battle_replay_test(pleb_battle_replay_report *report,
                             char *error, size_t error_size)
{
    static const pleb_command common_commands[] = {
        PLEB_COMMAND_BASH, PLEB_COMMAND_PSI, PLEB_COMMAND_ITEM,
        PLEB_COMMAND_TALK, PLEB_COMMAND_GUARD, PLEB_COMMAND_AUTO
    };
    const uint32_t expected_commands =
        (UINT32_C(1) << PLEB_COMMAND_COUNT) - UINT32_C(1);
    const uint32_t expected_roles =
        (UINT32_C(1) << PLEB_PARTY_COUNT) - UINT32_C(1);
    const uint32_t expected_targets =
        (UINT32_C(1) << PLEB_TARGET_MODE_COUNT) - UINT32_C(1);
    const uint32_t expected_outcomes =
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_VICTORY) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_SURRENDER) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_ESCAPE) |
        (UINT32_C(1) << PLEB_BATTLE_OUTCOME_DEFEAT);
    const uint32_t expected_advantages =
        (UINT32_C(1) << PLEB_ADVANTAGE_COUNT) - UINT32_C(1);
    const uint32_t expected_formations =
        (UINT32_C(1) << PLEB_FORMATION_COUNT) - UINT32_C(1);
    const uint32_t expected_defenses =
        GAME_REPLAY_PHYSICAL_SHIELD |
        GAME_REPLAY_ABILITY_SHIELD |
        GAME_REPLAY_COUNTER |
        GAME_REPLAY_REFLECT;
    const uint32_t expected_battle_log =
        GAME_REPLAY_LOG_DAMAGE |
        GAME_REPLAY_LOG_SHIELD |
        GAME_REPLAY_LOG_REFLECT |
        GAME_REPLAY_LOG_IMMUNITY |
        GAME_REPLAY_LOG_RESIST |
        GAME_REPLAY_LOG_MISS |
        GAME_REPLAY_LOG_DISPEL |
        GAME_REPLAY_LOG_MULTI_HIT;
    const uint32_t expected_formulas =
        GAME_REPLAY_FORMULA_ACCURACY |
        GAME_REPLAY_FORMULA_EVASION |
        GAME_REPLAY_FORMULA_VARIANCE |
        GAME_REPLAY_FORMULA_CRITICAL;
    const uint32_t expected_resistance =
        GAME_REPLAY_RESISTANCE_STAT |
        GAME_REPLAY_RESISTANCE_EQUIPMENT |
        GAME_REPLAY_RESISTANCE_EFFECT |
        GAME_REPLAY_RESISTANCE_IMMUNITY |
        GAME_REPLAY_RESISTANCE_ENEMY;
    const uint32_t expected_interactions =
        GAME_REPLAY_INTERACTION_MULTI_HIT |
        GAME_REPLAY_INTERACTION_DISPEL |
        GAME_REPLAY_INTERACTION_COUNTER |
        GAME_REPLAY_INTERACTION_STATUS;
    pleb_battle_replay_report result = {0};
    game_state game;
    int guard;
    size_t index;
    result.hash = UINT32_C(2166136261);
    if (!mortal_boundary_test(error, error_size) ||
        !target_mode_replay_test(&result, error, error_size) ||
        !action_order_replay_test(&result, error, error_size) ||
        !role_tutorial_replay_test(&result, error, error_size) ||
        !combat_formula_replay_test(&result, error, error_size) ||
        !resistance_replay_test(&result, error, error_size) ||
        !combat_interaction_replay_test(&result, error, error_size) ||
        !defense_log_replay_test(&result, error, error_size) ||
        !formation_auto_replay_test(&result, error, error_size))
        return false;

    if (!replay_prepare_four(&game, 4))
        return fail_test(error, error_size, "four-member replay setup failed");
    for (guard = 0; guard < 32 && result.role_mask != expected_roles;
         ++guard) {
        int actor = game.active_member;
        int enemy;
        game_event event;
        for (index = 0u; index < PLEB_PARTY_COUNT; ++index) {
            game.party[index].hp = game.party[index].max_hp;
            game.party[index].target_hp = game.party[index].max_hp;
            game.party[index].condition = PLEB_CONDITION_NONE;
        }
        for (enemy = 0; enemy < game.enemy_count; ++enemy) {
            game.enemies[enemy].max_hp = 500;
            game.enemies[enemy].hp = 500;
            game.enemies[enemy].mood = PLEB_MAX_MOOD;
            game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
        }
        event = game_battle_command(&game, PLEB_COMMAND_ROLE);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER)
            return fail_test(error, error_size,
                             "role command replay stopped early");
        result.command_mask |=
            UINT32_C(1) << (unsigned int)PLEB_COMMAND_ROLE;
        result.role_mask |= UINT32_C(1) << (unsigned int)actor;
        result.hash = replay_hash_step(
            result.hash, UINT32_C(0x100) | (uint32_t)actor);
        result.actions++;
    }
    if (result.role_mask != expected_roles)
        return fail_test(error, error_size,
                         "replay did not exercise every role command");

    for (index = 0u;
         index < sizeof common_commands / sizeof common_commands[0];
         ++index) {
        pleb_command command = common_commands[index];
        int actor = game.active_member;
        game_event event;
        int enemy;
        for (enemy = 0; enemy < game.enemy_count; ++enemy) {
            game.enemies[enemy].max_hp = 500;
            game.enemies[enemy].hp = 500;
            game.enemies[enemy].mood = PLEB_MAX_MOOD;
            game.enemies[enemy].condition = PLEB_ENEMY_NORMAL;
        }
        game.party[actor].hp = game.party[actor].max_hp;
        game.party[actor].target_hp = game.party[actor].max_hp;
        game.party[actor].pp = game.party[actor].max_pp;
        game.party[actor].condition = PLEB_CONDITION_NONE;
        if (command == PLEB_COMMAND_ITEM) {
            game.selected_party = actor;
            game.party[actor].target_hp =
                maximum_int(0, game.party[actor].max_hp - 20);
            game.selected_item = 0;
            game.personal_inventory[actor][0] = maximum_int(
                1, game.personal_inventory[actor][0]);
        }
        event = game_battle_command(&game, command);
        if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
            game.mode != GAME_MODE_ENCOUNTER)
            return fail_test(error, error_size,
                             "common command replay stopped early");
        result.command_mask |= UINT32_C(1) << (unsigned int)command;
        result.hash = replay_hash_step(result.hash, (uint32_t)command);
        result.actions++;
    }
    for (guard = 0; guard < game.enemy_count; ++guard) {
        game.enemies[guard].hp = guard == game.target_enemy ? 1 : 0;
        game.enemies[guard].condition = PLEB_ENEMY_NORMAL;
    }
    if (game_battle_command(&game, PLEB_COMMAND_BASH) == GAME_EVENT_NONE ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_VICTORY)
        return fail_test(error, error_size, "victory replay failed");
    result.command_mask |=
        UINT32_C(1) << (unsigned int)PLEB_COMMAND_BASH;
    result.actions++;
    result.rounds += game.battle_round;
    replay_record_outcome(&result, game.last_battle_outcome);

    if (!replay_prepare_four(&game, 0))
        return fail_test(error, error_size, "surrender replay setup failed");
    for (guard = 0; guard < 16 && game.mode == GAME_MODE_ENCOUNTER;
         ++guard) {
        int target = first_active_enemy(&game);
        if (target < 0) break;
        game.target_enemy = target;
        game.enemies[target].mood = 0;
        game.party[game.active_member].condition = PLEB_CONDITION_NONE;
        if (game_battle_command(&game, PLEB_COMMAND_TALK) ==
            GAME_EVENT_ERROR)
            return fail_test(error, error_size, "surrender command failed");
        result.command_mask |=
            UINT32_C(1) << (unsigned int)PLEB_COMMAND_TALK;
        result.actions++;
    }
    if (game.last_battle_outcome != PLEB_BATTLE_OUTCOME_SURRENDER)
        return fail_test(error, error_size, "surrender replay did not resolve");
    result.rounds += game.battle_round;
    replay_record_outcome(&result, game.last_battle_outcome);

    if (!replay_prepare_four(&game, 0))
        return fail_test(error, error_size, "escape replay setup failed");
    {
        int initial_chance = game_escape_chance(&game);
        game.run_attempts = 1;
        if (initial_chance <= 0 ||
            game_escape_chance(&game) !=
                minimum_int(100, initial_chance + 15))
            return fail_test(error, error_size,
                             "escape chance formula drifted");
        game.run_attempts = 0;
        game.encounter_advantage = PLEB_ADVANTAGE_PARTY;
        if (game_escape_chance(&game) !=
            minimum_int(100, initial_chance + 20))
            return fail_test(error, error_size,
                             "party-opening escape bonus drifted");
        game.encounter_advantage = PLEB_ADVANTAGE_ENEMY;
        if (game_escape_chance(&game) !=
            maximum_int(5, initial_chance - 20))
            return fail_test(error, error_size,
                             "enemy-ambush escape penalty drifted");
        game.encounter_advantage = PLEB_ADVANTAGE_NORMAL;
        game.run_attempts = 99;
        if (game_escape_chance(&game) != 100)
            return fail_test(error, error_size,
                             "escalating escape never became guaranteed");
        game.run_attempts = 0;
    }
    game.rng = UINT32_C(1);
    if (game_battle_command(&game, PLEB_COMMAND_RUN) != GAME_EVENT_STATUS ||
        game.run_attempts != 1 ||
        game.mode != GAME_MODE_ENCOUNTER)
        return fail_test(error, error_size, "failed escape replay drifted");
    result.command_mask |=
        UINT32_C(1) << (unsigned int)PLEB_COMMAND_RUN;
    result.actions++;
    game.run_attempts = 5;
    game.rng = UINT32_C(1);
    if (game_battle_command(&game, PLEB_COMMAND_RUN) != GAME_EVENT_CANCEL ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_ESCAPE)
        return fail_test(error, error_size, "successful escape replay failed");
    result.actions++;
    result.rounds += game.battle_round;
    replay_record_outcome(&result, game.last_battle_outcome);

    if (!replay_prepare_four(&game, 5) ||
        game_escape_chance(&game) != 0)
        return fail_test(error, error_size,
                         "boss escape lock formula drifted");

    if (!replay_prepare_four(&game, 5))
        return fail_test(error, error_size, "defeat replay setup failed");
    for (guard = 0; guard < PLEB_PARTY_COUNT; ++guard) {
        game.party[guard].hp = 1;
        game.party[guard].target_hp = 0;
    }
    game_update(&game);
    game_update(&game);
    if (game.mode != GAME_MODE_WORLD ||
        game.last_battle_outcome != PLEB_BATTLE_OUTCOME_DEFEAT)
        return fail_test(error, error_size, "defeat replay did not resolve");
    result.rounds += game.battle_round;
    replay_record_outcome(&result, game.last_battle_outcome);

    result.hash = replay_hash_step(result.hash, result.command_mask);
    result.hash = replay_hash_step(result.hash, result.role_mask);
    result.hash = replay_hash_step(result.hash, result.target_mode_mask);
    result.hash = replay_hash_step(result.hash, result.outcome_mask);
    result.hash = replay_hash_step(result.hash, result.advantage_mask);
    result.hash = replay_hash_step(result.hash, result.formation_mask);
    result.hash = replay_hash_step(result.hash, result.defense_mask);
    result.hash = replay_hash_step(result.hash, result.battle_log_mask);
    result.hash = replay_hash_step(result.hash, result.tutorial_mask);
    result.hash = replay_hash_step(result.hash, result.formula_mask);
    result.hash = replay_hash_step(result.hash, result.resistance_mask);
    result.hash = replay_hash_step(result.hash, result.interaction_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.order_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.auto_actions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.auto_interrupts);
    if (result.command_mask != expected_commands ||
        result.role_mask != expected_roles ||
        result.target_mode_mask != expected_targets ||
        result.outcome_mask != expected_outcomes ||
        result.advantage_mask != expected_advantages ||
        result.formation_mask != expected_formations ||
        result.defense_mask != expected_defenses ||
        result.battle_log_mask != expected_battle_log ||
        result.tutorial_mask != PLEB_ROLE_TUTORIAL_ALL ||
        result.formula_mask != expected_formulas ||
        result.resistance_mask != expected_resistance ||
        result.interaction_mask != expected_interactions ||
        result.order_samples != 100000 ||
        result.auto_actions != 3 ||
        result.auto_interrupts != 2)
        return fail_test(error, error_size,
                         "battle replay coverage is incomplete");
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static uint32_t condition_replay_seed(int period, uint32_t remainder)
{
    uint32_t seed;
    if (period < 1 || remainder >= (uint32_t)period) return UINT32_C(0);
    for (seed = UINT32_C(1); seed < UINT32_C(100000); ++seed) {
        game_state probe = {0};
        probe.rng = seed;
        if (next_random(&probe) % (uint32_t)period == remainder)
            return seed;
    }
    return UINT32_C(0);
}

static int condition_tick_count(uint32_t ticks)
{
    int count = 0;
    while (ticks != UINT32_C(0)) {
        count += (int)(ticks & UINT32_C(1));
        ticks >>= 1;
    }
    return count;
}

bool game_condition_replay_test(
    pleb_condition_replay_report *report,
    char *error, size_t error_size)
{
    pleb_condition_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    uint32_t adverse_mask =
        ((UINT32_C(1) << (unsigned int)PLEB_CONDITION_COUNT) -
         UINT32_C(1)) &
        ~(UINT32_C(1) << PLEB_CONDITION_NONE) &
        ~(UINT32_C(1) << PLEB_CONDITION_INSPIRED);
    uint32_t applied_mask = UINT32_C(0);
    game_state game;
    game_state restored;
    int battle_contexts = 0;
    int enemy_apply_samples = 0;
    int enemy_resist_samples = 0;
    int field_contexts = 0;
    int index;

    result.hash = UINT32_C(2166136261);
    if (PLEB_CONDITION_DATA_COUNT !=
            (size_t)PLEB_CONDITION_COUNT ||
        PLEB_CONDITION_COUNT >= 32 ||
        !pleb_content_validate(NULL, 0u))
        return fail_test(
            error, error_size,
            "condition catalog does not match the runtime ABI");

    for (index = PLEB_CONDITION_NONE;
         index < PLEB_CONDITION_COUNT;
         ++index) {
        pleb_condition condition = (pleb_condition)index;
        const pleb_condition_def *definition =
            pleb_condition_definition(condition);
        pleb_party_member *member;
        if (!definition ||
            definition != &PLEB_CONDITIONS[index] ||
            !definition->id || !definition->name ||
            !definition->description ||
            strcmp(game_condition_name(condition), definition->name) != 0)
            return fail_test(
                error, error_size,
                "condition UI or stable catalog lookup failed");
        result.conditions++;
        result.ui_samples++;
        result.tick_samples +=
            condition_tick_count(definition->ticks);
        if ((definition->contexts & PLEB_CONDITION_BATTLE) !=
            UINT32_C(0))
            battle_contexts++;
        if ((definition->contexts & PLEB_CONDITION_FIELD) !=
            UINT32_C(0))
            field_contexts++;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)index |
            definition->contexts << 8 |
            definition->ticks << 12 |
            (uint32_t)definition->effect << 20 |
            (uint32_t)definition->cure << 28);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)definition->magnitude |
            (uint32_t)definition->period << 8 |
            (definition->resistible ? UINT32_C(1) : UINT32_C(0))
                << 16);

        game_init(&game);
        game.party[PLEB_ROLE_KID].condition = condition;
        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            restored.party[PLEB_ROLE_KID].condition != condition ||
            game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
            memcmp(payload, roundtrip, sizeof payload) != 0)
            return fail_test(
                error, error_size,
                "condition ordinal failed exact save/load");
        result.roundtrips++;
        result.hash = replay_hash_step(
            result.hash,
            kilixstate_crc32(payload, sizeof payload));

        member = &game.party[PLEB_ROLE_KID];
        if (definition->cure == PLEB_CONDITION_CURE_ORDINARY) {
            apply_member_care(member, true);
            if (member->condition != condition)
                return fail_test(
                    error, error_size,
                    "specialist care consumed an ordinary condition");
            apply_member_care(member, false);
            if (member->condition != PLEB_CONDITION_NONE)
                return fail_test(
                    error, error_size,
                    "ordinary care missed its condition");
            result.cure_samples++;
        } else if (
            definition->cure == PLEB_CONDITION_CURE_SPECIALIST) {
            apply_member_care(member, false);
            if (member->condition != condition)
                return fail_test(
                    error, error_size,
                    "ordinary care consumed a specialist condition");
            apply_member_care(member, true);
            if (member->condition != PLEB_CONDITION_NONE)
                return fail_test(
                    error, error_size,
                    "specialist care missed its condition");
            result.cure_samples++;
        } else {
            apply_member_care(member, false);
            apply_member_care(member, true);
            if (member->condition != condition)
                return fail_test(
                    error, error_size,
                    "care removed a neutral or beneficial state");
        }
    }
    if (result.conditions != PLEB_CONDITION_COUNT ||
        result.ui_samples != PLEB_CONDITION_COUNT ||
        result.tick_samples != 12 ||
        battle_contexts != 10 ||
        field_contexts != 2 ||
        result.cure_samples != 9 ||
        result.roundtrips != PLEB_CONDITION_COUNT)
        return fail_test(
            error, error_size,
            "condition catalog lifecycle columns are incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_CATALOG |
        GAME_REPLAY_CONDITION_UI |
        GAME_REPLAY_CONDITION_CURE |
        GAME_REPLAY_CONDITION_SAVE;

    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *definition = pleb_enemy(index);
        enemy_attack_result attack;
        uint32_t bit;
        pleb_party_member *member;
        if (!definition)
            return fail_test(
                error, error_size,
                "enemy condition application source is invalid");
        if (definition->inflicts == PLEB_CONDITION_NONE)
            continue;
        if (definition->inflicts < PLEB_CONDITION_NONE ||
            definition->inflicts >= PLEB_CONDITION_COUNT ||
            definition->inflicts == PLEB_CONDITION_INSPIRED)
            return fail_test(
                error, error_size,
                "enemy condition application source is invalid");
        bit =
            UINT32_C(1) << (unsigned int)definition->inflicts;
        if ((applied_mask & bit) != UINT32_C(0))
            continue;
        applied_mask |= bit;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.enemy_count = 1;
        game.enemies[0].kind = index;
        game.enemies[0].max_hp = definition->max_hp;
        game.enemies[0].hp = definition->max_hp;
        game.enemies[0].mood = definition->mood;
        game.enemies[0].condition = PLEB_ENEMY_NORMAL;
        member = &game.party[PLEB_ROLE_KID];
        member->weapon = -1;
        member->body = -1;
        member->head = -1;
        member->charm = -1;
        member->condition = PLEB_CONDITION_NONE;
        attack = resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(0), UINT32_C(99));
        if (!attack.status_attempted ||
            !attack.status_applied ||
            member->condition != definition->inflicts)
            return fail_test(
                error, error_size,
                "enemy failed its authored condition application");
        result.apply_samples++;
        member->target_hp = member->max_hp;
        member->condition = PLEB_CONDITION_NONE;
        attack = resolve_enemy_hit(
            &game, 0, PLEB_ROLE_KID,
            UINT32_C(0), UINT32_C(0),
            UINT32_C(99), UINT32_C(99));
        if (!attack.status_attempted ||
            !attack.status_resisted ||
            attack.status_applied ||
            member->condition != PLEB_CONDITION_NONE)
            return fail_test(
                error, error_size,
                "condition probability resistance boundary failed");
        result.resist_samples++;
        result.hash = replay_hash_step(
            result.hash,
            bit | (uint32_t)attack.status_chance << 16);
    }
    enemy_apply_samples = result.apply_samples;
    enemy_resist_samples = result.resist_samples;
    {
        const pleb_hazard_def *hazard = pleb_hazard_for_tile('!');
        if (!hazard ||
            hazard->effect != PLEB_HAZARD_DAMAGE_CONDITION ||
            hazard->condition != PLEB_CONDITION_CHILLED)
            return fail_test(
                error, error_size,
                "CHILLED has no combined field-hazard source");
        game_init(&game);
        if (apply_field_hazard(&game, hazard) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_CHILLED)
            return fail_test(
                error, error_size,
                "freezer runoff failed to apply CHILLED");
        result.apply_samples++;
        applied_mask |=
            UINT32_C(1) << PLEB_CONDITION_CHILLED;
        game_init(&game);
        game.party[PLEB_ROLE_KID].body = hazard->protection_item;
        if (apply_field_hazard(&game, hazard) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.party[PLEB_ROLE_KID].target_hp !=
                game.party[PLEB_ROLE_KID].max_hp)
            return fail_test(
                error, error_size,
                "Raincoat failed the CHILLED immunity boundary");
        result.resist_samples++;
    }
    {
        int inspire =
            replay_psi_with_effect(
                PLEB_ROLE_KID, PLEB_PSI_INSPIRE);
        psi_application_result application;
        if (inspire < 0 || !replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "INSPIRED application fixture is unavailable");
        game.active_member = PLEB_ROLE_KID;
        application = apply_psi_detailed(
            &game, pleb_psi(inspire),
            PLEB_ROLE_KID, game.target_enemy, 0);
        if (application.affected != PLEB_PARTY_COUNT)
            return fail_test(
                error, error_size,
                "INSPIRED did not apply to every authored target");
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].condition !=
                PLEB_CONDITION_INSPIRED)
                return fail_test(
                    error, error_size,
                    "INSPIRED application missed a party member");
        result.apply_samples++;
        applied_mask |=
            UINT32_C(1) << PLEB_CONDITION_INSPIRED;
    }
    if ((applied_mask & adverse_mask) != adverse_mask ||
        enemy_apply_samples != enemy_resist_samples ||
        result.apply_samples != enemy_apply_samples + 2 ||
        result.resist_samples != enemy_resist_samples + 1)
        return fail_test(
            error, error_size,
            "condition apply/resist source matrix is incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_APPLY |
        GAME_REPLAY_CONDITION_RESIST;

    {
        static const pleb_condition hesitation_conditions[2] = {
            PLEB_CONDITION_BLUE,
            PLEB_CONDITION_HOMESICK
        };
        for (index = 0; index < 2; ++index) {
            const pleb_condition_def *definition =
                pleb_condition_definition(
                    hesitation_conditions[index]);
            uint32_t seed =
                definition ?
                condition_replay_seed(
                    definition->period, UINT32_C(0)) :
                UINT32_C(0);
            game_init(&game);
            game.party[PLEB_ROLE_KID].condition =
                hesitation_conditions[index];
            game.rng = seed;
            if (seed == UINT32_C(0) ||
                begin_actor_turn(&game, PLEB_ROLE_KID) ||
                game.party[PLEB_ROLE_KID].condition !=
                    hesitation_conditions[index])
                return fail_test(
                    error, error_size,
                    "hesitation condition failed its turn tick");
            result.battle_samples++;
        }
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_STRANGE);
        int before;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_STRANGE;
        before = game.party[PLEB_ROLE_KID].target_hp;
        game.rng = definition ?
            condition_replay_seed(
                definition->period, UINT32_C(0)) :
            UINT32_C(0);
        if (game.rng == UINT32_C(0) ||
            begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return fail_test(
                error, error_size,
                "STRANGE failed its damage-and-clear turn");
        result.battle_samples++;
    }
    {
        int dx = 1;
        int dy = 0;
        game_event event;
        if (!replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "DIZZY battle fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.enemies[0].max_hp = 500;
        game.enemies[0].hp = 500;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DIZZY;
        for (game.tick = UINT32_C(0);
             game.tick < UINT32_C(72) &&
             game_timing_grade(&game) != 2;
             ++game.tick)
            ;
        event = battle_command(
            &game, PLEB_COMMAND_BASH, false);
        if (event == GAME_EVENT_NONE ||
            event == GAME_EVENT_ERROR ||
            game.timing_grade != 1 ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_DIZZY)
            return fail_test(
                error, error_size,
                "DIZZY failed its battle timing effect");
        result.battle_samples++;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DIZZY;
        if (!adjust_field_movement(&game, &dx, &dy) ||
            dx != 0 || dy != 1)
            return fail_test(
                error, error_size,
                "DIZZY failed its field-control tick");
        result.field_samples++;
    }
    {
        game_event event;
        if (!replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "INSPIRED action fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.enemies[0].max_hp = 500;
        game.enemies[0].hp = 500;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_INSPIRED;
        event = battle_command(
            &game, PLEB_COMMAND_BASH, false);
        if (event == GAME_EVENT_NONE ||
            event == GAME_EVENT_ERROR ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE)
            return fail_test(
                error, error_size,
                "INSPIRED did not expire after one action");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_NAUSEOUS);
        int before;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_NAUSEOUS;
        game.party[PLEB_ROLE_PAL].condition =
            PLEB_CONDITION_NAUSEOUS;
        game.joined_mask &=
            ~(UINT32_C(1) << PLEB_ROLE_PAL);
        before = game.party[PLEB_ROLE_KID].target_hp;
        finish_battle_round(&game);
        if (!definition ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude ||
            game.party[PLEB_ROLE_PAL].target_hp !=
                game.party[PLEB_ROLE_PAL].max_hp)
            return fail_test(
                error, error_size,
                "NAUSEOUS failed its joined-only round tick");
        result.battle_samples++;
    }
    {
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_STUNNED;
        reset_action_order(&game);
        game.action_order[0] = PLEB_ROLE_KID;
        game.action_order[1] = PLEB_ROLE_PAL;
        game.action_order_count = 2;
        game.action_order_cursor = 0;
        advance_action_order(&game);
        if (game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.active_member != PLEB_ROLE_PAL)
            return fail_test(
                error, error_size,
                "STUNNED did not skip and clear exactly once");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_DROWSY);
        uint32_t sleep_seed =
            definition ?
            condition_replay_seed(
                definition->period, UINT32_C(1)) :
            UINT32_C(0);
        uint32_t wake_seed =
            definition ?
            condition_replay_seed(
                definition->period, UINT32_C(0)) :
            UINT32_C(0);
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_DROWSY;
        game.rng = sleep_seed;
        if (sleep_seed == UINT32_C(0) ||
            begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_DROWSY)
            return fail_test(
                error, error_size,
                "DROWSY did not retain sleep on its blocked turn");
        game.rng = wake_seed;
        if (wake_seed == UINT32_C(0) ||
            !begin_actor_turn(&game, PLEB_ROLE_KID) ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE)
            return fail_test(
                error, error_size,
                "DROWSY did not wake on its exact boundary");
        result.battle_samples++;
    }
    {
        int before = 0;
        int after = 0;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_REROUTED;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            before += game.party[index].target_hp;
        game.rng = UINT32_C(1);
        if (begin_actor_turn(&game, PLEB_ROLE_KID))
            return fail_test(
                error, error_size,
                "REROUTED returned manual control");
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            after += game.party[index].target_hp;
        if (after >= before ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_REROUTED)
            return fail_test(
                error, error_size,
                "REROUTED failed its hostile-control effect");
        result.battle_samples++;
    }
    {
        const pleb_condition_def *definition =
            pleb_condition_definition(PLEB_CONDITION_CHILLED);
        int before;
        game_init(&game);
        game.mode = GAME_MODE_ENCOUNTER;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_CHILLED;
        before = game.party[PLEB_ROLE_KID].target_hp;
        finish_battle_round(&game);
        if (!definition ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return fail_test(
                error, error_size,
                "CHILLED failed its battle-round tick");
        result.battle_samples++;
        game_init(&game);
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_CHILLED;
        game.steps = (uint32_t)definition->period;
        before = game.party[PLEB_ROLE_KID].target_hp;
        if (apply_field_condition_ticks(&game) != GAME_EVENT_HIT ||
            game.party[PLEB_ROLE_KID].target_hp !=
                before - definition->magnitude)
            return fail_test(
                error, error_size,
                "CHILLED failed its field-step tick");
        result.field_samples++;
    }
    if (result.tick_samples != 12 ||
        result.battle_samples != 10 ||
        result.field_samples != 2)
        return fail_test(
            error, error_size,
            "condition tick/context behavior matrix is incomplete");
    result.coverage_mask |=
        GAME_REPLAY_CONDITION_TICK |
        GAME_REPLAY_CONDITION_BATTLE |
        GAME_REPLAY_CONDITION_FIELD;

    {
        int revive;
        int before_enemy;
        game_init(&game);
        game.party[PLEB_ROLE_KID].hp = 1;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (game_member_vital_state(
                &game, PLEB_ROLE_KID) != PLEB_VITAL_MORTAL)
            return fail_test(
                error, error_size,
                "rolling HP did not expose the MORTAL boundary");
        game_update(&game);
        game_update(&game);
        if (game_member_vital_state(
                &game, PLEB_ROLE_KID) !=
            PLEB_VITAL_UNCONSCIOUS)
            return fail_test(
                error, error_size,
                "rolling HP did not tick into unconsciousness");
        result.apply_samples++;
        result.tick_samples++;
        result.vital_samples += 2;

        if (strcmp(
                game_vital_state_name(PLEB_VITAL_UNCONSCIOUS),
                "UNCONSCIOUS") != 0)
            return fail_test(
                error, error_size,
                "unconscious UI label is unavailable");
        result.ui_samples++;
        result.vital_samples++;

        if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
            !game_save_decode(&restored, payload, sizeof payload) ||
            game_member_vital_state(
                &restored, PLEB_ROLE_KID) !=
                PLEB_VITAL_UNCONSCIOUS)
            return fail_test(
                error, error_size,
                "unconscious state failed save/load");
        result.roundtrips++;
        result.vital_samples++;

        if (!replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "unconscious battle fixture is unavailable");
        game.transition_ticks = 0;
        game.active_member = PLEB_ROLE_KID;
        game.target_enemy = 0;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        before_enemy = game.enemies[0].hp;
        if (battle_command(
                &game, PLEB_COMMAND_BASH, false) !=
                GAME_EVENT_NONE ||
            game.enemies[0].hp != before_enemy)
            return fail_test(
                error, error_size,
                "unconscious actor retained a battle action");
        result.battle_samples++;
        result.vital_samples++;

        game_init(&game);
        game.story_stage = 2;
        game.group_inventory[6] = 1;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (movement_mode_eligible(
                &game, PLEB_MOVEMENT_PARCEL_SCOOTER))
            return fail_test(
                error, error_size,
                "unconscious leader retained field movement");
        result.field_samples++;
        result.vital_samples++;

        revive =
            replay_psi_with_effect(
                PLEB_ROLE_PAL, PLEB_PSI_REVIVE);
        if (revive < 0 || !replay_prepare_four(&game, 0))
            return fail_test(
                error, error_size,
                "unconscious cure fixture is unavailable");
        game.active_member = PLEB_ROLE_PAL;
        game.party[PLEB_ROLE_KID].hp = 0;
        game.party[PLEB_ROLE_KID].target_hp = 0;
        if (apply_psi(
                &game, pleb_psi(revive),
                PLEB_ROLE_KID, game.target_enemy, 0) != 1 ||
            game_member_vital_state(
                &game, PLEB_ROLE_KID) != PLEB_VITAL_READY)
            return fail_test(
                error, error_size,
                "revival failed to cure unconsciousness");
        result.cure_samples++;
        result.vital_samples++;
    }
    result.coverage_mask |= GAME_REPLAY_CONDITION_VITAL;

    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.conditions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.apply_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.resist_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.tick_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.ui_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.battle_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.field_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.cure_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.vital_samples);
    if (result.coverage_mask != GAME_REPLAY_CONDITION_ALL ||
        result.conditions != PLEB_CONDITION_COUNT ||
        result.apply_samples != 12 ||
        result.resist_samples != 10 ||
        result.tick_samples != 13 ||
        result.ui_samples != 12 ||
        result.battle_samples != 11 ||
        result.field_samples != 3 ||
        result.cure_samples != 10 ||
        result.roundtrips != 12 ||
        result.vital_samples != 7 ||
        result.hash != GAME_EXPECTED_CONDITION_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "condition replay mismatch mask=%08" PRIx32
                " conditions=%d apply=%d resist=%d ticks=%d ui=%d "
                "battle=%d field=%d cures=%d saves=%d vital=%d "
                "hash=%08" PRIx32,
                result.coverage_mask, result.conditions,
                result.apply_samples, result.resist_samples,
                result.tick_samples, result.ui_samples,
                result.battle_samples, result.field_samples,
                result.cure_samples, result.roundtrips,
                result.vital_samples, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static bool prepare_role_replay(
    game_state *game, int owner, int technique_index,
    bool include_gadget)
{
    int index;
    int beeper = pleb_item_index("courtesy_beeper");
    if (!game || owner < 0 || owner >= PLEB_PARTY_COUNT ||
        !replay_prepare_four(game, 3))
        return false;
    game->story_stage = 20;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        configure_progression_member(
            game, index, PLEB_MAX_LEVEL, 0, 10);
    for (index = 0; index < game->enemy_count; ++index) {
        game->enemies[index].max_hp = 1000;
        game->enemies[index].hp = 1000;
        game->enemies[index].mood = PLEB_MAX_MOOD;
        game->enemies[index].condition = PLEB_ENEMY_NORMAL;
    }
    reset_action_order(game);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int token = (owner + index) % PLEB_PARTY_COUNT;
        game->action_order[index] = token;
        game->action_scores[index] = 10000 - index;
    }
    game->action_order_count = PLEB_PARTY_COUNT;
    game->action_order_cursor = 1;
    game->active_member = owner;
    game->selected_party = (owner + 1) % PLEB_PARTY_COUNT;
    game->target_enemy = 0;
    game->selected_role_technique[owner] = technique_index;
    game->transition_ticks = 0;
    game->flash_ticks = 0;
    game->auto_battle = false;
    game->rng = UINT32_C(3);
    if (include_gadget && beeper >= 0 &&
        game_inventory_quantity(
            game, PLEB_ROLE_INVENTOR, beeper) == 0 &&
        !inventory_add(
            game, PLEB_ROLE_INVENTOR, beeper, 1))
        return false;
    return true;
}

static bool role_effect_replay(
    const pleb_role_technique_def *technique,
    uint32_t *signature,
    char *error, size_t error_size)
{
    game_state game;
    int enemy_hp[PLEB_ENEMY_SLOTS] = {0};
    int enemy_mood[PLEB_ENEMY_SLOTS] = {0};
    int target_ally;
    int index;
    game_event event;
    if (!technique || !signature ||
        !prepare_role_replay(
            &game, technique->owner,
            (int)(technique - PLEB_ROLE_TECHNIQUES),
            technique->effect ==
                PLEB_ROLE_EFFECT_COURTESY_BEEPER))
        return fail_test(
            error, error_size,
            "role effect fixture setup failed");
    target_ally = game.selected_party;
    if (technique->effect == PLEB_ROLE_EFFECT_COVER) {
        game.party[target_ally].target_hp =
            maximum_int(
                1, game.party[target_ally].max_hp - 60);
    } else if (technique->effect ==
               PLEB_ROLE_EFFECT_LAST_STAND) {
        game.party[target_ally].hp = 0;
        game.party[target_ally].target_hp = 0;
    } else if (technique->effect ==
               PLEB_ROLE_EFFECT_CURVE_MERCY) {
        game.enemies[0].hp = 8;
    }
    for (index = 0; index < game.enemy_count; ++index) {
        enemy_hp[index] = game.enemies[index].hp;
        enemy_mood[index] = game.enemies[index].mood;
    }
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game.mode != GAME_MODE_ROLE ||
        strcmp(
            game_selected_role_technique_name(&game),
            technique->name) != 0)
        return fail_test(
            error, error_size,
            "role menu did not expose the selected authored technique");
    event = game_apply_control(&game, PLEB_CONTROL_CONFIRM);
    if (event == GAME_EVENT_NONE || event == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER ||
        (game.role_tutorial_mask &
         (UINT32_C(1) <<
          (unsigned int)technique->owner)) == UINT32_C(0))
        return fail_test(
            error, error_size,
            "role technique did not resolve through the controller");
    switch (technique->effect) {
    case PLEB_ROLE_EFFECT_CURVE_DAMAGE:
        if (game.enemies[0].hp >= enemy_hp[0])
            return fail_test(
                error, error_size,
                "Curveball did not damage its selected target");
        break;
    case PLEB_ROLE_EFFECT_CURVE_GROUP:
        for (index = 0; index < game.enemy_count; ++index)
            if (game.enemies[index].hp >= enemy_hp[index])
                return fail_test(
                    error, error_size,
                    "Split Curve did not cover every active enemy");
        break;
    case PLEB_ROLE_EFFECT_CURVE_MERCY:
        if (game.enemies[0].hp < 1 ||
            game.enemies[0].hp >= enemy_hp[0] ||
            game.enemies[0].mood >= enemy_mood[0])
            return fail_test(
                error, error_size,
                "Mercy Curve lost its nonlethal surrender vector");
        break;
    case PLEB_ROLE_EFFECT_COVER:
        if (game.party[target_ally].target_hp <=
                game.party[target_ally].max_hp - 60 ||
            !game.party[PLEB_ROLE_PAL].guarding)
            return fail_test(
                error, error_size,
                "Cover did not heal its selected ally and guard Mo");
        break;
    case PLEB_ROLE_EFFECT_COVER_LINE:
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].physical_shield < 1 ||
                game.party[index].physical_shield_hits < 1)
                return fail_test(
                    error, error_size,
                    "Brace Line did not shield the joined party");
        break;
    case PLEB_ROLE_EFFECT_LAST_STAND:
        if (game.party[target_ally].hp != 1 ||
            game.party[target_ally].target_hp < 2 ||
            !game.party[PLEB_ROLE_PAL].guarding)
            return fail_test(
                error, error_size,
                "Last Stand did not revive its selected ally");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_CONFUSE:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            game.enemies[0].condition != PLEB_ENEMY_CONFUSED)
            return fail_test(
                error, error_size,
                "Forecast did not apply its resisted confusion vector");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_SLEEP:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            game.enemies[0].condition != PLEB_ENEMY_ASLEEP)
            return fail_test(
                error, error_size,
                "Sleeping Front did not affect its selected group");
        break;
    case PLEB_ROLE_EFFECT_FORECAST_INSPIRE:
        if (game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_INSPIRED ||
            game.party[PLEB_ROLE_PAL].condition !=
                PLEB_CONDITION_INSPIRED ||
            game.party[PLEB_ROLE_INVENTOR].condition !=
                PLEB_CONDITION_INSPIRED)
            return fail_test(
                error, error_size,
                "Bright Spell did not inspire the other friends");
        break;
    case PLEB_ROLE_EFFECT_DIAGNOSE:
        if (game.enemies[0].mood >= enemy_mood[0] ||
            !battle_log_contains(&game, "DIAGNOSE") ||
            !battle_log_contains(&game, "IMM"))
            return fail_test(
                error, error_size,
                "Diagnose did not expose the enemy profile");
        break;
    case PLEB_ROLE_EFFECT_DEBUG_PING:
        if (game.enemies[0].hp >= enemy_hp[0])
            return fail_test(
                error, error_size,
                "Debug Ping did not deal technical damage");
        break;
    case PLEB_ROLE_EFFECT_COURTESY_BEEPER:
        for (index = 0; index < PLEB_PARTY_COUNT; ++index)
            if (game.party[index].ability_shield < 1 ||
                game.party[index].ability_shield_rounds < 1)
                return fail_test(
                    error, error_size,
                    "Courtesy Beeper did not shield the joined party");
        if (game_inventory_quantity(
                &game, PLEB_ROLE_INVENTOR,
                technique->required_item) != 1)
            return fail_test(
                error, error_size,
                "Courtesy Beeper was consumed despite reusable policy");
        break;
    case PLEB_ROLE_EFFECT_COUNT:
        return fail_test(
            error, error_size,
            "invalid role effect reached its replay fixture");
    }
    *signature = replay_hash_step(
        *signature, (uint32_t)event);
    *signature = replay_hash_step(
        *signature, (uint32_t)technique->effect);
    for (index = 0; index < game.enemy_count; ++index) {
        *signature = replay_hash_step(
            *signature, (uint32_t)game.enemies[index].hp);
        *signature = replay_hash_step(
            *signature, (uint32_t)game.enemies[index].mood);
        *signature = replay_hash_step(
            *signature,
            (uint32_t)game.enemies[index].condition);
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        *signature = replay_hash_step(
            *signature,
            (uint32_t)game.party[index].target_hp);
        *signature = replay_hash_step(
            *signature,
            (uint32_t)game.party[index].physical_shield_hits |
            (uint32_t)game.party[index].ability_shield_rounds << 8 |
            (uint32_t)game.party[index].condition << 16);
    }
    return true;
}

bool game_role_replay_test(
    pleb_role_replay_report *report,
    char *error, size_t error_size)
{
    pleb_role_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    int family_count = 0;
    int index;
    result.hash = UINT32_C(2166136261);
    if (PLEB_ROLE_TECHNIQUE_DATA_COUNT !=
            (size_t)PLEB_ROLE_TECHNIQUE_COUNT ||
        PLEB_ROLE_EFFECT_COUNT != PLEB_ROLE_TECHNIQUE_COUNT ||
        !pleb_content_validate(NULL, 0u))
        return fail_test(
            error, error_size,
            "the 12-record role catalog is invalid");
    for (index = 0;
         index < PLEB_ROLE_TECHNIQUE_COUNT; ++index) {
        const pleb_role_technique_def *technique =
            pleb_role_technique(index);
        game_state unlock;
        int other;
        bool first_family = true;
        if (!technique ||
            technique->owner !=
                index / PLEB_ROLE_TECHNIQUES_PER_MEMBER ||
            technique->tier !=
                index % PLEB_ROLE_TECHNIQUES_PER_MEMBER + 1 ||
            pleb_role_technique_for_member(
                technique->owner,
                technique->tier - 1) != index ||
            pleb_role_technique_count_for_member(
                technique->owner) !=
                PLEB_ROLE_TECHNIQUES_PER_MEMBER ||
            !technique->id || !technique->name ||
            !technique->description ||
            strcmp(
                game_target_mode_name(technique->target),
                "?") == 0)
            return fail_test(
                error, error_size,
                "role catalog lookup or public UI metadata failed");
        for (other = 0; other < index; ++other)
            if (strcmp(
                    PLEB_ROLE_TECHNIQUES[other].family,
                    technique->family) == 0) {
                first_family = false;
                break;
            }
        if (first_family) family_count++;
        result.owner_mask |=
            UINT32_C(1) << (unsigned int)technique->owner;
        result.target_mask |=
            UINT32_C(1) << (unsigned int)technique->target;
        result.effect_mask |=
            UINT32_C(1) << (unsigned int)technique->effect;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)technique->owner |
            (uint32_t)technique->tier << 4 |
            (uint32_t)technique->target << 8 |
            (uint32_t)technique->effect << 12);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)technique->power |
            (uint32_t)technique->accuracy << 8 |
            (uint32_t)(technique->required_item + 1) << 16);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)technique->unlock_level |
            (uint32_t)technique->unlock_bond << 8 |
            (uint32_t)technique->unlock_stage << 16);
        result.techniques++;

        game_init(&unlock);
        unlock.story_stage = technique->unlock_stage;
        configure_progression_member(
            &unlock, technique->owner,
            technique->unlock_level, 0,
            technique->unlock_bond);
        if (!game_role_technique_unlocked(&unlock, index))
            return fail_test(
                error, error_size,
                "role technique did not unlock at its authored boundary");
        result.unlock_samples++;
        if (technique->unlock_level > 1) {
            configure_progression_member(
                &unlock, technique->owner,
                technique->unlock_level - 1, 0,
                technique->unlock_bond);
            if (game_role_technique_unlocked(&unlock, index))
                return fail_test(
                    error, error_size,
                    "role technique ignored its level gate");
            result.unlock_samples++;
        }
        configure_progression_member(
            &unlock, technique->owner,
            technique->unlock_level, 0,
            technique->unlock_bond);
        if (technique->unlock_bond > 0) {
            unlock.party[technique->owner].bond =
                technique->unlock_bond - 1;
            if (game_role_technique_unlocked(&unlock, index))
                return fail_test(
                    error, error_size,
                    "role technique ignored its bond gate");
            result.unlock_samples++;
            unlock.party[technique->owner].bond =
                technique->unlock_bond;
        }
        if (technique->unlock_stage > 0) {
            unlock.story_stage = technique->unlock_stage - 1;
            if (game_role_technique_unlocked(&unlock, index))
                return fail_test(
                    error, error_size,
                    "role technique ignored its chapter gate");
            result.unlock_samples++;
        }
        if (!role_effect_replay(
                technique, &result.hash,
                error, error_size))
            return false;
        result.effect_samples++;
        result.target_samples++;
        result.controller_steps += 2;
    }
    result.families = family_count;
    result.coverage_mask |=
        GAME_REPLAY_ROLE_CATALOG |
        GAME_REPLAY_ROLE_UNLOCKS |
        GAME_REPLAY_ROLE_TARGETS |
        GAME_REPLAY_ROLE_EFFECTS |
        GAME_REPLAY_ROLE_UI;

    if (!prepare_role_replay(
            &game, PLEB_ROLE_KID,
            pleb_role_technique_for_member(
                PLEB_ROLE_KID, 0), false))
        return fail_test(
            error, error_size,
            "role controller fixture setup failed");
    configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    game.story_stage = 0;
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "unlocks at") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.action_order_cursor != 1)
        return fail_test(
            error, error_size,
            "locked role choice or cancel consumed a turn");
    result.controller_steps += 4;
    result.invalidation_samples++;
    result.coverage_mask |=
        GAME_REPLAY_ROLE_CANCEL |
        GAME_REPLAY_ROLE_INVALIDATION;

    if (!replay_prepare_four(&game, 4))
        return fail_test(
            error, error_size,
            "role target controller fixture setup failed");
    game.transition_ticks = 0;
    game.selected_role_technique[game.active_member] =
        pleb_role_technique_for_member(game.active_member, 0);
    {
        int old_target = game.target_enemy;
        if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
                GAME_EVENT_CONFIRM ||
            game_apply_control(&game, PLEB_CONTROL_RIGHT) !=
                GAME_EVENT_CONFIRM ||
            game.target_enemy == old_target ||
            game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
                GAME_EVENT_CANCEL)
            return fail_test(
                error, error_size,
                "role enemy target navigation failed");
    }
    result.controller_steps += 3;
    result.target_samples++;

    if (!prepare_role_replay(
            &game, PLEB_ROLE_PAL,
            pleb_role_technique_for_member(
                PLEB_ROLE_PAL, 0), false))
        return fail_test(
            error, error_size,
            "role stale-target fixture setup failed");
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM)
        return fail_test(
            error, error_size,
            "role stale-target menu did not open");
    game.party[game.selected_party].hp = 0;
    game.party[game.selected_party].target_hp = 0;
    if (game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "no longer legal") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL)
        return fail_test(
            error, error_size,
            "stale role target consumed a turn");
    result.controller_steps += 3;
    result.invalidation_samples++;

    if (!prepare_role_replay(
            &game, PLEB_ROLE_INVENTOR,
            pleb_role_technique_for_member(
                PLEB_ROLE_INVENTOR, 2), false))
        return fail_test(
            error, error_size,
            "role item-gate fixture setup failed");
    if (game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(&game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ROLE ||
        game.action_order_cursor != 1 ||
        strstr(game.message, "needs") == NULL ||
        game_apply_control(&game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL)
        return fail_test(
            error, error_size,
            "missing role gadget consumed a turn");
    result.controller_steps += 3;
    result.invalidation_samples++;
    result.coverage_mask |= GAME_REPLAY_ROLE_ITEM;

    if (!prepare_role_replay(
            &game, PLEB_ROLE_ODDBALL,
            pleb_role_technique_for_member(
                PLEB_ROLE_ODDBALL, 1), false) ||
        game_apply_control(&game, PLEB_CONTROL_ROLE) !=
            GAME_EVENT_CONFIRM ||
        !game_validate(&game, NULL, 0u) ||
        game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_ENCOUNTER ||
        restored.return_mode != GAME_MODE_WORLD ||
        restored.active_member != game.active_member ||
        restored.action_order_cursor != game.action_order_cursor ||
        restored.selected_role_technique[
            PLEB_ROLE_ODDBALL] !=
            pleb_role_technique_for_member(
                PLEB_ROLE_ODDBALL, 0) ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, GAME_SAVE_BYTES) != 0)
        return fail_test(
            error, error_size,
            "transient role menu did not normalize across save");
    result.controller_steps++;
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_ROLE_SAVE;

    if (!prepare_role_replay(
            &game, PLEB_ROLE_KID,
            pleb_role_technique_for_member(
                PLEB_ROLE_KID, 0), false))
        return fail_test(
            error, error_size,
            "role Auto fixture setup failed");
    game.party[PLEB_ROLE_KID].pp = 0;
    if (choose_auto_command(&game, PLEB_ROLE_KID) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_KID])->effect !=
            PLEB_ROLE_EFFECT_CURVE_GROUP)
        return fail_test(
            error, error_size,
            "Auto did not choose Pip's useful unlocked family tier");
    result.auto_samples++;
    if (!prepare_role_replay(
            &game, PLEB_ROLE_INVENTOR,
            pleb_role_technique_for_member(
                PLEB_ROLE_INVENTOR, 0), false))
        return fail_test(
            error, error_size,
            "role Auto gadget fixture setup failed");
    game.party[PLEB_ROLE_INVENTOR].pp = 0;
    if (choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_INVENTOR])->effect !=
            PLEB_ROLE_EFFECT_DEBUG_PING)
        return fail_test(
            error, error_size,
            "Auto chose an unavailable role gadget");
    result.auto_samples++;
    if (!inventory_add(
            &game, PLEB_ROLE_INVENTOR,
            pleb_item_index("courtesy_beeper"), 1) ||
        choose_auto_command(&game, PLEB_ROLE_INVENTOR) !=
            PLEB_COMMAND_ROLE ||
        pleb_role_technique(
            game.selected_role_technique[
                PLEB_ROLE_INVENTOR])->effect !=
            PLEB_ROLE_EFFECT_COURTESY_BEEPER)
        return fail_test(
            error, error_size,
            "Auto ignored the repaired role gadget");
    result.auto_samples++;
    result.coverage_mask |= GAME_REPLAY_ROLE_AUTO;

    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (!strstr(
                game_role_tutorial_prompt(index),
                game_role_command_name(index)))
            return fail_test(
                error, error_size,
                "role family tutorial lost its public command label");

    result.hash = replay_hash_step(
        result.hash, PLEB_CONTENT_CRC);
    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, result.owner_mask);
    result.hash = replay_hash_step(
        result.hash, result.target_mask);
    result.hash = replay_hash_step(
        result.hash, result.effect_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.techniques);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.families);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.unlock_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.target_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.effect_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.controller_steps);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.invalidation_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.auto_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    if (result.coverage_mask != GAME_REPLAY_ROLE_ALL ||
        result.owner_mask != PLEB_PARTY_MASK ||
        result.target_mask !=
            ((UINT32_C(1) << PLEB_TARGET_ONE_ALLY) |
             (UINT32_C(1) << PLEB_TARGET_ALL_ALLIES) |
             (UINT32_C(1) << PLEB_TARGET_ONE_ENEMY) |
             (UINT32_C(1) << PLEB_TARGET_ENEMY_GROUP) |
             (UINT32_C(1) << PLEB_TARGET_ALL_ENEMIES)) ||
        result.effect_mask !=
            (UINT32_C(1) << PLEB_ROLE_EFFECT_COUNT) -
                UINT32_C(1) ||
        result.techniques != PLEB_ROLE_TECHNIQUE_COUNT ||
        result.families != PLEB_PARTY_COUNT ||
        result.unlock_samples != 36 ||
        result.target_samples != 13 ||
        result.effect_samples != PLEB_ROLE_TECHNIQUE_COUNT ||
        result.controller_steps != 38 ||
        result.invalidation_samples != 3 ||
        result.auto_samples != 3 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_ROLE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "role replay mismatch mask=%08" PRIx32
                " owners=%08" PRIx32 " targets=%08" PRIx32
                " effects=%08" PRIx32
                " techniques=%d families=%d unlocks=%d "
                "target-samples=%d effect-samples=%d controller=%d "
                "invalid=%d auto=%d saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.owner_mask,
                result.target_mask, result.effect_mask,
                result.techniques, result.families,
                result.unlock_samples, result.target_samples,
                result.effect_samples, result.controller_steps,
                result.invalidation_samples, result.auto_samples,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}

static uint32_t balance_state_hash(const game_state *game)
{
    uint32_t hash = UINT32_C(2166136261);
    int index;
    if (!game) return 0u;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        const pleb_party_member *member = &game->party[index];
        hash = replay_hash_step(hash, (uint32_t)member->hp);
        hash = replay_hash_step(hash, (uint32_t)member->target_hp);
        hash = replay_hash_step(hash, (uint32_t)member->pp);
        hash = replay_hash_step(hash, (uint32_t)member->condition);
        hash = replay_hash_step(
            hash,
            (uint32_t)member->physical_shield_hits |
            (uint32_t)member->ability_shield_rounds << 8 |
            (uint32_t)member->guarding << 16);
    }
    for (index = 0; index < game->enemy_count; ++index) {
        const pleb_enemy_state *enemy = &game->enemies[index];
        hash = replay_hash_step(hash, (uint32_t)enemy->hp);
        hash = replay_hash_step(hash, (uint32_t)enemy->mood);
        hash = replay_hash_step(hash, (uint32_t)enemy->condition);
    }
    return hash;
}

static void balance_set_actor(game_state *game, int actor)
{
    int index;
    if (!game || actor < 0 || actor >= PLEB_PARTY_COUNT) return;
    reset_action_order(game);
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
    if (!game || !replay_prepare_four(game, group))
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
        configure_progression_member(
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
        !prepare_role_replay(
            &game, technique->owner,
            (int)(technique - PLEB_ROLE_TECHNIQUES), false))
        return fail_test(
            error, error_size,
            "balance role-boundary setup failed");
    game.story_stage = technique->unlock_stage;
    configure_progression_member(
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
        if (!inventory_add(
                &game, technique->owner,
                technique->required_item, 1))
            return fail_test(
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
            maximum_int(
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
        return fail_test(
            error, error_size,
            "role technique was unavailable at its balance boundary");
    before = balance_state_hash(&game);
    if (apply_role_command(
            &game, technique->owner, 1) == GAME_EVENT_ERROR)
        return fail_test(
            error, error_size,
            "zero-PP role technique failed at its unlock boundary");
    after = balance_state_hash(&game);
    if (before == after ||
        game.party[technique->owner].pp != 0 ||
        (technique->required_item >= 0 &&
         game_inventory_quantity(
             &game, technique->owner,
             technique->required_item) != item_quantity))
        return fail_test(
            error, error_size,
            "role boundary lacked an effect or spent a protected resource");
    *signature = replay_hash_step(*signature, after);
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
    event = complete_battle(game);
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
    if (!interact_object_for_test(
            game, pleb_object_index("beryl")))
        return false;
    if (style > 0 &&
        (!interact_object_for_test(
             game, pleb_object_index("dog_walker")) ||
         !interact_object_for_test(
             game, pleb_object_index("coupon_sage")) ||
         !interact_object_for_test(
             game, pleb_object_index("dots_pen_pal")) ||
         !interact_object_for_test(
             game, pleb_object_index("beryl_beeper"))))
        return false;
    if (!interact_object_for_test(
            game, pleb_object_index("voting_hydrant")) ||
        !interact_object_for_test(
            game, pleb_object_index("mall_door")) ||
        (style > 0 &&
         !interact_object_for_test(
             game, pleb_object_index("mos_cousin"))) ||
        !interact_object_for_test(
            game, pleb_object_index("mall_cop")) ||
        !settle_balance_battle(game, first_peaceful) ||
        !interact_object_for_test(
            game, pleb_object_index("moon_escalator")) ||
        (style > 0 &&
         !interact_object_for_test(
             game, pleb_object_index("lunar_laundress"))) ||
        !interact_object_for_test(
            game, pleb_object_index("moon_principal")) ||
        !settle_balance_battle(game, second_peaceful) ||
        !interact_object_for_test(
            game, pleb_object_index("laundry_console")))
        return false;
    while (game->campaign_program >= 0 ||
           game_campaign_next_milestone(game) >= 0) {
        int next = game_campaign_next_milestone(game);
        if (game->campaign_program < 0 &&
            !game_campaign_start(game, next))
            return false;
        if (!settle_campaign_event_for_test(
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
        return fail_test(
            error, error_size,
            "balance catalog setup failed");

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "balance identity setup failed");
    for (index = 0;
         (size_t)index < sizeof levels / sizeof levels[0];
         ++index) {
        int member;
        int level = levels[index];
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            configure_progression_member(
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
                    result.hash = replay_hash_step(
                        result.hash, (uint32_t)value);
                    result.hash = replay_hash_step(
                        result.hash, (uint32_t)other_value);
                }
                if (!distinct)
                    return fail_test(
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
            return fail_test(
                error, error_size,
                "authored party identity anchors drifted");
        result.identity_samples++;
    }
    if (pleb_item(cap_index)->eligible_members !=
            ((UINT32_C(1) << PLEB_ROLE_ODDBALL) |
             (UINT32_C(1) << PLEB_ROLE_INVENTOR)) ||
        pleb_item(crown_index)->eligible_members !=
            PLEB_PARTY_MASK)
        return fail_test(
            error, error_size,
            "equipment eligibility lost its party tradeoff");
    result.identity_samples += 2;
    for (index = 0; (size_t)index < PLEB_PSI_COUNT; ++index) {
        power = pleb_psi(index);
        if (!power || power->owner < 0 ||
            power->owner >= PLEB_PARTY_COUNT)
            return fail_test(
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
            return fail_test(
                error, error_size,
                "member ability access or field utility drifted");
        result.identity_samples++;
        result.hash = replay_hash_step(
            result.hash, field_effects[index]);
    }
    if (!strstr(
            pleb_member(PLEB_ROLE_KID)->field_trait,
            "Balanced offense") ||
        !pleb_member(PLEB_ROLE_PAL)->field_trait[0] ||
        !pleb_member(PLEB_ROLE_ODDBALL)->field_trait[0] ||
        !pleb_member(PLEB_ROLE_INVENTOR)->field_trait[0])
        return fail_test(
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
            return fail_test(
                error, error_size,
                "zero-PP fallback setup failed");
        game.party[index].pp = 0;
        if (choose_auto_command(&game, index) !=
                PLEB_COMMAND_ROLE ||
            !game_role_technique_usable(
                &game,
                game.selected_role_technique[index]))
            return fail_test(
                error, error_size,
                "zero-PP fallback lost a legal role action");
        result.resource_samples++;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)game.selected_role_technique[index]);
    }
    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return fail_test(
            error, error_size,
            "PP reserve setup failed");
    game.party[PLEB_ROLE_KID].pp = 9;
    if (choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_PSI ||
        game.selected_psi[PLEB_ROLE_KID] !=
            pleb_psi_for_member(PLEB_ROLE_KID, 0))
        return fail_test(
            error, error_size,
            "Auto failed the exact four-PP reserve boundary");
    result.resource_samples++;
    game.party[PLEB_ROLE_KID].pp = 8;
    if (choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_ROLE)
        return fail_test(
            error, error_size,
            "Auto crossed the non-emergency PP reserve");
    result.resource_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return fail_test(
            error, error_size,
            "emergency PSI setup failed");
    balance_set_actor(&game, PLEB_ROLE_PAL);
    game.party[PLEB_ROLE_KID].hp = 5;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.party[PLEB_ROLE_PAL].pp = 4;
    if (choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_PSI ||
        pleb_psi(
            game.selected_psi[PLEB_ROLE_PAL])->effect !=
                PLEB_PSI_HEAL ||
        game_battle_command(
            &game, PLEB_COMMAND_PSI) != GAME_EVENT_PSI ||
        game.party[PLEB_ROLE_KID].target_hp <= 0 ||
        game.party[PLEB_ROLE_PAL].pp != 0)
        return fail_test(
            error, error_size,
            "emergency PSI did not cross the reserve to rescue MORTAL");
    result.resource_samples++;
    result.rescue_samples++;
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return fail_test(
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
            maximum_int(
                1, technique->power +
                game_member_stat(
                    &game, PLEB_ROLE_KID,
                    PLEB_STAT_OFFENSE) / 2 -
                enemy->defense / 2))
        return fail_test(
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
        return fail_test(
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
        return fail_test(
            error, error_size,
            "Dot's paid Mood pressure lost its zero-PP tradeoff");
    result.resource_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_RESOURCE;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !inventory_add(
            &game, PLEB_ROLE_KID, hero_index, 1))
        return fail_test(
            error, error_size,
            "emergency good setup failed");
    balance_set_actor(&game, PLEB_ROLE_KID);
    game.party[PLEB_ROLE_PAL].hp = 5;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    if (choose_auto_command(
            &game, PLEB_ROLE_KID) != PLEB_COMMAND_ITEM ||
        game.selected_party != PLEB_ROLE_PAL ||
        game.selected_item != hero_index ||
        use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].target_hp != 40 ||
        game.party[PLEB_ROLE_PAL].hp != 5 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, hero_index) != 0)
        return fail_test(
            error, error_size,
            "emergency good failed to rescue rolling HP exactly once");
    game_update(&game);
    game_update(&game);
    if (game.party[PLEB_ROLE_PAL].hp != 6)
        return fail_test(
            error, error_size,
            "rescued displayed HP did not resume rolling upward");
    result.goods_samples++;
    result.rescue_samples++;
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !inventory_add(
            &game, PLEB_ROLE_INVENTOR,
            juice_index, 1))
        return fail_test(
            error, error_size,
            "PP good setup failed");
    balance_set_actor(&game, PLEB_ROLE_INVENTOR);
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.selected_item = juice_index;
    game.party[PLEB_ROLE_INVENTOR].pp = 0;
    if (use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_INVENTOR].pp != 18 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_INVENTOR,
            juice_index) != 0)
        return fail_test(
            error, error_size,
            "PP recovery good lost its exact consumable effect");
    result.goods_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !inventory_add(
            &game, PLEB_ROLE_PAL, socks_index, 1))
        return fail_test(
            error, error_size,
            "condition good setup failed");
    balance_set_actor(&game, PLEB_ROLE_PAL);
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = socks_index;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_NAUSEOUS;
    if (use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_NONE ||
        game_inventory_quantity(
            &game, PLEB_ROLE_PAL, socks_index) != 0)
        return fail_test(
            error, error_size,
            "condition good failed its cure/consume tradeoff");
    result.goods_samples++;
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0) ||
        !inventory_add(
            &game, PLEB_ROLE_ODDBALL, bread_index, 1))
        return fail_test(
            error, error_size,
            "small recovery good setup failed");
    balance_set_actor(&game, PLEB_ROLE_ODDBALL);
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = bread_index;
    game.party[PLEB_ROLE_ODDBALL].target_hp =
        game.party[PLEB_ROLE_ODDBALL].max_hp - 40;
    if (use_inventory_item(&game, true) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_ODDBALL].target_hp !=
            game.party[PLEB_ROLE_ODDBALL].max_hp - 12)
        return fail_test(
            error, error_size,
            "small recovery good lost its lower healing band");
    result.goods_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_GOODS;

    if (!prepare_balance_battle(
            &game, 3, 5, 2, 2))
        return fail_test(
            error, error_size,
            "condition rescue setup failed");
    game.party[PLEB_ROLE_KID].hp = 8;
    game.party[PLEB_ROLE_KID].target_hp = 2;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NAUSEOUS;
    finish_battle_round(&game);
    if (game_member_vital_state(
            &game, PLEB_ROLE_KID) != PLEB_VITAL_MORTAL)
        return fail_test(
            error, error_size,
            "round condition failed to expose a rescue window");
    game.selected_party = PLEB_ROLE_KID;
    game.selected_role_technique[PLEB_ROLE_PAL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_PAL, 0);
    if (apply_role_command(
            &game, PLEB_ROLE_PAL, 0) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp <= 0 ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NAUSEOUS)
        return fail_test(
            error, error_size,
            "Cover failed to stabilize condition-driven MORTAL");
    result.rescue_samples++;
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 9, 4, 4))
        return fail_test(
            error, error_size,
            "rolling failure/revival setup failed");
    game.party[PLEB_ROLE_KID].hp = 3;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    for (index = 0; index < 6; ++index)
        game_update(&game);
    if (game_member_vital_state(
            &game, PLEB_ROLE_KID) !=
                PLEB_VITAL_UNCONSCIOUS)
        return fail_test(
            error, error_size,
            "unrescued rolling HP did not reach unconsciousness");
    result.rescue_samples++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_role_technique[PLEB_ROLE_PAL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_PAL, 2);
    if (apply_role_command(
            &game, PLEB_ROLE_PAL, 0) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].hp != 1 ||
        game.party[PLEB_ROLE_KID].target_hp <= 1 ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE)
        return fail_test(
            error, error_size,
            "Last Stand failed after the rescue window closed");
    result.rescue_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_RESCUE;
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&game));

    if (!prepare_balance_battle(
            &forceful, 0, 1, 0, 0))
        return fail_test(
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
        return fail_test(
            error, error_size,
            "HP and Mood rewards lost their explicit policy");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        if (forceful.party[index].xp !=
                peaceful.party[index].xp ||
            forceful.party[index].bond != 0 ||
            peaceful.party[index].bond != 1)
            return fail_test(
                error, error_size,
                "surrender changed XP or missed its Bond reward");
    result.mood_samples += 2;
    result.bond_samples++;
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&forceful));
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&peaceful));

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return fail_test(
            error, error_size,
            "ordinary Mood threshold setup failed");
    balance_set_actor(&game, PLEB_ROLE_KID);
    enemy = pleb_enemy(game.enemies[0].kind);
    if (!enemy)
        return fail_test(
            error, error_size,
            "ordinary Mood enemy is unavailable");
    game.enemies[0].mood =
        enemy->surrender_threshold + 12;
    if (game_battle_command(
            &game, PLEB_COMMAND_TALK) !=
                GAME_EVENT_DIALOGUE ||
        game.enemies[0].condition !=
            PLEB_ENEMY_SURRENDERED)
        return fail_test(
            error, error_size,
            "Talk lost its visible surrender threshold");
    result.mood_samples++;

    if (!prepare_balance_battle(
            &game, 5, PLEB_MAX_LEVEL, 10, 5))
        return fail_test(
            error, error_size,
            "boss Mood policy setup failed");
    game.active_member = PLEB_ROLE_ODDBALL;
    power = pleb_psi(
        replay_psi_with_effect(
            PLEB_ROLE_ODDBALL, PLEB_PSI_MOOD));
    if (!power)
        return fail_test(
            error, error_size,
            "boss Mood PSI fixture is unavailable");
    {
        int before_mood = game.enemies[0].mood;
        psi_application_result application =
            apply_psi_detailed(
                &game, power, PLEB_ROLE_ODDBALL, 0, 0);
        if (application.immune != 1 ||
            application.affected != 0 ||
            game.enemies[0].mood != before_mood)
            return fail_test(
                error, error_size,
                "boss authored Mood immunity drifted");
    }
    result.mood_samples++;
    configure_progression_member(
        &game, PLEB_ROLE_KID, 1, 0, 0);
    balance_set_actor(&game, PLEB_ROLE_KID);
    enemy = pleb_enemy(game.enemies[0].kind);
    game.enemies[0].mood =
        enemy->surrender_threshold + 12;
    if (game_battle_command(
            &game, PLEB_COMMAND_TALK) !=
                GAME_EVENT_DIALOGUE ||
        game.enemies[0].condition !=
            PLEB_ENEMY_SURRENDERED)
        return fail_test(
            error, error_size,
            "boss non-PSI de-escalation policy drifted");
    result.mood_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_MOOD;

    if (!prepare_balance_battle(
            &game, 0, 5, 0, 0))
        return fail_test(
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
            return fail_test(
                error, error_size,
                "Inspired lost its offense/defense tradeoff");
    }
    balance_set_actor(&game, PLEB_ROLE_KID);
    game.selected_role_technique[PLEB_ROLE_KID] =
        pleb_role_technique_for_member(
            PLEB_ROLE_KID, 0);
    if (game_battle_command(
            &game, PLEB_COMMAND_ROLE) ==
                GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE)
        return fail_test(
            error, error_size,
            "Inspired did not expire after a role action");
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 9, 4, 4))
        return fail_test(
            error, error_size,
            "Bright Spell interaction setup failed");
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NAUSEOUS;
    game.selected_role_technique[PLEB_ROLE_ODDBALL] =
        pleb_role_technique_for_member(
            PLEB_ROLE_ODDBALL, 2);
    if (apply_role_command(
            &game, PLEB_ROLE_ODDBALL, 0) !=
                GAME_EVENT_STATUS ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NAUSEOUS ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_INSPIRED ||
        game.party[PLEB_ROLE_INVENTOR].condition !=
            PLEB_CONDITION_INSPIRED)
        return fail_test(
            error, error_size,
            "Bright Spell overwrote harm or missed clean allies");
    result.condition_samples++;

    if (!prepare_balance_battle(
            &game, 3, 5, 3, 2))
        return fail_test(
            error, error_size,
            "condition Auto setup failed");
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    if (choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_PSI ||
        pleb_psi(
            game.selected_psi[PLEB_ROLE_PAL])->effect !=
                PLEB_PSI_CURE)
        return fail_test(
            error, error_size,
            "Auto missed affordable condition counterplay");
    game.party[PLEB_ROLE_PAL].pp = 0;
    if (choose_auto_command(
            &game, PLEB_ROLE_PAL) != PLEB_COMMAND_ROLE)
        return fail_test(
            error, error_size,
            "condition pressure left no zero-PP action");
    result.condition_samples++;

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "hazard/equipment balance setup failed");
    game.party[PLEB_ROLE_KID].body = raincoat_index;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_NONE;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_NONE;
    if (apply_field_hazard(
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
        return fail_test(
            error, error_size,
            "equipment failed its field condition tradeoff");
    result.condition_samples++;
    result.coverage_mask |= GAME_REPLAY_BALANCE_CONDITION;
    result.hash = replay_hash_step(
        result.hash, balance_state_hash(&game));

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR) ||
        !interact_object_for_test(
            &game, pleb_object_index("dog_walker")) ||
        game.party[PLEB_ROLE_KID].bond != 2 ||
        strstr(game.message, "Bond +2") == NULL ||
        strstr(game.message, "/10 cap") == NULL)
        return fail_test(
            error, error_size,
            "character arc did not expose its bounded Bond gain");
    result.bond_samples++;

    for (index = 0; index < 3; ++index) {
        int member;
        if (!run_balance_route(&game, index))
            return fail_test(
                error, error_size,
                "authored Bond route did not reach the ending");
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            if (game.party[member].bond !=
                    expected_route_bonds[index][member])
                return fail_test(
                    error, error_size,
                    "authored play style missed its Bond band");
            result.bond_samples++;
            result.hash = replay_hash_step(
                result.hash,
                (uint32_t)game.party[member].bond);
        }
        result.route_mask |=
            UINT32_C(1) << (unsigned int)index;
        result.route_samples++;
        result.hash = replay_hash_step(
            result.hash, balance_state_hash(&game));
    }

    if (!prepare_balance_battle(
            &game, 0, 1, 10, 0) ||
        !settle_balance_battle(&game, true) ||
        strstr(game.message, "0 below cap 10") == NULL)
        return fail_test(
            error, error_size,
            "Bond cap feedback setup failed");
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        if (game.party[index].bond != 10)
            return fail_test(
                error, error_size,
                "peaceful reward exceeded the Bond cap");
        result.bond_samples++;
    }

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "Bond effect setup failed");
    configure_progression_member(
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
        int psi_bonus = psi_technique_bonus(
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
            psi_technique_bonus(
                &game, PLEB_ROLE_KID, 0) != psi_bonus + 5)
            return fail_test(
                error, error_size,
                "Bond lost a documented derived-stat effect");
    }
    result.bond_samples += 6;

    if (!prepare_balance_battle(
            &game, 0, 1, 0, 0))
        return fail_test(
            error, error_size,
            "Bond Talk-range setup failed");
    enemy = pleb_enemy(game.enemies[0].kind);
    game.enemies[0].mood =
        enemy->surrender_threshold + 22;
    if (auto_surrender_target(
            &game, PLEB_ROLE_KID) >= 0)
        return fail_test(
            error, error_size,
            "zero Bond reached the high-Bond Talk range");
    game.party[PLEB_ROLE_KID].bond = 10;
    if (auto_surrender_target(
            &game, PLEB_ROLE_KID) != 0)
        return fail_test(
            error, error_size,
            "high Bond failed to extend Talk range");
    result.bond_samples++;

    game_init(&game);
    if (!game_party_join(
            &game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "Bond repair setup failed");
    configure_progression_member(
        &game, PLEB_ROLE_INVENTOR, 1, 0, 0);
    index = repair_intellect(&game);
    game.party[PLEB_ROLE_INVENTOR].bond = 10;
    if (repair_intellect(&game) != index + 10)
        return fail_test(
            error, error_size,
            "Bond lost its repair-progress effect");
    result.bond_samples++;

    game_init(&game);
    game.story_stage = 4;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        int tier_three =
            pleb_role_technique_for_member(index, 2);
        configure_progression_member(
            &game, index, 9, 0, 3);
        if (game_role_technique_unlocked(
                &game, tier_three))
            return fail_test(
                error, error_size,
                "tier-three role unlocked below its Bond band");
        game.party[index].bond = 4;
        if (!game_role_technique_unlocked(
                &game, tier_three))
            return fail_test(
                error, error_size,
                "tier-three role missed its natural Bond band");
        result.bond_samples++;
    }
    result.coverage_mask |=
        GAME_REPLAY_BALANCE_BOND |
        GAME_REPLAY_BALANCE_ROUTE;

    result.hash = replay_hash_step(
        result.hash, PLEB_CONTENT_CRC);
    result.hash = replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = replay_hash_step(
        result.hash, result.role_mask);
    result.hash = replay_hash_step(
        result.hash, result.route_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.identity_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.resource_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.goods_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.rescue_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.mood_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.condition_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.role_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.bond_samples);
    result.hash = replay_hash_step(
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
        return fail_test(
            error, error_size,
            "campaign event boundary did not round-trip exactly");
    *game = restored;
    report->roundtrips++;
    report->boundary_mask |= boundary;
    report->hash = replay_hash_step(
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
        return fail_test(
            error, error_size,
            "campaign catalog does not match the bounded runtime ABI");
    if (!audit_premature_campaign_gates(
            &result.gate_checks, error, error_size) ||
        !run_authored_campaign_route(
            &traversed, &result.area_mask,
            &result.traversal_steps))
        return fail_test(
            error, error_size,
            "authored world traversal did not reach the finale");
    if (result.area_mask != destination_mask_all() ||
        result.gate_checks != 7 ||
        result.traversal_steps < 1)
        return fail_test(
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
        return fail_test(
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
            return fail_test(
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
                return fail_test(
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
        return fail_test(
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
        game_world_tile(&game, 0, 6, 6) != '#')
        return fail_test(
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
        return fail_test(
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
        game_world_tile(&game, 0, 6, 6) != 'X')
        return fail_test(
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
            if (!inventory_add(&restored, owner, next, 1))
                return fail_test(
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
        return fail_test(
            error, error_size,
            "full campaign delivery did not pause and resume canonically");
    restored.inventory_verb = PLEB_INVENTORY_DROP;
    if (game_action(&restored) == GAME_EVENT_ERROR ||
        game_toggle_inventory(&restored) != GAME_EVENT_CANCEL ||
        game_action(&restored) == GAME_EVENT_ERROR ||
        !settle_campaign_event_for_test(&restored, true) ||
        (restored.milestone_flags &
         (UINT32_C(1) << 1)) == UINT32_C(0))
        return fail_test(
            error, error_size,
            "campaign delivery did not recover after making room");

    if (game_campaign_next_milestone(&game) != 1 ||
        !game_campaign_start(&game, 2))
        return fail_test(
            error, error_size,
            "independent prerequisite branches lost order flexibility");
    if (!inventory_add(
            &game, PLEB_ROLE_ODDBALL, dot_item, 1))
        return fail_test(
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
        return fail_test(
            error, error_size,
            "temporary party separation did not persist safely");
    if (!settle_campaign_event_for_test(&game, true) ||
        (game.joined_mask & dot_bit) == UINT32_C(0) ||
        game_inventory_quantity(
            &game, PLEB_ROLE_ODDBALL, dot_item) != dot_quantity ||
        game.party[PLEB_ROLE_ODDBALL].condition != dot_condition)
        return fail_test(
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
        !settle_campaign_event_for_test(&normal, true) ||
        game_campaign_skip(&skipped) != GAME_EVENT_CONFIRM ||
        !campaign_semantic_outcome_matches(&normal, &skipped))
        return fail_test(
            error, error_size,
            "selected-choice skip or item/condition program failed");
    game = normal;
    result.skips++;
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_SKIP;
    if (game_campaign_next_milestone(&game) != 3)
        return fail_test(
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
        !settle_campaign_event_for_test(&game, true) ||
        game_world_tile(&game, 0, 6, 6) != '=')
        return fail_test(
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
        !settle_campaign_event_for_test(&game, true))
        return fail_test(
            error, error_size,
            "scripted campaign battle did not resume its event");
    result.battles++;
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_BATTLE;

    if (!game_campaign_start(&game, 5) ||
        game.mode != GAME_MODE_DIALOGUE ||
        !settle_campaign_event_for_test(&game, true))
        return fail_test(
            error, error_size,
            "public-comment event did not complete");
    if (!campaign_replay_roundtrip(
            &game, &result,
            GAME_REPLAY_CAMPAIGN_BOUNDARY_COMPLETE,
            error, error_size))
        return false;

    if (!game_campaign_start(&game, 6) ||
        !settle_campaign_event_for_test(&game, true) ||
        game.party[PLEB_ROLE_INVENTOR].condition !=
            PLEB_CONDITION_BLUE ||
        game.campaign_variables[3] != 1)
        return fail_test(
            error, error_size,
            "dead-letter callback state did not persist");

    if (!game_campaign_start(&game, 7) ||
        game_action(&game) == GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_CAMPAIGN ||
        game_apply_control(
            &game, PLEB_CONTROL_RIGHT) != GAME_EVENT_CONFIRM ||
        game_action(&game) == GAME_EVENT_ERROR ||
        !settle_campaign_event_for_test(&game, true) ||
        !game.campaign_complete ||
        game.mode != GAME_MODE_COMPLETE ||
        game.milestone_flags != campaign_milestone_mask_all() ||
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
        return fail_test(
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
        restored.milestone_flags != campaign_milestone_mask_all() ||
        restored.mode != GAME_MODE_COMPLETE)
        return fail_test(
            error, error_size,
            "final campaign save did not reload as concluded");
    restored.milestone_flags &= ~UINT32_C(1);
    if (game_validate(&restored, NULL, 0u) ||
        game_save_encode(&restored, payload) != 0u)
        return fail_test(
            error, error_size,
            "finale state accepted a missing required milestone");
    result.coverage_mask |= GAME_REPLAY_CAMPAIGN_RESUME;

    for (next = 0; next < GAME_CAMPAIGN_VARIABLE_SLOTS; ++next)
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)game.campaign_variables[next]);
    result.hash = replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = replay_hash_step(result.hash, result.coverage_mask);
    result.hash = replay_hash_step(result.hash, result.opcode_mask);
    result.hash = replay_hash_step(result.hash, result.milestone_mask);
    result.hash = replay_hash_step(result.hash, result.overlay_mask);
    result.hash = replay_hash_step(result.hash, result.boundary_mask);
    result.hash = replay_hash_step(result.hash, result.area_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.programs);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.instructions);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.separations);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.skips);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.battles);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.gate_checks);
    result.hash = replay_hash_step(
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
        result.area_mask != destination_mask_all() ||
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

static uint32_t replay_hash_text(uint32_t hash, const char *text)
{
    if (!text) return replay_hash_step(hash, UINT32_MAX);
    while (*text != '\0') {
        hash = replay_hash_step(
            hash, (uint32_t)(unsigned char)*text);
        text++;
    }
    return replay_hash_step(hash, UINT32_C(0));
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
        rejoin_followers(game);
        break;
    case PLEB_ARC_CALLBACK_MILESTONE:
        game->milestone_flags = UINT32_C(1);
        break;
    case PLEB_ARC_CALLBACK_CONDITION:
        game->party[object->actor].condition =
            PLEB_CONDITION_DIZZY;
        break;
    case PLEB_ARC_CALLBACK_CHOICE:
        choice_variable = campaign_variable_named("finale_route");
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
    uint32_t expected_regions = destination_mask_all();
    size_t object_index;
    int variable_index;
    result.hash = UINT32_C(2166136261);
    game_init(&persistent);
    if (!game_party_join(&persistent, PLEB_ROLE_INVENTOR))
        return fail_test(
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
            return fail_test(
                error, error_size,
                "side-story catalog has invalid callback metadata");
        expected_arc_flags |=
            UINT64_C(1) << (unsigned int)object->flag;
        result.region_mask |=
            UINT32_C(1) <<
            (unsigned int)PLEB_AREAS[object->area].region;
        bond_before = persistent.party[object->actor].bond;
        if (!interact_object_for_test(
                &persistent, (int)object_index) ||
            !story_flag_is_set(&persistent, object->flag) ||
            persistent.party[object->actor].bond !=
                minimum_int(10, bond_before + 2) ||
            persistent.milestone_flags != UINT32_C(0) ||
            persistent.campaign_complete)
            return fail_test(
                error, error_size,
                "optional story changed critical progression or failed");
        result.stories++;
        result.hash = replay_hash_step(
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
                return fail_test(
                    error, error_size,
                    "side-story callback probe setup failed");
            expected = arc_callback_text(
                &probe, object, &selected);
            if (!expected || selected != kind ||
                strcmp(expected, object->callbacks[kind]) != 0) {
                return fail_test(
                    error, error_size,
                    "side-story callback context selected the wrong line");
            }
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
            if (!interact_object_for_test(
                    &probe, (int)object_index) ||
                probe.mode != GAME_MODE_WORLD ||
                strcmp(probe.message, expected) != 0 ||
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
                return fail_test(
                    error, error_size,
                    "side-story callback replay mutated one-shot state");
            result.callback_mask |=
                UINT32_C(1) << (unsigned int)kind;
            result.callback_samples++;
            result.repeat_interactions++;
            result.hash = replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)object_index << 8 |
                (uint32_t)(unsigned int)kind);
            result.hash = replay_hash_text(
                result.hash, expected);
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
        return fail_test(
            error, error_size,
            "side-story completion state did not round-trip exactly");
    result.roundtrips = 1;
    result.coverage_mask |= SIDE_STORY_REPLAY_SAVE;
    for (variable_index = 0;
         variable_index < GAME_CAMPAIGN_VARIABLE_SLOTS;
         ++variable_index)
        if (persistent.campaign_variables[variable_index] != 0)
            return fail_test(
                error, error_size,
                "optional stories changed a critical campaign variable");
    result.hash = replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = replay_hash_step(result.hash, result.coverage_mask);
    result.hash = replay_hash_step(result.hash, result.callback_mask);
    result.hash = replay_hash_step(result.hash, result.region_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.stories);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.callback_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.repeat_interactions);
    result.hash = replay_hash_step(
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

static bool enemy_ai_seed_for_action(
    const pleb_enemy_ai_def *profile, enemy_ai_action action,
    uint32_t *seed)
{
    uint32_t candidate;
    for (candidate = UINT32_C(1);
         candidate < UINT32_C(10000); ++candidate) {
        game_state probe = {0};
        uint32_t roll;
        probe.rng = candidate;
        roll = next_random(&probe);
        if (enemy_ai_action_for_roll(profile, roll) == action) {
            if (seed) *seed = candidate;
            return true;
        }
    }
    return false;
}

static bool prepare_enemy_ai_pair(
    game_state *game, int source_kind, int target_kind)
{
    const pleb_enemy_def *source = pleb_enemy(source_kind);
    const pleb_enemy_def *target = pleb_enemy(target_kind);
    if (!game || !source || !target) return false;
    game_init(game);
    game->mode = GAME_MODE_ENCOUNTER;
    game->encounter_group = 0;
    game->enemy_count = 2;
    game->target_enemy = 0;
    game->enemies[0].kind = source_kind;
    game->enemies[0].max_hp = source->max_hp;
    game->enemies[0].hp = source->max_hp;
    game->enemies[0].mood = source->mood;
    game->enemies[0].condition = PLEB_ENEMY_NORMAL;
    game->enemies[1].kind = target_kind;
    game->enemies[1].max_hp = target->max_hp;
    game->enemies[1].hp = target->max_hp;
    game->enemies[1].mood = target->mood;
    game->enemies[1].condition = PLEB_ENEMY_NORMAL;
    return true;
}

bool game_enemy_ai_replay_test(
    pleb_enemy_ai_replay_report *report,
    char *error, size_t error_size)
{
    pleb_enemy_ai_replay_report result = {0};
    uint8_t payload[GAME_SAVE_BYTES];
    game_state game;
    game_state restored;
    uint32_t expected_profiles;
    uint32_t seed;
    int index;

    result.hash = UINT32_C(2166136261);
    if (!pleb_content_validate(NULL, 0u) ||
        PLEB_ENEMY_AI_PROFILE_COUNT == 0u ||
        PLEB_ENEMY_AI_PROFILE_COUNT > 32u)
        return fail_test(
            error, error_size,
            "enemy AI catalog setup failed");
    expected_profiles =
        (UINT32_C(1) <<
         (unsigned int)PLEB_ENEMY_AI_PROFILE_COUNT) -
        UINT32_C(1);
    for (index = 0;
         (size_t)index < PLEB_ENEMY_AI_PROFILE_COUNT;
         ++index) {
        const pleb_enemy_ai_def *profile =
            pleb_enemy_ai_profile(index);
        if (!profile || !profile->id ||
            profile->target < PLEB_ENEMY_TARGET_RANDOM ||
            profile->target >= PLEB_ENEMY_TARGET_POLICY_COUNT)
            return fail_test(
                error, error_size,
                "enemy AI profile lookup or UI id failed");
        result.profile_mask |=
            UINT32_C(1) << (unsigned int)index;
        result.target_mask |=
            UINT32_C(1) << (unsigned int)profile->target;
        if (profile->strike_weight > 0)
            result.action_mask |= UINT32_C(1);
        if (profile->mend_weight > 0)
            result.action_mask |= UINT32_C(2);
        if (profile->rally_weight > 0)
            result.action_mask |= UINT32_C(4);
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)profile->target |
            (uint32_t)profile->strike_weight << 4 |
            (uint32_t)profile->mend_weight << 12 |
            (uint32_t)profile->rally_weight << 20);
        result.profiles++;
    }
    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *enemy = pleb_enemy(index);
        if (!enemy || !pleb_enemy_ai_profile(enemy->ai_profile) ||
            !pleb_enemy_ai_profile(enemy->phase_profile))
            return fail_test(
                error, error_size,
                "enemy behavior references an unknown profile");
        result.defeat_mask |=
            UINT32_C(1) << (unsigned int)enemy->defeat_effect;
        result.hash = replay_hash_step(
            result.hash,
            (uint32_t)enemy->ai_profile |
            (uint32_t)enemy->phase_profile << 4 |
            (uint32_t)enemy->phase_hp_percent << 8 |
            (uint32_t)enemy->defeat_effect << 16 |
            (uint32_t)enemy->defeat_power << 20);
        result.enemies++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_CATALOG;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return fail_test(
            error, error_size,
            "enemy target policy party setup failed");
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].max_hp;
    game.party[PLEB_ROLE_PAL].target_hp = 1;
    game.party[PLEB_ROLE_ODDBALL].target_hp =
        game.party[PLEB_ROLE_ODDBALL].max_hp / 2;
    game.party[PLEB_ROLE_INVENTOR].target_hp =
        game.party[PLEB_ROLE_INVENTOR].max_hp / 2;
    game.party[PLEB_ROLE_KID].pp = 1;
    game.party[PLEB_ROLE_PAL].pp = 2;
    game.party[PLEB_ROLE_ODDBALL].pp = 99;
    game.party[PLEB_ROLE_INVENTOR].pp = 3;
    for (index = 0;
         (size_t)index < PLEB_ENEMY_AI_PROFILE_COUNT;
         ++index) {
        const pleb_enemy_ai_def *profile =
            pleb_enemy_ai_profile(index);
        int target = enemy_target_for_profile(
            &game, profile, (uint32_t)index);
        if (target < 0 || target >= PLEB_PARTY_COUNT ||
            (profile->target == PLEB_ENEMY_TARGET_LOWEST_HP &&
             target != PLEB_ROLE_PAL) ||
            (profile->target == PLEB_ENEMY_TARGET_HIGHEST_PP &&
             target != PLEB_ROLE_ODDBALL) ||
            (profile->target == PLEB_ENEMY_TARGET_FRONT &&
             game.formation[target] != PLEB_FORMATION_FRONT) ||
            (profile->target == PLEB_ENEMY_TARGET_BACK &&
             game.formation[target] != PLEB_FORMATION_BACK))
            return fail_test(
                error, error_size,
                "enemy target policy selected an invalid party member");
        result.target_samples++;
        result.hash = replay_hash_step(
            result.hash, (uint32_t)target);
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_TARGETS;

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER ||
        game.enemy_count != 2)
        return fail_test(
            error, error_size,
            "weighted enemy action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *caretaker =
            pleb_enemy_ai_profile(
                pleb_enemy(game.enemies[1].kind)->ai_profile);
        int previous;
        if (!caretaker ||
            !enemy_ai_seed_for_action(
                caretaker, ENEMY_AI_MEND, &seed))
            return fail_test(
                error, error_size,
                "weighted MEND action has no deterministic roll");
        game.enemies[1].hp -= 12;
        previous = game.enemies[1].hp;
        game.rng = seed;
        enemy_action(&game, 1);
        if (game.enemies[1].hp <= previous)
            return fail_test(
                error, error_size,
                "weighted MEND action did not execute");
        result.action_samples++;
    }

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "weighted RALLY action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *caretaker =
            pleb_enemy_ai_profile(
                pleb_enemy(game.enemies[1].kind)->ai_profile);
        int previous;
        if (!caretaker ||
            !enemy_ai_seed_for_action(
                caretaker, ENEMY_AI_RALLY, &seed))
            return fail_test(
                error, error_size,
                "weighted RALLY action has no deterministic roll");
        game.enemies[0].mood -= 12;
        previous = game.enemies[0].mood;
        game.rng = seed;
        enemy_action(&game, 1);
        if (game.enemies[0].mood <= previous)
            return fail_test(
                error, error_size,
                "weighted RALLY action did not execute");
        result.action_samples++;
    }

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "weighted STRIKE action setup failed");
    game.transition_ticks = 0;
    {
        const pleb_enemy_ai_def *profile =
            enemy_ai_profile_for_state(&game, 0);
        if (!profile ||
            !enemy_ai_seed_for_action(
                profile, ENEMY_AI_STRIKE, &seed))
            return fail_test(
                error, error_size,
                "weighted STRIKE action has no deterministic roll");
        game.rng = seed;
        enemy_action(&game, 0);
        if (game.enemy_attack_ticks != PLEB_ENEMY_ATTACK_TICKS ||
            game.enemy_attack_actor != 0)
            return fail_test(
                error, error_size,
                "weighted STRIKE action did not execute");
        result.action_samples++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_ACTIONS;

    for (index = 0; (size_t)index < PLEB_ENEMY_COUNT; ++index) {
        const pleb_enemy_def *enemy = pleb_enemy(index);
        int target_kind =
            (index + 1) % (int)PLEB_ENEMY_COUNT;
        if (!enemy ||
            !prepare_enemy_ai_pair(&game, index, target_kind) ||
            enemy_ai_profile_for_state(&game, 0) !=
                pleb_enemy_ai_profile(enemy->ai_profile))
            return fail_test(
                error, error_size,
                "enemy primary profile did not execute");
        if (enemy->phase_profile == enemy->ai_profile)
            continue;
        game.enemies[0].hp =
            game.enemies[0].max_hp *
            enemy->phase_hp_percent / 100;
        if (enemy_ai_profile_for_state(&game, 0) !=
            pleb_enemy_ai_profile(enemy->phase_profile))
            return fail_test(
                error, error_size,
                "enemy low-HP phase profile did not execute");
        result.phases++;
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_PHASES;

    {
        static const int source_kinds[] = {1, 0, 4, 2};
        static const pleb_enemy_defeat_effect expected_effects[] = {
            PLEB_ENEMY_DEFEAT_NONE,
            PLEB_ENEMY_DEFEAT_SOFTEN,
            PLEB_ENEMY_DEFEAT_FORTIFY,
            PLEB_ENEMY_DEFEAT_HARDEN,
        };
        int sample;
        for (sample = 0; sample < 4; ++sample) {
            const pleb_enemy_def *source =
                pleb_enemy(source_kinds[sample]);
            int previous_hp;
            int previous_mood;
            if (!prepare_enemy_ai_pair(
                    &game, source_kinds[sample], 1) ||
                !source ||
                source->defeat_effect != expected_effects[sample])
                return fail_test(
                    error, error_size,
                    "enemy defeat-effect fixture is invalid");
            game.enemies[1].hp -= 10;
            game.enemies[1].mood -= 12;
            previous_hp = game.enemies[1].hp;
            previous_mood = game.enemies[1].mood;
            game.enemies[0].hp = 0;
            if (process_enemy_defeat_effects(&game) != 1 ||
                game.enemies[0].condition !=
                    PLEB_ENEMY_DEFEATED ||
                process_enemy_defeat_effects(&game) != 0 ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_NONE &&
                 (game.enemies[1].hp != previous_hp ||
                  game.enemies[1].mood != previous_mood)) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_SOFTEN &&
                 game.enemies[1].mood >= previous_mood) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_FORTIFY &&
                 game.enemies[1].hp <= previous_hp) ||
                (source->defeat_effect ==
                     PLEB_ENEMY_DEFEAT_HARDEN &&
                 game.enemies[1].mood <= previous_mood))
                return fail_test(
                    error, error_size,
                    "enemy defeat effect was incorrect or repeated");
            result.defeat_samples++;
        }
    }
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_DEFEATS;

    game_init(&game);
    if (game_begin_group(&game, 3, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(
            error, error_size,
            "enemy reinforcement setup failed");
    game.transition_ticks = 0;
    game.battle_round = 2;
    finish_battle_round(&game);
    if (game.enemy_count != 3 ||
        game.enemies[2].kind !=
            pleb_group(3)->reinforcement_enemy ||
        call_group_reinforcement(&game))
        return fail_test(
            error, error_size,
            "bounded enemy reinforcement did not execute once");
    advance_action_order(&game);
    if (game.mode != GAME_MODE_ENCOUNTER)
        return fail_test(
            error, error_size,
            "reinforced battle did not return to a party command");
    result.reinforcements++;
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_CALLS;
    {
        size_t encoded = game_save_encode(&game, payload);
        bool decoded =
            encoded == GAME_SAVE_BYTES &&
            game_save_decode(&restored, payload, sizeof payload);
        bool repeated =
            decoded && call_group_reinforcement(&restored);
        if (encoded != GAME_SAVE_BYTES &&
            !game_validate(&game, error, error_size))
            return false;
        if (encoded != GAME_SAVE_BYTES || !decoded ||
            restored.enemy_count != 3 ||
            restored.enemies[2].kind != game.enemies[2].kind ||
            repeated) {
            if (error && error_size)
                (void)snprintf(
                    error, error_size,
                    "reinforced battle save mismatch encoded=%zu "
                    "decoded=%d enemies=%d kind=%d expected=%d "
                    "repeated=%d",
                    encoded, decoded ? 1 : 0,
                    decoded ? restored.enemy_count : -1,
                    decoded ? restored.enemies[2].kind : -1,
                    game.enemies[2].kind, repeated ? 1 : 0);
            return false;
        }
    }
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_SAVE;

    if (strcmp(
            game_enemy_condition_name(PLEB_ENEMY_DEFEATED),
            "DEFEATED") != 0 ||
        strcmp(
            enemy_defeat_effect_name(PLEB_ENEMY_DEFEAT_SOFTEN),
            "SOFTEN") != 0)
        return fail_test(
            error, error_size,
            "enemy behavior UI metadata is incomplete");
    result.coverage_mask |= GAME_REPLAY_ENEMY_AI_UI;

    result.hash = replay_hash_step(result.hash, PLEB_CONTENT_CRC);
    result.hash = replay_hash_step(result.hash, result.coverage_mask);
    result.hash = replay_hash_step(result.hash, result.profile_mask);
    result.hash = replay_hash_step(result.hash, result.target_mask);
    result.hash = replay_hash_step(result.hash, result.action_mask);
    result.hash = replay_hash_step(result.hash, result.defeat_mask);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.profiles);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.enemies);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.phases);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.target_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.action_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.defeat_samples);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.reinforcements);
    result.hash = replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = replay_hash_step(
        result.hash, kilixstate_crc32(payload, sizeof payload));

    if (result.coverage_mask != GAME_REPLAY_ENEMY_AI_ALL ||
        result.profile_mask != expected_profiles ||
        result.target_mask !=
            (UINT32_C(1) <<
             (unsigned int)PLEB_ENEMY_TARGET_POLICY_COUNT) -
                UINT32_C(1) ||
        result.action_mask != UINT32_C(7) ||
        result.defeat_mask !=
            (UINT32_C(1) <<
             (unsigned int)PLEB_ENEMY_DEFEAT_EFFECT_COUNT) -
                UINT32_C(1) ||
        result.profiles != (int)PLEB_ENEMY_AI_PROFILE_COUNT ||
        result.enemies != (int)PLEB_ENEMY_COUNT ||
        result.phases < 1 ||
        result.target_samples !=
            (int)PLEB_ENEMY_AI_PROFILE_COUNT ||
        result.action_samples != 3 ||
        result.defeat_samples != 4 ||
        result.reinforcements != 1 ||
        result.roundtrips != 1 ||
        result.hash != GAME_EXPECTED_ENEMY_AI_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "enemy AI replay mismatch coverage=%08" PRIx32
                " profiles=%08" PRIx32
                " targets=%08" PRIx32
                " actions=%08" PRIx32
                " defeats=%08" PRIx32
                " catalog=%d/%d phases=%d target-samples=%d "
                "action-samples=%d defeat-samples=%d calls=%d "
                "saves=%d hash=%08" PRIx32,
                result.coverage_mask, result.profile_mask,
                result.target_mask, result.action_mask,
                result.defeat_mask, result.profiles,
                result.enemies, result.phases,
                result.target_samples, result.action_samples,
                result.defeat_samples, result.reinforcements,
                result.roundtrips, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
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
        return fail_test(error, error_size, "accessibility options failed");
    game.timing_pattern = PLEB_TIMING_BOUNCE;
    game.tick = UINT32_C(12);
    if (game_timing_grade(&game) != 2)
        return fail_test(error, error_size, "bounce timing pattern failed");
    game.timing_pattern = PLEB_TIMING_DOUBLE;
    game.tick = UINT32_C(18);
    if (game_timing_grade(&game) != 2)
        return fail_test(error, error_size, "double timing pattern failed");

    game_init(&game);
    if (game_standard_attack(&game) != GAME_EVENT_HIT ||
        game.mode != GAME_MODE_WORLD ||
        game.standard_attack_ticks != GAME_STANDARD_ATTACK_TICKS ||
        game.standard_attack_actor != PLEB_ROLE_KID ||
        game.standard_attack_target != -1 ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "world Bent Bat practice swing failed");
    game_update(&game);
    if (game.standard_attack_ticks != GAME_STANDARD_ATTACK_TICKS - 1)
        return fail_test(error, error_size,
                         "world Bent Bat swing did not animate");

    game_init(&game);
    game.party[PLEB_ROLE_KID].weapon = 3;
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return fail_test(error, error_size,
                         "Bent Bat damage setup failed");
    for (grade = 0; grade <= 2; ++grade) {
        int defense = pleb_enemy(game.enemies[0].kind)->defense;
        if (game_standard_bash_damage(
                &game, PLEB_ROLE_KID, 0, grade) !=
            18 + grade * 4 - defense)
            return fail_test(error, error_size,
                             "Bent Bat standard-attack damage drifted");
    }
    old_value = 0;
    for (grade = 0; grade < PLEB_PARTY_COUNT; ++grade)
        old_value += game.party[grade].target_hp;
    enemy_action(&game, 0);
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
        return fail_test(error, error_size,
                         "enemy damage did not expose its attack and hit poses");
    old_value = game.enemy_attack_ticks;
    game_update(&game);
    if (game.enemy_attack_ticks != old_value - 1)
        return fail_test(error, error_size,
                         "enemy-attack pose did not advance");

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        game.joined_mask != PLEB_PARTY_MASK)
        return fail_test(error, error_size, "fourth member join failed");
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
        return fail_test(error, error_size, "party lifecycle lost state");
    if (!game_guest_join(&game, PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
        return fail_test(error, error_size, "guest join failed");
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
        return fail_test(error, error_size, "guest/save lifecycle lost state");
    game_init(&game);
    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    if (!game_party_leave(&game, PLEB_ROLE_ODDBALL) ||
        game_party_leave(&game, PLEB_ROLE_PAL) ||
        game.joined_mask != UINT32_C(3) ||
        !game_validate(&game, NULL, 0u))
        return fail_test(error, error_size,
                         "party allowed its last conscious member to leave");

    game_init(&game);
    old_value = game.cash;
    if (!interact_object_for_test(&game, 7) ||
        game.mode != GAME_MODE_SERVICE ||
        game_apply_control(&game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_ITEM ||
        game_inventory_quantity(&game, PLEB_ROLE_KID, 1) != 2 ||
        game.cash != old_value - 7)
        return fail_test(error, error_size, "authored shop script failed");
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
        return fail_test(error, error_size, "phone-save script failed");

    game_init(&game);
    game.story_stage = 3;
    if (game_begin_group(&game, 2, 14) != GAME_EVENT_ENCOUNTER) {
        return fail_test(error, error_size, "scripted boss did not start");
    }
    game.transition_ticks = 0;
    if (game_back(&game) != GAME_EVENT_ERROR ||
        game.mode != GAME_MODE_ENCOUNTER ||
        game.scripted_battle_object != 14) {
        return fail_test(error, error_size, "scripted boss allowed escape");
    }
    game_init(&game);
    if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER) {
        return fail_test(error, error_size, "ordinary encounter did not start");
    }
    game.transition_ticks = 0;
    game.rng = UINT32_C(1);
    if (game_back(&game) != GAME_EVENT_STATUS ||
        game.run_attempts != 1 || game.mode != GAME_MODE_ENCOUNTER) {
        return fail_test(error, error_size, "failed escape attempt drifted");
    }
    game.run_attempts = 5;
    game.rng = UINT32_C(1);
    if (game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD || game.scripted_battle_object != -1) {
        return fail_test(error, error_size, "ordinary escape cleanup failed");
    }
    if (capped_add(PLEB_MAX_CASH - 1, 10, PLEB_MAX_CASH) !=
        PLEB_MAX_CASH) {
        return fail_test(error, error_size, "reward saturation failed");
    }

    game_init(&game);
    if (!interact_object_for_test(&game, 0) || game.story_stage != 1 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_KID, 0) != 3 ||
        game_inventory_quantity(
            &game, PLEB_ROLE_INVENTOR, 0) != 1 ||
        (game.joined_mask &
         (UINT32_C(1) << (unsigned int)PLEB_ROLE_INVENTOR)) == 0u)
        return fail_test(error, error_size, "authored gift script failed");
    if (!interact_object_for_test(&game, 5) || game.story_stage != 2 ||
        game.group_inventory[6] != 1)
        return fail_test(error, error_size, "surreal campaign gate failed");
    if (!interact_object_for_test(&game, 3) || game.party[0].bond != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 1)
        return fail_test(error, error_size, "companion arc failed");
    game.party[0].level = 2;
    game.party[0].max_hp = member_max_hp(0, 2);
    game.party[0].max_pp = member_max_pp(0, 2);
    game.party[0].hp = game.party[0].max_hp;
    game.party[0].target_hp = game.party[0].max_hp;
    game.party[0].pp = game.party[0].max_pp;
    game.party[0].bond = 3;
    refresh_member_psi(&game, 0);
    if ((game.party[0].learned_psi & (UINT32_C(1) << 2)) == 0u)
        return fail_test(error, error_size, "bond PSI unlock failed");
    game.mode = GAME_MODE_WORLD;
    game.selected_item = 3;
    game.selected_party = 0;
    (void)game_toggle_inventory(&game);
    if (game_action(&game) != GAME_EVENT_EQUIP || game.party[0].weapon != 3)
        return fail_test(error, error_size, "equipment menu failed");
    (void)game_toggle_inventory(&game);

    if (game_begin_group(&game, 4, -1) != GAME_EVENT_ENCOUNTER ||
        game.enemy_count != 3)
        return fail_test(error, error_size, "enemy group did not start");
    game.transition_ticks = 0;
    old_value = game.target_enemy;
    if (game_target_next(&game, 1) == GAME_EVENT_NONE ||
        game.target_enemy == old_value)
        return fail_test(error, error_size, "battle targeting failed");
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
        return fail_test(error, error_size, "timed equipment attack failed");
    game_update(&game);
    if (game.standard_attack_ticks != 11)
        return fail_test(error, error_size,
                         "standard-attack pose did not advance");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.standard_attack_ticks != game.standard_attack_ticks ||
        restored.standard_attack_actor != game.standard_attack_actor ||
        restored.standard_attack_target != game.standard_attack_target)
        return fail_test(error, error_size,
                         "standard-attack pose did not survive save");

    if (!run_authored_campaign(&game))
        return fail_test(error, error_size, "end-to-end campaign path failed");

    if (game.cinematic_index != -1 ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 0 ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 1 ||
        game_back(&game) != GAME_EVENT_CANCEL ||
        game.cinematic_index != -1 || game.quit)
        return fail_test(error, error_size, "cinematic gallery controls failed");
    if (game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != 0)
        return fail_test(error, error_size, "cinematic gallery did not reopen");
    for (old_value = 1; old_value < GAME_CINEMATIC_COUNT; ++old_value) {
        if (game_action(&game) != GAME_EVENT_CONFIRM ||
            game.cinematic_index != old_value)
            return fail_test(error, error_size,
                             "cinematic gallery sequence failed");
    }
    if (game_action(&game) != GAME_EVENT_CONFIRM ||
        game.cinematic_index != -1)
        return fail_test(error, error_size, "cinematic gallery did not close");

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.object_flags != game.object_flags ||
        !restored.campaign_complete)
        return fail_test(error, error_size, "current save round-trip failed");
    payload[4] = UINT8_C(99);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "unknown save version accepted");
    game_init(&game);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be encoded");
    payload[GAME_SAVE_BYTES - 1u] = UINT8_C(1);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "noncanonical save padding accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES] = UINT8_C(0);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "empty party name was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES + 1u] = UINT8_C(1);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "unsafe party-name character was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    payload[GAME_V19_USED_BYTES + 4u] = (uint8_t)'X';
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "noncanonical party-name tail was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    (void)memset(
        payload + GAME_V19_USED_BYTES, 'A',
        PLEB_PARTY_NAME_BYTES);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "unterminated party name was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + 20u, (uint32_t)PLEB_MAX_CASH + UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size, "unsafe cash value accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + GAME_V6_USED_BYTES,
            (uint32_t)PLEB_FORMATION_COUNT);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid formation row was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    for (old_value = 0; old_value < PLEB_PARTY_COUNT; ++old_value)
        put_u32(payload + GAME_V6_USED_BYTES +
                    (size_t)old_value * 4u,
                (uint32_t)PLEB_FORMATION_BACK);
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "frontless formation was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + GAME_V6_USED_BYTES +
                (size_t)PLEB_PARTY_COUNT * 4u,
            UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "world save retained battle AUTO");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + GAME_V7_USED_BYTES, UINT32_C(5));
    put_u32(payload + GAME_V7_USED_BYTES + 4u, UINT32_C(1));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "world save retained battle defense");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + GAME_V8_USED_BYTES,
            PLEB_ROLE_TUTORIAL_ALL | UINT32_C(0x10));
    if (game_save_decode(&restored, payload, sizeof payload))
        return fail_test(error, error_size,
                         "invalid role-practice mask was accepted");
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES)
        return fail_test(error, error_size, "valid save could not be re-encoded");
    put_u32(payload + 4u, GAME_V6_VERSION);
    put_u32(payload + 68u, (uint32_t)GAME_MODE_FORMATION);
    (void)memset(payload + GAME_V6_USED_BYTES, 0,
                 GAME_V9_BYTES - GAME_V6_USED_BYTES);
    if (game_save_decode(&restored, payload, GAME_V9_BYTES))
        return fail_test(error, error_size,
                         "legacy save accepted a future game mode");

    put_u32(legacy, GAME_LEGACY_MAGIC);
    put_u32(legacy + 4u, UINT32_C(1));
    put_u32(legacy + 8u, UINT32_C(2));
    put_u32(legacy + 12u, UINT32_C(3));
    put_u32(legacy + 16u, UINT32_C(70));
    put_u32(legacy + 20u, UINT32_C(9));
    put_u32(legacy + 24u, UINT32_C(25));
    put_u32(legacy + 28u, UINT32_C(2));
    put_u32(legacy + 32u, UINT32_C(16));
    put_u32(legacy + 36u, UINT32_C(11));
    if (!game_save_decode(&restored, legacy, sizeof legacy) ||
        restored.cash != 25 || restored.story_stage != 2)
        return fail_test(error, error_size, "version-1 migration failed");

    offset = 0u;
    write_field(v2, &offset, GAME_SAVE_MAGIC);
    write_field(v2, &offset, UINT32_C(2));
    write_int(v2, &offset, 2);
    write_int(v2, &offset, 3);
    write_int(v2, &offset, 31);
    write_int(v2, &offset, 2);
    write_field(v2, &offset, UINT32_C(3));
    write_field(v2, &offset, UINT32_C(42));
    write_field(v2, &offset, UINT32_C(77));
    write_field(v2, &offset, UINT32_C(12345));
    write_int(v2, &offset, 0);
    write_int(v2, &offset, 1);
    write_int(v2, &offset, 6);
    write_int(v2, &offset, 0);
    write_int(v2, &offset, 0);
    write_int(v2, &offset, 0);
    write_int(v2, &offset, 0);
    write_int(v2, &offset, 1);
    write_int(v2, &offset, 0);
    for (old_value = 0; old_value < GAME_V2_PARTY_COUNT; ++old_value) {
        pleb_party_member *member;
        game_init(&restored);
        member = &restored.party[old_value];
        write_int(v2, &offset, member->hp);
        write_int(v2, &offset, member->target_hp);
        write_int(v2, &offset, member->pp);
        write_int(v2, &offset, member->level);
        write_int(v2, &offset, member->xp);
        write_int(v2, &offset, (int)member->condition);
        write_int(v2, &offset, 0);
    }
    if (offset != GAME_V2_BYTES ||
        !game_save_decode(&restored, v2, sizeof v2) ||
        restored.cash != 31 ||
        game_inventory_quantity(
            &restored, PLEB_ROLE_KID, 0) != 6 ||
        restored.story_stage != 2)
        return fail_test(error, error_size, "version-2 migration failed");
    if (!game_battle_replay_test(NULL, error, error_size) ||
        !game_field_replay_test(NULL, error, error_size) ||
        !game_inventory_replay_test(NULL, error, error_size) ||
        !game_service_replay_test(NULL, error, error_size) ||
        !game_progression_replay_test(NULL, error, error_size) ||
        !game_power_replay_test(NULL, error, error_size) ||
        !game_condition_replay_test(NULL, error, error_size) ||
        !game_role_replay_test(NULL, error, error_size) ||
        !game_balance_replay_test(NULL, error, error_size) ||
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
    if (!run_authored_campaign(&campaign) ||
        !game_validate(&campaign, error, error_size))
        return fail_test(error, error_size, "long authored campaign failed");
    if (game_save_encode(&soak, payload) != GAME_SAVE_BYTES ||
        game_save_encode(&campaign, payload + GAME_SAVE_BYTES) !=
        GAME_SAVE_BYTES)
        return fail_test(error, error_size, "long campaign saves failed");
    if (hash) *hash = kilixstate_crc32(payload, sizeof payload);
    if (error && error_size) error[0] = '\0';
    return true;
}
