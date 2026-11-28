#include "aim.h"

#include "effects/base/bang.h"

namespace banggame {

    void effect_aim::add_context(card_ptr origin_card, player_ptr origin, effect_context &ctx) const {
        ctx.add(contexts::increase_bang_damage{});
    }
}