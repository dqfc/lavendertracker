"""Shows what is inside a .lavender file.   python3 read_lavender.py song.lavender"""
import json
import struct
import sys
import zlib


def read(path):
    data = open(path, "rb").read()
    if data[:8] != b"LAVENDER":
        raise ValueError("not a Lavender Tracker song")
    version, = struct.unpack_from("<I", data, 8)
    if version > 1:
        raise ValueError("made with a newer version of the format")
    # Bytes 12 to 15 hold the unpacked size. zlib does not need it.
    body = zlib.decompress(data[16:])
    blocks, at = [], 0
    while at < len(body):
        size, = struct.unpack_from("<I", body, at)
        blocks.append(body[at + 4 : at + 4 + size])
        at += 4 + size
    return json.loads(blocks[0]), blocks[1:]


if __name__ == "__main__":
    song, sounds = read(sys.argv[1])
    print(song["title"], "-", song["tempo"], "BPM,", len(song["channels"]), "channels")
    print("Order:", song["orders"])
    for number, pattern in enumerate(song["patterns"]):
        print(f"Pattern {number}: {pattern['rows']} rows, {len(pattern['cells'])} cells", pattern["name"])
    for number, instrument in enumerate(song["instruments"], 1):
        for sample in instrument["samples"]:
            size = len(sounds[sample["sound"]]) if sample["sound"] >= 0 else 0
            print(f"Instrument {number:02}: {instrument['name']}, {size} bytes of sound")
