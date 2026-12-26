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
spread: 4/1/1 for one player can be 2/2/2 for the other. The total is rolled from the match's roll,
on a stream of its own so it says nothing about the tier, each total as likely as rolling
`offer_count` offers' copies one by one with the copy odds would make it, except that with 2 offers or
more the total leaving every offer at `copies_min` (1/1/1) is never rolled (by decision, 2026-12-23; see
the fewest copies below). Each player's own random state then spreads it over their offers, each way as
likely as the copy odds would make it offer by offer, so each offer's copies follow the copy odds less
the all-at-fewest case: tapering's 6:3:2:1 becomes 9:6:4:2 over three offers. A player
whose cards cannot take the total (near the copy limit, or with fewer offers than `offer_count`)
gets the nearest total they can take, the lower one if two are as near. The cards come from each
run's own random state.

Copy odds (`copy_odds`, built with rarity): `even`, `falling` (4:3:2:1) or `tapering` (6:3:2:1, the
developer's choice for the default since 2026-12-03, in place of 8:4:2:1), over the copy range. A
card that can only take part of the range (near the copy limit, or by_type's largest type) keeps the
proportions of the numbers that fit: tapering gives 1 or 2 copies 2:1, falling 4:3. The draft has none, its copies being always 1.

In rewards, a card the deck has none of comes with at least 2 copies (`STS_NEW_CARD_COPIES_MIN`,
`sts_offer_copies_min`; by decision 2026-12-23) if it works better with more than one copy: every skill
card; the system cards Sacrificial Doll, Grimoire, Tengu Fan, Control Rod, Three Heavenly Drops and the
rare ones other than A Penny Saved (Sword of Scarlet Perception, Illness Recovery Charm); and the spells
that level up, Yuyuko's "Resurrection Butterflies" and Reisen's "Grand Patriot's Elixir". Rarity on or
off makes no difference. Once the deck has a copy, the card can come alone again. This replaces the rule
of 2026-12-21 that raised only rare skill and system cards, whether or not the deck held them. Not a
setting: the new behaviour, the same for everyone. Such a card is only offered when 2 copies fit, and its
copies keep the proportions of 2 to 4 (tapering 3:2:1). The draft, whose copies are always 1, is
unchanged. A pinned card that comes back when the deck has none of it comes with at least 2.

So that these raised minimums keep the shared total of copies (above), the offers are picked against it:
a card is only eligible if its fewest copies leave room for the offers still to come, each at
`copies_min` (`fitting_candidates`). Only if no card in the tier fits does the pick ignore the total,
and the player gets the nearest total they can take. When the total binds nothing, the offers are what
they would be without it. This is an attempt, not a guarantee (by decision, 2026-12-23): before it, the
two players' totals differed in about 28% of rewards (default rules); now they agree whenever the tier
has cards that fit (`test_offer_shared_copies_raised`).

A total of 3 over 3 offers would leave no room for any such card, and 4 for only one, and the share a
skipped card loses goes to its tier's other cards of its type, so within the system cards a 1-copy card
came up more often than a 2-copy card one tier below it (A Penny Saved about 1.3 times as often as Three
Heavenly Drops or Tengu Fan). Never rolling the all-at-fewest total (above) is the fix chosen, with the
copy odds kept at tapering: falling or even would let more of these cards through but change how many
copies every reward gives. Measured over every character with a deck holding none of these cards: they
make up 40% of offers (44% if the totals could differ, 35% with 1/1/1 allowed), no card comes up more
often than a card of its type one tier below, and an offer gives 1.95 copies on average (1.83 before).

A reroll aims for its own earlier total the same way, but still puts off the cards it replaces: in the
small rare tier those can be the only ones that fit, and a different card matters more there than the
same total.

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
over every match, forgotten ones too. A run can last longer than the history, so the score screen
uses the totals, not the history.

Save format 6 adds, after the `seed` line, the run's `seed_word`: the set seed it was started with,
or the random word made for it, which the deck screen shows so the draft can be played again (the
seed is made from the word either way, the same hash as a set seed). The line holds a count before
the word, as a run loaded from format 5 has none: `seed_word 1 K7Q2-MX9P` or `seed_word 0`. Format 5
saves still load, without a word; older ones are refused.

Save format 7 adds, after the `offer_frames` line, an `actions` line: how often the reroll, the pin, the
ban and the skip were used, then the banned card and the pinned offer, each after a count of 0 or 1:
`actions 1 1 1 0 1 205 1 13 0 2`. Format 6 saves still load, with none used, and format 5 as before.

## Ending and starting over (by decision, 2026-12-19, not yet played in game)

Runs no longer end on their own. Ending a run after a number of matches, wins, or losses (`[run] ends`
and `ends_after`, v0.8) is gone, and with it the plan to end runs after a number of sets: by the
developer's decision on PR 9, an automatic end raised more cases to settle (what a set is, how players
disconnect, whether the run is really over) than it was worth. A run ends when the player ends it:

- **End run** (F7 menu, Strong Shot twice, before "delete run"): the run is deleted at once (and counted
  as started over, as before), then its results show on the score screen, which leads back to the menu.
  Opening the character starts a new draft.
- **Start over** (deck screen, Strong Shot twice): a new draft replaces the run, as before, and is saved
  at once; then the old run's results show, leading on to the new draft. Going back to the deck the draft
  left, with the same seed, was built and then dropped by decision (2026-12-20): next to Start over it
  would only confuse (roadmap item 20 stays an idea).

The results are shown only for a run that has played a match. The score screen shows a copy of the run as
it was, marked finished in memory and never saved, so closing the game there loses nothing. Its title
still says the run is over; its last match is numbered like the others, as it gave its offer.

A save from before this, finished under the old setting, still loads and shows its score, and can be
started over. `[run] ends` in `settings.ini` is refused like any setting that is gone (no
compatibility before the open beta), and in a run's saved rules it is skipped (`rule_removed`). The
fingerprint hashes a 0 where `run_ends` was, as an endless run did, so runs from 0.9.2 carry on.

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
- Ban: the offer leaves the screen, as with a pin, and its card is not offered again in the run.
  Until 2026-12-21 a card of the same tier and copies took its place; by decision after playtesting,
  nothing does now. The only offer cannot be banned. It cannot be undone or moved to another card.
  Copies already in the deck stay. System cards are banned for that run only.
- Pin: the offer leaves the screen and one of the others is taken as usual. From the next reward on it
  is an extra offer, the last one, until taken, which uses up that reward. It keeps its copy count; a
  reward where fewer fit shows that many, and one where none fit leaves it out. It can be of another
  tier than the rest, so the two players' rewards can then differ. The only offer cannot be pinned.

Neither the time limit nor the pinned offer is touched by a reroll or a ban. A reroll's new offers come
from the run's saved random state and are saved before they show, so a restart gives nothing back.

On screen they are slots in three columns under the offers, at the lower right (skip with reroll below
it, pin, ban), which the cursor must move to: as keys of their own, tried first, they were too easy to
press by accident. Melee on Skip or Reroll does it; on Ban or Pin it goes back to the offers to choose
one, with the slot still lit, and Weak Shot gives up choosing. Each needs a second press of Melee to
confirm, as none can be undone. A slot is a small button until it holds a card. The banned and the
pinned card show in theirs, small, with their rarity's outline, and their description at the lower left
when the cursor is on them. The pinned card is taken from its slot, so the offers themselves stay three
side by side. It is dark while it cannot be taken: on the reward it was pinned from, or when no copy
fits the deck.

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
