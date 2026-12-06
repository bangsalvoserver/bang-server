# Module documentation — bang-server

Repository: [bangsalvoserver/bang-server](https://github.com/bangsalvoserver/bang-server)
Language: **C++23** (backend) + **Python 3** (build-time code generation)

This document describes in detail the internal architecture of the **Bang!** game server (bang.salvoserver.it), analyzing the structure under `src/` module by module.

---

## 1. Architecture overview

The source code is split into **6 top-level modules**, each with its own `CMakeLists.txt`:

```
src/
├── net/            Networking, sessions, lobby, message protocol
├── game/            Game engine (state, turns, requests, general rules)
├── cards/            Static "vtable" system defining card effects
├── effects/          Effect implementations, organized by expansion
├── target_types/     Target-type implementations, organized by expansion
├── config/            YAML files describing cards + Python scripts generating C++
└── utils/            Generic utility library (independent of the "Bang!" domain)
```

The key idea behind the whole project is a **clean separation between data and engine**:

- **Cards** (name, suits, effects, targets, tags...) are declaratively described in **YAML** files (`src/config/sets/*.yml`).
- A Python script (`src/config/parse_bang_cards.py`) reads these YAML files and generates a **C++ source file** (`bang_cards.cpp`) that populates static data tables (`card_data`).
- Every "type" of effect/target/rule referenced in the YAML (e.g. `bang`, `beer`, `player`, `weapon(3)`) must have a corresponding C++ implementation registered via macros (`DEFINE_EFFECT`, `DEFINE_TARGETING`, etc.) in `src/effects/` and `src/target_types/`.
- At runtime, the game engine (`game/`) interprets these tables to determine which cards are playable, which targets are valid, and what happens when a card is played — all **without `virtual`**, using function pointers in static "vtable" structs (manual, zero-cost polymorphism).

This pattern makes it very easy to add new expansions: you write the card's YAML, and if a new effect is needed, you implement a small C++ struct with a few static functions.

---

## 2. Module `net/` — Networking and lobby management

Handles everything **external to a single game engine instance**: WebSocket connections, user sessions, lobbies, the client/server message protocol, profile pictures, statistics tracking.

| File | Responsibility |
|---|---|
| `main.cpp` | Process entry point. CLI argument parsing (`cxxopts`), logging setup, signal handling (`SIGINT`/`SIGTERM`), main fixed-tick loop (`server.tick()` at `ticks64{1}` intervals), server startup (`server.start(port, reuse_addr)`). |
| `manager.h` / `manager.cpp` | The `game_manager` class, the heart of the network layer. Inherits from `net::wsserver` and manages the entire lifecycle: connections (`on_connect`/`on_disconnect`/`on_message`), dispatch of client messages (`handle_message` overload for each `client_messages::*` type), session management (`m_sessions`), lobbies (`m_lobbies`), and active connections (`m_connections`). |
| `wsserver.h` / `wsserver.cpp` | Wrapper around the **uWebSockets**-based WebSocket server; exposes the abstract interface (`on_connect`, `on_disconnect`, `on_message`) that `game_manager` implements. Also handles optional TLS/SSL support (`init_tls`). |
| `lobby.h` / `lobby.cpp` | Lobby data structures: `game_lobby` (a game room with users, bots, chat, options, state), `game_session` (a persistent user session with username/avatar), `game_user` (a user within a specific lobby, with flags like `spectator`, `muted`, `lobby_owner`), `lobby_bot`. Also includes `command_permissions`/`lobby_command` for chat commands. |
| `lobby_commands.cpp` | Implementation of the text commands typed in the lobby chat (e.g. lobby-owner commands, cheats, etc.), registered via `add_command`. |
| `messages.h` / `messages.cpp` | Defines the entire client↔server **communication protocol** as a `std::variant` of strongly-typed structs: `client_message` (e.g. `connect`, `lobby_make`, `lobby_join`, `game_action`, `game_rejoin`...) and `server_message` (e.g. `lobby_update`, `lobby_chat`, `game_update`, `game_started`...). Provides `serialize_message`/`deserialize_message` for JSON conversion. |
| `game_interface.h` | An abstract interface (`game_interface`) that decouples the network layer from the actual game engine (implemented in `game/game.h`), following a two-tier pattern: `net/` knows nothing about game internals, only this interface. |
| `bot_info.h` | Configuration data structure for bot behavior (read from `config/bot_info.yml`): heuristic rules for the bots' weighted-random decisions. |
| `image_pixels.h` / `.cpp` | Representation of raw images (user avatars) as pixel buffers, with hashing for deduplication. |
| `image_registry.h` / `.cpp` | Global registry of images (avatars/profile pics) with reference counting (`registered_image`, RAII), to avoid duplicating identical images shared by multiple users in memory; uses `libpng` for (de)serialization. |
| `logging.h` / `.cpp` | Logging wrapper with levels (`trace`, `debug`, `info`, `warn`, `error`) configurable from the CLI. |
| `tracking.h` / `.cpp` | Persistence of server statistics (player/lobby counts over time) in **SQLite** (optional, via `--tracking-db`). |
| `game_stats_db.h` / `.cpp` | Optional SQLite persistence (`--games-db`) of finished games: players, characters and per-player stats (bangs played, kills, ...), exposed through the `GET /games/:id` endpoint in `wsserver.cpp`. Fed by `game/game_stats.h/.cpp`. |
| `options.h` / `server_options.h` | Server configuration options: default port, `enable_cheats` flag, `disable_pings`, etc. |

### Typical connection flow
1. The client opens a WebSocket connection → `wsserver` invokes `on_connect` → `game_manager` creates a `connection` in `not_validated` state.
2. The client sends `client_messages::connect` (with `username`, `propic`, `session_id`) → the manager validates/creates the `game_session`, moving state to `connected`.
3. The user creates (`lobby_make`) or joins (`lobby_join`) a `game_lobby`.
4. When the game starts (`game_start`), the lobby instantiates a `banggame::game` (through `game_interface`), and subsequent messages (`game_action`) are forwarded to the game engine.
5. Periodic ping/pong and inactivity timers keep the connection alive/valid (`ping_timer`, `inactivity_timer` in `connection_state::connected`).

---

## 3. Module `game/` — Game engine

The logical heart of the server: manages the state of a single match, the turn, pending requests, players, cards on the table, events, and general rules independent of specific expansions.

### 3.1 Core data structures

- **`game_table`** (`game_table.h/.cpp`) — The "state of the world" for a match. Multiply inherits from `game_net_manager`, `listener_map`, `disabler_map`, `request_queue` (architectural mixins). Contains:
  - All card decks/piles as `card_list`: `m_deck`, `m_discards`, `m_selection`, `m_shop_deck`, `m_scenario_deck`, `m_stations`, `m_train`, `m_feats`, etc. (later expansions introduce new piles: shop, train stations, feats...).
  - `m_players`: the ordered list of players at the table.
  - `rng`/`bot_rng`: two separate random generators (one for game mechanics, one for bot AI, so bot behavior is deterministic/reproducible independently of the deck).
  - `m_first_player`/`m_playing`: who started the match and whose turn it currently is.
  - Support methods: `calc_distance` (distance calculation between players for weapon range), `range_alive_players`/`range_other_players` (C++20 range-views to iterate over alive players starting from a given one), `add_cards_to`/`remove_cards`, `shuffle_cards_and_ids`.

- **`game`** (`game.h`) — A concrete subclass of `game_table` that implements the `game_interface` exposed to the `net/` module: `handle_game_action`, `get_pending_updates`, `rejoin_user`, `start_game`, `request_bot_play`, etc. It's the sole point of contact between network and engine.

- **`player`** (`player.h/.cpp`) — Represents a single player: hand (`m_hand`), cards on the table (`m_table`), characters (`m_characters`), role (`sheriff`/`deputy`/`outlaw`/`renegade`, including "shadow" variants for special modes), HP (`m_hp`/`m_max_hp`), tokens (bullets, cubes, gold...), and the bot-only suspicion state `m_bot_karma` / `m_bot_karma_log` (see `bot_suggestion.h/.cpp`; `reveal_role` and `hide_role` reset it). Exposes the fundamental operations: `draw_card`, `discard_card`, `steal_card`, `equip_card`, `damage`/`heal`, `pass_turn`, computation of `get_range_mod`/`get_weapon_range`/`get_distance_mod` for table geometry.

- **`card`** (`card.h/.cpp`) — A single card instance on the table: reference to static data (`card_data`, generated from YAML), dynamic state (owner, visibility, pocket/position). Every card has two integer identifiers. `id` is the key under which the card is stored in `m_cards_storage` and the one used on the wire to refer to a specific card instance; `shuffle_cards_and_ids` swaps the ids of shuffled cards, so a client cannot follow a face-down card through a reshuffle. `order` is assigned when the card is created and never changes (see `get_card_order`; it is also the deterministic tiebreak between event listeners, §3.2); on the wire it identifies the card's static data (see `add_card_data` below).

- **`card_data`** (`cards/card_data.h`) — Immutable data generated at compile time from YAML: name, image, suit/rank (`card_sign`), color, lists of `effect_holder`/`equip_holder`, tags.

### 3.2 Event and "disabler" system (the engine behind card interactions)

- **`event_map.h`** — Implements a **typed event bus** based on compile-time reflection (`reflect::to<std::tuple>`), with no inheritance from a common event base class: any aggregate struct can be used as an "event" (`concept event`) — declaring the struct **is** the registration, no macro needed, unlike the `effects`/`target_types` vtable system. Two separate maps back this, each with a distinct job: `m_listeners` (keyed by `event_listener_key`) actually holds the listeners and dictates dispatch order — **descending priority** first, then ascending `card->order` (table/play order) as a deterministic tiebreak between equal priorities. Real `on_hit` listeners alone span priorities from 1 (*Bart Cassidy*) up to 20 (a global ruleset rule), precisely because each needed to fire in a specific position relative to the others. `m_map` (keyed by the plain `event_card_key`) holds only iterators *into* `m_listeners` and exists purely to support fast removal of a card's listeners when it leaves play — it plays no part in dispatch order. `listener_map::call_event<T>(value)` invokes listeners in that priority order; if `T` declares a `result_type`, the first listener whose return value is truthy stops the chain and becomes the event's result (e.g. `check_damage_response`'s `bool`, used to decide whether to delay resolving damage); without one, the event is void and every listener runs unconditionally as a pure broadcast.
- **`disabler_map.h`** — A separate mechanism for temporarily switching a card's ongoing ability off *without* removing it from the table. `add_disabler`/`remove_disabler` register/unregister predicate functions (keyed by `event_card_key`, so they can be scoped and later removed the same way listeners are); whenever a predicate starts or stops matching a given card, the engine calls that card's own `on_disable`/`on_enable` (in reverse holder order when disabling, in declaration order when re-enabling) — the same hooks that fire when a card is equipped or leaves play while not disabled — so a disabled card's passive listeners get suppressed (and later restored) through the ordinary equip machinery, not a separate code path. Only `on_enable`/`on_disable` are driven by disablers: `on_enter`/`on_exit`, described below, are never called by `disabler_map`. A good real example is *Belle Star* (`effects/dodgecity/bellestar.cpp`): on her own turn she registers a disabler matching every *other* player's table cards, switching off their weapons, Mustangs, and other passive equips for as long as her turn lasts, then removes it once her turn ends.

  A single card can have more than one `equip_holder`, and each holder can implement up to four lifecycle hooks, all optional, all `const`, all with the signature `(card_ptr target_card, player_ptr target)`. They form two pairs with different meanings:

  - **`on_enable` / `on_disable`** — the ability is *active*. Use them for listeners and any persistent effect that a disabler must be able to switch off. They run when the card is equipped or removed **only if the card is not currently disabled**, and they are also what `disabler_map` calls when a disabler starts or stops matching the card. As a consequence they never run for a card that is equipped or removed while a disabler is matching it.
  - **`on_enter` / `on_exit`** — the card *enters* or *leaves* the player's table (or, for characters, the player's character slot), **regardless of whether it is disabled**. Use them for bookkeeping that must happen every time the card physically arrives or goes away, even if its passive ability is suppressed at that moment. They are called only by `player::enable_equip`/`disable_equip` and never by `disabler_map`, so a disabler starting or stopping does not trigger them.

  The sequencing lives in `player::enable_equip`/`disable_equip` (`game/player.cpp`). `enable_equip` walks the card's holders in declaration order and, for each one, calls `on_enter`, then `on_enable` if the card is not disabled. `disable_equip` walks the holders in reverse order and, for each one, calls `on_disable` if the card is not disabled, then `on_exit`. So within one holder `on_enter` always precedes `on_enable`, and `on_exit` always follows `on_disable`.

  `equip_weapon` (`effects/base/weapon.h`) uses both pairs. `on_enter` finds and discards any weapon already on the player's table, while `on_enable` registers the `count_range_mod` listener that sets the weapon range and `on_disable` removes it. Take *Lasso* in play, disabling every table card for everyone, and a player who already has a Schofield equipped. If they now play a Volcanic, `player::equip_card` moves it onto the table and calls `enable_equip`: `on_enter` runs and discards the Schofield, so the player never has two weapons at once, but `on_enable` is skipped because Volcanic is disabled, so no range listener is registered. When Lasso's disabler is removed, `disabler_map::remove_disabler` calls Volcanic's `on_enable` and the range bonus starts applying. Since the listener only exists while the card is enabled, it does not need to check `is_disabled` itself.
- **`event_card_key.h`** — The `{target_card, priority}` pair passed to `add_listener`/`add_disabler`, identifying which card a listener belongs to (for later removal via `m_map`) and its priority for the dispatch-order tiebreaking described above.

### 3.3 Request cycle (turns, prompts, pending actions)

- **`request_base.h` / `request_queue.h/.cpp`** — The game proceeds via a **priority request queue** (`m_requests`, a `utils::stable_priority_queue`). Each `request_base` represents a pending action (e.g. "player X must respond with Missed!", "resolving a Duel"), and `request_queue` tracks one overall `request_state` — `done`, `next`, `waiting{timer}`, or `bot_play{origin, timer}` — describing what should happen next. The mechanism is split into two distinct halves, not a single per-tick step:
  - **`tick()`**, called once per server tick, only drives `invoke_tick_update()` — the *waiting* half. If the top request has an enabled `request_timer`, it counts that down (finishing it once expired); otherwise it just counts down whatever the current `waiting{timer}`/`bot_play{origin, timer}` state is, transitioning to `next` once a `waiting` timer reaches zero, or actually invoking `request_bot_play(origin, true)` once a `bot_play` timer reaches zero. If this resolves to `next`, `tick()` calls `commit_updates()`.
  - **`commit_updates()`** is the half that actually advances gameplay: it calls `invoke_update()` — which calls the top request's own `on_update()`, and, if the request itself didn't change, checks/restarts its timer and calls `request_bot_play(nullptr, false)` — in a tight loop, for as long as the result keeps coming back `next`. This lets a whole cascade of automatically-resolving requests (e.g. one card's effect immediately queuing another) play out synchronously within a single tick, bounded by two safety limits (`max_update_count = 30`, `max_update_timer_duration = 10s`) that force a `waiting` state instead of looping indefinitely.
  - `request_bot_play` sits at the end of `invoke_update()` almost unconditionally (not just when a bot's turn is detected up front) — it's the single place that decides, after every step, whether the next thing to do is hand control to a bot (scheduling `bot_play{origin, timer}`) or simply wait for a human response (`done`).
- **`request_timer.h`** — Requests with a timeout (e.g. a time limit to respond to a Missed!), counted down by `invoke_tick_update()` above.
- **`durations.h/.cpp`** — Manages animation/timer durations, with a configurable `duration_coefficient` (slows down/speeds up the pace perceived on the client).

### 3.4 Play verification and resolution

- **`play_verify.h/.cpp`** — The central **validation** point for an action proposed by the client (`game_action`): checks whether the card is playable, whether the targets are valid according to the filters (`filters.h`), whether any modifier cards precede it are compatible (e.g. *Aim*, which must be followed by a Bang! — see §4 for the full modifier mechanism), producing a result among `ok`, `prompt` (requires confirmation or a further choice), and `error` (with a localized message).
- **`possible_to_play.h/.cpp`** — Generates the set of cards/targets **actually playable** by a player at a given moment (used both to send the client the list of available actions, and by the bot AI to generate plausible random moves — `generate_playable_cards_list`).
- **`filters.h/.cpp`** — Implements `check_player_filter`/`check_card_filter`, i.e. validation of the "filters" declared in YAML (e.g. `alive`, `notself`, `reachable`, `range_1`) against a candidate target.
- **`give_card.h/.cpp`** — Implementation of the `/give <card_name>` cheat command, available when the server is started with `--cheats`: looks up a card by name and hands it to a player, useful for manually testing a specific card without waiting to draw it.
- **`prompts.h/.cpp`** — Shared constructors for human-facing warnings and confirmations (`prompt_target_self`, `prompt_target_ghost`, `prompt_target_self_card`, `prompt_target_immunity`) used by effect `on_prompt` handlers. `select_prompt` and `select_prompt_fallback_empty` combine multiple human-facing prompt results while respecting their priorities.

### 3.5 Bot / AI

- **`bot_ai.cpp`** — Implements `game::request_bot_play`. `execute_best_play` takes the list of currently-playable cards (`play_cards`) and calls `generate_random_play` exactly once for each of them: it picks targets (the best-scored ones, ties broken at random) and returns the action together with its **score**, the sum of the scores of its targets and modifiers. Each action becomes a small `candidate` ordered by *rule priority* first (the index of the first `bot_info.yml` rule matching the card; see `bot_rules.h/.cpp` below, with no match last), then by *score* (higher first), then by a random tiebreak drawn once per candidate. Candidates are kept in a binary heap inside a single vector (`make_heap` in O(n), `pop_heap` in O(log n)). When responding to an enabled `request_timer`, a null "do nothing" candidate with score 0 is added. The best candidate is passed to `verify_and_play`: `ok` advances the queue. A negative score, a `prompt` and an `error` are all handled the same way, as a failed attempt. Attempts are made in **rounds**: each round tries every candidate once (best first), failed ones are regenerated with new random targets and stay in the vector, outside of the heap range, until the next round, so a failing card never starves the others. There are at most `max_retries + 1` rounds; from round `bypass_retries` onward negative scores are accepted and actions are played with `bypass_prompt = true` (never past a genuine `error`). If nothing works the stalemate is logged as "softlock".
- **`bot_rules.h/.cpp`** — Each bot rule is a stateless boolean predicate over a candidate `card_node`: `player_cards` matches cards from the player's character, table, or hand; `equip` checks whether the terminal card is an equip card; `tag_value` and `tag_value_not` check whether a tag is present/absent or equals/differs from an optional value; `do_something` matches a real play but not the null pass action. All rules except `equip` inspect the card selected by `get_first_card`: the first modifier's card when a play has modifiers, otherwise `node->card`. This makes predicates judge the card the bot actually chose, such as *Aim* in an *Aim* + *Bang!* chain. `equip` checks `node->card` directly because only the terminal card can be an equip card. `bot_info.yml` defines ordered conditional groups, each with a condition and rule list. `config/parse_bots.py` compiles them into `bot_info`; `DEFINE_BOT_CONDITION` in `bot_rules.h` registers the conditions `drawing_or_dismissable`, `sheriff_first_turn`, `response`, and `in_play`. `sheriff_first_turn` holds while the bot is the Sheriff, has no pending request, is within its end-of-turn hand limit, and every other living player still has a hidden role and zero karma (`m_bot_karma == 0`): as soon as anyone reveals a role or accumulates any karma, the Sheriff leaves its cautious opening and the next matching group applies. The bot uses the rules from the first matching group. Within that group, priority is the index of the first matching rule; no match sorts after the listed rules. Priority is compared before score. In the base configuration, `response` prioritizes player cards, then real plays, so the null pass action sorts last. `in_play` orders `tag_value(strong)` > `equip` > `player_cards` > `tag_value_not(pass_turn)`, preferring strong-tagged plays regardless of score; score orders actions within a priority tier.
- **`bot_suggestion.h/.cpp`** — The heuristics bots use to estimate alignment in a hidden-role game. It tracks a numeric "karma" score per player in `player::m_bot_karma`, clamped to ±6: positive means "probably law" (Sheriff/Deputy), negative means "probably outlaw". The score is a plain member, not a `player_flag`, so it is not broadcast to clients as a player-flags update. `is_positive_karma`/`is_negative_karma` only report a side when the score reaches the threshold (≥ 2 or ≤ −2); anything in between counts as neutral, so a single weak clue never changes a bot's judgment, and later clues accumulate instead of overwriting earlier ones. The score of the *acting* player is updated by `signal_hostile_action`/`signal_helpful_action` when a deliberate attack or helpful action is observed (`signal_remove_card` treats removing a penalty card such as Jail as helpful). The calls return immediately if the actor's role is already revealed, if actor and target coincide, or if the action carries `effect_flag::target_players`, because such actions do not reveal a deliberate target choice. When the target's role is revealed the delta is fixed: a hostile action gives −3 against Sheriff/Deputy, +3 against an outlaw and +1 against a Renegade; a helpful action gives +2 for Sheriff/Deputy, −2 for an outlaw and 0 for a Renegade. When the target is still hidden the delta depends on the target's own karma: attacking a player who looks like law (karma clamped to ±2) moves the attacker the opposite way, attacking a neutral player gives a weak +1, and helping a hidden player copies the target's karma clamped to ±1, so helping a neutral player is no evidence and erases nothing. Every action on a hidden target is also recorded in the *target's* `m_bot_karma_log` as a `bot_karma_event` (`actor`, `hostile`, `applied` delta). When that target's role is revealed through `player::reveal_role` (called from the death handling in `effects/base/death.cpp`), it calls `bot_suggestion::on_role_revealed`, which replaces each recorded delta with the one for the real role (skipping actors that are themselves already revealed) and then clears the log, so the log stays small. The member is `mutable` because the signals receive the target as a `const_player_ptr`. The weights and thresholds are hand-tuned constants at the top of `bot_suggestion.cpp`, not calibrated values. `get_alignment(origin, target)` combines known roles and accumulated karma, including Renegade alignment and the 3-player/free-for-all variants, into a single `player_alignment` (`enemy`, `maybe_enemy`, `friendly`, `neutral`). `maybe_enemy` is used when the target's side is uncertain but the origin should still lean hostile (for example a Sheriff or Deputy facing an unknown, karma-neutral player); each effect decides how to treat it. The helpers `evaluate_attack`, `evaluate_soft_attack`, and `evaluate_help` use that alignment to score candidate actions.
- **Scoring bot decisions.** Effect and equip handlers expose `evaluate` scores; some request interfaces expose `evaluate_*` functions for their corresponding choices. Higher scores are preferred when choosing among targets, while negative scores discourage a candidate without making it illegal. `evaluate_soft_attack` ignores HP and treats `enemy` and `maybe_enemy` alike; `evaluate_help` scores target alignment.

### 3.6 Other support elements

- **`expansion_set.h/.cpp`** — Bitset representation (`uint64_t`) of the set of expansions active in a match (`expansion_set`), with iterators, JSON (de)serialization, and string parsing (e.g. for CLI/config options).
- **`game_options.h/.cpp`** — Match options configurable from the lobby: active expansions, `max_players`, `character_choice`/`all_characters`/`only_base_characters`, `scenario_deck_size`, gameplay flags (`add_bots`, `quick_discard_all`, `auto_pick_predraw`, `prompt_target_immunity`, `allow_bot_rejoin`, `instant_initial_draw`), timers (`auto_resolve_timer`, `damage_timer`, `escape_timer`, `bot_play_timer`, scaled by `duration_coefficient`), and two seeds: `game_seed` (game RNG) and `bot_rng_seed` (bot RNG).
- **`game_update.h`** — Defines the "state update" (`game_update`) messages sent to the client to reflect every change (e.g. card drawn, damage taken, turn passed); these are JSON-serialized and queued via `game_net_manager::add_update`. A card's static data is not repeated in every update: `game_updates::add_card_data { order, data }` sends the full `card_data` of one card once, and every later update that needs it (`show_card`, `exchange_card`) carries only the card's `order`, which the client resolves against the data it has already received. The same applies to `unknown_cards` in `request_status`/`status_ready`: for each playable card (or modifier) that the receiving player cannot currently see, it lists `{card, order}`, so the client can build the play even though the card is face down. `preload_assets` lists only the sounds the match will use; card images are discovered by the client from the `add_card_data` updates.
- **`game_net.h/.cpp`** (`game_net_manager`) — Manages buffering of updates to send to clients (`m_updates`), the persistent game log for rejoins (`m_saved_log`), and the mapping between internal `player_ptr`s and network `user_id`s. `game_table::add_card` emits an `add_card_data` update for every card it creates, so the card data reaches every client before any update that mentions the card; the updates replayed to a joining spectator (`game::get_spectator_join_updates`) start with one `add_card_data` per card, in ascending `order`, followed by `preload_assets`. This file also holds the JSON serializers specific to the game protocol, such as the one that turns a `game_string` into its wire string (see `game_string.h` in §4).
- **`event_card_key.h`** — a key/identifier used across the event system.

---

## 4. Module `cards/` — The static "vtable" system

This is the most conceptually original module of the project: it defines **how an effect/target/rule is represented** so that it can be auto-generated by the YAML parser and resolved at runtime **without the overhead of virtual inheritance**.

| File | Contents |
|---|---|
| `card_defs.h` | Fundamental data structures: `card_sign` (suit+rank), `card_color_type`, `card_token_type` (cubes, gold, fame...), `player_role`, `pocket_type` (the possible "positions" of a card: hand, table, deck, discard, shop, train, feats...), `effect_holder`/`equip_holder`/`modifier_holder` (the type-erased polymorphic "wrappers"), `play_card_target` (an `std::any`-like wrapper for a generic target). |
| `vtables.h` | The actual **vtables**: structs such as `effect_vtable`, `equip_vtable`, `modifier_vtable`, `ruleset_vtable`, `targeting_vtable` — each a bundle of **function pointers** (`can_play`, `get_error`, `on_prompt`, `add_context`, `on_play`, etc.) plus a type-erased pointer to the handler's specific data (e.g. the numeric value of a `weapon(3)`). In `effect_vtable`, `get_error`, `on_prompt`, `evaluate`, `add_context`, and `on_play` each have one function pointer that accepts an erased target pointer and an `effect_target_type` tag (`none`, `player`, or `card`); `can_play` remains target-independent. The macros `DEFINE_EFFECT(NAME, Type)`, `DEFINE_EQUIP`, `DEFINE_MODIFIER`, `DEFINE_RULESET`, `DEFINE_TARGETING` register a template specialization (`effect_vtable_map<"name">`) linking the **string used in YAML** (e.g. `"bang"`, `"weapon"`, `"player"`) to the concrete C++ type implementing it — but by themselves they only *declare* that link (`static const effect_vtable value;`, with no definition); see below for where the definition actually gets built. The macros `GET_EFFECT(name)`/`TARGET_TYPE(name)`/etc. resolve the pointer to the corresponding vtable at compile time. |
| `vtable_build.h` | The template machinery that actually *builds* a vtable from a concrete C++ type, plus a build-time switch that controls where that construction gets emitted. For each kind (`effect`, `equip`, `modifier`, `ruleset`, `targeting`) it defines a `build_*_vtable<T>(name)` function that uses `requires`-based overload probing (the `TRY_RETURN` macro) to detect which member-function signatures a given type `T` implements (e.g. `can_play(origin_card, origin, ctx)` vs. `can_play(origin_card, origin)` vs. none at all, defaulting to `true`), and wraps whichever one exists into the vtable's uniform, type-erased function pointers. For effects, `with_target` switches on `effect_target_type` and calls the probe with zero extra arguments, a `player_ptr`, or a `card_ptr`, preserving the handler's target-specific overloads while sharing one vtable slot per hook. See the explanation below for how this gets wired to a single translation unit. |

| `card_effect.h` | The `target_args` namespace with the standard target arguments (`empty`, `player` with `player_filter_bitset`, `card` with `player_filter_bitset`+`card_filter_bitset`); the `event_equip` struct for standard handling of the equipment-disable event. |
| `effect_context.h` | `effect_context`: a heterogeneous container (a "bag" of contexts, see `contexts::*` in `card_defs.h`) that accumulates additional information while an effect is being built/played (e.g. which card is being played, which target was selected in a sub-step, whether it's a "repeat" or a forced play). Used to communicate state between chained effects (e.g. a modifier + the base effect). Some context variables can be serialized to the client. |
| `filter_enums.h` | Enumerations of the available player/card target filters (e.g. `alive`, `notself`, `reachable`, `range_1`) used as bitsets (`player_filter_bitset`, `card_filter_bitset`). |
| `game_enums.h` | General domain enumerations (e.g. `resolve_type`, `play_as`) referenced both by C++ code and by strings in the YAML (e.g. `resolve(resolve_type::resolve)`). |
| `game_events.h` | Declaration of the domain event types (the "event" structs consumed by `listener_map::call_event`), e.g. damage, draw, death, end-of-turn events. |
| `game_string.h` | `game_string`/`prompt_string`: localizable game strings with typed arguments (for error messages, prompts, logs — conceptually similar to `std::format` but serializable and translated client-side). Each argument is a number, a card or a player; a card argument stores the card's `order` (not its `id`), so the client can look up its name and sign in the card data it already holds. On the wire a `game_string` is a single JSON string: the format identifier followed by one `;`-separated entry per argument, each made of a type letter (`n` number, `c` card, `p` player) and its value — e.g. `LOG_PLAYED_CARD;c12;p3`. |
| `card_serial.h` | JSON (de)serialization of cards for the network protocol (a card's client-side representation). |
| `bang_cards.h` | Header declaring the static `bang_cards_t bang_cards` tables (populated by the generated `bang_cards.cpp` file), containing all decks (`deck`, `characters`, `goldrush`, `highnoon`, `stations`, `train`, `legends`, `feats`, `button_row`, `hidden`...) as arrays of `card_data`. |
| `card_fwd.h` | Forward declarations of shared types (`card_ptr`, `player_ptr`, `ruleset_ptr`, etc.) to reduce include dependencies. |

#### Effect target dispatch

The `effect_holder` overloads in `vtables.h` translate their typed C++ target into the shared effect-vtable call: no target passes `{nullptr, effect_target_type::none}`, a player target passes `{target, effect_target_type::player}`, and a card target passes `{target, effect_target_type::card}`. The vtable therefore has one slot per target-aware hook instead of separate `*_player` and `*_card` slots. In `vtable_build.h`, `with_target` uses the tag to recover the corresponding type before probing the handler's overloads. Existing handler APIs stay typed; for example, an effect can implement `on_play(origin_card, origin, player_ptr)` or `on_play(origin_card, origin, card_ptr)` and the matching overload is selected. For a targetless call, only overloads without a target argument are probed. This consolidates the vtable layout while keeping target type information at the handler boundary.

### The two-phase macro trick behind `vtable_build.h`

`DEFINE_EFFECT(bang, effect_bang)` (and its five siblings) is invoked once per card effect, inside that effect's own header — e.g. `effects/base/bang.h`. That header is `#include`d, directly or transitively, from dozens of different `.cpp` translation units across the codebase (any file that needs to reference the `bang` effect at all). A specialization like `effect_vtable_map<"bang">::value` is a single `static const` data member, though, and C++ only allows **one** definition of it across the entire linked program — so whatever expands `DEFINE_EFFECT(bang, ...)` into an actual initializer can only be allowed to fire in exactly one of those many translation units, not all of them.

The codebase solves this with a macro that's deliberately defined twice. In `vtables.h`, right where `DEFINE_EFFECT` is defined, `BUILD_EFFECT_VTABLE(name, type)` is first given an **empty** body:
```cpp
#define BUILD_EFFECT_VTABLE(name, type)
#define DEFINE_EFFECT(NAME, TYPE) \
    template<> struct effect_vtable_map<#NAME> { using type = TYPE; static const effect_vtable value; }; \
    BUILD_EFFECT_VTABLE(NAME, TYPE)
```
So ordinarily, `DEFINE_EFFECT` only *declares* the specialization (the `static const effect_vtable value;` member has no initializer here) — harmless to repeat across many translation units, since a declaration isn't a definition. `vtable_build.h`, however, forcibly redefines the same macro to something that actually builds and initializes it:
```cpp
#ifdef BUILD_EFFECT_VTABLE
#undef BUILD_EFFECT_VTABLE
#endif
#define BUILD_EFFECT_VTABLE(name, type) template<> const effect_vtable effect_vtable_map<#name>::value = build_effect_vtable<type>(#name);
```
Because C preprocessor macros expand using whatever definition is current *at the point of use*, any `DEFINE_EFFECT(...)` invocation that happens **after** `vtable_build.h` has been included in that translation unit will now also emit the real, program-wide definition — while the very same macro invocation, unchanged, in every *other* translation unit (where `vtable_build.h` was never included) still expands to just the harmless declaration.

This is only made to happen in exactly one place: the Python generator's `INCLUDE_FILENAMES` list (`config/parse_bang_cards.py`) fixes the include order at the top of the generated `bang_cards.cpp`:
```cpp
#include "cards/bang_cards.h"
#include "cards/vtable_build.h"     // (2) flips BUILD_*_VTABLE to the "real" version
#include "effects/effects.h"        // (3) transitively re-includes every DEFINE_EFFECT/DEFINE_EQUIP/...
#include "target_types/target_types.h"
```
`effects/effects.h` and `target_types/target_types.h` are the actual **collector headers** — they `#include` every single per-expansion `effects.h`, which in turn `#include`s every individual card header (`bang.h`, `beer.h`, ...). Because `vtable_build.h` is included *before* them, every `DEFINE_EFFECT`/`DEFINE_EQUIP`/`DEFINE_MODIFIER`/`DEFINE_RULESET`/`DEFINE_TARGETING` encountered while parsing those headers — i.e. literally every card effect, equip, modifier, ruleset, and target type in the entire project — gets its vtable actually *built* right there, in this one generated translation unit. Everywhere else in the codebase, the exact same headers only ever produce lightweight declarations, resolved at link time against the single definition living in `bang_cards.cpp`'s object file. The payoff is that the (fairly heavy) templated `build_*_vtable<T>` instantiation and the resulting static data exist exactly once in the whole build, no matter how many of the ~300 `.cpp` files include a given card's header.

### Requirement: handler methods must be `const`

Every handler struct registered with `DEFINE_EFFECT`, `DEFINE_EQUIP`, `DEFINE_MODIFIER`, `DEFINE_TARGETING` or `DEFINE_RULESET` is stored as immutable, shared data (`effect_value` / `target_value`) and reached through a `const` reference (`effect_cast<T>` in `vtable_build.h` returns `const T &`). The `requires`-probing in the `build_*_vtable` functions therefore only sees **`const` member functions**: a method declared without `const` is not callable on that reference, so the probe fails and the method is skipped.

```cpp
// Correct
struct effect_example {
    bool can_play(card_ptr origin_card, player_ptr origin) const;
    void on_play(card_ptr origin_card, player_ptr origin) const;
};

// Wrong: compiles, but vtable_build.h never picks these up
struct effect_example {
    bool can_play(card_ptr origin_card, player_ptr origin);
    void on_play(card_ptr origin_card, player_ptr origin);
};
```

The same applies to out-of-line definitions (`void effect_example::on_play(...) const { ... }`), since the qualifier is part of the signature.

What happens when `const` is missing depends on the kind of handler:

| Handler kind | Methods | Without `const` |
|---|---|---|
| `effect`, `equip`, `modifier` | all hooks (`can_play`, `get_error`, `on_prompt`, `add_context`, `on_play`, `on_enable`, `on_disable`, `on_enter`, `on_exit`, `valid_with_*`, ...) | **Silently skipped.** The vtable falls back to its default (e.g. `can_play` returns `true`, `get_error`/`on_prompt` return nothing, `on_play` does nothing). No compiler error or warning: the card just misses that behavior. |
| `targeting` | `get_error`, `on_prompt`, `add_context`, `on_play` (mandatory) | Hard compile error, because these are called unconditionally. |
| `targeting` | `get_args`, `is_possible`, `random_target` (optional) | **Silently skipped**: `random_target` falls back to a random pick from `possible_targets`, `get_args` is not serialized. |

If a card seems to ignore one of its hooks (a missing prompt, a `can_play` that never rejects, an equip that never registers its listener), check for a missing `const` first.

Handlers cannot hold mutable per-game state: state that changes during a game belongs in the game itself (`request_base` subclasses, listeners registered with `add_listener`, `effect_context`), not in the handler struct.

### How it all fits together (a concrete example)

Take the BANG! card defined in YAML (`config/sets/base.yml`):
```yaml
effects:
  - banglimit
  - bangcard player alive reachable notself
```

The Python generator (`parse_bang_cards.py`) translates this line into a C++ entry like:
```cpp
effect_holder{
    type = GET_EFFECT(bangcard),
    effect_value = EFFECT_VALUE(bangcard)(...),
    target = TARGET_TYPE(player),
    target_value = TARGET_VALUE(player)({ player_filter = {alive, reachable, notself} })
}
```
`GET_EFFECT(bangcard)` resolves, at compile time, to the pointer to `effect_vtable_map<"bangcard">::value`, whose concrete implementation lives in `src/effects/base/bang.cpp` (a struct registered with `DEFINE_EFFECT(bangcard, ...)`). `TARGET_TYPE(player)` similarly resolves the "player" target implementation in `src/target_types/base/player.cpp`. At runtime, when the engine needs to check whether the card is playable or apply its effect, it calls the vtable's function pointers, passing `effect_value`/`target_value` as context — no `virtual`, no `dynamic_cast`, everything resolved through a single indirection.

### Modifiers: a card that has to be played together with another one

Alongside `effects`/`responses`/`equip_effects`, every `card_data` carries two more, optional slots: `modifier` and `modifier_response` (each a `modifier_holder`, pointing at a `modifier_vtable`). A card with one of these set isn't a complete action by itself — the engine requires it to be immediately followed by a compatible card, and treats the two (or more) as a single combined play.

The real example is *Aim* (`effects/valleyofshadows/aim.cpp`, already used in the card-creation guide's stacking-effects case): "play this before a Bang!, and that Bang! deals +1 damage." Its YAML just says:
```yaml
- name: AIM
  modifier: bangmod
  effects:
    - aim
```
`bangmod` isn't specific to Aim — it's a generic, reusable modifier defined once in `effects/base/bang.h`, meaning "whatever comes after this must be a Bang!-like card":
```cpp
struct modifier_bangmod {
    bool valid_with_equip(card_ptr origin_card, player_ptr origin, card_ptr target_card) const {
        return false;                              // never compatible with equip cards
    }
    bool valid_with_modifier(card_ptr origin_card, player_ptr origin, card_ptr target_card) const;  // true if target_card is also tagged bangmod (stacking)
    bool valid_with_card(card_ptr origin_card, player_ptr origin, card_ptr target_card) const;       // true if target_card is a real Bang! (or play_as_bang)
};
DEFINE_MODIFIER(bangmod, modifier_bangmod)
```
A `modifier_vtable` only really has two operations, both visible in `card_defs.h`'s `modifier_holder`:
- **`add_context(origin_card, origin, ctx)`** — runs when the modifier is applied, letting it inject whatever it needs into the shared `effect_context` for the rest of the chain. The wrapper in `vtables.h` always also records `contexts::modifier_card{origin_card}` here, regardless of what the specific modifier does, so downstream code can always tell a modifier preceded the current play.
- **`get_error(origin_card, origin, target_card, ctx)`** — asks whether a specific candidate `target_card` is a legal thing to play next. `build_modifier_vtable` (`vtable_build.h`) doesn't call a single flat function for this: it probes the type for up to three different overloads and picks based on what the candidate actually is — `valid_with_equip` if `target_card` is an equip card, `valid_with_modifier` if `target_card` is *itself* another modifier (i.e. the player is stacking a second modifier before the real card), or `valid_with_card` for the ordinary case — falling back to a custom `get_error` override for anything bespoke that doesn't fit the three-way split.

A `game_action` sent by the client, accordingly, is never just "one card + targets": it's `{ card, effect_list, targets, modifiers: [{card, effect_list, targets}, ...] }` — zero or more modifier plays, in order, followed by one terminal card (with its own `effect_list`, exactly like each modifier has its own). `play_verify.cpp::verify_modifiers` is what walks this chain:
1. For each modifier in order, it calls `add_context` and validates that modifier's own targets and base playability (modifiers can have targets of their own, and can be disabled/blocked like any other card).
2. It then figures out which effect-list the *terminal* card must belong to (an equip card forces `equip_effects`; if the terminal card is itself a modifier with nothing queued after it, the whole action is rejected with `ERROR_CARD_IS_MODIFIER` — a chain can never end on an unresolved modifier).
3. It re-walks the chain a second time, calling every modifier's `get_error` against the terminal card **and** against every modifier that comes after it — so with two stacked modifiers, each has to separately approve of the other *and* of the final card, not just of the end result.

Execution (`verify_and_play`) then runs the modifiers' own effects first, strictly in order (e.g. *Aim*'s `on_play`, registering the temporary `apply_bang_modifier` listener from the stacking-effects example), and only afterwards the terminal card's own effect or equip — so by the time the Bang! actually resolves, Aim's bonus is already wired into the shared request. Everything here — the chain, the pairwise compatibility, the ordering — is generic; nothing about *Bang!* or *Aim* specifically is hard-coded into `play_verify.cpp` itself.

**A second, structurally different example is Gold Rush's "choice" cards** — *Bottle* and *Pardner*, each a single physical card that can act as any one of three different effects, chosen at play time. *Bottle* plays as Panic!, Beer, or Bang! (the player's choice); *Pardner* plays as General Store, Duel, or Cat Balou. Unlike `bangmod` (which restricts the *kind* of card that follows), this modifier restricts *which hidden option* is allowed to follow — and the link between a menu card and its options is a shared tag value, not a card-type check:
```yaml
- count: 3
  name: BOTTLE
  color: brown
  modifier: card_choice

hidden:
  - name: BOTTLE_PANIC
    effects: [card_choice, steal random_if_hand_card range_1]
    tags: [card_choice(1)]
  - name: BOTTLE_BEER
    effects: [card_choice, heal]
    tags: [card_choice(1)]
  - name: BOTTLE_BANG
    effects: [card_choice, bang player alive reachable notself]
    tags: [card_choice(1)]
```
```cpp
struct modifier_card_choice {
    bool valid_with_card(card_ptr origin_card, player_ptr origin, card_ptr target_card) const {
        return target_card->pocket == pocket_type::hidden_deck
            && target_card->get_tag_value(tag_type::card_choice) == origin_card->get_tag_value(tag_type::card_choice);
    }
    void add_context(card_ptr origin_card, player_ptr origin, effect_context &ctx) const {
        ctx.add(contexts::card_choice{ origin_card });
    }
};
DEFINE_MODIFIER(card_choice, modifier_card_choice)
```
Every option (`BOTTLE_PANIC`/`BOTTLE_BEER`/`BOTTLE_BANG`) is itself a hidden pseudo-card whose own first effect is `card_choice` again — this time registered as an ordinary *effect*, not a modifier (`DEFINE_EFFECT(card_choice, effect_card_choice)` alongside the `DEFINE_MODIFIER`, reusing the same name for two different vtables). Its `can_play` is the other half of the same check: it looks for the `contexts::card_choice` entry left behind by `add_context`, and only allows itself to be played if its own `card_choice` tag value matches the modifier that came before it. So `tag_type::card_choice`'s *value* (1 for Bottle's three options, 2 for Pardner's) is doing the same job `tag_type::bangcard` does for `bangmod` — a shared vocabulary a modifier and its valid follow-ups both check — just grouped by an arbitrary number instead of a single fixed tag, which is what lets several unrelated hidden-card groups (Bottle's three options vs. Pardner's three) reuse the exact same modifier and effect without colliding with each other

### `effect_context`: passing information across a chain of effects

`effect_context` (`cards/effect_context.h`) is the mechanism for letting an **effect communicate with other effects that follow it**, or more generally letting any two steps of the same play — which may be entirely separate `DEFINE_EFFECT`/`DEFINE_MODIFIER`/`DEFINE_TARGETING` registrations — pass information to each other without a direct function-call relationship. It's a `std::vector<context_entry>` under the hood: `ctx.add(SomeStruct{...})` appends a type-erased entry, and `ctx.get<T>()`/`ctx.get_all<T>()`/`ctx.contains<T>()` read them back by type. Context types themselves need no registration — they're plain structs, defined either centrally (`cards::contexts` in `card_defs.h`, for generic ones like `selected_card`/`selected_player`, automatically populated by the base target types on every pick) or declared right alongside whatever mechanic first needs a new one (e.g. `contexts::ignore_distances` lives in `effects/armedanddangerous/belltower.h`, next to the modifier that adds it) — the same "just declare it" discoverability convention as a new event type in Case 12.

Most context entries are purely internal to a single resolution and never need to leave the server. Whether one does is controlled by a single opt-in marker, `struct serialize_context{};`, nested inside the context type:
```cpp
if constexpr (requires { typename T::serialize_context; }) {
    return [](const context_entry &self, json::string_writer &writer) {
        auto key = reflect::type_name<T>();          // the JSON key is the C++ type name itself
        writer.Key(key.data(), key.size());
        if constexpr (std::is_empty_v<T>) {
            writer.Bool(true);                         // a bare flag — just "present"
        } else {
            json::serialize(self.get<T>(), writer);    // an actual value (e.g. a card_ptr → CardId)
        }
    };
}
return nullptr;   // no serialize_context marker → this entry is never serialized at all
```
`effect_context::serialize()` — the function that produces the JSON `context` field a `PlayableCardInfo` carries to the client — skips every entry whose function pointer came back `nullptr`. So by default a context type is server-only bookkeeping; adding `serialize_context` is how one opts *out* of that default and says "the client needs to see this." That's exactly the mechanism behind the frontend's `getModifierContext(selector, 'card_choice')`/`'forced_play'` calls described in the card-creation guide and the frontend doc: `contexts::card_choice` and `contexts::forced_play` both carry the marker specifically so the client can read them off `PlayableCardInfo.context`, while the far more common case — `selected_card`, `equip_target`, `playing_card` — carries no marker and stays entirely server-side, since the client already knows what it selected without being told again. One more detail worth knowing: the JSON key itself comes from `reflect::type_name<T>()` — the same compile-time reflection library behind the event system (Case 12), reused here to derive a wire-format key from a type instead of enumerating a struct's fields.

---

## 5. Module `effects/` — Per-expansion effect implementation

Contains the concrete implementation of **every single effect/equipment/expansion rule** referenced in the YAML files, organized into one subfolder per expansion, each with its own `CMakeLists.txt` and a collector `effects.h` header. The shape they all share is the important part, using `base/` — the foundational one, containing the core game's cards and general mechanics — as the concrete reference:

`base/` implements the core cards (`bang.cpp`, `beer.cpp`, `missed.cpp`, `duel.cpp`, `dynamite.cpp`, `jail.cpp`, `mustang.cpp`, `scope.cpp`...), the base characters (`bart_cassidy`, `black_jack`, `kit_carlson`, `lucky_duke`, `slab_the_killer`...), and general mechanics with no card of their own (`damage.cpp`, `death.cpp`, `draw.cpp`, `draw_check.cpp`, `heal.cpp`, `equip.cpp`, `steal_destroy.cpp`, `requests.cpp`, `resolve.cpp`, `max_usages.cpp`, `card_choice.cpp`...). Every other expansion folder follows the exact same internal shape — one `.h`/`.cpp` pair per card or mechanic, plus its own `effects.h` collector and `CMakeLists.txt` — just scoped to whatever that expansion adds: new characters, new equipment, new one-off mechanics (a rotating-turn system, a token type, a train), and so on.

Each `.cpp`/`.h` file in these folders typically defines:
1. A small struct representing the effect's **data** (e.g. `struct effect_weapon { int range; };` for a weapon with parametrized range).
2. `const` member functions implementing the behavior (`can_play`, `on_play`, `get_error`, `on_prompt`...). They **must** be `const`, otherwise `vtable_build.h` does not detect them (see *Requirement: handler methods must be `const`* in section 4).
3. A `DEFINE_EFFECT(yaml_name, StructType)` macro (or `DEFINE_EQUIP`/`DEFINE_MODIFIER`/`DEFINE_RULESET`) registering the name↔type link, making it visible to `GET_EFFECT(yaml_name)` used by the YAML-generated code.

Many expansion folders also carry a `ruleset.h`/`ruleset.cpp` pair implementing the `ruleset_vtable`: the logic applied **when an entire expansion is activated** in a match (e.g. preparing additional decks, adding starting tokens, validating compatibility with other expansions via `is_valid_with`) — see the modifiers section above and the card-creation and expansion-addition guides for the detailed mechanics of how all of this fits together.

---

## 6. Module `target_types/` — Target-type implementation

Conceptually parallel to `effects/`, but for the "who/what can be the target of an effect" part — organized the same way, one subfolder per expansion. The foundational ones live in `base/` and are worth knowing concretely, since most target types elsewhere either compose these or follow the same shape:

| Key file | Role |
|---|---|
| `base/none.h` | The "empty" target (an effect with no target, e.g. drawing cards for yourself). |
| `base/player.h/.cpp` | A single-player target, with a filter (`player_filter_bitset`) applied via `filters.h`. |
| `base/players.h/.cpp` | A multi-target over all players satisfying a filter (e.g. "all alive players" for Indians!/Gatling). |
| `base/card.h/.cpp` | A single-card target (in hand or on the table) with a combined player+card filter. |
| `base/cards.h/.cpp` | A multi-card target. |
| `base/random_if_hand_card.h` | A variant: if the target is a card in hand, a random one is chosen (to respect the "you can't see others' hand cards" rule — e.g. *Panic!*/*Cat Balou*). |

Beyond `base/`, expansions add target types either for genuinely new shapes (e.g. *Valley of Shadows*' `adjacent_players`, restricted to two players adjacent to *each other* rather than to the origin, used by *Fanning*) or for a whole family of targets around one new mechanic (e.g. *Armed & Dangerous*' `cube_slot`/`select_cubes*`/`player_per_cube`/`move_cube_slot`, all built around the cube-token mechanic that expansion introduces) — see the card-creation guide's dedicated case (and its worked examples) for exactly how a new one gets built, including when it's worth inheriting from an existing one like `cards`/`max_cards` rather than starting from scratch.

Each implementation registers, via `DEFINE_TARGETING(yaml_name, StructType)`, the corresponding `targeting_vtable`, which provides: deserialization of the target chosen by the client (`deserialize_target`), enumeration of possible targets for AI/validation (`possible_targets`, a C++23 `std::generator`), random choice (`random_target`), validation (`get_error`), confirmation messaging (`on_prompt`), and execution (`on_play`).

---

## 7. Module `config/` — Card data and code generation

This module **contains no game logic**, only the **declarative data** and the tools to turn it into C++ code at build time.

| File/folder | Role |
|---|---|
| `sets/*.yml` | One YAML file per expansion (`base.yml`, plus one for each expansion registered in `bang_cards.yml` below). Each file lists cards split by deck (`main_deck`, `character`, `button_row`, `hidden`, `station`, `train`, `feats`, etc.), with fields such as `name`, `signs` (suit/rank), `image`, `color`, `effects`, `responses`, `equip`, `equip_effects`, `tags`, `expansion`. |
| `bang_cards.yml` | The "index" file listing which expansion YAML files to include/combine in the build (read by `parse_bang_cards.py` via a custom `!include`, see `yaml_custom.py`). |
| `bot_info.yml` | Configuration of bot AI heuristics (in-play/response preference rules, thresholds for random attempts). |
| `bot_propics/*.png` | A set of default avatar images used by bots. |
| `parse_bang_cards.py` | The main script: reads the YAML files (functions `parse_effects`, `parse_equips`, `parse_tags`, `parse_modifier`, `parse_expansions`, `parse_sign`), validates them with regular expressions (extracting effect type, parenthesized parameters, player/card filters separated by `|`), and produces a `CppObject` representing the entire data table (`bang_cards_t bang_cards`). The `merge_cards` function merges cards from all expansions into a single structure, annotating each card with its originating expansion. `parse_file` maps each logical "deck" (`Deck`) to its expansion strategy: e.g. `get_main_deck_cards` duplicates a card for every suit/rank listed in `signs`, `get_goldrush_cards` repeats it `count` times, `get_legends_cards` renames it with a `LEGEND_` prefix. |
| `cpp_generator.py` | A support library for generating C++ code from Python structures (`CppObject`, `CppEnum`, `CppLiteral`, `CppStatic`, `CppStaticMap`, `CppDeclaration`, `print_cpp_file`): abstracts "pretty-printing" of nested C++ aggregate initializers, fully-qualified enums, static maps (`static_map`), pointers to static data, etc. |
| `parse_bots.py` | An analogous parser for `bot_info.yml`, generating the C++ bot-rule table. |
| `yaml_custom.py` | Extensions to the standard YAML parser: registers a custom `!include` tag (`yaml.add_constructor("!include", yaml_include, Loader=yaml.SafeLoader)`) that loads and parses another YAML file in place, sharing anchors with the including document — this is what lets `bang_cards.yml` compose every expansion's file into one document. |

**CMake integration**: `src/config/CMakeLists.txt` invokes both generators directly via `add_custom_command` — `python parse_bang_cards.py bang_cards.yml bang_cards.cpp` and `python parse_bots.py bot_info.yml bot_info.cpp` — producing `bang_cards.cpp`/`bot_info.cpp` as build outputs, each depending on its YAML inputs and the generator scripts themselves so a change to any of them retriggers generation. Both generated files are compiled into their own object libraries (`bang_cards_obj`, `bot_info_obj`) and linked into `bangserver`, so the `bang_cards`/`bot_info` tables are available as native C++ symbols with no YAML parsing at runtime on the production server.

---

## 8. Module `utils/` — Generic utility library

Reusable components independent of the "Bang!" domain, used across all other modules:

| File | Purpose |
|---|---|
| `enum_bitset.h` | A strongly-typed bitset over an `enum class` (used everywhere for flags: `player_flags`, `game_flags`, `player_filter_bitset`...). |
| `enum_map.h` | An enum-indexed associative array (used for `token_map`: token quantities per type). |
| `enums.h` | Support functions on enums: to/from string conversion (`enums::from_string`), iteration, `is_between`. |
| `fixed_string.h` | A constant string usable as a **template parameter** (C++20 NTTP), underpinning the `effect_vtable_map<utils::fixed_string Name>` mechanism that binds YAML names to C++ types. |
| `function_ref.h` | A lightweight, non-owning reference to a function (an allocation-free alternative to `std::function`). |
| `json_serial.h` | A generic JSON (de)serialization framework based on compile-time reflection (`serializer<T>`, `deserializer<T>`), used for all network messages and state updates. |
| `parse_string.h` | Generic string→type parsing (`string_parser<T>`), used e.g. for `expansion_set` and `game_options::set_option`. |
| `int_set.h` | An efficient set of small integers (bitset). |
| `nullable.h` | A wrapper for optional values with custom semantics. |
| `random_element.h` | Extraction of a uniformly random element from a range, throwing a plain `std::runtime_error` if the range is empty; used by several card effects that need a random pick from a non-empty collection. |
| `range_utils.h` / `ranges_concat.h` | Extensions to C++20/23 ranges (e.g. `rotate_range` used in `game_table::range_all_players`, concatenation of heterogeneous ranges). |
| `stable_queue.h` | A **stable** priority queue (preserves insertion order for equal priority) — used by `request_queue`. |
| `static_map.h` | A compile-time-built map (`static_map_view`), used for card `tag_map`s. |
| `tsqueue.h` | A thread-safe queue — used in `net/wsserver.h` as `utils::tsqueue<message_type> m_message_queue`, the queue of incoming raw messages (`client_handle` + `connected`/`disconnected`/raw string) handed off between the network I/O thread and the main tick loop. |
| `type_name.h` | Compile-time type-name introspection (debug/log). |
| `visit_indexed.h` | Support for `std::visit` with the index of the active alternative. |
| `sqlite3_wrapper.h` | A minimal RAII wrapper around SQLite3, used by `net/tracking.cpp`. |
| `base64.h` | Base64 encoding/decoding — used in `net/image_pixels.cpp`'s `image_from_png_data_url` to decode a `data:image/png;base64,...` URL (the format a user's uploaded profile picture arrives in) back into raw PNG bytes. |
| `misc.h` | Miscellaneous utilities not otherwise categorized. |

---

## 9. End-to-end flow: from YAML to network packet

To clarify how all the modules collaborate, here is the complete path of a single game action:

1. **Data definition** — The `BANG` card is described in `config/sets/base.yml` with `effects: [banglimit, "bangcard player alive reachable notself"]`.
2. **Code generation** — `parse_bang_cards.py` (using `cpp_generator.py`) translates this line into a static `effect_holder` initialization inside `bang_cards.cpp`, referencing `GET_EFFECT(bangcard)` and `TARGET_TYPE(player)`.
3. **Implementation** — `effects/base/bang.cpp` defines the struct implementing the effect (damage, animation, "Missed!" response request) and registers it with `DEFINE_EFFECT(bangcard, ...)`. `target_types/base/player.cpp` implements the player-target validation/selection logic.
4. **Runtime — proposed action** — The client sends `client_messages::game_action` (JSON) → `net::game_manager::handle_message` forwards it to `game::handle_game_action` (`game/game_net.cpp`).
5. **Verification** — `play_verify.cpp` deserializes the target (`targeting_vtable::deserialize_target`), checks the filters (`filters.cpp`) and conditions (`effect_vtable::can_play`/`get_error`).
6. **Execution** — If valid, `effect_vtable::on_play` applies the effect (e.g. queuing a `request_base` representing "the target must respond with Missed!" in the `request_queue`). Any other card with a registered listener on an event this triggers (`listener_map::call_event`) reacts at that point too (e.g. *Bart Cassidy*'s passive `on_hit` listener, drawing him cards if the Bang! actually connects).
7. **Notification** — Every change is recorded via `game_net_manager::add_update`, JSON-serialized and distributed to the relevant clients (`update_target`, a `player_set` filtering who should receive the update — useful for hiding information, e.g. which card another player drew in certain modes).
8. **Bot cycle** — If the turn or response falls to a bot, `bot_ai.cpp` automatically generates and verifies a plausible action following the same validation path (`verify_and_play`), guaranteeing that bots follow exactly the same rules as human players.

---

## 10. Build system

- **CMake ≥ 3.16**, **C++23** standard required.
- Minimal external dependencies, some vendored under `external/` (`rapidjson`, `uwebsockets`, a `reflect` library for the compile-time reflection used by the event/JSON system) and others resolved from the system (`libuv`, `cxxopts`, `libpng`, `SQLite3`).
- Each submodule (`net`, `game`, `cards` implicitly, `effects/<expansion>`, `target_types/<expansion>`, `config`) has its own `CMakeLists.txt`, aggregated by `src/CMakeLists.txt`.
- The Python scripts in `config/` require `PyYAML` and `Pillow` and run as part of the pre-compilation code-generation step.
- The final executable (`bangserver`/`bang-server`) links everything together via `banglibs` (a common interface for the external libraries).
