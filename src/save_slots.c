#include "save_slots.h"

#include "content.h"

#include <stdio.h>
#include <string.h>

#define SLOT_REPLAY_CREATE UINT32_C(0x00000001)
#define SLOT_REPLAY_LOAD UINT32_C(0x00000002)
#define SLOT_REPLAY_RENAME UINT32_C(0x00000004)
#define SLOT_REPLAY_DELETE UINT32_C(0x00000008)
#define SLOT_REPLAY_CORRUPT UINT32_C(0x00000010)
#define SLOT_REPLAY_ISOLATION UINT32_C(0x00000020)
#define SLOT_REPLAY_NAMES UINT32_C(0x00000040)
#define SLOT_REPLAY_LEGACY UINT32_C(0x00000080)
#define SLOT_REPLAY_ROUNDTRIP UINT32_C(0x00000100)
#define SLOT_REPLAY_ALL UINT32_C(0x000001ff)

static const char *const SLOT_FILENAMES[PLEB_SAVE_SLOT_COUNT] = {
    "campaign-1.save",
    "campaign-2.save",
    "campaign-3.save"
};

static const char *const SAVE_KEYS[PLEB_SAVE_KEY_COUNT] = {
    "A", "B", "C", "D", "E", "F", "G",
    "H", "I", "J", "K", "L", "M", "N",
    "O", "P", "Q", "R", "S", "T", "U",
    "V", "W", "X", "Y", "Z", "ERASE", "DONE"
};

static void slot_status(pleb_save_system *system, const char *text)
{
    if (!system) return;
    (void)snprintf(
        system->status, sizeof system->status, "%s",
        text ? text : "");
}

static bool init_store(kilixstate_store *store, const char *base_directory,
                       const char *filename)
{
    kilixstate_options options;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = filename;
    options.max_payload = GAME_SAVE_BYTES;
    options.base_directory = base_directory;
    return kilixstate_store_init(store, &options) == KILIXSTATE_OK;
}

static pleb_save_action default_action(pleb_save_slot_status status)
{
    if (status == PLEB_SAVE_SLOT_EMPTY) return PLEB_SAVE_ACTION_NEW;
    if (status == PLEB_SAVE_SLOT_READY)
        return PLEB_SAVE_ACTION_CONTINUE;
    return PLEB_SAVE_ACTION_DELETE;
}

static void summarize_ready_slot(pleb_save_slot_summary *summary,
                                 const game_state *game)
{
    int index;
    if (!summary || !game) return;
    (void)memset(summary, 0, sizeof *summary);
    summary->status = PLEB_SAVE_SLOT_READY;
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        (void)snprintf(
            summary->party_names[index],
            sizeof summary->party_names[index], "%s",
            game_custom_party_name(game, index));
    summary->area = game->area;
    summary->story_stage = game->story_stage;
    summary->steps = game->steps;
    summary->campaign_complete = game->campaign_complete;
}

bool game_save_system_refresh(pleb_save_system *system)
{
    int index;
    if (!system || !system->initialized) return false;
    for (index = 0; index < PLEB_SAVE_SLOT_COUNT; ++index) {
        game_state loaded;
        kilixstate_result result;
        (void)memset(&system->slots[index], 0,
                     sizeof system->slots[index]);
        if (!system->store_ready[index]) {
            system->slots[index].status = PLEB_SAVE_SLOT_CORRUPT;
            continue;
        }
        game_init(&loaded);
        result = game_load_store(&system->stores[index], &loaded);
        if (result == KILIXSTATE_OK)
            summarize_ready_slot(&system->slots[index], &loaded);
        else if (result == KILIXSTATE_NOT_FOUND)
            system->slots[index].status = PLEB_SAVE_SLOT_EMPTY;
        else
            system->slots[index].status = PLEB_SAVE_SLOT_CORRUPT;
    }
    if (system->selected_slot < 0 ||
        system->selected_slot >= PLEB_SAVE_SLOT_COUNT)
        system->selected_slot = 0;
    system->action = default_action(
        system->slots[system->selected_slot].status);
    return true;
}

