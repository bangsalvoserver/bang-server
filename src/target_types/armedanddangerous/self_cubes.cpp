#include "self_cubes.h"

#include "game/possible_to_play.h"

#include "select_cubes.h"

namespace banggame {

    game_string targeting_self_cubes::get_error(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, value_type) const {
        if (ncubes + ctx.count<contexts::selected_cube>(origin_card) > origin_card->num_cubes()) {
            return {"ERROR_NOT_ENOUGH_CUBES_ON", origin_card};
        }
        return {};
    }

    void targeting_self_cubes::add_context(card_ptr origin_card, player_ptr origin, const effect_holder &effect, effect_context &ctx, value_type) const {
        for (int i=0; i<ncubes; ++i) {
            ctx.add(contexts::selected_cube{ origin_card });
        }
    }

    void targeting_self_cubes::on_play(card_ptr origin_card, player_ptr origin, const effect_holder &effect, const effect_context &ctx, value_type) const {
        origin_card->move_cubes(nullptr, ncubes);
    }

}