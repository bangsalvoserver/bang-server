#include "game.h"

#include "game_update.h"
#include "game_options.h"

#include "cards/bang_cards.h"
#include "cards/filter_enums.h"
#include "cards/game_enums.h"
#include "cards/game_events.h"

#include "effects/base/requests.h"
#include "effects/base/death.h"

#include "stats/game_stats_db.h"

#include "play_verify.h"
#include "possible_to_play.h"

namespace banggame {

    static game_updates::preload_assets make_preload_assets_update(game_ptr table) {
        game_updates::preload_assets result;

        for (const auto &[name, data] : bang_cards.expansions) {
            if (!data.expansion || table->m_options.expansions.contains(data.expansion)) {
                for (sound_id sound : data.sounds) {
                    result.sounds.add(sound);
                }
            }
        }

        return result;
    }

    static std::optional<game_updates::timer_status> get_request_timer_status(const request_base &req) {
        if (auto *timer = dynamic_cast<const request_timer *>(&req); timer && timer->enabled()) {
            return game_updates::timer_status{
                .timer_id = timer->get_timer_id(),
                .duration = timer->get_duration()
            };
        }
        return std::nullopt;
    }

    static unknown_card_list make_unknown_cards(player_ptr owner, const playable_cards_list &cards) {
        unknown_card_list result;
        card_set visited_cards;

        auto add_card = [&](card_ptr target_card) {
            if (!visited_cards.contains(target_card)) {
                visited_cards.add(target_card);

                if (!target_card->visibility.matches(owner)) {
                    result.emplace_back(target_card, target_card->order);
                }
            }
        };

        for (const playable_card_info &info : cards) {
            add_card(info.card);
            for (const modifier_entry &entry : info.modifiers) {
                add_card(entry.card);
            }
        }

        return result;
    }

    static game_updates::player_distances make_player_distances(player_ptr owner) {
        game_updates::player_distances result{};
        if (owner) {
            for (player_ptr target : owner->m_game->m_players) {
                if (target != owner) {
                    if (int distance_mod = target->get_distance_mod()) {
                        result.distance_mods.emplace_back(target, distance_mod);
                    }
                }
            }
            result.range_mod = owner->get_range_mod();
            result.weapon_range = owner->get_weapon_range();
        }
        return result;
    }
    
    static player_list get_request_target_set_players(player_ptr origin) {
        if (origin) {
            if (auto req = origin->m_game->top_request<interface_target_set_players>(target_is{origin})) {
                return origin->m_game->m_players
                    | rv::filter([&](player_ptr p){ return req->in_target_set(p); })
                    | rn::to<std::vector>();
            }
        }
        return {};
    }

    static card_list get_request_target_set_cards(player_ptr origin) {
        if (origin) {
            if (auto req = origin->m_game->top_request<interface_target_set_cards>(target_is{origin})) {
                return get_all_targetable_cards(origin)
                    | rv::filter([&](card_ptr c){ return req->in_target_set(c); })
                    | rn::to<std::vector>();
            }
        }
        return {};
    }

    static game_updates::request_status make_request_update(const request_base &req, player_ptr owner = nullptr) {
        auto respond_cards = generate_playable_cards_list(owner, effect_list_type::responses);
        auto unknown_cards = make_unknown_cards(owner, respond_cards);
        return game_updates::request_status {
            .origin_card = req.origin_card,
            .origin = req.origin,
            .target = req.target,
            .status_text = req.status_text(owner),
            .respond_cards = std::move(respond_cards),
            .unknown_cards = std::move(unknown_cards),
            .highlight_cards = req.get_highlights(owner),
            .target_set_players = get_request_target_set_players(owner),
            .target_set_cards = get_request_target_set_cards(owner),
            .distances = make_player_distances(owner),
            .timer = get_request_timer_status(req)
        };
    }

    static game_updates::status_ready make_status_ready_update(player_ptr owner) {
        auto play_cards = generate_playable_cards_list(owner);
        auto unknown_cards = make_unknown_cards(owner, play_cards);
        return {
            .play_cards = std::move(play_cards),
            .unknown_cards = std::move(unknown_cards),
            .distances = make_player_distances(owner)
        };
    }
    
