#include "graphics.h"
#include "game.h"

#include "kilix_assets.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifndef PLEB_BOUND_DATA_DIR
#define PLEB_BOUND_DATA_DIR "/usr/local/share/pleb-bound"
#endif

#define GRAPHICS_PATH_BYTES 512u
#define GRAPHICS_MANIFEST_LIMIT (1024u * 1024u)
#define GRAPHICS_CACHE_BYTES (128u * 1024u * 1024u)
#define GRAPHICS_BACKDROP_COUNT 4
#define CHARACTER_CELL 222u
#define HERO_ROW_COUNT 4u

typedef struct sprite_metrics {
    int left;
    int right;
    int top;
    int bottom;
    double spine_x;
} sprite_metrics;

typedef struct atlas_expectation {
    const char *id;
    uint32_t columns;
    uint32_t rows;
} atlas_expectation;

typedef struct game_graphics_impl {
    kilix_asset_cache cache;
    kilix_asset_manifest manifest;
    const kilix_asset_image *atlas_images[GAME_GRAPHICS_ATLAS_COUNT];
    kilix_asset_atlas atlases[GAME_GRAPHICS_ATLAS_COUNT];
    const kilix_asset_image *backdrops[GRAPHICS_BACKDROP_COUNT];
    uint8_t *battle_backdrop_pixels;
    ki_td_rgba8 battle_backdrops[GRAPHICS_BACKDROP_COUNT][2];
    const kilix_asset_image *maple_loop_world;
    const kilix_asset_image *cinematics[GAME_CINEMATIC_COUNT];
    const kilix_asset_image *title_art;
    uint8_t *hero_motion_pixels;
    ki_td_rgba8 hero_motion_cells[
        HERO_ROW_COUNT][GAME_HERO_MOTION_VARIANT_COUNT];
    size_t loaded_images;
    bool cache_ready;
    bool ready;
} game_graphics_impl;

static const atlas_expectation ATLAS_EXPECTATIONS[
    GAME_GRAPHICS_ATLAS_COUNT] = {
    {"characters", 8u, 4u},
    {"maple-loop-npcs-v1", 4u, 2u},
    {"enemies", 4u, 8u},
    {"environment", 8u, 4u},
    {"interface", 8u, 4u},
    {"items-effects", 8u, 4u},
    {"portraits", 4u, 2u},
    {"maple-loop-bus-v1", 1u, 1u},
    {"maple-loop-car-v1", 1u, 1u},
    {"world-grounds", 4u, 3u},
    {"world-walls", 1u, 10u},
    {"world-props", 8u, 6u},
    {"world-decals", 8u, 4u},
    {"world-doors", 4u, 3u}
};

static const char *const BACKDROP_IDS[GRAPHICS_BACKDROP_COUNT] = {
    "maple-loop",
    "corner-mart",
    "civic-mall-annex",
    "moon-basement"
};

static const char *portable_manifest_path(const char *path)
{
    static const char prefix[] = "assets/";
    if (path && strncmp(path, prefix, sizeof prefix - 1u) == 0)
        return path + sizeof prefix - 1u;
    return path;
}

static bool resolve_png(const kilix_asset_locator *locator,
                        kilix_asset_cache *cache,
                        const kilix_asset_limits *limits,
                        const char *manifest_path,
                        const kilix_asset_image **image)
{
    char path[GRAPHICS_PATH_BYTES];
    const char *relative = portable_manifest_path(manifest_path);
    return relative &&
           kilix_asset_resolve(locator, relative, path, sizeof path) ==
               KILIX_ASSET_OK &&
           kilix_asset_cache_load_png(cache, path, limits, image) ==
               KILIX_ASSET_OK;
}

static bool hero_source_cell(const game_graphics_impl *implementation,
                             int row, int column, ki_td_rgba8 *image)
{
    kilix_asset_region region;
    if (image) *image = (ki_td_rgba8){0};
    if (!implementation || !image || row < 0 ||
        row >= (int)HERO_ROW_COUNT || column < 0 || column >= 8)
        return false;
    region = kilix_asset_atlas_cell(
        &implementation->atlases[GAME_GRAPHICS_CHARACTERS],
        (uint32_t)column, (uint32_t)row);
    if (!kilix_asset_region_is_valid(&region) ||
        region.width != CHARACTER_CELL || region.height != CHARACTER_CELL)
        return false;
    *image = ki_td_rgba8_make(region.pixels, (int)region.width,
                              (int)region.height);
    image->stride = region.stride;
    return ki_td_rgba8_is_valid(image);
}

