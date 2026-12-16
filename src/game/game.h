#ifndef __GAME_H__
#define __GAME_H__

#include <map>

#include "game_table.h"
#include "game_stats.h"

#include "common/game_interface.h"

namespace banggame {

    struct game : game_interface, game_table {
        // `options` is referenced, not copied: it must outlive the game
        game(lobby_interface &lobby, const game_options &options)
            : game_table(options)
            , m_lobby{lobby} {}

        lobby_interface &m_lobby;
        game_tracking m_tracking;

        game_report get_game_report() const override {
            return m_tracking.get_game_report(this, m_lobby);
        }

        void tick() override {
            try {
                game_table::tick();
            } catch (const game_error &e) {
                m_lobby.invalidate_game("GAME_ERROR", e.what());
            } catch (const std::exception &e) {
                m_lobby.invalidate_game("UNKNOWN_ERROR", e.what());
            }
        }
        
        void get_pending_updates(std::span<const int> user_ids, consumer_callback<int, update_content> callback) override;
        void get_spectator_join_updates(consumer_callback<update_content> callback) override;
        void get_rejoin_updates(int user_id, consumer_callback<update_content> callback) override;

        bool contains_user(int user_id) const override;

        game_result<> handle_game_action(int user_id, const json::json &action) override;

        game_result<> rejoin_user(int old_user_id, int new_user_id) override;
        void start_game(std::span<int> user_ids) override;

        bool is_game_over() const override {
            return game_table::is_game_over();
        }

        void get_game_commands(bool enable_cheats, consumer_callback<game_command_info> callback) const override;

        ticks get_total_update_time() const override;
        void send_request_update() override;
        void send_request_status_clear() override {
            clear_request_status();
        }
        request_state send_request_status_ready() override;
        request_state request_bot_play(player_ptr origin, bool instant) override;
    };

}

#endif
