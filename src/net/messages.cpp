#include "messages.h"

namespace json {

    template<typename Context>
    struct deserializer<banggame::loaded_options, Context> {
        static banggame::loaded_options read(const json &value, const Context &) {
            auto handle = game_loader::get_game_module_handle();
            return { handle, handle->api().deserialize_options(value) };
        }
    };

}

namespace banggame {
    
    std::string serialize_message(const server_message &message) {
        return json::to_string(message);
    }

    client_message deserialize_message(std::string_view value) {
        return json::parse_string<client_message>(value);
    }

}