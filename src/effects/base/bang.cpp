#include "bang.h"

#include "cards/game_enums.h"
#include "cards/filter_enums.h"
#include "cards/game_events.h"

#include "game/game_table.h"
#include "game/filters.h"
#include "game/play_verify.h"
#include "game/prompts.h"
#include "game/bot_suggestion.h"

#include "damage.h"
#include "missed.h"

namespace banggame {

    prompt_string effect_bang::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        MAYBE_RETURN(prompts::prompt_target_ghost(origin_card, origin, target));
        if (!ctx.contains<contexts::disable_bang_checks>()) {
            MAYBE_RETURN(prompts::prompt_target_immunity(origin_card, origin, target, flags));
        }
        return {};
    }

    int effect_bang::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        return bot_suggestion::evaluate_attack(origin, target);
    }
    
    void effect_bang::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags) const {
        bot_suggestion::signal_hostile_action(origin, target, flags);
        
        if (!flags.check(effect_flag::target_players)) {
            target->m_game->add_log("LOG_PLAYED_CARD_ON", origin_card, origin, target);
        }
        target->m_game->queue_request<request_bang>(origin_card, origin, target, flags);
    }

    game_string effect_bangcard::get_error(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const {
        if (origin_card->has_tag(tag_type::bangcard) && origin->m_game->check_flags(game_flag::showdown)) {
            return "ERROR_CARD_INACTIVE";
        } else if (!ctx.contains<contexts::disable_bang_checks>()) {
            return origin->m_game->call_event(event_type::check_bang_target{ origin_card, origin, target, effect_flag::is_bang });
        } else {
            return {};
        }
    }

    int effect_bangcard::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const {
        int damage = 1 + rn::distance(ctx.get_all<contexts::increase_bang_damage>());
        if (damage > 1 && count_missed_cards(target, false) != 0) {
            // target has missed cards on the table, don't play aim
            return -20;
        }
        return bot_suggestion::evaluate_attack(origin, target, damage);
    }

    prompt_string effect_bangcard::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        flags.add(effect_flag::is_bang);
        return effect_bang{}.on_prompt(origin_card, origin, target, flags, ctx);
    }

    void effect_bangcard::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        bot_suggestion::signal_hostile_action(origin, target, flags);

        if (flags.check(effect_flag::play_as_bang)) {
            origin->m_game->add_log("LOG_PLAYED_CARD_AS_BANG_ON", origin_card, origin, target);
        } else {
            origin->m_game->add_log("LOG_PLAYED_CARD_ON", origin_card, origin, target);
        }
        
        flags.add(effect_flag::is_bang);
        
        auto req = std::make_shared<request_bang>(origin_card, origin, target, flags);
        req->bang_damage += rn::distance(ctx.get_all<contexts::increase_bang_damage>());
        req->origin->m_game->call_event(event_type::apply_bang_modifier{ req->origin, req });
        req->origin->m_game->queue_request(std::move(req));
    }

    prompt_string effect_play_as_bang::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        flags.add(effect_flag::play_as_bang);
        return effect_bang{}.on_prompt(ctx.get<contexts::playing_card>(), origin, target, flags, ctx);
    }

    int effect_play_as_bang::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const {
        return effect_bang{}.evaluate(ctx.get<contexts::playing_card>(), origin, target);
    }

    void effect_play_as_bang::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        flags.add(effect_flag::play_as_bang);
        effect_bang{}.on_play(ctx.get<contexts::playing_card>(), origin, target, flags);
    }

    game_string effect_play_as_bangcard::get_error(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const {
        return effect_bangcard{}.get_error(ctx.get<contexts::playing_card>(), origin, target, ctx);
    }

    prompt_string effect_play_as_bangcard::on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        flags.add(effect_flag::play_as_bang);
        return effect_bangcard{}.on_prompt(ctx.get<contexts::playing_card>(), origin, target, flags, ctx);
    }

    int effect_play_as_bangcard::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const {
        return effect_bangcard{}.evaluate(ctx.get<contexts::playing_card>(), origin, target, ctx);
    }

    void effect_play_as_bangcard::on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const {
        flags.add(effect_flag::play_as_bang);
        effect_bangcard{}.on_play(ctx.get<contexts::playing_card>(), origin, target, flags, ctx);
    }
    
    game_string effect_banglimit::get_error(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        if (!ctx.contains<contexts::disable_banglimit>() && origin->get_bangs_played() >= 1) {
            return "ERROR_ONE_BANG_PER_TURN";
        }
        return {};
    }

    void effect_banglimit::on_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        if (ctx.contains<contexts::disable_banglimit>()) {
            return;
        }
        event_card_key key{origin_card, 4};
        origin->m_game->add_listener<event_type::count_bangs_played>(key, [=](const_player_ptr p, int &value, bool real_count) {
            if (origin == p) {
                ++value;
            }
        });
        origin->m_game->add_listener<event_type::on_turn_end>(key, [=](player_ptr p, bool skipped) {
            if (origin == p) {
                origin->m_game->remove_listeners(key);
            }
        });
    }

    bool modifier_bangmod::valid_with_modifier(card_ptr origin_card, player_ptr origin, card_ptr target_card) const {
        return target_card->has_tag(tag_type::bangmod);
    }

    bool modifier_bangmod::valid_with_card(card_ptr origin_card, player_ptr origin, card_ptr target_card) const {
        if (target_card->pocket == pocket_type::player_hand) {
            return target_card->has_tag(tag_type::bangcard);
        } else {
            return target_card->has_tag(tag_type::play_as_bang);
        }
    }
    
    bool request_bang::can_miss(card_ptr c) const {
        return !unavoidable && interface_missable::can_miss(c);
    }

    void request_bang::on_miss(card_ptr missed_card, effect_flags missed_flags) {
        if (--bang_strength == 0) {
            missed_flags.merge(flags);
            target->m_game->call_event(event_type::on_missed{ missed_card, missed_flags, shared_from_this() });
        }
    }

    void request_bang::on_resolve() {
        pop_request();
        target->damage(origin_card, origin, bang_damage, flags);
    }

    void request_bang::on_update() {
        if (!target->alive() || target->immune_to(origin_card, origin, flags)) {
            pop_request();
        } else {
            if (update_count == 0) {
                target->m_game->play_sound(
                    update_target::includes(origin, target),
                    flags.check(effect_flag::target_players) ? sound_id::gatling : sound_id::bang
                );
            }
            if (!unavoidable && bang_strength == 0) {
                pop_request();
            } else if (unavoidable || target->empty_hand()) {
                auto_resolve();
            }
        }
    }

    game_string request_bang::status_text(player_ptr owner) const {
        if (flags.check(effect_flag::play_as_bang)) {
            if (flags.check(effect_flag::target_players)) {
                if (target != owner) {
                    return {"STATUS_CARD_AS_GATLING_OTHER", target, origin_card};
                } else {
                    return {"STATUS_CARD_AS_GATLING", origin_card};
                }
            } else if (target != owner) {
                return {"STATUS_CARD_AS_BANG_OTHER", target, origin_card};
            } else {
                return {"STATUS_CARD_AS_BANG", origin_card, bang_strength, bang_damage};
            }
        } else {
            if (target != owner) {
                return {"STATUS_BANG_OTHER", target, origin_card};
            } else {
                return {"STATUS_BANG", origin_card, bang_strength, bang_damage};
            }
        }
    }

    bool effect_bangresponse::can_play(card_ptr origin_card, player_ptr origin) const {
        return origin->m_game->top_request<respondable_with_bang>(target_is{origin}) != nullptr;
    }

    void effect_bangresponse::on_play(card_ptr origin_card, player_ptr origin) const {
        auto req = origin->m_game->top_request<respondable_with_bang>();
        req->respond_with_bang();
    }

}
