#include "greygory_deck.h"

#include "effects/base/can_play_card.h"

#include "cards/game_events.h"
#include "cards/game_enums.h"

#include "game/game_table.h"

#include "utils/random_element.h"

namespace banggame {

    static int greygory_deck_counter = 0;

    namespace event_type {
        struct get_greygory_deck_characters {
            using result_type = std::optional<card_list>;
            card_ptr origin_card;
            player_ptr origin;
        };

        struct check_greygory_deck {
            using result_type = bool;
            card_ptr origin_card;
            player_ptr origin;
            int activation;
        };
    }
	
    static auto get_possible_cards(card_ptr origin_card, player_ptr origin, bool allow_expansions) {
        return origin->m_game->m_all_characters | rv::filter([=](card_ptr c) {
            return c->pocket == pocket_type::none
                && c->owner == nullptr
                && c->name != origin_card->name
                && (allow_expansions || c->expansion.empty());
        });
    }

    void equip_greygory_deck::on_enter(card_ptr origin_card, player_ptr origin) const {
        card_list characters = random_elements(get_possible_cards(origin_card, origin, allow_expansions), 2, origin->m_game->rng);

        if (origin_card->flags.check(card_flag::copied)) {
            for (card_ptr c : characters) {
                c->flags.add(card_flag::copied);
            }
        }

        origin->m_game->add_cards_to(characters, pocket_type::player_character, origin, card_visibility::shown);
        for (card_ptr c : characters) {
            origin->m_game->add_log("LOG_CHARACTER_CHOICE", origin, c);
            origin->enable_equip(c);
        }

        origin->m_game->add_listener<event_type::get_greygory_deck_characters>({ origin_card, 120 }, [=](card_ptr e_origin_card, player_ptr e_origin) -> std::optional<card_list> {
            if (origin_card == e_origin_card && origin == e_origin) {
                return characters;
            }
            return std::nullopt;
        });
    }

    void equip_greygory_deck::on_enable(card_ptr origin_card, player_ptr origin) const {
        event_card_key key{ origin_card, -20 };
        int activation = greygory_deck_counter++;

        origin->m_game->add_listener<event_type::check_greygory_deck>(key, [=](card_ptr e_origin_card, player_ptr e_origin, int e_activation) {
            return origin_card == e_origin_card && origin == e_origin && activation == e_activation;
        });

        origin->m_game->add_listener<event_type::pre_turn_start>(key, [=, allow_expansions=allow_expansions](player_ptr target) {
            if (origin == target) {
                int index = rn::find(origin->m_characters, origin_card) - origin->m_characters.begin();
                target->m_game->queue_action([=]{
                    if (origin->m_game->m_playing == origin && origin->m_game->call_event(event_type::check_greygory_deck{ origin_card, origin, activation })) {
                        if (get_possible_cards(origin_card, origin, allow_expansions)) {
                            origin->m_game->queue_request<request_can_play_card>(origin_card, nullptr, origin);
                        }
                    }
                }, -24 - index);
            }
        });
    }

    void equip_greygory_deck::on_disable(card_ptr origin_card, player_ptr origin) const {
        origin->m_game->remove_listeners({ origin_card, -20 });
    }

    void equip_greygory_deck::on_exit(card_ptr origin_card, player_ptr origin) const {
        auto characters = origin->m_game->call_event(event_type::get_greygory_deck_characters{ origin_card, origin });
        origin->m_game->remove_listeners({ origin_card, 120 });
        if (characters) {
            for (card_ptr target_card : *characters | rv::reverse) {
                origin->disable_equip(target_card);
            }
            origin->m_game->remove_cards(std::move(*characters));
        }
    }
    
    void effect_reapply_equip::on_play(card_ptr origin_card, player_ptr origin) const {
        origin->disable_equip(origin_card);
        origin->enable_equip(origin_card);
    }
}