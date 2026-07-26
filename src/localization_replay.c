#include "localization.h"

#include "accessibility.h"
#include "cinematics.h"
#include "content.h"
#include "game.h"
#include "graphics.h"
#include "input.h"
#include "kilix_state.h"
#include "save_slots.h"

#include <stdio.h>
#include <string.h>

#define LOCALIZATION_SCREEN_WORLD UINT32_C(1)
#define LOCALIZATION_SCREEN_ENCOUNTER UINT32_C(2)
#define LOCALIZATION_SCREEN_DIALOGUE UINT32_C(4)
#define LOCALIZATION_SCREEN_INVENTORY UINT32_C(8)
#define LOCALIZATION_SCREEN_COMPLETE UINT32_C(16)
#define LOCALIZATION_SCREEN_FORMATION UINT32_C(32)
#define LOCALIZATION_SCREEN_TRAVEL UINT32_C(64)
#define LOCALIZATION_SCREEN_SERVICE UINT32_C(128)
#define LOCALIZATION_SCREEN_POWER UINT32_C(256)
#define LOCALIZATION_SCREEN_ROLE UINT32_C(512)
#define LOCALIZATION_SCREEN_CAMPAIGN UINT32_C(1024)
#define LOCALIZATION_SCREEN_CINEMATIC UINT32_C(2048)
#define LOCALIZATION_SCREEN_FRONTEND_SELECT UINT32_C(4096)
#define LOCALIZATION_SCREEN_FRONTEND_NAMING UINT32_C(8192)
#define LOCALIZATION_SCREEN_FRONTEND_DELETE UINT32_C(16384)
#define LOCALIZATION_SCREEN_SYSTEM UINT32_C(32768)
#define LOCALIZATION_SCREEN_BINDINGS UINT32_C(65536)
#define LOCALIZATION_SCREEN_ACCESSIBILITY UINT32_C(131072)
#define LOCALIZATION_SCREEN_FRONTEND_PERSONAL UINT32_C(262144)
#define LOCALIZATION_SCREEN_ALL UINT32_C(524287)

#define LOCALIZATION_SIZE_MINIMUM UINT32_C(1)
#define LOCALIZATION_SIZE_REFERENCE UINT32_C(2)
#define LOCALIZATION_SIZE_MAXIMUM UINT32_C(4)
#define LOCALIZATION_SIZE_ALL UINT32_C(7)

#define LOCALIZATION_SCALE_STANDARD UINT32_C(1)
#define LOCALIZATION_SCALE_COMPACT UINT32_C(2)
#define LOCALIZATION_SCALE_LARGE UINT32_C(4)
#define LOCALIZATION_SCALE_ALL UINT32_C(7)

typedef struct localization_size {
    int width;
    int height;
    uint32_t mask;
} localization_size;

typedef struct localization_screen {
    const char *name;
    uint32_t mask;
} localization_screen;

static bool replay_fail(
    char *error, size_t error_size, const char *message)
{
    if (error && error_size > 0u)
        (void)snprintf(error, error_size, "%s", message);
    return false;
}

static bool prepare_world(game_state *game)
{
    int member;
    if (!game) return false;
    game_init(game);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        uint32_t member_mask =
            UINT32_C(1) << (unsigned int)member;
        if ((game->joined_mask & member_mask) == UINT32_C(0) &&
            !game_party_join(game, member))
            return false;
        game->party[member].level = PLEB_MAX_LEVEL;
        game->party[member].bond = 99;
    }
    game->story_stage = 99;
    game->known_destinations = UINT32_MAX;
    return true;
}

static int longest_item(void)
{
    size_t index;
    int longest = 0;
    for (index = 1u; index < PLEB_ITEM_COUNT; ++index)
        if (strlen(PLEB_ITEMS[index].description) >
            strlen(PLEB_ITEMS[longest].description))
            longest = (int)index;
    return longest;
}

static int longest_member_trait(void)
{
    int member;
    int longest = 0;
    for (member = 1; member < PLEB_PARTY_COUNT; ++member)
        if (strlen(PLEB_MEMBERS[member].field_trait) >
            strlen(PLEB_MEMBERS[longest].field_trait))
            longest = member;
    return longest;
}

