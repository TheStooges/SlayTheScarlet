"""Each card move in a sounds.log, with the character sounds of the side that made it, until that
side's next card move: one line per use, sounds once per frame, as folder/number@frame.
Usage: python uses.py <sounds.log> [--common] [--last]   (--common keeps shared sounds too, except
crystals and menus; --last prints only each move's last use)"""
import re, sys

sys.path.insert(0, "tools")
path = sys.argv[1]
keep_common = "--common" in sys.argv
only_last = "--last" in sys.argv
NEVER = {26, 39, 40, 41, 61}

files = {}
uses = []          # [side, action, start, sounds]
current = {}
for line in open(path, encoding="ascii", errors="replace"):
    match = re.search(r"probe file: (\S+) is handle (-?\d+)", line)
    if match:
        files[int(match.group(2))] = match.group(1)
        continue
    match = re.search(r"probe card: at (\d+), (\w+) player starts action (\d+)", line)
    if match:
        use = [match.group(2), int(match.group(3)), int(match.group(1)) - 1, []]
        uses.append(use)
        current[match.group(2)] = use
        continue
    match = re.search(r"probe se: at (\d+), (\w+) (?:player|object).*, handle (-?\d+)", line)
    if match:
        side = match.group(2)
        name = re.match(r"data/se/(\w+)/(\d+)\.wav$", files.get(int(match.group(3)), ""))
        if name and side in current:
            use = current[side]
            play = "%s/%d@%d" % (name.group(1), int(name.group(2)), int(match.group(1)) - use[2])
            if play not in use[3]:
                use[3].append(play)
        continue
    match = re.search(r"probe play: at (\d+), handle (-?\d+)", line)
    if match and keep_common:
        name = re.match(r"data/se/(\d+)\.wav$", files.get(int(match.group(2)), ""))
        if name and int(name.group(1)) not in NEVER:
            for use in current.values():
                play = "common/%d@%d" % (int(name.group(1)), int(match.group(1)) - use[2])
                if play not in use[3]:
                    use[3].append(play)

last = {}
for use in uses:
    last[(use[0], use[1])] = use
for use in uses:
    if only_last and last[(use[0], use[1])] is not use:
        continue
    plays = sorted(use[3], key=lambda play: int(play.split("@")[1]))
    print("%s %d at %d: %s" % (use[0], use[1], use[2], " ".join(plays)))
