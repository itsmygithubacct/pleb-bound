#include "input.h"
#include "content.h"

#include "kitty_terminal_session.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifdef __linux__
#include <linux/joystick.h>
#include <sys/ioctl.h>
#endif

#define INPUT_SETTINGS_VERSION UINT32_C(1)
#define INPUT_SETTINGS_HEADER_BYTES 12u
#define INPUT_SETTINGS_BINDING_BYTES 12u
#define INPUT_SETTINGS_BYTES \
    (INPUT_SETTINGS_HEADER_BYTES + \
     (size_t)PLEB_INPUT_ACTION_COUNT * INPUT_SETTINGS_BINDING_BYTES)
#define INPUT_BINDING_VISIBLE_ROWS 12
#define INPUT_ACCESS_VISIBLE_ROWS PLEB_INPUT_ACCESS_VISIBLE_ROWS
#define INPUT_CONTROLLER_SCAN_INTERVAL 30
#define INPUT_CONTROLLER_AXIS_COUNT 8
#define INPUT_CONTROLLER_AXIS_THRESHOLD 16000

enum input_system_menu_entry {
    INPUT_MENU_RESUME = 0,
    INPUT_MENU_SAVE,
    INPUT_MENU_LOAD,
    INPUT_MENU_CONTROLS,
    INPUT_MENU_ACCESSIBILITY,
    INPUT_MENU_DEFAULTS,
    INPUT_MENU_QUIT
};

#define INPUT_ACCESS_DEFAULTS PLEB_ACCESSIBILITY_OPTION_COUNT
#define INPUT_ACCESS_BACK (PLEB_ACCESSIBILITY_OPTION_COUNT + 1)

static const char *const INPUT_ACTION_NAMES[PLEB_INPUT_ACTION_COUNT] = {
    "Move left",
    "Move right",
    "Move up",
    "Move down",
    "Confirm / Bash",
    "Cancel / Run",
    "Goods",
    "Use",
    "Give",
    "Drop",
    "Help",
    "Role command",
    "Check",
    "Field power",
    "Party status",
    "Battle PSI",
    "Battle item",
    "Battle talk",
    "Guard",
    "Auto battle",
    "Movement mode",
    "Destination travel",
    "Start encounter",
    "System menu",
    "Quick save",
    "Quick load",
    "Reduced motion",
    "High contrast",
    "Timing assist",
    "Quit"
};

static const char *const INPUT_SYSTEM_MENU_NAMES[
    PLEB_INPUT_SYSTEM_MENU_COUNT] = {
    "Resume",
    "Save active slot",
    "Load active slot",
    "Remap controls",
    "Accessibility",
    "Restore control defaults",
    "Quit game"
};

static void input_status(pleb_input_system *input, const char *text)
{
    if (!input) return;
    (void)snprintf(
        input->status, sizeof input->status, "%s", text ? text : "");
}

static void set_binding(pleb_input_system *input,
                        pleb_input_action action,
                        uint32_t first, uint32_t second,
                        uint16_t controller)
{
    if (!input || action < PLEB_INPUT_LEFT ||
        action >= PLEB_INPUT_ACTION_COUNT)
        return;
    input->bindings[action].keyboard[0] = first;
    input->bindings[action].keyboard[1] = second;
    input->bindings[action].controller = controller;
}

void pleb_input_set_defaults(pleb_input_system *input)
{
    if (!input) return;
    (void)memset(input->bindings, 0, sizeof input->bindings);
    set_binding(input, PLEB_INPUT_LEFT,
                KITTYKB_KEY_LEFT, 'a', PLEB_INPUT_CONTROLLER_LEFT);
    set_binding(input, PLEB_INPUT_RIGHT,
                KITTYKB_KEY_RIGHT, 'd', PLEB_INPUT_CONTROLLER_RIGHT);
    set_binding(input, PLEB_INPUT_UP,
                KITTYKB_KEY_UP, 'w', PLEB_INPUT_CONTROLLER_UP);
    set_binding(input, PLEB_INPUT_DOWN,
                KITTYKB_KEY_DOWN, 's', PLEB_INPUT_CONTROLLER_DOWN);
    set_binding(input, PLEB_INPUT_CONFIRM,
                KITTYKB_KEY_ENTER, ' ', UINT16_C(0));
    set_binding(input, PLEB_INPUT_CANCEL,
                KITTYKB_KEY_ESCAPE, KITTYKB_KEY_BACKSPACE, UINT16_C(1));
    set_binding(input, PLEB_INPUT_INVENTORY,
                'i', KITTYKB_KEY_TAB, UINT16_C(2));
    set_binding(input, PLEB_INPUT_USE, '1', 'u', UINT16_C(15));
    set_binding(input, PLEB_INPUT_GIVE, '2', 'v', UINT16_C(2));
    set_binding(input, PLEB_INPUT_DROP, '3', 'z', UINT16_C(3));
    set_binding(input, PLEB_INPUT_HELP, '4', 'h', UINT16_C(5));
    set_binding(input, PLEB_INPUT_ROLE, 'r', 'l', UINT16_C(4));
    set_binding(input, PLEB_INPUT_CHECK, 'c', 'k', UINT16_C(6));
    set_binding(input, PLEB_INPUT_POWER, 'p', 'e', UINT16_C(5));
    set_binding(input, PLEB_INPUT_STATUS, 'f', 'o', UINT16_C(9));
    set_binding(input, PLEB_INPUT_PSI, '2', 'p', UINT16_C(2));
    set_binding(input, PLEB_INPUT_ITEM, '3', 'i', UINT16_C(3));
    set_binding(input, PLEB_INPUT_TALK, '4', 't', UINT16_C(10));
    set_binding(input, PLEB_INPUT_GUARD, 'g', 'v', UINT16_C(5));
    set_binding(input, PLEB_INPUT_AUTO, 'x', 'z', UINT16_C(6));
    set_binding(input, PLEB_INPUT_MOVEMENT,
                'm', KITTYKB_KEY_KP_0, UINT16_C(3));
    set_binding(input, PLEB_INPUT_TRAVEL,
                't', KITTYKB_KEY_HOME, UINT16_C(10));
    set_binding(input, PLEB_INPUT_ENCOUNTER,
                'b', KITTYKB_KEY_END, UINT16_C(8));
    set_binding(input, PLEB_INPUT_SYSTEM,
                KITTYKB_KEY_F1, KITTYKB_KEY_MENU, UINT16_C(7));
    set_binding(input, PLEB_INPUT_SAVE,
                KITTYKB_KEY_F5, 0u, PLEB_INPUT_CONTROLLER_NONE);
    set_binding(input, PLEB_INPUT_LOAD,
                KITTYKB_KEY_F9, 0u, PLEB_INPUT_CONTROLLER_NONE);
    set_binding(input, PLEB_INPUT_ACCESS_MOTION,
                KITTYKB_KEY_F2, 0u, PLEB_INPUT_CONTROLLER_NONE);
    set_binding(input, PLEB_INPUT_ACCESS_CONTRAST,
                KITTYKB_KEY_F3, 0u, PLEB_INPUT_CONTROLLER_NONE);
    set_binding(input, PLEB_INPUT_ACCESS_TIMING,
                KITTYKB_KEY_F4, 0u, PLEB_INPUT_CONTROLLER_NONE);
    set_binding(input, PLEB_INPUT_QUIT,
                'q', 0u, PLEB_INPUT_CONTROLLER_NONE);
}

static void put_u16(uint8_t *bytes, size_t offset, uint16_t value)
{
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *bytes, size_t offset, uint32_t value)
{
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8);
    bytes[offset + 2u] = (uint8_t)(value >> 16);
    bytes[offset + 3u] = (uint8_t)(value >> 24);
}

static uint16_t get_u16(const uint8_t *bytes, size_t offset)
{
    return (uint16_t)(
        (uint16_t)bytes[offset] |
        (uint16_t)((uint16_t)bytes[offset + 1u] << 8));
}

static uint32_t get_u32(const uint8_t *bytes, size_t offset)
{
    return (uint32_t)bytes[offset] |
           (uint32_t)bytes[offset + 1u] << 8 |
           (uint32_t)bytes[offset + 2u] << 16 |
           (uint32_t)bytes[offset + 3u] << 24;
}

bool pleb_input_action_allows_repeat(pleb_input_action action)
{
    return action == PLEB_INPUT_LEFT ||
           action == PLEB_INPUT_RIGHT ||
           action == PLEB_INPUT_UP ||
           action == PLEB_INPUT_DOWN;
}

bool pleb_input_action_is_active(pleb_input_action action,
                                 game_mode mode, bool frontend,
                                 bool overlay_open)
{
    if (action < PLEB_INPUT_LEFT ||
        action >= PLEB_INPUT_ACTION_COUNT)
        return false;
    if (overlay_open)
        return pleb_input_action_allows_repeat(action) ||
               action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_SYSTEM;
    if (action >= PLEB_INPUT_SYSTEM) return true;
    if (frontend)
        return pleb_input_action_allows_repeat(action) ||
               action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL;
    if (pleb_input_action_allows_repeat(action)) return true;
    switch (mode) {
    case GAME_MODE_WORLD:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_INVENTORY ||
               action == PLEB_INPUT_CHECK ||
               action == PLEB_INPUT_POWER ||
               action == PLEB_INPUT_STATUS ||
               action == PLEB_INPUT_MOVEMENT ||
               action == PLEB_INPUT_TRAVEL ||
               action == PLEB_INPUT_ENCOUNTER ||
               action == PLEB_INPUT_USE;
    case GAME_MODE_ENCOUNTER:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_PSI ||
               action == PLEB_INPUT_ITEM ||
               action == PLEB_INPUT_TALK ||
               action == PLEB_INPUT_ROLE ||
               action == PLEB_INPUT_GUARD ||
               action == PLEB_INPUT_AUTO ||
               action == PLEB_INPUT_USE;
    case GAME_MODE_INVENTORY:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_USE ||
               action == PLEB_INPUT_GIVE ||
               action == PLEB_INPUT_DROP ||
               action == PLEB_INPUT_HELP ||
               action == PLEB_INPUT_ROLE ||
               action == PLEB_INPUT_CHECK ||
               action == PLEB_INPUT_STATUS;
    case GAME_MODE_SERVICE:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_USE ||
               action == PLEB_INPUT_GIVE ||
               action == PLEB_INPUT_DROP ||
               action == PLEB_INPUT_HELP;
    case GAME_MODE_FORMATION:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_STATUS;
    case GAME_MODE_TRAVEL:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_TRAVEL;
    case GAME_MODE_POWER:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_POWER;
    case GAME_MODE_ROLE:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL ||
               action == PLEB_INPUT_ROLE;
    case GAME_MODE_DIALOGUE:
    case GAME_MODE_COMPLETE:
    case GAME_MODE_CAMPAIGN:
    case GAME_MODE_CINEMATIC:
        return action == PLEB_INPUT_CONFIRM ||
               action == PLEB_INPUT_CANCEL;
    }
    return false;
}

static bool actions_overlap(pleb_input_action first,
                            pleb_input_action second)
{
    int mode;
    if (first == second) return true;
    if (pleb_input_action_is_active(
            first, GAME_MODE_WORLD, true, false) &&
        pleb_input_action_is_active(
            second, GAME_MODE_WORLD, true, false))
        return true;
    if (pleb_input_action_is_active(
            first, GAME_MODE_WORLD, false, true) &&
        pleb_input_action_is_active(
            second, GAME_MODE_WORLD, false, true))
        return true;
    for (mode = GAME_MODE_WORLD; mode <= GAME_MODE_CINEMATIC; ++mode)
        if (pleb_input_action_is_active(
                first, (game_mode)mode, false, false) &&
            pleb_input_action_is_active(
                second, (game_mode)mode, false, false))
            return true;
    return false;
}

static bool valid_key(uint32_t key)
{
    return key == 0u ||
           (key <= UINT32_C(0x10ffff) &&
            !(key >= UINT32_C(0xd800) &&
              key <= UINT32_C(0xdfff)));
}

static bool bindings_valid(const pleb_input_binding *bindings)
{
    int first;
    int second;
    if (!bindings) return false;
    for (first = 0; first < PLEB_INPUT_ACTION_COUNT; ++first) {
        const pleb_input_binding *binding = &bindings[first];
        if (!valid_key(binding->keyboard[0]) ||
            !valid_key(binding->keyboard[1]) ||
            (binding->controller != PLEB_INPUT_CONTROLLER_NONE &&
             binding->controller >= PLEB_INPUT_CONTROLLER_CODE_COUNT))
            return false;
        if (first < PLEB_INPUT_REMAPPABLE_COUNT &&
            (binding->keyboard[0] == 0u ||
             binding->controller == PLEB_INPUT_CONTROLLER_NONE))
            return false;
        if (binding->keyboard[0] != 0u &&
            binding->keyboard[0] == binding->keyboard[1])
            return false;
    }
    for (first = 0; first < PLEB_INPUT_ACTION_COUNT; ++first) {
        for (second = first + 1;
             second < PLEB_INPUT_ACTION_COUNT; ++second) {
            int first_slot;
            int second_slot;
            if (!actions_overlap(
                    (pleb_input_action)first,
                    (pleb_input_action)second))
                continue;
            for (first_slot = 0;
                 first_slot < PLEB_INPUT_KEYBOARD_BINDINGS;
                 ++first_slot) {
                uint32_t key =
                    bindings[first].keyboard[first_slot];
                if (key == 0u) continue;
                for (second_slot = 0;
                     second_slot < PLEB_INPUT_KEYBOARD_BINDINGS;
                     ++second_slot)
                    if (key ==
                        bindings[second].keyboard[second_slot])
                        return false;
            }
            if (bindings[first].controller !=
                    PLEB_INPUT_CONTROLLER_NONE &&
                bindings[first].controller ==
                    bindings[second].controller)
                return false;
        }
    }
    return true;
}

