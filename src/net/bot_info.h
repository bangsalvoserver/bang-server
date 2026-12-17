#ifndef __BOT_INFO_H__
#define __BOT_INFO_H__

#include "messages.h"

#include "utils/fixed_string.h"

#include "image_registry.h"

#include <filesystem>

namespace banggame {

    static constexpr uint32_t default_propic_size = 512;

    struct bot_info_t {
        uint32_t propic_size = default_propic_size;
        std::vector<std::string> names;
        std::vector<image_pixels> propics;
    };

    void initialize_bot_info(const std::filesystem::path &path);

    std::shared_ptr<const bot_info_t> get_bot_info();

}

#endif
