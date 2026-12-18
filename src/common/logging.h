#ifndef __LOGGING_H__
#define __LOGGING_H__

#include <format>

#include "utils/enums.h"
#include "export.h"

namespace logging {

    enum class level {
        all,
        trace,
        debug,
        info,
        status,
        warning,
        error,
        off
    };

    static constexpr level default_level = level::status;
    
    void set_logging_level(level global_level);

    extern "C" BANG_HOST_API bool check_logging_level(level local_level);
    extern "C" BANG_HOST_API void do_log(level local_level, const char *message, size_t len);

    class log_function {
    public:
        constexpr log_function(level local_level): local_level{local_level} {
            if (local_level == level::off || local_level == level::all) {
                throw std::runtime_error("Invalid logging level");
            }
        }

        template<typename ... Ts>
        void operator()(std::format_string<Ts ...> fmt, Ts && ... args) const {
            if (check_logging_level(local_level)) {
                std::string message = std::format(fmt, std::forward<Ts>(args) ...);
                do_log(local_level, message.data(), message.size());
            }
        }

        void operator()(std::string_view message) const {
            if (check_logging_level(local_level)) {
                do_log(local_level, message.data(), message.size());
            }
        }

    private:
        level local_level;
    };

    class context_guard {
    private:
        bool moved = false;

    public:
        context_guard() = default;
        context_guard(const context_guard &) = delete;
        context_guard(context_guard &&other) noexcept : moved{std::exchange(other.moved, true)} {}

        context_guard &operator = (const context_guard &) = delete;
        context_guard &operator = (context_guard &&other) noexcept {
            std::swap(moved, other.moved);
            return *this;
        }

        ~context_guard();
    };

    [[nodiscard]] context_guard push_context(std::string context);

    constexpr auto trace = log_function(level::trace);
    constexpr auto debug = log_function(level::debug);
    constexpr auto info = log_function(level::info);
    constexpr auto status = log_function(level::status);
    constexpr auto warn = log_function(level::warning);
    constexpr auto error = log_function(level::error);
}

#endif