static bool decode_settings(pleb_input_binding *bindings,
                            const uint8_t *payload, size_t size)
{
    int action;
    if (!bindings || !payload || size != INPUT_SETTINGS_BYTES ||
        memcmp(payload, "PBIN", 4u) != 0 ||
        get_u32(payload, 4u) != INPUT_SETTINGS_VERSION ||
        get_u32(payload, 8u) !=
            (uint32_t)PLEB_INPUT_ACTION_COUNT)
        return false;
    for (action = 0; action < PLEB_INPUT_ACTION_COUNT; ++action) {
        size_t offset =
            INPUT_SETTINGS_HEADER_BYTES +
            (size_t)action * INPUT_SETTINGS_BINDING_BYTES;
        bindings[action].keyboard[0] = get_u32(payload, offset);
        bindings[action].keyboard[1] =
            get_u32(payload, offset + 4u);
        bindings[action].controller =
            get_u16(payload, offset + 8u);
        if (get_u16(payload, offset + 10u) != 0u)
            return false;
    }
    return bindings_valid(bindings);
}

bool pleb_input_save_settings(pleb_input_system *input)
{
    uint8_t payload[INPUT_SETTINGS_BYTES];
    int action;
    if (!input || !input->settings_ready ||
        !bindings_valid(input->bindings))
        return false;
    (void)memset(payload, 0, sizeof payload);
    (void)memcpy(payload, "PBIN", 4u);
    put_u32(payload, 4u, INPUT_SETTINGS_VERSION);
    put_u32(
        payload, 8u, (uint32_t)PLEB_INPUT_ACTION_COUNT);
    for (action = 0; action < PLEB_INPUT_ACTION_COUNT; ++action) {
        size_t offset =
            INPUT_SETTINGS_HEADER_BYTES +
            (size_t)action * INPUT_SETTINGS_BINDING_BYTES;
        put_u32(
            payload, offset,
            input->bindings[action].keyboard[0]);
        put_u32(
            payload, offset + 4u,
            input->bindings[action].keyboard[1]);
        put_u16(
            payload, offset + 8u,
            input->bindings[action].controller);
    }
    return kilixstate_save(
        &input->settings_store, payload, sizeof payload) ==
        KILIXSTATE_OK;
}

bool pleb_input_init(pleb_input_system *input, const char *base_directory,
                     bool live_controller)
{
    kilixstate_options options;
    uint8_t payload[INPUT_SETTINGS_BYTES];
    pleb_input_binding restored[PLEB_INPUT_ACTION_COUNT];
    size_t payload_size = 0u;
    kilixstate_result result;
    bool accessibility_ready;
    if (!input) return false;
    (void)memset(input, 0, sizeof *input);
    input->controller_fd = -1;
    input->active_device = PLEB_INPUT_KEYBOARD;
    input->live_controller = live_controller;
    pleb_input_set_defaults(input);
    accessibility_ready = pleb_accessibility_init(
        &input->accessibility, base_directory);
    if (!accessibility_ready)
        pleb_accessibility_set_defaults(
            &input->accessibility.settings);
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "input-settings.save";
    options.base_directory = base_directory;
    options.max_payload = INPUT_SETTINGS_BYTES;
    if (kilixstate_store_init(
            &input->settings_store, &options) != KILIXSTATE_OK) {
        input_status(
            input,
            "Control settings are temporary for this session.");
        return false;
    }
    input->settings_ready = true;
    result = kilixstate_load(
        &input->settings_store, payload, sizeof payload,
        &payload_size);
    if (result == KILIXSTATE_OK &&
        decode_settings(restored, payload, payload_size)) {
        (void)memcpy(
            input->bindings, restored, sizeof restored);
        input_status(input, "Control settings loaded.");
    } else if (result == KILIXSTATE_NOT_FOUND) {
        input_status(input, "Default controls ready.");
        (void)pleb_input_save_settings(input);
    } else {
        input_status(
            input,
            "Invalid control settings replaced with defaults.");
        (void)pleb_input_save_settings(input);
    }
    return accessibility_ready;
}

void pleb_input_close(pleb_input_system *input)
{
    if (!input) return;
    if (input->controller_fd >= 0)
        (void)close(input->controller_fd);
    input->controller_fd = -1;
    if (input->settings_ready)
        kilixstate_store_close(&input->settings_store);
    pleb_accessibility_close(&input->accessibility);
    input->settings_ready = false;
    input->controller_connected = false;
}

static bool queue_event(pleb_input_system *input,
                        pleb_input_action action,
                        pleb_input_device device,
                        pleb_input_phase phase)
{
    size_t tail;
    if (!input || input->queue_count >=
        PLEB_INPUT_EVENT_QUEUE_CAPACITY)
        return false;
    tail = (input->queue_head + input->queue_count) %
           PLEB_INPUT_EVENT_QUEUE_CAPACITY;
    input->queue[tail].action = action;
    input->queue[tail].device = device;
    input->queue[tail].phase = phase;
    input->queue_count++;
    return true;
}

bool pleb_input_next_event(pleb_input_system *input,
                           pleb_input_event *event)
{
    if (!input || !event || input->queue_count == 0u)
        return false;
    *event = input->queue[input->queue_head];
    input->queue_head =
        (input->queue_head + 1u) %
        PLEB_INPUT_EVENT_QUEUE_CAPACITY;
    input->queue_count--;
    return true;
}

static uint32_t folded_key(uint32_t key)
{
    if (key >= 'A' && key <= 'Z')
        return key - 'A' + 'a';
    return key;
}

static bool keyboard_binding_matches(const kittykb_event *event,
                                     uint32_t binding)
{
    if (!event || binding == 0u) return false;
    binding = folded_key(binding);
    return folded_key(event->key) == binding ||
           folded_key(event->shifted_key) == binding ||
           folded_key(event->base_layout_key) == binding;
}

static bool escape_opens_system(game_mode mode)
{
    return mode == GAME_MODE_WORLD || mode == GAME_MODE_ENCOUNTER ||
           mode == GAME_MODE_DIALOGUE || mode == GAME_MODE_CAMPAIGN ||
           mode == GAME_MODE_CINEMATIC;
}

static pleb_input_action resolve_keyboard(
    const pleb_input_system *input, const kittykb_event *event,
    game_mode mode, bool frontend)
{
    int action;
    int slot;
    bool overlay_open =
        input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED;
    if (event->key == KITTYKB_KEY_ESCAPE)
        return !frontend && !overlay_open && escape_opens_system(mode) ?
            PLEB_INPUT_SYSTEM : PLEB_INPUT_CANCEL;
    for (action = 0; action < PLEB_INPUT_ACTION_COUNT; ++action) {
        if (!pleb_input_action_is_active(
                (pleb_input_action)action, mode, frontend,
                overlay_open))
            continue;
        for (slot = 0; slot < PLEB_INPUT_KEYBOARD_BINDINGS; ++slot)
            if (keyboard_binding_matches(
                    event, input->bindings[action].keyboard[slot]))
                return (pleb_input_action)action;
    }
    return PLEB_INPUT_ACTION_COUNT;
}

static pleb_input_action resolve_controller(
    const pleb_input_system *input, uint16_t code,
    game_mode mode, bool frontend)
{
    int action;
    bool overlay_open =
        input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED;
    for (action = 0; action < PLEB_INPUT_ACTION_COUNT; ++action)
        if (pleb_input_action_is_active(
                (pleb_input_action)action, mode, frontend,
                overlay_open) &&
            input->bindings[action].controller == code)
            return (pleb_input_action)action;
    return PLEB_INPUT_ACTION_COUNT;
}

static void keep_binding_visible(pleb_input_system *input)
{
    if (!input) return;
    if (input->binding_cursor < input->binding_scroll)
        input->binding_scroll = input->binding_cursor;
    if (input->binding_cursor >=
        input->binding_scroll + INPUT_BINDING_VISIBLE_ROWS)
        input->binding_scroll =
            input->binding_cursor -
            INPUT_BINDING_VISIBLE_ROWS + 1;
}

static bool set_remapped_binding(pleb_input_system *input,
                                 int action, int column,
                                 uint32_t value)
{
    pleb_input_binding before[PLEB_INPUT_ACTION_COUNT];
    int other;
    int slot;
    uint32_t old;
    if (!input || action < 0 ||
        action >= PLEB_INPUT_REMAPPABLE_COUNT ||
        column < 0 || column > 2)
        return false;
    (void)memcpy(before, input->bindings, sizeof before);
    if (column < PLEB_INPUT_KEYBOARD_BINDINGS) {
        old = input->bindings[action].keyboard[column];
        if (!valid_key(value) || value == 0u) return false;
        for (other = 0; other < PLEB_INPUT_ACTION_COUNT; ++other) {
            if (other == action ||
                !actions_overlap(
                    (pleb_input_action)action,
                    (pleb_input_action)other))
                continue;
            for (slot = 0;
                 slot < PLEB_INPUT_KEYBOARD_BINDINGS; ++slot)
                if (input->bindings[other].keyboard[slot] == value) {
                    /* Do not swap the fixed menu key onto a movement or action binding. */
                    if (old == KITTYKB_KEY_ESCAPE) return false;
                    input->bindings[other].keyboard[slot] = old;
                }
        }
        input->bindings[action].keyboard[column] = value;
    } else {
        uint16_t controller = (uint16_t)value;
        old = input->bindings[action].controller;
        if (controller >= PLEB_INPUT_CONTROLLER_CODE_COUNT)
            return false;
        for (other = 0; other < PLEB_INPUT_ACTION_COUNT; ++other)
            if (other != action &&
                actions_overlap(
                    (pleb_input_action)action,
                    (pleb_input_action)other) &&
                input->bindings[other].controller == controller)
                input->bindings[other].controller = (uint16_t)old;
        input->bindings[action].controller = controller;
    }
    if (!bindings_valid(input->bindings)) {
        (void)memcpy(input->bindings, before, sizeof before);
        return false;
    }
    if (input->settings_ready &&
        !pleb_input_save_settings(input)) {
        (void)memcpy(input->bindings, before, sizeof before);
        return false;
    }
    return true;
}

static void reset_selected_binding(pleb_input_system *input)
{
    pleb_input_system defaults;
    uint32_t value;
    if (!input || input->binding_cursor < 0 ||
        input->binding_cursor >= PLEB_INPUT_REMAPPABLE_COUNT)
        return;
    (void)memset(&defaults, 0, sizeof defaults);
    pleb_input_set_defaults(&defaults);
    value = input->binding_column < PLEB_INPUT_KEYBOARD_BINDINGS ?
        defaults.bindings[input->binding_cursor].keyboard[
            input->binding_column] :
        defaults.bindings[input->binding_cursor].controller;
    if (set_remapped_binding(
            input, input->binding_cursor,
            input->binding_column, value))
        input_status(input, "Selected binding restored.");
    else
        input_status(input, "That binding could not be restored.");
}

static void field_direction(pleb_input_system *input, int direction,
                             pleb_input_device device, bool pressed,
                             bool released, bool active)
{
    int slot = (int)device * 4 + direction;
    uint8_t old = input->field_order[slot];
    if (released || (pressed && active)) {
        for (int i = 0; i < PLEB_INPUT_DEVICE_COUNT * 4; ++i)
            if (old > 0u && input->field_order[i] > old)
                input->field_order[i]--;
        input->field_order[slot] = 0u;
    }
    if (pressed && active) {
        input->field_wait_ticks = 0u;
        uint8_t highest = 0u;
        for (int i = 0; i < PLEB_INPUT_DEVICE_COUNT * 4; ++i)
            if (input->field_order[i] > highest) highest = input->field_order[i];
        input->field_order[slot] = (uint8_t)(highest + 1u);
        input->field_tap = (pleb_input_event){
            (pleb_input_action)direction, device, PLEB_INPUT_PRESS};
        input->field_tap_pending = true;
    }
}

void pleb_input_release_all(pleb_input_system *input)
{
    if (!input) return;
    (void)memset(input->field_order, 0, sizeof input->field_order);
    (void)memset(input->field_keyboard_down, 0, sizeof input->field_keyboard_down);
    (void)memset(input->held_directions, 0, sizeof input->held_directions);
    (void)memset(input->repeat_ticks, 0, sizeof input->repeat_ticks);
    input->field_tap_pending = false;
    input->field_wait_ticks = 0u;
}

bool pleb_input_field_step(pleb_input_system *input, const game_state *game,
                           bool frontend, pleb_input_event *event)
{
    int latest = -1;
    if (!input || !game || !event) return false;
    if (frontend || game->mode != GAME_MODE_WORLD ||
        input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED) {
        (void)memset(input->field_order, 0, sizeof input->field_order);
        input->field_tap_pending = false;
        input->field_wait_ticks = 0u;
        return false;
    }
    if (input->field_wait_ticks > 0u) input->field_wait_ticks--;
    if (input->field_wait_ticks > 0u) return false;
    if (game_field_motion_busy(game)) return false;
    if (input->field_tap_pending) {
        *event = input->field_tap;
        input->field_tap_pending = false;
        input->field_wait_ticks = GAME_FIELD_STRIDE_TICKS;
        return true;
    }
    for (int i = 0; i < PLEB_INPUT_DEVICE_COUNT * 4; ++i)
        if (input->field_order[i] > 0u &&
            (latest < 0 || input->field_order[i] > input->field_order[latest]))
            latest = i;
    if (latest < 0) return false;
    input->field_wait_ticks = GAME_FIELD_STRIDE_TICKS;
    *event = (pleb_input_event){(pleb_input_action)(latest % 4),
        (pleb_input_device)(latest / 4), PLEB_INPUT_REPEAT};
    return true;
}

