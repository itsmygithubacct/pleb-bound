#include "game.h"

#include "content.h"
#include "graphics.h"

#include <stdio.h>
#include <string.h>

#define MAP_X 20.0f
#define MAP_Y 38.0f
#define TILE_W 14.0f
#define TILE_H 10.0f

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

static bool draw_atlas_cell(ki_td_soft_renderer *renderer,
                            const ki_td_view *view,
                            const game_graphics *graphics,
                            game_graphics_atlas atlas, int row, int column,
                            float x, float y, int width, int height,
                            float alpha)
{
    ki_td_rgba8 image = game_graphics_cell(graphics, atlas, row, column);
    if (!ki_td_rgba8_is_valid(&image)) return false;
    ki_td_soft_rgba_resized(renderer, view, x, y, &image, width, height,
                            alpha);
    return true;
}

static int environment_column(int area, char tile, int x, int y)
{
    static const int wall_columns[4] = {5, 7, 6, 2};
    static const int water_columns[4] = {3, 7, 3, 1};
    static const int door_columns[4] = {6, 4, 4, 6};
    if (area < 0 || area >= 4) return 0;
    if (tile == '#') return wall_columns[area];
    if (tile == '~') return water_columns[area];
    if (tile == 'D') return door_columns[area];
    if (tile == 'P') return area == 3 ? 4 : 3;
    if (tile == 'O') return area == 3 ? 7 : 6;
    if (tile == 'N') return area == 0 ? 0 : 2;
    if (area == 0)
        return (x + y * 3) % 11 == 0 ? 1 : 0;
    if (area == 3)
        return (x * 5 + y) % 13 == 0 ? 2 : 0;
    return 0;
}

