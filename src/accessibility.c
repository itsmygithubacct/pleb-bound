#include "accessibility.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define ACCESSIBILITY_SETTINGS_VERSION UINT32_C(2)
#define ACCESSIBILITY_SETTINGS_LEGACY_VERSION UINT32_C(1)
#define ACCESSIBILITY_SETTINGS_HEADER_BYTES 12u
#define ACCESSIBILITY_SETTINGS_VALUE_BYTES 13u
#define ACCESSIBILITY_SETTINGS_RESERVED_BYTES 19u

#define ACCESS_REPLAY_SETTINGS_ALL UINT32_C(0x1fff)
#define ACCESS_REPLAY_TEXT_ALL UINT32_C(0x001f)
#define ACCESS_REPLAY_BATTLE_ALL UINT32_C(0x0007)
#define ACCESS_REPLAY_ROLLING_ALL UINT32_C(0x001f)
#define ACCESS_REPLAY_VISUAL_ALL UINT32_C(0x00ff)
#define ACCESS_REPLAY_AUDIO_ALL UINT32_C(0x000f)
#define ACCESS_REPLAY_PERSISTENCE_ALL UINT32_C(0x001f)

_Static_assert(
    PLEB_ACCESSIBILITY_SETTINGS_BYTES ==
        ACCESSIBILITY_SETTINGS_HEADER_BYTES +
        ACCESSIBILITY_SETTINGS_VALUE_BYTES +
        ACCESSIBILITY_SETTINGS_RESERVED_BYTES,
    "accessibility settings layout must remain fixed");

static const char *const ACCESSIBILITY_OPTION_NAMES[
    PLEB_ACCESSIBILITY_OPTION_COUNT] = {
    "Text speed",
    "Battle speed",
    "Rolling HP",
    "Timing assist",
    "Timing offset",
    "UI scale",
    "Encounter cues",
    "Reduced motion",
    "Flash and shake",
    "High contrast",
    "Master volume",
    "Music volume",
    "Effects volume"
};

static void access_put_u32(uint8_t *bytes, size_t offset, uint32_t value)
{
    bytes[offset] = (uint8_t)value;
    bytes[offset + 1u] = (uint8_t)(value >> 8);
    bytes[offset + 2u] = (uint8_t)(value >> 16);
    bytes[offset + 3u] = (uint8_t)(value >> 24);
}

static uint32_t access_get_u32(const uint8_t *bytes, size_t offset)
{
    return (uint32_t)bytes[offset] |
           (uint32_t)bytes[offset + 1u] << 8 |
           (uint32_t)bytes[offset + 2u] << 16 |
           (uint32_t)bytes[offset + 3u] << 24;
}

void pleb_accessibility_set_defaults(pleb_accessibility_settings *settings)
{
    if (!settings) return;
    (void)memset(settings, 0, sizeof *settings);
    settings->text_speed = PLEB_TEXT_SPEED_NORMAL;
    settings->battle_speed = PLEB_BATTLE_SPEED_NORMAL;
    settings->rolling_hp_speed = PLEB_ROLLING_HP_SPEED_NORMAL;
    settings->ui_scale = PLEB_UI_SCALE_STANDARD;
    settings->flash_reduction = PLEB_FLASH_FULL;
    settings->encounter_cues = PLEB_ENCOUNTER_CUES_DETAILED;
    settings->master_volume = PLEB_ACCESSIBILITY_VOLUME_MAX;
    settings->music_volume = PLEB_ACCESSIBILITY_VOLUME_MAX;
    settings->effects_volume = PLEB_ACCESSIBILITY_VOLUME_MAX;
}

bool pleb_accessibility_settings_valid(
    const pleb_accessibility_settings *settings)
{
    return settings &&
           settings->text_speed >= PLEB_TEXT_SPEED_NORMAL &&
           settings->text_speed < PLEB_TEXT_SPEED_COUNT &&
           settings->battle_speed >= PLEB_BATTLE_SPEED_NORMAL &&
           settings->battle_speed < PLEB_BATTLE_SPEED_COUNT &&
           settings->rolling_hp_speed >=
               PLEB_ROLLING_HP_SPEED_NORMAL &&
           settings->rolling_hp_speed < PLEB_ROLLING_HP_SPEED_COUNT &&
           settings->ui_scale >= PLEB_UI_SCALE_STANDARD &&
           settings->ui_scale < PLEB_UI_SCALE_COUNT &&
           settings->flash_reduction >= PLEB_FLASH_FULL &&
           settings->flash_reduction < PLEB_FLASH_COUNT &&
           settings->encounter_cues >=
               PLEB_ENCOUNTER_CUES_DETAILED &&
           settings->encounter_cues < PLEB_ENCOUNTER_CUES_COUNT &&
           settings->timing_offset_ticks >= PLEB_TIMING_OFFSET_MIN &&
           settings->timing_offset_ticks <= PLEB_TIMING_OFFSET_MAX &&
           settings->master_volume >= 0 &&
           settings->master_volume <= PLEB_ACCESSIBILITY_VOLUME_MAX &&
           settings->music_volume >= 0 &&
           settings->music_volume <= PLEB_ACCESSIBILITY_VOLUME_MAX &&
           settings->effects_volume >= 0 &&
           settings->effects_volume <= PLEB_ACCESSIBILITY_VOLUME_MAX;
}

static void encode_accessibility_settings(
    const pleb_accessibility_settings *settings,
    uint8_t payload[PLEB_ACCESSIBILITY_SETTINGS_BYTES])
{
    (void)memset(payload, 0, PLEB_ACCESSIBILITY_SETTINGS_BYTES);
    (void)memcpy(payload, "PBAC", 4u);
    access_put_u32(payload, 4u, ACCESSIBILITY_SETTINGS_VERSION);
    access_put_u32(
        payload, 8u, (uint32_t)PLEB_ACCESSIBILITY_OPTION_COUNT);
    payload[12] = (uint8_t)settings->text_speed;
    payload[13] = (uint8_t)settings->battle_speed;
    payload[14] = (uint8_t)settings->rolling_hp_speed;
    payload[15] = (uint8_t)settings->ui_scale;
    payload[16] = (uint8_t)settings->flash_reduction;
    payload[17] = (uint8_t)settings->encounter_cues;
    payload[18] = settings->reduced_motion ? UINT8_C(1) : UINT8_C(0);
    payload[19] = settings->high_contrast ? UINT8_C(1) : UINT8_C(0);
    payload[20] = settings->timing_assist ? UINT8_C(1) : UINT8_C(0);
    payload[21] = (uint8_t)settings->master_volume;
    payload[22] = (uint8_t)settings->music_volume;
    payload[23] = (uint8_t)settings->effects_volume;
    payload[24] = (uint8_t)(
        settings->timing_offset_ticks - PLEB_TIMING_OFFSET_MIN);
}

