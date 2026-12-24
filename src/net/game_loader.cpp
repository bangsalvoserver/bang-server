#include "game_loader.h"

#ifdef _WIN32
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <system_error>
#else
    #include <dlfcn.h>
#endif

#include <atomic>
#include <format>
#include <optional>

#include "common/logging.h"

#include "utils/sqlite3_wrapper.h"

namespace game_loader {

#ifdef _WIN32
    static constexpr std::wstring_view module_prefix = L"libbanggame";
    static constexpr std::wstring_view module_suffix = L".dll";

    static void *open_library(const std::filesystem::path &path) {
        return LoadLibraryW(path.c_str());
    }
    static void *find_symbol(void *handle, const char *name) {
        return reinterpret_cast<void *>(GetProcAddress(static_cast<HMODULE>(handle), name));
    }
    static void close_library(void *handle) {
        FreeLibrary(static_cast<HMODULE>(handle));
    }
    static std::string last_error() {
        return std::system_category().message(GetLastError());
    }
#else
    static constexpr std::string_view module_prefix = "libbanggame";
    static constexpr std::string_view module_suffix = ".so";

    static void *open_library(const std::filesystem::path &path) {
        return dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    }
    static void *find_symbol(void *handle, const char *name) {
        return dlsym(handle, name);
    }
    static void close_library(void *handle) {
        dlclose(handle);
    }
    static std::string last_error() {
        return dlerror();
    }
#endif

    game_module_handle::game_module_handle(const std::filesystem::path &path) {
        m_handle = open_library(path);

        if (!m_handle) {
            throw std::runtime_error(last_error());
        }

        auto fail = [&](std::string message) {
            close_library(m_handle);
            m_handle = nullptr;
            throw std::runtime_error(std::move(message));
        };

        using get_module_version_fun = uint32_t (*)();
        auto get_version = reinterpret_cast<get_module_version_fun>(find_symbol(m_handle, "get_game_module_api_version"));

        if (!get_version) {
            fail("Missing module version entry point");
        }

        if (uint32_t version = get_version(); version != banggame::game_module_api_version) {
            fail(std::format("Incompatible module API version: module has {}, server expects {}", version, banggame::game_module_api_version));
        }

        using get_module_api_fun = banggame::game_module_api_ptr (*)();
        auto get_api = reinterpret_cast<get_module_api_fun>(find_symbol(m_handle, "get_game_module_api"));

        if (!get_api) {
            fail("Missing module entry point");
        }

        m_api = get_api();
    }

    game_module_handle::~game_module_handle() {
        if (m_handle) {
            close_library(m_handle);
        }
    }

    static std::filesystem::path g_path;
    static sql::sqlite3_connection g_games_db_connection;

    static std::atomic<handle_ptr> g_handle;
    static std::atomic<bool> g_reload;

    static std::filesystem::path find_latest_game_module() {
        std::optional<std::filesystem::path> latest;
        std::filesystem::file_time_type latest_time{};

        for (const auto& entry : std::filesystem::directory_iterator(g_path)) {
            if (!entry.is_regular_file())
                continue;

            auto filename = entry.path().filename();

            if (!filename.native().starts_with(module_prefix) || !filename.native().ends_with(module_suffix))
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

    static handle_ptr initialize_handle() {
        std::filesystem::path path = find_latest_game_module();
        logging::status("Loading game library {} ...", path.string());
        
        auto handle = std::make_shared<game_module_handle>(path);
        handle->api().init_game_module({
            .db = g_games_db_connection.db
        });
        g_handle.store(handle, std::memory_order::release);
        return handle;
    }

    void initialize_game_loader(std::string_view program_path, const banggame::loader_config &config) {
        if (config.games_lib_path.empty()) {
            g_path = std::filesystem::path(program_path).parent_path();
        } else {
            g_path = config.games_lib_path;
        }

        if (!config.games_db_file.empty()) {
            g_games_db_connection.init(config.games_db_file);
        }
        initialize_handle();
    }

    void reload_game_module_handle() {
        g_reload.store(true, std::memory_order::relaxed);
    }
    
    handle_ptr get_game_module_handle() {
        if (g_reload.exchange(false, std::memory_order::relaxed)) {
            try {
                return initialize_handle();
            } catch (const std::exception &error) {
                logging::error("Could not reload game module, keeping the previous one: {}", error.what());
            }
        }
        return g_handle.load(std::memory_order::acquire);
    }
}