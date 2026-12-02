#include "frontend.h"

#include "content.h"

#include <stdio.h>
#include <string.h>

/* Title layer above the slot screens: a title menu, a settings page, a
 * four-page how-to-play, a lifetime records page and an attract demo that
 * starts after the title has been idle. Records and the chosen difficulty
 * persist in a small profile store beside the settings. */

#define PROFILE_VERSION UINT32_C(1)
#define PROFILE_SAVE_INTERVAL (GAME_UPDATE_HZ * 10u)
#define DEMO_STRIDE_TICKS 7u
#define DEMO_ENCOUNTER_TICKS (GAME_UPDATE_HZ * 11u)
#define DEMO_COMMAND_TICKS 16u

static const char *const TITLE_ITEMS[PLEB_TITLE_ITEM_COUNT] = {
    "Continue",
    "Campaigns",
    "Settings",
    "How to Play",
    "Records",
    "Quit"
};

static const char *const SETTINGS_ITEMS[PLEB_SETTINGS_ITEM_COUNT] = {
    "Difficulty",
    "Master volume",
    "Music volume",
    "Effects volume",
    "Text speed",
    "Reduced motion",
    "Accessibility options",
    "Remap controls",
    "Back"
};

static const char *const DIFFICULTY_NAMES[PLEB_DIFFICULTY_COUNT] = {
    "Standard",
    "Relaxed",
    "Hard"
};

static void put_u32(uint8_t *bytes, size_t offset, uint32_t value)
{
    bytes[offset] = (uint8_t)(value & 0xffu);
    bytes[offset + 1u] = (uint8_t)((value >> 8) & 0xffu);
    bytes[offset + 2u] = (uint8_t)((value >> 16) & 0xffu);
    bytes[offset + 3u] = (uint8_t)((value >> 24) & 0xffu);
}

static uint32_t get_u32(const uint8_t *bytes, size_t offset)
{
    return (uint32_t)bytes[offset] |
           (uint32_t)bytes[offset + 1u] << 8 |
           (uint32_t)bytes[offset + 2u] << 16 |
           (uint32_t)bytes[offset + 3u] << 24;
}

static void encode_profile(const pleb_records *records,
                           uint8_t payload[PLEB_FRONTEND_PROFILE_BYTES])
{
    size_t offset = 12u;
    (void)memset(payload, 0, PLEB_FRONTEND_PROFILE_BYTES);
    (void)memcpy(payload, "PBPR", 4u);
    put_u32(payload, 4u, PROFILE_VERSION);
    put_u32(payload, 8u, PLEB_FRONTEND_PROFILE_BYTES);
    put_u32(payload, offset, records->battles_won); offset += 4u;
    put_u32(payload, offset, records->peaceful_wins); offset += 4u;
    put_u32(payload, offset, records->bosses_defeated); offset += 4u;
    put_u32(payload, offset, records->parties_defeated); offset += 4u;
    put_u32(payload, offset, records->completions); offset += 4u;
    put_u32(payload, offset, records->best_completion_seconds); offset += 4u;
    put_u32(payload, offset, records->play_seconds); offset += 4u;
    put_u32(payload, offset, records->highest_level); offset += 4u;
    put_u32(payload, offset, records->most_steps); offset += 4u;
    for (int slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot) {
        put_u32(payload, offset, records->slot_seconds[slot]);
        offset += 4u;
    }
    payload[offset++] = (uint8_t)(records->last_slot + 1);
    payload[offset] = (uint8_t)records->difficulty;
}

static bool decode_profile(pleb_records *records, const uint8_t *payload,
                           size_t size)
{
    pleb_records restored;
    size_t offset = 12u;
    if (!records || !payload || size != PLEB_FRONTEND_PROFILE_BYTES ||
        memcmp(payload, "PBPR", 4u) != 0 ||
        get_u32(payload, 4u) != PROFILE_VERSION ||
        get_u32(payload, 8u) != PLEB_FRONTEND_PROFILE_BYTES)
        return false;
    (void)memset(&restored, 0, sizeof restored);
    restored.battles_won = get_u32(payload, offset); offset += 4u;
    restored.peaceful_wins = get_u32(payload, offset); offset += 4u;
    restored.bosses_defeated = get_u32(payload, offset); offset += 4u;
    restored.parties_defeated = get_u32(payload, offset); offset += 4u;
    restored.completions = get_u32(payload, offset); offset += 4u;
    restored.best_completion_seconds = get_u32(payload, offset); offset += 4u;
    restored.play_seconds = get_u32(payload, offset); offset += 4u;
    restored.highest_level = get_u32(payload, offset); offset += 4u;
    restored.most_steps = get_u32(payload, offset); offset += 4u;
    for (int slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot) {
        restored.slot_seconds[slot] = get_u32(payload, offset);
        offset += 4u;
    }
    if (payload[offset] > PLEB_SAVE_SLOT_COUNT ||
        payload[offset + 1u] >= PLEB_DIFFICULTY_COUNT)
        return false;
    restored.last_slot = (int)payload[offset] - 1;
    restored.difficulty = (pleb_difficulty)payload[offset + 1u];
    for (size_t index = offset + 2u; index < PLEB_FRONTEND_PROFILE_BYTES;
         ++index)
        if (payload[index] != 0u) return false;
    *records = restored;
    return true;
}