static void import_legacy_save(pleb_save_system *system,
                               const char *base_directory)
{
    kilixstate_store legacy;
    game_state loaded;
    if (!system ||
        system->slots[0].status != PLEB_SAVE_SLOT_EMPTY ||
        !init_store(&legacy, base_directory, "campaign.save"))
        return;
    game_init(&loaded);
    if (game_load_store(&legacy, &loaded) == KILIXSTATE_OK &&
        game_save_store(&system->stores[0], &loaded) == KILIXSTATE_OK) {
        (void)game_save_system_refresh(system);
        slot_status(system, "Imported the earlier campaign into Slot 1.");
    }
    kilixstate_store_close(&legacy);
}

bool game_save_system_init(pleb_save_system *system,
                           const char *base_directory)
{
    int index;
    if (!system) return false;
    (void)memset(system, 0, sizeof *system);
    system->active_slot = -1;
    system->selected_slot = 0;
    system->screen = PLEB_SAVE_SCREEN_SELECT;
    for (index = 0; index < PLEB_SAVE_SLOT_COUNT; ++index) {
        if (!init_store(
                &system->stores[index], base_directory,
                SLOT_FILENAMES[index])) {
            game_save_system_close(system);
            return false;
        }
        system->store_ready[index] = true;
    }
    system->initialized = true;
    if (!game_save_system_refresh(system)) {
        game_save_system_close(system);
        return false;
    }
    import_legacy_save(system, base_directory);
    if (system->status[0] == '\0')
        slot_status(system, "Choose a campaign slot.");
    return true;
}

void game_save_system_close(pleb_save_system *system)
{
    int index;
    if (!system) return;
    for (index = 0; index < PLEB_SAVE_SLOT_COUNT; ++index) {
        if (system->store_ready[index])
            kilixstate_store_close(&system->stores[index]);
        system->store_ready[index] = false;
    }
    system->initialized = false;
}

void game_save_system_open(pleb_save_system *system)
{
    int selected;
    if (!system || !system->initialized) return;
    (void)game_save_system_refresh(system);
    selected =
        system->active_slot >= 0 &&
        system->active_slot < PLEB_SAVE_SLOT_COUNT ?
        system->active_slot : 0;
    system->selected_slot = selected;
    system->screen = PLEB_SAVE_SCREEN_SELECT;
    system->action = default_action(system->slots[selected].status);
    slot_status(system, "Choose a campaign slot.");
}

bool game_save_system_is_playing(const pleb_save_system *system)
{
    return system && system->initialized &&
           system->screen == PLEB_SAVE_SCREEN_PLAYING;
}

static pleb_save_action cycle_action(
    pleb_save_slot_status status, pleb_save_action action, int direction)
{
    if (status == PLEB_SAVE_SLOT_READY) {
        int value = (int)action;
        if (value < (int)PLEB_SAVE_ACTION_CONTINUE ||
            value > (int)PLEB_SAVE_ACTION_DELETE)
            value = (int)PLEB_SAVE_ACTION_CONTINUE;
        value += direction;
        if (value < (int)PLEB_SAVE_ACTION_CONTINUE)
            value = (int)PLEB_SAVE_ACTION_DELETE;
        if (value > (int)PLEB_SAVE_ACTION_DELETE)
            value = (int)PLEB_SAVE_ACTION_CONTINUE;
        return (pleb_save_action)value;
    }
    return default_action(status);
}

static bool load_slot(pleb_save_system *system, game_state *game, int slot)
{
    game_state loaded;
    if (!system || !game || slot < 0 ||
        slot >= PLEB_SAVE_SLOT_COUNT ||
        system->slots[slot].status != PLEB_SAVE_SLOT_READY)
        return false;
    game_init(&loaded);
    if (game_load_store(&system->stores[slot], &loaded) !=
        KILIXSTATE_OK)
        return false;
    *game = loaded;
    return true;
}

