#include <charconv>
#include <csignal>
#include <thread>
#include <print>

#include <cxxopts.hpp>

#include "manager.h"
#include "tracking.h"
#include "game_stats_db.h"
#include "server_options.h"
#include "game_loader.h"

std::stop_source g_stop;

void handle_stop(int signal = 0) {
    if (g_stop.stop_possible()) {
        g_stop.request_stop();
    }
}

void handle_reload(int signal = 0) {
    game_loader::reload_game_module_handle();
}

int main(int argc, char **argv) {
    cxxopts::Options options(argv[0], "Bang! Server");

    uint16_t port = banggame::default_server_port;
    bool reuse_addr = false;

    std::string logging_level;

    std::string tracking_file;
    std::string games_lib_path;
    std::string games_db_file;

    bool display_help = false;

#ifndef LIBUS_NO_SSL
    bool enable_tls = false;
    std::string certificate_file;
    std::string private_key_file;
#endif

    banggame::server_options serv_options;

    options.add_options()
        ("port",        "",                 cxxopts::value(port))
        ("cheats",      "Enable Cheats",    cxxopts::value(serv_options.enable_cheats))
        ("P,no-ping",   "Disable Pings",    cxxopts::value(serv_options.disable_pings))
        ("bot-info-path", "Bot Info Path", cxxopts::value(serv_options.bot_info_path))
        ("l,logging",   "Logging Level",    cxxopts::value(logging_level))
        ("r,reuse-addr","Reuse Address",    cxxopts::value(reuse_addr))
        ("t,tracking-db","Tracking Database File", cxxopts::value(tracking_file))
        ("game-libs-path", "Game Library Path", cxxopts::value(games_lib_path))
        ("games-db",    "Games Database File", cxxopts::value(games_db_file))
#ifndef LIBUS_NO_SSL
        ("s,secure",    "Enable TLS",       cxxopts::value(enable_tls))
        ("cert",        "Certificate File", cxxopts::value(certificate_file))
        ("key",         "Private Key File", cxxopts::value(private_key_file))
#endif
        ("h,help",      "Print Help",       cxxopts::value(display_help))
    ;

    options.positional_help("Port Number");
    options.parse_positional({"port"});

    try {
        auto results = options.parse(argc, argv);

        if (!logging_level.empty()) {
            if (auto level = enums::from_string<logging::level>(logging_level)) {
                logging::set_logging_level(*level);
            } else {
                throw std::runtime_error(std::format("Invalid logging level: {}", logging_level));
            }
        }

        if (display_help) {
            std::print("{}", options.help());
            return 0;
        }
    } catch (const std::exception &error) {
        std::println(stderr, "Invalid arguments: {}", error.what());
        return 1;
    }

    if (!tracking_file.empty()) {
        tracking::init_tracking(tracking_file);
    }

    if (!games_db_file.empty()) {
        game_stats::init_stats(games_db_file);
    }

    auto path = games_lib_path.empty() ? std::filesystem::path(argv[0]).parent_path() : std::filesystem::path(games_lib_path);

    try {
        game_loader::initialize_game_loader(path);
    } catch (const std::exception &error) {
        std::println(stderr, "Could not initialize game loader: {}", error.what());
        return 1;
    }

    banggame::game_manager server{serv_options};

    try {
        server.init_manager();
    } catch (const std::exception &error) {
        std::println(stderr, "Could not initialize game manager: {}", error.what());
        return 1;
    }

#ifndef LIBUS_NO_SSL
    if (enable_tls) {
        server.init_tls(certificate_file, private_key_file);
    } else {
        server.init();
    }
#else
    server.init();
#endif

    std::jthread main_loop{[&](std::stop_token stop) {
        auto next_tick = std::chrono::steady_clock::now() + banggame::ticks64{0};

        while (!stop.stop_requested()) {
            next_tick += banggame::ticks64{1};
            try {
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
        server.start(port, reuse_addr);
    } catch (const std::exception &error) {
        std::println(stderr, "Could not start server: {}", error.what());
        handle_stop();
    }
    tracking::track_zero();

    return 0;
}