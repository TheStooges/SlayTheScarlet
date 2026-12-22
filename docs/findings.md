# Findings

What is known about the game, the protocol, and the mods this one lives with, from reading
sources and from probes in game. Addresses are for v1.10a.

The "probe" in the findings below was a throwaway logging mod, since removed. Its results are all
recorded here, and online logging now lives in `mod/net/netlog.cpp`.

## Reference material

- SokuDev org: https://github.com/SokuDev - SokuLib (reverse-engineered structures/addresses),
  ModTemplate (starting point), SokuMods (loader + many open-source mods to learn from).
- Relevant existing mods: EasyDecks (edits decks during netplay sessions), InfiniteDecks (deck
  storage), InGameHostlist / LabTool (in-game UI), FixMeiling236 (example of a determinism fix).
- A friend's netplay Practice Mode mod (shared interactive menu for both players, read-only for
  modded spectators) may be added to the repo as a reference for networking and menus.

### Findings from SokuDev/HandicapMod (`src/main.cpp`)

- Loader exports: `CheckVersion(const BYTE hash[16])`, `Initialize(HMODULE, HMODULE)` (install
  hooks, locate ini next to the DLL), `getPriority()`.
- Hooking helpers from SokuLib (no MinHook needed): `TamperDword` for vtables/imports
  (e.g. `VTable_BattleManager.onProcess` for per-frame battle logic), `TamperNearCall` /
  `TamperNearJmpOpr` for call sites, raw byte patches inside `VirtualProtect`, then
  `FlushInstructionCache`.
- **Max HP:** per-player max stored in `CharacterManager.objectBase.offset_0x186` (short).
  Patches at `0x46BCA4` (HP init), `0x481F36` (round reset -> custom hook), `0x488F86` (regen cap).
  Set in a hook on player init at `0x46DE31`.
- **Card meter gain:** scaled per player (`val * mul[playerIndex] / 100`, integer maths) via
  naked asm stubs at call sites `0x468B1E` and `0x487873`.
- **Deck load:** `loadDeckData` hooked via `0x437D23` can rewrite the in-match deck (including
  size). 13-byte NOP at `0x435DA4` is likely the 20-card size check. Its use of time-seeded
  `rand()` is an example of what NOT to do for match-affecting data.
- **Extra netplay data:** hooks `ws2_32` `sendto`/`recvfrom`; appends extra values to each deck
  array in the `GAME_MATCH` packet and strips them on receive. Changes packet size, so it breaks
  vanilla peers (fine for full mode only). Needs testing alongside Giuroll.
- Profile name in netplay: `SokuLib::getNetObject().profile1name + index * 32`.

### Findings from SokuLib headers (v1.10a addresses; structure comments are reverse-engineered, so verify)

- **Decks in memory:** `SokuLib::Profile` (globals `profile1`, `profile2`) holds
  `Dequeue<unsigned short> cards[20][4]` at offset 0x1AC: the in-memory form of the `.pf` decks.
  Candidate target for compatible-mode slot injection (write here instead of the file). NOT yet
  verified that character select or the packet actually reads from it.
- **Deck editor:** `ProfileDeckEdit` stores each deck as `Map<unsigned short, unsigned char>`
  (card ID -> count), which fits the copy limit being a per-ID check separate from deck size.
- **`GAME_MATCH` packet:** per player `u8 character, u8 skinId, u8 deckId, u8 deckSize,
  u16 cards[deckSize], u8 disabledSimultaneousButtons`; host then client, then `u8 stage, u8 music,
  u32 seed, u8 matchId`. The mod reads the seed from the host's packet (`HOST_GAME`, sent on the
  host, received on the client) for each match's reward rarity; that both see the same value is
  assumed from the layout, not yet checked over a real network. The buffer is sized for up to 256
  cards. The deck travels as an explicit
  card list, plus the slot number (`deckId`).
- **The mod's hello** (0.7): after its 11 bytes (header, flags, settings hash) come u32 a hash of the
  DLL file, u32 the settings hash without the set seed, u32 a hash of the seed, u8 the version's
  length and its text (see `mod/net/peers.cpp`). 0.6.1 reads only the first 11 bytes, so the
  protocol number stays 1, and a hello without the rest is from an older version.
- **Opcodes already in use** (pick mod message IDs outside these; the list may be incomplete):
  base game 0x01-0x0B, 0x0D, 0x0E; SokuRoll 0x10-0x14; AdvancedPracticeMode 0x15-0x17;
  DesyncDetector 0x20-0x21; Giuroll battle input 0x6B; Soku2 0xD3. Inner `GameType` events
  (`GAME_MATCH` etc.) are 0x01-0x0B. OnlinePractice's opcodes are unknown; ask its author.
- **Card tables:** `SaveDataManager` (instance at 0x899F60) has `systemCards` (0x9C) and
  `characterCards[20]` (0xA8), each `Map<int,int>` (see the probe findings below).
- **In-match deck:** `Player::deckInfo` (offset 0x57C) has `cardById` (`Map<int, CardInfo>` with
  name, type, cost-or-slot, description), `original` and `queue` ID deques, and `availSkills[32]`.
  Card lookup function at 0x436620.
- **Map node layout:** `Map::Node` is left, parent, right, value, color, isNil. `isNil` comes
  AFTER the value, so its offset depends on the map's value size (0x15 for `Map<int,int>`, 0x71 for
  `Map<int,CardInfo>`). Do not assume the modern MSVC layout.

### Findings from the probe (offline, v1.10a, verified in game)

