#include "game_net.h"

#include "cards/card_serial.h"
#include "cards/filter_enums.h"
#include "cards/game_enums.h"

#include "request_timer.h"
#include "play_verify.h"
#include "game_table.h"
#include "expansion_set.h"

namespace json {
    
    template<typename Context>
    struct serializer<banggame::tag_map, Context> {
        static void write(const banggame::tag_map &map, string_writer &writer) {
            writer.StartObject();
            for (const auto &[k, v] : map) {
                auto key = enums::to_string(k);
                writer.Key(key.data(), key.size());
                writer.Int(v);
            }
            writer.EndObject();
        }
    };

    template<typename Context>
    struct serializer<const banggame::effect_vtable *, Context> {
        static void write(const banggame::effect_vtable *value, string_writer &writer) {
            serialize(value->name, writer);
        }
    };

    template<typename Context>
    struct serializer<const banggame::targeting_vtable *, Context> {
        static void write(const banggame::targeting_vtable *value, string_writer &writer) {
            serialize(value->name, writer);
        }
    };

    template<typename Context> struct serializer<const void *, Context> {
        struct skip_field{};
    };

    template<typename Context> struct serializer<banggame::effect_holder, Context> {
        static void write(const banggame::effect_holder &effect, string_writer &writer, const Context &ctx) {
            writer.StartObject();
            write_object_fields(effect, writer, ctx);
            effect.target->serialize_args(effect, writer);
            writer.EndObject();
        }
    };

    template<typename Context>
    struct serializer<const banggame::equip_vtable *, Context> {
        static void write(const banggame::equip_vtable *value, string_writer &writer) {
            serialize(value->name, writer);
        }
    };

    template<typename Context>
    struct serializer<const banggame::modifier_vtable *, Context> {
        static void write(const banggame::modifier_vtable *value, string_writer &writer) {
            if (value) {
                serialize(value->name, writer);
            } else {
                writer.Null();
            }
        }
    };

    void serialize_card_data(const banggame::card_data &data, string_writer &writer) {
        writer.StartObject();
        write_object_fields(data, writer);
        writer.EndObject();
    };

    template<typename Context> struct serializer<banggame::card_backface_list, Context> {
        struct card_frontface {
            int id;
            int order;
        };

        struct card_backface {
            int id;
            banggame::card_deck_type deck;
        };

        static void write(const banggame::card_backface_list &value, string_writer &writer, const Context &ctx) {
            writer.StartArray();
            for (banggame::const_card_ptr target_card : value.cards) {
                if (target_card->get_visibility() == banggame::card_visibility::shown) {
                    serialize(card_frontface{ target_card->id, target_card->order }, writer, ctx);
                } else {
                    serialize(card_backface{ target_card->id, target_card->deck }, writer, ctx);
                }
            }
            writer.EndArray();
        }
    };

    template<typename Context>
    struct serializer<banggame::player_user_list, Context> {
        struct player_user_pair {
            int player_id;
            int user_id;
        };

        static void write(const banggame::player_user_list &value, string_writer &writer, const Context &ctx) {
            auto to_player_user_pair = [](banggame::const_player_ptr player) {
                return player_user_pair{ player->id, player->user_id };
            };

            serialize(value.players | rv::transform(to_player_user_pair), writer, ctx);
        };
    };

    template<typename Context>
    struct serializer<banggame::game_string, Context> {
        static void write(const banggame::game_string &str, string_writer &writer) {
            if (str) {
                std::string result { str.format_str };

                for (const auto &[value, type]: str.format_args) {
                    switch (type) {
                    case banggame::format_arg_type::format_number:
                        std::format_to(std::back_inserter(result), ";n{}", value);
                        break;
                    case banggame::format_arg_type::format_card:
                        std::format_to(std::back_inserter(result), ";c{}", value);
                        break;
                    case banggame::format_arg_type::format_player:
                        std::format_to(std::back_inserter(result), ";p{}", value);
                        break;
                    }
                }

                serialize(result, writer);
            } else {
                writer.String("", 0);
            }
        }
    };

    template<> struct serializer<banggame::animation_duration, banggame::game_context> {
        static void write(const banggame::animation_duration &duration, string_writer &writer, const banggame::game_context &context) {
            serialize(context.transform_duration(duration.get()), writer, context);
        }
    };

}

