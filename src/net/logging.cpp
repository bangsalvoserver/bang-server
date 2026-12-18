#include "common/logging.h"

#include <chrono>
#include <mutex>
#include <print>
#include <atomic>

namespace logging {
    
    static std::mutex logging_lock;
    static std::atomic<level> global_level = default_level;

    void set_logging_level(level new_global_level) {
        global_level.store(new_global_level, std::memory_order::relaxed);
    }

    using log_context = std::vector<std::string>;

    static log_context &get_log_context() {
        thread_local log_context ctx{};
        return ctx;
    }

    context_guard push_context(std::string context) {
        get_log_context().push_back(std::move(context));
        return context_guard{};
    }

    context_guard::~context_guard() {
        if (!moved) {
            get_log_context().pop_back();
        }
    }

    extern "C" BANG_HOST_API bool check_logging_level(level local_level) {
        return enums::indexof(global_level.load(std::memory_order::relaxed)) <= enums::indexof(local_level);
    }

    extern "C" BANG_HOST_API void do_log(level local_level, const char *message, size_t len) {
        std::scoped_lock guard{logging_lock};

        FILE *out = enums::indexof(local_level) >= enums::indexof(level::warning) ? stderr : stdout;

        std::print(out,
            "[{:%Y-%m-%d %H:%M:%S}] [{}]",
            std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now()),
            enums::to_string(local_level)
        );
        for (std::string_view ctx : get_log_context()) {
            std::print(out, " [{}]", ctx);
        }
        std::println(out, " {}", std::string_view{message, len});
        
        fflush(out);
    }
}