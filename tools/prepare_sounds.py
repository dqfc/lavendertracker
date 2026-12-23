#!/usr/bin/env python3
"""Makes the recorded sounds of the sound library (resources/sounds).

You only need this to add or change recordings; the results are part of the
project. It fetches the originals, which are all in the public domain (CC0), and
turns each into a small WAV file: one channel, trimmed, in tune, equally loud,
and with a loop if the instrument can hold a note.

    python3 tools/prepare_sounds.py [folder for the originals]

Needs Python 3.8, numpy and ffmpeg. The originals take about 200 MB.
"""
import concurrent.futures
import os
import re
import struct
import subprocess
import sys
import urllib.parse
import urllib.request

os.environ["OPENBLAS_NUM_THREADS"] = "1"     # the work is spread over processes instead
import numpy as np  # noqa: E402

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, "resources", "sounds")

# The three collections, each at a fixed version.
LIBRARIES = {
    "VCSL": ("Versilian Community Sample Library", "Versilian Studios LLC",
             "sgossner/VCSL", "c1ea7bcc3c7309650ab0da9d15c9cd1fbc4a4c7e"),
    "VSCO": ("VSCO 2 Community Edition", "Versilian Studios LLC; recorded by Sam Gossner and Simon Dalzell, cut by Elan Hickler",
             "sgossner/VSCO-2-CE", "440300901dfe9275fd84e0b7763af1f8443ae62e"),
    "VIRT": ("Virtuosity Drums", "played by Austin McMahon at Virtuosity Musical Instruments, Boston",
             "sfzinstruments/virtuosity_drums", "9f04cf9a734527edfbb0a4eee1f674e45bbf71bc"),
}

RATE_DRUMS = 44100

# Instruments that play notes: folder, library, path with {} for the note, the
# notes to take, the rate (lower for low instruments, to save space), how many
# seconds to keep, and how long the blend at the loop is (0 = no loop, the note
# dies away). A note may be followed by = and its real number, 60 being middle C.
TUNED = [
    ("piano", "VCSL", "Chordophones/Zithers/Grand Piano, Steinway B/NoSus/JHPiano_NoSus_Close_{}_vl3_rr1.wav", "C1 C2 C3 C4 C5 C6", 32000, 3.6, 0),
    ("harpsichord", "VCSL", "Chordophones/Zithers/Harpsichord, English/Sustains/Normal/ZuckermannKitHarpsi_Normal_Sus_{}_rr1.wav", "C1 C2 C3 C4 C5", 32000, 2.4, 0),
    ("vibraphone", "VCSL", "Idiophones/Struck Idiophones/Vibraphone/Soft Mallets/Vibes_soft_{}_v2_rr1_Main.wav", "F2 D4 E5", 32000, 3.2, 0),
    ("glockenspiel", "VCSL", "Idiophones/Struck Idiophones/Glockenspiel/glock_medium_{}_01.wav", "G4 G5 G6", 32000, 2.2, 0),
    ("kalimba", "VCSL", "Idiophones/Plucked Idiophones/Kalimba, Kenya/Mbira6_Normal_MainSpirit_{}_vl3_rr2.wav", "B2_k8 F#3_k5 C#4_k2 A4_k1", 32000, 1.7, 0),
    ("harp", "VCSL", "Chordophones/Composite Chordophones/Concert Harp/KSHarp_{}.wav", "D2_mf1 C3_mf3 B3_mf1 A4_mf1", 32000, 2.8, 0),
    ("strumstick", "VCSL", "Chordophones/Composite Chordophones/Strumstick/Finger/Strumstick_Finger_{}_vl2_rr1.wav", "Str1_Main_D2 Str2_Main_A2 Str3_Main_E3 Str3_Main_B3", 32000, 2.2, 0),
    ("saxophone", "VCSL", "Aerophones/Reed Aerophones/Tenor Saxophone/Non-Vibrato/BrettTenor_NV_Main_{}_vl2_rr1.wav", "C2 F#2 C3 F#3 C4", 32000, 2.2, 0.12),
    ("pipeorgan", "VCSL", "Aerophones/Edge-blown Aerophones/Pipe Organ/Loud/Rode_Man3Open_{}.wav", "C2 C3 C4 C5", 32000, 2.4, 0.4),
    ("doublebass", "VSCO", "Strings/Solo Contrabass/Pizz/BKCtbss_Pizz_{}_rr1.wav", "E0_v3 A#0_v3 E1_v3 A1_v1 E2_v1", 24000, 1.8, 0),
    ("violins", "VSCO", "Strings/Violin Section/susVib/VlnEns_susVib_{}_v2.wav", "G2 D3 A3 E4", 32000, 2.8, 0.4),
    ("cellos", "VSCO", "Strings/Cello Section/susvib/susvib_{}_v3_1.wav", "C1 G1 D2 A2 E3", 24000, 2.8, 0.4),
    ("trumpet", "VSCO", "Brass/Trumpet/sus/Sum_SHTrumpet_sus_{}_v3_rr1.wav", "A2 D#3 A#3 F4", 32000, 2.2, 0.12),
    ("horn", "VSCO", "Brass/F Horn/sus/MOHorn_sus_{}_1.wav", "A#1_v2 F2_v2 C3_v2 F4_v1", 24000, 2.4, 0.12),
    ("flute", "VSCO", "Woodwinds/Flute/susvib/LDFlute_susvib_{}_v1_1.wav", "C3 A3 E4 C5", 32000, 2.2, 0.12),
    ("clarinet", "VSCO", "Woodwinds/Clarinet/susLong/DCClar_susLong_{}_v2_rr1_sum.wav", "D2 A#2 A#3 D4", 32000, 2.2, 0.12),
    ("timpani", "VCSL", "Membranophones/Struck Membranophones/Timpani 1/Hit/Timpani{}_Hit_v3_rr1_Sum.wav", "2=47 4=52", 24000, 2.4, 0),
]

