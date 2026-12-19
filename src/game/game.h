#ifndef __GAME_H__
#define __GAME_H__

#include "game_table.h"
#include "game_stats.h"

#include "common/game_interface.h"

namespace banggame {

    template <typename Function>
    inline game_result catch_game_errors(Function &&fun) {
        try {
            return std::invoke(std::forward<Function>(fun));
        } catch (const json::deserialize_error &e) {
            return invalid_message_failure(e.what());
        } catch (const game_error &e) {
            return game_error_failure(e.what());
        } catch (const std::exception &e) {
            return unknown_error_failure(e.what());
        } catch (...) {
            return unknown_error_failure("");
        }
    }

    struct game : game_interface, game_table {
        // `options` is referenced, not copied: it must outlive the game
        game(lobby_interface &lobby, const game_options &options)
            : game_table(options)
            , m_lobby{lobby} {}

        lobby_interface &m_lobby;
        game_tracking m_tracking;

        game_result tick() override;
        
        void send_spectator_join_updates(int user_id);
        void send_rejoin_updates(int user_id);
        
        bool contains_user(int user_id) const override;
        
        game_result handle_game_action(int user_id, const json::json &action) override;
        
        game_result rejoin_user(int old_user_id, int new_user_id) override;

        game_result start_game(std::span<int> user_ids) override;

        void do_start_game(std::span<int> user_ids);
        
        void register_game_commands();
        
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