static int longest_field_power(void)
{
    size_t index;
    int longest = -1;
    for (index = 0u; index < PLEB_PSI_COUNT; ++index) {
        const pleb_psi_def *power = &PLEB_PSI[index];
        if ((power->contexts & PLEB_POWER_FIELD_USE) == UINT32_C(0))
            continue;
        if (longest < 0 ||
            strlen(power->description) >
                strlen(PLEB_PSI[longest].description))
            longest = (int)index;
    }
    return longest;
}

static int longest_role_technique(void)
{
    size_t index;
    int longest = 0;
    for (index = 1u; index < PLEB_ROLE_TECHNIQUE_COUNT; ++index)
        if (strlen(PLEB_ROLE_TECHNIQUES[index].description) >
            strlen(PLEB_ROLE_TECHNIQUES[longest].description))
            longest = (int)index;
    return longest;
}

static int checkpoint_object(void)
{
    size_t index;
    for (index = 0u; index < PLEB_OBJECT_COUNT; ++index)
        if (PLEB_OBJECTS[index].service == PLEB_SERVICE_CHECKPOINT)
            return (int)index;
    return -1;
}

static int longest_dialogue_object(int *line_index)
{
    size_t object_index;
    size_t longest_size = 0u;
    int longest_object = -1;
    int longest_line = 0;
    for (object_index = 0u;
         object_index < PLEB_OBJECT_COUNT; ++object_index) {
        const pleb_object_def *object = &PLEB_OBJECTS[object_index];
        int line;
        for (line = 0; line < object->dialogue_count; ++line) {
            size_t length = strlen(object->dialogue[line]);
            if (length > longest_size &&
                length < sizeof ((game_state *)0)->message) {
                longest_size = length;
                longest_object = (int)object_index;
                longest_line = line;
            }
        }
    }
    if (line_index) *line_index = longest_line;
    return longest_object;
}

static int longest_cinematic(void)
{
    int index;
    int longest = 0;
    for (index = 1; index < GAME_CINEMATIC_COUNT; ++index) {
        const game_cinematic_def *candidate = game_cinematic(index);
        const game_cinematic_def *current = game_cinematic(longest);
        if (candidate && current &&
            strlen(candidate->caption) > strlen(current->caption))
            longest = index;
    }
    return longest;
}

static void prepare_input(
    pleb_input_system *input, pleb_ui_scale scale)
{
    (void)memset(input, 0, sizeof *input);
    pleb_input_set_defaults(input);
    pleb_accessibility_set_defaults(
        &input->accessibility.settings);
    input->accessibility.settings.text_speed =
        PLEB_TEXT_SPEED_INSTANT;
    input->accessibility.settings.ui_scale = scale;
    input->controller_fd = -1;
}

static void prepare_saves(
    pleb_save_system *saves, game_state *game)
{
    static const char *const names[PLEB_PARTY_COUNT] = {
        "AURELIA", "EUPHORIA", "IOANNA", "LOUISEA"
    };
    int member;
    (void)memset(saves, 0, sizeof *saves);
    saves->initialized = true;
    saves->active_slot = -1;
    saves->selected_slot = 0;
    saves->screen = PLEB_SAVE_SCREEN_SELECT;
    saves->action = PLEB_SAVE_ACTION_CONTINUE;
    saves->slots[0].status = PLEB_SAVE_SLOT_READY;
    saves->slots[0].area = 4;
    saves->slots[0].story_stage = 99;
    saves->slots[0].steps = UINT32_C(2147483647);
    for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
        (void)game_set_party_name(game, member, names[member]);
        (void)snprintf(
            saves->slots[0].party_names[member],
            sizeof saves->slots[0].party_names[member],
            "%s", game_custom_party_name(game, member));
    }
    saves->slots[1].status = PLEB_SAVE_SLOT_EMPTY;
    saves->slots[2].status = PLEB_SAVE_SLOT_CORRUPT;
    (void)snprintf(
        saves->status, sizeof saves->status,
        "Choose a separately named campaign slot.");
}

