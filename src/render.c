#include "game.h"

#include "cinematics.h"
#include "content.h"
#include "graphics.h"
#include "input.h"
#include "kilix_ui.h"
#include "localization.h"
#include "render_primitives.h"
#include "area_art.h"
#include "save_slots.h"
#include "frontend.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAP_X 20.0f
#define MAP_Y 38.0f
#define TILE_W 14.0f
#define TILE_H 10.0f
#define FIELD_TILE_SIZE ((float)GAME_FIELD_TILE_PIXELS)
#define FIELD_CHARACTER_SIZE 80
#define FIELD_COMPANION_SIZE 76
#define FIELD_ENEMY_SIZE 72
#define ENEMY_ART_ROWS 8

typedef struct render_palette {
    uint32_t background;
    uint32_t panel;
    uint32_t ground;
    uint32_t wall;
    uint32_t hazard;
    uint32_t accent;
    uint32_t player;
    uint32_t enemy;
    uint32_t text;
} render_palette;

typedef struct environment_render_profile {
    uint32_t lighting;
    uint32_t ambient;
    uint32_t weather;
    float backdrop_alpha;
    float lighting_alpha;
    int cadence;
    int drift_x;
    int drift_y;
} environment_render_profile;

typedef enum world_draw_kind {
    WORLD_DRAW_OBJECT = 0,
    WORLD_DRAW_ENEMY,
    WORLD_DRAW_GUEST,
    WORLD_DRAW_PARTY,
    WORLD_DRAW_PLAYER,
    WORLD_DRAW_STRUCTURE,
    WORLD_DRAW_VEHICLE
} world_draw_kind;

typedef struct world_draw_command {
    int baseline;
    int bias;
    world_draw_kind kind;
    int stable_key;
    int index;
    int x;
    int y;
} world_draw_command;

enum {
    WORLD_DRAW_CAPACITY = 2048,
    WORLD_BASELINE_SCALE = 12,
    WORLD_ACTOR_FOOT_FRACTION = 3
};

static bool finish_render(ki_td_soft_renderer *renderer)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    if (canvas) sr_canvas_set_clip(canvas, 0, 0, canvas->w, canvas->h);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}

static void clip_to_view(ki_td_soft_renderer *renderer, const ki_td_view *view)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    if (canvas) sr_canvas_set_clip(canvas, view->origin_x, view->origin_y,
        (int)((float)view->logical_width * view->scale),
        (int)((float)view->logical_height * view->scale));
}

static bool world_draw_before(
    const world_draw_command *left, const world_draw_command *right)
{
    if (left->baseline != right->baseline)
        return left->baseline < right->baseline;
    if (left->bias != right->bias)
        return left->bias < right->bias;
    if (left->kind != right->kind)
        return left->kind < right->kind;
    return left->stable_key < right->stable_key;
}

static void sort_world_draw_commands(
    world_draw_command *commands, size_t count)
{
    size_t index;
    for (index = 1u; index < count; ++index) {
        world_draw_command command = commands[index];
        size_t cursor = index;
        while (cursor > 0u &&
               world_draw_before(&command, &commands[cursor - 1u])) {
            commands[cursor] = commands[cursor - 1u];
            cursor--;
        }
        commands[cursor] = command;
    }
}

static bool append_world_draw_command(
    world_draw_command commands[WORLD_DRAW_CAPACITY], size_t *count,
    world_draw_command command)
{
    if (!commands || !count || *count >= WORLD_DRAW_CAPACITY)
        return false;
    commands[(*count)++] = command;
    return true;
}

static int world_cell_actor_baseline(int y)
{
    return (y * GAME_FIELD_TILE_PIXELS + GAME_FIELD_FOOT_ANCHOR_Y) *
               WORLD_BASELINE_SCALE +
           WORLD_ACTOR_FOOT_FRACTION;
}

static const environment_render_profile ENVIRONMENT_RENDER_PROFILES[
    PLEB_ENVIRONMENT_PROFILE_COUNT] = {
    {
        UINT32_C(0xf6c56f), UINT32_C(0xffd77a),
        UINT32_C(0xd7ef9b), 0.065f, 0.055f, 5, 1, 1
    },
    {
        UINT32_C(0x8ad9d0), UINT32_C(0xffeeaa),
        UINT32_C(0xe9f2df), 0.075f, 0.060f, 4, 2, 0
    },
    {
        UINT32_C(0x7699c9), UINT32_C(0xaed9ff),
        UINT32_C(0xb9dcff), 0.085f, 0.075f, 3, -1, 2
    },
    {
        UINT32_C(0x8b62c4), UINT32_C(0xe6b8ff),
        UINT32_C(0x92e7ff), 0.095f, 0.085f, 3, 1, -2
    }
};

/* Field and battle presentations must agree on the atlas row an enemy
 * species wears. The authored catalog holds far more species than the
 * eight art families the enemies atlas provides, so every renderer folds
 * the species index the same way instead of masking in one place only. */
static int enemy_art_row(int kind)
{
    int row = kind % ENEMY_ART_ROWS;
    if (row < 0) row += ENEMY_ART_ROWS;
    return row;
}

static bool draw_atlas_cell(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_graphics *graphics,
                            game_graphics_atlas atlas, int row, int column,
                            float x, float y, int width, int height,
                            float alpha)
{
    ki_td_rgba8 image = game_graphics_cell(graphics, atlas, row, column);
    if (!ki_td_rgba8_is_valid(&image)) return false;
    game_render_image(renderer, view, x, y, &image, width, height,
                            alpha);
    return true;
}

static bool draw_environment_cell_seamless(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int row, int column,
    float x, float y, int width, int height, float alpha)
{
    ki_td_rgba8 image = game_graphics_cell(
        graphics, GAME_GRAPHICS_ENVIRONMENT, row, column);
    if (!ki_td_rgba8_is_valid(&image)) return false;
    /*
     * The source contact sheet carries a dark registration edge around most
     * 222px cells.  It is useful while reviewing the sheet but becomes a map
     * grid when the cells are tiled.
     */
    if (image.width > 4 && image.height > 4) {
        image.pixels += image.stride * 2u + 8u;
        image.width -= 4;
        image.height -= 4;
    }
    game_render_image(
        renderer, view, x, y, &image, width, height, alpha);
    return true;
}

static bool sprite_anchor(const ki_td_rgba8 *image, float *anchor_x,
                          float *anchor_y)
{
    uint64_t head_x_total = 0u;
    uint64_t head_pixels = 0u;
    int top;
    int bottom;
    int y;
    if (!ki_td_rgba8_is_valid(image) || !anchor_x || !anchor_y)
        return false;
    top = image->height;
    bottom = -1;
    for (y = 0; y < image->height; ++y) {
        const uint8_t *row =
            image->pixels + (size_t)y * image->stride;
        int x;
        for (x = 0; x < image->width; ++x) {
            if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
            if (y < top) top = y;
            if (y > bottom) bottom = y;
        }
    }
    if (bottom < top) return false;
    {
        int head_bottom = top + (bottom - top + 1) * 2 / 5;
        for (y = top; y <= head_bottom; ++y) {
            const uint8_t *row =
                image->pixels + (size_t)y * image->stride;
            int x;
            for (x = 0; x < image->width; ++x) {
                if (row[(size_t)x * 4u + 3u] < UINT8_C(8)) continue;
                head_x_total += (uint64_t)(unsigned int)x;
                ++head_pixels;
            }
        }
    }
    *anchor_x = head_pixels > 0u ?
        (float)((double)head_x_total / (double)head_pixels) :
        (float)image->width * 0.5f;
    *anchor_y = (float)bottom;
    return true;
}

static bool draw_foot_anchored(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const ki_td_rgba8 *image,
                               float foot_x, float foot_y,
                               int width, int height, float alpha)
{
    float anchor_x;
    float anchor_y;
    if (!sprite_anchor(image, &anchor_x, &anchor_y)) return false;
    game_render_image(
        renderer, view,
        foot_x - anchor_x * (float)width / (float)image->width,
        foot_y - anchor_y * (float)height / (float)image->height,
        image, width, height, alpha);
    return true;
}

static ki_td_rgba8 character_motion_cell(
    const game_graphics *graphics, int row, game_player_facing facing,
    bool moving, uint32_t walk_phase)
{
    static const int side_columns[] = {4, 5, 4, 5};
    int phase = (int)((walk_phase / 3u) % 4u);
    int column;
    bool mirrored = false;
    game_hero_motion_variant variant = GAME_HERO_MOTION_DOWN_A;
    if (facing == GAME_PLAYER_DOWN) {
        if (!moving || (phase & 1) == 0)
            column = 0;
        else
            return game_graphics_hero_motion_cell(
                graphics, row,
                phase == 1 ? GAME_HERO_MOTION_DOWN_A :
                             GAME_HERO_MOTION_DOWN_B);
    }
    else if (facing == GAME_PLAYER_UP) {
        column = 3;
        if (moving && (phase & 1) != 0)
            return game_graphics_hero_motion_cell(
                graphics, row, GAME_HERO_MOTION_UP_STEP);
    } else {
        column = moving ? side_columns[phase] : 4;
        mirrored = facing == GAME_PLAYER_LEFT;
    }
    if (mirrored) {
        variant = column == 4 ? GAME_HERO_MOTION_MIRRORED_SIDE :
                                GAME_HERO_MOTION_MIRRORED_WALK;
        return game_graphics_hero_motion_cell(graphics, row, variant);
    }
    return game_graphics_cell(graphics, GAME_GRAPHICS_CHARACTERS, row,
                              column);
}

static bool field_actor_moving(const game_state *game, int member)
{
    if (!game->motion_ready) return game->walk_ticks > 0u;
    const ki_td_motion *motion = &game->field_motion[member];
    return motion->elapsed < motion->duration || motion->previous_x != motion->x ||
           motion->previous_y != motion->y;
}

static ki_td_rgba8 player_motion_cell(const game_state *game,
                                      const game_graphics *graphics)
{
    if (game->standard_attack_ticks > 0 &&
        game->standard_attack_actor == PLEB_ROLE_KID)
        return game_graphics_cell(
            graphics, GAME_GRAPHICS_CHARACTERS, PLEB_ROLE_KID, 6);
    return character_motion_cell(
        graphics, PLEB_ROLE_KID, game->player_facing,
        field_actor_moving(game, PLEB_ROLE_KID), game->walk_phase);
}

static ki_td_rgba8 npc_motion_cell(
    const game_graphics *graphics, int row,
    game_player_facing facing)
{
    int column =
        facing == GAME_PLAYER_UP ? 1 :
        facing == GAME_PLAYER_LEFT ? 2 :
        facing == GAME_PLAYER_RIGHT ? 3 : 0;
    return game_graphics_cell(
        graphics, GAME_GRAPHICS_NPCS, row, column);
}

static int area_environment(int area)
{
    const pleb_area_def *definition = pleb_area(area);
    return definition ? (int)definition->environment : -1;
}

/*
 * A room's collision blocks are also its furniture plan, so the fixture a
 * block wears has to follow the plan's shape instead of a repeating
 * pattern.  Blocks on the outer boundary read as wall, blocks flanking a
 * staffed cell read as a service counter, blocks backed against the
 * boundary read as the glass cases that line a shop, and free-standing
 * blocks read as aisle shelving.  A surreal prop borrows the profile's
 * signature fixture so the room keeps one unmistakable landmark.
 */
typedef enum pleb_fixture_role {
    PLEB_FIXTURE_BOUNDARY = 0,
    PLEB_FIXTURE_SERVICE,
    PLEB_FIXTURE_BACKED,
    PLEB_FIXTURE_ISLAND,
    PLEB_FIXTURE_LANDMARK,
    PLEB_FIXTURE_ROLE_COUNT
} pleb_fixture_role;

static int environment_fixture_column(int environment, int role)
{
    static const int columns[PLEB_ENVIRONMENT_PROFILE_COUNT]
                            [PLEB_FIXTURE_ROLE_COUNT] = {
        {5, 5, 5, 5, 7},
        {5, 3, 1, 2, 1},
        {6, 5, 4, 2, 3},
        {5, 7, 4, 3, 7}
    };
    if (environment < 0 ||
        environment >= PLEB_ENVIRONMENT_PROFILE_COUNT ||
        role < 0 || role >= PLEB_FIXTURE_ROLE_COUNT)
        return 0;
    return columns[environment][role];
}

static int environment_column(int environment, char tile, int x, int y)
{
    static const int water_columns[4] = {3, 7, 3, 1};
    if (environment < 0 ||
        environment >= PLEB_ENVIRONMENT_PROFILE_COUNT)
        return 0;
    if (tile == '#')
        return environment_fixture_column(
            environment, PLEB_FIXTURE_BOUNDARY);
    if (tile == '~') return water_columns[environment];
    /*
     * D/N/P/O are semantic object markers.  Their object art is layered
     * separately; keeping the ground cell neutral prevents miniature doors,
     * roads, and props from being stamped underneath the real actor.
     */
    if (tile == 'D' || tile == 'N' || tile == 'P' || tile == 'O')
        return 0;
    if (environment == PLEB_ENVIRONMENT_NEIGHBORHOOD)
        return (x + y * 3) % 11 == 0 ? 1 : 0;
    if (environment == PLEB_ENVIRONMENT_UNCANNY)
        return (x * 5 + y) % 13 == 0 ? 2 : 0;
    return 0;
}

static int environment_door_column(int environment)
{
    static const int columns[PLEB_ENVIRONMENT_PROFILE_COUNT] = {
        6, 4, 4, 6
    };
    return environment >= 0 &&
           environment < PLEB_ENVIRONMENT_PROFILE_COUNT ?
        columns[environment] : 0;
}

static int positive_mod(int value, int modulus)
{
    int result;
    if (modulus <= 0) return 0;
    result = value % modulus;
    return result < 0 ? result + modulus : result;
}

static int world_fixture_column(
    const game_state *game, int environment, char tile, int x, int y)
{
    static const int offsets[4][2] = {
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}
    };
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    int step;
    if (tile != '#' || !area)
        return environment_column(environment, tile, x, y);
    if (x <= 0 || y <= 0 || x >= area->width - 1 || y >= area->height - 1)
        return environment_fixture_column(
            environment, PLEB_FIXTURE_BOUNDARY);
    for (step = 0; step < 4; ++step)
        if (game_world_tile(
                game, game->area, x + offsets[step][0],
                y + offsets[step][1]) == 'N')
            return environment_fixture_column(
                environment, PLEB_FIXTURE_SERVICE);
    if (x == 1 || y == 1 || x == area->width - 2 ||
        y == area->height - 2)
        return environment_fixture_column(
            environment, PLEB_FIXTURE_BACKED);
    return environment_fixture_column(environment, PLEB_FIXTURE_ISLAND);
}

static const environment_render_profile *environment_render_profile_for(
    const game_state *game)
{
    int environment = game ? area_environment(game->area) : -1;
    return environment >= PLEB_ENVIRONMENT_NEIGHBORHOOD &&
           environment < PLEB_ENVIRONMENT_PROFILE_COUNT ?
           &ENVIRONMENT_RENDER_PROFILES[environment] : NULL;
}

static void draw_environment_layers(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics)
{
    const environment_render_profile *profile =
        environment_render_profile_for(game);
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    int environment = game ? area_environment(game->area) : -1;
    ki_td_rgba8 backdrop =
        game_graphics_backdrop(graphics, environment);
    if (!profile || !area || environment < 0) return;
    if (ki_td_rgba8_is_valid(&backdrop) &&
        backdrop.height >= 100) {
        ki_td_rgba8 band = backdrop;
        uint32_t motion =
            game->reduced_motion ? UINT32_C(0) :
            game->tick / UINT32_C(4);
        int source_y = (int)(
            (motion +
             (uint32_t)(unsigned int)(environment * 19)) %
            UINT32_C(80));
        band.pixels += (size_t)source_y * band.stride;
        band.height = 96;
        game_render_image(
            renderer, view, MAP_X, MAP_Y, &band,
            (int)(area->width * (int)TILE_W),
            (int)(area->height * (int)TILE_H),
            game->high_contrast ?
                profile->backdrop_alpha * 0.45f :
                profile->backdrop_alpha);
    }
    game_render_rect(
        renderer, view, MAP_X, MAP_Y,
        (float)area->width * TILE_W,
        (float)area->height * TILE_H,
        profile->lighting,
        game->high_contrast ?
            profile->lighting_alpha * 0.35f :
            profile->lighting_alpha);
}

static void draw_environment_ambient(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    const environment_render_profile *profile =
        environment_render_profile_for(game);
    int environment = game ? area_environment(game->area) : -1;
    int pulse;
    int index;
    if (!profile || environment < 0) return;
    pulse = game->reduced_motion ?
        0 : (int)((game->tick / UINT32_C(9)) % UINT32_C(3));
    for (index = 0; index < 7; ++index) {
        int x = positive_mod(
            index * 43 + environment * 31, 272);
        int y = positive_mod(
            index * 29 + environment * 17, 108);
        float px = MAP_X + 4.0f + (float)x;
        float py = MAP_Y + 5.0f + (float)y;
        float alpha =
            ((index + pulse) % 3 == 0) ? 0.72f : 0.38f;
        if (environment == PLEB_ENVIRONMENT_MERCANTILE) {
            game_render_rect(
                renderer, view, px, py, 5.0f, 1.0f,
                profile->ambient, alpha);
        } else if (environment == PLEB_ENVIRONMENT_CIVIC) {
            ki_td_soft_line(
                renderer, view, px - 2.0f, py,
                px + 2.0f, py, 1.0f,
                profile->ambient, alpha);
            ki_td_soft_line(
                renderer, view, px, py - 2.0f,
                px, py + 2.0f, 1.0f,
                profile->ambient, alpha);
        } else {
            ki_td_soft_fill_circle(
                renderer, view, px, py,
                environment == PLEB_ENVIRONMENT_UNCANNY ?
                    1.4f : 1.0f,
                profile->ambient, alpha);
        }
    }
}

static void draw_environment_weather(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    const environment_render_profile *profile =
        environment_render_profile_for(game);
    int environment = game ? area_environment(game->area) : -1;
    int phase;
    int index;
    if (!profile || environment < 0) return;
    phase = game->reduced_motion ? 0 :
        (int)(game->tick /
              (uint32_t)(unsigned int)profile->cadence);
    for (index = 0; index < 14; ++index) {
        int seed_x = index * 37 + environment * 53;
        int seed_y = index * 23 + environment * 41;
        int x = positive_mod(
            seed_x + phase * profile->drift_x, 276);
        int y = positive_mod(
            seed_y + phase * profile->drift_y, 116);
        float px = MAP_X + 2.0f + (float)x;
        float py = MAP_Y + 2.0f + (float)y;
        if (environment == PLEB_ENVIRONMENT_NEIGHBORHOOD) {
            ki_td_soft_line(
                renderer, view, px, py,
                px + 2.5f, py + 1.5f, 1.0f,
                profile->weather, 0.48f);
        } else if (environment == PLEB_ENVIRONMENT_MERCANTILE) {
            game_render_rect(
                renderer, view, px, py, 3.0f, 1.0f,
                profile->weather, 0.42f);
        } else if (environment == PLEB_ENVIRONMENT_CIVIC) {
            ki_td_soft_line(
                renderer, view, px, py,
                px - 2.0f, py + 5.0f, 1.0f,
                profile->weather, 0.50f);
        } else {
            ki_td_soft_line(
                renderer, view, px, py,
                px + 1.5f, py - 5.0f, 1.0f,
                profile->weather, 0.58f);
            if ((index & 3) == 0)
                ki_td_soft_fill_circle(
                    renderer, view, px, py,
                    1.2f, profile->ambient, 0.42f);
        }
    }
}

static render_palette palette_for(const game_state *game)
{
    render_palette palette;
    if (game->high_contrast) {
        palette.background = GAME_HIGH_CONTRAST_BACKGROUND;
        palette.panel = UINT32_C(0x20242a);
        palette.ground = UINT32_C(0x58d68d);
        palette.wall = UINT32_C(0xff8c42);
        palette.hazard = UINT32_C(0x45aaf2);
        palette.accent = UINT32_C(0xffeb3b);
        palette.player = UINT32_C(0xff70c8);
        palette.enemy = UINT32_C(0xb69cff);
        palette.text = UINT32_C(0xffffff);
    } else {
        palette.background = GAME_PROFILE.background;
        palette.panel = GAME_PROFILE.panel;
        palette.ground = GAME_PROFILE.ground;
        palette.wall = GAME_PROFILE.wall;
        palette.hazard = GAME_PROFILE.hazard;
        palette.accent = GAME_PROFILE.accent;
        palette.player = GAME_PROFILE.player;
        palette.enemy = GAME_PROFILE.enemy;
        palette.text = GAME_PROFILE.text;
    }
    return palette;
}

static float text_pixel_scale(const ki_td_view *view)
{
    /* The original 320x240 menu coordinates used a half-size font in a
     * 2x window. Keep that relationship at every window size. */
    return view->scale * (view->logical_width == 320 ? 0.5f : 1.0f);
}

static void scaled_text(sr_canvas *canvas, int x, int y,
                        const char *text, uint32_t color, float scale)
{
    if (scale >= 1.0f && scale == floorf(scale)) {
        sr_text_shadow(canvas, (float)x, (float)y,
                       text, color, 1.0f, (int)scale);
        return;
    }
    /* Opaque integer rectangles: writing the packed pixel directly is
     * byte-identical to sr_fill_rect at alpha 1 and avoids per-pixel
     * coverage math for every lit font pixel. */
    const uint32_t packed = UINT32_C(0xff000000) | (color & UINT32_C(0x00ffffff));
    int row_top[SR_FONT_H];
    int row_bottom[SR_FONT_H];
    if (!canvas || !canvas->px || !text) return;
    for (int row = 0; row < SR_FONT_H; ++row) {
        int top = y + (int)floorf((float)row * scale);
        int bottom = y + (int)floorf((float)(row + 1) * scale);
        if (top == bottom) bottom = top + 1;
        if (top < canvas->clip_y0) top = canvas->clip_y0;
        if (bottom > canvas->clip_y1) bottom = canvas->clip_y1;
        row_top[row] = top;
        row_bottom[row] = bottom;
    }
    for (size_t letter = 0u; text[letter] != '\0'; ++letter) {
        const uint8_t *glyph = sr_font_glyph((unsigned char)text[letter]);
        int column_left[SR_FONT_W];
        int column_right[SR_FONT_W];
        for (int column = 0; column < SR_FONT_W; ++column) {
            int left = x + (int)floorf((float)((int)letter * SR_FONT_W + column) * scale);
            int right = x + (int)floorf((float)((int)letter * SR_FONT_W + column + 1) * scale);
            /* Coverage, not discarded source rows/columns: thin stems
             * must survive when a terminal is smaller than reference. */
            if (left == right) right = left + 1;
            if (left < canvas->clip_x0) left = canvas->clip_x0;
            if (right > canvas->clip_x1) right = canvas->clip_x1;
            column_left[column] = left;
            column_right[column] = right;
        }
        if (column_left[0] >= canvas->clip_x1) break;
        for (int row = 0; row < SR_FONT_H; ++row) {
            if (glyph[row] == 0u) continue;
            for (int py = row_top[row]; py < row_bottom[row]; ++py) {
                uint32_t *line = canvas->px + (size_t)py * (size_t)canvas->w;
                for (int column = 0; column < SR_FONT_W; ++column) {
                    if ((glyph[row] & (128u >> (unsigned)column)) == 0u) continue;
                    for (int px = column_left[column]; px < column_right[column]; ++px)
                        line[px] = packed;
                }
            }
        }
    }
}

static void text_at(sr_canvas *canvas, const ki_td_view *view,
                    float x, float y, const char *text,
                    uint32_t color, int scale)
{
    char visible[PLEB_LOCALIZATION_VISIBLE_BYTES];
    const char *resolved;
    bool complete;
    int screen_x;
    int screen_y;
    int requested_scale = scale < 1 ? 1 : scale;
    int actual_scale = requested_scale;
    float font_scale;
    if (!canvas || !view) return;
    font_scale = text_pixel_scale(view);
    resolved = pleb_localization_visible(
        text, visible, sizeof visible, &complete);
    if (!complete) resolved = text ? text : "";
    screen_x = ki_td_screen_x(view, x);
    screen_y = ki_td_screen_y(view, y);
    while (actual_scale > 1 &&
           (float)sr_text_width(resolved, actual_scale) * font_scale +
               (float)actual_scale > (float)(canvas->w - screen_x))
        actual_scale--;
    pleb_localization_audit_text_metrics(
        canvas->w, canvas->h, screen_x, screen_y, resolved, actual_scale,
        actual_scale < requested_scale, 8.0f * font_scale, 16.0f * font_scale);
    scaled_text(canvas, screen_x, screen_y, resolved, color,
                font_scale * (float)actual_scale);
}

static void text_at_visible(
    sr_canvas *canvas, const ki_td_view *view,
    float x, float y, const char *visible,
    uint32_t color, int scale)
{
    pleb_locale_mode prior_mode = pleb_localization_mode();
    pleb_localization_set_mode(PLEB_LOCALE_EN_US);
    text_at(canvas, view, x, y, visible, color, scale);
    pleb_localization_set_mode(prior_mode);
}

static bool wrapped_text_at(
    sr_canvas *canvas, const ki_td_view *view,
    float x, float y, float line_height,
    const char *source, size_t columns, size_t maximum_lines,
    uint32_t color)
{
    pleb_text_block block;
    char visible[PLEB_LOCALIZATION_VISIBLE_BYTES];
    bool complete = false;
    bool exact;
    bool truncated;
    size_t draw_lines;
    size_t line;
    if (!canvas || !view || columns == 0u ||
        maximum_lines == 0u)
        return false;
    {
        float advance = 8.0f * text_pixel_scale(view);
        float available = ((float)view->logical_width - x - 8.0f) * view->scale;
        size_t fitting = advance > 0.0f && available > advance ?
                         (size_t)(available / advance) : 1u;
        float minimum_line = 18.0f * text_pixel_scale(view) / view->scale;
        if (columns > fitting) columns = fitting;
        if (line_height < minimum_line) line_height = minimum_line;
    }
    (void)memset(&block, 0, sizeof block);
    exact = pleb_localization_wrap(
        source ? source : "", columns, &block);
    if (block.line_count == 0u) {
        const char *resolved = pleb_localization_visible(
            source ? source : "", visible, sizeof visible,
            &complete);
        size_t length = strlen(resolved);
        if (length > columns) length = columns;
        (void)memcpy(block.lines[0], resolved, length);
        block.lines[0][length] = '\0';
        block.line_count = 1u;
        exact = exact && complete;
    }
    truncated = !exact || block.line_count > maximum_lines;
    draw_lines = block.line_count < maximum_lines ?
        block.line_count : maximum_lines;
    if (truncated && draw_lines > 0u) {
        char *last = block.lines[draw_lines - 1u];
        size_t length = strlen(last);
        if (length + 3u <= columns) {
            (void)memcpy(last + length, "...", 4u);
        } else if (columns >= 3u) {
            (void)memcpy(last + columns - 3u, "...", 3u);
            last[columns] = '\0';
        }
    }
    for (line = 0u; line < draw_lines; ++line)
        text_at_visible(
            canvas, view, x, y + (float)line * line_height,
            block.lines[line], color, 1);
    return !truncated;
}

static kilix_ui_style game_ui_style(const render_palette *palette,
                                    uint32_t panel, uint32_t border)
{
    kilix_ui_style style;
    kilix_ui_style_init(&style);
    style.panel_color = panel;
    style.border_color = border;
    style.text_color = palette->text;
    style.muted_color = palette->wall;
    style.accent_color = palette->accent;
    style.meter_color = palette->player;
    style.panel_alpha = 0.98f;
    return style;
}

static void draw_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, int value, int maximum,
                     uint32_t color, uint32_t background)
{
    kilix_ui_style style;
    kilix_ui_style_init(&style);
    style.panel_color = background;
    style.border_color = background;
    style.meter_color = color;
    kilix_ui_draw_meter(renderer, view,
                        (ki_td_rect){(int)x, (int)y, (int)width, 5},
                        &style, (float)value, (float)maximum, NULL);
}

static void draw_rolling_bar(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, float x, float y,
                             float width, const pleb_party_member *member,
                             const render_palette *palette)
{
    float target_fill = width * (float)member->target_hp /
                        (float)member->max_hp;
    float current_fill = width * (float)member->hp / (float)member->max_hp;
    game_render_rect(renderer, view, x, y, width, 6.0f,
                         palette->background, 1.0f);
    game_render_rect(renderer, view, x + 1.0f, y + 1.0f,
                         target_fill > 2.0f ? target_fill - 2.0f : 0.0f,
                         4.0f, palette->hazard, 1.0f);
    game_render_rect(renderer, view, x + 1.0f, y + 2.0f,
                         current_fill > 2.0f ? current_fill - 2.0f : 0.0f,
                         2.0f, palette->player, 1.0f);
}

static int object_at(
    const game_state *game, int area, int x, int y)
{
    size_t index;
    if (!game) return -1;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index) {
        int object_x;
        int object_y;
        if (PLEB_OBJECTS[index].area == area &&
            pleb_object_position(
                &PLEB_OBJECTS[index], game->object_flags,
                &object_x, &object_y) &&
            object_x == x && object_y == y)
            return (int)index;
    }
    return -1;
}

static bool draw_world_object_asset(ki_td_soft_renderer *renderer,
                                    const ki_td_view *view,
                                    const game_state *game,
                                    const game_graphics *graphics,
                                    int object_index, float px, float py)
{
    const pleb_object_def *object = pleb_object(object_index);
    float alpha;
    (void)game;
    if (!object) return false;
    alpha = 1.0f;
    if (object->kind == PLEB_OBJECT_NPC) {
        if (strcmp(object->id, "beryl") == 0)
            return draw_atlas_cell(renderer, view, graphics,
                                   GAME_GRAPHICS_CHARACTERS, 3, 0,
                                   px + 1.0f, py - 5.0f, 11, 15, alpha);
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ITEMS_EFFECTS, 3, 0,
                               px + 2.0f, py, 10, 9, alpha);
    }
    if (object->kind == PLEB_OBJECT_DOOR)
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ENVIRONMENT,
                               area_environment(object->area),
                               environment_column(
                                   area_environment(object->area), 'D',
                                                  object->x, object->y),
                               px, py, (int)TILE_W - 1,
                               (int)TILE_H - 1, alpha);
    if (object->kind == PLEB_OBJECT_PHONE)
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ITEMS_EFFECTS, 3, 3,
                               px + 2.0f, py - 1.0f, 9, 11, alpha);
    if (object->kind == PLEB_OBJECT_SHOP)
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ITEMS_EFFECTS, 3, 2,
                               px + 1.0f, py - 2.0f, 12, 12, alpha);
    if (object->kind == PLEB_OBJECT_SERVICE)
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ITEMS_EFFECTS, 2, 7,
                               px + 1.0f, py - 2.0f, 12, 12, alpha);
    if (object->kind == PLEB_OBJECT_BOSS && object->encounter_group >= 0) {
        const pleb_group_def *group = pleb_group(object->encounter_group);
        if (group && group->enemy_count > 0)
            return draw_atlas_cell(renderer, view, graphics,
                                   GAME_GRAPHICS_ENEMIES,
                                   enemy_art_row(group->enemies[0]),
                                   0, px + 1.0f,
                                   py - 5.0f, 12, 15, alpha);
    }
    if (object->kind == PLEB_OBJECT_ENDING)
        return draw_atlas_cell(renderer, view, graphics,
                               GAME_GRAPHICS_ITEMS_EFFECTS, 3, 7,
                               px + 1.0f, py - 3.0f, 12, 13, alpha);
    return draw_atlas_cell(renderer, view, graphics,
                           GAME_GRAPHICS_ITEMS_EFFECTS, 3,
                           object->script == PLEB_SCRIPT_SURREAL ? 1 : 6,
                           px + 2.0f, py - 1.0f, 10, 11, alpha);
}

static void draw_tile(ki_td_soft_renderer *renderer, const ki_td_view *view,
                      const game_state *game, const game_graphics *graphics,
                      const render_palette *palette, char tile, int x, int y)
{
    float px = MAP_X + (float)x * TILE_W;
    float py = MAP_Y + (float)y * TILE_H;
    uint32_t base = palette->ground;
    bool terrain_drawn;
    int object;
    if (tile == '#' || tile == 'X') base = palette->wall;
    else if (tile == '=') base = palette->accent;
    else if (tile == '~') base = palette->hazard;
    else if (tile == '!') base = palette->hazard;
    else if (tile == '?') base = palette->panel;
    else if (tile == '+') base = palette->ground;
    else if ((x + y) % 3 == 0) base = UINT32_C(0x91bd61);
    game_render_rect(renderer, view, px, py, TILE_W - 1.0f,
                         TILE_H - 1.0f, base, 1.0f);
    terrain_drawn = draw_atlas_cell(
        renderer, view, graphics, GAME_GRAPHICS_ENVIRONMENT,
        area_environment(game->area),
        world_fixture_column(
            game, area_environment(game->area), tile, x, y), px, py,
        (int)TILE_W - 1, (int)TILE_H - 1,
        game->high_contrast ? 0.58f : 0.94f);
    if (tile == '#' || tile == 'X') {
        game_render_rect(renderer, view, px + 1.0f, py + 1.0f,
                             TILE_W - 3.0f, 2.0f,
                             palette->background,
                             terrain_drawn ? 0.42f : 0.32f);
        if (tile == 'X') {
            ki_td_soft_line(renderer, view, px + 2.0f, py + 2.0f,
                            px + 11.0f, py + 8.0f, 1.2f,
                            palette->accent, 1.0f);
            ki_td_soft_line(renderer, view, px + 11.0f, py + 2.0f,
                            px + 2.0f, py + 8.0f, 1.2f,
                            palette->accent, 1.0f);
        }
    } else if (tile == '=') {
        ki_td_soft_line(renderer, view, px + 1.0f, py + 3.0f,
                        px + 12.0f, py + 3.0f, 1.0f,
                        palette->text, 0.75f);
        ki_td_soft_line(renderer, view, px + 1.0f, py + 7.0f,
                        px + 12.0f, py + 7.0f, 1.0f,
                        palette->text, 0.75f);
    } else if (tile == '~') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 3.0f,
                        px + 7.0f, py + 3.0f, 1.0f,
                        palette->text, 0.65f);
        ki_td_soft_line(renderer, view, px + 6.0f, py + 6.0f,
                        px + 11.0f, py + 6.0f, 1.0f,
                        palette->text, 0.45f);
    } else if (tile == '!') {
        game_render_rect(renderer, view, px + 5.5f, py + 1.5f,
                             2.0f, 5.0f, palette->text, 0.92f);
        ki_td_soft_fill_circle(renderer, view, px + 6.5f, py + 8.0f,
                               1.2f, palette->text, 1.0f);
    } else if (tile == '?') {
        ki_td_soft_line(renderer, view, px + 4.0f, py + 2.0f,
                        px + 7.5f, py + 1.5f, 1.4f,
                        palette->accent, 1.0f);
        ki_td_soft_line(renderer, view, px + 7.5f, py + 1.5f,
                        px + 8.5f, py + 4.0f, 1.4f,
                        palette->accent, 1.0f);
        ki_td_soft_line(renderer, view, px + 8.5f, py + 4.0f,
                        px + 6.0f, py + 6.0f, 1.4f,
                        palette->accent, 1.0f);
        ki_td_soft_fill_circle(renderer, view, px + 6.0f, py + 8.5f,
                               1.1f, palette->accent, 1.0f);
    } else if (tile == '+') {
        game_render_rect(renderer, view, px + 5.5f, py + 1.5f,
                             2.0f, 8.0f, palette->text, 0.92f);
        game_render_rect(renderer, view, px + 2.5f, py + 4.5f,
                             8.0f, 2.0f, palette->text, 0.92f);
    }
    object = object_at(game, game->area, x, y);
    if (object >= 0 &&
        draw_world_object_asset(renderer, view, game, graphics,
                                object, px, py))
        return;
    if (tile == 'N') {
        bool done = object >= 0 && PLEB_OBJECTS[object].flag >= 0 &&
                    (game->object_flags &
                     (UINT64_C(1) <<
                      (unsigned int)PLEB_OBJECTS[object].flag)) != 0u;
        uint32_t color = done ? palette->panel : palette->accent;
        ki_td_soft_fill_circle(renderer, view, px + 6.5f, py + 3.0f,
                               2.3f, color, 1.0f);
        game_render_rect(renderer, view, px + 4.0f, py + 5.0f,
                             5.0f, 4.0f, color, 1.0f);
    } else if (tile == 'D') {
        game_render_rect(renderer, view, px + 3.0f, py + 1.0f,
                             7.0f, 8.0f, palette->background, 1.0f);
        ki_td_soft_fill_circle(renderer, view, px + 8.0f, py + 5.0f,
                               1.0f, palette->accent, 1.0f);
    } else if (tile == 'P') {
        game_render_rect(renderer, view, px + 3.0f, py + 1.0f,
                             7.0f, 8.0f, palette->accent, 1.0f);
        game_render_rect(renderer, view, px + 5.0f, py + 2.0f,
                             3.0f, 5.0f, palette->background, 1.0f);
    } else if (tile == 'O') {
        ki_td_soft_fill_circle(renderer, view, px + 6.5f, py + 4.5f,
                               3.0f, palette->accent, 1.0f);
        ki_td_soft_line(renderer, view, px + 2.0f, py + 4.5f,
                        px + 11.0f, py + 4.5f, 1.0f,
                        palette->text, 1.0f);
    }
}