static bool measure_sprite(const ki_td_rgba8 *image, sprite_metrics *metrics)
{
    uint64_t spine_total = 0u;
    uint64_t spine_pixels = 0u;
    int y;
    if (!ki_td_rgba8_is_valid(image) || !metrics) return false;
    metrics->left = image->width;
    metrics->right = -1;
    metrics->top = image->height;
    metrics->bottom = -1;
    for (y = 0; y < image->height; ++y) {
        const uint8_t *pixels =
            image->pixels + (size_t)y * image->stride;
        int x;
        for (x = 0; x < image->width; ++x) {
            if (pixels[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (x < metrics->left) metrics->left = x;
            if (x > metrics->right) metrics->right = x;
            if (y < metrics->top) metrics->top = y;
            if (y > metrics->bottom) metrics->bottom = y;
        }
    }
    if (metrics->bottom < metrics->top ||
        metrics->right < metrics->left)
        return false;
    {
        int upper_bottom =
            metrics->top + (metrics->bottom - metrics->top + 1) * 2 / 5;
        for (y = metrics->top; y <= upper_bottom; ++y) {
            const uint8_t *pixels =
                image->pixels + (size_t)y * image->stride;
            int x;
            for (x = metrics->left; x <= metrics->right; ++x) {
                if (pixels[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                spine_total += (uint64_t)(unsigned int)x;
                ++spine_pixels;
            }
        }
    }
    metrics->spine_x = spine_pixels > 0u ?
        (double)spine_total / (double)spine_pixels :
        ((double)metrics->left + (double)metrics->right) * 0.5;
    return true;
}

static void copy_cell(uint8_t *destination, const ki_td_rgba8 *source)
{
    int y;
    for (y = 0; y < source->height; ++y)
        (void)memcpy(
            destination + (size_t)y * CHARACTER_CELL * 4u,
            source->pixels + (size_t)y * source->stride,
            (size_t)CHARACTER_CELL * 4u);
}

static bool build_leg_motion_cell(uint8_t *destination,
                                  const ki_td_rgba8 *base,
                                  const ki_td_rgba8 *step,
                                  bool mirror_step)
{
    sprite_metrics base_metrics;
    sprite_metrics step_metrics;
    int half_width;
    int left;
    int right;
    int split;
    int step_split;
    int offset_y;
    int y;
    if (!destination || !measure_sprite(base, &base_metrics) ||
        !measure_sprite(step, &step_metrics))
        return false;
    copy_cell(destination, base);
    half_width =
        (base_metrics.right - base_metrics.left + 1) * 31 / 100;
    if (half_width < 24) half_width = 24;
    left = (int)(base_metrics.spine_x + 0.5) - half_width;
    right = (int)(base_metrics.spine_x + 0.5) + half_width;
    if (left < 0) left = 0;
    if (right >= (int)CHARACTER_CELL)
        right = (int)CHARACTER_CELL - 1;
    split = base_metrics.bottom -
        (base_metrics.bottom - base_metrics.top + 1) * 34 / 100;
    step_split = step_metrics.bottom -
        (step_metrics.bottom - step_metrics.top + 1) * 34 / 100;
    offset_y = base_metrics.bottom - step_metrics.bottom;
    for (y = split; y < (int)CHARACTER_CELL; ++y) {
        int source_y = y - offset_y;
        int x;
        for (x = left; x <= right; ++x) {
            uint8_t *output =
                destination +
                ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u;
            double aligned_x =
                (double)x - base_metrics.spine_x + step_metrics.spine_x;
            int source_x;
            (void)memset(output, 0, 4u);
            if (mirror_step)
                aligned_x = step_metrics.spine_x -
                            (aligned_x - step_metrics.spine_x);
            source_x = (int)(aligned_x + 0.5);
            if (source_y < step_split || source_y < 0 ||
                source_y >= step->height || source_x < 0 ||
                source_x >= step->width)
                continue;
            (void)memcpy(
                output,
                step->pixels + (size_t)source_y * step->stride +
                    (size_t)source_x * 4u,
                4u);
        }
    }
    return true;
}

/*
 * The authored front-walk cells rotate the whole pose. Preserve the frontal
 * idle pose above the knees and alternately retract one existing leg so the
 * hero walks straight without the torso sliding sideways.
 */
static bool build_straight_step_cell(uint8_t *destination,
                                     const ki_td_rgba8 *base,
                                     bool lift_left)
{
    sprite_metrics metrics;
    int half_width;
    int center;
    int left;
    int right;
    int split;
    int lift;
    int leg_height;
    int y;
    if (!destination || !measure_sprite(base, &metrics)) return false;
    copy_cell(destination, base);
    center = (int)(metrics.spine_x + 0.5);
    half_width = (metrics.right - metrics.left + 1) * 24 / 100;
    if (half_width < 20) half_width = 20;
    left = center - half_width;
    right = center + half_width;
    if (left < 0) left = 0;
    if (right >= (int)CHARACTER_CELL)
        right = (int)CHARACTER_CELL - 1;
    leg_height = (metrics.bottom - metrics.top + 1) * 27 / 100;
    split = metrics.bottom - leg_height;
    lift = (metrics.bottom - metrics.top + 24) / 24;
    if (lift < 5) lift = 5;
    for (y = split; y < (int)CHARACTER_CELL; ++y) {
        int x;
        for (x = left; x <= right; ++x)
            (void)memset(
                destination +
                    ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u,
                0, 4u);
    }
    for (y = split; y <= metrics.bottom; ++y) {
        int x;
        for (x = left; x <= right; ++x) {
            bool pixel_is_left = x < center;
            int shift = pixel_is_left == lift_left && leg_height > 0 ?
                lift * (y - split) / leg_height : 0;
            int target_y = y - shift;
            if (target_y < 0 || target_y >= (int)CHARACTER_CELL)
                continue;
            (void)memcpy(
                destination +
                    ((size_t)target_y * CHARACTER_CELL + (size_t)x) * 4u,
                base->pixels + (size_t)y * base->stride +
                    (size_t)x * 4u,
                4u);
        }
    }
    return true;
}

static bool build_full_mirror(uint8_t *destination,
                              const ki_td_rgba8 *source)
{
    uint32_t y;
    if (!destination || !ki_td_rgba8_is_valid(source)) return false;
    for (y = 0u; y < CHARACTER_CELL; ++y) {
        uint32_t x;
        for (x = 0u; x < CHARACTER_CELL; ++x) {
            const uint8_t *pixel =
                source->pixels + (size_t)y * source->stride +
                (size_t)(CHARACTER_CELL - 1u - x) * 4u;
            uint8_t *output =
                destination +
                ((size_t)y * CHARACTER_CELL + (size_t)x) * 4u;
            (void)memcpy(output, pixel, 4u);
        }
    }
    return true;
}

static bool build_hero_motion_cells(game_graphics_impl *implementation)
{
    const size_t cell_bytes =
        (size_t)CHARACTER_CELL * CHARACTER_CELL * 4u;
    int row;
    implementation->hero_motion_pixels = malloc(
        cell_bytes * HERO_ROW_COUNT * GAME_HERO_MOTION_VARIANT_COUNT);
    if (!implementation->hero_motion_pixels) return false;
    for (row = 0; row < (int)HERO_ROW_COUNT; ++row) {
        ki_td_rgba8 cells[6];
        int column;
        int variant;
        for (column = 0; column < 6; ++column)
            if (!hero_source_cell(
                    implementation, row, column, &cells[column]))
                return false;
        for (variant = 0;
             variant < GAME_HERO_MOTION_VARIANT_COUNT; ++variant) {
            uint8_t *destination =
                implementation->hero_motion_pixels +
                ((size_t)row * GAME_HERO_MOTION_VARIANT_COUNT +
                 (size_t)variant) * cell_bytes;
            bool built;
            if (variant == GAME_HERO_MOTION_DOWN_A)
                built = build_straight_step_cell(
                    destination, &cells[0], false);
            else if (variant == GAME_HERO_MOTION_DOWN_B)
                built = build_straight_step_cell(
                    destination, &cells[0], true);
            else if (variant == GAME_HERO_MOTION_UP_STEP)
                built = build_leg_motion_cell(
                    destination, &cells[3], &cells[3], true);
            else
                built = build_full_mirror(
                    destination,
                    &cells[
                        variant == GAME_HERO_MOTION_MIRRORED_SIDE ? 4 : 5]);
            if (!built) return false;
            implementation->hero_motion_cells[row][variant] =
                ki_td_rgba8_make(destination, (int)CHARACTER_CELL,
                                 (int)CHARACTER_CELL);
        }
    }
    return true;
}

static ki_td_rgba8 image_descriptor(const kilix_asset_image *image);

/* Compose the two static battle layers once, using the same renderer and
 * rounding as the live path. Integer view scales reproduce these pixels
 * exactly; fractional views retain their original edge-coverage rendering. */
static bool build_battle_backdrops(game_graphics_impl *implementation)
{
    const size_t bytes = (size_t)GAME_LOGICAL_WIDTH * GAME_LOGICAL_HEIGHT * 4u;
    ki_td_soft_renderer renderer = {0};
    ki_td_fit_spec spec;
    ki_td_view view;
    implementation->battle_backdrop_pixels =
        malloc(bytes * GRAPHICS_BACKDROP_COUNT * 2u);
    if (!implementation->battle_backdrop_pixels ||
        !ki_td_fit_spec_init(&spec, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
                            GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT) ||
        !ki_td_view_fit(&view, &spec) ||
        !ki_td_soft_renderer_init(&renderer, GAME_LOGICAL_WIDTH,
                                 GAME_LOGICAL_HEIGHT))
        return false;
    for (int environment = 0; environment < GRAPHICS_BACKDROP_COUNT; ++environment) {
        ki_td_rgba8 source = image_descriptor(implementation->backdrops[environment]);
        if (!ki_td_rgba8_is_valid(&source)) continue;
        for (int contrast = 0; contrast < 2; ++contrast) {
            uint32_t background = contrast ? GAME_HIGH_CONTRAST_BACKGROUND :
                                            GAME_PROFILE.background;
            uint8_t *pixels = implementation->battle_backdrop_pixels +
                ((size_t)environment * 2u + (size_t)contrast) * bytes;
            ki_td_soft_clear(&renderer, background);
            ki_td_soft_rgba_resized(&renderer, &view, 0.0f, 0.0f, &source,
                                   GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
                                   contrast ? 0.58f : 0.92f);
            ki_td_soft_fill_rect(&renderer, &view, 0.0f, 0.0f,
                                (float)GAME_LOGICAL_WIDTH, 274.0f,
                                background, contrast ? 0.50f : 0.34f);
            memcpy(pixels, ki_td_soft_pack_rgba(&renderer), bytes);
            implementation->battle_backdrops[environment][contrast] =
                ki_td_rgba8_make(pixels, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT);
        }
    }
    ki_td_soft_renderer_destroy(&renderer);
    return true;
}

bool game_graphics_init(game_graphics *graphics)
{
    game_graphics_impl *implementation;
    kilix_asset_locator locator;
    kilix_asset_limits limits;
    char manifest_path[GRAPHICS_PATH_BYTES];
    int index;

    if (!graphics || graphics->implementation) return false;
    implementation = calloc(1u, sizeof *implementation);
    if (!implementation) return false;
    graphics->implementation = implementation;

    kilix_asset_locator_init(&locator);
    locator.environment_variable = "PLEB_BOUND_DATA_DIR";
    locator.source_root = "assets";
    locator.installed_root = PLEB_BOUND_DATA_DIR;
    kilix_asset_limits_init(&limits);
    limits.max_file_bytes = 32u * 1024u * 1024u;
    limits.max_image_bytes = 64u * 1024u * 1024u;
    limits.max_dimension = 4096u;

    if (!kilix_asset_cache_init(&implementation->cache,
                                GAME_GRAPHICS_EXPECTED_IMAGE_COUNT,
                                GRAPHICS_CACHE_BYTES))
        return false;
    implementation->cache_ready = true;
    if (kilix_asset_resolve(&locator, "graphics/manifest.json",
                            manifest_path, sizeof manifest_path) !=
            KILIX_ASSET_OK ||
        kilix_asset_manifest_load_json(&implementation->manifest,
                                       manifest_path,
                                       GRAPHICS_MANIFEST_LIMIT) !=
            KILIX_ASSET_OK ||
        !implementation->manifest.game ||
        strcmp(implementation->manifest.game, "pleb-bound") != 0)
        return false;

    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[index];
        const kilix_asset_manifest_atlas *record =
            kilix_asset_manifest_find_atlas(&implementation->manifest,
                                            expected->id);
        const kilix_asset_image *image = NULL;
        if (!record || record->columns != expected->columns ||
            record->rows != expected->rows ||
            !resolve_png(&locator, &implementation->cache, &limits,
                         record->path, &image) ||
            image->width != record->width ||
            image->height != record->height ||
            !kilix_asset_atlas_init_grid(
                &implementation->atlases[index], image, record->columns,
                record->rows))
            continue;
        implementation->atlas_images[index] = image;
        ++implementation->loaded_images;
    }
    if (!build_hero_motion_cells(implementation)) return false;
    for (index = 0; index < GRAPHICS_BACKDROP_COUNT; ++index) {
        const kilix_asset_manifest_bitmap *record =
            kilix_asset_manifest_find_bitmap(&implementation->manifest,
                                             BACKDROP_IDS[index]);
        const kilix_asset_image *image = NULL;
        if (!record || record->width != 320u || record->height != 180u ||
            !resolve_png(&locator, &implementation->cache, &limits,
                         record->path, &image) ||
            image->width != record->width || image->height != record->height)
            continue;
        implementation->backdrops[index] = image;
        ++implementation->loaded_images;
    }
    if (!build_battle_backdrops(implementation)) return false;
    {
        const kilix_asset_manifest_bitmap *record =
            kilix_asset_manifest_find_bitmap(
                &implementation->manifest, "maple-loop-world-v1");
        const kilix_asset_image *image = NULL;
        if (record && record->width == 1920u &&
            record->height == 1152u &&
            resolve_png(&locator, &implementation->cache, &limits,
                        record->path, &image) &&
            image->width == record->width &&
            image->height == record->height) {
            implementation->maple_loop_world = image;
            ++implementation->loaded_images;
        }
    }
    for (index = 0; index < GAME_CINEMATIC_COUNT; ++index) {
        const game_cinematic_def *cinematic = game_cinematic(index);
        const kilix_asset_manifest_bitmap *record = cinematic ?
            kilix_asset_manifest_find_bitmap(&implementation->manifest,
                                             cinematic->asset_id) : NULL;
        const kilix_asset_image *image = NULL;
        if (!record || record->width != 480u || record->height != 270u ||
            !resolve_png(&locator, &implementation->cache, &limits,
                         record->path, &image) ||
            image->width != record->width || image->height != record->height)
            continue;
        implementation->cinematics[index] = image;
        ++implementation->loaded_images;
    }
    {
        const kilix_asset_manifest_bitmap *record =
            kilix_asset_manifest_find_bitmap(
                &implementation->manifest, "title-key-art");
        const kilix_asset_image *image = NULL;
        if (record && record->width == 768u && record->height == 672u &&
            resolve_png(&locator, &implementation->cache, &limits,
                        record->path, &image) &&
            image->width == record->width &&
            image->height == record->height) {
            implementation->title_art = image;
            ++implementation->loaded_images;
        }
    }
    implementation->ready =
        implementation->loaded_images == GAME_GRAPHICS_EXPECTED_IMAGE_COUNT;
    return implementation->ready;
}

void game_graphics_destroy(game_graphics *graphics)
{
    game_graphics_impl *implementation;
    if (!graphics) return;
    implementation = graphics->implementation;
    if (!implementation) return;
    free(implementation->hero_motion_pixels);
    free(implementation->battle_backdrop_pixels);
    kilix_asset_manifest_clear(&implementation->manifest);
    if (implementation->cache_ready)
        kilix_asset_cache_clear(&implementation->cache);
    free(implementation);
    graphics->implementation = NULL;
}

bool game_graphics_is_ready(const game_graphics *graphics)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    return implementation && implementation->ready;
}

size_t game_graphics_loaded_images(const game_graphics *graphics)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    return implementation ? implementation->loaded_images : 0u;
}

static ki_td_rgba8 image_descriptor(const kilix_asset_image *image)
{
    ki_td_rgba8 descriptor = {0};
    if (!kilix_asset_image_is_valid(image) ||
        image->width > (uint32_t)INT_MAX ||
        image->height > (uint32_t)INT_MAX)
        return descriptor;
    descriptor = ki_td_rgba8_make(image->pixels, (int)image->width,
                                  (int)image->height);
    descriptor.stride = image->stride;
    return descriptor;
}

ki_td_rgba8 game_graphics_cell(const game_graphics *graphics,
                               game_graphics_atlas atlas,
                               int row, int column)
{
    ki_td_rgba8 descriptor = {0};
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    kilix_asset_region region;
    if (!implementation || atlas < GAME_GRAPHICS_CHARACTERS ||
        atlas >= GAME_GRAPHICS_ATLAS_COUNT || row < 0 || column < 0)
        return descriptor;
    region = kilix_asset_atlas_cell(&implementation->atlases[atlas],
                                    (uint32_t)column, (uint32_t)row);
    if (!kilix_asset_region_is_valid(&region) ||
        region.width > (uint32_t)INT_MAX ||
        region.height > (uint32_t)INT_MAX)
        return descriptor;
    descriptor = ki_td_rgba8_make(region.pixels, (int)region.width,
                                  (int)region.height);
    descriptor.stride = region.stride;
    return descriptor;
}

ki_td_rgba8 game_graphics_hero_motion_cell(
    const game_graphics *graphics, int row,
    game_hero_motion_variant variant)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || row < 0 || row >= (int)HERO_ROW_COUNT ||
        variant < GAME_HERO_MOTION_DOWN_A ||
        variant > GAME_HERO_MOTION_MIRRORED_WALK)
        return (ki_td_rgba8){0};
    return implementation->hero_motion_cells[row][variant];
}