static bool render_fixture(
    ki_td_soft_renderer *renderer,
    const game_graphics *graphics,
    pleb_input_system *input,
    const localization_screen *screen)
{
    game_state game;
    pleb_save_system saves;
    int selected;
    if (!renderer || !input || !screen || !prepare_world(&game))
        return false;
    input->overlay_page = PLEB_INPUT_OVERLAY_CLOSED;
    (void)snprintf(
        game.message, sizeof game.message,
        "Every neighborhood report remains readable at the edge of the screen.");

    switch (screen->mask) {
    case LOCALIZATION_SCREEN_WORLD:
        break;
    case LOCALIZATION_SCREEN_ENCOUNTER:
        if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
            return false;
        game.transition_ticks = 0;
        break;
    case LOCALIZATION_SCREEN_DIALOGUE: {
        int line = 0;
        selected = longest_dialogue_object(&line);
        if (selected < 0) return false;
        game.mode = GAME_MODE_DIALOGUE;
        game.dialogue_object = selected;
        game.dialogue_line = line;
        (void)snprintf(
            game.message, sizeof game.message, "%s",
            PLEB_OBJECTS[selected].dialogue[line]);
        break;
    }
    case LOCALIZATION_SCREEN_INVENTORY:
        selected = longest_item();
        game.mode = GAME_MODE_INVENTORY;
        game.return_mode = GAME_MODE_WORLD;
        game.inventory_owner = PLEB_ROLE_KID;
        game.inventory_verb = PLEB_INVENTORY_HELP;
        game.selected_item = selected;
        game.personal_inventory[PLEB_ROLE_KID][selected] = 1;
        break;
    case LOCALIZATION_SCREEN_COMPLETE:
        game.mode = GAME_MODE_COMPLETE;
        game.campaign_complete = true;
        game.cinematic_index = -1;
        break;
    case LOCALIZATION_SCREEN_FORMATION:
        game.mode = GAME_MODE_FORMATION;
        game.return_mode = GAME_MODE_WORLD;
        game.selected_party = longest_member_trait();
        break;
    case LOCALIZATION_SCREEN_TRAVEL:
        game.mode = GAME_MODE_TRAVEL;
        game.return_mode = GAME_MODE_WORLD;
        game.selected_destination = 5;
        break;
    case LOCALIZATION_SCREEN_SERVICE:
        selected = checkpoint_object();
        if (selected < 0) return false;
        game.mode = GAME_MODE_SERVICE;
        game.return_mode = GAME_MODE_WORLD;
        game.service_object = selected;
        game.service_owner = PLEB_ROLE_KID;
        game.service_action = PLEB_SERVICE_HELP;
        game.remote_service_uses = UINT32_C(1);
        break;
    case LOCALIZATION_SCREEN_POWER:
        selected = longest_field_power();
        if (selected < 0 || selected >= 32) return false;
        game.mode = GAME_MODE_POWER;
        game.return_mode = GAME_MODE_WORLD;
        game.active_member = PLEB_PSI[selected].owner;
        game.selected_psi[game.active_member] = selected;
        game.party[game.active_member].learned_psi |=
            UINT32_C(1) << (unsigned int)selected;
        break;
    case LOCALIZATION_SCREEN_ROLE:
        selected = longest_role_technique();
        if (game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
            return false;
        game.transition_ticks = 0;
        game.mode = GAME_MODE_ROLE;
        game.return_mode = GAME_MODE_ENCOUNTER;
        game.active_member = PLEB_ROLE_TECHNIQUES[selected].owner;
        game.selected_role_technique[game.active_member] = selected;
        break;
    case LOCALIZATION_SCREEN_CAMPAIGN:
        game.mode = GAME_MODE_CAMPAIGN;
        game.return_mode = GAME_MODE_WORLD;
        break;
    case LOCALIZATION_SCREEN_CINEMATIC:
        game.mode = GAME_MODE_CINEMATIC;
        game.cinematic_index = longest_cinematic();
        break;
    case LOCALIZATION_SCREEN_FRONTEND_SELECT:
        prepare_saves(&saves, &game);
        return game_render_save_system_with_input(
            renderer, &saves, &game, graphics, input);
    case LOCALIZATION_SCREEN_FRONTEND_NAMING:
        prepare_saves(&saves, &game);
        saves.screen = PLEB_SAVE_SCREEN_NAMING;
        saves.rename_existing = true;
        saves.name_member = 1;
        saves.keyboard_cursor = 9;
        return game_render_save_system_with_input(
            renderer, &saves, &game, graphics, input);
    case LOCALIZATION_SCREEN_FRONTEND_PERSONAL:
        prepare_saves(&saves, &game);
        saves.screen = PLEB_SAVE_SCREEN_PERSONAL;
        saves.rename_existing = true;
        saves.personal_prompt = 1;
        saves.keyboard_cursor = 19;
        (void)game_set_personal_value(&game, 0, "Pudding");
        (void)game_set_personal_value(&game, 1, "Hush");
        return game_render_save_system_with_input(
            renderer, &saves, &game, graphics, input);
    case LOCALIZATION_SCREEN_FRONTEND_DELETE:
        prepare_saves(&saves, &game);
        saves.screen = PLEB_SAVE_SCREEN_DELETE_CONFIRM;
        return game_render_save_system_with_input(
            renderer, &saves, &game, graphics, input);
    case LOCALIZATION_SCREEN_SYSTEM:
        input->overlay_page = PLEB_INPUT_OVERLAY_SYSTEM;
        input->system_cursor = 3;
        break;
    case LOCALIZATION_SCREEN_BINDINGS:
        input->overlay_page = PLEB_INPUT_OVERLAY_BINDINGS;
        input->binding_cursor = PLEB_INPUT_POWER;
        input->binding_column = 2;
        input->binding_scroll = PLEB_INPUT_INVENTORY;
        input->capture = true;
        (void)snprintf(
            input->status, sizeof input->status,
            "Press the new input; conflicting bindings exchange places.");
        break;
    case LOCALIZATION_SCREEN_ACCESSIBILITY:
        input->overlay_page = PLEB_INPUT_OVERLAY_ACCESSIBILITY;
        input->accessibility_cursor = PLEB_ACCESS_ROLLING_HP;
        input->accessibility_scroll = 0;
        (void)snprintf(
            input->status, sizeof input->status,
            "Left and right change the selected setting immediately.");
        break;
    default:
        return false;
    }
    return game_render_with_input(
        renderer, &game, graphics, input);
}

static void fold_frame(
    pleb_localization_replay_report *report,
    uint32_t screen_mask, int width, int height,
    pleb_ui_scale scale, int draws)
{
    uint32_t values[5];
    values[0] = screen_mask;
    values[1] = (uint32_t)width;
    values[2] = (uint32_t)height;
    values[3] = (uint32_t)scale;
    values[4] = (uint32_t)draws;
    report->hash ^= kilixstate_crc32(values, sizeof values);
    report->hash *= UINT32_C(16777619);
}

bool pleb_localization_replay_test(
    pleb_localization_replay_report *report,
    char *error, size_t error_size)
{
    static const localization_size sizes[] = {
        {640, 400, LOCALIZATION_SIZE_MINIMUM},
        {960, 540, LOCALIZATION_SIZE_REFERENCE},
        {1280, 800, LOCALIZATION_SIZE_MAXIMUM}
    };
    static const pleb_ui_scale scales[] = {
        PLEB_UI_SCALE_STANDARD,
        PLEB_UI_SCALE_COMPACT,
        PLEB_UI_SCALE_LARGE
    };
    static const localization_screen screens[] = {
        {"world", LOCALIZATION_SCREEN_WORLD},
        {"encounter", LOCALIZATION_SCREEN_ENCOUNTER},
        {"dialogue", LOCALIZATION_SCREEN_DIALOGUE},
        {"inventory", LOCALIZATION_SCREEN_INVENTORY},
        {"complete", LOCALIZATION_SCREEN_COMPLETE},
        {"formation", LOCALIZATION_SCREEN_FORMATION},
        {"travel", LOCALIZATION_SCREEN_TRAVEL},
        {"service", LOCALIZATION_SCREEN_SERVICE},
        {"power", LOCALIZATION_SCREEN_POWER},
        {"role", LOCALIZATION_SCREEN_ROLE},
        {"campaign", LOCALIZATION_SCREEN_CAMPAIGN},
        {"cinematic", LOCALIZATION_SCREEN_CINEMATIC},
        {"frontend-select", LOCALIZATION_SCREEN_FRONTEND_SELECT},
        {"frontend-naming", LOCALIZATION_SCREEN_FRONTEND_NAMING},
        {"frontend-personal", LOCALIZATION_SCREEN_FRONTEND_PERSONAL},
        {"frontend-delete", LOCALIZATION_SCREEN_FRONTEND_DELETE},
        {"system", LOCALIZATION_SCREEN_SYSTEM},
        {"bindings", LOCALIZATION_SCREEN_BINDINGS},
        {"accessibility", LOCALIZATION_SCREEN_ACCESSIBILITY}
    };
    ki_td_soft_renderer renderer = {0};
    game_graphics graphics = {0};
    pleb_input_system input;
    pleb_localization_layout_audit audit;
    pleb_locale_mode prior_mode;
    size_t size_index;
    size_t scale_index;
    size_t screen_index;
    bool passed = false;
    if (!pleb_localization_catalog_replay_test(
            report, error, error_size))
        return false;
    prior_mode = pleb_localization_mode();
    pleb_localization_set_mode(PLEB_LOCALE_PSEUDO);
    if (!ki_td_soft_renderer_init(
            &renderer, sizes[0].width, sizes[0].height)) {
        (void)replay_fail(
            error, error_size,
            "cannot initialize localization renderer");
        goto done;
    }
    if (!game_graphics_init(&graphics)) {
        (void)replay_fail(
            error, error_size,
            "cannot load packaged graphics for localization replay");
        goto done;
    }
    pleb_localization_audit_begin(&audit);
    for (size_index = 0u;
         size_index < sizeof sizes / sizeof sizes[0]; ++size_index) {
        if (!ki_td_soft_renderer_resize(
                &renderer, sizes[size_index].width,
                sizes[size_index].height)) {
            (void)replay_fail(
                error, error_size,
                "cannot resize localization renderer");
            goto audit_done;
        }
        report->size_mask |= sizes[size_index].mask;
        for (scale_index = 0u;
             scale_index < sizeof scales / sizeof scales[0];
             ++scale_index) {
            report->scale_mask |=
                UINT32_C(1) << (unsigned int)scales[scale_index];
            for (screen_index = 0u;
                 screen_index <
                    sizeof screens / sizeof screens[0];
                 ++screen_index) {
                int clipped_before = audit.clipped;
                int draws_before = audit.draws;
                char message[256];
                prepare_input(&input, scales[scale_index]);
                if (!render_fixture(
                        &renderer, &graphics, &input,
                        &screens[screen_index])) {
                    (void)snprintf(
                        message, sizeof message,
                        "cannot render pseudolocale %s fixture",
                        screens[screen_index].name);
                    (void)replay_fail(
                        error, error_size, message);
                    goto audit_done;
                }
                if (audit.clipped != clipped_before) {
                    (void)snprintf(
                        message, sizeof message,
                        "pseudolocale canvas clipping on %s at %dx%d scale %d",
                        screens[screen_index].name,
                        sizes[size_index].width,
                        sizes[size_index].height,
                        (int)scales[scale_index]);
                    if (audit.clipped_text[0] != '\0')
                        (void)snprintf(
                            message, sizeof message,
                            "pseudolocale canvas clipping on %s at "
                            "%dx%d scale %d: %.95s",
                            screens[screen_index].name,
                            sizes[size_index].width,
                            sizes[size_index].height,
                            (int)scales[scale_index],
                            audit.clipped_text);
                    (void)replay_fail(
                        error, error_size, message);
                    goto audit_done;
                }
                report->screen_mask |=
                    screens[screen_index].mask;
                report->frames++;
                fold_frame(
                    report, screens[screen_index].mask,
                    sizes[size_index].width,
                    sizes[size_index].height,
                    scales[scale_index],
                    audit.draws - draws_before);
            }
        }
    }
    report->draws = audit.draws;
    report->clipped = audit.clipped;
    report->hash ^= audit.hash;
    report->hash *= UINT32_C(16777619);
    if (report->screen_mask != LOCALIZATION_SCREEN_ALL ||
        report->scale_mask != LOCALIZATION_SCALE_ALL ||
        report->size_mask != LOCALIZATION_SIZE_ALL ||
        report->frames != 171 ||
        report->clipped != 0) {
        (void)replay_fail(
            error, error_size,
            "localization render matrix coverage is incomplete");
        goto audit_done;
    }
    if (PLEB_LOCALIZATION_EXPECTED_REPLAY_CRC != UINT32_C(0) &&
        report->hash != PLEB_LOCALIZATION_EXPECTED_REPLAY_CRC) {
        (void)replay_fail(
            error, error_size,
            "localization render replay hash changed");
        goto audit_done;
    }
    passed = true;

audit_done:
    report->draws = audit.draws;
    report->clipped = audit.clipped;
    pleb_localization_audit_end();
done:
    game_graphics_destroy(&graphics);
    ki_td_soft_renderer_destroy(&renderer);
    pleb_localization_set_mode(prior_mode);
    return passed;
}
