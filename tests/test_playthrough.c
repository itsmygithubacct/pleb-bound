#include "game_internal.h"
#include "frontend.h"

/* Fresh-save campaign: only player controls and save/load change the game.
 * The planner queries collision geometry without simulating combat or RNG. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long updates;
static unsigned long inputs;
static unsigned long battles;
static unsigned long saves;
static bool field_reinforcement_saved;
static pleb_difficulty difficulty;
static bool stop_on_defeat_quietly;

/* Battle telemetry for the difficulty comparison: rounds fought, HP the
 * party lost, knockouts, and the lowest HP share any member reached. */
typedef struct campaign_stats {
    long rounds;
    long hp_lost;
    int knockouts;
    int lowest_hp_percent;
    bool defeated;
} campaign_stats;
static campaign_stats stats;

static bool check(const game_state *game)
{
    char error[200];
    if (game_validate(game, error, sizeof error)) return true;
    fprintf(stderr, "INVALID: %s mode=%d area=%d at=%d,%d tick=%u\n",
            error, game->mode, game->area, game->player_x, game->player_y,
            game->tick);
    return false;
}

static bool round_trip(game_state *game)
{
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t restored_payload[GAME_SAVE_BYTES];
    game_state restored;
    if (game_save_encode(game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        !check(&restored) ||
        game_save_encode(&restored, restored_payload) != GAME_SAVE_BYTES ||
        memcmp(payload, restored_payload, sizeof payload) != 0) {
        fprintf(stderr, "FAIL playthrough save/load at stage=%d mode=%d\n",
                game->story_stage, game->mode);
        return false;
    }
    *game = restored;
    /* Difficulty is a profile setting, re-applied every frame by the
     * frontend; it is not part of the save payload. */
    game->difficulty = difficulty;
    saves++;
    return true;
}

static bool reinforcement_rejections(const game_state *game)
{
    const pleb_group_def *group = pleb_group(game->encounter_group);
    game_state invalid = *game;
    int slot = game->enemy_count - 1;
    invalid.enemies[slot].kind = (invalid.enemies[slot].kind + 1) % (int)PLEB_ENEMY_COUNT;
    if (game_validate(&invalid, NULL, 0u)) return false;
    invalid = *game;
    invalid.encounter_cash_reward++;
    if (game_validate(&invalid, NULL, 0u)) return false;
    invalid = *game;
    invalid.battle_round = group->reinforcement_round - 1;
    if (game_validate(&invalid, NULL, 0u)) return false;
    return true;
}

static bool step(game_state *game)
{
    game_update(game);
    updates++;
    if (!check(game)) return false;
    const pleb_group_def *group = pleb_group(game->encounter_group);
    if (difficulty == PLEB_DIFFICULTY_STANDARD &&
        !field_reinforcement_saved && game->mode == GAME_MODE_ENCOUNTER &&
        game->field_encounter_enemy >= 0 && group &&
        game->enemy_count > group->enemy_count) {
        if (!reinforcement_rejections(game) || !round_trip(game)) return false;
        field_reinforcement_saved = true;
    }
    return true;
}

static bool settle(game_state *game)
{
    unsigned int defeats = game->defeat_count;
    bool battle_seen = false;
    for (int guard = 0; guard < 30000; ++guard) {
        if (game->mode == GAME_MODE_WORLD || game->mode == GAME_MODE_COMPLETE)
            return game->defeat_count == defeats && check(game);
        if (game->mode == GAME_MODE_ENCOUNTER) {
            if (!battle_seen) {
                battles++;
                battle_seen = true;
                fprintf(stderr, "BATTLE group=%d hp=%d/%d/%d/%d pp=%d/%d/%d/%d\n",
                        game->encounter_group, game->party[0].hp,
                        game->party[1].hp, game->party[2].hp, game->party[3].hp,
                        game->party[0].pp, game->party[1].pp,
                        game->party[2].pp, game->party[3].pp);
            }
            if (!game->auto_battle) {
                (void)game_battle_command(game, PLEB_COMMAND_AUTO);
                inputs++;
            }
        } else if (game->mode == GAME_MODE_DIALOGUE ||
                   game->mode == GAME_MODE_CINEMATIC ||
                   game->mode == GAME_MODE_CAMPAIGN) {
            if (guard % 4 == 0) {
                (void)game_apply_control(game, PLEB_CONTROL_CONFIRM);
                inputs++;
            }
        } else if (game->mode == GAME_MODE_ROLE || game->mode == GAME_MODE_SERVICE) {
            (void)game_apply_control(game, PLEB_CONTROL_CANCEL);
            inputs++;
        } else {
            fprintf(stderr, "UNHANDLED mode=%d %s\n", game->mode, game->message);
            return false;
        }
        {
            int before[PLEB_PARTY_COUNT];
            int round = game->battle_round;
            bool fighting = game->mode == GAME_MODE_ENCOUNTER;
            for (int member = 0; member < PLEB_PARTY_COUNT; ++member)
                before[member] = game->party[member].target_hp;
            if (!step(game)) return false;
            if (fighting && game->mode == GAME_MODE_ENCOUNTER) {
                for (int member = 0; member < PLEB_PARTY_COUNT; ++member) {
                    const pleb_party_member *party = &game->party[member];
                    if (!(game->joined_mask & (UINT32_C(1) << member)) ||
                        party->max_hp <= 0)
                        continue;
                    if (party->target_hp < before[member])
                        stats.hp_lost += before[member] - party->target_hp;
                    if (before[member] > 0 && party->target_hp <= 0)
                        stats.knockouts++;
                    if (party->target_hp * 100 / party->max_hp <
                        stats.lowest_hp_percent)
                        stats.lowest_hp_percent =
                            party->target_hp * 100 / party->max_hp;
                }
                if (game->battle_round > round)
                    stats.rounds += game->battle_round - round;
            }
        }
        if (game->defeat_count != defeats) {
            stats.defeated = true;
            if (!stop_on_defeat_quietly)
                fprintf(stderr, "DEFEAT: %s\n", game->message);
            return false;
        }
    }
    fprintf(stderr, "SETTLE TIMEOUT mode=%d %s\n", game->mode, game->message);
    return false;
}

/* The planner observes collision geometry; only normal controls change state. */
static int next_direction(const game_state *game, int object_index)
{
    static const int dx[4] = {1, 0, -1, 0};
    static const int dy[4] = {0, 1, 0, -1};
    enum { COLUMNS = GAME_WORLD_COLUMNS * 2, ROWS = GAME_WORLD_ROWS * 2,
           HALF = GAME_FIELD_TILE_PIXELS / 2 };
    typedef struct node { int x, y, ox, oy, direction; } node;
    bool seen[ROWS][COLUMNS] = {{false}};
    node queue[ROWS * COLUMNS];
    const pleb_area_def *area = pleb_area(game->area);
    game_state probe = *game;
    int head = 0, tail = 0;
    queue[tail++] = (node){game->player_x, game->player_y,
        game->player_offset_x, game->player_offset_y, -1};
    while (head < tail) {
        node current = queue[head++];
        if (pleb_object_near_state(game->area, current.x, current.y,
                                  game->object_flags) == object_index)
            return current.direction;
        for (int d = 0; d < 4; d++) {
            int mx = dx[d], my = dy[d];
            field_move_result movement;
            probe.player_x = current.x;
            probe.player_y = current.y;
            probe.player_offset_x = current.ox;
            probe.player_offset_y = current.oy;
            (void)pb_adjust_field_movement(game, &mx, &my);
            if (!pb_resolve_field_move(&probe, mx, my, &movement)) continue;
            int px = movement.anchor_x - GAME_FIELD_FOOT_ANCHOR_X;
            int py = movement.anchor_y - GAME_FIELD_FOOT_ANCHOR_Y;
            if (px < 0 || py < 0 || px % HALF || py % HALF) continue;
            int qx = px / HALF, qy = py / HALF;
            if (qx >= area->width * 2 || qy >= area->height * 2 || seen[qy][qx])
                continue;
            pb_field_set_player_anchor(&probe, movement.anchor_x, movement.anchor_y);
            if (pb_field_hazard_at(probe.area, probe.player_x, probe.player_y)) continue;
            seen[qy][qx] = true;
            if (tail >= ROWS * COLUMNS) return -2;
            queue[tail++] = (node){probe.player_x, probe.player_y,
                probe.player_offset_x, probe.player_offset_y,
                current.direction < 0 ? d : current.direction};
        }
    }
    return -2;
}

static bool visit(game_state *game, const char *id)
{
    static const pleb_control directions[4] = {
        PLEB_CONTROL_RIGHT, PLEB_CONTROL_DOWN,
        PLEB_CONTROL_LEFT, PLEB_CONTROL_UP
    };
    int index = pleb_object_index(id);
    const pleb_object_def *object = pleb_object(index);
    fprintf(stderr, "VISIT %s area=%d at=%d,%d stage=%d cash=%d\n", id,
            game->area, game->player_x, game->player_y, game->story_stage, game->cash);
    if (!object || object->area != game->area) return false;
    for (int guard = 0; guard < 3000; ++guard) {
        int direction = next_direction(game, index);
        if (direction == -2) {
            fprintf(stderr, "NO ROUTE to %s at=%d,%d target=%d,%d\n", id,
                    game->player_x, game->player_y, object->x, object->y);
            return false;
        }
        if (direction == -1) {
            game_event event = game_apply_control(game, PLEB_CONTROL_CONFIRM);
            inputs++;
            fprintf(stderr, "INTERACT %s result=%d message=%s\n", id, event, game->message);
            return event != GAME_EVENT_ERROR && settle(game) && round_trip(game);
        }
        int old_x = game->player_x, old_y = game->player_y;
        game_event event = game_apply_control(game, directions[direction]);
        inputs++;
        if (event == GAME_EVENT_ERROR) {
            fprintf(stderr, "BLOCKED at=%d,%d direction=%d %s\n",
                    old_x, old_y, direction, game->message);
            return false;
        }
        if (!settle(game)) return false;
        for (int tick = 0; tick < 12; tick++) if (!step(game)) return false;
        if (game->area != object->area) return false;
    }
    fprintf(stderr, "WALK TIMEOUT to %s\n", id);
    return false;
}

static const char *const route[] = {
    "beryl", "mart_door", "mart_exit", "voting_hydrant", "mall_door",
    "mall_cop", "moon_escalator", "moon_principal", "laundry_console",
    "raincheck_bus", "raincheck_ledger", "glasshouse_gate",
    "plain_forecast_console", "dead_air_path", "library_road",
    "overdue_slot", "second_plan_booth", "office_gate",
    "public_comment_terminal", "dead_letter_sorter", "listening_machine"
};

static bool campaign(pleb_difficulty level, game_state *game)
{
    difficulty = level;
    memset(&stats, 0, sizeof stats);
    stats.lowest_hp_percent = 100;
    game_init(game);
    game->difficulty = level;
    for (size_t i = 0; i < sizeof route / sizeof route[0]; ++i) {
        if (!visit(game, route[i])) {
            if (!stop_on_defeat_quietly || !stats.defeated)
                fprintf(stderr, "FAIL playthrough object=%s updates=%lu inputs=%lu battles=%lu stage=%d difficulty=%s\n",
                        route[i], updates, inputs, battles, game->story_stage,
                        pleb_difficulty_name(level));
            return false;
        }
    }
    return true;
}

static double damage_per_round(const campaign_stats *sample)
{
    return sample->rounds > 0 ?
           (double)sample->hp_lost / (double)sample->rounds : 0.0;
}

int main(void)
{
    game_state game;
    campaign_stats standard, relaxed, hard;
    unsigned long standard_battles;
    if (!campaign(PLEB_DIFFICULTY_STANDARD, &game))
        return EXIT_FAILURE;
    if (!game.campaign_complete || game.mode != GAME_MODE_COMPLETE ||
        game.milestone_flags != UINT32_C(255) || game.defeat_count != 0u ||
        !field_reinforcement_saved || battles == 0u) {
        fprintf(stderr, "FAIL playthrough incomplete campaign or missing reinforcement coverage\n");
        return EXIT_FAILURE;
    }
    printf("PASS playthrough updates=%lu inputs=%lu battles=%lu saves=%lu stage=%d\n",
           updates, inputs, battles, saves, game.story_stage);
    standard = stats;
    standard_battles = battles;

    /* Relaxed must finish the whole campaign on auto-battle with nobody
     * knocked out, taking clearly less damage per round. */
    if (!campaign(PLEB_DIFFICULTY_RELAXED, &game) ||
        !game.campaign_complete || game.defeat_count != 0u)
        return EXIT_FAILURE;
    relaxed = stats;
    /* Hard may cost the auto-battler a fight (Mom's checkpoint rescue);
     * measure it up to the first defeat. */
    stop_on_defeat_quietly = true;
    if (!campaign(PLEB_DIFFICULTY_HARD, &game) && !stats.defeated)
        return EXIT_FAILURE;
    hard = stats;
    if (relaxed.knockouts != 0 ||
        relaxed.lowest_hp_percent <= standard.lowest_hp_percent ||
        relaxed.hp_lost * 10 > standard.hp_lost * 7 ||
        damage_per_round(&relaxed) > damage_per_round(&standard) * 0.8 ||
        damage_per_round(&hard) < damage_per_round(&standard) * 1.15 ||
        damage_per_round(&hard) > damage_per_round(&standard) * 2.0 ||
        hard.rounds == 0) {
        fprintf(stderr,
                "FAIL difficulty balance standard=%ld/%ld/%d relaxed=%ld/%ld/%d/%d hard=%ld/%ld/%d\n",
                standard.hp_lost, standard.rounds, standard.lowest_hp_percent,
                relaxed.hp_lost, relaxed.rounds, relaxed.lowest_hp_percent,
                relaxed.knockouts, hard.hp_lost, hard.rounds, hard.knockouts);
        return EXIT_FAILURE;
    }
    printf("PASS difficulty-balance battles=%lu standard=%.1f relaxed=%.1f hard=%.1f damage/round relaxed-low=%d%% standard-low=%d%% hard-defeated=%s\n",
           standard_battles, damage_per_round(&standard),
           damage_per_round(&relaxed), damage_per_round(&hard),
           relaxed.lowest_hp_percent, standard.lowest_hp_percent,
           hard.defeated ? "yes" : "no");
    return EXIT_SUCCESS;
}
