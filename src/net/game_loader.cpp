#include "game_loader.h"

#include <dlfcn.h>

#include <atomic>
#include <mutex>
#include <optional>

#include "common/logging.h"

namespace game_loader {

    game_module_handle::game_module_handle(const std::filesystem::path& path) {
        m_handle = dlopen(
            path.c_str(),
            RTLD_NOW | RTLD_LOCAL
        );

        if (!m_handle) {
            throw std::runtime_error(dlerror());
        }

        using get_module_api_fun = banggame::game_module_api (*)();
        auto get_api = reinterpret_cast<get_module_api_fun>(dlsym(m_handle, "get_game_module_api"));

        if (!get_api) {
            dlclose(m_handle);
            m_handle = nullptr;
            throw std::runtime_error("Missing module entry point");
        }

        m_api = get_api();
    }

    game_module_handle::~game_module_handle() {
        if (m_handle) {
            dlclose(m_handle);
        }
    }

    static std::filesystem::path g_path;
    static std::shared_ptr<game_module_handle> g_handle;
    static std::mutex g_handle_lock;
    static std::atomic_bool g_reload;

    static std::filesystem::path find_latest_game_module() {
        std::optional<std::filesystem::path> latest;
        std::filesystem::file_time_type latest_time{};

        for (const auto& entry : std::filesystem::directory_iterator(g_path)) {
            if (!entry.is_regular_file())
                continue;

            const auto filename = entry.path().filename().string();

            if (!filename.starts_with("libbanggame") || !filename.ends_with(".so"))
                continue;

            const auto time = entry.last_write_time();

            if (!latest || time > latest_time) {
                latest = entry.path();
                latest_time = time;
            }
        }

        if (!latest) {
            throw std::runtime_error("Could not find latest game module");
        }

        return *latest;
    }

    static void initialize_handle() {
        std::filesystem::path path = find_latest_game_module();
        logging::status("Loading game library {} ...", path.string());
        g_handle = std::make_shared<game_module_handle>(path);
    }

    void initialize_game_loader(const std::filesystem::path& path) {
        g_path = path;
        initialize_handle();
    }

    void reload_game_module_handle() {
        g_reload.store(true);
    }
    
    std::shared_ptr<game_module_handle> get_game_module_handle() {
        std::scoped_lock guard{g_handle_lock};

        if (g_reload.exchange(false)) {
            try {
                initialize_handle();
            } catch (const std::exception &error) {
                logging::error("Could not reload game module, keeping the previous one: {}", error.what());
            }
        }
        return g_handle;
    }
}