    ticks game::get_total_update_time() const {
        game_duration result{0};
        for (player_ptr p : m_players) {
            game_duration player_result{0};
            for (const auto &[target, content, duration] : m_updates) {
                if (duration > game_duration{0} && target.matches(p)) {
                    player_result += duration;
                }
            }
            if (player_result > result) {
                result = player_result;
            }
        }
        return std::chrono::duration_cast<ticks>(transform_duration(result));
    }

    game_result game::handle_game_action(int user_id, std::string_view action) {
        return catch_game_errors([&]() -> game_result {
            if (is_waiting()) {
                return lobby_failure("ERROR_GAME_STATE_WAITING");
            }
            player_ptr origin = find_player_by_userid(user_id);
            if (!origin) {
                return lobby_failure("ERROR_USER_NOT_CONTROLLING_PLAYER");
            }

            return game_table::handle_game_action(origin, json::parse_document(action));
        });
    }

    game_result game::tick() {
        return catch_game_errors([&]() -> game_result {
            game_table::tick();

            std::span<const int> user_ids = m_lobby.get_user_ids();

            while (!m_updates.empty()) {
                const game_update_record &update = m_updates.front();
                
                for (int user_id : user_ids) {
                    if (update.target.matches(find_player_by_userid(user_id))) {
                        m_lobby.send_game_update(user_id, update.content);
                    }
                }

                m_updates.pop_front();
            }

            if (is_game_over()) {
                int game_id = game_stats::save_game(m_tracking.get_game_report(this, m_lobby));
                m_lobby.finish_game(game_id);
            }

            return {};
        });
    }

    void game::send_spectator_join_updates(int user_id) {
        if (user_id < 0) return;

        auto yield_update = [&](const game_update &update) {
            m_lobby.send_game_update(user_id, serialize_update(update));
        };

        std::vector<const_card_ptr> cards_by_order;
        cards_by_order.reserve(m_cards_storage.size());

        for (const card &c : m_cards_storage | rv::values) {
            cards_by_order.push_back(&c);
        }

        rn::sort(cards_by_order, {}, &card::order);

        for (const_card_ptr c : cards_by_order) {
            yield_update(game_updates::add_card_data{ c->order, *c });
        }

        yield_update(make_preload_assets_update(this));

        yield_update(game_updates::player_add{ m_players });

        for (player_ptr p : m_players) {
            yield_update(game_updates::player_flags{ p, p->m_player_flags });
        }

        yield_update(game_updates::player_order{ m_players, 0ms });

        auto add_cards = [&](pocket_type pocket, player_ptr owner = nullptr) {
            auto &range = get_pocket(pocket, owner);
            if (!range.empty()) {
                yield_update(game_updates::add_cards{ range, pocket, owner, 0ms });
            }
            for (card_ptr c : range) {
                if (c->get_visibility() == card_visibility::shown) {
                    yield_update(game_updates::show_card{ c, c->order, 0ms });
                }
                for (const auto &[token, count] : c->tokens) {
                    if (count > 0) {
                        yield_update(game_updates::add_tokens{ token, count, token_positions::card{c} });
                    }
                }
                if (c->flags.check(card_flag::inactive)) {
                    yield_update(game_updates::tap_card{ c, true, 0ms });
                }
            }
        };

        add_cards(pocket_type::button_row);
        add_cards(pocket_type::main_deck);
        add_cards(pocket_type::shop_deck);

        add_cards(pocket_type::discard_pile);
        add_cards(pocket_type::selection);
        add_cards(pocket_type::shop_selection);
        add_cards(pocket_type::hidden_deck);

        if (train_position != 0) {
            yield_update(game_updates::move_train{ train_position, 0ms });
        }

        add_cards(pocket_type::stations);
        add_cards(pocket_type::train_deck);
        add_cards(pocket_type::train);

        add_cards(pocket_type::scenario_deck);
        add_cards(pocket_type::scenario_card);
        add_cards(pocket_type::wws_scenario_deck);
        add_cards(pocket_type::wws_scenario_card);

        add_cards(pocket_type::feats_deck);
        add_cards(pocket_type::feats_discard);
        add_cards(pocket_type::feats);
        
        for (const auto &[token, count] : tokens) {
            if (count > 0) {
                yield_update(game_updates::add_tokens{ token, count, token_positions::table{} });
            }
        }

        for (player_ptr p : m_players) {
            if (p->check_player_flags(player_flag::role_revealed)) {
                yield_update(game_updates::player_show_role{ p, p->m_role, 0ms });
            }

            if (!p->check_player_flags(player_flag::removed)) {
                add_cards(pocket_type::player_character, p);

                add_cards(pocket_type::player_table, p);
                add_cards(pocket_type::player_hand, p);

                yield_update(game_updates::player_hp{ p, p->m_hp, 0ms });

                for (const auto &[token, count] : p->tokens) {
                    if (count > 0) {
                        yield_update(game_updates::add_tokens{ token, count, token_positions::player{p} });
                    }
                }
            }
        }

        if (m_playing) {
            yield_update(game_updates::switch_turn{ m_playing });
        }

        if (!is_waiting()) {
            if (auto req = top_request()) {
                yield_update(make_request_update(*req));
            }
        }

        yield_update(game_updates::game_flags{ m_game_flags });
    }

