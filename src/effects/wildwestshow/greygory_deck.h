#ifndef __WILDWESTSHOW_GREYGORY_DECK__
#define __WILDWESTSHOW_GREYGORY_DECK__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_greygory_deck {
        bool allow_expansions;
        equip_greygory_deck(bool allow_expansions = false): allow_expansions{allow_expansions} {}

        void on_enter(card_ptr origin_card, player_ptr origin) const;
        void on_enable(card_ptr origin_card, player_ptr origin) const;
        void on_disable(card_ptr origin_card, player_ptr origin) const;
        void on_exit(card_ptr origin_card, player_ptr origin) const;
    };

    DEFINE_EQUIP(greygory_deck, equip_greygory_deck)

    struct effect_reapply_equip {
        void on_play(card_ptr origin_card, player_ptr origin) const;
    };

    DEFINE_EFFECT(reapply_equip, effect_reapply_equip)
}

#endif