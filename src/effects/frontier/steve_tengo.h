#ifndef __FRONTIER_STEVE_TENGO_H__
#define __FRONTIER_STEVE_TENGO_H__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_steve_tengo {
        void on_enable(card_ptr target_card, player_ptr target) const;
        void on_disable(card_ptr target_card, player_ptr target) const;
        void on_exit(card_ptr target_card, player_ptr target) const;
    };

    DEFINE_EQUIP(steve_tengo, equip_steve_tengo)
}

#endif