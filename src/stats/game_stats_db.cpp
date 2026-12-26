#include "game_stats_db.h"

#include "common/logging.h"

#include "utils/sqlite3_wrapper.h"
#include "utils/enums.h"

#include <format>

namespace game_stats {

    using namespace banggame;

    static sql::sqlite3_view s_connection;

    void init_stats_db(db_handle db) {
        if (!db) return;

        try {
            s_connection.db = static_cast<sqlite3 *>(db);
            s_connection.exec_sql(R"SQL(
                CREATE TABLE IF NOT EXISTS games(
                    game_id INTEGER PRIMARY KEY AUTOINCREMENT,
                    lobby_name TEXT NOT NULL,
                    started_at INTEGER NOT NULL,
                    ended_at INTEGER NOT NULL,
                    num_players INTEGER NOT NULL,
                    num_rounds INTEGER NOT NULL,
                    options TEXT NOT NULL
                );

                CREATE TABLE IF NOT EXISTS game_players(
                    game_id INTEGER NOT NULL,
                    user_id INTEGER NOT NULL,
                    username TEXT NOT NULL,
                    is_bot INTEGER NOT NULL,
                    character TEXT NOT NULL,
                    role TEXT NOT NULL,
                    survived INTEGER NOT NULL,
                    won INTEGER NOT NULL,
                    elimination_order INTEGER NOT NULL,
                    died_on_round INTEGER NOT NULL,
                    stats TEXT NOT NULL
                );

                CREATE INDEX IF NOT EXISTS idx_games_game_id ON games(game_id);
                CREATE INDEX IF NOT EXISTS idx_game_players_game_id ON game_players(game_id);
            )SQL");

        } catch (const sql::sql_error &error) {
            logging::error("SQL error: {}", error.what());
        }
    }

    int save_game(const game_report &report) {
        if (!s_connection) return 0;
        try {
            sql::sqlite3_lock lock{s_connection.db};
            sql::sqlite3_transaction transaction{s_connection};

            {
                auto stmt = s_connection.prepare(
                    "INSERT INTO games (lobby_name, started_at, ended_at, num_players, num_rounds, options) "
                    "VALUES (?1, ?2, ?3, ?4, ?5, ?6)"
                );
                stmt.bind(1, report.lobby_name);
                stmt.bind(2, report.started_at);
                stmt.bind(3, report.ended_at);
                stmt.bind(4, report.num_players);
                stmt.bind(5, report.num_rounds);
                stmt.bind(6, report.options);
                stmt.step();
            }

            int game_id = static_cast<int>(sqlite3_last_insert_rowid(s_connection.db));

            for (const player_game_report &player : report.players) {
                auto stmt = s_connection.prepare(
                    "INSERT INTO game_players (game_id, user_id, username, is_bot, character, role, survived, won, elimination_order, died_on_round, stats) "
                    "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11)"
                );
                stmt.bind(1, game_id);
                stmt.bind(2, player.user_id);
                stmt.bind(3, player.username);
                stmt.bind(4, player.is_bot ? 1 : 0);
                stmt.bind(5, player.character);
                stmt.bind(6, enums::to_string(player.role));
                stmt.bind(7, player.survived ? 1 : 0);
                stmt.bind(8, player.won ? 1 : 0);
                stmt.bind(9, player.elimination_order);
                stmt.bind(10, player.died_on_round);
                stmt.bind(11, player.stats);
                stmt.step();
            }

            transaction.commit();
            
            return game_id;
        } catch (const sql::sql_error &error) {
            logging::error("SQL error: {}", error.what());
            return 0;
        }
    }

    std::optional<game_report> get_game(int game_id) {
        if (!s_connection) return std::nullopt;
        try {
            game_report report;
            {
                auto stmt = s_connection.prepare(
                    "SELECT game_id, lobby_name, started_at, ended_at, num_players, num_rounds, options "
                    "FROM games WHERE game_id = ?1"
                );
                stmt.bind(1, game_id);
                if (!stmt.step()) {
                    return std::nullopt;
                }
                report.game_id = stmt.column_int(0);
                report.lobby_name = stmt.column_text(1);
                report.started_at = stmt.column_int64(2);
                report.ended_at = stmt.column_int64(3);
                report.num_players = stmt.column_int(4);
                report.num_rounds = stmt.column_int(5);
                report.options = stmt.column_text(6);
            }

            auto stmt = s_connection.prepare(
                "SELECT user_id, username, is_bot, character, role, survived, won, elimination_order, died_on_round, stats "
                "FROM game_players WHERE game_id = ?1"
            );
            stmt.bind(1, game_id);
            while (stmt.step()) {
                player_game_report player;
                player.user_id = stmt.column_int(0);
                player.username = stmt.column_text(1);
                player.is_bot = stmt.column_int(2) != 0;
                player.character = stmt.column_text(3);
                player.role = enums::from_string<player_role>(stmt.column_text(4)).value_or(player_role::unknown);
                player.survived = stmt.column_int(5) != 0;
                player.won = stmt.column_int(6) != 0;
                player.elimination_order = stmt.column_int(7);
                player.died_on_round = stmt.column_int(8);
                player.stats = stmt.column_text(9);
                report.players.push_back(std::move(player));
            }

            return report;
        } catch (const sql::sql_error &error) {
            logging::error("SQL error: {}", error.what());
        }
        return std::nullopt;
    }

}
