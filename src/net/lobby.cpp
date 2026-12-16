#include "lobby.h"
#include "bot_info.h"
#include "manager.h"
#include "messages.h"
#include "game_stats_db.h"

#include "utils/range_utils.h"
#include "utils/random_element.h"

namespace banggame {

    void game_session::set_username(std::string new_username) {
        static constexpr size_t max_username_size = 50;

        if (new_username.size() > max_username_size) {
            username = new_username.substr(0, max_username_size);
        } else {
            username = std::move(new_username);
        }
    }

    void game_session::set_propic(image_pixels new_propic) {
        propic.reset(std::move(new_propic).scale_to(bot_info.propic_size));
    }

    server_messages::lobby_user_update game_user::make_user_update() const {
        return {
            .user_id = user_id,
            .username = session->username,
            .propic = session->propic,
            .flags = flags,
            .lifetime = (!is_disconnected() && session->client.expired())
                ? std::chrono::duration_cast<std::chrono::milliseconds>(session->lifetime)
                : 0ms
        };
    }

    server_messages::lobby_user_update lobby_bot::make_user_update() const {
        return {
            .user_id = user_id,
            .username = std::format("BOT {}", username),
            .propic = propic
        };
    }

    void game_lobby::update_current_handle() {
        auto handle = game_loader::get_game_module_handle();
        if (handle != current_handle) {
            json::json_document doc;
            std::string str = options->serialize();
            doc.Parse(str.data(), str.size());

            options = handle->api().deserialize_options(doc);
            current_handle = std::move(handle);
        }
    }

    const game_user &game_lobby::find_user(int user_id) const {
        return users[user_id - 1];
    }

    game_user &game_lobby::find_user(int user_id) {
        return users[user_id - 1];
    }

    game_user &game_lobby::find_user(session_ptr session) {
        auto it = users_by_session.find(session);
        if (it != users_by_session.end()) {
            return find_user(it->second);
        }
        throw lobby_error("CANNOT_FIND_USER");
    }

    game_user &game_lobby::find_user(std::string_view name_or_id) {
        auto range = connected_users();

        int user_id;
        if (auto [end, ec] = std::from_chars(name_or_id.data(), name_or_id.data() + name_or_id.size(), user_id); ec == std::errc{}) {
            if (user_id >= 1 && user_id <= users.size()) {
                game_user &user = find_user(user_id);
                if (!user.is_disconnected()) {
                    return user;
                }
            }
        }

        if (game_user *user = get_single_element(range
            | rv::filter([&](const game_user &user) {
                return string_equal_icase(user.session->username, name_or_id);
            })
            | rv::addressof))
        {
            return *user;
        }
        
        throw lobby_error("CANNOT_FIND_USER");
    }
    
    std::pair<game_user &, bool> game_lobby::add_user(session_ptr session) {
        session->lobby = this;
        if (auto it = users_by_session.find(session); it != users_by_session.end()) {
            game_user &user = find_user(it->second);
            if (user.is_disconnected()) {
                user.flags.remove(game_user_flag::disconnected);
                connected_user_ids.push_back(user.user_id);
                return {user, true};
            }
            return {user, false};
        } else {
            int user_id = users.size() + 1;
            game_user &user = users.emplace_back(user_id, session);
            users_by_session.emplace(session, user_id);
            connected_user_ids.push_back(user_id);
            return {user, true};
        }
    }

    template<rn::forward_range R, typename Proj, typename Rng>
    decltype(auto) random_least_used(R &&values, const std::vector<lobby_bot> &bots, Proj proj, Rng &rng) {
        auto use_count = [&](const auto &value) {
            return rn::count(bots, value, proj);
        };
        auto min_count = rn::min(values | rv::transform(use_count));

        return random_element(values | rv::filter([&](const auto &value) {
            return use_count(value) == min_count;
        }), rng);
    }

    int game_lobby::add_bot() {
        int bot_id = (bots.empty() ? 0 : bots.back().user_id) - 1;

        std::string_view bot_name = random_least_used(bot_info.names, bots, &lobby_bot::username, m_mgr->session_rng);

        image_pixels_hash bot_propic = random_least_used(bot_info.propics
            | rv::transform([](image_pixels_hash image) { return image; }),
            bots, &lobby_bot::propic, m_mgr->session_rng);

        auto &bot = bots.emplace_back(bot_id, bot_name, bot_propic);
        broadcast_message(bot.make_user_update());
        return bot_id;
    }

