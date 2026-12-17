#ifndef __FRONTIER_COFFIN_H__
#define __FRONTIER_COFFIN_H__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_coffin {
        void on_enable(card_ptr target_card, player_ptr target) const;
        void on_disable(card_ptr target_card, player_ptr target) const;
        void on_exit(card_ptr target_card, player_ptr target) const;
    };

    DEFINE_EQUIP(coffin, equip_coffin)
}

#endif