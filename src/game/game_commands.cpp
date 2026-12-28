#include "game.h"

#include "give_card.h"

#include "utils/parse_string.h"

namespace banggame {

    template<typename Function>
    concept non_capturing_lambda = std::is_default_constructible_v<Function>;

    template<non_capturing_lambda Function, typename ... Ts>
    static game_result invoke_lambda(string_span span, Ts && ... args) {
        return catch_game_errors([&]() -> game_result {
            return [&]<size_t ... I>(std::index_sequence<I ...>) {
                return std::invoke(Function{}, std::forward<Ts>(args) ..., (I < span.size() ? span[I] : std::string_view{}) ...);
            }(std::make_index_sequence<argument_number_v<Function> - sizeof...(Ts)>());
        });
    }

    template<non_capturing_lambda Function>
    static game_command_function game_command(Function) {
        return [](game_interface *ptr, int user_id, string_span args) -> game_result {
            return invoke_lambda<Function>(args, static_cast<game *>(ptr), user_id);
        };
    }

    template<non_capturing_lambda Function>
    static game_command_function player_command(Function) {
        return [](game_interface *ptr, int user_id, string_span args) -> game_result {
            game *self = static_cast<game *>(ptr);
            
            player_ptr origin = self->find_player_by_userid(user_id);
            if (!origin) {
                return lobby_failure("ERROR_USER_NOT_CONTROLLING_PLAYER");
            }

            if (self->pending_requests() || self->is_waiting() || self->m_playing != origin) {
                return lobby_failure("ERROR_PLAYER_NOT_IN_TURN");
            }

            return invoke_lambda<Function>(args, origin);
        };
    }

    void game::register_game_commands() {
        m_lobby.add_game_command("give", "GIVE_CARD_DESCRIPTION", true,
            player_command([](player_ptr origin, std::string_view card_name) -> game_result {
                if (card_name.empty()) return lobby_failure("ERROR_MUST_SPECIFY_CARD_NAME");
                if (!give_card(origin, card_name)) return lobby_failure("ERROR_CANNOT_FIND_CARD");
                return {};
            })
        );

        m_lobby.add_game_command("gold", "GIVE_GOLD_DESCRIPTION", true,
            player_command([](player_ptr origin, std::string_view amount_str) -> game_result {
                int amount = 1;
                if (!amount_str.empty()) {
                    if (auto value = utils::parse_string<int>(amount_str)) {
                        amount = *value;
                    } else {
                        return lobby_failure("ERROR_INVALID_AMOUNT");
                    }
                }

                origin->m_game->clear_request_status();
                origin->add_gold(amount);
                origin->m_game->commit_updates();
                
                return {};
            })
        );

        m_lobby.add_game_command("seed", "GET_RNG_SEED_DESCRIPTION", false,
            game_command([](game *self, int user_id) -> game_result {
                self->m_lobby.send_server_message(user_id, "GAME_SEED", { std::format("{}", self->rng_seed) }, true);
                return {};
            })
        );
    }
}