    void game::send_rejoin_updates(int user_id) {
        if (user_id < 0) return;
        
        auto yield_update = [&](const game_update &update) {
            m_lobby.send_game_update(user_id, serialize_update(update));
        };

        player_ptr target = find_player_by_userid(user_id);

        if (target) {
            yield_update(game_updates::player_add{ target });

            if (!target->check_player_flags(player_flag::role_revealed)) {
                yield_update(game_updates::player_show_role{ target, target->m_role, 0ms });
            }

            for (card_ptr c : target->m_characters) {
                if (c->get_visibility() == card_visibility::show_owner) {
                    yield_update(game_updates::show_card{ c, c->order, 0ms });
                }
            }

            if (!check_flags(game_flag::hands_shown)) {
                for (player_ptr p : m_players) {
                    for (card_ptr c : p->m_hand) {
                        if (c->visibility.matches(target)) {
                            yield_update(game_updates::show_card{ c, c->order, 0ms });
                        }
                    }
                }
            }

            for (card_ptr c : m_selection) {
                if (c->visibility.matches(target)) {
                    yield_update(game_updates::show_card{ c, c->order, 0ms });
                }
            }

            if (!is_game_over() && !is_waiting()) {
                if (auto req = top_request()) {
                    yield_update(make_request_update(*req, target));
                } else if (target == m_playing) {
                    yield_update(make_status_ready_update(target));
                }
            }
        }

        yield_update(game_updates::clear_logs{});
        
        for (const auto &[upd_target, content] : m_saved_log) {
            if (upd_target.matches(target)) {
                m_lobby.send_game_update(user_id, content);
            }
        }
    }

    static bool matches_expansions(const expansion_list &lhs, const expansion_set &rhs) {
        for (ruleset_ptr ruleset : lhs) {
            if (!rhs.contains(ruleset)) {
                return false;
            }
        }
        return true;
    }

    game_result game::rejoin_user(int old_user_id, int new_user_id) {
        return catch_game_errors([&]() -> game_result {
            if (old_user_id == 0) {
                send_spectator_join_updates(new_user_id);
            } else {
                player_ptr target = find_player_by_userid(old_user_id);
                if (!target) {
                    return lobby_failure("ERROR_CANNOT_FIND_PLAYER");
                }
                update_player_userid(target, new_user_id);
                add_update(game_updates::player_add{ target });

                if (target->is_bot()) {
                    commit_bot_rejoin(target);
                }
            }

            send_rejoin_updates(new_user_id);
            return {};
        });
    }

    game_result game::start_game(std::span<int> user_ids) {
        return catch_game_errors([&]() -> game_result {
            m_tracking.init_tracking(this);
            
            add_players(user_ids);
            
            do_start_game();

            register_game_commands();
            
            return {};
        });
    }

