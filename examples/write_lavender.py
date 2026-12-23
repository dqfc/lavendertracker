"""Writes a small song: a scale, played by a square wave.   python3 write_lavender.py scale.lavender"""
import json
import struct
import sys
import zlib


def block(data):
    return struct.pack("<I", len(data)) + data


# One turn of a square wave. At 44100 Hz, 168 samples give a C (262.5 Hz).
wave = struct.pack("<168h", *([9000] * 84 + [-9000] * 84))

scale = [61, 63, 65, 66, 68, 70, 72, 73]  # C-5 D-5 E-5 F-5 G-5 A-5 B-5 C-6
cells = [[row * 4, 0, note, 1, 0, 0, 0, 0] for row, note in enumerate(scale)]
cells.append([32, 0, 255, 0, 0, 0, 0, 0])  # note off
song = {
    "title": "Scale",
    "tempo": 120,
    "channels": [{"name": "Square"}],
    "orders": [0],
    "patterns": [{"name": "Up", "rows": 48, "cells": cells}],
    "instruments": [{
        "name": "Square wave",
        "samples": [{
            "name": "One turn", "sound": 0, "channels": 1, "c5speed": 44100,
            "loop": {"mode": 1, "start": 0, "end": 168},
        }],
        "fadeOut": 64,
    }],
}

body = block(json.dumps(song).encode("utf-8")) + block(wave)
with open(sys.argv[1], "wb") as f:
    f.write(b"LAVENDER" + struct.pack("<I", 1))
    f.write(struct.pack(">I", len(body)) + zlib.compress(body))
