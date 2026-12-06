#include "ruleset.h"
#include "add_cube.h"

#include "cards/game_events.h"

#include "game/game_table.h"

#include "effects/base/requests.h"
#include "effects/base/equip.h"

namespace banggame {

    void drop_all_cubes(card_ptr target_card) {
        if (int count = target_card->num_cubes()) {
            target_card->m_game->add_log("LOG_DROP_CUBE", target_card->owner, target_card, count);
            target_card->m_game->move_tokens(card_token_type::cube, token_positions::card{target_card}, token_positions::table{}, count);
        }
    }

    void ruleset_armedanddangerous::on_apply(game_ptr game) const {
        game->add_listener<event_type::on_game_setup>({nullptr, 4}, [](player_ptr origin){
            origin->m_game->add_tokens(card_token_type::cube, 32, token_positions::table{});
        });

        game->add_listener<event_type::check_equip_card>(nullptr, [](player_ptr origin, card_ptr origin_card, player_ptr target, const effect_context &ctx) -> game_string {
            if (origin_card->is_orange() && origin->m_game->num_tokens(card_token_type::cube) < 3) {
                return "ERROR_NOT_ENOUGH_CUBES";
            }
            return {};
        });

        game->add_listener<event_type::on_equip_card>(nullptr, [](player_ptr origin, player_ptr target, card_ptr origin_card, const effect_context &ctx) {
            if (origin_card->is_blue()) {
                effect_add_cube{1}.on_play(origin_card, origin);
            } else if (origin_card->is_orange()) {
                origin_card->add_cubes(3);
            }
        });

        game->add_listener<event_type::post_discard_pass>(nullptr, [](player_ptr target, int ndiscarded) {
            effect_add_cube{ndiscarded}.on_play(nullptr, target);
        });

        game->add_listener<event_type::on_finish_tokens>(nullptr, [=](card_ptr origin_card, card_ptr target_card, card_token_type token_type) {
            if (token_type == card_token_type::cube && origin_card->deck == card_deck_type::main_deck) {
                game->add_log("LOG_DISCARDED_ORANGE_CARD", origin_card->owner, origin_card);
                origin_card->owner->disable_equip(origin_card);
                origin_card->move_to(pocket_type::discard_pile);
            }
        });

        game->add_listener<event_type::on_discard_all>(nullptr, [](player_ptr target) {
            drop_all_cubes(target->get_character());
        });

        game->add_listener<event_type::evaluate_equip_card>(nullptr, [](player_ptr origin, card_ptr origin_card, player_ptr target, const effect_context &ctx) -> std::optional<int> {
            if (origin == target && origin_card->is_orange()) {
                return 2;
            }
            return std::nullopt;
        });
    }
}