static void frontend_status(pleb_frontend *frontend, const char *text)
{
    (void)snprintf(frontend->status, sizeof frontend->status, "%s", text);
}

bool pleb_frontend_init(pleb_frontend *frontend, const char *base_directory)
{
    kilixstate_options options;
    uint8_t payload[PLEB_FRONTEND_PROFILE_BYTES];
    size_t size = 0u;
    kilixstate_result result;
    if (!frontend) return false;
    (void)memset(frontend, 0, sizeof *frontend);
    frontend->records.last_slot = -1;
    frontend->observed_slot = -1;
    frontend->screen = PLEB_FRONTEND_TITLE;
    frontend_status(frontend, "");
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "profile-records.save";
    options.base_directory = base_directory;
    options.max_payload = PLEB_FRONTEND_PROFILE_BYTES;
    if (kilixstate_store_init(&frontend->store, &options) != KILIXSTATE_OK)
        return true; /* records simply stay in memory */
    frontend->store_ready = true;
    result = kilixstate_load(&frontend->store, payload, sizeof payload,
                             &size);
    if (result == KILIXSTATE_OK &&
        !decode_profile(&frontend->records, payload, size))
        frontend_status(frontend, "Records were unreadable and restarted.");
    return true;
}

bool pleb_frontend_save(pleb_frontend *frontend)
{
    uint8_t payload[PLEB_FRONTEND_PROFILE_BYTES];
    if (!frontend || !frontend->store_ready) return false;
    encode_profile(&frontend->records, payload);
    if (kilixstate_save(&frontend->store, payload, sizeof payload) !=
        KILIXSTATE_OK)
        return false;
    frontend->dirty = false;
    return true;
}

void pleb_frontend_close(pleb_frontend *frontend)
{
    if (!frontend) return;
    if (frontend->dirty) (void)pleb_frontend_save(frontend);
    if (frontend->store_ready) kilixstate_store_close(&frontend->store);
    frontend->store_ready = false;
}

bool pleb_frontend_owns_screen(const pleb_frontend *frontend,
                               const pleb_save_system *saves)
{
    if (!frontend) return false;
    if (saves && saves->initialized && game_save_system_is_playing(saves))
        return false;
    return frontend->screen != PLEB_FRONTEND_SLOTS;
}

bool pleb_frontend_continue_available(const pleb_save_system *saves)
{
    if (!saves || !saves->initialized) return false;
    for (int slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot)
        if (saves->slots[slot].status == PLEB_SAVE_SLOT_READY) return true;
    return false;
}

int pleb_frontend_continue_slot(const pleb_frontend *frontend,
                                const pleb_save_system *saves)
{
    int preferred;
    if (!saves || !saves->initialized) return -1;
    preferred = saves->active_slot >= 0 ? saves->active_slot :
                frontend ? frontend->records.last_slot : -1;
    if (preferred >= 0 && preferred < PLEB_SAVE_SLOT_COUNT &&
        saves->slots[preferred].status == PLEB_SAVE_SLOT_READY)
        return preferred;
    for (int slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot)
        if (saves->slots[slot].status == PLEB_SAVE_SLOT_READY) return slot;
    return -1;
}

const char *pleb_frontend_title_item_name(int item)
{
    return item >= 0 && item < PLEB_TITLE_ITEM_COUNT ? TITLE_ITEMS[item] : "?";
}

const char *pleb_frontend_settings_item_name(int item)
{
    return item >= 0 && item < PLEB_SETTINGS_ITEM_COUNT ?
           SETTINGS_ITEMS[item] : "?";
}

const char *pleb_difficulty_name(pleb_difficulty difficulty)
{
    return difficulty >= 0 && difficulty < PLEB_DIFFICULTY_COUNT ?
           DIFFICULTY_NAMES[difficulty] : "?";
}

void pleb_frontend_settings_value(const pleb_frontend *frontend,
                                  const pleb_input_system *input, int item,
                                  char *value, size_t value_size)
{
    const pleb_accessibility_settings *settings =
        input ? &input->accessibility.settings : NULL;
    if (!value || value_size == 0u) return;
    value[0] = '\0';
    switch (item) {
    case PLEB_SETTINGS_DIFFICULTY:
        (void)snprintf(value, value_size, "%s",
                       pleb_difficulty_name(frontend ?
                           frontend->records.difficulty :
                           PLEB_DIFFICULTY_STANDARD));
        break;
    case PLEB_SETTINGS_MASTER_VOLUME:
        if (settings)
            pleb_accessibility_option_value(
                settings, PLEB_ACCESS_MASTER_VOLUME, value, value_size);
        break;
    case PLEB_SETTINGS_MUSIC_VOLUME:
        if (settings)
            pleb_accessibility_option_value(
                settings, PLEB_ACCESS_MUSIC_VOLUME, value, value_size);
        break;
    case PLEB_SETTINGS_EFFECTS_VOLUME:
        if (settings)
            pleb_accessibility_option_value(
                settings, PLEB_ACCESS_EFFECTS_VOLUME, value, value_size);
        break;
    case PLEB_SETTINGS_TEXT_SPEED:
        if (settings)
            pleb_accessibility_option_value(
                settings, PLEB_ACCESS_TEXT_SPEED, value, value_size);
        break;
    case PLEB_SETTINGS_REDUCED_MOTION:
        if (settings)
            pleb_accessibility_option_value(
                settings, PLEB_ACCESS_REDUCED_MOTION, value, value_size);
        break;
    default:
        break;
    }
}

