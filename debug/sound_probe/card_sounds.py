"""Collects which sounds each card makes, from a sounds.log written by a Debug build (which has the
sound probe), into data/card_sounds.csv.

Usage, after playing with the probe on:
    python debug/sound_probe/card_sounds.py "path/to/sounds.log"
    python debug/sound_probe/card_sounds.py "path/to/sounds.log" --dry-run     (show what it found, change nothing)
    python debug/sound_probe/card_sounds.py "path/to/sounds.log" --window 900  (count 15 seconds after each use)
    python debug/sound_probe/card_sounds.py "path/to/sounds.log" --all         (list every sound played, change nothing)
    python debug/sound_probe/card_sounds.py "path/to/sounds.log" --replace system:11 --replace Reimu:200
        (those cards take this log's sounds, instead of only keeping what they had in common: for a
        card whose own sound depends on hitting, so a use that missed dropped it)

Run it after each session, before starting the game again (each launch starts a new sounds.log). It
merges into what is already there, then lists each character's cards that still have no sounds.
Only numbers are kept: the mod loads the sounds themselves from the game.

How a sound is put to a card:
- The probe numbers every battle frame, and logs each card or skill move as it starts. A card's
  sounds are the ones in the 10 seconds after its move starts (so a delayed sound, such as
  Stopwatch's, or a card that is slow to come out, counts), until the same player's next card move,
  so leave time between uses. Each is timed in frames from the
  start, and a sound played several times is listed each time.
- A skill card's move is 500 + 20 * skill + 5 * version (+0 to 3 for ground or air, B or C), where
  skill counts the character's skill cards in ID order and version is 0 to 2. A spell card's move is
  600 + (ID - 200), or 650 + (ID - 200) for its other effect (as Reimu's Fantasy Heaven activating, or
  some spells used another way). A card move within 3 seconds of the same card's last one belongs to
  that use, and so does an other effect within 15 seconds, the 10 seconds then counting from it. Both play the character's own sounds (data/se/<character>/NNN.wav), from the
  player or its objects (projectiles), and those are kept for them, with the shared sounds
  (data/se/NNN.wav) heard meanwhile, as some cards' only sounds are shared ones (hits, the spell card
  declaration). Shared sounds that are never a card's (spirit crystals landing, menus) are left out.
- A system card's move is 691 to 698, and plays shared sounds (data/se/NNN.wav), which do not say
  who played them. The card is the one at the front of the hand as the move starts. The plain move
  (691) always uses that card, even one that stays in the hand (A Penny Saved). The others (692 to
  698) only count if it left the hand, as the dummy's hangeki on block uses none.
- Move 690 declares a skill card without doing the skill (using the card while holding a direction),
  and plays only the card-use sound (054). It is not put to any card. To record a skill's sounds, use
  the card without a direction, or do the skill by hand. Mishaguji Scourge (Suwako) only ever comes
  out that way, so its row is the card-use sound alone.
- A card used more than once keeps only the sounds heard every time, at the same moment (within 5
  frames), and the same goes from one session to the next. Only uses of the same move are compared
  (a skill's ground and air moves make different sounds): the move used most. A sound played several times in the same
  frame (by several projectiles at once) counts once. Hits and blocks depend on what the other
  player does, so they drop out, while the card's own sounds stay. Use each card two or three times.
"""
import argparse, collections, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # the repo, from debug/sound_probe/
CARDS = os.path.join(ROOT, "data", "cards.csv")
TABLE = os.path.join(ROOT, "data", "card_sounds.csv")

CHARACTERS = ["Reimu", "Marisa", "Sakuya", "Alice", "Patchouli", "Youmu", "Remilia", "Yuyuko", "Yukari",
              "Suika", "Reisen", "Aya", "Komachi", "Iku", "Tenshi", "Sanae", "Cirno", "Meiling", "Utsuho", "Suwako"]

# Sounds up to this many frames after a card move starts count as the card's: 10 seconds, as some
# cards take a long time to come out. --window changes it. A later use cuts it short.
WINDOW = 600
# Another move of the same card this soon after its last one is the same use: 3 seconds.
SAME_USE = 180
# A spell's other effect (moves 650 and up, such as Fantasy Heaven activating) belongs to the use it
# follows if it comes this soon after: 15 seconds. The window then runs on from it.
LATER_EFFECT = 900
# Two plays of a sound are the same if they are this many frames apart or less. The same move can
# start a few frames later one time than another (seen: 4 frames on Iku's Dragon God's Wrath).
TOLERANCE = 5

