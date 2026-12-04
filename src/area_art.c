/* Runtime-composed area plates.
 *
 * Every area except Maple Loop used to be stamped from square, opaque
 * 48-pixel cells, so rooms read as a grid and the interiors looked alike.
 * This module paints each area once, on entry, from the world kit: a
 * seamless ground texture with low-frequency variation, liquid with a
 * shoreline, a front-facing top wall and darker wall mass, themed RGBA
 * furniture props on the collision blocks with soft contact shadows,
 * ambient occlusion, floor decals and a mood light pass. The plate matches
 * the collision grid exactly because it is derived from it. */
#include "area_art.h"

#include "content.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define CELL GAME_FIELD_TILE_PIXELS
#define PLATE_MAX_WIDTH (40 * GAME_FIELD_TILE_PIXELS)
#define PLATE_MAX_HEIGHT (24 * GAME_FIELD_TILE_PIXELS)
#define PROP_WIDTH (CELL)
#define PROP_HEIGHT (CELL + CELL / 2)
#define DECAL_SIZE (CELL + CELL / 3)

enum ground_kind {
    GROUND_LAWN, GROUND_PAVEMENT, GROUND_LINOLEUM, GROUND_TERRAZZO,
    GROUND_OFFICE, GROUND_LIBRARY, GROUND_GREENHOUSE, GROUND_MOON,
    GROUND_FAIRGROUND, GROUND_PAPER, GROUND_PLANKS, GROUND_TILE
};

enum wall_kind {
    WALL_HEDGE, WALL_FENCE, WALL_SHOP, WALL_MALL, WALL_OFFICE,
    WALL_LIBRARY, WALL_GLASS, WALL_MOON, WALL_LOGS, WALL_CRATES
};

enum liquid_kind { LIQUID_WATER, LIQUID_VOID, LIQUID_INK };
enum mood_kind { MOOD_INDOOR, MOOD_DUSK, MOOD_UNCANNY };

#define PROP(row, column) ((uint8_t)((row) * 8 + (column)))
#define NO_PROP UINT8_C(255)

/* Decal atlas cells, row-major 8x4. */
enum decal_cell {
    DECAL_RUG_BRAIDED, DECAL_RUG_RUNNER, DECAL_MAT, DECAL_RUG_CHECKER,
    DECAL_PUDDLE_A, DECAL_PUDDLE_B, DECAL_LEAVES_A, DECAL_LEAVES_B,
    DECAL_CRACK_A, DECAL_CRACK_B, DECAL_PAPER_A, DECAL_PAPER_B,
    DECAL_DRAIN, DECAL_CHALK, DECAL_PETALS, DECAL_SAWDUST,
    DECAL_CONFETTI, DECAL_TICKETS, DECAL_MOON_DUST, DECAL_FOOTPRINTS,
    DECAL_MARBLES, DECAL_OIL, DECAL_CAPS, DECAL_RECEIPT,
    DECAL_PEBBLES, DECAL_NOTES, DECAL_COINS, DECAL_MITTEN,
    DECAL_TOY_CAR, DECAL_POPCORN, DECAL_CRUMBS, DECAL_EXTRA
};
#define D(cell) (UINT32_C(1) << (unsigned int)(cell))

typedef struct area_theme {
    const char *area_id;
    uint8_t ground;
    uint8_t wall;
    uint8_t liquid;
    uint8_t mood;
    uint8_t island[4];
    uint8_t backed[4];
    uint8_t service;
    uint32_t decals;
    uint8_t tint[3];
} area_theme;

#define OUTDOOR_DECALS (D(DECAL_LEAVES_A) | D(DECAL_LEAVES_B) | \
    D(DECAL_PETALS) | D(DECAL_PEBBLES) | D(DECAL_MITTEN) | D(DECAL_TOY_CAR))
#define STREET_DECALS (D(DECAL_PUDDLE_A) | D(DECAL_PUDDLE_B) | \
    D(DECAL_LEAVES_A) | D(DECAL_CRACK_A) | D(DECAL_OIL) | D(DECAL_CAPS) | \
    D(DECAL_CHALK) | D(DECAL_CRUMBS) | D(DECAL_DRAIN))
#define SHOP_DECALS (D(DECAL_RECEIPT) | D(DECAL_CAPS) | D(DECAL_COINS) | \
    D(DECAL_POPCORN) | D(DECAL_MARBLES) | D(DECAL_RUG_CHECKER))
#define OFFICE_DECALS (D(DECAL_PAPER_A) | D(DECAL_PAPER_B) | \
    D(DECAL_NOTES) | D(DECAL_COINS) | D(DECAL_RUG_RUNNER))
#define LIBRARY_DECALS (D(DECAL_RUG_BRAIDED) | D(DECAL_RUG_RUNNER) | \
    D(DECAL_PAPER_A) | D(DECAL_NOTES))
#define GARDEN_DECALS (D(DECAL_LEAVES_A) | D(DECAL_LEAVES_B) | \
    D(DECAL_PETALS) | D(DECAL_PEBBLES) | D(DECAL_PUDDLE_A))
#define MOON_DECALS (D(DECAL_MOON_DUST) | D(DECAL_FOOTPRINTS) | \
    D(DECAL_CRACK_B) | D(DECAL_MARBLES))
#define FAIR_DECALS (D(DECAL_CONFETTI) | D(DECAL_TICKETS) | \
    D(DECAL_POPCORN) | D(DECAL_SAWDUST))
#define SEA_DECALS (D(DECAL_PAPER_A) | D(DECAL_PAPER_B) | \
    D(DECAL_RECEIPT) | D(DECAL_NOTES))
#define CABIN_DECALS (D(DECAL_RUG_BRAIDED) | D(DECAL_SAWDUST) | \
    D(DECAL_CRUMBS))
#define WASH_DECALS (D(DECAL_PUDDLE_A) | D(DECAL_DRAIN) | D(DECAL_COINS) | \
    D(DECAL_MITTEN))

