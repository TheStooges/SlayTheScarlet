"""Extracts images from a character's pattern list as PNG, read-only from the game's archives.
Usage: extract_images.py <game folder> <character> <out folder> <index> [<index> ...]"""
import importlib.util
import os
import struct
import sys
import zlib

here = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("la", os.path.join(here, "list_archive.py"))
la = importlib.util.module_from_spec(spec)
spec.loader.exec_module(la)

folder, character, out, indices = sys.argv[1], sys.argv[2], sys.argv[3], [int(x) for x in sys.argv[4:]]
os.makedirs(out, exist_ok=True)

# Later archives override earlier ones.
files = {}
for archive in ("th105a.dat", "th105b.dat", "th123a.dat", "th123b.dat", "th123c.dat"):
    try:
        listed = list(la.entries(folder + "/" + archive))
    except Exception as error:
        print(archive, "not read:", error)
        continue
    for name, offset, length in listed:
        files[name.lower()] = (archive, offset, length)


def get(name):
    archive, offset, length = files[name.lower()]
    return la.read(folder + "/" + archive, offset, length)


pat = get("data/character/%s/%s.pat" % (character, character))
count = struct.unpack_from("<H", pat, 1)[0]
names = [pat[3 + wau * 128: 3 + (wau + 1) * 128].split(b"\0")[0].decode("ascii") for wau in range(count)]


def write_png(path, width, height, rgba):
    rows = b"".join(b"\0" + rgba[y * width * 4:(y + 1) * width * 4] for y in range(height))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    with open(path, "wb") as handle:
        handle.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


for index in indices:
    name = names[index - 85]   # the log's image numbers are the pattern list's plus 85
    path = "data/character/%s/%s" % (character, name.rsplit(".", 1)[0] + ".cv2")
    if path.lower() not in files:
        print(index, name, "not found")
        continue
    data = get(path)
    bits, width, height, row, palette = struct.unpack_from("<BIIII", data, 0)
    pixels = data[17:]
    rgba = bytearray()
    for y in range(height):
        for x in range(width):
            if bits in (24, 32):
                b, g, r, a = pixels[(y * row + x) * 4:(y * row + x) * 4 + 4]
                rgba += bytes((r, g, b, a if bits == 32 else 255))
            else:
                rgba += bytes((255, 0, 255, 255))
    write_png(os.path.join(out, "%s_%03d.png" % (character, index)), width, height, bytes(rgba))
    print(index, name, bits, width, height)