game_event game_save_system_save_active(pleb_save_system *system,
                                        const game_state *game)
{
    kilixstate_result result;
    if (!system || !system->initialized || !game ||
        system->active_slot < 0 ||
        system->active_slot >= PLEB_SAVE_SLOT_COUNT)
        return GAME_EVENT_ERROR;
    result = game_save_store(
        &system->stores[system->active_slot], game);
    if (result != KILIXSTATE_OK) {
        slot_status(system, "The active slot could not be saved.");
        return GAME_EVENT_ERROR;
    }
    (void)game_save_system_refresh(system);
    slot_status(system, "Active slot saved.");
    return GAME_EVENT_SAVE;
}

game_event game_save_system_load_active(pleb_save_system *system,
                                        game_state *game)
{
    if (!system || system->active_slot < 0 ||
        !load_slot(system, game, system->active_slot)) {
        slot_status(system, "The active slot could not be loaded.");
        return GAME_EVENT_ERROR;
    }
    slot_status(system, "Active slot loaded.");
    return GAME_EVENT_CONFIRM;
}

static void begin_naming(pleb_save_system *system, game_state *game,
                         bool rename_existing)
{
    if (!system || !game) return;
    system->screen = PLEB_SAVE_SCREEN_NAMING;
    system->name_member = 0;
    system->keyboard_cursor = PLEB_SAVE_KEY_COUNT - 1;
    system->rename_existing = rename_existing;
    slot_status(
        system,
        rename_existing ?
        "Rename each party role; DONE advances." :
        "Name each party role; DONE advances.");
}

static game_event select_confirm(pleb_save_system *system,
                                 game_state *game)
{
    int slot = system->selected_slot;
    pleb_save_slot_status status = system->slots[slot].status;
    if (system->action == PLEB_SAVE_ACTION_NEW &&
        status == PLEB_SAVE_SLOT_EMPTY) {
        game_init(game);
        begin_naming(system, game, false);
        return GAME_EVENT_CONFIRM;
    }
    if (system->action == PLEB_SAVE_ACTION_CONTINUE &&
        status == PLEB_SAVE_SLOT_READY) {
        if (!load_slot(system, game, slot)) {
            (void)game_save_system_refresh(system);
            slot_status(system, "That slot could not be loaded.");
            return GAME_EVENT_ERROR;
        }
        system->active_slot = slot;
        system->screen = PLEB_SAVE_SCREEN_PLAYING;
        slot_status(system, "Campaign resumed.");
        return GAME_EVENT_CONFIRM;
    }
    if (system->action == PLEB_SAVE_ACTION_RENAME &&
        status == PLEB_SAVE_SLOT_READY) {
        if (!load_slot(system, game, slot)) {
            (void)game_save_system_refresh(system);
            slot_status(system, "That slot could not be renamed.");
            return GAME_EVENT_ERROR;
        }
        begin_naming(system, game, true);
        return GAME_EVENT_CONFIRM;
    }
    if (system->action == PLEB_SAVE_ACTION_DELETE &&
        status != PLEB_SAVE_SLOT_EMPTY) {
        system->screen = PLEB_SAVE_SCREEN_DELETE_CONFIRM;
        slot_status(system, "Confirm deletion; Cancel keeps the slot.");
        return GAME_EVENT_NOTICE;
    }
    slot_status(system, "That slot action is unavailable.");
    return GAME_EVENT_ERROR;
}