# Drums and percussion: name, library, seconds to keep, then the microphones to
# mix, as (level, path).
STRUCK = "Idiophones/Struck Idiophones/"
SKIN = "Membranophones/Struck Membranophones/"
DRUMS = [
    ("kick", "VIRT", 0.55, [(1.0, "Samples/kickmic/kick/kickmic_kick_snoff_vl4_rr1.flac"), (0.5, "Samples/oh/kick/oh_kick_snoff_vl4_rr1.flac")]),
    ("snare", "VIRT", 0.6, [(1.0, "Samples/snaremic/snare/snaremic_snare_center_vl30.flac"), (0.9, "Samples/oh/snare/oh_snare_center_vl30.flac")]),
    ("rimshot", "VIRT", 0.6, [(1.0, "Samples/snaremic/snare/snaremic_snare_rimshot_vl10.flac"), (0.9, "Samples/oh/snare/oh_snare_rimshot_vl10.flac")]),
    ("sidestick", "VIRT", 0.35, [(1.0, "Samples/snaremic/snare/snaremic_snare_crossstick_vl12.flac"), (0.9, "Samples/oh/snare/oh_snare_crossstick_vl12.flac")]),
    ("hightom", "VIRT", 1.0, [(1.0, "Samples/mid/htom/mid_htom_center_vl13.flac"), (0.7, "Samples/oh/htom/oh_htom_center_vl13.flac")]),
    ("lowtom", "VIRT", 1.2, [(1.0, "Samples/mid/ltom/mid_ltom_center_vl13.flac"), (0.7, "Samples/oh/ltom/oh_ltom_center_vl13.flac")]),
    ("closedhat", "VIRT", 0.3, [(1.0, "Samples/oh/hh/oh_hh_closed_vl3_rr1.flac")]),
    ("openhat", "VIRT", 1.6, [(1.0, "Samples/oh/hh/oh_hh_open_vl3_rr1.flac")]),
    ("ride", "VIRT", 2.6, [(1.0, "Samples/oh/ride/oh_ride_ride_vl2_rr1.flac")]),
    ("ridebell", "VIRT", 2.2, [(1.0, "Samples/oh/ride/oh_ride_bell_vl2_rr1.flac")]),
    ("crash", "VIRT", 2.8, [(1.0, "Samples/oh/crash/oh_crash_crash_vl3_rr1.flac")]),
    ("claps", "VCSL", 0.45, [(1.0, STRUCK + "Claps/Clap_rr2.wav")]),
    ("tambourine", "VCSL", 0.6, [(1.0, STRUCK + "Tambourine 1/Tamb1_Hit_v2_rr1_Mid.wav")]),
    ("shaker", "VCSL", 0.3, [(1.0, STRUCK + "Shaker, Small/Mid_ShakerDouble_Down_rr1.wav")]),
    ("cowbell", "VCSL", 0.6, [(1.0, STRUCK + "Cowbells/Cowbell1_Normal_v3_rr1_Mid.wav")]),
    ("claves", "VCSL", 0.4, [(1.0, STRUCK + "Claves/Claves1_Hit_v3_rr1_Mid.wav")]),
    ("woodblock", "VCSL", 0.4, [(1.0, STRUCK + "Woodblock/wood_click_ff.wav")]),
    ("guiro", "VCSL", 0.8, [(1.0, STRUCK + "Guiro/Guiro_Med_rr1_Mid.wav")]),
    ("triangle", "VCSL", 2.5, [(1.0, STRUCK + "Triangles/Legacy/2/triangle2_hit_mp.wav")]),
    ("gong", "VCSL", 4.0, [(1.0, STRUCK + "Gong 1/gong_mf.wav")]),
    ("lowbongo", "VCSL", 0.5, [(1.0, SKIN + "Bongos/BongoL_Hit1_v3_rr1_Mid.wav")]),
    ("highbongo", "VCSL", 0.5, [(1.0, SKIN + "Bongos/BongoH_Hit1_v3_rr1_Mid.wav")]),
    ("lowconga", "VCSL", 0.7, [(1.0, SKIN + "Conga/Conga_HitN_v3_rr1_Sum.wav")]),
    ("highconga", "VCSL", 0.7, [(1.0, SKIN + "Conga/Quinto_HitN_v3_rr1_Sum.wav")]),
]

