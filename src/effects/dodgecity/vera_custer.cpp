#include "vera_custer.h"

#include "effects/base/pick.h"

#include "cards/filter_enums.h"
#include "cards/game_enums.h"
#include "cards/game_events.h"

#include "game/game_table.h"

namespace banggame {

    static int vera_custer_counter = 0;

    namespace event_type {
        struct get_card_copy {
            using result_type = card_ptr;
            card_ptr target_card;
        };

        struct check_vera_custer {
            using result_type = bool;
            card_ptr origin_card;
            player_ptr origin;
            int activation;
        };
    }

    static card_ptr get_card_copy(card_ptr target_card)  {
        card_ptr result = target_card->m_game->call_event(event_type::get_card_copy{ target_card });
        if (!result) {
            result = target_card->m_game->add_card(*target_card);
            target_card->m_game->add_listener<event_type::get_card_copy>(nullptr, [=](card_ptr e_target_card) -> card_ptr {
                if (e_target_card == target_card) {
                    return result;
                }
                return nullptr;
            });
        }
        return result;
    }

    static card_ptr find_copied_character(player_ptr origin) {
        for (card_ptr target_card : origin->m_characters) {
            if (target_card->flags.check(card_flag::copied)) {
                return target_card;
            }
        }
        return nullptr;
    }

    static void resolve_vera_custer(card_ptr origin_card, player_ptr origin, player_ptr target) {
        card_ptr target_card = get_card_copy(target->get_character());
        target_card->flags.add(card_flag::copied);
        origin->m_game->add_cards_to({ target_card }, pocket_type::player_character, origin, card_visibility::shown);
        
        origin->m_game->add_log("LOG_COPY_CHARACTER", origin, target_card);
        origin->enable_equip(target_card);

        // The copied character is removed at the end of a "round",
        // which is after the turn switch and also after the predraw phase (dynamite, jail, etc.)
        event_card_key key{origin_card, 10};
        origin->m_game->add_listener<event_type::on_turn_switch>(key, [=](player_ptr e_origin) {
            if (origin == e_origin) {
                origin->m_game->remove_listeners(key);
                origin->m_game->add_listener<event_type::pre_turn_start>(key, [=](player_ptr p){
                    if (origin == p) {
                        origin->m_game->remove_listeners(key);
                        origin->m_game->queue_action([=]{
                            equip_vera_custer{}.on_exit(origin_card, origin);
                        }, -23);
                    }
                });
            }
        });
    }

    struct request_vera_custer : request_picking_player {
        using request_picking_player::request_picking_player;

        void on_update() override {
            if (auto targetable = target->m_game->m_players | rv::filter([&](player_ptr target_player) {
                return target_player != target && target_player->alive();
            })) {
                auto first_target = targetable.front();
                if (rn::all_of(targetable, [&](player_ptr target_player) {
                    return target_player->get_character()->name == first_target->get_character()->name;
                })) {
                    on_pick(first_target);
                }
            }
        }

        bool can_pick(player_ptr target_player) const override {
            return target_player != target;
        }

        void on_pick(player_ptr target_player) override {
            pop_request();
            resolve_vera_custer(origin_card, target, target_player);
        }

        game_string status_text(player_ptr owner) const override {
            if (owner == target) {
                return {"STATUS_VERA_CUSTER", origin_card};
            } else {
                return {"STATUS_VERA_CUSTER_OTHER", target, origin_card};
            }
        }
    };

    void equip_vera_custer::on_enter(card_ptr origin_card, player_ptr origin) const {
        if (origin->m_game->m_playing == origin) {
            origin->m_game->queue_request<request_vera_custer>(origin_card, nullptr, origin);
        }
    }

    void equip_vera_custer::on_enable(card_ptr origin_card, player_ptr origin) const {
        event_card_key key{ origin_card, -20 };
        int activation = vera_custer_counter++;

        origin->m_game->add_listener<event_type::check_vera_custer>(key, [=](card_ptr e_origin_card, player_ptr e_origin, int e_activation) {
            return origin_card == e_origin_card && origin == e_origin && activation == e_activation;
        });

        origin->m_game->add_listener<event_type::pre_turn_start>(key, [=](player_ptr target) {
            if (origin == target) {
                int index = rn::find(origin->m_characters, origin_card) - origin->m_characters.begin();
                target->m_game->queue_action([=]{
                    if (origin->m_game->m_playing == origin && origin->m_game->call_event(event_type::check_vera_custer{ origin_card, origin, activation })) {
                        if (!find_copied_character(origin)) {
                            origin->m_game->queue_request<request_vera_custer>(origin_card, nullptr, origin);
                        }
                    }
                }, -24 - index);
            }
        });
    }

    void equip_vera_custer::on_disable(card_ptr origin_card, player_ptr origin) const {
        origin->m_game->remove_listeners(event_card_key{ origin_card, -20 });
    }

    void equip_vera_custer::on_exit(card_ptr origin_card, player_ptr origin) const {
        origin->m_game->remove_listeners({ origin_card, 10 });
        if (card_ptr target_card = find_copied_character(origin)) {
            origin->disable_equip(target_card);
            origin->m_game->remove_cards({ target_card });
        }
    }

}