static const area_theme AREA_THEMES[] = {
    {"corner_mart", GROUND_LINOLEUM, WALL_SHOP, LIQUID_WATER, MOOD_INDOOR,
     {PROP(1, 0), PROP(1, 3), PROP(1, 0), PROP(1, 5)},
     {PROP(1, 1), PROP(1, 4), PROP(1, 1), PROP(1, 6)}, PROP(1, 2),
     SHOP_DECALS, {255, 246, 232}},
    {"civic_mall", GROUND_TERRAZZO, WALL_MALL, LIQUID_WATER, MOOD_INDOOR,
     {PROP(2, 4), PROP(0, 2), PROP(2, 7), PROP(1, 3)},
     {PROP(1, 1), PROP(2, 3), PROP(2, 6), PROP(1, 4)}, PROP(1, 2),
     SHOP_DECALS | D(DECAL_PAPER_A), {248, 244, 255}},
    {"moon_basement", GROUND_MOON, WALL_MOON, LIQUID_VOID, MOOD_UNCANNY,
     {PROP(5, 0), PROP(5, 1), PROP(5, 0), PROP(5, 5)},
     {PROP(5, 1), PROP(5, 3), PROP(4, 3), PROP(5, 0)}, PROP(5, 5),
     MOON_DECALS, {236, 228, 255}},
    {"dusk_bus_exchange", GROUND_PAVEMENT, WALL_HEDGE, LIQUID_WATER,
     MOOD_DUSK,
     {PROP(0, 3), PROP(0, 5), PROP(0, 6), PROP(0, 2)},
     {PROP(0, 0), PROP(0, 4), PROP(0, 1), PROP(0, 7)}, PROP(0, 4),
     STREET_DECALS, {255, 236, 224}},
    {"raincheck_terrace", GROUND_LAWN, WALL_FENCE, LIQUID_WATER, MOOD_DUSK,
     {PROP(0, 0), PROP(0, 2), PROP(0, 0), PROP(0, 3)},
     {PROP(0, 1), PROP(0, 7), PROP(0, 5), PROP(0, 1)}, PROP(0, 4),
     OUTDOOR_DECALS | D(DECAL_PUDDLE_A), {240, 244, 255}},
    {"municipal_glasshouse", GROUND_GREENHOUSE, WALL_GLASS, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(4, 5), PROP(4, 6), PROP(4, 4), PROP(0, 2)},
     {PROP(4, 4), PROP(4, 7), PROP(4, 6), PROP(4, 5)}, PROP(4, 4),
     GARDEN_DECALS, {244, 255, 238}},
    {"dead_air_hill", GROUND_LAWN, WALL_HEDGE, LIQUID_WATER, MOOD_DUSK,
     {PROP(0, 0), PROP(3, 6), PROP(0, 7), PROP(0, 0)},
     {PROP(0, 1), PROP(3, 7), PROP(0, 5), PROP(0, 1)}, PROP(3, 6),
     OUTDOOR_DECALS, {236, 232, 255}},
    {"county_library", GROUND_LIBRARY, WALL_LIBRARY, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 0), PROP(3, 3), PROP(3, 0), PROP(3, 1)},
     {PROP(3, 0), PROP(3, 2), PROP(3, 4), PROP(3, 5)}, PROP(3, 3),
     LIBRARY_DECALS, {255, 240, 222}},
    {"small_claims_fairground", GROUND_FAIRGROUND, WALL_FENCE, LIQUID_VOID,
     MOOD_UNCANNY,
     {PROP(5, 6), PROP(0, 5), PROP(5, 6), PROP(0, 3)},
     {PROP(5, 6), PROP(0, 7), PROP(5, 7), PROP(0, 5)}, PROP(2, 5),
     FAIR_DECALS, {255, 238, 246}},
    {"civic_satisfaction_office", GROUND_OFFICE, WALL_OFFICE, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 0), PROP(2, 2), PROP(2, 0), PROP(2, 4)},
     {PROP(2, 1), PROP(2, 6), PROP(2, 3), PROP(2, 5)}, PROP(2, 0),
     OFFICE_DECALS, {246, 250, 255}},
    {"dead_letter_sea", GROUND_PAPER, WALL_CRATES, LIQUID_INK, MOOD_UNCANNY,
     {PROP(5, 2), PROP(5, 3), PROP(5, 7), PROP(5, 2)},
     {PROP(5, 3), PROP(5, 7), PROP(5, 4), PROP(5, 2)}, PROP(5, 4),
     SEA_DECALS, {236, 240, 255}},
    {"maple_mailroom", GROUND_OFFICE, WALL_CRATES, LIQUID_WATER, MOOD_INDOOR,
     {PROP(5, 3), PROP(2, 0), PROP(5, 3), PROP(3, 5)},
     {PROP(2, 1), PROP(5, 3), PROP(3, 5), PROP(2, 6)}, PROP(2, 0),
     OFFICE_DECALS, {255, 246, 236}},
    {"route_permit_nook", GROUND_OFFICE, WALL_OFFICE, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 2), PROP(2, 0), PROP(2, 2), PROP(2, 4)},
     {PROP(2, 1), PROP(2, 3), PROP(2, 1), PROP(2, 6)}, PROP(2, 0),
     OFFICE_DECALS, {246, 248, 255}},
    {"hydrant_assembly_hall", GROUND_TERRAZZO, WALL_MALL, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 7), PROP(2, 7), PROP(2, 4), PROP(2, 7)},
     {PROP(2, 4), PROP(2, 5), PROP(2, 3), PROP(2, 4)}, PROP(2, 5),
     OFFICE_DECALS, {255, 244, 236}},
    {"coupon_court", GROUND_LINOLEUM, WALL_SHOP, LIQUID_WATER, MOOD_INDOOR,
     {PROP(1, 3), PROP(1, 5), PROP(1, 7), PROP(1, 3)},
     {PROP(1, 4), PROP(1, 1), PROP(1, 6), PROP(1, 4)}, PROP(1, 2),
     SHOP_DECALS, {255, 240, 246}},
    {"receipt_kitchen", GROUND_TILE, WALL_SHOP, LIQUID_WATER, MOOD_INDOOR,
     {PROP(4, 1), PROP(4, 0), PROP(4, 1), PROP(4, 0)},
     {PROP(4, 0), PROP(4, 1), PROP(1, 1), PROP(4, 1)}, PROP(4, 1),
     D(DECAL_RECEIPT) | D(DECAL_CRUMBS) | D(DECAL_PUDDLE_B) |
         D(DECAL_DRAIN), {255, 248, 236}},
    {"parcel_backroom", GROUND_PLANKS, WALL_CRATES, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(5, 3), PROP(0, 7), PROP(5, 3), PROP(3, 5)},
     {PROP(0, 7), PROP(3, 5), PROP(5, 3), PROP(0, 7)}, PROP(2, 0),
     CABIN_DECALS | D(DECAL_RECEIPT), {255, 238, 220}},
    {"annex_food_court", GROUND_TERRAZZO, WALL_MALL, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 7), PROP(2, 4), PROP(2, 7), PROP(1, 6)},
     {PROP(4, 0), PROP(4, 1), PROP(1, 1), PROP(4, 1)}, PROP(4, 1),
     SHOP_DECALS | D(DECAL_CRUMBS), {255, 246, 236}},
    {"escalator_office", GROUND_OFFICE, WALL_OFFICE, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 0), PROP(2, 2), PROP(2, 4), PROP(2, 0)},
     {PROP(2, 6), PROP(2, 1), PROP(2, 3), PROP(2, 1)}, PROP(2, 0),
     OFFICE_DECALS, {244, 248, 255}},
    {"civic_lost_and_found", GROUND_OFFICE, WALL_CRATES, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 5), PROP(5, 3), PROP(3, 5), PROP(0, 7)},
     {PROP(3, 5), PROP(2, 1), PROP(5, 3), PROP(3, 5)}, PROP(2, 0),
     OFFICE_DECALS | D(DECAL_MITTEN) | D(DECAL_TOY_CAR), {255, 246, 238}},
    {"lunar_washroom", GROUND_TILE, WALL_MOON, LIQUID_VOID, MOOD_UNCANNY,
     {PROP(4, 2), PROP(5, 1), PROP(4, 2), PROP(5, 5)},
     {PROP(4, 2), PROP(4, 3), PROP(5, 1), PROP(4, 3)}, PROP(5, 5),
     WASH_DECALS | D(DECAL_MOON_DUST), {230, 222, 255}},
    {"moon_boiler_office", GROUND_MOON, WALL_MOON, LIQUID_VOID,
     MOOD_UNCANNY,
     {PROP(5, 1), PROP(2, 0), PROP(5, 1), PROP(5, 0)},
     {PROP(5, 1), PROP(2, 1), PROP(5, 5), PROP(5, 1)}, PROP(2, 0),
     MOON_DECALS | D(DECAL_PAPER_A), {236, 226, 255}},
    {"dispatch_breakroom", GROUND_LINOLEUM, WALL_OFFICE, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 3), PROP(2, 7), PROP(3, 3), PROP(2, 4)},
     {PROP(4, 1), PROP(4, 0), PROP(2, 3), PROP(1, 1)}, PROP(4, 1),
     D(DECAL_CRUMBS) | D(DECAL_NOTES) | D(DECAL_COINS) |
         D(DECAL_RUG_CHECKER), {255, 246, 232}},
    {"platform_waiting_room", GROUND_TERRAZZO, WALL_MALL, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(2, 7), PROP(2, 7), PROP(0, 3), PROP(2, 4)},
     {PROP(2, 7), PROP(2, 3), PROP(0, 5), PROP(2, 4)}, PROP(2, 5),
     STREET_DECALS, {248, 240, 255}},
    {"raincheck_laundrette", GROUND_TILE, WALL_SHOP, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(4, 2), PROP(4, 3), PROP(4, 2), PROP(4, 3)},
     {PROP(4, 3), PROP(4, 2), PROP(4, 3), PROP(4, 2)}, PROP(1, 2),
     WASH_DECALS, {240, 250, 255}},
    /* A tool library, not a book one: plank floor, potting benches and
     * crates of lendable gear, so it no longer reads as the county
     * library's carpeted stacks. */
    {"chore_lending_library", GROUND_PLANKS, WALL_LIBRARY, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(4, 4), PROP(3, 1), PROP(4, 7), PROP(5, 7)},
     {PROP(4, 4), PROP(0, 6), PROP(0, 7), PROP(4, 5)}, PROP(4, 4),
     D(DECAL_SAWDUST) | D(DECAL_MAT) | D(DECAL_NOTES) |
         D(DECAL_RUG_RUNNER) | D(DECAL_MITTEN), {246, 250, 236}},
    {"forecast_archive", GROUND_OFFICE, WALL_LIBRARY, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 5), PROP(3, 2), PROP(3, 5), PROP(3, 4)},
     {PROP(3, 2), PROP(3, 5), PROP(3, 0), PROP(3, 2)}, PROP(3, 3),
     OFFICE_DECALS, {240, 246, 255}},
    {"glasshouse_potting_shed", GROUND_GREENHOUSE, WALL_GLASS, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(4, 4), PROP(4, 6), PROP(4, 5), PROP(4, 7)},
     {PROP(4, 5), PROP(4, 4), PROP(4, 7), PROP(0, 2)}, PROP(4, 4),
     GARDEN_DECALS | D(DECAL_SAWDUST), {244, 255, 236}},
    {"wqst_studio_b", GROUND_OFFICE, WALL_OFFICE, LIQUID_WATER, MOOD_INDOOR,
     {PROP(3, 6), PROP(3, 7), PROP(3, 6), PROP(2, 0)},
     {PROP(3, 7), PROP(3, 6), PROP(2, 1), PROP(3, 7)}, PROP(3, 6),
     OFFICE_DECALS, {246, 236, 255}},
    {"antenna_workshop", GROUND_PLANKS, WALL_LOGS, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 6), PROP(0, 7), PROP(3, 7), PROP(0, 7)},
     {PROP(3, 7), PROP(0, 7), PROP(3, 6), PROP(5, 3)}, PROP(3, 6),
     CABIN_DECALS | D(DECAL_MARBLES), {255, 240, 222}},
    {"overdue_reading_room", GROUND_LIBRARY, WALL_LIBRARY, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 3), PROP(3, 0), PROP(3, 3), PROP(3, 4)},
     {PROP(3, 0), PROP(3, 0), PROP(3, 2), PROP(3, 0)}, PROP(3, 3),
     LIBRARY_DECALS, {255, 236, 216}},
    {"book_cart_garage", GROUND_PLANKS, WALL_CRATES, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 1), PROP(3, 5), PROP(3, 1), PROP(0, 7)},
     {PROP(3, 0), PROP(3, 5), PROP(3, 1), PROP(0, 6)}, PROP(3, 1),
     CABIN_DECALS | D(DECAL_OIL) | D(DECAL_PAPER_A), {250, 242, 230}},
    {"appeals_tent", GROUND_FAIRGROUND, WALL_FENCE, LIQUID_VOID,
     MOOD_UNCANNY,
     {PROP(5, 6), PROP(2, 0), PROP(5, 6), PROP(2, 7)},
     {PROP(5, 6), PROP(2, 1), PROP(5, 7), PROP(2, 5)}, PROP(2, 0),
     FAIR_DECALS | D(DECAL_PAPER_B), {255, 236, 244}},
    {"prize_claim_office", GROUND_LINOLEUM, WALL_SHOP, LIQUID_VOID,
     MOOD_UNCANNY,
     {PROP(2, 0), PROP(5, 6), PROP(2, 7), PROP(5, 2)},
     {PROP(2, 1), PROP(5, 6), PROP(2, 5), PROP(5, 3)}, PROP(2, 0),
     FAIR_DECALS | D(DECAL_RECEIPT), {255, 236, 250}},
    {"comment_sorting_room", GROUND_OFFICE, WALL_CRATES, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(5, 3), PROP(5, 2), PROP(2, 0), PROP(5, 3)},
     {PROP(5, 3), PROP(2, 1), PROP(3, 5), PROP(5, 3)}, PROP(2, 0),
     OFFICE_DECALS | D(DECAL_PAPER_B), {248, 244, 255}},
    {"unanimity_conference_room", GROUND_OFFICE, WALL_OFFICE, LIQUID_WATER,
     MOOD_INDOOR,
     {PROP(3, 3), PROP(2, 7), PROP(3, 3), PROP(2, 4)},
     {PROP(2, 4), PROP(2, 3), PROP(2, 6), PROP(2, 4)}, PROP(2, 5),
     OFFICE_DECALS, {250, 246, 255}},
    {"return_address_cabin", GROUND_PLANKS, WALL_LOGS, LIQUID_INK,
     MOOD_INDOOR,
     {PROP(5, 7), PROP(4, 0), PROP(5, 3), PROP(3, 3)},
     {PROP(4, 0), PROP(5, 7), PROP(3, 0), PROP(5, 3)}, PROP(3, 3),
     CABIN_DECALS | D(DECAL_PAPER_A), {255, 236, 216}},
    {"listening_lighthouse", GROUND_PLANKS, WALL_LOGS, LIQUID_INK,
     MOOD_UNCANNY,
     {PROP(5, 4), PROP(3, 6), PROP(5, 7), PROP(5, 4)},
     {PROP(3, 6), PROP(5, 7), PROP(5, 4), PROP(3, 7)}, PROP(3, 6),
     CABIN_DECALS | D(DECAL_FOOTPRINTS), {236, 240, 255}},
};

