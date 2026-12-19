# Design decisions

How the rules and the run save work, and the decisions behind them. The project rules are in
`CLAUDE.md`; the reverse-engineering findings in `findings.md`; plans in `roadmap.md`.

## Rules and offers

`core/` modules: `deck` (model, validation), `pf` (profile read/write), `pool` (card table), `rng`
(PCG32), `offer` (offer generator, applying a taken offer), `settings` (`.ini` parsing, validation,
compatible-mode override, fingerprint), `run` (draft and reward state machine, save format), `state` (runs/state.txt: run in use,
restart counts), `lang`
(translation files, checking each keeps its English line's %d/%s blanks), `sounds` (the card sound
table, `data/card_sounds.csv`), `util`.
`data/settings.ini` documents every setting and states the defaults.

Language: the game's text is Japanese unless `th123e` replaced its data, so `mod/text.cpp` checks
whether the game's card names are ASCII. If not, it loads `lang/ja.txt`. Card names and
descriptions always come from the game. System/Skill/Spell and cost labels stay English, as in the
Japanese game. Error details from `core/` are still English.

By decision, every card is in the offer pool, including Catfish and the two rarity 0 spells. The game's
unlock rules (rarity, sequences, story rewards) do not limit the pool, because players use a fully
unlocked save.

Offers roll a card type first and a card within it second, because a flat roll over all cards favours
system cards (21 of them, against 12 skills and 9-14 spells: about 45-50% of offers). By decision
(v0.3.1), one setting, `card_types`, picks how, separately for the draft and rewards: `random` (a flat
roll over all cards, so system cards come up most; `STS_OFFER_BY_CARD`), `weighted` (each type equally
likely, the default), `mostly_system`, `mostly_skill`, `mostly_spell` (that type weighs 4 against 1
and 1: two offers in three) and `one_of_each` (system, skill, spell in turn). The offer generator
still has `type_mask`, `style` and `weights` inside, which `card_types` fills in; only code can set
other values.

