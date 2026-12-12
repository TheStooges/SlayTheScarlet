Sound probe and card sound tools (development only; never built into a release)

These made data/card_sounds.csv: the probe logs every sound the game plays in a match, and the
scripts turn the log into table rows. The probe is built into every Debug DLL and never into a
release. Kept in case a card needs re-recording or a later feature touches sounds.

Files
  sound_probe.cpp, sound_probe.h   The probe. Patches the game's sound load (0x401AF0), a
                                   character's playSE (0x464980), and the sound manager's play
                                   (0x401D50), chaining into another mod's jump if one is there.
                                   Logs "probe file/se/play/card/match" lines to
                                   sounds.log, beside the DLL.
  card_sounds.py                   Turns a log into rows and merges them into the table. Run from
                                   the repo root: python debug/sound_probe/card_sounds.py
                                   <sounds.log> [--dry-run] [--all] [--replace OWNER:ID] [--window N].
                                   --all lists every sound played, labelled where known.
  uses.py                          Lists each card move in a log with its side's sounds, once per
                                   frame (--common adds shared sounds, --last keeps each move's last
                                   use). Run from the repo root.
  audit.py                         Checks data/card_sounds.csv against the rules settled while tuning
                                   it. Run from the repo root.

Using the probe
  1. A Debug build includes it. From the x86 Native Tools Command Prompt, in the repo:
         mkdir build && cd build
         cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Debug
         cmake --build . --target SlayTheScarlet
     (The CMake option STS_SOUND_PROBE is on by default in Debug, and a Release build refuses it.
     mod/main.cpp installs the probe in Initialize and calls sound_probe_battle_frame() each battle
     frame, both under #ifdef STS_SOUND_PROBE. -DSTS_SOUND_PROBE=OFF leaves it out.)
  2. It is on whenever the DLL loads: it patches game functions and makes sounds.log large (sts.log
     only says the probe is in). Play the cards in Practice, then copy sounds.log before starting
     the game again.

Recording notes (what was learnt while making the table)
  - A skill card's move is 500 + 20 * skill + 5 * version (+0 to 3), skill counting the
    character's skills in ID order. A spell is 600 + (ID - 200), or 650 + (ID - 200) for its other
    effect. System cards are 691 to 698; 690 declares a skill without doing it.
  - Rows leave out the card-use sound (054) on skills with other sounds, the declaration (023) on
    spells, hits and bounces unless asked for, crystals (026), menus (039, 040, 041, 061), the
    weather sound (053), and the opponent's sounds. A sound just before the card (a crouch) goes in
    at frame 0, the rest moved later by the same amount.
  - Outcomes in turn are separated by '>' (Reisen's Elixir, Sanae's Omikuji Bomb).
  - The probe writes a new sounds.log at each launch: copy it before starting the game again.
