#ifndef __TICKRATE_H__
#define __TICKRATE_H__

#include <chrono>

namespace banggame {
    using namespace std::chrono_literals;

    inline constexpr int server_tickrate = 120;

    template<std::integral T>
    using ticks_t = std::chrono::duration<T, std::ratio<1, server_tickrate>>;
    
    using ticks = ticks_t<int>;
    using ticks64 = ticks_t<int64_t>;

}

#endif