bool pleb_input_keyboard_event(pleb_input_system *input,
                               const kittykb_event *event,
                               game_mode mode, bool frontend,
                               pleb_input_event *translated)
{
    pleb_input_action action;
    uint32_t captured;
    if (!input || !event || !translated) return false;
    /* Ignore the chord before binding capture or tracking held directions. */
    if (kittyts_is_interrupt(event)) return false;
    if (input->capture) {
        if (event->action != KITTYKB_ACTION_PRESS) return false;
        input->active_device = PLEB_INPUT_KEYBOARD;
        if (event->key == KITTYKB_KEY_ESCAPE) {
            input->capture = false;
            input_status(input, "Binding capture canceled.");
            return false;
        }
        if (input->binding_column >=
            PLEB_INPUT_KEYBOARD_BINDINGS) {
            input_status(input, "Press a controller input, or Esc.");
            return false;
        }
        captured = event->base_layout_key != 0u ?
            event->base_layout_key : event->key;
        if (captured == KITTYKB_KEY_F1 ||
            captured == KITTYKB_KEY_F2 ||
            captured == KITTYKB_KEY_F3 ||
            captured == KITTYKB_KEY_F4 ||
            captured == KITTYKB_KEY_F5 ||
            captured == KITTYKB_KEY_F9 ||
            captured == KITTYKB_KEY_MENU ||
            folded_key(captured) == 'q') {
            input_status(input, "That fixed system shortcut is reserved.");
            return false;
        }
        if (set_remapped_binding(
                input, input->binding_cursor,
                input->binding_column, captured)) {
            input->capture = false;
            input_status(input, "Keyboard binding saved.");
        } else {
            input_status(input, "That keyboard binding is unavailable.");
        }
        return false;
    }
    if (input->overlay_page == PLEB_INPUT_OVERLAY_BINDINGS &&
        event->action == KITTYKB_ACTION_PRESS &&
        event->key == KITTYKB_KEY_DELETE) {
        input->active_device = PLEB_INPUT_KEYBOARD;
        reset_selected_binding(input);
        return false;
    }
    /* Record physical releases even after a menu has changed the context. */
    for (int direction = 0; direction < 4; ++direction)
        for (int binding = 0; binding < PLEB_INPUT_KEYBOARD_BINDINGS; ++binding)
            if (event->key != KITTYKB_KEY_ESCAPE &&
                folded_key(event->key) == input->bindings[direction].keyboard[binding]) {
                if (event->action == KITTYKB_ACTION_PRESS)
                    input->field_keyboard_down[direction][binding] = true;
                else if (event->action == KITTYKB_ACTION_RELEASE)
                    input->field_keyboard_down[direction][binding] = false;
                field_direction(input, direction, PLEB_INPUT_KEYBOARD,
                    event->action == KITTYKB_ACTION_PRESS,
                    event->action == KITTYKB_ACTION_RELEASE &&
                    !input->field_keyboard_down[direction][0] &&
                    !input->field_keyboard_down[direction][1],
                    mode == GAME_MODE_WORLD && !frontend &&
                    input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED);
            }
    if (event->action == KITTYKB_ACTION_RELEASE) return false;
    action = resolve_keyboard(input, event, mode, frontend);
    if (action == PLEB_INPUT_ACTION_COUNT ||
        (event->action == KITTYKB_ACTION_REPEAT &&
         !pleb_input_action_allows_repeat(action)))
        return false;
    input->active_device = PLEB_INPUT_KEYBOARD;
    translated->action = action;
    translated->device = PLEB_INPUT_KEYBOARD;
    translated->phase =
        event->action == KITTYKB_ACTION_REPEAT ?
        PLEB_INPUT_REPEAT : PLEB_INPUT_PRESS;
    return true;
}

void pleb_input_set_controller_connected(pleb_input_system *input,
                                         bool connected,
                                         const char *name)
{
    int direction;
    if (!input) return;
    input->controller_connected = connected;
    if (input->field_tap_pending && input->field_tap.device == PLEB_INPUT_CONTROLLER)
        input->field_tap_pending = false;
    input->controller_buttons = 0u;
    (void)memset(
        input->controller_axis_directions, 0,
        sizeof input->controller_axis_directions);
    for (direction = 0; direction < 4; ++direction) {
        input->held_directions[direction] = false;
        input->repeat_ticks[direction] = 0u;
        field_direction(input, direction, PLEB_INPUT_CONTROLLER, false, true, false);
    }
    if (connected) {
        (void)snprintf(
            input->controller_name, sizeof input->controller_name,
            "%s", name && name[0] != '\0' ? name : "Controller");
        input_status(input, "Controller connected.");
    } else {
        input->controller_name[0] = '\0';
        if (input->active_device == PLEB_INPUT_CONTROLLER)
            input->active_device = PLEB_INPUT_KEYBOARD;
        input_status(input, "Controller disconnected; keyboard active.");
    }
}

static int direction_index(pleb_input_action action)
{
    if (action >= PLEB_INPUT_LEFT &&
        action <= PLEB_INPUT_DOWN)
        return (int)action;
    return -1;
}

void pleb_input_controller_physical(pleb_input_system *input,
                                    uint16_t code, bool pressed,
                                    game_mode mode, bool frontend)
{
    pleb_input_action action;
    int direction;
    int index;
    if (!input || code >= PLEB_INPUT_CONTROLLER_CODE_COUNT)
        return;
    if (input->capture) {
        if (!pressed) return;
        input->active_device = PLEB_INPUT_CONTROLLER;
        if (code == UINT16_C(7)) {
            input->capture = false;
            input_status(input, "Binding capture canceled.");
            return;
        }
        if (input->binding_column != 2) {
            input_status(input, "Press a keyboard key, or Esc.");
            return;
        }
        if (set_remapped_binding(
                input, input->binding_cursor, 2, code)) {
            input->capture = false;
            input_status(input, "Controller binding saved.");
        } else {
            input_status(input, "That controller binding is unavailable.");
        }
        return;
    }
    if (input->overlay_page == PLEB_INPUT_OVERLAY_BINDINGS &&
        pressed && code == UINT16_C(3)) {
        input->active_device = PLEB_INPUT_CONTROLLER;
        reset_selected_binding(input);
        return;
    }
    if (code < 32u) {
        uint32_t bit = UINT32_C(1) << code;
        if (pressed)
            input->controller_buttons |= bit;
        else
            input->controller_buttons &= ~bit;
    }
    if (!pressed) {
        for (index = 0; index < 4; ++index)
            if (input->bindings[index].controller == code) {
                input->held_directions[index] = false;
                input->repeat_ticks[index] = 0u;
                field_direction(input, index, PLEB_INPUT_CONTROLLER,
                                 false, true, false);
            }
        return;
    }
    action = resolve_controller(input, code, mode, frontend);
    if (action == PLEB_INPUT_ACTION_COUNT) return;
    input->active_device = PLEB_INPUT_CONTROLLER;
    (void)queue_event(
        input, action, PLEB_INPUT_CONTROLLER, PLEB_INPUT_PRESS);
    direction = direction_index(action);
    if (direction >= 0) {
        field_direction(input, direction, PLEB_INPUT_CONTROLLER,
                         true, false, mode == GAME_MODE_WORLD && !frontend &&
                         input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED);
        input->held_directions[direction] = true;
        input->repeat_ticks[direction] = PLEB_INPUT_REPEAT_DELAY;
    }
}

void pleb_input_step_repeats(pleb_input_system *input)
{
    int direction;
    if (!input) return;
    for (direction = 0; direction < 4; ++direction) {
        if (!input->held_directions[direction]) continue;
        if (input->repeat_ticks[direction] > 0u)
            input->repeat_ticks[direction]--;
        if (input->repeat_ticks[direction] == 0u) {
            (void)queue_event(
                input, (pleb_input_action)direction,
                PLEB_INPUT_CONTROLLER, PLEB_INPUT_REPEAT);
            input->repeat_ticks[direction] =
                PLEB_INPUT_REPEAT_INTERVAL;
        }
    }
}

static void close_overlay(pleb_input_system *input)
{
    if (!input) return;
    input->overlay_page = PLEB_INPUT_OVERLAY_CLOSED;
    input->capture = false;
    input->overlay_direct = false;
    input_status(input, "System menu closed.");
}

/* Pages opened directly from the title Settings close on Back instead of
 * revealing the in-game system menu behind them. */
static void overlay_back(pleb_input_system *input)
{
    if (input->overlay_direct) {
        close_overlay(input);
        return;
    }
    input->overlay_page = PLEB_INPUT_OVERLAY_SYSTEM;
    input_status(input, "System menu.");
}

static void set_route(pleb_input_route *route,
                      pleb_input_route_kind kind,
                      pleb_input_action action)
{
    if (!route) return;
    route->kind = kind;
    route->action = action;
}

static void keep_accessibility_visible(pleb_input_system *input)
{
    if (!input) return;
    if (input->accessibility_cursor < input->accessibility_scroll)
        input->accessibility_scroll = input->accessibility_cursor;
    if (input->accessibility_cursor >=
        input->accessibility_scroll + INPUT_ACCESS_VISIBLE_ROWS)
        input->accessibility_scroll =
            input->accessibility_cursor -
            INPUT_ACCESS_VISIBLE_ROWS + 1;
}

static pleb_input_action accessibility_option_action(
    pleb_accessibility_option option)
{
    if (option == PLEB_ACCESS_REDUCED_MOTION)
        return PLEB_INPUT_ACCESS_MOTION;
    if (option == PLEB_ACCESS_HIGH_CONTRAST)
        return PLEB_INPUT_ACCESS_CONTRAST;
    if (option == PLEB_ACCESS_TIMING)
        return PLEB_INPUT_ACCESS_TIMING;
    return PLEB_INPUT_SYSTEM;
}

static bool adjust_accessibility(
    pleb_input_system *input, pleb_accessibility_option option,
    int direction, pleb_input_action action,
    pleb_input_route *route)
{
    char value[32];
    char status[PLEB_INPUT_STATUS_BYTES];
    if (!input || !route ||
        !pleb_accessibility_adjust(
            &input->accessibility, option, direction)) {
        input_status(
            input,
            "Accessibility setting could not be saved.");
        return false;
    }
    pleb_accessibility_option_value(
        &input->accessibility.settings, option,
        value, sizeof value);
    (void)snprintf(
        status, sizeof status, "%s: %s",
        pleb_accessibility_option_name(option), value);
    input_status(input, status);
    set_route(route, PLEB_INPUT_ROUTE_ACCESS_APPLY, action);
    return true;
}

