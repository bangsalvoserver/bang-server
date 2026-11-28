#ifndef __BASE_BANG_H__
#define __BASE_BANG_H__

#include "cards/card_effect.h"

#include "resolve.h"
#include "escapable.h"

namespace banggame {
    
    struct effect_bang {
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags = {}, const effect_context &ctx = {}) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target) const;
        void on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags = {}) const;
    };

    DEFINE_EFFECT(bang, effect_bang)

    struct effect_bangcard {
        game_string get_error(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx = {}) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx = {}) const;
        void on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx = {}) const;
    };

    DEFINE_EFFECT(bangcard, effect_bangcard)

    struct effect_play_as_bang {
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
    };

    DEFINE_EFFECT(play_as_bang, effect_play_as_bang)

    struct effect_play_as_bangcard {
        game_string get_error(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
    };

    DEFINE_EFFECT(play_as_bangcard, effect_play_as_bangcard)

    struct effect_banglimit {
        game_string get_error(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;
    };

    DEFINE_EFFECT(banglimit, effect_banglimit)

    struct modifier_bangmod {
        bool valid_with_equip(card_ptr origin_card, player_ptr origin, card_ptr target_card) const {
            return false;
        }
        bool valid_with_modifier(card_ptr origin_card, player_ptr origin, card_ptr target_card) const;
        bool valid_with_card(card_ptr origin_card, player_ptr origin, card_ptr target_card) const;
    };

    DEFINE_MODIFIER(bangmod, modifier_bangmod)

    struct interface_missable : interface_escapable {
        virtual bool can_miss(card_ptr c) const {
            return can_escape(c);
        }

        virtual void on_miss(card_ptr c, effect_flags missed_flags = {}) = 0;
    };

    struct request_bang : request_auto_resolvable, interface_missable, std::enable_shared_from_this<request_bang> {
        using request_auto_resolvable::request_auto_resolvable;

        int bang_strength = 1;
        int bang_damage = 1;
        bool unavoidable = false;

        void on_update() override;

        bool can_miss(card_ptr c) const override;

        void on_miss(card_ptr c, effect_flags missed_flags = {}) override;
        void on_resolve() override;

        game_string status_text(player_ptr owner) const override;
    };

    using shared_request_bang = std::shared_ptr<request_bang>;
    
    namespace event_type {
        struct count_bangs_played {
            const_player_ptr origin;
            nullable_ref<int> num_bangs_played;
            bool real_count;
        };

        struct apply_bang_modifier {
            player_ptr origin;
            shared_request_bang req;
        };
        
        struct check_bang_target {
            using result_type = game_string;
            card_ptr origin_card;
            player_ptr origin;
            player_ptr target;
            effect_flags flags;
        };
        
        struct on_missed {
            card_ptr missed_card;
            effect_flags flags;
            shared_request_bang req;
        };
    }

    class respondable_with_bang {
    public:
        virtual void respond_with_bang() = 0;
    };

    struct effect_bangresponse {
        bool can_play(card_ptr origin_card, player_ptr origin) const;
        void on_play(card_ptr origin_card, player_ptr origin) const;
    };
    
    DEFINE_EFFECT(bangresponse, effect_bangresponse)

    namespace contexts {
        struct disable_banglimit {};

        struct disable_bang_checks {};

        struct increase_bang_damage {};
    }

}

#endif
