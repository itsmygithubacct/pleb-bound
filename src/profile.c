#include "game.h"

const game_profile GAME_PROFILE = {
    .id = "pleb-bound",
    .title = "PLEB-BOUND",
    .tagline = "A VERY ODD SUBURBAN QUEST",
    .audio_paths = {
        "interface/menu_confirm.wav",
        "battle/battle_start.wav",
        "world/save_complete.wav",
        "interface/menu_cancel.wav",
        "interface/menu_error.wav",
        "dialogue/dialogue_open.wav",
        "items/item_get.wav",
        "items/equip.wav",
        "items/heal.wav",
        "items/status_inflicted.wav",
        "items/level_up.wav",
        "psychic/psi_cast.wav",
        "battle/enemy_hit.wav",
        "battle/critical_hit.wav",
        "battle/victory.wav",
        "world/door_transition.wav",
        "world/phone_ring.wav",
        "world/party_join.wav",
        "world/strange_event.wav",
        "battle/attack_miss.wav"
    },
    .background = UINT32_C(0x241c38),
    .panel = UINT32_C(0x51446d),
    .ground = UINT32_C(0xa9cf68),
    .wall = UINT32_C(0xd77d56),
    .hazard = UINT32_C(0x65a9cf),
    .accent = UINT32_C(0xf8ca4d),
    .player = UINT32_C(0xf486b5),
    .enemy = UINT32_C(0x7462c4),
    .text = UINT32_C(0xfff5d6)
};
