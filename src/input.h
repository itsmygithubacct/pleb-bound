#ifndef PLEB_BOUND_INPUT_H
#define PLEB_BOUND_INPUT_H

#include "accessibility.h"

#include "kitty_keyboard.h"

#define PLEB_INPUT_KEYBOARD_BINDINGS 2
#define PLEB_INPUT_EVENT_QUEUE_CAPACITY 32
#define PLEB_INPUT_CONTROLLER_NAME_BYTES 64
#define PLEB_INPUT_STATUS_BYTES 96
#define PLEB_INPUT_SYSTEM_MENU_COUNT 7
#define PLEB_INPUT_ACCESS_MENU_COUNT \
    (PLEB_ACCESSIBILITY_OPTION_COUNT + 2)
/* Every accessibility row fits on the page at the default UI size. */
#define PLEB_INPUT_ACCESS_VISIBLE_ROWS PLEB_INPUT_ACCESS_MENU_COUNT
#define PLEB_INPUT_REPEAT_DELAY 12u
#define PLEB_INPUT_REPEAT_INTERVAL 4u
#define PLEB_INPUT_EXPECTED_REPLAY_CRC UINT32_C(0x31805a5b)
#define PLEB_INPUT_CONTROLLER_NONE UINT16_MAX
#define PLEB_INPUT_CONTROLLER_LEFT UINT16_C(64)
#define PLEB_INPUT_CONTROLLER_RIGHT UINT16_C(65)
#define PLEB_INPUT_CONTROLLER_UP UINT16_C(66)
#define PLEB_INPUT_CONTROLLER_DOWN UINT16_C(67)
#define PLEB_INPUT_CONTROLLER_CODE_COUNT 68

typedef enum pleb_input_device {
    PLEB_INPUT_KEYBOARD = 0,
    PLEB_INPUT_CONTROLLER,
    PLEB_INPUT_DEVICE_COUNT
} pleb_input_device;

typedef enum pleb_input_phase {
    PLEB_INPUT_PRESS = 0,
    PLEB_INPUT_REPEAT,
    PLEB_INPUT_RELEASE
} pleb_input_phase;

typedef enum pleb_input_action {
    PLEB_INPUT_LEFT = 0,
    PLEB_INPUT_RIGHT,
    PLEB_INPUT_UP,
    PLEB_INPUT_DOWN,
    PLEB_INPUT_CONFIRM,
    PLEB_INPUT_CANCEL,
    PLEB_INPUT_INVENTORY,
    PLEB_INPUT_USE,
    PLEB_INPUT_GIVE,
    PLEB_INPUT_DROP,
    PLEB_INPUT_HELP,
    PLEB_INPUT_ROLE,
    PLEB_INPUT_CHECK,
    PLEB_INPUT_POWER,
    PLEB_INPUT_STATUS,
    PLEB_INPUT_PSI,
    PLEB_INPUT_ITEM,
    PLEB_INPUT_TALK,
    PLEB_INPUT_GUARD,
    PLEB_INPUT_AUTO,
    PLEB_INPUT_MOVEMENT,
    PLEB_INPUT_TRAVEL,
    PLEB_INPUT_ENCOUNTER,
    PLEB_INPUT_SYSTEM,
    PLEB_INPUT_SAVE,
    PLEB_INPUT_LOAD,
    PLEB_INPUT_ACCESS_MOTION,
    PLEB_INPUT_ACCESS_CONTRAST,
    PLEB_INPUT_ACCESS_TIMING,
    PLEB_INPUT_QUIT,
    PLEB_INPUT_ACTION_COUNT
} pleb_input_action;

#define PLEB_INPUT_REMAPPABLE_COUNT ((int)PLEB_INPUT_SYSTEM)

typedef enum pleb_input_overlay_page {
    PLEB_INPUT_OVERLAY_CLOSED = 0,
    PLEB_INPUT_OVERLAY_SYSTEM,
    PLEB_INPUT_OVERLAY_BINDINGS,
    PLEB_INPUT_OVERLAY_ACCESSIBILITY
} pleb_input_overlay_page;

typedef enum pleb_input_route_kind {
    PLEB_INPUT_ROUTE_NONE = 0,
    PLEB_INPUT_ROUTE_GAME,
    PLEB_INPUT_ROUTE_SAVE,
    PLEB_INPUT_ROUTE_LOAD,
    PLEB_INPUT_ROUTE_ACCESS_APPLY,
    PLEB_INPUT_ROUTE_QUIT
} pleb_input_route_kind;

typedef struct pleb_input_binding {
    uint32_t keyboard[PLEB_INPUT_KEYBOARD_BINDINGS];
    uint16_t controller;
} pleb_input_binding;

