# Changelog

What changed in each release of Slay the Scarlet. Releases are on the
[Releases page](https://github.com/TheStooges/SlayTheScarlet/releases).

## 0.9.5 - 2026-12-28

### Changed

- **More cards come with at least 2 copies** in rewards when your deck has none of them yet: every
  skill card; Sacrificial Doll, Grimoire, Tengu Fan, Control Rod and Three Heavenly Drops; the spells
  that level up, Yuyuko's "Resurrection Butterflies" and Reisen's "Grand Patriot's Elixir"; and, as
  in 0.9.4, Sword of Scarlet Perception and Illness Recovery Charm. Once your deck has a copy, they
  can come alone again. This replaces the 0.9.4 rule, which raised only rare skill and system cards,
  whether your deck held them or not.
- **A reward's offers never all come with 1 copy** when there are 2 offers or more, so those cards
  have room to be offered. An offer now gives about 1.95 copies on average (1.83 before).
- **Online, you and your opponent now get the same total of copies** whenever your offers' rarity has
  cards that fit it. Before, the totals differed in about a quarter of rewards.
- **The reward screen ignores Melee for a short time**, so mashing Melee after a match no longer 
  takes the first offer by accident.

### Upgrading

- Runs, `settings.ini` and finished runs from 0.9.4 carry on unchanged. Offers already on screen
  stay as they were saved; the next reward follows the new rules. A pinned card that comes back when
  your deck has none of it comes with at least 2.
- Both players should update, so that both get rewards under the same copy rules. Character select
  warns when your versions differ.

## 0.9.4 - 2026-12-22

### Changed

- **Ban takes the offer away**, as Pin does, instead of putting another card in its place.
- **Rare skill cards, Sword of Scarlet Perception and Illness Recovery Charm come with at least 2
  copies** in rewards, to entice taking them over A Penny Saved, which can still come alone.

### Upgrading

- Runs, `settings.ini` and finished runs from 0.9.3 carry on unchanged. A card pinned under 0.9.3
  with only 1 copy that now needs 2 comes back with 2.
- Both players should update, so that both get rewards under the same copy rules. Character select
  warns when your versions differ.

## 0.9.3 - 2026-12-20

### Added

- **Skip, Reroll, Pin and Ban** on rewards: four buttons under the offers, each usable once per run.
  Move the cursor onto one and press Melee, then Melee again to confirm, since none can be undone.
  - **Skip** ends the reward and leaves your deck as it is.
  - **Reroll** swaps every offer for other cards of the same rarity and copy count.
  - **Pin** sets an offer aside. You then take one of the others as usual. From the next reward on,
    the pinned card is an extra offer until you take it, which uses up that reward.
  - **Ban** replaces an offer straight away, and that card is not offered again in the run. Copies
    already in your deck stay.

  Several can be used on one reward. They are only on rewards (not the draft), and not there when the
  offered card is picked at random. The banned and pinned cards show in their slots. The score screen
  shows which buttons were used. The new **Deck manipulation** setting (`[reward] deck_manipulation`
  in `settings.ini`) turns them off: `once_per_run` (the default) or `never`.

### Changed

- **Runs no longer end on their own: the "Run ends" setting is gone.** End a run yourself instead.
  End run (the F7 menu's Strong Shot twice, which used to delete the run) now shows the run's results
  first, then deletes it. Start over on the deck screen shows the results too, then the new draft.
- **Spiritual Strike Talisman and Divine Raiment of the Dragon Fish count as Uncommon** in offers, in
  place of Rare. Sword of Scarlet Perception and Illness Recovery Charm are Rare instead, so a Rare
  offer's system card is now A Penny Saved, Sword of Scarlet Perception or Illness Recovery Charm.
- **Komachi and Sanae each have two Rare spells**, like every other character, so the same Rare
  spell no longer turns up in most of their Rare rewards. Komachi: Poor Fate "Short Life Expectancy"
  is Rare, Malice Sign "Irresolute Bound Spirit" Uncommon, and Death Song "Ferriage in the Deep Fog"
  Common. Sanae: Sea Opening "The Day the Sea Split" is Rare.

### Fixed

- **The mod's text no longer falls back to Courier New** on Windows that is not set to Japanese or
  lacks MS Gothic. The mod now uses the first font it finds of MS Gothic, Yu Gothic or Lucida Console,
  and the log names the one it chose.
- **One of Aya's skill cards plays all three of its sounds**, not just the first.

### Upgrading

- Runs from 0.9.2 carry on, with all four of Skip, Reroll, Pin and Ban unused, and the reward odds
  are unchanged. Both players should update, so that they are offered from the same rarities.
- Use the new `settings.ini`: one with `ends` or `ends_after` under `[run]` is refused. A run from 0.9.2
  that used Run ends shows "Rules changed".
- Runs that finished under Run ends can still be viewed, and started over.

## 0.9.2 - 2026-12-14

### Changed

- **Card rarities are rebalanced** so every character has a similar spread: about 12 Common, 6
  Uncommon and 3 or 4 Rare cards of their own, plus the system cards (12 Common, 6 Uncommon, 3 Rare).
  Most changes move a card down a tier, so more cards turn up in the frequent Common rewards, and each
  character's skills and spells are balanced within a tier, so no single card turns up far more often
  than the rest. The gallery's outlines show the new rarities.
- **Reward rarities are rolled 8:3:1** (Common, Uncommon, Rare), in place of 60/30/10: Rare rewards
  come a little less often (about 1 in 12), and no card comes up more often than a card of its type
  that is less rare. Each offer picks a type (system, skill or spell) before a card, so a type with
  few cards in a tier shows each of them more often. With the rebalanced rarities and 60/30/10, many
  characters' Uncommon skills or spells turned up more often than their Common ones. The rarities
  alone could not fix it: with 12 Common and 6 Uncommon cards, the best they allow is a tie. 8:3:1
  puts every character's tiers back in order (a few, such as a character's only Rare spell, are equal
  to the tier below).
- The draft's rarities are written 14:5:1 to match, the same odds as before (70/25/5).
- If an online match's seed was not seen, so that a reward's rarity and copies are rolled on this
  machine alone and may differ from the opponent's, the log now says so. Nothing changes in game.
- New tests check that the rarities stay in order for every character as `data/rarity.csv` is edited,
  and how rewards work for a deck full of Rare cards.

### Upgrading

- Runs from 0.9.1 and earlier show Rules changed, as the reward odds differ, and can only be started
  over. To keep one going under the new odds, set `allow_rule_changes=true` under `[run]` in
  `settings.ini` and choose to carry on.
- A seed from an earlier version gives a different draft, as the rarities have changed.

## 0.9.1 - 2026-12-12

### Changed

- **A standard way into the mod** - players can now input the "Use Card" button in the main menu
  to get into the mod. Previously, it was restricted to players with a Keyboard with an F7 key.
- **Added some tooling**, which can be used for enhanced logging of game sounds and effects. Primarily
  used to record sounds and effects for the mod, but may be useful for debugging as well.

### Fixed

- **Fixed a memory issue with sounds** which would cause sound memory to fill up and new sounds
  to not play.
- **Fixed various sounds** not matching their in-game counterparts, by re-recording them manually.

## 0.9 - 2026-12-11

### Changed

- **Every run shows its seed** on the deck screen, under the card count: the set seed, or for a
  random run a word such as `K7Q2-MX9P`. Type it in as the seed (Settings, Runs) to play the same
  draft again, with the same character and rules. Runs saved by an earlier version carry on, and
  show no seed.
- **The warnings that your opponent's rules or seed differ are off by default.** Turn them on in
  Settings, Netplay ("Warn about different rules"; `[netplay] rule_warnings`). A different version
  of the mod is always shown.
- **After unlocking the gallery, the cards you have not found yet show without an outline,** so they
  stand apart from the ones you have. They show their art as before.
- **Sharing deck changes with your opponent is on by default** (Settings, Netplay; `[netplay]
  share_changes`). It still needs both players to have it on. A `settings.ini` copied back from an
  earlier version keeps its own value.
- **The key prompts at the bottom of every screen are split the same way:** directions, then Melee,
  Weak Shot and Strong Shot, then Dash and Use Card ("play sound") on a line of their own.
- **Spectators see why a player has no deck change:** "Not playing a run deck." or "Not using the
  mod." in place of "No change yet." when the players have this version.

### Fixed

- **A run can only be started over, or its deck stop or start being used, from the mod menu.** The
  deck and score screens after a match offered both (Strong Shot twice, Dash), so a run's deck could
  be redrafted or swapped out in the middle of a set.

## 0.8.2 - 2026-12-03

### Changed

- **Spectators see the players' Deck changes screen** while the next match loads, in place of the
  small cards on the loading screen. It opens by itself as soon as either player takes their reward,
  fills in as the other does, and gives way to the match when it starts, with no button to press.
  The small cards under each player's side remain for a change that never arrived, at the start of
  the match.
- **The gallery shows all 21 system cards at once.** The 21st sits at the right of a third row, under
  the 20th, so the list no longer scrolls.
- The mod's screens were reorganised behind the scenes, each in a file of its own. Nothing should
  look or play differently: please report anything that does.

### Fixed

- The key prompts light up for the arrows they name: "Up/Down" for up and down only, "Left/Right"
  for left and right only. Before, any arrow lit every direction prompt.

## 0.8.1 - 2026-12-03

### Changed

- **New odds.** Draft picks are common 70%, uncommon 25%, and rare 5% of the time, still with at
  most one rare card per draft (75%, 24%, and 1% before). An offer brings 1, 2, 3, or 4 copies 6:3:2:1
  (8:4:2:1 before), so more copies come up more often.
- **Online, both players' offers after a match bring the same number of copies in all**, as they
  already share their rarity. How the copies are spread can differ: for example, 4/1/1 for one player,
  2/2/2 for the other.
- **The gallery shows each card's rarity** by the colour of its outline, as the offers do: grey for
  common, cyan for uncommon, gold for rare, and dark grey for the cards starting decks are made of.
  Rare offers' gold is a little brighter.
- **Rarity effects can be turned off** (Settings, Display; `[display] rarity_effects`): uncommon and
  rare offers then have no effects or sounds, and their outlines still show the rarity.
- The "rules have changed" screen says where to allow a run to continue under new rules, when the
  settings do not, and warns when continuing would end the run because "Run ends" is now lower than
  where the run is.

## 0.8 - 2026-12-02

### Changed

- **Runs can end after a number of wins or losses**, as well as after a number of matches. The match
  limit is now "Run ends" (Settings, Runs; `[run] ends` and `ends_after`), and the number goes up to
  20, typed in like the seed or stepped with left and right. Matches count, not rounds. The reward
  screen shows the wins or losses so far, and the score screen counts every match of a run, even one
  longer than the 100 matches it lists.
- **The time limit is on or off** (`time_limit=true` or `false`). On, there are 30 seconds to take an
  offer.
- "Show the deck so far" is now "Show the deck while drafting", to say where it applies.
- **Shorter, clearer text** on the Settings screen and elsewhere, with the Japanese to match. The
  settings' text in the translation file is grouped by menu, in the order the screen shows them.
- The README now says the mod needs Windows 8 or newer, which 0.7 already did.
- **Runs and `settings.ini` from 0.7 need starting over.** The rules are counted more simply, so every
  run shows that its rules have changed, and a `settings.ini` that lists settings no longer on the
  Settings screen is refused: take the new one and set it again.
- The README is ready for the open beta: what to report, and that runs may be reset between beta
  versions.

## 0.7 - 2026-11-26

### Added

- **Card rarity.** Every card is common, uncommon, or rare, and each pick's cards are all of one
  rarity. Rewards are common 6 times in 10, uncommon 3, and rare 1. Online, both players' offers
  after a match are of the same rarity. The draft is mostly common, sometimes uncommon, and seldom
  rare, with at most one rare card per draft. The rarities are a first draft for the community to
  balance.
- **Rarity shows on the offers.** Each offer's box is outlined grey, cyan, or gold. Uncommon cards
  burn with Remilia's flames from Millennium Vampire, and rare cards crackle with Tenshi's lightning
  from State of Enlightenment, each with its spell's sound as the offers appear.
- **Online warnings.** Beside "Opponent's rules differ", character select now also says when your
  opponent's version of the mod differs, or their set seed, for events. Nothing shows when they match.
- **More copies are rarer.** An offer gives 1 copy about half the time, and each extra copy is half
  as likely as one fewer: 4 copies about 1 time in 15.
- **Random character.** The F7 menu has Random between Settings and the Gallery. With the roulette
  animation on, the cursor jumps between characters at random and lands on one; the confirm button
  skips to it. With it off, the pick shows for a moment before its draft opens.
- **Key prompts light up.** A key's prompt at the bottom of the screen turns white while the key is
  pressed.

### Changed

- **A Display menu in Settings** holds the roulette animation and showing the deck while drafting, the
  settings that are not rules.
- **Runs from 0.6.1 need starting over.** Rarity changes the rules, so their character shows that the
  rules have changed.
- **`settings.ini` now holds exactly the settings on the Settings screen.** Settings and values that
  were only in the file (deck size, copy limit, cards per pick and per offer, fewest and most copies,
  add and remove rewards, offers at random, the mostly_* card types, card sounds, and a few unused
  ones) are no longer read: a file that lists them still loads, with their defaults.
- The Gallery's card counts line up on the right.

## 0.6.1 - 2026-11-25

### Changed

- **Offers give 1 to 4 copies by default**, chosen at random, where they always gave 1. You then
  choose that many cards for the offer to replace.
- **A simpler Settings screen.** Every setting now goes round past its last value, both ways. A few
  settings left the screen and are now only in `settings.ini`: cards per pick and per offer, fewest
  and most copies, and card sounds (the Sounds menu is gone; Use Card still plays a card's sounds).
  Card types steps through Weighted, One of each, and Random; "When you get an offer" no longer
  offers Random. A file that sets one of the others still works.
- Clearer names and help: "What comes into the deck" offers "Choose an offer", and "What leaves the
  deck" "Choose cards" or "Choose a type". "Show random picks" is now "Roulette animation", and says
  it only shows a random pick, which is the same either way. "Deck the run takes over" is now "Deck
  slot".
- Key prompts on every screen put the directions on one line and the buttons below.
- With EasyDecks or InfiniteDecks loaded, the F7 menu now only says that the mod does not work
  alongside it, and closes.
- Wording throughout leans less on the word "run".
- The README is rewritten and shorter.

### Fixed

- Opening a list of cards in the Gallery no longer plays the first card's sounds by itself.
- Bug fixes and performance improvements.

### Upgrading

- Delete the old `SlayTheScarlet` folder and unzip the new one in its place, then copy back your
  `runs` folder and `settings.ini` if you want to keep them.
- Your old `settings.ini` keeps 1 copy per offer, so runs carry on. With the new file instead, runs
  made under 0.6's defaults show Rules changed, as the copies differ. Choose "Go back to this run's
  rules" to keep 1 copy, or start over.

## 0.6 - 2026-11-25

### New

- **Deck changes for spectators.** A spectator with the mod sees, at the start of each match, the
  cards each player's deck gained and lost since the last match, under that player's side of the
  screen: green outlines for cards that came in, red for cards that left. When the players have the
  mod too, each change is sent as soon as it is made, so it shows on the spectator's loading screen
  while the players are still choosing. Otherwise it is worked out from the decks the spectator
  already receives, and shows at the start of the match. The mod only sends its own packets to
  machines that answer that they have it, so players and spectators without it are not affected.
  "Show deck changes when spectating" (Settings, Netplay) turns it off.
- **Rules check online.** When your opponent also has the mod and their rules differ from yours,
  character select says so at the bottom left, for tournaments where everyone should play the same rules.
  Only rules count, not settings such as sounds.
- **Share deck changes with your opponent** (Settings, Netplay; off by default). When both players
  have the mod and this on, after a match both see the cards each deck gained and lost. The first to
  finish their reward waits until the other is done.

### Changed

- On the screen for a run whose rules have changed, Back is now the first option, where the cursor
  starts.

### Fixed

- Online, Esc on the win quote no longer skips a run match's reward: it goes on to the offer instead.
  The reward is also saved as the win quote begins, so closing the game there keeps it for next time.

### Upgrading

- Delete the old `SlayTheScarlet` folder and unzip the new one in its place, then copy back your
  `runs` folder and `settings.ini` if you want to keep them. Runs from 0.5 carry on. The new settings
  (`[netplay] share_changes` and `spectator_changes`) take their defaults until changed, and saving
  from the Settings screen adds them to the file.
- Sharing deck changes, the rules check, and sending deck changes to spectators need 0.6 on the other
  machine too. Against an older version they stay off, as against a player without the mod.

## 0.5 - 2026-11-15

### New

- **Gallery.** A new entry at the bottom right of the main menu (F7) shows every card in the
  game, by type and then by character, laid out like the deck screen. A card shows once it has been
  offered to you in a run, at the draft or after a match, whether you took it or not, or was in a
  starting deck, and stays face down until then (Unlock the gallery shows them all). Skill cards are in input order (236, 623, 214,
  421, 22) and spell cards by cost. Use Card plays the sounds the card under the cursor makes in a
  match, taken from the game's own sound files.
- **Player 2.** In VS Player, player 2 can play a run too, with a run in use of their own: each profile
  now keeps its own runs. After a match, each side that played its run deck gets its own reward,
  player 1's first. On the F7 menu, a Player 1 / Player 2 switch above the characters chooses whose
  runs it shows, and the main menu's hint shows player 2's run in use. Runs from before this release
  are not carried over.
- **Card sounds.** On the draft, the reward screen, and the deck screen, Use Card plays the sounds of
  the card under the cursor. A new Settings menu, Sounds, has one setting, Card sounds
  (`[sound] card_sounds`): On Use Card (the default), Automatic (offers also play once the cursor has
  rested on them for a moment), or Off. It is not a rule, so runs carry on when it changes.
- **Choose the run's deck slot.** "Deck the run takes over" in Settings, Runs (or `[run] deck`) picks
  which of the character's decks a run deck replaces while in use: Deck 1 (the default) to 4, shown
  with the game's deck icon. A run in use moves to the new slot
  when it changes, and your own deck goes back in the old one. It is not a rule.

### Changed

- Key prompts name each button by what it does, with the key or pad button your profile uses:
  "Melee (Z): open".
- A setting that needs another one first (such as Chance of an offer) is greyed out and skipped
  instead of hidden.
- Deleting or starting over a run, and unlocking the gallery, warn with a sound on the first press.

### Upgrading

- Delete the old `SlayTheScarlet` folder and unzip the new one in its place, then copy back
  `settings.ini` if you want to keep it. Its new settings (`[run] deck`, `[sound] card_sounds`) take their
  defaults until changed, and saving from the Settings screen adds them to the file. Runs from earlier releases are not carried over: runs are now kept for each profile, in
  `runs/<profile name>/`.

## 0.4 - 2026-11-13

### New

- **Match limit and score screen.** A run can last a set number of matches, up to 20 (Settings, Runs;
  `[run] matches`, endless by default). The last match gives no offer, as its card would never be
  played: the run ends, Deck 1 goes back to your own deck, and a score screen shows your wins and
  losses, the rounds, and each match with the card it brought in. Choosing a match shows the deck as
  it was after it, with the cards that came in outlined in green and the ones they replaced in red.
  The score stays viewable from the character screen until you start that character over.
- **Set seed, for events.** A word typed in Settings, Runs (or `[run] seed`), off by default.
  Everyone on the same character gets the same draft and rewards for the same choices, and starting
  over gives the same draft back. Capitals count. The score screen shows the seed, the rules
  fingerprint, and how many times that character's run was started over under those rules.
- **Time limit on offers.** Up to 90 seconds (Settings, Rewards; `[reward] time_limit`), off by
  default. When it runs out, any choices already made are kept and the rest are made at random, and
  the deck screen afterwards moves on by itself after 15 seconds. The time spent is saved, so closing
  the game does not reset it.
- **Random picks are shown.** A card picked for you (with "What comes into the deck" on Random, or a
  time-out) is shown by the cursor running through the offers and slowing down onto it, and cards that
  leave at random by the cursor running over your deck and marking them. Each takes about 3 seconds.
  The confirm button skips it, and "Show random picks" in Settings, Rewards turns it off.
- **Go back to a run's rules.** When the rules have changed since a run was made, the rules screen can
  put that run's rules back in `settings.ini`. It first shows a table of each setting that would
  change, and names any other runs that would then show Rules changed.

### Changed

- The reward screen says which match it is, and with a match limit, of how many ("Match 2 of 5").
- The card table and the Japanese translation are built into `SlayTheScarlet.dll`, so the zip holds
  only the DLL, `settings.ini`, and the documents.
- `runs/active.txt` is replaced by `runs/state.txt`, which also keeps the count of runs started over.

### Upgrading

- Delete the old `SlayTheScarlet` folder and unzip the new one in its place, then copy back your
  `runs` folder and `settings.ini` if you want to keep them. `cards.csv` and the `lang` folder are no
  longer needed. An `active.txt` is moved into `state.txt` the first time the game starts.
- Runs from earlier releases carry on, but did not save their rules, so they cannot go back to them.

## 0.3.2 - 2026-11-11

### Changed

- A spectator with the mod now logs, in `sts.log`, when it moves between the loading screen and the
  battle, each match it is sent, and when it is sent back to replay the end of a match. This is for
  testing spectating; nothing on screen changes.

## 0.3.1 - 2026-11-11

### Changed

- The starting deck is revised. Its two system cards are strong, so the spell cards are weaker to
  balance them, and some characters start with a different skill:
  - Skills: Patchouli, Youmu, and Tenshi start with d214, Alice with d236, Aya with d421, Iku and
    Meiling with d623, and Utsuho with d22.
  - Spell cards: Marisa starts with Earthlight Ray, Alice with Seeker Dolls, Patchouli with Emerald
    Megalopolis, Yukari with Chen, Suika with Art of Oni Binding, Reisen with Crown Vision, Aya with
    Sarutahiko's Guidance, Iku with Swimming Thunder Shot, Tenshi with Scarlet Weather Pressure,
    Sanae with Mid-Day Supernova, Cirno with Fairy Spin, Meiling with Star Bullets, Utsuho with
    High-Tension Blade, and Suwako with Froggy Braves the Elements.
  - A run drafted with the starting deck on shows "Rules changed".
- Card types offered, how they are chosen, and the three type weights are now one setting,
  `card_types`, for the draft and for rewards: random (every card equally likely), weighted (each type
  about as often as the others, the default), mostly system, mostly skill, or mostly spell (that type
  more often than the others), or one of each. The old `types`, `offer_style`, and weight settings are
  ignored if a `settings.ini` still has them.
- The settings screen explains only the value selected, and the explanation changes as you change the
  value. "Win or lose" is now called "After every match".

## 0.3 - 2026-11-09

### New

- A settings screen: press F7 and choose Settings under the characters to change `settings.ini` in
  game. Only changed values are written, so the file keeps its comments. Saving checks the settings
  work, and names any started runs whose rules would change before it saves. The new rules apply
  straight away. The run in use stops if its rules changed, and comes back if they are changed back.

### Changed

- Pressing the start over button twice on the character screen now deletes the run and stays on that
  screen, instead of going straight into a new draft. Opening the character starts one. The button
  does nothing on a character with no run. The deck screen still starts over as before.
- The draft always adds one card per pick until the deck is full: 20 picks, or 12 with the starting
  deck. `picks`, `copies_min` and `copies_max` are no longer settings in `[draft]`; an older
  `settings.ini` that lists them still loads, and they are ignored. Rewards keep their copy range.
- Cards per pick and per offer go up to 3, as many as the offer screen fits.
- The starting deck's cards are built in. The card lists in `[starter]` are no longer settings; an
  older `settings.ini` that lists them still loads, and they are ignored. Only `enabled` remains.
- `who_picks` now reads as when you get an offer, from your own result: `both` (after every match),
  `winner` (only if you win), `loser` (only if you lose), or the new `random` (a chance, win or lose, set by
  `random_chance`, out of 100, 50 by default). Each player's mod applies it alone, so nothing is
  exchanged with the opponent.
- `who_picks=nobody` is gone, and an older file that says it reads as `both`. Its automatic swap is now
  two settings: the new `offer_pick=random` (one of the cards offered is picked for you) together with
  `replacement=random`.

### Fixed

- The screen for choosing what type leaves your deck now shows the deck, with the cards of the chosen
  type outlined. Long card names on the reward screens wrap instead of running off the screen.
- The boxes around cards in the deck grid are centred on the card.

### Upgrading

- The simplest way is a fresh install: delete the `SlayTheScarlet` folder from `modules` and unzip the
  new one in its place. That also deletes your runs and rules, so copy the `runs` folder and
  `settings.ini` back afterwards if you want to keep them.
- A run made under rules that changed in this version may show "Rules changed", such as a draft that
  used different copy settings.

## 0.2 - 2026-11-08

### New

- Japanese menus on the Japanese game (`th123`). The mod's text follows the game's language, and the
  translation is in `lang/ja.txt`. Under the English translation (`th123e`) the menus stay English.
- An optional starting deck, off by default. With `[starter] enabled=true` in `settings.ini`, each
  draft starts from 2 copies each of Spiritual Strike Talisman and Divine Raiment of the Dragon Fish,
  plus 2 copies each of a default skill and a cheap spell card chosen for each character, and 12 picks
  fill the rest. The cards can be changed in the same section. The character screen says when it is on.
- The character screen can start or stop using the selected character's run, with the same button as
  the deck screen.
- The mod's screens have a background: the game's gear backdrop, with the run character's portrait
  faded in, instead of plain black or the title menu showing through.

### Changed

- Left and right wrap around within a row on the character screen and in the deck grid, as up and
  down already did within a column.
- Starting over makes a sound on the first press as well as the second, so it is noticed.
- Card descriptions follow the line breaks the game uses, in English and Japanese, and the text of
  every card type now starts at the same height (skill text sat lower).
- The list of deck changes shows card names only.

### Fixed

- A disconnect during an offer no longer loses anything. The offer stays on screen in place of the
  game's network menu, which appears once the offer is taken. If a match still finishes while an offer
  waits, its reward is queued behind that offer.

### Online

- Tested between two players who both have the mod, as host and as client. Each plays their own run.

### Upgrading

- Replace `SlayTheScarlet.dll` and `cards.csv`, and add the `lang` folder. Keep `settings.ini` and the
  `runs` folder. To use the starting deck, copy the `[starter]` section from the new `settings.ini`
  into yours.
- Runs from 0.1 carry on. Runs saved by 0.2 do not load in 0.1.

## 0.1 - 2026-11-07

The first test release.

### Runs

- Press F7 on the main menu to choose a character. Each character has one run, saved in the
  `runs` folder.
- Draft a starting deck: 20 picks, each a choice of 3 cards. The deck so far is shown while you
  draft, unless `show_deck=false`.
- The deck screen lets you look through a run's deck, start or stop using it, or start over.
  Starting over needs two presses, so one slip cannot lose a run.
- Only one run is in use at a time. It replaces Deck 1 of its character in memory only, so your
  real decks, profiles and `score123.dat` are never changed.

### After a match

- After a VS match played with the run deck, the game's card unlock screen is replaced by a card
  offer: choose 1 of 3 cards, then choose which card in your deck it replaces, with a confirm step.
- An offer is saved as soon as it appears, so closing the game brings back the same cards rather
  than new ones. There is no time limit.
- A match on another character or deck slot is a normal match, with the usual unlock screen.

### Online

- Works online against a player without the mod, with Giuroll. The run deck is sent as a normal
  deck, and the opponent sees the usual black screen while you choose an offer.
- Offline, only player 1 uses the run deck.

### Settings

- Every rule is in `settings.ini`: draft length, offers per pick, copies per offer, which card
  types appear and how often, who gets an offer after a match (both players, winner, loser, or
  nobody for a random change), and whether a reward replaces chosen cards, a card type, or random
  cards.
- A run made under different rules can only be started over, unless `allow_rule_changes=true`
  lets it carry on when its deck is still legal.

### Known limits

- Decks are always 20 cards with at most 4 copies of a card, so `size_min`, `size_max` and
  `copy_limit` have no effect yet.
- The `add` and `remove` reward modes act as `replace`.
- Pick visibility, opponent deck display and items have no effect yet.
- Runs are refused while EasyDecks or InfiniteDecks is loaded, as their editors could save a run
  deck over a real deck.
- Two players who both have the mod have not been tested together.
