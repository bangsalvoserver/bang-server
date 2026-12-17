#ifndef __GAME_INTERFACE_TYPES_H__
#define __GAME_INTERFACE_TYPES_H__

#include "utils/json_serial.h"
#include "utils/function_ref.h"

#include <expected>

namespace banggame {
    
    struct game_interface;
    struct game_options_interface;
    struct lobby_interface;

    using options_ptr = std::unique_ptr<game_options_interface>;

    using string_span = std::span<const std::string>;
    
    struct game_failure {
        enum class kind { lobby_error, invalid_message };

        kind type;
        std::string message;
    };

    template<typename T = void>
    using game_result = std::expected<T, game_failure>;

    inline std::unexpected<game_failure> lobby_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::lobby_error, std::move(message) } };
    }

    inline std::unexpected<game_failure> invalid_message_failure(std::string message) {
        return std::unexpected{ game_failure{ game_failure::kind::invalid_message, std::move(message) } };
    }
}

#endif