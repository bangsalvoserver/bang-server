#ifndef __TARGET_TYPE_CARDS_H__
#define __TARGET_TYPE_CARDS_H__

#include "card.h"

namespace banggame {

    struct targeting_cards {
        using value_type = card_list;

        targeting_card target_card;
        int ncards;

        targeting_cards(target_args::card args, int ncards)
            : target_card{args}
            , ncards{ncards} {}

        auto get_args() const {
            struct args {
                player_filter_bitset player_filter;
                card_filter_bitset card_filter;
                int ncards;
            };
            return args{ target_card.player_filter, target_card.card_filter, ncards };
        }
        
        bool is_possible(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const;
        scored_target<card_list> random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const;
        game_string get_error_base(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target) const;
        void add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, const card_list &target) const;
        void on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target) const;
    };

    DEFINE_TARGETING(cards, targeting_cards)
}

#endif