FAMILIES = {
    "sounds_keys": ["piano", "harpsichord", "vibraphone", "glockenspiel", "kalimba"],
    "sounds_strings": ["harp", "strumstick", "doublebass", "violins", "cellos"],
    "sounds_wind": ["trumpet", "horn", "saxophone", "flute", "clarinet", "pipeorgan"],
    "sounds_percussion": ["percussion", "timpani"],
}

# The first click of these is far louder than what follows. Pressing it down lets
# the rest be heard; higher presses harder.
PRESS = {"closedhat": 2.5, "openhat": 2.5, "ride": 4.0, "ridebell": 2.0, "kalimba": 2.0}

NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


# ---------------------------------------------------------------- reading ---

def fetch(folder, library, path):
    """Downloads one original, unless it is there already."""
    repo, version = LIBRARIES[library][2:]
    dest = os.path.join(folder, repo.split("/")[1], path.replace("/", "__"))
    if not os.path.exists(dest):
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        url = f"https://raw.githubusercontent.com/{repo}/{version}/{urllib.parse.quote(path)}"
        try:
            with urllib.request.urlopen(url, timeout=60) as answer:
                data = answer.read()
        except OSError as problem:
            sys.exit(f"Could not download {path} ({library}): {problem}")
        with open(dest + ".part", "wb") as f:
            f.write(data)
        os.replace(dest + ".part", dest)
    return dest


def ffmpeg(arguments, data=None):
    run = subprocess.run(["ffmpeg", "-v", "error", *arguments, "-f", "f32le", "-"], input=data,
                         stdin=subprocess.DEVNULL if data is None else None, stdout=subprocess.PIPE, check=True)
    return np.frombuffer(run.stdout, "<f4").astype(float)


