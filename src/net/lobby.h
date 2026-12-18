#ifndef __LOBBY_H__
#define __LOBBY_H__

#include "messages.h"
#include "image_registry.h"

#include "common/game_interface.h"
#include "common/tickrate.h"

#include "utils/misc.h"

#include <map>

namespace banggame {

class game_manager;
struct game_lobby;

using client_handle = std::weak_ptr<void>;

struct lobby_error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct critical_error : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// the game reports errors as values, the host turns them back into the exceptions its message dispatcher handles
[[noreturn]] inline void throw_failure(const game_failure &failure) {
    switch (failure.type) {
    case game_failure::kind::invalid_message:
        throw json::deserialize_error(failure.message);
    case game_failure::kind::lobby_error:
    default:
        throw lobby_error(failure.message);
    }
}

inline void check_result(const game_result<> &result) {
    if (!result) {
        throw_failure(result.error());
    }
}

using chat_command_function = std::move_only_function<void(int user_id, string_span args) const>;

class chat_command {
private:
    std::string m_name;
    std::string m_description;
    chat_command_function m_fun;

public:
    static constexpr char start_char = '/';

    struct raw_args_t {};
    static constexpr raw_args_t raw_args{};

    template<typename Function>
    chat_command(std::string_view name, std::string_view description, Function &&fun)
        : m_name(name)
        , m_description(description)
        , m_fun{[fun=std::move(fun)](int user_id, string_span args) {
            [&]<size_t ... I>(std::index_sequence<I ...>) {
                std::invoke(fun, user_id, (I < args.size() ? args[I] : std::string{}) ...);
            }(std::make_index_sequence<argument_number_v<std::remove_cvref_t<Function>> - 1>());
        }} {}

    // the function receives the arguments as they are, without padding or truncation
    chat_command(std::string_view name, std::string_view description, raw_args_t, chat_command_function &&fun)
        : m_name(name)
        , m_description(description)
        , m_fun{std::move(fun)} {}

    std::string_view name() const {
        return m_name;
    }

    std::string_view description() const {
        return m_description;
    }

    void operator()(int user_id, string_span args) const {
        m_fun(user_id, args);
    }
};

struct game_session {
    std::string username;
    image_registry::registered_image propic;
    
    game_lobby *lobby = nullptr;

    client_handle client;
    ticks lifetime{0};

    void set_username(std::string new_username);
    void set_propic(image_pixels new_propic, uint32_t propic_size);
};

using session_ptr = std::shared_ptr<game_session>;
using session_weak_ptr = std::weak_ptr<game_session>;

enum class command_permissions {
    lobby_owner,
    lobby_waiting,
    lobby_playing,
    lobby_finished,
    lobby_in_game,
};

using command_permission_bitset = enums::bitset<command_permissions>;

struct lobby_command : chat_command {
    command_permission_bitset permissions;

    lobby_command(chat_command &&command, command_permission_bitset permissions)
        : chat_command{std::move(command)}
        , permissions{permissions} {}
};

namespace connection_state {
    struct not_validated {
        ticks timeout = ticks{0};
    };
    
    struct connected {
        connected(session_ptr session): session{session} {}

        session_ptr session;
        ticks ping_timer = ticks{0};
        ticks inactivity_timer = ticks{0};
    };

    struct invalid {};
}

using connection = std::variant<
    connection_state::not_validated,
    connection_state::connected,
    connection_state::invalid
>;

struct game_user {
    game_user(int user_id, session_ptr session)
        : user_id{user_id}, session{session} {}
    
    int user_id;
    session_ptr session;
    game_user_flags flags;

    bool is_disconnected() const {
        return flags.check(game_user_flag::disconnected);
    }

    bool is_lobby_owner() const {
        return flags.check(game_user_flag::lobby_owner);
    }

    bool is_spectator() const {
        return flags.check(game_user_flag::spectator);
    }

    bool is_muted() const {
        return flags.check(game_user_flag::muted);
    }

    server_messages::lobby_user_update make_user_update() const;
};

struct lobby_bot {
    int user_id;
    std::string username;
    image_registry::registered_image propic;

    server_messages::lobby_user_update make_user_update() const;
};

struct game_lobby : lobby_interface {
    game_lobby(game_manager *mgr, id_type lobby_id, const std::string &name, loaded_options options)
        : m_mgr{mgr}
        , lobby_id{lobby_id}
        , name{crop_lobby_name(name)}
        , current_handle{std::move(options.handle)}
        , options{std::move(options.options)} {}

    game_manager *m_mgr;

    id_type lobby_id = 0;
    int game_id = 0;

    std::string name;
    std::shared_ptr<game_loader::game_module_handle> current_handle;
    options_ptr options;

    std::string password;

    std::map<session_weak_ptr, int, std::owner_less<>> users_by_session;

    std::vector<game_user> users;
    std::vector<lobby_bot> bots;
    std::vector<server_messages::lobby_chat> chat_messages;

    std::vector<int> connected_user_ids;
    
    lobby_state state;
    ticks lifetime{0};

    std::unique_ptr<banggame::game_interface> m_game;

    std::vector<lobby_command> m_commands;

    void update_current_handle();

    auto connected_users(this auto &&self) {
        return std::forward_like<decltype(self)>(self.users) | rv::remove_if(&game_user::is_disconnected);
    }

    game_user &find_user(int user_id);
    game_user &find_user(session_ptr session);
    game_user &find_user(std::string_view name_or_id);

    std::pair<game_user &, bool> add_user(session_ptr session);
    int add_bot();

    static std::string crop_lobby_name(const std::string &name);

    server_messages::lobby_update make_lobby_update(session_ptr owner) const;

    lobby_security get_security(session_ptr owner) const;

    void add_command(chat_command command, command_permission_bitset permissions = {}) {
        m_commands.emplace_back(std::move(command), permissions);
    }

    void broadcast_message(const server_message &msg);

    bool add_user_flag(game_user &user, game_user_flag flag);
    bool remove_user_flag(game_user &user, game_user_flag flag);

    void add_chat_message(server_messages::lobby_chat message, game_user *is_read_for = nullptr);
    void send_chat_message(int user_id, server_messages::lobby_chat message);

    // lobby_interface
    void send_translated_chat(int user_id, std::string_view message, string_span args) override;
    void invalidate_game(std::string_view error_type, std::string_view reason) override;
    std::string get_username(int user_id) override;
};

using user_map = std::unordered_map<id_type, session_ptr>;
using client_map = std::map<client_handle, connection, std::owner_less<>>;
using lobby_map = std::map<id_type, game_lobby>;

}

#endif