static game_event apply_select_control(pleb_save_system *system,
                                       game_state *game,
                                       pleb_control control)
{
    if (control == PLEB_CONTROL_UP ||
        control == PLEB_CONTROL_DOWN) {
        int direction = control == PLEB_CONTROL_UP ? -1 : 1;
        system->selected_slot =
            (system->selected_slot + direction +
             PLEB_SAVE_SLOT_COUNT) % PLEB_SAVE_SLOT_COUNT;
        system->action = default_action(
            system->slots[system->selected_slot].status);
        slot_status(system, "Slot selected.");
        return GAME_EVENT_CONFIRM;
    }
    if (control == PLEB_CONTROL_LEFT ||
        control == PLEB_CONTROL_RIGHT) {
        int direction = control == PLEB_CONTROL_LEFT ? -1 : 1;
        system->action = cycle_action(
            system->slots[system->selected_slot].status,
            system->action, direction);
        slot_status(system, "Slot action selected.");
        return GAME_EVENT_CONFIRM;
    }
    if (control == PLEB_CONTROL_CONFIRM)
        return select_confirm(system, game);
    if (control == PLEB_CONTROL_CANCEL &&
        system->active_slot >= 0 &&
        load_slot(system, game, system->active_slot)) {
        system->screen = PLEB_SAVE_SCREEN_PLAYING;
        slot_status(system, "Returned to the active campaign.");
        return GAME_EVENT_CANCEL;
    }
    return GAME_EVENT_NONE;
}

static void move_keyboard(pleb_save_system *system, pleb_control control)
{
    int row = system->keyboard_cursor / PLEB_SAVE_KEY_COLUMNS;
    int column = system->keyboard_cursor % PLEB_SAVE_KEY_COLUMNS;
    int rows = PLEB_SAVE_KEY_COUNT / PLEB_SAVE_KEY_COLUMNS;
    if (control == PLEB_CONTROL_LEFT)
        column = (column + PLEB_SAVE_KEY_COLUMNS - 1) %
                 PLEB_SAVE_KEY_COLUMNS;
    else if (control == PLEB_CONTROL_RIGHT)
        column = (column + 1) % PLEB_SAVE_KEY_COLUMNS;
    else if (control == PLEB_CONTROL_UP)
        row = (row + rows - 1) % rows;
    else if (control == PLEB_CONTROL_DOWN)
        row = (row + 1) % rows;
    system->keyboard_cursor = row * PLEB_SAVE_KEY_COLUMNS + column;
}

static game_event finish_naming(pleb_save_system *system,
                                game_state *game)
{
    int slot = system->selected_slot;
    if (system->name_member + 1 < PLEB_PARTY_COUNT) {
        system->name_member++;
        system->keyboard_cursor = PLEB_SAVE_KEY_COUNT - 1;
        slot_status(system, "Name accepted; continue to the next role.");
        return GAME_EVENT_CONFIRM;
    }
    if (game_save_store(&system->stores[slot], game) != KILIXSTATE_OK) {
        slot_status(system, "The named campaign could not be saved.");
        return GAME_EVENT_ERROR;
    }
    (void)game_save_system_refresh(system);
    if (system->rename_existing) {
        system->screen = PLEB_SAVE_SCREEN_SELECT;
        system->selected_slot = slot;
        system->action = PLEB_SAVE_ACTION_CONTINUE;
        slot_status(system, "Party names updated without changing progress.");
    } else {
        system->active_slot = slot;
        system->screen = PLEB_SAVE_SCREEN_PLAYING;
        slot_status(system, "New campaign created and saved.");
    }
    return GAME_EVENT_SAVE;
}

static game_event apply_naming_control(pleb_save_system *system,
                                       game_state *game,
                                       pleb_control control)
{
    char *name = game->party_names[system->name_member];
    size_t length = strlen(name);
    if (control == PLEB_CONTROL_LEFT ||
        control == PLEB_CONTROL_RIGHT ||
        control == PLEB_CONTROL_UP ||
        control == PLEB_CONTROL_DOWN) {
        move_keyboard(system, control);
        return GAME_EVENT_CONFIRM;
    }
    if (control == PLEB_CONTROL_CANCEL) {
        (void)game_save_system_refresh(system);
        system->screen = PLEB_SAVE_SCREEN_SELECT;
        system->action = default_action(
            system->slots[system->selected_slot].status);
        slot_status(system, "Naming canceled; no slot data changed.");
        return GAME_EVENT_CANCEL;
    }
    if (control != PLEB_CONTROL_CONFIRM) return GAME_EVENT_NONE;
    if (system->keyboard_cursor < 26) {
        char value;
        if (length >= PLEB_PARTY_NAME_MAX) {
            slot_status(system, "That name is already at its limit.");
            return GAME_EVENT_ERROR;
        }
        value = (char)('A' + system->keyboard_cursor);
        if (length > 0u)
            value = (char)(value - 'A' + 'a');
        name[length] = value;
        name[length + 1u] = '\0';
        slot_status(system, "Letter added.");
        return GAME_EVENT_CONFIRM;
    }
    if (system->keyboard_cursor == 26) {
        if (length == 0u) {
            slot_status(system, "The name is already empty.");
            return GAME_EVENT_ERROR;
        }
        name[length - 1u] = '\0';
        slot_status(system, "Letter erased.");
        return GAME_EVENT_CANCEL;
    }
    if (!game_party_name_is_valid(name)) {
        slot_status(system, "Enter at least one letter before DONE.");
        return GAME_EVENT_ERROR;
    }
    return finish_naming(system, game);
}