def read(path):
    """The sound as one channel, and its rate."""
    info = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=sample_rate,channels",
                           "-of", "csv=p=0", path], stdout=subprocess.PIPE, stdin=subprocess.DEVNULL, check=True).stdout.decode()
    rate, channels = (int(v) for v in info.strip().split(",")[:2])
    x = ffmpeg(["-i", path]).reshape(-1, channels)
    middle = x.mean(axis=1)
    # Two microphones can cancel each other out; then one alone sounds better.
    louder = x[:, np.argmax((x ** 2).sum(axis=0))]
    return (middle if (middle ** 2).sum() > 0.4 * (louder ** 2).sum() else louder), rate


def convert(x, rate, new_rate, cents=0.0):
    """Changes the rate, and the pitch by that many cents."""
    # Pretend that the sound was recorded at a much higher rate, to hit the pitch exactly.
    ratio = 2 ** (cents / 1200)
    return ffmpeg(["-f", "f32le", "-ar", str(rate * 16), "-ac", "1", "-i", "-", "-af",
                   f"asetrate={round(rate * 16 * ratio)},aresample={new_rate * 16}:filter_size=64:cutoff=0.95,asetrate={new_rate}"],
                  x.astype("<f4").tobytes())


# --------------------------------------------------------------- measuring ---

def average(x, n):
    """The average of every n neighbours."""
    total = np.concatenate([[0.0], np.cumsum(x)])
    return (total[n:] - total[:-n]) / n


def loudness(x, rate):
    """The level of the loudest 200 ms."""
    return float(np.sqrt(average(x ** 2, min(len(x), int(rate * 0.2))).max()))


