#include "game.h"

#include "content.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef PLEB_BOUND_DATA_DIR
#define PLEB_BOUND_DATA_DIR "/usr/local/share/pleb-bound"
#endif

#define AUDIO_AMBIENCE_FADE_RATE 1.0f
#define AUDIO_DUCK_RELEASE_SECONDS 0.25f
#define AUDIO_RECOVERY_SECONDS 2.6f
#define AUDIO_MILESTONE_SECONDS 2.7f
#define AUDIO_FINALE_SECONDS 7.0f

#define AUDIO_DEFEAT_SECONDS 6.1f

#define AUDIO_REPLAY_STATE_ALL UINT32_C(0x000000ff)
#define AUDIO_REPLAY_SCENE_ALL UINT32_C(0x000001ff)
#define AUDIO_REPLAY_AMBIENCE_ALL UINT32_C(0x0000001f)
#define AUDIO_REPLAY_BUS_ALL UINT32_C(0x0000001f)
#define AUDIO_REPLAY_TRANSITION_ALL UINT32_C(0x000000ff)
#define AUDIO_REPLAY_LOOP_ALL UINT32_C(0x0000003f)
#define AUDIO_REPLAY_DUCK_ALL UINT32_C(0x0000000f)
#define AUDIO_REPLAY_FADE_ALL UINT32_C(0x0000003f)
#define AUDIO_REPLAY_SETTINGS_ALL UINT32_C(0x0000000f)

static const kilix_game_music_scene_spec AUDIO_SCENES[] = {
    {PLEB_AUDIO_SCENE_WORLD, GAME_AUDIO_MUSIC_WORLD, 0u, 0.65f, true},
    {PLEB_AUDIO_SCENE_BATTLE, GAME_AUDIO_MUSIC_BATTLE, 0u, 0.78f, true},
    {PLEB_AUDIO_SCENE_BOSS, GAME_AUDIO_MUSIC_BOSS, 0u, 0.85f, true},
    {PLEB_AUDIO_SCENE_STRANGE, GAME_AUDIO_MUSIC_BOSS, 0u, 0.52f, true},
    {PLEB_AUDIO_SCENE_UI, GAME_AUDIO_MUSIC_UI, 0u, 0.42f, true},
    {PLEB_AUDIO_SCENE_RECOVERY, GAME_AUDIO_RECOVERY_STING, 0u, 0.62f,
     false},
    {PLEB_AUDIO_SCENE_MILESTONE, GAME_AUDIO_MILESTONE_STING, 0u, 0.72f,
     false},
    {PLEB_AUDIO_SCENE_FINALE, GAME_AUDIO_FINALE_STING, 0u, 0.76f, false},
    {PLEB_AUDIO_SCENE_DEFEAT, GAME_AUDIO_DEFEAT_STING, 0u, 0.70f, false}
};

_Static_assert(
    GAME_AUDIO_CUE_COUNT ==
        (uint32_t)GAME_AUDIO_AMBIENCE_MAPLE + UINT32_C(1),
    "audio cue count must match the stable cue registry");
_Static_assert(
    sizeof AUDIO_SCENES / sizeof AUDIO_SCENES[0] ==
        PLEB_AUDIO_SCENE_COUNT,
    "every audio scene must have one music mapping");

static uint32_t audio_hash_step(uint32_t hash, uint32_t value)
{
    hash ^= value;
    hash *= UINT32_C(16777619);
    return hash;
}

