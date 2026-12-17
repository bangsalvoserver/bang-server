#include "cards.h"

#include "card.h"

#include "game/prompts.h"

#include "cards/filter_enums.h"
#include "cards/game_enums.h"

namespace banggame {

    bool targeting_cards::is_possible(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        return contains_at_least(target_card.possible_targets(origin_card, origin, effect, ctx), ncards);
    }

    scored_target<card_list> targeting_cards::random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        return random_max_elements(
            target_card.possible_targets(origin_card, origin, effect, ctx), ncards,
            origin->m_game->bot_rng,
            [&](card_ptr target) {
                if (auto prompt = effect.on_prompt(origin_card, origin, target, {}, ctx)) return prompts::evaluate_prompt(prompt);
                return effect.evaluate(origin_card, origin, target, ctx);
            }
        );
    }

    game_string targeting_cards::get_error_base(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &targets) const {
        card_set cards;
        for (card_ptr target : targets) {
            if (cards.contains(target)) {
                return {"ERROR_DUPLICATED_CARD", target};
            }
            cards.add(target);
            MAYBE_RETURN(target_card.get_error(origin_card, origin, effect, ctx, target));
        }
        return {};
    }

    game_string targeting_cards::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &targets) const {
        if (targets.size() != ncards) {
            return "ERROR_INVALID_TARGETS";
        }
        return get_error_base(origin_card, origin, effect, ctx, targets);
    }

    prompt_string targeting_cards::on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &targets) const {
        return prompts::select_prompt(targets | rv::transform([&](card_ptr c) {
            return effect.on_prompt(origin_card, origin, c, {}, ctx);
        }));
    }

    void targeting_cards::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, const card_list &targets) const {
        for (card_ptr c : targets) {
            target_card.add_context(origin_card, origin, effect, ctx, c);
        }
    }

    void targeting_cards::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &targets) const {
        for (card_ptr c : targets) {
            effect.on_play(origin_card, origin, c, {}, ctx);
        }
    }

}