#define AREA_THEME_COUNT (sizeof AREA_THEMES / sizeof AREA_THEMES[0])

typedef struct liquid_style {
    uint8_t deep[3];
    uint8_t shallow[3];
    uint8_t foam[3];
} liquid_style;

static const liquid_style LIQUID_STYLES[3] = {
    {{34, 72, 122}, {70, 124, 168}, {206, 228, 236}},
    {{18, 10, 38}, {58, 34, 96}, {196, 150, 255}},
    {{70, 82, 116}, {128, 140, 172}, {238, 232, 214}}
};

static uint8_t plate_pixels[(size_t)PLATE_MAX_WIDTH *
                            (size_t)PLATE_MAX_HEIGHT * 4u];
static uint8_t cell_class[24][40];
static pleb_area_plate cached_plate;
static const void *cached_graphics;
static bool cached_valid;

enum cell_kind {
    CELL_FLOOR = 0,
    CELL_WALL,
    CELL_PROP,
    CELL_LIQUID,
    CELL_OUTSIDE
};

static uint32_t mix_hash(uint32_t value)
{
    value ^= value >> 16;
    value *= UINT32_C(0x7feb352d);
    value ^= value >> 15;
    value *= UINT32_C(0x846ca68b);
    value ^= value >> 16;
    return value;
}