static void draw_field_enemies(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const game_state *game,
                               const game_graphics *graphics,
                               const render_palette *palette,
                               bool debug_overlay)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    size_t index;
    if (game->mode == GAME_MODE_ENCOUNTER ||
        game->mode == GAME_MODE_ROLE)
        return;
    for (index = 0u;
         debug_overlay && index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        size_t candidate;
        const pleb_field_enemy_def *left = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *left_state =
            &game->field_enemies[index];
        if (left->area != game->area ||
            left_state->mode == PLEB_FIELD_DESPAWN)
            continue;
        for (candidate = index + 1u;
             candidate < PLEB_FIELD_ENEMY_COUNT; ++candidate) {
            const pleb_field_enemy_def *right =
                &PLEB_FIELD_ENEMIES[candidate];
            const pleb_field_enemy_state *right_state =
                &game->field_enemies[candidate];
            float left_x;
            float left_y;
            float right_x;
            float right_y;
            if (right->area != game->area ||
                right_state->mode == PLEB_FIELD_DESPAWN ||
                (!game_field_enemies_can_join(
                     game, (int)index, (int)candidate) &&
                 !game_field_enemies_can_join(
                     game, (int)candidate, (int)index)))
                continue;
            left_x = MAP_X + (float)left_state->x * TILE_W + 6.5f;
            left_y = MAP_Y + (float)left_state->y * TILE_H + 3.0f;
            right_x = MAP_X + (float)right_state->x * TILE_W + 6.5f;
            right_y = MAP_Y + (float)right_state->y * TILE_H + 3.0f;
            ki_td_soft_line(
                renderer, view, left_x, left_y, right_x, right_y,
                1.0f, palette->accent, 0.42f);
        }
    }
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *field = &game->field_enemies[index];
        const pleb_group_def *group;
        float px;
        float py;
        int enemy_kind;
        int pose;
        int facing_x = 0;
        int facing_y = 0;
        bool drawn;
        bool join_link = false;
        const char *marker = NULL;
        uint32_t marker_color = palette->accent;
        if (definition->area != game->area ||
            field->mode == PLEB_FIELD_DESPAWN)
            continue;
        group = pleb_group(
            pleb_field_enemy_group((int)index, game->story_stage));
        if (!group || group->enemy_count < 1) continue;
        if (debug_overlay) {
            size_t candidate;
            for (candidate = 0u;
                 candidate < PLEB_FIELD_ENEMY_COUNT; ++candidate)
                if (candidate != index &&
                    (game_field_enemies_can_join(
                         game, (int)index, (int)candidate) ||
                     game_field_enemies_can_join(
                         game, (int)candidate, (int)index))) {
                    join_link = true;
                    break;
                }
        }
        enemy_kind = group->enemies[0];
        px = MAP_X + (float)field->x * TILE_W;
        py = MAP_Y + (float)field->y * TILE_H;
        pose = field->mode == PLEB_FIELD_IDLE || game->reduced_motion ?
               0 : (int)((game->tick / UINT32_C(10) +
                           (uint32_t)index) % UINT32_C(2));
        ki_td_soft_fill_ellipse(renderer, view, px + 6.5f, py + 8.0f,
                                5.0f, 1.6f, UINT32_C(0x160c10), 0.46f);
        drawn = draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_ENEMIES,
            enemy_art_row(enemy_kind), pose,
            px + 1.0f, py - 5.0f, 12, 15,
            game->high_contrast ? 0.82f : 1.0f);
        if (!drawn) {
            ki_td_soft_fill_circle(renderer, view, px + 6.5f, py + 3.0f,
                                   4.5f, palette->enemy, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px + 5.0f, py + 2.0f,
                                   0.8f, palette->text, 1.0f);
            ki_td_soft_fill_circle(renderer, view, px + 8.0f, py + 2.0f,
                                   0.8f, palette->text, 1.0f);
        }
        if (debug_overlay) {
            if (field->facing == GAME_PLAYER_LEFT) facing_x = -1;
            else if (field->facing == GAME_PLAYER_RIGHT) facing_x = 1;
            else if (field->facing == GAME_PLAYER_UP) facing_y = -1;
            else if (field->facing == GAME_PLAYER_DOWN) facing_y = 1;
            ki_td_soft_line(
                renderer, view, px + 6.5f, py + 3.0f,
                px + 6.5f + (float)facing_x * 5.0f,
                py + 3.0f + (float)facing_y * 5.0f,
                1.2f, palette->accent, 0.92f);
            ki_td_soft_fill_circle(
                renderer, view,
                px + 6.5f + (float)facing_x * 5.0f,
                py + 3.0f + (float)facing_y * 5.0f,
                1.0f, palette->accent, 1.0f);
        }
        if (field->mode == PLEB_FIELD_NOTICE) marker = "!";
        else if (field->mode == PLEB_FIELD_CHASE) marker = "!!";
        else if (field->mode == PLEB_FIELD_FLEE) {
            marker = "?";
            marker_color = palette->hazard;
        } else if (debug_overlay &&
                   field->mode == PLEB_FIELD_RETURN) {
            marker = "R";
            marker_color = palette->text;
        } else if (debug_overlay &&
                   field->mode == PLEB_FIELD_PATROL) {
            marker = ".";
            marker_color = palette->ground;
        }
        if (marker)
            text_at(canvas, view, px + 4.0f, py - 9.0f,
                    marker, marker_color, 1);
        if (debug_overlay && join_link)
            text_at(canvas, view, px + 9.0f, py - 8.0f,
                    "+", palette->text, 1);
    }
}

static uint32_t follower_fallback_color(
    const render_palette *palette, int member)
{
    if (member == PLEB_ROLE_PAL) return palette->accent;
    if (member == PLEB_ROLE_ODDBALL) return palette->enemy;
    if (member == PLEB_ROLE_INVENTOR) return palette->wall;
    return palette->player;
}

static void world_party_foot(
    const kilix_world_grid *grid, const kilix_world_td_layout *layout,
    int x, int y, float *foot_x, float *foot_y)
{
    kilix_world_td_rect rect;
    if (grid && layout &&
        kilix_world_td_cell_rect(
            grid, layout, (kilix_world_cell){x, y}, 0.0f,
            &rect) == KILIX_WORLD_OK) {
        *foot_x = rect.x + rect.width * 0.5f;
        *foot_y = rect.y + rect.height * 0.5f + 8.0f;
        return;
    }
    *foot_x = MAP_X + (float)x * TILE_W + TILE_W * 0.5f;
    *foot_y = MAP_Y + (float)y * TILE_H + TILE_H * 0.5f + 8.0f;
}

static void draw_world_party_member(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, const kilix_world_grid *grid,
    const kilix_world_td_layout *layout, int member)
{
    const pleb_follower_state *follower = &game->followers[member];
    float foot_x;
    float foot_y;
    ki_td_rgba8 image =
        member == PLEB_ROLE_KID ?
        player_motion_cell(game, graphics) :
        character_motion_cell(
            graphics, member, follower->facing,
            field_actor_moving(game, member), game->walk_phase);
    world_party_foot(
        grid, layout, follower->x, follower->y, &foot_x, &foot_y);
    if (member == PLEB_ROLE_KID &&
        game->movement_mode == PLEB_MOVEMENT_PARCEL_SCOOTER) {
        ki_td_soft_fill_circle(
            renderer, view, foot_x - 5.0f, foot_y + 0.5f,
            2.0f, palette->background, 1.0f);
        ki_td_soft_fill_circle(
            renderer, view, foot_x + 5.0f, foot_y + 0.5f,
            2.0f, palette->background, 1.0f);
        ki_td_soft_line(
            renderer, view, foot_x - 5.0f, foot_y - 0.5f,
            foot_x + 4.0f, foot_y - 0.5f,
            2.0f, palette->accent, 1.0f);
        ki_td_soft_line(
            renderer, view, foot_x + 2.0f, foot_y - 0.5f,
            foot_x + 4.0f, foot_y - 7.0f,
            1.5f, palette->accent, 1.0f);
        ki_td_soft_line(
            renderer, view, foot_x + 2.0f, foot_y - 7.0f,
            foot_x + 6.0f, foot_y - 7.0f,
            1.5f, palette->text, 1.0f);
    }
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y, 6.0f, 2.0f,
        UINT32_C(0x160c10), 0.48f);
    if (!draw_foot_anchored(
            renderer, view, &image, foot_x, foot_y,
            20, 20, 1.0f)) {
        ki_td_soft_fill_circle(
            renderer, view, foot_x, foot_y - 8.0f, 4.0f,
            follower_fallback_color(palette, member), 1.0f);
        game_render_rect(
            renderer, view, foot_x - 2.0f, foot_y - 13.0f,
            4.0f, 2.0f, palette->text, 1.0f);
    }
}

static void draw_world_guest(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    const kilix_world_grid *grid, const kilix_world_td_layout *layout)
{
    const pleb_follower_state *follower =
        &game->followers[PLEB_GUEST_FOLLOWER_SLOT];
    float foot_x;
    float foot_y;
    world_party_foot(
        grid, layout, follower->x, follower->y, &foot_x, &foot_y);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y, 5.0f, 1.8f,
        UINT32_C(0x160c10), 0.42f);
    ki_td_soft_fill_circle(
        renderer, view, foot_x, foot_y - 6.0f, 3.5f,
        palette->text, 0.92f);
    ki_td_soft_fill_circle(
        renderer, view, foot_x, foot_y - 6.0f, 1.7f,
        palette->panel, 1.0f);
}

static void draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics,
                       const render_palette *palette,
                       bool debug_overlay)
{
    const pleb_area_def *area = pleb_area(game->area);
    ki_td_cell_bounds visible = {
        0, 0, 0, 0
    };
    kilix_world_grid grid;
    kilix_world_td_layout layout;
    bool have_layout;
    int member;
    int x;
    int y;
    if (!area) return;
    visible.column_count = area->width;
    visible.row_count = area->height;
    (void)ki_td_view_visible_cells(
        view, (ki_td_rect){0, 0, renderer->width, renderer->height},
        MAP_X, MAP_Y, (int)TILE_W, (int)TILE_H,
        area->width, area->height, 1, &visible);
    have_layout =
        kilix_world_grid_init(
            &grid, area->width, area->height, NULL,
            NULL, NULL, NULL) == KILIX_WORLD_OK &&
        kilix_world_td_layout_init(
            &layout, MAP_X, MAP_Y, TILE_W, TILE_H);
    for (y = visible.first_row;
         y < visible.first_row + visible.row_count; ++y)
        for (x = visible.first_column;
             x < visible.first_column + visible.column_count; ++x)
            draw_tile(renderer, view, game, graphics, palette,
                      game_world_tile(game, game->area, x, y), x, y);
    draw_environment_layers(renderer, view, game, graphics);
    draw_environment_ambient(renderer, view, game);
    draw_field_enemies(
        renderer, view, game, graphics, palette, debug_overlay);
    if (game->guest.active)
        draw_world_guest(
            renderer, view, game, palette,
            have_layout ? &grid : NULL, have_layout ? &layout : NULL);
    for (member = PLEB_PARTY_COUNT - 1;
         member >= PLEB_ROLE_KID; --member)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != 0u)
            draw_world_party_member(
                renderer, view, game, graphics, palette,
                have_layout ? &grid : NULL, have_layout ? &layout : NULL,
                member);
    draw_environment_weather(renderer, view, game);
}

static float clamp_field_camera(float value, float maximum)
{
    if (value < 0.0f) return 0.0f;
    if (value > maximum) return maximum;
    return value;
}

static void field_display_position(const game_state *game,
                                   float *x, float *y)
{
    float remaining;
    if (game && game->motion_ready) {
        game_field_actor_position(game, PLEB_ROLE_KID, x, y);
        return;
    }
    if (!game || !x || !y) return;
    *x = (float)game->player_x +
         (float)game->player_offset_x /
             (float)GAME_FIELD_TILE_PIXELS;
    *y = (float)game->player_y +
         (float)game->player_offset_y /
             (float)GAME_FIELD_TILE_PIXELS;
    if (game->walk_ticks == 0u || game->walk_ticks > UINT32_C(12))
        return;
    remaining = (float)game->walk_ticks / 12.0f;
    if (game->walk_dx_pixels == 0 && game->walk_dy_pixels == 0) {
        if (game->player_facing == GAME_PLAYER_LEFT)
            *x += remaining;
        else if (game->player_facing == GAME_PLAYER_RIGHT)
            *x -= remaining;
        else if (game->player_facing == GAME_PLAYER_UP)
            *y += remaining;
        else
            *y -= remaining;
    } else {
        *x -= (float)game->walk_dx_pixels /
              (float)GAME_FIELD_TILE_PIXELS * remaining;
        *y -= (float)game->walk_dy_pixels /
              (float)GAME_FIELD_TILE_PIXELS * remaining;
    }
}

/* A room smaller than the field view sits centred in a painted surround
 * instead of hugging the top-left with a bare band below it. */
static void center_small_field(float world_width, float world_height,
                               float *camera_x, float *camera_y)
{
    if (world_width > 0.0f && world_width < (float)GAME_FIELD_VIEW_WIDTH)
        *camera_x = floorf((world_width - (float)GAME_FIELD_VIEW_WIDTH) * 0.5f);
    if (world_height > 0.0f && world_height < (float)GAME_FIELD_VIEW_HEIGHT)
        *camera_y = floorf((world_height - (float)GAME_FIELD_VIEW_HEIGHT) * 0.5f);
}

static void field_camera_position(const game_state *game,
                                  float player_x, float player_y,
                                  float *camera_x, float *camera_y)
{
    const pleb_area_def *area = game ? pleb_area(game->area) : NULL;
    float world_width =
        (float)(area ? area->width : 0) * FIELD_TILE_SIZE;
    float world_height =
        (float)(area ? area->height : 0) * FIELD_TILE_SIZE;
    float maximum_x = world_width - (float)GAME_FIELD_VIEW_WIDTH;
    float maximum_y = world_height - (float)GAME_FIELD_VIEW_HEIGHT;
    float focus_x = (player_x + 0.5f) * FIELD_TILE_SIZE;
    float focus_y = (player_y + 0.78f) * FIELD_TILE_SIZE;
    if (!area || !camera_x || !camera_y) return;
    if (maximum_x < 0.0f) maximum_x = 0.0f;
    if (maximum_y < 0.0f) maximum_y = 0.0f;
    if (game && game->field_camera_ready &&
        game->field_camera_area == game->area) {
        *camera_x = clamp_field_camera(
            (float)(game->motion_ready ?
                game->camera_previous_x * (1.0 - game->render_alpha) +
                game->field_camera_x * game->render_alpha : game->field_camera_x), maximum_x);
        *camera_y = clamp_field_camera(
            (float)(game->motion_ready ?
                game->camera_previous_y * (1.0 - game->render_alpha) +
                game->field_camera_y * game->render_alpha : game->field_camera_y), maximum_y);
        center_small_field(world_width, world_height, camera_x, camera_y);
        return;
    }
    *camera_x = clamp_field_camera(
        focus_x - (float)GAME_FIELD_VIEW_WIDTH * 0.5f, maximum_x);
    *camera_y = clamp_field_camera(
        focus_y - (float)GAME_FIELD_VIEW_HEIGHT * 0.5f, maximum_y);
    center_small_field(world_width, world_height, camera_x, camera_y);
}

/* Walkable hazards keep a readable marker over a composed plate: a soft
 * coloured pool that breathes slowly, with the original glyph on top. */
static void draw_field_hazard_marker(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    char tile, int x, int y)
{
    float px = (float)x * FIELD_TILE_SIZE;
    float py = (float)y * FIELD_TILE_SIZE;
    float pulse = game->reduced_motion ? 0.0f :
        0.5f + 0.5f * sinf((float)(game->tick % 120u) * 0.0523599f);
    uint32_t pool = tile == '!' ? UINT32_C(0x7fc8f0) :
                    tile == '?' ? UINT32_C(0xe08ad0) : UINT32_C(0x8fd88a);
    ki_td_soft_fill_circle(
        renderer, view, px + 24.0f, py + 26.0f, 21.0f + 2.0f * pulse,
        pool, 0.20f + 0.08f * pulse);
    ki_td_soft_fill_circle(
        renderer, view, px + 24.0f, py + 26.0f, 13.0f, pool, 0.22f);
    if (tile == '!') {
        game_render_rect(
            renderer, view, px + 22.0f, py + 12.0f,
            4.0f, 18.0f, palette->text, 0.90f);
        ki_td_soft_fill_circle(
            renderer, view, px + 24.0f, py + 35.0f,
            2.5f, palette->text, 0.95f);
    } else if (tile == '?') {
        ki_td_soft_fill_circle(
            renderer, view, px + 24.0f, py + 24.0f,
            9.0f, palette->accent, 0.40f);
    } else if (tile == '+') {
        game_render_rect(
            renderer, view, px + 21.0f, py + 12.0f,
            6.0f, 24.0f, palette->text, 0.80f);
        game_render_rect(
            renderer, view, px + 12.0f, py + 21.0f,
            24.0f, 6.0f, palette->text, 0.80f);
    }
}

static void draw_large_field_tile(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, char tile, int x, int y)
{
    float px = (float)x * FIELD_TILE_SIZE;
    float py = (float)y * FIELD_TILE_SIZE;
    uint32_t fallback = palette->ground;
    bool drawn;
    if (tile == '#' || tile == 'X') fallback = palette->wall;
    else if (tile == '~' || tile == '!') fallback = palette->hazard;
    else if (tile == '?' || tile == '+') fallback = palette->panel;
    game_render_rect(
        renderer, view, px, py,
        FIELD_TILE_SIZE, FIELD_TILE_SIZE, fallback, 1.0f);
    drawn = draw_environment_cell_seamless(
        renderer, view, graphics,
        area_environment(game->area),
        world_fixture_column(
            game, area_environment(game->area), tile, x, y),
        px, py, (int)FIELD_TILE_SIZE, (int)FIELD_TILE_SIZE,
        game->high_contrast ? 0.78f : 1.0f);
    if (!drawn && ((x + y) & 1) != 0)
        game_render_rect(
            renderer, view, px, py,
            FIELD_TILE_SIZE, FIELD_TILE_SIZE,
            palette->background, 0.08f);
    if (tile == 'X') {
        ki_td_soft_line(
            renderer, view, px + 9.0f, py + 9.0f,
            px + 39.0f, py + 39.0f, 2.0f,
            palette->accent, 0.92f);
        ki_td_soft_line(
            renderer, view, px + 39.0f, py + 9.0f,
            px + 9.0f, py + 39.0f, 2.0f,
            palette->accent, 0.92f);
    } else if (tile == '!') {
        game_render_rect(
            renderer, view, px + 22.0f, py + 12.0f,
            4.0f, 18.0f, palette->text, 0.90f);
        ki_td_soft_fill_circle(
            renderer, view, px + 24.0f, py + 35.0f,
            2.5f, palette->text, 0.95f);
    } else if (tile == '?') {
        ki_td_soft_fill_circle(
            renderer, view, px + 24.0f, py + 24.0f,
            12.0f, palette->accent, 0.32f);
    } else if (tile == '+') {
        game_render_rect(
            renderer, view, px + 21.0f, py + 12.0f,
            6.0f, 24.0f, palette->text, 0.72f);
        game_render_rect(
            renderer, view, px + 12.0f, py + 21.0f,
            24.0f, 6.0f, palette->text, 0.72f);
    }
}

static bool draw_foot_anchored_door(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_graphics *graphics, int door, float foot_x, float foot_y,
    float alpha)
{
    ki_td_rgba8 cell = game_graphics_cell(
        graphics, GAME_GRAPHICS_WORLD_DOORS, door / 4, door % 4);
    const float size = FIELD_TILE_SIZE * 2.0f;
    if (!ki_td_rgba8_is_valid(&cell)) return false;
    game_render_image(renderer, view, foot_x - size * 0.5f,
                      foot_y - size, &cell, (int)size, (int)size, alpha);
    return true;
}

static void draw_large_field_structure(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    char tile, int x, int y)
{
    int environment;
    float foot_x;
    float foot_y;
    environment = area_environment(game->area);
    foot_x = ((float)x + 0.5f) * FIELD_TILE_SIZE;
    foot_y = ((float)y + 1.0f) * FIELD_TILE_SIZE;
    if (tile == 'D') {
        int door = pleb_area_art_door_cell(game, x, y);
        if (door >= 0 && draw_foot_anchored_door(
                renderer, view, graphics, door, foot_x, foot_y,
                game->high_contrast ? 0.86f : 1.0f))
            return;
        (void)draw_environment_cell_seamless(
            renderer, view, graphics, environment,
            environment_door_column(environment),
            foot_x - FIELD_TILE_SIZE,
            foot_y - FIELD_TILE_SIZE * 2.0f,
            (int)(FIELD_TILE_SIZE * 2.0f),
            (int)(FIELD_TILE_SIZE * 2.0f),
            game->high_contrast ? 0.82f : 1.0f);
    } else if (
        tile == '#' &&
        environment == PLEB_ENVIRONMENT_NEIGHBORHOOD &&
        (y == 0 ||
         (pleb_area(game->area) &&
          y == pleb_area(game->area)->height - 1)) &&
        positive_mod(x + y * 2, 4) == 0) {
        float tree_size = FIELD_TILE_SIZE * 2.5f;
        (void)draw_environment_cell_seamless(
            renderer, view, graphics, environment, 7,
            foot_x - tree_size * 0.5f,
            foot_y - tree_size,
            (int)tree_size, (int)tree_size,
            game->high_contrast ? 0.78f : 1.0f);
    }
}

/* High contrast knocks the authored world plate back and gives every actor
 * a solid contact ring instead.  The ring colour ranks the foreground -
 * danger, interaction, the player and the rest of the party - so the
 * hierarchy survives on a screen whose background is a baked painting. */
static void draw_field_contrast_ring(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    float foot_x, float foot_y, float radius, uint32_t color)
{
    if (!renderer || !view || !game || !palette ||
        !game->high_contrast)
        return;
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        radius + 4.0f, radius * 0.30f + 4.0f, color, 0.94f);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        radius, radius * 0.30f, palette->background, 0.86f);
}

/*
 * A staffed counter is one composition rather than two sprites: the
 * attendant is drawn first and the counter is drawn over their feet, so the
 * fixture reads as somebody standing behind it instead of beside it.  The
 * hanging board above repeats the interaction in service language, which is
 * what a player scanning a shop reads before any prompt appears.
 */
static bool draw_interior_counter(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    int attendant_row, float foot_x, float foot_y, float alpha)
{
    int environment = area_environment(game->area);
    ki_td_rgba8 attendant = npc_motion_cell(
        graphics, attendant_row, GAME_PLAYER_DOWN);
    (void)draw_foot_anchored(
        renderer, view, &attendant, foot_x, foot_y - 14.0f,
        FIELD_COMPANION_SIZE, FIELD_COMPANION_SIZE, alpha);
    return draw_environment_cell_seamless(
        renderer, view, graphics, environment,
        environment_fixture_column(environment, PLEB_FIXTURE_SERVICE),
        foot_x - FIELD_TILE_SIZE * 0.62f,
        foot_y - FIELD_TILE_SIZE * 0.96f,
        (int)(FIELD_TILE_SIZE * 1.24f), (int)FIELD_TILE_SIZE, alpha);
}

static const char *field_interaction_verb(pleb_object_kind kind);

static void draw_interior_service_sign(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    const char *label, float foot_x, float foot_y)
{
    kilix_ui_style style = game_ui_style(
        palette, palette->panel, palette->accent);
    float width =
        (float)(sr_text_width(label, 1) + 2) *
            text_pixel_scale(view) / view->scale +
        16.0f;
    float x = foot_x - width * 0.5f;
    float y = foot_y - FIELD_TILE_SIZE * 2.05f;
    style.panel_alpha = game->high_contrast ? 0.98f : 0.92f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){(int)x, (int)y, (int)width, 18},
        &style, NULL);
    text_at(
        ki_td_soft_canvas(renderer), view,
        x + 8.0f, y + 5.0f, label, palette->text, 1);
}

static void draw_large_field_object_contact(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    int object_index, int object_x, int object_y, bool world_plate)
{
    const pleb_object_def *object = pleb_object(object_index);
    float foot_x;
    float foot_y;
    if (!object || object->kind == PLEB_OBJECT_DOOR ||
        (world_plate && object->kind != PLEB_OBJECT_NPC &&
         object->kind != PLEB_OBJECT_PHONE))
        return;
    foot_x = ((float)object_x + 0.5f) * FIELD_TILE_SIZE;
    foot_y = ((float)object_y + 0.86f) * FIELD_TILE_SIZE;
    draw_field_contrast_ring(
        renderer, view, game, palette, foot_x, foot_y,
        20.0f, palette->accent);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        21.0f, 6.0f, UINT32_C(0x160c10), 0.38f);
}

static bool draw_large_field_object(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, int object_index,
    int object_x, int object_y, bool world_plate)
{
    const pleb_object_def *object = pleb_object(object_index);
    const pleb_area_def *area = pleb_area(game->area);
    bool interior = area && area->kind == PLEB_AREA_INTERIOR;
    float foot_x =
        ((float)object_x + 0.5f) * FIELD_TILE_SIZE;
    float foot_y =
        ((float)object_y + 0.86f) * FIELD_TILE_SIZE;
    float alpha;
    int actor;
    if (!object) return false;
    /* Quest flags control dialogue and rewards, not a resident's opacity. */
    alpha = 1.0f;
    if (object->kind == PLEB_OBJECT_DOOR)
        return true;
    /*
     * An authored world plate already paints this area's scenery, including
     * the fixtures and quiet inspection points the map marks.  Layer only
     * people and callable hardware on top; stamping a generic status icon
     * over a painted mailbox would replace the landmark with an icon.
     */
    if (world_plate && object->kind != PLEB_OBJECT_NPC &&
        object->kind != PLEB_OBJECT_PHONE)
        return true;
    if (object->kind == PLEB_OBJECT_NPC) {
        actor =
            object->join_actor >= 0 &&
            object->join_actor < PLEB_PARTY_COUNT ?
            object->join_actor : -1;
        if (actor < 0) {
            /*
             * Ordinary residents use the dedicated neighbour atlas rather
             * than party art.  Both rows and all four poses are addressed
             * from the authored cell so a street of people reads as a
             * street instead of a row of identical front-facing clones.
             */
            ki_td_rgba8 neighbor = npc_motion_cell(
                graphics, positive_mod(object_x + object_y, 2),
                (game_player_facing)positive_mod(
                    object_x * 3 + object_y * 2, 4));
            if (draw_foot_anchored(
                    renderer, view, &neighbor, foot_x, foot_y,
                    FIELD_COMPANION_SIZE, FIELD_COMPANION_SIZE, alpha))
                return true;
            actor = object_index % PLEB_PARTY_COUNT;
        }
        {
            ki_td_rgba8 image = character_motion_cell(
                graphics, actor, GAME_PLAYER_DOWN, false, 0u);
            if (draw_foot_anchored(
                    renderer, view, &image, foot_x, foot_y,
                    FIELD_COMPANION_SIZE, FIELD_COMPANION_SIZE, alpha))
                return true;
        }
    } else if (object->kind == PLEB_OBJECT_PHONE) {
        if (draw_atlas_cell(
                renderer, view, graphics,
                GAME_GRAPHICS_ITEMS_EFFECTS, 3, 3,
                foot_x - 18.0f, foot_y - 48.0f, 36, 48, alpha))
            return true;
    } else if (object->kind == PLEB_OBJECT_SHOP) {
        if (interior &&
            draw_interior_counter(
                renderer, view, game, graphics, 1,
                foot_x, foot_y, alpha)) {
            draw_interior_service_sign(
                renderer, view, game, palette,
                field_interaction_verb(object->kind), foot_x, foot_y);
            return true;
        }
        if (draw_atlas_cell(
                renderer, view, graphics,
                GAME_GRAPHICS_ITEMS_EFFECTS, 3, 2,
                foot_x - 34.0f, foot_y - 72.0f, 68, 72, alpha))
            return true;
    } else if (object->kind == PLEB_OBJECT_SERVICE) {
        if (interior &&
            draw_interior_counter(
                renderer, view, game, graphics, 0,
                foot_x, foot_y, alpha)) {
            draw_interior_service_sign(
                renderer, view, game, palette,
                field_interaction_verb(object->kind), foot_x, foot_y);
            return true;
        }
        if (draw_atlas_cell(
                renderer, view, graphics,
                GAME_GRAPHICS_ITEMS_EFFECTS, 2, 7,
                foot_x - 34.0f, foot_y - 72.0f, 68, 72, alpha))
            return true;
    } else if (interior && object->kind == PLEB_OBJECT_PROP &&
               object->script == PLEB_SCRIPT_SURREAL) {
        int environment = area_environment(game->area);
        if (draw_environment_cell_seamless(
                renderer, view, graphics, environment,
                environment_fixture_column(
                    environment, PLEB_FIXTURE_LANDMARK),
                foot_x - FIELD_TILE_SIZE * 0.68f,
                foot_y - FIELD_TILE_SIZE * 1.36f,
                (int)(FIELD_TILE_SIZE * 1.36f),
                (int)(FIELD_TILE_SIZE * 1.36f), alpha))
            return true;
    } else if (object->kind == PLEB_OBJECT_BOSS &&
               object->encounter_group >= 0) {
        const pleb_group_def *group =
            pleb_group(object->encounter_group);
        if (group && group->enemy_count > 0) {
            ki_td_rgba8 image = game_graphics_cell(
                graphics, GAME_GRAPHICS_ENEMIES,
                enemy_art_row(group->enemies[0]), 0);
            if (draw_foot_anchored(
                    renderer, view, &image, foot_x, foot_y,
                    FIELD_ENEMY_SIZE, FIELD_ENEMY_SIZE, alpha))
                return true;
        }
    } else {
        int column =
            object->kind == PLEB_OBJECT_ENDING ? 7 :
            object->script == PLEB_SCRIPT_SURREAL ? 1 : 6;
        if (draw_atlas_cell(
                renderer, view, graphics,
                GAME_GRAPHICS_ITEMS_EFFECTS, 3, column,
                foot_x - 30.0f, foot_y - 68.0f, 60, 68, alpha))
            return true;
    }
    ki_td_soft_fill_circle(
        renderer, view, foot_x, foot_y - 34.0f,
        22.0f, palette->accent, alpha);
    return true;
}

/* Field enemies announce their alert state with a shaped badge instead of
 * a text glyph. The chevron count and direction carry the meaning, so the
 * tell survives greyscale, high contrast and reduced motion; the bob is
 * an extra cue only, never the only one. */
static void draw_field_alert_badge(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    float center_x, float center_y, int chevrons, bool inverted)
{
    uint32_t mark = inverted ? palette->hazard : palette->accent;
    uint32_t rim = game->high_contrast ? palette->text : mark;
    float top;
    int step;
    if (!game->reduced_motion && chevrons > 1)
        center_y -=
            (float)((game->tick / UINT32_C(6)) % UINT32_C(2)) * 2.0f;
    ki_td_soft_fill_circle(
        renderer, view, center_x, center_y, 13.0f, rim, 0.96f);
    ki_td_soft_fill_circle(
        renderer, view, center_x, center_y, 10.0f,
        palette->background, game->high_contrast ? 0.98f : 0.88f);
    top = center_y + (float)(chevrons - 1) * 2.75f;
    for (step = 0; step < chevrons; ++step) {
        float y = top - (float)step * 5.5f;
        float tip = inverted ? y + 3.0f : y - 3.0f;
        float wing = inverted ? y - 3.0f : y + 3.0f;
        ki_td_soft_line(
            renderer, view, center_x - 6.0f, wing,
            center_x, tip, 3.0f, mark, 1.0f);
        ki_td_soft_line(
            renderer, view, center_x, tip,
            center_x + 6.0f, wing, 3.0f, mark, 1.0f);
    }
}

static void large_enemy_foot(const game_state *game, size_t index,
                              float *foot_x, float *foot_y)
{
    float x = (float)game->field_enemies[index].x;
    float y = (float)game->field_enemies[index].y;
    if (game->motion_ready && game->motion_area == game->area)
        ki_td_motion_sample(&game->enemy_motion[index], game->render_alpha, &x, &y);
    *foot_x = (x + 0.5f) * FIELD_TILE_SIZE;
    *foot_y = (y + 0.86f) * FIELD_TILE_SIZE;
}

static void draw_large_field_enemy_contact(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette, size_t index)
{
    float foot_x;
    float foot_y;
    if (index >= PLEB_FIELD_ENEMY_COUNT) return;
    large_enemy_foot(game, index, &foot_x, &foot_y);
    draw_field_contrast_ring(
        renderer, view, game, palette, foot_x, foot_y,
        23.0f, palette->enemy);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        22.0f, 6.0f, UINT32_C(0x160c10), 0.44f);
}

static void draw_large_field_enemy(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, size_t index,
    bool debug_overlay)
{
    const pleb_field_enemy_def *definition = &PLEB_FIELD_ENEMIES[index];
    const pleb_field_enemy_state *field = &game->field_enemies[index];
    const pleb_group_def *group = pleb_group(
        pleb_field_enemy_group((int)index, game->story_stage));
    float foot_x, foot_y;
    large_enemy_foot(game, index, &foot_x, &foot_y);
    int column;
    const char *marker = NULL;
    uint32_t marker_color = palette->accent;
    bool drawn = false;
    (void)definition;
    if (!group || group->enemy_count < 1) return;
    column =
        field->mode == PLEB_FIELD_CHASE ||
        field->mode == PLEB_FIELD_NOTICE ? 1 : 0;
    {
        ki_td_rgba8 image = game_graphics_cell(
            graphics, GAME_GRAPHICS_ENEMIES,
            enemy_art_row(group->enemies[0]), column);
        /* The threat never fades below the props around it: high contrast
         * ranks danger above decoration, it does not invert them. */
        drawn = draw_foot_anchored(
            renderer, view, &image, foot_x, foot_y,
            FIELD_ENEMY_SIZE, FIELD_ENEMY_SIZE, 1.0f);
    }
    if (!drawn)
        ki_td_soft_fill_circle(
            renderer, view, foot_x, foot_y - 35.0f,
            24.0f, palette->enemy, 1.0f);
    if (!debug_overlay) {
        if (field->mode == PLEB_FIELD_NOTICE)
            draw_field_alert_badge(
                renderer, view, game, palette,
                foot_x, foot_y - 96.0f, 1, false);
        else if (field->mode == PLEB_FIELD_CHASE)
            draw_field_alert_badge(
                renderer, view, game, palette,
                foot_x, foot_y - 96.0f, 2, false);
        else if (field->mode == PLEB_FIELD_FLEE)
            draw_field_alert_badge(
                renderer, view, game, palette,
                foot_x, foot_y - 96.0f, 1, true);
    }
    if (field->mode == PLEB_FIELD_NOTICE) marker = "!";
    else if (field->mode == PLEB_FIELD_CHASE) marker = "!!";
    else if (field->mode == PLEB_FIELD_FLEE) {
        marker = "?";
        marker_color = palette->hazard;
    } else if (field->mode == PLEB_FIELD_RETURN) {
        marker = "RETURN";
        marker_color = palette->text;
    } else if (field->mode == PLEB_FIELD_PATROL) {
        marker = "PATROL";
        marker_color = palette->ground;
    }
    if (marker && debug_overlay)
        text_at(
            ki_td_soft_canvas(renderer), view,
            foot_x - 10.0f, foot_y - 90.0f,
            marker, marker_color, 1);
    if (debug_overlay) {
        int dx = 0;
        int dy = 0;
        if (field->facing == GAME_PLAYER_LEFT) dx = -1;
        else if (field->facing == GAME_PLAYER_RIGHT) dx = 1;
        else if (field->facing == GAME_PLAYER_UP) dy = -1;
        else if (field->facing == GAME_PLAYER_DOWN) dy = 1;
        ki_td_soft_line(
            renderer, view, foot_x, foot_y - 36.0f,
            foot_x + (float)dx * 38.0f,
            foot_y - 36.0f + (float)dy * 38.0f,
            3.0f, palette->accent, 0.88f);
    }
}

