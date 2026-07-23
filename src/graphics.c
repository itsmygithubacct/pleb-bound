#include "graphics.h"

#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <zlib.h>

#ifndef PLEB_BOUND_DATA_DIR
#define PLEB_BOUND_DATA_DIR "/usr/local/share/pleb-bound"
#endif

#define PNG_FILE_LIMIT (16u * 1024u * 1024u)
#define PNG_DECODE_LIMIT (64u * 1024u * 1024u)
#define PNG_DIMENSION_LIMIT 2048u

typedef struct owned_image {
    uint8_t *pixels;
    int width;
    int height;
    size_t stride;
} owned_image;

typedef struct atlas_spec {
    const char *path;
    int width;
    int height;
    int columns;
    int rows;
    int cell_width;
    int cell_height;
} atlas_spec;

typedef struct backdrop_spec {
    const char *path;
    int width;
    int height;
} backdrop_spec;

typedef struct game_graphics_impl {
    owned_image atlases[GAME_GRAPHICS_ATLAS_COUNT];
    owned_image backdrops[4];
    size_t loaded_images;
    bool ready;
} game_graphics_impl;

static const atlas_spec ATLAS_SPECS[GAME_GRAPHICS_ATLAS_COUNT] = {
    {"atlases/characters.png", 1776, 888, 8, 4, 222, 222},
    {"atlases/enemies.png", 888, 1776, 4, 8, 222, 222},
    {"atlases/environment.png", 1776, 888, 8, 4, 222, 222},
    {"atlases/interface.png", 1728, 912, 8, 4, 216, 228},
    {"atlases/items-effects.png", 1536, 1024, 8, 4, 192, 256},
    {"atlases/portraits.png", 1776, 888, 4, 2, 444, 444}
};

static const backdrop_spec BACKDROP_SPECS[4] = {
    {"bitmaps/backdrops/maple-loop.png", 320, 180},
    {"bitmaps/backdrops/corner-mart.png", 320, 180},
    {"bitmaps/backdrops/civic-mall-annex.png", 320, 180},
    {"bitmaps/backdrops/moon-basement.png", 320, 180}
};

static bool multiply_size(size_t left, size_t right, size_t *result)
{
    if (!result || (right != 0u && left > SIZE_MAX / right)) return false;
    *result = left * right;
    return true;
}

static uint32_t read_be32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] << 24 |
           (uint32_t)bytes[1] << 16 |
           (uint32_t)bytes[2] << 8 |
           (uint32_t)bytes[3];
}

static bool chunk_name_valid(const uint8_t *name)
{
    size_t index;
    for (index = 0u; index < 4u; ++index)
        if (!((name[index] >= (uint8_t)'A' && name[index] <= (uint8_t)'Z') ||
              (name[index] >= (uint8_t)'a' && name[index] <= (uint8_t)'z')))
            return false;
    return true;
}

static bool chunk_is(const uint8_t *name, const char expected[5])
{
    return memcmp(name, expected, 4u) == 0;
}

static bool load_file(const char *path, uint8_t **bytes, size_t *byte_count)
{
    FILE *file;
    long length;
    uint8_t *loaded;
    size_t size;
    if (!path || !bytes || !byte_count) return false;
    *bytes = NULL;
    *byte_count = 0u;
    file = fopen(path, "rb");
    if (!file) return false;
    if (fseek(file, 0L, SEEK_END) != 0) {
        (void)fclose(file);
        return false;
    }
    length = ftell(file);
    if (length <= 0L || (unsigned long)length > (unsigned long)PNG_FILE_LIMIT ||
        fseek(file, 0L, SEEK_SET) != 0) {
        (void)fclose(file);
        return false;
    }
    size = (size_t)length;
    loaded = malloc(size);
    if (!loaded) {
        (void)fclose(file);
        return false;
    }
    if (fread(loaded, 1u, size, file) != size) {
        (void)fclose(file);
        free(loaded);
        return false;
    }
    if (fclose(file) != 0) {
        free(loaded);
        return false;
    }
    *bytes = loaded;
    *byte_count = size;
    return true;
}

static uint8_t paeth_predictor(uint8_t left, uint8_t above,
                               uint8_t upper_left)
{
    int left_i = (int)left;
    int above_i = (int)above;
    int upper_left_i = (int)upper_left;
    int prediction = left_i + above_i - upper_left_i;
    int left_distance = prediction - left_i;
    int above_distance = prediction - above_i;
    int upper_left_distance = prediction - upper_left_i;
    if (left_distance < 0) left_distance = -left_distance;
    if (above_distance < 0) above_distance = -above_distance;
    if (upper_left_distance < 0) upper_left_distance = -upper_left_distance;
    if (left_distance <= above_distance &&
        left_distance <= upper_left_distance)
        return left;
    if (above_distance <= upper_left_distance) return above;
    return upper_left;
}

