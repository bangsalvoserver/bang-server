#ifndef __GAME_INTERFACE_TYPES_H__
#define __GAME_INTERFACE_TYPES_H__

#include "utils/json_serial.h"

#include <expected>

namespace banggame {
    
    struct game_interface;
    struct game_options_interface;
    struct lobby_interface;

    using options_ptr = std::unique_ptr<game_options_interface>;

    using string_span = std::span<const std::string>;

    using db_handle = void *;
    
    struct game_failure {
        enum class kind {
            lobby_error,
            invalid_message,
            game_error,
            unknown_error
        };

        kind type;
        std::string message;
    };

    using game_result = std::expected<void, game_failure>;

    inline std::unexpected<game_failure> lobby_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::lobby_error, std::move(message) } };
    }

    inline std::unexpected<game_failure> invalid_message_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::invalid_message, std::move(message) } };
    }

    inline std::unexpected<game_failure> game_error_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::game_error, std::move(message) } };
    }

    inline std::unexpected<game_failure> unknown_error_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::unknown_error, std::move(message) } };
    }
}

#endif