static uint32_t cell_hash(uint32_t seed, int x, int y)
{
    return mix_hash(seed ^ mix_hash((uint32_t)x * UINT32_C(73856093) ^
                                    (uint32_t)y * UINT32_C(19349663)));
}

static uint32_t string_hash(const char *text)
{
    uint32_t hash = UINT32_C(2166136261);
    while (text && *text) {
        hash ^= (uint8_t)*text++;
        hash *= UINT32_C(16777619);
    }
    return hash;
}

static const area_theme *theme_for(int area)
{
    const pleb_area_def *definition = pleb_area(area);
    size_t index;
    if (!definition || !definition->id) return NULL;
    for (index = 0u; index < AREA_THEME_COUNT; ++index)
        if (strcmp(AREA_THEMES[index].area_id, definition->id) == 0)
            return &AREA_THEMES[index];
    return NULL;
}

int pleb_area_art_theme_count(void)
{
    return (int)AREA_THEME_COUNT;
}

bool pleb_area_art_has_theme(int area)
{
    return theme_for(area) != NULL;
}

typedef struct plate_canvas {
    uint8_t *pixels;
    int width;
    int height;
} plate_canvas;

static uint8_t *pixel_at(const plate_canvas *canvas, int x, int y)
{
    return canvas->pixels +
           ((size_t)y * (size_t)canvas->width + (size_t)x) * 4u;
}

static void blend_pixel(uint8_t *destination, int r, int g, int b,
                        float alpha)
{
    if (alpha <= 0.0f) return;
    if (alpha >= 1.0f) {
        destination[0] = (uint8_t)r;
        destination[1] = (uint8_t)g;
        destination[2] = (uint8_t)b;
        return;
    }
    destination[0] = (uint8_t)((float)destination[0] +
                               ((float)r - (float)destination[0]) * alpha);
    destination[1] = (uint8_t)((float)destination[1] +
                               ((float)g - (float)destination[1]) * alpha);
    destination[2] = (uint8_t)((float)destination[2] +
                               ((float)b - (float)destination[2]) * alpha);
}

static void scale_pixel(uint8_t *destination, float factor)
{
    for (int channel = 0; channel < 3; ++channel) {
        float value = (float)destination[channel] * factor;
        if (value > 255.0f) value = 255.0f;
        if (value < 0.0f) value = 0.0f;
        destination[channel] = (uint8_t)value;
    }
}

static void add_pixel(uint8_t *destination, float r, float g, float b)
{
    float values[3] = {r, g, b};
    for (int channel = 0; channel < 3; ++channel) {
        float value = (float)destination[channel] + values[channel];
        if (value > 255.0f) value = 255.0f;
        destination[channel] = (uint8_t)value;
    }
}

static const uint8_t *image_pixel(const ki_td_rgba8 *image, int x, int y)
{
    return image->pixels + (size_t)y * image->stride + (size_t)x * 4u;
}

