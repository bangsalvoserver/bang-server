#include "bot_suggestion.h"
#include "game_table.h"

#include "cards/game_enums.h"
#include "cards/filter_enums.h"

#include "effects/ghost_cards/ruleset.h"
#include "effects/frontier/ruleset.h"

namespace banggame::bot_suggestion {

    // Karma v2: numeric suspicion score stored in player::m_bot_karma.
    //   > 0 -> probably law (sheriff/deputy), < 0 -> probably outlaw.
    // It lives outside player_flags, so it is never broadcast to clients.
    static constexpr int karma_max = 6;
    static constexpr int karma_threshold = 2;

    static void add_karma(player_ptr p, int delta) {
        p->m_bot_karma = std::clamp(p->m_bot_karma + delta, -karma_max, karma_max);
    }

    enum class player_karma {
        positive,
        negative,
        neutral
    };

    static player_karma get_player_karma(const_player_ptr p) {
        if (p->m_bot_karma >= karma_threshold) return player_karma::positive;
        if (p->m_bot_karma <= -karma_threshold) return player_karma::negative;
        return player_karma::neutral;
    }

    static int hostile_delta_known(player_role role) {
        switch (role) {
        case player_role::sheriff:
        case player_role::deputy:
        case player_role::shadow_deputy:
            return -3;
        case player_role::outlaw:
        case player_role::shadow_outlaw:
            return 3;
        case player_role::renegade:
            return 1;
        default:
            return 0;
        }
    }

    static int helpful_delta_known(player_role role) {
        switch (role) {
        case player_role::sheriff:
        case player_role::deputy:
        case player_role::shadow_deputy:
            return 2;
        case player_role::outlaw:
        case player_role::shadow_outlaw:
            return -2;
        default:
            return 0;
        }
    }

    // attacking someone who looks like law makes you look like an outlaw and vice versa;
    // attacking an unknown player is only weak evidence of being law
    static int hostile_delta_hidden(int target_karma) {
        int c = std::clamp(target_karma, -2, 2);
        return c == 0 ? 1 : -c;
    }

    // helping a neutral player is no evidence at all
    static int helpful_delta_hidden(int target_karma) {
        return std::clamp(target_karma, -1, 1);
    }

    static void log_karma_event(player_ptr origin, player_ptr target, bool hostile, int applied) {
        target->m_bot_karma_log.push_back({ origin, hostile, applied });
    }