    void game::do_start_game() {
        for (ruleset_ptr ruleset : m_options.expansions) {
            ruleset->on_apply(this);
        }

        add_update(game_updates::player_add{ m_players });
        
        auto add_cards = [&](auto &&cards, pocket_type pocket, card_list *add_to_list = nullptr) {
            if (!add_to_list && pocket != pocket_type::none) add_to_list = &get_pocket(pocket);

            int count = 0;
            for (const card_data &c : cards) {
                if (!matches_expansions(c.expansion, m_options.expansions)) {
                    continue;
                }

                card_ptr new_card = add_card(c);
                new_card->pocket = pocket;
                
                if (add_to_list) {
                    add_to_list->push_back(new_card);
                }
                ++count;
            }
            return count;
        };

        if (add_cards(bang_cards.button_row, pocket_type::button_row)) {
            add_update(game_updates::add_cards{ m_button_row, pocket_type::button_row, nullptr, 0ms });
            for (card_ptr c : m_button_row) {
                c->set_visibility(card_visibility::shown, nullptr, true);
            }
        }

        if (add_cards(bang_cards.hidden, pocket_type::hidden_deck)) {
            add_update(game_updates::add_cards{ m_hidden_deck, pocket_type::hidden_deck, nullptr, 0ms });
            for (card_ptr c : m_hidden_deck) {
                c->set_visibility(card_visibility::shown, nullptr, true);
            }
        }

        if (add_cards(bang_cards.deck, pocket_type::main_deck)) {
            shuffle_cards_and_ids(m_deck);
            add_update(game_updates::add_cards{ m_deck, pocket_type::main_deck, nullptr, 0ms });
        }

        if (add_cards(bang_cards.goldrush, pocket_type::shop_deck)) {
            shuffle_cards_and_ids(m_shop_deck);
            add_update(game_updates::add_cards{ m_shop_deck, pocket_type::shop_deck, nullptr, 0ms });
        }

        if (add_cards(bang_cards.train, pocket_type::train_deck)) {
            shuffle_cards_and_ids(m_train_deck);
            add_update(game_updates::add_cards{ m_train_deck, pocket_type::train_deck, nullptr, 0ms });
        }

        if (add_cards(bang_cards.feats, pocket_type::feats_deck)) {
            shuffle_cards_and_ids(m_feats_deck);
            add_update(game_updates::add_cards{ m_feats_deck, pocket_type::feats_deck, nullptr, 0ms });
        }
        
        player_role roles[] = {
            player_role::sheriff,
            player_role::outlaw,
            player_role::outlaw,
            player_role::renegade,
            player_role::deputy,
            player_role::outlaw,
            player_role::deputy,
            player_role::renegade
        };

        player_role roles_3players[] = {
            player_role::deputy_3p,
            player_role::outlaw_3p,
            player_role::renegade_3p
        };

        auto role_ptr = m_players.size() > 3 ? roles : roles_3players;

        rn::shuffle(role_ptr, role_ptr + m_players.size(), rng);
        for (player_ptr p : m_players) {
            p->set_role(*role_ptr++, true);
        }

        m_first_player = *rn::find(m_players,
            m_players.size() > 3 ? player_role::sheriff : player_role::deputy_3p, &player::m_role);

        auto is_last_scenario_card = [](card_ptr c) {
            return c->has_tag(tag_type::last_scenario_card);
        };

        if (add_cards(bang_cards.highnoon, pocket_type::scenario_deck) + add_cards(bang_cards.fistfulofcards, pocket_type::scenario_deck)) {
            auto range = rn::stable_partition(m_scenario_deck, is_last_scenario_card);
            shuffle_cards_and_ids({ range.begin(), range.end() });
            if (range.size() > m_options.scenario_deck_size) {
                m_scenario_deck.erase(range.begin() + m_options.scenario_deck_size, range.end());
            }
            add_update(game_updates::add_cards{ m_scenario_deck, pocket_type::scenario_deck, nullptr, 0ms });
        }

        if (add_cards(bang_cards.wildwestshow, pocket_type::wws_scenario_deck)) {
            auto range = rn::stable_partition(m_wws_scenario_deck, is_last_scenario_card);
            shuffle_cards_and_ids({ range.begin(), range.end() });
            add_update(game_updates::add_cards{ m_wws_scenario_deck, pocket_type::wws_scenario_deck, nullptr, 0ms });
        }

        add_cards(bang_cards.stations, pocket_type::none, &m_stations_deck);
        add_cards(bang_cards.locomotive, pocket_type::none, &m_locomotive);

        add_cards(bang_cards.legends, pocket_type::none, &m_legends);

        if (add_cards(bang_cards.characters | rv::filter([&](const card_data &c) {
            return !m_options.only_base_characters
                || c.expansion.empty()
                || c.has_tag(tag_type::force_allow);
        }), pocket_type::none, &m_all_characters)) {
            shuffle_cards_and_ids(m_all_characters);
        }
        
        add_update(make_preload_assets_update(this));

        if (!call_event(event_type::on_assign_characters{ m_first_player })) {
            if (m_options.all_characters) {
                add_cards_to(m_all_characters, pocket_type::selection, nullptr, card_visibility::shown, true);
                for (player_ptr p : range_alive_players(m_first_player)) {
                    queue_request<request_characterchoice>(p);
                }
                queue_action([this]{
                    remove_cards(m_selection);
                }, 190);
            } else {
                auto character_it = m_all_characters.begin();
                int max_character_choice = m_all_characters.size() / num_alive();
                for (player_ptr p : range_alive_players(m_first_player)) {
                    if (m_options.character_choice > 1) {
                        card_list characters;
                        characters.reserve(std::min(max_character_choice, m_options.character_choice));
                        for (int i=0; i<characters.capacity(); ++i) {
                            characters.push_back(*character_it++);
                        }

                        add_cards_to(std::move(characters), pocket_type::player_hand, p, card_visibility::show_owner, true);
                        queue_request<request_characterchoice>(p);
                    } else {
                        card_ptr target_card = *character_it++;
                        add_log("LOG_CHARACTER_CHOICE", p, target_card);
                        add_cards_to({ target_card }, pocket_type::player_character, p, card_visibility::shown, true);
                        queue_action([=]{
                            p->m_max_hp = p->get_character_max_hp();
                            p->set_hp(p->m_max_hp, true);
                            p->enable_equip(target_card);
                        }, 200);
                    }
                }
            }
        }

        queue_action([this] {
            add_log("LOG_GAME_START");
            play_sound(sound_id::gamestart);

            auto players = range_alive_players(m_first_player);
            auto initial_cards = players
                | rv::transform([this](const_player_ptr p) {
                    return call_event(event_type::count_initial_cards{ p }).value_or(p->m_hp);
                })
                | rn::to<std::vector>();

            int cycles = rn::max(initial_cards);
            for (int i=0; i<cycles; ++i) {
                for (const auto &[p, ncards] : rv::zip(players, initial_cards)) {
                    if (p->m_hand.size() < ncards) {
                        p->draw_card(1, nullptr, m_options.instant_initial_draw);
                    }
                }
            }

            call_event(event_type::on_game_setup{ m_first_player });
        });

        queue_action([this]{
            start_next_turn();
        });

        commit_updates();
    }

    request_state game::send_request_status_ready() {
        if (!m_playing) {
            return request_states::done{};
        }
        if (!m_playing->alive()) {
            start_next_turn();
            return request_states::next{};
        }

        auto args = make_status_ready_update(m_playing);
        
        if (m_playing->empty_hand() && rn::all_of(args.play_cards, [](const playable_card_info &args) {
            return args.card->has_tag(tag_type::pass_turn);
        })) {
            m_playing->pass_turn();
            return request_states::next{};
        } else {
            add_update(update_target::includes(m_playing), std::move(args));
            return request_states::done{};
        }
    }

    void game::send_request_update() {
        auto req = top_request();
        auto spectator_target = update_target::excludes();
        for (player_ptr p : m_players) {
            spectator_target.add(p);
            if (!p->is_bot()) {
                add_update(update_target::includes(p), make_request_update(*req, p));
            }
        }
        add_update(std::move(spectator_target), make_request_update(*req));
    }

}