#ifndef __UTILS_FILEIO_H__
#define __UTILS_FILEIO_H__

#include <string>
#include <vector>
#include <filesystem>

namespace utils {
    
    inline std::vector<uint8_t> read_file(const std::filesystem::path &path) {
        struct FileCloser {
            void operator()(FILE* file) const noexcept {
                if (file) std::fclose(file);
            }
        };

#ifdef _WIN32
        FILE* raw_file = _wfopen(path.c_str(), L"rb");
#else
        FILE* raw_file = std::fopen(path.c_str(), "rb");
#endif

        if (!raw_file)
            throw std::runtime_error("Cannot open file: " + path.string());

        auto file = std::unique_ptr<FILE, FileCloser>(raw_file);

        if (std::fseek(file.get(), 0, SEEK_END) != 0)
            throw std::runtime_error("Cannot seek file: " + path.string());

        const long size = std::ftell(file.get());

        if (size < 0)
            throw std::runtime_error("Cannot determine file size: " + path.string());

        if (std::fseek(file.get(), 0, SEEK_SET) != 0)
            throw std::runtime_error("Cannot seek file: " + path.string());

        std::vector<uint8_t> data;
        data.reserve(static_cast<std::size_t>(size));

        std::uint8_t buffer[4096];

        while (true) {
            const std::size_t n = std::fread(buffer, 1, sizeof(buffer), file.get());

            data.insert(data.end(), buffer, buffer + n);

            if (n < sizeof(buffer)) {
                if (std::ferror(file.get()))
                    throw std::runtime_error("Error reading file: " + path.string());

                break;
            }
        }

        return data;
    }

}

#endif