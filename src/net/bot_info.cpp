#include "bot_info.h"

#include <mutex>

#include "common/logging.h"

namespace banggame {

    static std::filesystem::path g_bot_info_path;
    static std::filesystem::file_time_type g_bot_info_time{};

    static std::shared_ptr<const bot_info_t> g_bot_info;
    static std::mutex g_bot_info_lock;

    static byte_vector read_file(const std::filesystem::path& path) {
#ifdef _WIN32
        FILE* file = _wfopen(path.c_str(), L"rb");
#else
        FILE* file = std::fopen(path.c_str(), "rb");
#endif

        if (!file)
            throw std::runtime_error("Cannot open file: " + path.string());

        byte_vector data;
        std::uint8_t buffer[4096];

        while (true) {
            const std::size_t n = std::fread(buffer, 1, sizeof(buffer), file);

            data.insert(data.end(), buffer, buffer + n);

            if (n < sizeof(buffer)) {
                if (std::ferror(file)) {
                    std::fclose(file);
                    throw std::runtime_error("Error reading file: " + path.string());
                }
                break;
            }
        }

        std::fclose(file);
        return data;
    }

    static void load_bot_info() {
        struct raw_bot_info {
            struct default_missing_fields{};

            uint32_t propic_size = default_propic_size;
            std::vector<std::string> names;
            std::vector<std::string> propics;
        };

        const auto time = std::filesystem::last_write_time(g_bot_info_path);
        if (g_bot_info && time <= g_bot_info_time) {
            return;
        }

        logging::status("Reading bot info {} ...", g_bot_info_path.string());
        
        auto content = read_file(g_bot_info_path);
        auto data = json::parse_string<raw_bot_info>({ reinterpret_cast<const char *>(content.data()), content.size() });

        g_bot_info = std::make_shared<bot_info_t>(
            std::move(data.propic_size),
            std::move(data.names),
            data.propics
                | rv::transform([](const std::string &filename) {
                    auto propic_path = g_bot_info_path.parent_path() / filename;
                    return image_from_png_data(read_file(propic_path));
                })
                | rn::to<std::vector>()
        );

        g_bot_info_time = time;
    }

    void initialize_bot_info(const std::filesystem::path &path) {
        g_bot_info_path = path;
        load_bot_info();
    }

    std::shared_ptr<const bot_info_t> get_bot_info() {
        std::scoped_lock guard{g_bot_info_lock};
        try {
            load_bot_info();
        } catch (const std::exception &error) {
            logging::error("Could not reload bot info, keeping the previous one: {}", error.what());
        }
        return g_bot_info;
    }

}