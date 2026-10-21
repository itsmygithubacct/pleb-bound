#include "replay_internal.h"

#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static int service_stock_index(
    const pleb_object_def *object, int item)
{
    int index;
    if (!object || object->service != PLEB_SERVICE_STORE)
        return -1;
    for (index = 0; index < object->stock_count; ++index)
        if (object->stock[index].item == item) return index;
    return -1;
}

bool game_service_replay_test(pleb_service_replay_report *report,
                              char *error, size_t error_size)
{
    pleb_service_replay_report result = {0};
    game_state game;
    game_state restored;
    uint8_t payload[GAME_SAVE_BYTES];
    uint8_t roundtrip[GAME_SAVE_BYTES];
    char hint_zero[128];
    char hint_two[128];
    char hint_four[128];
    int cashier = pleb_object_index("cashier");
    int condiment = pleb_object_index("condiment_counter");
    int bank = pleb_object_index("neighborhood_atm");
    int storage = pleb_object_index("parcel_counter");
    int clinic = pleb_object_index("condition_clinic");
    int specialist = pleb_object_index("lunar_specialist");
    int hint = pleb_object_index("hint_lantern");
    int phone = pleb_object_index("maple_phone");
    int lodging = pleb_object_index("receipt_motel");
    int hero = pleb_item_index("hero_sandwich");
    int juice = pleb_item_index("fizzy_juice");
    int bat = pleb_item_index("bent_bat");
    int bus_pass = pleb_item_index("bus_pass");
    int dough = pleb_item_index("pocket_dough");
    int bread = pleb_item_index("pocket_bread");
    int broken = pleb_item_index("busted_beeper");
    bool stocked[PLEB_INVENTORY_COUNT] = {false};
    int sellable_goods = 0;
    int object_index;
    int index;
    int before;

    result.hash = UINT32_C(0x811c9dc5);
    if (cashier < 0 || condiment < 0 || bank < 0 ||
        storage < 0 || clinic < 0 || specialist < 0 ||
        hint < 0 || phone < 0 || lodging < 0 ||
        hero < 0 || juice < 0 || bat < 0 || bus_pass < 0 ||
        dough < 0 || bread < 0 || broken < 0)
        return pb_fail_test(
            error, error_size,
            "service replay stable ids are incomplete");

    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        if (!item)
            return pb_fail_test(
                error, error_size,
                "service replay found a missing catalog item");
        result.catalog_items++;
        if (item->kind >= PLEB_ITEM_WEAPON &&
            item->kind <= PLEB_ITEM_CHARM)
            result.equipment_items++;
        if ((item->policies & PLEB_ITEM_SELLABLE) != UINT32_C(0))
            sellable_goods++;
    }
    for (object_index = 0;
         (size_t)object_index < PLEB_OBJECT_COUNT;
         ++object_index) {
        const pleb_object_def *object = pleb_object(object_index);
        if (!object) continue;
        if (object->script == PLEB_SCRIPT_SHOP ||
            object->script == PLEB_SCRIPT_REST ||
            object->script == PLEB_SCRIPT_SERVICE)
            result.service_points++;
        if (object->service != PLEB_SERVICE_STORE) continue;
        result.store_points++;
        for (index = 0; index < object->stock_count; ++index) {
            const pleb_store_entry *entry = &object->stock[index];
            const pleb_item_def *item = pleb_item(entry->item);
            if (!item ||
                (item->policies & PLEB_ITEM_SELLABLE) == UINT32_C(0))
                return pb_fail_test(
                    error, error_size,
                    "regional store contains unavailable goods");
            if (!stocked[entry->item]) {
                stocked[entry->item] = true;
                result.stocked_goods++;
            }
            game_init(&game);
            (void)memset(
                game.personal_inventory, 0,
                sizeof game.personal_inventory);
            (void)memset(game.item_age, 0, sizeof game.item_age);
            (void)memset(
                game.repair_progress, 0,
                sizeof game.repair_progress);
            game.cash = PLEB_MAX_CASH;
            if (!pb_interact_object_for_test(&game, object_index) ||
                game.mode != GAME_MODE_SERVICE ||
                game.service_object != object_index)
                return pb_fail_test(
                    error, error_size,
                    "regional store could not open through interaction");
            game.service_cursor = index;
            game.service_action = PLEB_SERVICE_PRIMARY;
            before = game.cash;
            if (pb_service_store(&game) != GAME_EVENT_CASH ||
                game.personal_inventory[
                    PLEB_ROLE_KID][entry->item] != 1 ||
                game.cash != before - entry->buy_price)
                return pb_fail_test(
                    error, error_size,
                    "regional stock purchase did not reach inventory");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (pb_service_store(&game) != GAME_EVENT_CASH ||
                game.personal_inventory[
                    PLEB_ROLE_KID][entry->item] != 0 ||
                game.cash != before - entry->buy_price +
                             entry->sell_price)
                return pb_fail_test(
                    error, error_size,
                    "regional stock refund did not preserve friction");
            result.catalog_transactions += 2;
            result.operations += 2;
            result.hash = pb_replay_hash_step(
                result.hash, (uint32_t)(unsigned int)entry->item);
            result.hash = pb_replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)entry->buy_price);
            result.hash = pb_replay_hash_step(
                result.hash,
                (uint32_t)(unsigned int)entry->sell_price);
        }
    }
    for (index = 0; index < PLEB_INVENTORY_COUNT; ++index) {
        const pleb_item_def *item = pleb_item(index);
        if (item &&
            (item->policies & PLEB_ITEM_SELLABLE) != UINT32_C(0) &&
            !stocked[index])
            return pb_fail_test(
                error, error_size,
                "sellable catalog item has no regional stock");
    }
    if (result.catalog_items != 80 ||
        result.equipment_items != 48 ||
        result.service_points != 25 ||
        result.store_points != 11 ||
        result.stocked_goods != sellable_goods ||
        result.catalog_transactions != 160)
        return pb_fail_test(
            error, error_size,
            "regional goods or service production count drifted");

    game_init(&game);
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    game.cash = 100;
    if (!pb_interact_object_for_test(&game, cashier) ||
        game.mode != GAME_MODE_SERVICE ||
        game.service_object != cashier ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_CASH ||
        game.personal_inventory[PLEB_ROLE_KID][hero] != 1 ||
        game.cash != 92)
        return pb_fail_test(
            error, error_size,
            "multi-stock purchase path failed");
    result.store_transactions++;
    result.operations++;
    if (game_apply_control(
            &game, PLEB_CONTROL_GIVE) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_CASH ||
        game.personal_inventory[PLEB_ROLE_KID][hero] != 0 ||
        game.cash != 96)
        return pb_fail_test(
            error, error_size,
            "posted-price refund path failed");
    result.store_transactions++;
    result.operations += 2;
    for (index = 0; index < 3; ++index)
        if (game_apply_control(
                &game, PLEB_CONTROL_DOWN) !=
            GAME_EVENT_CURSOR)
            return pb_fail_test(
                error, error_size,
                "store controller could not reach equipment");
    if (game.service_cursor !=
            service_stock_index(pleb_object(cashier), bat) ||
        game_apply_control(
            &game, PLEB_CONTROL_DROP) != GAME_EVENT_CONFIRM ||
        game_apply_control(
            &game, PLEB_CONTROL_CONFIRM) != GAME_EVENT_EQUIP ||
        game.party[PLEB_ROLE_KID].weapon != bat ||
        game.personal_inventory[PLEB_ROLE_KID][bat] != 0 ||
        game.cash != 78)
        return pb_fail_test(
            error, error_size,
            "transactional equip-now path failed");
    result.store_transactions++;
    result.operations += 5;
    game.service_cursor =
        service_stock_index(pleb_object(cashier), juice);
    game.service_action = PLEB_SERVICE_PRIMARY;
    game.cash = 0;
    before = game.personal_inventory[PLEB_ROLE_KID][juice];
    if (pb_service_store(&game) != GAME_EVENT_ERROR ||
        game.personal_inventory[PLEB_ROLE_KID][juice] != before)
        return pb_fail_test(
            error, error_size,
            "unaffordable purchase changed state");
    result.operations++;
    game.cash = 100;
    (void)memset(
        game.personal_inventory[PLEB_ROLE_KID], 0,
        sizeof game.personal_inventory[PLEB_ROLE_KID]);
    (void)memset(
        game.item_age[PLEB_ROLE_KID], 0,
        sizeof game.item_age[PLEB_ROLE_KID]);
    (void)memset(
        game.repair_progress[PLEB_ROLE_KID], 0,
        sizeof game.repair_progress[PLEB_ROLE_KID]);
    for (index = 0; index < PLEB_PERSONAL_INVENTORY_SLOTS;
         ++index)
        if (!pb_inventory_add(
                &game, PLEB_ROLE_KID,
                index == 1 ? 10 : index, 1))
            return pb_fail_test(
                error, error_size,
                "full-purchase setup exceeded capacity");
    if (pb_service_store(&game) != GAME_EVENT_ERROR ||
        game_inventory_used_slots(
            &game, PLEB_ROLE_KID) !=
            PLEB_PERSONAL_INVENTORY_SLOTS ||
        service_stock_index(
            pleb_object(cashier), bus_pass) != -1)
        return pb_fail_test(
            error, error_size,
            "full or restricted purchase policy failed");
    if (pleb_object(cashier)->stock[
            service_stock_index(
                pleb_object(cashier), hero)].buy_price != 8 ||
        pleb_object(condiment)->stock[
            service_stock_index(
                pleb_object(condiment), hero)].buy_price != 9)
        return pb_fail_test(
            error, error_size,
            "multiple store inventories lost authored prices");
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_SERVICE_STORE;

    game_init(&game);
    game.cash = 200;
    if (!pb_interact_object_for_test(&game, bank) ||
        game.mode != GAME_MODE_SERVICE ||
        pb_service_bank(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 190 || game.bank_balance != 10)
        return pb_fail_test(
            error, error_size,
            "bank deposit failed");
    result.bank_transactions++;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_bank(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 200 || game.bank_balance != 0)
        return pb_fail_test(
            error, error_size,
            "bank withdrawal failed");
    result.bank_transactions++;
    game.service_action = PLEB_SERVICE_PRIMARY;
    game.cash = 5;
    if (pb_service_bank(&game) != GAME_EVENT_ERROR ||
        game.cash != 5 || game.bank_balance != 0)
        return pb_fail_test(
            error, error_size,
            "bank accepted an insufficient transfer");
    game.cash = 10;
    game.bank_balance = PLEB_MAX_CASH - 5;
    if (pb_service_bank(&game) != GAME_EVENT_ERROR ||
        game.cash != 10 ||
        game.bank_balance != PLEB_MAX_CASH - 5)
        return pb_fail_test(
            error, error_size,
            "bank cap did not reject an exact transfer");
    game.cash = 0;
    game.bank_balance = 0;
    game.service_action = PLEB_SERVICE_TERTIARY;
    if (pb_service_bank(&game) != GAME_EVENT_CONFIRM ||
        !game.auto_deposit)
        return pb_fail_test(
            error, error_size,
            "battle-income routing toggle failed");
    before = game.bank_balance;
    if (pb_grant_encounter_rewards(
            &game, 10, 0, false, NULL, NULL) ||
        game.bank_balance != before + 10 ||
        game.cash != 0)
        return pb_fail_test(
            error, error_size,
            "battle income did not reach the bank");
    result.bank_transactions += 2;
    result.operations += 6;
    result.coverage_mask |= GAME_REPLAY_SERVICE_BANK;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR))
        return pb_fail_test(
            error, error_size,
            "storage setup could not join Beryl");
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    if (!pb_inventory_add(
            &game, PLEB_ROLE_KID, dough, 1))
        return pb_fail_test(
            error, error_size,
            "storage lifecycle setup failed");
    game.item_age[PLEB_ROLE_KID][dough] = UINT8_C(3);
    if (!pb_interact_object_for_test(&game, storage))
        return pb_fail_test(
            error, error_size,
            "parcel storage could not open");
    game.service_cursor = dough;
    if (pb_service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 0 ||
        game.storage_inventory[dough] != 1 ||
        game.storage_age[dough] != UINT8_C(3))
        return pb_fail_test(
            error, error_size,
            "storage did not preserve a paused lifecycle");
    result.storage_transfers++;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_KID][dough] != 1 ||
        game.item_age[PLEB_ROLE_KID][dough] != UINT8_C(3) ||
        game.storage_inventory[dough] != 0)
        return pb_fail_test(
            error, error_size,
            "storage retrieval lost lifecycle state");
    result.storage_transfers++;
    if (!pb_inventory_add(
            &game, PLEB_ROLE_KID, broken, 1))
        return pb_fail_test(
            error, error_size,
            "restricted storage setup failed");
    game.service_cursor = broken;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (pb_service_storage(&game) != GAME_EVENT_ERROR ||
        game.storage_inventory[broken] != 0)
        return pb_fail_test(
            error, error_size,
            "delivery-restricted gadget entered storage");
    (void)memset(
        game.storage_inventory, 0,
        sizeof game.storage_inventory);
    (void)memset(
        game.storage_age, 0, sizeof game.storage_age);
    (void)memset(
        game.storage_repair_progress, 0,
        sizeof game.storage_repair_progress);
    for (index = 0; index < PLEB_STORAGE_SLOTS; ++index)
        game.storage_inventory[
            (int[]){0, 1, 2, 3, 4, 5, 8, 9}[index]] = 1;
    if (!pb_inventory_add(
            &game, PLEB_ROLE_KID, 10, 1)) {
        return pb_fail_test(
            error, error_size,
            "full storage source setup failed");
    }
    game.service_cursor = 10;
    if (pb_service_storage(&game) != GAME_EVENT_ERROR ||
        game_storage_used_slots(&game) != PLEB_STORAGE_SLOTS)
        return pb_fail_test(
            error, error_size,
            "ninth storage stack was accepted");
    (void)memset(
        game.storage_inventory, 0,
        sizeof game.storage_inventory);
    (void)memset(
        game.personal_inventory[PLEB_ROLE_KID], 0,
        sizeof game.personal_inventory[PLEB_ROLE_KID]);
    (void)memset(
        game.item_age[PLEB_ROLE_KID], 0,
        sizeof game.item_age[PLEB_ROLE_KID]);
    (void)memset(
        game.repair_progress[PLEB_ROLE_KID], 0,
        sizeof game.repair_progress[PLEB_ROLE_KID]);
    for (index = 0; index < PLEB_PERSONAL_INVENTORY_SLOTS;
         ++index)
        if (!pb_inventory_add(
                &game, PLEB_ROLE_KID, index, 1))
            return pb_fail_test(
                error, error_size,
                "full retrieval recipient setup failed");
    game.storage_inventory[bread] = 1;
    game.service_cursor = bread;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_storage(&game) != GAME_EVENT_ERROR ||
        game.storage_inventory[bread] != 1)
        return pb_fail_test(
            error, error_size,
            "full recipient accepted a storage retrieval");
    (void)memset(
        game.personal_inventory[PLEB_ROLE_INVENTOR], 0,
        sizeof game.personal_inventory[PLEB_ROLE_INVENTOR]);
    if (!pb_inventory_add(
            &game, PLEB_ROLE_INVENTOR, juice, 1))
        return pb_fail_test(
            error, error_size,
            "join/leave storage setup failed");
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_cursor = juice;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (pb_service_storage(&game) != GAME_EVENT_ITEM ||
        pb_close_service(&game) != GAME_EVENT_CANCEL ||
        !game_party_leave(&game, PLEB_ROLE_INVENTOR) ||
        game.storage_inventory[juice] != 1 ||
        !game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !pb_interact_object_for_test(&game, storage))
        return pb_fail_test(
            error, error_size,
            "stored goods did not survive party leave/rejoin");
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_cursor = juice;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_storage(&game) != GAME_EVENT_ITEM ||
        game.personal_inventory[PLEB_ROLE_INVENTOR][juice] != 1)
        return pb_fail_test(
            error, error_size,
            "rejoined member could not retrieve stored goods");
    result.storage_transfers += 2;
    result.operations += 10;
    result.coverage_mask |= GAME_REPLAY_SERVICE_STORAGE;

    game_init(&game);
    game.cash = 100;
    game.party[PLEB_ROLE_KID].hp = 0;
    game.party[PLEB_ROLE_KID].target_hp = 0;
    game.party[PLEB_ROLE_KID].pp = 0;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_BLUE;
    if (!pb_interact_object_for_test(&game, clinic) ||
        pb_service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].hp !=
            game.party[PLEB_ROLE_KID].max_hp ||
        game.party[PLEB_ROLE_KID].pp !=
            game.party[PLEB_ROLE_KID].max_pp ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 92)
        return pb_fail_test(
            error, error_size,
            "ordinary clinic care failed");
    result.treatments++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_STRANGE;
    before = game.cash;
    if (pb_service_care(&game) != GAME_EVENT_ERROR ||
        game.cash != before ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_STRANGE)
        return pb_fail_test(
            error, error_size,
            "ordinary clinic changed an unusual condition");
    if (pb_close_service(&game) != GAME_EVENT_CANCEL ||
        !pb_interact_object_for_test(&game, specialist) ||
        pb_service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 78)
        return pb_fail_test(
            error, error_size,
            "specialist care failed");
    result.treatments++;
    game.party[PLEB_ROLE_KID].condition =
        PLEB_CONDITION_DIZZY;
    game.party[PLEB_ROLE_PAL].condition =
        PLEB_CONDITION_STRANGE;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_care(&game) != GAME_EVENT_HEAL ||
        game.party[PLEB_ROLE_KID].condition !=
            PLEB_CONDITION_NONE ||
        game.party[PLEB_ROLE_PAL].condition !=
            PLEB_CONDITION_NONE ||
        game.cash != 50)
        return pb_fail_test(
            error, error_size,
            "atomic all-party specialist care failed");
    result.treatments += 2;
    result.operations += 4;
    result.coverage_mask |= GAME_REPLAY_SERVICE_CARE;

    game_init(&game);
    if (!pb_interact_object_for_test(&game, hint))
        return pb_fail_test(
            error, error_size,
            "objective hint service could not open");
    game.story_stage = 0;
    if (pb_resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "early objective hint failed");
    (void)snprintf(hint_zero, sizeof hint_zero, "%s", game.message);
    game.story_stage = 2;
    if (pb_resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "middle objective hint failed");
    (void)snprintf(hint_two, sizeof hint_two, "%s", game.message);
    game.story_stage = 4;
    if (pb_resolve_service_action(&game) != GAME_EVENT_DIALOGUE)
        return pb_fail_test(
            error, error_size,
            "late objective hint failed");
    (void)snprintf(hint_four, sizeof hint_four, "%s", game.message);
    if (strcmp(hint_zero, hint_two) == 0 ||
        strcmp(hint_two, hint_four) == 0 ||
        strcmp(hint_zero, hint_four) == 0)
        return pb_fail_test(
            error, error_size,
            "progressive hints were stale across objectives");
    game.story_stage = 3;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        restored.mode != GAME_MODE_SERVICE ||
        restored.story_stage != 3 ||
        pb_resolve_service_action(&restored) !=
            GAME_EVENT_DIALOGUE ||
        strcmp(restored.message, hint_two) == 0)
        return pb_fail_test(
            error, error_size,
            "saved hint state did not restore its exact objective");
    result.hints = 4;
    result.operations += 4;
    result.coverage_mask |= GAME_REPLAY_SERVICE_HINT;

    game_init(&game);
    game.cash = 20;
    game.storage_inventory[hero] = 1;
    if (!pb_interact_object_for_test(&game, phone) ||
        game.mode != GAME_MODE_SERVICE ||
        game.checkpoint_area != game.area ||
        game.checkpoint_x != game.player_x ||
        game.checkpoint_y != game.player_y ||
        pb_service_remote(&game) != GAME_EVENT_CONFIRM ||
        game.cash != 0 || game.bank_balance != 20 ||
        game.remote_service_uses != UINT32_C(1))
        return pb_fail_test(
            error, error_size,
            "phone checkpoint or remote deposit failed");
    result.remote_calls++;
    game.cash = 10;
    game.service_cursor = hero;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (pb_service_remote(&game) != GAME_EVENT_ITEM ||
        game.storage_inventory[hero] != 0 ||
        game.cash != 8 ||
        game.remote_service_uses != UINT32_C(2))
        return pb_fail_test(
            error, error_size,
            "paid remote delivery failed");
    result.remote_calls++;
    game.service_action = PLEB_SERVICE_TERTIARY;
    if (pb_service_remote(&game) != GAME_EVENT_CONFIRM ||
        game.remote_service_uses != UINT32_C(3) ||
        strstr(game.message, "CONTACT") == NULL)
        return pb_fail_test(
            error, error_size,
            "remote contact failed");
    result.remote_calls++;
    game.cash = 5;
    game.service_action = PLEB_SERVICE_PRIMARY;
    if (pb_service_remote(&game) != GAME_EVENT_ERROR ||
        game.cash != 5 ||
        game.remote_service_uses != UINT32_C(3))
        return pb_fail_test(
            error, error_size,
            "exhausted remote service changed state");
    if (pb_close_service(&game) != GAME_EVENT_CANCEL)
        return pb_fail_test(
            error, error_size,
            "remote service could not close");
    game.cash = 100;
    if (!pb_interact_object_for_test(&game, lodging) ||
        game.remote_service_uses != UINT32_C(0))
        return pb_fail_test(
            error, error_size,
            "lodging did not refresh remote calls");
    result.operations += 5;
    result.coverage_mask |= GAME_REPLAY_SERVICE_REMOTE;

    for (index = 0; index <= 5; ++index) {
        uint32_t joined;
        int quantity;
        int member;
        game_init(&game);
        if (!game_party_join(
                &game, PLEB_ROLE_INVENTOR) ||
            !game_guest_join(
                &game,
                PLEB_GUEST_NEIGHBORHOOD_VOLUNTEER))
            return pb_fail_test(
                error, error_size,
                "defeat policy party setup failed");
        game.story_stage = index;
        game.cash = 101;
        game.bank_balance = 77;
        game.storage_inventory[juice] = 2;
        joined = game.joined_mask;
        if (game_begin_group(
                &game, 0, -1) != GAME_EVENT_ENCOUNTER ||
            !pb_inventory_remove(
                &game, PLEB_ROLE_KID, hero, 1))
            return pb_fail_test(
                error, error_size,
                "defeat consumed-item setup failed");
        quantity = game.personal_inventory[
            PLEB_ROLE_KID][hero];
        for (member = 0; member < PLEB_PARTY_COUNT; ++member)
            if ((game.joined_mask &
                 (UINT32_C(1) <<
                  (unsigned int)member)) != UINT32_C(0)) {
                game.party[member].hp = 0;
                game.party[member].target_hp = 0;
                game.party[member].condition =
                    PLEB_CONDITION_NAUSEOUS;
            }
        game.guest.hp = 0;
        pb_recover_party(&game);
        if (game.mode != GAME_MODE_WORLD ||
            game.last_battle_outcome !=
                PLEB_BATTLE_OUTCOME_DEFEAT ||
            game.cash != 51 ||
            game.bank_balance != 77 ||
            game.storage_inventory[juice] != 2 ||
            game.story_stage != index ||
            game.joined_mask != joined ||
            game.personal_inventory[
                PLEB_ROLE_KID][hero] != quantity ||
            game.area != game.checkpoint_area ||
            game.player_x != game.checkpoint_x ||
            game.player_y != game.checkpoint_y ||
            game.defeat_count != UINT32_C(1) ||
            !game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "defeat recovery policy drifted across story phases");
        result.defeats++;
        result.operations++;
    }
    result.coverage_mask |= GAME_REPLAY_SERVICE_DEFEAT;

    game_init(&game);
    if (!game_party_join(&game, PLEB_ROLE_INVENTOR) ||
        !pb_interact_object_for_test(&game, bank))
        return pb_fail_test(
            error, error_size,
            "service save setup failed");
    game.cash = 123;
    game.bank_balance = 456;
    game.auto_deposit = true;
    game.defeat_count = UINT32_C(3);
    game.remote_service_uses = UINT32_C(2);
    game.storage_inventory[dough] = 2;
    game.storage_age[dough] = UINT8_C(4);
    game.service_cursor = 2;
    game.service_owner = PLEB_ROLE_INVENTOR;
    game.service_action = PLEB_SERVICE_SECONDARY;
    if (game_save_encode(&game, payload) != GAME_SAVE_BYTES ||
        !game_save_decode(&restored, payload, sizeof payload) ||
        game_save_encode(
            &restored, roundtrip) != GAME_SAVE_BYTES ||
        memcmp(payload, roundtrip, sizeof payload) != 0 ||
        restored.bank_balance != game.bank_balance ||
        restored.storage_inventory[dough] != 2 ||
        restored.storage_age[dough] != UINT8_C(4) ||
        restored.defeat_count != UINT32_C(3) ||
        restored.remote_service_uses != UINT32_C(2) ||
        !restored.auto_deposit ||
        restored.mode != GAME_MODE_SERVICE ||
        restored.service_object != bank ||
        restored.service_cursor != 2 ||
        restored.service_owner != PLEB_ROLE_INVENTOR ||
        restored.service_action != PLEB_SERVICE_SECONDARY)
        return pb_fail_test(
            error, error_size,
            "version-17 service state did not round-trip exactly");
    result.roundtrips++;
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    pb_put_u32(
        roundtrip + GAME_V16_USED_BYTES + 5u * 4u,
        PLEB_REMOTE_SERVICE_LIMIT + UINT32_C(1));
    if (game_save_decode(
            &restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(
            error, error_size,
            "service codec accepted excess remote calls");
    (void)memcpy(roundtrip, payload, sizeof roundtrip);
    roundtrip[
        GAME_V16_USED_BYTES + 11u * 4u + 4u] =
        roundtrip[
            GAME_V16_USED_BYTES + 11u * 4u];
    if (game_save_decode(
            &restored, roundtrip, sizeof roundtrip))
        return pb_fail_test(
            error, error_size,
            "service codec accepted duplicate storage records");
    result.roundtrips += 2;
    result.operations += 3;
    result.coverage_mask |= GAME_REPLAY_SERVICE_SAVE;

    game_init(&game);
    game.cash = 5000;
    (void)memset(
        game.personal_inventory, 0,
        sizeof game.personal_inventory);
    (void)memset(game.item_age, 0, sizeof game.item_age);
    (void)memset(
        game.repair_progress, 0,
        sizeof game.repair_progress);
    if (!pb_interact_object_for_test(&game, cashier))
        return pb_fail_test(
            error, error_size,
            "economy simulation could not open a store");
    for (index = 0; index < 256; ++index) {
        game.service_cursor =
            service_stock_index(pleb_object(cashier), hero);
        game.service_action = PLEB_SERVICE_PRIMARY;
        if (pb_service_store(&game) != GAME_EVENT_CASH)
            return pb_fail_test(
                error, error_size,
                "economy simulation purchase failed");
        if ((index % 8) == 0) {
            if (pb_close_service(&game) != GAME_EVENT_CANCEL ||
                !pb_interact_object_for_test(&game, storage))
                return pb_fail_test(
                    error, error_size,
                    "economy simulation could not enter storage");
            game.service_cursor = hero;
            game.service_action = PLEB_SERVICE_PRIMARY;
            if (pb_service_storage(&game) != GAME_EVENT_ITEM)
                return pb_fail_test(
                    error, error_size,
                    "economy simulation store transfer failed");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (pb_service_storage(&game) != GAME_EVENT_ITEM ||
                pb_close_service(&game) != GAME_EVENT_CANCEL ||
                !pb_interact_object_for_test(&game, cashier))
                return pb_fail_test(
                    error, error_size,
                    "economy simulation retrieval failed");
        }
        game.service_cursor =
            service_stock_index(pleb_object(cashier), hero);
        game.service_action = PLEB_SERVICE_SECONDARY;
        if (pb_service_store(&game) != GAME_EVENT_CASH)
            return pb_fail_test(
                error, error_size,
                "economy simulation refund failed");
        if ((index % 16) == 0) {
            if (pb_close_service(&game) != GAME_EVENT_CANCEL ||
                !pb_interact_object_for_test(&game, bank))
                return pb_fail_test(
                    error, error_size,
                    "economy simulation could not enter bank");
            game.service_cursor = 0;
            game.service_action = PLEB_SERVICE_PRIMARY;
            if (pb_service_bank(&game) != GAME_EVENT_CONFIRM)
                return pb_fail_test(
                    error, error_size,
                    "economy simulation deposit failed");
            game.service_action = PLEB_SERVICE_SECONDARY;
            if (pb_service_bank(&game) != GAME_EVENT_CONFIRM ||
                pb_close_service(&game) != GAME_EVENT_CANCEL ||
                !pb_interact_object_for_test(&game, cashier))
                return pb_fail_test(
                    error, error_size,
                    "economy simulation withdrawal failed");
        }
        if (!game_validate(&game, error, error_size))
            return pb_fail_test(
                error, error_size,
                "economy simulation violated a state invariant");
        result.economy_cycles++;
    }
    if (game.cash != 3976 ||
        game.bank_balance != 0 ||
        game.personal_inventory[
            PLEB_ROLE_KID][hero] != 0 ||
        game_storage_used_slots(&game) != 0)
        return pb_fail_test(
            error, error_size,
            "economy simulation lost conservation or refund friction");
    result.operations += 256 * 2 + 32 * 2 + 16 * 2;
    result.coverage_mask |= GAME_REPLAY_SERVICE_ECONOMY;

    result.hash = pb_replay_hash_step(
        result.hash, result.coverage_mask);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.operations);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.catalog_items);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.equipment_items);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.service_points);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.store_points);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.stocked_goods);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.catalog_transactions);
    result.hash = pb_replay_hash_step(
        result.hash,
        (uint32_t)result.store_transactions);
    result.hash = pb_replay_hash_step(
        result.hash,
        (uint32_t)result.bank_transactions);
    result.hash = pb_replay_hash_step(
        result.hash,
        (uint32_t)result.storage_transfers);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.treatments);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.hints);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.remote_calls);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.defeats);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.roundtrips);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)result.economy_cycles);
    result.hash = pb_replay_hash_step(
        result.hash, (uint32_t)game.cash);
    if (result.coverage_mask != GAME_REPLAY_SERVICE_ALL ||
        result.catalog_items != 80 ||
        result.equipment_items != 48 ||
        result.service_points != 25 ||
        result.store_points != 11 ||
        result.stocked_goods != 78 ||
        result.catalog_transactions != 160 ||
        result.store_transactions != 3 ||
        result.bank_transactions != 4 ||
        result.storage_transfers != 4 ||
        result.treatments != 4 ||
        result.hints != 4 ||
        result.remote_calls != 3 ||
        result.defeats != 6 ||
        result.roundtrips != 3 ||
        result.economy_cycles != 256 ||
        result.hash != GAME_EXPECTED_SERVICE_REPLAY_CRC) {
        if (error && error_size)
            (void)snprintf(
                error, error_size,
                "service replay mismatch mask=%08" PRIx32
                " ops=%d catalog=%d/%d points=%d/%d stock=%d/%d "
                "store=%d bank=%d storage=%d care=%d "
                "hints=%d remote=%d defeats=%d saves=%d cycles=%d "
                "hash=%08" PRIx32,
                result.coverage_mask, result.operations,
                result.catalog_items, result.equipment_items,
                result.store_points, result.service_points,
                result.stocked_goods, result.catalog_transactions,
                result.store_transactions,
                result.bank_transactions,
                result.storage_transfers, result.treatments,
                result.hints, result.remote_calls,
                result.defeats, result.roundtrips,
                result.economy_cycles, result.hash);
        return false;
    }
    if (report) *report = result;
    if (error && error_size) error[0] = '\0';
    return true;
}
