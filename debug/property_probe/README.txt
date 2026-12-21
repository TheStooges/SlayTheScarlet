Property probe (development only; never built into a release)

Finds which value to change to alter a move or a player's stats: a card's damage or limit, a spell's
spirit regeneration delay, and so on. The probe is built into every Debug DLL and never into a release.
It only reads; nothing in the match is changed.

Files
  property_probe.cpp, property_probe.h   The probe, for debug builds only (release builds compile it
                                         to nothing). In Practice mode it writes properties.log beside
                                         the mod. Names in the log are SokuLib's, so each one can be
                                         found in lib/SokuLib/src (Player.hpp, GameObject.hpp,
                                         FrameData.hpp).

Using the probe
  1. A Debug build includes it. From the x86 Native Tools Command Prompt, in the repo:
         mkdir build && cd build
         cmake .. -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Debug
         cmake --build . --target SlayTheScarlet
     (The CMake option STS_PROPERTY_PROBE is on by default in Debug, and a Release build refuses it.
     mod/main.cpp calls property_probe_frame() each battle frame, under #ifdef STS_PROPERTY_PROBE.
     -DSTS_PROPERTY_PROBE=OFF leaves it out.)
  2. Play the move in Practice mode, and read properties.log in the mod's folder. Outside Practice the
     probe does nothing. A new properties.log is written at each launch: copy it first to keep it.

What the log holds (one line each, starting with the frame and P1 or P2)
  action      The player's action and sequence, when they change, with the character's name.
  state       The player's values that changed this frame, as "name before>after", with the action they
              changed in. The first line of a battle lists them all. To keep the log readable:
                - timers (spiritRegenDelay, invulnerability, untech, hitStop, ...) are written when
                  they are set or jump, and when they run out, not as they count down each frame;
                - gauges (currentSpirit, redHP) are written when they fall, when they start to
                  refill, and as "stopped at" where the refill ends.
  pose        The first time a pose is shown in a battle, by the player or by one of its objects:
              its duration and frame flags (stand, guarding, graze, invincibility, armour, ...).
              A pose that can hit has an "attack:" line too: damage, ratio (proration), chipdamage,
              spiritdamage, untech, power, limit, hit and block stun, card gain on hit and on block,
              hit speed, attackType, comboFlags, attack box count and attack flags (grazable, grab,
              unblockable, guardCrush, ...). These come from the character's pattern data, so each
              is a value of one pose, which a later change could set.
  object      Each object (bullet, effect, summon) of the player: "new" with its starting values when
              it appears, its changes (hp, collisionLimit, collisionType, grazeCounter, ...) after,
              and "gone" with how many frames it lasted, how it last met something, and its
              otherProjectileHit and grazeCounter then. #N tells objects apart within a battle.

Reading it
  - Flags SokuLib has no name for show as bitN.
  - The meaning of some values is not yet confirmed in game; note what each turns out to be in
    docs/findings.md once checked against a move whose numbers are known. Expected, to be checked:
    ratio is the proration (per cent kept), limit is the limit the hit adds, and attackType is the
    strength of a melee hit (light, medium, heavy, superheavy).
  - Bullets: density and graze resistance are two separate properties.
      Density is a tier (C, B, A, S) and a number, for bullet against bullet only. A higher tier
      erases a lower one on contact and loses nothing; the number is how many contacts with bullets
      of the same tier it takes before it is erased (B3: three B1 bullets). The object's
      collisionType becomes BULLET_COLLIDE_HIGH_DENSITY when a higher tier erases it, and
      BULLET_COLLIDE_SAME_DENSITY for each same-tier contact, which otherProjectileHit counts.
      Graze resistance is how many frames a player must graze it before it is erased, perhaps
      infinite. grazeCounter counts them (collisionType GRAZED).
    SokuLib's reimplementations of the checks (GameObject::checkProjectileHit and checkGrazed, in
    lib/SokuLib/src/GameObject.cpp) take the number from the character's code, 0 or less for no
    limit. So both numbers are likely constants in each character's code rather than pattern data,
    and the "gone" line is where to read them: otherProjectileHit and grazeCounter when it was
    erased. Check one against a known bullet first: the contact that erases it may come too late to
    be counted, so the count could be one short. Where the tier is kept is not known: look for a
    pose value that matches known tiers (attackType, power) in the "attack:" lines. Some bullets
    never meet others at all (Yuyuko's C bullets): their collisionType stays clear of the bullet
    types.
  - A value that the log shows changing on the player but that no pose holds (a spell's
    spiritRegenDelay, for example) is set by the character's code, not its pattern data: changing it
    later needs a hook on that code, not a data edit. The action it changed in says where to look.
  - Pattern data is the character's, shared by both players in a mirror match. Changing it is an
    in-match effect: full mode only, the same on both machines before the first frame (CLAUDE.md,
    netplay rules).
