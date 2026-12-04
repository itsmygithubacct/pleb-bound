#ifndef PLEB_BOUND_FRONTEND_H
#define PLEB_BOUND_FRONTEND_H

#include "game.h"
#include "graphics.h"
#include "input.h"
#include "save_slots.h"

#include <stdbool.h>
#include <stdint.h>

#define PLEB_FRONTEND_PROFILE_BYTES 96u
#define PLEB_FRONTEND_ATTRACT_IDLE_TICKS (GAME_UPDATE_HZ * 20u)
#define PLEB_FRONTEND_ATTRACT_LENGTH_TICKS (GAME_UPDATE_HZ * 70u)
#define PLEB_FRONTEND_HELP_PAGES 4
#define PLEB_FRONTEND_EXPECTED_REPLAY_CRC UINT32_C(0xb42b5327)

typedef enum pleb_frontend_screen {
    PLEB_FRONTEND_TITLE = 0,
    PLEB_FRONTEND_SLOTS,
    PLEB_FRONTEND_SETTINGS,
    PLEB_FRONTEND_HELP,
    PLEB_FRONTEND_RECORDS,
    PLEB_FRONTEND_ATTRACT,
    PLEB_FRONTEND_SCREEN_COUNT
} pleb_frontend_screen;

typedef enum pleb_title_item {
    PLEB_TITLE_CONTINUE = 0,
    PLEB_TITLE_CAMPAIGNS,
    PLEB_TITLE_SETTINGS,
    PLEB_TITLE_HELP,
    PLEB_TITLE_RECORDS,
    PLEB_TITLE_QUIT,
    PLEB_TITLE_ITEM_COUNT
} pleb_title_item;

typedef enum pleb_settings_item {
    PLEB_SETTINGS_DIFFICULTY = 0,
    PLEB_SETTINGS_MASTER_VOLUME,
    PLEB_SETTINGS_MUSIC_VOLUME,
    PLEB_SETTINGS_EFFECTS_VOLUME,
    PLEB_SETTINGS_TEXT_SPEED,
    PLEB_SETTINGS_REDUCED_MOTION,
    PLEB_SETTINGS_ACCESSIBILITY,
    PLEB_SETTINGS_CONTROLS,
    PLEB_SETTINGS_BACK,
    PLEB_SETTINGS_ITEM_COUNT
} pleb_settings_item;

/* Lifetime records shared by every campaign slot. */
typedef struct pleb_records {
    uint32_t battles_won;
    uint32_t peaceful_wins;
    uint32_t bosses_defeated;
    uint32_t parties_defeated;
    uint32_t completions;
    uint32_t best_completion_seconds;
    uint32_t play_seconds;
    uint32_t highest_level;
    uint32_t most_steps;
    uint32_t slot_seconds[PLEB_SAVE_SLOT_COUNT];
    int last_slot;
    pleb_difficulty difficulty;
} pleb_records;

typedef enum pleb_attract_phase {
    PLEB_ATTRACT_FIELD = 0,
    PLEB_ATTRACT_BATTLE,
    PLEB_ATTRACT_DONE
} pleb_attract_phase;

typedef struct pleb_frontend {
    pleb_frontend_screen screen;
    int title_cursor;
    int settings_cursor;
    int help_page;
    uint32_t tick;
    uint32_t idle_ticks;
    uint32_t screen_ticks;
    /* attract demo */
    game_state demo;
    pleb_attract_phase demo_phase;
    uint32_t demo_ticks;
    uint32_t demo_phase_ticks;
    int demo_waypoint;
    int demo_blocked;
    int demo_battles;
    /* profile */
    kilixstate_store store;
    bool store_ready;
    bool dirty;
    pleb_records records;
    /* observation of the active campaign */
    bool observing;
    game_mode observed_mode;
    bool observed_complete;
    int observed_slot;
    uint32_t tick_remainder;
    uint32_t save_countdown;
    bool quit_requested;
    char status[96];
} pleb_frontend;

typedef struct pleb_frontend_replay_report {
    uint32_t screen_mask;
    uint32_t title_mask;
    uint32_t settings_mask;
    int attract_ticks;
    int attract_steps;
    int attract_battles;
    int records_roundtrips;
    int difficulty_samples;
    int mouse_hits;
    uint32_t hash;
} pleb_frontend_replay_report;

bool pleb_frontend_init(pleb_frontend *frontend, const char *base_directory);
void pleb_frontend_close(pleb_frontend *frontend);
bool pleb_frontend_save(pleb_frontend *frontend);

/* True while the frontend owns input and rendering (title, settings,
 * help, records, attract). The slot screens remain the save system's. */
bool pleb_frontend_owns_screen(const pleb_frontend *frontend,
                               const pleb_save_system *saves);

/* Apply one menu control. Returns the event to sound. May hand control to
 * the save system (campaign slots / continue) or open the accessibility
 * overlay. */
game_event pleb_frontend_apply_control(pleb_frontend *frontend,
                                       pleb_save_system *saves,
                                       game_state *game,
                                       pleb_input_system *input,
                                       pleb_control control);
/* Any input while the attract demo runs returns to the title. */
bool pleb_frontend_wake(pleb_frontend *frontend);
/* A cancel on the slot list returns to the title. */
bool pleb_frontend_slots_cancel(pleb_frontend *frontend,
                                const pleb_save_system *saves);
void pleb_frontend_return_to_title(pleb_frontend *frontend);

/* Fixed-step update while the frontend is visible. */
void pleb_frontend_update(pleb_frontend *frontend,
                          const pleb_input_system *input);
/* Fixed-step observation while a campaign is playing: records, play time
 * and the difficulty applied to the live game. */
void pleb_frontend_observe(pleb_frontend *frontend,
                           const pleb_save_system *saves,
                           game_state *game);

bool pleb_frontend_continue_available(const pleb_save_system *saves);
int pleb_frontend_continue_slot(const pleb_frontend *frontend,
                                const pleb_save_system *saves);
const char *pleb_frontend_title_item_name(int item);
const char *pleb_frontend_settings_item_name(int item);
void pleb_frontend_settings_value(const pleb_frontend *frontend,
                                  const pleb_input_system *input, int item,
                                  char *value, size_t value_size);
const char *pleb_difficulty_name(pleb_difficulty difficulty);

/* Mouse: logical (UI-space) hit testing of the frontend's menu rows. */
int pleb_frontend_hit_row(const pleb_frontend *frontend,
                          const pleb_save_system *saves,
                          float logical_x, float logical_y);
void pleb_frontend_row_rect(const pleb_frontend *frontend, int row,
                            float *x, float *y, float *width,
                            float *height);

void pleb_frontend_begin_attract(pleb_frontend *frontend);

/* Renders the title, settings, help, records and attract screens. */
bool game_render_frontend(ki_td_soft_renderer *renderer,
                          const pleb_frontend *frontend,
                          const pleb_save_system *saves,
                          const game_state *game,
                          const game_graphics *graphics,
                          const pleb_input_system *input);

bool pleb_frontend_replay_test(const char *base_directory,
                               pleb_frontend_replay_report *report,
                               char *error, size_t error_size);

#endif
