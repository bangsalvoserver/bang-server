#include "dynamite.h"

#include "cards/game_enums.h"

#include "game/game_table.h"
#include "game/bot_suggestion.h"

#include "predraw_check.h"

namespace banggame {

    int equip_dynamite::evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const {
        int count_allies = 0;
        int count_enemies = 0;

        for (player_ptr p : origin->m_game->m_players) {
            if (p->in_game()) {
                if (bot_suggestion::is_enemy(bot_suggestion::get_alignment_by_role(origin, p))) {
                    ++count_enemies;
                } else {
                    ++count_allies;
                }
            }
        }

        if (count_allies == count_enemies && (origin->m_hp <= (origin->m_max_hp + 1) / 2)) return 0;
        
        if (count_allies < count_enemies) return 0;

        return -5;
    }

    void equip_dynamite::on_enable(card_ptr target_card, player_ptr target) const {
        target->m_game->add_listener<event_type::on_predraw_check>(target_card, [=](player_ptr e_player, card_ptr e_card) {
            if (e_player == target && e_card == target_card) {
                target->m_game->queue_request<request_check>(target, target_card, [=](card_sign sign) {
                    return draw_check_result{
                        .lucky = !sign.is_spades() || !sign.is_two_to_nine(),
                        .rank_dependent = sign.is_spades(),
                        .indifferent = target->is_ghost(),
                        .defensive_redraw = true
                    };
                }, [=](bool result) {
                    if (!result) {
                        target->m_game->add_log("LOG_CARD_EXPLODES", target_card);
                        target->m_game->play_sound(sound_id::dynamite);
                        target->m_game->call_event(event_type::on_dynamite_explode{ target });
                        target->discard_card(target_card);
                        target->damage(target_card, nullptr, 3);
                    } else {
                        for (player_ptr dest : target->m_game->range_other_players(target)) {
                            if (!dest->find_equipped_card(target_card)) {
                                target->disable_equip(target_card);
                                dest->equip_card(target_card);
                                break;
                            }
                        }
                    }
                });
            }
        });
    }
}