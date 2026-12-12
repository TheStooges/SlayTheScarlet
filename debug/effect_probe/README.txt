Effect probe and archive tools (kept out of the repo; reference/ is gitignored)

These found the sprites and timings of the effects behind uncommon and rare offers (Remilia's
Millennium Vampire, Tenshi's State of Enlightenment; see docs/findings.md, card effect sprites).
They are not built or released. Kept in case another effect is wanted later.

Files
  effect_probe.cpp, effect_probe.h   The probe, for debug builds only (release builds compile it to
                                     nothing). In Practice mode it writes effects.log beside the
                                     mod: each player's action as it changes, each distinct frame of
                                     both players' objects (action, sequence, pose, image index,
                                     rectangle, blend, colour, offset from the player), and every
                                     pose change and the end of the objects whose actions watched()
                                     names (856 and 858; change them for another effect).
  list_archive.py                    Lists the game's archives read-only and prints the names that
                                     contain a filter: python -I list_archive.py <game folder> .pat
  extract_images.py                  Writes images as PNG, by the image numbers in effects.log:
                                     python -I extract_images.py <game folder> <character> <out
                                     folder> <number> ... (a number is the pattern file's image
                                     index plus 85). Needs list_archive.py beside it.

To use the probe again
  1. Copy effect_probe.cpp and effect_probe.h into mod/.
  2. Add effect_probe.cpp to the source list in mod/CMakeLists.txt.
  3. In mod/main.cpp, add #include "effect_probe.h", and call effect_probe_frame(); in
     on_battle_process, after deck_on_battle_frame().
  4. Build Debug, play the move in Practice mode, and read effects.log in the mod's folder.
  Undo the three steps before committing.