/* Smooth value noise in [-1, 1] on a lattice of the given period. */
static float value_noise(uint32_t seed, int x, int y, int period)
{
    int cell_x = x / period;
    int cell_y = y / period;
    float fx = (float)(x - cell_x * period) / (float)period;
    float fy = (float)(y - cell_y * period) / (float)period;
    float a = (float)(cell_hash(seed, cell_x, cell_y) & 1023u) / 511.5f - 1.0f;
    float b = (float)(cell_hash(seed, cell_x + 1, cell_y) & 1023u) / 511.5f - 1.0f;
    float c = (float)(cell_hash(seed, cell_x, cell_y + 1) & 1023u) / 511.5f - 1.0f;
    float d = (float)(cell_hash(seed, cell_x + 1, cell_y + 1) & 1023u) / 511.5f - 1.0f;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

static int cell_kind_at(const game_state *game, int area, int width,
                        int height, int x, int y)
{
    if (x < 0 || y < 0 || x >= width || y >= height) return CELL_OUTSIDE;
    return cell_class[y][x];
    (void)game;
    (void)area;
}

static bool blocked_kind(int kind)
{
    return kind == CELL_WALL || kind == CELL_PROP || kind == CELL_OUTSIDE;
}

static float ground_softening(int ground)
{
    /* Loud repeating patterns are pulled toward their average so actors,
     * props and prompts stay the most readable things on the floor. */
    switch (ground) {
    case GROUND_LINOLEUM: return 0.52f;
    case GROUND_TERRAZZO: return 0.42f;
    case GROUND_TILE: return 0.22f;
    case GROUND_LIBRARY: return 0.18f;
    case GROUND_GREENHOUSE: return 0.16f;
    case GROUND_PLANKS: return 0.12f;
    default: return 0.06f;
    }
}

static void mean_color(const ki_td_rgba8 *image, float mean[3])
{
    double sum[3] = {0.0, 0.0, 0.0};
    int count = 0;
    for (int y = 0; y < image->height; y += 3)
        for (int x = 0; x < image->width; x += 3) {
            const uint8_t *pixel = image->pixels + (size_t)y * image->stride +
                                   (size_t)x * 4u;
            sum[0] += pixel[0];
            sum[1] += pixel[1];
            sum[2] += pixel[2];
            ++count;
        }
    for (int channel = 0; channel < 3; ++channel)
        mean[channel] = count ? (float)(sum[channel] / count) : 0.0f;
}

static void paint_ground(plate_canvas *canvas, const ki_td_rgba8 *ground,
                         uint32_t seed, float softening)
{
    int offset_x = (int)(seed % 384u);
    int offset_y = (int)((seed >> 9) % 384u);
    float mean[3];
    mean_color(ground, mean);
    for (int y = 0; y < canvas->height; ++y) {
        for (int x = 0; x < canvas->width; ++x) {
            uint8_t *destination = pixel_at(canvas, x, y);
            const uint8_t *source = image_pixel(
                ground, (x + offset_x) % ground->width,
                (y + offset_y) % ground->height);
            float variation = 1.0f +
                0.055f * value_noise(seed, x, y, 112) +
                0.025f * value_noise(seed ^ 0x55u, x, y, 41);
            destination[0] = (uint8_t)((float)source[0] +
                ((float)mean[0] - (float)source[0]) * softening);
            destination[1] = (uint8_t)((float)source[1] +
                ((float)mean[1] - (float)source[1]) * softening);
            destination[2] = (uint8_t)((float)source[2] +
                ((float)mean[2] - (float)source[2]) * softening);
            destination[3] = 255u;
            scale_pixel(destination, variation);
        }
    }
}

static void paint_liquid(plate_canvas *canvas, int origin_x, int origin_y,
                         int area_width, int area_height,
                         const liquid_style *style, uint32_t seed)
{
    for (int cy = 0; cy < area_height; ++cy) {
        for (int cx = 0; cx < area_width; ++cx) {
            if (cell_class[cy][cx] != CELL_LIQUID) continue;
            bool open_left = cx == 0 || cell_class[cy][cx - 1] != CELL_LIQUID;
            bool open_right = cx == area_width - 1 ||
                              cell_class[cy][cx + 1] != CELL_LIQUID;
            bool open_up = cy == 0 || cell_class[cy - 1][cx] != CELL_LIQUID;
            bool open_down = cy == area_height - 1 ||
                             cell_class[cy + 1][cx] != CELL_LIQUID;
            for (int py = 0; py < CELL; ++py) {
                for (int px = 0; px < CELL; ++px) {
                    int x = origin_x + cx * CELL + px;
                    int y = origin_y + cy * CELL + py;
                    float distance = 99.0f;
                    float depth;
                    float wave;
                    uint8_t *destination;
                    if (x < 0 || y < 0 || x >= canvas->width ||
                        y >= canvas->height) continue;
                    if (open_left && (float)px < distance) distance = (float)px;
                    if (open_right && (float)(CELL - 1 - px) < distance)
                        distance = (float)(CELL - 1 - px);
                    if (open_up && (float)py < distance) distance = (float)py;
                    if (open_down && (float)(CELL - 1 - py) < distance)
                        distance = (float)(CELL - 1 - py);
                    /* Convex corners are rounded with a radius so pools
                     * read as pools, then the shoreline is roughened with
                     * the noise field. */
                    {
                        const float radius = 15.0f;
                        float corner_x = -1.0f;
                        float corner_y = -1.0f;
                        if (open_left && open_up && (float)px < radius && (float)py < radius) {
                            corner_x = radius - (float)px;
                            corner_y = radius - (float)py;
                        } else if (open_right && open_up &&
                                   (float)(CELL - 1 - px) < radius &&
                                   (float)py < radius) {
                            corner_x = radius - (float)(CELL - 1 - px);
                            corner_y = radius - (float)py;
                        } else if (open_left && open_down && (float)px < radius &&
                                   (float)(CELL - 1 - py) < radius) {
                            corner_x = radius - (float)px;
                            corner_y = radius - (float)(CELL - 1 - py);
                        } else if (open_right && open_down &&
                                   (float)(CELL - 1 - px) < radius &&
                                   (float)(CELL - 1 - py) < radius) {
                            corner_x = radius - (float)(CELL - 1 - px);
                            corner_y = radius - (float)(CELL - 1 - py);
                        }
                        if (corner_x >= 0.0f) {
                            float radial = radius - sqrtf(corner_x * corner_x +
                                                          corner_y * corner_y);
                            if (radial < distance) distance = radial;
                        }
                    }
                    distance += 3.0f * value_noise(seed ^ 0x9e37u, x, y, 9);
                    destination = pixel_at(canvas, x, y);
                    if (distance < 0.0f) continue;
                    if (distance < 1.5f) {
                        blend_pixel(destination, style->foam[0],
                                    style->foam[1], style->foam[2], 0.55f);
                        continue;
                    }
                    depth = distance / 22.0f;
                    if (depth > 1.0f) depth = 1.0f;
                    wave = 0.06f * sinf((float)x * 0.11f + (float)y * 0.45f) +
                           0.04f * value_noise(seed, x, y, 17);
                    {
                        float r = (float)style->shallow[0] +
                            ((float)style->deep[0] - (float)style->shallow[0]) * depth;
                        float g = (float)style->shallow[1] +
                            ((float)style->deep[1] - (float)style->shallow[1]) * depth;
                        float b = (float)style->shallow[2] +
                            ((float)style->deep[2] - (float)style->shallow[2]) * depth;
                        destination[0] = (uint8_t)fminf(255.0f, r * (1.0f + wave));
                        destination[1] = (uint8_t)fminf(255.0f, g * (1.0f + wave));
                        destination[2] = (uint8_t)fminf(255.0f, b * (1.0f + wave));
                    }
                    if (distance < 4.0f)
                        blend_pixel(destination, style->foam[0],
                                    style->foam[1], style->foam[2],
                                    0.30f * (4.0f - distance) / 4.0f);
                    if ((cell_hash(seed, x, y) & 511u) == 0u)
                        blend_pixel(destination, style->foam[0],
                                    style->foam[1], style->foam[2], 0.85f);
                }
            }
        }
    }
}

/* Premultiplied 2x box filter: a 2N-pixel source cell drawn at N pixels. */
static void draw_halved(plate_canvas *canvas, const ki_td_rgba8 *image,
                        int x, int y, int width, int height, float opacity)
{
    int scale_x;
    int scale_y;
    if (!ki_td_rgba8_is_valid(image) || width <= 0 || height <= 0) return;
    scale_x = image->width / width;
    scale_y = image->height / height;
    if (scale_x < 1) scale_x = 1;
    if (scale_y < 1) scale_y = 1;
    for (int dy = 0; dy < height; ++dy) {
        int ty = y + dy;
        if (ty < 0 || ty >= canvas->height) continue;
        for (int dx = 0; dx < width; ++dx) {
            int tx = x + dx;
            float sum_alpha = 0.0f;
            float sum_r = 0.0f;
            float sum_g = 0.0f;
            float sum_b = 0.0f;
            int samples = 0;
            if (tx < 0 || tx >= canvas->width) continue;
            for (int sy = 0; sy < scale_y; ++sy) {
                int source_y = dy * scale_y + sy;
                if (source_y >= image->height) break;
                for (int sx = 0; sx < scale_x; ++sx) {
                    int source_x = dx * scale_x + sx;
                    const uint8_t *source;
                    float alpha;
                    if (source_x >= image->width) break;
                    source = image_pixel(image, source_x, source_y);
                    alpha = (float)source[3] / 255.0f;
                    sum_alpha += alpha;
                    sum_r += (float)source[0] * alpha;
                    sum_g += (float)source[1] * alpha;
                    sum_b += (float)source[2] * alpha;
                    ++samples;
                }
            }
            if (samples == 0 || sum_alpha <= 0.0f) continue;
            blend_pixel(pixel_at(canvas, tx, ty),
                        (int)(sum_r / sum_alpha), (int)(sum_g / sum_alpha),
                        (int)(sum_b / sum_alpha),
                        opacity * sum_alpha / (float)samples);
        }
    }
}

static void darken_rect(plate_canvas *canvas, int x, int y, int width,
                        int height, float strength, int axis, bool reverse)
{
    for (int dy = 0; dy < height; ++dy) {
        int ty = y + dy;
        if (ty < 0 || ty >= canvas->height) continue;
        for (int dx = 0; dx < width; ++dx) {
            int tx = x + dx;
            float t;
            if (tx < 0 || tx >= canvas->width) continue;
            t = axis == 0 ? (float)dx / (float)width :
                            (float)dy / (float)height;
            if (reverse) t = 1.0f - t;
            t = 1.0f - t;
            scale_pixel(pixel_at(canvas, tx, ty), 1.0f - strength * t * t);
        }
    }
}

static void soft_shadow(plate_canvas *canvas, float center_x, float center_y,
                        float radius_x, float radius_y, float strength)
{
    int left = (int)(center_x - radius_x) - 1;
    int right = (int)(center_x + radius_x) + 1;
    int top = (int)(center_y - radius_y) - 1;
    int bottom = (int)(center_y + radius_y) + 1;
    for (int y = top; y <= bottom; ++y) {
        if (y < 0 || y >= canvas->height) continue;
        for (int x = left; x <= right; ++x) {
            float nx;
            float ny;
            float d;
            if (x < 0 || x >= canvas->width) continue;
            nx = ((float)x - center_x) / radius_x;
            ny = ((float)y - center_y) / radius_y;
            d = nx * nx + ny * ny;
            if (d >= 1.0f) continue;
            scale_pixel(pixel_at(canvas, x, y),
                        1.0f - strength * (1.0f - d) * (1.0f - d));
        }
    }
}

static void glow(plate_canvas *canvas, float center_x, float center_y,
                 float radius, float r, float g, float b)
{
    int left = (int)(center_x - radius);
    int right = (int)(center_x + radius);
    int top = (int)(center_y - radius);
    int bottom = (int)(center_y + radius);
    for (int y = top; y <= bottom; ++y) {
        if (y < 0 || y >= canvas->height) continue;
        for (int x = left; x <= right; ++x) {
            float dx;
            float dy;
            float d;
            if (x < 0 || x >= canvas->width) continue;
            dx = (float)x - center_x;
            dy = ((float)y - center_y) * 1.35f;
            d = (dx * dx + dy * dy) / (radius * radius);
            if (d >= 1.0f) continue;
            d = (1.0f - d) * (1.0f - d);
            add_pixel(pixel_at(canvas, x, y), r * d, g * d, b * d);
        }
    }
}

static void paint_wall_mass(plate_canvas *canvas, const float mass[3],
                            uint32_t seed, int x, int y, int width,
                            int height)
{
    /* Wall mass is the wall material's own colour knocked far back, with a
     * faint mottle, so walkable space stays the brightest part. */
    for (int dy = 0; dy < height; ++dy) {
        int ty = y + dy;
        if (ty < 0 || ty >= canvas->height) continue;
        for (int dx = 0; dx < width; ++dx) {
            int tx = x + dx;
            uint8_t *destination;
            float shade;
            if (tx < 0 || tx >= canvas->width) continue;
            shade = 1.0f + 0.10f * value_noise(seed ^ 0x3a5u, tx, ty, 23) +
                    0.05f * value_noise(seed ^ 0x7cu, tx, ty, 7);
            destination = pixel_at(canvas, tx, ty);
            destination[0] = (uint8_t)fminf(255.0f, mass[0] * shade);
            destination[1] = (uint8_t)fminf(255.0f, mass[1] * shade);
            destination[2] = (uint8_t)fminf(255.0f, mass[2] * shade);
        }
    }
}

static void paint_wall_face(plate_canvas *canvas, const ki_td_rgba8 *wall,
                            int x, int bottom, int width)
{
    int face_height = wall->height;
    int top = bottom - face_height;
    for (int dy = 0; dy < face_height; ++dy) {
        int ty = top + dy;
        if (ty < 0 || ty >= canvas->height) continue;
        for (int dx = 0; dx < width; ++dx) {
            int tx = x + dx;
            const uint8_t *source;
            uint8_t *destination;
            if (tx < 0 || tx >= canvas->width) continue;
            source = image_pixel(wall, tx % wall->width, dy);
            destination = pixel_at(canvas, tx, ty);
            destination[0] = source[0];
            destination[1] = source[1];
            destination[2] = source[2];
            /* Slight top-down light falloff on the face. */
            scale_pixel(destination,
                        0.86f + 0.14f * (float)dy / (float)face_height);
        }
    }
}

static uint8_t prop_choice(const area_theme *theme, const game_state *game,
                           int area, int width, int height, int x, int y,
                           uint32_t seed)
{
    static const int offsets[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int run_start = x;
    uint32_t hash;
    for (int step = 0; step < 4; ++step)
        if (game_world_tile(game, area, x + offsets[step][0],
                            y + offsets[step][1]) == 'N')
            return theme->service;
    while (run_start > 1 && cell_class[y][run_start - 1] == CELL_PROP)
        --run_start;
    hash = cell_hash(seed, run_start, y);
    if (x == 1 || y == 1 || x == width - 2 || y == height - 2)
        return theme->backed[hash & 3u];
    return theme->island[hash & 3u];
}

static void compose(const game_graphics *graphics, const game_state *game,
                    const area_theme *theme, pleb_area_plate *plate)
{
    const pleb_area_def *area = pleb_area(game->area);
    int width = area->width;
    int height = area->height;
    int world_width = width * CELL;
    int world_height = height * CELL;
    int plate_width = world_width > GAME_FIELD_VIEW_WIDTH ?
                      world_width : GAME_FIELD_VIEW_WIDTH;
    int plate_height = world_height > GAME_FIELD_VIEW_HEIGHT ?
                       world_height : GAME_FIELD_VIEW_HEIGHT;
    int origin_x = (plate_width - world_width) / 2;
    int origin_y = (plate_height - world_height) / 2;
    uint32_t seed = string_hash(area->id);
    plate_canvas canvas;
    ki_td_rgba8 ground = game_graphics_cell(
        graphics, GAME_GRAPHICS_WORLD_GROUNDS,
        theme->ground / 4, theme->ground % 4);
    ki_td_rgba8 wall = game_graphics_cell(
        graphics, GAME_GRAPHICS_WORLD_WALLS, theme->wall, 0);

    canvas.pixels = plate_pixels;
    canvas.width = plate_width;
    canvas.height = plate_height;

    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            char tile = game_world_tile(game, game->area, x, y);
            if (tile == '~') cell_class[y][x] = CELL_LIQUID;
            else if (tile == '#' || tile == 'X')
                cell_class[y][x] =
                    (x == 0 || y == 0 || x == width - 1 || y == height - 1) ?
                    CELL_WALL : CELL_PROP;
            else cell_class[y][x] = CELL_FLOOR;
        }

    paint_ground(&canvas, &ground, seed, ground_softening(theme->ground));
    paint_liquid(&canvas, origin_x, origin_y, width, height,
                 &LIQUID_STYLES[theme->liquid], seed);

    /* Floor decals: a sparse, deterministic scatter on open floor away
     * from doors, chosen from the theme's own set. */
    {
        int decal_choices[32];
        int decal_count = 0;
        for (int index = 0; index < 32; ++index)
            if (theme->decals & D(index)) decal_choices[decal_count++] = index;
        for (int y = 1; decal_count > 0 && y < height - 1; ++y)
            for (int x = 1; x < width - 1; ++x) {
                uint32_t hash = cell_hash(seed ^ 0xdecau, x, y);
                bool near_door = false;
                ki_td_rgba8 decal;
                int choice;
                if (game_world_tile(game, game->area, x, y) != '.' ||
                    (hash % 100u) >= 9u)
                    continue;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        if (game_world_tile(game, game->area, x + dx,
                                            y + dy) == 'D')
                            near_door = true;
                if (near_door) continue;
                choice = decal_choices[(hash >> 8) % (uint32_t)decal_count];
                decal = game_graphics_cell(graphics,
                                           GAME_GRAPHICS_WORLD_DECALS,
                                           choice / 8, choice % 8);
                draw_halved(&canvas, &decal,
                            origin_x + x * CELL + CELL / 2 - DECAL_SIZE / 2 +
                                (int)((hash >> 16) % 9u) - 4,
                            origin_y + y * CELL + CELL / 2 - DECAL_SIZE / 2 +
                                (int)((hash >> 20) % 9u) - 4,
                            DECAL_SIZE, DECAL_SIZE, 0.92f);
            }
    }

    /* Ambient occlusion where open floor meets anything solid. */
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            int px = origin_x + x * CELL;
            int py = origin_y + y * CELL;
            int up;
            int down;
            int left;
            int right;
            if (cell_class[y][x] != CELL_FLOOR) continue;
            up = cell_kind_at(game, game->area, width, height, x, y - 1);
            down = cell_kind_at(game, game->area, width, height, x, y + 1);
            left = cell_kind_at(game, game->area, width, height, x - 1, y);
            right = cell_kind_at(game, game->area, width, height, x + 1, y);
            if (blocked_kind(up))
                darken_rect(&canvas, px, py, CELL, 18,
                            up == CELL_WALL ? 0.42f : 0.30f, 1, false);
            if (blocked_kind(left))
                darken_rect(&canvas, px, py, 10, CELL, 0.26f, 0, false);
            if (blocked_kind(right))
                darken_rect(&canvas, px + CELL - 10, py, 10, CELL, 0.26f, 0,
                            true);
            if (blocked_kind(down))
                darken_rect(&canvas, px, py + CELL - 5, CELL, 5, 0.16f, 1,
                            true);
            if (up == CELL_LIQUID)
                darken_rect(&canvas, px, py, CELL, 7, 0.22f, 1, false);
            if (down == CELL_LIQUID)
                darken_rect(&canvas, px, py + CELL - 7, CELL, 7, 0.22f, 1,
                            true);
            if (left == CELL_LIQUID)
                darken_rect(&canvas, px, py, 7, CELL, 0.22f, 0, false);
            if (right == CELL_LIQUID)
                darken_rect(&canvas, px + CELL - 7, py, 7, CELL, 0.22f, 0,
                            true);
        }

    /* Surround and wall mass. */
    if (ki_td_rgba8_is_valid(&wall)) {
        float mass[3];
        mean_color(&wall, mass);
        mass[0] = mass[0] * 0.30f + 12.0f;
        mass[1] = mass[1] * 0.27f + 9.0f;
        mass[2] = mass[2] * 0.33f + 20.0f;
        paint_wall_mass(&canvas, mass, seed, 0, 0, plate_width, origin_y);
        paint_wall_mass(&canvas, mass, seed, 0, origin_y + world_height,
                        plate_width, plate_height - origin_y - world_height);
        paint_wall_mass(&canvas, mass, seed, 0, origin_y, origin_x,
                        world_height);
        paint_wall_mass(&canvas, mass, seed, origin_x + world_width,
                        origin_y, plate_width - origin_x - world_width,
                        world_height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (cell_class[y][x] == CELL_WALL)
                    paint_wall_mass(&canvas, mass, seed,
                                    origin_x + x * CELL,
                                    origin_y + y * CELL, CELL, CELL);
        /* Rim light on wall edges that face open space. */
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                int px = origin_x + x * CELL;
                int py = origin_y + y * CELL;
                if (cell_class[y][x] != CELL_WALL) continue;
                if (y + 1 < height && cell_class[y + 1][x] != CELL_WALL)
                    for (int dx = 0; dx < CELL; ++dx)
                        for (int t = 0; t < 3; ++t)
                            if (py + CELL - 1 - t >= 0)
                                scale_pixel(pixel_at(&canvas, px + dx,
                                                     py + CELL - 1 - t),
                                            t == 0 ? 0.55f : 1.6f);
                if (x + 1 < width && cell_class[y][x + 1] != CELL_WALL)
                    for (int dy = 0; dy < CELL; ++dy)
                        scale_pixel(pixel_at(&canvas, px + CELL - 1, py + dy),
                                    1.55f);
                if (x > 0 && cell_class[y][x - 1] != CELL_WALL)
                    for (int dy = 0; dy < CELL; ++dy)
                        scale_pixel(pixel_at(&canvas, px, py + dy), 1.55f);
            }
        /* Front-facing top wall: the face stands on row 0 and rises into
         * the surround, so rooms read as rooms rather than outlines. */
        for (int x = 0; x < width; ++x)
            if (cell_class[0][x] == CELL_WALL)
                paint_wall_face(&canvas, &wall, origin_x + x * CELL,
                                origin_y + CELL, CELL);
    }

    /* Furniture: shadows first, then props top-to-bottom so nearer rows
     * overlap farther ones. */
    for (int y = 1; y < height - 1; ++y)
        for (int x = 1; x < width - 1; ++x)
            if (cell_class[y][x] == CELL_PROP)
                soft_shadow(&canvas,
                            (float)(origin_x + x * CELL + CELL / 2 + 5),
                            (float)(origin_y + y * CELL + CELL - 4),
                            (float)CELL * 0.62f, 9.0f, 0.42f);
    for (int y = 1; y < height - 1; ++y)
        for (int x = 1; x < width - 1; ++x) {
            uint8_t prop;
            ki_td_rgba8 image;
            if (cell_class[y][x] != CELL_PROP) continue;
            prop = prop_choice(theme, game, game->area, width, height, x, y,
                               seed);
            if (prop == NO_PROP) continue;
            image = game_graphics_cell(graphics, GAME_GRAPHICS_WORLD_PROPS,
                                       prop / 8, prop % 8);
            draw_halved(&canvas, &image, origin_x + x * CELL,
                        origin_y + y * CELL + CELL - PROP_HEIGHT,
                        PROP_WIDTH, PROP_HEIGHT, 1.0f);
        }

    /* Mood light. */
    if (theme->mood == MOOD_DUSK) {
        for (int y = 0; y < plate_height; ++y)
            for (int x = 0; x < plate_width; ++x) {
                float t = ((float)x / (float)plate_width +
                           (float)y / (float)plate_height) * 0.5f;
                scale_pixel(pixel_at(&canvas, x, y), 1.07f - 0.16f * t);
            }
        for (int y = 1; y < height - 1; ++y)
            for (int x = 1; x < width - 1; ++x)
                if (cell_class[y][x] == CELL_FLOOR &&
                    cell_hash(seed ^ 0x11u, x, y) % 41u == 0u)
                    glow(&canvas, (float)(origin_x + x * CELL + CELL / 2),
                         (float)(origin_y + y * CELL + CELL / 2), 86.0f,
                         34.0f, 24.0f, 8.0f);
    } else {
        float r = theme->mood == MOOD_UNCANNY ? 26.0f : 30.0f;
        float g = theme->mood == MOOD_UNCANNY ? 12.0f : 22.0f;
        float b = theme->mood == MOOD_UNCANNY ? 44.0f : 10.0f;
        for (int y = 2; y < height - 1; y += 4)
            for (int x = 2 + (y / 4) % 3; x < width - 1; x += 5)
                glow(&canvas, (float)(origin_x + x * CELL + CELL / 2),
                     (float)(origin_y + y * CELL), 118.0f, r, g, b);
    }
    for (int y = 0; y < plate_height; ++y)
        for (int x = 0; x < plate_width; ++x) {
            uint8_t *destination = pixel_at(&canvas, x, y);
            destination[0] = (uint8_t)((int)destination[0] * theme->tint[0] / 255);
            destination[1] = (uint8_t)((int)destination[1] * theme->tint[1] / 255);
            destination[2] = (uint8_t)((int)destination[2] * theme->tint[2] / 255);
            destination[3] = 255u;
        }

    plate->image = ki_td_rgba8_make(plate_pixels, plate_width, plate_height);
    plate->origin_x = -origin_x;
    plate->origin_y = -origin_y;
    plate->area = game->area;
}