static bool fail_audio(char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static kilix_game_audio_bus cue_bus(game_audio_cue cue)
{
    if (cue == GAME_AUDIO_CONFIRM || cue == GAME_AUDIO_CANCEL ||
        cue == GAME_AUDIO_ERROR || cue == GAME_AUDIO_DIALOGUE ||
        cue == GAME_AUDIO_CURSOR || cue == GAME_AUDIO_TEXT)
        return KILIX_GAME_AUDIO_BUS_UI;
    if (cue >= GAME_AUDIO_MUSIC_WORLD &&
        cue <= GAME_AUDIO_DEFEAT_STING)
        return KILIX_GAME_AUDIO_BUS_MUSIC;
    if (cue >= GAME_AUDIO_AMBIENCE_NEIGHBORHOOD &&
        cue <= GAME_AUDIO_AMBIENCE_MAPLE)
        return KILIX_GAME_AUDIO_BUS_AMBIENCE;
    return KILIX_GAME_AUDIO_BUS_SFX;
}

static game_audio_cue event_cue(game_event event)
{
    switch (event) {
    case GAME_EVENT_ENCOUNTER: return GAME_AUDIO_ENCOUNTER;
    case GAME_EVENT_SAVE: return GAME_AUDIO_SAVE;
    case GAME_EVENT_CANCEL: return GAME_AUDIO_CANCEL;
    case GAME_EVENT_ERROR: return GAME_AUDIO_ERROR;
    case GAME_EVENT_DIALOGUE: return GAME_AUDIO_DIALOGUE;
    case GAME_EVENT_ITEM: return GAME_AUDIO_ITEM;
    case GAME_EVENT_EQUIP: return GAME_AUDIO_EQUIP;
    case GAME_EVENT_HEAL: return GAME_AUDIO_HEAL;
    case GAME_EVENT_STATUS: return GAME_AUDIO_STATUS;
    case GAME_EVENT_LEVEL: return GAME_AUDIO_LEVEL;
    case GAME_EVENT_PSI: return GAME_AUDIO_PSI;
    case GAME_EVENT_HIT: return GAME_AUDIO_HIT;
    case GAME_EVENT_CRITICAL: return GAME_AUDIO_CRITICAL;
    case GAME_EVENT_VICTORY: return GAME_AUDIO_VICTORY;
    case GAME_EVENT_DOOR: return GAME_AUDIO_DOOR;
    case GAME_EVENT_PHONE: return GAME_AUDIO_PHONE;
    case GAME_EVENT_PARTY: return GAME_AUDIO_PARTY;
    case GAME_EVENT_STRANGE: return GAME_AUDIO_STRANGE;
    case GAME_EVENT_MISS: return GAME_AUDIO_MISS;
    case GAME_EVENT_NOTICE: return GAME_AUDIO_NOTICE;
    case GAME_EVENT_PARTY_ADVANTAGE: return GAME_AUDIO_PARTY_ADVANTAGE;
    case GAME_EVENT_ENEMY_ADVANTAGE: return GAME_AUDIO_ENEMY_ADVANTAGE;
    case GAME_EVENT_ENEMY_JOIN: return GAME_AUDIO_ENEMY_JOIN;
    case GAME_EVENT_INSTANT_VICTORY:
        return GAME_AUDIO_INSTANT_VICTORY;
    case GAME_EVENT_STEP: return GAME_AUDIO_STEP;
    case GAME_EVENT_CURSOR: return GAME_AUDIO_CURSOR;
    case GAME_EVENT_CHECK: return GAME_AUDIO_CHECK;
    case GAME_EVENT_CASH: return GAME_AUDIO_CASH;
    case GAME_EVENT_TEXT: return GAME_AUDIO_TEXT;
    case GAME_EVENT_NONE:
    case GAME_EVENT_CONFIRM:
        return GAME_AUDIO_CONFIRM;
    }
    return GAME_AUDIO_CONFIRM;
}

static float audio_level_gain(int level)
{
    if (level < 0) level = 0;
    if (level > 10) level = 10;
    return (float)level / 10.0f;
}

static game_audio_cue ambience_cue(pleb_audio_ambience ambience)
{
    switch (ambience) {
    case PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD:
        return GAME_AUDIO_AMBIENCE_NEIGHBORHOOD;
    case PLEB_AUDIO_AMBIENCE_MERCANTILE:
        return GAME_AUDIO_AMBIENCE_MERCANTILE;
    case PLEB_AUDIO_AMBIENCE_CIVIC:
        return GAME_AUDIO_AMBIENCE_CIVIC;
    case PLEB_AUDIO_AMBIENCE_UNCANNY:
        return GAME_AUDIO_AMBIENCE_UNCANNY;
    case PLEB_AUDIO_AMBIENCE_MAPLE:
        return GAME_AUDIO_AMBIENCE_MAPLE;
    case PLEB_AUDIO_AMBIENCE_NONE:
    case PLEB_AUDIO_AMBIENCE_COUNT:
        return GAME_AUDIO_AMBIENCE_NEIGHBORHOOD;
    }
    return GAME_AUDIO_AMBIENCE_NEIGHBORHOOD;
}

/* Place identity is authored per area rather than derived from the shared
 * environment profile, so Maple Loop can own a bed no other region uses. */
static pleb_audio_ambience area_ambience(const game_state *game)
{
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    if (!area) return PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD;
    switch (area->ambience) {
    case PLEB_AREA_AMBIENCE_NEIGHBORHOOD:
        return PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD;
    case PLEB_AREA_AMBIENCE_MERCANTILE:
        return PLEB_AUDIO_AMBIENCE_MERCANTILE;
    case PLEB_AREA_AMBIENCE_CIVIC:
        return PLEB_AUDIO_AMBIENCE_CIVIC;
    case PLEB_AREA_AMBIENCE_UNCANNY:
        return PLEB_AUDIO_AMBIENCE_UNCANNY;
    case PLEB_AREA_AMBIENCE_MAPLE:
        return PLEB_AUDIO_AMBIENCE_MAPLE;
    case PLEB_AREA_AMBIENCE_COUNT:
        break;
    }
    return PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD;
}

/* The authored per-area music track picks which field bed the world scene
 * plays; unsettled regions carry the tension bed instead of the calm one. */
static bool area_prefers_strange_music(const game_state *game)
{
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    return area && area->music == PLEB_AREA_MUSIC_STRANGE;
}

static bool has_strange_condition(const game_state *game)
{
    int member;
    if (!game) return false;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            game->party[member].condition == PLEB_CONDITION_STRANGE)
            return true;
    return false;
}

/* Rolling HP has not landed yet, so a member whose counter is still falling
 * toward zero is the moment the warning belongs to. */
static bool has_rolling_danger(const game_state *game)
{
    int member;
    if (!game) return false;
    for (member = 0; member < PLEB_PARTY_COUNT; ++member)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != UINT32_C(0) &&
            game->party[member].hp > 0 &&
            game->party[member].target_hp <= 0)
            return true;
    return false;
}

static uint32_t surrender_mask(const game_state *game)
{
    uint32_t mask = UINT32_C(0);
    int slot;
    if (!game) return mask;
    for (slot = 0; slot < game->enemy_count && slot < PLEB_ENEMY_SLOTS;
         ++slot)
        if (game->enemies[slot].condition == PLEB_ENEMY_SURRENDERED)
            mask |= UINT32_C(1) << (unsigned int)slot;
    return mask;
}

static bool has_ui_audio_mode(const game_state *game)
{
    if (!game) return false;
    switch (game->mode) {
    case GAME_MODE_INVENTORY:
    case GAME_MODE_FORMATION:
    case GAME_MODE_TRAVEL:
    case GAME_MODE_SERVICE:
    case GAME_MODE_POWER:
    case GAME_MODE_ROLE:
        return true;
    case GAME_MODE_WORLD:
    case GAME_MODE_ENCOUNTER:
    case GAME_MODE_DIALOGUE:
    case GAME_MODE_COMPLETE:
    case GAME_MODE_CAMPAIGN:
    case GAME_MODE_CINEMATIC:
        return false;
    }
    return false;
}

