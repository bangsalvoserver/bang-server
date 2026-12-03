#ifndef __BASE_WEAPON_H__
#define __BASE_WEAPON_H__

#include "cards/card_effect.h"

namespace banggame {

    struct equip_weapon {
        int range;
        equip_weapon(int range): range(range) {}

        game_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const;
        void on_enter(card_ptr target_card, player_ptr target) const;
        void on_enable(card_ptr target_card, player_ptr target) const;
        void on_disable(card_ptr target_card, player_ptr target) const;
    };

    DEFINE_EQUIP(weapon, equip_weapon)
}

#endif