static bool decode_accessibility_settings(
    pleb_accessibility_settings *settings,
    const uint8_t *payload, size_t payload_size)
{
    pleb_accessibility_settings restored;
    uint32_t version;
    uint32_t option_count;
    size_t reserved_start;
    size_t index;
    if (!settings || !payload ||
        payload_size != PLEB_ACCESSIBILITY_SETTINGS_BYTES ||
        memcmp(payload, "PBAC", 4u) != 0)
        return false;
    version = access_get_u32(payload, 4u);
    option_count = access_get_u32(payload, 8u);
    if ((version != ACCESSIBILITY_SETTINGS_VERSION ||
         option_count != (uint32_t)PLEB_ACCESSIBILITY_OPTION_COUNT) &&
        (version != ACCESSIBILITY_SETTINGS_LEGACY_VERSION ||
         option_count != UINT32_C(12)))
        return false;
    (void)memset(&restored, 0, sizeof restored);
    restored.text_speed = (pleb_text_speed)payload[12];
    restored.battle_speed = (pleb_battle_speed)payload[13];
    restored.rolling_hp_speed =
        (pleb_rolling_hp_speed)payload[14];
    restored.ui_scale = (pleb_ui_scale)payload[15];
    restored.flash_reduction =
        (pleb_flash_reduction)payload[16];
    restored.encounter_cues =
        (pleb_encounter_cues)payload[17];
    if (payload[18] > 1u || payload[19] > 1u ||
        payload[20] > 1u)
        return false;
    restored.reduced_motion = payload[18] != 0u;
    restored.high_contrast = payload[19] != 0u;
    restored.timing_assist = payload[20] != 0u;
    restored.master_volume = (int)payload[21];
    restored.music_volume = (int)payload[22];
    restored.effects_volume = (int)payload[23];
    if (version == ACCESSIBILITY_SETTINGS_VERSION) {
        if (payload[24] > (uint8_t)(
                PLEB_TIMING_OFFSET_MAX - PLEB_TIMING_OFFSET_MIN))
            return false;
        restored.timing_offset_ticks =
            (int)payload[24] + PLEB_TIMING_OFFSET_MIN;
        reserved_start = 25u;
    } else {
        restored.timing_offset_ticks = 0;
        reserved_start = 24u;
    }
    for (index = reserved_start;
         index < PLEB_ACCESSIBILITY_SETTINGS_BYTES; ++index)
        if (payload[index] != 0u) return false;
    if (!pleb_accessibility_settings_valid(&restored))
        return false;
    *settings = restored;
    return true;
}

bool pleb_accessibility_save(pleb_accessibility *accessibility)
{
    uint8_t payload[PLEB_ACCESSIBILITY_SETTINGS_BYTES];
    if (!accessibility || !accessibility->store_ready ||
        !pleb_accessibility_settings_valid(
            &accessibility->settings))
        return false;
    encode_accessibility_settings(
        &accessibility->settings, payload);
    if (kilixstate_save(
            &accessibility->store, payload, sizeof payload) !=
        KILIXSTATE_OK)
        return false;
    accessibility->pending_legacy_import = false;
    return true;
}

bool pleb_accessibility_init(
    pleb_accessibility *accessibility, const char *base_directory)
{
    kilixstate_options options;
    uint8_t payload[PLEB_ACCESSIBILITY_SETTINGS_BYTES];
    pleb_accessibility_settings restored;
    size_t payload_size = 0u;
    kilixstate_result result;
    if (!accessibility) return false;
    (void)memset(accessibility, 0, sizeof *accessibility);
    pleb_accessibility_set_defaults(&accessibility->settings);
    accessibility->reveal_mode = GAME_MODE_WORLD;
    kilixstate_options_init(&options);
    options.app_id = GAME_PROFILE.id;
    options.filename = "accessibility-settings.save";
    options.base_directory = base_directory;
    options.max_payload = PLEB_ACCESSIBILITY_SETTINGS_BYTES;
    if (kilixstate_store_init(
            &accessibility->store, &options) != KILIXSTATE_OK)
        return false;
    accessibility->store_ready = true;
    result = kilixstate_load(
        &accessibility->store, payload, sizeof payload,
        &payload_size);
    if (result == KILIXSTATE_OK &&
        decode_accessibility_settings(
            &restored, payload, payload_size)) {
        accessibility->settings = restored;
        if (access_get_u32(payload, 4u) !=
                ACCESSIBILITY_SETTINGS_VERSION &&
            !pleb_accessibility_save(accessibility)) {
            pleb_accessibility_close(accessibility);
            return false;
        }
    } else if (result == KILIXSTATE_NOT_FOUND) {
        accessibility->pending_legacy_import = true;
    } else {
        (void)pleb_accessibility_save(accessibility);
    }
    return true;
}

void pleb_accessibility_close(pleb_accessibility *accessibility)
{
    if (!accessibility) return;
    if (accessibility->store_ready)
        kilixstate_store_close(&accessibility->store);
    accessibility->store_ready = false;
}

static int cycle_value(int value, int count, int direction)
{
    int step = direction < 0 ? -1 : 1;
    return (value + step + count) % count;
}

static int cycle_ordered_value(
    int value, const int *order, int count, int direction)
{
    int index;
    if (!order || count < 1) return value;
    for (index = 0; index < count; ++index)
        if (order[index] == value)
            return order[
                (index + (direction < 0 ? -1 : 1) + count) %
                count];
    return order[0];
}

static bool settings_equal(
    const pleb_accessibility_settings *first,
    const pleb_accessibility_settings *second)
{
    return first && second &&
           first->text_speed == second->text_speed &&
           first->battle_speed == second->battle_speed &&
           first->rolling_hp_speed == second->rolling_hp_speed &&
           first->ui_scale == second->ui_scale &&
           first->flash_reduction == second->flash_reduction &&
           first->encounter_cues == second->encounter_cues &&
           first->reduced_motion == second->reduced_motion &&
           first->high_contrast == second->high_contrast &&
           first->timing_assist == second->timing_assist &&
           first->timing_offset_ticks ==
               second->timing_offset_ticks &&
           first->master_volume == second->master_volume &&
           first->music_volume == second->music_volume &&
           first->effects_volume == second->effects_volume;
}

