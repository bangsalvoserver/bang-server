#include <csignal>
#include <thread>
#include <print>

#include <cxxopts.hpp>

#include "manager.h"
#include "tracking.h"
#include "game_stats_db.h"
#include "server_config.h"
#include "game_loader.h"

#include "utils/fileio.h"
#include "utils/parse_string.h"

#include "common/tickrate.h"

std::stop_source g_stop;

void handle_stop(int signal = 0) {
    if (g_stop.stop_possible()) {
        g_stop.request_stop();
    }
}

void handle_reload(int signal = 0) {
    game_loader::reload_game_module_handle();
}

static banggame::server_config read_server_config(const std::string &filename) {
    auto content = utils::read_file(filename);
    return json::parse_string<banggame::server_config>({ reinterpret_cast<const char *>(content.data()), content.size() });
}

int main(int argc, char **argv) {
    cxxopts::Options options(argv[0], "Bang! Server");

    bool display_help = false;

    std::string config_filename;
    uint32_t config_reload_interval = 0;

    options.add_options()
        ("h,help", "Print Help", cxxopts::value(display_help))
        ("c,config", "Config Filename", cxxopts::value(config_filename))
        ("i,interval", "Config Reload Interval", cxxopts::value(config_reload_interval))
    ;

    try {
        auto results = options.parse(argc, argv);

        if (display_help) {
            std::print("{}", options.help());
            return 0;
        }
    } catch (const std::exception &error) {
        std::println(stderr, "Invalid arguments: {}", error.what());
        return 1;
    }
    
    banggame::server_config config{};
    std::filesystem::file_time_type config_last_modified;

    if (!config_filename.empty()) {
        try {
            config = read_server_config(config_filename);
            config_last_modified = std::filesystem::last_write_time(config_filename);
        } catch (const std::exception &error) {
            std::println(stderr, "Could not read server options: {}", error.what());
            return 1;
        }
    }

    logging::set_logging_level(config.logging_level);

    if (!config.tracking_file.empty()) {
        tracking::init_tracking(config.tracking_file);
    }

    if (!config.games_db_file.empty()) {
        game_stats::init_stats(config.games_db_file);
    }

    auto path = config.games_lib_path.empty()
        ? std::filesystem::path(argv[0]).parent_path()
        : std::filesystem::path(config.games_lib_path);

    try {
        game_loader::initialize_game_loader(path);
    } catch (const std::exception &error) {
        std::println(stderr, "Could not initialize game loader: {}", error.what());
        return 1;
    }

    banggame::game_manager server;

    try {
        server.reload_configuration(config.manager, config_filename);
    } catch (const std::exception &error) {
        std::println(stderr, "Could not initialize game manager: {}", error.what());
        return 1;
    }

#ifndef LIBUS_NO_SSL
    if (config.net.enable_tls) {
        server.init_tls(config.net.certificate_file, config.net.private_key_file);
    } else {
        server.init();
    }
#else
    server.init();
#endif

    auto reload_server_config = [&, timer=banggame::ticks{0}]() mutable {
        if (!config_filename.empty() && config_reload_interval != 0
            && ++timer >= std::chrono::seconds(config_reload_interval)
        ) {
            timer = banggame::ticks{0};
            try {
                const auto time = std::filesystem::last_write_time(config_filename);
                if (time != config_last_modified) {
                    logging::info("Server configuration is updated, reloading ...");
                    config = read_server_config(config_filename);
                    logging::set_logging_level(config.logging_level);
                    server.reload_configuration(config.manager, config_filename);
                    config_last_modified = time;
                }
            } catch (const std::exception &e) {
                logging::error("Error reloading server configuration: {}", e.what());
            }
        }
    };

    std::jthread main_loop{[&](std::stop_token stop) {
        auto next_tick = std::chrono::steady_clock::now() + banggame::ticks64{0};

        while (!stop.stop_requested()) {
            next_tick += banggame::ticks64{1};
            try {
                reload_server_config();
                server.tick();
            } catch (const std::exception &error) {
                logging::error("Unhandled exception: {}", error.what());
            }
            std::this_thread::sleep_until(next_tick);
        }

        server.stop();
    }};

    g_stop = main_loop.get_stop_source();

    std::signal(SIGTERM, handle_stop);
    std::signal(SIGINT, handle_stop);
#ifndef _WIN32
    std::signal(SIGUSR1, handle_reload);
#endif
    
    tracking::track_zero();
    try {
        server.start(config.net.port, config.net.reuse_addr);
    } catch (const std::exception &error) {
        std::println(stderr, "Could not start server: {}", error.what());
        handle_stop();
    }
    tracking::track_zero();

    return 0;
}