#include "game.h"

#include <stdlib.h>
#include <string.h>

/* Feedback is derived by comparing state between updates, so every damage
 * source (bash, powers, items, reflection, status ticks) produces the same
 * floating numbers without touching rule code or the random stream. */

static void spawn_popup(pleb_fx_state *fx, bool on_party, int slot,
                        pleb_fx_kind kind, int value)
{
    int chosen = 0;
    int oldest = -1;
    for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index) {
        if (!fx->popups[index].active) {
            chosen = index;
            oldest = -1;
            break;
        }
        if (oldest < 0 || fx->popups[index].age > fx->popups[oldest].age)
            oldest = index;
        chosen = oldest;
    }
    fx->popups[chosen].active = true;
    fx->popups[chosen].on_party = on_party;
    fx->popups[chosen].slot = (int8_t)slot;
    fx->popups[chosen].kind = (uint8_t)kind;
    fx->popups[chosen].value = value;
    fx->popups[chosen].age = 0u;
    fx->serial++;
}

static void spawn_dust(pleb_fx_state *fx, int x, int y)
{
    int chosen = 0;
    for (int index = 0; index < PLEB_FX_DUST_SLOTS; ++index) {
        if (!fx->dust[index].active) { chosen = index; break; }
        if (fx->dust[index].age > fx->dust[chosen].age) chosen = index;
    }
    fx->dust[chosen].active = true;
    fx->dust[chosen].x = (int16_t)x;
    fx->dust[chosen].y = (int16_t)y;
    fx->dust[chosen].age = 0u;
}

static void sync_battle(pleb_fx_state *fx, const game_state *game)
{
    for (int index = 0; index < PLEB_ENEMY_SLOTS; ++index)
        fx->enemy_hp[index] = index < game->enemy_count ?
                              game->enemies[index].hp : 0;
    fx->enemy_count = game->enemy_count;
}

static void sync_party(pleb_fx_state *fx, const game_state *game)
{
    for (int member = 0; member < PLEB_PARTY_COUNT; ++member) {
        fx->party_hp[member] = game->party[member].target_hp;
        fx->party_level[member] = game->party[member].level;
    }
}

static void age_effects(pleb_fx_state *fx)
{
    for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index)
        if (fx->popups[index].active &&
            ++fx->popups[index].age >= PLEB_FX_POPUP_LIFE)
            fx->popups[index].active = false;
    for (int index = 0; index < PLEB_FX_DUST_SLOTS; ++index)
        if (fx->dust[index].active &&
            ++fx->dust[index].age >= PLEB_FX_DUST_LIFE)
            fx->dust[index].active = false;
    if (fx->shake > 0u) fx->shake--;
    if (fx->confetti > 0u) fx->confetti--;
    if (fx->banner > 0u) fx->banner--;
}

void game_fx_step(game_state *game)
{
    pleb_fx_state *fx;
    bool in_battle;
    if (!game) return;
    fx = &game->fx;
    if (!fx->ready) {
        (void)memset(fx, 0, sizeof *fx);
        sync_battle(fx, game);
        sync_party(fx, game);
        fx->mode = (int)game->mode;
        fx->area = game->area;
        fx->player_x = game->player_x;
        fx->player_y = game->player_y;
        fx->ready = true;
        return;
    }
    age_effects(fx);
    in_battle = game->mode == GAME_MODE_ENCOUNTER;
    if (in_battle && fx->mode != (int)GAME_MODE_ENCOUNTER) {
        sync_battle(fx, game);
        for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index)
            fx->popups[index].active = false;
    }
    if (!in_battle && fx->mode == (int)GAME_MODE_ENCOUNTER &&
        (game->last_battle_outcome == PLEB_BATTLE_OUTCOME_VICTORY ||
         game->last_battle_outcome == PLEB_BATTLE_OUTCOME_SURRENDER))
        fx->confetti = (uint8_t)PLEB_FX_CONFETTI_LIFE;
    if (in_battle) {
        bool fresh_bash = game->standard_attack_ticks > fx->standard_ticks;
        bool fresh_enemy = game->enemy_attack_ticks > fx->enemy_ticks;
        bool bash_landed = false;
        if (game->enemy_count != fx->enemy_count) {
            for (int index = fx->enemy_count;
                 index < game->enemy_count && index < PLEB_ENEMY_SLOTS;
                 ++index)
                fx->enemy_hp[index] = game->enemies[index].hp;
            fx->enemy_count = game->enemy_count;
        }
        for (int index = 0; index < game->enemy_count &&
                            index < PLEB_ENEMY_SLOTS; ++index) {
            int now = game->enemies[index].hp;
            int delta = fx->enemy_hp[index] - now;
            if (delta > 0) {
                int maximum = game->enemies[index].max_hp > 0 ?
                              game->enemies[index].max_hp : 1;
                bool big = delta * 4 >= maximum;
                spawn_popup(fx, false, index,
                            big ? PLEB_FX_BIG_DAMAGE : PLEB_FX_DAMAGE,
                            delta);
                if (big && fx->shake < 7u) fx->shake = 7u;
                if (index == game->standard_attack_target)
                    bash_landed = true;
            } else if (delta < 0) {
                spawn_popup(fx, false, index, PLEB_FX_HEAL, -delta);
            }
            fx->enemy_hp[index] = now;
        }
        if (fresh_bash && !bash_landed &&
            game->standard_attack_target >= 0 &&
            game->standard_attack_target < game->enemy_count)
            spawn_popup(fx, false, game->standard_attack_target,
                        PLEB_FX_MISS, 0);
        if (fresh_enemy && game->enemy_attack_damage == 0 &&
            game->enemy_attack_target >= 0 &&
            game->enemy_attack_target < PLEB_PARTY_COUNT)
            spawn_popup(fx, true, game->enemy_attack_target, PLEB_FX_MISS,
                        0);
    }
    for (int member = 0; member < PLEB_PARTY_COUNT; ++member) {
        int now = game->party[member].target_hp;
        int delta = now - fx->party_hp[member];
        if (in_battle && delta < 0) {
            int maximum = game->party[member].max_hp > 0 ?
                          game->party[member].max_hp : 1;
            spawn_popup(fx, true, member, PLEB_FX_HURT, -delta);
            if (-delta * 3 >= maximum && fx->shake < 9u) fx->shake = 9u;
        } else if (in_battle && delta > 0) {
            spawn_popup(fx, true, member, PLEB_FX_HEAL, delta);
        }
        fx->party_hp[member] = now;
        if (game->party[member].level > fx->party_level[member] &&
            fx->party_level[member] > 0) {
            fx->banner = (uint8_t)PLEB_FX_BANNER_LIFE;
            fx->banner_member = (int8_t)member;
            fx->banner_level = game->party[member].level;
        }
        fx->party_level[member] = game->party[member].level;
    }
    if (game->mode == GAME_MODE_WORLD && game->area == fx->area &&
        (game->player_x != fx->player_x || game->player_y != fx->player_y) &&
        abs(game->player_x - fx->player_x) +
                abs(game->player_y - fx->player_y) == 1)
        spawn_dust(fx, fx->player_x, fx->player_y);
    fx->player_x = game->player_x;
    fx->player_y = game->player_y;
    fx->area = game->area;
    fx->mode = (int)game->mode;
    fx->standard_ticks = game->standard_attack_ticks;
    fx->enemy_ticks = game->enemy_attack_ticks;
}