- **Authoritative card data:** the game's own `data/csv/<folder>/spellcard.csv` and
  `data/csv/common/spellcard.csv`, readable through `SokuLib::CSVParser` (the `data` deque holds the
  cells). `SokuLib::getCharName` gives the folder name (e.g. Reisen is `udonge`, Cirno `chirno`,
  Meiling `meirin`). Under `th123e` the text is English. 21 names have a literal `<a> ` suffix to
  strip before display. Columns: id, name, type, cost-or-slot, description, an unknown flag, rarity
  (1-5, higher is rarer; 0 appears to mean it never drops at random, as with Catfish), three pairs
  of unlock target and its rarity (0,0 when unused), owner index (a system card's value is the
  character whose defeat awards it; Catfish is 21), display sort order. The flag does NOT mark the
  initially unlocked cards. In this install all skills are rarity 1, spells 2-5, and system cards 5.
  The Card Collecting Notes and flowcharts explain the unlock system these drive (not in this repo:
  https://drive.google.com/drive/folders/1SMToH54savI-kohoauLHBUqlog8rj2mr, with a local copy in the
  gitignored `reference/`). The mod does not use it, and `data/cards.csv` does not carry rarity or
  unlock targets yet.
- **Text is read at runtime:** `data/cards.csv` holds no names. The mod should read them from the
  game, so players see the language they launched with. `th123e.exe` is an 8 KB launcher for the
  same `th123.exe`, so addresses and the version hash are shared.
- **Card pools:** 482 cards. 21 system (0-20, type 0); 12 skills per character, 15 for Patchouli
  (type 1); 9-14 spells per character (type 2). Spell IDs have gaps and are per character: 213 is a
  different card for Patchouli, Cirno and Utsuho. The save's maps list exactly the same IDs as the
  CSVs on a save that has every card.
- **Skill inputs:** for skills, cost-or-slot is the input: 0=236, 1=214, 2=623, 3=421, 4=22. The
  three versions of a skill share it (100, 104, 108 for most characters; ID stride 5 for Patchouli),
  and the lowest ID is the default. The community writes these as d236 (default) and a421
  (alternate), in numpad notation; `sts_skill_label` produces that. Most characters use only 4 of the
  5 inputs. The numbers do not follow ID order.
- **Map values:** range 4 to 1166, probably copies owned from the unlock system (inferred, not
  confirmed). Whether a save with fewer than 4 copies restricts a deck is untested.
- **`cardById` is deck-only:** it holds the deck's unique skill and spell cards, no system cards, so
  it cannot be used as a pool or name list. Two of 18 dumps were missing cards, both on side 1, possibly
  because it is filled during background loading (not proven). Do not read it until the match has
  started.
- **`profile1`/`profile2`:** both are filled by the main menu and hold all 80 decks of the selected
  `.pf` files, matching the files as sets of cards.
- **Writing a deck to memory works offline:** overwriting `profile1.cards[c][s]` in place (same
  size, 20 cards) at the main menu or at character select changes the deck used by the next VS
  match, including `cardById` and the in-match `original` deck. Verified with Reimu as P1 in two
  matches, including a write between matches. The written deck stayed in memory across
  match -> select and title -> select, and no `.pf` file changed on disk after closing the game.
  Not yet tested: netplay and the `GAME_MATCH` packet, changing profile, and writes that change
  the deck size (these must allocate through the game's allocator).
- **The profile menu replaces a written deck:** with no scene change, the slot went back to the
  profile's own deck on each visit (the log first sees it on the title scene, with no menu open).
  The editor also shows the `.pf` deck, and saving from it wrote only the player's edit: the run
  deck did not reach the `.pf`, and the run deck was untouched. So real decks are safe, but a deck
  written once at the title is NOT enough: `mod/` rewrites the active run deck on every frame of
  offline character select (`VTable_Select.onProcess`), which reached the match after a profile menu
  visit. Netplay select scenes have their own vtables and are not hooked yet.
- **Input:** menus read the global `inputMgrs.input`, updated outside the scene. Character select
  reads `Select::leftKeys`/`rightKeys`, updated inside its own `onProcess`, so blanking its input from
  a hook does not stop it: skip its `onProcess` instead, returning its last value. Keep skipping until
  the closing button is released, or that press also picks a character.
- **Scene return values:** a scene's `onProcess` returns the NEXT scene. Returning a stale value from
  a paused scene really does switch scene (it jumped straight into a match), so only use a value
  seen on two consecutive frames as "stay".
- **Match results:** `CharacterManager.score` is rounds won (seen as 2 to 0). After a VS match the
  game shows a screen listing vanilla card unlocks, then character select. SokuLib's `VTable_Result`
  is NOT that screen: it is `CMenuResult`, the Result item on the title menu, and hooking it never
  fired. The post-match screen is `CMenuEnd`, vtable 0x859528, confirmed in game by replacing it
  (found from RTTI, and the code using `data/menu/result/result.dat` is next to its functions).
  `mod/` draws the card offer in its place, returning 1 from `onProcess` to keep the menu, and then
  leaves through the game's own exit path by holding `inputMgrs.input.a` at 1 until it closes. A run
  match with no offer due closes the screen the same way, without showing the list; a match with a
  different deck or character still shows the vanilla list, as normal play.
- **Skill input images:** `data/profile/deck2/022_SkillCard000Cost.bmp` to `004` (64x32) are the deck
  screen's images, one per skill input, in `cost_or_slot` order. The top half says "Skill Card", the
  bottom half has the arrows and button name. Paths load as `.bmp` though the archive holds `.cv2`.
- **Card effect sprites** (the effect probe, 2026-11-26, Practice mode; see roadmap item 15): a
  character object's `frameData->texIndex` is its image's place in
  `data/character/<name>/<name>.pat`'s image list plus 85 (checked on Remilia and Tenshi;
  presumably 85 shared images come first). Images load by
  `data/character/<name>/<image>.bmp`, held as 24-bit `.cv2` with black for nothing, drawn additive
  (blend mode 2). Remilia's Millennium Vampire (action 608) makes one object, action 858: a red
  flame aura, `bulletHa000` to `bulletHa019` (128x128), 2 frames each, looping, at 3x scale, centred
  on her (frame offset 64,101), fading in over its first 13 images. Tenshi's State of Enlightenment
  (action 606, sequence 1) makes a burst of action 856 objects: 12 sparks of `bulletCc001` in a
  ring, `objectDd000` (a glow, 5x to 6x) and `objectDe000` (a ring, 2x) 100 pixels below her, and
  red lightning, `spellBulletDa000` to `003` (128x128, 2 frames each), on her. A second run, logging
  every pose: the glow pulses between two poses every 2 frames and ends after 25 frames, the ring
  after 42, the sparks after 50; the lightning's fifth pose is a 20-frame blank, and it loops every 28
  frames for as long as the spell lasts. Remilia's flames loop every 40 frames, ending with the spell
  (684 frames in that run).
