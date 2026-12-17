#ifndef __GAME_BOT_RULE_H__
#define __GAME_BOT_RULE_H__

#include "cards/card_defs.h"
#include "cards/filter_enums.h"

#include "utils/fixed_string.h"
#include "utils/function_ref.h"

namespace banggame {
    struct playable_card_info;
    using card_node = const playable_card_info *;

    using bot_rule = utils::function_ref<bool(card_node)>;

    template<utils::fixed_string Name>
    struct bot_rule_map;

    #define DEFINE_BOT_RULE(name, rule_type, ...) \
        struct rule_type { __VA_OPT__(__VA_ARGS__;) bool operator()(card_node) const;  }; \
        template<> struct bot_rule_map<#name> { using type = rule_type; };

    #define BOT_RULE(name) bot_rule_map<#name>::type

    DEFINE_BOT_RULE(player_cards, rule_player_cards)
    DEFINE_BOT_RULE(equip, rule_equip)
    DEFINE_BOT_RULE(tag_value, rule_tag_value, tag_type tag; std::optional<tag_int> value)
    DEFINE_BOT_RULE(tag_value_not, rule_tag_value_not, tag_type tag; std::optional<tag_int> value)
    DEFINE_BOT_RULE(do_something, rule_do_something)
    
    using bot_condition = utils::function_ref<bool(player_ptr)>;
    
    template<utils::fixed_string Name>
    struct bot_condition_map;

    #define DEFINE_BOT_CONDITION(name, rule_type, ...) \
        struct rule_type { __VA_OPT__(__VA_ARGS__;) bool operator()(player_ptr) const;  }; \
        template<> struct bot_condition_map<#name> { using type = rule_type; };

    #define BOT_CONDITION(name) bot_condition_map<#name>::type

    DEFINE_BOT_CONDITION(drawing_or_dismissable, condition_drawing_or_dismissable)
    DEFINE_BOT_CONDITION(sheriff_first_turn, condition_sheriff_first_turn)
    DEFINE_BOT_CONDITION(response, condition_response)
    DEFINE_BOT_CONDITION(in_play, condition_in_play)

    using bot_rule_list = std::span<const bot_rule>;

    // A player-state condition selects which ordered rule list applies.
    struct bot_conditional_rules {
        bot_condition condition;
        bot_rule_list rules;
    };

    using bot_conditional_rule_list = std::span<const bot_conditional_rules>;

    struct bot_settings_t {
        int max_retries;
        int bypass_retries;
        // Checked in order; bot AI uses the rules from the first matching condition.
        bot_conditional_rule_list rules;
    };

    extern const bot_settings_t bot_settings;
}

#endif