static void large_party_foot(
    const game_state *game, int member, float cell_x, float cell_y,
    float *foot_x, float *foot_y)
{
    const pleb_follower_state *follower = &game->followers[member];
    if (game->motion_ready)
        game_field_actor_position(game, member, &cell_x, &cell_y);
    *foot_x = (cell_x + 0.5f) * FIELD_TILE_SIZE;
    *foot_y = (cell_y + 0.86f) * FIELD_TILE_SIZE;
    if (!game->motion_ready && member != PLEB_ROLE_KID &&
        follower->x == game->player_x &&
        follower->y == game->player_y) {
        static const float landing_offset_x[PLEB_PARTY_COUNT] = {
            0.0f, -48.0f, 48.0f, 0.0f
        };
        static const float landing_offset_y[PLEB_PARTY_COUNT] = {
            0.0f, -7.0f, -7.0f, -48.0f
        };
        *foot_x += landing_offset_x[member];
        *foot_y += landing_offset_y[member];
    }
}

static void draw_large_party_contact(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette, int member,
    float cell_x, float cell_y)
{
    float foot_x;
    float foot_y;
    large_party_foot(
        game, member, cell_x, cell_y, &foot_x, &foot_y);
    draw_field_contrast_ring(
        renderer, view, game, palette, foot_x, foot_y,
        25.0f,
        member == PLEB_ROLE_KID ? palette->player : palette->text);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        24.0f, 7.0f, UINT32_C(0x160c10), 0.46f);
}

static void draw_large_party_member(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, int member,
    float cell_x, float cell_y, int size)
{
    const pleb_follower_state *follower = &game->followers[member];
    float foot_x;
    float foot_y;
    game_player_facing facing = follower->facing;
    bool moving = game->walk_ticks > 0u;
    if (game->motion_ready) {
        const ki_td_motion *motion = &game->field_motion[member];
        float dx = motion->target_x - motion->start_x;
        float dy = motion->target_y - motion->start_y;
        moving = motion->elapsed < motion->duration ||
                 motion->previous_x != motion->x || motion->previous_y != motion->y;
        if (moving) {
            if (fabsf(dx) > fabsf(dy)) facing = dx < 0 ? GAME_PLAYER_LEFT : GAME_PLAYER_RIGHT;
            else if (dy != 0) facing = dy < 0 ? GAME_PLAYER_UP : GAME_PLAYER_DOWN;
        }
    }
    ki_td_rgba8 image =
        member == PLEB_ROLE_KID ?
        player_motion_cell(game, graphics) :
        character_motion_cell(
            graphics, member, facing, moving, game->walk_phase + (uint32_t)member * 3u);
    large_party_foot(
        game, member, cell_x, cell_y, &foot_x, &foot_y);
    if (member == PLEB_ROLE_KID &&
        game->movement_mode == PLEB_MOVEMENT_PARCEL_SCOOTER) {
        ki_td_soft_fill_circle(
            renderer, view, foot_x - 24.0f, foot_y + 2.0f,
            8.0f, palette->background, 1.0f);
        ki_td_soft_fill_circle(
            renderer, view, foot_x + 24.0f, foot_y + 2.0f,
            8.0f, palette->background, 1.0f);
        ki_td_soft_line(
            renderer, view, foot_x - 24.0f, foot_y,
            foot_x + 20.0f, foot_y, 6.0f,
            palette->accent, 1.0f);
    }
    if (!draw_foot_anchored(
            renderer, view, &image, foot_x, foot_y,
            size, size,
            1.0f))
        ki_td_soft_fill_circle(
            renderer, view, foot_x, foot_y - 38.0f,
            22.0f, follower_fallback_color(palette, member), 1.0f);
}

static void draw_large_guest_contact(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette)
{
    float x, y;
    game_field_actor_position(game, PLEB_GUEST_FOLLOWER_SLOT, &x, &y);
    float foot_x = (x + 0.5f) * FIELD_TILE_SIZE;
    float foot_y = (y + 0.84f) * FIELD_TILE_SIZE;
    draw_field_contrast_ring(
        renderer, view, game, palette, foot_x, foot_y,
        19.0f, palette->text);
    ki_td_soft_fill_ellipse(
        renderer, view, foot_x, foot_y,
        18.0f, 5.0f, UINT32_C(0x160c10), 0.40f);
}

static void draw_large_guest(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette)
{
    const pleb_follower_state *guest =
        &game->followers[PLEB_GUEST_FOLLOWER_SLOT];
    float x, y;
    game_field_actor_position(game, PLEB_GUEST_FOLLOWER_SLOT, &x, &y);
    float foot_x = (x + 0.5f) * FIELD_TILE_SIZE;
    float foot_y = (y + 0.84f) * FIELD_TILE_SIZE;
    ki_td_rgba8 volunteer = npc_motion_cell(
        graphics, 1, guest->facing);
    if (!draw_foot_anchored(
            renderer, view, &volunteer, foot_x, foot_y,
            FIELD_COMPANION_SIZE, FIELD_COMPANION_SIZE, 1.0f)) {
        ki_td_soft_fill_circle(
            renderer, view, foot_x, foot_y - 27.0f,
            18.0f, palette->text, 0.94f);
        ki_td_soft_fill_circle(
            renderer, view, foot_x, foot_y - 27.0f,
            9.0f, palette->panel, 1.0f);
    }
}

static void draw_large_field_join_links(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    bool debug_overlay)
{
    size_t index;
    if (!debug_overlay) return;
    for (index = 0u; index < PLEB_FIELD_ENEMY_COUNT; ++index) {
        size_t candidate;
        const pleb_field_enemy_def *left = &PLEB_FIELD_ENEMIES[index];
        const pleb_field_enemy_state *left_state =
            &game->field_enemies[index];
        if (left->area != game->area ||
            left_state->mode == PLEB_FIELD_DESPAWN)
            continue;
        for (candidate = index + 1u;
             candidate < PLEB_FIELD_ENEMY_COUNT; ++candidate) {
            const pleb_field_enemy_def *right =
                &PLEB_FIELD_ENEMIES[candidate];
            const pleb_field_enemy_state *right_state =
                &game->field_enemies[candidate];
            if (right->area != game->area ||
                right_state->mode == PLEB_FIELD_DESPAWN ||
                (!game_field_enemies_can_join(
                     game, (int)index, (int)candidate) &&
                 !game_field_enemies_can_join(
                     game, (int)candidate, (int)index)))
                continue;
            ki_td_soft_line(
                renderer, view,
                ((float)left_state->x + 0.5f) * FIELD_TILE_SIZE,
                ((float)left_state->y + 0.5f) * FIELD_TILE_SIZE,
                ((float)right_state->x + 0.5f) * FIELD_TILE_SIZE,
                ((float)right_state->y + 0.5f) * FIELD_TILE_SIZE,
                3.0f, palette->accent, 0.55f);
        }
    }
}

static void draw_large_field_weather(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game)
{
    const environment_render_profile *profile =
        environment_render_profile_for(game);
    int environment = area_environment(game->area);
    int phase;
    int index;
    if (!profile || environment < 0) return;
    game_render_rect(
        renderer, view, 0.0f, 0.0f,
        (float)GAME_FIELD_VIEW_WIDTH, (float)GAME_FIELD_VIEW_HEIGHT,
        profile->lighting,
        game->high_contrast ?
            profile->lighting_alpha * 0.26f :
            profile->lighting_alpha * 0.62f);
    phase = game->reduced_motion ? 0 :
        (int)(game->tick /
              (uint32_t)(unsigned int)profile->cadence);
    for (index = 0; index < 22; ++index) {
        float px = (float)positive_mod(
            index * 71 + environment * 37 +
            phase * profile->drift_x, GAME_FIELD_VIEW_WIDTH);
        float py = (float)positive_mod(
            index * 43 + environment * 29 +
            phase * profile->drift_y, GAME_FIELD_VIEW_HEIGHT);
        if (environment == PLEB_ENVIRONMENT_CIVIC)
            ki_td_soft_line(
                renderer, view, px, py,
                px - 3.0f, py + 9.0f, 1.5f,
                profile->weather, 0.50f);
        else if (environment == PLEB_ENVIRONMENT_UNCANNY)
            ki_td_soft_fill_circle(
                renderer, view, px, py, 1.8f,
                profile->weather, 0.52f);
        else
            ki_td_soft_line(
                renderer, view, px - 2.0f, py,
                px + 3.0f, py + 2.0f, 1.2f,
                profile->weather, 0.38f);
    }
}

static void draw_maple_route_gate(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette)
{
    int x;
    bool closed = false;
    if (!game || game->area != 0) return;
    for (x = 19; x <= 22; ++x)
        if (game_world_tile(game, 0, x, 9) != '=') closed = true;
    if (!closed) return;
    for (x = 19; x <= 22; ++x) {
        float px = (float)x * FIELD_TILE_SIZE;
        float py = 9.0f * FIELD_TILE_SIZE;
        uint32_t stripe =
            (x & 1) == 0 ? UINT32_C(0xf4d35e) :
                           UINT32_C(0xf06d3a);
        game_render_rect(
            renderer, view, px, py + 17.0f,
            FIELD_TILE_SIZE, 12.0f, palette->background, 0.96f);
        game_render_rect(
            renderer, view, px + 2.0f, py + 19.0f,
            FIELD_TILE_SIZE - 4.0f, 8.0f, stripe, 1.0f);
        game_render_rect(
            renderer, view, px + 7.0f, py + 29.0f,
            5.0f, 15.0f, palette->background, 0.94f);
        game_render_rect(
            renderer, view, px + FIELD_TILE_SIZE - 12.0f, py + 29.0f,
            5.0f, 15.0f, palette->background, 0.94f);
    }
}

/* Vehicles are authored RGBA sprites with opaque bodywork, sharing the
 * world's units. Position, size and sprite come from FIELD_VEHICLES. */
static void draw_maple_loop_vehicles(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics, int vehicle)
{
    const game_field_vehicle *placed =
        game_field_vehicle_at((size_t)vehicle);
    game_graphics_atlas graphic;
    ki_td_rgba8 asset;
    if (!placed || game->area != placed->area) return;
    if (placed->sprite == 0) graphic = GAME_GRAPHICS_BUS;
    else if (placed->sprite == 1) graphic = GAME_GRAPHICS_CAR;
    else return;
    /* Parked beside the curb, clear of the crossing. The painted street has
     * no through-road behind the civic buildings at either end. */
    asset = game_graphics_cell(graphics, graphic, 0, 0);
    ki_td_soft_fill_ellipse(
        renderer, view,
        (float)placed->draw_x + (float)placed->draw_width * 0.5f,
        (float)placed->draw_bottom,
        (float)placed->draw_width * 0.46f, 6.0f,
        UINT32_C(0x180f1d), 0.28f);
    game_render_image(
        renderer, view, (float)placed->draw_x,
        (float)placed->draw_bottom - (float)placed->draw_height,
        &asset, placed->draw_width, placed->draw_height, 1.0f);
}

static void draw_maple_loop_ambient_foreground(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette)
{
    static const float lamp_x[] = {
        199.0f, 970.0f, 1105.0f, 1436.0f
    };
    static const float lamp_y[] = {
        482.0f, 326.0f, 538.0f, 644.0f
    };
    static const float ripple_x[] = {
        650.0f, 825.0f, 1010.0f, 1180.0f
    };
    static const float ripple_y[] = {
        918.0f, 1006.0f, 885.0f, 968.0f
    };
    int phase;
    int index;
    if (!renderer || !view || !game || !palette || game->area != 0)
        return;
    phase = game->reduced_motion ? 0 :
        (int)(game->tick % UINT32_C(24));
    for (index = 0; index < 4; ++index) {
        float glow =
            8.0f + (float)((phase + index * 5) % 12) * 0.35f;
        ki_td_soft_fill_ellipse(
            renderer, view, lamp_x[index], lamp_y[index],
            glow, glow * 1.25f,
            palette->accent,
            game->high_contrast ? 0.03f : 0.07f);
        ki_td_soft_fill_circle(
            renderer, view, lamp_x[index], lamp_y[index],
            2.0f, UINT32_C(0xffdda0), 0.88f);
    }
    for (index = 0; index < 4; ++index) {
        float radius =
            5.0f +
            (float)((phase + index * 7) % 16) * 0.65f;
        ki_td_soft_fill_ellipse(
            renderer, view, ripple_x[index], ripple_y[index],
            radius, radius * 0.28f,
            UINT32_C(0xa8e7ef),
            game->high_contrast ? 0.02f : 0.06f);
    }
}

/* The world uses a fixed 16x14-tile viewport inside the same fitted frame
 * as the UI. Filling the physical window by cropping magnified the party
 * and hid the interaction context in tall or narrow terminal windows. */
static ki_td_view full_frame_field_view(
    const ki_td_soft_renderer *renderer, const ki_td_view *safe_view)
{
    ki_td_view field_view = *safe_view;
    (void)renderer;
    field_view.logical_width = GAME_FIELD_VIEW_WIDTH;
    field_view.logical_height = GAME_FIELD_VIEW_HEIGHT;
    field_view.scale *= GAME_FIELD_TO_UI;
    field_view.offset_x = 0;
    field_view.offset_y = 0;
    return field_view;
}

static int world_player_baseline(const game_state *game)
{
    if (game->motion_ready) {
        float x, y;
        game_field_actor_position(game, PLEB_ROLE_KID, &x, &y);
        return (int)((y * FIELD_TILE_SIZE + GAME_FIELD_FOOT_ANCHOR_Y) * (float)WORLD_BASELINE_SCALE);
    }
    int walk_dy = game->walk_dy_pixels;
    int anchor_y = game->player_y * GAME_FIELD_TILE_PIXELS +
                   GAME_FIELD_FOOT_ANCHOR_Y + game->player_offset_y;
    if (game->walk_ticks > 0u && walk_dy == 0 &&
        game->walk_dx_pixels == 0) {
        if (game->player_facing == GAME_PLAYER_UP)
            walk_dy = -GAME_FIELD_TILE_PIXELS;
        else if (game->player_facing == GAME_PLAYER_DOWN)
            walk_dy = GAME_FIELD_TILE_PIXELS;
    }
    return anchor_y * WORLD_BASELINE_SCALE +
           WORLD_ACTOR_FOOT_FRACTION -
           walk_dy * (int)game->walk_ticks;
}

static int world_party_baseline(
    const game_state *game, int member, float cell_x, float cell_y)
{
    float foot_x;
    float foot_y;
    large_party_foot(
        game, member, cell_x, cell_y, &foot_x, &foot_y);
    (void)foot_x;
    return (int)(foot_y * (float)WORLD_BASELINE_SCALE + 0.5f);
}

static void draw_world_command_contact(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    const world_draw_command *command,
    float player_x, float player_y, bool world_plate)
{
    if (command->kind == WORLD_DRAW_OBJECT)
        draw_large_field_object_contact(
            renderer, view, game, palette,
            command->index, command->x, command->y, world_plate);
    else if (command->kind == WORLD_DRAW_ENEMY)
        draw_large_field_enemy_contact(
            renderer, view, game, palette, (size_t)command->index);
    else if (command->kind == WORLD_DRAW_GUEST)
        draw_large_guest_contact(renderer, view, game, palette);
    else if (command->kind == WORLD_DRAW_PARTY)
        draw_large_party_contact(
            renderer, view, game, palette, command->index,
            (float)game->followers[command->index].x,
            (float)game->followers[command->index].y);
    else if (command->kind == WORLD_DRAW_PLAYER)
        draw_large_party_contact(
            renderer, view, game, palette, PLEB_ROLE_KID,
            player_x, player_y);
}

static void draw_world_command_body(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette,
    const world_draw_command *command,
    float player_x, float player_y, bool debug_overlay,
    bool has_world_plate)
{
    if (command->kind == WORLD_DRAW_OBJECT) {
        (void)draw_large_field_object(
            renderer, view, game, graphics, palette,
            command->index, command->x, command->y,
            has_world_plate);
    } else if (command->kind == WORLD_DRAW_ENEMY) {
        draw_large_field_enemy(
            renderer, view, game, graphics, palette,
            (size_t)command->index, debug_overlay);
    } else if (command->kind == WORLD_DRAW_GUEST) {
        draw_large_guest(renderer, view, game, graphics, palette);
    } else if (command->kind == WORLD_DRAW_PARTY) {
        draw_large_party_member(
            renderer, view, game, graphics, palette,
            command->index,
            (float)game->followers[command->index].x,
            (float)game->followers[command->index].y,
            FIELD_COMPANION_SIZE);
    } else if (command->kind == WORLD_DRAW_PLAYER) {
        draw_large_party_member(
            renderer, view, game, graphics, palette,
            PLEB_ROLE_KID, player_x, player_y,
            FIELD_CHARACTER_SIZE);
    } else if (command->kind == WORLD_DRAW_STRUCTURE) {
        draw_large_field_structure(
            renderer, view, game, graphics,
            (char)command->index, command->x, command->y);
    } else if (command->kind == WORLD_DRAW_VEHICLE) {
        draw_maple_loop_vehicles(renderer, view, game, graphics, command->index);
    }
}

static void draw_large_field_world(
    ki_td_soft_renderer *renderer, const ki_td_view *ui_view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, bool debug_overlay,
    int effect_offset_x, int effect_offset_y,
    float *camera_x_out, float *camera_y_out)
{
    const pleb_area_def *area = pleb_area(game->area);
    ki_td_view field_view;
    ki_td_view world_view;
    ki_td_cell_bounds tile_visible = {
        0, 0, 0, 0
    };
    ki_td_cell_bounds depth_visible = {
        0, 0, 0, 0
    };
    float player_x;
    float player_y;
    float camera_x = 0.0f;
    float camera_y = 0.0f;
    ki_td_rgba8 world_plate;
    bool has_world_plate;
    pleb_area_plate composed_plate;
    bool has_composed_plate = false;
    world_draw_command commands[WORLD_DRAW_CAPACITY];
    size_t command_count = 0u;
    size_t command_index;
    sr_canvas *canvas;
    ki_td_rect previous_clip;
    int row;
    int x;
    if (!area) return;
    field_view = full_frame_field_view(renderer, ui_view);
    world_view = field_view;
    canvas = ki_td_soft_canvas(renderer);
    previous_clip = (ki_td_rect){
        canvas ? canvas->clip_x0 : 0,
        canvas ? canvas->clip_y0 : 0,
        canvas ? canvas->clip_x1 - canvas->clip_x0 : 0,
        canvas ? canvas->clip_y1 - canvas->clip_y0 : 0
    };
    if (canvas)
        sr_canvas_set_clip(
            canvas, ui_view->origin_x, ui_view->origin_y,
            (int)((float)GAME_LOGICAL_WIDTH * ui_view->scale),
            (int)((float)GAME_LOGICAL_HEIGHT * ui_view->scale));
    tile_visible.column_count = area->width;
    tile_visible.row_count = area->height;
    depth_visible = tile_visible;
    field_display_position(game, &player_x, &player_y);
    field_camera_position(
        game, player_x, player_y, &camera_x, &camera_y);
    world_view.offset_x =
        -(int)(camera_x * world_view.scale + 0.5f) + effect_offset_x;
    world_view.offset_y =
        -(int)(camera_y * world_view.scale + 0.5f) + effect_offset_y;
    if (camera_x_out) *camera_x_out = camera_x;
    if (camera_y_out) *camera_y_out = camera_y;
    (void)ki_td_view_visible_cells(
        &world_view,
        (ki_td_rect){0, 0, renderer->width, renderer->height},
        0.0f, 0.0f, (int)FIELD_TILE_SIZE, (int)FIELD_TILE_SIZE,
        area->width, area->height, 1, &tile_visible);
    (void)ki_td_view_visible_cells(
        &world_view,
        (ki_td_rect){0, 0, renderer->width, renderer->height},
        0.0f, 0.0f, (int)FIELD_TILE_SIZE, (int)FIELD_TILE_SIZE,
        area->width, area->height, 3, &depth_visible);
    world_plate = game_graphics_world_map(graphics, game->area);
    has_world_plate =
        ki_td_rgba8_is_valid(&world_plate) &&
        world_plate.width == area->width * (int)FIELD_TILE_SIZE &&
        world_plate.height == area->height * (int)FIELD_TILE_SIZE;
    if (has_world_plate) {
        ki_td_rgba8 visible_plate = world_plate;
        int source_x = (int)camera_x - 2;
        int source_y = (int)camera_y - 2;
        int source_width = GAME_FIELD_VIEW_WIDTH + 4;
        int source_height = GAME_FIELD_VIEW_HEIGHT + 4;
        if (source_x < 0) source_x = 0;
        if (source_y < 0) source_y = 0;
        if (source_x + source_width > world_plate.width)
            source_width = world_plate.width - source_x;
        if (source_y + source_height > world_plate.height)
            source_height = world_plate.height - source_y;
        visible_plate.pixels +=
            (size_t)source_y * visible_plate.stride +
            (size_t)source_x * 4u;
        visible_plate.width = source_width;
        visible_plate.height = source_height;
        game_render_image(
                renderer, &world_view,
                (float)source_x, (float)source_y, &visible_plate,
                source_width, source_height, 1.0f);
    }
    else if ((has_composed_plate =
                  pleb_area_art_plate(graphics, game, &composed_plate))) {
        ki_td_rgba8 visible_plate = composed_plate.image;
        int source_x = (int)camera_x - composed_plate.origin_x - 2;
        int source_y = (int)camera_y - composed_plate.origin_y - 2;
        int source_width = GAME_FIELD_VIEW_WIDTH + 4;
        int source_height = GAME_FIELD_VIEW_HEIGHT + 4;
        if (source_x < 0) source_x = 0;
        if (source_y < 0) source_y = 0;
        if (source_x + source_width > visible_plate.width)
            source_width = visible_plate.width - source_x;
        if (source_y + source_height > visible_plate.height)
            source_height = visible_plate.height - source_y;
        if (source_width > 0 && source_height > 0) {
            visible_plate.pixels +=
                (size_t)source_y * visible_plate.stride +
                (size_t)source_x * 4u;
            visible_plate.width = source_width;
            visible_plate.height = source_height;
            game_render_image(
                renderer, &world_view,
                (float)(source_x + composed_plate.origin_x),
                (float)(source_y + composed_plate.origin_y),
                &visible_plate, source_width, source_height, 1.0f);
        }
        for (row = tile_visible.first_row;
             row < tile_visible.first_row + tile_visible.row_count; ++row)
            for (x = tile_visible.first_column;
                 x < tile_visible.first_column + tile_visible.column_count;
                 ++x) {
                char tile = game_world_tile(game, game->area, x, row);
                if (tile == '!' || tile == '?' || tile == '+')
                    draw_field_hazard_marker(
                        renderer, &world_view, game, palette, tile, x, row);
            }
    }
    else {
        for (row = tile_visible.first_row;
             row < tile_visible.first_row + tile_visible.row_count; ++row)
            for (x = tile_visible.first_column;
                 x < tile_visible.first_column + tile_visible.column_count;
                 ++x)
                draw_large_field_tile(
                    renderer, &world_view, game, graphics, palette,
                    game_world_tile(game, game->area, x, row), x, row);
    }
    if (has_world_plate)
        for (size_t vehicle = 0; vehicle < game_field_vehicle_count(); ++vehicle) {
            const game_field_vehicle *placed = game_field_vehicle_at(vehicle);
            if (!placed || placed->area != game->area) continue;
            (void)append_world_draw_command(commands, &command_count,
                (world_draw_command){placed->draw_bottom * WORLD_BASELINE_SCALE,
                    0, WORLD_DRAW_VEHICLE, (int)vehicle, (int)vehicle, 0, 0});
        }
    /* The tile path already answers high contrast through the palette, but
     * the baked plate cannot be repainted per setting.  Separate it from
     * the readable layer instead: the scenery and its ambient traffic are
     * knocked back once, and everything drawn after this point - route
     * cues, actors, the party - stays at full weight. */
    if (game->high_contrast && (has_world_plate || has_composed_plate))
        game_render_rect(
            renderer, &field_view, 0.0f, 0.0f,
            (float)field_view.logical_width,
            (float)field_view.logical_height,
            palette->background, 0.46f);
    if (has_world_plate)
        draw_maple_route_gate(
            renderer, &world_view, game, palette);
    draw_large_field_join_links(
        renderer, &world_view, game, palette, debug_overlay);

    for (row = depth_visible.first_row;
         row < depth_visible.first_row + depth_visible.row_count; ++row) {
        for (x = depth_visible.first_column;
             x < depth_visible.first_column + depth_visible.column_count;
             ++x) {
            char tile = game_world_tile(game, game->area, x, row);
            /* A baked plate has no alpha foreground layer. Collision cells
             * contain pavement as well as walls; repainting their rectangles
             * erased parts of actors and vehicles. */
            if (!has_world_plate &&
                       (tile == 'D' ||
                        (tile == '#' && !has_composed_plate))) {
                (void)append_world_draw_command(
                    commands, &command_count,
                    (world_draw_command){
                        (row + 1) * GAME_FIELD_TILE_PIXELS *
                            WORLD_BASELINE_SCALE,
                        1, WORLD_DRAW_STRUCTURE,
                        row * area->width + x, (int)tile, x, row
                    });
            }
        }
    }
    for (command_index = 0u;
         command_index < PLEB_OBJECT_COUNT; ++command_index) {
        const pleb_object_def *object = &PLEB_OBJECTS[command_index];
        world_draw_kind kind = WORLD_DRAW_OBJECT;
        int object_x;
        int object_y;
        if (object->area != game->area ||
            !pleb_object_position(
                object, game->object_flags, &object_x, &object_y) ||
            object_y < depth_visible.first_row ||
            object_y >= depth_visible.first_row + depth_visible.row_count)
            continue;
        if (has_world_plate && object->kind != PLEB_OBJECT_NPC &&
            object->kind != PLEB_OBJECT_PHONE)
            continue;
        else if (!has_world_plate && object->kind == PLEB_OBJECT_DOOR)
            continue;
        (void)append_world_draw_command(
            commands, &command_count,
            (world_draw_command){
                world_cell_actor_baseline(object_y),
                0,
                kind, (int)command_index, (int)command_index,
                object_x, object_y
            });
    }
    for (command_index = 0u;
         command_index < PLEB_FIELD_ENEMY_COUNT; ++command_index) {
        const pleb_field_enemy_def *definition =
            &PLEB_FIELD_ENEMIES[command_index];
        const pleb_field_enemy_state *field =
            &game->field_enemies[command_index];
        if (definition->area != game->area ||
            field->mode == PLEB_FIELD_DESPAWN ||
            field->y < depth_visible.first_row ||
            field->y >= depth_visible.first_row + depth_visible.row_count)
            continue;
        float foot_x, foot_y;
        large_enemy_foot(game, command_index, &foot_x, &foot_y);
        (void)append_world_draw_command(
            commands, &command_count,
            (world_draw_command){
                (int)(foot_y * (float)WORLD_BASELINE_SCALE),
                0, WORLD_DRAW_ENEMY, (int)command_index,
                (int)command_index, field->x, field->y
            });
    }
    if (game->guest.active) {
        const pleb_follower_state *guest =
            &game->followers[PLEB_GUEST_FOLLOWER_SLOT];
        float guest_x, guest_y;
        game_field_actor_position(game, PLEB_GUEST_FOLLOWER_SLOT, &guest_x, &guest_y);
        (void)append_world_draw_command(
            commands, &command_count,
            (world_draw_command){
                (int)((guest_y * GAME_FIELD_TILE_PIXELS + 40) *
                    (float)WORLD_BASELINE_SCALE + 4.0f),
                0, WORLD_DRAW_GUEST, PLEB_GUEST_FOLLOWER_SLOT,
                PLEB_GUEST_FOLLOWER_SLOT, guest->x, guest->y
            });
    }
    {
        int member;
        for (member = PLEB_PARTY_COUNT - 1;
             member > PLEB_ROLE_KID; --member) {
            const pleb_follower_state *follower =
                &game->followers[member];
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)member)) == 0u)
                continue;
            (void)append_world_draw_command(
                commands, &command_count,
                (world_draw_command){
                    world_party_baseline(
                        game, member, (float)follower->x,
                        (float)follower->y),
                    0, WORLD_DRAW_PARTY, member, member,
                    follower->x, follower->y
                });
        }
    }
    (void)append_world_draw_command(
        commands, &command_count,
        (world_draw_command){
            world_player_baseline(game), 0, WORLD_DRAW_PLAYER,
            PLEB_ROLE_KID, PLEB_ROLE_KID,
            game->player_x, game->player_y
        });
    sort_world_draw_commands(commands, command_count);
    for (command_index = 0u;
         command_index < command_count; ++command_index)
        draw_world_command_contact(
            renderer, &world_view, game, palette,
            &commands[command_index], player_x, player_y,
            has_world_plate);
    for (command_index = 0u;
         command_index < command_count; ++command_index)
        draw_world_command_body(
            renderer, &world_view, game, graphics, palette,
            &commands[command_index],
            player_x, player_y, debug_overlay, has_world_plate);
    if (has_world_plate)
        draw_maple_loop_ambient_foreground(
            renderer, &world_view, game, palette);
    draw_large_field_weather(renderer, &field_view, game);
    if (canvas)
        sr_canvas_set_clip(
            canvas, previous_clip.x, previous_clip.y,
            previous_clip.width, previous_clip.height);
}

static void append_defense_badge(char *buffer, size_t size,
                                 char label, int value)
{
    size_t used;
    if (!buffer || size == 0u || value <= 0) return;
    used = strlen(buffer);
    if (used >= size) return;
    (void)snprintf(buffer + used, size - used,
                   " [%c%d]", label, value);
}

static void draw_party_card(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, sr_canvas *canvas,
                            const game_state *game,
                            const game_graphics *graphics,
                            int index, float y,
                            const render_palette *palette)
{
    const pleb_party_member *member = &game->party[index];
    float x = game->formation[index] == PLEB_FORMATION_BACK ?
              28.0f : 20.0f;
    uint32_t border = index == game->active_member ?
                      palette->accent : palette->wall;
    bool attacking = member->hp > 0 &&
                     game->standard_attack_ticks > 0 &&
                     game->standard_attack_actor == index;
    bool hit = game->enemy_attack_ticks > 0 &&
               game->enemy_attack_target == index;
    pleb_vital_state vital_state =
        game_member_vital_state(game, index);
    bool downed = vital_state != PLEB_VITAL_READY;
    bool show_pose = attacking || hit || downed;
    char label[128];
    const char *status =
        vital_state == PLEB_VITAL_READY ?
        game_condition_name(member->condition) :
        game_vital_state_name(vital_state);
    char defenses[32] = "";
    append_defense_badge(defenses, sizeof defenses, 'P',
                         member->physical_shield_hits);
    append_defense_badge(defenses, sizeof defenses, 'A',
                         member->ability_shield_rounds);
    append_defense_badge(defenses, sizeof defenses, 'C',
                         member->counter_hits);
    append_defense_badge(defenses, sizeof defenses, 'R',
                         member->reflect_hits);
    game_render_rect(renderer, view, x, y, 147.0f, 25.0f,
                         border, 1.0f);
    game_render_rect(renderer, view, x + 2.0f, y + 2.0f,
                         143.0f, 21.0f,
                         palette->background, 1.0f);
    if (show_pose)
        (void)draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_CHARACTERS,
            index, hit || downed ? 7 : 6,
            x + 1.0f +
            (hit ? (float)((game->enemy_attack_ticks & 1) * 2 - 1) :
             0.0f),
            y + (downed && !hit ? 2.0f : 0.0f), 24, 25,
            vital_state == PLEB_VITAL_UNCONSCIOUS ? 0.55f : 1.0f);
    (void)snprintf(label, sizeof label, "%s %s L%d B%d %s%s%s",
                   game_custom_party_name(game, index),
                   game_formation_name(game->formation[index]),
                   member->level, member->bond,
                   status,
                   member->guarding ? " GUARD" : "", defenses);
    text_at(canvas, view, show_pose ? x + 26.0f : x + 6.0f,
            y + 4.0f,
            label, palette->text, 1);
    draw_rolling_bar(renderer, view,
                     show_pose ? x + 27.0f : x + 6.0f,
                     y + 14.0f, show_pose ? 47.0f : 68.0f, member,
                     palette);
    draw_bar(renderer, view, x + 78.0f, y + 14.0f, 31.0f,
             member->pp, member->max_pp, palette->accent,
             palette->background);
    (void)snprintf(label, sizeof label, "%d>%d", member->hp,
                   member->target_hp);
    text_at(canvas, view, x + 112.0f, y + 12.0f, label,
            member->hp > 0 ? palette->text : palette->enemy, 1);
}

static void draw_enemy(ki_td_soft_renderer *renderer, const ki_td_view *view,
                       const game_state *game, int index,
                       const game_graphics *graphics,
                       const render_palette *palette)
{
    const pleb_enemy_state *enemy = &game->enemies[index];
    float x = 177.0f + (float)index * 40.0f;
    float y = 42.0f + (float)(index % 2) * 7.0f;
    float radius = index == game->target_enemy ? 17.0f : 14.0f;
    uint32_t color = enemy->condition == PLEB_ENEMY_SURRENDERED ?
                     palette->ground : palette->enemy;
    int pose = 0;
    bool sprite_drawn;
    if (enemy->hp <= 0 || enemy->condition == PLEB_ENEMY_SURRENDERED)
        pose = 3;
    else if (game->enemy_attack_ticks > 0 &&
             game->enemy_attack_actor == index)
        pose = 1;
    else if (game->flash_ticks > 0 && index == game->target_enemy) pose = 2;
    else if (!game->reduced_motion &&
             (game->tick / UINT32_C(18)) % UINT32_C(2) != 0u)
        pose = 1;
    if (index == game->target_enemy) {
        game_render_rect(renderer, view, x - 2.0f, y - 2.0f,
                             40.0f, 2.0f, palette->accent, 0.92f);
        game_render_rect(renderer, view, x - 2.0f, y + 44.0f,
                             40.0f, 2.0f, palette->accent, 0.92f);
        game_render_rect(renderer, view, x - 2.0f, y,
                             2.0f, 44.0f, palette->accent, 0.92f);
        game_render_rect(renderer, view, x + 36.0f, y,
                             2.0f, 44.0f, palette->accent, 0.92f);
    }
    sprite_drawn = draw_atlas_cell(renderer, view, graphics,
                                   GAME_GRAPHICS_ENEMIES,
                                   enemy_art_row(enemy->kind),
                                   pose, x, y, 36, 44,
                                   game->high_contrast ? 0.82f : 1.0f);
    if (sprite_drawn) return;
    x += 18.0f;
    y += 22.0f;
    ki_td_soft_fill_circle(renderer, view, x, y, radius, color, 1.0f);
    ki_td_soft_fill_circle(renderer, view, x - 5.0f, y - 3.0f, 2.0f,
                           palette->background, 1.0f);
    ki_td_soft_fill_circle(renderer, view, x + 5.0f, y - 3.0f, 2.0f,
                           palette->background, 1.0f);
    if (enemy->kind % 2 == 0)
        ki_td_soft_line(renderer, view, x - 8.0f, y + 7.0f,
                        x + 8.0f, y + 4.0f, 2.0f,
                        palette->background, 1.0f);
    else
        ki_td_soft_line(renderer, view, x - 8.0f, y + 4.0f,
                        x + 8.0f, y + 7.0f, 2.0f,
                        palette->background, 1.0f);
}

