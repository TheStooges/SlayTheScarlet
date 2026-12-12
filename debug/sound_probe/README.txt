Sound probe and card sound tools (kept out of the repo; reference/ is gitignored)

These made data/card_sounds.csv: the probe logs every sound the game plays in a match, and the
scripts turn the log into table rows. They are not built or released. Kept in case a card needs
re-recording or a later feature touches sounds.

Files
  sound_probe.cpp, sound_probe.h   The probe. Patches the game's sound load (0x401AF0), a
                                   character's playSE (0x464980), and the sound manager's play
                                   (0x401D50), chaining into another mod's jump if one is there.
                                   Logs "probe file/se/play/card" lines to sts.log.
  card_sounds.py                   Turns a log into rows and merges them into the table. Run from
                                   the repo root: python reference/sound_probe/card_sounds.py
                                   <sts.log> [--dry-run] [--all] [--replace OWNER:ID] [--window N].
                                   --all lists every sound played, labelled where known.
  uses.py                          Lists each card move in a log with its side's sounds, once per
                                   frame (--common adds shared sounds, --last keeps each move's last
                                   use). Run from the repo root.
  audit.py                         Checks data/card_sounds.csv against the rules settled while tuning
                                   it. Run from the repo root.

Putting the probe back in the build
  1. Copy sound_probe.cpp and sound_probe.h into mod/, and add sound_probe.cpp to the source list
     in mod/CMakeLists.txt.
  2. In mod/main.cpp: #include "sound_probe.h"; call sound_probe_battle_frame() first thing in
     on_battle_process; and in Initialize, after the observer.txt check:
         strcpy(observer_path, dir);
         strcat(observer_path, "sound_probe.txt");
         if (PathFileExistsA(observer_path))
             sound_probe_install();
  3. Build, and put an empty sound_probe.txt beside the DLL to turn it on. Delete it afterwards:
     the probe patches game functions and makes sts.log large.

Recording notes (what was learnt while making the table)
  - A skill card's move is 500 + 20 * skill + 5 * version (+0 to 3), skill counting the
    character's skills in ID order. A spell is 600 + (ID - 200), or 650 + (ID - 200) for its other
    effect. System cards are 691 to 698; 690 declares a skill without doing it.
  - Rows leave out the card-use sound (054) on skills with other sounds, the declaration (023) on
    spells, hits and bounces unless asked for, crystals (026), menus (039, 040, 041, 061), the
    weather sound (053), and the opponent's sounds. A sound just before the card (a crouch) goes in
    at frame 0, the rest moved later by the same amount.
  - Outcomes in turn are separated by '>' (Reisen's Elixir, Sanae's Omikuji Bomb).
  - The game writes a new sts.log at each launch: copy it before starting the game again.
