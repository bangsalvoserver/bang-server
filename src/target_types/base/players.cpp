#include "players.h"

#include "effects/greattrainrobbery/sgt_blaze.h"

#include "game/possible_to_play.h"
#include "game/prompts.h"

#include "cards/filter_enums.h"
#include "cards/game_enums.h"

namespace banggame {

    static auto get_player_targets_range(const_card_ptr origin_card, player_ptr origin, player_filter_bitset player_filter, const effect_context &ctx) {
        player_ptr skipped_player = ctx.get<contexts::skipped_player>();
        return origin->m_game->range_all_players(origin) | rv::filter([=, &ctx](player_ptr target) {
            return target != skipped_player && !check_player_filter(origin_card, origin, player_filter, target, ctx);
        });
    }

    static effect_flags get_flags(rn::forward_range auto &&targets) {
        effect_flags flags { effect_flag::multi_target, effect_flag::target_players };
        if (get_single_element(targets)) {
            flags.add(effect_flag::single_target);
        }
        return flags;
    }

    scored_target<std::nullptr_t> targeting_players::random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        int score = 0;
        for (player_ptr target : get_player_targets_range(origin_card, origin, player_filter, ctx)) {
            if (auto prompt = effect.on_prompt(origin_card, origin, target, {}, ctx)) score += prompts::evaluate_prompt(prompt);
            else score += effect.evaluate(origin_card, origin, target, ctx);
        }
        return { nullptr, score };
    }

    game_string targeting_players::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, value_type) const {
        player_ptr skipped_player = ctx.get<contexts::skipped_player>();
        if (skipped_player && check_player_filter(origin_card, origin, player_filter, skipped_player, ctx)) {
            return {"ERROR_CANNOT_SKIP_PLAYER", skipped_player};
        }
        for (player_ptr target : get_player_targets_range(origin_card, origin, player_filter, ctx)) {
            MAYBE_RETURN(effect.get_error(origin_card, origin, target, ctx));
        }
        return {};
    }

    prompt_string targeting_players::on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, value_type) const {
        auto targets = get_player_targets_range(origin_card, origin, player_filter, ctx);
        if (targets.empty()) {
            return {"PROMPT_CARD_NO_EFFECT", origin_card};
        }

        effect_flags flags = get_flags(targets);
        return prompts::select_prompt_fallback_empty(targets | rv::transform([&](player_ptr target) {
            return effect.on_prompt(origin_card, origin, target, flags, ctx);
        }));
    }

    void targeting_players::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, value_type) const {
        for (player_ptr target : get_player_targets_range(origin_card, origin, player_filter, ctx)) {
            effect.add_context(origin_card, origin, target, ctx);
        }
    }

    void targeting_players::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, value_type) const {
        auto targets = get_player_targets_range(origin_card, origin, player_filter, ctx);
        effect_flags flags = get_flags(targets);

        for (player_ptr target : targets) {
            effect.on_play(origin_card, origin, target, flags, ctx);
        }
    }

}