static bool unfilter_rows(uint8_t *output, const uint8_t *filtered,
                          size_t width, size_t height, size_t channels)
{
    size_t row_bytes;
    size_t scanline_bytes;
    size_t row;
    if (!multiply_size(width, channels, &row_bytes) ||
        row_bytes == SIZE_MAX)
        return false;
    scanline_bytes = row_bytes + 1u;
    for (row = 0u; row < height; ++row) {
        const uint8_t *source = filtered + row * scanline_bytes + 1u;
        uint8_t *destination = output + row * row_bytes;
        const uint8_t *previous = row == 0u ? NULL : destination - row_bytes;
        uint8_t filter = filtered[row * scanline_bytes];
        size_t column;
        if (filter > 4u) return false;
        for (column = 0u; column < row_bytes; ++column) {
            uint8_t left = column >= channels ?
                           destination[column - channels] : 0u;
            uint8_t above = previous ? previous[column] : 0u;
            uint8_t upper_left = previous && column >= channels ?
                                 previous[column - channels] : 0u;
            unsigned int predictor = 0u;
            if (filter == 1u) predictor = left;
            else if (filter == 2u) predictor = above;
            else if (filter == 3u)
                predictor = ((unsigned int)left + (unsigned int)above) / 2u;
            else if (filter == 4u)
                predictor = paeth_predictor(left, above, upper_left);
            destination[column] =
                (uint8_t)((unsigned int)source[column] + predictor);
        }
    }
    return true;
}

