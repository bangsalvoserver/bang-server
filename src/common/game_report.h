#ifndef __GAME_REPORT_H__
#define __GAME_REPORT_H__

#include "utils/json_serial.h"

namespace banggame {
    
    struct game_report {
        int game_id = 0;
        std::string lobby_name;
        int64_t started_at = 0;
        int64_t ended_at = 0;
        int num_players = 0;
        int num_rounds = 0;
        json::raw_string options;
        std::vector<json::raw_string> players;
    };
}

#endif