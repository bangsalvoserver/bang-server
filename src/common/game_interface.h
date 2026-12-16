#ifndef __GAME_INTERFACE_H__
#define __GAME_INTERFACE_H__

// Boundary between the host (net/) and the game module (game/, effects/, cards/ ...).
// Everything that crosses it must be defined here: no exceptions, no host types, no game types.

#include "game_interface_types.h"
#include "game_report.h"

namespace banggame {

    using update_content = json::raw_string;

    template<typename ... Ts>
    using consumer_callback = utils::function_ref<void(Ts...)>;

    // What the game can ask of the lobby that owns it
    struct lobby_interface {
        virtual ~lobby_interface() = default;

        // chat message to a single user. `message` is a translation key
        virtual void send_translated_chat(int user_id, std::string_view message, std::span<const std::string> args = {}) = 0;

        // the game hit an unrecoverable error: the lobby ends the match and notifies the users
        virtual void invalidate_game(std::string_view error_type, std::string_view reason) = 0;

        // name shown for a user or bot of this lobby (used for the game report)
        virtual std::string get_username(int user_id) = 0;
    };

    struct game_options_interface {
        virtual ~game_options_interface() = default;

        virtual std::string to_string() const = 0;
        virtual void reset() = 0;
        virtual game_result<> set_option(std::string_view key, std::string_view value) = 0;
        virtual std::string serialize() const = 0;

        // the only options the host needs to know about
        virtual int max_players() const = 0;
        virtual bool add_bots() const = 0;
        virtual bool allow_bot_rejoin() const = 0;
    };

    struct game_command_info {
        std::string_view name;
        std::string_view description;
        game_result<> (*function)(game_interface *game, int user_id, string_span args);
    };

    struct game_interface {
        virtual ~game_interface() = default;

        virtual void tick() = 0;
        virtual void get_pending_updates(std::span<const int> user_ids, consumer_callback<int, update_content> callback) = 0;
        virtual void get_spectator_join_updates(consumer_callback<update_content> callback) = 0;
        virtual void get_rejoin_updates(int user_id, consumer_callback<update_content> callback) = 0;
        virtual bool contains_user(int user_id) const = 0;
        virtual game_result<> handle_game_action(int user_id, const json::json &action) = 0;
        virtual game_result<> rejoin_user(int old_user_id, int new_user_id) = 0;
        virtual void start_game(std::span<int> user_ids) = 0;
        virtual bool is_game_over() const = 0;
        virtual void get_game_commands(bool enable_cheats, consumer_callback<game_command_info> callback) const = 0;

        virtual game_report get_game_report() const = 0;
    };

    // Entry points of the game module (implemented in game/game_module.cpp).
    // When the game becomes a shared library these are the symbols the host looks up.

    options_ptr deserialize_options(const json::json &value);

    std::unique_ptr<game_interface> create_game(lobby_interface &lobby, const game_options_interface &options);

    // cards of a deck already serialized as JSON, empty string if the deck does not exist
    std::string get_card_deck_json(std::string_view deck);

}

namespace json {

    template<typename Context>
    struct deserializer<banggame::options_ptr, Context> {
        static banggame::options_ptr read(const json &value, const Context &) {
            return banggame::deserialize_options(value);
        }
    };

}

#endif