    std::string game_lobby::crop_lobby_name(const std::string &name) {
        static constexpr size_t max_lobby_name_size = 50;

        if (name.size() > max_lobby_name_size) {
            return name.substr(0, max_lobby_name_size);
        } else {
            return name;
        }
    }

    server_messages::lobby_update game_lobby::make_lobby_update(session_ptr owner) const {
        return {
            .lobby_id = lobby_id,
            .name = name,
            .num_players = int(rn::count_if(connected_users(), std::not_fn(&game_user::is_spectator))),
            .num_bots = int(bots.size()),
            .num_spectators = int(rn::count_if(connected_users(), &game_user::is_spectator)),
            .security = get_security(owner),
            .state = state
        };
    }

    lobby_security game_lobby::get_security(session_ptr owner) const {
        if (password.empty()) {
            return lobby_security::open;
        } else if (owner != nullptr && rn::contains(users, owner, &game_user::session)) {
            return lobby_security::unlocked;
        } else {
            return lobby_security::locked;
        }
    }
    
    void game_lobby::broadcast_message(const server_message &msg) {
        std::string message = serialize_message(msg);
        for (const game_user &user : connected_users()) {
            m_mgr->m_outgoing_messages.emplace_back(user.session->client, message);
        }
    }
    
    bool game_lobby::add_user_flag(game_user &user, game_user_flag flag) {
        if (!user.flags.check(flag)) {
            user.flags.add(flag);
            broadcast_message(user.make_user_update());
            return true;
        }
        return false;
    }

    bool game_lobby::remove_user_flag(game_user &user, game_user_flag flag) {
        if (user.flags.check(flag)) {
            user.flags.remove(flag);
            broadcast_message(user.make_user_update());
            return true;
        }
        return false;
    }

    void game_lobby::add_chat_message(server_messages::lobby_chat message, game_user *is_read_for) {
        server_messages::lobby_chat with_is_read = message;
        with_is_read.flags.add(lobby_chat_flag::is_read);
        for (const game_user &user : connected_users()) {
            if (&user == is_read_for) {
                m_mgr->send_message(user.session->client, with_is_read);
            } else {
                m_mgr->send_message(user.session->client, message);
            }
        }
        chat_messages.emplace_back(std::move(with_is_read));
    }

    void game_lobby::send_chat_message(int user_id, server_messages::lobby_chat message) {
        m_mgr->send_message(find_user(user_id).session->client, std::move(message));
    }

    std::string game_lobby::get_username(int user_id) const {
        if (user_id < 0) {
            if (auto bot_it = rn::find(bots, user_id, &lobby_bot::user_id); bot_it != bots.end()) {
                return bot_it->make_user_update().username;
            } else {
                return {};
            }
        } else {
            return find_user(user_id).session->username;
        }
    }

    void game_lobby::check_result(const game_result &result) {
        if (!result) {
            const game_failure &failure = result.error();
            switch (failure.type) {
            case game_failure::kind::invalid_message:
                throw json::deserialize_error(failure.message);
            case game_failure::kind::lobby_error:
                throw lobby_error(failure.message);
            default:
                add_chat_message({ 0,
                    failure.type == game_failure::kind::game_error ? "GAME_ERROR" : "UNKNOWN_ERROR",
                    { chat_format_arg::string{ failure.message }}, lobby_chat_flag::translated
                });
                if (state == lobby_state::playing) {
                    state = lobby_state::finished;
                    m_mgr->broadcast_lobby_update(*this);
                }
            }
        }
    }

    void game_lobby::add_game_command(std::string_view name, std::string_view description, bool cheat, game_command_function function) {
        command_permission_bitset permissions{ command_permissions::lobby_in_game, command_permissions::game_command };
        if (cheat) permissions.add(command_permissions::game_cheat);

        m_commands.push_back({ name, description, permissions,
            [function, this](int user_id, string_span args) {
                check_result(function(m_game.get(), user_id, args));
            }
        });
    }

    void game_lobby::send_translated_chat(int user_id, std::string_view message, string_span args) {
        send_chat_message(user_id, {
            0, std::string(message),
            args
                | rv::transform([](const std::string &arg) { return chat_format_arg::string{ arg }; })
                | rn::to<server_messages::chat_format_args>(),
            lobby_chat_flag::translated
        });
    }

    void game_lobby::send_game_update(int user_id, std::string update) {
        m_mgr->send_message(find_user(user_id).session->client, server_messages::game_update{ std::move(update) });
    }

    void game_lobby::finish_game() {
        state = lobby_state::finished;
        m_mgr->broadcast_lobby_update(*this);
    }

    void game_lobby::save_game_report(const game_report &report) const {
        game_stats::save_game(report);
    }

}