ki_td_rgba8 game_graphics_backdrop(const game_graphics *graphics, int area)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || area < 0 || area >= GRAPHICS_BACKDROP_COUNT)
        return (ki_td_rgba8){0};
    return image_descriptor(implementation->backdrops[area]);
}

ki_td_rgba8 game_graphics_battle_backdrop(
    const game_graphics *graphics, int environment, bool high_contrast)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || environment < 0 || environment >= GRAPHICS_BACKDROP_COUNT)
        return (ki_td_rgba8){0};
    return implementation->battle_backdrops[environment][high_contrast ? 1 : 0];
}

ki_td_rgba8 game_graphics_world_map(const game_graphics *graphics, int area)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || area != 0)
        return (ki_td_rgba8){0};
    return image_descriptor(implementation->maple_loop_world);
}

ki_td_rgba8 game_graphics_cinematic(const game_graphics *graphics, int index)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || index < 0 || index >= GAME_CINEMATIC_COUNT)
        return (ki_td_rgba8){0};
    return image_descriptor(implementation->cinematics[index]);
}

ki_td_rgba8 game_graphics_title_art(const game_graphics *graphics)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation) return (ki_td_rgba8){0};
    return image_descriptor(implementation->title_art);
}

bool game_graphics_assets_selftest(size_t *loaded_images)
{
    game_graphics graphics = {0};
    bool success;
    int atlas;
    if (loaded_images) *loaded_images = 0u;
    success = game_graphics_init(&graphics);
    if (loaded_images)
        *loaded_images = game_graphics_loaded_images(&graphics);
    for (atlas = 0; success && atlas < GAME_GRAPHICS_ATLAS_COUNT; ++atlas) {
        const atlas_expectation *expected = &ATLAS_EXPECTATIONS[atlas];
        ki_td_rgba8 first = game_graphics_cell(
            &graphics, (game_graphics_atlas)atlas, 0, 0);
        ki_td_rgba8 last = game_graphics_cell(
            &graphics, (game_graphics_atlas)atlas,
            (int)expected->rows - 1, (int)expected->columns - 1);
        if (!ki_td_rgba8_is_valid(&first) || !ki_td_rgba8_is_valid(&last))
            success = false;
    }
    for (atlas = 0; success && atlas < (int)HERO_ROW_COUNT; ++atlas) {
        for (int pose = 0; pose < GAME_HERO_MOTION_VARIANT_COUNT; ++pose) {
            ki_td_rgba8 motion = game_graphics_hero_motion_cell(
                &graphics, atlas, (game_hero_motion_variant)pose);
            if (!ki_td_rgba8_is_valid(&motion)) success = false;
        }
    }
    for (atlas = 0; success && atlas < GRAPHICS_BACKDROP_COUNT; ++atlas) {
        ki_td_rgba8 backdrop = game_graphics_backdrop(&graphics, atlas);
        if (!ki_td_rgba8_is_valid(&backdrop) || backdrop.width != 320 ||
            backdrop.height != 180)
            success = false;
    }
    if (success) {
        ki_td_rgba8 world = game_graphics_world_map(&graphics, 0);
        if (!ki_td_rgba8_is_valid(&world) || world.width != 1920 ||
            world.height != 1152)
            success = false;
    }
    for (atlas = 0; success && atlas < GAME_CINEMATIC_COUNT; ++atlas) {
        ki_td_rgba8 cinematic = game_graphics_cinematic(&graphics, atlas);
        if (!ki_td_rgba8_is_valid(&cinematic) || cinematic.width != 480 ||
            cinematic.height != 270)
            success = false;
    }
    if (success) {
        ki_td_rgba8 title = game_graphics_title_art(&graphics);
        if (!ki_td_rgba8_is_valid(&title) || title.width != 768 ||
            title.height != 672)
            success = false;
    }
    game_graphics_destroy(&graphics);
    return success;
}
