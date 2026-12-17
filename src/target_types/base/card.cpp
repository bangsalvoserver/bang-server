#include "card.h"

namespace banggame {

    game_string targeting_card::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, card_ptr target) const {
        if (ctx.contains<contexts::selected_card>(target)) {
            return {"ERROR_DUPLICATED_CARD", target};
        }
        if (target->owner) {
            MAYBE_RETURN(check_player_filter(origin_card, origin, player_filter, target->owner, ctx));
        }
        MAYBE_RETURN(check_card_filter(origin_card, origin, card_filter, target, ctx));
        if (effect) {
            return effect.get_error(origin_card, origin, target, ctx);
        }
        return {};
    }

    prompt_string targeting_card::on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, card_ptr target) const {
        return effect.on_prompt(origin_card, origin, target, {}, ctx);
    }

    void targeting_card::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, card_ptr target) const {
        ctx.add(contexts::selected_card{ target });
        effect.add_context(origin_card, origin, target, ctx);
    }

    void targeting_card::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, card_ptr target) const {
        effect.on_play(origin_card, origin, target, {}, ctx);
    }

}
