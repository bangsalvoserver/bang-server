#include "tuco_franziskaner.h"

#include "game/game_table.h"
#include "game/bot_suggestion.h"

#include "effects/base/draw.h"
#include "effects/base/equip.h"

namespace banggame {

    void equip_tuco_franziskaner::on_enable(card_ptr target_card, player_ptr p) const {
        p->m_game->add_listener<event_type::init_request_draw>({target_card, 1}, [p](player_ptr origin, shared_request_draw req) {
            if (p == origin && rn::none_of(p->m_table, &card::is_blue)) {
                req->num_cards_to_draw += 2;
            }
        });

        p->m_game->add_listener<event_type::evaluate_equip_card>(target_card, [=](player_ptr origin, card_ptr origin_card, player_ptr target, const effect_context &ctx) -> std::optional<int> {
            if (target == p && origin_card->is_blue()) {
                if (bot_suggestion::is_friendly(bot_suggestion::get_alignment(origin, target))) {
                    return -20;
                } else {
                    return 20;
                }
            }
            return std::nullopt;
        });
    }
}
