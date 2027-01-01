#ifndef __BOT_SUGGESTION_H__
#define __BOT_SUGGESTION_H__

#include "cards/card_effect.h"

namespace banggame::bot_suggestion {

    enum class player_alignment {
        enemy,
        maybe_enemy,
        friendly,
        neutral
    };

    inline bool is_enemy(player_alignment alignment) {
        return alignment == player_alignment::enemy || alignment == player_alignment::maybe_enemy;
    }

    inline bool is_friendly(player_alignment alignment) {
        return alignment == player_alignment::friendly;
    }

    void signal_hostile_action(player_ptr origin, player_ptr target, effect_flags flags = {});

    void signal_helpful_action(player_ptr origin, player_ptr target, effect_flags flags = {});

    void on_role_revealed(player_ptr revealed);

    void signal_remove_card(player_ptr origin, const_card_ptr target_card, effect_flags flags = {});

    player_alignment get_alignment_by_role(const_player_ptr origin, const_player_ptr target);

    player_alignment get_alignment(const_player_ptr origin, const_player_ptr target);

    int evaluate_attack(const_player_ptr origin, const_player_ptr target, int damage = 1);

    int evaluate_soft_attack(const_player_ptr origin, const_player_ptr target);

    int evaluate_help(const_player_ptr origin, const_player_ptr target);

    int evaluate_target_card(const_player_ptr origin, const_card_ptr target_card);

    int evaluate_target_hand_card(const_player_ptr origin, const_card_ptr target_card);

    int evaluate_draw_card(const_player_ptr origin, const_card_ptr target_card);

    int evaluate_discard_card(const_player_ptr origin, const_card_ptr target_card);

}

#endif