static pleb_audio_state persistent_state(
    const game_state *game, bool ui_open)
{
    const pleb_group_def *group;
    if (ui_open || has_ui_audio_mode(game))
        return PLEB_AUDIO_STATE_UI;
    group = game ? pleb_group(game->encounter_group) : NULL;
    if (game && game->mode == GAME_MODE_ENCOUNTER && group && group->boss)
        return PLEB_AUDIO_STATE_BOSS;
    if (has_strange_condition(game))
        return PLEB_AUDIO_STATE_STRANGE;
    if (game && game->mode == GAME_MODE_ENCOUNTER)
        return PLEB_AUDIO_STATE_BATTLE;
    return PLEB_AUDIO_STATE_WORLD;
}

static pleb_audio_scene state_scene(
    const game_audio *audio, pleb_audio_state state)
{
    switch (state) {
    case PLEB_AUDIO_STATE_WORLD:
        return audio && audio->area_strange_music ?
            PLEB_AUDIO_SCENE_STRANGE : PLEB_AUDIO_SCENE_WORLD;
    case PLEB_AUDIO_STATE_BATTLE: return PLEB_AUDIO_SCENE_BATTLE;
    case PLEB_AUDIO_STATE_BOSS: return PLEB_AUDIO_SCENE_BOSS;
    case PLEB_AUDIO_STATE_STRANGE: return PLEB_AUDIO_SCENE_STRANGE;
    case PLEB_AUDIO_STATE_UI: return PLEB_AUDIO_SCENE_UI;
    case PLEB_AUDIO_STATE_RECOVERY: return PLEB_AUDIO_SCENE_RECOVERY;
    case PLEB_AUDIO_STATE_MILESTONE:
        return audio && audio->observed_complete ?
            PLEB_AUDIO_SCENE_FINALE : PLEB_AUDIO_SCENE_MILESTONE;
    case PLEB_AUDIO_STATE_DEFEAT: return PLEB_AUDIO_SCENE_DEFEAT;
    case PLEB_AUDIO_STATE_COUNT:
        break;
    }
    return PLEB_AUDIO_SCENE_WORLD;
}

static float state_ambience_gain(pleb_audio_state state)
{
    switch (state) {
    case PLEB_AUDIO_STATE_WORLD: return 0.35f;
    case PLEB_AUDIO_STATE_BATTLE: return 0.22f;
    case PLEB_AUDIO_STATE_BOSS: return 0.16f;
    case PLEB_AUDIO_STATE_STRANGE: return 0.28f;
    case PLEB_AUDIO_STATE_UI: return 0.10f;
    case PLEB_AUDIO_STATE_RECOVERY: return 0.14f;
    case PLEB_AUDIO_STATE_MILESTONE: return 0.08f;
    case PLEB_AUDIO_STATE_DEFEAT: return 0.06f;
    case PLEB_AUDIO_STATE_COUNT:
        break;
    }
    return 0.0f;
}

static float ambience_target_for(const game_audio *audio)
{
    float duck = audio && audio->duck_seconds > 0.0f ?
        audio->duck_gain : 1.0f;
    return audio ? state_ambience_gain(audio->state) * duck : 0.0f;
}

static void apply_ambience_voice(game_audio *audio)
{
    float pitch;
    float gain;
    if (!audio || audio->ambience_voice <= 0) return;
    pitch = audio->state == PLEB_AUDIO_STATE_STRANGE ? 0.88f : 1.0f;
    gain = audio->master_gain * audio->effects_gain *
           audio->ambience_gain;
    (void)pcmmix_voice_set(
        &audio->runtime.mixer, audio->ambience_voice, gain, pitch);
}

static void stop_ambience(game_audio *audio)
{
    if (!audio) return;
    if (audio->ambience_voice > 0)
        (void)pcmmix_voice_stop(
            &audio->runtime.mixer, audio->ambience_voice);
    audio->ambience_voice = -1;
    audio->ambience = PLEB_AUDIO_AMBIENCE_NONE;
}

static void start_ambience(
    game_audio *audio, pleb_audio_ambience ambience)
{
    if (!audio || ambience < PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD ||
        ambience >= PLEB_AUDIO_AMBIENCE_COUNT)
        return;
    audio->ambience = ambience;
    audio->pending_ambience = PLEB_AUDIO_AMBIENCE_NONE;
    audio->ambience_gain = 0.0f;
    audio->ambience_target = ambience_target_for(audio);
    audio->ambience_fading_out = false;
    audio->ambience_voice = kilix_game_audio_loop(
        &audio->runtime, (uint32_t)ambience_cue(ambience),
        KILIX_GAME_AUDIO_BUS_AMBIENCE, 0.0f, 1.0f);
    audio->ambience_transitions++;
    apply_ambience_voice(audio);
}

static void select_ambience(
    game_audio *audio, pleb_audio_ambience desired)
{
    if (!audio) return;
    if (desired < PLEB_AUDIO_AMBIENCE_NONE ||
        desired >= PLEB_AUDIO_AMBIENCE_COUNT)
        desired = PLEB_AUDIO_AMBIENCE_NONE;
    if (audio->ambience == PLEB_AUDIO_AMBIENCE_NONE) {
        if (desired != PLEB_AUDIO_AMBIENCE_NONE)
            start_ambience(audio, desired);
        return;
    }
    if (desired == audio->ambience && !audio->ambience_fading_out) {
        audio->pending_ambience = PLEB_AUDIO_AMBIENCE_NONE;
        audio->ambience_target = ambience_target_for(audio);
        return;
    }
    audio->pending_ambience = desired;
    audio->ambience_target = 0.0f;
    audio->ambience_fading_out = true;
}

