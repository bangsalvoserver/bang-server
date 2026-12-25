#ifndef __GAME_STATS_DB_H__
#define __GAME_STATS_DB_H__

#include "game_stats.h"

namespace game_stats {

    void init_stats_db(banggame::db_handle db);

    int save_game(const banggame::game_report &report);

    std::optional<banggame::game_report> get_game(int game_id);

}

#endif