namespace banggame {

    static const json::json &get_value(const json::json &obj, std::string_view key) {
        json::json json_key(rapidjson::StringRef(key.data(), key.size()));
        if (auto it = obj.FindMember(json_key); it != obj.MemberEnd()) {
            return it->value;
        }
        throw json::deserialize_error(std::format("Missing key {} in object", key));
    }
    
    static target_selection deserialize_card_targets(const json::json &value, const game_context &context) {
        const json::json &card = get_value(value, "card");
        const json::json &targets = get_value(value, "targets");
        effect_list_type type = json::deserialize<effect_list_type>(get_value(value, "effect_list"));
        
        target_selection result {
            .card = json::deserialize<card_ptr, game_context>(card, context),
            .effect_list = type
        };

        if (!targets.IsArray()) {
            throw json::deserialize_error("Cannot deserialize target list: value is not an array");
        }

        const effect_list &effects = result.card->get_effect_list(type);
        
        if (effects.size() != targets.Size()) {
            throw json::deserialize_error("Invalid number of targets");
        }

        result.targets.reserve(effects.size());
        for (const auto &[effect, target] : rv::zip(effects, targets.GetArray())) {
            result.targets.push_back(effect.target->deserialize_target(target, context));
        }

        return result;
    }

    static target_selection_list deserialize_target_selection_list(const json::json &value, const game_context &context) {
        if (!value.IsArray()) {
            throw json::deserialize_error("Cannot deserialize target_selection_list: value is not an array");
        }
        target_selection_list result;
        result.reserve(value.Size());
        for (const json::json &modifier : value.GetArray()) {
            if (!modifier.IsObject()) {
                throw json::deserialize_error("Cannot deserialize modifier_pair: value is not an object");
            }
            result.push_back(deserialize_card_targets(modifier, context));
        }
        return result;
    }

    static game_action deserialize_game_action(const json::json &value, const game_context &context) {
        auto [card, key, targets] = deserialize_card_targets(value, context);
        return {
            .card = card,
            .effect_list = key,
            .targets = std::move(targets),
            .modifiers = deserialize_target_selection_list(get_value(value, "modifiers"), context),
            .bypass_prompt = json::deserialize<bool>(get_value(value, "bypass_prompt"))
        };
    }

    std::string game_net_manager::serialize_update(const game_update &update) const {
        return json::to_string<game_update, game_context>(update, *this);
    }

    static bool check_timer_id(player_ptr origin, const json::json &value) {
        std::optional<timer_id_t> timer_id, current_timer_id;
        if (auto it = value.FindMember("timer_id"); it != value.MemberEnd()) {
            timer_id = json::deserialize<timer_id_t>(it->value);
        }
        if (auto timer = origin->m_game->top_request<request_timer>(); timer && timer->enabled()) {
            current_timer_id = timer->get_timer_id();
        }

        return timer_id == current_timer_id;
    }

    game_result game_net_manager::handle_game_action(player_ptr origin, const json::json &value) {
        if (!value.IsObject()) {
            throw json::deserialize_error("Cannot deserialize game_action: value is not an object");
        }
        
        if (!check_timer_id(origin, value)) {
            return lobby_failure("ERROR_TIMER_EXPIRED");
        }

        auto action = deserialize_game_action(value, *this);
        auto result = verify_and_play(origin, action);

        std::visit(overloaded{
            [&](play_verify_results::ok) {
                origin->m_game->commit_updates();
            },
            [&](play_verify_results::error error) {
                add_update(update_target::includes(origin), game_updates::game_error{ error.message });
            },
            [&](play_verify_results::prompt prompt) {
                add_update(update_target::includes(origin), game_updates::game_prompt{ prompt.message.message });
            }
        }, result);

        return {};
    }

    player_ptr game_net_manager::find_player_by_userid(int user_id) const {
        auto it = m_players_by_userid.find(user_id);
        if (it != m_players_by_userid.end()) {
            return it->second;
        }
        return nullptr;
    }

    void game_net_manager::update_player_userid(player_ptr target, int user_id) {
        if (target && target->user_id != user_id) {
            if (target->user_id != 0) {
                m_players_by_userid.erase(target->user_id);
            }
            target->user_id = user_id;
            m_players_by_userid.emplace(user_id, target);
        }
    }
}