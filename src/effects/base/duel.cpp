#include "duel.h"

#include "bang.h"
#include "pick.h"

#include "cards/game_enums.h"

#include "game/game_table.h"
#include "game/filters.h"
#include "game/prompts.h"
#include "game/bot_suggestion.h"
#include "game/play_verify.h"

namespace banggame {

    static int bang_count_difference(card_ptr origin_card, player_ptr origin, player_ptr target) {
        int origin_bangs = rn::count_if(origin->m_hand, [&](card_ptr c) { return c != origin_card && c->is_bang_card(origin); });

        int target_bangs;
        
        if (target->m_game->check_flags(game_flag::hands_shown)) {
            target_bangs = rn::count_if(target->m_hand, [&](card_ptr c) { return c->is_bang_card(target); });
        } else {
            int n = 3; // estimate 1/n cards are bang
            if (target->check_player_flags(player_flag::treat_any_as_bang)) {
                n = 1;
            } else if (target->check_player_flags(player_flag::treat_missed_as_bang)) {
                n = 2;
            }
            target_bangs = (target->m_hand.size() + n - 1) / n;
        }

        return origin_bangs - target_bangs;
    }

    struct request_duel_base : request_auto_resolvable, interface_picking, respondable_with_bang {
        request_duel_base(card_ptr origin_card, player_ptr origin, player_ptr target, player_ptr respond_to, effect_flags flags = {})
            : request_auto_resolvable(origin_card, origin, target, flags)
            , respond_to{respond_to} {}

        player_ptr respond_to = nullptr;

        void on_update() override {
            if (target->immune_to(origin_card, origin, flags)) {
                pop_request();
            } else {
                if (update_count == 0) {
                    target->m_game->play_sound(update_target::includes(target, respond_to), sound_id::duel);
                }
                if (target->empty_hand()) {
                    auto_resolve();
                }
            }
        }

        int evaluate_pick(card_ptr target_card) const override {
            return bot_suggestion::evaluate_discard_card(target, target_card);
        }

        int evaluate_resolve() const override {
            if (origin == target || target->is_ghost() || target->m_hp <= 2) {
                return -5;
            }

            int diff = bang_count_difference(origin_card, target, respond_to);
            int margin = target->m_game->check_flags(game_flag::hands_shown) ? 0 : -1;

            if (diff > 0) return -5;
            if (diff < margin) return 5;
            return 0;
        }

        bool can_pick(card_ptr target_card) const override {
            return target_card->pocket == pocket_type::player_hand && target_card->owner == target
                && target_card->is_bang_card(target)
                && !get_use_card_error(target, target_card);
        }

        void respond_with_bang() override {
            pop_request();
            target->m_game->queue_request<request_duel_base>(origin_card, origin, respond_to, target);
        }

        void on_pick(card_ptr target_card) override {
            target->m_game->add_log("LOG_RESPONDED_WITH_CARD", target_card, target);
            target->discard_used_card(target_card);
            respond_with_bang();
        }

        void on_resolve() override {
            pop_request();
            target->m_game->call_event(event_type::on_duel_lost{ target });
            target->damage(origin_card, origin, 1);
        }

        game_string status_text(player_ptr owner) const override {
            if (target == owner) {
                return {"STATUS_DUEL", origin_card};
            } else {
                return {"STATUS_DUEL_OTHER", target, origin_card};
            }
        }
    };

    struct request_duel : request_duel_base, interface_escapable {
        using request_duel_base::request_duel_base;
    };

    prompt_string effect_duel::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags) const {
        MAYBE_RETURN(prompts::prompt_target_immunity(origin_card, origin, target, flags));
        MAYBE_RETURN(prompts::prompt_target_ghost(origin_card, origin, target));
        return {};
    }

    int effect_duel::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        if (!origin->is_ghost() && bang_count_difference(origin_card, origin, target) < 0) {
            return -20;
        }
        return bot_suggestion::evaluate_attack(origin, target);
    }

    void effect_duel::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags) const {
        bot_suggestion::signal_hostile_action(origin, target, flags);
        
        target->m_game->add_log("LOG_PLAYED_CARD_ON", origin_card, origin, target);
        target->m_game->queue_request<request_duel>(origin_card, origin, target, origin, flags);
    }
}
