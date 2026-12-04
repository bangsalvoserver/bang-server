#include "missed.h"

#include "game/game_table.h"
#include "bang.h"

#include "game/possible_to_play.h"
#include "cards/game_enums.h"

namespace banggame {

    namespace contexts {
        struct temp_missable {};
    }

    int count_missed_cards(player_ptr target, bool include_hand_cards) {
        // this doesn't account for calamity janet, elena fuente, caboose
        int count = 0;

        effect_context ctx;
        ctx.add(contexts::temp_missable{});

        for (card_ptr c : get_all_playable_cards(target, effect_list_type::responses, ctx)) {
            if (c->pocket != pocket_type::button_row && c->pocket != pocket_type::hidden_deck && (include_hand_cards || c->pocket != pocket_type::player_hand)) {
                ++count;
            }
        }
        return count;
    }

    bool no_visible_missed_cards(player_ptr target) {
        if (target->m_game->check_flags(game_flag::hands_shown)) {
            return count_missed_cards(target, true) == 0;
        } else {
            return target->empty_hand() && count_missed_cards(target, false) == 0;
        }
    }
    
    bool effect_missed::can_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        if (auto req = origin->m_game->top_request<interface_missable>(target_is{origin})) {
            return req->can_miss(origin_card);
        }
        return ctx.contains<contexts::temp_missable>();
    }

    int effect_missed::evaluate(card_ptr origin_card, player_ptr origin) const {
        return 3;
    }

    game_string effect_missed::on_prompt(card_ptr origin_card, player_ptr origin) const {
        if (auto req = origin->m_game->top_request<request_bang>(target_is{origin})) {
            if (req->bang_strength > 1 && count_missed_cards(origin, true) < req->bang_strength) {
                if (!origin->is_bot() || origin->m_hp > req->bang_damage) {
                    return {"PROMPT_BANG_STRENGTH", req->bang_strength};
                }
            }
        }
        return {};
    }

    void effect_missed::on_play(card_ptr origin_card, player_ptr origin) const {
        if (auto req = origin->m_game->top_request<interface_missable>()) {
            req->on_miss(origin_card);
        } else {
            throw game_error("invalid request access in effect_missed: top_request is not interface_missable");
        }
    }

    void effect_missedcard::on_play(card_ptr origin_card, player_ptr origin) const {
        auto req = origin->m_game->top_request<interface_missable>();
        req->on_miss(origin_card, effect_flag::is_missed);
    }

    bool effect_play_as_missed::can_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        return effect_missedcard{}.can_play(ctx.get<contexts::playing_card>(), origin, ctx);
    }

    game_string effect_play_as_missed::on_prompt(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        return effect_missedcard{}.on_prompt(ctx.get<contexts::playing_card>(), origin);
    }

    void effect_play_as_missed::on_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const {
        effect_missedcard{}.on_play(ctx.get<contexts::playing_card>(), origin);
    }
}