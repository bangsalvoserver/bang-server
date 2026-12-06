#ifndef __CARD_DEFS_H__
#define __CARD_DEFS_H__

#include "game_string.h"
#include "effect_context.h"

#include "utils/enum_bitset.h"
#include "utils/enum_map.h"

namespace banggame {

    enum class card_suit {
        none,
        hearts,
        diamonds,
        clubs,
        spades,
    };

    enum class card_rank {
        none,
        rank_2,
        rank_3,
        rank_4,
        rank_5,
        rank_6,
        rank_7,
        rank_8,
        rank_9,
        rank_10,
        rank_J,
        rank_Q,
        rank_K,
        rank_A,
    };

    struct card_sign {
        card_suit suit;
        card_rank rank;

        bool is_hearts() const      { return suit == card_suit::hearts; }
        bool is_diamonds() const    { return suit == card_suit::diamonds; }
        bool is_red() const         { return is_hearts() || is_diamonds(); }
        bool is_clubs() const       { return suit == card_suit::clubs; }
        bool is_spades() const      { return suit == card_suit::spades; }
        bool is_black() const       { return is_clubs() || is_spades(); }

        bool is_two_to_nine() const {
            return enums::is_between(rank, card_rank::rank_2, card_rank::rank_9);
        }

        bool is_ten_to_ace() const {
            return enums::is_between(rank, card_rank::rank_10, card_rank::rank_A);
        }

        bool is_jack_to_ace() const {
            return enums::is_between(rank, card_rank::rank_J, card_rank::rank_A);
        }

        explicit operator bool () const {
            return suit != card_suit::none && rank != card_rank::none;
        }
    };

    enum class card_color_type {
        none,
        brown,
        blue,
        green,
        black,
        orange,
        train,
        purple,
    };

    enum class card_token_type {
        fame1,
        fame2,
        fame3,
        fame4,
        fame5,
        fame6,
        fame7,
        fame8,
        cube,
        gold,
        pardner1,
        pardner2,
        pardner3,
        pardner4,
        pardner5,
        pardner6,
    };

    using token_map = enums::enum_map<card_token_type, uint8_t>;

    enum class player_role {
        unknown,
        sheriff,
        deputy,
        outlaw,
        renegade,
        deputy_3p,
        outlaw_3p,
        renegade_3p,
        shadow_deputy,
        shadow_outlaw
    };
    
    class play_card_target {
    private:
        std::any m_value;
    
    public:
        template<typename T>
        play_card_target(T &&value) : m_value{std::forward<T>(value)} {}
    
        template<typename T>
        const T &get() const {
            return std::any_cast<const T &>(m_value);
        }
    };

    using target_list = std::vector<play_card_target>;
    
    template<typename T>
    struct scored_target {
        T target;
        int score = 0;

        scored_target() = default;
        scored_target(T target, int score = 0): target{std::move(target)}, score{score} {}
        scored_target(std::pair<T, int> pair): target{std::move(pair.first)}, score{pair.second} {}
    };

    struct effect_holder {
        const effect_vtable *type;
        [[=json::ignore]] const void *effect_value;
        const targeting_vtable *target;
        [[=json::ignore]] const void *target_value;

        explicit operator bool () const {
            return type != nullptr;
        }

        bool can_play(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;

        std::generator<play_card_target> possible_targets(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;
        scored_target<play_card_target> random_target(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;

        game_string get_error(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, card_ptr target, const effect_context &ctx) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, int target, const effect_context &ctx) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, const play_card_target &target, const effect_context &ctx) const;
        
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, effect_flags flags, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, card_ptr target, effect_flags flags, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, int target, effect_flags flags, const effect_context &ctx) const;
        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, const play_card_target &target, const effect_context &ctx) const;

        int evaluate(card_ptr origin_card, player_ptr origin, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, card_ptr target, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, int target, const effect_context &ctx) const;

        void add_context(card_ptr origin_card, player_ptr origin, effect_context &ctx) const;
        void add_context(card_ptr origin_card, player_ptr origin, player_ptr target, effect_context &ctx) const;
        void add_context(card_ptr origin_card, player_ptr origin, card_ptr target, effect_context &ctx) const;
        void add_context(card_ptr origin_card, player_ptr origin, int target, effect_context &ctx) const;
        void add_context(card_ptr origin_card, player_ptr origin, const play_card_target &target, effect_context &ctx) const;

        void on_play(card_ptr origin_card, player_ptr origin, effect_flags flags, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, player_ptr target, effect_flags flags, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, card_ptr target, effect_flags flags, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, int target, effect_flags flags, const effect_context &ctx) const;
        void on_play(card_ptr origin_card, player_ptr origin, const play_card_target &target, const effect_context &ctx) const;
    };

    struct equip_holder {
        const equip_vtable *type;
        [[=json::ignore]] const void *effect_value;

        explicit operator bool () const {
            return type != nullptr;
        }

        prompt_string on_prompt(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        int evaluate(card_ptr origin_card, player_ptr origin, player_ptr target, const effect_context &ctx) const;
        void on_enable(card_ptr target_card, player_ptr target) const;
        void on_disable(card_ptr target_card, player_ptr target) const;
        void on_enter(card_ptr target_card, player_ptr target) const;
        void on_exit(card_ptr target_card, player_ptr target) const;
    };

    struct modifier_holder {
        const modifier_vtable *type;
        [[=json::ignore]] const void *effect_value;

        explicit operator bool () const {
            return type != nullptr;
        }

        void add_context(card_ptr origin_card, player_ptr origin, effect_context &ctx) const;
        game_string get_error(card_ptr origin_card, player_ptr origin, card_ptr target_card, const effect_context &ctx) const;
    };

    using effect_list = std::span<const effect_holder>;
    using equip_list = std::span<const equip_holder>;
    using tag_int = int8_t;
    using tag_map = utils::static_map_view<tag_type, tag_int>;

    enum class effect_list_type {
        effects,
        responses,
        equip_effects
    };

    enum class card_deck_type {
        none,
        main_deck,
        character,
        role,
        goldrush,
        highnoon,
        fistfulofcards,
        wildwestshow,
        station,
        locomotive,
        train,
        legends,
        feats
    };

    enum class pocket_type {
        none,
        player_hand,
        player_table,
        player_character,
        main_deck,
        discard_pile,
        selection,
        shop_deck,
        shop_selection,
        hidden_deck,
        scenario_deck,
        scenario_card,
        wws_scenario_deck,
        wws_scenario_card,
        button_row,
        stations,
        train_deck,
        train,
        feats_deck,
        feats_discard,
        feats
    };

    namespace contexts {
        struct equip_target {
            player_ptr value;
        };

        struct modifier_card {
            card_ptr value;
        };
        
        struct playing_card {
            card_ptr value;
        };

        struct auto_discarded {
            card_ptr value;
        };

        struct repeat_card {
            struct serialize_context{};
            card_ptr value;
        };

        struct forced_play {
            struct serialize_context{};
            card_ptr value;
        };

        struct selected_player {
            player_ptr value;
        };

        struct selected_card {
            card_ptr value;
        };

        struct selected_cube {
            card_ptr value;
        };
    }

}

#endif
