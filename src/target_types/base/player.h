#ifndef __TARGET_TYPE_PLAYER_H__
#define __TARGET_TYPE_PLAYER_H__

#include "cards/card_effect.h"
#include "cards/game_enums.h"

#include "game/game_table.h"
#include "game/prompts.h"

#include "utils/random_element.h"

namespace banggame {

    struct targeting_player : target_args::player {
        using value_type = player_ptr;

        targeting_player(target_args::player args) : target_args::player{args} {}

        const auto &get_args() const {
            return static_cast<const target_args::player &>(*this);
        }
        
        auto possible_targets(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
            return origin->m_game->range_all_players(origin)
                | rv::filter([=, &ctx, this](player_ptr target) {
                    return !get_error(origin_card, origin, effect, ctx, target);
                });
        }

        scored_target<player_ptr> random_target(this const auto &self, card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) {
            return random_max_element(
                self.possible_targets(origin_card, origin, effect, ctx),
                origin->m_game->bot_rng,
                [&](player_ptr target) {
                    if (auto prompt = effect.on_prompt(origin_card, origin, target, effect_flag::single_target, ctx)) return prompts::evaluate_prompt(prompt);
                    return effect.evaluate(origin_card, origin, target, ctx);
                }
            );
        }

        game_string get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const;
        void add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, player_ptr target) const;
        void on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, player_ptr target) const;
    };

    DEFINE_TARGETING(player, targeting_player)
}

#endif