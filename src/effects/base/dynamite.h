#ifndef __BASE_DYNAMITE_H__
#define __BASE_DYNAMITE_H__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_dynamite : event_equip {
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const;
        void on_enable(card_ptr target_card, player_ptr target) const;
    };

    DEFINE_EQUIP(dynamite, equip_dynamite)

    namespace event_type {
        struct on_dynamite_explode {
            player_ptr target;
        };
    }
}

#endif