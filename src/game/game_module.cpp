#include "common/game_interface.h"
#include "common/export.h"

#include "game.h"
#include "game_options.h"

#include "cards/bang_cards.h"
#include "cards/card_serial.h"

#include "stats/game_stats_db.h"

#include "utils/enums.h"

namespace banggame {

    namespace {

        class game_options_impl final : public game_options_interface {
        private:
            game_options m_value;

        public:
            explicit game_options_impl(game_options value): m_value{std::move(value)} {}

            const game_options &value() const {
                return m_value;
            }

            std::string to_string() const override {
                return m_value.to_string();
            }

            void reset() override {
                m_value = game_options{};
            }

            game_result set_option(std::string_view key, std::string_view value) override {
                try {
                    m_value.set_option(key, value);
                    return {};
                } catch (const game_option_error &e) {
                    return lobby_failure(e.what());
                }
            }

            std::string serialize() const override {
                return m_value.serialize();
            }

            int max_players() const override {
                return m_value.max_players;
            }

            bool add_bots() const override {
                return m_value.add_bots;
            }

            bool allow_bot_rejoin() const override {
                return m_value.allow_bot_rejoin;
            }
        };

    }

    extern "C" BANG_EXPORT uint32_t get_game_module_api_version() {
        return game_module_api_version;
    }

    extern "C" BANG_EXPORT game_module_api_ptr get_game_module_api() {
        static constexpr game_module_api api {

            .init_game_module = [](const game_module_config &config) {
                game_stats::init_stats_db(config.db);
            },

            .deserialize_options = [](std::string_view value) -> options_ptr {
                return std::make_unique<game_options_impl>(game_options::deserialize_json(value));
            },

            .create_game = [](lobby_interface &lobby, const game_options_interface &options) -> std::unique_ptr<game_interface> {
                return std::make_unique<game>(lobby, static_cast<const game_options_impl &>(options).value());
            },

            .get_card_deck_json = [](std::string_view deck_name) -> std::string {
                if (auto deck = enums::from_string<card_deck_type>(deck_name)) {
                    auto cards = get_card_deck(*deck);
                    if (!cards.empty()) {
                        return json::to_string(cards);
                    }
                }
                return {};
            },

            .get_next_game_id = []() -> int {
                return game_stats::get_next_game_id();
            },

            .get_game_report_json = [](int game_id) -> std::string {
                if (auto report = game_stats::get_game(game_id)) {
                    return json::to_string(*report);
                }
                return {};
            }
            
        };

        return &api;
    }

}