def pitch(x, rate, low=25.0, high=4500.0):
    """The number of the note (60 = middle C, with a fraction)."""
    start = int(rate * 0.15)
    part = x[start:start + int(rate * 0.8)]
    part = part - part.mean()
    n = 1 << (len(part) * 2 - 1).bit_length()
    same = np.fft.irfft(np.abs(np.fft.rfft(part * np.hanning(len(part)), n)) ** 2)[:len(part) // 2]
    weight = np.fft.irfft(np.abs(np.fft.rfft(np.hanning(len(part)), n)) ** 2)[:len(part) // 2]
    same = same / np.maximum(weight, weight[0] * 1e-3)
    same = same / same[0]
    a, b = int(rate / high), min(int(rate / low), len(same) - 2)
    peaks = [i for i in range(max(a, 1), b) if same[i] >= same[i - 1] and same[i] > same[i + 1]]
    top = max(same[i] for i in peaks)
    lag = float(next(i for i in peaks if same[i] > 0.9 * top))
    # Measuring over many cycles makes the result precise.
    cycles = 1
    while True:
        i = int(round(lag * cycles))
        if i + 3 >= b or cycles > 12:
            break
        reach = max(1, int(lag / 12))
        if i - reach < 1:
            break
        j = i - reach + int(np.argmax(same[i - reach:i + reach + 1]))
        if same[j] < 0.6 * top or not 0 < j < len(same) - 1:
            break
        y0, y1, y2 = same[j - 1:j + 2]
        bend = y0 - 2 * y1 + y2
        lag = (j + (0.5 * (y0 - y2) / bend if bend else 0)) / cycles
        cycles += 1
    return 69 + 12 * np.log2(rate / lag / 440)


def tone_near(x, rate, note):
    """The strongest tone within half a semitone of a note, for sounds full of other tones."""
    part = x[int(rate * 0.1):int(rate * 1.6)]
    n = 1 << 20
    level = np.abs(np.fft.rfft(part * np.hanning(len(part)), n))
    a, b = (int(440 * 2 ** ((note + d - 69) / 12) * n / rate) for d in (-0.5, 0.5))
    return 69 + 12 * np.log2((a + int(np.argmax(level[a:b]))) * rate / n / 440)


# ----------------------------------------------------------------- shaping ---

def trim(x, rate, seconds, fade):
    """Removes the silence at the start and lets the end fade away."""
    level = np.abs(x)
    first = int(np.argmax(level > level.max() * 0.06))
    lead = int(rate * 0.002)
    x = x[max(0, first - lead):][:int(rate * seconds)].copy()
    x[:lead] *= np.linspace(0, 1, lead)
    n = int(len(x) * fade)
    if n:
        x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    return x


def level_out(x, rate, start):
    """Evens out slow changes in loudness from there on, so that a loop does not pulse."""
    n = int(rate * 0.4)
    padded = np.pad(x ** 2, (n // 2, n - n // 2 - 1), "reflect")
    level = np.sqrt(np.maximum(average(padded, n), 0)) + 1e-9
    gain = np.clip(level[start] / level, 0.5, 2.0)
    blend = np.clip((np.arange(len(x)) - start * 0.5) / (start * 0.5), 0, 1)
    return x * gain ** blend


def add_loop(x, rate, blend):
    """Finds two places that look alike and blends them. Returns the sound and the loop."""
    fade = int(rate * blend)
    first = 0.45 + blend                           # leave the start of the note alone
    x = level_out(x, rate, int(rate * first))
    best = (-2.0, 0, 0)
    ends = np.arange(int(len(x) * 0.80), len(x) - 1)
    total = np.concatenate([[0], np.cumsum(x ** 2)])
    n = 1 << (len(x) + fade).bit_length()
    spectrum = np.fft.rfft(x, n)
    for start in range(int(rate * first), int(rate * (first + 0.4)), int(rate * 0.004)):
        piece = x[start - fade:start]
        match = np.fft.irfft(spectrum * np.conj(np.fft.rfft(piece, n)), n)
        score = match[ends - fade] / np.sqrt((total[ends] - total[ends - fade]) * (piece ** 2).sum() + 1e-12)
        i = int(np.argmax(score))
        if score[i] > best[0]:
            best = (float(score[i]), start, int(ends[i]))
    score, start, end = best
    t = np.linspace(0, 1, fade)
    # Keeps the loudness steady, however alike the two pieces are.
    norm = np.sqrt((1 - t) ** 2 + t ** 2 + 2 * max(score, 0) * t * (1 - t))
    x = x.copy()
    x[end - fade:end] = (x[end - fade:end] * (1 - t) + x[start - fade:start] * t) / norm
    return x[:end], (start, end), score


def press(x, name):
    """Limits short peaks softly, and makes the peak 1."""
    x = x / np.abs(x).max()
    return np.tanh(PRESS[name] * x) / np.tanh(PRESS[name]) if name in PRESS else x


def write(path, x, rate, root=60, loop=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = np.round(np.clip(x, -1, 1) * 32767).astype("<i2").tobytes()
    chunks = b"fmt " + struct.pack("<IHHIIHH", 16, 1, 1, rate, rate * 2, 2, 16) + b"data" + struct.pack("<I", len(data)) + data
    loops = struct.pack("<6I", 0, 0, loop[0], loop[1] - 1, 0, 0) if loop else b""
    chunks += b"smpl" + struct.pack("<I9I", 36 + len(loops), 0, 0, 1000000000 // rate, root, 0, 0, 0, 1 if loop else 0, 0) + loops
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


# -------------------------------------------------------------- the sounds ---

def make_tuned(job, folder):
    name, library, pattern, notes, new_rate, seconds, blend = job
    report, parts, given = [], [], []
    for note in notes.split():
        note, _, number = note.partition("=")
        x, rate = read(fetch(folder, library, pattern.format(note)))
        x = trim(x, rate, seconds, 0 if blend else 0.45)
        parts.append([note, x, rate, pitch(x, rate)])
        given.append(int(number or 0))
    # File names count octaves in different ways, but the same way within one instrument.
    if all(given):
        roots = given
    else:
        named = [re.search(r"([A-G]#?)(\d)", p[0]) for p in parts]
        written = [NAMES.index(m[1]) + 12 * int(m[2]) for m in named]
        shift = 12 * round(float(np.median([p[3] - w for p, w in zip(parts, written)])) / 12)
        roots = [w + shift for w in written]
    loudest = []
    for i, (note, x, rate, measured) in enumerate(parts):
        cents = (roots[i] - measured) * 100
        cents -= 1200 * round(cents / 1200)              # it may have heard an overtone
        if abs(cents) > 40 or given[i]:
            cents = (roots[i] - tone_near(x, rate, roots[i])) * 100
        y, loop, score = convert(x, rate, new_rate, cents), None, None
        if blend:
            y, loop, score = add_loop(y, new_rate, blend)
        y = press(y, name)
        parts[i] = (y / loudness(y, new_rate), loop)
        loudest.append(np.abs(parts[i][0]).max())
        report.append(f"{name:13} {note:14} -> {NAMES[roots[i] % 12]}{roots[i] // 12 - 1:<2} measured {measured:6.2f}, corrected by {cents:+5.1f} cents"
                      + (f", loop {loop[0] / new_rate:.2f}-{loop[1] / new_rate:.2f} s, likeness {score:.3f}" if loop else ""))
    for root, (y, loop) in zip(roots, parts):
        file = f"{NAMES[root % 12].replace('#', 's')}{root // 12 - 1}.wav"
        write(os.path.join(OUT, name, file), y / max(loudest) * 0.95, new_rate, root, loop)
    return report


def make_drum(job, folder):
    name, library, seconds, microphones = job
    sources = [(level, *read(fetch(folder, library, path))) for level, path in microphones]
    rate, length = sources[0][2], min(len(s[1]) for s in sources)
    mix = sum(level * x[:length] / np.abs(x).max() for level, x, _ in sources)
    y = trim(convert(mix, rate, RATE_DRUMS), RATE_DRUMS, seconds, 0.5)
    write(os.path.join(OUT, "percussion", name + ".wav"), press(y, name) * 0.95, RATE_DRUMS)
    return [f"{name:13} {len(y) / RATE_DRUMS:.2f} s"]


def write_lists():
    """The lists of files that are built into the program. Several, because compilers dislike huge ones."""
    for family, folders in FAMILIES.items():
        files = [f"{folder}/{file}" for folder in folders for file in sorted(os.listdir(os.path.join(OUT, folder)))]
        with open(os.path.join(OUT, family + ".qrc"), "w", encoding="utf-8") as f:
            f.write('<RCC>\n    <qresource prefix="/sounds">\n' + "".join(f"        <file>{name}</file>\n" for name in files)
                    + "    </qresource>\n</RCC>\n")


def write_credits():
    used = {key: [] for key in LIBRARIES}
    for name, library, pattern, notes, _, _, _ in TUNED:
        used[library] += [(name, pattern.format(n.partition("=")[0])) for n in notes.split()]
    for name, library, _, microphones in DRUMS:
        used[library] += [("percussion/" + name, path) for _, path in microphones]
    text = ["# Where the recorded sounds come from", "",
            "The recordings in this folder were made by other people, who placed them in the public domain with",
            "[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/). You may use them for anything, also in music that",
            "you sell, without asking or naming anyone. They are not covered by the MIT licence of the program. We name the",
            "makers because they deserve it.", "",
            "This list is written by [prepare_sounds.py](../../tools/prepare_sounds.py), which also shows how the originals were",
            "shortened, tuned and looped.", ""]
    for key, (title, people, repo, version) in LIBRARIES.items():
        text += [f"## {title}", "", f"{people[0].upper() + people[1:]}. <https://github.com/{repo}>, version `{version[:10]}`.", "",
                 "| Here | Original |", "|---|---|"]
        text += [f"| {name} | {path} |" for name, path in used[key]] + [""]
    with open(os.path.join(OUT, "CREDITS.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(text).rstrip() + "\n")


def main():
    assert sorted(sum(FAMILIES.values(), [])) == sorted([job[0] for job in TUNED] + ["percussion"])
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "build", "original-sounds")
    originals = [(folder, lib, path.format(note.partition("=")[0])) for _, lib, path, notes, _, _, _ in TUNED for note in notes.split()]
    originals += [(folder, lib, path) for _, lib, _, microphones in DRUMS for _, path in microphones]
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        for job in [pool.submit(fetch, *original) for original in originals]:
            job.result()
    with concurrent.futures.ProcessPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
        jobs = [pool.submit(make_tuned, job, folder) for job in TUNED] + [pool.submit(make_drum, job, folder) for job in DRUMS]
        for job in jobs:
            print("\n".join(job.result()))
    write_lists()
    write_credits()


if __name__ == "__main__":
    main()
