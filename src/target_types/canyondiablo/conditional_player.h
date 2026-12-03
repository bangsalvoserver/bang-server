#ifndef __TARGET_TYPE_CONDITIONAL_PLAYER_H__
#define __TARGET_TYPE_CONDITIONAL_PLAYER_H__

#include "target_types/base/player.h"
#include "game/prompts.h"

namespace banggame {

    struct targeting_conditional_player : targeting_player {
        using targeting_player::targeting_player;

        using value_type = nullable_player;
        
        std::generator<player_ptr> possible_targets(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
            if (auto targets = targeting_player::possible_targets(origin_card, origin, effect, ctx)) {
                for (player_ptr target : targets) {
                    co_yield target;
                }
            } else {
                co_yield nullptr;
            }
        }

        scored_target<player_ptr> random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
            if (auto targets = targeting_player::possible_targets(origin_card, origin, effect, ctx)) {
                return random_max_element(
                    targets, origin->m_game->bot_rng,
                    [&](player_ptr target) {
                        if (auto prompt = effect.on_prompt(origin_card, origin, target, effect_flag::single_target, ctx)) return prompts::evaluate_prompt(prompt);
                        return effect.evaluate(origin_card, origin, target, ctx);
                    }
                );
            } else {
                return nullptr;
            }
        }

        game_string get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const {
            if (target) {
                return targeting_player::get_error(origin_card, origin, effect, ctx, target);
            } else if (bool(targeting_player::possible_targets(origin_card, origin, effect, ctx))) {
                return "ERROR_TARGET_SET_NOT_EMPTY";
            } else {
                return {};
            }
        }

        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const {
            if (target) {
                return targeting_player::on_prompt(origin_card, origin, effect, ctx, target);
            } else {
                return {"PROMPT_CARD_NO_TARGET", origin_card};
            }
        }

        void add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, player_ptr target) const {
            if (target) {
                targeting_player::add_context(origin_card, origin, effect, ctx, target);
            }
        }

        void on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const {
            if (target) {
                targeting_player::on_play(origin_card, origin, effect, ctx, target);
            }
        }
    };

    DEFINE_TARGETING(conditional_player, targeting_conditional_player)
}

#endif