bool pleb_input_route_event(pleb_input_system *input,
                            const pleb_input_event *event,
                            pleb_input_route *route)
{
    int direction;
    if (!input || !event || !route) return false;
    set_route(route, PLEB_INPUT_ROUTE_NONE, event->action);
    if (event->phase == PLEB_INPUT_RELEASE) return true;
    if (input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED) {
        if (event->action == PLEB_INPUT_SYSTEM) {
            input->overlay_page = PLEB_INPUT_OVERLAY_SYSTEM;
            input->system_cursor = 0;
            input_status(
                input,
                "System menu: all actions pause while this is open.");
            return true;
        }
        switch (event->action) {
        case PLEB_INPUT_SAVE:
            set_route(
                route, PLEB_INPUT_ROUTE_SAVE, event->action);
            return true;
        case PLEB_INPUT_LOAD:
            set_route(
                route, PLEB_INPUT_ROUTE_LOAD, event->action);
            return true;
        case PLEB_INPUT_ACCESS_MOTION:
            (void)adjust_accessibility(
                input, PLEB_ACCESS_REDUCED_MOTION, 1,
                event->action, route);
            return true;
        case PLEB_INPUT_ACCESS_CONTRAST:
            (void)adjust_accessibility(
                input, PLEB_ACCESS_HIGH_CONTRAST, 1,
                event->action, route);
            return true;
        case PLEB_INPUT_ACCESS_TIMING:
            (void)adjust_accessibility(
                input, PLEB_ACCESS_TIMING, 1,
                event->action, route);
            return true;
        case PLEB_INPUT_QUIT:
            set_route(
                route, PLEB_INPUT_ROUTE_QUIT, event->action);
            return true;
        default:
            set_route(
                route, PLEB_INPUT_ROUTE_GAME, event->action);
            return true;
        }
    }
    if (input->overlay_page == PLEB_INPUT_OVERLAY_SYSTEM) {
        if (event->action == PLEB_INPUT_SYSTEM ||
            event->action == PLEB_INPUT_CANCEL) {
            close_overlay(input);
            return true;
        }
        direction =
            event->action == PLEB_INPUT_UP ? -1 :
            event->action == PLEB_INPUT_DOWN ? 1 : 0;
        if (direction != 0) {
            input->system_cursor =
                (input->system_cursor + direction +
                 PLEB_INPUT_SYSTEM_MENU_COUNT) %
                PLEB_INPUT_SYSTEM_MENU_COUNT;
            return true;
        }
        if (event->action != PLEB_INPUT_CONFIRM ||
            event->phase != PLEB_INPUT_PRESS)
            return true;
        switch (input->system_cursor) {
        case INPUT_MENU_RESUME:
            close_overlay(input);
            break;
        case INPUT_MENU_SAVE:
            close_overlay(input);
            set_route(
                route, PLEB_INPUT_ROUTE_SAVE,
                PLEB_INPUT_SAVE);
            break;
        case INPUT_MENU_LOAD:
            close_overlay(input);
            set_route(
                route, PLEB_INPUT_ROUTE_LOAD,
                PLEB_INPUT_LOAD);
            break;
        case INPUT_MENU_CONTROLS:
            input->overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
            input->binding_cursor = 0;
            input->binding_column =
                input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0;
            input->binding_scroll = 0;
            input_status(
                input,
                "Choose a binding; Confirm captures, Delete/Y restores.");
            break;
        case INPUT_MENU_ACCESSIBILITY:
            input->overlay_page =
                PLEB_INPUT_OVERLAY_ACCESSIBILITY;
            input->accessibility_cursor = 0;
            input->accessibility_scroll = 0;
            input_status(
                input,
                "Choose a setting; Left/Right changes it immediately.");
            break;
        case INPUT_MENU_DEFAULTS:
            pleb_input_set_defaults(input);
            if (!input->settings_ready ||
                pleb_input_save_settings(input))
                input_status(input, "Default controls restored.");
            else
                input_status(input, "Default controls could not be saved.");
            break;
        case INPUT_MENU_QUIT:
            set_route(
                route, PLEB_INPUT_ROUTE_QUIT,
                PLEB_INPUT_QUIT);
            break;
        }
        return true;
    }
    if (input->overlay_page ==
        PLEB_INPUT_OVERLAY_ACCESSIBILITY) {
        if (event->action == PLEB_INPUT_SYSTEM) {
            close_overlay(input);
            return true;
        }
        if (event->action == PLEB_INPUT_CANCEL) {
            overlay_back(input);
            return true;
        }
        if (event->action == PLEB_INPUT_UP ||
            event->action == PLEB_INPUT_DOWN) {
            direction = event->action == PLEB_INPUT_UP ? -1 : 1;
            input->accessibility_cursor =
                (input->accessibility_cursor + direction +
                 PLEB_INPUT_ACCESS_MENU_COUNT) %
                PLEB_INPUT_ACCESS_MENU_COUNT;
            keep_accessibility_visible(input);
            return true;
        }
        if (event->action == PLEB_INPUT_LEFT ||
            event->action == PLEB_INPUT_RIGHT) {
            direction = event->action == PLEB_INPUT_LEFT ? -1 : 1;
            if (input->accessibility_cursor <
                PLEB_ACCESSIBILITY_OPTION_COUNT)
                (void)adjust_accessibility(
                    input,
                    (pleb_accessibility_option)
                        input->accessibility_cursor,
                    direction,
                    accessibility_option_action(
                        (pleb_accessibility_option)
                            input->accessibility_cursor),
                    route);
            return true;
        }
        if (event->action == PLEB_INPUT_CONFIRM &&
            event->phase == PLEB_INPUT_PRESS) {
            if (input->accessibility_cursor <
                PLEB_ACCESSIBILITY_OPTION_COUNT) {
                (void)adjust_accessibility(
                    input,
                    (pleb_accessibility_option)
                        input->accessibility_cursor,
                    1,
                    accessibility_option_action(
                        (pleb_accessibility_option)
                            input->accessibility_cursor),
                    route);
            } else if (input->accessibility_cursor ==
                       INPUT_ACCESS_DEFAULTS) {
                if (pleb_accessibility_restore_defaults(
                        &input->accessibility)) {
                    input_status(
                        input,
                        "Accessibility defaults restored.");
                    set_route(
                        route, PLEB_INPUT_ROUTE_ACCESS_APPLY,
                        PLEB_INPUT_SYSTEM);
                } else {
                    input_status(
                        input,
                        "Accessibility defaults could not be saved.");
                }
            } else {
                overlay_back(input);
            }
        }
        return true;
    }
    if (event->action == PLEB_INPUT_SYSTEM) {
        close_overlay(input);
        return true;
    }
    if (event->action == PLEB_INPUT_CANCEL) {
        input->capture = false;
        overlay_back(input);
        return true;
    }
    if (event->action == PLEB_INPUT_UP ||
        event->action == PLEB_INPUT_DOWN) {
        direction = event->action == PLEB_INPUT_UP ? -1 : 1;
        input->binding_cursor =
            (input->binding_cursor + direction +
             PLEB_INPUT_REMAPPABLE_COUNT) %
            PLEB_INPUT_REMAPPABLE_COUNT;
        keep_binding_visible(input);
        return true;
    }
    if (event->action == PLEB_INPUT_LEFT ||
        event->action == PLEB_INPUT_RIGHT) {
        direction = event->action == PLEB_INPUT_LEFT ? -1 : 1;
        input->binding_column =
            (input->binding_column + direction + 3) % 3;
        return true;
    }
    if (event->action == PLEB_INPUT_CONFIRM &&
        event->phase == PLEB_INPUT_PRESS) {
        input->capture = true;
        input_status(
            input,
            input->binding_column == 2 ?
            "Press a controller input; Start cancels." :
            "Press a keyboard key; Esc cancels.");
    }
    return true;
}

game_event pleb_input_apply_game_action(game_state *game,
                                        pleb_input_action action)
{
    switch (action) {
    case PLEB_INPUT_LEFT:
        return game_apply_control(game, PLEB_CONTROL_LEFT);
    case PLEB_INPUT_RIGHT:
        return game_apply_control(game, PLEB_CONTROL_RIGHT);
    case PLEB_INPUT_UP:
        return game_apply_control(game, PLEB_CONTROL_UP);
    case PLEB_INPUT_DOWN:
        return game_apply_control(game, PLEB_CONTROL_DOWN);
    case PLEB_INPUT_CONFIRM:
        return game_apply_control(game, PLEB_CONTROL_CONFIRM);
    case PLEB_INPUT_CANCEL:
        return game_apply_control(game, PLEB_CONTROL_CANCEL);
    case PLEB_INPUT_INVENTORY:
        return game_apply_control(game, PLEB_CONTROL_INVENTORY);
    case PLEB_INPUT_USE:
        if (game && (game->mode == GAME_MODE_WORLD ||
                     game->mode == GAME_MODE_ENCOUNTER))
            return game_standard_attack(game);
        return game_apply_control(game, PLEB_CONTROL_USE);
    case PLEB_INPUT_GIVE:
        return game_apply_control(game, PLEB_CONTROL_GIVE);
    case PLEB_INPUT_DROP:
        return game_apply_control(game, PLEB_CONTROL_DROP);
    case PLEB_INPUT_HELP:
        return game_apply_control(game, PLEB_CONTROL_HELP);
    case PLEB_INPUT_ROLE:
        return game_apply_control(game, PLEB_CONTROL_ROLE);
    case PLEB_INPUT_CHECK:
        return game_apply_control(game, PLEB_CONTROL_CHECK);
    case PLEB_INPUT_POWER:
        return game_apply_control(game, PLEB_CONTROL_POWER);
    case PLEB_INPUT_STATUS:
        return game_apply_control(game, PLEB_CONTROL_STATUS);
    case PLEB_INPUT_PSI:
        return game_battle_command(game, PLEB_COMMAND_PSI);
    case PLEB_INPUT_ITEM:
        return game_battle_command(game, PLEB_COMMAND_ITEM);
    case PLEB_INPUT_TALK:
        return game_battle_command(game, PLEB_COMMAND_TALK);
    case PLEB_INPUT_GUARD:
        return game_battle_command(game, PLEB_COMMAND_GUARD);
    case PLEB_INPUT_AUTO:
        return game_battle_command(game, PLEB_COMMAND_AUTO);
    case PLEB_INPUT_MOVEMENT:
        return game_toggle_movement_mode(game);
    case PLEB_INPUT_TRAVEL:
        return game_toggle_travel(game);
    case PLEB_INPUT_ENCOUNTER:
        return game_begin_encounter(game);
    case PLEB_INPUT_SYSTEM:
    case PLEB_INPUT_SAVE:
    case PLEB_INPUT_LOAD:
    case PLEB_INPUT_ACCESS_MOTION:
    case PLEB_INPUT_ACCESS_CONTRAST:
    case PLEB_INPUT_ACCESS_TIMING:
    case PLEB_INPUT_QUIT:
    case PLEB_INPUT_ACTION_COUNT:
        return GAME_EVENT_NONE;
    }
    return GAME_EVENT_NONE;
}

const char *pleb_input_action_name(pleb_input_action action)
{
    return action >= PLEB_INPUT_LEFT &&
           action < PLEB_INPUT_ACTION_COUNT ?
           INPUT_ACTION_NAMES[action] : "?";
}

const char *pleb_input_system_menu_name(int index)
{
    return index >= 0 && index < PLEB_INPUT_SYSTEM_MENU_COUNT ?
           INPUT_SYSTEM_MENU_NAMES[index] : "?";
}

static void keyboard_key_label(uint32_t key,
                               char *label, size_t label_size)
{
    const char *name = NULL;
    if (!label || label_size == 0u) return;
    if (key >= 'a' && key <= 'z') {
        (void)snprintf(
            label, label_size, "%c", (int)(key - 'a' + 'A'));
        return;
    }
    if (key >= 'A' && key <= 'Z') {
        (void)snprintf(label, label_size, "%c", (int)key);
        return;
    }
    if (key >= '0' && key <= '9') {
        (void)snprintf(label, label_size, "%c", (int)key);
        return;
    }
    switch (key) {
    case 0u: name = "-"; break;
    case ' ': name = "SPACE"; break;
    case KITTYKB_KEY_ESCAPE: name = "ESC"; break;
    case KITTYKB_KEY_ENTER: name = "ENTER"; break;
    case KITTYKB_KEY_TAB: name = "TAB"; break;
    case KITTYKB_KEY_BACKSPACE: name = "BACKSPACE"; break;
    case KITTYKB_KEY_DELETE: name = "DELETE"; break;
    case KITTYKB_KEY_LEFT: name = "LEFT"; break;
    case KITTYKB_KEY_RIGHT: name = "RIGHT"; break;
    case KITTYKB_KEY_UP: name = "UP"; break;
    case KITTYKB_KEY_DOWN: name = "DOWN"; break;
    case KITTYKB_KEY_HOME: name = "HOME"; break;
    case KITTYKB_KEY_END: name = "END"; break;
    case KITTYKB_KEY_MENU: name = "MENU"; break;
    case KITTYKB_KEY_F1: name = "F1"; break;
    case KITTYKB_KEY_F2: name = "F2"; break;
    case KITTYKB_KEY_F3: name = "F3"; break;
    case KITTYKB_KEY_F4: name = "F4"; break;
    case KITTYKB_KEY_F5: name = "F5"; break;
    case KITTYKB_KEY_F9: name = "F9"; break;
    case KITTYKB_KEY_KP_0: name = "KP0"; break;
    default: break;
    }
    if (name)
        (void)snprintf(label, label_size, "%s", name);
    else if (key >= 32u && key <= 126u)
        (void)snprintf(label, label_size, "%c", (int)key);
    else
        (void)snprintf(label, label_size, "KEY%04x",
                       (unsigned int)key);
}

static void controller_code_label(uint16_t code,
                                  char *label, size_t label_size)
{
    static const char *const names[] = {
        "A", "B", "X", "Y", "LB", "RB", "BACK", "START",
        "GUIDE", "L3", "R3", "B11", "B12", "B13", "B14", "B15"
    };
    const char *name = NULL;
    if (!label || label_size == 0u) return;
    if (code < sizeof names / sizeof names[0])
        name = names[code];
    else if (code == PLEB_INPUT_CONTROLLER_LEFT)
        name = "PAD LEFT";
    else if (code == PLEB_INPUT_CONTROLLER_RIGHT)
        name = "PAD RIGHT";
    else if (code == PLEB_INPUT_CONTROLLER_UP)
        name = "PAD UP";
    else if (code == PLEB_INPUT_CONTROLLER_DOWN)
        name = "PAD DOWN";
    else if (code == PLEB_INPUT_CONTROLLER_NONE)
        name = "-";
    if (name)
        (void)snprintf(label, label_size, "%s", name);
    else
        (void)snprintf(
            label, label_size, "B%u", (unsigned int)code);
}

void pleb_input_binding_label(const pleb_input_system *input,
                              pleb_input_action action,
                              int column, char *label,
                              size_t label_size)
{
    pleb_input_system defaults;
    const pleb_input_system *source = input;
    if (!label || label_size == 0u) return;
    if (action < PLEB_INPUT_LEFT ||
        action >= PLEB_INPUT_ACTION_COUNT ||
        column < 0 || column > 2) {
        (void)snprintf(label, label_size, "?");
        return;
    }
    if (!source) {
        (void)memset(&defaults, 0, sizeof defaults);
        pleb_input_set_defaults(&defaults);
        source = &defaults;
    }
    if (column < PLEB_INPUT_KEYBOARD_BINDINGS)
        keyboard_key_label(
            source->bindings[action].keyboard[column],
            label, label_size);
    else
        controller_code_label(
            source->bindings[action].controller,
            label, label_size);
}

/* Existing profiles use Escape as the first Back binding. Keep the
 * stored pair intact and show the usable key where Escape pauses. */
void pleb_input_play_key_label(const pleb_input_system *input,
                               pleb_input_action action,
                               char *label, size_t label_size)
{
    int column = 0;
    char key[24];
    if (!label || !label_size) return;
    if (action == PLEB_INPUT_SYSTEM) {
        keyboard_key_label(KITTYKB_KEY_ESCAPE, label, label_size);
        return;
    }
    if (action == PLEB_INPUT_CANCEL &&
        (!input || input->bindings[action].keyboard[0] == KITTYKB_KEY_ESCAPE))
        column = 1;
    pleb_input_binding_label(input, action, column, key, sizeof key);
    (void)snprintf(label, label_size, "%s",
                   strcmp(key, "BACKSPACE") == 0 ? "BKSP" : key);
}

