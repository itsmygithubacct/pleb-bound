#include "game.h"

#include <stdio.h>
#include <string.h>

#ifndef PLEB_BOUND_DATA_DIR
#define PLEB_BOUND_DATA_DIR "/usr/local/share/pleb-bound"
#endif

static kilix_game_audio_bus cue_bus(game_audio_cue cue)
{
    return cue == GAME_AUDIO_CONFIRM || cue == GAME_AUDIO_CANCEL ||
           cue == GAME_AUDIO_ERROR || cue == GAME_AUDIO_DIALOGUE
        ? KILIX_GAME_AUDIO_BUS_UI
        : KILIX_GAME_AUDIO_BUS_SFX;
}

bool game_audio_init(game_audio *audio, bool live)
{
    kilix_game_audio_cue_spec cues[GAME_AUDIO_CUE_COUNT];
    kilix_game_audio_options options;
    char paths[GAME_AUDIO_CUE_COUNT][256];
    char error[160];
    uint32_t cue;

    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue) {
        int written = snprintf(paths[cue], sizeof paths[cue],
                               "audio/core/suburban/%s",
                               GAME_PROFILE.audio_paths[cue]);
        if (written < 0 || (size_t)written >= sizeof paths[cue])
            return false;
        cues[cue] = (kilix_game_audio_cue_spec){
            cue, 0u, paths[cue], 1.0f, 1.0f, false
        };
    }
    kilix_game_audio_options_init(&options);
    options.cue_count = GAME_AUDIO_CUE_COUNT;
    options.random_seed = UINT32_C(0xa710);
    options.data.environment_variable = "PLEB_BOUND_DATA_DIR";
    options.data.local_root = "assets";
    options.data.installed_root = PLEB_BOUND_DATA_DIR;
    options.cues = cues;
    options.cue_spec_count = GAME_AUDIO_CUE_COUNT;
    options.mixer.offline = !live;
    options.require_mixer = !live;
    return kilix_game_audio_init(&audio->runtime, &options,
                                 error, sizeof error);
}

static float audio_level_gain(int level)
{
    if (level < 0) level = 0;
    if (level > 10) level = 10;
    return (float)level / 10.0f;
}

void game_audio_set_levels(game_audio *audio, int master, int music,
                           int effects)
{
    float effect_gain;
    if (!audio) return;
    effect_gain = audio_level_gain(effects);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MASTER,
        audio_level_gain(master));
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
        audio_level_gain(music));
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_SFX, effect_gain);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_UI, effect_gain);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_AMBIENCE, effect_gain);
}

void game_audio_play(game_audio *audio, game_audio_cue cue)
{
    if (!audio || cue < GAME_AUDIO_CONFIRM ||
        (uint32_t)cue >= GAME_AUDIO_CUE_COUNT)
        return;
    (void)kilix_game_audio_play(&audio->runtime, (uint32_t)cue,
                                cue_bus(cue), 1.0f, 1.0f);
}

void game_audio_update(game_audio *audio, float seconds)
{
    if (audio) kilix_game_audio_update(&audio->runtime, seconds);
}

void game_audio_shutdown(game_audio *audio)
{
    if (!audio) return;
    kilix_game_audio_shutdown(&audio->runtime);
    (void)memset(audio, 0, sizeof *audio);
}

bool game_audio_selftest(void)
{
    static const int16_t impulse[] = {
        12000, 7000, 2000, -3000, -5000, -2500, 0, 0
    };
    const pcmmix_sample sample = {
        impulse, sizeof impulse / sizeof impulse[0]
    };
    kilix_game_audio_options options;
    game_audio audio;
    char error[160];
    int16_t output[64];
    bool nonzero = false;
    size_t index;

    (void)memset(&audio, 0, sizeof audio);
    kilix_game_audio_options_init(&options);
    options.cue_count = GAME_AUDIO_CUE_COUNT;
    options.mixer.offline = true;
    options.require_mixer = true;
    if (!kilix_game_audio_init(&audio.runtime, &options,
                               error, sizeof error))
        return false;
    if (!pcmmix_bank_set_borrowed(&audio.runtime.bank,
                                  GAME_AUDIO_CONFIRM, 0u,
                                  &sample, 1.0f, 1.0f)) {
        game_audio_shutdown(&audio);
        return false;
    }
    if (kilix_game_audio_play(&audio.runtime, GAME_AUDIO_CONFIRM,
                              KILIX_GAME_AUDIO_BUS_UI,
                              1.0f, 1.0f) <= 0) {
        game_audio_shutdown(&audio);
        return false;
    }
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    game_audio_shutdown(&audio);
    return nonzero;
}

bool game_audio_assets_selftest(size_t *loaded_cues)
{
    game_audio audio;
    int16_t output[8192];
    size_t index;
    uint32_t cue;
    bool nonzero = false;

    if (loaded_cues) *loaded_cues = 0u;
    if (!game_audio_init(&audio, false)) return false;
    if (audio.runtime.loaded_cues == 0u) {
        game_audio_shutdown(&audio);
        return true;
    }
    if (audio.runtime.loaded_cues != GAME_AUDIO_CUE_COUNT) {
        game_audio_shutdown(&audio);
        return false;
    }
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue)
        game_audio_play(&audio, (game_audio_cue)cue);
    (void)memset(output, 0, sizeof output);
    pcmmix_mix_block(&audio.runtime.mixer, output,
                     sizeof output / sizeof output[0]);
    for (index = 0u; index < sizeof output / sizeof output[0]; ++index)
        if (output[index] != 0) nonzero = true;
    if (loaded_cues) *loaded_cues = audio.runtime.loaded_cues;
    game_audio_shutdown(&audio);
    return nonzero;
}