static uint32_t layout_key(const game_state *game, const pleb_area_def *area)
{
    uint32_t key = UINT32_C(2166136261) ^ (uint32_t)game->area;
    for (int y = 0; y < area->height; ++y)
        for (int x = 0; x < area->width; ++x) {
            key ^= (uint8_t)game_world_tile(game, game->area, x, y);
            key *= UINT32_C(16777619);
        }
    return key;
}

bool pleb_area_art_plate(const game_graphics *graphics,
                         const game_state *game, pleb_area_plate *plate)
{
    const pleb_area_def *area;
    const area_theme *theme;
    ki_td_rgba8 probe;
    uint32_t key;
    if (!graphics || !game || !plate) return false;
    area = pleb_area(game->area);
    theme = theme_for(game->area);
    if (!area || !theme || area->width > 40 || area->height > 24 ||
        area->width < 3 || area->height < 3)
        return false;
    probe = game_graphics_cell(graphics, GAME_GRAPHICS_WORLD_PROPS, 5, 7);
    if (!ki_td_rgba8_is_valid(&probe)) return false;
    probe = game_graphics_cell(graphics, GAME_GRAPHICS_WORLD_GROUNDS,
                               theme->ground / 4, theme->ground % 4);
    if (!ki_td_rgba8_is_valid(&probe)) return false;
    probe = game_graphics_cell(graphics, GAME_GRAPHICS_WORLD_DECALS, 3, 7);
    if (!ki_td_rgba8_is_valid(&probe)) return false;
    key = layout_key(game, area);
    if (!cached_valid || cached_graphics != graphics->implementation ||
        cached_plate.area != game->area || cached_plate.key != key) {
        compose(graphics, game, theme, &cached_plate);
        cached_plate.key = key;
        cached_graphics = graphics->implementation;
        cached_valid = true;
    }
    *plate = cached_plate;
    return true;
}

