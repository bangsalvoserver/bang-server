#ifndef __GAME_STATS_DB_H__
#define __GAME_STATS_DB_H__

#include "common/game_report.h"

namespace game_stats {

    void init_stats(const std::string &db_file);

    int get_next_game_id();

    void save_game(const banggame::game_report &report);

    std::optional<banggame::game_report> get_game(int game_id);

}

#endif