static void reset_idle(pleb_frontend *frontend)
{
    frontend->idle_ticks = 0u;
}

static void set_screen(pleb_frontend *frontend, pleb_frontend_screen screen)
{
    frontend->screen = screen;
    frontend->screen_ticks = 0u;
    reset_idle(frontend);
}

void pleb_frontend_return_to_title(pleb_frontend *frontend)
{
    if (!frontend) return;
    set_screen(frontend, PLEB_FRONTEND_TITLE);
}

bool pleb_frontend_wake(pleb_frontend *frontend)
{
    if (!frontend) return false;
    reset_idle(frontend);
    if (frontend->screen != PLEB_FRONTEND_ATTRACT) return false;
    set_screen(frontend, PLEB_FRONTEND_TITLE);
    return true;
}

bool pleb_frontend_slots_cancel(pleb_frontend *frontend,
                                const pleb_save_system *saves)
{
    if (!frontend || !saves || frontend->screen != PLEB_FRONTEND_SLOTS ||
        saves->screen != PLEB_SAVE_SCREEN_SELECT)
        return false;
    set_screen(frontend, PLEB_FRONTEND_TITLE);
    return true;
}

static int wrap_index(int value, int count)
{
    return (value % count + count) % count;
}

static game_event title_confirm(pleb_frontend *frontend,
                                pleb_save_system *saves, game_state *game)
{
    switch (frontend->title_cursor) {
    case PLEB_TITLE_CONTINUE: {
        int slot = pleb_frontend_continue_slot(frontend, saves);
        game_event result;
        if (slot < 0) {
            frontend_status(frontend, "No campaign to continue yet.");
            return GAME_EVENT_ERROR;
        }
        game_save_system_open(saves);
        saves->selected_slot = slot;
        saves->action = PLEB_SAVE_ACTION_CONTINUE;
        result = game_save_system_apply_control(saves, game,
                                                PLEB_CONTROL_CONFIRM);
        if (!game_save_system_is_playing(saves)) {
            set_screen(frontend, PLEB_FRONTEND_SLOTS);
            return result;
        }
        frontend->records.last_slot = slot;
        frontend->dirty = true;
        set_screen(frontend, PLEB_FRONTEND_SLOTS);
        return result;
    }
    case PLEB_TITLE_CAMPAIGNS:
        if (!saves || !saves->initialized) {
            frontend_status(frontend, "Campaign storage is unavailable.");
            return GAME_EVENT_ERROR;
        }
        game_save_system_open(saves);
        set_screen(frontend, PLEB_FRONTEND_SLOTS);
        return GAME_EVENT_CONFIRM;
    case PLEB_TITLE_SETTINGS:
        set_screen(frontend, PLEB_FRONTEND_SETTINGS);
        return GAME_EVENT_CONFIRM;
    case PLEB_TITLE_HELP:
        frontend->help_page = 0;
        set_screen(frontend, PLEB_FRONTEND_HELP);
        return GAME_EVENT_CONFIRM;
    case PLEB_TITLE_RECORDS:
        set_screen(frontend, PLEB_FRONTEND_RECORDS);
        return GAME_EVENT_CONFIRM;
    case PLEB_TITLE_QUIT:
        frontend->quit_requested = true;
        if (game) game->quit = true;
        return GAME_EVENT_CANCEL;
    default:
        return GAME_EVENT_NONE;
    }
}

static game_event settings_adjust(pleb_frontend *frontend,
                                  pleb_input_system *input, int direction)
{
    pleb_accessibility_option option;
    switch (frontend->settings_cursor) {
    case PLEB_SETTINGS_DIFFICULTY: {
        /* Displayed order: Relaxed, Standard, Hard. */
        static const pleb_difficulty order[PLEB_DIFFICULTY_COUNT] = {
            PLEB_DIFFICULTY_RELAXED, PLEB_DIFFICULTY_STANDARD,
            PLEB_DIFFICULTY_HARD
        };
        int position = 0;
        for (int index = 0; index < PLEB_DIFFICULTY_COUNT; ++index)
            if (order[index] == frontend->records.difficulty) position = index;
        position = wrap_index(position + direction, PLEB_DIFFICULTY_COUNT);
        frontend->records.difficulty = order[position];
        frontend->dirty = true;
        (void)pleb_frontend_save(frontend);
        return GAME_EVENT_CURSOR;
    }
    case PLEB_SETTINGS_MASTER_VOLUME:
        option = PLEB_ACCESS_MASTER_VOLUME; break;
    case PLEB_SETTINGS_MUSIC_VOLUME:
        option = PLEB_ACCESS_MUSIC_VOLUME; break;
    case PLEB_SETTINGS_EFFECTS_VOLUME:
        option = PLEB_ACCESS_EFFECTS_VOLUME; break;
    case PLEB_SETTINGS_TEXT_SPEED:
        option = PLEB_ACCESS_TEXT_SPEED; break;
    case PLEB_SETTINGS_REDUCED_MOTION:
        option = PLEB_ACCESS_REDUCED_MOTION; break;
    default:
        return GAME_EVENT_NONE;
    }
    if (!input) return GAME_EVENT_ERROR;
    return pleb_accessibility_adjust(&input->accessibility, option,
                                     direction) ?
           GAME_EVENT_CURSOR : GAME_EVENT_ERROR;
}

