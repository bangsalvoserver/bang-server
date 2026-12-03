#include "card_per_player.h"

#include "effects/greattrainrobbery/sgt_blaze.h"

#include "game/possible_to_play.h"
#include "game/prompts.h"

#include "cards/game_enums.h"

namespace banggame {

    static auto cards_target_set(const_player_ptr origin, const_card_ptr origin_card, card_filter_bitset filter, player_ptr target, const effect_context &ctx) {
        auto is_valid = [=, &ctx](card_ptr target_card) -> bool {
            return !check_card_filter(origin_card, origin, filter, target_card, ctx);
        };
        return rv::concat(
            target->m_table | rv::filter(is_valid),
            target->m_hand | rv::filter(is_valid) | rv::take(1)
        );
    }

    static effect_flags get_flags(const card_list &target) {
        effect_flags flags { effect_flag::multi_target, effect_flag::target_players };
        if (target.size() == 1) {
            flags.add(effect_flag::single_target);
        }
        return flags;
    }

    scored_target<card_list> targeting_card_per_player::random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        auto evaluate_fun = [&](card_ptr target_card) {
            if (auto prompt = effect.on_prompt(origin_card, origin, target_card, {}, ctx)) return prompts::evaluate_prompt(prompt);
            return effect.evaluate(origin_card, origin, target_card, ctx);
        };

        scored_target<card_list> ret;
        player_ptr skipped_player = ctx.get<contexts::skipped_player>();
        for (player_ptr target : origin->m_game->range_all_players(origin)) {
            if (target != skipped_player && !check_player_filter(origin_card, origin, player_filter, target, ctx)) {
                if (auto targets = cards_target_set(origin, origin_card, card_filter, target, ctx)) {
                    auto [target, score] = random_max_element(targets, origin->m_game->bot_rng, evaluate_fun);
                    ret.target.push_back(target);
                    ret.score += score;
                }
            }
        }
        return ret;
    }

    game_string targeting_card_per_player::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        player_ptr skipped_player = ctx.get<contexts::skipped_player>();
        if (skipped_player && check_player_filter(origin_card, origin, player_filter, skipped_player, ctx)) {
            return {"ERROR_CANNOT_SKIP_PLAYER", skipped_player};
        }
        if (!rn::all_of(origin->m_game->m_players, [&](player_ptr p) {
            size_t found = rn::count(target_cards, p, [](card_ptr c) { return c->owner; });
            if (p == skipped_player || check_player_filter(origin_card, origin, player_filter, p, ctx)) return found == 0;
            if (cards_target_set(origin, origin_card, card_filter, p, ctx).empty()) return found == 0;
            return found == 1;
        })) {
            return "ERROR_INVALID_TARGETS";
        } else {
            for (card_ptr c : target_cards) {
                MAYBE_RETURN(check_card_filter(origin_card, origin, card_filter, c, ctx));
                MAYBE_RETURN(effect.get_error(origin_card, origin, c, ctx));
            }
            return {};
        }
    }

    prompt_string targeting_card_per_player::on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        if (target_cards.empty()) {
            return {"PROMPT_CARD_NO_EFFECT", origin_card};
        }
        effect_flags flags = get_flags(target_cards);
        return prompts::select_prompt_fallback_empty(target_cards | rv::transform([&](card_ptr target_card) {
            return effect.on_prompt(origin_card, origin, target_card, flags, ctx);
        }));
    }

    void targeting_card_per_player::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, const card_list &target_cards) const {
        for (card_ptr target_card : target_cards) {
            effect.add_context(origin_card, origin, target_card, ctx);
        }
    }

    void targeting_card_per_player::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        effect_flags flags = get_flags(target_cards);
        for (card_ptr target_card : target_cards) {
            if (target_card->pocket == pocket_type::player_hand) {
                effect.on_play(origin_card, origin, target_card->owner->random_hand_card(), flags, ctx);
            } else {
                effect.on_play(origin_card, origin, target_card, flags, ctx);
            }
        }
    }

}