static void set_audio_state(
    game_audio *audio, pleb_audio_state state,
    pleb_audio_ambience environment)
{
    pleb_audio_scene scene;
    pleb_audio_ambience selected = environment;
    if (!audio || state < PLEB_AUDIO_STATE_WORLD ||
        state >= PLEB_AUDIO_STATE_COUNT)
        return;
    if (state == PLEB_AUDIO_STATE_STRANGE)
        selected = PLEB_AUDIO_AMBIENCE_UNCANNY;
    if (audio->state != state) {
        audio->state = state;
        audio->state_transitions++;
    }
    scene = state_scene(audio, state);
    if (audio->scene != scene) {
        audio->scene = scene;
        audio->scene_transitions++;
        (void)kilix_game_audio_set_scene(
            &audio->runtime, (uint32_t)scene);
    }
    select_ambience(audio, selected);
}

static void begin_duck(game_audio *audio, float seconds, float gain)
{
    if (!audio || !isfinite(seconds) || seconds <= 0.0f ||
        !isfinite(gain))
        return;
    if (gain < 0.0f) gain = 0.0f;
    if (gain > 1.0f) gain = 1.0f;
    if (seconds > audio->duck_seconds) audio->duck_seconds = seconds;
    if (gain < audio->duck_gain) audio->duck_gain = gain;
    kilix_game_audio_fade_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
        audio->music_gain * audio->duck_gain, 0.08f);
    audio->ambience_target = ambience_target_for(audio);
}

static void begin_transient(
    game_audio *audio, pleb_audio_state state, float seconds,
    pleb_audio_ambience environment)
{
    if (!audio || !isfinite(seconds) || seconds <= 0.0f) return;
    audio->transient_seconds = seconds;
    set_audio_state(audio, state, environment);
}

bool game_audio_init(game_audio *audio, bool live)
{
    kilix_game_audio_cue_spec cues[GAME_AUDIO_CUE_COUNT];
    kilix_game_audio_options options;
    char error[160];
    uint32_t cue;

    if (!audio) return false;
    (void)memset(audio, 0, sizeof *audio);
    audio->state = PLEB_AUDIO_STATE_COUNT;
    audio->persistent_state = PLEB_AUDIO_STATE_WORLD;
    audio->scene = PLEB_AUDIO_SCENE_COUNT;
    audio->ambience = PLEB_AUDIO_AMBIENCE_NONE;
    audio->persistent_ambience = PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD;
    audio->pending_ambience = PLEB_AUDIO_AMBIENCE_NONE;
    audio->ambience_voice = -1;
    audio->master_gain = 1.0f;
    audio->music_gain = 1.0f;
    audio->effects_gain = 1.0f;
    audio->duck_gain = 1.0f;
    audio->last_cue = GAME_AUDIO_CONFIRM;
    audio->last_bus = KILIX_GAME_AUDIO_BUS_MASTER;
    for (cue = 0u; cue < GAME_AUDIO_CUE_COUNT; ++cue) {
        cues[cue] = (kilix_game_audio_cue_spec){
            cue, 0u, GAME_PROFILE.audio_paths[cue], 1.0f, 1.0f, false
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
    options.scenes = AUDIO_SCENES;
    options.scene_count =
        sizeof AUDIO_SCENES / sizeof AUDIO_SCENES[0];
    options.mixer.offline = !live;
    options.require_mixer = !live;
    return kilix_game_audio_init(
        &audio->runtime, &options, error, sizeof error);
}

void game_audio_set_levels(game_audio *audio, int master, int music,
                           int effects)
{
    float selected_music;
    if (!audio) return;
    audio->master_gain = audio_level_gain(master);
    audio->music_gain = audio_level_gain(music);
    audio->effects_gain = audio_level_gain(effects);
    selected_music = audio->music_gain *
        (audio->duck_seconds > 0.0f ? audio->duck_gain : 1.0f);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MASTER,
        audio->master_gain);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
        selected_music);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_SFX,
        audio->effects_gain);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_UI,
        audio->effects_gain);
    kilix_game_audio_set_bus(
        &audio->runtime, KILIX_GAME_AUDIO_BUS_AMBIENCE,
        audio->effects_gain);
    apply_ambience_voice(audio);
}

void game_audio_play(game_audio *audio, game_audio_cue cue)
{
    kilix_game_audio_bus bus;
    if (!audio || (int)cue < 0 ||
        (uint32_t)cue >= GAME_AUDIO_CUE_COUNT)
        return;
    bus = cue_bus(cue);
    audio->last_cue = cue;
    audio->last_bus = bus;
    (void)kilix_game_audio_play(
        &audio->runtime, (uint32_t)cue, bus, 1.0f, 1.0f);
}

void game_audio_notify(game_audio *audio, const game_state *game,
                       game_event event)
{
    pleb_audio_ambience environment;
    if (!audio || event == GAME_EVENT_NONE) return;
    game_audio_play(audio, event_cue(event));
    environment = area_ambience(game);
    if (event == GAME_EVENT_HEAL &&
        audio->state != PLEB_AUDIO_STATE_MILESTONE) {
        begin_transient(
            audio, PLEB_AUDIO_STATE_RECOVERY,
            AUDIO_RECOVERY_SECONDS, environment);
        begin_duck(audio, 0.50f, 0.55f);
    } else if (event == GAME_EVENT_CONFIRM ||
               event == GAME_EVENT_CANCEL ||
               event == GAME_EVENT_ERROR ||
               event == GAME_EVENT_DIALOGUE) {
        begin_duck(audio, 0.12f, 0.80f);
    } else if (event == GAME_EVENT_ENCOUNTER ||
               event == GAME_EVENT_CRITICAL ||
               event == GAME_EVENT_VICTORY ||
               event == GAME_EVENT_LEVEL ||
               event == GAME_EVENT_PARTY ||
               event == GAME_EVENT_STRANGE) {
        begin_duck(audio, 0.42f, 0.55f);
    }
}