static game_event settings_confirm(pleb_frontend *frontend,
                                   pleb_input_system *input)
{
    switch (frontend->settings_cursor) {
    case PLEB_SETTINGS_ACCESSIBILITY:
        if (!input) return GAME_EVENT_ERROR;
        input->overlay_page = PLEB_INPUT_OVERLAY_ACCESSIBILITY;
        input->overlay_direct = true;
        input->accessibility_cursor = 0;
        input->accessibility_scroll = 0;
        return GAME_EVENT_CONFIRM;
    case PLEB_SETTINGS_CONTROLS:
        if (!input) return GAME_EVENT_ERROR;
        input->overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
        input->overlay_direct = true;
        input->binding_cursor = 0;
        input->binding_column = 0;
        input->binding_scroll = 0;
        return GAME_EVENT_CONFIRM;
    case PLEB_SETTINGS_BACK:
        set_screen(frontend, PLEB_FRONTEND_TITLE);
        return GAME_EVENT_CANCEL;
    default:
        return settings_adjust(frontend, input, 1);
    }
}

game_event pleb_frontend_apply_control(pleb_frontend *frontend,
                                       pleb_save_system *saves,
                                       game_state *game,
                                       pleb_input_system *input,
                                       pleb_control control)
{
    if (!frontend) return GAME_EVENT_NONE;
    if (pleb_frontend_wake(frontend)) return GAME_EVENT_CANCEL;
    switch (frontend->screen) {
    case PLEB_FRONTEND_TITLE:
        if (control == PLEB_CONTROL_UP || control == PLEB_CONTROL_DOWN) {
            int direction = control == PLEB_CONTROL_UP ? -1 : 1;
            int next = frontend->title_cursor;
            do {
                next = wrap_index(next + direction, PLEB_TITLE_ITEM_COUNT);
            } while (next == PLEB_TITLE_CONTINUE &&
                     !pleb_frontend_continue_available(saves));
            frontend->title_cursor = next;
            return GAME_EVENT_CURSOR;
        }
        if (control == PLEB_CONTROL_CONFIRM)
            return title_confirm(frontend, saves, game);
        if (control == PLEB_CONTROL_CANCEL) {
            if (frontend->title_cursor != PLEB_TITLE_QUIT) {
                frontend->title_cursor = PLEB_TITLE_QUIT;
                return GAME_EVENT_CURSOR;
            }
            return GAME_EVENT_NONE;
        }
        return GAME_EVENT_NONE;
    case PLEB_FRONTEND_SETTINGS:
        if (control == PLEB_CONTROL_UP || control == PLEB_CONTROL_DOWN) {
            frontend->settings_cursor = wrap_index(
                frontend->settings_cursor +
                    (control == PLEB_CONTROL_UP ? -1 : 1),
                PLEB_SETTINGS_ITEM_COUNT);
            return GAME_EVENT_CURSOR;
        }
        if (control == PLEB_CONTROL_LEFT || control == PLEB_CONTROL_RIGHT)
            return settings_adjust(frontend, input,
                                   control == PLEB_CONTROL_LEFT ? -1 : 1);
        if (control == PLEB_CONTROL_CONFIRM)
            return settings_confirm(frontend, input);
        if (control == PLEB_CONTROL_CANCEL) {
            set_screen(frontend, PLEB_FRONTEND_TITLE);
            return GAME_EVENT_CANCEL;
        }
        return GAME_EVENT_NONE;
    case PLEB_FRONTEND_HELP:
        if (control == PLEB_CONTROL_LEFT || control == PLEB_CONTROL_UP) {
            frontend->help_page = wrap_index(frontend->help_page - 1,
                                             PLEB_FRONTEND_HELP_PAGES);
            return GAME_EVENT_CURSOR;
        }
        if (control == PLEB_CONTROL_RIGHT || control == PLEB_CONTROL_DOWN ||
            (control == PLEB_CONTROL_CONFIRM &&
             frontend->help_page + 1 < PLEB_FRONTEND_HELP_PAGES)) {
            frontend->help_page = wrap_index(frontend->help_page + 1,
                                             PLEB_FRONTEND_HELP_PAGES);
            return GAME_EVENT_CURSOR;
        }
        if (control == PLEB_CONTROL_CANCEL ||
            control == PLEB_CONTROL_CONFIRM) {
            set_screen(frontend, PLEB_FRONTEND_TITLE);
            return GAME_EVENT_CANCEL;
        }
        return GAME_EVENT_NONE;
    case PLEB_FRONTEND_RECORDS:
        if (control == PLEB_CONTROL_CANCEL ||
            control == PLEB_CONTROL_CONFIRM) {
            set_screen(frontend, PLEB_FRONTEND_TITLE);
            return GAME_EVENT_CANCEL;
        }
        return GAME_EVENT_NONE;
    case PLEB_FRONTEND_SLOTS:
    case PLEB_FRONTEND_ATTRACT:
    case PLEB_FRONTEND_SCREEN_COUNT:
        break;
    }
    return GAME_EVENT_NONE;
}