static game_event apply_delete_control(pleb_save_system *system,
                                       pleb_control control)
{
    int slot = system->selected_slot;
    if (control == PLEB_CONTROL_CANCEL) {
        system->screen = PLEB_SAVE_SCREEN_SELECT;
        system->action = default_action(system->slots[slot].status);
        slot_status(system, "Deletion canceled.");
        return GAME_EVENT_CANCEL;
    }
    if (control != PLEB_CONTROL_CONFIRM) return GAME_EVENT_NONE;
    {
        kilixstate_result result =
            kilixstate_remove(&system->stores[slot]);
        if (result != KILIXSTATE_OK &&
            result != KILIXSTATE_NOT_FOUND) {
            slot_status(system, "That slot could not be deleted.");
            return GAME_EVENT_ERROR;
        }
    }
    if (system->active_slot == slot) system->active_slot = -1;
    (void)game_save_system_refresh(system);
    system->selected_slot = slot;
    system->screen = PLEB_SAVE_SCREEN_SELECT;
    system->action = PLEB_SAVE_ACTION_NEW;
    slot_status(system, "Slot deleted.");
    return GAME_EVENT_CANCEL;
}

game_event game_save_system_apply_control(pleb_save_system *system,
                                          game_state *game,
                                          pleb_control control)
{
    if (!system || !system->initialized || !game ||
        control < PLEB_CONTROL_LEFT ||
        control >= PLEB_CONTROL_COUNT)
        return GAME_EVENT_ERROR;
    if (system->screen == PLEB_SAVE_SCREEN_SELECT)
        return apply_select_control(system, game, control);
    if (system->screen == PLEB_SAVE_SCREEN_NAMING)
        return apply_naming_control(system, game, control);
    if (system->screen == PLEB_SAVE_SCREEN_DELETE_CONFIRM)
        return apply_delete_control(system, control);
    return GAME_EVENT_NONE;
}

const char *game_save_system_action_label(const pleb_save_system *system)
{
    if (!system) return "?";
    switch (system->action) {
    case PLEB_SAVE_ACTION_NEW: return "NEW";
    case PLEB_SAVE_ACTION_CONTINUE: return "CONTINUE";
    case PLEB_SAVE_ACTION_RENAME: return "RENAME PARTY";
    case PLEB_SAVE_ACTION_DELETE: return "DELETE";
    }
    return "?";
}

const char *game_save_keyboard_label(int index)
{
    return index >= 0 && index < PLEB_SAVE_KEY_COUNT ?
           SAVE_KEYS[index] : "?";
}