bool pleb_accessibility_adjust(
    pleb_accessibility *accessibility,
    pleb_accessibility_option option, int direction)
{
    pleb_accessibility_settings before;
    int step = direction < 0 ? -1 : 1;
    int *volume = NULL;
    if (!accessibility ||
        option < PLEB_ACCESS_TEXT_SPEED ||
        option >= PLEB_ACCESSIBILITY_OPTION_COUNT)
        return false;
    before = accessibility->settings;
    switch (option) {
    case PLEB_ACCESS_TEXT_SPEED:
        {
            static const int order[] = {
                PLEB_TEXT_SPEED_SLOW,
                PLEB_TEXT_SPEED_NORMAL,
                PLEB_TEXT_SPEED_FAST,
                PLEB_TEXT_SPEED_INSTANT
            };
            accessibility->settings.text_speed =
                (pleb_text_speed)cycle_ordered_value(
                    (int)accessibility->settings.text_speed,
                    order, PLEB_TEXT_SPEED_COUNT, direction);
        }
        break;
    case PLEB_ACCESS_BATTLE_SPEED:
        {
            static const int order[] = {
                PLEB_BATTLE_SPEED_RELAXED,
                PLEB_BATTLE_SPEED_NORMAL,
                PLEB_BATTLE_SPEED_FAST
            };
            accessibility->settings.battle_speed =
                (pleb_battle_speed)cycle_ordered_value(
                    (int)accessibility->settings.battle_speed,
                    order, PLEB_BATTLE_SPEED_COUNT, direction);
        }
        break;
    case PLEB_ACCESS_ROLLING_HP:
        {
            static const int order[] = {
                PLEB_ROLLING_HP_SPEED_SLOW,
                PLEB_ROLLING_HP_SPEED_NORMAL,
                PLEB_ROLLING_HP_SPEED_FAST,
                PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE
            };
            accessibility->settings.rolling_hp_speed =
                (pleb_rolling_hp_speed)cycle_ordered_value(
                    (int)accessibility->settings.rolling_hp_speed,
                    order, PLEB_ROLLING_HP_SPEED_COUNT, direction);
        }
        break;
    case PLEB_ACCESS_TIMING:
        accessibility->settings.timing_assist =
            !accessibility->settings.timing_assist;
        break;
    case PLEB_ACCESS_TIMING_OFFSET:
        {
            static const int order[] = {
                -12, -8, -4, 0, 4, 8, 12
            };
            accessibility->settings.timing_offset_ticks =
                cycle_ordered_value(
                    accessibility->settings.timing_offset_ticks,
                    order,
                    (int)(sizeof order / sizeof order[0]),
                    direction);
        }
        break;
    case PLEB_ACCESS_UI_SCALE:
        {
            static const int order[] = {
                PLEB_UI_SCALE_COMPACT,
                PLEB_UI_SCALE_STANDARD,
                PLEB_UI_SCALE_LARGE
            };
            accessibility->settings.ui_scale =
                (pleb_ui_scale)cycle_ordered_value(
                    (int)accessibility->settings.ui_scale,
                    order, PLEB_UI_SCALE_COUNT, direction);
        }
        break;
    case PLEB_ACCESS_ENCOUNTER_CUES:
        accessibility->settings.encounter_cues =
            (pleb_encounter_cues)cycle_value(
                (int)accessibility->settings.encounter_cues,
                PLEB_ENCOUNTER_CUES_COUNT, direction);
        break;
    case PLEB_ACCESS_REDUCED_MOTION:
        accessibility->settings.reduced_motion =
            !accessibility->settings.reduced_motion;
        break;
    case PLEB_ACCESS_FLASH:
        accessibility->settings.flash_reduction =
            (pleb_flash_reduction)cycle_value(
                (int)accessibility->settings.flash_reduction,
                PLEB_FLASH_COUNT, direction);
        break;
    case PLEB_ACCESS_HIGH_CONTRAST:
        accessibility->settings.high_contrast =
            !accessibility->settings.high_contrast;
        break;
    case PLEB_ACCESS_MASTER_VOLUME:
        volume = &accessibility->settings.master_volume;
        break;
    case PLEB_ACCESS_MUSIC_VOLUME:
        volume = &accessibility->settings.music_volume;
        break;
    case PLEB_ACCESS_EFFECTS_VOLUME:
        volume = &accessibility->settings.effects_volume;
        break;
    }
    if (volume) {
        *volume += step;
        if (*volume < 0) *volume = 0;
        if (*volume > PLEB_ACCESSIBILITY_VOLUME_MAX)
            *volume = PLEB_ACCESSIBILITY_VOLUME_MAX;
    }
    if (!pleb_accessibility_settings_valid(
            &accessibility->settings) ||
        (accessibility->store_ready &&
         !pleb_accessibility_save(accessibility))) {
        accessibility->settings = before;
        return false;
    }
    if (!accessibility->store_ready)
        accessibility->pending_legacy_import = false;
    return true;
}

bool pleb_accessibility_restore_defaults(
    pleb_accessibility *accessibility)
{
    pleb_accessibility_settings before;
    if (!accessibility) return false;
    before = accessibility->settings;
    pleb_accessibility_set_defaults(&accessibility->settings);
    if (accessibility->store_ready &&
        !pleb_accessibility_save(accessibility)) {
        accessibility->settings = before;
        return false;
    }
    if (!accessibility->store_ready)
        accessibility->pending_legacy_import = false;
    return true;
}

bool pleb_accessibility_adopt_legacy(
    pleb_accessibility *accessibility, const game_state *game)
{
    pleb_accessibility_settings before;
    if (!accessibility || !game) return false;
    if (!accessibility->pending_legacy_import) return true;
    before = accessibility->settings;
    accessibility->settings.reduced_motion = game->reduced_motion;
    accessibility->settings.high_contrast = game->high_contrast;
    accessibility->settings.timing_assist = game->timing_assist;
    if (accessibility->store_ready &&
        !pleb_accessibility_save(accessibility)) {
        accessibility->settings = before;
        return false;
    }
    if (!accessibility->store_ready)
        accessibility->pending_legacy_import = false;
    return true;
}

void pleb_accessibility_apply(
    const pleb_accessibility *accessibility,
    game_state *game, game_audio *audio)
{
    pleb_accessibility_settings defaults;
    const pleb_accessibility_settings *settings;
    pleb_accessibility_set_defaults(&defaults);
    settings =
        accessibility &&
        pleb_accessibility_settings_valid(
            &accessibility->settings) ?
        &accessibility->settings : &defaults;
    if (game) {
        game->battle_speed = settings->battle_speed;
        game->rolling_hp_speed = settings->rolling_hp_speed;
        game->reduced_motion = settings->reduced_motion;
        game->high_contrast = settings->high_contrast;
        game->timing_assist = settings->timing_assist;
        game->timing_offset_ticks =
            settings->timing_offset_ticks;
    }
    if (audio)
        game_audio_set_levels(
            audio, settings->master_volume,
            settings->music_volume, settings->effects_volume);
}

const char *pleb_accessibility_option_name(
    pleb_accessibility_option option)
{
    return option >= PLEB_ACCESS_TEXT_SPEED &&
           option < PLEB_ACCESSIBILITY_OPTION_COUNT ?
           ACCESSIBILITY_OPTION_NAMES[option] : "?";
}

static const char *text_speed_name(pleb_text_speed speed)
{
    switch (speed) {
    case PLEB_TEXT_SPEED_NORMAL: return "NORMAL";
    case PLEB_TEXT_SPEED_SLOW: return "SLOW";
    case PLEB_TEXT_SPEED_FAST: return "FAST";
    case PLEB_TEXT_SPEED_INSTANT: return "INSTANT";
    case PLEB_TEXT_SPEED_COUNT: break;
    }
    return "?";
}

