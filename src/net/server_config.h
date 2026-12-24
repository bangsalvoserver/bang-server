#ifndef __SERVER_CONFIG_H__
#define __SERVER_CONFIG_H__

#include "common/logging.h"

namespace banggame {

    struct loader_config {
        struct default_missing_fields{};

        std::string games_lib_path;
        std::string games_db_file;
    };

    struct manager_config {
        struct default_missing_fields{};
        
        uint32_t propic_size = 512;

        std::vector<std::string> bot_names;
        std::vector<std::string> bot_propics;

        bool disable_pings = false;
        bool enable_cheats = false;
        uint32_t max_session_id_count = 10;
        
        uint32_t lobby_lifetime = 5 * 60;
        uint32_t user_lifetime = 10;

        uint32_t client_accept_timer = 30;
        uint32_t ping_interval = 10;
        uint32_t inactivity_timeout = 2 * 60;
    };

    struct net_options_t {
        struct default_missing_fields{};

        uint16_t port = 47654;
        bool reuse_addr = false;

#ifndef LIBUS_NO_SSL
        bool enable_tls = false;
        std::string certificate_file;
        std::string private_key_file;
#endif
    };
    
    struct server_config {
        struct default_missing_fields{};

        logging::level logging_level = logging::default_level;
    
        std::string tracking_file;

        loader_config loader;
        manager_config manager;
        net_options_t net;
    };
}

#endif