static bool decode_png(const uint8_t *file_bytes, size_t file_size,
                       owned_image *image)
{
    static const uint8_t signature[8] = {
        0x89u, (uint8_t)'P', (uint8_t)'N', (uint8_t)'G',
        0x0du, 0x0au, 0x1au, 0x0au
    };
    size_t offset = 8u;
    size_t idat_size = 0u;
    uint32_t width_u32 = 0u;
    uint32_t height_u32 = 0u;
    size_t channels = 0u;
    bool have_ihdr = false;
    bool have_idat = false;
    bool ended_idat = false;
    bool have_iend = false;
    uint8_t *compressed = NULL;
    uint8_t *filtered = NULL;
    uint8_t *unfiltered = NULL;
    uint8_t *rgba = NULL;
    size_t row_bytes;
    size_t scanline_bytes;
    size_t filtered_size;
    size_t unfiltered_size;
    size_t pixel_count;
    size_t rgba_size;
    bool success = false;

    if (!file_bytes || !image || file_size < sizeof signature ||
        memcmp(file_bytes, signature, sizeof signature) != 0)
        return false;
    while (offset <= file_size && file_size - offset >= 12u) {
        uint32_t length_u32 = read_be32(file_bytes + offset);
        size_t length = (size_t)length_u32;
        const uint8_t *name = file_bytes + offset + 4u;
        const uint8_t *data = file_bytes + offset + 8u;
        uint32_t expected_crc;
        uLong actual_crc;
        if (length > file_size - offset - 12u || !chunk_name_valid(name) ||
            length > (size_t)UINT_MAX)
            goto cleanup;
        expected_crc = read_be32(data + length);
        actual_crc = crc32(0L, Z_NULL, 0u);
        actual_crc = crc32(actual_crc, name, 4u);
        actual_crc = crc32(actual_crc, data, (uInt)length);
        if ((uint32_t)actual_crc != expected_crc) goto cleanup;

        if (chunk_is(name, "IHDR")) {
            if (have_ihdr || offset != 8u || length != 13u) goto cleanup;
            width_u32 = read_be32(data);
            height_u32 = read_be32(data + 4u);
            if (width_u32 == 0u || height_u32 == 0u ||
                width_u32 > PNG_DIMENSION_LIMIT ||
                height_u32 > PNG_DIMENSION_LIMIT || data[8] != 8u ||
                (data[9] != 2u && data[9] != 6u) || data[10] != 0u ||
                data[11] != 0u || data[12] != 0u)
                goto cleanup;
            channels = data[9] == 2u ? 3u : 4u;
            have_ihdr = true;
        } else if (chunk_is(name, "IDAT")) {
            if (!have_ihdr || ended_idat || length == 0u ||
                idat_size > PNG_FILE_LIMIT - length)
                goto cleanup;
            idat_size += length;
            have_idat = true;
        } else if (chunk_is(name, "IEND")) {
            if (!have_idat || have_iend || length != 0u) goto cleanup;
            have_iend = true;
        } else {
            if (have_idat) ended_idat = true;
            if ((name[0] & UINT8_C(0x20)) == 0u) goto cleanup;
        }
        offset += length + 12u;
        if (have_iend) break;
    }
    if (!have_ihdr || !have_idat || !have_iend || offset != file_size ||
        idat_size == 0u)
        goto cleanup;

    compressed = malloc(idat_size);
    if (!compressed) goto cleanup;
    offset = 8u;
    {
        size_t copied = 0u;
        while (offset <= file_size && file_size - offset >= 12u) {
            size_t length = (size_t)read_be32(file_bytes + offset);
            const uint8_t *name = file_bytes + offset + 4u;
            const uint8_t *data = file_bytes + offset + 8u;
            if (chunk_is(name, "IDAT")) {
                (void)memcpy(compressed + copied, data, length);
                copied += length;
            }
            offset += length + 12u;
            if (chunk_is(name, "IEND")) break;
        }
        if (copied != idat_size) goto cleanup;
    }

    if (!multiply_size((size_t)width_u32, channels, &row_bytes) ||
        row_bytes == SIZE_MAX)
        goto cleanup;
    scanline_bytes = row_bytes + 1u;
    if (!multiply_size(scanline_bytes, (size_t)height_u32,
                       &filtered_size) ||
        !multiply_size(row_bytes, (size_t)height_u32,
                       &unfiltered_size) ||
        !multiply_size((size_t)width_u32, (size_t)height_u32,
                       &pixel_count) ||
        !multiply_size(pixel_count, 4u, &rgba_size) ||
        filtered_size > PNG_DECODE_LIMIT ||
        unfiltered_size > PNG_DECODE_LIMIT || rgba_size > PNG_DECODE_LIMIT ||
        filtered_size > (size_t)ULONG_MAX || idat_size > (size_t)ULONG_MAX)
        goto cleanup;
    filtered = malloc(filtered_size);
    unfiltered = malloc(unfiltered_size);
    rgba = malloc(rgba_size);
    if (!filtered || !unfiltered || !rgba) goto cleanup;
    {
        uLongf destination_size = (uLongf)filtered_size;
        int result = uncompress(filtered, &destination_size, compressed,
                                (uLong)idat_size);
        if (result != Z_OK || destination_size != (uLongf)filtered_size)
            goto cleanup;
    }
    if (!unfilter_rows(unfiltered, filtered, (size_t)width_u32,
                       (size_t)height_u32, channels))
        goto cleanup;
    {
        size_t pixel;
        for (pixel = 0u; pixel < pixel_count; ++pixel) {
            rgba[pixel * 4u] = unfiltered[pixel * channels];
            rgba[pixel * 4u + 1u] = unfiltered[pixel * channels + 1u];
            rgba[pixel * 4u + 2u] = unfiltered[pixel * channels + 2u];
            rgba[pixel * 4u + 3u] = channels == 4u ?
                                     unfiltered[pixel * channels + 3u] : 255u;
        }
    }
    image->pixels = rgba;
    image->width = (int)width_u32;
    image->height = (int)height_u32;
    image->stride = (size_t)width_u32 * 4u;
    rgba = NULL;
    success = true;

cleanup:
    free(rgba);
    free(unfiltered);
    free(filtered);
    free(compressed);
    return success;
}

static bool resolve_graphics_path(char *buffer, size_t buffer_size,
                                  const char *relative)
{
    static const char local_prefix[] = "assets/graphics";
    const char *override = getenv("PLEB_BOUND_DATA_DIR");
    int written;
    if (!buffer || buffer_size == 0u || !relative) return false;
    if (override && override[0] != '\0') {
        written = snprintf(buffer, buffer_size, "%s/graphics/%s",
                           override, relative);
        if (written > 0 && (size_t)written < buffer_size &&
            access(buffer, R_OK) == 0)
            return true;
    }
    written = snprintf(buffer, buffer_size, "%s/graphics/%s",
                       PLEB_BOUND_DATA_DIR, relative);
    if (written > 0 && (size_t)written < buffer_size &&
        access(buffer, R_OK) == 0)
        return true;
    written = snprintf(buffer, buffer_size, "%s/%s", local_prefix, relative);
    return written > 0 && (size_t)written < buffer_size &&
           access(buffer, R_OK) == 0;
}

