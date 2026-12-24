#ifndef __GAME_INTERFACE_H__
#define __GAME_INTERFACE_H__

// Boundary between the host (net/) and the game module (game/, effects/, cards/ ...).
// Everything that crosses it must be defined here: no exceptions, no host types, no game types.

#include "game_interface_types.h"

namespace banggame {

    using game_command_function = game_result (*)(game_interface *game, int user_id, string_span args);

    // What the game can ask of the lobby that owns it
    struct lobby_interface {
        virtual ~lobby_interface() = default;

        virtual std::string_view get_lobby_name() const = 0;
        virtual int get_game_id() const = 0;

        virtual std::string get_username(int user_id) const = 0;
        virtual std::span<const int> get_user_ids() const = 0;

        virtual void add_game_command(std::string_view name, std::string_view description, bool cheat, game_command_function function) = 0;

        virtual void send_server_message(int user_id, std::string message, std::vector<std::string> args = {}, bool translated = false) = 0;
        virtual void send_game_update(int user_id, std::string update) = 0;

        virtual void finish_game() = 0;
    };

    struct game_options_interface {
        virtual ~game_options_interface() = default;

        virtual std::string to_string() const = 0;
        virtual void reset() = 0;
        virtual game_result set_option(std::string_view key, std::string_view value) = 0;
        virtual std::string serialize() const = 0;

        // the only options the host needs to know about
        virtual int max_players() const = 0;
        virtual bool add_bots() const = 0;
        virtual bool allow_bot_rejoin() const = 0;
    };

    struct game_interface {
        virtual ~game_interface() = default;

        virtual game_result start_game(std::span<int> user_ids) = 0;
        virtual game_result tick() = 0;
        virtual game_result handle_game_action(int user_id, std::string_view action) = 0;
        virtual game_result rejoin_user(int old_user_id, int new_user_id) = 0;
    };

    struct game_module_config {
        db_handle db;
    };

    struct game_module_api {

        void (*init_game_module)(const game_module_config &config);

        options_ptr (*deserialize_options)(std::string_view value);

        std::unique_ptr<game_interface> (*create_game)(lobby_interface &lobby, const game_options_interface &options);

        // cards of a deck already serialized as JSON, empty string if the deck does not exist
        std::string (*get_card_deck_json)(std::string_view deck);

        int (*get_next_game_id)();

        // game report serialized as JSON, empty string if the game does not exist
        std::string (*get_game_report_json)(int game_id);

    };
    
    inline constexpr uint32_t game_module_api_version = 5;

    using game_module_api_ptr = const game_module_api *;

}

#endif