settings.ini matches the settings screen (by decision, 2026-11-26): it takes only the screen's
settings, and only the values the screen offers. Deck size and copy limit, cards per pick and per
offer, copies and copy odds, rarity and its weights, `random_chance`, and `card_sounds` are settings
only code sets, as are reward modes add and remove, `who_picks=random` and the mostly_* card types. A
file that lists them is refused, as with a typo (`sts_settings_parse`). `sts_settings_parse_all` takes
them all, for tests and for code such as items later. They are still in the fingerprint, and runs do
not save them, since they cannot differ. Settings for features not built yet stay out of the code (by
decision, 2026-12-02): items on/off and the opponent's deck display (`[items] enabled`, `[netplay]
opponent_deck`) were removed, and come back with their features.
Every setting is one row of `g_setting_defs` in `core/settings.c`: its section and key, whether it is
code-only, a rule (which runs save), or a preference, its kind, its field, and its step range. Parsing,
the screen, the rules a run saves, and rewriting the file all read that table.

No compatibility before the open beta (by decision, 2026-11-28): a `settings.ini` with settings that are
gone is refused, and run saves load only in the current format (`RUN_FORMAT_VERSION`). The fingerprint
hashes every rule, always, but for `[reward] deck_manipulation`: added after the open beta began, it is
hashed only when it is not the default, so that runs from v0.9.2 carry on. Runs may reset between beta
versions, and the README says so.

Rarity (roadmap item 15, built after v0.6.1): every card has a rarity in `data/rarity.csv` (common,
uncommon, rare or starter), built into the DLL like `cards.csv`, and the mod refuses to start if a
card has none. With rarity on (the default, for the draft and rewards), each pick first rolls a tier
for all its offers, as in Slay the Spire, from the tier weights, then the card type and the card
within that tier as before. Starter cards count by type (`sts_card_tier`): Spiritual Strike Talisman
and Divine Raiment of the Dragon Fish as uncommon (rare until 2026-12-16, see roadmap item 15), the
starter skills and spells as common. The tier
comes from the weights alone, whatever cards are left, and a tier with no card (or that runs out
part way) hands over to the nearest one with a weight, the lower first (rare to uncommon, then
common), so a pick is only short when no tier has cards left. A tier with weight 0 is never offered,
and `sts_offer_is_valid` refuses a saved offer of one. Defaults, by decision: the draft 14:5:1
(70/25/5 written as a ratio since 2026-12-14; 75/24/1 until 2026-12-03) with at most one rare card
(`draft_rare_max`; worked out from the deck, leaving out the starter's own copies, which have had no
rare card since 2026-12-16, and nothing is saved), rewards 8:3:1 (60/30/10 until
2026-12-14: with card_types=weighted each type gets a third of a tier, so a type with few cards in a
tier made each of them come up more often than the tier below; with 8:3:1 none does, which
`test_rarity_file` checks for every character and type). The settings are
always hashed, since rarity on is the new default; the tiers themselves are not, being built into
the DLL, which the version handshake covers.

A reward's tier is the same for both players of a match (by decision, 2026-11-26): if the host is
offered rare, so is the client. The match's tier roll comes from the `u32 seed` of the host's
`GAME_MATCH` (`sts_match_tier_roll`), which the host sends and the client receives, so both mods
get it without any packet of the mod's; offline, player 1 and player 2 share one local roll. Its
remainder by the total weight picks the tier, so players with the same weights agree even when one
of them has no cards of that tier and falls back. A match played while offers wait keeps its roll
with the owed reward (save format 4). Re-rolled offers after a rule change use the run's own state.

The total of copies over a reward's offers is shared too (by decision, 2026-12-03), but not how it is
spread: 4/1/1 for one player can be 2/2/2 for the other. The total is `offer_count` offers' copies
rolled with the copy odds from the match's roll, on a stream of its own so it says nothing about the
tier. Each player's own random state then spreads it over their offers, each way as likely as the
copy odds would make it offer by offer, so each offer's copies still follow the copy odds. A player
whose cards cannot take the total (near the copy limit, or with fewer offers than `offer_count`)
gets the nearest total they can take, the lower one if two are as near. The cards come from each
run's own random state.

Copy odds (`copy_odds`, built with rarity): `even`, `falling` (4:3:2:1) or `tapering` (6:3:2:1, the
developer's choice for the default since 2026-12-03, in place of 8:4:2:1), over the copy range. A
card that can only take part of the range (near the copy limit, or by_type's largest type) keeps the
proportions of the numbers that fit: tapering gives 1 or 2 copies 2:1, falling 4:3. The draft has none, its copies being always 1.

Rule interpretations in `core/` that may need revisiting with the community:

- `who_picks`, by decision (v0.3), says when this player gets an offer, from their own result alone:
  `both` (win or lose), `winner` (only if they won), `loser` (only if they lost), `random` (a
  `random_chance` in 100 chance, win or lose, 50 by default and stepping by 25 on the screen, from the
  run's saved RNG so a restart cannot reroll it). Each player's mod
  applies it alone and nothing is exchanged, which avoids any chance of a desync. With no offer the
  deck stays unchanged. Which card comes in is a separate setting, `offer_pick`: `choose`, or `random`
  (one offer is kept, saved as the only offer so a restart cannot change it). With `replacement=random`
  as well, the swap makes itself and the deck screen shows it.
- The draft adds one copy per pick until the deck reaches `size_min` (by decision, v0.3: `picks`,
  `copies_min` and `copies_max` left `[draft]`).
  Rewards keep their copy range, and add/remove grow or shrink the deck towards `size_max`/`size_min`.
- `copy_limit` is refused above 4 until the game's limit is patched (an illegal deck silently means
  no deck in game).
- REPLACE counts the copy limit before removing anything, so it stays legal whatever is removed.
- REPLACE never removes copies of the card being added, in any replacement mode, as that would waste
  the reward. The generator allows for this, so an offer that could not be completed is never made.

Runs save their random state and any offers on screen, so reloading cannot reroll a pick. A run made
under different settings is detected through the fingerprint. By default the player can then only
start over, or go back to the run's own rules (suggested by a community member, v0.4): offered when
`sts_run_rules_restorable` (the run saved its rules, format 3, and they still give its fingerprint).
It first shows each setting that would change (named as the settings screen names it) and the other
runs that would then show Rules changed, then rewrites `settings.ini` with those rules, keeping the
settings that are not rules. With
`allow_rule_changes=true` (off by default, not part of the fingerprint) they may also continue under
the new rules if the deck is legal under them; offers on screen survive this if still possible, so
editing the settings is not a free reroll.

A match finished while an offer still waits (see the disconnect finding in findings.md, under netplay) does not lose
its reward: it is owed, saved with the run (the `owed` line, with each match's tier roll),
and its offers come up once the waiting offer is taken, after the deck screen shows that change.

Save format 3 (v0.4) adds, after the `owed` line: the run's `seed`, `restarts` (starts over before
this run, for the set seed), `offer_frames` (time on the offers on screen, for the time limit), the
`rules` the run was made under (every rule setting as `section.key=value`, not `show_deck` or
`allow_rule_changes`, for putting them back), and a `history` of up to 100 matches (won, rounds,
opponent, and the cards that came in and left), plus a `finished` phase. A match joins the history
pending when it ends, and its change is filled in when its reward is settled, oldest first, so owed
rewards line up. An endless run forgets its oldest matches past 100 (`history_forgotten` keeps the
numbering). Version 1 and 2 saves loaded with these empty at the time; they no longer load (see
format 6). Older releases refuse a newer save as from a different version.

Save format 5 adds to the `matches` line the run's totals: matches won, rounds won, and rounds lost,
over every match, forgotten ones too. A run can end after a number of matches, of any kind, won, or lost
(`[run] ends`, `ends_count` and `ends_after`, up to 20; matches count, not rounds), and one that counts
only wins or losses can last longer than the history, so the end and the score screen use the totals, not the
history. What counts towards the end is the match whose reward is on screen and those before it:
a match owed behind it counts once its own reward comes up, and it is at that match that the player is
asked whether the run is over (The end of a run, below). No match is taken in after the one where the run
ends. `ends_count` and
`ends_after` are part of the fingerprint only while the run ends, so changing them on an endless run
changes no rules. Up to v0.9.2 `ends` was `endless`, `matches`, `wins` or `losses`: the last two still load,
as `matches` with `ends_count` won or lost, with the fingerprint they had, and are written the new way the
next time the settings screen saves.

Save format 6 adds, after the `seed` line, the run's `seed_word`: the set seed it was started with,
or the random word made for it, which the deck screen shows so the draft can be played again (the
seed is made from the word either way, the same hash as a set seed). The line holds a count before
the word, as a run loaded from format 5 has none: `seed_word 1 K7Q2-MX9P` or `seed_word 0`. Format 5
saves still load, without a word; older ones are refused.

Save format 7 adds, after the `offer_frames` line, an `actions` line: how often the reroll, the pin, the
ban and the skip were used, then the banned card and the pinned offer, each after a count of 0 or 1:
`actions 1 1 1 0 1 205 1 13 0 2`. Format 6 saves still load, with none used, and format 5 as before.
Format 7 also holds the sets (below).

## Skip, reroll, pin and ban (built 2026-12-16; the skip 2026-12-17, not yet played in game)

By decision (2026-12-17): each once per run, in rewards only (not the draft, which a set seed makes the
same for everyone), and none with `offer_pick=random`. Several can be used on one reward. One action per
reward was tried first and dropped. The score screen shows which were used.

Whether they can be used is one rule, `[reward] deck_manipulation`: `once_per_run` (the default) or
`never` (no buttons). `always` was tried, as a skip on any reward, one reroll on each and a new pin once
the last was taken, and dropped (2026-12-18): too strong, and a ban can only be once per run, since a
new ban replacing the last would be too much. At the default the rule is not in the fingerprint, so runs
from before it get all four. If the rules change to `never` while a card is pinned, its slot stays until
it is taken.

- Skip: the reward ends with nothing taken and the deck as it was. A pinned card stays pinned, and an
  owed reward comes up next, as after taking an offer.
- Reroll: every offer is replaced by other cards of the same tier with the same total of copies, or the
  nearest they can take, so what the match gave both players (its tier and total) stays shared. The
  cards replaced come back only if their tier has no others left.
- Ban: the offer is replaced at once, by a card of the same tier and copies, and is not offered again in
  the run. It cannot be undone or moved to another card. Copies already in the deck stay. System cards
  are banned for that run only.
- Pin: the offer leaves the screen and one of the others is taken as usual. From the next reward on it
  is an extra offer, the last one, until taken, which uses up that reward. It keeps its copy count; a
  reward where fewer fit shows that many, and one where none fit leaves it out. It can be of another
  tier than the rest, so the two players' rewards can then differ. The only offer cannot be pinned.

Neither the time limit nor the pinned offer is touched by a reroll or a ban. The new offers come from the
run's saved random state and are saved before they show, so a restart gives nothing back.

On screen they are slots in three columns under the offers, at the lower right (skip with reroll below
it, pin, ban), which the cursor must move to: as keys of their own, tried first, they were too easy to
press by accident. Melee on Skip or Reroll does it; on Ban or Pin it goes back to the offers to choose
one, with the slot still lit, and Weak Shot gives up choosing. Each needs a second press of Melee to
confirm, as none can be undone. A slot is a small button until it holds a card. The banned and the
pinned card show in theirs, small, with their rarity's outline, and their description at the lower left
when the cursor is on them. The pinned card is taken from its slot, so the offers themselves stay three
side by side. It is dark while it cannot be taken: on the reward it was pinned from, or when no copy
fits the deck.

Save format 7 also adds, after the `actions` line, `sets` (over, won, lost) and `set`, the one being
played: its matches and those won, how it stands, when the players parted, whether it is online, and
the opponent's profile name in hex; then `endless`, 1 once the player chose to go on when asked whether
the run was over, and the phase may be `ending`. Formats 5 and 6 still load, with no sets. Sets are kept
for every run, so a run can take on rules that count them.

## Sets (2026-12-17, not yet played in game)

By decision (2026-12-19), the default is a run that ends after 2 sets lost (`ends=sets`,
`ends_count=lost`, `ends_after=2`), for the community's tournaments ("Waunament"): double elimination.
Endless was the default before; a `settings.ini` that names `ends=endless` keeps it.

By decision, a set is the matches against one opponent until the two disconnect, at least one. There is
no set length ("first to"), so when and how they disconnect says whether the set is over. By decision
(2026-12-19): between matches, disconnecting ends the set, however it happened. During a match, the set
goes on, unless a player quit: closed the game (the X, Alt+F4) or pressed Esc. Esc in a match normally
sends both players back to character select without disconnecting, and quitting a match should never
happen in an event, so it counts as meaning it. Anything else during a match (Task Manager, a crash, the
connection) is taken as an accident.

Tested by the developer: the game sends QUIT in all of these cases, so QUIT alone cannot tell them apart.
The mod watches the window's close messages and Esc in battle, and a QUIT sent within 2 seconds of either
is the player quitting; it then tells the opponent's mod (`KIND_QUITTING` in peers.cpp) before the QUIT
goes. With a vanilla opponent only this player's own quit is known, so the opponent quitting looks like a
dropped connection. The player who quits finds their own set over when the game next starts, as a run
resumed at start-up does not know a match was cut off.

- **The last match gives its offer**, unlike a run ending after matches, as no one knows it is the last
  until it is too late to hold the offer back. At worst its card is never played.
- **Disconnecting** always leads to the title. Between matches, or quitting a match, the set is over. A
  match cut off by the connection keeps the set going against the same opponent (by profile name, taken
  on trust), however much later. Against anyone else it is a new set. A set is counted at the next match,
  or when the run ends. Offline, a match left is the player's choice, so it never keeps the set going.
  The 10-minute window to reconnect between matches is gone (2026-12-19).
- **Whoever won more matches won the set.** A tie counts only under `ends_count=all`.
- **The last set**, once over: on the title (after any offer), the player is asked whether the run is over
  (below). Cut off, nothing is asked: the players may meet again, and the set go on.
- **A match that starts a new set** after a last set that was cut off shows it was over: that match asks, as
  the match where the run ends, with its own reward owed. It is in the history, but its set is not
  counted.

## The end of a run (2026-12-19, not yet played in game)

By decision, a run whose rules end it asks the player "Is this the end of the run?", the same screen
whether it ends after matches or sets: at the match where it ends, before that match's reward, or on the
title after its last set ended. There is no "decide later": a set that may go on is not
asked about. The run waits in a phase of its own (`ending`, saved), so closing
the game asks again at the next start.

- **Yes** ends it and shows the score, as before. The match it was asked at gives no offer.
- **No** makes this run endless (`endless` in its save): its rules, `settings.ini` and other runs stay as
  they are, so it is not a rule change. The match's reward then comes up. The cursor starts on No, which
  can be undone by ending the run by hand; yes cannot.

To make up for no, and on its own, **a run with a match played can be ended by hand**, which shows its
score: Strong Shot twice on the character menu (in place of deleting it) or on the deck screen (in place
of starting over). The score screen then deletes it or starts it over as for any finished run. A run with
no match played (a draft, or a deck not yet used) is deleted or started over as before.

If the rules change while a run asks, it goes on under rules where it would not end there, and keeps
asking under rules where it would.

## Player 2, in local VS (built for v0.5, not yet played in game)

By decision, each profile keeps its own runs, so two players on one PC each have a run in use: player 1
on the left with `profile1`, player 2 on the right with `profile2`, in VS Player only (by decision,
player 2 never plays online). Runs live in `runs/<profile>/` (`run_XX.sav` and a `state.txt` with the
run in use and the restart counts), the folder named after the profile's file without `.pf`, with
anything but letters, digits, spaces and `- _ ( ) .` replaced and a hash added if anything was. The
gallery's cards found and its unlock stay in `runs/state.txt`, shared. Runs from before (in `runs/`
itself) are not picked up, by the rule on old saves. Player 2 on the same profile as player 1 has no
runs of their own. In `mod/run/run_deck.cpp`, `select_player` swaps the run-in-use values, so the rest of
the mod handles one player at a time; character select keeps both decks in place, the battle frame
works out each side's result, and `maybe_start_reward` gives player 1's reward and then player 2's,
straight after on the same post-match screen. The F7 menu has a Player 1 / Player 2 switch above the
characters; the screens, and the button names in their hints, follow the selected player.

Found with a probe (v0.5): each profile's own input (`profile1.manager.input`, `profile2.manager.input`)
does not update on the title screen, at character select or after a match, so a screen cannot read
player 2's controls alone. The shared `inputMgrs.input` updates everywhere and carries both players'
buttons (player 2's work the game's menus), so the mod's screens follow it: either player's buttons
work them. A profile's file and name (`profile.file`, `profile.name`) are set from the first title
frame, and player 2's is the one last used.
