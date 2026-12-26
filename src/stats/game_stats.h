#ifndef __GAME_STATS_H__
#define __GAME_STATS_H__

#include <unordered_map>
#include <string>
#include <vector>
#include <cstdint>

#include "cards/card_defs.h"

namespace banggame {

    struct player_tracking {
        struct default_missing_fields{};

        int bangs_played = 0;
        int ability_uses = 0;
        int dynamite_explosions = 0;
        int prison_turns_skipped = 0;
        int duels_lost = 0;
        int kills = 0;
        int cards_drawn = 0;
        int damage_dealt = 0;
        int hp_recovered = 0;
        int draw_checks_total = 0;
        int draw_checks_lucky = 0;
        int bonus_draws_used = 0;
        int volcanic_bangs_played = 0;
    };

    struct player_game_report {
        struct default_missing_fields{};
        
        int user_id = 0;
        std::string username;
        bool is_bot = false;
        std::string character;
        player_role role = player_role::unknown;
        bool survived = false;
        bool won = false;
        int elimination_order = 0;
        int died_on_round = 0;
        json::raw_string stats;
    };
    
    struct game_report {
        int game_id = 0;
        std::string lobby_name;
        int64_t started_at = 0;
        int64_t ended_at = 0;
        int num_players = 0;
        int num_rounds = 0;
        json::raw_string options;
        std::vector<player_game_report> players;
    };

    class game_tracking {
    private:
        std::unordered_map<player_ptr, player_tracking> m_stats;
        std::unordered_map<player_ptr, int> m_turn_bang_count;
        std::unordered_map<player_ptr, int> m_elimination_order;
        std::unordered_map<player_ptr, int> m_died_on_round;
        int m_next_elimination_order = 1;
        int m_rounds = 0;
        int64_t m_started_at = 0;
    
    public:
        void init_tracking(game_ptr game);
        game_report get_game_report(const_game_ptr game, const lobby_interface &lobby) const;
    };

}

#endif
