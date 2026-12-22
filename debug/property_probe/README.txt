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
  action      The player's action and sequence, when they change, with the character's name, the
              player's position (x,y; the small position box drawn below the character) and which
              way they face.
  move        A move's frame data, written when it ends. A move is an action from 5A (300) on:
              normals, bullets, skills and spells. Frame 1 is its first frame, the one where the
              action starts.
                startup     frames before its first active frame ("first active frame" gives the
                            other common way of counting, startup + 1);
                active      frames its own attack boxes (hitboxes) are out, all spans together;
                            "active frames 7-9 12-13" lists them when there are gaps (multi-hits);
                recovery    frames after its last active frame until another action takes over.
                            Landing after an air move counts in its recovery: "N of them
                            landing" for the landing action (10), and "on the ground from frame
                            N" for the frame it touched down, whatever action it was in (Komachi's
                            j6A lands in its own sequence 1 on a whiff, and in action 10 on a
                            hit; see the poses' guardAvailable to tell them apart).
              Then its cancel options, which the character's code decides from these:
                cancellable          the frames whose frame flags allow a cancel ("never" if none);
                highJumpCancellable  the frames that allow a high jump cancel;
                graze, meleeInvincible, projectileInvincible, grabInvincible
                                     the frames each of these frame flags is set on;
                locks                each sequence it went through, with moveLock and actionLock,
                                     SokuLib's names for the sequence's cancel levels (which moves
                                     may cancel it is expected to follow from these: to be checked);
                met                  the first frame its own collisionType changed to something it
                                     met, and how (HIT, BLOCKED, ...; a bullet's meeting is on
                                     the object's lines, not here):
                                     some cancels need the move to have hit or been blocked.
              Then "objects 801 seq 0 x1, 801 seq 1 x8": each kind of object (action and sequence)
              the move's own objects showed while it ran, with how many started in it (no count:
              reached later). Its own are those made since it began, and their children; when it
              cancelled another move, those made on its first frame are the other move's, as a
              bullet move becomes cancellable as it fires (6C's bullets go with 6C, not the spell
              that cancelled it). Search the log for "object pose action 801 seq 1" for its data: a
              pose is written only the first time a battle shows it, perhaps under another move
              that uses the same object (6C's bullet is j6C's).
              Then the card it was played from with the card's cost ("card N (cost C)", ids as in
              data/cards.csv: a card that left the hand up to 2 frames before the move started, or
              during it if no other move took it), and the skill it is with its level when it is one
              ("skillIndex N at effectiveSkillLevel L"; which skill each index is, to be checked).
              A move that starts over in the same action (2A pressed again) is ended there, as
              "cancelled into" its own action, and the next use is a move of its own: the probe
              sees the animation go back to sequence 0, pose 0, frame 0. (A move whose first pose
              loops would be cut at each loop; none is known.)
              It ends "cancelled into action N" (a move from 5A on) or "then action N": back to
              neutral, hit, or a jump or dash cancel (actions below 300; a cancel if it came before
              the move's recovery ran out), after the frame given. To map a move's
              cancels, try each one (normal, bullet, skill, spell, jump, dash) on whiff, on block and
              on hit, and compare where each worked with the cancellable frames.
              A move whose hitbox is a bullet gives the frame its first object could hit instead.
              Frames where the player's animation stands still (hitstop, time stops) are not
              counted; how many is written apart, so whiff a move for clean numbers.
              The input itself is read a frame or more before the action starts; that delay is not
              in these counts.
  raw         Under a move line: each 4-byte word of the Player that changed during the move, as
              its offset into the Player, the name of the logged field that starts there or
              "unnamed" (Player.hpp names more by offset), its value at the start and at the end (hex,
              then as an int when small, else a float when it reads as one, else two shorts), how
              many frames it changed on, and the first. This is how to find a value SokuLib has not
              named (a spell's buff, a stance's timer). Left out, and only counted: the words that
              follow the drawing and the animation (everything before hp: sprite, position, speed,
              animation state; and the boxes placed in the world) and words that changed on most of
              the move's frames. Floats are shown from 0.01 up; smaller ones read as two shorts. A
              value that changes and comes back shows the same start and end, with how often it
              changed.
  card        "card N drawn", and "card N (cost C) left the hand in action A": the card used, or
              lost. N is the card's id, as in data/cards.csv. Turn off Practice's setting that keeps
              cards from being used up, or no card ever leaves the hand. Several cards leaving at
              once are a spell's cost being paid, or the hand reset with F2 or F3.
  skill levels  effectiveSkillLevel/skilledSkillLevel by skill index, all of them once a battle and
              then as they change ("[2] 0/-1>1/0").
  advantage   A move's advantage on hit, on right block, on wrong block (blocked the way the
              attack wanted, high or low, or the other way; air blocks count as right) or on crush
              (a block that broke an orb, action 143 or 145, instead of blockstun): how many
              frames sooner the attacker can act again than the defender (negative when later), with
              the game frame each became free. Advantage depends on which active frame lands: a
              hit on a later active frame leaves less recovery. So when it landed after the first
              active frame (its own hitbox's, or its bullet's), the line also gives what it would
              be on that first frame, which is what frame data lists (DB blocked on frame 27, 14
              after its first: -6 measured, -20 on the first active frame).
              Free is standing, crouching, walking, jumping or falling (actions 0 to 9). Counting
              starts when a hit or block lands (the defender goes into hitstun, 50 to 99, or
              blockstun, 150 to 166, or their hitstop starts); a later hit of the same move carries
              on, so a multi-hit is measured from its last hit. A bullet that lands after its move
              ended counts for that move, or for the move running then if another has started.
              It is "not measured" when the attacker goes into another move, a dash or a jump (a
              cancel), when the defender is knocked down or techs, or after 600 frames. Practice's
              dummy settings matter: let it stand and block (or not), with no reversal action, for
              clean numbers.
  state       The player's values that changed this frame, as "name before>after", with the action they
              changed in. The first line of a battle lists them all. To keep the log readable:
                - timers (spiritRegenDelay, invulnerability, untech, hitStop, ...) are written when
                  they are set or jump, and when they run out, not as they count down each frame;
                - gauges (currentSpirit, redHP) are written when they fall, when they start to
                  refill, and when the refill ends (it falls, or stays still for 10 frames), with
                  "(refilled +N to X in F frames, rising on R, Y a frame)". That is the regeneration
                  rate: steady outside Hail, Magic Potion and Patchouli's Photosynthesis, so measure
                  it once plainly and once with each, with the orb whole and broken. R below F means
                  it ticks every few frames; frames it was stopped (hitstop) are in F.
              Besides SokuLib's named values, comboModifiers is written bit by bit (liftAttack,
              smashAttack, borderResist, chainArt, chainSpell, counter, 0 or 1), and gpShort[0-5]
              and gpFloat[0-5] are general-purpose values each character's code uses as a move
              needs (flight, a bullet's charge, ...), named only by place: read them while studying
              a move, by when they change.
  <character> The fields only that character has, which SokuLib names in its class for it
              (lib/SokuLib/src/Player.hpp), on their own line as they change, like the state line:
              mostly the timers of a spell card's lasting effect (Reimu's fantasyHeavenTimer and
              fantasyHeavenStacks, Sakuya's worldTimer, Youmu's youmuCloneTimeLeft, Remilia's
              millVampireTimer, Tenshi's stateOfEnlightenmentTimeLeft, ...), and Alice's dollCount,
              Udonge's fields and elixirUsed, Suwako's curse and punish types and timers. Marisa,
              Patchouli, Yuyuko, Suika and Sanae have some too; the other eight characters none.
  hit         One line for each hit, block or crush that lands (the defender goes into stun or a
              crush, or their hitstop starts), with the attacker's action and the move it belongs
              to, then each of both players' values that changed on that frame: hp, redHP,
              currentSpirit,
              maxSpirit, handInfo.cardGauge, comboCount, comboDamage, comboLimit, realLimit,
              comboRate, untech, hitStop, comboModifiers.counter, forcedCounterHits. So the damage
              dealt, limit added, rate after, meter gained and spirit lost on block, for checking a
              changed move. If a value moves a frame after the hit, it is on the next state line
              instead. "(counter hit)" when a combo starts (comboCount 1) with the attacker's
              comboModifiers.counter set, which stays set for the whole combo and until a combo
              starts without one; it says whether the defender's pose had chOnHit. A hit counters
              when the defender's pose has chOnHit and the attack has canCounterHit (SokuLib's
              crashHit); in Dust Storm every attack with it does, and Meiling's forced counter hits
              make any attack counter, so those show as "off a chOnHit pose". A combo started on a
              chOnHit pose without a counter hit is marked "(no counter hit on a chOnHit pose)":
              an attack without canCounterHit, or an object's. Marks go only on hits that change
              the attacker's combo values, not on a defender moving between hitstun actions.
              Under it, "boxes then": the attacker's attack and hurt boxes and the defender's hurt
              boxes as the game keeps them that frame (boxData), with both positions: placed on the
              stage and mirrored for a character facing left (pose box 24..118 is -118..-24 from
              the position).
  weather     activeWeather, displayedWeather and displayedWeatherOrb as they change (numbers as in
              lib/SokuLib/src/Weather.hpp: 3 is Blue Sky, 4 Hail, ...). Not weatherCounter:
              Practice holds it at its top, so a crystal landing takes 5 off it (0.5 on screen) and
              Practice puts it straight back.
  pose        The first time a pose is shown in a battle, by the player or by one of its objects:
              its duration, the image it is drawn with, and its frame flags (stand, guarding, graze,
              invincibility, armour, ...). The rest of its sprite (rectangle, offset, blend) is in
              the effect probe's effects.log, written at the same time, which logs everything
              drawn; debug/effect_probe/extract_images.py writes the image out as a PNG.
              Then a "boxes:" line, each box as left,top,right,bottom from the object's position:
                collision   yellow: pushes characters out of each other so they do not overlap;
                hurt        green, or cyan when the pose's frame flags hold chOnHit (counter-hit):
                            an attack box touching one hits the character;
                attack      red, the hitboxes: touching a hurt box hits with the "attack:" values;
                extra       a count only, of boxes SokuLib has not named.
              Boxes are probably given facing right and mirrored when facing left; confirm in game.
              A pose that can hit has an "attack:" line too: damage, ratio (proration), chipdamage,
              spiritdamage, untech, power, limit, hit and block stun, card gain on hit and on block,
              hit speed, attackType, comboFlags, the pose values SokuLib has not named (extra1-3,
              unknownA0/A2/A4), attack box count and attack flags (grazable, grab,
              unblockable, guardCrush, ...). These come from the character's pattern data, so each
              is a value of one pose, which a later change could set.
  object      Each object (bullet, effect, summon) of the player: "new" with its starting values when
              it appears, its changes (hp, collisionLimit, collisionType, grazeCounter, ...) after,
              and what SokuLib has not named on it, to find where a bullet's density tier is kept
              (unknown360, unknown362, gpShort[0-5], gpFloat[0-2], unknown384 as four words, and
              customData[0-3], the floats the character's code made it with; the last ones may read
              past what it was given),
              "used up" when another bullet or grazing brings its collisionLimit to 0 and it stays
              there the next frame (each contact or graze lowers it for a frame): a same-tier
              bullet after its density number of contacts, grazing after its graze resistance in
              frames, a higher-tier bullet at once, with the kinds of object the other player had
              out (one of which did it). If contacts of the other kind came first, the line says
              so, as the count is then not the bullet's number. A used-up bullet can stay on screen
              a while (Reimu's Cautionary Border), still counting grazes, so these counts are read
              as it reaches 0. Then "gone" with how many frames it lasted, how it last met
              something, and its otherProjectileHit and grazeCounter then; for a bullet that went
              the frame it was used up, unseen, the gone line gives the numbers instead, as the
              counts plus one (5C: "density number 1", "graze resistance 10 frames", as the wiki).
              #N tells objects apart within a battle.

Reading it
  - Flags SokuLib has no name for show as bitN.
  - What the values mean, as checked in game against the wiki's frame data, is in docs/findings.md
    ("Findings from the property probe"): ratio is proration times 10, limit is per cent,
    spiritdamage is 200 to an orb, attackType is the strength (0 light, 1 medium, 2 heavy), and so
    on. Add to it as more are confirmed.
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
    and the "gone" line is where to read them: it gives the density number or graze resistance when
    a same-tier bullet or grazing erased the bullet (checked against 5C). Where the tier is kept is
    not known: not attackType (the strength), power, or the attack flags, compared over 17 kinds
    of clashing bullet. Look next at the extra and unknown values in the "attack:" lines. Some
    bullets never meet others at all (Yuyuko's C bullets): their collisionType stays clear of the
    bullet types.
  - A value that the log shows changing on the player but that no pose holds (a spell's
    spiritRegenDelay, for example) is set by the character's code, not its pattern data: changing it
    later needs a hook on that code, not a data edit. The action it changed in says where to look.
  - Pattern data is the character's, shared by both players in a mirror match. Changing it is an
    in-match effect: full mode only, the same on both machines before the first frame (CLAUDE.md,
    netplay rules).