    static bool is_role_known(const_player_ptr origin, const_player_ptr target) {
        if (!target->check_player_flags(player_flag::role_revealed)) {
            player_role first_role = player_role::unknown;
            for (player_ptr p : origin->m_game->m_players) {
                if (p != origin && !p->check_player_flags(player_flag::role_revealed)) {
                    player_role role = p->m_role;
                    if (first_role == player_role::unknown) {
                        first_role = role;
                    } else if (first_role != role) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    void signal_hostile_action(player_ptr origin, player_ptr target, effect_flags flags) {
        if (origin == target || origin->check_player_flags(player_flag::role_revealed)) return;

        if (flags.check(effect_flag::target_players)) return;

        int delta;
        if (target->check_player_flags(player_flag::role_revealed)) {
            delta = hostile_delta_known(target->m_role);
        } else {
            delta = hostile_delta_hidden(target->m_bot_karma);
            log_karma_event(origin, target, true, delta);
        }
        add_karma(origin, delta);
    }

    void signal_helpful_action(player_ptr origin, player_ptr target, effect_flags flags) {
        if (origin == target || origin->check_player_flags(player_flag::role_revealed)) return;

        if (flags.check(effect_flag::target_players)) return;

        int delta;
        if (target->check_player_flags(player_flag::role_revealed)) {
            delta = helpful_delta_known(target->m_role);
        } else {
            delta = helpful_delta_hidden(target->m_bot_karma);
            log_karma_event(origin, target, false, delta);
        }
        add_karma(origin, delta);
    }

    void on_role_revealed(player_ptr revealed) {
        // redo the estimate of every action that involved this player while hidden,
        // now that the real role is known
        for (const bot_karma_event &e : revealed->m_bot_karma_log) {
            if (e.origin->check_player_flags(player_flag::role_revealed)) continue;
            int new_delta = e.hostile ? hostile_delta_known(revealed->m_role) : helpful_delta_known(revealed->m_role);
            add_karma(e.origin, new_delta - e.applied);
        }
        revealed->m_bot_karma_log.clear();
    }

    void signal_remove_card(player_ptr origin, const_card_ptr target_card, effect_flags flags) {
        if (player_ptr owner = target_card->owner) {
            if (auto value = target_card->get_tag_value(tag_type::penalty); value && target_card->pocket == pocket_type::player_table) {
                if (*value >= 0) signal_helpful_action(origin, owner, flags);
            } else {
                signal_hostile_action(origin, owner, flags);
            }
        }
    }

    player_alignment get_alignment_by_role(const_player_ptr origin, const_player_ptr target) {
        if (origin == target) return player_alignment::friendly;
        if (origin->m_game->check_flags(game_flag::free_for_all)) return player_alignment::enemy;

        switch (origin->m_role) {
        case player_role::outlaw:
        case player_role::shadow_outlaw:
            switch (target->m_role) {
            case player_role::sheriff:
            case player_role::deputy:
            case player_role::shadow_deputy:
                return player_alignment::enemy;
            case player_role::outlaw:
            case player_role::shadow_outlaw:
                return player_alignment::friendly;
            case player_role::renegade:
                return player_alignment::maybe_enemy;
            default:
                return player_alignment::neutral;
            }
        case player_role::sheriff:
        case player_role::deputy:
        case player_role::shadow_deputy:
            switch (target->m_role) {
            case player_role::outlaw:
            case player_role::shadow_outlaw:
            case player_role::renegade:
                return player_alignment::enemy;
            case player_role::sheriff:
            case player_role::deputy:
            case player_role::shadow_deputy:
                return player_alignment::friendly;
            default:
                return player_alignment::maybe_enemy;
            }
        case player_role::renegade: {
            int num_law = 0;
            int num_bandit = 0;

            for (player_ptr p : origin->m_game->m_players) {
                if (p != origin && p->in_game()) {
                    if (p->is_sheriff_or_deputy()) ++num_law;
                    if (p->is_outlaw_or_renegade()) ++num_bandit;
                }
            }

            if (num_bandit > num_law) {
                switch (target->m_role) {
                case player_role::outlaw:
                case player_role::shadow_outlaw:
                case player_role::renegade:
                    return player_alignment::enemy;
                case player_role::sheriff:
                case player_role::deputy:
                case player_role::shadow_deputy:
                    return player_alignment::neutral;
                default:
                    return player_alignment::maybe_enemy;
                }
            } else if (num_law > 1) {
                if (target->is_deputy()) {
                    return player_alignment::enemy;
                } else {
                    return player_alignment::neutral;
                }
            } else if (target->is_sheriff() && num_bandit > 0) {
                return player_alignment::maybe_enemy;
            }
            return player_alignment::enemy;
        }
        case player_role::outlaw_3p:
            if (origin->m_game->num_alive(true) <= 2 || target->m_role == player_role::deputy_3p) {
                return player_alignment::enemy;
            } else {
                return player_alignment::maybe_enemy;
            }
        case player_role::deputy_3p:
            if (origin->m_game->num_alive(true) <= 2 || target->m_role == player_role::renegade_3p) {
                return player_alignment::enemy;
            } else {
                return player_alignment::maybe_enemy;
            }
        case player_role::renegade_3p:
            if (origin->m_game->num_alive(true) <= 2 || target->m_role == player_role::outlaw_3p) {
                return player_alignment::enemy;
            } else {
                return player_alignment::maybe_enemy;
            }
        default:
            return player_alignment::neutral;
        }
    }

    player_alignment get_alignment(const_player_ptr origin, const_player_ptr target) {
        if (origin == target) return player_alignment::friendly;
        if (origin->m_game->check_flags(game_flag::free_for_all)) return player_alignment::enemy;

        if (is_role_known(origin, target)) {
            return get_alignment_by_role(origin, target);
        }

        switch (origin->m_role) {
        case player_role::outlaw:
        case player_role::shadow_outlaw:
            switch (get_player_karma(target)) {
                case player_karma::positive: return player_alignment::enemy;
                case player_karma::negative: return player_alignment::friendly;
                case player_karma::neutral: return player_alignment::neutral;
            }
        case player_role::sheriff:
        case player_role::deputy:
        case player_role::shadow_deputy:
            switch (get_player_karma(target)) {
            case player_karma::positive:
                return player_alignment::friendly;
            case player_karma::negative:
                if (!origin->is_sheriff() || rn::any_of(origin->m_game->m_players, [](player_ptr p) { return p->in_game() && p->is_outlaw(); })) {
                    return player_alignment::enemy;
                }
                return player_alignment::maybe_enemy;
            case player_karma::neutral:
            default:
                return player_alignment::maybe_enemy;
            }
        case player_role::renegade: {
            int num_law = 0;
            int num_bandit = 0;

            for (player_ptr p : origin->m_game->m_players) {
                if (p != origin && p->in_game()) {
                    if (p->is_sheriff_or_deputy()) ++num_law;
                    if (p->is_outlaw_or_renegade()) ++num_bandit;
                }
            }

            if (num_bandit > num_law) {
                switch (get_player_karma(target)) {
                    case player_karma::negative: return player_alignment::enemy;
                    case player_karma::positive: return player_alignment::neutral;
                    case player_karma::neutral: return player_alignment::maybe_enemy;
                }
            } else if (num_law > 1) {
                switch (get_player_karma(target)) {
                    case player_karma::negative: return player_alignment::neutral;
                    case player_karma::positive: return player_alignment::enemy;
                    case player_karma::neutral: return player_alignment::maybe_enemy;
                }
            }
            return player_alignment::enemy;
        }
        default:
            return get_alignment_by_role(origin, target);
        }
    }

    int evaluate_attack(const_player_ptr origin, const_player_ptr target, int damage) {
        bool lethal = target->m_hp <= damage;

        switch (get_alignment(origin, target)) {
        case player_alignment::enemy:
            if (target->is_sheriff() && target->m_hp <= 2) {
                return 10;
            }
            return lethal ? 8 : 6;
        case player_alignment::maybe_enemy:
            if (lethal) {
                if (target->is_sheriff()) {
                    return -50;
                }
                return origin->is_sheriff() ? -10 : 7;
            } else {
                if (target->is_sheriff() && target->m_hp <= 3) {
                    return -5;
                }
                return 5;
            }
        case player_alignment::friendly:
            if (lethal) {
                if (target->is_sheriff()) {
                    return -50;
                }
                return origin->is_sheriff() ? -20 : -10;
            } else {
                return -3;
            }
        case player_alignment::neutral:
        default:
            if (lethal) {
                if (target->is_sheriff()) {
                    return -50;
                }
                return -1;
            }
            return -2;
        }
    }

    int evaluate_soft_attack(const_player_ptr origin, const_player_ptr target) {
        switch (get_alignment(origin, target)) {
        case player_alignment::enemy:
        case player_alignment::maybe_enemy:
            return 4;
        case player_alignment::friendly:
            return -5;
        case player_alignment::neutral:
        default:
            return -1;
        }
    }

    int evaluate_help(const_player_ptr origin, const_player_ptr target) {
        switch (get_alignment(origin, target)) {
        case player_alignment::enemy:
        case player_alignment::maybe_enemy:
            return -5;
        case player_alignment::friendly:
            return 4;
        case player_alignment::neutral:
        default:
            return -2;
        }
    }

    int evaluate_target_card(const_player_ptr origin, const_card_ptr target_card) {
        player_ptr target = target_card->owner;

        if (target_card->pocket == pocket_type::player_table && target_card->is_purple()) {
            if (player_ptr tracked_player = get_tracked_player(target_card)) {
                return target_card->has_tag(tag_type::pardner_penalty)
                    ? evaluate_help(origin, tracked_player)
                    : evaluate_soft_attack(origin, tracked_player);
            }
        }

        switch (get_alignment(origin, target)) {
        case player_alignment::enemy:
        case player_alignment::maybe_enemy:
            if (target_card->pocket == pocket_type::player_table) {
                if (target->is_ghost() && is_ghost_card(target_card)) {
                    return 20;
                } else if (auto value = target_card->get_tag_value(tag_type::penalty)) {
                    return *value >= 0 ? -5 : 0;
                } else if (auto value = target_card->get_tag_value(tag_type::strong)) {
                    return 8 + *value;
                }
            }
            return 5;
        case player_alignment::friendly:
            if (target_card->pocket == pocket_type::player_table) {
                if (target->is_ghost() && is_ghost_card(target_card)) {
                    return -20;
                } else if (auto value = target_card->get_tag_value(tag_type::penalty)) {
                    if (*value >= 0) {
                        return 6;
                    } else if (origin != target) {
                        return 0;
                    }
                } else if (auto value = target_card->get_tag_value(tag_type::strong)) {
                    return -7 - *value;
                }
            }
            return -6;
        case player_alignment::neutral:
        default:
            return -1;
        }
    }

    int evaluate_target_hand_card(const_player_ptr origin, const_card_ptr target_card) {
        player_ptr target = target_card->owner;

        switch (get_alignment(origin, target)) {
        case player_alignment::enemy:
        case player_alignment::maybe_enemy:
            if (origin->m_game->num_alive() <= 2 && target_card->has_tag(tag_type::beer)) {
                return -2;
            }
            if (auto value = target_card->get_tag_value(tag_type::strong)) {
                return 8 + *value;
            }
            if (auto value = target_card->get_tag_value(tag_type::missedlike)) {
                return 5 + *value;
            }
            if (auto value = target_card->get_tag_value(tag_type::healing)) {
                return 3 + *value;
            }
            return 2;
        case player_alignment::friendly:
            return -6;
        case player_alignment::neutral:
        default:
            return -1;
        }
    }

    int evaluate_draw_card(const_player_ptr origin, const_card_ptr target_card) {
        if (!origin->is_ghost()) {
            if (origin->m_game->num_alive() <= 2 && target_card->has_tag(tag_type::beer)) {
                return -2;
            }

            if (origin->m_hp < origin->m_max_hp) {
                if (auto value = target_card->get_tag_value(tag_type::healing)) {
                    return 3 + *value;
                }
                
                if (auto value = target_card->get_tag_value(tag_type::missedlike)) {
                    return 2 + *value;
                }
            }
        }

        if (auto value = target_card->get_tag_value(tag_type::strong)) {
            return 4 + *value;
        }

        if (target_card->has_tag(tag_type::jail)) {
            return 1;
        }

        return 0;
    }

    int evaluate_discard_card(const_player_ptr origin, const_card_ptr target_card) {
        if (!origin->is_ghost()) {
            if (origin->m_game->num_alive() <= 2 && target_card->has_tag(tag_type::beer)) {
                return 4;
            }

            if (origin->m_hp < origin->m_max_hp) {
                if (auto value = target_card->get_tag_value(tag_type::healing)) {
                    return -2 - *value;
                }
            }

            if (origin->m_hp <= 2) {
                if (auto value = target_card->get_tag_value(tag_type::missedlike)) {
                    return -5 - *value;
                }
            }
        }

        if (target_card->has_tag(tag_type::undiscardable)) {
            return 6;
        }
        
        if (auto value = target_card->get_tag_value(tag_type::strong)) {
            return -2 - *value;
        }

        if (target_card->pocket == pocket_type::player_table && target_card->has_tag(tag_type::penalty)) {
            return 5;
        }

        return 0;
    }
}
