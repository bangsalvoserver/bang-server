#ifndef __CARD_FWD_H__
#define __CARD_FWD_H__

#include "utils/enum_bitset.h"
#include "utils/nullable.h"
#include "utils/int_set.h"
#include "utils/misc.h"

#include "common/game_interface_types.h"

#include <any>
#include <generator>
#include <unordered_map>

namespace banggame {
    
    struct game_table;
    struct card;
    struct player;

    using game_ptr = game_table *;
    using card_ptr = card *;
    using player_ptr = player *;

    using const_game_ptr = const game_table *;
    using const_card_ptr = const card *;
    using const_player_ptr = const player *;

    using card_list = std::vector<card_ptr>;
    using player_list = std::vector<player_ptr>;

    using nullable_card = utils::nullable<card_ptr>;
    using nullable_player = utils::nullable<player_ptr>;

    using game_duration = std::chrono::milliseconds;

    class effect_context;
    class expansion_set;
    
    struct game_options;
    struct game_context;
    
    struct card_data;
    
    struct effect_vtable;
    struct equip_vtable;
    struct modifier_vtable;

    struct ruleset_vtable;
    struct targeting_vtable;

    using ruleset_ptr = const ruleset_vtable *;
    using expansion_list = std::span<const ruleset_ptr>;

    enum class sound_id;

    enum class target_player_filter;
    enum class target_card_filter;
    
    using player_filter_bitset = enums::bitset<target_player_filter>;
    using card_filter_bitset = enums::bitset<target_card_filter>;

    enum class tag_type;
    
    enum class effect_flag;
    enum class game_flag;
    enum class player_flag;
    enum class card_flag;

    using effect_flags = enums::bitset<effect_flag>;
    using game_flags = enums::bitset<game_flag>;
    using player_flags = enums::bitset<player_flag>;
    using card_flags = enums::bitset<card_flag>;

    struct game_error : std::runtime_error {
        using std::runtime_error::runtime_error;
    };

    int get_card_order(const_card_ptr target);
    int get_card_id(const_card_ptr target);
    int get_player_id(const_player_ptr target);
    
    class card_set {
    private:
        utils::int_set m_value;
    
    public:
        void add(const_card_ptr value) {
            m_value.add(get_card_order(value));
        }

        void remove(const_card_ptr value) {
            m_value.remove(get_card_order(value));
        }

        void clear() {
            m_value.clear();
        }

        bool contains(const_card_ptr value) const {
            return m_value.contains(get_card_order(value));
        }

        size_t size() const {
            return m_value.size();
        }

        bool empty() const {
            return m_value.empty();
        }
    };

}

#endif