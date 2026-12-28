"""Checks data/card_sounds.csv against the rules settled while fine-tuning it."""
import collections

FOLDERS = ["reimu", "marisa", "sakuya", "alice", "patchouli", "youmu", "remilia", "yuyuko", "yukari", "suika",
           "udonge", "aya", "komachi", "iku", "tenshi", "sanae", "chirno", "meirin", "utsuho", "suwako"]
NAMES = ["Reimu", "Marisa", "Sakuya", "Alice", "Patchouli", "Youmu", "Remilia", "Yuyuko", "Yukari", "Suika",
         "Reisen", "Aya", "Komachi", "Iku", "Tenshi", "Sanae", "Cirno", "Meiling", "Utsuho", "Suwako"]
HITS = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 20, 22}

types = {}
for line in open("data/cards.csv"):
    if line.strip() and not line.startswith("owner,"):
        owner, card_id, card_type, _ = line.strip().split(",")
        types[(owner, int(card_id))] = card_type

problems = collections.defaultdict(list)
for line in open("data/card_sounds.csv"):
    line = line.strip()
    if not line or line.startswith("owner,"):
        continue
    owner, card_id, sounds = line.split(",")
    key = "%s %s" % (owner, card_id)
    kind = types[(owner, int(card_id))]
    own = FOLDERS[NAMES.index(owner)] if owner in NAMES else None
    for outcome in sounds.split(">"):
        plays = outcome.split()
        seen = set()
        last = 0
        for play in plays:
            name, frame = play.split("@")
            folder, number = name.split("/")
            number, frame = int(number), int(frame)
            last = max(last, frame)
            if play in seen:
                problems["the same sound twice on one frame"].append(key + " " + play)
            seen.add(play)
            if number == 255:
                problems["a 255 sound"].append(key + " " + play)
            if folder not in ("common", own):
                problems["another character's sound"].append(key + " " + play)
            if kind == "spell" and name == "common/23":
                problems["the declaration in a spell"].append(key)
            if kind == "skill" and name == "common/54" and len(plays) > 1:
                problems["the card-use sound in a skill with other sounds"].append(key)
            if folder == "common" and number in (26, 39, 40, 41, 61):
                problems["a crystal or menu sound"].append(key + " " + play)
            if kind != "system" and folder == "common" and number in HITS:
                problems["shared hit, block, or bounce sounds (check these were asked for)"].append(key + " " + name)
            if folder == "common" and number == 53:
                problems["the weather sound"].append(key)
        if last >= 360:
            problems["longer than 6 seconds"].append("%s (to %d frames, %.1f s)" % (key, last, last / 60))
        if kind != "system" and 160 <= last <= 180 and len(plays) > 1:
            problems["last sound near the old 3-second cut-off (may be cut short)"].append("%s (last at %d)" % (key, last))

for title, items in problems.items():
    counted = collections.Counter(items)
    print("%s: %d" % (title, len(counted)))
    for item, count in counted.items():
        print("    %s%s" % (item, " (x%d)" % count if count > 1 else ""))
