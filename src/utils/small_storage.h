#ifndef __UTILS_SMALL_STORAGE_H__
#define __UTILS_SMALL_STORAGE_H__

#include <cstddef>
#include <cstring>
#include <memory>
#include <new>
#include <type_traits>

namespace utils {

    template<typename T>
    concept small_value =
        std::is_trivially_copyable_v<T>
        && std::is_trivially_copy_constructible_v<T>
        && std::is_trivially_destructible_v<T>
        && sizeof(T) <= sizeof(void *)
        && alignof(T) <= alignof(void *);

    class small_storage {
        alignas(void *) std::byte m_data[sizeof(void *)]{};

    public:
        template<small_value T>
        explicit small_storage(const T &value) {
            std::construct_at(reinterpret_cast<T *>(m_data), value);
        }

        ~small_storage() = default;

        small_storage(const small_storage &other) noexcept {
            std::memmove(m_data, other.m_data, sizeof(m_data));
        }

        small_storage &operator=(const small_storage &other) noexcept {
            std::memmove(m_data, other.m_data, sizeof(m_data));
            return *this;
        }

        template<typename T>
        T &get() {
            return *std::launder(reinterpret_cast<T *>(m_data));
        }

        template<typename T>
        const T &get() const {
            return *std::launder(reinterpret_cast<const T *>(m_data));
        }
    };

}

#endif