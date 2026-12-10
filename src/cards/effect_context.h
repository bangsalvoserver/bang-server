#ifndef __EFFECT_CONTEXT_H__
#define __EFFECT_CONTEXT_H__

#include <vector>

#include "card_serial.h"

#include "utils/small_storage.h"

namespace banggame {

    template<typename T>
    concept aggregate_with_one_member = requires {
        requires std::is_aggregate_v<T>;
        requires (reflect::size<T>() == 1);
    };

    template<typename T>
    decltype(auto) unwrap_value(T &&value) {
        if constexpr (aggregate_with_one_member<std::remove_cvref_t<T>>) {
            auto &&[unwrapped] = std::forward<T>(value);
            return (unwrapped);
        } else {
            return value;
        }
    }

    template<typename T>
    using unwrapped_t = std::remove_cvref_t<decltype(unwrap_value(std::declval<T>()))>;

    class context_entry;

    struct context_entry_vtable {
        void (*serialize_fun)(const context_entry &self, json::string_writer &writer);
    };

    template<typename T>
    struct context_entry_vtables {
        static constexpr context_entry_vtable value{};
    };

    template<typename T>
    void serialize_context_entry(const context_entry &self, json::string_writer &writer);

    template<typename T> requires requires { typename T::serialize_context; }
    struct context_entry_vtables<T> {
        static constexpr context_entry_vtable value{ .serialize_fun = serialize_context_entry<T> };
    };

    class context_entry {
    private:
        utils::small_storage m_buffer;
        const context_entry_vtable *m_vtable;

    public:
        template<utils::small_value T>
        context_entry(const T &value)
            : m_buffer(value)
            , m_vtable{&context_entry_vtables<T>::value}
        {}

        const context_entry_vtable *type() const {
            return m_vtable;
        }

        template<typename T>
        unwrapped_t<T> &get() {
            return unwrap_value(m_buffer.get<T>());
        }

        template<typename T>
        const unwrapped_t<T> &get() const {
            return unwrap_value(m_buffer.get<T>());
        }

        bool serializable() const {
            return m_vtable->serialize_fun != nullptr;
        }

        void serialize(json::string_writer &writer) const {
            (*m_vtable->serialize_fun)(*this, writer);
        }
    };

    template<typename T>
    inline void serialize_context_entry(const context_entry &self, json::string_writer &writer) {
        auto key = reflect::type_name<T>();
        writer.Key(key.data(), key.size());
        if constexpr (std::is_empty_v<T>) {
            writer.Bool(true);
        } else {
            json::serialize(self.get<T>(), writer);
        }
    }

    class effect_context {
    private:
        std::vector<context_entry> m_entries;
    
    public:
        template<typename T>
        void add(T &&entry) {
            m_entries.emplace_back(std::forward<T>(entry));
        }

        void resize(size_t new_size) {
            assert(new_size <= size());
            m_entries.erase(m_entries.begin() + new_size, m_entries.end());
        }

        size_t size() const {
            return m_entries.size();
        }

        template<typename T, typename ... Ts>
        bool contains(Ts && ... args) const {
            if constexpr (sizeof...(Ts) == 0) {
                return rn::contains(m_entries, &context_entry_vtables<T>::value, &context_entry::type);
            } else {
                T value{ std::forward<Ts>(args) ... };
                return rn::any_of(m_entries, [&unwrapped = unwrap_value(value)](const context_entry &entry) {
                    return entry.type() == &context_entry_vtables<T>::value
                        && entry.get<T>() == unwrapped;
                });
            }
        }

        template<typename T> requires std::is_trivially_copyable_v<T>
        unwrapped_t<T> get() const {
            auto it = rn::find_last(m_entries, &context_entry_vtables<T>::value, &context_entry::type).begin();
            if (it != m_entries.end()) {
                return it->template get<T>();
            }
            return {};
        }

        template<typename T>
        auto get_all() const {
            return m_entries
                | rv::filter([](const context_entry &entry) { return entry.type() == &context_entry_vtables<T>::value; })
                | rv::transform([](const context_entry &entry) -> decltype(auto) { return entry.get<T>(); });
        }

        template<typename T, typename ... Ts>
        size_t count(Ts && ... args) const {
            if constexpr (sizeof...(Ts) == 0) {
                return rn::count_if(m_entries, [](const context_entry &entry) {
                    return entry.type() == &context_entry_vtables<T>::value;
                });
            } else {
                T value{ std::forward<Ts>(args) ... };
                return rn::count_if(m_entries, [&unwrapped = unwrap_value(value)](const context_entry &entry) {
                    return entry.type() == &context_entry_vtables<T>::value
                        && entry.get<T>() == unwrapped;
                });
            }
        }
        
        void serialize(json::string_writer &writer) const {
            bool empty = true;
            for (const context_entry &entry : m_entries) {
                if (entry.serializable()) {
                    if (empty) {
                        empty = false;
                        writer.StartObject();
                    }
                    entry.serialize(writer);
                }
            }
            if (empty) {
                writer.Null();
            } else {
                writer.EndObject();
            }
        }

        effect_context get_serializable() const {
            effect_context ctx;
            for (const context_entry &entry : m_entries) {
                if (entry.serializable()) {
                    ctx.m_entries.push_back(entry);
                }
            }
            return ctx;
        }
    };

}

namespace json {

    template<typename Context>
    struct serializer<banggame::effect_context, Context> {
        static void write(const banggame::effect_context &ctx, string_writer &writer) {
            ctx.serialize(writer);
        }
    };

}

#endif