enum {
    DOOR_HOUSE = 0, DOOR_SHOP, DOOR_SHUTTER, DOOR_OFFICE,
    DOOR_LIBRARY, DOOR_GREENHOUSE, DOOR_HATCH_DOWN, DOOR_TENT,
    DOOR_CABIN, DOOR_LIGHTHOUSE, DOOR_WAREHOUSE, DOOR_STAIRS_UP
};

static int door_for_theme(const area_theme *theme)
{
    if (!theme) return DOOR_HOUSE;
    if (strcmp(theme->area_id, "appeals_tent") == 0 ||
        strcmp(theme->area_id, "small_claims_fairground") == 0)
        return DOOR_TENT;
    if (strcmp(theme->area_id, "listening_lighthouse") == 0)
        return DOOR_LIGHTHOUSE;
    switch (theme->wall) {
    case WALL_SHOP: return DOOR_SHOP;
    case WALL_MALL: return DOOR_SHUTTER;
    case WALL_OFFICE: return DOOR_OFFICE;
    case WALL_LIBRARY: return DOOR_LIBRARY;
    case WALL_GLASS: return DOOR_GREENHOUSE;
    case WALL_MOON: return DOOR_HATCH_DOWN;
    case WALL_LOGS: return DOOR_CABIN;
    case WALL_CRATES: return DOOR_WAREHOUSE;
    default: return DOOR_HOUSE;
    }
}

int pleb_area_art_door_cell(const game_state *game, int x, int y)
{
    const area_theme *here;
    const area_theme *there = NULL;
    int destination = -1;
    if (!game) return -1;
    here = theme_for(game->area);
    if (!here) return -1;
    for (size_t index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        const pleb_object_def *object = pleb_object((int)index);
        if (!object || object->area != game->area ||
            object->target_area < 0)
            continue;
        if (abs(object->x - x) <= 1 && abs(object->y - y) <= 1) {
            destination = object->target_area;
            break;
        }
    }
    if (destination >= 0) there = theme_for(destination);
    if (here->wall == WALL_MOON && (!there || there->wall != WALL_MOON))
        return DOOR_STAIRS_UP;
    if (there && there->wall == WALL_MOON && here->wall != WALL_MOON)
        return DOOR_HATCH_DOWN;
    if (here->mood == MOOD_DUSK && there && there->mood != MOOD_DUSK)
        return door_for_theme(there);
    if (here->mood == MOOD_DUSK && destination == 0)
        return DOOR_HOUSE;
    return door_for_theme(here);
}
