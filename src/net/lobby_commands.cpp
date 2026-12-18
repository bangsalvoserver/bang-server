#include "manager.h"

#include "utils/parse_string.h"

namespace banggame {

    static chat_command_function make_command(auto &&fun) {
        return [fun=std::move(fun)](int user_id, string_span args) {
            [&]<size_t ... I>(std::index_sequence<I ...>) {
                std::invoke(fun, user_id, (I < args.size() ? args[I] : std::string_view{}) ...);
            }(std::make_index_sequence<argument_number_v<std::remove_cvref_t<decltype(fun)>> - 1>());
        };
    }

    void game_lobby::register_chat_commands() {
        m_commands.push_back({"help", "HELP_DESCRIPTION", {},
            make_command([&](int user_id) {
                for (const auto &command : m_commands) {
                    send_chat_message(user_id, { 0,
                        std::string{command.description()},
                        {chat_format_arg::string{std::format("{}{}", chat_command::start_char, command.name())}},
                        lobby_chat_flag::translated
                    });
                }
            })
        });

        m_commands.push_back({"users", "USERS_DESCRIPTION", {},
            make_command([&](int user_id) {
                for (const game_user &user : connected_users()) {
                    if (user.flags.empty()) {
                        send_chat_message(user_id, { 0,
                            std::format("{} : {}", user.user_id, user.session->username)
                        });
                    } else {
                        send_chat_message(user_id, { 0,
                            std::format("{} : {} ({})", user.user_id, user.session->username, user.flags)
                        });
                    }
                }
            })
        });

        m_commands.push_back({ "kick", "KICK_DESCRIPTION", command_permissions::lobby_owner,
            make_command([&](int user_id, std::string_view name_or_id) {
                m_mgr->kick_user_from_lobby(find_user(name_or_id).session);
            })
        });

        m_commands.push_back({ "mute", "MUTE_DESCRIPTION", command_permissions::lobby_owner,
            make_command([&](int user_id, std::string_view name_or_id) {
                add_user_flag(find_user(name_or_id), game_user_flag::muted);
            })
        });
        
        m_commands.push_back({ "unmute", "UNMUTE_DESCRIPTION", command_permissions::lobby_owner,
            make_command([&](int user_id, std::string_view name_or_id) {
                remove_user_flag(find_user(name_or_id), game_user_flag::muted);
            })
        });

        m_commands.push_back({ "appoint", "APPOINT_DESCRIPTION", command_permissions::lobby_owner,
            make_command([&](int user_id, std::string_view name_or_id) {
                if (add_user_flag(find_user(name_or_id), game_user_flag::lobby_owner)) {
                    remove_user_flag(find_user(user_id), game_user_flag::lobby_owner);
                }
            })
        });

        m_commands.push_back({ "options", "GET_OPTIONS_DESCRIPTION", {},
            make_command([&](int user_id) {
                send_chat_message(user_id, { 0, options->to_string() });
            })
        });

        m_commands.push_back({ "set-option", "SET_OPTION_DESCRIPTION", { command_permissions::lobby_owner, command_permissions::lobby_waiting },
            make_command([&](int user_id, std::string_view key, std::string_view value) {
                auto result = options->set_option(key, value);
                if (!result) {
                    throw_failure(result.error());
                }
                broadcast_message(server_messages::lobby_game_options{ options->serialize() });
            })
        });

        m_commands.push_back({ "reset-options", "RESET_OPTIONS_DESCRIPTION", { command_permissions::lobby_owner, command_permissions::lobby_waiting },
            make_command([&](int user_id) {
                options->reset();
                broadcast_message(server_messages::lobby_game_options{ options->serialize() });
            })
        });

        m_commands.push_back({ "game-id", "GAME_ID_DESCRIPTION", command_permissions::lobby_in_game,
            make_command([&](int user_id) {
                send_chat_message(user_id, { 0,
                    "GAME_ID", {chat_format_arg::string{std::format("{}", game_id)}}, lobby_chat_flag::translated
                });
            })
        });

        m_commands.push_back({ "quit", "QUIT_DESCRIPTION", {},
            make_command([&](int user_id) {
                m_mgr->kick_client(find_user(user_id).session->client, "QUIT");
            })
        });
    };

}