typedef struct pleb_input_event {
    pleb_input_action action;
    pleb_input_device device;
    pleb_input_phase phase;
} pleb_input_event;

typedef struct pleb_input_route {
    pleb_input_route_kind kind;
    pleb_input_action action;
} pleb_input_route;

typedef struct pleb_input_system {
    pleb_input_binding bindings[PLEB_INPUT_ACTION_COUNT];
    pleb_input_event queue[PLEB_INPUT_EVENT_QUEUE_CAPACITY];
    kilixstate_store settings_store;
    pleb_accessibility accessibility;
    pleb_input_device active_device;
    pleb_input_overlay_page overlay_page;
    size_t queue_head;
    size_t queue_count;
    int system_cursor;
    int binding_cursor;
    int binding_column;
    int binding_scroll;
    int accessibility_cursor;
    int accessibility_scroll;
    int controller_fd;
    int controller_scan_ticks;
    uint32_t controller_buttons;
    int8_t controller_axis_directions[8];
    bool held_directions[4];
    uint16_t repeat_ticks[4];
    uint8_t field_order[PLEB_INPUT_DEVICE_COUNT * 4];
    bool field_keyboard_down[4][PLEB_INPUT_KEYBOARD_BINDINGS];
    bool field_tap_pending;
    uint32_t field_wait_ticks;
    pleb_input_event field_tap;
    bool capture;
    bool controller_connected;
    bool settings_ready;
    bool live_controller;
    bool debug_overlay;
    bool overlay_direct;
    char controller_name[PLEB_INPUT_CONTROLLER_NAME_BYTES];
    char status[PLEB_INPUT_STATUS_BYTES];
} pleb_input_system;

typedef struct pleb_input_replay_report {
    uint32_t action_mask;
    uint32_t device_mask;
    uint32_t context_mask;
    uint32_t repeat_mask;
    uint32_t prompt_mask;
    uint32_t hotplug_mask;
    uint32_t remap_mask;
    uint32_t timing_mask;
    uint32_t hash;
    int translations;
    int routed_actions;
    int repeat_events;
    int prompt_samples;
    int persistence_roundtrips;
    int timing_samples;
    int inventory_keyboard_steps;
    int inventory_controller_steps;
    int inventory_loadouts;
} pleb_input_replay_report;

/* Resets bindings only. Initialize the rest of the input state separately. */
void pleb_input_set_defaults(pleb_input_system *input);
bool pleb_input_init(pleb_input_system *input, const char *base_directory,
                     bool live_controller);
void pleb_input_close(pleb_input_system *input);
bool pleb_input_save_settings(pleb_input_system *input);

bool pleb_input_keyboard_event(pleb_input_system *input,
                               const kittykb_event *event,
                               game_mode mode, bool frontend,
                               pleb_input_event *translated);
void pleb_input_controller_physical(pleb_input_system *input,
                                    uint16_t code, bool pressed,
                                    game_mode mode, bool frontend);
void pleb_input_poll_controller(pleb_input_system *input,
                                game_mode mode, bool frontend);
void pleb_input_step_repeats(pleb_input_system *input);
bool pleb_input_field_step(pleb_input_system *input, const game_state *game,
                           bool frontend, pleb_input_event *event);
void pleb_input_release_all(pleb_input_system *input);
bool pleb_input_next_event(pleb_input_system *input,
                           pleb_input_event *event);
void pleb_input_set_controller_connected(pleb_input_system *input,
                                         bool connected,
                                         const char *name);

bool pleb_input_route_event(pleb_input_system *input,
                            const pleb_input_event *event,
                            pleb_input_route *route);
game_event pleb_input_apply_game_action(game_state *game,
                                        pleb_input_action action);

bool pleb_input_action_allows_repeat(pleb_input_action action);
bool pleb_input_action_is_active(pleb_input_action action,
                                 game_mode mode, bool frontend,
                                 bool overlay_open);
const char *pleb_input_action_name(pleb_input_action action);
const char *pleb_input_system_menu_name(int index);
void pleb_input_binding_label(const pleb_input_system *input,
                              pleb_input_action action,
                              int column, char *label,
                              size_t label_size);
void pleb_input_play_key_label(const pleb_input_system *input,
                               pleb_input_action action,
                               char *label, size_t label_size);
void pleb_input_prompt(const pleb_input_system *input,
                       game_mode mode, bool frontend,
                       char *prompt, size_t prompt_size);

bool pleb_input_replay_test(const char *base_directory,
                            pleb_input_replay_report *report,
                            char *error, size_t error_size);

#endif