static bool party_card_target(const game_state *game, int party_index,
                              float *x, float *y)
{
    int index;
    int slot = 0;
    if (!game || party_index < 0 || party_index >= PLEB_PARTY_COUNT ||
        (game->joined_mask &
         (UINT32_C(1) << (unsigned int)party_index)) == 0u)
        return false;
    for (index = 0; index < party_index; ++index)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) != 0u)
            slot++;
    *x = (game->formation[party_index] == PLEB_FORMATION_BACK ?
          28.0f : 20.0f) + 13.0f;
    *y = 47.0f + (float)slot * 28.0f;
    return true;
}

static void draw_enemy_attack(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, sr_canvas *canvas,
                              const game_state *game,
                              const render_palette *palette)
{
    const pleb_enemy_def *definition;
    float source_x;
    float source_y;
    float target_x;
    float target_y;
    float progress;
    float bolt_x;
    float bolt_y;
    uint32_t color;
    char damage[24];

    if (game->enemy_attack_ticks <= 0 ||
        game->enemy_attack_actor < 0 ||
        game->enemy_attack_actor >= game->enemy_count)
        return;
    definition = pleb_enemy(
        game->enemies[game->enemy_attack_actor].kind);
    source_x = 195.0f + (float)game->enemy_attack_actor * 40.0f;
    source_y = 64.0f +
               (float)(game->enemy_attack_actor % 2) * 7.0f;
    if (game->enemy_attack_target == -2) {
        target_x = 151.0f;
        target_y = 143.0f;
    } else if (!party_card_target(
                   game, game->enemy_attack_target,
                   &target_x, &target_y)) {
        return;
    }
    color = definition &&
            definition->attack_kind == PLEB_ATTACK_ABILITY ?
            palette->accent : UINT32_C(0xff756f);
    progress =
        (float)(PLEB_ENEMY_ATTACK_TICKS -
                game->enemy_attack_ticks + 3) / 9.0f;
    if (progress > 1.0f) progress = 1.0f;
    bolt_x = source_x + (target_x - source_x) * progress;
    bolt_y = source_y + (target_y - source_y) * progress;
    ki_td_soft_line(renderer, view, source_x, source_y,
                    target_x, target_y, 3.0f,
                    UINT32_C(0x140b12), 0.78f);
    ki_td_soft_line(renderer, view, source_x, source_y,
                    target_x, target_y, 1.4f, color, 0.96f);
    ki_td_soft_fill_circle(renderer, view, bolt_x, bolt_y,
                           3.2f, palette->text, 1.0f);
    ki_td_soft_fill_circle(
        renderer, view, target_x, target_y,
        7.0f + (float)(game->enemy_attack_ticks % 3),
        color, 0.24f);
    if (game->enemy_attack_target == -2)
        (void)snprintf(damage, sizeof damage, "-%d GUEST",
                       game->enemy_attack_damage);
    else if (game->enemy_attack_damage > 0)
        (void)snprintf(damage, sizeof damage, "-%d",
                       game->enemy_attack_damage);
    else
        (void)snprintf(damage, sizeof damage, "BLOCK");
    text_at(canvas, view, target_x + 9.0f, target_y - 11.0f,
            damage, palette->text, 1);
}

static float timing_marker(const game_state *game)
{
    if (game->timing_pattern == PLEB_TIMING_BOUNCE) {
        int phase = game_timing_phase(game, 48);
        if (phase > 24) phase = 48 - phase;
        return (float)phase / 24.0f;
    }
    if (game->timing_pattern == PLEB_TIMING_DOUBLE)
        return (float)game_timing_phase(game, 72) / 71.0f;
    return (float)game_timing_phase(game, 60) / 59.0f;
}

static void draw_timing_meter(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, sr_canvas *canvas,
                              const game_state *game,
                              const render_palette *palette)
{
    char label[48];
    float x = 189.0f;
    float width = 102.0f;
    float marker = x + width * timing_marker(game);
    game_render_rect(renderer, view, x, 137.0f, width, 8.0f,
                         palette->wall, 1.0f);
    if (game->timing_pattern == PLEB_TIMING_DOUBLE) {
        game_render_rect(renderer, view, x + 21.0f, 137.0f,
                             game->timing_assist ? 16.0f : 10.0f, 8.0f,
                             palette->accent, 1.0f);
        game_render_rect(renderer, view, x + 70.0f, 137.0f,
                             game->timing_assist ? 16.0f : 10.0f, 8.0f,
                             palette->accent, 1.0f);
    } else {
        game_render_rect(renderer, view, x + 44.0f, 137.0f,
                             game->timing_assist ? 18.0f : 12.0f, 8.0f,
                             palette->accent, 1.0f);
    }
    ki_td_soft_line(renderer, view, marker, 134.0f, marker, 148.0f,
                    2.0f, palette->text, 1.0f);
    (void)snprintf(
        label, sizeof label, "TIMING%s %+dT",
        game->timing_assist ? " [ASSIST]" : "",
        game->timing_offset_ticks);
    text_at(canvas, view, 190.0f, 127.0f,
            label, palette->text, 1);
}

static void draw_battle_motif(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_battle_visual_def *visual,
    const render_palette *palette)
{
    float phase;
    float alpha;
    int index;
    if (!renderer || !view || !game || !visual || !palette) return;
    phase = game->reduced_motion ? 0.0f :
            (float)(game->tick % UINT32_C(24)) * 0.5f;
    /* The motif is decoration.  High contrast pushes it further back so
     * the actors and readouts painted over it keep their separation. */
    alpha = game->high_contrast ? 0.10f : 0.25f;
    switch (visual->motif) {
    case PLEB_BATTLE_MOTIF_RINGS:
        for (index = 0; index < 5; ++index) {
            float radius = 10.0f + (float)index * 11.0f + phase * 0.2f;
            ki_td_soft_fill_ellipse(
                renderer, view, 160.0f, 95.0f, radius, radius * 0.42f,
                (index & 1) != 0 ? palette->accent : palette->text,
                alpha * 0.34f);
        }
        break;
    case PLEB_BATTLE_MOTIF_RAILS:
        for (index = 0; index < 7; ++index) {
            float y = 45.0f + (float)index * 17.0f + phase * 0.15f;
            ki_td_soft_line(
                renderer, view, 20.0f, y, 300.0f, y - 20.0f,
                (index & 1) != 0 ? 2.0f : 1.0f,
                (index & 1) != 0 ? palette->accent : palette->text,
                alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_FORMS:
        for (index = 0; index < 6; ++index) {
            float x = 28.0f + (float)index * 48.0f;
            float y = 47.0f + (float)((index * 13) % 38);
            game_render_rect(
                renderer, view, x, y, 31.0f, 20.0f,
                palette->text, alpha * 0.32f);
            ki_td_soft_line(
                renderer, view, x + 4.0f, y + 6.0f,
                x + 25.0f, y + 6.0f, 1.0f,
                palette->accent, alpha);
            ki_td_soft_line(
                renderer, view, x + 4.0f, y + 12.0f,
                x + 20.0f, y + 12.0f, 1.0f,
                palette->accent, alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_WEATHER:
        for (index = 0; index < 12; ++index) {
            float x = 22.0f + (float)index * 25.0f + phase * 0.25f;
            float y = 42.0f + (float)((index * 19) % 74);
            ki_td_soft_line(
                renderer, view, x, y, x - 8.0f, y + 18.0f,
                (index % 3) == 0 ? 2.0f : 1.0f,
                (index % 3) == 0 ? palette->accent : palette->text,
                alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_SIGNAL:
        ki_td_soft_line(
            renderer, view, 160.0f, 55.0f, 160.0f, 145.0f,
            2.0f, palette->accent, alpha);
        for (index = 0; index < 5; ++index) {
            float span = 22.0f + (float)index * 22.0f + phase * 0.2f;
            ki_td_soft_line(
                renderer, view, 160.0f, 87.0f,
                160.0f - span, 50.0f + (float)index * 8.0f,
                1.0f, palette->text, alpha);
            ki_td_soft_line(
                renderer, view, 160.0f, 87.0f,
                160.0f + span, 50.0f + (float)index * 8.0f,
                1.0f, palette->text, alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_TIDE:
        for (index = 0; index < 6; ++index) {
            float y = 51.0f + (float)index * 18.0f;
            int segment;
            for (segment = 0; segment < 9; ++segment) {
                float x = 20.0f + (float)segment * 34.0f + phase * 0.2f;
                float crest = ((segment + index) & 1) != 0 ? 6.0f : -6.0f;
                ki_td_soft_line(
                    renderer, view, x, y, x + 17.0f, y + crest,
                    1.0f, (index & 1) != 0 ?
                    palette->accent : palette->text, alpha);
                ki_td_soft_line(
                    renderer, view, x + 17.0f, y + crest,
                    x + 34.0f, y, 1.0f,
                    (index & 1) != 0 ?
                    palette->accent : palette->text, alpha);
            }
        }
        break;
    default:
        break;
    }
}

static void draw_encounter(ki_td_soft_renderer *renderer,
                           const ki_td_view *world_view,
                           const ki_td_view *ui_view,
                           const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette,
                           const pleb_input_system *input)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const pleb_enemy_state *target = &game->enemies[game->target_enemy];
    const pleb_enemy_def *definition = pleb_enemy(target->kind);
    const pleb_item_def *item = pleb_item(game->selected_item);
    const pleb_group_def *encounter = pleb_group(game->encounter_group);
    const pleb_battle_visual_def *visual = encounter ?
        pleb_battle_visual(encounter->visual_profile) : NULL;
    ki_td_rgba8 backdrop = game_graphics_backdrop(
        graphics, visual ? (int)visual->environment :
        area_environment(game->area));
    char label[128];
    int index;
    bool pseudo =
        pleb_localization_mode() == PLEB_LOCALE_PSEUDO;
    bool debug_overlay = input && input->debug_overlay;
    bool backdrop_drawn = ki_td_rgba8_is_valid(&backdrop);
    if (backdrop_drawn)
        game_render_image(renderer, world_view, 13.0f, 33.0f,
                                &backdrop, 294, 129,
                                game->high_contrast ? 0.48f : 0.82f);
    game_render_rect(renderer, world_view, 13.0f, 33.0f,
                         294.0f, 129.0f, palette->panel,
                         backdrop_drawn ? 0.68f : 0.99f);
    draw_battle_motif(
        renderer, world_view, game, visual, palette);
    {
        int slot = 0;
        for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
            if ((game->joined_mask &
                 (UINT32_C(1) << (unsigned int)index)) == 0u)
                continue;
            draw_party_card(renderer, world_view, canvas, game, graphics,
                            index, 35.0f + (float)slot * 28.0f, palette);
            slot++;
        }
    }
    for (index = 0; index < game->enemy_count; ++index)
        draw_enemy(renderer, world_view, game, index, graphics, palette);
    draw_enemy_attack(renderer, world_view, canvas, game, palette);
    if (definition) {
        if (debug_overlay) {
            const char *dispel =
                definition->dispel == PLEB_DISPEL_PHYSICAL ? "P" :
                definition->dispel == PLEB_DISPEL_ABILITY ? "A" :
                definition->dispel == PLEB_DISPEL_ALL ? "*" : "-";
            (void)snprintf(label, sizeof label,
                           "T%d %.13s // %s",
                           game->target_enemy + 1, definition->name,
                           game_enemy_condition_name(target->condition));
            text_at(
                canvas, ui_view, pseudo ? 150.0f : 178.0f,
                104.0f, label, palette->text, 1);
            (void)snprintf(label, sizeof label,
                           "%.4s x%d A%d E%d R%d D:%s",
                           pleb_attack_kind_name(definition->attack_kind),
                           definition->hits, definition->accuracy,
                           definition->evasion,
                           definition->status_resistance, dispel);
            text_at(
                canvas, ui_view, pseudo ? 150.0f : 178.0f,
                111.0f, label, palette->accent, 1);
            draw_bar(
                renderer, world_view, 180.0f, 121.0f, 111.0f,
                target->hp, target->max_hp, palette->enemy,
                palette->background);
            draw_bar(
                renderer, world_view, 180.0f, 128.0f, 111.0f,
                target->mood, PLEB_MAX_MOOD, palette->accent,
                palette->background);
        } else {
            if (pseudo) {
                (void)snprintf(
                    label, sizeof label, "%.12s", definition->name);
                text_at(canvas, ui_view, 150.0f, 104.0f,
                        label, palette->text, 1);
                (void)snprintf(
                    label, sizeof label, "%.14s",
                    game_enemy_condition_name(target->condition));
                text_at(canvas, ui_view, 150.0f, 111.0f,
                        label, palette->accent, 1);
            } else {
                (void)snprintf(
                    label, sizeof label, "%.18s // %s",
                    definition->name,
                    game_enemy_condition_name(target->condition));
                text_at(canvas, ui_view, 178.0f, 104.0f,
                        label, palette->text, 1);
            }
            text_at(canvas, ui_view, 178.0f, 118.0f,
                    "HP", palette->text, 1);
            draw_bar(renderer, world_view, 198.0f, 118.0f, 93.0f,
                     target->hp, target->max_hp, palette->enemy,
                     palette->background);
            text_at(canvas, ui_view, 178.0f, 128.0f,
                    "MOOD", palette->text, 1);
            draw_bar(renderer, world_view, 212.0f, 128.0f, 79.0f,
                     target->mood, PLEB_MAX_MOOD, palette->accent,
                     palette->background);
        }
    }
    draw_timing_meter(renderer, world_view, canvas, game, palette);
    if (game->auto_battle)
        text_at(canvas, ui_view, 218.0f, 35.0f,
                "AUTO ON // X STOP", palette->accent, 1);
    if (debug_overlay &&
        game->field_encounter_mask != UINT32_C(0)) {
        int linked = 0;
        uint32_t mask = game->field_encounter_mask;
        while (mask != UINT32_C(0)) {
            linked += (mask & UINT32_C(1)) != UINT32_C(0) ? 1 : 0;
            mask >>= 1;
        }
        if (linked > 1) {
            (void)snprintf(
                label, sizeof label, "FIELD LINK x%d // +JOIN", linked);
            text_at(canvas, ui_view, pseudo ? 150.0f : 178.0f, 96.0f,
                    label, palette->accent, 1);
        }
    }
    if (debug_overlay) {
        int score =
            game->action_order_cursor > 0 &&
            game->action_order_cursor <= game->action_order_count ?
            game->action_scores[game->action_order_cursor - 1] : 0;
        (void)snprintf(label, sizeof label,
                       "R%d %s I%d/%d S%d // %s // RUN %d%%",
                       game->battle_round,
                       game_custom_party_name(game, game->active_member),
                       game->action_order_cursor, game->action_order_count,
                       score,
                       game_encounter_advantage_name(
                           game->encounter_advantage),
                       game_escape_chance(game));
    } else {
        (void)snprintf(
            label, sizeof label, "ROUND %d // %.18s // %s",
            game->battle_round,
            game_custom_party_name(game, game->active_member),
            game_encounter_advantage_name(game->encounter_advantage));
    }
    text_at(canvas, ui_view, 18.0f, 151.0f, label, palette->accent, 1);
    if (game->active_member >= 0 && game->active_member < PLEB_PARTY_COUNT) {
        int selected_power = game->selected_psi[game->active_member];
        (void)draw_atlas_cell(renderer, ui_view, graphics,
                              GAME_GRAPHICS_ITEMS_EFFECTS, 1,
                              selected_power >= 0 ? selected_power % 8 : 0,
                              277.0f, 147.0f, 11, 13, 1.0f);
    }
    if (item)
        (void)draw_atlas_cell(renderer, ui_view, graphics,
                              GAME_GRAPHICS_ITEMS_EFFECTS,
                              item->icon_row, item->icon_column,
                              290.0f, 147.0f,
                              11, 13, 1.0f);
    if (game->transition_ticks > 0) {
        char cue[64];
        float width = 286.0f * (float)game->transition_ticks / 12.0f;
        pleb_accessibility_encounter_cue(
            input ? &input->accessibility.settings : NULL,
            game->encounter_advantage, cue, sizeof cue);
        game_render_rect(renderer, ui_view, 17.0f, 35.0f, width,
                             122.0f, palette->accent, 0.34f);
        text_at(canvas, ui_view, 78.0f, 90.0f,
                cue,
                palette->text, 2);
    }
}


/* Halfway between the panel and its text colour: present but quiet. */
static uint32_t muted_text(const render_palette *palette)
{
    uint32_t result = 0u;
    unsigned int shift;
    for (shift = 0u; shift < 32u; shift += 8u) {
        uint32_t text = (palette->text >> shift) & 0xffu;
        uint32_t panel = (palette->panel >> shift) & 0xffu;
        result |= ((text + panel) / 2u) << shift;
    }
    return result;
}

static const char *inventory_kind_label(const pleb_item_def *item)
{
    if (!item) return "GOODS";
    switch (item->kind) {
    case PLEB_ITEM_WEAPON: return "WEAPON";
    case PLEB_ITEM_BODY: return "BODY GEAR";
    case PLEB_ITEM_HEAD: return "HEAD GEAR";
    case PLEB_ITEM_CHARM: return "CHARM";
    case PLEB_ITEM_KEY: return "KEY ITEM";
    case PLEB_ITEM_CONSUMABLE:
    default:
        break;
    }
    switch (item->family) {
    case PLEB_ITEM_FAMILY_MODIFIER: return "MODIFIER";
    case PLEB_ITEM_FAMILY_TRANSFORMING: return "CHANGES OVER TIME";
    case PLEB_ITEM_FAMILY_GADGET: return "GADGET";
    default: return "SUPPLY";
    }
}

/* The selected item's card fills the lower half of the goods panel: what
 * it is and is worth, its full description, and what using it would do
 * (equipment shows every stat change spelled out). */
static void draw_inventory_card(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    const pleb_item_def *item, const kilix_ui_inventory_item *entry,
    const char *details)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char line[PLEB_LOCALIZATION_VISIBLE_BYTES];
    if (!item || !entry) return;
    game_render_rect(
        renderer, view, 24.0f, 113.0f, 270.0f, 1.0f,
        palette->wall, 0.8f);
    if (item->price > 0)
        (void)snprintf(
            line, sizeof line, "%s // VALUE $%d // HELD x%d%s",
            inventory_kind_label(item), item->price, entry->quantity,
            entry->equipped ? " // WORN" : "");
    else
        (void)snprintf(
            line, sizeof line, "%s // NOT FOR SALE // HELD x%d",
            inventory_kind_label(item), entry->quantity);
    text_at(canvas, view, 28.0f, 116.0f, line, palette->accent, 1);
    (void)wrapped_text_at(
        canvas, view, 28.0f, 127.0f, 10.0f,
        item->description, 44u, 2u, palette->text);
    if (item->kind == PLEB_ITEM_WEAPON || item->kind == PLEB_ITEM_BODY ||
        item->kind == PLEB_ITEM_HEAD || item->kind == PLEB_ITEM_CHARM) {
        pleb_equipment_preview preview;
        if (game_equipment_preview(
                game, game->inventory_owner, game->selected_item,
                &preview)) {
            (void)snprintf(
                line, sizeof line,
                "IF WORN: OFF%+d DEF%+d ACC%+d EVA%+d RES%+d",
                preview.attack_after - preview.attack_before,
                preview.defense_after - preview.defense_before,
                preview.accuracy_after - preview.accuracy_before,
                preview.evasion_after - preview.evasion_before,
                preview.resistance_after - preview.resistance_before);
            text_at(canvas, view, 28.0f, 149.0f, line,
                    preview.eligible ? palette->text : muted_text(palette), 1);
            return;
        }
    }
    if (item->heal_hp > 0 || item->heal_pp > 0) {
        (void)snprintf(
            line, sizeof line, "RESTORES %d HP // %d PP%s",
            item->heal_hp, item->heal_pp,
            item->cures_condition ? " // CURES" : "");
        text_at(canvas, view, 28.0f, 149.0f, line, palette->text, 1);
    } else if (details && strcmp(details, item->description) != 0) {
        (void)wrapped_text_at(
            canvas, view, 28.0f, 149.0f, 10.0f,
            details, 44u, 1u, palette->text);
    }
}

static void draw_inventory(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const pleb_party_member *member =
        &game->party[game->inventory_owner];
    static const char *const verb_names[PLEB_INVENTORY_VERB_COUNT] = {
        "USE", "GIVE", "DROP", "HELP"
    };
    kilix_ui_inventory_item items[PLEB_INVENTORY_COUNT];
    char details[PLEB_INVENTORY_COUNT][256];
    int visible[PLEB_INVENTORY_COUNT];
    char heading[128];
    char organization[96];
    char row_label[160];
    int visible_count;
    int selected_position = -1;
    int first_visible;
    int index;
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          18.0f, 34.0f, 284, 128,
                          game->high_contrast ? 0.18f : 0.32f);
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        pleb_equipment_preview preview;
        int quantity = game_inventory_quantity(
            game, game->inventory_owner, index);
        bool equipment = game_equipment_preview(
            game, game->inventory_owner, index, &preview);
        bool enabled = game->inventory_verb == PLEB_INVENTORY_HELP;
        if (quantity > 0 && item) {
            if (game->inventory_verb == PLEB_INVENTORY_USE)
                enabled =
                    (item->policies & PLEB_ITEM_FIELD_USE) !=
                    UINT32_C(0);
            else if (game->inventory_verb == PLEB_INVENTORY_GIVE)
                enabled = item->kind != PLEB_ITEM_KEY;
            else if (game->inventory_verb == PLEB_INVENTORY_DROP)
                enabled =
                    (item->policies & PLEB_ITEM_DROPPABLE) !=
                    UINT32_C(0);
        }
        if (equipment && game->inventory_verb == PLEB_INVENTORY_USE)
            enabled = quantity > 0 && preview.eligible &&
                      preview.return_fits;
        if (equipment && index == game->selected_item) {
            const char *availability =
                !preview.eligible ? "BLOCK" :
                !preview.owned ? "EMPTY" :
                !preview.return_fits ? "FULL" : "OK";
            const char *immunity_delta = "";
            uint32_t added_immunities =
                preview.immunities_after & ~preview.immunities_before;
            uint32_t removed_immunities =
                preview.immunities_before & ~preview.immunities_after;
            if (added_immunities != UINT32_C(0) &&
                removed_immunities != UINT32_C(0))
                immunity_delta = " I~";
            else if (added_immunities != UINT32_C(0))
                immunity_delta = " I+";
            else if (removed_immunities != UINT32_C(0))
                immunity_delta = " I-";
            (void)snprintf(
                details[index], sizeof details[index],
                "%.1s %s P%+d D%+d A%+d E%+d R%+d%s",
                game_equipment_slot_name(preview.slot), availability,
                preview.attack_after - preview.attack_before,
                preview.defense_after - preview.defense_before,
                preview.accuracy_after - preview.accuracy_before,
                preview.evasion_after - preview.evasion_before,
                preview.resistance_after - preview.resistance_before,
                immunity_delta);
        } else if (
            item &&
            item->family == PLEB_ITEM_FAMILY_TRANSFORMING &&
            quantity > 0) {
            uint8_t age = game->item_age[game->inventory_owner][index];
            if (age > UINT8_C(0)) {
                pleb_text_value values[] = {
                    {
                        "count", PLEB_TEXT_VALUE_INTEGER,
                        (int)age, NULL
                    },
                    {
                        "description", PLEB_TEXT_VALUE_TEXT,
                        0, item->description
                    }
                };
                if (!pleb_localization_format_source(
                        "format.inventory.transform-steps",
                        values, 2u, details[index],
                        sizeof details[index]))
                    (void)snprintf(
                        details[index], sizeof details[index],
                        "CHANGES IN %u STEPS // %s",
                        (unsigned int)age, item->description);
            } else {
                (void)snprintf(
                    details[index], sizeof details[index],
                    "READY; NEEDS SPACE // %s", item->description);
            }
        } else if (item && item->repair_result >= 0 && quantity > 0) {
            (void)snprintf(
                details[index], sizeof details[index],
                "REPAIR %u/%d // %s",
                (unsigned int)game->repair_progress[
                    game->inventory_owner][index],
                item->repair_threshold, item->description);
        } else if (
            item &&
            item->family == PLEB_ITEM_FAMILY_MODIFIER &&
            game->selected_modifier[game->inventory_owner] == index) {
            (void)snprintf(
                details[index], sizeof details[index],
                "ARMED // %s", item->description);
        } else {
            (void)snprintf(
                details[index], sizeof details[index], "%s",
                item ? item->description : "Unknown item.");
        }
        items[index] = (kilix_ui_inventory_item){
            item ? item->name : "?",
            details[index],
            quantity,
            member->weapon == index || member->body == index ||
                member->head == index ||
                member->charm == index,
            enabled
        };
    }
    style.padding = 4;
    style.panel_alpha = game->high_contrast ? 0.96f : 0.86f;
    visible_count = game_inventory_visible_items(game, visible);
    for (index = 0; index < visible_count; ++index)
        if (visible[index] == game->selected_item) {
            selected_position = index;
            break;
        }
    first_visible =
        selected_position >= 0 ? selected_position / 4 * 4 : 0;
    if (game->inventory_verb == PLEB_INVENTORY_GIVE)
        (void)snprintf(
            heading, sizeof heading,
            "%s  %d/%d SLOTS  // GIVE > %s",
            game_custom_party_name(game, game->inventory_owner),
            game_inventory_used_slots(game, game->inventory_owner),
            PLEB_PERSONAL_INVENTORY_SLOTS,
            game_custom_party_name(game, game->inventory_target));
    else {
        const pleb_item_def *modifier =
            pleb_item(game->selected_modifier[game->inventory_owner]);
        if (modifier)
            (void)snprintf(
                heading, sizeof heading,
                "%s %d/%d // %s // +%s",
                game_custom_party_name(game, game->inventory_owner),
                game_inventory_used_slots(game, game->inventory_owner),
                PLEB_PERSONAL_INVENTORY_SLOTS,
                verb_names[game->inventory_verb], modifier->name);
        else
            (void)snprintf(
                heading, sizeof heading,
                "%s  %d/%d SLOTS  // %s",
                game_custom_party_name(game, game->inventory_owner),
                game_inventory_used_slots(game, game->inventory_owner),
                PLEB_PERSONAL_INVENTORY_SLOTS,
                verb_names[game->inventory_verb]);
    }
    game_render_rect(
        renderer, view, 25.0f, 35.0f, 270.0f, 11.0f,
        palette->panel, game->high_contrast ? 1.0f : 0.88f);
    text_at(canvas, view, 30.0f, 37.0f, heading, palette->accent, 1);
    {
        const pleb_item_def *selected = pleb_item(game->selected_item);
        if (selected && selected_position >= 0)
            (void)draw_atlas_cell(
                renderer, view, graphics,
                GAME_GRAPHICS_ITEMS_EFFECTS,
                selected->icon_row, selected->icon_column,
                278.0f, 34.0f, 14, 14, 1.0f);
    }
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){18, 48, 284, 114},
        &style, NULL);
    (void)snprintf(
        organization, sizeof organization,
        "FILTER %s // SORT %s // %d SHOWN",
        game_inventory_filter_name(game->inventory_filter),
        game_inventory_sort_name(game->inventory_sort),
        visible_count);
    text_at(
        canvas, view, 28.0f, 49.0f,
        organization, palette->text, 1);
    if (visible_count == 0)
        text_at(
            canvas, view, 28.0f, 65.0f,
            "NO GOODS MATCH THIS FILTER",
            palette->accent, 1);
    for (index = first_visible;
         index < first_visible + 4 &&
         index < visible_count; ++index) {
        int item_index = visible[index];
        const kilix_ui_inventory_item *item = &items[item_index];
        bool selected = item_index == game->selected_item;
        float y = 62.0f + (float)(index - first_visible) * 13.0f;
        if (selected)
            game_render_rect(
                renderer, view, 24.0f, y - 2.0f,
                270.0f, 12.0f, palette->accent, 0.28f);
        (void)snprintf(
            row_label, sizeof row_label,
            "%c %s x%d%s%s",
            selected ? '>' : ' ', item->name, item->quantity,
            item->equipped ? " // EQUIPPED" : "",
            item->enabled ? "" : " // BLOCKED");
        text_at(
            canvas, view, 28.0f, y, row_label,
            selected ? palette->accent : palette->text, 1);
    }
    if (game->inventory_filter == PLEB_INVENTORY_FILTER_OWNED) {
        /* Show the pocket's unused capacity instead of blank rows. */
        int shown = visible_count - first_visible;
        int free_slots = PLEB_PERSONAL_INVENTORY_SLOTS -
            game_inventory_used_slots(game, game->inventory_owner);
        for (index = shown < 0 ? 0 : shown;
             index < 4 && index < shown + free_slots; ++index)
            text_at(
                canvas, view, 28.0f, 62.0f + (float)index * 13.0f,
                "  - free slot -", muted_text(palette), 1);
    }
    if (selected_position >= 0 &&
        game->selected_item >= 0 &&
        game->selected_item < PLEB_INVENTORY_COUNT)
        draw_inventory_card(
            renderer, view, game, palette,
            pleb_item(game->selected_item),
            &items[game->selected_item], details[game->selected_item]);
}

static const char *status_equipment_name(int item)
{
    const pleb_item_def *definition = pleb_item(item);
    return definition ? definition->name : "-";
}

static void draw_formation(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    const pleb_party_member *selected =
        &game->party[game->selected_party];
    const pleb_member_def *definition =
        pleb_member(game->selected_party);
    char label[128];
    char trait[PLEB_LOCALIZATION_VISIBLE_BYTES];
    int slot = 0;
    int index;
    style.panel_alpha = game->high_contrast ? 0.98f : 0.92f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){18, 34, 284, 128},
                        &style, NULL);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          20.0f, 36.0f, 280, 124,
                          game->high_contrast ? 0.12f : 0.24f);
    text_at(canvas, view, 68.0f, 36.0f,
            "STATUS + FORMATION", palette->accent, 2);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        float y;
        float sprite_x;
        uint32_t border;
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        y = 52.0f + (float)slot * 10.0f;
        sprite_x = game->formation[index] == PLEB_FORMATION_BACK ?
                   36.0f : 27.0f;
        border = index == game->selected_party ?
                 palette->accent : palette->wall;
        game_render_rect(renderer, view, 24.0f, y - 1.0f,
                             272.0f, 9.0f, border, 1.0f);
        game_render_rect(renderer, view, 26.0f, y,
                             268.0f, 7.0f, palette->background, 0.96f);
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_GRAPHICS_CHARACTERS, index, 0,
                              sprite_x, y - 2.0f, 7, 9, 1.0f);
        (void)snprintf(label, sizeof label, "%s / %s / %s",
                       game_custom_party_name(game, index),
                       game_role_command_name(index),
                       game_role_tutorial_seen(game, index) ?
                       "PRACTICED" : "NEW");
        text_at(canvas, view, 48.0f, y,
                label, palette->text, 1);
        text_at(canvas, view, 251.0f, y,
                game_formation_name(game->formation[index]),
                index == game->selected_party ?
                palette->accent : palette->text, 1);
        slot++;
    }
    if (selected->level >= PLEB_MAX_LEVEL) {
        (void)snprintf(
            label, sizeof label,
            "LV%d %s HP%d>%d/%d PP%d/%d XP MAX",
            selected->level,
            game_condition_name(selected->condition),
            selected->hp, selected->target_hp, selected->max_hp,
            selected->pp, selected->max_pp);
    } else {
        (void)snprintf(
            label, sizeof label,
            "LV%d %s HP%d>%d/%d PP%d/%d XP%d NEXT%d",
            selected->level,
            game_condition_name(selected->condition),
            selected->hp, selected->target_hp, selected->max_hp,
            selected->pp, selected->max_pp, selected->xp,
            game_member_xp_to_next(game, game->selected_party));
    }
    text_at(canvas, view, 31.0f, 94.0f,
            label, palette->text, 1);
    (void)snprintf(
        label, sizeof label,
        "BASE O%d D%d S%d N%d V%d I%d L%d R%d",
        game_member_stat(
            game, game->selected_party, PLEB_STAT_OFFENSE),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_DEFENSE),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_SPEED),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_NERVE),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_VITALITY),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_INTELLECT),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_LUCK),
        game_member_stat(
            game, game->selected_party, PLEB_STAT_RESISTANCE));
    text_at(canvas, view, 31.0f, 103.0f,
            label, palette->text, 1);
    (void)snprintf(
        label, sizeof label,
        "TOTAL O%d D%d S%d A%d E%d R%d C%d H%d",
        game_member_offense(game, game->selected_party),
        game_member_defense(game, game->selected_party),
        game_member_speed(game, game->selected_party),
        game_member_accuracy(game, game->selected_party),
        game_member_evasion(game, game->selected_party),
        game_member_resistance(game, game->selected_party),
        game_member_critical_chance(
            game, game->selected_party, 0),
        game_member_survival_chance(
            game, game->selected_party));
    text_at(canvas, view, 31.0f, 112.0f,
            label, palette->accent, 1);
    (void)snprintf(
        label, sizeof label,
        "GEAR W:%.8s B:%.8s H:%.8s C:%.8s",
        status_equipment_name(selected->weapon),
        status_equipment_name(selected->body),
        status_equipment_name(selected->head),
        status_equipment_name(selected->charm));
    text_at(canvas, view, 31.0f, 121.0f,
            label, palette->text, 1);
    (void)snprintf(
        label, sizeof label, "ROLE %s / %s / %s",
        definition ? definition->role : "?",
        definition ? definition->command : "?",
        game_formation_name(
            game->formation[game->selected_party]));
    text_at(canvas, view, 31.0f, 130.0f,
            label, palette->text, 1);
    (void)snprintf(
        trait, sizeof trait, "TRAIT // %s",
        definition ? definition->field_trait : "No field trait.");
    (void)wrapped_text_at(
        canvas, view, 31.0f, 137.0f, 10.0f,
        trait, 44u, 3u, palette->accent);
}

static const char *service_heading(pleb_service_kind service)
{
    switch (service) {
    case PLEB_SERVICE_CHECKPOINT: return "CHECKPOINT PHONE + REMOTE DESK";
    case PLEB_SERVICE_STORE: return "CORNER MART COUNTER";
    case PLEB_SERVICE_BANK: return "NEIGHBORHOOD BANK";
    case PLEB_SERVICE_STORAGE: return "PARCEL STORAGE";
    case PLEB_SERVICE_LODGING: return "OVERNIGHT LODGING";
    case PLEB_SERVICE_CLINIC: return "CONDITION CLINIC";
    case PLEB_SERVICE_SPECIALIST: return "LUNAR SPECIALIST";
    case PLEB_SERVICE_HINT: return "OBJECTIVE LANTERN";
    case PLEB_SERVICE_NONE:
    case PLEB_SERVICE_KIND_COUNT:
        break;
    }
    return "SERVICE DESK";
}