static void prompt_binding(const pleb_input_system *input,
                           pleb_input_action action,
                           char label[16])
{
    int column =
        input &&
        input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0;
    pleb_input_binding_label(input, action, column, label, 16u);
}

void pleb_input_prompt(const pleb_input_system *input,
                       game_mode mode, bool frontend,
                       char *prompt, size_t prompt_size)
{
    char confirm[16];
    char cancel[16];
    char inventory[16];
    char check[16];
    char power[16];
    char status[16];
    char role[16];
    char system[16];
    char psi[16];
    char item[16];
    char talk[16];
    char guard[16];
    char auto_battle[16];
    char use[16];
    char give[16];
    char drop[16];
    char help[16];
    const char *move =
        input &&
        input->active_device == PLEB_INPUT_CONTROLLER ?
        "PAD" : "ARROWS/WASD";
    if (!prompt || prompt_size == 0u) return;
    prompt_binding(input, PLEB_INPUT_CONFIRM, confirm);
    prompt_binding(input, PLEB_INPUT_CANCEL, cancel);
    prompt_binding(input, PLEB_INPUT_INVENTORY, inventory);
    prompt_binding(input, PLEB_INPUT_CHECK, check);
    prompt_binding(input, PLEB_INPUT_POWER, power);
    prompt_binding(input, PLEB_INPUT_STATUS, status);
    prompt_binding(input, PLEB_INPUT_ROLE, role);
    prompt_binding(input, PLEB_INPUT_SYSTEM, system);
    prompt_binding(input, PLEB_INPUT_PSI, psi);
    prompt_binding(input, PLEB_INPUT_ITEM, item);
    prompt_binding(input, PLEB_INPUT_TALK, talk);
    prompt_binding(input, PLEB_INPUT_GUARD, guard);
    prompt_binding(input, PLEB_INPUT_AUTO, auto_battle);
    prompt_binding(input, PLEB_INPUT_USE, use);
    prompt_binding(input, PLEB_INPUT_GIVE, give);
    prompt_binding(input, PLEB_INPUT_DROP, drop);
    prompt_binding(input, PLEB_INPUT_HELP, help);
    if (!frontend && escape_opens_system(mode) &&
        (!input || input->active_device != PLEB_INPUT_CONTROLLER)) {
        pleb_input_play_key_label(input, PLEB_INPUT_CANCEL, cancel, sizeof cancel);
        pleb_input_play_key_label(input, PLEB_INPUT_SYSTEM, system, sizeof system);
    }
    if (frontend) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE  %s OK  %s BACK  %s SYSTEM",
            move, confirm, cancel, system);
    } else if (mode == GAME_MODE_WORLD) {
        (void)snprintf(
            prompt, prompt_size,
            "%s TALK %s CHECK %s POWER %s GOODS %s STATUS %s SYSTEM",
            confirm, check, power, inventory, status, system);
    } else if (mode == GAME_MODE_ENCOUNTER) {
        (void)snprintf(
            prompt, prompt_size,
            "AIM %s BASH %s PSI %s ITEM %s TALK %s ROLE %s GUARD %s AUTO %s RUN %s",
            confirm, use, psi, item, talk, role, guard,
            auto_battle,
            cancel);
    } else if (mode == GAME_MODE_INVENTORY) {
        (void)snprintf(
            prompt, prompt_size,
            "%s PICK  %s ACT  %s/%s/%s/%s VERB  %s BACK",
            move, confirm, use, give, drop, help, cancel);
    } else if (mode == GAME_MODE_SERVICE) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE %s/%s/%s/%s VERB %s ACT %s BACK",
            move, use, give, drop, help, confirm, cancel);
    } else if (mode == GAME_MODE_ROLE) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE %s USE %s/%s CLOSE",
            move, confirm, role, cancel);
    } else if (mode == GAME_MODE_POWER) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE %s USE %s CASTER %s BACK",
            move, confirm, power, cancel);
    } else if (mode == GAME_MODE_FORMATION) {
        (void)snprintf(
            prompt, prompt_size,
            "%s MEMBER/ROW %s SWAP %s/%s CLOSE",
            move, confirm, status, cancel);
    } else if (mode == GAME_MODE_TRAVEL) {
        (void)snprintf(
            prompt, prompt_size,
            "%s DESTINATION %s GO %s BACK %s SYSTEM",
            move, confirm, cancel, system);
    } else if (mode == GAME_MODE_DIALOGUE) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CONTINUE %s PAUSE/SKIP %s SYSTEM",
            confirm, cancel, system);
    } else if (mode == GAME_MODE_CAMPAIGN) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE %s CONTINUE %s SKIP %s SYSTEM",
            move, confirm, cancel, system);
    } else if (mode == GAME_MODE_CINEMATIC) {
        (void)snprintf(
            prompt, prompt_size,
            "%s CONTINUE %s SKIP %s SYSTEM",
            confirm, cancel, system);
    } else if (mode == GAME_MODE_COMPLETE) {
        (void)snprintf(
            prompt, prompt_size,
            "%s NEXT %s RETURN %s SYSTEM",
            confirm, cancel, system);
    } else {
        (void)snprintf(
            prompt, prompt_size,
            "%s CHOOSE %s CONTINUE %s BACK %s SYSTEM",
            move, confirm, cancel, system);
    }
}

static void disconnect_live_controller(pleb_input_system *input)
{
    if (!input) return;
    if (input->controller_fd >= 0)
        (void)close(input->controller_fd);
    input->controller_fd = -1;
    input->controller_scan_ticks =
        INPUT_CONTROLLER_SCAN_INTERVAL;
    pleb_input_set_controller_connected(input, false, NULL);
}

static void scan_live_controller(pleb_input_system *input)
{
    if (!input || !input->live_controller ||
        input->controller_fd >= 0)
        return;
    if (input->controller_scan_ticks > 0) {
        input->controller_scan_ticks--;
        return;
    }
#ifdef __linux__
    {
        int index;
        for (index = 0; index < 4; ++index) {
            char path[32];
            char name[PLEB_INPUT_CONTROLLER_NAME_BYTES] = "";
            int fd;
            (void)snprintf(
                path, sizeof path, "/dev/input/js%d", index);
            fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
            if (fd < 0) continue;
            input->controller_fd = fd;
            if (ioctl(
                    fd, JSIOCGNAME(sizeof name), name) < 0 ||
                name[0] == '\0')
                (void)snprintf(name, sizeof name, "Controller %d",
                               index + 1);
            pleb_input_set_controller_connected(input, true, name);
            return;
        }
    }
#endif
    input->controller_scan_ticks =
        INPUT_CONTROLLER_SCAN_INTERVAL;
}

static int8_t axis_direction(int16_t value)
{
    if (value <= -INPUT_CONTROLLER_AXIS_THRESHOLD) return -1;
    if (value >= INPUT_CONTROLLER_AXIS_THRESHOLD) return 1;
    return 0;
}

static uint16_t axis_physical_code(uint8_t axis, int8_t direction)
{
    if ((axis == 0u || axis == 6u) && direction < 0)
        return PLEB_INPUT_CONTROLLER_LEFT;
    if ((axis == 0u || axis == 6u) && direction > 0)
        return PLEB_INPUT_CONTROLLER_RIGHT;
    if ((axis == 1u || axis == 7u) && direction < 0)
        return PLEB_INPUT_CONTROLLER_UP;
    if ((axis == 1u || axis == 7u) && direction > 0)
        return PLEB_INPUT_CONTROLLER_DOWN;
    return PLEB_INPUT_CONTROLLER_NONE;
}

static uint16_t controller_button_code(uint8_t button)
{
    switch (button) {
    case 11u: return PLEB_INPUT_CONTROLLER_UP;
    case 12u: return PLEB_INPUT_CONTROLLER_DOWN;
    case 13u: return PLEB_INPUT_CONTROLLER_LEFT;
    case 14u: return PLEB_INPUT_CONTROLLER_RIGHT;
    default: return (uint16_t)button;
    }
}

static void process_live_axis(pleb_input_system *input,
                              uint8_t axis, int16_t value,
                              bool initial, game_mode mode,
                              bool frontend)
{
    int8_t previous;
    int8_t next;
    uint16_t code;
    if (!input || axis >= INPUT_CONTROLLER_AXIS_COUNT)
        return;
    if (axis != 0u && axis != 1u &&
        axis != 6u && axis != 7u)
        return;
    previous = input->controller_axis_directions[axis];
    next = axis_direction(value);
    if (previous == next) return;
    input->controller_axis_directions[axis] = next;
    if (initial) return;
    code = axis_physical_code(axis, previous);
    if (code != PLEB_INPUT_CONTROLLER_NONE)
        pleb_input_controller_physical(
            input, code, false, mode, frontend);
    code = axis_physical_code(axis, next);
    if (code != PLEB_INPUT_CONTROLLER_NONE)
        pleb_input_controller_physical(
            input, code, true, mode, frontend);
}

void pleb_input_poll_controller(pleb_input_system *input,
                                game_mode mode, bool frontend)
{
    if (!input || !input->live_controller) return;
    scan_live_controller(input);
#ifdef __linux__
    while (input->controller_fd >= 0) {
        struct js_event raw;
        ssize_t bytes = read(
            input->controller_fd, &raw, sizeof raw);
        uint8_t type;
        bool initial;
        if (bytes == (ssize_t)sizeof raw) {
            size_t queued_before = input->queue_count;
            type = (uint8_t)(raw.type & (uint8_t)~JS_EVENT_INIT);
            initial = (raw.type & JS_EVENT_INIT) != 0u;
            if (type == JS_EVENT_BUTTON) {
                uint16_t code =
                    controller_button_code(raw.number);
                if (!initial)
                    pleb_input_controller_physical(
                        input, code, raw.value != 0,
                        mode, frontend);
                else if (code < 32u && raw.value != 0)
                    input->controller_buttons |=
                        UINT32_C(1) << code;
            } else if (type == JS_EVENT_AXIS) {
                process_live_axis(
                    input, raw.number, raw.value, initial,
                    mode, frontend);
            }
            if (input->queue_count > queued_before)
                return;
            continue;
        }
        if (bytes < 0 &&
            (errno == EAGAIN || errno == EWOULDBLOCK))
            break;
        disconnect_live_controller(input);
        break;
    }
#else
    (void)mode;
    (void)frontend;
#endif
}

#define INPUT_REPLAY_CONTEXT_FRONTEND UINT32_C(0x0001)
#define INPUT_REPLAY_CONTEXT_WORLD UINT32_C(0x0002)
#define INPUT_REPLAY_CONTEXT_BATTLE UINT32_C(0x0004)
#define INPUT_REPLAY_CONTEXT_INVENTORY UINT32_C(0x0008)
#define INPUT_REPLAY_CONTEXT_SERVICE UINT32_C(0x0010)
#define INPUT_REPLAY_CONTEXT_FORMATION UINT32_C(0x0020)
#define INPUT_REPLAY_CONTEXT_TRAVEL UINT32_C(0x0040)
#define INPUT_REPLAY_CONTEXT_POWER UINT32_C(0x0080)
#define INPUT_REPLAY_CONTEXT_ROLE UINT32_C(0x0100)
#define INPUT_REPLAY_CONTEXT_NARRATIVE UINT32_C(0x0200)
#define INPUT_REPLAY_CONTEXT_SYSTEM UINT32_C(0x0400)
#define INPUT_REPLAY_CONTEXT_BINDINGS UINT32_C(0x0800)
#define INPUT_REPLAY_CONTEXT_ALL UINT32_C(0x0fff)

#define INPUT_REPLAY_REPEAT_ALLOWED UINT32_C(0x01)
#define INPUT_REPLAY_REPEAT_KEYBOARD_DIRECTION UINT32_C(0x02)
#define INPUT_REPLAY_REPEAT_KEYBOARD_ACTION_BLOCKED UINT32_C(0x04)
#define INPUT_REPLAY_REPEAT_CONTROLLER_DELAY UINT32_C(0x08)
#define INPUT_REPLAY_REPEAT_CONTROLLER_INTERVAL UINT32_C(0x10)
#define INPUT_REPLAY_REPEAT_RELEASE UINT32_C(0x20)
#define INPUT_REPLAY_REPEAT_ALL UINT32_C(0x3f)

#define INPUT_REPLAY_PROMPT_KEYBOARD UINT32_C(0x01)
#define INPUT_REPLAY_PROMPT_CONTROLLER UINT32_C(0x02)
#define INPUT_REPLAY_PROMPT_SWITCH UINT32_C(0x04)
#define INPUT_REPLAY_PROMPT_REMAP UINT32_C(0x08)
#define INPUT_REPLAY_PROMPT_FRONTEND UINT32_C(0x10)
#define INPUT_REPLAY_PROMPT_BATTLE UINT32_C(0x20)
#define INPUT_REPLAY_PROMPT_ALL UINT32_C(0x3f)

#define INPUT_REPLAY_HOTPLUG_CONNECT UINT32_C(0x01)
#define INPUT_REPLAY_HOTPLUG_SWITCH UINT32_C(0x02)
#define INPUT_REPLAY_HOTPLUG_DISCONNECT UINT32_C(0x04)
#define INPUT_REPLAY_HOTPLUG_RELEASE UINT32_C(0x08)
#define INPUT_REPLAY_HOTPLUG_RECONNECT UINT32_C(0x10)
#define INPUT_REPLAY_HOTPLUG_ALL UINT32_C(0x1f)

