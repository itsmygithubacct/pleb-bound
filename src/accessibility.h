#ifndef PLEB_BOUND_ACCESSIBILITY_H
#define PLEB_BOUND_ACCESSIBILITY_H

#include "game.h"

#define PLEB_ACCESSIBILITY_OPTION_COUNT 13
#define PLEB_ACCESSIBILITY_VOLUME_MAX 10
#define PLEB_ACCESSIBILITY_SETTINGS_BYTES 44u
#define PLEB_ACCESSIBILITY_REVEAL_BYTES 128
#define PLEB_ACCESSIBILITY_EXPECTED_REPLAY_CRC UINT32_C(0x3526d564)

typedef enum pleb_text_speed {
    PLEB_TEXT_SPEED_NORMAL = 0,
    PLEB_TEXT_SPEED_SLOW,
    PLEB_TEXT_SPEED_FAST,
    PLEB_TEXT_SPEED_INSTANT,
    PLEB_TEXT_SPEED_COUNT
} pleb_text_speed;

typedef enum pleb_ui_scale {
    PLEB_UI_SCALE_STANDARD = 0,
    PLEB_UI_SCALE_COMPACT,
    PLEB_UI_SCALE_LARGE,
    PLEB_UI_SCALE_COUNT
} pleb_ui_scale;

typedef enum pleb_flash_reduction {
    PLEB_FLASH_FULL = 0,
    PLEB_FLASH_REDUCED,
    PLEB_FLASH_OFF,
    PLEB_FLASH_COUNT
} pleb_flash_reduction;

typedef enum pleb_encounter_cues {
    PLEB_ENCOUNTER_CUES_DETAILED = 0,
    PLEB_ENCOUNTER_CUES_SYMBOLS,
    PLEB_ENCOUNTER_CUES_COUNT
} pleb_encounter_cues;

typedef enum pleb_accessibility_option {
    PLEB_ACCESS_TEXT_SPEED = 0,
    PLEB_ACCESS_BATTLE_SPEED,
    PLEB_ACCESS_ROLLING_HP,
    PLEB_ACCESS_TIMING,
    PLEB_ACCESS_TIMING_OFFSET,
    PLEB_ACCESS_UI_SCALE,
    PLEB_ACCESS_ENCOUNTER_CUES,
    PLEB_ACCESS_REDUCED_MOTION,
    PLEB_ACCESS_FLASH,
    PLEB_ACCESS_HIGH_CONTRAST,
    PLEB_ACCESS_MASTER_VOLUME,
    PLEB_ACCESS_MUSIC_VOLUME,
    PLEB_ACCESS_EFFECTS_VOLUME
} pleb_accessibility_option;

typedef struct pleb_accessibility_settings {
    pleb_text_speed text_speed;
    pleb_battle_speed battle_speed;
    pleb_rolling_hp_speed rolling_hp_speed;
    pleb_ui_scale ui_scale;
    pleb_flash_reduction flash_reduction;
    pleb_encounter_cues encounter_cues;
    bool reduced_motion;
    bool high_contrast;
    bool timing_assist;
    int timing_offset_ticks;
    int master_volume;
    int music_volume;
    int effects_volume;
} pleb_accessibility_settings;

typedef struct pleb_accessibility {
    pleb_accessibility_settings settings;
    kilixstate_store store;
    size_t reveal_visible;
    uint32_t reveal_ticks;
    game_mode reveal_mode;
    bool store_ready;
    bool pending_legacy_import;
    char reveal_message[PLEB_ACCESSIBILITY_REVEAL_BYTES];
} pleb_accessibility;

typedef struct pleb_accessibility_replay_report {
    uint32_t settings_mask;
    uint32_t text_mask;
    uint32_t battle_mask;
    uint32_t rolling_mask;
    uint32_t visual_mask;
    uint32_t audio_mask;
    uint32_t persistence_mask;
    uint32_t hash;
    int adjustments;
    int reveal_samples;
    int timer_samples;
    int scale_samples;
    int audio_samples;
    int persistence_roundtrips;
} pleb_accessibility_replay_report;

void pleb_accessibility_set_defaults(pleb_accessibility_settings *settings);
bool pleb_accessibility_settings_valid(
    const pleb_accessibility_settings *settings);
bool pleb_accessibility_init(
    pleb_accessibility *accessibility, const char *base_directory);
void pleb_accessibility_close(pleb_accessibility *accessibility);
bool pleb_accessibility_save(pleb_accessibility *accessibility);
bool pleb_accessibility_adjust(
    pleb_accessibility *accessibility,
    pleb_accessibility_option option, int direction);
bool pleb_accessibility_restore_defaults(
    pleb_accessibility *accessibility);
bool pleb_accessibility_adopt_legacy(
    pleb_accessibility *accessibility, const game_state *game);
void pleb_accessibility_apply(
    const pleb_accessibility *accessibility,
    game_state *game, game_audio *audio);

const char *pleb_accessibility_option_name(
    pleb_accessibility_option option);
void pleb_accessibility_option_value(
    const pleb_accessibility_settings *settings,
    pleb_accessibility_option option,
    char *value, size_t value_size);

void pleb_accessibility_step_text(
    pleb_accessibility *accessibility, const game_state *game);
bool pleb_accessibility_reveal_text(
    pleb_accessibility *accessibility, const game_state *game);
void pleb_accessibility_visible_message(
    const pleb_accessibility *accessibility, const game_state *game,
    char *message, size_t message_size);

bool pleb_accessibility_fit_view(
    const pleb_accessibility_settings *settings,
    int framebuffer_width, int framebuffer_height,
    ki_td_view *view);
/* Magnification applied to the centred panel layer.  The full frame
 * cannot grow past its own layout at a 16:9 window, so LARGE spends the
 * panel layer's margin instead of clipping the readable HUD. */
float pleb_accessibility_panel_scale(
    const pleb_accessibility_settings *settings);
bool pleb_accessibility_allows_shake(
    const pleb_accessibility_settings *settings);
float pleb_accessibility_effect_alpha(
    const pleb_accessibility_settings *settings, float alpha);
void pleb_accessibility_encounter_cue(
    const pleb_accessibility_settings *settings,
    pleb_encounter_advantage advantage,
    char *cue, size_t cue_size);

bool pleb_accessibility_replay_test(
    const char *base_directory,
    pleb_accessibility_replay_report *report,
    char *error, size_t error_size);

#endif