static void draw_service(ki_td_soft_renderer *renderer,
                         const ki_td_view *view,
                         const game_state *game,
                         const game_graphics *graphics,
                         const render_palette *palette)
{
    const pleb_object_def *object = pleb_object(game->service_object);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    static const int bank_amounts[] = {10, 50, 100};
    char label[128];
    const char *actions = "1 PRIMARY  2 SECONDARY  3 TERTIARY  4 HELP";
    int row;
    if (!object) return;
    style.panel_alpha = game->high_contrast ? 0.98f : 0.92f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){18, 34, 284, 128},
        &style, NULL);
    (void)draw_atlas_cell(
        renderer, view, graphics,
        GAME_GRAPHICS_INTERFACE, 0, 4,
        20.0f, 36.0f, 280, 124,
        game->high_contrast ? 0.12f : 0.25f);
    text_at(
        canvas, view, 46.0f, 39.0f,
        service_heading(object->service), palette->accent, 2);
    if (object->service == PLEB_SERVICE_STORE) {
        int first = game->service_cursor > 3 ?
                    game->service_cursor - 3 : 0;
        for (row = 0; row < 6 && first + row < object->stock_count;
             ++row) {
            const pleb_store_entry *entry =
                &object->stock[first + row];
            const pleb_item_def *item = pleb_item(entry->item);
            float y = 58.0f + (float)row * 14.0f;
            bool selected = first + row == game->service_cursor;
            if (selected)
                game_render_rect(
                    renderer, view, 28.0f, y - 2.0f,
                    264.0f, 13.0f, palette->accent, 0.34f);
            (void)snprintf(
                label, sizeof label,
                "%c %-20.20s B$%d S$%d HAVE %d",
                selected ? '>' : ' ',
                item ? item->name : "?",
                entry->buy_price, entry->sell_price,
                game_inventory_quantity(
                    game, game->service_owner, entry->item));
            text_at(
                canvas, view, 34.0f, y, label,
                selected ? palette->accent : palette->text, 1);
        }
        actions = "1 BUY  2 SELL  3 BUY+EQUIP  4 COMPARE";
    } else if (object->service == PLEB_SERVICE_BANK) {
        int amount = game->service_cursor < 3 ?
                     bank_amounts[game->service_cursor] : game->cash;
        (void)snprintf(
            label, sizeof label,
            "CASH $%d       BANK $%d", game->cash,
            game->bank_balance);
        text_at(canvas, view, 55.0f, 64.0f,
                label, palette->text, 2);
        (void)snprintf(
            label, sizeof label,
            "TRANSFER: %s%s   BATTLE DEPOSIT: %s",
            game->service_cursor >= 3 ? "ALL" : "$",
            game->service_cursor >= 3 ? "" :
            (amount == 10 ? "10" :
             amount == 50 ? "50" : "100"),
            game->auto_deposit ? "ON" : "OFF");
        text_at(canvas, view, 42.0f, 94.0f,
                label, palette->accent, 1);
        actions = "1 DEPOSIT  2 WITHDRAW  3 AUTO  4 INFO";
    } else if (object->service == PLEB_SERVICE_STORAGE ||
               object->service == PLEB_SERVICE_CHECKPOINT) {
        const pleb_item_def *item = pleb_item(game->service_cursor);
        (void)snprintf(
            label, sizeof label,
            "%s // %s CARRIES %d",
            game_custom_party_name(game, game->service_owner),
            item ? item->name : "?",
            game_inventory_quantity(
                game, game->service_owner,
                game->service_cursor));
        text_at(canvas, view, 35.0f, 61.0f,
                label, palette->accent, 1);
        (void)snprintf(
            label, sizeof label,
            "STORED %d // %d/%d STACKS // BANK $%d",
            game->storage_inventory[game->service_cursor],
            game_storage_used_slots(game), PLEB_STORAGE_SLOTS,
            game->bank_balance);
        text_at(canvas, view, 35.0f, 82.0f,
                label, palette->text, 1);
        if (object->service == PLEB_SERVICE_CHECKPOINT) {
            pleb_text_value values[] = {
                {
                    "count", PLEB_TEXT_VALUE_INTEGER,
                    (int)game->remote_service_uses, NULL
                },
                {
                    "limit", PLEB_TEXT_VALUE_INTEGER,
                    (int)PLEB_REMOTE_SERVICE_LIMIT, NULL
                },
                {
                    "price", PLEB_TEXT_VALUE_INTEGER,
                    object->service_price, NULL
                }
            };
            if (!pleb_localization_format_source(
                    "format.service.remote-calls",
                    values, 3u, label, sizeof label))
                (void)snprintf(
                    label, sizeof label,
                    "%u/%u REMOTE CALLS // DELIVERY $%d",
                    game->remote_service_uses,
                    (unsigned int)PLEB_REMOTE_SERVICE_LIMIT,
                    object->service_price);
            text_at(canvas, view, 35.0f, 104.0f,
                    label, palette->text, 1);
            actions = "1 DEPOSIT  2 DELIVER  3 CONTACT  4 INFO";
        } else {
            text_at(
                canvas, view, 35.0f, 104.0f,
                "Stored lifecycles pause until retrieval.",
                palette->text, 1);
            actions = "1 STORE  2 RETRIEVE  3 POLICY  4 INFO";
        }
    } else if (object->service == PLEB_SERVICE_CLINIC ||
               object->service == PLEB_SERVICE_SPECIALIST) {
        const pleb_party_member *member =
            &game->party[game->service_owner];
        (void)snprintf(
            label, sizeof label,
            "%s // HP %d/%d PP %d/%d // %s",
            game_custom_party_name(game, game->service_owner),
            member->hp, member->max_hp,
            member->pp, member->max_pp,
            game_condition_name(member->condition));
        text_at(canvas, view, 35.0f, 68.0f,
                label, palette->accent, 1);
        (void)snprintf(
            label, sizeof label,
            "$%d PER PATIENT // LEFT/RIGHT SELECTS FRIEND",
            object->service_price);
        text_at(canvas, view, 35.0f, 94.0f,
                label, palette->text, 1);
        actions = "1 TREAT ONE  2 TREAT ALL  3 POLICY  4 INFO";
    } else if (object->service == PLEB_SERVICE_HINT) {
        text_at(
            canvas, view, 45.0f, 69.0f,
            "Hints follow the saved objective state.", palette->text, 1);
        text_at(
            canvas, view, 45.0f, 93.0f,
            "ENTER reveals the current next lead.", palette->accent, 1);
        actions = "ENTER HINT  4 INFO  ESC CLOSE";
    }
    game_render_rect(
        renderer, view, 27.0f, 143.0f, 266.0f, 13.0f,
        palette->background, 0.92f);
    (void)snprintf(
        label, sizeof label, "%s // %s",
        game_service_action_name(game->service_action), actions);
    if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
        (void)wrapped_text_at(
            canvas, view, 31.0f, 140.0f, 9.0f,
            label, 48u, 2u, palette->text);
    else
        text_at(canvas, view, 31.0f, 146.0f,
                label, palette->text, 1);
}

static void draw_travel(ki_td_soft_renderer *renderer,
                        const ki_td_view *view, const game_state *game,
                        const game_graphics *graphics,
                        const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    char label[96];
    int known = 0;
    int total = 0;
    int known_rank = 0;
    int selected_rank = 0;
    int first_visible;
    int current_destination = -1;
    size_t index;
    {
        const pleb_area_def *current = pleb_area(game->area);
        if (current) current_destination = current->region;
    }
    for (index = 0u; index < PLEB_AREA_COUNT; ++index) {
        if (!game_destination_known(game, (int)index)) continue;
        if ((int)index == game->selected_destination) {
            selected_rank = known_rank;
            break;
        }
        known_rank++;
    }
    first_visible = selected_rank / 4 * 4;
    known_rank = 0;
    style.panel_alpha = game->high_contrast ? 0.98f : 0.92f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){18, 34, 284, 128},
                        &style, NULL);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          20.0f, 36.0f, 280, 124,
                          game->high_contrast ? 0.12f : 0.24f);
    text_at(canvas, view, 78.0f, 39.0f,
            "MOON-TOKEN DESTINATION FOLD", palette->accent, 2);
    text_at(canvas, view, 34.0f, 55.0f,
            "ONLY VISITED LANDINGS ARE LISTED", palette->text, 1);
    for (index = 0u; index < PLEB_AREA_COUNT; ++index) {
        const pleb_area_def *area;
        float y;
        uint32_t border;
        if (PLEB_AREAS[index].fast_travel) total++;
        if (!game_destination_known(game, (int)index)) continue;
        known++;
        if (known_rank < first_visible ||
            known_rank >= first_visible + 4) {
            known_rank++;
            continue;
        }
        area = pleb_area((int)index);
        if (!area) continue;
        y = 68.0f +
            (float)(known_rank - first_visible) * 19.0f;
        border = (int)index == game->selected_destination ?
                 palette->accent : palette->wall;
        game_render_rect(renderer, view, 34.0f, y - 2.0f,
                             252.0f, 17.0f, border, 1.0f);
        game_render_rect(renderer, view, 36.0f, y,
                             248.0f, 13.0f, palette->background, 0.96f);
        (void)snprintf(
            label, sizeof label, "%c %s%s",
            (int)index == game->selected_destination ? '>' : ' ',
            area->name,
            (int)index == current_destination ? " // HERE" : "");
        text_at(
            canvas, view, 43.0f, y + 2.0f, label,
            (int)index == game->selected_destination ?
            palette->accent : palette->text, 1);
        known_rank++;
    }
    (void)snprintf(
        label, sizeof label,
        "%d/%d DESTINATIONS KNOWN // SAFE PARTY LANDING",
        known, total);
    if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
        (void)wrapped_text_at(
            canvas, view, 34.0f, 143.0f, 9.0f,
            label, 48u, 2u, palette->text);
    else
        text_at(canvas, view, 34.0f, 148.0f,
                label, palette->text, 1);
}

/* The role menu is part of the fight, not a separate screen. It composes
 * over the full-bleed battle so the enemies, party cards and command
 * bindings stay on screen while a technique is chosen. */
static void draw_role(ki_td_soft_renderer *renderer,
                      const ki_td_view *view, const game_state *game,
                      const game_graphics *graphics,
                      const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    const pleb_role_technique_def *selected =
        game->active_member >= 0 &&
        game->active_member < PLEB_PARTY_COUNT ?
        pleb_role_technique(
            game->selected_role_technique[
                game->active_member]) : NULL;
    char label[160];
    int ordinal;
    style.panel_alpha = game->high_contrast ? 0.99f : 0.95f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){8, 108, 464, 88},
                        &style, NULL);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          10.0f, 110.0f, 460, 84,
                          game->high_contrast ? 0.12f : 0.24f);
    (void)snprintf(
        label, sizeof label, "%s // %s FAMILY // ZERO PP",
        game_custom_party_name(game, game->active_member),
        game_role_command_name(game->active_member));
    text_at(canvas, view, 20.0f, 113.0f,
            label, palette->accent, 1);
    for (ordinal = 0;
         ordinal < PLEB_ROLE_TECHNIQUES_PER_MEMBER;
         ++ordinal) {
        int index = pleb_role_technique_for_member(
            game->active_member, ordinal);
        const pleb_role_technique_def *technique =
            pleb_role_technique(index);
        const char *state;
        float y;
        if (!technique) continue;
        if (!game_role_technique_unlocked(game, index))
            state = "LOCKED";
        else if (!game_role_technique_usable(game, index))
            state = "NEED ITEM";
        else
            state = "READY";
        y = 127.0f + (float)ordinal * 12.0f;
        (void)snprintf(
            label, sizeof label,
            "%c T%d %s // %s // L%d B%d CH%d",
            selected == technique ? '>' : ' ',
            technique->tier, technique->name, state,
            technique->unlock_level, technique->unlock_bond,
            technique->unlock_stage);
        text_at(canvas, view, 22.0f, y, label,
                selected == technique ?
                palette->accent : palette->text, 1);
    }
    if (selected) {
        const char *target =
            game_target_mode_name(selected->target);
        if (selected->target == PLEB_TARGET_ONE_ALLY)
            target =
                game_custom_party_name(game, game->selected_party);
        else if ((selected->target == PLEB_TARGET_ONE_ENEMY ||
                  selected->target == PLEB_TARGET_ENEMY_GROUP) &&
                 game->target_enemy >= 0 &&
                 game->target_enemy < game->enemy_count) {
            const pleb_enemy_def *enemy =
                pleb_enemy(
                    game->enemies[game->target_enemy].kind);
            if (enemy) target = enemy->name;
        }
        (void)snprintf(
            label, sizeof label, "TARGET %s // %s",
            target, selected->description);
        (void)wrapped_text_at(
            canvas, view, 22.0f, 174.0f, 8.0f,
            label, 58u, 3u, palette->accent);
    }
}

static void draw_power(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics,
                       const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    const pleb_psi_def *selected =
        game->active_member >= 0 &&
        game->active_member < PLEB_PARTY_COUNT ?
        pleb_psi(game->selected_psi[game->active_member]) : NULL;
    char label[128];
    int slot = 0;
    size_t index;
    style.panel_alpha = game->high_contrast ? 0.98f : 0.92f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){18, 34, 284, 128},
                        &style, NULL);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          20.0f, 36.0f, 280, 124,
                          game->high_contrast ? 0.12f : 0.24f);
    (void)snprintf(
        label, sizeof label, "FIELD POWERS // %s // PP %d/%d",
        game_custom_party_name(game, game->active_member),
        game->party[game->active_member].pp,
        game->party[game->active_member].max_pp);
    text_at(canvas, view, 53.0f, 40.0f,
            label, palette->accent, 1);
    for (index = 0u; index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = pleb_psi((int)index);
        float y;
        if (!power || power->owner != game->active_member ||
            (power->contexts & PLEB_POWER_FIELD_USE) == UINT32_C(0) ||
            (game->party[game->active_member].learned_psi &
             (UINT32_C(1) <<
              (unsigned int)index)) == UINT32_C(0))
            continue;
        y = 57.0f + (float)slot * 13.0f;
        (void)snprintf(
            label, sizeof label, "%c %s // %s T%d // %dPP",
            selected == power ? '>' : ' ', power->name,
            game_power_category_name((int)power->category),
            power->tier, power->cost);
        text_at(
            canvas, view, 34.0f, y, label,
            selected == power ? palette->accent : palette->text, 1);
        slot++;
    }
    if (selected) {
        const char *target = game_target_mode_name(selected->target);
        if (selected->target == PLEB_TARGET_ONE_ALLY)
            target =
                game_custom_party_name(game, game->selected_party);
        else if (selected->effect == PLEB_PSI_TRAVEL &&
                 game_destination_known(
                     game, game->selected_destination))
            target = PLEB_AREAS[game->selected_destination].name;
        (void)snprintf(
            label, sizeof label, "TARGET %s // %s",
            target, selected->description);
        (void)wrapped_text_at(
            canvas, view, 34.0f, 116.0f, 10.0f,
            label, 44u, 4u, palette->text);
    }
}

static int dialogue_portrait_column(const game_state *game)
{
    const pleb_object_def *object;
    const char *line;
    if (!game || game->mode != GAME_MODE_DIALOGUE) return -1;
    object = pleb_object(game->dialogue_object);
    if (!object || game->dialogue_line < 0 ||
        game->dialogue_line >= object->dialogue_count)
        return -1;
    line = object->dialogue[game->dialogue_line];
    if (strncmp(line, "PIP:", 4u) == 0) return 0;
    if (strncmp(line, "MO:", 3u) == 0) return 1;
    if (strncmp(line, "DOT:", 4u) == 0) return 2;
    if (strncmp(line, "BERYL:", 6u) == 0 || strcmp(object->id, "beryl") == 0)
        return 3;
    return -1;
}

static ki_td_rgba8 dialogue_portrait_image(const game_state *game,
                                           const game_graphics *graphics)
{
    int portrait = dialogue_portrait_column(game);
    if (portrait >= 0) {
        int expression = game->dialogue_line > 0 ? 1 : 0;
        return game_graphics_cell(graphics, GAME_GRAPHICS_PORTRAITS,
                                  expression, portrait);
    }
    return game_graphics_cell(graphics, GAME_GRAPHICS_ITEMS_EFFECTS, 3, 0);
}

static void draw_frame_accents(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const game_state *game,
                               const game_graphics *graphics)
{
    float alpha = game->high_contrast ? 0.42f : 0.72f;
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 1,
                          12.0f, 7.0f, 296, 13, alpha);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 0,
                          8.0f, 6.0f, 19, 19, alpha);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 2,
                          293.0f, 6.0f, 19, 19, alpha);
}

static void draw_complete(ki_td_soft_renderer *renderer,
                          const ki_td_view *view,
                          const game_graphics *graphics,
                          const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    kilix_ui_style outer =
        game_ui_style(palette, palette->background, palette->accent);
    kilix_ui_style inner =
        game_ui_style(palette, palette->panel, palette->wall);
    outer.panel_alpha = 0.96f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){35, 44, 250, 116},
                        &outer, NULL);
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){39, 48, 242, 108},
                        &inner, NULL);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          39.0f, 48.0f, 242, 108, 0.28f);
    text_at(canvas, view, 91.0f, 55.0f, "MAPLE LOOP SAVED", palette->accent, 2);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 0, 6,
                          55.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 1, 6,
                          112.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 2, 6,
                          169.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 3, 6,
                          226.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_ITEMS_EFFECTS, 3, 6,
                          253.0f, 54.0f, 20, 21, 1.0f);
    text_at(canvas, view, 65.0f, 125.0f,
            "THE MAILBOXES DEMAND A RECOUNT.", palette->text, 1);
    text_at(canvas, view, 81.0f, 143.0f,
            "ENTER REMINISCES // Q QUITS", palette->text, 1);
}

static void draw_cinematic(ki_td_soft_renderer *renderer,
                           const ki_td_view *view,
                           const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette,
                           const pleb_input_system *input)
{
    const game_cinematic_def *cinematic =
        game_cinematic(game->cinematic_index);
    ki_td_rgba8 image =
        game_graphics_cinematic(graphics, game->cinematic_index);
    kilix_ui_style deck =
        game_ui_style(palette, palette->background, palette->accent);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char heading[64];
    char prompt[160];
    float width = (float)view->logical_width;
    float height = (float)view->logical_height;
    bool full_screen = view->logical_width >= GAME_LOGICAL_WIDTH;
    float deck_x = full_screen ? 12.0f : 0.0f;
    float deck_y = full_screen ? height - 150.0f : 180.0f;
    float deck_width = full_screen ? width - 24.0f : width;
    float deck_height = full_screen ? 138.0f : height - deck_y;
    float text_x = full_screen ? 24.0f : 8.0f;
    float heading_y = full_screen ? deck_y + 10.0f : 184.0f;
    float caption_y = full_screen ? deck_y + 34.0f : 198.0f;
    float prompt_y = full_screen ? height - 34.0f : 228.0f;
    size_t wrap_width = full_screen ? 69u : 48u;

    if (ki_td_rgba8_is_valid(&image)) {
        game_render_image(renderer, view, 0.0f, 0.0f, &image,
                          (int)width,
                          (int)(width * (float)image.height / (float)image.width),
                          1.0f);
    } else {
        kilix_ui_style fallback =
            game_ui_style(palette, palette->panel, palette->wall);
        kilix_ui_draw_panel(
            renderer, view, (ki_td_rect){0, 0, (int)width, (int)height},
            &fallback, NULL);
        text_at(canvas, view,
                full_screen ? 168.0f : 88.0f,
                full_screen ? 126.0f : 85.0f,
                "ILLUSTRATION UNAVAILABLE",
                palette->text, 1);
    }

    deck.panel_alpha = full_screen ? 0.94f : 1.0f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){
            (int)deck_x, (int)deck_y, (int)deck_width, (int)deck_height},
        &deck, NULL);
    (void)snprintf(heading, sizeof heading, "%02d/%02d // %s",
                   game->cinematic_index + 1, GAME_CINEMATIC_COUNT,
                   cinematic ? cinematic->title : "MISSING RECOLLECTION");
    text_at(canvas, view, text_x, heading_y,
            heading, palette->accent, 1);
    (void)wrapped_text_at(
        canvas, view, text_x, caption_y, 11.0f,
        cinematic ? cinematic->caption :
        "The recollection has temporarily misplaced its picture.",
        wrap_width, 3u, palette->text);
    pleb_input_prompt(
        input, game->mode, false, prompt, sizeof prompt);
    (void)wrapped_text_at(canvas, view, full_screen ? 24.0f : 22.0f,
                          prompt_y, 18.0f, prompt, 56u, 1u, palette->text);
}

static void draw_campaign_effect(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    const pleb_input_system *input)
{
    float alpha;
    if (!game || game->campaign_effect_ticks <= 0) return;
    alpha = 0.08f +
        (float)(game->campaign_effect_ticks % 4) * 0.06f;
    if (game->campaign_effect == PLEB_CAMPAIGN_EFFECT_FADE)
        game_render_rect(
            renderer, view, 0.0f, 0.0f,
            (float)view->logical_width,
            (float)view->logical_height,
            palette->background, alpha);
    else if (game->campaign_effect == PLEB_CAMPAIGN_EFFECT_PULSE) {
        alpha = pleb_accessibility_effect_alpha(
            input ? &input->accessibility.settings : NULL,
            alpha);
        if (alpha <= 0.0f) return;
        game_render_rect(
            renderer, view, 4.0f, 4.0f,
            (float)view->logical_width - 8.0f,
            (float)view->logical_height - 8.0f,
            palette->accent, alpha);
    }
}

static void draw_input_overlay(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_input_system *input,
    const render_palette *palette)
{
    kilix_ui_style style;
    sr_canvas *canvas;
    char label[160];
    const char *device;
    int row;
    if (!renderer || !view || !game || !input || !palette ||
        input->overlay_page == PLEB_INPUT_OVERLAY_CLOSED)
        return;
    style = game_ui_style(palette, palette->panel, palette->accent);
    style.panel_alpha = game->high_contrast ? 1.0f : 0.98f;
    kilix_ui_draw_panel(
        renderer, view, (ki_td_rect){18, 20, 284, 200},
        &style, NULL);
    canvas = ki_td_soft_canvas(renderer);
    device =
        input->active_device == PLEB_INPUT_CONTROLLER ?
        (input->controller_connected ?
         input->controller_name : "CONTROLLER") :
        "KEYBOARD";
    if (input->overlay_page == PLEB_INPUT_OVERLAY_SYSTEM) {
        (void)snprintf(
            label, sizeof label, "SYSTEM // %.38s", device);
        text_at(canvas, view, 69.0f, 29.0f,
                label, palette->accent, 2);
        for (row = 0; row < PLEB_INPUT_SYSTEM_MENU_COUNT; ++row) {
            bool selected = row == input->system_cursor;
            (void)snprintf(
                label, sizeof label, "%c %-36s",
                selected ? '>' : ' ',
                pleb_input_system_menu_name(row));
            text_at(
                canvas, view, 44.0f,
                53.0f + (float)row * 14.0f,
                label,
                selected ? palette->accent : palette->text, 1);
        }
        text_at(
            canvas, view, 30.0f, 185.0f,
            input->controller_connected ?
            "PAD LIVE // LAST INPUT CHOOSES PROMPTS" :
            "PAD WAITING // HOT-PLUG IS AUTOMATIC",
            palette->text, 1);
        text_at(
            canvas, view, 30.0f, 198.0f,
            input->active_device == PLEB_INPUT_CONTROLLER ?
            "PAD UP/DOWN  A SELECT  B/START CLOSE" :
            "UP/DOWN  ENTER SELECT  ESC/F1 CLOSE",
            palette->text, 1);
    } else if (input->overlay_page ==
               PLEB_INPUT_OVERLAY_BINDINGS) {
        text_at(canvas, view, 72.0f, 27.0f,
                "REMAP CONTROLS", palette->accent, 2);
        text_at(
            canvas, view, 30.0f, 44.0f,
            pleb_localization_mode() == PLEB_LOCALE_PSEUDO ?
            "ACTION // K1 // K2 // PAD" :
            "ACTION                         K1       K2       PAD",
            palette->text, 1);
        for (row = 0; row < 12; ++row) {
            int action = input->binding_scroll + row;
            char first[20];
            char second[20];
            char controller[20];
            char first_field[24];
            char second_field[24];
            char controller_field[24];
            bool selected;
            if (action >= PLEB_INPUT_REMAPPABLE_COUNT) break;
            selected = action == input->binding_cursor;
            pleb_input_binding_label(
                input, (pleb_input_action)action, 0,
                first, sizeof first);
            pleb_input_binding_label(
                input, (pleb_input_action)action, 1,
                second, sizeof second);
            pleb_input_binding_label(
                input, (pleb_input_action)action, 2,
                controller, sizeof controller);
            (void)snprintf(
                first_field, sizeof first_field,
                input->binding_column == 0 && selected ?
                "[%.9s]" : " %.9s ", first);
            (void)snprintf(
                second_field, sizeof second_field,
                input->binding_column == 1 && selected ?
                "[%.9s]" : " %.9s ", second);
            (void)snprintf(
                controller_field, sizeof controller_field,
                input->binding_column == 2 && selected ?
                "[%.9s]" : " %.9s ", controller);
            if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
                (void)snprintf(
                    label, sizeof label,
                    "%c %s // K1 %s // K2 %s // PAD %s",
                    selected ? '>' : ' ',
                    pleb_input_action_name(
                        (pleb_input_action)action),
                    first, second, controller);
            else
                (void)snprintf(
                    label, sizeof label,
                    "%c %-27.27s %-11.11s %-11.11s %-11.11s",
                    selected ? '>' : ' ',
                    pleb_input_action_name(
                        (pleb_input_action)action),
                    first_field, second_field, controller_field);
            text_at(
                canvas, view, 27.0f,
                56.0f + (float)row * 10.0f,
                label,
                selected ? palette->accent : palette->text, 1);
        }
        (void)snprintf(
            label, sizeof label, "%.76s", input->status);
        if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO) {
            (void)wrapped_text_at(
                canvas, view, 20.0f, 174.0f, 10.0f,
                label, 54u, 2u, palette->accent);
            (void)wrapped_text_at(
                canvas, view, 20.0f, 195.0f, 9.0f,
                input->active_device == PLEB_INPUT_CONTROLLER ?
                "PAD UD:MOVE LR:COLUMN A:BIND Y:RESET B:BACK START:CLOSE" :
                "UD:MOVE LR:COLUMN ENTER:BIND DEL:RESET ESC:BACK F1:CLOSE",
                54u, 2u, palette->text);
        } else
            text_at(
                canvas, view, 30.0f, 194.0f,
                input->active_device == PLEB_INPUT_CONTROLLER ?
                "PAD CHOOSE  LR COLUMN  A CAPTURE  Y RESET  B BACK  START CLOSE" :
                "UD CHOOSE LR COLUMN ENTER CAPTURE DELETE RESET ESC BACK F1 CLOSE",
                palette->text, 1);
        if (input->capture)
            text_at(
                canvas, view,
                pleb_localization_mode() == PLEB_LOCALE_PSEUDO ?
                20.0f : 56.0f,
                pleb_localization_mode() == PLEB_LOCALE_PSEUDO ?
                216.0f : 207.0f,
                input->binding_column == 2 ?
                "WAITING FOR CONTROLLER INPUT..." :
                "WAITING FOR KEYBOARD INPUT...",
                palette->accent, 1);
    } else {
        text_at(canvas, view, 65.0f, 27.0f,
                "ACCESSIBILITY", palette->accent, 2);
        /* All thirteen settings plus Restore and Back fit at once:
         * nine-unit rows, with a small gap before the two actions. */
        for (row = 0; row < PLEB_INPUT_ACCESS_VISIBLE_ROWS; ++row) {
            int option = input->accessibility_scroll + row;
            char value[32] = "";
            const char *name;
            bool selected;
            if (option >= PLEB_INPUT_ACCESS_MENU_COUNT) break;
            selected = option == input->accessibility_cursor;
            if (option < PLEB_ACCESSIBILITY_OPTION_COUNT) {
                name = pleb_accessibility_option_name(
                    (pleb_accessibility_option)option);
                pleb_accessibility_option_value(
                    &input->accessibility.settings,
                    (pleb_accessibility_option)option,
                    value, sizeof value);
            } else if (option ==
                       PLEB_ACCESSIBILITY_OPTION_COUNT) {
                name = "Restore accessibility defaults";
            } else {
                name = "Back to system menu";
            }
            if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
                (void)snprintf(
                    label, sizeof label,
                    "%c %s // %s",
                    selected ? '>' : ' ', name, value);
            else
                (void)snprintf(
                    label, sizeof label,
                    "%c %-34.34s %14.14s",
                    selected ? '>' : ' ', name, value);
            text_at(
                canvas, view, 30.0f,
                45.0f + (float)row * 9.0f +
                    (option >= PLEB_ACCESSIBILITY_OPTION_COUNT ? 3.0f : 0.0f),
                label,
                selected ? palette->accent : palette->text, 1);
        }
        (void)snprintf(
            label, sizeof label, "%.76s", input->status);
        if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO) {
            (void)wrapped_text_at(
                canvas, view, 20.0f, 183.0f, 10.0f,
                label, 54u, 1u, palette->accent);
            (void)wrapped_text_at(
                canvas, view, 20.0f, 193.0f, 9.0f,
                input->active_device == PLEB_INPUT_CONTROLLER ?
                "PAD UD:MOVE LR:CHANGE A:SET B:BACK START:CLOSE" :
                "UD:MOVE LR:CHANGE ENTER:SET ESC:BACK F1:CLOSE",
                54u, 2u, palette->text);
            text_at(
                canvas, view, 20.0f, 211.0f,
                "ALL CAMPAIGNS // SAVED NOW",
                palette->text, 1);
        } else {
            text_at(
                canvas, view, 30.0f, 185.0f,
                label, palette->accent, 1);
            text_at(
                canvas, view, 30.0f, 196.0f,
                input->active_device == PLEB_INPUT_CONTROLLER ?
                "PAD UD CHOOSE  LR CHANGE  A CHANGE  B BACK  START CLOSE" :
                "UD CHOOSE  LR CHANGE  ENTER CHANGE  ESC BACK  F1 CLOSE",
                palette->text, 1);
            text_at(
                canvas, view, 30.0f, 207.0f,
                "SETTINGS APPLY TO EVERY CAMPAIGN AND SAVE IMMEDIATELY",
                palette->text, 1);
        }
    }
}

static bool battle_action_label(const char *source, char *label,
                                size_t label_size)
{
    const char *separator;
    size_t length;
    size_t index;
    if (!source || !label || label_size == 0u) return false;
    separator = strchr(source, ':');
    if (!separator) return false;
    length = (size_t)(separator - source);
    while (length > 0u && source[length - 1u] == ' ') length--;
    if (length == 0u || length + 1u > label_size || length > 36u)
        return false;
    for (index = 0u; index < length; ++index) {
        char character = source[index];
        bool letter =
            (character >= 'A' && character <= 'Z') ||
            (character >= 'a' && character <= 'z');
        if (!letter && character != ' ' && character != '\'' &&
            character != '-')
            return false;
    }
    (void)memcpy(label, source, length);
    label[length] = '\0';
    if (strstr(label, "PHYS") || strstr(label, "ABIL") ||
        strstr(label, "SHIELD") || strstr(label, "COUNTER") ||
        strstr(label, "REFLECT") || strstr(label, "DISPEL") ||
        strcmp(label, "DEFENSE") == 0)
        return false;
    return true;
}

static void concise_battle_message(const game_state *game,
                                   char *message, size_t message_size)
{
    const char *source;
    char action[40];
    size_t length;
    const char *cut;
    if (!game || !message || message_size == 0u) return;
    message[0] = '\0';
    if (game->standard_attack_ticks > 0 &&
        game->standard_attack_actor >= 0 &&
        game->standard_attack_actor < PLEB_PARTY_COUNT &&
        game->standard_attack_target >= 0 &&
        game->standard_attack_target < game->enemy_count) {
        const pleb_enemy_def *enemy = pleb_enemy(
            game->enemies[game->standard_attack_target].kind);
        (void)snprintf(
            message, message_size, "%s attacks %s!",
            game_custom_party_name(game, game->standard_attack_actor),
            enemy ? enemy->name : "the enemy");
        return;
    }
    if (game->enemy_attack_ticks > 0 &&
        game->enemy_attack_actor >= 0 &&
        game->enemy_attack_actor < game->enemy_count &&
        game->enemy_attack_target >= 0 &&
        game->enemy_attack_target < PLEB_PARTY_COUNT) {
        const pleb_enemy_def *enemy = pleb_enemy(
            game->enemies[game->enemy_attack_actor].kind);
        (void)snprintf(
            message, message_size, "%s attacks %s!",
            enemy ? enemy->name : "The enemy",
            game_custom_party_name(game, game->enemy_attack_target));
        return;
    }
    source = game->battle_log_count > 0 ?
             game->battle_log[0] : game->message;
    if (!source || source[0] == '\0') {
        (void)snprintf(message, message_size, "Choose an action.");
        return;
    }
    if (strncmp(source, "DEFENSE:", 8u) == 0) {
        (void)snprintf(
            message, message_size, "The party's defenses respond.");
        return;
    }
    {
        const char *arrival = strstr(source, " arrives with ");
        if (arrival && arrival > source) {
            size_t name_length = (size_t)(arrival - source);
            if (name_length > 32u) name_length = 32u;
            (void)snprintf(
                message, message_size, "%.*s blocks the way!",
                (int)name_length, source);
            return;
        }
    }
    if (battle_action_label(source, action, sizeof action)) {
        if (strstr(source, "MISS"))
            (void)snprintf(
                message, message_size, "%s missed.", action);
        else if (strstr(source, "RESIST"))
            (void)snprintf(
                message, message_size, "%s was resisted.", action);
        else if (strstr(source, "APPLIED"))
            (void)snprintf(
                message, message_size, "%s took effect.", action);
        else if (strstr(source, "HEAL") ||
                 strstr(source, "REVIV") ||
                 strstr(source, "RECOVER"))
            (void)snprintf(
                message, message_size, "%s helped the party.", action);
        else if (strstr(source, "HIT") ||
                 strstr(source, "HP") ||
                 strstr(source, "CRIT"))
            (void)snprintf(
                message, message_size, "%s connected.", action);
        else
            (void)snprintf(message, message_size, "%s!", action);
        return;
    }
    if (strstr(source, "PHYS") || strstr(source, "ABIL") ||
        strstr(source, "roll ") || strstr(source, "RES=") ||
        strstr(source, "A-SHIELD") || strchr(source, '>')) {
        (void)snprintf(message, message_size, "The action resolves.");
        return;
    }
    length = strlen(source);
    cut = strstr(source, " // ");
    if (cut && (size_t)(cut - source) < length)
        length = (size_t)(cut - source);
    cut = strchr(source, '(');
    if (cut && (size_t)(cut - source) < length)
        length = (size_t)(cut - source);
    cut = strchr(source, ';');
    if (cut && (size_t)(cut - source) < length)
        length = (size_t)(cut - source);
    while (length > 0u && source[length - 1u] == ' ') length--;
    if (length == 0u) {
        (void)snprintf(message, message_size, "The action resolves.");
        return;
    }
    (void)snprintf(
        message, message_size, "%.*s",
        (int)(length < message_size - 1u ?
              length : message_size - 1u), source);
}

static ki_td_view centered_legacy_view(
    const ki_td_view *view, float magnify);