/* ------------------------------------------------------------------ */
/* Attract demo                                                        */

static uint32_t demo_random(pleb_frontend *frontend)
{
    uint32_t value = frontend->demo.rng ^ (frontend->demo_ticks * 2654435761u);
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    frontend->demo_waypoint = (int)(value & 0x7fffffffu);
    return value;
}

void pleb_frontend_begin_attract(pleb_frontend *frontend)
{
    if (!frontend) return;
    game_init(&frontend->demo);
    for (int member = 1; member < PLEB_PARTY_COUNT; ++member)
        (void)game_party_join(&frontend->demo, member);
    frontend->demo.reduced_motion = false;
    frontend->demo_phase = PLEB_ATTRACT_FIELD;
    frontend->demo_ticks = 0u;
    frontend->demo_phase_ticks = 0u;
    frontend->demo_waypoint = 0;
    frontend->demo_blocked = 0;
    frontend->demo_battles = 0;
    game_field_motion_reset(&frontend->demo);
    set_screen(frontend, PLEB_FRONTEND_ATTRACT);
}

static void demo_battle(pleb_frontend *frontend)
{
    game_state *demo = &frontend->demo;
    if (demo->transition_ticks != 0 ||
        frontend->demo_phase_ticks % DEMO_COMMAND_TICKS != 0u)
        return;
    {
        const pleb_party_member *member = &demo->party[demo->active_member];
        pleb_command command = PLEB_COMMAND_BASH;
        if (demo->battle_round % 4 == 3) command = PLEB_COMMAND_ROLE;
        else if (member->pp >= 6 && demo->battle_round % 3 == 1)
            command = PLEB_COMMAND_PSI;
        (void)game_battle_command(demo, command);
    }
}

static void demo_field(pleb_frontend *frontend)
{
    static const int directions[4][2] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
    game_state *demo = &frontend->demo;
    int heading;
    if (game_field_motion_busy(demo) ||
        frontend->demo_ticks % DEMO_STRIDE_TICKS != 0u)
        return;
    if (frontend->demo_phase_ticks >= DEMO_ENCOUNTER_TICKS) {
        if (game_begin_encounter(demo) != GAME_EVENT_NONE ||
            demo->mode == GAME_MODE_ENCOUNTER) {
            frontend->demo_battles++;
            frontend->demo_phase = PLEB_ATTRACT_BATTLE;
            frontend->demo_phase_ticks = 0u;
            return;
        }
    }
    heading = (frontend->demo_waypoint >> 3) & 3;
    for (int attempt = 0; attempt < 4; ++attempt) {
        int choice = (heading + attempt) & 3;
        int old_x = demo->player_x;
        int old_y = demo->player_y;
        int old_area = demo->area;
        (void)game_move(demo, directions[choice][0], directions[choice][1]);
        if (demo->area != old_area) {
            /* Stay in the neighbourhood the demo is showing off. */
            pleb_frontend_begin_attract(frontend);
            return;
        }
        if (old_x != demo->player_x || old_y != demo->player_y) {
            if (attempt != 0 || ++frontend->demo_blocked > 5) {
                frontend->demo_blocked = 0;
                (void)demo_random(frontend);
                frontend->demo_waypoint =
                    (frontend->demo_waypoint & ~0x18) | (choice << 3);
            }
            return;
        }
    }
    (void)demo_random(frontend);
}