static const char *battle_speed_name(pleb_battle_speed speed)
{
    switch (speed) {
    case PLEB_BATTLE_SPEED_NORMAL: return "NORMAL";
    case PLEB_BATTLE_SPEED_RELAXED: return "RELAXED";
    case PLEB_BATTLE_SPEED_FAST: return "FAST";
    case PLEB_BATTLE_SPEED_COUNT: break;
    }
    return "?";
}

static const char *rolling_speed_name(pleb_rolling_hp_speed speed)
{
    switch (speed) {
    case PLEB_ROLLING_HP_SPEED_NORMAL: return "NORMAL";
    case PLEB_ROLLING_HP_SPEED_SLOW: return "SLOW";
    case PLEB_ROLLING_HP_SPEED_FAST: return "FAST";
    case PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE: return "COMMAND PAUSE";
    case PLEB_ROLLING_HP_SPEED_COUNT: break;
    }
    return "?";
}

void pleb_accessibility_option_value(
    const pleb_accessibility_settings *settings,
    pleb_accessibility_option option,
    char *value, size_t value_size)
{
    pleb_accessibility_settings defaults;
    if (!value || value_size == 0u) return;
    if (!pleb_accessibility_settings_valid(settings)) {
        pleb_accessibility_set_defaults(&defaults);
        settings = &defaults;
    }
    switch (option) {
    case PLEB_ACCESS_TEXT_SPEED:
        (void)snprintf(
            value, value_size, "%s",
            text_speed_name(settings->text_speed));
        break;
    case PLEB_ACCESS_BATTLE_SPEED:
        (void)snprintf(
            value, value_size, "%s",
            battle_speed_name(settings->battle_speed));
        break;
    case PLEB_ACCESS_ROLLING_HP:
        (void)snprintf(
            value, value_size, "%s",
            rolling_speed_name(settings->rolling_hp_speed));
        break;
    case PLEB_ACCESS_TIMING:
        (void)snprintf(
            value, value_size, "%s",
            settings->timing_assist ? "WIDE" : "STANDARD");
        break;
    case PLEB_ACCESS_TIMING_OFFSET:
        (void)snprintf(
            value, value_size, "%+d TICKS",
            settings->timing_offset_ticks);
        break;
    case PLEB_ACCESS_UI_SCALE:
        (void)snprintf(
            value, value_size, "%s",
            settings->ui_scale == PLEB_UI_SCALE_COMPACT ? "COMPACT" :
            settings->ui_scale == PLEB_UI_SCALE_LARGE ? "LARGE" :
                                                        "STANDARD");
        break;
    case PLEB_ACCESS_ENCOUNTER_CUES:
        (void)snprintf(
            value, value_size, "%s",
            settings->encounter_cues ==
                PLEB_ENCOUNTER_CUES_SYMBOLS ?
            "SYMBOLS" : "TEXT + SHAPE");
        break;
    case PLEB_ACCESS_REDUCED_MOTION:
        (void)snprintf(
            value, value_size, "%s",
            settings->reduced_motion ? "ON" : "OFF");
        break;
    case PLEB_ACCESS_FLASH:
        (void)snprintf(
            value, value_size, "%s",
            settings->flash_reduction == PLEB_FLASH_REDUCED ?
                "REDUCED" :
            settings->flash_reduction == PLEB_FLASH_OFF ?
                "OFF" : "FULL");
        break;
    case PLEB_ACCESS_HIGH_CONTRAST:
        (void)snprintf(
            value, value_size, "%s",
            settings->high_contrast ? "ON" : "OFF");
        break;
    case PLEB_ACCESS_MASTER_VOLUME:
        (void)snprintf(
            value, value_size, "%d/10",
            settings->master_volume);
        break;
    case PLEB_ACCESS_MUSIC_VOLUME:
        (void)snprintf(
            value, value_size, "%d/10",
            settings->music_volume);
        break;
    case PLEB_ACCESS_EFFECTS_VOLUME:
        (void)snprintf(
            value, value_size, "%d/10",
            settings->effects_volume);
        break;
    default:
        (void)snprintf(value, value_size, "?");
        break;
    }
}

static bool narrative_mode(game_mode mode)
{
    return mode == GAME_MODE_DIALOGUE ||
           mode == GAME_MODE_CAMPAIGN ||
           mode == GAME_MODE_CINEMATIC ||
           mode == GAME_MODE_COMPLETE;
}

static size_t next_character(const char *text, size_t position)
{
    unsigned char lead;
    size_t length;
    size_t index;
    if (!text || text[position] == '\0') return position;
    lead = (unsigned char)text[position];
    length =
        (lead & 0x80u) == 0u ? 1u :
        (lead & 0xe0u) == 0xc0u ? 2u :
        (lead & 0xf0u) == 0xe0u ? 3u :
        (lead & 0xf8u) == 0xf0u ? 4u : 1u;
    for (index = 1u; index < length; ++index)
        if (text[position + index] == '\0' ||
            ((unsigned char)text[position + index] & 0xc0u) != 0x80u)
            return position + 1u;
    return position + length;
}

static void observe_message(
    pleb_accessibility *accessibility, const game_state *game)
{
    size_t length;
    if (!accessibility || !game || !narrative_mode(game->mode))
        return;
    if (accessibility->reveal_mode == game->mode &&
        strcmp(accessibility->reveal_message, game->message) == 0)
        return;
    (void)snprintf(
        accessibility->reveal_message,
        sizeof accessibility->reveal_message,
        "%s", game->message);
    accessibility->reveal_mode = game->mode;
    accessibility->reveal_ticks = 0u;
    length = strlen(accessibility->reveal_message);
    accessibility->reveal_visible =
        accessibility->settings.text_speed ==
            PLEB_TEXT_SPEED_INSTANT ? length : 0u;
}

void pleb_accessibility_step_text(
    pleb_accessibility *accessibility, const game_state *game)
{
    size_t length;
    int characters;
    int index;
    if (!accessibility || !game) return;
    observe_message(accessibility, game);
    if (!narrative_mode(game->mode) ||
        accessibility->reveal_mode != game->mode ||
        strcmp(accessibility->reveal_message, game->message) != 0)
        return;
    length = strlen(accessibility->reveal_message);
    if (accessibility->reveal_visible >= length) return;
    accessibility->reveal_ticks++;
    if (accessibility->settings.text_speed == PLEB_TEXT_SPEED_SLOW &&
        accessibility->reveal_ticks % UINT32_C(3) != UINT32_C(0))
        return;
    characters =
        accessibility->settings.text_speed == PLEB_TEXT_SPEED_FAST ? 4 : 1;
    if (accessibility->settings.text_speed ==
        PLEB_TEXT_SPEED_INSTANT)
        accessibility->reveal_visible = length;
    else
        for (index = 0;
             index < characters &&
             accessibility->reveal_visible < length; ++index)
            accessibility->reveal_visible = next_character(
                accessibility->reveal_message,
                accessibility->reveal_visible);
}