static void draw_full_battle_motif(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_battle_visual_def *visual,
    const render_palette *palette)
{
    float phase;
    float alpha;
    int index;
    if (!renderer || !view || !game || !visual || !palette) return;
    phase = game->reduced_motion ? 0.0f :
            (float)(game->tick % UINT32_C(32));
    /* Decoration recedes under high contrast; the battle readouts drawn
     * over it are the information the review cares about. */
    alpha = game->high_contrast ? 0.09f : 0.22f;
    switch (visual->motif) {
    case PLEB_BATTLE_MOTIF_RINGS:
        for (index = 0; index < 8; ++index) {
            float radius =
                16.0f + (float)index * 18.0f + phase * 0.22f;
            ki_td_soft_fill_ellipse(
                renderer, view, 240.0f, 83.0f,
                radius, radius * 0.42f,
                (index & 1) != 0 ? palette->accent : palette->text,
                alpha * 0.30f);
        }
        break;
    case PLEB_BATTLE_MOTIF_RAILS:
        for (index = 0; index < 11; ++index) {
            float y =
                12.0f + (float)index * 15.0f + phase * 0.12f;
            ki_td_soft_line(
                renderer, view, -18.0f, y, 498.0f, y - 34.0f,
                (index & 1) != 0 ? 3.0f : 1.0f,
                (index & 1) != 0 ? palette->accent : palette->text,
                alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_FORMS:
        for (index = 0; index < 10; ++index) {
            float x = 14.0f + (float)index * 49.0f;
            float y =
                18.0f + (float)((index * 29) % 92) +
                phase * 0.08f;
            game_render_rect(
                renderer, view, x, y, 34.0f, 24.0f,
                palette->text, alpha * 0.24f);
            ki_td_soft_line(
                renderer, view, x + 5.0f, y + 8.0f,
                x + 28.0f, y + 8.0f, 1.0f,
                palette->accent, alpha);
            ki_td_soft_line(
                renderer, view, x + 5.0f, y + 15.0f,
                x + 23.0f, y + 15.0f, 1.0f,
                palette->accent, alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_WEATHER:
        for (index = 0; index < 20; ++index) {
            float x =
                8.0f + (float)index * 25.0f + phase * 0.18f;
            float y = 8.0f + (float)((index * 31) % 130);
            ki_td_soft_line(
                renderer, view, x, y, x - 10.0f, y + 23.0f,
                (index % 3) == 0 ? 3.0f : 1.0f,
                (index % 3) == 0 ? palette->accent : palette->text,
                alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_SIGNAL:
        ki_td_soft_line(
            renderer, view, 240.0f, 4.0f, 240.0f, 151.0f,
            3.0f, palette->accent, alpha);
        for (index = 0; index < 8; ++index) {
            float span =
                26.0f + (float)index * 31.0f + phase * 0.18f;
            float y = 22.0f + (float)index * 16.0f;
            ki_td_soft_line(
                renderer, view, 240.0f, 75.0f,
                240.0f - span, y, 1.0f,
                palette->text, alpha);
            ki_td_soft_line(
                renderer, view, 240.0f, 75.0f,
                240.0f + span, y, 1.0f,
                palette->text, alpha);
        }
        break;
    case PLEB_BATTLE_MOTIF_TIDE:
        for (index = 0; index < 9; ++index) {
            float y = 9.0f + (float)index * 17.0f;
            int segment;
            for (segment = 0; segment < 15; ++segment) {
                float x =
                    -12.0f + (float)segment * 34.0f +
                    phase * 0.14f;
                float crest =
                    ((segment + index) & 1) != 0 ? 7.0f : -7.0f;
                ki_td_soft_line(
                    renderer, view, x, y,
                    x + 17.0f, y + crest, 1.0f,
                    (index & 1) != 0 ?
                    palette->accent : palette->text, alpha);
                ki_td_soft_line(
                    renderer, view, x + 17.0f, y + crest,
                    x + 34.0f, y, 1.0f,
                    (index & 1) != 0 ?
                    palette->accent : palette->text, alpha);
            }
        }
        break;
    default:
        break;
    }
}

static int full_battle_enemy_pose(const game_state *game, int index)
{
    const pleb_enemy_state *enemy;
    if (!game || index < 0 || index >= game->enemy_count) return 0;
    enemy = &game->enemies[index];
    if (enemy->hp <= 0 ||
        enemy->condition == PLEB_ENEMY_SURRENDERED)
        return 3;
    if (game->enemy_attack_ticks > 0 &&
        game->enemy_attack_actor == index)
        return 1;
    if (game->flash_ticks > 0 && game->target_enemy == index)
        return 2;
    if (!game->reduced_motion &&
        (game->tick / UINT32_C(18)) % UINT32_C(2) != 0u)
        return 1;
    return 0;
}

static void full_battle_enemy_layout(
    const game_state *game, int index,
    float *x, float *y, int *size)
{
    int count = game && game->enemy_count > 0 ?
                game->enemy_count : 1;
    int enemy_size =
        count == 1 ? 126 : count == 2 ? 116 : 104;
    float spacing =
        count == 1 ? 0.0f : count == 2 ? 176.0f : 166.0f;
    float total_width =
        (float)enemy_size + (float)(count - 1) * spacing;
    if (x)
        *x = ((float)GAME_LOGICAL_WIDTH - total_width) * 0.5f +
             (float)index * spacing;
    if (y)
        *y = count == 1 ? 34.0f :
             42.0f + (float)(index & 1) * 5.0f;
    if (size) *size = enemy_size;
}

static void draw_full_battle_enemy(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const render_palette *palette, int index)
{
    const pleb_enemy_state *enemy;
    const pleb_enemy_def *definition;
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[40];
    float x;
    float y;
    int size;
    int pose;
    bool pseudo =
        pleb_localization_mode() == PLEB_LOCALE_PSEUDO;
    if (!game || index < 0 || index >= game->enemy_count) return;
    enemy = &game->enemies[index];
    definition = pleb_enemy(enemy->kind);
    full_battle_enemy_layout(game, index, &x, &y, &size);
    pose = full_battle_enemy_pose(game, index);
    if (index == game->target_enemy) {
        float pulse =
            game->reduced_motion ? 0.0f :
            (float)((game->tick / UINT32_C(5)) % UINT32_C(3));
        uint32_t bracket =
            game->high_contrast ? palette->text : palette->accent;
        ki_td_soft_line(
            renderer, view, x - 4.0f - pulse, y + 8.0f,
            x + 10.0f, y + 8.0f, 2.0f, bracket, 0.96f);
        ki_td_soft_line(
            renderer, view, x - 4.0f - pulse, y + 8.0f,
            x - 4.0f - pulse, y + 22.0f,
            2.0f, bracket, 0.96f);
        ki_td_soft_line(
            renderer, view, x + (float)size + 4.0f + pulse, y + 8.0f,
            x + (float)size - 10.0f, y + 8.0f,
            2.0f, bracket, 0.96f);
        ki_td_soft_line(
            renderer, view, x + (float)size + 4.0f + pulse, y + 8.0f,
            x + (float)size + 4.0f + pulse, y + 22.0f,
            2.0f, bracket, 0.96f);
    }
    if (!draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_ENEMIES,
            enemy_art_row(enemy->kind), pose, x, y, size, size,
            enemy->condition == PLEB_ENEMY_SURRENDERED ?
            0.54f : 1.0f)) {
        ki_td_soft_fill_circle(
            renderer, view,
            x + (float)size * 0.5f,
            y + (float)size * 0.5f,
            (float)size * 0.34f, palette->enemy, 1.0f);
    }
    {
        /* Names wrap onto two centred lines rather than being cut off;
         * the column width is the spacing between enemies. */
        uint32_t color = index == game->target_enemy ?
                         palette->accent : palette->text;
        size_t columns = game->enemy_count <= 1 ? 40u :
                         game->enemy_count == 2 ? 21u : 19u;
        const char *name = definition ? definition->name : "Enemy";
        char lines[2][40];
        size_t length;
        if (pseudo) columns = columns * 3u / 4u;
        (void)snprintf(label, sizeof label, "%s", name);
        length = strlen(label);
        lines[1][0] = '\0';
        if (length <= columns) {
            (void)snprintf(lines[0], sizeof lines[0], "%s", label);
        } else {
            size_t split = 0u;
            for (size_t cursor = 1u; cursor < length; ++cursor)
                if (label[cursor] == ' ' && cursor <= columns &&
                    (split == 0u ||
                     labs((long)cursor - (long)length / 2) <
                         labs((long)split - (long)length / 2)))
                    split = cursor;
            if (split == 0u) split = columns;
            (void)snprintf(lines[0], sizeof lines[0], "%.*s", (int)split,
                           label);
            (void)snprintf(lines[1], sizeof lines[1], "%.*s",
                           (int)columns,
                           label + split + (label[split] == ' ' ? 1 : 0));
        }
        for (int line = 0; line < 2 && lines[line][0]; ++line)
            text_at(canvas, view,
                    x + (float)size * 0.5f -
                    (float)sr_text_width(lines[line], 1) *
                        text_pixel_scale(view) / (2.0f * view->scale),
                    lines[1][0] ? 168.0f + (float)line * 16.0f : 174.0f,
                    lines[line], color, 1);
    }
}

static int full_battle_party_slot(const game_state *game,
                                  int member_index)
{
    int member;
    int slot = 0;
    if (!game || member_index < 0 ||
        member_index >= PLEB_PARTY_COUNT)
        return -1;
    if ((game->joined_mask &
         (UINT32_C(1) << (unsigned int)member_index)) == 0u)
        return -1;
    for (member = 0; member < member_index; ++member)
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) != 0u)
            slot++;
    return slot;
}

static void draw_full_battle_party_card(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    int member_index, int slot)
{
    const pleb_party_member *member = &game->party[member_index];
    pleb_vital_state vital =
        game_member_vital_state(game, member_index);
    bool hit =
        game->enemy_attack_ticks > 0 &&
        game->enemy_attack_target == member_index;
    const char *condition =
        vital == PLEB_VITAL_READY ?
        game_condition_name(member->condition) :
        game_vital_state_name(vital);
    kilix_ui_style style =
        game_ui_style(
            palette, palette->panel,
            hit ? palette->hazard :
            member_index == game->active_member ?
            palette->accent : palette->wall);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[32];
    float x = 8.0f + (float)slot * 124.0f;
    uint32_t hp_color =
        vital == PLEB_VITAL_READY ?
        palette->text : palette->hazard;
    style.panel_alpha =
        game->high_contrast ? 1.0f : 0.94f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){(int)x, 354, 118, 86},
        &style, NULL);
    (void)snprintf(
        label, sizeof label, "%c%.9s",
        member_index == game->active_member ? '>' : ' ',
        game_custom_party_name(game, member_index));
    text_at_visible(
        canvas, view, x + 6.0f, 362.0f,
        label,
        member_index == game->active_member ?
        palette->accent : palette->text, 1);
    if (hit) {
        (void)snprintf(
            label, sizeof label,
            game->enemy_attack_damage > 0 ?
            "-%d" : "BLOCK",
            game->enemy_attack_damage);
        text_at_visible(
            canvas, view, x + 76.0f, 362.0f,
            label, palette->hazard, 1);
    }
    (void)snprintf(
        label, sizeof label, "HP %03d>%03d",
        member->hp, member->target_hp);
    text_at_visible(
        canvas, view, x + 6.0f, 380.0f,
        label, hp_color, 1);
    draw_rolling_bar(
        renderer, view, x + 6.0f, 398.0f, 106.0f,
        member, palette);
    (void)snprintf(
        label, sizeof label, "PP %02d/%02d",
        member->pp, member->max_pp);
    text_at_visible(
        canvas, view, x + 6.0f, 408.0f,
        label, palette->text, 1);
    (void)snprintf(
        label, sizeof label, "%.10s",
        member->guarding ? "GUARD" : condition);
    text_at_visible(
        canvas, view, x + 6.0f, 425.0f,
        label,
        member->guarding ? palette->accent : hp_color, 1);
}

static void compact_battle_binding(
    const pleb_input_system *input, pleb_input_action action,
    char compact[8])
{
    char binding[24];
    int column =
        input && input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0;
    const char *source;
    if (column == 0)
        pleb_input_play_key_label(input, action, binding, sizeof binding);
    else
        pleb_input_binding_label(input, action, column, binding, sizeof binding);
    source = strncmp(binding, "PAD ", 4u) == 0 ?
             binding + 4 : binding;
    if (strcmp(source, "ENTER") == 0)
        source = "ENT";
    else if (strcmp(source, "ESCAPE") == 0)
        source = "ESC";
    else if (strcmp(source, "SPACE") == 0)
        source = "SPC";
    (void)snprintf(compact, 8u, "%.4s", source);
}

static void draw_full_battle_commands(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_input_system *input,
    const render_palette *palette)
{
    static const pleb_input_action actions[PLEB_COMMAND_COUNT] = {
        PLEB_INPUT_USE, PLEB_INPUT_PSI,
        PLEB_INPUT_ITEM, PLEB_INPUT_TALK,
        PLEB_INPUT_GUARD, PLEB_INPUT_ROLE,
        PLEB_INPUT_CANCEL, PLEB_INPUT_AUTO
    };
    static const char *const captions[PLEB_COMMAND_COUNT] = {
        "BASH", "PSI", "GOODS", "TALK",
        "GUARD", "ROLE", "RUN", "AUTO"
    };
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[40];
    int command;
    style.panel_alpha =
        game->high_contrast ? 1.0f : 0.94f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){8, 280, 496, 66},
        &style, NULL);
    for (command = 0; command < PLEB_COMMAND_COUNT; ++command) {
        char binding[8];
        int column = command % 4;
        int row = command / 4;
        float x = 16.0f + (float)column * 124.0f;
        float y = 291.0f + (float)row * 28.0f;
        uint32_t color =
            command == PLEB_COMMAND_AUTO && game->auto_battle ?
            palette->accent : palette->text;
        compact_battle_binding(
            input, actions[command], binding);
        (void)snprintf(
            label, sizeof label, "%-4s %.5s",
            binding, captions[command]);
        text_at(canvas, view, x, y, label, color, 1);
    }
}

static void draw_full_battle_timing(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette)
{
    float x = 346.0f;
    float width = 108.0f;
    float marker = x + width * timing_marker(game);
    game_render_rect(
        renderer, view, x, 258.0f, width, 6.0f,
        palette->wall, 0.94f);
    if (game->timing_pattern == PLEB_TIMING_DOUBLE) {
        game_render_rect(
            renderer, view, x + 23.0f, 258.0f,
            game->timing_assist ? 16.0f : 10.0f, 6.0f,
            palette->accent, 1.0f);
        game_render_rect(
            renderer, view, x + 74.0f, 258.0f,
            game->timing_assist ? 16.0f : 10.0f, 6.0f,
            palette->accent, 1.0f);
    } else {
        game_render_rect(
            renderer, view, x + 47.0f, 258.0f,
            game->timing_assist ? 18.0f : 12.0f, 6.0f,
            palette->accent, 1.0f);
    }
    ki_td_soft_line(
        renderer, view, marker, 255.0f, marker, 267.0f,
        2.0f, palette->text, 1.0f);
}

static void draw_full_battle_effects(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game,
    const render_palette *palette)
{
    float source_x;
    float source_y;
    float target_x;
    float target_y;
    float path_x;
    float path_y;
    float progress;
    float halo;
    /* The attack language carries who is hitting whom.  Reduced motion
     * holds it still instead of pulsing, and high contrast strengthens the
     * mark rather than leaving it to a faint tint. */
    float mark_alpha = game->high_contrast ? 0.36f : 0.30f;
    if (game->standard_attack_ticks > 0 &&
        game->standard_attack_target >= 0 &&
        game->standard_attack_target < game->enemy_count) {
        float x;
        float y;
        int size;
        full_battle_enemy_layout(
            game, game->standard_attack_target, &x, &y, &size);
        target_x = x + (float)size * 0.5f;
        target_y = y + (float)size * 0.45f;
        halo = game->reduced_motion ? 22.0f :
               18.0f + (float)(game->standard_attack_ticks % 4) * 3.0f;
        ki_td_soft_fill_circle(
            renderer, view, target_x, target_y,
            halo, palette->accent, mark_alpha);
        /* High contrast crosses the mark rather than flooding it: the
         * struck enemy has to stay legible underneath. */
        if (game->high_contrast)
            ki_td_soft_line(
                renderer, view,
                target_x - 18.0f, target_y - 12.0f,
                target_x + 18.0f, target_y + 12.0f,
                5.0f, palette->hazard, 1.0f);
        ki_td_soft_line(
            renderer, view,
            target_x - 18.0f, target_y + 12.0f,
            target_x + 18.0f, target_y - 12.0f,
            game->high_contrast ? 5.0f : 4.0f,
            palette->text, game->high_contrast ? 1.0f : 0.90f);
    }
    if (game->enemy_attack_ticks <= 0 ||
        game->enemy_attack_actor < 0 ||
        game->enemy_attack_actor >= game->enemy_count)
        return;
    {
        float x;
        float y;
        int size;
        full_battle_enemy_layout(
            game, game->enemy_attack_actor, &x, &y, &size);
        source_x = x + (float)size * 0.5f;
        source_y = y + (float)size * 0.52f;
    }
    if (game->enemy_attack_target == -2) {
        target_x = 468.0f;
        target_y = 188.0f;
    } else {
        int slot = full_battle_party_slot(
            game, game->enemy_attack_target);
        if (slot < 0) return;
        target_x = 67.0f + (float)slot * 124.0f;
        target_y = 392.0f;
    }
    progress =
        (float)(PLEB_ENEMY_ATTACK_TICKS -
                game->enemy_attack_ticks + 3) / 9.0f;
    if (progress > 1.0f) progress = 1.0f;
    if (progress < 0.0f) progress = 0.0f;
    /* Reduced motion parks the bolt on its landing point: the path and the
     * victim still read, only the travel is removed. */
    if (game->reduced_motion) progress = 1.0f;
    path_x = target_x;
    path_y = target_y;
    if (target_y > 200.0f && target_y > source_y) {
        float panel_edge =
            (200.0f - source_y) / (target_y - source_y);
        if (panel_edge < 0.0f) panel_edge = 0.0f;
        if (panel_edge > 1.0f) panel_edge = 1.0f;
        path_x = source_x + (target_x - source_x) * panel_edge;
        path_y = 200.0f;
    }
    ki_td_soft_line(
        renderer, view, source_x, source_y,
        path_x, path_y, game->high_contrast ? 6.0f : 4.0f,
        UINT32_C(0x140b12), game->high_contrast ? 0.94f : 0.72f);
    ki_td_soft_line(
        renderer, view, source_x, source_y,
        path_x, path_y, game->high_contrast ? 3.0f : 2.0f,
        palette->hazard, 0.98f);
    ki_td_soft_fill_circle(
        renderer, view,
        source_x + (path_x - source_x) * progress,
        source_y + (path_y - source_y) * progress,
        game->high_contrast ? 6.5f : 5.0f, palette->text, 1.0f);
}

static void draw_full_encounter_transition(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_input_system *input,
    const render_palette *palette)
{
    sr_canvas *canvas;
    kilix_ui_style card;
    char cue[64];
    float alpha;
    int index;
    if (!renderer || !view || !game || !palette ||
        game->transition_ticks <= 0)
        return;
    alpha = (float)game->transition_ticks / 12.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    /* Reduced motion keeps the whole dwell at a settled opacity: the
     * advantage card is the only place the player learns why the battle
     * opened favoured or ambushed, so it is held still, not shortened. */
    if (game->reduced_motion) alpha = 1.0f;
    canvas = ki_td_soft_canvas(renderer);
    if (game->encounter_advantage == PLEB_ADVANTAGE_PARTY) {
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, (float)GAME_LOGICAL_HEIGHT,
            palette->accent, alpha * 0.28f);
        if (!game->reduced_motion)
            for (index = 0; index < 12; ++index) {
                float edge_x =
                    (float)(index % 6) * 96.0f;
                float edge_y =
                    index < 6 ? 0.0f : (float)GAME_LOGICAL_HEIGHT;
                ki_td_soft_line(
                    renderer, view, (float)GAME_LOGICAL_WIDTH * 0.5f, (float)GAME_LOGICAL_HEIGHT * 0.5f,
                    edge_x, edge_y, index % 3 == 0 ? 7.0f : 3.0f,
                    palette->accent, alpha * 0.62f);
            }
        ki_td_soft_fill_circle(
            renderer, view, (float)GAME_LOGICAL_WIDTH * 0.5f, (float)GAME_LOGICAL_HEIGHT * 0.5f,
            24.0f + (1.0f - alpha) * 44.0f,
            palette->text, alpha * 0.20f);
    } else if (game->encounter_advantage == PLEB_ADVANTAGE_ENEMY) {
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, (float)GAME_LOGICAL_HEIGHT,
            palette->hazard, alpha * 0.32f);
        if (!game->reduced_motion)
            for (index = -2; index < 11; ++index) {
                float x =
                    (float)index * 54.0f +
                    (12.0f - (float)game->transition_ticks) * 9.0f;
                ki_td_soft_line(
                    renderer, view, x, -12.0f,
                    x + 126.0f, (float)GAME_LOGICAL_HEIGHT + 12.0f,
                    index % 3 == 0 ? 12.0f : 5.0f,
                    palette->hazard, alpha * 0.66f);
            }
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, 12.0f,
            palette->text, alpha * 0.72f);
        game_render_rect(
            renderer, view, 0.0f, (float)GAME_LOGICAL_HEIGHT - 12.0f, (float)GAME_LOGICAL_WIDTH, 12.0f,
            palette->text, alpha * 0.72f);
    } else {
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, (float)GAME_LOGICAL_HEIGHT,
            palette->panel, alpha * 0.32f);
        if (!game->reduced_motion)
            for (index = 0; index < 12; ++index) {
                float x = (float)index * 40.0f;
                float height =
                    (float)GAME_LOGICAL_HEIGHT * 0.5f * alpha *
                    ((index & 1) != 0 ? 0.82f : 1.0f);
                game_render_rect(
                    renderer, view, x, 0.0f, 20.0f, height,
                    palette->wall, alpha * 0.56f);
                game_render_rect(
                    renderer, view, x + 20.0f, (float)GAME_LOGICAL_HEIGHT - height,
                    20.0f, height,
                    palette->accent, alpha * 0.42f);
            }
        ki_td_soft_fill_ellipse(
            renderer, view, (float)GAME_LOGICAL_WIDTH * 0.5f, (float)GAME_LOGICAL_HEIGHT * 0.5f,
            54.0f + (1.0f - alpha) * 90.0f,
            18.0f + (1.0f - alpha) * 32.0f,
            palette->accent, alpha * 0.18f);
    }
    card = game_ui_style(
        palette, palette->background,
        game->encounter_advantage == PLEB_ADVANTAGE_ENEMY ?
        palette->hazard : palette->accent);
    card.panel_alpha = game->high_contrast ? 1.0f : 0.92f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){108, 188, 296, 72},
        &card, NULL);
    pleb_accessibility_encounter_cue(
        input ? &input->accessibility.settings : NULL,
        game->encounter_advantage, cue, sizeof cue);
    text_at(
        canvas, view, 128.0f, 199.0f,
        cue, palette->text, 2);
    text_at(
        canvas, view, 128.0f, 233.0f,
        game_encounter_advantage_name(game->encounter_advantage),
        palette->accent, 1);
}

static void draw_full_field_transition(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    bool debug_overlay)
{
    const pleb_area_def *area;
    sr_canvas *canvas;
    kilix_ui_style card;
    const char *heading;
    const char *caption;
    float alpha;
    float cover;
    bool instant;
    int index;
    if (!renderer || !view || !game || !palette ||
        game->transition_ticks <= 0)
        return;
    area = pleb_area(game->area);
    if (!area) return;
    canvas = ki_td_soft_canvas(renderer);
    alpha = (float)game->transition_ticks / 12.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    instant =
        game->transition_ticks <= 5 &&
        game->last_battle_outcome == PLEB_BATTLE_OUTCOME_VICTORY;
    heading = instant ? "INSTANT WIN" : area->name;
    /* Ordinary play reads the plain result line; the progression
     * arithmetic is only surfaced with the debug overlay. */
    caption = area->location;
    if (instant)
        caption =
            debug_overlay && game->message_detail[0] != '\0' ?
            game->message_detail : game->message;
    if (game->reduced_motion) {
        /* Reduced motion drops the wipe and the radiating burst, not the
         * arrival itself: a still card holds the destination or the
         * instant result for the whole dwell. */
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, (float)GAME_LOGICAL_HEIGHT,
            palette->background, instant ? 0.44f : 0.76f);
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, 4.0f,
            palette->accent, 0.92f);
        game_render_rect(
            renderer, view, 0.0f, (float)GAME_LOGICAL_HEIGHT - 4.0f, (float)GAME_LOGICAL_WIDTH, 4.0f,
            palette->accent, 0.92f);
    } else if (instant) {
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, (float)GAME_LOGICAL_HEIGHT,
            palette->accent, alpha * 0.18f);
        for (index = 0; index < 10; ++index) {
            float x = 24.0f + (float)index * 48.0f;
            ki_td_soft_line(
                renderer, view, (float)GAME_LOGICAL_WIDTH * 0.5f, (float)GAME_LOGICAL_HEIGHT * 0.5f,
                x, (index & 1) != 0 ? 0.0f : (float)GAME_LOGICAL_HEIGHT,
                2.0f, palette->accent, alpha * 0.42f);
        }
    } else {
        cover = (float)GAME_LOGICAL_WIDTH * 0.5f * alpha;
        game_render_rect(
            renderer, view, 0.0f, 0.0f, cover, (float)GAME_LOGICAL_HEIGHT,
            palette->background, 0.98f);
        game_render_rect(
            renderer, view, (float)GAME_LOGICAL_WIDTH - cover, 0.0f,
            cover, (float)GAME_LOGICAL_HEIGHT,
            palette->background, 0.98f);
        game_render_rect(
            renderer, view, cover - 5.0f, 0.0f, 5.0f, (float)GAME_LOGICAL_HEIGHT,
            palette->accent, alpha * 0.84f);
        game_render_rect(
            renderer, view, (float)GAME_LOGICAL_WIDTH - cover, 0.0f,
            5.0f, (float)GAME_LOGICAL_HEIGHT,
            palette->accent, alpha * 0.84f);
    }
    if (!game->reduced_motion && game->transition_ticks < 4) return;
    card = game_ui_style(
        palette, palette->background, palette->accent);
    card.panel_alpha = game->high_contrast ? 1.0f : 0.92f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){40, 170, 432, 108},
        &card, NULL);
    text_at(
        canvas, view, 56.0f, 182.0f,
        heading, palette->accent, 2);
    (void)wrapped_text_at(
        canvas, view, 56.0f, 222.0f, 10.0f,
        caption, 50u, 2u, palette->text);
}

/* ------------------------------------------------------------------ */
/* Feedback effects (state in game->fx, see game_fx.c)                 */

static void front_text_centered(sr_canvas *canvas, const ki_td_view *view,
                                float center_x, float y, const char *text,
                                uint32_t color, int scale, bool outline);

static bool fx_motion_allowed(const game_state *game)
{
    return !game->reduced_motion;
}

static float fx_enemy_jolt(const game_state *game, int enemy)
{
    if (!fx_motion_allowed(game)) return 0.0f;
    for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index) {
        const pleb_fx_popup *popup = &game->fx.popups[index];
        if (popup->active && !popup->on_party && popup->slot == enemy &&
            popup->age < 6u &&
            (popup->kind == PLEB_FX_DAMAGE ||
             popup->kind == PLEB_FX_BIG_DAMAGE))
            return ((popup->age & 1u) ? -1.0f : 1.0f) *
                   (float)(6u - popup->age) * 1.2f;
    }
    return 0.0f;
}

static void fx_shake_offset(const game_state *game, float *dx, float *dy)
{
    *dx = 0.0f;
    *dy = 0.0f;
    if (!fx_motion_allowed(game) || game->fx.shake == 0u) return;
    *dx = ((game->fx.shake & 1u) ? 1.0f : -1.0f) *
          (float)game->fx.shake * 0.55f;
    *dy = ((game->fx.shake & 2u) ? 1.0f : -1.0f) *
          (float)game->fx.shake * 0.30f;
}

static ki_td_view fx_offset_view(const ki_td_view *view, float dx, float dy)
{
    ki_td_view shifted = *view;
    shifted.origin_x += (int)lroundf(dx * view->scale);
    shifted.origin_y += (int)lroundf(dy * view->scale);
    return shifted;
}

static void fx_popup_text(const pleb_fx_popup *popup, char *text,
                          size_t size, uint32_t *color)
{
    switch ((pleb_fx_kind)popup->kind) {
    case PLEB_FX_BIG_DAMAGE:
        (void)snprintf(text, size, "%d!", popup->value);
        *color = UINT32_C(0xffb347);
        break;
    case PLEB_FX_HEAL:
        (void)snprintf(text, size, "+%d", popup->value);
        *color = UINT32_C(0x7dff9b);
        break;
    case PLEB_FX_HURT:
        (void)snprintf(text, size, "-%d", popup->value);
        *color = UINT32_C(0xff7a7a);
        break;
    case PLEB_FX_MISS:
        (void)snprintf(text, size, "%s", "MISS");
        *color = UINT32_C(0xc9c1e0);
        break;
    default:
        (void)snprintf(text, size, "%d", popup->value);
        *color = UINT32_C(0xfff3c4);
        break;
    }
}

static void draw_fx_sparks(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const game_state *game,
                           float x, float y, unsigned int age, bool big)
{
    float fade;
    if (!fx_motion_allowed(game) || age >= 7u) return;
    fade = 1.0f - (float)age / 7.0f;
    for (int ray = 0; ray < 8; ++ray) {
        float angle = (float)ray * 0.785398f + (float)(game->fx.serial % 7u);
        float inner = 6.0f + (float)age * (big ? 5.0f : 4.0f);
        float outer = inner + (big ? 14.0f : 10.0f) - (float)age;
        ki_td_soft_line(renderer, view, x + cosf(angle) * inner,
                        y + sinf(angle) * inner, x + cosf(angle) * outer,
                        y + sinf(angle) * outer, big ? 3.0f : 2.0f,
                        big ? UINT32_C(0xffc46b) : UINT32_C(0xfff3c4),
                        0.9f * fade);
    }
    ki_td_soft_fill_circle(renderer, view, x, y,
                           (big ? 14.0f : 10.0f) * fade,
                           UINT32_C(0xffffff), 0.35f * fade);
}

static void draw_fx_popup(sr_canvas *canvas, const ki_td_view *view,
                          const pleb_fx_popup *popup, float x, float y)
{
    char text[24];
    uint32_t color = 0u;
    float t = (float)popup->age / (float)PLEB_FX_POPUP_LIFE;
    float rise = 28.0f * (1.0f - (1.0f - t) * (1.0f - t));
    int scale = popup->kind == PLEB_FX_MISS ? 1 : 2;
    fx_popup_text(popup, text, sizeof text, &color);
    front_text_centered(canvas, view, x, y - rise, text, color, scale, true);
}

static void draw_battle_fx(ki_td_soft_renderer *renderer,
                           const ki_td_view *scene, const ki_td_view *view,
                           const game_state *game)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    for (int index = 0; index < PLEB_FX_POPUP_SLOTS; ++index) {
        const pleb_fx_popup *popup = &game->fx.popups[index];
        if (!popup->active) continue;
        if (popup->on_party) {
            int slot = full_battle_party_slot(game, popup->slot);
            if (slot < 0) continue;
            draw_fx_popup(canvas, view, popup,
                          67.0f + (float)slot * 124.0f, 336.0f);
        } else if (popup->slot >= 0 && popup->slot < game->enemy_count) {
            float x;
            float y;
            int size;
            full_battle_enemy_layout(game, popup->slot, &x, &y, &size);
            if (popup->kind != PLEB_FX_MISS && popup->kind != PLEB_FX_HEAL)
                draw_fx_sparks(renderer, scene, game,
                               x + (float)size * 0.5f,
                               y + (float)size * 0.45f, popup->age,
                               popup->kind == PLEB_FX_BIG_DAMAGE);
            draw_fx_popup(canvas, scene, popup, x + (float)size * 0.5f,
                          y - 4.0f);
        }
    }
}

static void draw_fx_banner(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const game_state *game)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char text[96];
    unsigned int age;
    float slide;
    if (game->fx.banner == 0u || game->fx.banner_member < 0 ||
        game->fx.banner_member >= PLEB_PARTY_COUNT)
        return;
    age = PLEB_FX_BANNER_LIFE - game->fx.banner;
    slide = !fx_motion_allowed(game) || age >= 8u ? 0.0f :
            (float)(8u - age) * 6.0f;
    game_render_rect(renderer, view, 96.0f, 58.0f - slide, 320.0f, 44.0f,
                     UINT32_C(0x1d1433), 0.90f);
    game_render_rect(renderer, view, 96.0f, 58.0f - slide, 320.0f, 3.0f,
                     UINT32_C(0xffb07a), 1.0f);
    game_render_rect(renderer, view, 96.0f, 99.0f - slide, 320.0f, 3.0f,
                     UINT32_C(0xffb07a), 1.0f);
    (void)snprintf(text, sizeof text, "%.18s REACHED LEVEL %d",
                   game_custom_party_name(game, game->fx.banner_member),
                   game->fx.banner_level);
    front_text_centered(canvas, view, 256.0f, 64.0f - slide, "LEVEL UP!",
                        UINT32_C(0xffe6b0), 1, true);
    front_text_centered(canvas, view, 256.0f, 81.0f - slide, text,
                        UINT32_C(0xe9dcff), 1, false);
}

static void draw_fx_confetti(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, const game_state *game)
{
    static const uint32_t colors[5] = {
        UINT32_C(0xff8a5c), UINT32_C(0xffe6b0), UINT32_C(0x7dd3ff),
        UINT32_C(0xb98cff), UINT32_C(0x7dff9b)
    };
    unsigned int age;
    if (game->fx.confetti == 0u || !fx_motion_allowed(game)) return;
    age = PLEB_FX_CONFETTI_LIFE - game->fx.confetti;
    for (uint32_t index = 0u; index < 46u; ++index) {
        uint32_t hash = (index + 1u) * UINT32_C(2246822519) ^
                        game->fx.serial * UINT32_C(3266489917);
        float x = (float)(hash % 512u) +
                  sinf((float)age * 0.2f + (float)index) * 6.0f;
        float y = -10.0f + (float)age * (3.0f + (float)((hash >> 9) % 5u)) -
                  (float)((hash >> 14) % 60u);
        float fade = game->fx.confetti < 12u ?
                     (float)game->fx.confetti / 12.0f : 1.0f;
        float wide = ((age + index) & 4u) ? 6.0f : 2.0f;
        if (y < -4.0f || y > 448.0f) continue;
        game_render_rect(renderer, view, x, y, wide, 8.0f - wide * 0.5f,
                         colors[index % 5u], 0.95f * fade);
    }
}

static void draw_field_dust(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, const game_state *game,
                            float camera_x, float camera_y)
{
    if (!fx_motion_allowed(game)) return;
    for (int index = 0; index < PLEB_FX_DUST_SLOTS; ++index) {
        const pleb_fx_dust *dust = &game->fx.dust[index];
        float t;
        float x;
        float y;
        if (!dust->active) continue;
        t = (float)dust->age / (float)PLEB_FX_DUST_LIFE;
        x = (((float)dust->x + 0.5f) * FIELD_TILE_SIZE - camera_x) *
            GAME_FIELD_TO_UI;
        y = (((float)dust->y + 0.92f) * FIELD_TILE_SIZE - camera_y) *
            GAME_FIELD_TO_UI;
        for (int puff = -1; puff <= 1; puff += 2)
            ki_td_soft_fill_circle(renderer, view,
                                   x + (float)puff * (3.0f + t * 7.0f),
                                   y - t * 5.0f, 2.0f + t * 4.0f,
                                   UINT32_C(0xe8dccb), 0.45f * (1.0f - t));
    }
}

