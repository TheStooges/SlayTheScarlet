Effect probe and archive tools (development only; never built into a release)

These found the sprites and timings of the effects behind uncommon and rare offers (Remilia's
Millennium Vampire, Tenshi's State of Enlightenment; see docs/findings.md, card effect sprites).
The probe is built into every Debug DLL and never into a release. Kept in case another effect is
wanted later.

Files
  effect_probe.cpp, effect_probe.h   The probe, for debug builds only (release builds compile it to
                                     nothing). In Practice mode it writes effects.log beside the
                                     mod: each player's action as it changes, each distinct frame of
                                     both players and their objects (action, sequence, pose, image index,
                                     rectangle, blend, colour, offset from the player), and every
                                     pose change and the end of the objects whose actions watched()
                                     names (856 and 858; change them for another effect).
  list_archive.py                    Lists the game's archives read-only and prints the names that
                                     contain a filter: python -I list_archive.py <game folder> .pat
  extract_images.py                  Writes images as PNG, by the image numbers in effects.log:
                                     python -I extract_images.py <game folder> <character> <out
                                     folder> <number> ... (a number is the pattern file's image
                                     index plus 85). Needs list_archive.py beside it.

Using the probe
  1. A Debug build includes it. From the x86 Native Tools Command Prompt, in the repo:
         mkdir build && cd build
         cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Debug
         cmake --build . --target SlayTheScarlet
     (The CMake option STS_EFFECT_PROBE is on by default in Debug, and a Release build refuses it.
     mod/main.cpp calls effect_probe_frame() each battle frame, under #ifdef STS_EFFECT_PROBE.
     -DSTS_EFFECT_PROBE=OFF leaves it out.)
  2. Play the move in Practice mode, and read effects.log in the mod's folder. Outside Practice the
     probe does nothing.