#define INPUT_REPLAY_REMAP_KEYBOARD UINT32_C(0x01)
#define INPUT_REPLAY_REMAP_CONFLICT UINT32_C(0x02)
#define INPUT_REPLAY_REMAP_CONTROLLER UINT32_C(0x04)
#define INPUT_REPLAY_REMAP_PERSIST UINT32_C(0x08)
#define INPUT_REPLAY_REMAP_RESET UINT32_C(0x10)
#define INPUT_REPLAY_REMAP_RECOVERY UINT32_C(0x20)
#define INPUT_REPLAY_REMAP_ALL UINT32_C(0x3f)

#define INPUT_REPLAY_TIMING_KEYBOARD UINT32_C(0x01)
#define INPUT_REPLAY_TIMING_CONTROLLER UINT32_C(0x02)
#define INPUT_REPLAY_TIMING_LATE UINT32_C(0x04)
#define INPUT_REPLAY_TIMING_EARLY UINT32_C(0x08)
#define INPUT_REPLAY_TIMING_ASSIST UINT32_C(0x10)
#define INPUT_REPLAY_TIMING_MISSED UINT32_C(0x20)
#define INPUT_REPLAY_TIMING_PATTERNS UINT32_C(0x40)
#define INPUT_REPLAY_TIMING_WRAP UINT32_C(0x80)
#define INPUT_REPLAY_TIMING_ALL UINT32_C(0xff)

static bool input_replay_fail(char *error, size_t error_size,
                              const char *text)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", text ? text : "");
    return false;
}

static uint32_t input_replay_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    hash *= UINT32_C(16777619);
    return hash;
}

static bool action_context(pleb_input_action action,
                           game_mode *mode, bool *frontend,
                           uint32_t *context)
{
    static const struct {
        game_mode mode;
        bool frontend;
        uint32_t mask;
    } contexts[] = {
        {GAME_MODE_WORLD, true, INPUT_REPLAY_CONTEXT_FRONTEND},
        {GAME_MODE_WORLD, false, INPUT_REPLAY_CONTEXT_WORLD},
        {GAME_MODE_ENCOUNTER, false, INPUT_REPLAY_CONTEXT_BATTLE},
        {GAME_MODE_INVENTORY, false, INPUT_REPLAY_CONTEXT_INVENTORY},
        {GAME_MODE_SERVICE, false, INPUT_REPLAY_CONTEXT_SERVICE},
        {GAME_MODE_FORMATION, false, INPUT_REPLAY_CONTEXT_FORMATION},
        {GAME_MODE_TRAVEL, false, INPUT_REPLAY_CONTEXT_TRAVEL},
        {GAME_MODE_POWER, false, INPUT_REPLAY_CONTEXT_POWER},
        {GAME_MODE_ROLE, false, INPUT_REPLAY_CONTEXT_ROLE},
        {GAME_MODE_DIALOGUE, false, INPUT_REPLAY_CONTEXT_NARRATIVE}
    };
    size_t index;
    if (!mode || !frontend || !context) return false;
    if (action >= PLEB_INPUT_SYSTEM) {
        *mode = GAME_MODE_WORLD;
        *frontend = false;
        *context = INPUT_REPLAY_CONTEXT_SYSTEM;
        return true;
    }
    for (index = 0; index < sizeof contexts / sizeof contexts[0];
         ++index)
        if (pleb_input_action_is_active(
                action, contexts[index].mode,
                contexts[index].frontend, false)) {
            *mode = contexts[index].mode;
            *frontend = contexts[index].frontend;
            *context = contexts[index].mask;
            return true;
        }
    return false;
}

static bool keyboard_translate_action(
    pleb_input_system *input, pleb_input_action action,
    game_mode mode, bool frontend, pleb_input_event *event)
{
    kittykb_event key = {0};
    key.key = input->bindings[action].keyboard[0];
    key.base_layout_key = key.key;
    key.action = KITTYKB_ACTION_PRESS;
    key.event_type_explicit = true;
    return pleb_input_keyboard_event(
               input, &key, mode, frontend, event) &&
           event->action == action &&
           event->device == PLEB_INPUT_KEYBOARD &&
           event->phase == PLEB_INPUT_PRESS;
}

static bool controller_translate_action(
    pleb_input_system *input, pleb_input_action action,
    game_mode mode, bool frontend, pleb_input_event *event)
{
    uint16_t code = input->bindings[action].controller;
    if (code == PLEB_INPUT_CONTROLLER_NONE) return false;
    pleb_input_controller_physical(
        input, code, true, mode, frontend);
    if (!pleb_input_next_event(input, event) ||
        event->action != action ||
        event->device != PLEB_INPUT_CONTROLLER ||
        event->phase != PLEB_INPUT_PRESS) {
        pleb_input_controller_physical(
            input, code, false, mode, frontend);
        return false;
    }
    pleb_input_controller_physical(
        input, code, false, mode, frontend);
    return true;
}

static bool route_expected(pleb_input_system *input,
                           const pleb_input_event *event,
                           pleb_input_route_kind expected)
{
    pleb_input_route route;
    return pleb_input_route_event(input, event, &route) &&
           route.kind == expected &&
           route.action == event->action;
}

static bool controller_menu_action(
    pleb_input_system *input, int menu_index,
    pleb_input_route_kind expected,
    pleb_input_action expected_action)
{
    pleb_input_event event;
    pleb_input_route route;
    int index;
    if (input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED)
        close_overlay(input);
    if (!controller_translate_action(
            input, PLEB_INPUT_SYSTEM,
            GAME_MODE_WORLD, false, &event) ||
        !pleb_input_route_event(input, &event, &route) ||
        input->overlay_page != PLEB_INPUT_OVERLAY_SYSTEM)
        return false;
    for (index = 0; index < menu_index; ++index) {
        if (!controller_translate_action(
                input, PLEB_INPUT_DOWN,
                GAME_MODE_WORLD, false, &event) ||
            !pleb_input_route_event(input, &event, &route))
            return false;
    }
    if (!controller_translate_action(
            input, PLEB_INPUT_CONFIRM,
            GAME_MODE_WORLD, false, &event) ||
        !pleb_input_route_event(input, &event, &route) ||
        route.kind != expected ||
        route.action != expected_action)
        return false;
    if (input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED)
        close_overlay(input);
    return true;
}

static bool controller_accessibility_action(
    pleb_input_system *input, pleb_accessibility_option option,
    pleb_input_action expected_action)
{
    pleb_input_event event;
    pleb_input_route route;
    int index;
    if (input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED)
        close_overlay(input);
    if (!controller_translate_action(
            input, PLEB_INPUT_SYSTEM,
            GAME_MODE_WORLD, false, &event) ||
        !pleb_input_route_event(input, &event, &route))
        return false;
    for (index = 0; index < INPUT_MENU_ACCESSIBILITY; ++index) {
        if (!controller_translate_action(
                input, PLEB_INPUT_DOWN,
                GAME_MODE_WORLD, false, &event) ||
            !pleb_input_route_event(input, &event, &route))
            return false;
    }
    if (!controller_translate_action(
            input, PLEB_INPUT_CONFIRM,
            GAME_MODE_WORLD, false, &event) ||
        !pleb_input_route_event(input, &event, &route) ||
        input->overlay_page !=
            PLEB_INPUT_OVERLAY_ACCESSIBILITY)
        return false;
    for (index = 0; index < (int)option; ++index) {
        if (!controller_translate_action(
                input, PLEB_INPUT_DOWN,
                GAME_MODE_WORLD, false, &event) ||
            !pleb_input_route_event(input, &event, &route))
            return false;
    }
    if (!controller_translate_action(
            input, PLEB_INPUT_CONFIRM,
            GAME_MODE_WORLD, false, &event) ||
        !pleb_input_route_event(input, &event, &route) ||
        route.kind != PLEB_INPUT_ROUTE_ACCESS_APPLY ||
        route.action != expected_action)
        return false;
    close_overlay(input);
    return true;
}

static pleb_input_route_kind action_route_kind(
    pleb_input_action action)
{
    switch (action) {
    case PLEB_INPUT_SAVE: return PLEB_INPUT_ROUTE_SAVE;
    case PLEB_INPUT_LOAD: return PLEB_INPUT_ROUTE_LOAD;
    case PLEB_INPUT_ACCESS_MOTION:
        return PLEB_INPUT_ROUTE_ACCESS_APPLY;
    case PLEB_INPUT_ACCESS_CONTRAST:
        return PLEB_INPUT_ROUTE_ACCESS_APPLY;
    case PLEB_INPUT_ACCESS_TIMING:
        return PLEB_INPUT_ROUTE_ACCESS_APPLY;
    case PLEB_INPUT_QUIT: return PLEB_INPUT_ROUTE_QUIT;
    default: return PLEB_INPUT_ROUTE_GAME;
    }
}

static int action_menu_index(pleb_input_action action)
{
    switch (action) {
    case PLEB_INPUT_SAVE: return INPUT_MENU_SAVE;
    case PLEB_INPUT_LOAD: return INPUT_MENU_LOAD;
    case PLEB_INPUT_QUIT: return INPUT_MENU_QUIT;
    default: return -1;
    }
}

static int action_accessibility_option(pleb_input_action action)
{
    switch (action) {
    case PLEB_INPUT_ACCESS_MOTION:
        return PLEB_ACCESS_REDUCED_MOTION;
    case PLEB_INPUT_ACCESS_CONTRAST:
        return PLEB_ACCESS_HIGH_CONTRAST;
    case PLEB_INPUT_ACCESS_TIMING:
        return PLEB_ACCESS_TIMING;
    default:
        return -1;
    }
}

static bool replay_context_matrix(
    pleb_input_system *input,
    pleb_input_replay_report *result)
{
    static const struct {
        game_mode mode;
        bool frontend;
        uint32_t mask;
    } contexts[] = {
        {GAME_MODE_WORLD, true, INPUT_REPLAY_CONTEXT_FRONTEND},
        {GAME_MODE_WORLD, false, INPUT_REPLAY_CONTEXT_WORLD},
        {GAME_MODE_ENCOUNTER, false, INPUT_REPLAY_CONTEXT_BATTLE},
        {GAME_MODE_INVENTORY, false, INPUT_REPLAY_CONTEXT_INVENTORY},
        {GAME_MODE_SERVICE, false, INPUT_REPLAY_CONTEXT_SERVICE},
        {GAME_MODE_FORMATION, false, INPUT_REPLAY_CONTEXT_FORMATION},
        {GAME_MODE_TRAVEL, false, INPUT_REPLAY_CONTEXT_TRAVEL},
        {GAME_MODE_POWER, false, INPUT_REPLAY_CONTEXT_POWER},
        {GAME_MODE_ROLE, false, INPUT_REPLAY_CONTEXT_ROLE},
        {GAME_MODE_DIALOGUE, false, INPUT_REPLAY_CONTEXT_NARRATIVE}
    };
    size_t index;
    for (index = 0; index < sizeof contexts / sizeof contexts[0];
         ++index) {
        pleb_input_event keyboard;
        pleb_input_event controller;
        if (!keyboard_translate_action(
                input, PLEB_INPUT_CONFIRM,
                contexts[index].mode, contexts[index].frontend,
                &keyboard) ||
            !controller_translate_action(
                input, PLEB_INPUT_CONFIRM,
                contexts[index].mode, contexts[index].frontend,
                &controller))
            return false;
        result->context_mask |= contexts[index].mask;
        result->hash = input_replay_hash_step(
            result->hash,
            contexts[index].mask |
            (uint32_t)keyboard.action << 16 |
            (uint32_t)controller.action << 24);
    }
    result->context_mask |=
        INPUT_REPLAY_CONTEXT_SYSTEM |
        INPUT_REPLAY_CONTEXT_BINDINGS;
    return true;
}

static bool replay_repeat_policy(
    pleb_input_system *input,
    pleb_input_replay_report *result)
{
    kittykb_event key = {0};
    pleb_input_event event;
    unsigned int step;
    if (pleb_input_action_allows_repeat(PLEB_INPUT_LEFT) &&
        pleb_input_action_allows_repeat(PLEB_INPUT_RIGHT) &&
        pleb_input_action_allows_repeat(PLEB_INPUT_UP) &&
        pleb_input_action_allows_repeat(PLEB_INPUT_DOWN))
        result->repeat_mask |= INPUT_REPLAY_REPEAT_ALLOWED;
    key.key = input->bindings[PLEB_INPUT_LEFT].keyboard[0];
    key.base_layout_key = key.key;
    key.action = KITTYKB_ACTION_REPEAT;
    if (pleb_input_keyboard_event(
            input, &key, GAME_MODE_WORLD, false, &event) &&
        event.action == PLEB_INPUT_LEFT &&
        event.phase == PLEB_INPUT_REPEAT)
        result->repeat_mask |=
            INPUT_REPLAY_REPEAT_KEYBOARD_DIRECTION;
    key.key = input->bindings[PLEB_INPUT_CONFIRM].keyboard[0];
    key.base_layout_key = key.key;
    if (!pleb_input_keyboard_event(
            input, &key, GAME_MODE_WORLD, false, &event))
        result->repeat_mask |=
            INPUT_REPLAY_REPEAT_KEYBOARD_ACTION_BLOCKED;
    pleb_input_controller_physical(
        input, PLEB_INPUT_CONTROLLER_LEFT, true,
        GAME_MODE_WORLD, false);
    if (!pleb_input_next_event(input, &event) ||
        event.action != PLEB_INPUT_LEFT)
        return false;
    for (step = 0u; step < PLEB_INPUT_REPEAT_DELAY - 1u; ++step) {
        pleb_input_step_repeats(input);
        if (pleb_input_next_event(input, &event))
            return false;
    }
    pleb_input_step_repeats(input);
    if (pleb_input_next_event(input, &event) &&
        event.action == PLEB_INPUT_LEFT &&
        event.phase == PLEB_INPUT_REPEAT) {
        result->repeat_mask |= INPUT_REPLAY_REPEAT_CONTROLLER_DELAY;
        result->repeat_events++;
    } else {
        return false;
    }
    for (step = 0u;
         step < PLEB_INPUT_REPEAT_INTERVAL - 1u; ++step) {
        pleb_input_step_repeats(input);
        if (pleb_input_next_event(input, &event))
            return false;
    }
    pleb_input_step_repeats(input);
    if (pleb_input_next_event(input, &event) &&
        event.action == PLEB_INPUT_LEFT &&
        event.phase == PLEB_INPUT_REPEAT) {
        result->repeat_mask |=
            INPUT_REPLAY_REPEAT_CONTROLLER_INTERVAL;
        result->repeat_events++;
    } else {
        return false;
    }
    pleb_input_controller_physical(
        input, PLEB_INPUT_CONTROLLER_LEFT, false,
        GAME_MODE_WORLD, false);
    for (step = 0u;
         step < PLEB_INPUT_REPEAT_DELAY +
                PLEB_INPUT_REPEAT_INTERVAL; ++step)
        pleb_input_step_repeats(input);
    if (!pleb_input_next_event(input, &event))
        result->repeat_mask |= INPUT_REPLAY_REPEAT_RELEASE;
    return true;
}