- **Game archives** (`th123a.dat`, `th123b.dat`, `th123c.dat`; 11,663 files): u16 file count, u32
  list size, then the list, XORed with MT19937 (seeded with list size + 6, low byte of each output)
  and then a rolling key (start 0xC5, step 0x83, step grows by 0x53). Entries are u32 offset, u32
  size, u8 name length, Shift-JIS name. File data is XORed with `((offset >> 1) | 0x23) & 0xFF`.
  `th123e.dat` has another layout. A `.cv2` image is u8 bits, u32 width, u32 height, u32 row width,
  u32 palette, then pixels; 24-bit images are stored as 4 bytes per pixel (BGRX), 32-bit as BGRA.
  Listed read-only with a throwaway Python script; nothing in the repo reads archives. Useful
  finds: `data/scene/select/bg` (gear background, 640x480), `data/stand/<folder>` (portraits,
  640x480), `data/stand/cutin/<folder>` (spell cut-ins), `data/scene/title/15_back` (title sky),
  `data/profile/deck2/name/<folder>` (name banners, 360x100).
- **Button names:** `profile1.keyboardBindings` holds DirectInput scan codes (name them with
  `GetKeyNameText`), and `controllerBindings` pad buttons counted from 0, while the key config screen
  counts from 1.
- **Card text layout:** descriptions are stored in fixed rows, padded with spaces where a sentence
  ends early and sometimes splitting a word: 36 bytes under `th123e`, 30 bytes (15 full-width
  characters) in the Japanese game, matching its deck editor. `createFromText` does not wrap, so
  `mod/` draws each row separately at the width for the game's language.
- **Battle manager:** pointer at 0x8985E4; player pointers at +0x0C (left) and +0x10 (right).
- **Keyboard keys (read from th123.exe with dumpbin, 2026-11-24):** the raw DirectInput buffer is at
  0x8A01B8 (a byte per scan code). Before the scene runs, 0x40A950 counts how many frames each watched
  key has been held, an int per scan code at 0x8998D8 (Esc, scan code 1, at 0x8998DC; watched keys are
  registered at 0x442A6A: Esc, then F1 and on). The game's key check, 0x43DE30(key, ...) through
  0x40AA60, takes a key as pressed when its count is exactly 1. So hiding a press from the game means
  changing that count (1 to 2: held, not pressed), not the raw buffer, which is read too early.
- **Online battle scene** (`onProcess` 0x4282F0 host, 0x4285C0 client): on the win quote (battle
  manager +0x88 == 6) it runs the battle manager's step (vtable +0x0C) and returns 8, character select,
  when that returns 1 (Esc), through 0x428394, where Giuroll sends its 0x6E.

### Findings from the property probe (Practice, v1.10a, checked against the wiki's frame data)

Checked with Komachi's 4A, 5A, DB (dash B), 5C and the Spiritual Strike Talisman against the
community wiki (see `debug/property_probe/README.txt` for the log). Names are SokuLib's.

- **Pose attack data** (`v2::CharacterFrameData`) holds what the wiki lists: `damage` as is (350, 800,
  700, 0); `ratio` is proration times 10 (940 is 94%); `limit` is the limit in per cent (0, 40, 10,
  60); `spiritdamage` is in spirit points, 200 to an orb (5C's 100 is the wiki's 0.5, and a blocked 5C
  took 100 off `currentSpirit`). `comboFlags` 01 is the wiki's "Rift" modifier (DB, 5C), 00 none.
  Guard: `midHit` and `lowHit` both set is "HL" (blockable either way), `lowHit` alone is "L" (DB).
  `attackType` is the hit's strength, for melee and bullets alike: on every block logged, 0, 1, 2 and
  3 put the defender in SokuLib's SMALL, MEDIUM, BIG and HUGE blockstun actions, so light, medium,
  heavy and superheavy (2A 0; 5A, j5A and the B bullets 1; 3A, 5AA, 5AAA, 5AAAA, DB and the 5C and
  6C bullets 2; the charged 6[A] and 3[A] 3, blocked into 157 and 153). It is not the density tier.
  A charged normal is the same action as the uncharged one in another sequence (6[A] is 302 sequence
  1, 3[A] 304 sequence 1), with its own attack data.
  A bullet's attack data is on its object's pose (5C's object action 801), not the player's.
- **Frame counts:** counting the action's first frame as frame 1, the wiki's startup is the first
  frame with an attack box, and its total is the frames until the action ends: 4A and 5A 9 / 3 / 26,
  DB 13 / 22 / 54, talisman 12 / 2 / 58, 5C's bullet from frame 25 of 65, all as the wiki says.
- **Frame flags:** the wiki's "motion cancel" is `highJumpCancellable` (5C from frame 33, as listed);
  `cancellable` runs from the first active frame on (4A and 5A 9-26). The talisman's invincibility, 1-13,
  is `meleeInvincible`, `projectileInvincible` and `grabInvincible` together. DB's `graze` flag runs 4-34
  on every DB logged (14 in one battle alone, facing both ways), where the wiki says 3-34: most likely
  the wiki is a frame off. Boxes come from the pose's pattern data, one set whatever the facing, so the
  probe's boxes read as facing right (the game must mirror them for a character facing left; not
  checked).