# Only for a new table: an existing table keeps the comments at its top, which are tuned by hand.
HEADER = """# Which sounds each card makes in a match, for the offer screens and the gallery. Collected by
# playing each card in the game with the sound probe (debug/sound_probe/), then tuned by ear.
# Only numbers are kept: the mod loads the sounds themselves from the game.
# owner,id,sounds
#   sounds: each play, in order, as folder/number@frame. The folder is the character's
#   (data/se/<folder>/NNN.wav) or common (data/se/NNN.wav); the frame is how far after the card's
#   move started it plays. A sound played several times is listed each time. A card whose sounds
#   vary lists each outcome in full, separated by >: the gallery plays each in turn, and the offer
#   screens play the first.
#   common/54 is the card-use sound of skills and system cards, and common/23 the spell card
#   declaration: the defaults for a card with no row.
"""


def read_cards():
    """owner -> list of (id, type), in ID order."""
    cards = collections.defaultdict(list)
    for line in open(CARDS, encoding="ascii"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        owner, card_id, card_type, _ = line.split(",")
        cards[owner].append((int(card_id), card_type))
    return cards


def read_table():
    """(owner, id) -> list of (sound, frame), or the row's text as written for a card with several
    outcomes (separated by '>'), which is only ever edited by hand."""
    table = {}
    if not os.path.isfile(TABLE):
        return table
    for line in open(TABLE, encoding="ascii"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        owner, card_id, sounds = line.split(",")
        if ">" in sounds:
            table[(owner, int(card_id))] = sounds
            continue
        table[(owner, int(card_id))] = [(name, int(frame)) for name, frame in (sound.split("@") for sound in sounds.split())]
    return table


def table_header():
    """The comment lines at the top of the table as it is, or HEADER for a new one."""
    if not os.path.isfile(TABLE):
        return HEADER
    header = []
    for line in open(TABLE, encoding="ascii"):
        if not line.startswith("#"):
            break
        header.append(line)
    return "".join(header) or HEADER


def write_table(table):
    order = {owner: position for position, owner in enumerate(["system"] + CHARACTERS)}
    lines = [table_header()]
    for owner, card_id in sorted(table, key=lambda key: (order.get(key[0], 99), key[1])):
        if isinstance(table[(owner, card_id)], str):
            lines.append("%s,%d,%s\n" % (owner, card_id, table[(owner, card_id)]))
            continue
        # By frame only: the sort is stable, so sounds on the same frame keep their order in the table.
        plays = sorted(table[(owner, card_id)], key=lambda play: play[1])
        if plays:
            lines.append("%s,%d,%s\n" % (owner, card_id, " ".join("%s@%d" % play for play in plays)))
    with open(TABLE, "w", encoding="ascii", newline="\n") as file:
        file.writelines(lines)


def skill_card(owner_cards, action):
    """The skill card of a move from 500 to 599, or None."""
    skills = [card_id for card_id, card_type in owner_cards if card_type == "skill"]
    count = len(skills) // 3
    if count == 0:
        return None
    skill, version = (action - 500) // 20, ((action - 500) % 20) // 5
    if skill >= count or version > 2:
        return None
    return skills[version * count + skill]


def sound_name(path):
    """data/se/reimu/004.wav -> reimu/4, data/se/054.wav -> common/54."""
    match = re.match(r"data/se/(?:(\w+)/)?(\d+)\.wav$", path)
    if not match:
        return None
    return "%s/%d" % (match.group(1) or "common", int(match.group(2)))


def card_of(owner, owner_cards, action, before, now):
    """The card a move uses: (owner, id), or None."""
    if 500 <= action <= 599:
        card_id = skill_card(owner_cards, action)
    elif 600 <= action <= 649:
        card_id = 200 + action - 600
    elif 650 <= action <= 689:
        card_id = 200 + action - 650
    elif action == 691 and 0 <= before < 100:
        return ("system", before)
    elif 692 <= action <= 698 and 0 <= before < 100 and now != before:
        return ("system", before)
    else:
        return None
    if card_id is None or all(card_id != known for known, _ in owner_cards):
        return None
    return (owner, card_id)


def read_log(path, cards):
    """The uses of each card in the log: (owner, id) -> list of uses, each a list of (sound, frame)."""
    files = {}
    character = {"left": None, "right": None}
    starts = []           # each card move that starts a use, in order
    latest = {"left": None, "right": None}
    character_sounds = [] # (frame, side, sound)
    common_sounds = []    # (frame, sound)
    for line in open(path, encoding="ascii", errors="replace"):
        match = re.search(r"match (left|right): character (\d+)", line)
        if match:
            character[match.group(1)] = int(match.group(2))
            continue
        match = re.search(r"probe file: (\S+) is handle (-?\d+)", line)
        if match:
            files[int(match.group(2))] = match.group(1)
            continue
        match = re.search(r"probe card: at (\d+), (\w+) player starts action (\d+) from (-?\d+); "
                          r"the first card in hand was (-?\d+), now (-?\d+)", line)
        if match:
            frame, side = int(match.group(1)), match.group(2)
            action, previous, before, now = (int(match.group(group)) for group in (3, 4, 5, 6))
            if character[side] is None:
                continue
            owner = CHARACTERS[character[side]]
            card = card_of(owner, cards[owner], action, before, now)
            # Going on from another move of the same card (ground to air, say), or another move of a
            # card used moments ago, is the same use. A spell's later effect (Fantasy Heaven activating)
            # may come later still, and the use then runs on from it.
            last = latest[side]
            if card and last and last["card"] == card:
                gap = frame - last["frame"]
                same_card_move = 500 <= previous <= 689 and card_of(owner, cards[owner], previous, -1, -1) == card
                if same_card_move or gap < SAME_USE or (650 <= action <= 689 and gap < LATER_EFFECT):
                    last["end"] = max(last["end"], frame - 1 + WINDOW)
                    continue
            use = {"frame": frame, "side": side, "card": card, "action": action, "begin": frame - 1, "end": frame - 1 + WINDOW}
            starts.append(use)
            latest[side] = use
            continue
        match = re.search(r"probe se: at (\d+), (\w+) (?:player|object).*, se \d+, handle (-?\d+)", line)
        if match:
            sound = sound_name(files.get(int(match.group(3)), ""))
            if sound and not sound.startswith("common/"):
                character_sounds.append((int(match.group(1)), match.group(2), sound))
            continue
        match = re.search(r"probe play: at (\d+), handle (-?\d+)", line)
        if match:
            sound = sound_name(files.get(int(match.group(2)), ""))
            if sound and sound.startswith("common/"):
                common_sounds.append((int(match.group(1)), sound))

    uses = collections.defaultdict(list)
    for position, use in enumerate(starts):
        card, side = use["card"], use["side"]
        if not card:
            continue
        # The move starts on the frame before the probe sees it, so sounds of its first frame count.
        # A use lasts until the same player's next card move.
        begin, end = use["begin"], use["end"]
        for later in starts[position + 1:]:
            if later["side"] == side:
                end = min(end, later["begin"])
                break
        if card[0] == "system":
            plays = [(sound, at - begin) for at, sound in common_sounds
                     if begin <= at < end and int(sound.split("/")[1]) not in NEVER_A_CARD]
        else:
            plays = [(sound, at - begin) for at, sound_side, sound in character_sounds
                     if sound_side == side and begin <= at < end]
            plays += [(sound, at - begin) for at, sound in common_sounds
                      if begin <= at < end and int(sound.split("/")[1]) not in NEVER_A_CARD]
        # Several projectiles playing a sound in the same frame play it once.
        uses[card].append((use["action"], sorted(set(plays), key=lambda play: (play[1], play[0]))))
    return uses


def common_plays(first, second):
    """The plays in both: the same sound within TOLERANCE frames, each matched once."""
    left = list(second)
    kept = []
    for sound, frame in first:
        for position, (other_sound, other_frame) in enumerate(left):
            if other_sound == sound and abs(other_frame - frame) <= TOLERANCE:
                kept.append((sound, frame))
                del left[position]
                break
    return kept


# What the shared sounds are, as far as known, to label them in --all. From playing the game.
COMMON_SOUNDS = {
    1: "hit (light)",
    6: "hit (cut)",
    7: "hit (heavy, like a shotgun)",
    8: "hit (slash)",
    20: "block",
    22: "wall or ground bounce",
    23: "spell card declared",
    26: "spirit crystal landing (game mechanic)",
    27: "swing (light)",
    29: "swing",
    31: "dash",
    36: "card generated",
    53: "weather activated",
    39: "menu",
    40: "menu",
    41: "menu",
    54: "card used",
    61: "menu",
}

# Shared sounds that never belong to a card, left out of every card's: spirit crystals landing
# (a game mechanic) and menu sounds.
NEVER_A_CARD = {26, 39, 40, 41, 61}


def list_all(path):
    """Prints every sound played in each match of the log, and every card move, with no filtering."""
    files = {}
    last_card = None
    character_sound = {}  # (frame, handle) -> who played it, from the line just before its play
    for line in open(path, encoding="ascii", errors="replace"):
        match = re.search(r"probe file: (\S+) is handle (-?\d+)", line)
        if match:
            files[int(match.group(2))] = match.group(1)
            continue
        match = re.search(r"match (left|right): character (\d+)", line)
        if match:
            print("%s is %s" % (match.group(1), CHARACTERS[int(match.group(2))]))
            last_card = None
            continue
        match = re.search(r"probe card: at (\d+), (\w+) player starts action (\d+) from (-?\d+); "
                          r"the first card in hand was (-?\d+), now (-?\d+)", line)
        if match:
            last_card = int(match.group(1)) - 1
            print("%6d          %s player starts action %s (first card in hand %s, now %s)"
                  % (last_card + 1, match.group(2), match.group(3), match.group(5), match.group(6)))
            continue
        match = re.search(r"probe se: at (\d+), (\w+) (player|object)", line)
        if match:
            handle = re.search(r"handle (-?\d+)", line)
            if handle:
                character_sound[(int(match.group(1)), int(handle.group(1)))] = "%s %s" % (match.group(2), match.group(3))
            continue
        match = re.search(r"probe play: at (\d+), handle (-?\d+) from (\w+), left action (\d+) frame \d+, "
                          r"right action (\d+)", line)
        if match:
            frame, handle = int(match.group(1)), int(match.group(2))
            name = sound_name(files.get(handle, "")) or "handle %d" % handle
            who = character_sound.get((frame, handle), "from " + match.group(3))
            since = "@%-5d" % (frame - last_card) if last_card is not None else "      "
            label = ""
            if name.startswith("common/"):
                label = COMMON_SOUNDS.get(int(name.split("/")[1]), "")
            print("%6d %s  %-12s %-18s (left action %s, right action %s)%s"
                  % (frame, since, name, who, match.group(4), match.group(5), "  " + label if label else ""))


def main():
    global WINDOW
    if "--all" in sys.argv[1:]:
        arguments = [argument for argument in sys.argv[1:] if argument != "--all"]
        if len(arguments) != 1:
            sys.exit("--all takes only the log: python debug/sound_probe/card_sounds.py <sounds.log> --all")
        list_all(arguments[0])
        return
    parser = argparse.ArgumentParser(description="Collect card sounds from a sounds.log written by the sound probe.")
    parser.add_argument("log", help="the sounds.log")
    parser.add_argument("--dry-run", action="store_true", help="show what was found without changing the table")
    parser.add_argument("--replace", action="append", default=[], metavar="OWNER:ID",
                        help="this card takes the sounds in this log instead of keeping what it had in common, "
                             "for example system:11 or Reimu:200 (may be given more than once)")
    parser.add_argument("--window", type=int, default=WINDOW, metavar="FRAMES",
                        help="how long after a use its sounds count, in frames (default %d)" % WINDOW)
    options = parser.parse_args()
    WINDOW = options.window
    replace = set()
    for text in options.replace:
        owner, _, card_id = text.partition(":")
        if not card_id.isdigit():
            sys.exit("--replace takes OWNER:ID, such as system:11 or Reimu:200, not %r" % text)
        replace.add((owner, int(card_id)))

    cards = read_cards()
    table = read_table()
    uses = read_log(options.log, cards)
    order = {owner: position for position, owner in enumerate(["system"] + CHARACTERS)}

    for card in sorted(uses, key=lambda key: (order.get(key[0], 99), key[1])):
        # A skill's ground and air moves (or B and C) make different sounds, so only uses of one move
        # are compared: the one used most, or the first of them.
        moves = collections.Counter(action for action, _ in uses[card])
        move = min(moves, key=lambda action: (-moves[action], action))
        kept = [plays for action, plays in uses[card] if action == move]
        found = kept[0]
        for use in kept[1:]:
            found = common_plays(found, use)
        if len(moves) > 1:
            print("%-8s %3d: compared only the uses of move %d; also used as %s" % (
                card[0], card[1], move, ", ".join("%d (%d)" % (action, moves[action]) for action in sorted(moves) if action != move)))
        if isinstance(table.get(card), str) and card not in replace:
            print("%-8s %3d: has several outcomes, so it is left as it is (edit it by hand, or use --replace)"
                  % card)
            continue
        before = None if card in replace else table.get(card)
        after = common_plays(before, found) if before else found
        note = "   (replaced)" if card in replace and table.get(card) else ""
        if before and not after:
            note = "   NOTHING IN COMMON with the table, which is kept: check this card"
            after = before
        elif before and len(after) < len(set(before)):
            dropped = [play for play in before if play not in after]
            if dropped:
                note = "   (dropped from the table: %s)" % " ".join("%s@%d" % play for play in dropped)
        table[card] = after
        print("%-8s %3d, used %d time%s: %s%s" % (card[0], card[1], len(uses[card]), "" if len(uses[card]) == 1 else "s",
                                                " ".join("%s@%d" % play for play in sorted(after, key=lambda play: play[1]))
                                                or "(no sounds)", note))
    print("%d cards in this log." % len(uses))

    if not options.dry_run:
        write_table(table)
        print("Written to data/card_sounds.csv.")

    owners = sorted({card[0] for card in uses}, key=lambda owner: order.get(owner, 99))
    for owner in owners:
        missing = [card_id for card_id, _ in cards[owner] if not table.get((owner, card_id))]
        print("%s: %s" % (owner, "every card has sounds" if not missing else "no sounds yet for " + " ".join(map(str, missing))))


main()