static bool replay_prompts(pleb_input_system *input,
                           pleb_input_replay_report *result)
{
    char keyboard[160];
    char controller[160];
    char remapped[160];
    char frontend[160];
    char battle[160];
    input->active_device = PLEB_INPUT_KEYBOARD;
    pleb_input_prompt(
        input, GAME_MODE_WORLD, false,
        keyboard, sizeof keyboard);
    if (strstr(keyboard, "ENTER TALK") != NULL)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_KEYBOARD;
    result->prompt_samples++;
    input->active_device = PLEB_INPUT_CONTROLLER;
    pleb_input_prompt(
        input, GAME_MODE_WORLD, false,
        controller, sizeof controller);
    if (strstr(controller, "A TALK") != NULL)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_CONTROLLER;
    if (strcmp(keyboard, controller) != 0)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_SWITCH;
    result->prompt_samples++;
    input->active_device = PLEB_INPUT_KEYBOARD;
    input->bindings[PLEB_INPUT_CONFIRM].keyboard[0] = 'n';
    pleb_input_prompt(
        input, GAME_MODE_WORLD, false,
        remapped, sizeof remapped);
    if (strstr(remapped, "N TALK") != NULL)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_REMAP;
    result->prompt_samples++;
    input->bindings[PLEB_INPUT_CONFIRM].keyboard[0] =
        KITTYKB_KEY_ENTER;
    pleb_input_prompt(
        input, GAME_MODE_WORLD, true,
        frontend, sizeof frontend);
    if (strstr(frontend, "CHOOSE") != NULL &&
        strstr(frontend, "SYSTEM") != NULL)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_FRONTEND;
    result->prompt_samples++;
    input->active_device = PLEB_INPUT_CONTROLLER;
    pleb_input_prompt(
        input, GAME_MODE_ENCOUNTER, false,
        battle, sizeof battle);
    if (strstr(battle, "BASH B15") != NULL &&
        strstr(battle, "PSI X") != NULL &&
        strstr(battle, "GUARD RB") != NULL &&
        strstr(battle, "RUN B") != NULL)
        result->prompt_mask |= INPUT_REPLAY_PROMPT_BATTLE;
    result->prompt_samples++;
    result->hash = input_replay_hash_step(
        result->hash,
        kilixstate_crc32(keyboard, strlen(keyboard)));
    result->hash = input_replay_hash_step(
        result->hash,
        kilixstate_crc32(controller, strlen(controller)));
    result->hash = input_replay_hash_step(
        result->hash,
        kilixstate_crc32(remapped, strlen(remapped)));
    return true;
}

static bool replay_remapping(
    pleb_input_system *input, const char *base_directory,
    pleb_input_replay_report *result)
{
    pleb_input_system restored;
    pleb_input_system recovered;
    kittykb_event key = {0};
    const uint8_t malformed = UINT8_C(0);
    uint32_t old_check;
    uint16_t old_power;
    uint16_t old_status;
    input->overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
    input->binding_cursor = PLEB_INPUT_CONFIRM;
    input->binding_column = 0;
    input->capture = true;
    old_check = input->bindings[PLEB_INPUT_CHECK].keyboard[0];
    key.key = old_check;
    key.base_layout_key = key.key;
    key.action = KITTYKB_ACTION_PRESS;
    if (pleb_input_keyboard_event(
            input, &key, GAME_MODE_WORLD, false,
            &(pleb_input_event){0}) ||
        input->capture ||
        input->bindings[PLEB_INPUT_CONFIRM].keyboard[0] !=
            old_check) {
        return false;
    }
    result->remap_mask |= INPUT_REPLAY_REMAP_KEYBOARD;
    if (input->bindings[PLEB_INPUT_CHECK].keyboard[0] ==
        KITTYKB_KEY_ENTER)
        result->remap_mask |= INPUT_REPLAY_REMAP_CONFLICT;
    old_power = input->bindings[PLEB_INPUT_POWER].controller;
    old_status = input->bindings[PLEB_INPUT_STATUS].controller;
    input->binding_cursor = PLEB_INPUT_STATUS;
    input->binding_column = 2;
    input->capture = true;
    pleb_input_controller_physical(
        input, old_power, true, GAME_MODE_WORLD, false);
    if (input->capture ||
        input->bindings[PLEB_INPUT_STATUS].controller != old_power ||
        input->bindings[PLEB_INPUT_POWER].controller != old_status)
        return false;
    pleb_input_controller_physical(
        input, old_power, false, GAME_MODE_WORLD, false);
    result->remap_mask |= INPUT_REPLAY_REMAP_CONTROLLER;
    if (!pleb_input_save_settings(input)) return false;
    pleb_input_close(input);
    if (!pleb_input_init(&restored, base_directory, false))
        return false;
    if (restored.bindings[PLEB_INPUT_CONFIRM].keyboard[0] !=
            old_check ||
        restored.bindings[PLEB_INPUT_STATUS].controller !=
            old_power) {
        pleb_input_close(&restored);
        return false;
    }
    result->remap_mask |= INPUT_REPLAY_REMAP_PERSIST;
    result->persistence_roundtrips++;
    restored.overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
    restored.binding_cursor = PLEB_INPUT_CONFIRM;
    restored.binding_column = 0;
    key.key = KITTYKB_KEY_DELETE;
    key.base_layout_key = key.key;
    if (pleb_input_keyboard_event(
            &restored, &key, GAME_MODE_WORLD, false,
            &(pleb_input_event){0}) ||
        restored.bindings[PLEB_INPUT_CONFIRM].keyboard[0] !=
            KITTYKB_KEY_ENTER) {
        pleb_input_close(&restored);
        return false;
    }
    result->remap_mask |= INPUT_REPLAY_REMAP_RESET;
    pleb_input_set_defaults(&restored);
    if (!pleb_input_save_settings(&restored)) {
        pleb_input_close(&restored);
        return false;
    }
    if (kilixstate_save(
            &restored.settings_store, &malformed,
            sizeof malformed) != KILIXSTATE_OK) {
        pleb_input_close(&restored);
        return false;
    }
    pleb_input_close(&restored);
    if (!pleb_input_init(&recovered, base_directory, false))
        return false;
    if (!bindings_valid(recovered.bindings) ||
        recovered.bindings[PLEB_INPUT_CONFIRM].keyboard[0] !=
            KITTYKB_KEY_ENTER ||
        strstr(recovered.status, "Invalid control settings") == NULL) {
        pleb_input_close(&recovered);
        return false;
    }
    result->remap_mask |= INPUT_REPLAY_REMAP_RECOVERY;
    recovered.overlay_page = PLEB_INPUT_OVERLAY_CLOSED;
    *input = recovered;
    return true;
}

static bool replay_hotplug(pleb_input_system *input,
                           pleb_input_replay_report *result)
{
    pleb_input_event event;
    unsigned int step;
    input->active_device = PLEB_INPUT_KEYBOARD;
    pleb_input_set_controller_connected(
        input, true, "Replay Controller");
    if (input->controller_connected &&
        strcmp(input->controller_name, "Replay Controller") == 0)
        result->hotplug_mask |= INPUT_REPLAY_HOTPLUG_CONNECT;
    pleb_input_controller_physical(
        input, input->bindings[PLEB_INPUT_CONFIRM].controller,
        true, GAME_MODE_WORLD, false);
    if (!pleb_input_next_event(input, &event) ||
        event.action != PLEB_INPUT_CONFIRM)
        return false;
    pleb_input_controller_physical(
        input, input->bindings[PLEB_INPUT_CONFIRM].controller,
        false, GAME_MODE_WORLD, false);
    if (input->active_device == PLEB_INPUT_CONTROLLER)
        result->hotplug_mask |= INPUT_REPLAY_HOTPLUG_SWITCH;
    pleb_input_controller_physical(
        input, PLEB_INPUT_CONTROLLER_LEFT, true,
        GAME_MODE_WORLD, false);
    if (!pleb_input_next_event(input, &event) ||
        event.action != PLEB_INPUT_LEFT)
        return false;
    pleb_input_set_controller_connected(input, false, NULL);
    if (!input->controller_connected &&
        input->active_device == PLEB_INPUT_KEYBOARD)
        result->hotplug_mask |= INPUT_REPLAY_HOTPLUG_DISCONNECT;
    for (step = 0u; step < PLEB_INPUT_REPEAT_DELAY * 2u; ++step)
        pleb_input_step_repeats(input);
    if (!pleb_input_next_event(input, &event))
        result->hotplug_mask |= INPUT_REPLAY_HOTPLUG_RELEASE;
    pleb_input_set_controller_connected(
        input, true, "Replay Controller");
    if (input->controller_connected)
        result->hotplug_mask |= INPUT_REPLAY_HOTPLUG_RECONNECT;
    return true;
}

static bool replay_timing_input(
    pleb_input_system *input, pleb_input_replay_report *result)
{
    game_state base;
    game_state keyboard_game;
    game_state controller_game;
    game_state sample;
    game_state missed;
    pleb_input_event keyboard;
    pleb_input_event controller;
    game_event keyboard_result;
    game_event controller_result;
    game_event missed_result;
    int target;
    int phase_low;
    int phase_high;

    game_init(&base);
    if (game_begin_group(&base, 0, -1) != GAME_EVENT_ENCOUNTER)
        return false;
    base.transition_ticks = 0;
    base.timing_pattern = PLEB_TIMING_CENTER;
    base.tick = UINT32_C(38);
    base.timing_offset_ticks = -8;
    target = base.target_enemy;
    if (target < 0 || target >= base.enemy_count) return false;
    base.enemies[target].max_hp = 500;
    base.enemies[target].hp = 500;
    if (game_timing_grade(&base) != 2) return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_LATE;
    result->timing_samples++;

    keyboard_game = base;
    controller_game = base;
    if (!keyboard_translate_action(
            input, PLEB_INPUT_CONFIRM, GAME_MODE_ENCOUNTER,
            false, &keyboard))
        return false;
    keyboard_result = pleb_input_apply_game_action(
        &keyboard_game, keyboard.action);
    if (keyboard_result == GAME_EVENT_NONE ||
        keyboard_result == GAME_EVENT_ERROR ||
        keyboard_game.timing_grade != 2)
        return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_KEYBOARD;
    result->timing_samples++;

    if (!controller_translate_action(
            input, PLEB_INPUT_CONFIRM, GAME_MODE_ENCOUNTER,
            false, &controller))
        return false;
    controller_result = pleb_input_apply_game_action(
        &controller_game, controller.action);
    if (controller_result != keyboard_result ||
        controller_game.timing_grade != 2 ||
        controller_game.enemies[target].hp !=
            keyboard_game.enemies[target].hp ||
        controller_game.rng != keyboard_game.rng)
        return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_CONTROLLER;
    result->timing_samples++;

    game_init(&sample);
    sample.timing_pattern = PLEB_TIMING_CENTER;
    sample.tick = UINT32_C(22);
    sample.timing_offset_ticks = 8;
    if (game_timing_grade(&sample) != 2) return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_EARLY;
    result->timing_samples++;

    sample.tick = UINT32_C(35);
    sample.timing_offset_ticks = 0;
    sample.timing_assist = false;
    if (game_timing_grade(&sample) != 1) return false;
    result->timing_samples++;
    sample.timing_assist = true;
    if (game_timing_grade(&sample) != 2) return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_ASSIST;
    result->timing_samples++;

    missed = base;
    missed.tick = 0u;
    missed.timing_offset_ticks = 0;
    missed.timing_assist = false;
    missed_result = pleb_input_apply_game_action(
        &missed, PLEB_INPUT_CONFIRM);
    if (missed_result == GAME_EVENT_NONE ||
        missed_result == GAME_EVENT_ERROR ||
        missed.timing_grade != 0 ||
        missed.standard_attack_ticks <= 0 ||
        game_standard_bash_damage(
            &missed, missed.standard_attack_actor,
            missed.standard_attack_target, 0) <= 0)
        return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_MISSED;
    result->timing_samples++;

    sample.timing_assist = false;
    sample.timing_offset_ticks = 0;
    sample.timing_pattern = PLEB_TIMING_CENTER;
    sample.tick = UINT32_C(30);
    if (game_timing_grade(&sample) != 2) return false;
    result->timing_samples++;
    sample.timing_pattern = PLEB_TIMING_BOUNCE;
    sample.tick = UINT32_C(12);
    if (game_timing_grade(&sample) != 2) return false;
    result->timing_samples++;
    sample.timing_pattern = PLEB_TIMING_DOUBLE;
    sample.tick = UINT32_C(54);
    if (game_timing_grade(&sample) != 2) return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_PATTERNS;
    result->timing_samples++;

    sample.timing_offset_ticks = -8;
    sample.tick = UINT32_C(3);
    phase_low = game_timing_phase(&sample, 60);
    sample.timing_offset_ticks = 8;
    sample.tick = UINT32_C(58);
    phase_high = game_timing_phase(&sample, 60);
    if (phase_low != 55 || phase_high != 6) return false;
    result->timing_mask |= INPUT_REPLAY_TIMING_WRAP;
    result->timing_samples += 2;

    result->hash = input_replay_hash_step(
        result->hash,
        (uint32_t)keyboard_result |
        (uint32_t)controller_result << 8 |
        (uint32_t)missed_result << 16);
    result->hash = input_replay_hash_step(
        result->hash,
        (uint32_t)keyboard_game.enemies[target].hp);
    result->hash = input_replay_hash_step(
        result->hash,
        (uint32_t)phase_low | (uint32_t)phase_high << 8);
    return true;
}

