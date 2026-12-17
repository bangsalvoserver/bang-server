#ifndef __GAME_LOADER_H__
#define __GAME_LOADER_H__

#include "common/game_interface.h"

#include <filesystem>

namespace game_loader {

    class game_module_handle {
    private:
        void *m_handle = nullptr;

        banggame::game_module_api m_api;

    public:
        explicit game_module_handle(const std::filesystem::path& path);

        game_module_handle(const game_module_handle &) = delete;
        game_module_handle(game_module_handle &&other) noexcept
            : m_handle{std::exchange(other.m_handle, nullptr)}
            , m_api{other.m_api} {}

        game_module_handle &operator = (const game_module_handle &) = delete;
        game_module_handle &operator = (game_module_handle &&other) noexcept {
            std::swap(m_handle, other.m_handle);
            std::swap(m_api, other.m_api);
            return *this;
        }

        ~game_module_handle();

        const banggame::game_module_api& api() const {
            return m_api;
        }
    };

    void initialize_game_loader(const std::filesystem::path& path);

    void reload_game_module_handle();

    std::shared_ptr<game_module_handle> get_game_module_handle();

}

#endif