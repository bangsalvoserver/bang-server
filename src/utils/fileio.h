#ifndef __UTILS_FILEIO_H__
#define __UTILS_FILEIO_H__

#include <string>
#include <vector>

namespace utils {
    
    inline std::vector<uint8_t> read_file(const std::string& path) {
        struct FileCloser {
            void operator()(FILE* file) const noexcept {
                if (file) std::fclose(file);
            }
        };

        FILE* raw_file = std::fopen(path.c_str(), "rb");

        if (!raw_file)
            throw std::runtime_error("Cannot open file: " + path);

        auto file = std::unique_ptr<FILE, FileCloser>(raw_file);

        if (std::fseek(file.get(), 0, SEEK_END) != 0)
            throw std::runtime_error("Cannot seek file: " + path);

        const long size = std::ftell(file.get());

        if (size < 0)
            throw std::runtime_error("Cannot determine file size: " + path);

        if (std::fseek(file.get(), 0, SEEK_SET) != 0)
            throw std::runtime_error("Cannot seek file: " + path);

        std::vector<uint8_t> data;
        data.reserve(static_cast<std::size_t>(size));

        std::uint8_t buffer[4096];

        while (true) {
            const std::size_t n = std::fread(buffer, 1, sizeof(buffer), file.get());

            data.insert(data.end(), buffer, buffer + n);

            if (n < sizeof(buffer)) {
                if (std::ferror(file.get()))
                    throw std::runtime_error("Error reading file: " + path);

                break;
            }
        }

        return data;
    }

}

#endif