- **Advantage** matches the wiki once taken on the first active frame (5A -2, DB -20 on right block
  and -14 on wrong block, 5C -19), so the wiki's numbers assume the hit lands on its first active
  frame; a later one gains the frames in between.
- **Density and graze resistance** behave as `GameObject::checkProjectileHit` and `checkGrazed` in
  SokuLib say. Two 5C bullets (B1) met as `BULLET_COLLIDE_SAME_DENSITY` and both went; a B bullet erased
  Komachi's 5B bullets (action 800, lower tier) as `BULLET_COLLIDE_HIGH_DENSITY`; a grazed 5C bullet went
  on its tenth graze frame (`grazeCounter` 1 a frame while `collisionType` is `GRAZED`). The counter's
  last step happens as the bullet goes, so a probe sees one less. Where the tier itself is kept is still
  unknown (not `attackType`, which is the strength). A used-up bullet is not always removed at once: its
  `collisionLimit` reaches 0 when the density number or graze resistance is reached, and Reimu's
  Cautionary Border then stayed on screen about 25 frames more, its `grazeCounter` still counting (to 35,
  against a resistance of 10). Each contact or graze frame lowers `collisionLimit` for a frame and the
  game puts it back unless the bullet is used up, so it is used up when the limit stays at 0. A contact
  of the other kind can leave the limit lowered: a Border that took three same-tier contacts reached 0 on
  its first graze frame. The probe reads the counts when the limit stays at 0 ("used up" line).
- **Spirit regeneration** (the state line's refill rate, Komachi): 6 points a frame, so an orb (200) in
  about 34 frames and all five in about 167; in Hail 12 a frame. The delay before it starts
  (`spiritRegenDelay`, set one less than the frames waited) is 45 frames after a B bullet, 60 after a C
  bullet, 120 after a skill, and 300 after Hakurouken (card 3: two orbs, 800 to 400, from the dash it is
  played in).
- **Blue Sky** halves a skill's spirit cost at each skill cancel: four skills chained cost 200, 100, 50
  and 25 (an orb, then a half, a quarter and an eighth; `skillCancelCount` 1 to 4); outside Blue Sky
  every skill logged cost 200 (none was a skill cancel, so the cost of one there is still to see). The
  count is back to 0 once the player is free.
- **Guard crush** puts the defender in action 143 (`ACTION_GROUND_CRUSHED`, 145 in the air), not a
  blockstun action, for about 60 frames (sequences 0 to 2), with hitstop 9 and `untech` 16384. Each of
  five crushes by the charged 6[A] and 3[A] took one orb (`maxSpirit` 200 less, though 6[A]'s
  `spiritdamage` is 400) and so did two by Komachi's 5AAAA; a crush also fills the orbs left, as
  `currentSpirit` becomes the new `maxSpirit` (600 to 800 when a 5AAAA took `maxSpirit` from 1000 to
  800). Advantage on crush, on the first active frame: 5AAAA +25, Suika's 3[A] +14. A broken orb mends
  when `timeWithBrokenOrb` passes about 4790 (mended at 4790 to 4795): it goes back to 0, `maxSpirit`
  gains 200, and it climbs again while orbs are still broken. It climbs faster the more orbs are broken:
  5 a frame with one, 7 with two, 10 with three, 18 with four and 28 with all five (two players, every
  orb broken and mended one by one: 959, 685, 479, 266 and 164 frames). It is not reset when another orb
  breaks, only sped up, and it pauses in hitstop. Blocked the right way with one orb left, 6[A] and 3[A]
  took no spirit and did not crush (as 5AAAA, right-blocked, took none).
- **Magic Potion** (card 1, action 694) mends every broken orb at once (`maxSpirit` up 200 a frame to
  1000) and, for 360 frames (`magicPotionTimeLeft`, 360 down to 0), regenerates 10 points a frame instead
  of 6, from the frame after spirit is spent: `spiritRegenDelay` is still set but no longer holds it
  back.
- **Other system cards' fields** (SokuLib's names, each seen once): `stopwatchTimeLeft` is set to 50 and
  counts down. `sacrificialDolls`, `controlRod`, `tenguFans` and `drops` count the cards used, up to 4
  (`drops` reached 3, and all went back to 0 at the next battle). Each `drops` card adds about 420 frames
  of `dropInvulTimeLeft` to what is left (420, then 835, then 1251). `dragonStarTimeLeft` is set to 240
  and counts down.