static bool draw_full_battle_screen(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const pleb_input_system *input, const render_palette *palette)
{
    const pleb_group_def *encounter =
        pleb_group(game->encounter_group);
    const pleb_battle_visual_def *visual = encounter ?
        pleb_battle_visual(encounter->visual_profile) : NULL;
    ki_td_rgba8 backdrop = game_graphics_backdrop(
        graphics, visual ? (int)visual->environment :
        area_environment(game->area));
    kilix_ui_style message_style =
        game_ui_style(palette, palette->panel, palette->wall);
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char message[192];
    char status[128];
    int member;
    int enemy;
    int slot = 0;
    bool debug_overlay = input && input->debug_overlay;
    bool role_menu = game->mode == GAME_MODE_ROLE;
    ki_td_view overlay_view;
    ki_td_view scene;
    float shake_x;
    float shake_y;
    ki_td_soft_clear(renderer, palette->background);
    ki_td_rgba8 composed = game_graphics_battle_backdrop(
        graphics, visual ? (int)visual->environment : area_environment(game->area),
        game->high_contrast);
    if (ki_td_rgba8_is_valid(&composed) && view->scale >= 1.0f &&
        view->scale == floorf(view->scale)) {
        game_render_image(renderer, view, 0.0f, 0.0f, &composed,
                          composed.width, composed.height, 1.0f);
    } else {
        if (ki_td_rgba8_is_valid(&backdrop))
            game_render_image(
                renderer, view, 0.0f, 0.0f,
                &backdrop, GAME_LOGICAL_WIDTH, GAME_LOGICAL_HEIGHT,
                game->high_contrast ? 0.58f : 0.92f);
        game_render_rect(
            renderer, view, 0.0f, 0.0f, (float)GAME_LOGICAL_WIDTH, 274.0f,
            palette->background,
            game->high_contrast ? 0.50f : 0.34f);
    }
    draw_full_battle_motif(
        renderer, view, game, visual, palette);
    fx_shake_offset(game, &shake_x, &shake_y);
    scene = fx_offset_view(view, shake_x, shake_y);
    for (enemy = 0; enemy < game->enemy_count; ++enemy) {
        ki_td_view enemy_view = fx_offset_view(
            &scene, fx_enemy_jolt(game, enemy), 0.0f);
        draw_full_battle_enemy(
            renderer, &enemy_view, game, graphics, palette, enemy);
    }
    draw_full_battle_effects(
        renderer, &scene, game, palette);
    message_style.panel_alpha =
        game->high_contrast ? 1.0f : 0.94f;
    if (!role_menu) {
        kilix_ui_draw_panel(
            renderer, view,
            (ki_td_rect){8, 202, 496, 70},
            &message_style, NULL);
        concise_battle_message(game, message, sizeof message);
        (void)wrapped_text_at(canvas, view, 18.0f, 212.0f, 18.0f,
                              message, 58u, 1u, palette->text);
        (void)snprintf(
            status, sizeof status,
            "ROUND %d  //  %.18s  //  %s",
            game->battle_round,
            game_custom_party_name(game, game->active_member),
            game->auto_battle ? "AUTO" :
            game_encounter_advantage_name(game->encounter_advantage));
        text_at(
            canvas, view, 18.0f, 236.0f,
            status, palette->accent, 1);
        text_at(
            canvas, view, 280.0f, 253.0f,
            game->timing_assist ? "ASSIST" : "TIMING",
            palette->text, 1);
        draw_full_battle_timing(
            renderer, view, game, palette);
    }
    draw_full_battle_commands(
        renderer, view, game, input, palette);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)member)) == 0u)
            continue;
        draw_full_battle_party_card(
            renderer, view, game, palette, member, slot);
        slot++;
    }
    draw_battle_fx(renderer, &scene, view, game);
    draw_fx_banner(renderer, view, game);
    if (role_menu) {
        ki_td_view role_view = centered_legacy_view(view, 1.0f);
        draw_role(renderer, &role_view, game, graphics, palette);
    }
    if (debug_overlay) {
        const pleb_enemy_state *target =
            game->target_enemy >= 0 &&
            game->target_enemy < game->enemy_count ?
            &game->enemies[game->target_enemy] : NULL;
        kilix_ui_style debug_style =
            game_ui_style(
                palette, palette->background, palette->hazard);
        debug_style.panel_alpha = 0.92f;
        kilix_ui_draw_panel(
            renderer, view,
            (ki_td_rect){8, 8, 280, 30},
            &debug_style, NULL);
        (void)snprintf(
            status, sizeof status,
            "DEBUG  G%d  TARGET %d  HP %d/%d  MOOD %d",
            game->encounter_group, game->target_enemy + 1,
            target ? target->hp : 0,
            target ? target->max_hp : 0,
            target ? target->mood : 0);
        text_at(
            canvas, view, 16.0f, 15.0f,
            status, palette->hazard, 1);
        (void)snprintf(
            status, sizeof status,
            "ORDER %d/%d  FIELD %08x  %.48s",
            game->action_order_cursor, game->action_order_count,
            (unsigned int)game->field_encounter_mask,
            game->message);
        text_at(
            canvas, view, 16.0f, 27.0f,
            status, palette->text, 1);
    }
    draw_full_encounter_transition(
        renderer, view, game, input, palette);
    draw_campaign_effect(
        renderer, view, game, palette, input);
    overlay_view = centered_legacy_view(
        view,
        pleb_accessibility_panel_scale(
            input ? &input->accessibility.settings : NULL));
    draw_input_overlay(
        renderer, &overlay_view, game, input, palette);
    return finish_render(renderer);
}

static ki_td_view centered_legacy_view(
    const ki_td_view *view, float magnify)
{
    ki_td_view legacy = *view;
    if (!(magnify > 0.0f)) magnify = 1.0f;
    magnify *= 1.4f;
    if (magnify > (float)view->logical_width / 320.0f * 0.97f)
        magnify = (float)view->logical_width / 320.0f * 0.97f;
    if (magnify > (float)view->logical_height / 240.0f * 0.97f)
        magnify = (float)view->logical_height / 240.0f * 0.97f;
    legacy.logical_width = 320;
    legacy.logical_height = 240;
    legacy.scale = view->scale * magnify;
    legacy.origin_x += (int)(
        ((float)view->logical_width - 320.0f * magnify) *
        0.5f * view->scale + 0.5f);
    legacy.origin_y += (int)(
        ((float)view->logical_height - 240.0f * magnify) *
        0.5f * view->scale + 0.5f);
    legacy.offset_x = 0;
    legacy.offset_y = 0;
    return legacy;
}

static const char *field_interaction_verb(pleb_object_kind kind)
{
    switch (kind) {
    case PLEB_OBJECT_NPC: return "TALK";
    case PLEB_OBJECT_DOOR: return "ENTER";
    case PLEB_OBJECT_PHONE: return "CALL";
    case PLEB_OBJECT_PROP: return "CHECK";
    case PLEB_OBJECT_SHOP: return "SHOP";
    case PLEB_OBJECT_SERVICE: return "ASK";
    case PLEB_OBJECT_BOSS: return "FACE";
    case PLEB_OBJECT_ENDING: return "LISTEN";
    }
    return "ACT";
}

/* The interaction cue belongs to the thing it describes, so the panel rides
 * just above the object's own cell and only falls back to the top edge when
 * the object is crowded against one.  A player then learns what is
 * interactive by looking at the world instead of at a corner of the frame. */
static void draw_full_field_prompt(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const pleb_input_system *input,
    const render_palette *palette, float camera_x, float camera_y)
{
    int object_index = pleb_object_near_state(
        game->area, game->player_x, game->player_y,
        game->object_flags);
    const pleb_object_def *object = pleb_object(object_index);
    kilix_ui_style style;
    char binding[24];
    char label[64];
    int anchor_x = 0;
    int anchor_y = 0;
    bool below;
    float prompt_y;
    float pointer_x;
    char visible[PLEB_LOCALIZATION_VISIBLE_BYTES];
    const char *resolved;
    bool complete;
    float prompt_width = 126.0f;
    float prompt_x;
    float measured_width;
    int column =
        input && input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0;
    if (!object) return;
    pleb_input_binding_label(
        input, PLEB_INPUT_CONFIRM, column,
        binding, sizeof binding);
    if (strcmp(binding, field_interaction_verb(object->kind)) == 0)
        (void)snprintf(
            label, sizeof label, "%s", binding);
    else
        (void)snprintf(
            label, sizeof label, "%s  %s",
            binding, field_interaction_verb(object->kind));
    resolved = pleb_localization_visible(
        label, visible, sizeof visible, &complete);
    if (!complete) resolved = label;
    measured_width =
        (float)(sr_text_width(resolved, 1) + 2) *
            text_pixel_scale(view) / view->scale +
        24.0f;
    if (measured_width > prompt_width)
        prompt_width = measured_width;
    if (prompt_width > 456.0f)
        prompt_width = 456.0f;
    if (!pleb_object_position(
            object, game->object_flags, &anchor_x, &anchor_y)) {
        anchor_x = object->x;
        anchor_y = object->y;
    }
    /* The party stands beside whatever it is reading, so the panel is put
     * on the far side of the object.  The cue then labels the object rather
     * than covering the people looking at it. */
    below = game->player_y <= anchor_y;
    pointer_x =
        (((float)anchor_x + 0.5f) * FIELD_TILE_SIZE - camera_x) *
        GAME_FIELD_TO_UI;
    prompt_y =
        (((float)anchor_y + 0.86f) * FIELD_TILE_SIZE - camera_y) *
        GAME_FIELD_TO_UI + (below ? 14.0f : -70.0f);
    prompt_x = pointer_x - prompt_width * 0.5f;
    if (prompt_x < 12.0f) prompt_x = 12.0f;
    if (prompt_x > (float)GAME_LOGICAL_WIDTH - 12.0f - prompt_width)
        prompt_x = (float)GAME_LOGICAL_WIDTH - 12.0f - prompt_width;
    if (prompt_y < 12.0f) prompt_y = 12.0f;
    if (prompt_y > GAME_LOGICAL_HEIGHT - 36.0f)
        prompt_y = GAME_LOGICAL_HEIGHT - 36.0f;
    if (pointer_x < prompt_x + 10.0f) pointer_x = prompt_x + 10.0f;
    if (pointer_x > prompt_x + prompt_width - 10.0f)
        pointer_x = prompt_x + prompt_width - 10.0f;
    style = game_ui_style(palette, palette->panel, palette->accent);
    style.panel_alpha = 0.90f;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){
            (int)prompt_x, (int)prompt_y, (int)prompt_width, 24},
        &style, NULL);
    ki_td_soft_line(
        renderer, view, pointer_x,
        below ? prompt_y : prompt_y + 24.0f, pointer_x,
        below ? prompt_y - 7.0f : prompt_y + 31.0f,
        2.0f, palette->accent, 0.90f);
    text_at(
        ki_td_soft_canvas(renderer), view,
        prompt_x + 12.0f, prompt_y + 8.0f, label, palette->text, 1);
}

/* Save results have to reach the player without a persistent HUD, so they
 * ride the same contextual panel language as the interaction prompt and
 * fade out on their own. The leading mark is a shape, not a colour: a tick
 * confirms, a bar-and-dot warns. */
static void draw_full_field_notice(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const render_palette *palette,
    float camera_x, float camera_y)
{
    kilix_ui_style style;
    char visible[PLEB_LOCALIZATION_VISIBLE_BYTES];
    const char *resolved;
    uint32_t mark;
    bool complete;
    float alpha = 1.0f;
    float width;
    float x;
    float y;
    float player_x;
    float player_y;
    float pointer_x;
    float target_y;
    float mark_x;
    float mark_y;
    bool below;
    if (game->notice_ticks <= 0 || game->notice[0] == '\0' ||
        game->mode != GAME_MODE_WORLD)
        return;
    if (game->notice_ticks < GAME_NOTICE_FADE_TICKS)
        alpha = (float)game->notice_ticks /
                (float)GAME_NOTICE_FADE_TICKS;
    resolved = pleb_localization_visible(
        game->notice, visible, sizeof visible, &complete);
    if (!complete) resolved = game->notice;
    width =
        (float)(sr_text_width(resolved, 1) + 2) *
            text_pixel_scale(view) / view->scale +
        56.0f;
    if (width > 440.0f) width = 440.0f;
    field_display_position(game, &player_x, &player_y);
    pointer_x = ((player_x + 0.5f) * FIELD_TILE_SIZE - camera_x) *
                GAME_FIELD_TO_UI;
    target_y = ((player_y + 0.86f) * FIELD_TILE_SIZE - camera_y) *
               GAME_FIELD_TO_UI;
    below = target_y - FIELD_CHARACTER_SIZE * GAME_FIELD_TO_UI - 34.0f < 12.0f;
    y = below ? target_y + 14.0f :
                target_y - FIELD_CHARACTER_SIZE * GAME_FIELD_TO_UI - 34.0f;
    if (y < 12.0f) y = 12.0f;
    if (y > GAME_LOGICAL_HEIGHT - 38.0f)
        y = GAME_LOGICAL_HEIGHT - 38.0f;
    x = pointer_x - width * 0.5f;
    if (x < 12.0f) x = 12.0f;
    if (x > (float)GAME_LOGICAL_WIDTH - 12.0f - width) x = (float)GAME_LOGICAL_WIDTH - 12.0f - width;
    if (pointer_x < x + 10.0f) pointer_x = x + 10.0f;
    if (pointer_x > x + width - 10.0f)
        pointer_x = x + width - 10.0f;
    mark = game->notice_alert ? palette->hazard : palette->accent;
    style = game_ui_style(palette, palette->panel, mark);
    style.panel_alpha = (game->high_contrast ? 0.98f : 0.92f) * alpha;
    kilix_ui_draw_panel(
        renderer, view,
        (ki_td_rect){(int)x, (int)y, (int)width, 26},
        &style, NULL);
    ki_td_soft_line(
        renderer, view, pointer_x,
        below ? y : y + 26.0f,
        pointer_x,
        below ? y - 7.0f : y + 33.0f,
        2.0f, mark, alpha);
    mark_x = x + 18.0f;
    mark_y = y + 13.0f;
    if (game->notice_alert) {
        ki_td_soft_fill_circle(
            renderer, view, mark_x, mark_y, 9.0f, mark, alpha);
        game_render_rect(
            renderer, view, mark_x - 1.5f, mark_y - 6.0f, 3.0f, 7.0f,
            palette->background, alpha);
        game_render_rect(
            renderer, view, mark_x - 1.5f, mark_y + 3.0f, 3.0f, 3.0f,
            palette->background, alpha);
    } else {
        ki_td_soft_line(
            renderer, view, mark_x - 5.0f, mark_y,
            mark_x - 1.0f, mark_y + 5.0f, 3.0f, mark, alpha);
        ki_td_soft_line(
            renderer, view, mark_x - 1.0f, mark_y + 5.0f,
            mark_x + 6.0f, mark_y - 6.0f, 3.0f, mark, alpha);
    }
    text_at_visible(
        ki_td_soft_canvas(renderer), view,
        x + 32.0f, y + 9.0f, resolved, palette->text, 1);
}

/* The field dialogue uses an 8x8 raster face, derived at draw time from
 * the SDK's public-domain fixed font. Adjacent source rows are combined so
 * punctuation and thin strokes survive; no image allocation is needed. */
static void dialogue_text_at(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    int x, int y, const char *text, uint32_t color, int scale)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int screen_x = ki_td_screen_x(view, (float)x);
    int screen_y = ki_td_screen_y(view, (float)y);
    pleb_localization_audit_text_metrics(
        canvas->w, canvas->h, screen_x, screen_y, text, scale, false, 8, 8);
    for (size_t letter = 0u; text[letter] != '\0'; ++letter) {
        const uint8_t *glyph = sr_font_glyph((unsigned char)text[letter]);
        for (int row = 0; row < 8; ++row) {
            unsigned bits = (unsigned)(glyph[row * 2] | glyph[row * 2 + 1]);
            for (int column = 0; column < 8; ++column)
                if ((bits & (128u >> (unsigned)column)) != 0u)
                    game_render_rect(renderer, view,
                        (float)(x + ((int)letter * 8 + column) * scale),
                        (float)(y + row * scale),
                        (float)scale, (float)scale, color, 1.0f);
        }
    }
}

/* Dialogue is measured in the pixels actually available inside the fitted
 * frame. The complete message determines its height even during typewriter
 * reveal, so neither the panel nor its portrait jumps as letters appear. */
static void draw_field_dialogue(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const game_state *game, const game_graphics *graphics,
    const pleb_input_system *input, const render_palette *palette)
{
    ki_td_view pixels = *view;
    ki_td_rgba8 portrait = dialogue_portrait_image(game, graphics);
    kilix_ui_style style =
        game_ui_style(palette, palette->panel, palette->accent);
    pleb_text_block complete = {0};
    pleb_text_block revealed = {0};
    char message[PLEB_ACCESSIBILITY_REVEAL_BYTES];
    char binding[24];
    char prompt[64];
    int width = (int)((float)view->logical_width * view->scale);
    int height = (int)((float)view->logical_height * view->scale);
    int font = width / GAME_NATIVE_WIDTH;
    int padding;
    int margin;
    int portrait_size;
    int text_x;
    int panel_height;
    int panel_y;
    int line_height;
    size_t columns;
    if (font < 1) font = 1;
    pixels.scale = 1.0f;
    pixels.logical_width = width;
    pixels.logical_height = height;
    padding = 6 * font;
    margin = 8 * font;
    portrait_size = ki_td_rgba8_is_valid(&portrait) ? 32 * font : 0;
    line_height = 10 * font;
    text_x = margin + padding + (portrait_size ? portrait_size + padding : 0);
    columns = width > margin + padding + text_x ?
        (size_t)((width - margin - padding - text_x) / (8 * font)) : 1u;
    if (columns < 1u) columns = 1u;
    (void)pleb_localization_wrap(game->message, columns, &complete);
    panel_height = (int)complete.line_count * line_height;
    if (panel_height < portrait_size) panel_height = portrait_size;
    panel_height += padding * 2 + 14 * font;
    if (panel_height > height - margin * 2 && portrait_size > 0) {
        portrait_size = 0;
        text_x = margin + padding;
        columns = width > margin + padding + text_x ?
            (size_t)((width - margin - padding - text_x) / (8 * font)) : 1u;
        if (columns < 1u) columns = 1u;
        (void)pleb_localization_wrap(game->message, columns, &complete);
        panel_height = (int)complete.line_count * line_height +
                       padding * 2 + 14 * font;
    }
    panel_y = height - margin - panel_height;
    style.panel_alpha = 1.0f;
    kilix_ui_draw_panel(renderer, &pixels,
                       (ki_td_rect){margin, panel_y,
                                    width - margin * 2, panel_height},
                       &style, NULL);
    if (portrait_size > 0)
        kilix_ui_draw_portrait(renderer, &pixels,
            (ki_td_rect){margin + padding, panel_y + padding,
                         portrait_size, portrait_size}, &portrait, 1.0f);
    pleb_accessibility_visible_message(
        input ? &input->accessibility : NULL,
        game, message, sizeof message);
    (void)pleb_localization_wrap(message, columns, &revealed);
    for (size_t line = 0u; line < revealed.line_count; ++line)
        dialogue_text_at(renderer, &pixels, text_x,
                         panel_y + padding + (int)line * line_height,
                         revealed.lines[line], palette->text, font);
    pleb_input_binding_label(input, PLEB_INPUT_CONFIRM,
        input && input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0,
        binding, sizeof binding);
    (void)snprintf(prompt, sizeof prompt, "%s  NEXT", binding);
    dialogue_text_at(renderer, &pixels, text_x,
                     height - margin - padding - 8 * font,
                     prompt, palette->accent, font);
}

static bool draw_full_field_screen(
    ki_td_soft_renderer *renderer, const ki_td_view *ui_view,
    const game_state *game, const game_graphics *graphics,
    const pleb_input_system *input, const render_palette *palette,
    const char *input_prompt, int effect_offset_x, int effect_offset_y)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    bool debug_overlay = input && input->debug_overlay;
    (void)input_prompt;
    float camera_x = 0.0f;
    float camera_y = 0.0f;
    ki_td_view overlay_view;
    ki_td_soft_clear(renderer, palette->background);
    draw_large_field_world(
        renderer, ui_view, game, graphics, palette,
        debug_overlay, effect_offset_x, effect_offset_y,
        &camera_x, &camera_y);
    draw_field_dust(renderer, ui_view, game, camera_x, camera_y);
    if (game->mode == GAME_MODE_DIALOGUE) {
        draw_field_dialogue(renderer, ui_view, game, graphics, input, palette);
    } else {
        draw_full_field_prompt(
            renderer, ui_view, game, input, palette,
            camera_x, camera_y);
    }
    if (debug_overlay) {
        kilix_ui_style debug_style =
            game_ui_style(palette, palette->background, palette->hazard);
        char debug[160];
        debug_style.panel_alpha = 0.90f;
        kilix_ui_draw_panel(
            renderer, ui_view,
            (ki_td_rect){8, 8, 300, 31},
            &debug_style, NULL);
        (void)snprintf(
            debug, sizeof debug,
            "DEBUG  AREA %d  CELL %d,%d  CAMERA %.0f,%.0f",
            game->area, game->player_x, game->player_y,
            camera_x, camera_y);
        text_at(
            canvas, ui_view, 16.0f, 15.0f,
            debug, palette->hazard, 1);
        (void)snprintf(
            debug, sizeof debug, "%.72s", game->message);
        text_at(
            canvas, ui_view, 16.0f, 27.0f,
            debug, palette->text, 1);
    }
    draw_full_field_notice(
        renderer, ui_view, game, palette, camera_x, camera_y);
    draw_fx_confetti(renderer, ui_view, game);
    draw_fx_banner(renderer, ui_view, game);
    draw_full_field_transition(
        renderer, ui_view, game, palette, debug_overlay);
    draw_campaign_effect(
        renderer, ui_view, game, palette, input);
    overlay_view = centered_legacy_view(
        ui_view,
        pleb_accessibility_panel_scale(
            input ? &input->accessibility.settings : NULL));
    draw_input_overlay(
        renderer, &overlay_view, game, input, palette);
    return finish_render(renderer);
}

bool game_render_with_input(
    ki_td_soft_renderer *renderer, const game_state *game,
    const game_graphics *graphics, const pleb_input_system *input)
{
    ki_td_view ui_view;
    ki_td_view world_view;
    ki_td_view full_view;
    sr_canvas *canvas;
    render_palette palette;
    char status[160];
    char message[192];
    char visible_message[PLEB_ACCESSIBILITY_REVEAL_BYTES];
    char input_prompt[192];
    char hp_status[PLEB_PARTY_COUNT][24] = {{0}};
    char bond_status[PLEB_PARTY_COUNT][12] = {{0}};
    char guest_status[32] = "";
    const pleb_area_def *area;
    kilix_ui_style frame_style;
    kilix_ui_style header_style;
    kilix_ui_style status_style;
    int world_offset_x = 0;
    int world_offset_y = 0;
    int index;
    bool pseudo =
        pleb_localization_mode() == PLEB_LOCALE_PSEUDO;
    bool debug_overlay = input && input->debug_overlay;
    bool legacy_status;
    bool contextual_modal =
        game->mode == GAME_MODE_INVENTORY ||
        game->mode == GAME_MODE_FORMATION ||
        game->mode == GAME_MODE_TRAVEL ||
        game->mode == GAME_MODE_SERVICE ||
        game->mode == GAME_MODE_POWER;
    legacy_status = !contextual_modal || debug_overlay;
    if (!renderer || !game ||
        !pleb_accessibility_fit_view(
            input ? &input->accessibility.settings : NULL,
            ki_td_soft_width(renderer),
            ki_td_soft_height(renderer), &ui_view))
        return false;
    clip_to_view(renderer, &ui_view);
    full_view = ui_view;
    world_view = ui_view;
    palette = palette_for(game);
    pleb_input_prompt(
        input, game->mode, false,
        input_prompt, sizeof input_prompt);
    if (!game->reduced_motion && game->campaign_camera_ticks > 0) {
        world_offset_x += game->campaign_camera_x * 3;
        world_offset_y += game->campaign_camera_y * 3;
    }
    if (!game->reduced_motion && game->flash_ticks > 0 &&
        pleb_accessibility_allows_shake(
            input ? &input->accessibility.settings : NULL)) {
        world_offset_x +=
            ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0x77));
        world_offset_y +=
            ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0x19));
    }
    if (!game->reduced_motion &&
        game->campaign_effect == PLEB_CAMPAIGN_EFFECT_SHAKE &&
        game->campaign_effect_ticks > 0 &&
        pleb_accessibility_allows_shake(
            input ? &input->accessibility.settings : NULL)) {
        world_offset_x +=
            ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0x35));
        world_offset_y +=
            ki_td_shake_axis(game->tick, 2.0f, UINT32_C(0x91));
    }
    if (game->mode == GAME_MODE_WORLD ||
        game->mode == GAME_MODE_DIALOGUE)
        return draw_full_field_screen(
            renderer, &ui_view, game, graphics, input, &palette,
            input_prompt, world_offset_x, world_offset_y);
    if (game->mode == GAME_MODE_ENCOUNTER ||
        game->mode == GAME_MODE_ROLE)
        return draw_full_battle_screen(
            renderer, &ui_view, game, graphics, input, &palette);
    ki_td_soft_clear(renderer, palette.background);
    if ((game->mode == GAME_MODE_COMPLETE ||
         game->mode == GAME_MODE_CINEMATIC) &&
        game->cinematic_index >= 0) {
        draw_cinematic(
            renderer, &ui_view, game, graphics, &palette, input);
        draw_campaign_effect(
            renderer, &ui_view, game, &palette, input);
        draw_input_overlay(
            renderer, &ui_view, game, input, &palette);
        return finish_render(renderer);
    }
    if (contextual_modal) {
        draw_large_field_world(
            renderer, &ui_view, game, graphics, &palette,
            false, world_offset_x, world_offset_y, NULL, NULL);
        game_render_rect(
            renderer, &ui_view, 0.0f, 0.0f,
            (float)ui_view.logical_width,
            (float)ui_view.logical_height,
            palette.background,
            game->high_contrast ? 0.70f : 0.58f);
    }
    ui_view = centered_legacy_view(
        &ui_view,
        pleb_accessibility_panel_scale(
            input ? &input->accessibility.settings : NULL));
    world_view = ui_view;
    ki_td_view_set_offset(&world_view, world_offset_x, world_offset_y);
    frame_style = game_ui_style(&palette, palette.panel, palette.wall);
    header_style = game_ui_style(&palette, palette.background,
                                 palette.accent);
    status_style = game_ui_style(&palette, palette.background, palette.wall);
    if (contextual_modal)
        kilix_ui_draw_panel(
            renderer, &ui_view, (ki_td_rect){16, 8, 288, 22},
            &header_style, NULL);
    else {
        kilix_ui_draw_panel(
            renderer, &ui_view, (ki_td_rect){8, 6, 304, 226},
            &frame_style, NULL);
        kilix_ui_draw_panel(
            renderer, &ui_view, (ki_td_rect){12, 10, 296, 20},
            &header_style, NULL);
        draw_frame_accents(renderer, &ui_view, game, graphics);
        draw_world(
            renderer, &world_view, game, graphics, &palette,
            debug_overlay);
    }
    if (game->mode == GAME_MODE_ENCOUNTER ||
        game->mode == GAME_MODE_ROLE)
        draw_encounter(renderer, &world_view, &ui_view, game, graphics,
                       &palette, input);
    if (game->mode == GAME_MODE_INVENTORY)
        draw_inventory(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_FORMATION)
        draw_formation(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_TRAVEL)
        draw_travel(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_SERVICE)
        draw_service(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_POWER)
        draw_power(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_COMPLETE)
        draw_complete(renderer, &ui_view, graphics, &palette);

    /* Contextual menus compose over the live field. Section 7.2 forbids a
     * persistent HUD there, so ordinary play gets a message-sized panel
     * and the raw diagnostic strip plus control legend stay behind the
     * debug overlay. */
    kilix_ui_draw_panel(
        renderer, &ui_view,
        (ki_td_rect){16, 166, 288,
                     legacy_status ? (pseudo ? 66 : 60) :
                     (pseudo ? 32 : 24)},
                        &status_style, NULL);
    canvas = ki_td_soft_canvas(renderer);
    text_at(canvas, &ui_view, 24.0f, contextual_modal ? 14.0f : 12.0f,
            GAME_PROFILE.title, palette.accent, 1);
    if (debug_overlay)
        text_at(canvas, &ui_view, 111.0f, 14.0f,
                "DEBUG", palette.hazard, 1);
    area = pleb_area(game->area);
    (void)snprintf(status, sizeof status,
                   "%.26s // CH %d // $%d B$%d",
                   area ? area->name : "NOWHERE", game->story_stage,
                   game->cash, game->bank_balance);
    {
        float status_width = (float)sr_text_width(status, 1) *
                             text_pixel_scale(&ui_view) / ui_view.scale;
        float status_x = 298.0f - status_width;
        if (status_x < 70.0f) status_x = 70.0f;
        text_at(canvas, &ui_view, pseudo ? 140.0f : status_x,
                contextual_modal ? 14.0f : 12.0f, status, palette.text, 1);
    }
    if (game->mode == GAME_MODE_DIALOGUE) {
        pleb_text_block dialogue;
        size_t line;
        ki_td_rgba8 portrait = dialogue_portrait_image(game, graphics);
        pleb_accessibility_visible_message(
            input ? &input->accessibility : NULL,
            game, visible_message, sizeof visible_message);
        if (ki_td_rgba8_is_valid(&portrait))
            kilix_ui_draw_portrait(
                renderer, &ui_view,
                (ki_td_rect){20, 170, 44, 44},
                &portrait, 1.0f);
        if (pleb_localization_wrap(
                visible_message, 40u, &dialogue)) {
            for (line = 0u; line < dialogue.line_count; ++line)
                text_at_visible(
                    canvas, &ui_view, 70.0f,
                    169.0f + (float)line * 9.0f,
                    dialogue.lines[line], palette.text, 1);
        } else
            text_at(
                canvas, &ui_view, 70.0f, 169.0f,
                visible_message, palette.text, 1);
        text_at(
            canvas, &ui_view, 20.0f, 216.0f,
            input_prompt, palette.accent, 1);
    } else if (game->mode == GAME_MODE_ENCOUNTER &&
               debug_overlay) {
        if (pseudo) {
            const char *entry = game->battle_log_count > 0 ?
                                game->battle_log[0] :
                                game->message;
            (void)snprintf(
                message, sizeof message, "NOW> %s", entry);
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 169.0f, 10.0f,
                message, 54u, 3u, palette.accent);
        } else {
            int log_index;
            int line_count = game->battle_log_count > 0 ?
                             game->battle_log_count : 1;
            for (log_index = 0; log_index < line_count; ++log_index) {
                const char *entry = game->battle_log_count > 0 ?
                                    game->battle_log[log_index] :
                                    game->message;
                (void)snprintf(
                    message, sizeof message, "%s %.66s",
                    log_index == 0 ? "NOW>" : " -  ", entry);
                text_at(
                    canvas, &ui_view, 22.0f,
                    169.0f + (float)log_index * 12.0f,
                    message, log_index == 0 ?
                    palette.accent : palette.text, 1);
            }
        }
    } else if (game->mode == GAME_MODE_ENCOUNTER) {
        concise_battle_message(game, message, sizeof message);
        if (pseudo)
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 169.0f, 10.0f,
                message, 54u, 3u, palette.accent);
        else
            text_at(
                canvas, &ui_view, 22.0f, 169.0f,
                message, palette.accent, 1);
    } else {
        pleb_accessibility_visible_message(
            input ? &input->accessibility : NULL,
            game, visible_message, sizeof visible_message);
        if (pseudo)
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 167.0f, 10.0f,
                visible_message, 54u, 2u, palette.text);
        else {
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 169.0f, 10.0f,
                visible_message, 64u, 2u, palette.text);
        }
    }
    for (index = 0; index < PLEB_PARTY_COUNT; ++index) {
        static const char initials[PLEB_PARTY_COUNT] = {'P', 'M', 'D', 'B'};
        if ((game->joined_mask &
             (UINT32_C(1) << (unsigned int)index)) == 0u)
            continue;
        (void)snprintf(hp_status[index], sizeof hp_status[index],
                       " %c%d>%d", initials[index], game->party[index].hp,
                       game->party[index].target_hp);
        (void)snprintf(bond_status[index], sizeof bond_status[index],
                       " %c%d", initials[index], game->party[index].bond);
    }
    (void)snprintf(status, sizeof status, "HP%s%s%s%s",
                   hp_status[0], hp_status[1], hp_status[2], hp_status[3]);
    if (legacy_status &&
        game->mode != GAME_MODE_DIALOGUE &&
        game->mode != GAME_MODE_ENCOUNTER &&
        game->mode != GAME_MODE_ROLE)
        text_at(
            canvas, &ui_view, 22.0f, pseudo ? 190.0f : 184.0f,
            status, palette.accent, 1);
    if (game->guest.active)
        (void)snprintf(guest_status, sizeof guest_status, "  GUEST %d/%d",
                       game->guest.hp, game->guest.max_hp);
    (void)snprintf(status, sizeof status,
                   "BONDS%s%s%s%s%s  %s%s%s  MODE %.24s",
                   bond_status[0], bond_status[1],
                   bond_status[2], bond_status[3], guest_status,
                   game->reduced_motion ? "RM " : "",
                   game->high_contrast ? "HC " : "",
                   game->timing_assist ? "TA" : "",
                   game_movement_mode_name(game->movement_mode));
    if (legacy_status &&
        game->mode != GAME_MODE_DIALOGUE &&
        game->mode != GAME_MODE_ENCOUNTER &&
        game->mode != GAME_MODE_ROLE)
        text_at(
            canvas, &ui_view, 22.0f, pseudo ? 201.0f : 197.0f,
            status, palette.accent, 1);
    if (legacy_status &&
        game->mode == GAME_MODE_ENCOUNTER &&
        !game->auto_battle &&
        game->active_member >= 0 &&
        game->active_member < PLEB_PARTY_COUNT &&
        !game_role_tutorial_seen(game, game->active_member)) {
        char role_binding[20];
        const char *tutorial =
            game_role_tutorial_prompt(game->active_member);
        int column =
            input &&
            input->active_device == PLEB_INPUT_CONTROLLER ? 2 : 0;
        pleb_input_binding_label(
            input, PLEB_INPUT_ROLE, column,
            role_binding, sizeof role_binding);
        if (tutorial[0] == 'R' && tutorial[1] == ' ')
            tutorial += 2;
        (void)snprintf(
            message, sizeof message, "ROLE TIP // %s %s",
            role_binding, tutorial);
        if (pseudo)
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 211.0f, 9.0f,
                message, 54u, 2u, palette.accent);
        else
            text_at(
                canvas, &ui_view, 22.0f, 211.0f,
                message, palette.accent, 1);
    } else if (legacy_status) {
        if (pseudo)
            (void)wrapped_text_at(
                canvas, &ui_view, 22.0f, 211.0f, 9.0f,
                input_prompt, 54u, 3u, palette.text);
        else
            text_at(
                canvas, &ui_view, 22.0f, 211.0f,
                input_prompt, palette.text, 1);
    }
    draw_campaign_effect(
        renderer, contextual_modal ? &full_view : &ui_view,
        game, &palette, input);
    draw_input_overlay(
        renderer, &ui_view, game, input, &palette);
    return finish_render(renderer);
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics)
{
    return game_render_with_input(
        renderer, game, graphics, NULL);
}

static void draw_save_slot_rows(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const pleb_save_system *system, const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    bool pseudo =
        pleb_localization_mode() == PLEB_LOCALE_PSEUDO;
    float y_cursor = pseudo ? 44.0f : 45.0f;
    int slot;
    for (slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot) {
        const pleb_save_slot_summary *summary = &system->slots[slot];
        const pleb_area_def *area =
            summary->status == PLEB_SAVE_SLOT_READY ?
            pleb_area(summary->area) : NULL;
        bool selected = slot == system->selected_slot;
        uint32_t border = selected ? palette->accent : palette->wall;
        char heading[96];
        char detail[128];
        char steps[64];
        float row_height = pseudo ?
            (summary->status == PLEB_SAVE_SLOT_READY ?
             54.0f : 34.0f) : 39.0f;
        float y = y_cursor;
        game_render_rect(
            renderer, view, 28.0f, y, 264.0f, row_height,
            border, 1.0f);
        game_render_rect(
            renderer, view, 30.0f, y + 2.0f, 260.0f,
            row_height - 4.0f,
            palette->background, 0.97f);
        if (summary->status == PLEB_SAVE_SLOT_READY) {
            pleb_text_value values[] = {
                {
                    "count", PLEB_TEXT_VALUE_INTEGER,
                    (int64_t)summary->steps, NULL
                }
            };
            if (!pleb_localization_format_source(
                    "format.save.steps", values, 1u,
                    steps, sizeof steps))
                (void)snprintf(
                    steps, sizeof steps, "%u STEPS",
                    summary->steps);
            (void)snprintf(
                heading, sizeof heading,
                "%c SLOT %d // %s / %s / %s / %s",
                selected ? '>' : ' ', slot + 1,
                summary->party_names[0],
                summary->party_names[1],
                summary->party_names[2],
                summary->party_names[3]);
            (void)snprintf(
                detail, sizeof detail,
                "  %s // CH %d // %s%s",
                area ? area->name : "UNKNOWN PLACE",
                summary->story_stage, steps,
                summary->campaign_complete ? " // COMPLETE" : "");
        } else if (summary->status == PLEB_SAVE_SLOT_CORRUPT) {
            (void)snprintf(
                heading, sizeof heading,
                "%c SLOT %d // UNREADABLE",
                selected ? '>' : ' ', slot + 1);
            (void)snprintf(
                detail, sizeof detail,
                "  Progress is isolated; DELETE remains available.");
        } else {
            (void)snprintf(
                heading, sizeof heading,
                "%c SLOT %d // EMPTY",
                selected ? '>' : ' ', slot + 1);
            (void)snprintf(
                detail, sizeof detail,
                "  Start a separately named campaign.");
        }
        if (pseudo) {
            pleb_text_block heading_block;
            pleb_text_block detail_block;
            bool heading_ready;
            bool detail_ready;
            size_t line;
            size_t row_line = 0u;
            (void)memset(&heading_block, 0, sizeof heading_block);
            (void)memset(&detail_block, 0, sizeof detail_block);
            heading_ready = pleb_localization_wrap(
                heading, 54u, &heading_block);
            detail_ready = pleb_localization_wrap(
                detail, 54u, &detail_block);
            if (heading_ready && detail_ready &&
                heading_block.line_count +
                    detail_block.line_count <= 4u) {
                for (line = 0u;
                     line < heading_block.line_count; ++line) {
                    text_at_visible(
                        canvas, view, 20.0f,
                        y + 4.0f + (float)row_line * 10.0f,
                        heading_block.lines[line],
                        selected ? palette->accent : palette->text,
                        1);
                    row_line++;
                }
                for (line = 0u;
                     line < detail_block.line_count; ++line) {
                    text_at_visible(
                        canvas, view, 20.0f,
                        y + 4.0f + (float)row_line * 10.0f,
                        detail_block.lines[line], palette->text, 1);
                    row_line++;
                }
            } else {
                (void)wrapped_text_at(
                    canvas, view, 20.0f, y + 4.0f, 10.0f,
                    heading, 54u, 2u,
                    selected ? palette->accent : palette->text);
                (void)wrapped_text_at(
                    canvas, view, 20.0f, y + 24.0f, 10.0f,
                    detail, 54u, 2u, palette->text);
            }
        } else {
            text_at(
                canvas, view, 35.0f, y + 7.0f, heading,
                selected ? palette->accent : palette->text, 1);
            text_at(
                canvas, view, 35.0f, y + 22.0f, detail,
                palette->text, 1);
        }
        y_cursor += row_height + (pseudo ? 4.0f : 8.0f);
    }
}