void game_audio_sync(game_audio *audio, const game_state *game,
                     bool ui_open)
{
    pleb_audio_state selected;
    pleb_audio_ambience environment;
    uint32_t new_milestones;
    uint32_t surrenders;
    uint32_t new_surrenders;
    bool new_completion;
    bool enemy_attack_started;
    bool rolling_danger;
    bool defeated;
    bool was_synced;
    if (!audio || !game) return;
    was_synced = audio->synced;
    selected = persistent_state(game, ui_open);
    environment = area_ambience(game);
    audio->persistent_state = selected;
    audio->persistent_ambience = environment;
    audio->area_strange_music = area_prefers_strange_music(game);
    new_milestones =
        game->milestone_flags & ~audio->observed_milestones;
    new_completion =
        game->campaign_complete && !audio->observed_complete;
    enemy_attack_started =
        game->enemy_attack_ticks > 0 &&
        audio->observed_enemy_attack_ticks <= 0;
    rolling_danger = has_rolling_danger(game);
    surrenders = surrender_mask(game);
    new_surrenders = surrenders & ~audio->observed_surrender_mask;
    defeated = game->defeat_count != audio->observed_defeat_count;
    audio->observed_milestones = game->milestone_flags;
    audio->observed_complete = game->campaign_complete;
    audio->observed_enemy_attack_ticks = game->enemy_attack_ticks;
    audio->observed_surrender_mask = surrenders;
    audio->observed_defeat_count = game->defeat_count;
    audio->synced = true;
    if (was_synced && enemy_attack_started)
        game_audio_play(audio, GAME_AUDIO_ENEMY_ATTACK);
    if (was_synced && new_surrenders != UINT32_C(0))
        game_audio_play(audio, GAME_AUDIO_SURRENDER);
    if (was_synced && rolling_danger && !audio->observed_rolling_danger)
        game_audio_play(audio, GAME_AUDIO_ROLLING_DANGER);
    audio->observed_rolling_danger = rolling_danger;
    if (was_synced && defeated) {
        game_audio_play(audio, GAME_AUDIO_DEFEAT);
        begin_transient(
            audio, PLEB_AUDIO_STATE_DEFEAT, AUDIO_DEFEAT_SECONDS,
            environment);
        begin_duck(audio, 0.60f, 0.45f);
        return;
    }
    if (was_synced &&
        (new_milestones != UINT32_C(0) || new_completion)) {
        begin_transient(
            audio, PLEB_AUDIO_STATE_MILESTONE,
            new_completion ? AUDIO_FINALE_SECONDS :
                             AUDIO_MILESTONE_SECONDS,
            environment);
        begin_duck(audio, 0.55f, 0.50f);
        return;
    }
    if (audio->transient_seconds > 0.0f)
        set_audio_state(audio, audio->state, environment);
    else
        set_audio_state(audio, selected, environment);
}

static void update_ambience(game_audio *audio, float seconds)
{
    float step;
    if (!audio || audio->ambience == PLEB_AUDIO_AMBIENCE_NONE) return;
    step = AUDIO_AMBIENCE_FADE_RATE * seconds;
    if (audio->ambience_gain < audio->ambience_target) {
        audio->ambience_gain += step;
        if (audio->ambience_gain > audio->ambience_target)
            audio->ambience_gain = audio->ambience_target;
    } else if (audio->ambience_gain > audio->ambience_target) {
        audio->ambience_gain -= step;
        if (audio->ambience_gain < audio->ambience_target)
            audio->ambience_gain = audio->ambience_target;
    }
    apply_ambience_voice(audio);
    if (audio->ambience_fading_out &&
        audio->ambience_gain <= 0.0f) {
        pleb_audio_ambience next = audio->pending_ambience;
        stop_ambience(audio);
        audio->ambience_fading_out = false;
        audio->pending_ambience = PLEB_AUDIO_AMBIENCE_NONE;
        if (next != PLEB_AUDIO_AMBIENCE_NONE)
            start_ambience(audio, next);
    }
}

void game_audio_update(game_audio *audio, float seconds)
{
    if (!audio || !isfinite(seconds) || seconds <= 0.0f) return;
    kilix_game_audio_update(&audio->runtime, seconds);
    update_ambience(audio, seconds);
    if (audio->duck_seconds > 0.0f) {
        audio->duck_seconds -= seconds;
        if (audio->duck_seconds <= 0.0f) {
            audio->duck_seconds = 0.0f;
            audio->duck_gain = 1.0f;
            kilix_game_audio_fade_bus(
                &audio->runtime, KILIX_GAME_AUDIO_BUS_MUSIC,
                audio->music_gain, AUDIO_DUCK_RELEASE_SECONDS);
            audio->ambience_target = ambience_target_for(audio);
        }
    }
    if (audio->transient_seconds > 0.0f) {
        audio->transient_seconds -= seconds;
        if (audio->transient_seconds <= 0.0f) {
            audio->transient_seconds = 0.0f;
            set_audio_state(
                audio, audio->persistent_state,
                audio->persistent_ambience);
        }
    }
}

