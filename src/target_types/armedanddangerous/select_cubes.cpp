#include "select_cubes.h"

#include "cards/filter_enums.h"

#include "effects/armedanddangerous/ruleset.h"

#include "game/game_table.h"

namespace banggame {

    scored_cube_list get_all_cubes(player_ptr origin, const effect_context &ctx) {
        scored_cube_list result;
        for (card_ptr slot : cube_slots(origin)) {
            int count = slot->num_cubes() - ctx.count<contexts::selected_cube>(slot);

            int score = 0;
            if (slot->pocket == pocket_type::player_character) {
                score += 5;
            }
            if (auto value = slot->get_tag_value(tag_type::penalty)) {
                score += *value >= 0 ? 10 : -3;
            }
            for (int i=0; i<count; ++i) {
                result.emplace_back(slot, score + i);
            }
        }
        return result;
    }

    using cube_count_pair = std::pair<card_ptr, int>;
    using cube_count_list = std::vector<cube_count_pair>;

    static cube_count_list get_card_cube_count(const card_list &cubes) {
        cube_count_list result;

        for (card_ptr cube : cubes) {
            auto it = rn::find(result, cube, &cube_count_pair::first);
            if (it == result.end()) {
                result.emplace_back(cube, 1);
            } else {
                ++it->second;
            }
        }

        return result;
    }

    game_string verify_selected_cubes(card_ptr origin_card, player_ptr origin, const card_list &cubes, const effect_context &ctx) {
        for (card_ptr cube : cubes) {
            if (cube->owner != origin) {
                return {"ERROR_TARGET_NOT_SELF", origin_card};
            }
        }
        for (const auto &[cube, ncubes] : get_card_cube_count(cubes)) {
            if (ncubes + ctx.count<contexts::selected_cube>(cube) > cube->num_cubes()) {
                return {"ERROR_NOT_ENOUGH_CUBES_ON", cube};
            }
        }
        return {};
    }

    bool targeting_select_cubes::is_possible(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        return get_all_cubes(origin, ctx).size() >= ncubes;
    }

    scored_target<card_list> targeting_select_cubes::random_target(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx) const {
        auto all_cubes = get_all_cubes(origin, ctx);
        int positive_count = rn::count_if(all_cubes, [](const auto &cube) { return cube.score >= 0; });

        auto [random_cubes, cube_score] = random_max_elements(all_cubes, ncubes, origin->m_game->bot_rng, &scored_cube::score, &scored_cube::target);
        
        return { std::move(random_cubes), positive_count >= ncubes ? 0 : -20 };
    }

    game_string targeting_select_cubes::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        if (target_cards.size() != ncubes) {
            return "ERROR_INVALID_TARGETS";
        }
        return verify_selected_cubes(origin_card, origin, target_cards, ctx);
    }

    prompt_string targeting_select_cubes::on_prompt(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        return origin->m_game->call_event(event_type::get_select_cubes_prompt{ origin, ctx });
    }

    void targeting_select_cubes::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, const card_list &target_cards) const {
        for (card_ptr target_card : target_cards) {
            ctx.add(contexts::selected_cube{ target_card });
        }
    }

    void targeting_select_cubes::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, const card_list &target_cards) const {
        for (const auto &[cube, ncubes] : get_card_cube_count(target_cards)) {
            cube->move_cubes(nullptr, ncubes);
        }
    }

}