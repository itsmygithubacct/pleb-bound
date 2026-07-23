#include "cinematics.h"

#include <stddef.h>

static const game_cinematic_def CINEMATICS[GAME_CINEMATIC_COUNT] = {
    {
        "cin_dusk_arrival",
        "DUSK BUS EXCHANGE",
        "Every destination matters to someone."
    },
    {
        "cin_raincheck_ledger",
        "RAINCHECK TERRACE",
        "Care can have limits and still remain care."
    },
    {
        "cin_glasshouse_plain_forecast",
        "MUNICIPAL GLASSHOUSE",
        "A forecast is not an order."
    },
    {
        "cin_wqst_ten_seconds",
        "WQST 740",
        "A working signal tells people where it broke."
    },
    {
        "cin_library_open_route",
        "LIBRARY OF THINGS STILL DUE",
        "Returning late is still returning."
    },
    {
        "cin_fair_second_plan",
        "SMALL CLAIMS FAIRGROUND",
        "A plan can change without losing its people."
    },
    {
        "cin_office_public_comment",
        "OFFICE OF CIVIC SATISFACTION",
        "Refusal must exist before consent has meaning."
    },
    {
        "cin_dead_letter_arrival",
        "THE DEAD LETTER SEA",
        "Messages need a route back."
    },
    {
        "cin_unanimous_confrontation",
        "THE UNANIMOUS",
        "One answer cannot preserve every person."
    },
    {
        "cin_ending_listening",
        "LISTENING",
        "Uncertainty continues. So does attention."
    },
    {
        "cin_ending_rebuild",
        "REBUILD",
        "The center goes dark. Local lights remain."
    },
    {
        "cin_ending_patchwork",
        "PATCHWORK",
        "The system remains incomplete on purpose."
    },
    {
        "cin_dinner_coda",
        "DINNER",
        "Nobody calls it a system."
    }
};

_Static_assert(sizeof CINEMATICS / sizeof CINEMATICS[0] ==
                   GAME_CINEMATIC_COUNT,
               "cinematic catalog size mismatch");

const game_cinematic_def *game_cinematic(int index)
{
    if (index < 0 || index >= GAME_CINEMATIC_COUNT) return NULL;
    return &CINEMATICS[index];
}
