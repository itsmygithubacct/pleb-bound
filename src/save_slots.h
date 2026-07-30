#ifndef PLEB_BOUND_SAVE_SLOTS_H
#define PLEB_BOUND_SAVE_SLOTS_H

#include "game.h"

#define PLEB_SAVE_SLOT_COUNT 3
#define PLEB_SAVE_KEY_COUNT 28
#define PLEB_SAVE_KEY_COLUMNS 7

typedef enum pleb_save_slot_status {
    PLEB_SAVE_SLOT_EMPTY = 0,
    PLEB_SAVE_SLOT_READY,
    PLEB_SAVE_SLOT_CORRUPT
} pleb_save_slot_status;

typedef enum pleb_save_screen {
    PLEB_SAVE_SCREEN_SELECT = 0,
    PLEB_SAVE_SCREEN_NAMING,
    PLEB_SAVE_SCREEN_PERSONAL,
    PLEB_SAVE_SCREEN_DELETE_CONFIRM,
    PLEB_SAVE_SCREEN_PLAYING
} pleb_save_screen;

typedef enum pleb_save_action {
    PLEB_SAVE_ACTION_NEW = 0,
    PLEB_SAVE_ACTION_CONTINUE,
    PLEB_SAVE_ACTION_RENAME,
    PLEB_SAVE_ACTION_DELETE
} pleb_save_action;

typedef struct pleb_save_slot_summary {
    pleb_save_slot_status status;
    char party_names[PLEB_PARTY_COUNT][PLEB_PARTY_NAME_BYTES];
    int area;
    int story_stage;
    uint32_t steps;
    bool campaign_complete;
} pleb_save_slot_summary;

typedef struct pleb_save_system {
    kilixstate_store stores[PLEB_SAVE_SLOT_COUNT];
    bool store_ready[PLEB_SAVE_SLOT_COUNT];
    pleb_save_slot_summary slots[PLEB_SAVE_SLOT_COUNT];
    int selected_slot;
    int active_slot;
    pleb_save_screen screen;
    pleb_save_action action;
    int name_member;
    int personal_prompt;
    int keyboard_cursor;
    bool rename_existing;
    bool initialized;
    char status[96];
} pleb_save_system;

typedef struct pleb_save_slot_replay_report {
    uint32_t coverage_mask;
    int controller_actions;
    int creates;
    int loads;
    int saves;
    int renames;
    int deletes;
    int corruptions;
    int migrations;
    int roundtrips;
    int personal_prompts;
    int personal_callbacks;
    int rejected_failures;
    uint32_t hash;
} pleb_save_slot_replay_report;

bool game_save_system_init(pleb_save_system *system,
                           const char *base_directory);
void game_save_system_close(pleb_save_system *system);
bool game_save_system_refresh(pleb_save_system *system);
void game_save_system_open(pleb_save_system *system);
bool game_save_system_is_playing(const pleb_save_system *system);
game_event game_save_system_apply_control(pleb_save_system *system,
                                          game_state *game,
                                          pleb_control control);
game_event game_save_system_save_active(pleb_save_system *system,
                                        const game_state *game);
game_event game_save_system_save_and_open(pleb_save_system *system,
                                          const game_state *game);
game_event game_save_system_load_active(pleb_save_system *system,
                                        game_state *game);
const char *game_save_system_action_label(const pleb_save_system *system);
const char *game_save_keyboard_label(int index);

bool game_save_slot_replay_test(const char *base_directory,
                                pleb_save_slot_replay_report *report,
                                char *error, size_t error_size);

bool game_render_save_system(ki_td_soft_renderer *renderer,
                             const pleb_save_system *system,
                             const game_state *game,
                             const game_graphics *graphics);
bool game_render_save_system_with_input(
    ki_td_soft_renderer *renderer,
    const pleb_save_system *system,
    const game_state *game,
    const game_graphics *graphics,
    const struct pleb_input_system *input);

#endif
