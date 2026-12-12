"""Lists the game's archives read-only (format in docs/findings.md) and prints names matching a filter."""
import struct
import sys


class MT:
    def __init__(self, seed):
        self.mt = [0] * 624
        self.index = 624
        self.mt[0] = seed & 0xFFFFFFFF
        for wau in range(1, 624):
            self.mt[wau] = (1812433253 * (self.mt[wau - 1] ^ (self.mt[wau - 1] >> 30)) + wau) & 0xFFFFFFFF

    def next(self):
        if self.index >= 624:
            for wau in range(624):
                y = (self.mt[wau] & 0x80000000) | (self.mt[(wau + 1) % 624] & 0x7FFFFFFF)
                self.mt[wau] = self.mt[(wau + 397) % 624] ^ (y >> 1) ^ (0x9908B0DF if y & 1 else 0)
            self.index = 0
        y = self.mt[self.index]
        self.index += 1
        y ^= y >> 11
        y ^= (y << 7) & 0x9D2C5680
        y ^= (y << 15) & 0xEFC60000
        y ^= y >> 18
        return y & 0xFFFFFFFF


def entries(path):
    with open(path, "rb") as handle:
        count, size = struct.unpack("<HI", handle.read(6))
        data = bytearray(handle.read(size))
    mt = MT(size + 6)
    for wau in range(size):
        data[wau] ^= mt.next() & 0xFF
    key, step = 0xC5, 0x83
    for wau in range(size):
        data[wau] ^= key
        key = (key + step) & 0xFF
        step = (step + 0x53) & 0xFF
    pos = 0
    for _ in range(count):
        offset, length, name_length = struct.unpack_from("<IIB", data, pos)
        pos += 9
        name = bytes(data[pos:pos + name_length]).decode("shift_jis", "replace")
        pos += name_length
        yield name, offset, length


def read(path, offset, length):
    with open(path, "rb") as handle:
        handle.seek(offset)
        data = bytearray(handle.read(length))
    key = ((offset >> 1) | 0x23) & 0xFF
    for wau in range(length):
        data[wau] ^= key
    return bytes(data)


if __name__ == "__main__":
    folder, pattern = sys.argv[1], sys.argv[2].lower()
    for archive in ("th123a.dat", "th123b.dat", "th123c.dat"):
        for name, offset, length in entries(folder + "/" + archive):
            if pattern in name.lower():
                print(archive, name, length)
