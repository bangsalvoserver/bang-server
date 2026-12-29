#include "durations.h"

namespace banggame {

    using namespace std::chrono_literals;

    const durations_t durations {
        .move_token =      133ms,
        .move_tokens =     250ms,
        .move_card =       333ms,
        .move_deck =       333ms,
        .deck_shuffle =    1333ms,
        .flip_card =       167ms,
        .tap_card =        167ms,
        .fade_card =       200ms,
        .flash_card =      167ms,
        .short_pause =     333ms,
        .move_player =     1000ms,
        .player_hp =       333ms,
        .move_train =      500ms,
    };

}