static bool replay_inventory_action(
    pleb_input_system *input, game_state *game,
    pleb_input_device device, pleb_input_action action,
    game_event expected, int *steps)
{
    pleb_input_event event;
    bool translated;
    if (!input || !game || !steps) return false;
    if (device == PLEB_INPUT_KEYBOARD)
        translated = keyboard_translate_action(
            input, action, game->mode, false, &event);
    else
        translated = controller_translate_action(
            input, action, game->mode, false, &event);
    if (!translated ||
        !route_expected(input, &event, PLEB_INPUT_ROUTE_GAME) ||
        pleb_input_apply_game_action(game, event.action) != expected)
        return false;
    (*steps)++;
    return true;
}

static bool replay_inventory_loadout_device(
    pleb_input_system *input, pleb_input_device device,
    pleb_input_replay_report *result)
{
    game_state game;
    int loadout[PLEB_EQUIPMENT_SLOT_COUNT] = {
        pleb_item_index("bent_bat"),
        pleb_item_index("raincoat"),
        pleb_item_index("courtesy_crown"),
        pleb_item_index("friendship_pin")
    };
    int *steps;
    int member;
    int slot;
    if (!input || !result ||
        loadout[PLEB_EQUIPMENT_WEAPON] < 0 ||
        loadout[PLEB_EQUIPMENT_BODY] < 0 ||
        loadout[PLEB_EQUIPMENT_HEAD] < 0 ||
        loadout[PLEB_EQUIPMENT_CHARM] < 0)
        return false;
    steps = device == PLEB_INPUT_KEYBOARD ?
            &result->inventory_keyboard_steps :
            &result->inventory_controller_steps;
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return false;
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    for (slot = 0; slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot)
        game.personal_inventory[PLEB_ROLE_KID][loadout[slot]] =
            PLEB_PARTY_COUNT;
    game.selected_item = loadout[PLEB_EQUIPMENT_WEAPON];
    if (!replay_inventory_action(
            input, &game, device, PLEB_INPUT_INVENTORY,
            GAME_EVENT_CONFIRM, steps) ||
        !replay_inventory_action(
            input, &game, device, PLEB_INPUT_CHECK,
            GAME_EVENT_CONFIRM, steps) ||
        !replay_inventory_action(
            input, &game, device, PLEB_INPUT_CHECK,
            GAME_EVENT_CONFIRM, steps) ||
        game.inventory_filter !=
            PLEB_INVENTORY_FILTER_EQUIPMENT ||
        !replay_inventory_action(
            input, &game, device, PLEB_INPUT_STATUS,
            GAME_EVENT_CONFIRM, steps) ||
        game.inventory_sort != PLEB_INVENTORY_SORT_NAME)
        return false;
    for (slot = 0; slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot) {
        if (!replay_inventory_action(
                input, &game, device, PLEB_INPUT_ROLE,
                GAME_EVENT_ITEM, steps))
            return false;
        if (slot + 1 < PLEB_EQUIPMENT_SLOT_COUNT &&
            !replay_inventory_action(
                input, &game, device, PLEB_INPUT_DOWN,
                GAME_EVENT_CURSOR, steps))
            return false;
    }
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        for (slot = 0; slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot)
            if (game.personal_inventory[member][loadout[slot]] != 1)
                return false;
    if (!replay_inventory_action(
            input, &game, device, PLEB_INPUT_USE,
            GAME_EVENT_CONFIRM, steps))
        return false;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        for (slot = 0; slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot)
            if (!replay_inventory_action(
                    input, &game, device, PLEB_INPUT_CONFIRM,
                    GAME_EVENT_EQUIP, steps))
                return false;
        if (game.party[member].weapon !=
                loadout[PLEB_EQUIPMENT_WEAPON] ||
            game.party[member].body !=
                loadout[PLEB_EQUIPMENT_BODY] ||
            game.party[member].head !=
                loadout[PLEB_EQUIPMENT_HEAD] ||
            game.party[member].charm !=
                loadout[PLEB_EQUIPMENT_CHARM])
            return false;
        if (member + 1 < PLEB_PARTY_COUNT &&
            !replay_inventory_action(
                input, &game, device, PLEB_INPUT_RIGHT,
                GAME_EVENT_CURSOR, steps))
            return false;
    }
    if (!game_validate(&game, NULL, 0u)) return false;
    result->inventory_loadouts++;
    result->hash = input_replay_hash_step(
        result->hash,
        (uint32_t)device << 28 |
        (uint32_t)game.party[PLEB_ROLE_KID].weapon << 20 |
        (uint32_t)game.party[PLEB_ROLE_PAL].body << 12 |
        (uint32_t)game.party[PLEB_ROLE_ODDBALL].head << 4 |
        (uint32_t)game.party[PLEB_ROLE_INVENTOR].charm);
    return true;
}

bool pleb_input_replay_test(const char *base_directory,
                            pleb_input_replay_report *report,
                            char *error, size_t error_size)
{
    pleb_input_system input;
    pleb_input_replay_report result = {0};
    pleb_input_action action;
    result.hash = UINT32_C(2166136261);
    if (!base_directory ||
        !pleb_input_init(&input, base_directory, false))
        return input_replay_fail(
            error, error_size,
            "input settings fixture could not initialize");
    pleb_input_set_defaults(&input);
    if (!pleb_input_save_settings(&input)) {
        pleb_input_close(&input);
        return input_replay_fail(
            error, error_size,
            "default input settings could not be stored");
    }
    pleb_input_set_controller_connected(
        &input, true, "Replay Controller");
    for (action = PLEB_INPUT_LEFT;
         action < PLEB_INPUT_ACTION_COUNT;
         action = (pleb_input_action)((int)action + 1)) {
        game_mode mode;
        bool frontend;
        uint32_t context;
        pleb_input_event keyboard;
        pleb_input_event controller;
        pleb_input_route_kind expected =
            action_route_kind(action);
        int menu_index = action_menu_index(action);
        int accessibility_option =
            action_accessibility_option(action);
        if (!action_context(
                action, &mode, &frontend, &context) ||
            !keyboard_translate_action(
                &input, action, mode, frontend, &keyboard)) {
            pleb_input_close(&input);
            return input_replay_fail(
                error, error_size,
                "keyboard action matrix lost a binding");
        }
        result.translations++;
        if (action == PLEB_INPUT_SYSTEM) {
            pleb_input_route route;
            if (!pleb_input_route_event(
                    &input, &keyboard, &route) ||
                input.overlay_page !=
                    PLEB_INPUT_OVERLAY_SYSTEM) {
                pleb_input_close(&input);
                return input_replay_fail(
                    error, error_size,
                    "keyboard system action did not open its menu");
            }
            close_overlay(&input);
        } else if (!route_expected(&input, &keyboard, expected)) {
            pleb_input_close(&input);
            return input_replay_fail(
                error, error_size,
                "keyboard action did not reach its semantic route");
        }
        result.routed_actions++;
        if (accessibility_option >= 0) {
            if (!controller_accessibility_action(
                    &input,
                    (pleb_accessibility_option)
                        accessibility_option,
                    action)) {
                pleb_input_close(&input);
                return input_replay_fail(
                    error, error_size,
                    "controller accessibility menu lost a semantic action");
            }
        } else if (menu_index >= 0) {
            if (!controller_menu_action(
                    &input, menu_index, expected, action)) {
                pleb_input_close(&input);
                return input_replay_fail(
                    error, error_size,
                    "controller system menu lost a semantic action");
            }
        } else {
            if (!controller_translate_action(
                    &input, action, mode, frontend, &controller)) {
                pleb_input_close(&input);
                return input_replay_fail(
                    error, error_size,
                    "controller action matrix lost a binding");
            }
            result.translations++;
            if (action == PLEB_INPUT_SYSTEM) {
                pleb_input_route route;
                if (!pleb_input_route_event(
                        &input, &controller, &route) ||
                    input.overlay_page !=
                        PLEB_INPUT_OVERLAY_SYSTEM) {
                    pleb_input_close(&input);
                    return input_replay_fail(
                        error, error_size,
                        "controller system action did not open its menu");
                }
                close_overlay(&input);
            } else if (!route_expected(
                           &input, &controller, expected)) {
                pleb_input_close(&input);
                return input_replay_fail(
                    error, error_size,
                    "controller action did not reach its semantic route");
            }
        }
        result.routed_actions++;
        result.action_mask |=
            UINT32_C(1) << (unsigned int)action;
        result.context_mask |= context;
        result.hash = input_replay_hash_step(
            result.hash,
            (uint32_t)action |
            (uint32_t)mode << 8 |
            (frontend ? UINT32_C(1) << 16 : 0u) |
            context << 20);
    }
    result.device_mask = UINT32_C(3);
    if (!replay_context_matrix(&input, &result) ||
        !replay_repeat_policy(&input, &result) ||
        !replay_prompts(&input, &result) ||
        !replay_hotplug(&input, &result) ||
        !replay_remapping(
            &input, base_directory, &result) ||
        !replay_timing_input(&input, &result) ||
        !replay_inventory_loadout_device(
            &input, PLEB_INPUT_KEYBOARD, &result) ||
        !replay_inventory_loadout_device(
            &input, PLEB_INPUT_CONTROLLER, &result)) {
        pleb_input_close(&input);
        return input_replay_fail(
            error, error_size,
            "input device policy matrix did not complete");
    }
    result.hash = input_replay_hash_step(
        result.hash, result.action_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.device_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.context_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.repeat_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.prompt_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.hotplug_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.remap_mask);
    result.hash = input_replay_hash_step(
        result.hash, result.timing_mask);
    result.hash = input_replay_hash_step(
        result.hash, (uint32_t)result.translations);
    result.hash = input_replay_hash_step(
        result.hash, (uint32_t)result.routed_actions);
    result.hash = input_replay_hash_step(
        result.hash, (uint32_t)result.timing_samples);
    result.hash = input_replay_hash_step(
        result.hash,
        (uint32_t)result.inventory_keyboard_steps);
    result.hash = input_replay_hash_step(
        result.hash,
        (uint32_t)result.inventory_controller_steps);
    result.hash = input_replay_hash_step(
        result.hash, (uint32_t)result.inventory_loadouts);
    pleb_input_close(&input);
    if (result.action_mask != UINT32_C(0x3fffffff) ||
        result.device_mask != UINT32_C(3) ||
        result.context_mask != INPUT_REPLAY_CONTEXT_ALL ||
        result.repeat_mask != INPUT_REPLAY_REPEAT_ALL ||
        result.prompt_mask != INPUT_REPLAY_PROMPT_ALL ||
        result.hotplug_mask != INPUT_REPLAY_HOTPLUG_ALL ||
        result.remap_mask != INPUT_REPLAY_REMAP_ALL ||
        result.timing_mask != INPUT_REPLAY_TIMING_ALL ||
        result.routed_actions !=
            (int)PLEB_INPUT_ACTION_COUNT * 2 ||
        result.repeat_events != 2 ||
        result.prompt_samples != 5 ||
        result.persistence_roundtrips != 1 ||
        result.timing_samples != 12 ||
        result.inventory_keyboard_steps != 31 ||
        result.inventory_controller_steps != 31 ||
        result.inventory_loadouts != 2 ||
        result.hash != PLEB_INPUT_EXPECTED_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "input replay mismatch actions=%08x devices=%08x "
                "contexts=%08x repeat=%08x prompts=%08x hotplug=%08x "
                "remap=%08x timing=%08x translations=%d routes=%d "
                "repeats=%d prompts=%d persistence=%d timing-samples=%d "
                "inventory-keyboard=%d inventory-controller=%d "
                "inventory-loadouts=%d "
                "hash=%08x",
                result.action_mask, result.device_mask,
                result.context_mask, result.repeat_mask,
                result.prompt_mask, result.hotplug_mask,
                result.remap_mask, result.timing_mask,
                result.translations,
                result.routed_actions, result.repeat_events,
                result.prompt_samples,
                result.persistence_roundtrips,
                result.timing_samples,
                result.inventory_keyboard_steps,
                result.inventory_controller_steps,
                result.inventory_loadouts, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
