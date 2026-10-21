#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

bool game_inventory_replay_test(pleb_inventory_replay_report *report,
                                char *error, size_t error_size)
{
    pleb_inventory_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    int legacy[PLEB_INVENTORY_COUNT] = {
        11, 12, 13, 14, 15, 16, 17, 18
    };
    int mustard = pleb_item_index("pocket_mustard");
    int dough = pleb_item_index("pocket_dough");
    int bread = pleb_item_index("pocket_bread");
    int broken = pleb_item_index("busted_beeper");
    int repaired = pleb_item_index("courtesy_beeper");
    int final_head = pleb_item_index("listening_crown");
    int rest_object = pleb_object_index("receipt_motel");
    int loadout[PLEB_EQUIPMENT_SLOT_COUNT] = {
        pleb_item_index("bent_bat"),
        pleb_item_index("raincoat"),
        pleb_item_index("courtesy_crown"),
        pleb_item_index("friendship_pin")
    };
    int owner;
    int item;

    result.hash = UINT32_C(0x811c9dc5);
    if (mustard < 0 || dough < 0 || bread < 0 ||
        broken < 0 || repaired < 0 || final_head < 0 ||
        rest_object < 0 ||
        loadout[PLEB_EQUIPMENT_WEAPON] < 0 ||
        loadout[PLEB_EQUIPMENT_BODY] < 0 ||
        loadout[PLEB_EQUIPMENT_HEAD] < 0 ||
        loadout[PLEB_EQUIPMENT_CHARM] < 0)
        return pb_fail_test(error, error_size,
                         "item lifecycle stable ids are missing");
    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(error, error_size,
                         "inventory capacity setup could not join Beryl");
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(
        game.group_inventory, 0,
        sizeof game.group_inventory);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        for (item = 0; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
            if (!pb_inventory_add(&game, owner, item, 1))
                return pb_fail_test(error, error_size,
                                 "personal slot fill was rejected");
        result.operations += PLEB_PERSONAL_INVENTORY_SLOTS;
        result.capacity_samples++;
        if (game_inventory_used_slots(&game, owner) !=
                PLEB_PERSONAL_INVENTORY_SLOTS ||
            pb_inventory_can_add(
                &game, owner, PLEB_PERSONAL_INVENTORY_SLOTS, 1))
            return pb_fail_test(error, error_size,
                             "distinct personal stack exceeded capacity");
        result.capacity_samples++;
        if (!pb_inventory_add(
                &game, owner, 0, PLEB_ITEM_STACK_LIMIT - 1) ||
            game_inventory_quantity(&game, owner, 0) !=
                PLEB_ITEM_STACK_LIMIT)
            return pb_fail_test(error, error_size,
                             "existing stack did not use its remaining room");
        result.operations++;
        result.capacity_samples++;
        if (pb_inventory_add(&game, owner, 0, 1))
            return pb_fail_test(error, error_size,
                             "personal stack exceeded its quantity limit");
        (void)memset(
            game.personal_inventory[owner], 0,
            sizeof game.personal_inventory[owner]);
    }
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CAPACITY;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    game.personal_inventory[PLEB_ROLE_KID][0] = 2;
    game.personal_inventory[PLEB_ROLE_PAL][0] = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_GIVE) != GAME_EVENT_CONFIRM)
        return pb_fail_test(error, error_size,
                         "GIVE verb could not select a recipient");
    if (game_menu_move(&game, 1, 0) != GAME_EVENT_CURSOR ||
        game.inventory_target != PLEB_ROLE_ODDBALL ||
        game_menu_move(&game, -1, 0) != GAME_EVENT_CURSOR ||
        game.inventory_target != PLEB_ROLE_PAL ||
        game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 1)
        return pb_fail_test(error, error_size,
                         "personal item handoff was not atomic");
    result.operations += 4;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_PAL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_PAL]);
    for (item = 1; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 0)
        return pb_fail_test(error, error_size,
                         "full-recipient handoff did not roll back");
    result.operations++;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_PAL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_PAL]);
    for (item = 0; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 0 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 2)
        return pb_fail_test(error, error_size,
                         "full recipient rejected an existing stack");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_GIVE;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_DROP) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "DROP did not remove exactly one item");
    result.operations += 2;
    game.selected_item = 6;
    game.group_inventory[6] = 1;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.group_inventory[6] != 1)
        return pb_fail_test(error, error_size,
                         "DROP mutated a protected group good");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_DROP;

    game.selected_item = 5;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_HELP) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_CONFIRM ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "HELP changed inventory ownership");
    result.operations += 2;
    if (game_back(&game) != GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "inventory cancellation changed ownership");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_HELP;

    game_init(&game);
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_GIVE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 1)
        return pb_fail_test(error, error_size,
                         "controller GIVE path did not transfer one item");
    result.controller_steps += 3;
    result.operations += 3;
    game.personal_inventory[PLEB_ROLE_PAL][0] = 0;
    for (item = 1; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
    if (game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_PAL][0] != 0)
        return pb_fail_test(
            error, error_size,
            "controller full-recipient GIVE was not atomic");
    result.controller_steps++;
    result.operations++;
    game.group_inventory[6] = 1;
    if (game_apply_control(
            &game, PLEB_CONTROL_DROP) !=
            GAME_EVENT_CONFIRM)
        return pb_fail_test(error, error_size,
                         "controller DROP verb was not selectable");
    result.controller_steps++;
    for (item = 0;
         item < PLEB_INVENTORY_COUNT &&
         game.selected_item != 6; ++item) {
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) !=
                GAME_EVENT_CURSOR)
            return pb_fail_test(error, error_size,
                             "controller could not reach protected goods");
        result.controller_steps++;
    }
    if (game.selected_item != 6 ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ERROR ||
        game.group_inventory[6] != 1)
        return pb_fail_test(error, error_size,
                         "controller DROP mutated protected goods");
    result.controller_steps++;
    result.operations++;
    if (game_apply_control(
            &game, PLEB_CONTROL_HELP) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD ||
        game.group_inventory[6] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "controller HELP/cancel path changed inventory");
    result.controller_steps += 3;
    result.operations += 3;

    game_init(&game);
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game_apply_control(
            &game, PLEB_CONTROL_DROP) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 1 ||
        game_apply_control(
            &game, PLEB_CONTROL_CANCEL) !=
            GAME_EVENT_CANCEL ||
        game.mode != GAME_MODE_WORLD)
        return pb_fail_test(error, error_size,
                         "controller USE/DROP path drifted");
    result.controller_steps += 6;
    result.operations += 6;

    game_init(&game);
    game.personal_inventory[PLEB_ROLE_KID][3] = 1;
    game.selected_item = 3;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) !=
            GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) !=
            GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != 3 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 0)
        return pb_fail_test(error, error_size,
                         "controller EQUIP path drifted");
    result.controller_steps += 3;
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CONTROLLER;

    game_init(&game);
    game.party[PLEB_ROLE_KID].target_hp -= 20;
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 0;
    if (game_inventory_select_verb(
            &game, PLEB_INVENTORY_USE) != GAME_EVENT_CONFIRM ||
        game_action(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "USE did not consume and apply a healing item");
    result.operations += 2;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "no-effect USE consumed an item");
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_USE;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 3;
    game.personal_inventory[PLEB_ROLE_KID][3] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 3, &preview) ||
            preview.slot != PLEB_EQUIPMENT_WEAPON ||
            !preview.owned || !preview.eligible ||
            !preview.return_fits ||
            preview.attack_after != preview.attack_before + 6 ||
            preview.accuracy_after !=
                preview.accuracy_before + 7)
            return pb_fail_test(error, error_size,
                             "weapon compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != 3 ||
        game.personal_inventory[PLEB_ROLE_KID][3] != 0)
        return pb_fail_test(error, error_size,
                         "equipment did not leave carried inventory");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 4;
    game.personal_inventory[PLEB_ROLE_KID][4] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 4, &preview) ||
            preview.slot != PLEB_EQUIPMENT_BODY ||
            !preview.eligible || !preview.return_fits ||
            preview.defense_after != preview.defense_before + 4 ||
            preview.evasion_after != preview.evasion_before + 2 ||
            preview.resistance_after !=
                preview.resistance_before + 10 ||
            (preview.immunities_after &
             (UINT32_C(1) << PLEB_CONDITION_BLUE)) == 0u)
            return pb_fail_test(error, error_size,
                             "body compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].body != 4)
        return pb_fail_test(error, error_size,
                         "body equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = 5;
    game.personal_inventory[PLEB_ROLE_PAL][5] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_PAL, 5, &preview) ||
            preview.slot != PLEB_EQUIPMENT_CHARM ||
            !preview.eligible || !preview.return_fits ||
            preview.attack_after != preview.attack_before + 1 ||
            preview.defense_after != preview.defense_before + 1 ||
            preview.accuracy_after !=
                preview.accuracy_before + 2 ||
            preview.evasion_after != preview.evasion_before + 3 ||
            preview.resistance_after !=
                preview.resistance_before + 8)
            return pb_fail_test(error, error_size,
                             "charm compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_PAL].charm != 5)
        return pb_fail_test(error, error_size,
                         "charm equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_ODDBALL, 8, &preview) ||
            preview.slot != PLEB_EQUIPMENT_HEAD ||
            !preview.eligible || !preview.return_fits ||
            preview.defense_after != preview.defense_before + 2 ||
            preview.accuracy_after !=
                preview.accuracy_before + 3 ||
            preview.resistance_after !=
                preview.resistance_before + 6 ||
            (preview.immunities_after &
             (UINT32_C(1) << PLEB_CONDITION_DIZZY)) == 0u)
            return pb_fail_test(error, error_size,
                             "head compare preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_ODDBALL].head != 8 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][8] != 0)
        return pb_fail_test(error, error_size,
                         "head equipment slot did not equip");
    result.operations++;

    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = 8;
    game.personal_inventory[PLEB_ROLE_KID][8] = 1;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_KID, 8, &preview) ||
            preview.eligible || !preview.owned)
            return pb_fail_test(error, error_size,
                             "member restriction preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_KID].head != -1 ||
        game.personal_inventory[PLEB_ROLE_KID][8] != 1)
        return pb_fail_test(error, error_size,
                         "restricted head equipment was not rejected");
    result.operations++;

    game_init(&game);
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = 8;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_ODDBALL], 0,
        sizeof game.personal_inventory[PLEB_ROLE_ODDBALL]);
    game.personal_inventory[PLEB_ROLE_ODDBALL][0] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][1] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][2] = 1;
    game.personal_inventory[PLEB_ROLE_ODDBALL][8] = 2;
    game.party[PLEB_ROLE_ODDBALL].head = 9;
    {
        pleb_equipment_preview preview;
        if (!game_equipment_preview(
                &game, PLEB_ROLE_ODDBALL, 8, &preview) ||
            !preview.eligible || preview.return_fits ||
            preview.equipped_item != 9)
            return pb_fail_test(error, error_size,
                             "full replacement preview drifted");
        result.preview_samples++;
    }
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_ODDBALL].head != 9 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][8] != 2 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][9] != 0)
        return pb_fail_test(error, error_size,
                         "equipment replacement did not roll back at capacity");
    result.operations++;
    game_init(&game);
    game.party[PLEB_ROLE_KID].head = 8;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "validator accepted ineligible equipment");
    result.operations++;
    result.coverage_mask |=
        GAME_REPLAY_INVENTORY_EQUIP |
        GAME_REPLAY_INVENTORY_PREVIEW;

    game_init(&game);
    game.group_inventory[6] = 2;
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner)
        if (game_inventory_quantity(&game, owner, 6) != 2)
            return pb_fail_test(error, error_size,
                             "group good was not visible to every member");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_KID;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_item = 6;
    game.inventory_verb = PLEB_INVENTORY_GIVE;
    if (game_action(&game) != GAME_EVENT_ERROR ||
        game.group_inventory[6] != 2)
        return pb_fail_test(error, error_size,
                         "GIVE mutated a protected group good");
    result.operations += PLEB_PARTY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_KEY;

    game_init(&game);
    game.personal_inventory[PLEB_ROLE_PAL][2] = 7;
    if (!game_party_leave(&game, PLEB_ROLE_PAL) ||
        game.personal_inventory[PLEB_ROLE_PAL][2] != 7 ||
        !game_party_join(&game, PLEB_ROLE_PAL) ||
        game.personal_inventory[PLEB_ROLE_PAL][2] != 7)
        return pb_fail_test(error, error_size,
                         "leave and rejoin lost personal inventory");
    game.party[PLEB_ROLE_PAL].hp = 0;
    game.party[PLEB_ROLE_PAL].target_hp = 0;
    if (game.personal_inventory[PLEB_ROLE_PAL][2] != 7 ||
        !game_validate(&game, error, error_size))
        return pb_fail_test(error, error_size,
                         "knockout changed personal inventory");
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_LIFECYCLE;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(error, error_size,
                         "inventory save setup could not join Beryl");
    game.personal_inventory[PLEB_ROLE_PAL][2] = 4;
    game.personal_inventory[PLEB_ROLE_ODDBALL][3] = 2;
    game.personal_inventory[PLEB_ROLE_INVENTOR][4] = 1;
    game.personal_inventory[PLEB_ROLE_INVENTOR][8] = 2;
    if (!pb_inventory_add(&game, PLEB_ROLE_PAL, mustard, 2) ||
        !pb_inventory_add(&game, PLEB_ROLE_INVENTOR, dough, 1) ||
        !pb_inventory_add(&game, PLEB_ROLE_INVENTOR, broken, 1))
        return pb_fail_test(error, error_size,
                         "v16 lifecycle save setup exceeded capacity");
    game.selected_modifier[PLEB_ROLE_PAL] = mustard;
    game.item_age[PLEB_ROLE_INVENTOR][dough] = UINT8_C(3);
    game.repair_progress[PLEB_ROLE_INVENTOR][broken] = UINT8_C(6);
    game.rest_count = UINT32_C(7);
    game.group_inventory[6] = 3;
    game.group_inventory[7] = 1;
    game.party[PLEB_ROLE_KID].head = final_head;
    game.party[PLEB_ROLE_PAL].head = 9;
    game.party[PLEB_ROLE_ODDBALL].head = 8;
    game.party[PLEB_ROLE_INVENTOR].head = 8;
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = 2;
    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.inventory_verb = PLEB_INVENTORY_GIVE;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_INVENTORY ||
        restored.inventory_owner != PLEB_ROLE_PAL ||
        restored.inventory_target != PLEB_ROLE_ODDBALL ||
        restored.inventory_verb != PLEB_INVENTORY_GIVE ||
        restored.personal_inventory[PLEB_ROLE_PAL][2] != 4 ||
        restored.personal_inventory[PLEB_ROLE_ODDBALL][3] != 2 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][4] != 1 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][8] != 2 ||
        restored.personal_inventory[PLEB_ROLE_PAL][mustard] != 2 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][dough] != 1 ||
        restored.personal_inventory[PLEB_ROLE_INVENTOR][broken] != 1 ||
        restored.selected_modifier[PLEB_ROLE_PAL] != mustard ||
        restored.item_age[PLEB_ROLE_INVENTOR][dough] != UINT8_C(3) ||
        restored.repair_progress[PLEB_ROLE_INVENTOR][broken] !=
            UINT8_C(6) ||
        restored.rest_count != UINT32_C(7) ||
        restored.group_inventory[6] != 3 ||
        restored.group_inventory[7] != 1 ||
        restored.party[PLEB_ROLE_KID].head != final_head ||
        restored.party[PLEB_ROLE_PAL].head != 9 ||
        restored.party[PLEB_ROLE_ODDBALL].head != 8 ||
        restored.party[PLEB_ROLE_INVENTOR].head != 8 ||
        game_save_encode(&restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0)
        return pb_fail_test(error, error_size,
                         "v16 item lifecycles did not round-trip exactly");
    result.operations += 2;
    result.roundtrips++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_SAVE;

    roundtrip[GAME_V13_USED_BYTES] = UINT8_C(7);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted a personal key-item count");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES +
              GAME_V15_PERSONAL_BYTES] |= UINT8_C(0x80);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted reserved inventory-state bits");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES +
              GAME_V15_PERSONAL_BYTES + 1u] =
        (uint8_t)((roundtrip[
            GAME_V13_USED_BYTES +
            GAME_V15_PERSONAL_BYTES + 1u] &
            UINT8_C(0xf0)) | UINT8_C(0x0f));
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted an unknown head ordinal");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES] = UINT8_C(0);
    roundtrip[GAME_V13_USED_BYTES + 1u] = UINT8_C(0);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted a sparse inventory gap");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V13_USED_BYTES + 2u] =
        roundtrip[GAME_V13_USED_BYTES];
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted duplicate sparse item ids");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_V15_USED_BYTES] = (uint8_t)(dough + 1);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder armed a non-modifier item");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 2u] =
        (uint8_t)(PLEB_ITEMS[dough].transform_steps + 1);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted an oversized item deadline");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u] =
        UINT8_C(0);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted a partial lifecycle record");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 4u] =
        roundtrip[
            GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u];
    roundtrip[
        GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 5u] =
        roundtrip[
            GAME_V15_USED_BYTES + PLEB_PARTY_COUNT + 4u + 1u];
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted duplicate lifecycle records");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    (void)memset(
        roundtrip + GAME_V15_USED_BYTES +
            PLEB_PARTY_COUNT + 4u,
        0, 4u);
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted a lifecycle record gap");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[GAME_SAVE_BYTES - 1u] = 1u;
    if (game_save_decode(&restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(error, error_size,
                         "decoder accepted nonzero v16 padding");
    result.operations += 11;
    result.codec_samples += 12;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_CODEC;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !pb_migrate_legacy_inventory(&game, legacy))
        return pb_fail_test(error, error_size,
                         "legacy shared inventory did not migrate");
    for (item = 0; item < 4; ++item)
        if (game.personal_inventory[PLEB_ROLE_KID][item] !=
            legacy[item])
            return pb_fail_test(error, error_size,
                             "legacy first-owner distribution drifted");
    for (item = 4; item < 6; ++item)
        if (game.personal_inventory[PLEB_ROLE_PAL][item] !=
            legacy[item])
            return pb_fail_test(error, error_size,
                             "legacy overflow distribution drifted");
    if (game.group_inventory[6] != legacy[6] ||
        game.group_inventory[7] != legacy[7] ||
        game_inventory_used_slots(
            &game, PLEB_ROLE_KID) !=
            PLEB_PERSONAL_INVENTORY_SLOTS ||
        game_inventory_used_slots(&game, PLEB_ROLE_PAL) != 2 ||
        !game_validate(&game, error, error_size))
        return pb_fail_test(error, error_size,
                         "legacy inventory ownership was not lossless");
    legacy[0] = PLEB_ITEM_STACK_LIMIT + 1;
    if (pb_migrate_legacy_inventory(&game, legacy))
        return pb_fail_test(error, error_size,
                         "legacy migration accepted an oversized stack");
    result.operations += PLEB_INVENTORY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_MIGRATION;

    game_init(&game);
    for (owner = 0; owner < PLEB_PARTY_COUNT; ++owner) {
        game.personal_inventory[owner][0] =
            PLEB_ITEM_STACK_LIMIT;
        for (item = 1; item < PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
            game.personal_inventory[owner][item] = 1;
    }
    if (!pb_interact_object_for_test(&game, 0) ||
        game.story_stage != 0 ||
        game.object_flags != UINT64_C(0) ||
        (game.joined_mask &
         (UINT32_C(1) <<
          (unsigned int)PLEB_ROLE_INVENTOR)) != 0u ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][0] !=
            PLEB_ITEM_STACK_LIMIT)
        return pb_fail_test(error, error_size,
                         "full mandatory reward consumed story progress");
    result.operations++;

    game_init(&game);
    for (item = 0; item <= PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
        game.personal_inventory[PLEB_ROLE_KID][item] = 1;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "validator accepted five personal stacks");
    game_init(&game);
    game.group_inventory[0] = 1;
    if (game_validate(&game, NULL, 0u))
        return pb_fail_test(error, error_size,
                         "validator accepted a personal item as group goods");
    result.operations += 2;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, mustard, 1))
        return pb_fail_test(error, error_size,
                         "preferred modifier setup exceeded capacity");
    game.party[PLEB_ROLE_KID].target_hp -= 70;
    game.selected_item = mustard;
    if (game_apply_control(
            &game, PLEB_CONTROL_INVENTORY) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_USE) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ITEM ||
        game.selected_modifier[PLEB_ROLE_KID] != mustard ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 1)
        return pb_fail_test(error, error_size,
                         "controller could not arm a food modifier");
    result.controller_steps += 3;
    for (item = mustard; item < PLEB_INVENTORY_COUNT; ++item) {
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) != GAME_EVENT_CURSOR)
            return pb_fail_test(error, error_size,
                             "controller could not reach modified food");
        result.controller_steps++;
    }
    if (game.selected_item != 0 ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].target_hp !=
            game.party[PLEB_ROLE_KID].max_hp - 10 ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 0 ||
        game.selected_modifier[PLEB_ROLE_KID] != -1)
        return pb_fail_test(error, error_size,
                         "preferred modifier did not apply 150 percent");
    result.controller_steps++;
    game.selected_item = mustard;
    if (game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][0] != 2)
        return pb_fail_test(error, error_size,
                         "depleted modifier was accepted");
    result.controller_steps++;
    result.modifier_samples += 3;
    result.operations += 10;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_PAL, mustard, 1) ||
        !pb_inventory_add(&game, PLEB_ROLE_PAL, 0, 1))
        return pb_fail_test(error, error_size,
                         "neutral modifier setup exceeded capacity");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_PAL;
    game.inventory_target = PLEB_ROLE_PAL;
    game.selected_party = PLEB_ROLE_PAL;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_PAL].target_hp -= 60;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return pb_fail_test(error, error_size,
                         "neutral modifier could not arm");
    game.selected_item = 0;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_PAL].target_hp !=
            game.party[PLEB_ROLE_PAL].max_hp - 20 ||
        game.personal_inventory[PLEB_ROLE_PAL][mustard] != 0)
        return pb_fail_test(error, error_size,
                         "neutral modifier did not apply 100 percent");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_ODDBALL, mustard, 1) ||
        !pb_inventory_add(&game, PLEB_ROLE_ODDBALL, 0, 1))
        return pb_fail_test(error, error_size,
                         "reduced modifier setup exceeded capacity");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_ODDBALL;
    game.inventory_target = PLEB_ROLE_ODDBALL;
    game.selected_party = PLEB_ROLE_ODDBALL;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_ODDBALL].target_hp -= 60;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return pb_fail_test(error, error_size,
                         "reduced modifier could not arm");
    game.selected_item = 0;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_ODDBALL].target_hp !=
            game.party[PLEB_ROLE_ODDBALL].max_hp - 30 ||
        game.personal_inventory[PLEB_ROLE_ODDBALL][mustard] != 0)
        return pb_fail_test(error, error_size,
                         "reduced modifier did not apply 75 percent");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !pb_inventory_add(&game, PLEB_ROLE_INVENTOR, mustard, 1) ||
        !pb_inventory_add(&game, PLEB_ROLE_INVENTOR, 0, 1))
        return pb_fail_test(error, error_size,
                         "incompatible modifier setup failed");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.inventory_owner = PLEB_ROLE_INVENTOR;
    game.inventory_target = PLEB_ROLE_INVENTOR;
    game.selected_party = PLEB_ROLE_INVENTOR;
    game.selected_item = mustard;
    game.party[PLEB_ROLE_INVENTOR].target_hp -= 50;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_ITEM)
        return pb_fail_test(error, error_size,
                         "incompatible modifier could not arm");
    game.selected_item = 0;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_ERROR ||
        game.party[PLEB_ROLE_INVENTOR].target_hp !=
            game.party[PLEB_ROLE_INVENTOR].max_hp - 50 ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][0] != 1 ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][mustard] != 1)
        return pb_fail_test(error, error_size,
                         "incompatible modifier mutated recovery goods");
    result.modifier_samples += 2;
    result.operations += 2;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, mustard, 1) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size,
                         "battle modifier setup failed");
    game.transition_ticks = 0;
    game.active_member = PLEB_ROLE_KID;
    game.selected_party = PLEB_ROLE_KID;
    game.selected_item = mustard;
    if (pb_use_inventory_item(&game, true) != GAME_EVENT_ITEM ||
        game.selected_modifier[PLEB_ROLE_KID] != mustard ||
        game.personal_inventory[PLEB_ROLE_KID][mustard] != 1)
        return pb_fail_test(error, error_size,
                         "battle-use modifier policy was not honored");
    result.modifier_samples++;
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_MODIFIER;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, dough, 1) ||
        game.item_age[PLEB_ROLE_KID][dough] !=
            (uint8_t)PLEB_ITEMS[dough].transform_steps)
        return pb_fail_test(error, error_size,
                         "transforming item did not start its counter");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(2);
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.item_age[PLEB_ROLE_KID][dough] != UINT8_C(2) ||
        restored.personal_inventory[PLEB_ROLE_KID][dough] != 1)
        return pb_fail_test(error, error_size,
                         "transform counter did not survive save/load");
    result.roundtrips++;
    result.transform_samples += 2;
    restored.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    if (game_move(&restored, 1, 0) == GAME_EVENT_ERROR ||
        restored.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        restored.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return pb_fail_test(error, error_size,
                         "accepted field step did not transform goods");
    if (game_move(&restored, 1, 0) == GAME_EVENT_ERROR ||
        restored.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return pb_fail_test(error, error_size,
                         "transformed goods duplicated on a later step");
    result.transform_samples += 2;
    result.operations += 4;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, dough, 2) ||
        !pb_inventory_add(&game, PLEB_ROLE_KID, 2, 1))
        return pb_fail_test(error, error_size,
                         "capacity-bound transformation setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    if (game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 2 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 0 ||
        game.item_age[PLEB_ROLE_KID][dough] != UINT8_C(0))
        return pb_fail_test(error, error_size,
                         "blocked transformation lost goods or deadline");
    if (!pb_inventory_remove(&game, PLEB_ROLE_KID, 2, 1) ||
        game_move(&game, 1, 0) == GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 1 ||
        game.item_age[PLEB_ROLE_KID][dough] !=
            (uint8_t)PLEB_ITEMS[dough].transform_steps)
        return pb_fail_test(error, error_size,
                         "due transformation did not retry atomically");
    result.transform_samples += 2;
    result.operations += 3;

    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, dough, 1) ||
        game_begin_group(&game, 0, -1) != GAME_EVENT_ENCOUNTER)
        return pb_fail_test(error, error_size,
                         "battle transformation setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
    for (item = 0; item < game.enemy_count; ++item)
        game.enemies[item].hp = 0;
    if (pb_complete_battle(&game) != GAME_EVENT_VICTORY ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        game.personal_inventory[PLEB_ROLE_KID][bread] != 1)
        return pb_fail_test(error, error_size,
                         "battle completion did not advance item time");
    result.transform_samples++;
    result.operations++;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_TRANSFORM;

    {
        uint32_t family_mask = UINT32_C(0);
        uint32_t policy_mask = UINT32_C(0);
        const uint32_t all_policies =
            PLEB_ITEM_FIELD_USE |
            PLEB_ITEM_BATTLE_USE |
            PLEB_ITEM_CONSUMES |
            PLEB_ITEM_REUSABLE |
            PLEB_ITEM_SELLABLE |
            PLEB_ITEM_DROPPABLE |
            PLEB_ITEM_DELIVERY_RESTRICTED;
        if (!pleb_content_validate(NULL, 0u))
            return pb_fail_test(error, error_size,
                             "compiled item policy schema is invalid");
        for (item = 0; item < PLEB_INVENTORY_COUNT; ++item) {
            family_mask |=
                UINT32_C(1) <<
                (unsigned int)PLEB_ITEMS[item].family;
            policy_mask |= PLEB_ITEMS[item].policies;
            result.policy_samples++;
        }
        if (family_mask !=
                ((UINT32_C(1) << PLEB_ITEM_FAMILY_COUNT) -
                 UINT32_C(1)) ||
            policy_mask != all_policies ||
            (PLEB_ITEMS[broken].policies &
             PLEB_ITEM_DELIVERY_RESTRICTED) == UINT32_C(0) ||
            (PLEB_ITEMS[broken].policies &
             PLEB_ITEM_DROPPABLE) == UINT32_C(0) ||
            (PLEB_ITEMS[6].policies &
             PLEB_ITEM_DROPPABLE) != UINT32_C(0))
            return pb_fail_test(error, error_size,
                             "explicit item policy families are incomplete");
    }
    game_init(&game);
    if (!pb_inventory_add(&game, PLEB_ROLE_KID, dough, 1))
        return pb_fail_test(error, error_size,
                         "forbidden-use policy setup failed");
    game.mode = GAME_MODE_INVENTORY;
    game.return_mode = GAME_MODE_WORLD;
    game.selected_item = dough;
    if (pb_use_inventory_item(&game, false) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1)
        return pb_fail_test(error, error_size,
                         "non-usable transforming goods were consumed");
    result.policy_samples++;
    result.operations += PLEB_INVENTORY_COUNT + 1;
    result.coverage_mask |= GAME_REPLAY_INVENTORY_POLICY;

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        uint32_t previous_event;
        if (!lodging)
            return pb_fail_test(error, error_size,
                             "lodging service definition is missing");
        game_init(&game);
        game.cash = 300;
        if (!pb_inventory_add(&game, PLEB_ROLE_KID, broken, 1))
            return pb_fail_test(error, error_size,
                             "repair eligibility setup exceeded capacity");
        game.party[PLEB_ROLE_KID].hp = 1;
        game.party[PLEB_ROLE_KID].target_hp = 7;
        game.party[PLEB_ROLE_KID].pp = 0;
        game.party[PLEB_ROLE_KID].condition =
            PLEB_CONDITION_NAUSEOUS;
        previous_event = game.event_serial;
        if (pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.cash != 300 - lodging->service_price ||
            game.party[PLEB_ROLE_KID].hp !=
                game.party[PLEB_ROLE_KID].max_hp ||
            game.party[PLEB_ROLE_KID].target_hp !=
                game.party[PLEB_ROLE_KID].max_hp ||
            game.party[PLEB_ROLE_KID].pp !=
                game.party[PLEB_ROLE_KID].max_pp ||
            game.party[PLEB_ROLE_KID].condition !=
                PLEB_CONDITION_NONE ||
            game.rest_count != UINT32_C(1) ||
            game.event_serial != previous_event + UINT32_C(1) ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(0))
            return pb_fail_test(error, error_size,
                             "rest recovery or repair eligibility drifted");
        result.rest_samples += 2;
        result.repair_samples++;
        if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
            return pb_fail_test(error, error_size,
                             "Beryl could not join repair test");
        game.rng = UINT32_C(1);
        if (pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(3) ||
            pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(6) ||
            pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                UINT8_C(9) ||
            pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 0 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 1)
            return pb_fail_test(error, error_size,
                             "bounded repair progress did not finish exactly");
        result.rest_samples += 4;
        result.repair_samples += 4;
        result.operations += 6;
    }

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        int cash;
        int hp;
        int pp;
        pleb_condition condition;
        uint32_t rests;
        uint32_t event;
        uint32_t rng;
        game_init(&game);
        game.cash = lodging->service_price - 1;
        game.party[PLEB_ROLE_KID].hp = 4;
        game.party[PLEB_ROLE_KID].target_hp = 5;
        game.party[PLEB_ROLE_KID].pp = 1;
        game.party[PLEB_ROLE_KID].condition = PLEB_CONDITION_BLUE;
        cash = game.cash;
        hp = game.party[PLEB_ROLE_KID].hp;
        pp = game.party[PLEB_ROLE_KID].pp;
        condition = game.party[PLEB_ROLE_KID].condition;
        rests = game.rest_count;
        event = game.event_serial;
        rng = game.rng;
        if (pb_use_rest_service(&game, lodging) != GAME_EVENT_ERROR ||
            game.cash != cash ||
            game.party[PLEB_ROLE_KID].hp != hp ||
            game.party[PLEB_ROLE_KID].pp != pp ||
            game.party[PLEB_ROLE_KID].condition != condition ||
            game.rest_count != rests ||
            game.event_serial != event ||
            game.rng != rng)
            return pb_fail_test(error, error_size,
                             "unaffordable rest was not atomic");
        result.rest_samples++;
        result.operations++;
    }

    {
        game_init(&game);
        game.cash = 100;
        if (!pb_inventory_add(&game, PLEB_ROLE_KID, dough, 1))
            return pb_fail_test(error, error_size,
                             "rest transformation setup failed");
        game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(1);
        if (!pb_interact_object_for_test(&game, rest_object) ||
            game.rest_count != UINT32_C(1) ||
            game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
            game.personal_inventory[PLEB_ROLE_KID][bread] != 1)
            return pb_fail_test(error, error_size,
                             "authored rest did not advance transforming goods");
        result.rest_samples++;
        result.transform_samples++;
        result.operations++;
    }

    {
        const pleb_object_def *lodging = pleb_object(rest_object);
        game_init(&game);
        game.cash = 100;
        if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
            return pb_fail_test(error, error_size,
                             "capacity repair setup could not join Beryl");
        (void)memset(
            game.personal_inventory[PLEB_ROLE_KID], 0,
            sizeof game.personal_inventory[PLEB_ROLE_KID]);
        (void)memset(
            game.item_age[PLEB_ROLE_KID], 0,
            sizeof game.item_age[PLEB_ROLE_KID]);
        (void)memset(
            game.repair_progress[PLEB_ROLE_KID], 0,
            sizeof game.repair_progress[PLEB_ROLE_KID]);
        if (!pb_inventory_add(&game, PLEB_ROLE_KID, broken, 2) ||
            !pb_inventory_add(&game, PLEB_ROLE_KID, 0, 1) ||
            !pb_inventory_add(&game, PLEB_ROLE_KID, 1, 1) ||
            !pb_inventory_add(&game, PLEB_ROLE_KID, 2, 1))
            return pb_fail_test(error, error_size,
                             "capacity repair inventory setup failed");
        game.repair_progress[PLEB_ROLE_KID][broken] =
            (uint8_t)(PLEB_ITEMS[broken].repair_threshold -
                      pb_repair_intellect(&game));
        if (pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 2 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 0 ||
            game.repair_progress[PLEB_ROLE_KID][broken] !=
                (uint8_t)PLEB_ITEMS[broken].repair_threshold)
            return pb_fail_test(error, error_size,
                             "blocked repair lost or duplicated a gadget");
        if (!pb_inventory_remove(&game, PLEB_ROLE_KID, 2, 1) ||
            pb_use_rest_service(&game, lodging) != GAME_EVENT_HEAL ||
            game.personal_inventory[PLEB_ROLE_KID][broken] != 1 ||
            game.personal_inventory[PLEB_ROLE_KID][repaired] != 1 ||
            game.repair_progress[PLEB_ROLE_KID][broken] != UINT8_C(0))
            return pb_fail_test(error, error_size,
                             "blocked repair did not retry without duplication");
        result.repair_samples += 2;
        result.rest_samples += 2;
        result.operations += 3;
    }

    {
        int visible[PLEB_INVENTORY_COUNT];
        int visible_count;
        int slot;
        int member;
        game_init(&game);
        if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
            return pb_fail_test(
                error, error_size,
                "loadout usability setup could not join the full party");
        (void)memset(
            game.personal_inventory, 0,
            sizeof game.personal_inventory);
        (void)memset(
            game.group_inventory, 0,
            sizeof game.group_inventory);
        (void)memset(game.item_age, 0, sizeof game.item_age);
        (void)memset(
            game.repair_progress, 0,
            sizeof game.repair_progress);
        game.mode = GAME_MODE_INVENTORY;
        game.return_mode = GAME_MODE_WORLD;
        game.inventory_owner = PLEB_ROLE_KID;
        game.inventory_target = PLEB_ROLE_PAL;
        game.selected_party = PLEB_ROLE_KID;
        game.inventory_verb = PLEB_INVENTORY_USE;
        game.inventory_filter = PLEB_INVENTORY_FILTER_OWNED;
        game.inventory_sort = PLEB_INVENTORY_SORT_CATALOG;
        for (slot = 0;
             slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot)
            if (!pb_inventory_add(
                    &game, PLEB_ROLE_KID, loadout[slot],
                    PLEB_PARTY_COUNT))
                return pb_fail_test(
                    error, error_size,
                    "full-party loadout exceeded its four source stacks");
        game.group_inventory[6] = 1;
        game.selected_item = loadout[PLEB_EQUIPMENT_WEAPON];
        visible_count =
            game_inventory_visible_items(&game, visible);
        if (visible_count != PLEB_EQUIPMENT_SLOT_COUNT + 1)
            return pb_fail_test(
                error, error_size,
                "owned inventory filter omitted staged goods");
        result.filter_samples++;

        if (game_apply_control(
                &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CONFIRM ||
            game.inventory_filter != PLEB_INVENTORY_FILTER_USABLE ||
            game_inventory_visible_items(&game, visible) !=
                PLEB_EQUIPMENT_SLOT_COUNT ||
            game_apply_control(
                &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CONFIRM ||
            game.inventory_filter !=
                PLEB_INVENTORY_FILTER_EQUIPMENT ||
            game_inventory_visible_items(&game, visible) !=
                PLEB_EQUIPMENT_SLOT_COUNT ||
            game_apply_control(
                &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CONFIRM ||
            game.inventory_filter !=
                PLEB_INVENTORY_FILTER_KEY_GOODS ||
            game_inventory_visible_items(&game, visible) != 1 ||
            visible[0] != 6 ||
            game_apply_control(
                &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CONFIRM ||
            game.inventory_filter != PLEB_INVENTORY_FILTER_ALL ||
            game_inventory_visible_items(&game, visible) !=
                PLEB_INVENTORY_COUNT ||
            game_apply_control(
                &game, PLEB_CONTROL_CHECK) != GAME_EVENT_CONFIRM ||
            game.inventory_filter != PLEB_INVENTORY_FILTER_OWNED)
            return pb_fail_test(
                error, error_size,
                "inventory filter controls lost a catalog class");
        result.filter_samples += 5;
        result.operations += 5;
        result.coverage_mask |= GAME_REPLAY_INVENTORY_FILTER;

        if (game_apply_control(
                &game, PLEB_CONTROL_STATUS) !=
                GAME_EVENT_CONFIRM ||
            game.inventory_sort != PLEB_INVENTORY_SORT_NAME)
            return pb_fail_test(
                error, error_size,
                "inventory name sort control did not advance");
        visible_count =
            game_inventory_visible_items(&game, visible);
        for (item = 1; item < visible_count; ++item)
            if (strcmp(
                    pleb_item(visible[item - 1])->name,
                    pleb_item(visible[item])->name) > 0)
                return pb_fail_test(
                    error, error_size,
                    "inventory name sort is not deterministic");
        result.sort_samples++;
        if (game_apply_control(
                &game, PLEB_CONTROL_STATUS) !=
                GAME_EVENT_CONFIRM ||
            game.inventory_sort != PLEB_INVENTORY_SORT_TYPE)
            return pb_fail_test(
                error, error_size,
                "inventory type sort control did not advance");
        visible_count =
            game_inventory_visible_items(&game, visible);
        for (item = 1; item < visible_count; ++item)
            if (pleb_item(visible[item - 1])->family >
                pleb_item(visible[item])->family)
                return pb_fail_test(
                    error, error_size,
                    "inventory type sort is not deterministic");
        result.sort_samples++;
        if (game_apply_control(
                &game, PLEB_CONTROL_STATUS) !=
                GAME_EVENT_CONFIRM ||
            game.inventory_sort != PLEB_INVENTORY_SORT_QUANTITY)
            return pb_fail_test(
                error, error_size,
                "inventory quantity sort control did not advance");
        visible_count =
            game_inventory_visible_items(&game, visible);
        for (item = 1; item < visible_count; ++item)
            if (game_inventory_quantity(
                    &game, PLEB_ROLE_KID, visible[item - 1]) <
                game_inventory_quantity(
                    &game, PLEB_ROLE_KID, visible[item]))
                return pb_fail_test(
                    error, error_size,
                    "inventory quantity sort is not deterministic");
        result.sort_samples++;
        if (game_apply_control(
                &game, PLEB_CONTROL_STATUS) !=
                GAME_EVENT_CONFIRM ||
            game.inventory_sort != PLEB_INVENTORY_SORT_CATALOG)
            return pb_fail_test(
                error, error_size,
                "inventory catalog sort did not wrap");
        visible_count =
            game_inventory_visible_items(&game, visible);
        for (item = 1; item < visible_count; ++item)
            if (visible[item - 1] >= visible[item])
                return pb_fail_test(
                    error, error_size,
                    "inventory catalog order is not stable");
        result.sort_samples++;
        result.operations += 4;
        result.coverage_mask |= GAME_REPLAY_INVENTORY_SORT;

        for (item = 20;
             item < 20 + PLEB_PERSONAL_INVENTORY_SLOTS; ++item)
            game.personal_inventory[PLEB_ROLE_PAL][item] = 1;
        game.selected_item = loadout[PLEB_EQUIPMENT_WEAPON];
        if (game_apply_control(
                &game, PLEB_CONTROL_ROLE) != GAME_EVENT_ERROR ||
            game.personal_inventory[PLEB_ROLE_KID][
                loadout[PLEB_EQUIPMENT_WEAPON]] !=
                PLEB_PARTY_COUNT ||
            game.personal_inventory[PLEB_ROLE_ODDBALL][
                loadout[PLEB_EQUIPMENT_WEAPON]] != 0 ||
            game.personal_inventory[PLEB_ROLE_INVENTOR][
                loadout[PLEB_EQUIPMENT_WEAPON]] != 0)
            return pb_fail_test(
                error, error_size,
                "full-recipient party share was not atomic");
        (void)memset(
            game.personal_inventory[PLEB_ROLE_PAL], 0,
            sizeof game.personal_inventory[PLEB_ROLE_PAL]);
        result.operations++;
        for (slot = 0;
             slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot) {
            game.selected_item = loadout[slot];
            if (game_apply_control(
                    &game, PLEB_CONTROL_ROLE) !=
                    GAME_EVENT_ITEM)
                return pb_fail_test(
                    error, error_size,
                    "party share could not distribute a loadout stack");
            result.batch_transfers += PLEB_PARTY_COUNT - 1;
            result.operations++;
        }
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            for (slot = 0;
                 slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot)
                if (game.personal_inventory[member][
                        loadout[slot]] != 1)
                    return pb_fail_test(
                        error, error_size,
                        "party share did not give every member one copy");
        result.coverage_mask |= GAME_REPLAY_INVENTORY_BATCH;

        game.inventory_filter = PLEB_INVENTORY_FILTER_EQUIPMENT;
        game.inventory_sort = PLEB_INVENTORY_SORT_CATALOG;
        game.inventory_owner = PLEB_ROLE_KID;
        game.selected_party = PLEB_ROLE_KID;
        pb_inventory_repair_selection(&game);
        if (game_apply_control(
                &game, PLEB_CONTROL_USE) != GAME_EVENT_CONFIRM)
            return pb_fail_test(
                error, error_size,
                "loadout usability could not select USE");
        result.operations++;
        for (member = 0; member < PLEB_PARTY_COUNT; ++member) {
            for (slot = 0;
                 slot < PLEB_EQUIPMENT_SLOT_COUNT; ++slot) {
                if (game_apply_control(
                        &game, PLEB_CONTROL_CONFIRM) !=
                        GAME_EVENT_EQUIP)
                    return pb_fail_test(
                        error, error_size,
                        "loadout usability could not equip a visible good");
                result.operations++;
            }
            if (game.party[member].weapon !=
                    loadout[PLEB_EQUIPMENT_WEAPON] ||
                game.party[member].body !=
                    loadout[PLEB_EQUIPMENT_BODY] ||
                game.party[member].head !=
                    loadout[PLEB_EQUIPMENT_HEAD] ||
                game.party[member].charm !=
                    loadout[PLEB_EQUIPMENT_CHARM])
                return pb_fail_test(
                    error, error_size,
                    "a party member did not receive a full loadout");
            result.loadout_members++;
            if (member + 1 < PLEB_PARTY_COUNT) {
                if (game_apply_control(
                        &game, PLEB_CONTROL_RIGHT) !=
                        GAME_EVENT_CURSOR)
                    return pb_fail_test(
                        error, error_size,
                        "loadout usability could not advance party owner");
                result.operations++;
            }
        }
        result.coverage_mask |= GAME_REPLAY_INVENTORY_LOADOUT;
    }
    result.coverage_mask |=
        GAME_REPLAY_INVENTORY_REPAIR |
        GAME_REPLAY_INVENTORY_REST;

    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.operations);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.capacity_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.controller_steps);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.preview_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.codec_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.modifier_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.transform_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.repair_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.policy_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.rest_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.sort_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.filter_samples);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.batch_transfers);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.loadout_members);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)PLEB_PERSONAL_INVENTORY_SLOTS);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)PLEB_ITEM_STACK_LIMIT);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)PLEB_INVENTORY_COUNT);
    if (result.coverage_mask != GAME_REPLAY_INVENTORY_ALL ||
        result.operations != PLEB_INVENTORY_COUNT * 2 + 155 ||
        result.capacity_samples != PLEB_PARTY_COUNT * 3 ||
        result.roundtrips != 2 ||
        result.controller_steps != PLEB_INVENTORY_COUNT + 15 ||
        result.preview_samples != 6 ||
        result.codec_samples != 12 ||
        result.modifier_samples != 10 ||
        result.transform_samples != 8 ||
        result.repair_samples != 7 ||
        result.policy_samples != PLEB_INVENTORY_COUNT + 1 ||
        result.rest_samples != 10 ||
        result.sort_samples != PLEB_INVENTORY_SORT_COUNT ||
        result.filter_samples !=
            PLEB_INVENTORY_FILTER_COUNT + 1 ||
        result.batch_transfers !=
            (PLEB_PARTY_COUNT - 1) *
            PLEB_EQUIPMENT_SLOT_COUNT ||
        result.loadout_members != PLEB_PARTY_COUNT ||
        result.hash != GAME_EXPECTED_INVENTORY_REPLAY_CRC) {
        if (error && error_size) {
            (void)snprintf(
                error, error_size,
                "inventory replay mismatch: mask=%" PRIu32
                " operations=%d capacity=%d roundtrips=%d controller=%d "
                "previews=%d codec=%d modifiers=%d transforms=%d "
                "repairs=%d policies=%d rests=%d sorts=%d filters=%d "
                "batch=%d loadouts=%d hash=%08" PRIx32,
                result.coverage_mask, result.operations,
                result.capacity_samples, result.roundtrips,
                result.controller_steps, result.preview_samples,
                result.codec_samples, result.modifier_samples,
                result.transform_samples, result.repair_samples,
                result.policy_samples, result.rest_samples,
                result.sort_samples, result.filter_samples,
                result.batch_transfers, result.loadout_members,
                result.hash);
        }
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
