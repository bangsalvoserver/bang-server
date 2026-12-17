#ifndef __VALLEYOFSHADOWS_AIM_H__
#define __VALLEYOFSHADOWS_AIM_H__

#include "cards/card_effect.h"

namespace banggame {

    struct effect_aim {
        void add_context(card_ptr origin_card, player_ptr origin, effect_context &ctx) const;
    };

    DEFINE_EFFECT(aim, effect_aim)
}

#endif