static bool load_expected_image(owned_image *image, const char *relative,
                                int expected_width, int expected_height)
{
    char path[512];
    uint8_t *file_bytes = NULL;
    size_t file_size = 0u;
    owned_image loaded = {0};
    bool success = false;
    if (!image || !resolve_graphics_path(path, sizeof path, relative) ||
        !load_file(path, &file_bytes, &file_size) ||
        !decode_png(file_bytes, file_size, &loaded))
        goto cleanup;
    if (loaded.width != expected_width || loaded.height != expected_height)
        goto cleanup;
    *image = loaded;
    loaded.pixels = NULL;
    success = true;
cleanup:
    free(loaded.pixels);
    free(file_bytes);
    return success;
}

static void clear_owned_image(owned_image *image)
{
    if (!image) return;
    free(image->pixels);
    (void)memset(image, 0, sizeof *image);
}

bool game_graphics_init(game_graphics *graphics)
{
    game_graphics_impl *implementation;
    int index;
    if (!graphics || graphics->implementation) return false;
    implementation = calloc(1u, sizeof *implementation);
    if (!implementation) return false;
    graphics->implementation = implementation;
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index) {
        const atlas_spec *specification = &ATLAS_SPECS[index];
        if (load_expected_image(&implementation->atlases[index],
                                specification->path,
                                specification->width,
                                specification->height))
            implementation->loaded_images++;
    }
    for (index = 0; index < 4; ++index) {
        const backdrop_spec *specification = &BACKDROP_SPECS[index];
        if (load_expected_image(&implementation->backdrops[index],
                                specification->path,
                                specification->width,
                                specification->height))
            implementation->loaded_images++;
    }
    implementation->ready =
        implementation->loaded_images == GAME_GRAPHICS_EXPECTED_IMAGE_COUNT;
    return implementation->ready;
}

void game_graphics_destroy(game_graphics *graphics)
{
    game_graphics_impl *implementation;
    int index;
    if (!graphics) return;
    implementation = graphics->implementation;
    if (!implementation) return;
    for (index = 0; index < GAME_GRAPHICS_ATLAS_COUNT; ++index)
        clear_owned_image(&implementation->atlases[index]);
    for (index = 0; index < 4; ++index)
        clear_owned_image(&implementation->backdrops[index]);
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

static ki_td_rgba8 image_descriptor(const owned_image *image)
{
    ki_td_rgba8 descriptor = {0};
    if (!image || !image->pixels) return descriptor;
    descriptor.pixels = image->pixels;
    descriptor.width = image->width;
    descriptor.height = image->height;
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
    const atlas_spec *specification;
    const owned_image *image;
    size_t pixel_offset;
    if (!implementation || atlas < GAME_GRAPHICS_CHARACTERS ||
        atlas >= GAME_GRAPHICS_ATLAS_COUNT)
        return descriptor;
    specification = &ATLAS_SPECS[atlas];
    image = &implementation->atlases[atlas];
    if (!image->pixels || row < 0 || row >= specification->rows ||
        column < 0 || column >= specification->columns)
        return descriptor;
    pixel_offset = (size_t)row * (size_t)specification->cell_height *
                   image->stride +
                   (size_t)column * (size_t)specification->cell_width * 4u;
    descriptor.pixels = image->pixels + pixel_offset;
    descriptor.width = specification->cell_width;
    descriptor.height = specification->cell_height;
    descriptor.stride = image->stride;
    return descriptor;
}

ki_td_rgba8 game_graphics_backdrop(const game_graphics *graphics, int area)
{
    ki_td_rgba8 descriptor = {0};
    const game_graphics_impl *implementation =
        graphics ? graphics->implementation : NULL;
    if (!implementation || area < 0 || area >= 4) return descriptor;
    return image_descriptor(&implementation->backdrops[area]);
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
        const atlas_spec *specification = &ATLAS_SPECS[atlas];
        ki_td_rgba8 first = game_graphics_cell(
            &graphics, (game_graphics_atlas)atlas, 0, 0);
        ki_td_rgba8 last = game_graphics_cell(
            &graphics, (game_graphics_atlas)atlas,
            specification->rows - 1, specification->columns - 1);
        if (!ki_td_rgba8_is_valid(&first) || !ki_td_rgba8_is_valid(&last))
            success = false;
    }
    for (atlas = 0; success && atlas < 4; ++atlas) {
        ki_td_rgba8 backdrop = game_graphics_backdrop(&graphics, atlas);
        if (!ki_td_rgba8_is_valid(&backdrop) || backdrop.width != 320 ||
            backdrop.height != 180)
            success = false;
    }
    game_graphics_destroy(&graphics);
    return success;
}