static bool replay_fail(char *error, size_t error_size,
                        const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static uint32_t replay_hash(uint32_t hash, uint32_t value)
{
    hash ^= value;
    hash *= UINT32_C(16777619);
    return hash;
}

static bool remove_test_entry(const char *base_directory,
                              const char *filename)
{
    kilixstate_store store;
    kilixstate_result result;
    if (!init_store(&store, base_directory, filename)) return false;
    result = kilixstate_remove(&store);
    kilixstate_store_close(&store);
    return result == KILIXSTATE_OK || result == KILIXSTATE_NOT_FOUND;
}

static bool clear_test_entries(const char *base_directory)
{
    int index;
    for (index = 0; index < PLEB_SAVE_SLOT_COUNT; ++index)
        if (!remove_test_entry(
                base_directory, SLOT_FILENAMES[index]))
            return false;
    return remove_test_entry(base_directory, "campaign.save");
}

static game_event replay_control(
    pleb_save_system *system, game_state *game, pleb_control control,
    pleb_save_slot_replay_report *report)
{
    game_event event =
        game_save_system_apply_control(system, game, control);
    report->controller_actions++;
    report->hash = replay_hash(
        report->hash,
        (uint32_t)(unsigned int)control |
        (uint32_t)(unsigned int)event << 8);
    return event;
}

static bool move_key_for_replay(
    pleb_save_system *system, game_state *game, int target,
    pleb_save_slot_replay_report *report)
{
    int guard = 0;
    while (system->keyboard_cursor != target && guard++ < 16) {
        int current_row =
            system->keyboard_cursor / PLEB_SAVE_KEY_COLUMNS;
        int current_column =
            system->keyboard_cursor % PLEB_SAVE_KEY_COLUMNS;
        int target_row = target / PLEB_SAVE_KEY_COLUMNS;
        int target_column = target % PLEB_SAVE_KEY_COLUMNS;
        pleb_control control;
        if (current_column != target_column)
            control = current_column < target_column ?
                      PLEB_CONTROL_RIGHT : PLEB_CONTROL_LEFT;
        else
            control = current_row < target_row ?
                      PLEB_CONTROL_DOWN : PLEB_CONTROL_UP;
        (void)replay_control(system, game, control, report);
    }
    return system->keyboard_cursor == target;
}

static bool enter_name_for_replay(
    pleb_save_system *system, game_state *game, const char *name,
    pleb_save_slot_replay_report *report)
{
    size_t index;
    size_t existing =
        strlen(game->party_names[system->name_member]);
    if (!move_key_for_replay(system, game, 26, report))
        return false;
    for (index = 0u; index < existing; ++index)
        if (replay_control(
                system, game, PLEB_CONTROL_CONFIRM, report) ==
            GAME_EVENT_ERROR)
            return false;
    for (index = 0u; name[index] != '\0'; ++index) {
        char value = name[index];
        int key;
        if (value >= 'a' && value <= 'z')
            value = (char)(value - 'a' + 'A');
        key = (int)(value - 'A');
        if (key < 0 || key >= 26 ||
            !move_key_for_replay(system, game, key, report) ||
            replay_control(
                system, game, PLEB_CONTROL_CONFIRM, report) ==
            GAME_EVENT_ERROR)
            return false;
    }
    return move_key_for_replay(
               system, game, PLEB_SAVE_KEY_COUNT - 1, report) &&
           replay_control(
               system, game, PLEB_CONTROL_CONFIRM, report) !=
               GAME_EVENT_ERROR;
}

static bool enter_party_for_replay(
    pleb_save_system *system, game_state *game,
    const char *const names[PLEB_PARTY_COUNT],
    pleb_save_slot_replay_report *report)
{
    int member;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (system->screen != PLEB_SAVE_SCREEN_NAMING ||
            system->name_member != member ||
            !enter_name_for_replay(
                system, game, names[member], report))
            return false;
    return true;
}

bool game_save_slot_replay_test(const char *base_directory,
                                pleb_save_slot_replay_report *report,
                                char *error, size_t error_size)
{
    static const char *const first_names[PLEB_PARTY_COUNT] = {
        "Ace", "Bea", "Cy", "Dex"
    };
    static const char *const second_names[PLEB_PARTY_COUNT] = {
        "Eve", "Fox", "Gia", "Hex"
    };
    static const char *const renamed[PLEB_PARTY_COUNT] = {
        "Ivy", "Jax", "Koa", "Luz"
    };
    pleb_save_slot_replay_report result = {0};
    pleb_save_system system;
    game_state game;
    game_state restored;
    game_state legacy_game;
    kilixstate_store legacy;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    const uint8_t corrupt_bytes[] = {1u, 3u, 3u, 7u};
    int member;

    result.hash = UINT32_C(2166136261);
    if (!base_directory || base_directory[0] != '/' || !report)
        return replay_fail(error, error_size,
                           "slot replay needs an absolute test directory");
    if (!clear_test_entries(base_directory))
        return replay_fail(error, error_size,
                           "slot replay could not clear its test entries");
    game_init(&game);
    if (!game_save_system_init(&system, base_directory))
        return replay_fail(error, error_size,
                           "slot system initialization failed");

    if (replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        !enter_party_for_replay(
            &system, &game, first_names, &result) ||
        !game_save_system_is_playing(&system) ||
        system.active_slot != 0) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "controller-only Slot 1 creation failed");
    }
    result.creates++;
    result.saves++;
    result.coverage_mask |=
        SLOT_REPLAY_CREATE | SLOT_REPLAY_NAMES;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (strcmp(
                game_custom_party_name(&game, member),
                first_names[member]) != 0) {
            game_save_system_close(&system);
            return replay_fail(error, error_size,
                               "created party name did not reach runtime");
        }
    restored = game;
    restored.player_x = PLEB_OBJECTS[3].x;
    restored.player_y = PLEB_OBJECTS[3].y;
    if (game_action(&restored) != GAME_EVENT_DIALOGUE ||
        strstr(restored.message, "Ace") == NULL ||
        strstr(restored.message, "Pip") != NULL) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "custom name did not reach authored dialogue");
    }
    restored.mode = GAME_MODE_WORLD;
    restored.return_mode = GAME_MODE_WORLD;
    restored.selected_party = 0;
    if (game_toggle_formation(&restored) != GAME_EVENT_CONFIRM ||
        game_formation_move(&restored, 0, 1) != GAME_EVENT_CONFIRM ||
        strstr(restored.message, "Bea") == NULL ||
        strstr(restored.message, "Mo") != NULL) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "custom name did not reach runtime status text");
    }
    game.story_stage = 5;
    game.steps = UINT32_C(111);
    game.cash = 71;
    if (game_save_system_save_active(&system, &game) !=
        GAME_EVENT_SAVE) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "Slot 1 progress save failed");
    }
    result.saves++;

    game_save_system_open(&system);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_DOWN, &result);
    if (system.selected_slot != 1 ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        !enter_party_for_replay(
            &system, &game, second_names, &result) ||
        system.active_slot != 1) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "controller-only Slot 2 creation failed");
    }
    result.creates++;
    result.saves++;
    game.story_stage = 3;
    game.steps = UINT32_C(222);
    game.cash = 29;
    if (game_save_system_save_active(&system, &game) !=
        GAME_EVENT_SAVE) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "Slot 2 progress save failed");
    }
    result.saves++;

    game_save_system_open(&system);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_UP, &result);
    if (system.selected_slot != 0 ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        system.active_slot != 0 ||
        game.story_stage != 5 || game.steps != UINT32_C(111) ||
        game.cash != 71 ||
        strcmp(game_custom_party_name(&game, 0), "Ace") != 0) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "slot load or isolation failed");
    }
    result.loads++;
    result.coverage_mask |=
        SLOT_REPLAY_LOAD | SLOT_REPLAY_ISOLATION;

    game_save_system_open(&system);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_RIGHT, &result);
    if (system.action != PLEB_SAVE_ACTION_RENAME ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        !enter_party_for_replay(
            &system, &game, renamed, &result) ||
        system.screen != PLEB_SAVE_SCREEN_SELECT ||
        strcmp(system.slots[0].party_names[0], "Ivy") != 0) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "controller-only party rename failed");
    }
    result.renames++;
    result.saves++;
    result.coverage_mask |= SLOT_REPLAY_RENAME;
    if (replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        game.story_stage != 5 || game.steps != UINT32_C(111) ||
        game.cash != 71 ||
        strcmp(game_custom_party_name(&game, 0), "Ivy") != 0) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "rename changed progress or failed to reload");
    }
    result.loads++;

    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "named v20 state did not round trip exactly");
    }
    result.roundtrips++;
    result.coverage_mask |= SLOT_REPLAY_ROUNDTRIP;
    result.hash = replay_hash(
        result.hash, kilixstate_crc32(payload, sizeof payload));

    game_save_system_open(&system);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_DOWN, &result);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_RIGHT, &result);
    (void)replay_control(
        &system, &game, PLEB_CONTROL_RIGHT, &result);
    if (system.action != PLEB_SAVE_ACTION_DELETE ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        system.screen != PLEB_SAVE_SCREEN_DELETE_CONFIRM ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        system.slots[1].status != PLEB_SAVE_SLOT_EMPTY) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "controller-only slot deletion failed");
    }
    result.deletes++;
    result.coverage_mask |= SLOT_REPLAY_DELETE;

    if (kilixstate_save(
            &system.stores[2], corrupt_bytes,
            sizeof corrupt_bytes) != KILIXSTATE_OK ||
        !game_save_system_refresh(&system) ||
        system.slots[2].status != PLEB_SAVE_SLOT_CORRUPT) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "corrupt slot was not isolated");
    }
    result.corruptions++;
    result.coverage_mask |= SLOT_REPLAY_CORRUPT;
    system.selected_slot = 2;
    system.action = PLEB_SAVE_ACTION_DELETE;
    if (replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        replay_control(
            &system, &game, PLEB_CONTROL_CONFIRM, &result) ==
            GAME_EVENT_ERROR ||
        system.slots[2].status != PLEB_SAVE_SLOT_EMPTY) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "corrupt slot could not be deleted safely");
    }
    result.deletes++;

    game_save_system_close(&system);
    if (!clear_test_entries(base_directory) ||
        !init_store(&legacy, base_directory, "campaign.save")) {
        return replay_fail(error, error_size,
                           "legacy import fixture setup failed");
    }
    game_init(&legacy_game);
    (void)game_set_party_name(&legacy_game, 0, "Mira");
    (void)game_set_party_name(&legacy_game, 1, "Nox");
    (void)game_set_party_name(&legacy_game, 2, "Ona");
    (void)game_set_party_name(&legacy_game, 3, "Paz");
    legacy_game.story_stage = 7;
    legacy_game.steps = UINT32_C(333);
    if (game_save_store(&legacy, &legacy_game) != KILIXSTATE_OK) {
        kilixstate_store_close(&legacy);
        return replay_fail(error, error_size,
                           "legacy import fixture could not be stored");
    }
    kilixstate_store_close(&legacy);
    if (!game_save_system_init(&system, base_directory)) {
        return replay_fail(error, error_size,
                           "slot system could not reopen for import");
    }
    if (system.slots[0].status != PLEB_SAVE_SLOT_READY ||
        strcmp(system.slots[0].party_names[0], "Mira") != 0 ||
        system.slots[0].story_stage != 7 ||
        system.slots[0].steps != UINT32_C(333)) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "earlier single save was not imported");
    }
    result.migrations++;
    result.coverage_mask |= SLOT_REPLAY_LEGACY;
    result.hash = replay_hash(
        result.hash,
        (uint32_t)(unsigned int)result.controller_actions);
    result.hash = replay_hash(result.hash, result.coverage_mask);
    result.hash = replay_hash(
        result.hash,
        (uint32_t)(unsigned int)(
            result.creates + result.loads + result.saves +
            result.renames + result.deletes +
            result.corruptions + result.migrations +
            result.roundtrips));
    if (result.coverage_mask != SLOT_REPLAY_ALL) {
        game_save_system_close(&system);
        return replay_fail(error, error_size,
                           "slot replay coverage is incomplete");
    }
    *report = result;
    game_save_system_close(&system);
    if (!clear_test_entries(base_directory))
        return replay_fail(error, error_size,
                           "slot replay cleanup failed");
    return true;
}