static void draw_save_keyboard(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const pleb_save_system *system, const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    int key;
    for (key = 0; key < PLEB_SAVE_KEY_COUNT; ++key) {
        int row = key / PLEB_SAVE_KEY_COLUMNS;
        int column = key % PLEB_SAVE_KEY_COLUMNS;
        bool selected = key == system->keyboard_cursor;
        float x = 126.0f + (float)column * 24.0f;
        float y = 67.0f + (float)row * 27.0f;
        float width = key >= 26 ? 23.0f : 19.0f;
        game_render_rect(
            renderer, view, x - 2.0f, y - 3.0f,
            width, 18.0f,
            selected ? palette->accent : palette->wall, 1.0f);
        game_render_rect(
            renderer, view, x, y - 1.0f,
            width - 4.0f, 14.0f,
            palette->background, 0.97f);
        text_at(
            canvas, view, x + (key < 26 ? 4.0f : 1.0f), y + 2.0f,
            game_save_keyboard_label(key),
            selected ? palette->accent : palette->text, 1);
    }
}

static void draw_save_naming(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const pleb_save_system *system, const game_state *game,
    const render_palette *palette,
    const pleb_input_system *input)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[96];
    char prompt[160];
    int member;
    (void)snprintf(
        label, sizeof label, "%s PARTY // SLOT %d",
        system->rename_existing ? "RENAME" : "NAME",
        system->selected_slot + 1);
    text_at(canvas, view, 67.0f, 38.0f, label, palette->accent, 2);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        float y = 69.0f + (float)member * 24.0f;
        bool selected = member == system->name_member;
        (void)snprintf(
            label, sizeof label, "%c %-10.10s // %-12.12s",
            selected ? '>' : ' ', game_role_name(member),
            game->party_names[member]);
        text_at(
            canvas, view, 28.0f, y, label,
            selected ? palette->accent : palette->text, 1);
    }
    draw_save_keyboard(renderer, view, system, palette);
    (void)snprintf(
        label, sizeof label, "%zu/%d LETTERS",
        strlen(game->party_names[system->name_member]),
        PLEB_PARTY_NAME_MAX);
    text_at(canvas, view, 28.0f, 171.0f, label, palette->text, 1);
    pleb_input_prompt(
        input, game->mode, true, prompt, sizeof prompt);
    if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO) {
        (void)wrapped_text_at(
            canvas, view, 20.0f, 181.0f, 9.0f,
            prompt, 54u, 2u, palette->text);
        (void)wrapped_text_at(
            canvas, view, 20.0f, 201.0f, 9.0f,
            "LETTER GRID // ERASE REMOVES // DONE ADVANCES // BACK CANCELS EDIT",
            54u, 2u, palette->text);
    } else {
        text_at(canvas, view, 28.0f, 184.0f,
                prompt, palette->text, 1);
        text_at(
            canvas, view, 28.0f, 197.0f,
            "LETTER GRID // ERASE REMOVES // DONE ADVANCES // BACK CANCELS EDIT",
            palette->text, 1);
    }
}

static void draw_save_personal(
    ki_td_soft_renderer *renderer, const ki_td_view *view,
    const pleb_save_system *system, const game_state *game,
    const render_palette *palette,
    const pleb_input_system *input)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[96];
    char prompt[160];
    int personal;
    (void)snprintf(
        label, sizeof label, "PERSONAL CALLBACKS // SLOT %d",
        system->selected_slot + 1);
    text_at(canvas, view, 39.0f, 38.0f, label, palette->accent, 2);
    for (personal = 0;
         personal < PLEB_PERSONAL_PROMPT_COUNT; ++personal) {
        float y = 67.0f + (float)personal * 48.0f;
        bool selected = personal == system->personal_prompt;
        (void)snprintf(
            label, sizeof label, "%c %s",
            selected ? '>' : ' ',
            game_personal_prompt_name(personal));
        text_at(
            canvas, view, 28.0f, y, label,
            selected ? palette->accent : palette->text, 1);
        (void)snprintf(
            label, sizeof label, "  %-12.12s",
            game_personal_value(game, personal));
        text_at(
            canvas, view, 28.0f, y + 15.0f, label,
            selected ? palette->accent : palette->text, 1);
    }
    draw_save_keyboard(renderer, view, system, palette);
    (void)snprintf(
        label, sizeof label, "%zu/%d LETTERS",
        strlen(game_personal_value(
            game, system->personal_prompt)),
        PLEB_PERSONAL_VALUE_MAX);
    text_at(canvas, view, 28.0f, 164.0f, label, palette->text, 1);
    pleb_input_prompt(
        input, game->mode, true, prompt, sizeof prompt);
    if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO) {
        (void)wrapped_text_at(
            canvas, view, 20.0f, 176.0f, 9.0f,
            prompt, 54u, 2u, palette->text);
        (void)wrapped_text_at(
            canvas, view, 20.0f, 196.0f, 9.0f,
            "OPTIONAL FLAVOR ONLY // SAFE DEFAULTS // DONE ADVANCES // BACK CANCELS EDIT",
            54u, 2u, palette->text);
    } else {
        text_at(
            canvas, view, 28.0f, 177.0f,
            prompt, palette->text, 1);
        text_at(
            canvas, view, 28.0f, 193.0f,
            "OPTIONAL FLAVOR ONLY // SAFE DEFAULTS // DONE ADVANCES",
            palette->text, 1);
        text_at(
            canvas, view, 28.0f, 206.0f,
            "ANSWERS RETURN IN LATER CONVERSATIONS // BACK CANCELS",
            palette->text, 1);
    }
}

bool game_render_save_system_with_input(
    ki_td_soft_renderer *renderer,
    const pleb_save_system *system,
    const game_state *game,
    const game_graphics *graphics,
    const pleb_input_system *input)
{
    ki_td_view view;
    ki_td_view full_view;
    render_palette palette;
    kilix_ui_style frame_style;
    sr_canvas *canvas;
    ki_td_rgba8 title_art;
    char label[128];
    char prompt[160];
    char confirm_key[24];
    if (!renderer || !system || !game)
        return false;
    if (system->screen == PLEB_SAVE_SCREEN_PLAYING)
        return game_render_with_input(
            renderer, game, graphics, input);
    if (!pleb_accessibility_fit_view(
            input ? &input->accessibility.settings : NULL,
            ki_td_soft_width(renderer),
            ki_td_soft_height(renderer), &view))
        return false;
    clip_to_view(renderer, &view);
    full_view = view;
    palette = palette_for(game);
    frame_style =
        game_ui_style(&palette, palette.panel, palette.accent);
    frame_style.panel_alpha = game->high_contrast ? 1.0f : 0.84f;
    ki_td_soft_clear(renderer, palette.background);
    title_art = game_graphics_cinematic(
        graphics, GAME_CINEMATIC_DUSK_BUS_EXCHANGE);
    if (ki_td_rgba8_is_valid(&title_art))
        game_render_image(
            renderer, &full_view, 0.0f, 0.0f, &title_art,
            full_view.logical_width, full_view.logical_height, 1.0f);
    game_render_rect(
        renderer, &full_view, 0.0f, 0.0f,
        (float)full_view.logical_width,
        (float)full_view.logical_height,
        palette.background,
        game->high_contrast ? 0.82f : 0.52f);
    canvas = ki_td_soft_canvas(renderer);
    text_at(
        canvas, &full_view, 135.0f, 8.0f,
        GAME_PROFILE.title, palette.accent, 3);
    view = centered_legacy_view(
        &view,
        pleb_accessibility_panel_scale(
            input ? &input->accessibility.settings : NULL));
    kilix_ui_draw_panel(
        renderer, &view, (ki_td_rect){10, 28, 300, 204},
        &frame_style, NULL);
    (void)draw_atlas_cell(
        renderer, &view, graphics,
        GAME_GRAPHICS_INTERFACE, 0, 4,
        12.0f, 30.0f, 296, 200,
        game->high_contrast ? 0.04f : 0.08f);
    if (system->screen == PLEB_SAVE_SCREEN_NAMING) {
        draw_save_naming(
            renderer, &view, system, game, &palette, input);
    } else if (system->screen == PLEB_SAVE_SCREEN_PERSONAL) {
        draw_save_personal(
            renderer, &view, system, game, &palette, input);
    } else if (system->screen ==
               PLEB_SAVE_SCREEN_DELETE_CONFIRM) {
        draw_save_slot_rows(renderer, &view, system, &palette);
        game_render_rect(
            renderer, &view, 48.0f, 83.0f, 224.0f, 70.0f,
            palette.accent, 1.0f);
        game_render_rect(
            renderer, &view, 51.0f, 86.0f, 218.0f, 64.0f,
            palette.background, 1.0f);
        (void)snprintf(
            label, sizeof label,
            "DELETE SLOT %d?",
            system->selected_slot + 1);
        text_at(
            canvas, &view, 99.0f, 98.0f,
            label, palette.accent, 2);
        pleb_input_prompt(
            input, game->mode, true,
            prompt, sizeof prompt);
        if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
            (void)wrapped_text_at(
                canvas, &view, 55.0f, 119.0f, 10.0f,
                prompt, 40u, 2u, palette.text);
        else
            text_at(canvas, &view, 55.0f, 124.0f,
                    prompt, palette.text, 1);
    } else {
        text_at(
            canvas, &view, 84.0f, 33.0f,
            "THREE ISOLATED CAMPAIGNS", palette.text, 1);
        draw_save_slot_rows(renderer, &view, system, &palette);
        pleb_input_binding_label(
            input, PLEB_INPUT_CONFIRM, 0,
            confirm_key, sizeof confirm_key);
        (void)snprintf(
            label, sizeof label,
            "ACTION < %s > // UP/DOWN SLOT // %s APPLY",
            game_save_system_action_label(system), confirm_key);
        if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
            (void)wrapped_text_at(
                canvas, &view, 20.0f, 177.0f, 9.0f,
                label, 54u, 2u, palette.accent);
        else
            text_at(
                canvas, &view, 30.0f, 190.0f,
                label, palette.accent, 1);
        pleb_input_prompt(
            input, game->mode, true,
            prompt, sizeof prompt);
        if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
            (void)wrapped_text_at(
                canvas, &view, 20.0f, 197.0f, 9.0f,
                prompt, 54u, 2u, palette.text);
        else
            text_at(
                canvas, &view, 30.0f, 203.0f,
                prompt, palette.text, 1);
    }
    (void)snprintf(
        label, sizeof label, "%.92s", system->status);
    if (pleb_localization_mode() == PLEB_LOCALE_PSEUDO)
        (void)wrapped_text_at(
            canvas, &view, 20.0f, 215.0f, 9.0f,
            label, 54u, 2u, palette.text);
    else
        text_at(
            canvas, &view, 22.0f, 219.0f,
            label, palette.text, 1);
    draw_input_overlay(
        renderer, &view, game, input, &palette);
    return finish_render(renderer);
}

bool game_render_save_system(ki_td_soft_renderer *renderer,
                             const pleb_save_system *system,
                             const game_state *game,
                             const game_graphics *graphics)
{
    return game_render_save_system_with_input(
        renderer, system, game, graphics, NULL);
}

/* ------------------------------------------------------------------ */
/* Title layer                                                         */

#define FRONT_INK UINT32_C(0x1a1030)
#define FRONT_SHADOW UINT32_C(0x0b0716)
#define FRONT_CORAL UINT32_C(0xff8a5c)
#define FRONT_CREAM UINT32_C(0xffe6b0)
#define FRONT_LILAC UINT32_C(0xe9dcff)
#define FRONT_MUTED UINT32_C(0x8f84a8)

static float front_text_width(const char *text, int scale)
{
    return (float)(strlen(text ? text : "") * 8u) * (float)scale;
}

static void front_text_outlined(sr_canvas *canvas, const ki_td_view *view,
                                float x, float y, const char *text,
                                uint32_t color, int scale)
{
    static const float offsets[8][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 1}
    };
    for (int index = 0; index < 8; ++index)
        text_at(canvas, view, x + offsets[index][0], y + offsets[index][1],
                text, FRONT_INK, scale);
    text_at(canvas, view, x, y, text, color, scale);
}

static void front_text_centered(sr_canvas *canvas, const ki_td_view *view,
                                float center_x, float y, const char *text,
                                uint32_t color, int scale, bool outline)
{
    float x = center_x - front_text_width(text, scale) * 0.5f;
    if (outline) front_text_outlined(canvas, view, x, y, text, color, scale);
    else text_at(canvas, view, x, y, text, color, scale);
}

/* The logo is drawn, not baked: chunky outlined letters with a two-tone
 * fill and a gentle per-letter bob that stops under Reduced motion. */
static void draw_front_logo(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, float center_x,
                            float top, int scale, uint32_t tick,
                            bool still)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const char *title = GAME_PROFILE.title;
    size_t length = strlen(title);
    float advance = 8.0f * (float)scale + (float)scale * 0.75f;
    float left = center_x - advance * (float)length * 0.5f;
    float thick = (float)scale * 0.75f;
    if (!canvas) return;
    for (size_t index = 0; index < length; ++index) {
        char letter[2] = {title[index], '\0'};
        float bob = still ? 0.0f :
            sinf((float)tick * 0.09f + (float)index * 0.55f) *
            (float)scale * 0.55f;
        float x = left + advance * (float)index;
        float y = top + bob;
        int clip_top;
        if (letter[0] == ' ') continue;
        text_at_visible(canvas, view, x + thick * 1.6f, y + thick * 2.2f,
                        letter, FRONT_SHADOW, scale);
        for (int oy = -1; oy <= 1; ++oy)
            for (int ox = -1; ox <= 1; ++ox)
                if (ox || oy)
                    text_at_visible(canvas, view, x + (float)ox * thick,
                                    y + (float)oy * thick, letter,
                                    FRONT_INK, scale);
        text_at_visible(canvas, view, x, y, letter, FRONT_CORAL, scale);
        clip_top = ki_td_screen_y(view, y);
        sr_canvas_set_clip(
            canvas, canvas->clip_x0, clip_top > canvas->clip_y0 ?
                clip_top : canvas->clip_y0,
            canvas->clip_x1 - canvas->clip_x0,
            ki_td_screen_y(view, y + 7.5f * (float)scale) -
                (clip_top > canvas->clip_y0 ? clip_top : canvas->clip_y0));
        text_at_visible(canvas, view, x, y, letter, FRONT_CREAM, scale);
        clip_to_view(renderer, view);
    }
}

static void draw_front_backdrop(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const game_graphics *graphics,
                                const game_state *game, float dim)
{
    ki_td_rgba8 art = game_graphics_title_art(graphics);
    if (!ki_td_rgba8_is_valid(&art))
        art = game_graphics_cinematic(graphics,
                                      GAME_CINEMATIC_DUSK_BUS_EXCHANGE);
    ki_td_soft_clear(renderer, UINT32_C(0x1b1230));
    if (ki_td_rgba8_is_valid(&art))
        game_render_image(renderer, view, 0.0f, 0.0f, &art,
                          view->logical_width, view->logical_height, 1.0f);
    if (dim > 0.0f)
        game_render_rect(renderer, view, 0.0f, 0.0f,
                         (float)view->logical_width,
                         (float)view->logical_height, UINT32_C(0x120c22),
                         game->high_contrast ? fminf(0.9f, dim + 0.3f) : dim);
}

/* Envelopes drifting up through the sky, echoing the key art. */
static void draw_front_drift(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, uint32_t tick,
                             bool still)
{
    for (uint32_t index = 0u; index < 18u; ++index) {
        uint32_t hash = index * UINT32_C(2654435761) ^ UINT32_C(0x5bd1e995);
        float speed = 0.18f + (float)((hash >> 8) % 100u) * 0.003f;
        float t = still ? 0.0f : (float)tick;
        float base_x = (float)((hash >> 3) % 512u);
        float y = 300.0f - fmodf(t * speed + (float)((hash >> 12) % 300u),
                                 300.0f);
        float x = base_x + sinf(t * 0.02f + (float)index) * 10.0f;
        float fade = y < 60.0f ? y / 60.0f : (y > 240.0f ?
                     (300.0f - y) / 60.0f : 1.0f);
        if (fade <= 0.02f) continue;
        game_render_rect(renderer, view, x - 3.0f, y - 2.0f, 9.0f, 7.0f,
                         UINT32_C(0xffd9a0), 0.10f * fade);
        game_render_rect(renderer, view, x - 1.0f, y, 5.0f, 3.0f,
                         UINT32_C(0xfff1d6), 0.75f * fade);
        game_render_rect(renderer, view, x, y, 3.0f, 1.0f,
                         UINT32_C(0xd79a7c), 0.75f * fade);
    }
}

static void front_footer(ki_td_soft_renderer *renderer,
                         const ki_td_view *view,
                         const pleb_input_system *input, const char *extra)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char confirm[24];
    char cancel[24];
    char line[160];
    pleb_input_binding_label(input, PLEB_INPUT_CONFIRM, 0, confirm,
                             sizeof confirm);
    pleb_input_binding_label(input, PLEB_INPUT_CANCEL, 0, cancel,
                             sizeof cancel);
    game_render_rect(renderer, view, 0.0f, 424.0f, 512.0f, 24.0f,
                     UINT32_C(0x120c22), 0.78f);
    (void)snprintf(line, sizeof line, "%s SELECT   %s BACK   %s",
                   confirm, cancel, extra ? extra : "");
    text_at(canvas, view, 12.0f, 432.0f, line, FRONT_LILAC, 1);
}

static void front_panel(ki_td_soft_renderer *renderer, const ki_td_view *view,
                        const render_palette *palette, const game_state *game,
                        int x, int y, int width, int height)
{
    kilix_ui_style style =
        game_ui_style(palette, UINT32_C(0x1d1433), UINT32_C(0xffb07a));
    style.panel_alpha = game->high_contrast ? 0.98f : 0.86f;
    kilix_ui_draw_panel(renderer, view, (ki_td_rect){x, y, width, height},
                        &style, NULL);
}

static void front_row_highlight(ki_td_soft_renderer *renderer,
                                const ki_td_view *view, float x, float y,
                                float width, float height, uint32_t tick,
                                bool still)
{
    float pulse = still ? 0.5f : 0.5f + 0.5f * sinf((float)tick * 0.15f);
    game_render_rect(renderer, view, x, y, width, height,
                     UINT32_C(0xff8a5c), 0.20f + 0.10f * pulse);
    game_render_rect(renderer, view, x, y, 3.0f, height,
                     UINT32_C(0xffe6b0), 0.9f);
}

static void format_duration(uint32_t seconds, char *text, size_t size)
{
    if (seconds == 0u) {
        (void)snprintf(text, size, "--");
        return;
    }
    (void)snprintf(text, size, "%u:%02u:%02u", seconds / 3600u,
                   (seconds / 60u) % 60u, seconds % 60u);
}

static void draw_front_title(ki_td_soft_renderer *renderer,
                             const ki_td_view *view,
                             const pleb_frontend *frontend,
                             const pleb_save_system *saves,
                             const game_state *game,
                             const render_palette *palette,
                             const pleb_input_system *input, bool still)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char detail[128];
    const char *description = "";
    int continue_slot = pleb_frontend_continue_slot(frontend, saves);
    float intro = still ? 1.0f :
        fminf(1.0f, (float)frontend->screen_ticks / 18.0f);
    for (int band = 0; band < 14; ++band)
        game_render_rect(renderer, view, 0.0f, (float)band * 8.0f, 512.0f,
                         8.0f, UINT32_C(0x120c22),
                         0.42f * (1.0f - (float)band / 14.0f));
    draw_front_drift(renderer, view, frontend->tick, still);
    draw_front_logo(renderer, view, 256.0f, 20.0f - (1.0f - intro) * 30.0f,
                    5, frontend->tick, still);
    front_text_centered(canvas, view, 256.0f, 106.0f, GAME_PROFILE.tagline,
                        FRONT_LILAC, 2, true);
    front_panel(renderer, view, palette, game, 14, 194, 214, 224);
    for (int row = 0; row < PLEB_TITLE_ITEM_COUNT; ++row) {
        float x, y, width, height;
        bool enabled = row != PLEB_TITLE_CONTINUE || continue_slot >= 0;
        bool selected = row == frontend->title_cursor;
        pleb_frontend_row_rect(frontend, row, &x, &y, &width, &height);
        if (selected)
            front_row_highlight(renderer, view, x, y, width, height,
                                frontend->tick, still);
        text_at(canvas, view, x + 14.0f, y + 1.0f,
                pleb_frontend_title_item_name(row),
                !enabled ? FRONT_MUTED : selected ? FRONT_CREAM :
                FRONT_LILAC, 2);
    }
    switch (frontend->title_cursor) {
    case PLEB_TITLE_CONTINUE:
        if (continue_slot >= 0) {
            const pleb_save_slot_summary *summary =
                &saves->slots[continue_slot];
            const pleb_area_def *area = pleb_area(summary->area);
            (void)snprintf(detail, sizeof detail,
                           "SLOT %d // %s // CH %d", continue_slot + 1,
                           area ? area->name : "?", summary->story_stage);
            description = detail;
        } else {
            description = "No campaign yet. Start one in Campaigns.";
        }
        break;
    case PLEB_TITLE_CAMPAIGNS:
        description = "Three separate campaigns: start, rename or delete.";
        break;
    case PLEB_TITLE_SETTINGS:
        (void)snprintf(detail, sizeof detail,
                       "Difficulty %s, volume, text speed, access.",
                       pleb_difficulty_name(frontend->records.difficulty));
        description = detail;
        break;
    case PLEB_TITLE_HELP:
        description = "Controls, battles, the party and saving.";
        break;
    case PLEB_TITLE_RECORDS:
        (void)snprintf(detail, sizeof detail,
                       "%u battles won, %u campaigns finished.",
                       frontend->records.battles_won,
                       frontend->records.completions);
        description = detail;
        break;
    default:
        description = "Your progress is already saved.";
        break;
    }
    front_text_centered(canvas, view, 256.0f, 146.0f, description,
                        FRONT_CREAM, 1, true);
    if (frontend->status[0])
        front_text_centered(canvas, view, 256.0f, 166.0f, frontend->status,
                            FRONT_CORAL, 1, true);
    front_footer(renderer, view, input, "MOUSE OK");
}

static void draw_front_settings(ki_td_soft_renderer *renderer,
                                const ki_td_view *view,
                                const pleb_frontend *frontend,
                                const game_state *game,
                                const render_palette *palette,
                                const pleb_input_system *input, bool still)
{
    static const char *const notes[PLEB_SETTINGS_ITEM_COUNT] = {
        "Relaxed: tougher party, softer foes. Hard: the reverse.",
        "Overall loudness of the game.",
        "Background music level.",
        "Menu, battle and world sound effects.",
        "How fast dialogue text appears.",
        "Calms camera shake, bobbing and flashes.",
        "Contrast, UI scale, timing assists and more.",
        "Change keyboard and controller bindings.",
        "Return to the title."
    };
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    front_panel(renderer, view, palette, game, 40, 56, 432, 360);
    front_text_centered(canvas, view, 256.0f, 70.0f, "SETTINGS",
                        FRONT_CREAM, 2, true);
    for (int row = 0; row < PLEB_SETTINGS_ITEM_COUNT; ++row) {
        float x, y, width, height;
        char value[64];
        char shown[80];
        bool selected = row == frontend->settings_cursor;
        pleb_frontend_row_rect(frontend, row, &x, &y, &width, &height);
        if (selected)
            front_row_highlight(renderer, view, x, y, width, height,
                                frontend->tick, still);
        text_at(canvas, view, x + 14.0f, y + 8.0f,
                pleb_frontend_settings_item_name(row),
                selected ? FRONT_CREAM : FRONT_LILAC, 1);
        pleb_frontend_settings_value(frontend, input, row, value,
                                     sizeof value);
        if (value[0]) {
            (void)snprintf(shown, sizeof shown, "< %s >", value);
            text_at(canvas, view,
                    x + width - 14.0f - front_text_width(shown, 1),
                    y + 8.0f, shown,
                    selected ? FRONT_CREAM : FRONT_CORAL, 1);
        } else if (row != PLEB_SETTINGS_BACK) {
            text_at(canvas, view, x + width - 30.0f, y + 8.0f, ">",
                    selected ? FRONT_CREAM : FRONT_CORAL, 1);
        }
    }
    (void)wrapped_text_at(canvas, view, 58.0f, 372.0f, 12.0f,
                          notes[frontend->settings_cursor], 48u, 2u,
                          FRONT_MUTED);
    front_footer(renderer, view, input, "LEFT/RIGHT CHANGE");
}

static void draw_front_help(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const pleb_frontend *frontend,
                            const game_state *game,
                            const render_palette *palette,
                            const pleb_input_system *input)
{
    static const char *const titles[PLEB_FRONTEND_HELP_PAGES] = {
        "GETTING AROUND", "BATTLES", "THE PARTY", "SAVING AND SETTINGS"
    };
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char keys[8][24];
    char lines[7][160];
    int count = 0;
    static const pleb_input_action actions[8] = {
        PLEB_INPUT_UP, PLEB_INPUT_DOWN, PLEB_INPUT_LEFT, PLEB_INPUT_RIGHT,
        PLEB_INPUT_CONFIRM, PLEB_INPUT_CANCEL, PLEB_INPUT_SYSTEM,
        PLEB_INPUT_INVENTORY
    };
    for (int index = 0; index < 8; ++index)
        pleb_input_play_key_label(input, actions[index], keys[index],
                                  sizeof keys[index]);
    switch (frontend->help_page) {
    case 0:
        (void)snprintf(lines[count++], sizeof lines[0],
                       "%s %s %s %s walk the neighbourhood one stride at a time.",
                       keys[0], keys[1], keys[2], keys[3]);
        (void)snprintf(lines[count++], sizeof lines[0],
                       "%s talks, checks, opens doors and moves text along.",
                       keys[4]);
        (void)snprintf(lines[count++], sizeof lines[0],
                       "%s saves and returns to the title. %s pauses.",
                       keys[5], keys[6]);
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Glowing stars mark things worth a closer look.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Strangers wander the streets. Touch one to fight; "
                       "sneak up from behind to strike first.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Later on, T opens quick travel between places you "
                       "have already visited.");
        break;
    case 1:
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Choose a command for each friend, then the round "
                       "plays out in speed order.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "BASH hits. PSI spends power. ITEM uses a pocket "
                       "item. GUARD halves damage.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "TALK lowers an enemy's mood; a calm enemy may just "
                       "leave, which still counts as a win.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "ROLE uses each friend's own trade. AUTO fights for "
                       "you until you press a key.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "HP rolls down instead of vanishing: finish the "
                       "fight fast and a fatal blow can be survived.");
        (void)snprintf(lines[count++], sizeof lines[0],
                       "Press %s as the timing meter peaks for a bonus.",
                       keys[4]);
        break;
    case 2:
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Pip the kid, Mo the planner, Dot the radio friend "
                       "and Beryl the inventor each carry their own bag.");
        (void)snprintf(lines[count++], sizeof lines[0],
                       "%s opens the bag: use, give, equip or drop items.",
                       keys[7]);
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "F opens party status and formation: back-row "
                       "friends take less damage. P uses field powers.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Service desks sell goods, bank spare cash, store "
                       "extras and patch up the party.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Food heals. Some items age, spoil or improve; "
                       "check the bag now and then.");
        break;
    default:
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Three campaign slots keep separate parties. The "
                       "game saves when you leave or quit.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Phones save on the spot. The pause menu can save "
                       "and load too.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Difficulty can change at any time from Settings; "
                       "Standard is the intended balance.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Accessibility covers text speed, contrast, flashes, "
                       "UI size and timing assists.");
        (void)snprintf(lines[count++], sizeof lines[0], "%s",
                       "Mouse: click to choose, right click to go back, "
                       "wheel to move the cursor.");
        break;
    }
    front_panel(renderer, view, palette, game, 28, 44, 456, 368);
    front_text_centered(canvas, view, 256.0f, 60.0f,
                        titles[frontend->help_page], FRONT_CREAM, 2, true);
    for (int line = 0; line < count; ++line) {
        game_render_rect(renderer, view, 46.0f, 102.0f + (float)line * 48.0f,
                         6.0f, 6.0f, FRONT_CORAL, 0.95f);
        (void)wrapped_text_at(canvas, view, 60.0f,
                              100.0f + (float)line * 48.0f, 13.0f,
                              lines[line], 50u, 3u, FRONT_LILAC);
    }
    for (int page = 0; page < PLEB_FRONTEND_HELP_PAGES; ++page)
        game_render_rect(renderer, view, 226.0f + (float)page * 16.0f,
                         394.0f, 10.0f, 6.0f,
                         page == frontend->help_page ? FRONT_CREAM :
                         FRONT_MUTED, 0.95f);
    front_footer(renderer, view, input, "LEFT/RIGHT PAGE");
}

static void draw_front_records(ki_td_soft_renderer *renderer,
                               const ki_td_view *view,
                               const pleb_frontend *frontend,
                               const game_state *game,
                               const render_palette *palette,
                               const pleb_input_system *input)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const pleb_records *records = &frontend->records;
    char values[12][48];
    const char *labels[12];
    int count = 0;
    labels[count] = "Battles won";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->battles_won);
    labels[count] = "Peaceful endings";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->peaceful_wins);
    labels[count] = "Bosses bested";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->bosses_defeated);
    labels[count] = "Times the party fell";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->parties_defeated);
    labels[count] = "Campaigns finished";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->completions);
    labels[count] = "Fastest finish";
    format_duration(records->best_completion_seconds, values[count++],
                    sizeof values[0]);
    labels[count] = "Highest level";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->highest_level);
    labels[count] = "Most steps in a campaign";
    (void)snprintf(values[count++], sizeof values[0], "%u",
                   records->most_steps);
    labels[count] = "Total play time";
    format_duration(records->play_seconds, values[count++],
                    sizeof values[0]);
    for (int slot = 0; slot < PLEB_SAVE_SLOT_COUNT; ++slot) {
        static const char *const slot_labels[PLEB_SAVE_SLOT_COUNT] = {
            "Slot 1 play time", "Slot 2 play time", "Slot 3 play time"
        };
        labels[count] = slot_labels[slot];
        format_duration(records->slot_seconds[slot], values[count++],
                        sizeof values[0]);
    }
    front_panel(renderer, view, palette, game, 56, 44, 400, 368);
    front_text_centered(canvas, view, 256.0f, 60.0f, "RECORDS", FRONT_CREAM,
                        2, true);
    for (int row = 0; row < count; ++row) {
        float y = 106.0f + (float)row * 24.0f;
        if (row % 2 == 0)
            game_render_rect(renderer, view, 72.0f, y - 5.0f, 368.0f, 20.0f,
                             UINT32_C(0xffffff), 0.04f);
        text_at(canvas, view, 84.0f, y, labels[row], FRONT_LILAC, 1);
        text_at(canvas, view, 428.0f - front_text_width(values[row], 1), y,
                values[row], FRONT_CREAM, 1);
    }
    front_footer(renderer, view, input, "");
}

static void draw_front_attract_overlay(ki_td_soft_renderer *renderer,
                                       const ki_td_view *view,
                                       const pleb_frontend *frontend,
                                       bool still)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    float blink = still ? 1.0f :
        0.55f + 0.45f * sinf((float)frontend->tick * 0.12f);
    for (int band = 0; band < 8; ++band)
        game_render_rect(renderer, view, 0.0f, 384.0f + (float)band * 8.0f,
                         512.0f, 8.0f, UINT32_C(0x120c22),
                         0.12f + 0.09f * (float)band);
    draw_front_logo(renderer, view, 104.0f, 400.0f, 2, frontend->tick, still);
    front_text_outlined(canvas, view, 200.0f, 404.0f, "DEMO", FRONT_CORAL,
                        1);
    front_text_centered(canvas, view, 400.0f, 410.0f, "PRESS ANY KEY",
                        blink > 0.5f ? FRONT_CREAM : FRONT_LILAC, 1, true);
}

bool game_render_frontend(ki_td_soft_renderer *renderer,
                          const pleb_frontend *frontend,
                          const pleb_save_system *saves,
                          const game_state *game,
                          const game_graphics *graphics,
                          const pleb_input_system *input)
{
    ki_td_view view;
    render_palette palette;
    bool still;
    if (!renderer || !frontend || !game) return false;
    still = game->reduced_motion ||
            (input && input->accessibility.settings.reduced_motion);
    if (frontend->screen == PLEB_FRONTEND_ATTRACT) {
        if (!game_render_with_input(renderer, &frontend->demo, graphics,
                                    NULL))
            return false;
        if (!pleb_accessibility_fit_view(
                input ? &input->accessibility.settings : NULL,
                ki_td_soft_width(renderer), ki_td_soft_height(renderer),
                &view))
            return false;
        clip_to_view(renderer, &view);
        draw_front_attract_overlay(renderer, &view, frontend, still);
        return finish_render(renderer);
    }
    if (!pleb_accessibility_fit_view(
            input ? &input->accessibility.settings : NULL,
            ki_td_soft_width(renderer), ki_td_soft_height(renderer), &view))
        return false;
    clip_to_view(renderer, &view);
    palette = palette_for(game);
    draw_front_backdrop(renderer, &view, graphics, game,
                        frontend->screen == PLEB_FRONTEND_TITLE ? 0.0f :
                        0.45f);
    switch (frontend->screen) {
    case PLEB_FRONTEND_SETTINGS:
        draw_front_settings(renderer, &view, frontend, game, &palette, input,
                            still);
        break;
    case PLEB_FRONTEND_HELP:
        draw_front_help(renderer, &view, frontend, game, &palette, input);
        break;
    case PLEB_FRONTEND_RECORDS:
        draw_front_records(renderer, &view, frontend, game, &palette, input);
        break;
    default:
        draw_front_title(renderer, &view, frontend, saves, game, &palette,
                         input, still);
        break;
    }
    {
        ki_td_view legacy = centered_legacy_view(
            &view, pleb_accessibility_panel_scale(
                       input ? &input->accessibility.settings : NULL));
        draw_input_overlay(renderer, &legacy, game, input, &palette);
    }
    return finish_render(renderer);
}