static render_palette palette_for(const game_state *game)
{
    render_palette palette;
    if (game->high_contrast) {
        palette.background = UINT32_C(0x07070a);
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

static int title_scale(const ki_td_view *view)
{
    return view->scale >= 2.0f ? 2 : 1;
}

static void text_at(sr_canvas *canvas, const ki_td_view *view,
                    float x, float y, const char *text,
                    uint32_t color, int scale)
{
    sr_text_shadow(canvas, (float)ki_td_screen_x(view, x),
                   (float)ki_td_screen_y(view, y), text, color, 1.0f, scale);
}

static void draw_bar(ki_td_soft_renderer *renderer, const ki_td_view *view,
                     float x, float y, float width, int value, int maximum,
                     uint32_t color, uint32_t background)
{
    float fill = 0.0f;
    if (maximum > 0) fill = width * (float)value / (float)maximum;
    if (fill < 0.0f) fill = 0.0f;
    if (fill > width) fill = width;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 5.0f,
                         background, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         fill > 2.0f ? fill - 2.0f : 0.0f, 3.0f,
                         color, 1.0f);
}

static void draw_rolling_bar(ki_td_soft_renderer *renderer,
                             const ki_td_view *view, float x, float y,
                             float width, const pleb_party_member *member,
                             const render_palette *palette)
{
    float target_fill = width * (float)member->target_hp /
                        (float)member->max_hp;
    float current_fill = width * (float)member->hp / (float)member->max_hp;
    ki_td_soft_fill_rect(renderer, view, x, y, width, 6.0f,
                         palette->background, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 1.0f,
                         target_fill > 2.0f ? target_fill - 2.0f : 0.0f,
                         4.0f, palette->hazard, 1.0f);
    ki_td_soft_fill_rect(renderer, view, x + 1.0f, y + 2.0f,
                         current_fill > 2.0f ? current_fill - 2.0f : 0.0f,
                         2.0f, palette->player, 1.0f);
}

static int object_at(int area, int x, int y)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if (PLEB_OBJECTS[index].area == area &&
            PLEB_OBJECTS[index].x == x && PLEB_OBJECTS[index].y == y)
            return (int)index;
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
    if (!object) return false;
    alpha = object->flag >= 0 &&
            (game->object_flags &
             (UINT64_C(1) << (unsigned int)object->flag)) != 0u ? 0.58f : 1.0f;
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
                               GAME_GRAPHICS_ENVIRONMENT, object->area,
                               environment_column(object->area, 'D',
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
    if (object->kind == PLEB_OBJECT_BOSS && object->encounter_group >= 0) {
        const pleb_group_def *group = pleb_group(object->encounter_group);
        if (group && group->enemy_count > 0)
            return draw_atlas_cell(renderer, view, graphics,
                                   GAME_GRAPHICS_ENEMIES,
                                   group->enemies[0], 0, px + 1.0f,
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
    if (tile == '#') base = palette->wall;
    else if (tile == '~') base = palette->hazard;
    else if ((x + y) % 3 == 0) base = UINT32_C(0x91bd61);
    ki_td_soft_fill_rect(renderer, view, px, py, TILE_W - 1.0f,
                         TILE_H - 1.0f, base, 1.0f);
    terrain_drawn = draw_atlas_cell(
        renderer, view, graphics, GAME_GRAPHICS_ENVIRONMENT, game->area,
        environment_column(game->area, tile, x, y), px, py,
        (int)TILE_W - 1, (int)TILE_H - 1,
        game->high_contrast ? 0.58f : 0.94f);
    if (tile == '#') {
        ki_td_soft_fill_rect(renderer, view, px + 1.0f, py + 1.0f,
                             TILE_W - 3.0f, 2.0f,
                             palette->background,
                             terrain_drawn ? 0.42f : 0.32f);
    } else if (tile == '~') {
        ki_td_soft_line(renderer, view, px + 2.0f, py + 3.0f,
                        px + 7.0f, py + 3.0f, 1.0f,
                        palette->text, 0.65f);
        ki_td_soft_line(renderer, view, px + 6.0f, py + 6.0f,
                        px + 11.0f, py + 6.0f, 1.0f,
                        palette->text, 0.45f);
    }
    object = object_at(game->area, x, y);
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
        ki_td_soft_fill_rect(renderer, view, px + 4.0f, py + 5.0f,
                             5.0f, 4.0f, color, 1.0f);
    } else if (tile == 'D') {
        ki_td_soft_fill_rect(renderer, view, px + 3.0f, py + 1.0f,
                             7.0f, 8.0f, palette->background, 1.0f);
        ki_td_soft_fill_circle(renderer, view, px + 8.0f, py + 5.0f,
                               1.0f, palette->accent, 1.0f);
    } else if (tile == 'P') {
        ki_td_soft_fill_rect(renderer, view, px + 3.0f, py + 1.0f,
                             7.0f, 8.0f, palette->accent, 1.0f);
        ki_td_soft_fill_rect(renderer, view, px + 5.0f, py + 2.0f,
                             3.0f, 5.0f, palette->background, 1.0f);
    } else if (tile == 'O') {
        ki_td_soft_fill_circle(renderer, view, px + 6.5f, py + 4.5f,
                               3.0f, palette->accent, 1.0f);
        ki_td_soft_line(renderer, view, px + 2.0f, py + 4.5f,
                        px + 11.0f, py + 4.5f, 1.0f,
                        palette->text, 1.0f);
    }
}

static void draw_world(ki_td_soft_renderer *renderer,
                       const ki_td_view *view, const game_state *game,
                       const game_graphics *graphics,
                       const render_palette *palette)
{
    const pleb_area_def *area = pleb_area(game->area);
    int x;
    int y;
    if (!area) return;
    for (y = 0; y < GAME_WORLD_ROWS; ++y)
        for (x = 0; x < GAME_WORLD_COLUMNS; ++x)
            draw_tile(renderer, view, game, graphics, palette,
                      area->tiles[y][x], x, y);
    {
        float px = MAP_X + (float)game->player_x * TILE_W + TILE_W * 0.5f;
        float py = MAP_Y + (float)game->player_y * TILE_H + TILE_H * 0.5f;
        int pose = game->reduced_motion ? 0 :
                   1 + (int)((game->tick / UINT32_C(10)) % UINT32_C(2));
        bool mo_drawn = draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_CHARACTERS, 1, 0,
            px - 14.0f, py - 5.0f, 10, 14, 0.92f);
        bool dot_drawn = draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_CHARACTERS, 2, 0,
            px + 5.0f, py - 5.0f, 10, 14, 0.92f);
        bool pip_drawn = draw_atlas_cell(
            renderer, view, graphics, GAME_GRAPHICS_CHARACTERS, 0, pose,
            px - 6.0f, py - 8.0f, 12, 17, 1.0f);
        if (!mo_drawn)
            ki_td_soft_fill_circle(renderer, view, px - 5.0f, py + 2.5f,
                                   2.7f, palette->accent, 1.0f);
        if (!dot_drawn)
            ki_td_soft_fill_circle(renderer, view, px + 5.0f, py + 2.5f,
                                   2.7f, palette->enemy, 1.0f);
        if (!pip_drawn) {
            ki_td_soft_fill_circle(renderer, view, px, py, 4.0f,
                                   palette->player, 1.0f);
            ki_td_soft_fill_rect(renderer, view, px - 2.0f, py - 5.0f,
                                 4.0f, 2.0f, palette->text, 1.0f);
        }
    }
}