- **Photosynthesis** (Patchouli's card 210, action 610) gives the same regeneration as Magic Potion, 10 a
  frame with no delay, while Patchouli is in its zone (a refill partly outside it averaged 8.13); how
  long the zone lasts is not measured yet. In it `currentSpirit` went past 1000 (to 1140, 1190 and 1390),
  and fell back when spirit was next spent; this is a base-game bug of Photosynthesis, not intended, but
  the game's own behaviour: leave it as it is.
- **Landing lag:** Komachi's j6A lands for 7 frames either way, with the same images, but on a whiff in
  its own sequence 1 (`stand cancellable`, no `guardAvailable`, so she cannot block) and on a hit in the
  normal landing, action 10 (`guardAvailable`). The lag is the loss of blocking, not extra frames.
- **Spirit Strike Talisman** (system card, action 695, seen on Komachi) is one sequence of 16 poses, all
  data a mod could change: invulnerable to melee, bullets and grabs on poses 0-5 (frames 1-13, by frame
  flags); one attack box on pose 5, -140,-280 to 140,0 around the user (frames 12-13); damage 0, ratio
  500 (50% proration), limit 60, untech 40, `canCounterHit`; recovery 45 frames over poses 6-15
  (durations 2, 4, 4, 11, then 4 six times); never cancellable; locks moveLock 10, actionLock 150.
- **Untech** (how long the defender cannot tech): a hit sets the defender's `untech` to the attack's
  `untech` times the combo's `comboRate` (proration) before the hit, rounded down; it replaces the timer,
  not adds to it. The first hit of a combo, or one that restarts it, uses the attack's value unscaled.
  Komachi: 6A and 5AA 45 at 0.94 gave 42; 5AAA 45 at 0.846 gave 38; 5AAAA 60 at 0.7191 gave 43; f5A 45 at
  0.80 and 0.6112 gave 36 and 27; j5A 25 at 0.64 gave 16; j8A 45 at 0.4096 gave 18. So an attack's untech
  and the `ratio` of the hits before it, both data, decide it. At 100% limit the defender cannot tech,
  whatever the timer: hits that took `realLimit` past 100 set untech the same way (f5A on Cirno, 80 to
  120: untech 27), yet she went launched (74), falling (78), knocked down (97) and lying still (98) with
  no tech. The game checks the limit in code; the threshold is not data, the limit each hit adds
  (`limit`) is.
- **Cancel rank is data**: `moveLock` and `actionLock` on each sequence (SokuLib's
  `CharacterSequenceData`, loaded from the character's files). Komachi's: 5A, f5A, j5A, 4A 10/20; 6A, 3A,
  j2A, j8A 20/30; 5AA 10/30, 5AAA 10/50, 5AAAA 10/100; B moves 30/40; C moves 40/50; skills 50/100;
  spells 100/150; Spirit Strike Talisman 10/150; system card 692 0/0. In 23 kinds of move-to-move cancel
  (normals to normals, B, C, skills and spells; B and C to C, skills and spells; C to skills; up to 5AAAA
  and skills to spells) the new move's `actionLock` was always higher than the old one's, during the old
  move's `cancellable` frames. That is a gate, not the whole rule: 4A and 5A both have 20 and 5AA 30, yet
  only 5A leads to 5AA, and each step of the chain only to the next, for every character (by the user's
  account), as pressing A during 5A becomes 5AA in the character's code; which moves an input reaches
  from the current one (chains like 5A to 5AAAA) is decided there. A move with the spells' 150 ranks like
  a spell. `moveLock` is what the game passes to its movement and system-card checks (SokuLib:
  `handleGroundDash(moveLock, ...)`, `handleHJInput`, the air dashes, flight, `useSystemCard(moveLock)`),
  so it likely ranks the move for cancels into movement and system cards (C, 40, cancelled into system
  card 692); how it is compared is not known. Only cancels that happened are logged, not refused ones, so
  equal values are untested.
- **Counter hits.** A hit counters when the defender's pose has the `chOnHit` frame flag and the attack
  has the attack flag SokuLib calls `crashHit` (0x400), which means the attack can counter-hit (the probe
  prints it as `canCounterHit`). Komachi's attacks without it, 5A (300), 2A (303) and DA (305), are the
  ones the user says cannot counter-hit; f5A, 6A, 3A, 4A (330), 5AA to 5AAAA (320-322), j5A to j8A
  (306-309), DB (408) and DC (418) have it and can. Two things override the pose: in Dust Storm every
  attack with the flag counter-hits whatever the defender is doing, and those without it do not (tested
  on all the Komachi attacks above); and Meiling's charge-up skill and spell make any attack counter-hit
  (her 4A, 330, has no flag and did), each forced counter using one of her `forcedCounterHits` (skill 530
  sets 1, spell 611 sets 256). A counter hit deals 4/3 of the attack's damage times the attacker's
  `counterHitDmgMultiplier`: it is 1, and 2 during Meiling's spell 611 (for 533 frames from the spell's
  start). Meiling's 4A: 200 plain, 266 forced by the skill, 532 forced by the spell; Komachi in Dust
  Storm 600 to 800, 900 to 1200, 1200 to 1600. Dust Storm does not change the multiplier. The attacker's
  `comboModifiers.counter` (bit 0x20) is set when a combo starts with a counter hit and left set until a
  combo starts without one. Two hits that restarted a combo on a still-damaged defender did not fit (746
  from 200, 1172 from 450, against 532 and 1200 on a fresh one); not explained.
- **Boxes in play** (`boxData` on the object, the probe's "boxes then" line) are the pose's boxes placed
  on the stage and mirrored for a character facing left: Tenshi's 5A box 24..118 became -118..-24 from
  her position. The pose data itself is written facing right.
- **`gpShort` and `gpFloat`** on the player are scratch values each character's code uses as a move needs
  (several change in flight, action 214, and in bullet moves), not lasting state. Read them while
  studying one move.
- **Density tier** is not `attackType`, `power` or the attack flags: over 17 kinds of clashing bullet
  (Komachi, Reimu, Sakuya, Suwako) none of these orders the winners above the losers. The pose values
  SokuLib has not named (`extra1-3`, `unknownA0/A2/A4`) were all 0 on the spell bullets compared.
- **Density number and tier are not kept on the bullet.** Reimu's Cautionary Border (skill 520, object
  815 seq 3, tier B) was erased by same-tier bullets (Komachi's 825 and 826) at density number 4 at level
  0, 5 at level 1 and 6 at level MAX, as the wiki says, and grazed out after 10 frames. Of everything the
  probe writes on the object (its fields, the unnamed ones, its creation data `customData`), only
  `collisionLimit` moved with the level (2, 3, 4 at creation), and it is not the density number
  (Komachi's 5C: density 1 with `collisionLimit` 1). So, as SokuLib's reimplementation of the check
  (`GameObject::checkProjectileHit(int density)`) has it, the density number is an argument the
  character's object code passes each frame, here chosen by the skill level; and the tier is decided
  where the game sets `collisionType` to HIGH or SAME density, in its code. Changing either means finding
  that code in th123.exe (SokuLib has no address for it), not changing data.
- **Subterranean Sun** (Utsuho's spell, action 612, objects 862 and an 855) recreates itself at once when
  erased, so against a same-tier bullet such as Iku's Swimming Oarfish Shot (action 660, object 860) it
  hits every frame until the limit: base-game behaviour, not the spell's usual one. Most of the ~200
  same-tier erasures of Iku's 860 in that test were this. Leave it as it is.
- **Spell cards:** the superflash sets the caster's `timeStop` to 40. On block, as the probe measures
  them on the first active frame: Komachi's 2A -4, 5AAA -24, spell 201 (action 601) -39.
- **Skill cards:** a skill's index (`skillIndex`, `effectiveSkillLevel[]`) is its card id minus 100.
  Playing card 104 (the other version of Komachi's first skill) set `[4]` to level 1 (`skilledSkillLevel`
  1) and `skilledSkillLevel[0]` to -1, and the skill's moves then ran with `skillIndex` 4.
- **Cancels are not all in the data:** 4A and 5A have the same `cancellable` frames and the same
  sequence locks (`moveLock` 10, `actionLock` 20), yet only 5A cancels into a dash: that is decided in
  the character's code. Locks seen: normals 10/20 or 20/30, bullets 40/50, DB 50/100, the talisman
  10/150.
- **The player's `collisionType`** is left over from the previous move and reset as an action starts
  (bullet moves start at HIT), so it only shows the move meeting something when it changes during it.
- **Practice can keep cards from being used up**, a setting: with it on the hand stays full, so a card
  leaving the hand is never seen. Turn it off to log cards. The Spiritual Strike Talisman is card 0,
  and its move is action 695.

### Findings from netplay (loopback, modded against an install without the mod, Giuroll on both)

- **A deck written to memory reaches the opponent.** With the run deck written to `profile1`, as host
  and as client, the sent `GAME_MATCH` carried it, the modded side loaded it, and the unmodded side
  visibly played against it (seen on screen, not logged). No packet change is needed. Compatible mode's
  slot injection works as designed.
- **Each side only sends its own deck.** A `GAME_MATCH` from the host has the host's deck and 0 cards
  for the client, and the reverse from the client. The other player's character bytes in that packet
  can be junk, and so can the client's own (seen as 2, skin 119, deck 246, while the match used the
  right ones), so do not rely on them. Packets are 59 bytes for two 20-card decks in total.
- **The local player's deck is in `profile1` on both sides.** As client the player is on the right
  (`rightPlayerInfo`) but their deck still comes from `profile1`. Which side a run deck is on follows
  from the role, not the profile.
- **Modes:** `mainMode` is 4 as host and 5 as client. After a match as client the scene hooked as
  `SelectServer` ran with mode 5, so use `mainMode` for the role, not which vtable fired.
- **The post-match screen is `CMenuEnd` online too**, and runs on top of the battle scene: both
  `onProcess` hooks fire every frame, so the game (and network handling) keeps running under it. The
  card offer goes there. Online scenes are never paused; offline character select may be. A vanilla
  opponent sees their Result screen and then a black screen until the modded player finishes, which
  is the game's normal wait. It is very tolerant: a wait of 28 minutes on the offer held, and the next
  match played normally, so the offer needs no timer. If the opponent closes their game during an
  offer, the offer still works and saves; character select then hangs until the game disconnects.
- **A disconnect during an offer** (seen with and without InGameHostlist) sends the game to the title
  with its network menu open. Game menus are drawn after the scene, so the menu covered the offer,
  and the offer kept reading buttons under it. Now the network menu's own `onProcess`/`onRender`
  (`VTable_ConnectMenu`, 0x859300) run the offer instead while it is open, so it shows straight away,
  and the menu appears once it is taken. These hooks go in on the first title frame, after every
  mod has loaded, to be the outermost. InGameHostlist still drew its host list and menu items over
  the offer: it draws with ImGui from EndScene whenever the top menu's vtable pointer is 0x859300
  (source: github.com/SokuDev/InGameHostlist). So while the offer is open the menu object points
  at a copy of the vtable, which hides it from such checks. Under any other title menu the offer
  pauses. The owed queue
  stays as a fallback.
- **Junk bytes in `GAME_MATCH`:** a client's own character byte was 110 in one packet and the
  opponent's character in another, so the packet log finds each deck by searching every profile slot.
- **Scene hooks and roles:** after a match, a client's select, loading and battle scenes all fired
  through the Server vtables with mode 5. Trust only `mainMode` for the role.
- **All runs use compatible rules for now** (`load_data` applies `sts_settings_force_compatible`),
  until full mode exists. Rules that are already compatible keep their fingerprint.
- **Packet types seen** (first byte): 0x01, 0x03-0x06, 0x0B, 0x0D, 0x0E, and 0x43, 0x6B, 0x6E, 0x9C.
  0x6B and 0x6E are Giuroll's (see the Giuroll notes; it owns 0x6B-0x80); 0x43 and 0x9C are from
  something else in the bundle. Pick mod message IDs outside all of these.
- **Port clash when testing on one PC:** `clientport` in `configex123.ini` must be 0 on the side that
  joins. If it matches the host's port, the two instances cannot connect.
- **Spectating cannot be tested on one PC:** a third copy could not spectate two copies connected to
  each other on the same machine. Spectator tests need at least one other person.
- **Stall when testing on one PC (2026-11-11, not this mod):** after connecting, the host stopped
  responding for about a minute before reaching character select, then carried on. It happened with
  this mod disabled in both copies, so the cause is elsewhere (another mod, a hidden Windows prompt, or
  the unfocused window). It went away after a restart, so it was probably something left over on the
  PC rather than a setting. The copies also differed in `giuroll.ini` `soku2_compatibility_mode`; keep
  it the same in both.
- **Reward options online (v0.3.1, played by the developer):** changing the when-you-get-an-offer,
  what-comes-in, what-leaves and copy settings in netplay worked, with no problems seen.
- **Spectating (a modded spectator, run in use, watching two unmodded players over a real
  network, 8 matches):** the mod stayed out of it. No offer, select or result lines were logged, as
  the spectator scenes are not hooked. A spectator receives one `GAME_MATCH` per match holding BOTH
  players' decks (99 bytes for two 20-card decks, against 59 between players), so the "P1 swapped X
  for Y" fallback can work on a spectator from the decks alone. The spectator also sends each
  `GAME_MATCH` on with the same decks and a deck byte counting up (5, 6, 7, 8), presumably relaying
  to spectators connected through it. Mind this before sending custom messages to spectators.
- **Spectating two modded players (v0.3.2, a real network, both with runs in use, the spectator
  logging its scenes and requests, Japanese game):** the spectator's scenes are `LoadingWatch` then
  `BattleWatch` (mode 6), and it sat on `LoadingWatch` for the whole offer and character select,
  about 60 to 95 s between matches, as the developer described. Each new `GAME_MATCH` (99 bytes, both
  decks) arrived just before its battle, numbered 1 to 4. Its replay requests read as the protocol
  doc says (u32 frame, u8 match): the first asked for match 0 from frame 0xFFFFFFFF, then each match
  from its start, with one reply per request (3,270 and 3,269 in match 1). The frame never went back,
  so the catch-up replay was not seen this time. When a player disconnected, the spectator got QUIT
  (0x0B). The player who stayed (client) took their offer after the QUIT, so the offer survived.
- **Both players modded (v0.1, a real network, both with runs in use, 6 matches with each side as
  host):** each side sent its run deck and the other loaded exactly that deck in every match. Both got
  offers (`who_picks=both`), and the changed deck reached the opponent in the next match, including
  after a restart. Closing the game or disconnecting during an offer kept it, and it came back on
  restart or could still be taken. Matches on another character or deck slot gave no offer, and
  stopping a run put the profile's real deck back. Spectating with two modded players is not tested.

### Findings from a real install (SOKU -REWIRED- v1.5, OCE lab ver)

**Profile `.pf` deck format** (verified by parsing a real profile end to end):

- 0x6A-byte header: controller config (leading `0xFF`, 11 int32 DirectInput keyboard scancodes,
  joystick button numbers). No deck data.
- Then 80 decks: 20 characters x 4 slots, in SokuLib character order (Reimu, Marisa, Sakuya,
  Alice, Patchouli, Youmu, Remilia, Yuyuko, Yukari, Suika, Reisen, Aya, Komachi, Iku, Tenshi,
  Sanae, Cirno, Meiling, Utsuho, Suwako).
- Each deck: `u8` card count, then that many `u16` little-endian card IDs, stored sorted. The
  format allows any size up to 255.
- Card IDs: system cards 0-20 (shared by all characters); skill cards 100-111 (12 per character,
  except Patchouli who has 15: 100-114); spell cards from 200 (up to 219). Use `data/cards.csv`
  rather than hardcoding the ranges.
- Players typically fill all 4 slots for every character, so compatible mode has no free slot:
  it must overwrite one and back it up, and the backup and restore must survive crashes.
- **Game-side validation (observed in game, using a randomizer-generated profile):** a deck with 5
  copies of one card shows as 19/20 cards in the deck editor (the extra copy is dropped), and
  starting a match with it gives **no deck at all**. So the 4-copy limit is enforced separately from
  the 20-card size check, and an illegal deck fails *silently* (no crash, no desync, just no deck).
  The mod must validate before writing a deck and read it back afterwards.
- A second, independently produced profile (see DeckRandomizer below) parses with the same layout,
  with decks written **unsorted**, and loads in game. Sort order is therefore not required by the
  reader, but write sorted decks anyway to match what the game itself produces.

**Installed mods to coexist with.** Goal: the mod is standalone and works alongside the usual
community bundle; don't require players to disable other mods. Enabled in a typical install:
Giuroll + Giuroll-UI, EasyDecks, OnlinePractice, InGameHostlist, PracticeEx, MemoryPatch,
ReplayInputView, SaveRep, ScoreTracker, and several smaller fixes. HandicapMod, InfiniteDecks and
LabTool are usually disabled.

- **Always chain hooks, never overwrite.** Character select `onProcess`/`onRender` are already
  wrapped by another mod before OnlinePractice loads.
- **EasyDecks can destroy a player's real deck while a run is in use.** Its editor (C on character
  select) reads the deck from profile memory, so it shows the run deck, and saving writes that to the
  `.pf`. Seen in game: Komachi's Deck 1 on disk became the run deck plus the player's edit. The run
  deck itself was unharmed, because online character select rewrote it. This differs from the
  profile menu, which shows and saves the real deck. So runs are refused while `EasyDecks.dll` is
  loaded (`blocking_mod` in `mod/run/run_deck.cpp`).
- **InfiniteDecks is incompatible for another reason** (from the developer, 2026-11-25): it replaces
  the four deck slots with a list of decks, so a run deck written into a slot could not be chosen.
  Runs are refused while `InfiniteDecks.dll` is loaded too. Both count as cheat mods in this
  community, so asking players to disable them is acceptable.

**OnlinePractice** (a friend's netplay mod; only its `.ini` and `.log` are available, not the
source). Its startup log shows the hook set for a netplay overlay mod that works under Giuroll:

| Hook (1.10a address) | Purpose |
|---|---|
| BattleManager vtable state0-7 `0x8588fc`-`0x858914`, onKO `0x858918`, render `0x858924`, inputs `0x85892c` | Per-frame battle logic |
| Character select onProcess: server `0x8574e0`, client `0x857538`; onRender: `0x8574e4` / `0x85753c` | Overlay on netplay character select (server = host, client = joining player) |
| Loading screen onProcess: server `0x857500`, client `0x857558` | Detect lock-in and count "battle N of the set" |
| `sendto`/`recvfrom` IAT `0x857290` / `0x857280` | Custom packets with a protocol version, exchanged at character select |
| Net server/client destructors, vtable `0x858cac` / `0x858d14` | Reset state when the connection closes |
| Giuroll exports `addRollbackCb` and `getVersion` (absent in 0.6.17 and older) | Register rollback callbacks so mod state is saved and restored |

Giuroll also overrides `HeapAlloc`/`HeapFree` (IAT `0x857174` / `0x857170`) to track memory for
rollback; OnlinePractice chains onto Giuroll's version. It draws its own text with a font atlas
on the D3D9 device. Its packet layout is not known; ask its author.

**OnlinePractice.dll** (binary inspected, no source). It is a 32-bit **Rust** DLL (GNU target), not
MSVC/SokuLib, so treat it as a behavioural reference only. It exports `CheckVersion` and
`Initialize`, performs a protocol-versioned handshake at the netplay character select, falls back
to normal play when the opponent's protocol differs, disables itself if it finds unexpected code in
`th123.exe`, and lets a modded spectator follow the players' state only when protocol versions
match. It warns that a packet with a vanilla pair before its marker makes spectators lose sync.
Its packet layout is not recoverable without reverse engineering; ask its author.

**DeckRandomizer.exe** (a community tool, source not in the repo; 32-bit MSVC Release console
program). Writes a complete random `output.pf` (80 decks of 20 cards, a fixed default header that
differs from a real profile in one key binding). Useful as a source of test profiles. **It can
produce illegal decks** (a 5-copy deck was observed), so do not trust its output as valid. Back up a
real profile before loading its output, because it replaces all decks and a key binding.

**Debug keys in this install:** F1 (in Practice, reduces HP by 1000, resetting at 0 to 10000; in VS
Com, toggles HP regeneration), F2 (fills the hand from the deck) and F3 (empties it) are available
offline but not in online play. They are useful for
in-game testing, because a match starts with an empty hand.

**Giuroll** (read from source, github.com/Hagb/giuroll-hagb, the maintained fork of
github.com/Giufin/giuroll; Rust). It hooks the game's packet read (after `recvfrom`, at 0x41DAEA):
first byte 0x6B is its battle input, 0x6E an opponent's Esc, 0x6C a probe it answers with 0x6D, and
**any other first byte from 0x6D to 0x80 is swallowed** (it sets the length to 0x400 so the game
drops it). So Giuroll owns 0x6B-0x80: never use a byte in that range. Making the game drop a packet
by its length is a trick a mod can use for its own packets too. Giuroll also watches the game's sent
packets (0x4171B4, 0x4171C7) and changes what is sent to spectators (only frames with a buffer of
them, at 0x42DAA6). It refuses to load if another netcode mod is present.

**Hisoutensoku protocol** (github.com/delthas/touhou-protocol-docs, `protocol_123.md`; incomplete,
not checked against the game). Top-level types: 0x01 HELLO, 0x02 PUNCH, 0x03 OLLEH, 0x04 CHAIN (every
0.5 s to children), 0x05 INIT_REQUEST (carries a game_id that keeps incompatible clients out), 0x06
INIT_SUCCESS, 0x07 INIT_ERROR, 0x08 REDIRECT, 0x0B QUIT, 0x0D/0x0E game data from parent/child
(sub-types: 0x01 LOADED, 0x02 LOADED_ACK, 0x03 INPUT, 0x04 MATCH, 0x05 MATCH_ACK, 0x08
MATCH_REQUEST, 0x09 REPLAY, 0x0B REPLAY_REQUEST). Spectators send REPLAY_REQUEST every 3 frames and
get GAME_MATCH (both decks) when a new match starts, else REPLAY (compressed inputs). It does not say
what the game does with an unknown first byte, or what a spectator sees between matches; SokuLib has
only `LoadingWatch` (0x858180) and `BattleWatch` (0x85758C) spectator scenes.

**Spectators, from the developer's experience:** spectators run Giuroll too (the community shares one
copy of the game), so a packet type in Giuroll's dropped range (0x6F-0x80) is ignored by every peer
without this mod, players and spectators alike. A spectator waits on the loading screen, unable to do
anything but leave, until the players finish character select; the result screen and character select
are never shown to it. Watch for this: a spectator is sometimes sent to the loading screen and then
back to the battle, where a fast-forwarded replay of the previous match plays. The cause is unknown; a
guess is that the spectator was behind and is still catching up on that match's inputs (Giuroll holds
back frames for spectators). So anything shown on a spectator's loading screen must be tied to the
match it belongs to (the `GAME_MATCH` match id), not to scene changes, and must survive a trip back to
`BattleWatch`.

**Privacy:** game logs contain the opponent's IP address and local Windows paths. Never commit
logs or personal profiles. Keep reference files from the game install in a gitignored folder.