void game_audio_shutdown(game_audio *audio)
{
    if (!audio) return;
    stop_ambience(audio);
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
    game_state game;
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
    if (audio.runtime.loaded_cues != GAME_AUDIO_CUE_COUNT ||
        audio.runtime.scene_count != PLEB_AUDIO_SCENE_COUNT) {
        game_audio_shutdown(&audio);
        return false;
    }
    game_init(&game);
    game_audio_sync(&audio, &game, false);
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

static int group_with_boss_flag(bool boss)
{
    size_t index;
    for (index = 0u; index < PLEB_GROUP_COUNT; ++index)
        if (PLEB_GROUPS[index].boss == boss &&
            index <= (size_t)INT_MAX)
            return (int)index;
    return -1;
}

static int area_with_ambience(pleb_area_ambience ambience)
{
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index)
        if (PLEB_AREAS[index].ambience == ambience &&
            index <= (size_t)INT_MAX)
            return (int)index;
    return -1;
}

static int area_with_music(pleb_area_music music)
{
    size_t index;
    for (index = 0u; index < PLEB_AREA_COUNT; ++index)
        if (PLEB_AREAS[index].music == music &&
            index <= (size_t)INT_MAX)
            return (int)index;
    return -1;
}

static void record_audio_state(
    const game_audio *audio, pleb_audio_replay_report *report)
{
    if (!audio || !report) return;
    if (audio->state >= PLEB_AUDIO_STATE_WORLD &&
        audio->state < PLEB_AUDIO_STATE_COUNT)
        report->state_mask |=
            UINT32_C(1) << (unsigned int)audio->state;
    if (audio->scene >= PLEB_AUDIO_SCENE_WORLD &&
        audio->scene < PLEB_AUDIO_SCENE_COUNT)
        report->scene_mask |=
            UINT32_C(1) << (unsigned int)audio->scene;
    if (audio->ambience >= PLEB_AUDIO_AMBIENCE_NEIGHBORHOOD &&
        audio->ambience < PLEB_AUDIO_AMBIENCE_COUNT)
        report->ambience_mask |=
            UINT32_C(1) << (unsigned int)audio->ambience;
}

static void replay_update(
    game_audio *audio, pleb_audio_replay_report *report, float seconds)
{
    game_audio_update(audio, seconds);
    report->updates++;
}