static void step_attract(pleb_frontend *frontend)
{
    game_state *demo = &frontend->demo;
    frontend->demo_ticks++;
    frontend->demo_phase_ticks++;
    switch (demo->mode) {
    case GAME_MODE_WORLD:
        if (frontend->demo_phase == PLEB_ATTRACT_BATTLE) {
            frontend->demo_phase = PLEB_ATTRACT_FIELD;
            frontend->demo_phase_ticks = 0u;
        }
        demo_field(frontend);
        break;
    case GAME_MODE_ENCOUNTER:
        demo_battle(frontend);
        break;
    case GAME_MODE_CAMPAIGN:
        if (demo->campaign_wait_ticks == 0 &&
            frontend->demo_phase_ticks % DEMO_COMMAND_TICKS == 0u)
            (void)game_action(demo);
        break;
    case GAME_MODE_DIALOGUE:
    case GAME_MODE_CINEMATIC:
        if (frontend->demo_phase_ticks % (DEMO_COMMAND_TICKS * 2u) == 0u)
            (void)game_action(demo);
        break;
    default:
        /* Menus and the ending are outside the demo's script. */
        pleb_frontend_begin_attract(frontend);
        return;
    }
    game_update(demo);
    for (int member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (demo->party[member].hp <= 0) demo->party[member].hp = 1;
    if (frontend->demo_ticks >= PLEB_FRONTEND_ATTRACT_LENGTH_TICKS ||
        demo->mode == GAME_MODE_COMPLETE) {
        frontend->demo_phase = PLEB_ATTRACT_DONE;
        set_screen(frontend, PLEB_FRONTEND_TITLE);
    }
}

void pleb_frontend_update(pleb_frontend *frontend,
                          const pleb_input_system *input)
{
    bool overlay = input && input->overlay_page != PLEB_INPUT_OVERLAY_CLOSED;
    if (!frontend) return;
    frontend->tick++;
    frontend->screen_ticks++;
    if (frontend->screen == PLEB_FRONTEND_ATTRACT) {
        step_attract(frontend);
        return;
    }
    if (overlay || frontend->screen != PLEB_FRONTEND_TITLE) {
        frontend->idle_ticks = 0u;
        return;
    }
    if (++frontend->idle_ticks >= PLEB_FRONTEND_ATTRACT_IDLE_TICKS)
        pleb_frontend_begin_attract(frontend);
}

/* ------------------------------------------------------------------ */
/* Observation of the live campaign                                    */

static int highest_party_level(const game_state *game)
{
    int level = 0;
    for (int member = 0; member < PLEB_PARTY_COUNT; ++member)
        if (game->joined_mask & (UINT32_C(1) << member) &&
            game->party[member].level > level)
            level = game->party[member].level;
    return level;
}

static void observe_sync(pleb_frontend *frontend, int slot,
                         const game_state *game)
{
    frontend->observing = true;
    frontend->observed_slot = slot;
    frontend->observed_mode = game->mode;
    frontend->observed_complete = game->campaign_complete;
    frontend->tick_remainder = 0u;
    frontend->save_countdown = PROFILE_SAVE_INTERVAL;
    if (frontend->records.last_slot != slot) {
        frontend->records.last_slot = slot;
        frontend->dirty = true;
    }
}

void pleb_frontend_observe(pleb_frontend *frontend,
                           const pleb_save_system *saves, game_state *game)
{
    pleb_records *records;
    int slot;
    if (!frontend || !game) return;
    game->difficulty = frontend->records.difficulty;
    if (!saves || !game_save_system_is_playing(saves)) {
        if (frontend->observing) {
            frontend->observing = false;
            if (frontend->dirty) (void)pleb_frontend_save(frontend);
            /* Leaving play lands on the title, not the raw slot list. */
            if (saves && saves->screen == PLEB_SAVE_SCREEN_SELECT) {
                set_screen(frontend, PLEB_FRONTEND_TITLE);
                frontend->title_cursor = PLEB_TITLE_CONTINUE;
            }
        }
        return;
    }
    slot = saves->active_slot;
    if (!frontend->observing || frontend->observed_slot != slot) {
        observe_sync(frontend, slot, game);
        return;
    }
    records = &frontend->records;
    if (++frontend->tick_remainder >= GAME_UPDATE_HZ) {
        frontend->tick_remainder = 0u;
        records->play_seconds++;
        if (slot >= 0 && slot < PLEB_SAVE_SLOT_COUNT)
            records->slot_seconds[slot]++;
        frontend->dirty = true;
    }
    if (frontend->observed_mode == GAME_MODE_ENCOUNTER &&
        game->mode != GAME_MODE_ENCOUNTER) {
        const pleb_group_def *group = pleb_group(game->encounter_group);
        switch (game->last_battle_outcome) {
        case PLEB_BATTLE_OUTCOME_VICTORY:
            records->battles_won++;
            if (group && group->boss) records->bosses_defeated++;
            break;
        case PLEB_BATTLE_OUTCOME_SURRENDER:
            records->battles_won++;
            records->peaceful_wins++;
            if (group && group->boss) records->bosses_defeated++;
            break;
        case PLEB_BATTLE_OUTCOME_DEFEAT:
            records->parties_defeated++;
            break;
        default:
            break;
        }
        frontend->dirty = true;
    }
    frontend->observed_mode = game->mode;
    if (game->campaign_complete && !frontend->observed_complete) {
        uint32_t seconds = slot >= 0 && slot < PLEB_SAVE_SLOT_COUNT ?
                           records->slot_seconds[slot] : 0u;
        records->completions++;
        if (seconds > 0u && (records->best_completion_seconds == 0u ||
                             seconds < records->best_completion_seconds))
            records->best_completion_seconds = seconds;
        frontend->dirty = true;
        (void)pleb_frontend_save(frontend);
    }
    frontend->observed_complete = game->campaign_complete;
    if ((uint32_t)highest_party_level(game) > records->highest_level) {
        records->highest_level = (uint32_t)highest_party_level(game);
        frontend->dirty = true;
    }
    if (game->steps > records->most_steps) records->most_steps = game->steps;
    if (frontend->save_countdown > 0u) frontend->save_countdown--;
    if (frontend->save_countdown == 0u) {
        frontend->save_countdown = PROFILE_SAVE_INTERVAL;
        if (frontend->dirty) (void)pleb_frontend_save(frontend);
    }
}

/* ------------------------------------------------------------------ */
/* Mouse hit regions, in the 512x448 UI logical space.                 */

#define TITLE_MENU_X 24.0f
#define TITLE_MENU_Y 204.0f
#define TITLE_ROW_HEIGHT 34.0f
#define TITLE_MENU_WIDTH 196.0f
#define SETTINGS_X 56.0f
#define SETTINGS_Y 116.0f
#define SETTINGS_ROW_HEIGHT 28.0f
#define SETTINGS_WIDTH 400.0f

void pleb_frontend_row_rect(const pleb_frontend *frontend, int row,
                            float *x, float *y, float *width,
                            float *height)
{
    float rx = 0.0f, ry = 0.0f, rw = 0.0f, rh = 0.0f;
    if (frontend && frontend->screen == PLEB_FRONTEND_SETTINGS) {
        rx = SETTINGS_X;
        ry = SETTINGS_Y + (float)row * SETTINGS_ROW_HEIGHT;
        rw = SETTINGS_WIDTH;
        rh = SETTINGS_ROW_HEIGHT - 4.0f;
    } else {
        rx = TITLE_MENU_X;
        ry = TITLE_MENU_Y + (float)row * TITLE_ROW_HEIGHT;
        rw = TITLE_MENU_WIDTH;
        rh = TITLE_ROW_HEIGHT - 4.0f;
    }
    if (x) *x = rx;
    if (y) *y = ry;
    if (width) *width = rw;
    if (height) *height = rh;
}

int pleb_frontend_hit_row(const pleb_frontend *frontend,
                          const pleb_save_system *saves,
                          float logical_x, float logical_y)
{
    int rows;
    (void)saves;
    if (!frontend) return -1;
    if (frontend->screen == PLEB_FRONTEND_TITLE) rows = PLEB_TITLE_ITEM_COUNT;
    else if (frontend->screen == PLEB_FRONTEND_SETTINGS)
        rows = PLEB_SETTINGS_ITEM_COUNT;
    else return -1;
    for (int row = 0; row < rows; ++row) {
        float x, y, width, height;
        pleb_frontend_row_rect(frontend, row, &x, &y, &width, &height);
        if (logical_x >= x && logical_x < x + width &&
            logical_y >= y && logical_y < y + height)
            return row;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Replay test                                                         */

static uint32_t replay_mix(uint32_t hash, uint32_t value)
{
    hash ^= value + UINT32_C(0x9e3779b9) + (hash << 6) + (hash >> 2);
    return hash;
}

static bool replay_fail(char *error, size_t error_size, const char *text)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", text);
    return false;
}

bool pleb_frontend_replay_test(const char *base_directory,
                               pleb_frontend_replay_report *report,
                               char *error, size_t error_size)
{
    static pleb_frontend frontend;
    static pleb_frontend reopened;
    static pleb_save_system saves;
    static game_state game;
    static game_state probe;
    pleb_input_system *input = NULL;
    static pleb_input_system input_storage;
    pleb_frontend_replay_report local;
    bool ok = false;
    if (!report) report = &local;
    (void)memset(report, 0, sizeof *report);
    report->hash = UINT32_C(2166136261);
    if (!pleb_frontend_init(&frontend, base_directory) ||
        !frontend.store_ready)
        return replay_fail(error, error_size, "profile store unavailable");
    (void)memset(&frontend.records, 0, sizeof frontend.records);
    frontend.records.last_slot = -1;
    if (!game_save_system_init(&saves, base_directory)) {
        pleb_frontend_close(&frontend);
        return replay_fail(error, error_size, "save system unavailable");
    }
    input = &input_storage;
    if (!pleb_input_init(input, base_directory, false)) {
        game_save_system_close(&saves);
        pleb_frontend_close(&frontend);
        return replay_fail(error, error_size, "input unavailable");
    }
    game_init(&game);

    /* Title navigation skips Continue when no slot is ready. */
    for (int index = 0; index < PLEB_TITLE_ITEM_COUNT * 2; ++index) {
        (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                          PLEB_CONTROL_DOWN);
        report->title_mask |= UINT32_C(1) << frontend.title_cursor;
        if (frontend.title_cursor == PLEB_TITLE_CONTINUE &&
            !pleb_frontend_continue_available(&saves)) {
            replay_fail(error, error_size, "continue reachable without slot");
            goto cleanup;
        }
        report->hash = replay_mix(report->hash,
                                  (uint32_t)frontend.title_cursor);
    }
    /* Settings: difficulty cycles and persists; volume adjusts. */
    frontend.title_cursor = PLEB_TITLE_SETTINGS;
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_CONFIRM);
    report->screen_mask |= UINT32_C(1) << frontend.screen;
    if (frontend.screen != PLEB_FRONTEND_SETTINGS) {
        replay_fail(error, error_size, "settings did not open");
        goto cleanup;
    }
    for (int item = 0; item < PLEB_SETTINGS_ITEM_COUNT; ++item) {
        char value[64];
        frontend.settings_cursor = item;
        pleb_frontend_settings_value(&frontend, input, item, value,
                                     sizeof value);
        report->settings_mask |= UINT32_C(1) << item;
        for (const char *cursor = value; *cursor; ++cursor)
            report->hash = replay_mix(report->hash, (uint8_t)*cursor);
    }
    frontend.settings_cursor = PLEB_SETTINGS_DIFFICULTY;
    for (int step = 0; step < 3; ++step) {
        (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                          PLEB_CONTROL_RIGHT);
        report->hash = replay_mix(report->hash,
                                  (uint32_t)frontend.records.difficulty);
    }
    if (frontend.records.difficulty != PLEB_DIFFICULTY_STANDARD) {
        replay_fail(error, error_size, "difficulty did not cycle");
        goto cleanup;
    }
    /* Difficulty scaling is identity on Standard and orders correctly. */
    {
        static const pleb_difficulty levels[3] = {
            PLEB_DIFFICULTY_RELAXED, PLEB_DIFFICULTY_STANDARD,
            PLEB_DIFFICULTY_HARD
        };
        int previous_hp = 0;
        for (int index = 0; index < 3; ++index) {
            int hp;
            game_init(&probe);
            probe.difficulty = levels[index];
            if (game_begin_encounter(&probe) == GAME_EVENT_NONE &&
                probe.mode != GAME_MODE_ENCOUNTER) {
                replay_fail(error, error_size, "probe encounter failed");
                goto cleanup;
            }
            hp = probe.enemies[0].max_hp;
            if (hp <= previous_hp) {
                replay_fail(error, error_size, "difficulty hp not ordered");
                goto cleanup;
            }
            previous_hp = hp;
            report->difficulty_samples++;
            report->hash = replay_mix(report->hash, (uint32_t)hp);
        }
    }
    frontend.settings_cursor = PLEB_SETTINGS_DIFFICULTY;
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_RIGHT);
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_CANCEL);
    report->screen_mask |= UINT32_C(1) << frontend.screen;
    /* Help pages and records. */
    frontend.title_cursor = PLEB_TITLE_HELP;
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_CONFIRM);
    report->screen_mask |= UINT32_C(1) << frontend.screen;
    for (int page = 0; page < PLEB_FRONTEND_HELP_PAGES; ++page)
        (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                          PLEB_CONTROL_CONFIRM);
    if (frontend.screen != PLEB_FRONTEND_TITLE) {
        replay_fail(error, error_size, "help did not return to title");
        goto cleanup;
    }
    frontend.title_cursor = PLEB_TITLE_RECORDS;
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_CONFIRM);
    report->screen_mask |= UINT32_C(1) << frontend.screen;
    (void)pleb_frontend_apply_control(&frontend, &saves, &game, input,
                                      PLEB_CONTROL_CANCEL);
    /* Mouse hit testing maps every title row back to itself. */
    for (int row = 0; row < PLEB_TITLE_ITEM_COUNT; ++row) {
        float x, y, width, height;
        pleb_frontend_row_rect(&frontend, row, &x, &y, &width, &height);
        if (pleb_frontend_hit_row(&frontend, &saves, x + width * 0.5f,
                                  y + height * 0.5f) == row)
            report->mouse_hits++;
    }
    /* Idle title starts the attract demo; it walks and battles. */
    for (uint32_t tick = 0u; tick < PLEB_FRONTEND_ATTRACT_IDLE_TICKS; ++tick)
        pleb_frontend_update(&frontend, input);
    if (frontend.screen != PLEB_FRONTEND_ATTRACT) {
        replay_fail(error, error_size, "attract did not start");
        goto cleanup;
    }
    report->screen_mask |= UINT32_C(1) << frontend.screen;
    {
        uint32_t steps_before = frontend.demo.steps;
        while (frontend.screen == PLEB_FRONTEND_ATTRACT &&
               report->attract_ticks <
                   (int)PLEB_FRONTEND_ATTRACT_LENGTH_TICKS + 10) {
            pleb_frontend_update(&frontend, input);
            report->attract_ticks++;
        }
        report->attract_steps = (int)(frontend.demo.steps - steps_before);
        report->attract_battles = frontend.demo_battles;
        report->hash = replay_mix(report->hash, frontend.demo.steps);
        report->hash = replay_mix(report->hash,
                                  (uint32_t)frontend.demo_battles);
    }
    if (frontend.screen != PLEB_FRONTEND_TITLE ||
        report->attract_steps < 20 || report->attract_battles < 1) {
        replay_fail(error, error_size, "attract demo did not play");
        goto cleanup;
    }
    /* Records persist across a reopen. */
    frontend.records.battles_won = 7u;
    frontend.records.best_completion_seconds = 4321u;
    frontend.records.last_slot = 2;
    if (!pleb_frontend_save(&frontend)) {
        replay_fail(error, error_size, "records save failed");
        goto cleanup;
    }
    if (!pleb_frontend_init(&reopened, base_directory) ||
        memcmp(&reopened.records, &frontend.records,
               sizeof reopened.records) != 0) {
        pleb_frontend_close(&reopened);
        replay_fail(error, error_size, "records roundtrip mismatch");
        goto cleanup;
    }
    pleb_frontend_close(&reopened);
    report->records_roundtrips++;
    report->hash = replay_mix(report->hash, report->screen_mask);
    report->hash = replay_mix(report->hash, report->title_mask);
    report->hash = replay_mix(report->hash, report->settings_mask);
    report->hash = replay_mix(report->hash, (uint32_t)report->mouse_hits);
    ok = report->mouse_hits == PLEB_TITLE_ITEM_COUNT;
    if (!ok) replay_fail(error, error_size, "mouse rows do not round-trip");
cleanup:
    pleb_input_close(input);
    game_save_system_close(&saves);
    pleb_frontend_close(&frontend);
    return ok;
}
