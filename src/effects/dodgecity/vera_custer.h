#ifndef __DODGECITY_VERA_CUSTER_H__
#define __DODGECITY_VERA_CUSTER_H__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_vera_custer {
        void on_enter(card_ptr origin_card, player_ptr origin) const;
        void on_enable(card_ptr origin_card, player_ptr origin) const;
        void on_disable(card_ptr origin_card, player_ptr origin) const;
        void on_exit(card_ptr origin_card, player_ptr origin) const;
    };

    DEFINE_EQUIP(vera_custer, equip_vera_custer)
}

#endif