bool pleb_accessibility_reveal_text(
    pleb_accessibility *accessibility, const game_state *game)
{
    size_t length;
    if (!accessibility || !game || !narrative_mode(game->mode))
        return false;
    observe_message(accessibility, game);
    length = strlen(accessibility->reveal_message);
    if (accessibility->reveal_visible >= length) return false;
    accessibility->reveal_visible = length;
    return true;
}

void pleb_accessibility_visible_message(
    const pleb_accessibility *accessibility, const game_state *game,
    char *message, size_t message_size)
{
    size_t visible;
    if (!message || message_size == 0u) return;
    if (!game) {
        message[0] = '\0';
        return;
    }
    if (!accessibility || !narrative_mode(game->mode)) {
        (void)snprintf(message, message_size, "%s", game->message);
        return;
    }
    if (accessibility->reveal_mode != game->mode ||
        strcmp(accessibility->reveal_message, game->message) != 0) {
        if (pleb_accessibility_settings_valid(
                &accessibility->settings) &&
            accessibility->settings.text_speed ==
                PLEB_TEXT_SPEED_INSTANT)
            (void)snprintf(
                message, message_size, "%s", game->message);
        else
            message[0] = '\0';
        return;
    }
    visible = accessibility->reveal_visible;
    if (visible >= message_size) visible = message_size - 1u;
    (void)memcpy(message, game->message, visible);
    message[visible] = '\0';
}

bool pleb_accessibility_fit_view(
    const pleb_accessibility_settings *settings,
    int framebuffer_width, int framebuffer_height,
    ki_td_view *view)
{
    pleb_accessibility_settings defaults;
    ki_td_fit_spec spec;
    if (!view ||
        !ki_td_fit_spec_init(
            &spec, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
            framebuffer_width, framebuffer_height))
        return false;
    if (!pleb_accessibility_settings_valid(settings)) {
        pleb_accessibility_set_defaults(&defaults);
        settings = &defaults;
    }
    spec.scale_policy =
        settings->ui_scale == PLEB_UI_SCALE_LARGE ?
        KI_TD_SCALE_FRACTIONAL : KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    /* A terminal may be tiled below the reference dimensions. A minimum
     * scale must not make the view larger than that terminal. */
    spec.minimum_scale = 0.01f;
    if (settings->ui_scale == PLEB_UI_SCALE_COMPACT) {
        spec.fit_bounds.width = framebuffer_width * 85 / 100;
        spec.fit_bounds.height = framebuffer_height * 85 / 100;
    }
    return ki_td_view_fit(view, &spec);
}

/*
 * The design frame is 480x270 and the default window is 960x540, so the
 * fractional and the integer fit both land on 2.0 and LARGE stopped being
 * larger than STANDARD.  The full frame cannot simply be magnified: the
 * battle command column sits at logical x=8 and the party cards end at
 * y=264, so anything past ~2.08 pushes readable panels off the screen.
 * The panelled layer is centred inside a 320x240 box with 80 logical
 * columns and 15 logical rows of margin, so LARGE magnifies that layer
 * instead - 1.125 fills the margin exactly and clips nothing.
 */
float pleb_accessibility_panel_scale(
    const pleb_accessibility_settings *settings)
{
    if (!settings || !pleb_accessibility_settings_valid(settings))
        return 1.0f;
    return settings->ui_scale == PLEB_UI_SCALE_LARGE ? 1.125f : 1.0f;
}

bool pleb_accessibility_allows_shake(
    const pleb_accessibility_settings *settings)
{
    return !settings ||
           !pleb_accessibility_settings_valid(settings) ||
           settings->flash_reduction == PLEB_FLASH_FULL;
}

float pleb_accessibility_effect_alpha(
    const pleb_accessibility_settings *settings, float alpha)
{
    if (!settings || !pleb_accessibility_settings_valid(settings) ||
        settings->flash_reduction == PLEB_FLASH_FULL)
        return alpha;
    if (settings->flash_reduction == PLEB_FLASH_REDUCED)
        return alpha * 0.25f;
    return 0.0f;
}

void pleb_accessibility_encounter_cue(
    const pleb_accessibility_settings *settings,
    pleb_encounter_advantage advantage,
    char *cue, size_t cue_size)
{
    bool symbols_only =
        settings && pleb_accessibility_settings_valid(settings) &&
        settings->encounter_cues == PLEB_ENCOUNTER_CUES_SYMBOLS;
    const char *shape =
        advantage == PLEB_ADVANTAGE_PARTY ? ">>" :
        advantage == PLEB_ADVANTAGE_ENEMY ? "!!" : "<>";
    const char *text =
        advantage == PLEB_ADVANTAGE_PARTY ?
            (symbols_only ? "PARTY" : "PARTY OPENING") :
        advantage == PLEB_ADVANTAGE_ENEMY ?
            (symbols_only ? "AMBUSH" : "ENEMY AMBUSH") :
            (symbols_only ? "EVEN" : "EVEN OPENING");
    if (!cue || cue_size == 0u) return;
    (void)snprintf(cue, cue_size, "%s %s", shape, text);
}

static bool accessibility_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static uint32_t accessibility_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    hash *= UINT32_C(16777619);
    return hash;
}

static int animation_updates(pleb_battle_speed speed)
{
    game_state game;
    int updates = 0;
    game_init(&game);
    game.mode = GAME_MODE_ENCOUNTER;
    game.battle_speed = speed;
    game.standard_attack_ticks = 12;
    game.standard_attack_actor = PLEB_ROLE_KID;
    game.standard_attack_target = 0;
    while (game.standard_attack_ticks > 0 && updates < 64) {
        game_update(&game);
        updates++;
    }
    return updates;
}

static int rolling_updates(pleb_rolling_hp_speed speed)
{
    game_state game;
    int updates = 0;
    game_init(&game);
    game.joined_mask = UINT32_C(1);
    game.party[PLEB_ROLE_KID].hp = 10;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.rolling_hp_speed = speed;
    while (game.party[PLEB_ROLE_KID].hp == 10 && updates < 16) {
        game_update(&game);
        updates++;
    }
    return updates;
}

