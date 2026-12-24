#ifndef __GAME_LOADER_H__
#define __GAME_LOADER_H__

#include "server_config.h"

#include "common/game_interface.h"

#include <filesystem>

namespace game_loader {

    class game_module_handle {
    private:
        void *m_handle = nullptr;
        banggame::game_module_api_ptr m_api;

    public:
        explicit game_module_handle(const std::filesystem::path& path);

        ~game_module_handle();

        game_module_handle(const game_module_handle &) = delete;
        game_module_handle &operator = (const game_module_handle &) = delete;

        const banggame::game_module_api &api() const {
            return *m_api;
        }
    };

    using handle_ptr = std::shared_ptr<const game_module_handle>;

    void initialize_game_loader(std::string_view program_path, const banggame::loader_config &config);

    void reload_game_module_handle();

    handle_ptr get_game_module_handle();

}

#endif