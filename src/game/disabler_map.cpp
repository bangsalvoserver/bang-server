#include "disabler_map.h"

#include "game_table.h"

#include "cards/card_effect.h"
#include "cards/game_enums.h"

#include "common/logging.h"

#include "utils/type_name.h"

namespace banggame {

    static bool is_disableable_character(const_card_ptr target_card) {
        // "copied" character cards cannot be disabled
        // because they are not "tied" to the character's effect.
        return !target_card->flags.check(card_flag::copied);
    }
    
    static auto disableable_cards(const player_list &players) {
        return players | rv::for_each([](player_ptr p) {
            return rv::concat(
                p->m_table,
                p->m_characters | rv::filter(is_disableable_character)
            );
        });
    }

    static bool is_disableable_card(const_card_ptr target_card) {
        return target_card->pocket == pocket_type::player_table
            || (target_card->pocket == pocket_type::player_character && is_disableable_character(target_card));
    }

    void disabler_map::add_disabler(event_card_key key, card_disabler_fun &&fun) {
        logging::debug("add_disabler() on {}: {}", key, fun.target_type());

        for (card_ptr target_card : disableable_cards(get_players())) {
            if (fun(target_card) && !is_disabled(target_card)) {
                for (const equip_holder &holder : target_card->equips | rv::reverse) {
                    holder.on_disable(target_card, target_card->owner);
                }
            }
        }

        m_disablers.emplace(key, std::move(fun));
    }

    void disabler_map::remove_disabler(event_card_key key) {
        auto iterator = m_disablers.find(key);
        if (iterator == m_disablers.end()) return;
        
        logging::debug("remove_disabler() on {}: {}", iterator->first, iterator->second.target_type());

        for (card_ptr target_card : disableable_cards(get_players())) {
            if (iterator->second(target_card) && rn::none_of(m_disablers, [&](const auto &other_disabler) {
                return &other_disabler != &*iterator && other_disabler.second(target_card);
            })) {
                for (const equip_holder &holder : target_card->equips) {
                    holder.on_enable(target_card, target_card->owner);
                }
            }
        }

        m_disablers.erase(iterator);
    }

    card_ptr disabler_map::get_disabler(const_card_ptr target_card) const {
        if (is_disableable_card(target_card)) {
            for (auto &[card_key, fun] : m_disablers) {
                if (fun(target_card)) {
                    return card_key.target_card;
                }
            }
        }
        return nullptr;
    }

}