static bool replay_text_speeds(
    pleb_accessibility_replay_report *report)
{
    pleb_accessibility accessibility;
    game_state game;
    char visible[PLEB_ACCESSIBILITY_REVEAL_BYTES];
    int speed;
    (void)memset(&accessibility, 0, sizeof accessibility);
    pleb_accessibility_set_defaults(&accessibility.settings);
    game_init(&game);
    game.mode = GAME_MODE_DIALOGUE;
    (void)snprintf(
        game.message, sizeof game.message,
        "Accessible text reveals at a fixed pace.");
    pleb_accessibility_visible_message(
        &accessibility, &game, visible, sizeof visible);
    if (visible[0] != '\0') return false;
    for (speed = PLEB_TEXT_SPEED_NORMAL;
         speed < PLEB_TEXT_SPEED_COUNT; ++speed) {
        accessibility.settings.text_speed = (pleb_text_speed)speed;
        accessibility.reveal_message[0] = '\0';
        accessibility.reveal_mode = GAME_MODE_WORLD;
        accessibility.reveal_visible = 0u;
        accessibility.reveal_ticks = 0u;
        pleb_accessibility_step_text(&accessibility, &game);
        if (speed == PLEB_TEXT_SPEED_NORMAL &&
            accessibility.reveal_visible == 1u)
            report->text_mask |= UINT32_C(0x01);
        else if (speed == PLEB_TEXT_SPEED_SLOW) {
            pleb_accessibility_step_text(&accessibility, &game);
            if (accessibility.reveal_visible != 0u) return false;
            pleb_accessibility_step_text(&accessibility, &game);
            if (accessibility.reveal_visible == 1u)
                report->text_mask |= UINT32_C(0x02);
        } else if (speed == PLEB_TEXT_SPEED_FAST &&
                   accessibility.reveal_visible == 4u) {
            report->text_mask |= UINT32_C(0x04);
        } else if (speed == PLEB_TEXT_SPEED_INSTANT &&
                   accessibility.reveal_visible ==
                       strlen(game.message)) {
            report->text_mask |= UINT32_C(0x08);
        }
        pleb_accessibility_visible_message(
            &accessibility, &game, visible, sizeof visible);
        if (strlen(visible) != accessibility.reveal_visible)
            return false;
        report->reveal_samples++;
    }
    accessibility.settings.text_speed = PLEB_TEXT_SPEED_SLOW;
    accessibility.reveal_message[0] = '\0';
    accessibility.reveal_mode = GAME_MODE_WORLD;
    pleb_accessibility_step_text(&accessibility, &game);
    if (!pleb_accessibility_reveal_text(&accessibility, &game) ||
        accessibility.reveal_visible != strlen(game.message) ||
        pleb_accessibility_reveal_text(&accessibility, &game))
        return false;
    report->text_mask |= UINT32_C(0x10);
    report->reveal_samples++;
    return true;
}

static bool replay_timing_matrix(
    pleb_accessibility_replay_report *report)
{
    int updates;
    game_state game;
    updates = animation_updates(PLEB_BATTLE_SPEED_NORMAL);
    if (updates != 12) return false;
    report->battle_mask |= UINT32_C(0x01);
    report->timer_samples++;
    updates = animation_updates(PLEB_BATTLE_SPEED_RELAXED);
    if (updates != 24) return false;
    report->battle_mask |= UINT32_C(0x02);
    report->timer_samples++;
    updates = animation_updates(PLEB_BATTLE_SPEED_FAST);
    if (updates != 6) return false;
    report->battle_mask |= UINT32_C(0x04);
    report->timer_samples++;

    updates = rolling_updates(PLEB_ROLLING_HP_SPEED_NORMAL);
    if (updates != 2) return false;
    report->rolling_mask |= UINT32_C(0x01);
    report->timer_samples++;
    updates = rolling_updates(PLEB_ROLLING_HP_SPEED_SLOW);
    if (updates != 4) return false;
    report->rolling_mask |= UINT32_C(0x02);
    report->timer_samples++;
    updates = rolling_updates(PLEB_ROLLING_HP_SPEED_FAST);
    if (updates != 1) return false;
    report->rolling_mask |= UINT32_C(0x04);
    report->timer_samples++;

    game_init(&game);
    game.mode = GAME_MODE_ENCOUNTER;
    game.joined_mask = UINT32_C(1);
    game.party[PLEB_ROLE_KID].hp = 10;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.rolling_hp_speed = PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE;
    for (updates = 0; updates < 6; ++updates) game_update(&game);
    if (game.party[PLEB_ROLE_KID].hp != 10) return false;
    report->rolling_mask |= UINT32_C(0x08);
    game.tick = 0u;
    game.standard_attack_ticks = 2;
    game.standard_attack_actor = PLEB_ROLE_KID;
    game.standard_attack_target = 0;
    game_update(&game);
    game_update(&game);
    if (game.party[PLEB_ROLE_KID].hp != 9) return false;
    report->rolling_mask |= UINT32_C(0x10);
    report->timer_samples += 2;
    return true;
}

static bool replay_visual_matrix(
    pleb_accessibility_replay_report *report)
{
    pleb_accessibility_settings settings;
    ki_td_view compact;
    ki_td_view standard;
    ki_td_view large;
    char cue[64];
    int advantage;
    pleb_accessibility_set_defaults(&settings);
    settings.ui_scale = PLEB_UI_SCALE_COMPACT;
    if (!pleb_accessibility_fit_view(
            &settings, 960, 540, &compact))
        return false;
    report->visual_mask |= UINT32_C(0x01);
    report->scale_samples++;
    settings.ui_scale = PLEB_UI_SCALE_STANDARD;
    if (!pleb_accessibility_fit_view(
            &settings, 960, 540, &standard))
        return false;
    report->visual_mask |= UINT32_C(0x02);
    report->scale_samples++;
    settings.ui_scale = PLEB_UI_SCALE_LARGE;
    /* The three steps have to stay separable at the default window: the
     * frame fit ranks compact below standard, and the panel layer ranks
     * standard below large where the frame itself has no room to grow. */
    if (!pleb_accessibility_fit_view(
            &settings, 960, 540, &large) ||
        !(compact.scale < standard.scale &&
          standard.scale <= large.scale))
        return false;
    {
        pleb_accessibility_settings step = settings;
        float compact_panel;
        float standard_panel;
        float large_panel =
            pleb_accessibility_panel_scale(&settings) * large.scale;
        step.ui_scale = PLEB_UI_SCALE_COMPACT;
        compact_panel =
            pleb_accessibility_panel_scale(&step) * compact.scale;
        step.ui_scale = PLEB_UI_SCALE_STANDARD;
        standard_panel =
            pleb_accessibility_panel_scale(&step) * standard.scale;
        if (!(compact_panel < standard_panel &&
              standard_panel < large_panel))
            return false;
    }
    report->visual_mask |= UINT32_C(0x04);
    report->scale_samples++;

    settings.flash_reduction = PLEB_FLASH_FULL;
    if (!pleb_accessibility_allows_shake(&settings) ||
        fabsf(pleb_accessibility_effect_alpha(
                   &settings, 0.8f) - 0.8f) > 0.0001f)
        return false;
    report->visual_mask |= UINT32_C(0x08);
    settings.flash_reduction = PLEB_FLASH_REDUCED;
    if (pleb_accessibility_allows_shake(&settings) ||
        fabsf(pleb_accessibility_effect_alpha(
                   &settings, 0.8f) - 0.2f) > 0.0001f)
        return false;
    report->visual_mask |= UINT32_C(0x10);
    settings.flash_reduction = PLEB_FLASH_OFF;
    if (pleb_accessibility_allows_shake(&settings) ||
        pleb_accessibility_effect_alpha(&settings, 0.8f) != 0.0f)
        return false;
    report->visual_mask |= UINT32_C(0x20);

    settings.flash_reduction = PLEB_FLASH_FULL;
    settings.encounter_cues = PLEB_ENCOUNTER_CUES_DETAILED;
    for (advantage = PLEB_ADVANTAGE_NORMAL;
         advantage < PLEB_ADVANTAGE_COUNT; ++advantage) {
        pleb_accessibility_encounter_cue(
            &settings, (pleb_encounter_advantage)advantage,
            cue, sizeof cue);
        if ((advantage == PLEB_ADVANTAGE_PARTY &&
             (strstr(cue, ">>") == NULL ||
              strstr(cue, "PARTY OPENING") == NULL)) ||
            (advantage == PLEB_ADVANTAGE_ENEMY &&
             (strstr(cue, "!!") == NULL ||
              strstr(cue, "ENEMY AMBUSH") == NULL)) ||
            (advantage == PLEB_ADVANTAGE_NORMAL &&
             (strstr(cue, "<>") == NULL ||
              strstr(cue, "EVEN OPENING") == NULL)))
            return false;
    }
    report->visual_mask |= UINT32_C(0x40);
    settings.encounter_cues = PLEB_ENCOUNTER_CUES_SYMBOLS;
    pleb_accessibility_encounter_cue(
        &settings, PLEB_ADVANTAGE_ENEMY, cue, sizeof cue);
    if (strstr(cue, "!!") == NULL ||
        strstr(cue, "OPENING") != NULL)
        return false;
    report->visual_mask |= UINT32_C(0x80);
    return true;
}

