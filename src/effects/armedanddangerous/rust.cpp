#include "rust.h"

#include "cards/filter_enums.h"

#include "game/game_table.h"
#include "game/prompts.h"

#include "effects/base/resolve.h"
#include "effects/base/escapable.h"

namespace banggame {

    struct request_rust : request_escapable {
        request_rust(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags = {})
            : request_escapable(origin_card, origin, target, flags, 0) {}

        card_list get_highlights(player_ptr owner) const override {
            return cube_slots(target)
                | rv::filter([](card_ptr c) { return c->num_cubes() != 0; })
                | rn::to<std::vector>();
        }

        void on_resolve() override {
            pop_request();
            for (card_ptr c : cube_slots(target) | rn::to<std::vector>()) {
                c->move_cubes(origin->get_character(), 1);
            }
        }

        game_string status_text(player_ptr owner) const override {
            if (target == owner) {
                return {"STATUS_RUST", origin_card};
            } else {
                return {"STATUS_RUST_OTHER", target, origin_card};
            }
        }
    };

    prompt_string effect_rust::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags) const {
        MAYBE_RETURN(prompts::prompt_target_immunity(origin_card, origin, target, flags));
        return {};
    }

    int effect_rust::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        for (card_ptr slot : cube_slots(target)) {
            if (auto value = slot->get_tag_value(tag_type::penalty)) {
                if (*value < 0 && slot->num_cubes() <= 1) {
                    return bot_suggestion::evaluate_attack(origin, target, 2);
                }
            }
        }
        return bot_suggestion::evaluate_soft_attack(origin, target);
    }
    
    void effect_rust::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags) const {
        origin->m_game->queue_request<request_rust>(origin_card, origin, target, flags);
    }

}