bool game_audio_replay_test(pleb_audio_replay_report *report,
                            char *error, size_t error_size)
{
    game_audio audio;
    game_state game;
    pleb_audio_replay_report result = {0};
    const int16_t *music_before;
    int ordinary_group;
    int boss_group;
    int strange_area;
    int bed;
    uint32_t hash = UINT32_C(2166136261);

    if (!report) return fail_audio(error, error_size, "report is null");
    *report = result;
    ordinary_group = group_with_boss_flag(false);
    boss_group = group_with_boss_flag(true);
    strange_area = area_with_music(PLEB_AREA_MUSIC_STRANGE);
    if (ordinary_group < 0 || boss_group < 0)
        return fail_audio(error, error_size, "battle groups are incomplete");
    if (strange_area < 0 ||
        area_with_music(PLEB_AREA_MUSIC_TOWN) < 0)
        return fail_audio(
            error, error_size, "authored music tracks are incomplete");
    if (!game_audio_init(&audio, false))
        return fail_audio(error, error_size, "offline audio init failed");
    if (audio.runtime.loaded_cues != GAME_AUDIO_CUE_COUNT) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "runtime cue bank is incomplete");
    }
    game_init(&game);
    game_audio_set_levels(&audio, 8, 4, 2);
    if (fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MASTER) - 0.8f) >
            0.0001f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "master setting did not apply");
    }
    result.settings_mask |= UINT32_C(0x01);
    result.bus_mask |=
        UINT32_C(1) << KILIX_GAME_AUDIO_BUS_MASTER;
    if (fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) - 0.4f) >
            0.0001f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "music setting did not apply");
    }
    result.settings_mask |= UINT32_C(0x02);
    if (fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_SFX) - 0.2f) >
            0.0001f ||
        fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_UI) - 0.2f) >
            0.0001f ||
        fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_AMBIENCE) - 0.2f) >
            0.0001f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "effects setting did not apply");
    }
    result.settings_mask |= UINT32_C(0x04);
    game_audio_set_levels(&audio, 0, 4, 2);
    if (kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MASTER) != 0.0f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "master mute did not apply");
    }
    result.settings_mask |= UINT32_C(0x08);
    game_audio_set_levels(&audio, 8, 4, 2);

    game_audio_play(&audio, GAME_AUDIO_CONFIRM);
    result.bus_mask |= UINT32_C(1) << (unsigned int)audio.last_bus;
    game_audio_play(&audio, GAME_AUDIO_HIT);
    result.bus_mask |= UINT32_C(1) << (unsigned int)audio.last_bus;
    game_audio_play(&audio, GAME_AUDIO_MUSIC_WORLD);
    result.bus_mask |= UINT32_C(1) << (unsigned int)audio.last_bus;
    game_audio_play(&audio, GAME_AUDIO_AMBIENCE_NEIGHBORHOOD);
    result.bus_mask |= UINT32_C(1) << (unsigned int)audio.last_bus;

    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_WORLD ||
        audio.scene != PLEB_AUDIO_SCENE_WORLD ||
        audio.ambience != PLEB_AUDIO_AMBIENCE_MAPLE ||
        pcmmix_music_current(&audio.runtime.mixer) == NULL) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "world audio state failed");
    }
    result.loop_mask |= UINT32_C(0x01);
    replay_update(&audio, &result, 0.05f);
    if (audio.ambience_gain <= 0.0f ||
        audio.ambience_gain >= audio.ambience_target) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "ambience fade-in did not begin");
    }
    result.fade_mask |= UINT32_C(0x01);
    replay_update(&audio, &result, 0.40f);
    if (fabsf(audio.ambience_gain - audio.ambience_target) > 0.0001f ||
        audio.ambience_voice <= 0 ||
        !pcmmix_voice_active(
            &audio.runtime.mixer, audio.ambience_voice)) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "world ambience did not loop");
    }
    result.fade_mask |= UINT32_C(0x02);
    result.loop_mask |= UINT32_C(0x10);

    game.mode = GAME_MODE_ENCOUNTER;
    game.encounter_group = ordinary_group;
    music_before = pcmmix_music_current(&audio.runtime.mixer);
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_BATTLE ||
        pcmmix_music_current(&audio.runtime.mixer) == music_before) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "battle music did not crossfade");
    }
    result.transition_mask |= UINT32_C(0x01);
    result.loop_mask |= UINT32_C(0x02);
    result.fade_mask |= UINT32_C(0x10);

    game.enemy_attack_ticks = PLEB_ENEMY_ATTACK_TICKS;
    game_audio_sync(&audio, &game, false);
    if (audio.last_cue != GAME_AUDIO_ENEMY_ATTACK) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "enemy attack cue did not start");
    }
    game.enemy_attack_ticks = 0;
    game_audio_sync(&audio, &game, false);

    game.encounter_group = boss_group;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_BOSS ||
        audio.scene != PLEB_AUDIO_SCENE_BOSS) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "boss audio state failed");
    }
    result.transition_mask |= UINT32_C(0x02);
    result.loop_mask |= UINT32_C(0x04);

    game.mode = GAME_MODE_WORLD;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_STRANGE;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_STRANGE ||
        audio.scene != PLEB_AUDIO_SCENE_STRANGE ||
        audio.pending_ambience != PLEB_AUDIO_AMBIENCE_UNCANNY) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "strange audio state failed");
    }
    result.transition_mask |= UINT32_C(0x04);
    result.loop_mask |= UINT32_C(0x08);

    game.mode = GAME_MODE_INVENTORY;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_UI ||
        audio.scene != PLEB_AUDIO_SCENE_UI) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "game UI audio state failed");
    }
    game_audio_sync(&audio, &game, true);
    if (audio.state != PLEB_AUDIO_STATE_UI ||
        audio.scene != PLEB_AUDIO_SCENE_UI) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "system UI audio state failed");
    }
    result.transition_mask |= UINT32_C(0x08);

    game.mode = GAME_MODE_WORLD;
    game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_NONE;
    game_audio_notify(&audio, &game, GAME_EVENT_HEAL);
    result.events++;
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_RECOVERY ||
        audio.scene != PLEB_AUDIO_SCENE_RECOVERY ||
        audio.duck_seconds <= 0.0f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "recovery audio state failed");
    }
    result.transition_mask |= UINT32_C(0x10);
    result.duck_mask |= UINT32_C(0x01);
    game_audio_sync(&audio, &game, false);
    replay_update(&audio, &result, 0.04f);
    if (kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) >= 0.4f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "music duck did not fade down");
    }
    result.duck_mask |= UINT32_C(0x02);
    replay_update(&audio, &result, 0.50f);
    if (audio.duck_seconds != 0.0f || audio.duck_gain != 1.0f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "music duck did not release");
    }
    result.duck_mask |= UINT32_C(0x04);
    replay_update(&audio, &result, 0.125f);
    if (kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) <= 0.22f ||
        kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) >= 0.4f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "music release fade skipped");
    }
    result.fade_mask |= UINT32_C(0x20);
    replay_update(&audio, &result, 0.30f);
    if (fabsf(kilix_game_audio_bus_gain(
            &audio.runtime, KILIX_GAME_AUDIO_BUS_MUSIC) - 0.4f) >
            0.0001f) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "music duck did not restore");
    }
    result.duck_mask |= UINT32_C(0x08);
    replay_update(&audio, &result, 1.80f);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_WORLD) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "recovery state did not return");
    }
    result.transition_mask |= UINT32_C(0x20);

    /* Maple Loop owns the opening bed, so every other authored bed still
     * has to prove it crossfades in from somewhere else. */
    for (bed = PLEB_AREA_AMBIENCE_NEIGHBORHOOD;
         bed < PLEB_AREA_AMBIENCE_MAPLE;
         ++bed) {
        int area = area_with_ambience((pleb_area_ambience)bed);
        pleb_audio_ambience previous = audio.ambience;
        if (area < 0) {
            game_audio_shutdown(&audio);
            return fail_audio(
                error, error_size, "authored ambience area is missing");
        }
        game.area = area;
        game_audio_sync(&audio, &game, false);
        if (!audio.ambience_fading_out ||
            audio.ambience_target != 0.0f) {
            game_audio_shutdown(&audio);
            return fail_audio(
                error, error_size, "ambience crossfade did not fade out");
        }
        result.fade_mask |= UINT32_C(0x04);
        replay_update(&audio, &result, 0.50f);
        if (audio.ambience_gain != 0.0f ||
            audio.ambience == previous) {
            game_audio_shutdown(&audio);
            return fail_audio(
                error, error_size, "ambience crossfade did not swap");
        }
        result.fade_mask |= UINT32_C(0x08);
        record_audio_state(&audio, &result);
        replay_update(&audio, &result, 0.40f);
        record_audio_state(&audio, &result);
    }
    if (result.ambience_mask != AUDIO_REPLAY_AMBIENCE_ALL) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "authored ambience coverage is incomplete");
    }
    result.loop_mask |= UINT32_C(0x20);

    game.area = strange_area;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_WORLD ||
        audio.scene != PLEB_AUDIO_SCENE_STRANGE) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "authored region music did not select");
    }
    replay_update(&audio, &result, 0.60f);
    game.area = 0;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.scene != PLEB_AUDIO_SCENE_WORLD) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "region music did not return to the field");
    }
    replay_update(&audio, &result, 0.60f);

    game.defeat_count++;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_DEFEAT ||
        audio.scene != PLEB_AUDIO_SCENE_DEFEAT ||
        audio.last_cue != GAME_AUDIO_DEFEAT) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "defeat sting did not start");
    }
    replay_update(&audio, &result, AUDIO_DEFEAT_SECONDS + 0.10f);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_WORLD) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "defeat sting did not return");
    }

    game.party[PLEB_ROLE_KID].target_hp = 0;
    game_audio_sync(&audio, &game, false);
    if (audio.last_cue != GAME_AUDIO_ROLLING_DANGER) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "rolling danger cue did not start");
    }
    game.party[PLEB_ROLE_KID].target_hp =
        game.party[PLEB_ROLE_KID].hp;
    game_audio_sync(&audio, &game, false);

    game.enemy_count = 1;
    game.enemies[0].condition = PLEB_ENEMY_SURRENDERED;
    game_audio_sync(&audio, &game, false);
    if (audio.last_cue != GAME_AUDIO_SURRENDER) {
        game_audio_shutdown(&audio);
        return fail_audio(
            error, error_size, "surrender cue did not start");
    }
    game.enemies[0].condition = PLEB_ENEMY_NORMAL;
    game.enemy_count = 0;
    game_audio_sync(&audio, &game, false);

    game.milestone_flags |= UINT32_C(1);
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_MILESTONE ||
        audio.scene != PLEB_AUDIO_SCENE_MILESTONE) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "milestone sting did not start");
    }
    result.transition_mask |= UINT32_C(0x40);
    replay_update(&audio, &result, 2.80f);
    record_audio_state(&audio, &result);
    if (audio.state != PLEB_AUDIO_STATE_WORLD) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "milestone sting did not return");
    }
    result.transition_mask |= UINT32_C(0x80);

    game.milestone_flags |= UINT32_C(2);
    game.campaign_complete = true;
    game_audio_sync(&audio, &game, false);
    record_audio_state(&audio, &result);
    if (audio.scene != PLEB_AUDIO_SCENE_FINALE) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "finale sting did not start");
    }
    replay_update(&audio, &result, 7.10f);
    record_audio_state(&audio, &result);

    game_audio_notify(&audio, &game, GAME_EVENT_CONFIRM);
    result.events++;
    game_audio_notify(&audio, &game, GAME_EVENT_CRITICAL);
    result.events++;
    game_audio_notify(&audio, &game, GAME_EVENT_VICTORY);
    result.events++;
    replay_update(&audio, &result, 0.70f);

    result.state_transitions = (int)audio.state_transitions;
    result.scene_transitions = (int)audio.scene_transitions;
    result.ambience_transitions = (int)audio.ambience_transitions;
    if (result.state_mask != AUDIO_REPLAY_STATE_ALL ||
        result.scene_mask != AUDIO_REPLAY_SCENE_ALL ||
        result.bus_mask != AUDIO_REPLAY_BUS_ALL ||
        result.transition_mask != AUDIO_REPLAY_TRANSITION_ALL ||
        result.loop_mask != AUDIO_REPLAY_LOOP_ALL ||
        result.duck_mask != AUDIO_REPLAY_DUCK_ALL ||
        result.fade_mask != AUDIO_REPLAY_FADE_ALL ||
        result.settings_mask != AUDIO_REPLAY_SETTINGS_ALL ||
        result.events != 4 ||
        result.state_transitions < PLEB_AUDIO_STATE_COUNT ||
        result.scene_transitions < PLEB_AUDIO_SCENE_COUNT ||
        result.ambience_transitions < PLEB_AUDIO_AMBIENCE_COUNT) {
        game_audio_shutdown(&audio);
        return fail_audio(error, error_size, "audio replay coverage failed");
    }
    hash = audio_hash_step(hash, result.state_mask);
    hash = audio_hash_step(hash, result.scene_mask);
    hash = audio_hash_step(hash, result.ambience_mask);
    hash = audio_hash_step(hash, result.bus_mask);
    hash = audio_hash_step(hash, result.transition_mask);
    hash = audio_hash_step(hash, result.loop_mask);
    hash = audio_hash_step(hash, result.duck_mask);
    hash = audio_hash_step(hash, result.fade_mask);
    hash = audio_hash_step(hash, result.settings_mask);
    hash = audio_hash_step(hash, (uint32_t)result.state_transitions);
    hash = audio_hash_step(hash, (uint32_t)result.scene_transitions);
    hash = audio_hash_step(hash, (uint32_t)result.ambience_transitions);
    hash = audio_hash_step(hash, (uint32_t)result.events);
    hash = audio_hash_step(hash, (uint32_t)result.updates);
    hash = audio_hash_step(hash, (uint32_t)audio.runtime.loaded_cues);
    result.hash = hash;
    game_audio_shutdown(&audio);
    *report = result;
    if (result.hash != GAME_EXPECTED_AUDIO_REPLAY_CRC) {
        char message[96];
        (void)snprintf(
            message, sizeof message,
            "audio replay hash %08x does not match golden %08x",
            result.hash, GAME_EXPECTED_AUDIO_REPLAY_CRC);
        return fail_audio(error, error_size, message);
    }
    return true;
}
