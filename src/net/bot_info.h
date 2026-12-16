#ifndef __BOT_INFO_H__
#define __BOT_INFO_H__

#include "messages.h"

#include "utils/fixed_string.h"

#include "image_registry.h"

namespace banggame {

    struct bot_info_t {
        uint32_t propic_size;
        std::span<const std::string_view> names;
        std::span<const image_registry::registered_image> propics;
    };

    extern const bot_info_t bot_info;

}

#endif