static void draw_party_card(ki_td_soft_renderer *renderer,
                            const ki_td_view *view, sr_canvas *canvas,
                            const game_state *game,
                            const game_graphics *graphics,
                            int index, float y,
                            const render_palette *palette)
{
    const pleb_party_member *member = &game->party[index];
    uint32_t border = index == game->active_member ?
                      palette->accent : palette->wall;
    char label[96];
    ki_td_soft_fill_rect(renderer, view, 20.0f, y, 147.0f, 31.0f,
                         border, 1.0f);
    ki_td_soft_fill_rect(renderer, view, 22.0f, y + 2.0f, 143.0f, 27.0f,
                         palette->background, 1.0f);
    (void)snprintf(label, sizeof label, "%s L%d B%d %s%s",
                   game_party_name(index), member->level, member->bond,
                   game_condition_name(member->condition),
                   member->guarding ? " GUARD" : "");
    text_at(canvas, view, 26.0f, y + 4.0f, label, palette->text, 1);
    draw_rolling_bar(renderer, view, 26.0f, y + 17.0f, 68.0f, member,
                     palette);
    draw_bar(renderer, view, 98.0f, y + 17.0f, 31.0f,
             member->pp, member->max_pp, palette->accent,
             palette->background);
    (void)snprintf(label, sizeof label, "%d>%d", member->hp,
                   member->target_hp);
    text_at(canvas, view, 132.0f, y + 15.0f, label,
            member->hp > 0 ? palette->text : palette->enemy, 1);
    if (member->condition != PLEB_CONDITION_NONE) {
        static const int condition_columns[] = {0, 3, 2, 1, 2, 0, 6};
        int condition = (int)member->condition;
        if (condition >= 0 &&
            (size_t)condition < sizeof condition_columns /
                                sizeof condition_columns[0])
            (void)draw_atlas_cell(renderer, view, graphics,
                                  GAME_GRAPHICS_ITEMS_EFFECTS, 2,
                                  condition_columns[condition],
                                  151.0f, y + 14.0f, 11, 11, 1.0f);
    }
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
    else if (game->flash_ticks > 0 && index == game->target_enemy) pose = 2;
    else if (!game->reduced_motion &&
             (game->tick / UINT32_C(18)) % UINT32_C(2) != 0u)
        pose = 1;
    if (index == game->target_enemy) {
        ki_td_soft_fill_rect(renderer, view, x - 2.0f, y - 2.0f,
                             40.0f, 2.0f, palette->accent, 0.92f);
        ki_td_soft_fill_rect(renderer, view, x - 2.0f, y + 44.0f,
                             40.0f, 2.0f, palette->accent, 0.92f);
        ki_td_soft_fill_rect(renderer, view, x - 2.0f, y,
                             2.0f, 44.0f, palette->accent, 0.92f);
        ki_td_soft_fill_rect(renderer, view, x + 36.0f, y,
                             2.0f, 44.0f, palette->accent, 0.92f);
    }
    sprite_drawn = draw_atlas_cell(renderer, view, graphics,
                                   GAME_GRAPHICS_ENEMIES, enemy->kind,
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

static float timing_marker(const game_state *game)
{
    if (game->timing_pattern == PLEB_TIMING_BOUNCE) {
        int phase = (int)(game->tick % UINT32_C(48));
        if (phase > 24) phase = 48 - phase;
        return (float)phase / 24.0f;
    }
    if (game->timing_pattern == PLEB_TIMING_DOUBLE)
        return (float)(game->tick % UINT32_C(72)) / 71.0f;
    return (float)(game->tick % UINT32_C(60)) / 59.0f;
}

static void draw_timing_meter(ki_td_soft_renderer *renderer,
                              const ki_td_view *view, sr_canvas *canvas,
                              const game_state *game,
                              const render_palette *palette)
{
    float x = 189.0f;
    float width = 102.0f;
    float marker = x + width * timing_marker(game);
    ki_td_soft_fill_rect(renderer, view, x, 137.0f, width, 8.0f,
                         palette->wall, 1.0f);
    if (game->timing_pattern == PLEB_TIMING_DOUBLE) {
        ki_td_soft_fill_rect(renderer, view, x + 21.0f, 137.0f,
                             game->timing_assist ? 16.0f : 10.0f, 8.0f,
                             palette->accent, 1.0f);
        ki_td_soft_fill_rect(renderer, view, x + 70.0f, 137.0f,
                             game->timing_assist ? 16.0f : 10.0f, 8.0f,
                             palette->accent, 1.0f);
    } else {
        ki_td_soft_fill_rect(renderer, view, x + 44.0f, 137.0f,
                             game->timing_assist ? 18.0f : 12.0f, 8.0f,
                             palette->accent, 1.0f);
    }
    ki_td_soft_line(renderer, view, marker, 134.0f, marker, 148.0f,
                    2.0f, palette->text, 1.0f);
    text_at(canvas, view, 190.0f, 127.0f,
            game->timing_assist ? "TIMING [ASSIST]" : "TIMING",
            palette->text, 1);
}

static void draw_encounter(ki_td_soft_renderer *renderer,
                           const ki_td_view *world_view,
                           const ki_td_view *ui_view,
                           const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    const pleb_enemy_state *target = &game->enemies[game->target_enemy];
    const pleb_enemy_def *definition = pleb_enemy(target->kind);
    const pleb_item_def *item = pleb_item(game->selected_item);
    ki_td_rgba8 backdrop = game_graphics_backdrop(graphics, game->area);
    char label[128];
    int index;
    bool backdrop_drawn = ki_td_rgba8_is_valid(&backdrop);
    if (backdrop_drawn)
        ki_td_soft_rgba_resized(renderer, world_view, 13.0f, 33.0f,
                                &backdrop, 294, 129,
                                game->high_contrast ? 0.48f : 0.82f);
    ki_td_soft_fill_rect(renderer, world_view, 13.0f, 33.0f,
                         294.0f, 129.0f, palette->panel,
                         backdrop_drawn ? 0.68f : 0.99f);
    for (index = 0; index < PLEB_PARTY_COUNT; ++index)
        draw_party_card(renderer, world_view, canvas, game, graphics, index,
                        39.0f + (float)index * 33.0f, palette);
    for (index = 0; index < game->enemy_count; ++index)
        draw_enemy(renderer, world_view, game, index, graphics, palette);
    if (definition) {
        (void)snprintf(label, sizeof label, "TARGET %d: %.26s // %s",
                       game->target_enemy + 1, definition->name,
                       game_enemy_condition_name(target->condition));
        text_at(canvas, ui_view, 178.0f, 104.0f, label,
                palette->text, 1);
        draw_bar(renderer, world_view, 180.0f, 116.0f, 111.0f,
                 target->hp, target->max_hp, palette->enemy,
                 palette->background);
        draw_bar(renderer, world_view, 180.0f, 123.0f, 111.0f,
                 target->mood, PLEB_MAX_MOOD, palette->accent,
                 palette->background);
    }
    draw_timing_meter(renderer, world_view, canvas, game, palette);
    (void)snprintf(label, sizeof label,
                   "R%d %s // 1 BASH 2 PSI 3 ITEM 4 TALK G GUARD",
                   game->battle_round, game_party_name(game->active_member));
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
                              GAME_GRAPHICS_ITEMS_EFFECTS, 0,
                              game->selected_item, 290.0f, 147.0f,
                              11, 13, 1.0f);
    if (game->transition_ticks > 0) {
        float width = 286.0f * (float)game->transition_ticks / 12.0f;
        ki_td_soft_fill_rect(renderer, ui_view, 17.0f, 35.0f, width,
                             122.0f, palette->accent, 0.34f);
        text_at(canvas, ui_view, 111.0f, 90.0f, "ENCOUNTER!",
                palette->text, 2);
    }
}

static void draw_inventory(ki_td_soft_renderer *renderer,
                           const ki_td_view *view, const game_state *game,
                           const game_graphics *graphics,
                           const render_palette *palette)
{
    sr_canvas *canvas = ki_td_soft_canvas(renderer);
    char label[128];
    int index;
    ki_td_soft_fill_rect(renderer, view, 18.0f, 34.0f, 284.0f, 128.0f,
                         palette->panel, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          18.0f, 34.0f, 284, 128,
                          game->high_contrast ? 0.18f : 0.32f);
    (void)snprintf(label, sizeof label, "INVENTORY // TARGET %s",
                   game_party_name(game->selected_party));
    text_at(canvas, view, 26.0f, 40.0f, label, palette->accent, 1);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 2, 0,
                          254.0f, 37.0f, 12, 12, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 2, 1,
                          280.0f, 37.0f, 12, 12, 1.0f);
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        int column = index / 4;
        int row = index % 4;
        float x = 27.0f + (float)column * 138.0f;
        float y = 57.0f + (float)row * 20.0f;
        if (index == game->selected_item)
            ki_td_soft_fill_rect(renderer, view, x - 4.0f, y - 3.0f,
                                 132.0f, 17.0f, palette->accent, 1.0f);
        if (index == game->selected_item)
            (void)draw_atlas_cell(renderer, view, graphics,
                                  GAME_GRAPHICS_INTERFACE, 1, 5,
                                  x - 5.0f, y - 5.0f, 20, 20, 0.9f);
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_GRAPHICS_ITEMS_EFFECTS, 0, index,
                              x - 1.0f, y - 3.0f, 15, 17, 1.0f);
        (void)snprintf(label, sizeof label, "%s x%d",
                       item ? item->name : "?", game->inventory[index]);
        text_at(canvas, view, x + 17.0f, y, label,
                index == game->selected_item ? palette->background :
                                               palette->text, 1);
    }
    {
        const pleb_item_def *item = pleb_item(game->selected_item);
        (void)snprintf(label, sizeof label, "%.70s",
                       item ? item->description : "Nothing selected.");
        text_at(canvas, view, 27.0f, 143.0f, label, palette->text, 1);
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

static void draw_dialogue_art(ki_td_soft_renderer *renderer,
                              const ki_td_view *view,
                              const game_state *game,
                              const game_graphics *graphics)
{
    int portrait = dialogue_portrait_column(game);
    if (portrait >= 0) {
        int expression = game->dialogue_line > 0 ? 1 : 0;
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_GRAPHICS_PORTRAITS, expression, portrait,
                              18.0f, 166.0f, 43, 59, 1.0f);
    } else {
        (void)draw_atlas_cell(renderer, view, graphics,
                              GAME_GRAPHICS_ITEMS_EFFECTS, 3, 0,
                              24.0f, 179.0f, 30, 32, 0.9f);
    }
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
    ki_td_soft_fill_rect(renderer, view, 35.0f, 44.0f, 250.0f, 116.0f,
                         palette->background, 0.96f);
    ki_td_soft_fill_rect(renderer, view, 39.0f, 48.0f, 242.0f, 108.0f,
                         palette->panel, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_INTERFACE, 0, 4,
                          39.0f, 48.0f, 242, 108, 0.28f);
    text_at(canvas, view, 91.0f, 55.0f, "MAPLE LOOP SAVED", palette->accent, 2);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 0, 6,
                          78.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 1, 6,
                          143.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_CHARACTERS, 2, 6,
                          208.0f, 76.0f, 35, 45, 1.0f);
    (void)draw_atlas_cell(renderer, view, graphics,
                          GAME_GRAPHICS_ITEMS_EFFECTS, 3, 6,
                          253.0f, 54.0f, 20, 21, 1.0f);
    text_at(canvas, view, 65.0f, 125.0f,
            "THE MAILBOXES DEMAND A RECOUNT.", palette->text, 1);
    text_at(canvas, view, 81.0f, 143.0f,
            "ENTER REMINISCES // Q QUITS", palette->text, 1);
}

