# Slay the Scarlet: code map

A map of the source as of 2026-12-19 (v0.9.2 and the changes after it): what each file and each block
of code is for, and how they call each other. Section 3 follows the code through what a player does;
sections 4 and 5 go file by file. Function names are as in the source, so Ctrl+Shift+F finds them.

Viewing: VS Code's Markdown preview (Ctrl+Shift+V) shows the text and tables. The diagrams need the
"Markdown Preview Mermaid Support" extension; without it they show as code, which still reads top to
bottom.

## Contents

1. [The big picture](#1-the-big-picture)
2. [Ideas the whole mod is built on](#2-ideas-the-whole-mod-is-built-on)
3. Flows
   - [3.1 Start-up](#31-start-up)
   - [3.2 Every frame: input and drawing](#32-every-frame-input-and-drawing)
   - [3.3 The screens and how they lead to each other](#33-the-screens-and-how-they-lead-to-each-other)
   - [3.4 Opening a character, and the draft](#34-opening-a-character-and-the-draft)
   - [3.5 The run deck in the game](#35-the-run-deck-in-the-game)
   - [3.6 A match and its reward](#36-a-match-and-its-reward)
   - [3.7 Online: the win quote, a skipped screen, and sharing changes](#37-online-the-win-quote-a-skipped-screen-and-sharing-changes)
   - [3.8 Online: the handshake and delivering deck changes](#38-online-the-handshake-and-delivering-deck-changes)
   - [3.9 Spectators](#39-spectators)
   - [3.10 Settings, and runs made under other rules](#310-settings-and-runs-made-under-other-rules)
   - [3.11 Files on disk](#311-files-on-disk)
   - [3.12 Smaller flows: score, gallery, sounds, text](#312-smaller-flows-score-gallery-sounds-text)
4. [File reference: core/](#4-file-reference-core)
5. [File reference: mod/](#5-file-reference-mod)
6. [Tests, data, and tools](#6-tests-data-and-tools)
7. [Where to look when...](#7-where-to-look-when)

---

## 1. The big picture

The game calls the mod through hooks: main.cpp swaps the game's own per-frame functions (each scene's
"process" and "render") for the mod's, which do their work and then call the game's. Everything else
hangs off those hooks.

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    GAME["The game (th123.exe v1.10a)<br/>scenes: title, character select, battle,<br/>the screen after a match, online scenes"]
    MAIN["mod/main.cpp<br/>scene hooks and DLL entry points"]
    MATCH["mod/run/match.cpp<br/>notices finished matches"]
    DECK["mod/run/run_deck.cpp<br/>run deck in a deck slot, players, state.txt"]
    DATA["mod/run/run_data.cpp<br/>card table, settings, run saves"]
    SCREENS["mod/screens/<br/>the mod's own screens"]
    NET["mod/net/<br/>netlog, peers, spectator"]
    SHARED["mod/ top level<br/>log, text, card_text, card_sounds, embedded"]
    CORE["core/<br/>portable C: rules, decks, offers, runs,<br/>settings, save formats"]
    FILES["Files: settings.ini, runs/.../run_NN.sav,<br/>state.txt, sts.log"]
    EMBED["Built into the DLL: cards.csv, rarity.csv,<br/>card_sounds.csv, lang/ja.txt"]

    GAME -->|"each frame"| MAIN
    GAME -->|"sendto / recvfrom"| NET
    MAIN --> MATCH
    MAIN --> SCREENS
    MAIN --> NET
    MATCH --> SCREENS
    MATCH --> DECK
    SCREENS --> DECK
    SCREENS --> DATA
    SCREENS --> SHARED
    NET --> DECK
    NET --> SCREENS
    DECK --> DATA
    DATA --> CORE
    SCREENS --> CORE
    DECK --> CORE
    NET --> CORE
    DATA --> FILES
    DECK --> FILES
    SHARED --> EMBED
    DATA --> EMBED
```

The layers, top to bottom:

| Layer | Folder | Job |
|---|---|---|
| Hooks | `mod/main.cpp` | Puts the mod into the game's frame loop. Decides, each frame, whether the mod's screen or the game's runs. |
| Matches and the run deck | `mod/run/` | Notices which matches were played with a run deck and how they ended. Writes the run deck into a real deck slot and keeps it there. Loads and saves run data. |
| Screens | `mod/screens/` | Every screen the mod draws: character menu, draft, deck, rewards, rules, settings, score, gallery, Deck changes. |
| Network | `mod/net/` | Watches the game's packets, runs the mod's handshake, delivers deck changes between machines, and draws a spectator's views. Never changes the game's packets. |
| Shared helpers | `mod/*.cpp` | Log, translations, card names, card sounds, data files built into the DLL. |
| Core | `core/` | All the rules, with no game or Windows code. Unit-tested on its own. |

---

## 2. Ideas the whole mod is built on

Knowing these makes the rest of the code easier to follow.

- **One screen at a time: `g_state`.** The mod's screen is a state machine. `g_state` (in
  `screen.cpp`) says which screen is open, `ST_CLOSED` when none is. Input goes to the open screen's
  `on_..._event` function, and drawing to its `..._rebuild` and `..._draw` functions. Each screen file
  owns those three for its states.
- **Rebuild only when something changed: `g_dirty`.** Text is laid out once into labels
  (`add_label` and friends in `screen_draw.cpp`) when `g_dirty` is set, then drawn every frame. Any
  code that changes what a screen shows sets `g_dirty = 1`.
- **Two players, one set of globals: `select_player`.** Player 1 and (in local VS) player 2 each have
  their own runs, run deck, and state.txt. Rather than pass a player everywhere, `run_deck.cpp` keeps
  the selected player's values in its globals and `select_player(n)` swaps them in and out. Code that
  acts for both players loops: select each, do the work, select the original again.
- **`g_run` is the run on screen.** It is the run the screens are looking at, loaded from its save
  when a character is opened or a reward starts. Every change to it is followed by `save_run()`.
- **The run deck goes in a real deck slot.** The mod never hooks how a deck is loaded. It writes the
  run deck's cards into one of the player's four deck slots in memory (the `[run] deck` setting), and
  remembers the real deck to put back. Whatever the game then sends online is the run deck, so both
  machines agree.
- **Core is pure.** `core/` takes everything as arguments and returns results: no globals, no game,
  no Windows. The mod's job is to call it with the right data and show the result. Anything that could
  affect a match uses integer maths and seeded random numbers (`rng.c`).
- **Nothing blocks.** Every animation, timer, sound, and network wait is a counter advanced once a
  frame by a `..._tick` function, so the game's network keeps running.
- **Threads.** Scene hooks and screens run on the game's main thread. The network hooks
  (`hook_sendto`, `hook_recvfrom`) run on the game's network thread, so `netlog.cpp`, `peers.cpp`, and
  `spectator.cpp` guard their shared data with critical sections.

---

## 3.1 Start-up

```mermaid
%%{init: {'theme': 'dark'}}%%
sequenceDiagram
    participant Loader as SWRSToys
    participant Main as main.cpp
    participant Net as netlog / peers / spectator
    participant Data as run_data.cpp
    participant Deck as run_deck.cpp
    participant Peers as peers.cpp

    Loader->>Main: CheckVersion(hash) - refuses any exe but v1.10a
    Loader->>Main: Initialize(module)
    Main->>Main: screen_set_dir, log_init (sts.log)
    Main->>Main: observer.txt beside the DLL? then log-only
    Main->>Main: TamperDword each scene vtable (title, select, battle, result, online scenes)
    Main->>Net: netlog_install - spectator_install, peers_install, swaps sendto/recvfrom
    Note over Main: first title frame
    Main->>Main: on_title_process - install_connect_hooks (network menu, outermost)
    Main->>Data: load_data (once) - cards, rarity, settings.ini, checks
    Main->>Peers: peers_set_settings(hashes) - for the handshake
    Main->>Deck: deck_on_title_frame - players_on_title_frame
    Deck->>Deck: profile changed? forget_player
    Deck->>Deck: resume_active_run per player - state.txt names the run in use
    Deck->>Deck: activate_run_deck - its deck back in the slot
```

- `CheckVersion` and `Initialize` are the two functions SWRSToys looks for (`main.cpp`).
- `load_data` (`run_data.cpp`) runs once. It parses the card table and rarities from the DLL's own
  resources (`embedded_data`), reads `settings.ini`, validates it (`sts_settings_validate`,
  `offers_off_screen`, `sts_run_check_starters`), and forces compatible-mode rules
  (`sts_settings_force_compatible`). On failure `g_error` holds why and `g_data_ok` stays 0.
- `resume_active_run` (`run_deck.cpp`) reads `state.txt`. If it names a run, that run is loaded and
  validated. A run whose rules changed is set aside as `rules_changed_character()` rather than lost. A
  run with an offer still waiting calls `match_owe_waiting_reward` so its offer comes back up.

---

## 3.2 Every frame: input and drawing

Which hook drives the screen depends on the scene:

| Scene | Process hook | Render hook | Notes |
|---|---|---|---|
| Title | `on_title_process`: F7 or the Use Card button opens the screen (`screen_open`); while open, `screen_update` reads input and the game's menu sees blanked input | `on_title_render`: `screen_render(0)` over the title, or `screen_render_title_hint` | Only from the bare main menu |
| Character select (offline) | `on_select_process`: while open, `screen_update`, and the scene is paused by returning `g_select_stay` | `on_select_render` | `g_wait_for_release` stops the closing press from also picking a character |
| The screen after a match (`CMenuEnd`) | `on_result_process`: rewards start here; while open, `screen_update` | `on_result_render`: `screen_render(1)`, opaque | The game's unlock list is never shown during a run |
| Network menu after a disconnect | `on_connect_process` | `on_connect_render` | Swaps the menu's vtable so other mods' network-menu code pauses too |
| Spectator loading | (logging only) | `on_LoadingWatch_render`: `screen_watch_render` | No input |

Inside the screen, one frame looks like this:

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    U["screen_update(input)<br/>screen.cpp"] --> T1["run_tick<br/>animations, reward clock, deck timer"]
    U --> T2["choose_tick<br/>random character roulette"]
    U --> T3["opponent_tick<br/>waiting for the opponent's change"]
    U --> T4["card_sounds_tick<br/>plays sounds that are due"]
    U --> TE{"text box open?<br/>text_entry_key"}
    TE -->|yes| TEU["text_entry_update<br/>settings_screen.cpp"]
    TE -->|no| LP["screen_light_prompts<br/>lights held keys' prompts"]
    LP --> EV["handle_event(EV_...)<br/>one per direction and button"]
    EV --> DISPATCH{"g_state"}
    DISPATCH --> E1["on_choose_event"]
    DISPATCH --> E2["on_run_event"]
    DISPATCH --> E3["on_rules_event / on_rules_restore_event"]
    DISPATCH --> E4["on_settings_event / on_settings_confirm_event"]
    DISPATCH --> E5["on_score_event"]
    DISPATCH --> E6["on_gallery_event"]
    DISPATCH --> E7["on_opponent_event"]
    U --> CS["card_sounds_follow_offers"]

    R["screen_render(opaque)<br/>screen_draw.cpp"] --> D{"g_dirty?"}
    D -->|yes| RB["rebuild: labels for g_state<br/>choose_rebuild, run_rebuild, rules_rebuild,<br/>score_rebuild, settings_rebuild,<br/>gallery_rebuild, changes_rebuild<br/>then the clocks and g_error"]
    D -->|no| BG
    RB --> BG["draw_background"]
    BG --> PARTS["draw_screen_parts: cursor, card images, scrollbars<br/>choose_draw, run_draw, rules_draw, score_draw,<br/>settings_draw, gallery_draw, changes_draw"]
    PARTS --> LABELS["draw every label, then skill input images"]
```

Buttons map to events in `screen_update`: Melee is `EV_CONFIRM`, Weak Shot or Esc is `EV_CANCEL`,
Strong Shot is `EV_ALT`, Dash is `EV_TOGGLE`, and Use Card is `EV_CARD`. Held directions repeat
through `repeats_while_held`.

---

## 3.3 The screens and how they lead to each other

```mermaid
%%{init: {'theme': 'dark'}}%%
stateDiagram-v2
    direction LR
    [*] --> ST_CLOSED
    ST_CLOSED --> ST_CHOOSE : F7 or Use Card on the title (screen_open)
    ST_CHOOSE --> ST_DRAFT : open a character, draft phase
    ST_CHOOSE --> ST_DECK : open a character, ready
    ST_CHOOSE --> ST_REWARD : open a character, offers waiting
    ST_CHOOSE --> ST_SCORE : open a finished run
    ST_CHOOSE --> ST_RULES : run made under other rules
    ST_CHOOSE --> ST_ASK_END : open a run that is asking whether it is over
    ST_CHOOSE --> ST_SCORE : end a run with results (Strong Shot twice)
    ST_CHOOSE --> ST_SETTINGS : Settings
    ST_CHOOSE --> ST_GALLERY_KINDS : Gallery
    ST_CHOOSE --> ST_CLOSED : cancel

    ST_DRAFT --> ST_DRAFT : pick, more picks left
    ST_DRAFT --> ST_DECK : last pick
    ST_DECK --> ST_CHOOSE : leave (opened from the menu)
    ST_DECK --> ST_CLOSED : leave (opened after a match)
    ST_DECK --> ST_REWARD : owed reward next
    ST_DECK --> ST_SCORE : run finished

    ST_CLOSED --> ST_REWARD : a match earned an offer
    ST_CLOSED --> ST_ROULETTE : random pick to show
    ST_REWARD --> ST_REWARD_TYPE : replace by type
    ST_REWARD --> ST_REWARD_REMOVE : replace by choice
    ST_REWARD_REMOVE --> ST_REWARD_CONFIRM : enough cards marked
    ST_REWARD_CONFIRM --> ST_REWARD_REMOVE : cancel undoes the last mark
    ST_REWARD --> ST_SWEEP : cards left at random
    ST_REWARD_TYPE --> ST_SWEEP : cards left at random
    ST_REWARD --> ST_DECK : taken
    ST_REWARD_CONFIRM --> ST_DECK : taken
    ST_ROULETTE --> ST_SWEEP
    ST_ROULETTE --> ST_DECK
    ST_SWEEP --> ST_DECK

    ST_RULES --> ST_DECK : carry on under the new rules
    ST_RULES --> ST_RULES_RESTORE : go back to the run's rules
    ST_RULES_RESTORE --> ST_DECK : settings.ini rewritten
    ST_RULES --> ST_DRAFT : start over
    ST_RULES --> ST_CHOOSE : back
    ST_RULES --> ST_ASK_END : the run asks whether it is over

    ST_CLOSED --> ST_ASK_END : the match where the run ends, or the title after its last set
    ST_DECK --> ST_ASK_END : the change of the offer before it was seen
    ST_DECK --> ST_SCORE : end a run with results (Strong Shot twice)
    ST_ASK_END --> ST_SCORE : yes
    ST_ASK_END --> ST_REWARD : no, and the match's offer comes up
    ST_ASK_END --> ST_DECK : no or later, opened from the menu
    ST_ASK_END --> ST_CLOSED : no or later, opened after a match or on the title

    ST_SETTINGS --> ST_SETTINGS_CONFIRM : saving changes saved runs' rules
    ST_SETTINGS_CONFIRM --> ST_SETTINGS
    ST_SETTINGS --> ST_CHOOSE : leave

    ST_SCORE --> ST_DECK : view the deck at a point
    ST_SCORE --> ST_DRAFT : new run

    ST_GALLERY_KINDS --> ST_GALLERY_CHARACTERS : skill or spell cards
    ST_GALLERY_KINDS --> ST_GALLERY_CARDS : system cards
    ST_GALLERY_CHARACTERS --> ST_GALLERY_CARDS

    ST_CLOSED --> ST_OPPONENT : online, both share changes
    ST_OPPONENT --> ST_CLOSED : seen, or nobody changed
    ST_CLOSED --> ST_WATCH : spectator, a change arrived
    ST_WATCH --> ST_CLOSED : the battle starts
```

Which file owns which states:

| States | File | Entry points |
|---|---|---|
| `ST_CHOOSE` | `choose_screen.cpp` | `go_to_chooser`, `go_to_chooser_at` |
| `ST_DRAFT`, `ST_DECK`, `ST_REWARD`, `ST_REWARD_TYPE`, `ST_REWARD_REMOVE`, `ST_REWARD_CONFIRM`, `ST_ROULETTE`, `ST_SWEEP` | `run_screen.cpp` (the animations themselves in `animations.cpp`) | `enter_phase`, `start_new_run`, `maybe_start_reward` |
| `ST_RULES`, `ST_RULES_RESTORE` | `rules_screen.cpp` | `open_rules_screen` |
| `ST_ASK_END` | `end_screen.cpp` | `open_end_screen` (from `enter_phase` and `leave_set`) |
| `ST_SETTINGS`, `ST_SETTINGS_CONFIRM` | `settings_screen.cpp` | `open_settings` |
| `ST_SCORE` (and the finished run's deck screen) | `score_screen.cpp` | `open_score` |
| `ST_GALLERY_KINDS`, `ST_GALLERY_CHARACTERS`, `ST_GALLERY_CARDS` | `gallery.cpp` | `open_gallery` |
| `ST_OPPONENT`, `ST_WATCH` | `changes_screen.cpp` | `screen_open_opponent`, `screen_watch_render` |

---

## 3.4 Opening a character, and the draft

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    CH["on_choose_event: confirm on a character<br/>choose_screen.cpp"] --> OC["open_character(character)"]
    OC --> LT["load_card_text: card names<br/>card_text.cpp"]
    OC --> LOAD["sts_run_load(run_NN.sav)<br/>core/run.c"]
    LOAD -->|"no save"| NEW["start_new_run<br/>run_screen.cpp"]
    LOAD -->|"finished"| EP["enter_phase"]
    LOAD -->|"loaded"| VAL["sts_run_validate"]
    VAL -->|"rules changed"| RS["open_rules_screen<br/>rules_screen.cpp"]
    VAL -->|"other problem"| ERR["set_error"]
    VAL -->|"ok"| OR["open_run: sts_run_asks_end,<br/>ENDING if its last set may be over"]
    OR --> EP

    NEW --> START["sts_run_start: seed word (set or random),<br/>starter deck, first offers"]
    START --> DISC["discard_run: count the old run as started over,<br/>stop its run deck"]
    DISC --> NOTE["note_found_deck: starter cards count as found"]
    NOTE --> SAVE1["save_run"]
    SAVE1 --> EP

    EP -->|"DRAFT"| DRAFT["ST_DRAFT"]
    EP -->|"READY"| DECKS["ST_DECK"]
    EP -->|"REWARD"| REW["ST_REWARD"]
    EP -->|"FINISHED"| SCORE["open_score"]
    EP -->|"ENDING"| ASK["open_end_screen<br/>end_screen.cpp"]

    DRAFT -->|"confirm"| TAKE["take_draft_offer"]
    TAKE --> PICK["sts_run_draft_pick<br/>adds the card, advance_draft rolls the next"]
    PICK --> SAVE2["save_run"]
    SAVE2 -->|"deck full: READY"| ACT["activate_run_deck"]
    SAVE2 --> EP
    ACT --> EP
```

- Offers are rolled in core (`sts_offer_generate` in `offer.c`), from the card pool filtered first
  by type, copy limit, deck size, and rarity tier. Nothing is rerolled.
- The run's random state is saved with it, so reopening a draft shows the same offers.
- Every run has a seed word: the set seed (`[run] seed`), or a random one such as `K7Q2-MX9P`
  (`random_seed_word` in core/run.c). The seed is made from the word (`seed_from_word`), so typing a
  random run's word in as the set seed gives its draft again. `rebuild_deck` shows it under the card
  count; a run saved before format 6 has none.
- On the deck screen, Dash toggles the run deck in use (`activate_run_deck` or `deactivate_run_deck`),
  and Strong Shot twice starts the run over (`start_over_on_second_press`: `alt_twice`, then
  `start_new_run`), or for a run with a match played (`sts_run_has_results`) ends it and shows its score
  (`end_run_by_hand`). The score screen's Strong Shot twice then starts it over. Both only when the screen was opened from the mod menu (`run_opened_from_menu`):
  the screens after a match never start a run over or switch its deck, as a new draft or the player's
  own deck mid-set changes far more than a reward.
  `go_to_chooser_at` calls `run_screens_from_menu`, so the run's screens count as opened from the menu.
- From the character menu, Dash does the same without opening the run (`toggle_from_chooser`), and
  Strong Shot twice ends a run with results and shows its score (`end_run_from_menu`, `ends_run`), or
  deletes any other (`delete_run`).

---

## 3.5 The run deck in the game

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    A["activate_run_deck<br/>run_deck.cpp"] --> B{"blocking_mod?<br/>EasyDecks and the like"}
    B -->|"yes"| X["set_error, nothing written"]
    B -->|"no"| C["remember_real_deck<br/>copies the slot's real deck"]
    C --> W["write_active_deck<br/>writes g_run.deck into the slot in memory<br/>(same size only, nothing allocated)"]
    W --> S["save_active_file<br/>state.txt: which run is in use"]

    F1["deck_on_select_frame (offline select)<br/>deck_on_net_select_frame (online select)<br/>match.cpp"] --> K["keep_run_deck_in_place"]
    K --> N["note_slot_change<br/>slot_holds_active_deck?"]
    N -->|"the game replaced it"| C2["remember_real_deck, then write_active_deck again"]

    T["deck_on_title_frame"] --> N2["note_slot_change only<br/>(the deck editor must see the real deck)"]

    D["deactivate_run_deck"] --> R["restore_real_deck<br/>puts the real deck back"]
    R --> S
```

- The slot is `run_deck_slot()`, from the `[run] deck` setting. When settings change the slot,
  `move_run_decks_to_setting` moves each player's run deck.
- Character select is where a write is known to reach the next match, which is why the deck is
  checked there every frame.
- When the run ends (`on_run_finished`) or is discarded (`discard_run`), the real deck goes back.

---

## 3.6 A match and its reward

Offline, or online as host or client, with the screen after the match shown normally:

```mermaid
%%{init: {'theme': 'dark'}}%%
sequenceDiagram
    participant Game
    participant Main as main.cpp hooks
    participant Match as match.cpp
    participant RunS as run_screen.cpp
    participant Core as core/run.c
    participant Deck as run_deck.cpp

    Game->>Main: battle frames
    Main->>Match: deck_on_battle_frame
    Match->>Match: log_battle_side reads each side's loaded deck
    Match->>Match: deck_is_active? sets g_match_used_run_deck, keeps the score
    Game->>Main: the screen after the match (on_result_process)
    Main->>Match: deck_on_result_frame
    Match->>Match: finish_match - won? rounds? tier roll (match_tier_roll)
    Match->>RunS: maybe_start_reward - player 1, then player 2
    RunS->>RunS: start_player_reward - load_active_run
    RunS->>Core: sts_run_begin_reward(result)
    Core-->>RunS: NONE, AUTO, OFFERS, or ASK_END
    RunS->>RunS: save_run
    alt NONE (no offer for this result)
        RunS->>Match: match_earned_no_offer - the result menu closes unseen
    else AUTO (nothing to choose)
        RunS->>RunS: describe_deck_change, prepare_sweep
    else OFFERS
        RunS->>RunS: show_reward - roulette first if picked at random
    else ASK_END (the match where the run ends)
        RunS->>RunS: show_reward - ST_ASK_END, see "The end of a run" below
    end
    Note over RunS: ST_REWARD - the player takes an offer
    RunS->>RunS: take_reward_offer - type or removal screens if the rules want them
    RunS->>Core: sts_run_reward_pick(index, choice)
    RunS->>RunS: after_reward_taken - describe_deck_change, save_run
    RunS->>RunS: sweep if cards left at random, then the deck screen
    RunS->>Deck: activate_run_deck via enter_phase - the new deck into the slot
    Note over RunS: leave_deck_screen - ST_CLOSED
    Main->>Main: done_with_result
    alt both players share changes (online)
        Main->>Main: share_send_finished, screen_open_opponent
    else
        Main->>Game: presses confirm for the player, the menu closes
    end
```

Details worth knowing:

- **Which matches count.** Only VS matches played by a person with the run deck: not practice,
  replays, or spectating (`deck_on_battle_frame`). A match must be finished, best of three
  (`finish_match`).
- **The tier roll.** One number per match picks the rarity of its offers. Online it comes from the
  match's seed in `GAME_MATCH` (`netlog_match_seed`, `sts_match_tier_roll`), so both players get the
  same tier and number of copies. If no seed was seen, the roll is local and the log warns that the
  players' tiers and copies may differ (`match_tier_roll`).
- **Owed rewards.** If offers are already on screen when another match ends (a disconnect during an
  offer), the new match's reward is owed behind them (`owe_reward_behind_open_screen`) and comes up
  when they are taken. Core keeps the queue (`owed_won`, `owed_roll`).
- **Time limit.** `run_tick` counts `g_run.offer_frames`, saved every second. At the limit,
  `time_out_reward` (roulette first) then `time_out_reward_at` call `sts_run_reward_time_out`, which
  keeps the choices made so far and makes the rest at random.
- **Skip, reroll, pin and ban.** On ST_REWARD, up and down move between the offers and the slots under
  them (`move_between_rows`). `confirm_slot` skips or rerolls, starts choosing an offer to pin or ban
  (`g_choosing_for`), or takes the pinned offer; `press_action` asks for a second press
  (`g_action_armed`), and `use_action` calls `sts_run_use_action` and saves, after a skip through
  `after_reward_taken`. Core allows each once per run, or none with `action_use` never
  (`sts_run_can_use_action`). New offers come from `sts_offer_generate_instead`; a pinned offer joins
  later rewards through `add_pinned_offer`, and shows in its slot. A skip ends the reward as taking an
  offer does (`end_reward`).
- **The two players.** `maybe_start_reward` does player 1's reward first. When its screen closes,
  `on_result_process` calls `deck_on_result_frame` again for player 2's.
- **Late rewards.** If the screen after the match never ran, the title and character select frames
  (`deck_on_title_frame`, `deck_on_select_frame`) also call `finish_match` and `maybe_start_reward`.
- **Sets.** Core groups matches into sets by opponent (`sts_opponent`, filled in by `note_opponents` as a
  battle starts). Each counted match goes on with the set being played or closes it and starts another
  (`set_goes_on`, `close_set`). Any scene a set is played from marks it unchecked
  (`note_away_from_title`); back on the title, once any offer is taken, `check_sets_left` calls
  `leave_set` for each player (`sts_run_leave_set`). Parting between matches ends the set (`STS_SET_LEFT`).
  A match cut off online keeps it going (`STS_SET_CUT_OFF`), unless a player quit it. The game sends QUIT
  however a player goes, so quitting means closing the game (`watch_for_quitting`, `on_window_message`) or
  Esc in battle (`ESC_HELD_FRAMES`), noted by `peers_note_quitting`, just before this machine's QUIT; or the
  opponent's mod saying so (`leave_opponent`, `KIND_QUITTING`, `on_quitting`); read by `peers_take_quit`.
  An ended set asks whether the run is over, if it was the last (`sts_run_asks_end`). A run resumed at
  start-up is checked the same way (`match_check_set`).
- **The end of a run.** A run whose rules end it becomes ENDING and asks (`ST_ASK_END`, end_screen.cpp):
  at the match where it ends, with that match's reward owed (`reward_for_match`, `owe_first`), or on the
  title after its last set ended (`sts_run_asks_end`, from `leave_set` and `open_run`). Yes
  is `end_run_by_hand` (`sts_run_end`, then the score). No is `go_on_with_run`: `sts_run_go_on` sets
  `endless` and starts the owed rewards, which `show_owed_reward` shows. The screen tells the two apart by
  `sts_run_asks_about_set`. A last set cut off and not picked up again asks at the first match of the next
  set, as the match where the run ends; a set begun after the last one is not counted when the run
  ends (`finish_run`).

---

## 3.7 Online: the win quote, a skipped screen, and sharing changes

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    BF["on_BattleServer / on_BattleClient<br/>NET_BATTLE_HOOK in main.cpp"] --> WQ["deck_on_win_quote_frame<br/>match.cpp"]
    WQ -->|"win quote starts"| FM["finish_match"]
    FM --> BRE["begin_reward_early<br/>run_screen.cpp: reward begun and saved now"]
    WQ -->|"Esc held with a reward waiting"| ESC["hides Esc from the game,<br/>presses confirm every other frame,<br/>so the screen after the match opens"]
    BF -->|"next scene is character select"| SKIP["deck_on_skipped_result<br/>record_skipped_reward:<br/>the reward waits for the next screen"]
    BF --> SF["share_send_finished<br/>spectator.cpp"]

    RES["on_result_process"] --> DWR["done_with_result"]
    DWR -->|"share_active"| OPP["screen_open_opponent<br/>ST_OPPONENT, changes_screen.cpp"]
    OPP --> OT["opponent_tick: waits for<br/>share_opponent_finished"]
    OT --> SHOW["both players' changes:<br/>share_own_change, share_opponent_change"]
    SHOW -->|"confirm, or the timer"| CLOSE["ST_CLOSED, the result menu closes"]
```

- Beginning the reward on the win quote means closing the game there cannot lose it.
- Online scenes are never paused for a reward, as that could stall the connection. A reward that did
  not reach the screen after the match waits for the title.
- `spectator_player_frame` (called from the online select and battle hooks) sends this player's
  deck change once a reward has made one. See 3.8. When a battle starts, `send_match_status` sends a
  status with no cards: this player is not playing a run deck (`PEER_STATUS_NO_RUN_DECK`), and, if
  `peers_opponent_lacks_mod`, the opponent does not have the mod (`PEER_STATUS_NO_MOD`, for their side).

---

## 3.8 Online: the handshake and delivering deck changes

```mermaid
%%{init: {'theme': 'dark'}}%%
sequenceDiagram
    participant GameNet as game network thread
    participant NL as netlog.cpp
    participant P as peers.cpp
    participant S as spectator.cpp
    participant Other as the other machine's mod

    GameNet->>NL: hook_sendto(packet)
    NL->>NL: analyze - logs packet kinds, reads GAME_MATCH (decks, seed)
    NL->>S: spectator_on_sent_match - this player's deck at match start
    NL->>P: peers_on_send - learns the peer and its relation
    P->>Other: send_hello (packet type 0x77 "STS") - flags, settings hashes, build hash, version
    Other-->>P: hello back
    P->>P: on_hello - remembers version, rules, seed, shares
    Note over P: peers_opponent_version_differs and the like feed the warnings at character select

    Note over S: after a reward changed the run deck
    S->>S: spectator_player_frame - sts_deck_changes(deck at match start, run deck)
    S->>P: peers_send_change(change)
    P->>P: start_flight, pump_changes - resends at a growing gap until acknowledged
    P->>Other: KIND_CHANGE (side, character, serial, flags, cards in, cards out)
    Other-->>P: KIND_CHANGE_ACK (side, serial)

    GameNet->>NL: hook_recvfrom(packet)
    NL->>P: peers_on_receive - the mod's own packet? hidden from the game
    P->>P: on_change - acknowledges, passes it on to the other peers
    P->>S: changes_on_received - kept for the opponent's or spectator's screen
    Note over P: the next GAME_MATCH means the next match started - stop_changes
```

- **Never changes the game's packets.** The mod adds its own packets (type `0x77`, in the range
  Giuroll drops, followed by "STS"). A machine without the mod never sees them, and `hook_recvfrom`
  hides them from the game.
- **The tree.** The host's only child is the client; spectators hang under the client and each
  other. A change from the host reaches the client, whose mod passes it on to its spectators
  (`start_flight` with `from_peer`).
- **Warnings.** `screen_render_peer_warnings` (`screen_draw.cpp`), called from the online select
  render hooks, shows "version differs" from what the hellos said, always. "Rules differ" and "seed
  differs" show only with `[netplay] rule_warnings` on (off by default; not a rule).
- **The log.** `netlog.cpp` logs packet kinds and the decks in `GAME_MATCH`, never addresses.

---

## 3.9 Spectators

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    RECV["changes_on_received<br/>spectator.cpp, network thread"] --> STORE["stored per side as the coming match's change"]
    LWR["on_LoadingWatch_render<br/>main.cpp, every loading frame"] --> SWR["screen_watch_render<br/>changes_screen.cpp"]
    SWR --> NEXT["spectator_next_change(side)<br/>for each player"]
    NEXT -->|"either has come"| WATCH["ST_WATCH: Deck changes screen; for the other,<br/>spectator_side_status: no run deck,<br/>no mod, or No change yet."]
    WATCH --> RENDER["screen_render(1)"]
    BWR["on_BattleWatch_render<br/>first battle frame"] --> CLOSEW["screen_watch_close"]
    BWR --> FALL["spectator_render_battle"]
    GM["spectator_on_match<br/>GAME_MATCH received: both decks"] --> NOTICE["build_notice: changes worked out<br/>from the decks, for a side whose own<br/>change never arrived"]
    FALL --> NOTICE
    NOTICE --> DRAW["draw_cards: small cards under the HP bars,<br/>fading after about 8 seconds"]
```

- The spectator's screen takes no input and has no prompts. `screen_update` closes `ST_WATCH` if any
  scene that does take input runs.
- `[netplay] spectator_changes` turns all of it off.
- A catch-up replay of the last match does not count as the coming match's battle.

---

## 3.10 Settings, and runs made under other rules

```mermaid
%%{init: {'theme': 'dark'}}%%
flowchart LR
    OS["open_settings<br/>settings_screen.cpp"] --> RD["read_settings_file into<br/>g_settings_file and g_settings_edit"]
    RD --> LIST["list of menus, build_menu_rows"]
    LIST --> CHG["change_setting: sts_settings_step<br/>reset_setting: back to the default"]
    LIST --> TXT["open_text_entry: seed, Run ends after"]
    LIST --> SV["save_settings"]
    SV --> CHK["reason_not_to_save: sts_settings_check,<br/>offers_off_screen, sts_run_check_starters"]
    CHK --> AFF{"list_affected_runs:<br/>saved runs whose rules change?"}
    AFF -->|"yes"| CONF["ST_SETTINGS_CONFIRM"]
    CONF --> SV
    AFF -->|"no"| WR["write_settings_file:<br/>sts_settings_rewrite keeps comments,<br/>temporary file then rename"]
    WR --> LD["load_data again"]
    LD --> AP["apply_rules_to_active_run:<br/>suspend_run_deck_for_rules, or bring back a run<br/>whose rules match again"]
    AP --> MV["move_run_decks_to_setting"]

    OR["open_rules_screen<br/>rules_screen.cpp"] --> TRY["sts_run_adopt_rules on a copy:<br/>can it carry on?"]
    TRY --> OPTS["Back, Carry on, Go back to the run's rules, Start over"]
    OPTS -->|"Carry on"| CO["carry_on_under_new_rules:<br/>sts_run_adopt_rules, save_run, open_run"]
    OPTS -->|"Go back"| ASK["ask_to_go_back_to_run_rules:<br/>describe_rule_changes, runs_following_other_rules"]
    ASK --> GB["go_back_to_run_rules:<br/>restore_rules rewrites settings.ini"]
    OPTS -->|"Start over, pressed twice"| SO["start_new_run"]
```

- `settings.ini` holds exactly what the settings screen offers (`sts_settings_in_file`,
  `sts_settings_value_offered`). Other rules exist only in code, at their defaults.
- A run saves the rules it was made under (`sts_settings_rule_text`, one `section.key=value` per
  rule), which is what "go back to the run's rules" restores.
- `sts_settings_hash` is the rules' fingerprint. A run whose fingerprint differs from the current
  rules gets `STS_RUN_SETTINGS_CHANGED` from `sts_run_validate`.

---

## 3.11 Files on disk

All beside the DLL, in `modules/SlayTheScarlet/`:

| File | Written by | Read by | Holds |
|---|---|---|---|
| `settings.ini` | `write_settings_file`, `restore_rules` (settings_screen.cpp), through `sts_settings_rewrite` | `load_data` through `sts_settings_load` | Every setting the screen offers |
| `runs/<profile>/run_NN.sav` | `save_run` through `sts_run_save` (temporary file, then rename) | `sts_run_load` (prefers a valid `.tmp`) | One character's run: deck, offers, random state, seed word, reward actions used, history, rules. ASCII with a checksum. Format 7; format 6 still loads, with no action used, and format 5, also without a seed word |
| `runs/<profile>/state.txt` | `write_state_file` (run_deck.cpp) through `sts_state_serialize` | `load_state_file` | Which run is in use, restart counts per rules fingerprint |
| `runs/state.txt` | `write_gallery_state` | `load_gallery_state` | Cards found for the gallery, and whether it is unlocked |
| `sts.log` | `slog` (log.cpp) | You | One launch's log. No addresses or player names |
| `observer.txt` | You | `Initialize` | Development aid: log netplay only, act as a vanilla player |

`<profile>` comes from `profile_key` (run_deck.cpp), so each game profile has its own runs. The game's
`.pf` profiles and `score.dat` are never written.

---

## 3.12 Smaller flows: score, gallery, sounds, text

**Score screen** (`score_screen.cpp`). A finished run opens on `open_score`. Up and down choose a
point in the run, and `draw_score_deck` shows the deck at that point, worked out backwards by
`sts_run_deck_after`. Confirm opens it on the deck screen (`view_deck_at`), which shows a past deck
through `show_deck_cards` until `stop_viewing_past_deck` puts the run's own back. Match lines come
from `describe_match` (`history.cpp`).

**Gallery** (`gallery.cpp`). `open_gallery`, then kinds, characters, and cards. A card shows face up
(`gallery_card_shown`) if `card_found` (state.txt) or the gallery is unlocked. Only a card found in a
run (`gallery_card_found`) gets its rarity's outline, so after Unlock the gallery the cards not found
yet show their art with no outline, and a thin starter-grey box under the cursor. Cards are found when
offered: `save_run` calls `note_found_offers`, and `start_new_run` calls `note_found_deck`.
`note_found_from_saves` counts runs saved before cards were recorded.

**Card sounds** (`card_sounds.cpp`). `card_sounds_start` queues a card's plays from
`card_sounds.csv` (parsed by `sts_sounds_parse`), and `card_sounds_tick` plays each when its frame
comes, loading the game's `.wav` files through its sound manager. `card_sounds_follow_offers` plays
the offer under the cursor after it has rested there. `card_sounds_use_card` limits a repeated
A Penny Saved.

**Text** (`text.cpp`, `card_text.cpp`). `tr("English")` returns the Japanese line from the embedded
`lang/ja.txt` (converted to Shift-JIS, parsed by `sts_lang_parse`) when the game itself is Japanese
(`game_text_is_japanese`), else the English. Card names and descriptions are read from the game's
own `spellcard.csv` files (`load_card_text`, `find_text`), so they are always in the game's language.

---

## 4. File reference: core/

Portable C, no game or Windows headers, built as the `sts_core` library and tested by `tests/`.

### core/rules.h
`sts_rules`: deck size bounds and the copy limit. `sts_rules_vanilla()` gives 20 cards, 4 copies.

### core/deck.c / deck.h: the deck model
| Block | Functions | Purpose |
|---|---|---|
| Building | `sts_deck_clear`, `sts_deck_add`, `sts_deck_remove_one`, `sts_deck_sort` | A deck is up to 255 card IDs. Sorted ascending, as the game stores decks |
| Questions | `sts_deck_count_of`, `sts_deck_validate`, `sts_deck_status_str` | Copies of a card; is it legal under the rules (size first, then copies) |
| Differences | `sts_deck_changes` | Cards added and removed between two decks, counting copies. Used for the change lists, sharing, and spectators |

### core/pool.c / pool.h: the card table
| Block | Functions | Purpose |
|---|---|---|
| Card table | `sts_card_db_parse`, `sts_card_db_load` (internally `parse_card_line`, `split_fields`, `list_for_owner`) | Reads `cards.csv`: each card's owner, ID, type, and cost or skill slot |
| Rarity | `sts_rarity_parse`, `sts_rarity_load`, `sts_card_tier` | Reads `rarity.csv`. Starter cards count as uncommon (system) or common (skills, spells) |
| Lookups | `sts_card_db_find`, `sts_skill_label`, `sts_deck_cards_legal` | Can this character use a card; a skill's "d236" label |

### core/offer.c / offer.h: card offers
| Block | Functions | Purpose |
|---|---|---|
| Making offers | `sts_offer_generate`, `sts_offer_generate_rolled`, `sts_offer_generate_instead` (internally `generate`, `collect_candidates`, `is_excluded`, `is_among`, `offer_tier`, `offers_total`, `roll_tier`, `fallback_tier`, `type_weight`, `roll_copies`, `shared_copies_total`) | Filters the pool first (type, copy limit, deck size, tier), then rolls. The rolled version takes the tier and total copies from the match's shared roll, and the instead version from the offers it replaces |
| Checking | `sts_offer_is_valid`, `sts_offer_fit` | Could the generator have made this offer under the current rules (for saved offers); a pinned offer cut to the copies that fit |
| Applying | `sts_offer_apply_add`, `sts_offer_apply_remove`, `sts_offer_replace_chosen`, `sts_offer_replace_by_type`, `sts_offer_replace_random` | Work on a copy; change the deck only if the result is legal |
| Replace helpers | `sts_replace_count_of_type`, `sts_replace_types_available` | Which types can give up cards, for the "by type" screen |

### core/run.c / run.h: a run
| Block | Functions | Purpose |
|---|---|---|
| Draft | `sts_run_start` (with `random_seed_word`, `seed_from_word`), `sts_run_check_starters`, `sts_run_draft_pick` (internally `advance_draft`, `draft_offers`, `drafted_rares`) | The seed word (set or random) and the seed made from it; starter deck, then one card per pick until `size_min` |
| After a match | `sts_run_begin_reward`, `sts_run_reward_pick`, `sts_run_random_offer`, `sts_run_reward_time_out`, `sts_run_progress` (internally `record_match`, `settle_reward`, `start_owed_rewards`, `keep_one_offer_at_random`, `owe_first`, `finish_run`, `count_towards_end`, `run_has_ended`, `random_type_of`, `removals_on_time_out`) | Records the match, rolls the reward or makes it automatically, queues owed rewards, ends the run |
| Skip, reroll, pin, ban | `sts_run_can_use_action`, `sts_run_use_action`, `sts_run_pinned_offer` (internally `replace_offers`, `set_offer_aside`, `cards_not_offered`, `exclude`, `roll_reward`, `add_pinned_offer`, `end_reward`) | Changes a reward's offers, or skips it, as often as the rules allow |
| Sets | `sts_run_leave_set` (internally `set_goes_on`, `close_set`) | Which set a match belongs to, and when one is over |
| The end of a run | `sts_run_asks_end` (with `in_last_set`), `sts_run_asks_about_set`, `sts_run_end`, `sts_run_go_on`, `sts_run_has_results` | ENDING: whether the run is over, and the answers; ending a run by hand |
| Tier roll | `sts_match_tier_roll` | A match's rarity roll from its shared seed |
| Save format | `sts_run_serialize`, `sts_run_parse`, `sts_run_save`, `sts_run_load` (internally `checksum_matches`, `parse_run_cards`, `parse_run_details`, `read_seed_word`, `read_actions`, `read_offer`, `read_sets`, `hex_digit`, `read_cards`, `read_int` and the like) | ASCII text with a checksum; atomic save through a `.tmp` file. Format 7 (`RUN_FORMAT_VERSION`); format 6 loads with no reward action used and no sets, and 5 (`RUN_FORMAT_OLDEST`) without a seed word either |
| Checking and rules | `sts_run_validate` (with `offer_names_card`), `sts_run_adopt_rules`, `sts_run_rules_restorable` | Can a loaded run continue; move it onto new rules |
| History | `sts_run_deck_after` | The deck at any point of the run, worked out backwards |

### core/settings.c / settings.h: every rule
| Block | Functions | Purpose |
|---|---|---|
| Defaults | `sts_settings_defaults` (with `default_starter`, `default_offer_style`) | Every setting's default and the built-in starter lists |
| The setting table | `find_named`, `setting_index`, `find_setting`, `find_setting_to_change`, `set_from_text`, `set_key` (with `is_run_ends`), `format_value` | One table of every setting by section and key, used by parsing, the screen, and saving. `set_key` also takes the `[run] ends` values from before `ends_count` |
| Parsing | `sts_settings_parse`, `sts_settings_parse_all`, `sts_settings_load` (with `parse_line`, `parse_text`) | Reads the ini. `_all` also takes code-only settings, for tests |
| What the file may hold | `sts_settings_in_file`, `sts_settings_value_offered` | Keeps settings.ini 1-to-1 with the settings screen |
| Checking | `sts_settings_check`, `sts_settings_validate`, `sts_settings_starter`, `sts_settings_draft_length`, `sts_settings_force_compatible` | Why settings cannot work; the compatible-mode rules |
| Fingerprint | `sts_settings_hash` (with `hashed_run_ends`), `sts_settings_equal` | Rules compared across saves and machines |
| For the screen | `sts_settings_get`, `sts_settings_set`, `sts_settings_step` (with `step_number`, `step_named`, `name_count`, `step_card_types`) | One setting by name: read, set, next or previous value |
| Saving a run's rules | `sts_settings_rule_count`, `sts_settings_rule_text`, `sts_settings_set_rule` | Rules one by one as `section.key=value` |
| Rewriting the file | `sts_settings_rewrite` (with `find_present_settings`, `holds_old_run_ends`, `copy_line`, `value_changed`, `put_missing_after`, `put_missing_sections`, `classify_line`, `put_line_with_value`) | Changes only the values that differ, keeping comments and layout |

### core/state.c / state.h: what lasts between runs
`sts_state_init`, `sts_state_restarts`, `sts_state_add_restart` count runs started over per character
and rules fingerprint. `sts_state_found`, `sts_state_add_found` keep a bit per card found.
`sts_state_serialize`, `sts_state_parse` are the text format of `state.txt`.

### core/sounds.c / sounds.h: the card sounds table
`sts_sounds_parse` reads `card_sounds.csv`: each card's plays (folder, file number, frame), with
outcomes separated by `>` for cards whose sounds vary (`parse_plays`, `next_outcome`).
`sts_sounds_find` looks a card up. `sts_sound_folder_name` gives the game's folder name.

### core/lang.c / lang.h: translations
`sts_lang_parse` reads `en=` and `ja=` line pairs (`copy_text`, `cut_line`, `read_line`) and refuses a
translation whose `%` blanks differ from the English (`sts_lang_formats_match`), as that could crash
the game. `sts_lang_find` looks a line up; `sts_lang_free` frees the table.

### core/pf.c / pf.h: game profiles
`sts_pf_parse`, `sts_pf_serialize`, `sts_pf_load`, `sts_pf_size` read and write the game's `.pf`
format. Used only by tests (real profiles in `reference/`); the mod works on profile memory instead.
`sts_character_name` names a character index.

### core/rng.c / rng.h: random numbers
PCG32: `sts_rng_seed`, `sts_rng_next`, `sts_rng_below`, `sts_rng_below64`. The same seed gives the
same numbers on every machine.

### core/util.c / util.h: shared helpers
`sts_read_file` (whole file into memory, with `file_size`), `sts_parse_digits` (strict number parsing),
`sts_next_line`, `sts_append` (bounded formatted append for the save formats), `sts_fnv1a` (hashing).

---

## 5. File reference: mod/

### mod/main.cpp: hooks and entry points
| Block | Functions | Purpose |
|---|---|---|
| Entry points | `CheckVersion`, `Initialize`, `DllMain`, `getPriority` | Version check; installs every hook (`TamperDword` on scene vtables) and the network hooks |
| Online scene macros | `NET_SELECT_HOOK`, `NET_LOADING_HOOK`, `NET_BATTLE_HOOK`, `NET_SELECT_RENDER_HOOK` | Each online scene: logs it, keeps the run deck in place, sends changes, handles the win quote, draws warnings |
| Spectator renders | `on_LoadingWatch_render`, `on_BattleWatch_render` | The Deck changes screen while loading; the fallback at the start of the battle |
| Title | `on_title_process`, `on_title_render`, `game_has_focus` | Loads data, feeds the handshake, opens the screen on F7 or Use Card, blanks the menu's input while it is open |
| Character select | `on_select_process`, `on_select_render`, `log_select_stage` | Pauses the scene while the screen is open |
| Battle | `on_battle_process` | `deck_on_battle_frame`; with `STS_SOUND_PROBE`, `sound_probe_battle_frame` too, and with `STS_EFFECT_PROBE`, `effect_probe_frame` |
| The screen after a match | `on_result_process`, `on_result_render`, `done_with_result` | Starts rewards, shows the screen in the unlock list's place, closes the menu by pressing confirm for the player |
| Network menu | `on_connect_process`, `on_connect_render`, `install_connect_hooks`, `set_connect_vtable` | An offer interrupted by a disconnect shows over the network menu |

### mod/internal.h
What the mod's files share: the screen states and events, layout constants, colours, and every
cross-file function, grouped by the file that defines it. Start here to find who owns a function.

### mod/format.h
`format_text` (into an array) and `format_bounded` (into a pointer and size): the only way the mod
writes formatted text. Text that does not fit is cut short.

### mod/version.h
`STS_MOD_VERSION`, checked by the release script and sent in the handshake.

### mod/log.cpp / log.h
`log_init`, `slog`: `sts.log`, thread-safe.

### mod/embedded.cpp (and embedded.rc.in)
`embedded_data(name)`: the data files built into the DLL as resources (`CARDS_CSV`, `RARITY_CSV`,
`LANG_JA`, `CARD_SOUNDS`).

### mod/text.cpp
| Block | Functions | Purpose |
|---|---|---|
| Language | `game_text_is_japanese` (with `has_non_ascii`), `to_game_encoding`, `load_language` | Picks Japanese when the game's own card names are, converting ja.txt from UTF-8 |
| Lookups | `tr`, `game_is_japanese`, `character_label` | Every on-screen line; character names |

### mod/card_text.cpp
`load_card_text(character)` reads the game's shared and character `spellcard.csv`, `clean_name` strips
markers, and `find_text(id)` returns a card's name and description.

### mod/card_sounds.cpp
| Block | Functions | Purpose |
|---|---|---|
| Table and files | `load_table`, `sound_handle` (with `free_loaded_sounds`), `card_sound_row`, `card_sound_plays` | Parses the embedded table once; loads each `.wav` once through the game's sound manager, freeing them all when 256 are loaded |
| Playing | `card_sounds_start`, `card_sounds_tick`, `card_sounds_stop`, `card_sounds_release` | Frame-timed playback, with outcomes in turn |
| Settings | `card_sounds_on`, `card_sounds_automatic` | `[sound]` settings |
| Run screens | `card_sounds_follow_offers`, `card_sounds_play_under_cursor`, `start_run_card_sounds`, `use_run_card`, `card_sounds_use_card`, `cursor_place` | Offers play once rested on; Use Card plays at once; A Penny Saved limit |
| Others | `play_common_sound` | A shared game sound, such as the warning |

### mod/run/run_data.cpp: the data a run is built on
Owns `g_dir`, `g_data_ok`, `g_db`, `g_settings`, `g_run`. `load_data` (3.1), `save_run` (saves
`g_run` and notes its offers found), `run_path`, `run_file_exists`, and `screen_set_dir`.

### mod/run/run_deck.cpp: the run deck, players, and state.txt
| Block | Functions | Purpose |
|---|---|---|
| Slot access | `player_profile`, `run_deck_slot`, `active_slot`, `deck_is_active`, `slot_holds_active_deck`, `write_active_deck`, `ids_text` | Reading and writing the deck slot in profile memory |
| Other mods | `blocking_mod` | Deck mods that cannot run beside a run deck |
| The real deck | `remember_real_deck`, `restore_real_deck` | Backup and restore of the player's own deck |
| state.txt | `write_state_into`, `read_state_from`, `write_state_file`, `load_state_file`, `save_active_file`, `restart_count`, `count_restart` | Which run is in use; restart counts |
| Gallery state | `gallery_folder`, `write_gallery_state`, `load_gallery_state`, `found_set`, `add_offers_found`, `add_run_offers_found`, `add_deck_found`, `note_found_deck`, `note_found_offers`, `note_found_from_saves` (with `note_found_in_runs`), `card_found`, `gallery_unlocked`, `unlock_gallery` | Cards found, shared by both players |
| Using the run deck | `activate_run_deck`, `deactivate_run_deck`, `run_deck_in_use`, `run_deck_character`, `run_deck_cards`, `keep_run_deck_in_place`, `note_slot_change`, `move_run_decks_to_setting` | 3.5 |
| Rules changes | `resume_active_run`, `suspend_run_deck_for_rules`, `rules_changed_character`, `forget_rules_changed` | A run whose rules changed waits rather than playing |
| Two players | `profile_key`, `player_key`, `player_available`, `player_profile_name`, `player_runs_folder`, `put_away`, `bring_back`, `select_player`, `forget_player`, `players_on_title_frame` | Swapping the selected player's values (section 2); profile changes |

### mod/run/match.cpp / match.h: noticing finished matches
| Block | Functions | Purpose |
|---|---|---|
| Reward due | `match_reward_due`, `match_reward_is_new`, `match_result`, `match_take_reward`, `match_reward_begun`, `match_owe_waiting_reward`, `match_earned_no_offer` | The state run_screen.cpp asks about |
| Ending a match | `match_tier_roll`, `finish_match` | Result and tier roll for each player who played a run deck |
| Sets | `match_check_set`, `note_away_from_title`, `check_sets_left`, `note_opponents` | 3.6: who each match is against, and leaving a set on the title |
| Scene frames | `deck_on_title_frame`, `deck_on_select_frame`, `deck_on_net_select_frame`, `deck_on_battle_frame`, `log_battle_side`, `deck_on_result_frame` | Called by main.cpp's hooks |
| Quitting | `watch_for_quitting`, `on_window_message` | Closing the game counts as quitting a match (from `install_connect_hooks`) |
| Result menu | `deck_take_result_skip`, `deck_log_result_close` | Closing the menu when a match earned no offer |
| Online | `deck_on_win_quote_frame`, `deck_on_skipped_result` | 3.7 |

`run/run_deck.h` only declares `deck_is_active`, for netlog.cpp.

### mod/screens/screen.cpp / screen.h: the screen core
Owns `g_state`, `g_cursor`, `g_alt_armed`, `g_dirty`, `g_error`, `g_status`.
| Block | Functions | Purpose |
|---|---|---|
| Errors | `set_error` | "What: detail" in `g_error` and the log |
| Card grids | `grid_row_length`, `card_grid_column`, `move_card_grid` | The 10-wide card grid's cursor, with the last row at the right when asked |
| Shared input | `alt_twice`, `repeats_while_held`, `escape_pressed` | Two presses to give up a run; held keys; Esc as cancel |
| Dispatch | `handle_event`, `screen_update`, `screen_is_open`, `screen_open` | 3.2 |

### mod/screens/screen_draw.cpp / screen_draw.h: the drawing kit
| Block | Functions | Purpose |
|---|---|---|
| Fonts and labels | `mod_font_name` (with `font_installed`, `note_font_found`), `init_font`, `ensure_fonts`, `big_font`, `small_font`, `add_label`, `add_label_right`, `add_label_centered` (both through `add_label_moved`) | Text laid out on rebuild |
| Key prompts | `sound_prompt`, `add_prompts`, `add_key_prompts`, `screen_light_prompts`, `lit_button`, `starts_with`, `direction_lit`, `add_lit_prompts`, `button_name` | Grey prompts at the bottom, lit while their keys are held: directions, then Melee, Weak Shot and Strong Shot, then Dash and Use Card; "Melee (Z)" names |
| Wrapped text | `take_line`, `count_wrapped_lines`, `add_wrapped`, `add_help`, `description_row_bytes` | Wrapping English at spaces and Japanese by bytes, never splitting a character |
| Cards | `load_card_sprite`, `add_card_kind`, `add_card_details`, `load_skill_input_images`, `add_skill_input`, `rarity_border` | A card's image, type line, input icons, and description |
| Boxes | `draw_box`, `draw_thick_box`, `draw_box_around`, `draw_cursor_box`, `draw_scrollbar` | Outlines, cursor, scrollbars |
| Frame | `rebuild`, `draw_screen_parts`, `screen_render`, `load_full_screen`, `draw_background` | 3.2 |
| Outside the screen | `screen_render_title_hint` (with `make_hint_line`, `hint_state`), `screen_render_peer_warnings` (with `draw_warning`) | The title's hint line; online warnings (rules and seed only with `rule_warnings`) |

### mod/screens/choose_screen.cpp: the character menu
| Block | Functions | Purpose |
|---|---|---|
| Saved runs | `scan_saves`, `saved_run_follows` | What each character's run is doing, for the menu and for settings |
| Opening | `open_character`, `go_to_chooser_at`, `go_to_chooser`, `open_character_from_menu` | 3.4 |
| Toggle, end and delete | `choose_toggle_for`, `toggle_from_chooser`, `ends_run`, `end_run_from_menu`, `delete_run` | Dash and Strong Shot on a character |
| Moving | `on_last_choose_row`, `on_last_row_event`, `on_player_switch_event`, `last_row_index`, `choose_row`, `move_choose_vertically`, `switch_player` | The grid, the player row, and the bottom row |
| Random character | `choose_roulette_running`, `random_other_character`, `choose_random_character`, `choose_tick`, `on_choose_roulette_event` | The cursor spins and lands |
| Input and drawing | `on_choose_event`, `confirm_choice`, `run_status`, `choose_rebuild`, `choose_draw` | |

### mod/screens/run_screen.cpp: the run's screens and the reward flow
| Block | Functions | Purpose |
|---|---|---|
| Phase | `enter_phase`, `open_run`, `show_deck`, `on_reward_screen`, `set_deck_status`, `start_deck_timer` | Which screen the run's phase shows |
| Animations glue | `start_roulette`, `prepare_sweep`, `show_after_pick`, `finish_roulette`, `finish_sweep`, `on_roulette_event`, `on_sweep_event`, `tick_animations`, `roulette_for_rolled_pick` | What follows the roulette and sweep |
| Starting rewards | `maybe_start_reward`, `start_player_reward`, `load_active_run`, `begin_match_reward`, `begin_reward_early`, `reward_waits_for_screen`, `record_skipped_reward`, `owe_reward_behind_open_screen`, `show_reward` | 3.6 and 3.7 |
| Sets | `leave_set` | 3.6: the run in use has left its set; asks whether the run is over if it may be |
| Taking rewards | `take_reward_offer`, `commit_reward`, `commit_selected_removals`, `preview_selected_swap`, `toggle_removal`, `next_available_type`, `time_out_reward`, `time_out_reward_at`, `after_reward_taken` | |
| Skip, reroll, pin, ban | `slot_column`, `slot_in_column`, `slot_shown`, `action_needs_offer`, `slots_shown`, `offers_in_row`, `slot_under_cursor`, `move_to_slot`, `move_to_row`, `can_use_action`, `slot_card`, `use_action`, `press_action`, `confirm_slot`, `move_between_rows`, `move_along_slots`, `back_to_offers` | The slots under the offers, and the cursor between them |
| Change list | `describe_deck_change`, `clear_deck_change` | What a reward changed, shown beside the deck |
| Clocks | `run_tick`, `reward_seconds_left`, `deck_seconds_left` | |
| Runs | `on_run_finished`, `end_run_by_hand`, `show_owed_reward`, `discard_run`, `start_new_run`, `run_screens_from_menu`, `run_opened_from_menu`, `start_over_on_second_press`, `leave_deck_screen` | Starting over and the deck toggle only from the mod menu |
| Input | `move_offer_cursor`, `move_grid_cursor`, `take_draft_offer`, `on_draft_event`, `on_deck_event`, `on_reward_event`, `on_reward_type_event`, `on_reward_remove_event`, `on_reward_confirm_event`, `on_run_event` | One per state, dispatched by `on_run_event` |
| Shown deck | `show_deck_cards`, `mark_deck_card` | For the score screen and the sweep |
| Building the text | `add_reward_notice`, `add_run_progress`, `add_offers_heading`, `add_offer_card`, `add_slot`, `add_slot_help` (with `slot_help`, `slot_blocked`), `add_offer_text`, `add_reward_prompts`, `rebuild_draft`, `add_change_section`, `add_change_list`, `rebuild_reward_remove`, `rebuild_sweep`, `rebuild_reward_type`, `rebuild_deck`, `run_rebuild` | `rebuild_deck` also shows the run's seed word |
| Drawing | `load_art`, `load_deck_art`, `offer_x`, `draft_deck_shown`, `shown_offers`, `draw_card_box`, `draw_draft_deck`, `offers_signature`, `offers_are_new`, `highest_tier`, `draw_offer`, `slot_x`, `slot_y`, `draw_slot`, `draw_offers`, `draw_type_outline`, `deck_card_blocked`, `draw_deck_grid`, `run_draw` | Card images, offers with rarity effects, the deck grid |

### mod/screens/animations.cpp / animations.h
| Block | Functions | Purpose |
|---|---|---|
| Roulette | `roulette_gap`, `roulette_start`, `roulette_tick`, `roulette_skip`, `roulette_target`, `roulette_offers` | The cursor runs through offers to land on a pick already made |
| Sweep | `sweep_gap`, `begin_sweep_segment`, `sweep_prepare`, `sweep_waiting`, `sweep_forget`, `sweep_start`, `end_sweep`, `sweep_tick`, `sweep_skip`, `sweep_card_could_leave`, `list_sweep_candidates`, `find_sweep_targets` | The cursor runs over the deck to each card that left at random |

### mod/screens/offer_effects.cpp
`load_image`, `load_images`, `draw_image`, `fade`, `draw_flames`, `draw_burst`, `draw_offer_effect`,
`offer_effect_sound`: Remilia's flames behind uncommon offers and Tenshi's burst behind rare ones,
drawn from the game's own images, with their spell sounds.

### mod/screens/history.cpp
`card_list`, `describe_match`: one match's result and what its reward changed, as text for the score
screen.

### mod/screens/score_screen.cpp
| Block | Functions | Purpose |
|---|---|---|
| Entries | `score_entry_count`, `score_entry_match`, `open_score`, `score_viewed_match` | The draft and each match |
| Past decks | `view_deck_at`, `stop_viewing_past_deck`, `on_finished_deck_event` | The deck screen showing an earlier deck |
| Input | `on_score_event` | |
| Drawing | `add_score_summary`, `add_score_entries`, `score_rebuild`, `score_art`, `draw_score_deck`, `score_draw` | |

### mod/screens/rules_screen.cpp
| Block | Functions | Purpose |
|---|---|---|
| Opening | `open_rules_screen`, `rule_table_rows_shown` | Works out which choices are possible |
| Choices | `carry_on_under_new_rules`, `ask_to_go_back_to_run_rules`, `go_back_to_run_rules`, `start_over_from_rules` | 3.10 |
| Input and drawing | `on_rules_event`, `on_rules_restore_event`, `rebuild_rules`, `rebuild_rules_restore`, `rules_rebuild`, `rules_draw` | |

### mod/screens/end_screen.cpp
| Block | Functions | Purpose |
|---|---|---|
| Opening and choices | `open_end_screen`, `leave_end_screen`, `go_on_with_run` | Is the run over? |
| Input and drawing | `on_end_event`, `add_match_reason`, `add_set_reason`, `end_rebuild`, `end_draw` | |

### mod/screens/settings_screen.cpp
| Block | Functions | Purpose |
|---|---|---|
| Rows and help | `add_row`, `add_help_line`, `add_value_help`, `settings_help_shown`, `add_offer_rows`, `settings_menu_name`, `settings_menu_help`, `build_menu_rows`, `build_rows` | Each menu's settings and their help lines |
| Values | `choice_text`, `settings_value_text`, `edited_run_deck`, `settings_row_changed`, `settings_menu_changed`, `has_unsaved_changes`, `value_on_screen` | How a value reads; what changed |
| The file | `settings_path`, `read_settings_file`, `write_settings_file`, `file_with_rules` | |
| Moving and changing | `open_settings`, `scroll_to_cursor`, `rebuild_rows_keeping_cursor`, `move_settings_cursor`, `change_setting`, `reset_setting`, `open_menu`, `close_menu`, `leave_settings` | |
| Saving | `offers_off_screen`, `reason_not_to_save`, `list_affected_runs`, `save_settings`, `apply_rules_to_player_run`, `apply_rules_to_active_run` | 3.10 |
| Rule changes table | `runs_following_other_rules`, `settings_affected_runs`, `rule_table_line_count`, `already_listed`, `add_rule_change`, `add_menu_changes`, `describe_rule_changes`, `restore_rules`, `add_rule_change_table` | Also used by the rules screen |
| Text box | `text_entry_key`, `key_down`, `open_text_entry`, `key_pressed`, `typing_number`, `add_typed_letter`, `text_entry_update`, `settings_typed_row` | Typing the seed or Run ends after |
| Input | `on_settings_event`, `on_settings_confirm_event` | |
| Drawing | `settings_menu_y`, `is_deck_slot_row`, `add_settings_list`, `add_settings_confirm`, `add_settings_error`, `add_text_entry`, `add_setting_help`, `settings_rebuild`, `draw_deck_slot_icon`, `draw_settings_cursor`, `settings_draw` | |

### mod/screens/gallery.cpp
| Block | Functions | Purpose |
|---|---|---|
| Cards shown | `card_under_cursor`, `gallery_all_found`, `gallery_unlock_offered`, `gallery_third_row_beside`, `gallery_card_found`, `gallery_card_shown`, `input_order`, `compare_gallery_cards`, `open_cards` | Which cards, in which order, face up or down, outlined or not; `open_cards` frees the last list's sounds |
| Navigation | `open_kinds`, `open_gallery`, `on_kinds_event`, `on_characters_event`, `on_cards_event`, `on_gallery_event`, `gallery_character` | |
| Sounds | `play_card_under_cursor` | |
| Drawing | `load_gallery_art`, `found_of_kind`, `gallery_kind_name`, `count_of_kind`, `rebuild_gallery_kinds`, `rebuild_gallery_characters`, `rebuild_gallery_cards`, `gallery_rebuild`, `draw_gallery_cards`, `gallery_draw` | The 21 system cards fit with the third row beside the details |

### mod/screens/changes_screen.cpp: the Deck changes screens
| Block | Functions | Purpose |
|---|---|---|
| Players (`ST_OPPONENT`) | `screen_open_opponent`, `opponent_seconds_left`, `opponent_tick`, `on_opponent_event` | Waits for the opponent, then shows both changes |
| Spectators (`ST_WATCH`) | `screen_watch_render`, `screen_watch_close`, `watch_change`, `watch_no_change` | Opens itself when a change arrives; closes at the battle |
| Drawing | `load_share_cards`, `add_share_section`, `draw_share_card`, `rebuild_opponent`, `rebuild_watch`, `changes_rebuild`, `changes_draw` | Host on top, client below; cards in on the left, out on the right |

### mod/net/netlog.cpp / netlog.h
| Block | Functions | Purpose |
|---|---|---|
| Hooks | `netlog_install`, `hook_sendto`, `hook_recvfrom` | Swaps the game's import table entries; hides the mod's own packets |
| Reading packets | `analyze`, `log_first_of_kind`, `log_match_packet`, `log_match_player`, `find_in_profile`, `profile_text`, `compare_ids`, `hash_bytes`, `log_replay_request` | Logs packet kinds and `GAME_MATCH` decks; passes `GAME_MATCH` to spectator.cpp |
| For others | `netlog_match_seed`, `netlog_scene` | The shared match seed; scene names in the log |

### mod/net/peers.cpp / peers.h
| Block | Functions | Purpose |
|---|---|---|
| Peers | `find_peer`, `same_address`, `relation_name`, `forget_peer`, `forget_quiet_peers`, `forget_peer_in_flights`, `end_connection`, `maybe_announce` | Who this machine talks to: parent or child |
| Handshake | `send_hello`, `maybe_send_hello`, `on_hello`, `build_hash`, `peers_set_settings`, `put_u32`, `get_u32` | Hellos with settings, build, and version |
| Packets in and out | `peers_install`, `peers_on_send`, `peers_on_receive` | Called by netlog's hooks |
| Quitting | `peers_note_quitting`, `leave_opponent`, `on_quitting`, `peers_take_quit` | A player's quit before QUIT, told to the opponent's mod, for sets |
| Opponent | `opponent_relation`, `opponent_peer`, `peers_opponent_version_differs`, `opponent_settings_differ`, `peers_opponent_rules_differ`, `peers_opponent_seed_differs`, `peers_opponent_shares`, `peers_opponent_lacks_mod` | The warnings and sharing |
| Deck changes | `write_header`, `write_cards`, `read_cards`, `may_hear_changes`, `pump_changes`, `start_flight`, `peers_send_change`, `on_change`, `on_change_ack`, `is_game_match`, `stop_changes` | Delivery with acknowledgements and resends, passed down the tree |

### mod/net/spectator.cpp / spectator.h
| Block | Functions | Purpose |
|---|---|---|
| GAME_MATCH | `spectator_install`, `read_side`, `read_game_match`, `log_ids`, `spectator_on_match`, `spectator_on_sent_match`, `spectator_on_replay_request` | The decks each match started with: the base for changes and the fallback |
| Received changes | `arriving_change_match`, `changes_on_received`, `changes_on_connection_end`, `for_coming_match`, `spectator_next_change`, `spectator_side_status` | Kept per side for the coming match, with a status saying why none will come |
| Players sharing | `online_player`, `share_active`, `share_opponent_finished`, `share_opponent_change`, `own_character`, `own_change`, `share_note_opponent_left`, `share_opponent_left_since`, `share_own_side`, `share_profile_name`, `share_opponent_name`, `share_own_change`, `share_send_finished` | For the `ST_OPPONENT` screen |
| Sending | `spectator_player_frame`, with `send_match_status` | 3.8 |
| Fallback notice | `add_cards`, `build_notice`, `faded`, `draw_cards`, `spectator_render_battle` | Small cards at the start of the battle |

---

## 6. Tests, data, and tools

**tests/**: one file per core module (`test_deck.c` for `deck.c`, and so on), run by `test_main.c`
as `sts_tests.exe`, printing "N checks, M failed". `test_util.h` has the check macros. The tests also:
- read the real data files (`cards.csv`, `rarity.csv`, `settings.ini`, `card_sounds.csv`), paths
  given by CMake;
- check every `tr("...")` literal in `mod/` has a line in `data/lang/ja.txt`, and that ja.txt keeps
  no unused line (`test_lang.c`, with the file list from CMake: re-run CMake after adding a file);
- optionally check real profiles from `reference/` (`STS_TEST_PF`, `STS_TEST_RANDOM_PF`).

**data/**:
| File | Used by |
|---|---|
| `cards.csv` | `sts_card_db_parse`, embedded in the DLL |
| `rarity.csv` | `sts_rarity_parse`, embedded |
| `card_sounds.csv` | `sts_sounds_parse`, embedded |
| `lang/ja.txt` (UTF-8) | `sts_lang_parse` after conversion, embedded |
| `settings.ini` | Shipped beside the DLL; the defaults with comments |

**tools/**:
- `build_release.bat`: checks the x86 compiler, runs the tests, builds the Release DLL, and checks
  its imports.
- `package_release.py`: checks `STS_MOD_VERSION`, refuses uncommitted changes, zips the release with
  its debug files into `release/`, and scans for local paths and the user name.

**CMake**: the top `CMakeLists.txt` builds `core/` as `sts_core`, `tests/` as `sts_tests`, and, with
MSVC, `mod/` as `SlayTheScarlet.dll`. A new mod file goes in the list in `mod/CMakeLists.txt`.

---

## 7. Where to look when...

| You want to change... | Start in |
|---|---|
| What counts as a match for a reward | `deck_on_battle_frame`, `finish_match` (match.cpp) |
| When a set is over | `set_goes_on`, `sts_run_leave_set` (core/run.c), `check_sets_left` (match.cpp) |
| When an offer is given, and what it does | `sts_run_begin_reward`, `sts_run_reward_pick` (core/run.c) |
| Which cards are offered | `sts_offer_generate` (core/offer.c) |
| A new setting | `core/settings.c` (the table, defaults, hash), `data/settings.ini`, `build_menu_rows` (settings_screen.cpp), ja.txt, and the screen lists in `tests/test_settings.c` |
| A screen's layout | its `..._rebuild` and `..._draw` in its own file under `mod/screens/` |
| A new screen | a state in `screen_state` (internal.h), its file with `on_..._event`, `..._rebuild`, `..._draw`, and the three switches: `handle_event` (screen.cpp), `rebuild` and `draw_screen_parts` (screen_draw.cpp) |
| How the deck reaches the game | `activate_run_deck`, `write_active_deck`, `keep_run_deck_in_place` (run_deck.cpp) |
| Anything sent between machines | `peers.cpp` (format at the top of the file), `spectator_player_frame` |
| What a spectator sees | `changes_screen.cpp` (`ST_WATCH`), `spectator_render_battle` |
| The save format | `sts_run_serialize`, `sts_run_parse` (core/run.c) |
| On-screen text | `tr("...")` in the source, and `data/lang/ja.txt` in screen order |
