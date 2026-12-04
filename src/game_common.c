#include "game_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

const char *const pb_personal_prompt_names[
    PLEB_PERSONAL_PROMPT_COUNT] = {
    "COMFORT DISH",
    "LUCKY SOUND"
};

const char *const pb_personal_defaults[
    PLEB_PERSONAL_PROMPT_COUNT] = {
    "Potatoes",
    "Rain"
};

static const char *const PERSONAL_TOKENS[
    PLEB_PERSONAL_PROMPT_COUNT] = {
    "{COMFORT}",
    "{SIGNAL}"
};

bool pb_mode_is_battle(game_mode mode)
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

void pb_set_message(game_state *game, const char *message)
{
    size_t source = 0u;
    size_t destination = 0u;
    if (!game) return;
    if (!message) message = "";
    while (message[source] != '\0' &&
           destination + 1u < sizeof game->message) {
        int prompt;
        int member;
        int matched = -1;
        size_t matched_length = 0u;
        for (prompt = 0;
             prompt < PLEB_PERSONAL_PROMPT_COUNT; ++prompt) {
            const char *token = PERSONAL_TOKENS[prompt];
            size_t token_length = strlen(token);
            if (strncmp(message + source, token, token_length) == 0) {
                const char *value =
                    game_personal_value(game, prompt);
                size_t index;
                for (index = 0u;
                     value[index] != '\0' &&
                     destination + 1u < sizeof game->message;
                     ++index)
                    game->message[destination++] = value[index];
                source += token_length;
                break;
            }
        }
        if (prompt < PLEB_PERSONAL_PROMPT_COUNT)
            continue;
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

void pb_clear_battle_log(game_state *game)
{
    if (!game) return;
    (void)memset(game->battle_log, 0, sizeof game->battle_log);
    game->battle_log_count = 0;
}

void pb_push_battle_log(game_state *game)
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

bool pb_fail_test(char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

int pb_minimum_int(int left, int right)
{
    return left < right ? left : right;
}

/* Difficulty scales enemy toughness and the damage the party takes; it never
 * touches Standard. Tuned in 0.2.4 by simulating the full campaign with the
 * auto-battle planner over eight RNG seeds per setting:
 *   Relaxed 70% HP / 60% damage: about 30% fewer rounds, half the HP lost,
 *     no knockouts, the party never fell below roughly a third of its HP.
 *   Hard 115% HP / 140% damage: fights hit harder (about 1.6x the HP lost,
 *     knockouts happen) without the old 125% HP grind; still winnable. */
int pb_difficulty_enemy_hp(const game_state *game, int hp)
{
    if (!game || hp <= 0) return hp;
    if (game->difficulty == PLEB_DIFFICULTY_RELAXED)
        return pb_maximum_int(1, (hp * 7 + 5) / 10);
    if (game->difficulty == PLEB_DIFFICULTY_HARD)
        return (hp * 23 + 10) / 20;
    return hp;
}

int pb_difficulty_incoming_damage(const game_state *game, int damage)
{
    if (!game || damage <= 0) return damage;
    if (game->difficulty == PLEB_DIFFICULTY_RELAXED)
        return pb_maximum_int(1, (damage * 3 + 2) / 5);
    if (game->difficulty == PLEB_DIFFICULTY_HARD)
        return (damage * 7 + 2) / 5;
    return damage;
}

int pb_maximum_int(int left, int right)
{
    return left > right ? left : right;
}

int pb_clamp_int(int value, int minimum, int maximum)
{
    if (value < minimum) return minimum;
    if (value > maximum) return maximum;
    return value;
}

int pb_capped_add(int value, int addition, int maximum)
{
    if (value < 0 || addition < 0) return value;
    if (value >= maximum || addition >= maximum - value) return maximum;
    return value + addition;
}

uint32_t pb_next_random(game_state *game)
{
    uint32_t value = game->rng;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    game->rng = value ? value : UINT32_C(0x6d2b79f5);
    return game->rng;
}

bool pb_percent_roll_succeeds(int chance, uint32_t random)
{
    return chance > 0 &&
           (int)(random % UINT32_C(100)) < chance;
}