static void draw_dialogue_message(sr_canvas *canvas, const ki_td_view *view,
                                  const char *message, uint32_t color)
{
    char first[58];
    char second[58];
    size_t length = strlen(message);
    size_t split = length < 56u ? length : 56u;
    size_t remainder;
    if (split < length)
        while (split > 0u && message[split] != ' ') split--;
    if (split == 0u) split = length < 56u ? length : 56u;
    (void)memcpy(first, message, split);
    first[split] = '\0';
    remainder = split;
    while (remainder < length && message[remainder] == ' ') remainder++;
    (void)snprintf(second, sizeof second, "%.56s", message + remainder);
    text_at(canvas, view, 65.0f, 169.0f, first, color, 1);
    if (second[0] != '\0')
        text_at(canvas, view, 65.0f, 187.0f, second, color, 1);
}

bool game_render(ki_td_soft_renderer *renderer, const game_state *game,
                 const game_graphics *graphics)
{
    ki_td_fit_spec spec;
    ki_td_view ui_view;
    ki_td_view world_view;
    sr_canvas *canvas;
    render_palette palette;
    char status[160];
    char message[96];
    const pleb_area_def *area;
    if (!renderer || !game ||
        !ki_td_fit_spec_init(&spec, GAME_LOGICAL_WIDTH,
                             GAME_LOGICAL_HEIGHT,
                             ki_td_soft_width(renderer),
                             ki_td_soft_height(renderer)))
        return false;
    spec.scale_policy = KI_TD_SCALE_PIXEL_ART;
    spec.integer_scale_threshold = 2.0f;
    spec.minimum_scale = 0.5f;
    if (!ki_td_view_fit(&ui_view, &spec)) return false;
    world_view = ui_view;
    palette = palette_for(game);
    if (!game->reduced_motion && game->flash_ticks > 0) {
        int x = ki_td_shake_axis(game->tick, 4.0f, UINT32_C(0x77));
        int y = ki_td_shake_axis(game->tick, 3.0f, UINT32_C(0x19));
        ki_td_view_set_offset(&world_view, x, y);
    }
    ki_td_soft_clear(renderer, palette.background);
    ki_td_soft_fill_rect(renderer, &ui_view, 8.0f, 6.0f, 304.0f, 226.0f,
                         palette.panel, 1.0f);
    ki_td_soft_fill_rect(renderer, &ui_view, 12.0f, 10.0f, 296.0f, 20.0f,
                         palette.background, 1.0f);
    draw_frame_accents(renderer, &ui_view, game, graphics);
    draw_world(renderer, &world_view, game, graphics, &palette);
    if (game->mode == GAME_MODE_ENCOUNTER)
        draw_encounter(renderer, &world_view, &ui_view, game, graphics,
                       &palette);
    else if (game->mode == GAME_MODE_INVENTORY)
        draw_inventory(renderer, &ui_view, game, graphics, &palette);
    else if (game->mode == GAME_MODE_COMPLETE)
        draw_complete(renderer, &ui_view, graphics, &palette);

    ki_td_soft_fill_rect(renderer, &ui_view, 16.0f, 166.0f,
                         288.0f, 60.0f, palette.background, 0.98f);
    canvas = ki_td_soft_canvas(renderer);
    text_at(canvas, &ui_view, 18.0f, 10.0f, GAME_PROFILE.title,
            palette.accent, title_scale(&ui_view));
    area = pleb_area(game->area);
    (void)snprintf(status, sizeof status, "%.22s // CHAPTER %d // $%d",
                   area ? area->name : "NOWHERE", game->story_stage,
                   game->cash);
    text_at(canvas, &ui_view, 153.0f, 14.0f, status, palette.text, 1);
    if (game->mode == GAME_MODE_DIALOGUE) {
        draw_dialogue_art(renderer, &ui_view, game, graphics);
        draw_dialogue_message(canvas, &ui_view, game->message, palette.text);
    } else {
        (void)snprintf(message, sizeof message, "%.78s", game->message);
        text_at(canvas, &ui_view, 22.0f, 169.0f, message, palette.text, 1);
    }
    (void)snprintf(status, sizeof status,
                   "HP P%d>%d M%d>%d D%d>%d  BONDS %d/%d/%d  %s%s%s",
                   game->party[0].hp, game->party[0].target_hp,
                   game->party[1].hp, game->party[1].target_hp,
                   game->party[2].hp, game->party[2].target_hp,
                   game->party[0].bond, game->party[1].bond,
                   game->party[2].bond,
                   game->reduced_motion ? "RM " : "",
                   game->high_contrast ? "HC " : "",
                   game->timing_assist ? "TA" : "");
    if (game->mode != GAME_MODE_DIALOGUE)
        text_at(canvas, &ui_view, 22.0f, 187.0f, status, palette.accent, 1);
    if (game->mode == GAME_MODE_WORLD)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "WASD MOVE ENTER ACT I ITEMS B BATTLE F2/F3/F4 ACCESS F5 SAVE",
                palette.text, 1);
    else if (game->mode == GAME_MODE_ENCOUNTER)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "LEFT/RIGHT TARGET UP/DOWN PSI I ITEM 1-4 ACTION G GUARD ESC",
                palette.text, 1);
    else if (game->mode == GAME_MODE_INVENTORY)
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "ARROWS SELECT ENTER USE/EQUIP I OR ESC CLOSE F5 SAVE",
                palette.text, 1);
    else if (game->mode == GAME_MODE_DIALOGUE)
        text_at(canvas, &ui_view, 65.0f, 211.0f,
                "ENTER CONTINUE  ESC PAUSE  F5 SAVE",
                palette.text, 1);
    else
        text_at(canvas, &ui_view, 22.0f, 211.0f,
                "CAMPAIGN COMPLETE // F5 SAVE // Q QUIT",
                palette.text, 1);
    return ki_td_soft_pack_rgba(renderer) != NULL;
}