static bool replay_audio_matrix(
    pleb_accessibility *accessibility,
    pleb_accessibility_replay_report *report)
{
    game_audio audio;
    if (!game_audio_init(&audio, false)) return false;
    accessibility->settings.master_volume = 5;
    accessibility->settings.music_volume = 3;
    accessibility->settings.effects_volume = 7;
    pleb_accessibility_apply(accessibility, NULL, &audio);
    if (fabsf(kilix_game_audio_bus_gain(
                   &audio.runtime, KILIX_GAME_AUDIO_BUS_MASTER) -
               0.5f) > 0.0001f) {
        game_audio_shutdown(&audio);
        return false;
    }
    report->audio_mask |= UINT32_C(0x01);
    report->audio_samples++;
    if (fabsf(kilix_game_audio_bus_gain(
                   &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) -
               0.3f) > 0.0001f) {
        game_audio_shutdown(&audio);
        return false;
    }
    report->audio_mask |= UINT32_C(0x02);
    report->audio_samples++;
    if (fabsf(kilix_game_audio_bus_gain(
                   &audio.runtime, KILIX_GAME_AUDIO_BUS_SFX) -
               0.7f) > 0.0001f ||
        fabsf(kilix_game_audio_bus_gain(
                   &audio.runtime, KILIX_GAME_AUDIO_BUS_UI) -
               0.7f) > 0.0001f ||
        fabsf(kilix_game_audio_bus_gain(
                   &audio.runtime, KILIX_GAME_AUDIO_BUS_AMBIENCE) -
               0.7f) > 0.0001f) {
        game_audio_shutdown(&audio);
        return false;
    }
    report->audio_mask |= UINT32_C(0x04);
    report->audio_samples += 3;
    accessibility->settings.master_volume = 0;
    pleb_accessibility_apply(accessibility, NULL, &audio);
    if (kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MASTER) != 0.0f) {
        game_audio_shutdown(&audio);
        return false;
    }
    report->audio_mask |= UINT32_C(0x08);
    report->audio_samples++;
    game_audio_shutdown(&audio);
    return true;
}

