#include "weapon.h"

#include "cards/filter_enums.h"
#include "cards/game_events.h"

#include "game/game_table.h"
#include "game/prompts.h"
#include "game/bot_suggestion.h"

namespace banggame {

    static card_ptr find_weapon_card(card_ptr origin_card, player_ptr target) {
        for (card_ptr target_card : target->m_table) {
            if (origin_card != target_card && target_card->has_tag(tag_type::weapon)) {
                return target_card;
            }
        }
        return nullptr;
    };

    game_string equip_weapon::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        if (range == 0) {
            return prompts::prompt_target_self(origin_card, origin, target);
        } else if (target == origin && origin->get_weapon_range() != 0) {
            if (card_ptr target_card = find_weapon_card(origin_card, target)) {
                if (!target->is_bot() || origin_card->get_tag_value(tag_type::weapon) <= target_card->get_tag_value(tag_type::weapon)) {
                    return {"PROMPT_REPLACE", origin_card, target_card};
                }
            }
        }
        return {};
    }

    int equip_weapon::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        if (range == 0) {
            return bot_suggestion::evaluate_soft_attack(origin, target);
        } else if (origin == target) {
            if (auto value = origin_card->get_tag_value(tag_type::weapon)) {
                return 5 + *value;
            }
        }
        return 0;
    }

    void equip_weapon::on_enter(card_ptr origin_card, player_ptr target) const {
        if (card_ptr target_card = find_weapon_card(origin_card, target)) {
            target->m_game->add_log("LOG_DISCARDED_SELF_CARD", target, target_card);
            target->discard_card(target_card);
        }
    }

    void equip_weapon::on_enable(card_ptr origin_card, player_ptr target) const {
        target->m_game->add_listener<event_type::count_range_mod>({ origin_card, -5 }, [=, range=range](const_player_ptr origin, range_mod_type type, int &value) {
            if (origin == target && type == range_mod_type::weapon_range) {
                value = range;
            }
        });
    }

    void equip_weapon::on_disable(card_ptr target_card, player_ptr target) const {
        target->m_game->remove_listeners({ target_card, -5 });
    }
}
