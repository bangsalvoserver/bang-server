#ifndef __MANAGER_H__
#define __MANAGER_H__

#include "lobby.h"
#include "wsserver.h"
#include "server_config.h"

#include "common/logging.h"

#include <random>

namespace banggame {

class game_manager: public net::wsserver {
public:
    game_manager();

    void reload_configuration(manager_config config, const std::string &config_filename);

    void stop();
    void tick();
    void kick_client(client_handle client, std::string message, int code = kick_opcode);

protected:
    void on_connect(client_handle client) override;
    void on_disconnect(client_handle client) override;
    void on_message(client_handle client, std::string_view message) override;

private:
    void send_message(client_handle client, const server_message &msg);
    void broadcast_lobby_update(const game_lobby &lobby);

    void invalidate_connection(client_handle client);
    void kick_user_from_lobby(session_ptr session);
    void handle_join_lobby(session_ptr session, game_lobby &lobby);

private:
    void handle_message(client_messages::connect &&msg, client_handle client, connection &con);
    void handle_message(client_messages::pong &&msg, client_handle client, connection &con);
    void handle_message(client_messages::user_set_name &&msg, session_ptr session);
    void handle_message(client_messages::user_set_propic &&msg, session_ptr session);
    void handle_message(client_messages::lobby_make &&msg, session_ptr session);
    void handle_message(client_messages::lobby_game_options &&msg, session_ptr session);
    void handle_message(client_messages::lobby_join &&msg, session_ptr session);
    void handle_message(client_messages::lobby_leave &&msg, session_ptr session);
    void handle_message(client_messages::lobby_chat &&msg, session_ptr session);
    void handle_message(client_messages::lobby_return &&msg, session_ptr session);
    void handle_message(client_messages::user_spectate &&msg, session_ptr session);
    void handle_message(client_messages::game_start &&msg, session_ptr session);
    void handle_message(client_messages::game_rejoin &&msg, session_ptr session);
    void handle_message(client_messages::game_replace_bot &&msg, session_ptr session);
    void handle_message(client_messages::game_action &&msg, session_ptr session);
    
    void register_chat_commands(game_lobby &lobby);

private:
    std::default_random_engine session_rng;

    manager_config m_config;
    std::vector<image_registry::registered_image> bot_propics;

    user_map m_sessions;
    lobby_map m_lobbies;
    client_map m_connections;

    message_list m_outgoing_messages;

    friend class game_lobby;
};

}

#endif