bool pleb_accessibility_replay_test(
    const char *base_directory,
    pleb_accessibility_replay_report *report,
    char *error, size_t error_size)
{
    pleb_accessibility accessibility;
    pleb_accessibility restored;
    pleb_accessibility_settings customized;
    pleb_accessibility_settings defaults;
    pleb_accessibility_settings legacy_expected;
    pleb_accessibility_replay_report result;
    uint8_t legacy_payload[PLEB_ACCESSIBILITY_SETTINGS_BYTES];
    uint8_t malformed[PLEB_ACCESSIBILITY_SETTINGS_BYTES];
    size_t migrated_size = 0u;
    game_state game;
    uint32_t hash = UINT32_C(2166136261);
    int option;
    if (!base_directory)
        return accessibility_fail(
            error, error_size, "base directory is required");
    (void)memset(&result, 0, sizeof result);
    if (!pleb_accessibility_init(
            &accessibility, base_directory))
        return accessibility_fail(
            error, error_size,
            "accessibility settings store could not initialize");
    if (!accessibility.pending_legacy_import) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "missing settings did not expose legacy import");
    }
    game_init(&game);
    game.reduced_motion = true;
    game.high_contrast = true;
    game.timing_assist = true;
    if (!pleb_accessibility_adopt_legacy(
            &accessibility, &game) ||
        accessibility.pending_legacy_import ||
        !accessibility.settings.reduced_motion ||
        !accessibility.settings.high_contrast ||
        !accessibility.settings.timing_assist) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "legacy campaign access settings were not imported");
    }
    result.persistence_mask |= UINT32_C(0x01);
    result.persistence_roundtrips++;

    for (option = PLEB_ACCESS_TEXT_SPEED;
         option < PLEB_ACCESSIBILITY_OPTION_COUNT; ++option) {
        char value[32];
        int direction =
            option >= PLEB_ACCESS_MASTER_VOLUME ? -1 : 1;
        if (!pleb_accessibility_adjust(
                &accessibility,
                (pleb_accessibility_option)option,
                direction)) {
            pleb_accessibility_close(&accessibility);
            return accessibility_fail(
                error, error_size,
                "an accessibility option could not be adjusted");
        }
        pleb_accessibility_option_value(
            &accessibility.settings,
            (pleb_accessibility_option)option,
            value, sizeof value);
        if (value[0] == '\0' ||
            strcmp(
                pleb_accessibility_option_name(
                    (pleb_accessibility_option)option),
                "?") == 0) {
            pleb_accessibility_close(&accessibility);
            return accessibility_fail(
                error, error_size,
                "an accessibility option lacks a label or value");
        }
        result.settings_mask |=
            UINT32_C(1) << (unsigned int)option;
        result.adjustments++;
    }
    if (!replay_text_speeds(&result) ||
        result.text_mask != ACCESS_REPLAY_TEXT_ALL) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size, "text-speed matrix failed");
    }
    if (!replay_timing_matrix(&result) ||
        result.battle_mask != ACCESS_REPLAY_BATTLE_ALL ||
        result.rolling_mask != ACCESS_REPLAY_ROLLING_ALL) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "battle or rolling-HP timing matrix failed");
    }
    if (!replay_visual_matrix(&result) ||
        result.visual_mask != ACCESS_REPLAY_VISUAL_ALL) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size, "visual accessibility matrix failed");
    }
    if (!replay_audio_matrix(&accessibility, &result) ||
        result.audio_mask != ACCESS_REPLAY_AUDIO_ALL) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size, "audio-level matrix failed");
    }

    customized = accessibility.settings;
    customized.text_speed = PLEB_TEXT_SPEED_INSTANT;
    customized.battle_speed = PLEB_BATTLE_SPEED_FAST;
    customized.rolling_hp_speed =
        PLEB_ROLLING_HP_SPEED_COMMAND_PAUSE;
    customized.ui_scale = PLEB_UI_SCALE_LARGE;
    customized.flash_reduction = PLEB_FLASH_OFF;
    customized.encounter_cues = PLEB_ENCOUNTER_CUES_SYMBOLS;
    customized.reduced_motion = true;
    customized.high_contrast = true;
    customized.timing_assist = true;
    customized.timing_offset_ticks = -8;
    customized.master_volume = 6;
    customized.music_volume = 4;
    customized.effects_volume = 8;
    accessibility.settings = customized;
    if (!pleb_accessibility_save(&accessibility)) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "custom accessibility settings could not be saved");
    }
    pleb_accessibility_close(&accessibility);
    if (!pleb_accessibility_init(&restored, base_directory) ||
        !settings_equal(&restored.settings, &customized) ||
        restored.pending_legacy_import) {
        pleb_accessibility_close(&restored);
        return accessibility_fail(
            error, error_size,
            "accessibility settings did not round trip exactly");
    }
    result.persistence_mask |= UINT32_C(0x02);
    result.persistence_roundtrips++;

    (void)memset(legacy_payload, 0, sizeof legacy_payload);
    (void)memcpy(legacy_payload, "PBAC", 4u);
    access_put_u32(
        legacy_payload, 4u, ACCESSIBILITY_SETTINGS_LEGACY_VERSION);
    access_put_u32(legacy_payload, 8u, UINT32_C(12));
    legacy_payload[12] = (uint8_t)customized.text_speed;
    legacy_payload[13] = (uint8_t)customized.battle_speed;
    legacy_payload[14] = (uint8_t)customized.rolling_hp_speed;
    legacy_payload[15] = (uint8_t)customized.ui_scale;
    legacy_payload[16] = (uint8_t)customized.flash_reduction;
    legacy_payload[17] = (uint8_t)customized.encounter_cues;
    legacy_payload[18] =
        customized.reduced_motion ? UINT8_C(1) : UINT8_C(0);
    legacy_payload[19] =
        customized.high_contrast ? UINT8_C(1) : UINT8_C(0);
    legacy_payload[20] =
        customized.timing_assist ? UINT8_C(1) : UINT8_C(0);
    legacy_payload[21] = (uint8_t)customized.master_volume;
    legacy_payload[22] = (uint8_t)customized.music_volume;
    legacy_payload[23] = (uint8_t)customized.effects_volume;
    if (kilixstate_save(
            &restored.store, legacy_payload,
            sizeof legacy_payload) != KILIXSTATE_OK) {
        pleb_accessibility_close(&restored);
        return accessibility_fail(
            error, error_size,
            "legacy settings fixture could not be written");
    }
    pleb_accessibility_close(&restored);
    legacy_expected = customized;
    legacy_expected.timing_offset_ticks = 0;
    if (!pleb_accessibility_init(&accessibility, base_directory) ||
        !settings_equal(
            &accessibility.settings, &legacy_expected) ||
        accessibility.pending_legacy_import ||
        kilixstate_load(
            &accessibility.store, legacy_payload,
            sizeof legacy_payload, &migrated_size) != KILIXSTATE_OK ||
        migrated_size != sizeof legacy_payload ||
        access_get_u32(legacy_payload, 4u) !=
            ACCESSIBILITY_SETTINGS_VERSION ||
        access_get_u32(legacy_payload, 8u) !=
            (uint32_t)PLEB_ACCESSIBILITY_OPTION_COUNT) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "legacy settings did not migrate to the current format");
    }
    result.persistence_mask |= UINT32_C(0x10);
    result.persistence_roundtrips++;

    (void)memset(malformed, UINT8_C(0xff), sizeof malformed);
    if (kilixstate_save(
            &accessibility.store, malformed, sizeof malformed) !=
        KILIXSTATE_OK) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "malformed settings fixture could not be written");
    }
    pleb_accessibility_close(&accessibility);
    if (!pleb_accessibility_init(&accessibility, base_directory)) {
        return accessibility_fail(
            error, error_size,
            "malformed settings recovery could not initialize");
    }
    pleb_accessibility_set_defaults(&defaults);
    if (!settings_equal(&accessibility.settings, &defaults) ||
        accessibility.pending_legacy_import) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "malformed settings did not recover to defaults");
    }
    result.persistence_mask |= UINT32_C(0x04);
    if (!pleb_accessibility_save(&accessibility)) {
        pleb_accessibility_close(&accessibility);
        return accessibility_fail(
            error, error_size,
            "recovered defaults were not atomically writable");
    }
    result.persistence_mask |= UINT32_C(0x08);
    pleb_accessibility_close(&accessibility);

    if (result.settings_mask != ACCESS_REPLAY_SETTINGS_ALL ||
        result.persistence_mask != ACCESS_REPLAY_PERSISTENCE_ALL)
        return accessibility_fail(
            error, error_size,
            "accessibility coverage masks are incomplete");
    hash = accessibility_hash_step(hash, result.settings_mask);
    hash = accessibility_hash_step(hash, result.text_mask);
    hash = accessibility_hash_step(hash, result.battle_mask);
    hash = accessibility_hash_step(hash, result.rolling_mask);
    hash = accessibility_hash_step(hash, result.visual_mask);
    hash = accessibility_hash_step(hash, result.audio_mask);
    hash = accessibility_hash_step(hash, result.persistence_mask);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.adjustments);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.reveal_samples);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.timer_samples);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.scale_samples);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.audio_samples);
    hash = accessibility_hash_step(
        hash, (uint32_t)result.persistence_roundtrips);
    result.hash = hash;
    if (PLEB_ACCESSIBILITY_EXPECTED_REPLAY_CRC != 0u &&
        result.hash != PLEB_ACCESSIBILITY_EXPECTED_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "accessibility replay hash expected=%08x actual=%08x",
                PLEB_ACCESSIBILITY_EXPECTED_REPLAY_CRC,
                result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
