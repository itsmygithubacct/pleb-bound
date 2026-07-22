#include "game.h"

const game_profile GAME_PROFILE = {
    .id = "pleb-bound",
    .title = "PLEB-BOUND",
    .tagline = "A VERY ODD SUBURBAN QUEST",
    .location = "CURBSIDE",
    .resource_label = "PP",
    .currency_label = "CASH",
    .enemy_name = "UNPAID PARKING METER",
    .objective = "Talk to the yellow neighbor and press Enter.",
    .world = {
        "####################",
        "#....N.............#",
        "#..####............#",
        "#..........~~~~....#",
        "#..N.......~~~~....#",
        "#..................#",
        "#.....####.........#",
        "#..................#",
        "#..~~~~.......N....#",
        "#..~~~~............#",
        "#..................#",
        "####################"
    },
    .audio_paths = {
        "assets/audio/core/suburban/interface/menu_confirm.wav",
        "assets/audio/core/suburban/battle/battle_start.wav",
        "assets/audio/core/suburban/world/save_complete.wav"
    },
    .start_x = 2,
    .start_y = 2,
    .encounter_stride = 20,
    .background = UINT32_C(0x2d2444),
    .panel = UINT32_C(0x51446d),
    .ground = UINT32_C(0xa9cf68),
    .wall = UINT32_C(0xd77d56),
    .hazard = UINT32_C(0x65a9cf),
    .accent = UINT32_C(0xf8ca4d),
    .player = UINT32_C(0xf486b5),
    .enemy = UINT32_C(0x7462c4),
    .text = UINT32_C(0xfff5d6)
};
