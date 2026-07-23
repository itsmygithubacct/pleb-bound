#include "graphics.h"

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
    size_t loaded_images;
    bool cache_ready;
    bool ready;
} game_graphics_impl;

static const atlas_expectation ATLAS_EXPECTATIONS[
    GAME_GRAPHICS_ATLAS_COUNT] = {
    {"characters", 8u, 4u},
    {"enemies", 4u, 8u},
    {"environment", 8u, 4u},
    {"interface", 8u, 4u},
    {"items-effects", 8u, 4u},
    {"portraits", 4u, 2u}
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

ki_td_rgba8 game_graphics_backdrop(const game_graphics *graphics, int area)
{
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || area < 0 || area >= GRAPHICS_BACKDROP_COUNT)
        return (ki_td_rgba8){0};
    return image_descriptor(implementation->backdrops[area]);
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
    for (atlas = 0; success && atlas < GRAPHICS_BACKDROP_COUNT; ++atlas) {
        ki_td_rgba8 backdrop = game_graphics_backdrop(&graphics, atlas);
        if (!ki_td_rgba8_is_valid(&backdrop) || backdrop.width != 320 ||
            backdrop.height != 180)
            success = false;
    }
    game_graphics_destroy(&graphics);
    return success;
}
