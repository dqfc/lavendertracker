"""Makes the website from the pages in this folder and what "export" wrote.

    python3 build.py <export folder> <checkout of main> <website folder>

build.sh does all of it. Needs Pillow, and ffmpeg for the demo song.
"""
import hashlib
import html
import json
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

SITE = "https://dqfc.github.io/lavendertracker/"
HERE = Path(__file__).parent
export, main, out = (Path(p) for p in sys.argv[1:4])
data = json.loads((export / "data.json").read_text())
# The songs for the front page: the program's own, or those that song/song.json names, with their artists.
# A title there replaces the one inside the file.
songs = data["songs"]
for song, info in zip(songs, [{"file": "lavender-fields", "artist": None}] if data["own"] else json.loads((HERE / "song/song.json").read_text())):
    song.update(info, id=Path(info["file"]).stem)
urls = []  # for the site map

ICONS = {  # the program's own icons, on the same 24 x 24 grid
    "download": '<path d="M12 4v10m-4.500-4 4.500 4.500L16.500 10M5 19h14"/>',
    "play": '<path class="solid" d="M7 4v16l13-8z"/><path d="M4 5v14"/>',
    "pause": '<path class="solid" d="M6 4h4v16H6zm8 0h4v16h-4z"/>',
    "follow": '<path d="M4 12h16"/><path class="solid" d="m12 2 3 5H9zm0 20 3-5H9z"/>',
    "volume": '<path class="solid" d="M3 9h4l5-4v14l-5-4H3z"/><path d="M15.500 9.500a4 4 0 0 1 0 5m2.500-8a8 8 0 0 1 0 11"/>',
    "pattern": '<path d="M4 4h5M12 4h5M4 9h5m3 0h5M4 14h5m3 0h5M4 19h5m3 0h5"/>',
    "wave": '<path d="M2 12c3-14 6-14 10 0s7 14 10 0"/>',
    "envelope": '<path d="m3 20 5-15 5 6h5l3 9"/>',
    "mixer": '<path d="M5 3v18m7-18v18m7-18v18"/><path class="solid" d="M2 13h6v4H2zm7-7h6v4H9zm7 4h6v4h-6z"/>',
    "theme": '<circle cx="12" cy="12" r="8.500"/><path class="solid" d="M12 3.500a8.500 8.500 0 0 1 0 17z"/>',
}


def icon(name):
    return f'<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">{ICONS[name]}</svg>'.replace('class="solid"', 'fill="currentColor" stroke="none"')


def write(path, text):
    path = out / path
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)


# ------------------------------------------------------------------ layout ---

def page(path, title, description, body, base="", css="", script="", current="", listed=True):
    """One complete web page. base leads back to the front page: "" or "../"."""
    address = SITE + re.sub(r"(^|/)index\.html$", r"\1", path)
    if listed:
        urls.append(address)
    link = lambda to, text: f'<a href="{base}{to}"{" aria-current=page" if to == current else ""}>{text}</a>'
    name = title if title.startswith("Lavender Tracker") else f"{title} - Lavender Tracker"
    write(path, f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{html.escape(name)}</title>
<meta name="description" content="{html.escape(description)}">
{f'<link rel="canonical" href="{address}">' if listed else '<meta name="robots" content="noindex">'}
<meta property="og:type" content="website">
<meta property="og:title" content="{html.escape(name)}">
<meta property="og:description" content="{html.escape(description)}">
<meta property="og:url" content="{address}">
<meta property="og:image" content="{SITE}assets/card.png">
<meta property="og:image:alt" content="Lavender Tracker, with a song in its pattern grid">
<meta name="twitter:card" content="summary_large_image">
<meta name="theme-color" content="{data['theme']['dark']['panel']}">
<link rel="icon" href="{base}assets/icon.svg" type="image/svg+xml">
<link rel="icon" href="{base}assets/icon-32.png" sizes="32x32">
<link rel="apple-touch-icon" href="{base}assets/icon-180.png">
<link rel="stylesheet" href="{base}assets/theme.css">
<link rel="stylesheet" href="{base}assets/widgets.css">
<link rel="stylesheet" href="{base}assets/site.css">
<script>document.documentElement.classList.add('js');try{{if(localStorage.getItem('theme')==='light')document.documentElement.dataset.theme='light'}}catch{{}}</script>
<script type="module" src="{base}assets/site.js"></script>{script}
</head>
<body{f' class="{css}"' if css else ''}>
<a class="skip" href="#content">Skip to the content</a>
<div class="top"><nav class="menubar wrap" aria-label="Website">
<a class="brand" href="{base or './'}"><img src="{base}assets/icon.svg" alt="" width="26" height="26">Lavender Tracker</a>
<span class="pages">{link('manual/', 'Manual')}{link('format.html', 'File format')}{link('source-code.html', 'Source code')}</span>
<span class="gap"></span>
<button class="tool theme" type="button" aria-label="Change the colours" title="Dark or light colours">{icon('theme')}</button>
<a class="button default" href="{base or './'}#download">Download</a>
</nav></div>
<main id="content">
{body}
</main>
<footer class="bottom"><div class="wrap">
<div class="about"><h2>Lavender Tracker</h2><p>A free music tracker that explains itself. Open source under the MIT licence.</p><p>No cookies, no tracking.</p></div>
<div><h2>Program</h2><ul><li><a href="{base or './'}#download">Download</a></li><li><a href="{base}source-code.html">Source code</a></li><li><a href="{base}licence.html">Licence and credits</a></li></ul></div>
<div><h2>Learn</h2><ul><li><a href="{base}manual/">Manual</a></li><li><a href="{base}manual/first-song.html">Your first beat</a></li><li><a href="{base}manual/shortcuts.html">Keyboard shortcuts</a></li><li><a href="{base}format.html">File format</a></li></ul></div>
</div></footer>
</body>
</html>
""")


def on_this_page(body):
    items = re.findall(r'<h2 id="([^"]+)">(.*?)(?:<a class="anchor"|</h2>)', body)
    if len(items) < 3:
        return ""
    return '<nav class="side" aria-label="On this page"><h2>On this page</h2><ul class="list">' + "".join(
        f'<li><a href="#{i}">{re.sub("<[^>]+>", "", t)}</a></li>' for i, t in items) + "</ul></nav>"


def anchors(body):
    return re.sub(r'<(h[23]) id="([^"]+)">(.*?)</\1>', r'<\1 id="\2">\3<a class="anchor" href="#\2" aria-label="Link to this part">#</a></\1>', body)


# ----------------------------------------------------------------- pictures ---

def pictures():
    (out / "assets/shots").mkdir(parents=True, exist_ok=True)
    for f in sorted((export / "shots").glob("*.png")):
        image = Image.open(f).convert("RGB")
        for width in (image.width, image.width // 2):
            image.resize((width, round(image.height * width / image.width)), Image.LANCZOS).save(out / f"assets/shots/{f.stem}-{width}.webp", quality=86, method=6)
    mark = Image.open(export / "icon.png")
    for size in (32, 180):
        mark.resize((size, size), Image.LANCZOS).save(out / f"assets/icon-{size}.png")
    shutil.copy(main / "packaging/lavendertracker.svg", out / "assets/icon.svg")

    # The picture that chats and social networks show with a link.
    colors = data["theme"]["dark"]
    card = Image.new("RGB", (1200, 630), colors["panel"])
    draw = ImageDraw.Draw(card)
    font = lambda style, size: ImageFont.truetype(subprocess.run(["fc-match", "-f", "%{file}", f"Noto Sans:style={style}"], capture_output=True, text=True).stdout, size)
    card.paste(mark.resize((84, 84), Image.LANCZOS), (60, 48), mark.resize((84, 84), Image.LANCZOS))
    draw.text((166, 46), "Lavender Tracker", font=font("Bold", 46), fill=colors["text"])
    draw.text((166, 104), "A free music tracker that explains itself", font=font("Regular", 25), fill=colors["dim"])
    shot = Image.open(export / "shots/pattern-dark.png").convert("RGB")
    shot = shot.resize((1080, round(shot.height * 1080 / shot.width)), Image.LANCZOS)
    draw.rectangle((59, 171, 1140, 630), outline=colors["line"])
    card.paste(shot, (60, 172))
    card.save(out / "assets/card.png", optimize=True)


def shot(name, alt):
    result = ""
    for theme in ("dark", "light"):
        w, h = Image.open(export / f"shots/{name}-{theme}.png").size
        p = f"assets/shots/{name}-{theme}"
        result += (f'<img class="on-{theme}" src="{p}-{w // 2}.webp" srcset="{p}-{w // 2}.webp {w // 2}w, {p}-{w}.webp {w}w" '
                   f'sizes="{"(max-width: 860px) 95vw, 600px" if name == "effects" else "(max-width: 1160px) 95vw, 1120px"}" width="{w // 2}" height="{h // 2}" alt="{html.escape(alt)}" loading="lazy">')
    return result


# --------------------------------------------------------------- front page ---

def prepare(number, song):
    """Writes the recording of a song, and what player.js needs to know about it."""
    # Start at a cell that uses all four columns, as far to the left as there is one.
    channel, order, row = min((c[1], o, c[0]) for o, p in enumerate(song["orders"]) for c in song["patterns"][p]["cells"] if all(c[2:]))
    song["start"] = [order, row, channel] if song["artist"] else [2, 6, 2]
    song["about"] = f'This is "{song["title"]}" by {song["artist"]}, opened in the program.' if song["artist"] else "This is the demo song that comes with the program."
    write(f"assets/songs/{song['id']}.json", json.dumps({k: v for k, v in song.items() if k not in ("id", "file", "artist", "title")}, ensure_ascii=False, separators=(",", ":")))
    subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", export / f"song-{number}.wav", "-map_metadata", "-1", "-c:a", "libmp3lame", "-q:a", "3", out / f"assets/songs/{song['id']}.mp3"], check=True)


def player():
    shutil.rmtree(out / "assets/songs", ignore_errors=True)
    for i, song in enumerate(songs):
        prepare(i, song)
    # The page comes with the first song. player.js shows the others in the same way.
    demo = songs[0]
    order, row, channel = demo["start"]
    number = demo["orders"][order]
    pattern = demo["patterns"][number]
    cells = {(c[0], c[1]): c[2:] for c in pattern["cells"]}
    part = lambda text, dots, css: f'<span class="{css}">{text}</span>' if text else dots
    body = ""
    for r in range(pattern["rows"]):
        body += f'<tr{" class=bar" if r % 16 == 0 else " class=beat" if r % 4 == 0 else ""}><th scope="row">{r}</th>'
        for c in range(len(demo["channels"])):
            note, ins, vol, fx = cells.get((r, c), ("", "", "", ""))
            body += f'<td role="gridcell">{part(note, "···", "note")} {part(ins, "··", "ins")} {part(vol, "···", "vol")} {part(fx, "···", "fx")}</td>'
        body += "</tr>\n"
    head = "".join(f'<th scope="col">{i} {html.escape(n)}<div><span class="note"><b>Note</b></span><span class="ins"><b>In</b></span><span class="vol"><b>Vol</b></span><span class="fx"><b>Fx</b></span></div></th>' for i, n in enumerate(demo["channels"], 1))
    uses = {p: demo["orders"].count(p) for p in demo["orders"]}
    blocks = "".join(
        f'<button type="button" style="--chip:var(--chip-{p})"{" aria-current=true" if i == order else ""}>{html.escape(demo["patterns"][p]["name"])}<small>no. {p}{f" · used {uses[p]}×" if uses[p] > 1 else ""}</small></button>'
        for i, p in enumerate(demo["orders"]))
    if len(songs) > 1:
        options = "".join(f'<option value="{s["id"]}">{html.escape(s["title"])} by {html.escape(s["artist"])}</option>' for s in songs)
        name = f'<select class="songs" aria-label="Song" title="Choose a song" autocomplete="off">{options}</select>'
    else:
        name = f'<span class="name">{html.escape(demo["title"])}' + (f' <span class="dim">by {html.escape(demo["artist"])}</span>' if demo["artist"] else "") + "</span>"
    note, ins, vol, fx = cells[row, channel]
    said = lambda css, code, title, text: f'<p><span class="mono {css}">{code}</span><b>{title}</b><br>{html.escape(text)}</p>'
    helper = (said("note", note, "Note", demo["notes"][note]) + said("ins", ins, "Instrument", f'Played by "{demo["instruments"][int(ins) - 1]}".')
              + said("vol", vol, "Volume column", demo["volumes"][vol]) + said("fx", fx, *demo["effects"][fx]))
    return f"""<div class="window demo" data-song="{demo['id']}">
<div class="toolbar">
<button class="tool play" type="button"><span class="off">{icon('play')}Play the song</span><span class="on">{icon('pause')}Pause</span></button>
<button class="tool follow" type="button" aria-pressed="true" title="Follow: scroll along with the music">{icon('follow')}Follow</button>
<span class="line"></span>{name}
<span class="gap"></span><time>0:00</time>
<label class="tool" title="Volume">{icon('volume')}<input class="volume" type="range" min="0" max="100" value="70" aria-label="Volume"></label>
</div>
<div class="parts">
<div class="left">
<div class="orders" role="group" aria-label="Song order">{blocks}</div>
<div class="grid" tabindex="0" role="grid" aria-readonly="true" aria-label="Pattern of the song. Move with the arrow keys. The space bar plays.">
<table role="presentation"><thead><tr><th scope="col">Row</th>{head}</tr></thead><tbody>
{body}</tbody></table></div>
</div>
<div class="helper"><div class="dock-title">Helper</div>
<div class="card" aria-live="polite"><p class="place">Row {row} (bar {row // 16 + 1}, beat {row % 16 // 4 + 1}), channel {channel + 1}{html.escape(', ' + demo['channels'][channel]) if demo['channels'][channel] else ''}</p><div class="cell">{helper}</div></div></div>
</div>
<div class="statusbar"><span><span class="about">{html.escape(demo["about"])}</span> Click any cell to have it explained.</span><span class="where dim">Pattern {number}, row {row}</span></div>
<audio src="assets/songs/{demo['id']}.mp3" preload="none"></audio>
</div>"""


def sound_groups():
    groups = {}
    for s in data["sounds"]:
        groups.setdefault(s["category"], []).append(re.sub(r", (.+)", r" (\1)", s["name"]))  # "Hi-hat, open" would look like two sounds
    return "".join(f'<fieldset class="group"><legend>{html.escape(k)}</legend><p>{html.escape(", ".join(v))}</p></fieldset>' for k, v in groups.items())


# ------------------------------------------------------------------- manual ---

GROUPS = {
    "Begin here": ["start", "first-song", "window"],
    "Writing music": ["patterns", "order", "timing", "music", "recipes"],
    "Sounds": ["instruments", "sound-page", "instrument-page", "mixer"],
    "Effects": ["effects", "effect-list", "volume-column"],
    "Look it up": ["files", "shortcuts", "other-trackers", "trouble", "glossary"],
}


def manual_body(source):
    """Turns the HTML that the program makes for Qt into HTML for browsers."""
    s = re.search(r"<body>(.*)</body>", source, re.S).group(1)
    colors = data["theme"]["dark"]
    for css, name in (("note", "note"), ("ins", "instrument"), ("vol", "volume"), ("fx", "effect")):
        s = re.sub(rf'<span style="color:{colors[name]};[^"]*">', f'<span class="{css}">', s)
    s = re.sub(r'<table class="code"[^>]*><tr><td><pre>(.*?)</pre></td></tr></table>', r"<pre>\1</pre>", s, flags=re.S)
    s = re.sub(r'<table class="tip"[^>]*><tr><td>(.*?)</td></tr></table>', r'<p class="tip">\1</p>', s, flags=re.S)
    s = re.sub(r'<a name="([^"]+)"></a><(h[1-6])>', r'<\2 id="\1">', s)
    s = re.sub(r'<(t[hd]) align="left" valign="top">', r"<\1>", s)
    s = re.sub(r'<table class="data"[^>]*>(<tr>(?:<th>.*?</th>)+</tr>)(.*?)</table>', r'<div class="table"><table><thead>\1</thead><tbody>\2</tbody></table></div>', s, flags=re.S)
    s = re.sub(r'<a href="([a-z-]+)(#[^"]*)?">', lambda m: f'<a href="{m[1]}.html{m[2] or ""}">', s)
    keys = set(data["keys"])

    def key(m):
        parts = html.unescape(m[1]).split(" or ")
        if not all(p in keys for p in parts):
            return m[0]
        return " or ".join(f"<kbd>{html.escape(p)}</kbd>" for p in parts)
    s = re.sub(r"<b>([^<]+)</b>", key, s)
    s = re.sub(r"(<(?:h[1-6]|p|ul|ol|pre|div)[ >])", r"\n\1", s)
    if left := re.findall(r"style=|<font|<table class|\{\{", s):
        sys.exit(f"The manual contains something that build.py does not know: {left[:3]}")
    return s.strip()


def manual():
    pages = {p["id"]: p for p in data["manual"]}
    listed = [i for g in GROUPS.values() for i in g]
    if sorted(listed) != sorted(pages):
        sys.exit(f"GROUPS does not match the manual: {set(listed) ^ set(pages)}")
    order = [p["id"] for p in data["manual"]]
    index = []
    # Only blocks need a space between them; "<b>echo</b>." must not become "echo .".
    text = lambda s: re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", re.sub(r"</?(?:span|b|i|a|kbd|code)\b[^>]*>", "", s)))).strip()

    def side(current):
        items = "".join(f'<li><a href="{i}.html"{" aria-current=page" if i == current else ""}>{n}. {html.escape(pages[i]["title"])}</a></li>' for n, i in enumerate(order, 1))
        return (f'<div class="side"><input type="search" id="search" placeholder="Search the manual" aria-label="Search the manual" autocomplete="off">'
                f'<nav class="contents" aria-label="Pages of the manual" aria-live="polite"><ul class="list">{items}</ul></nav></div>')

    for n, i in enumerate(order):
        title = pages[i]["title"]
        body = manual_body(pages[i]["html"])
        first = text(re.search(r"<p>(.*?)</p>", body, re.S).group(1))
        for part in re.split(r"(?=<h[1-3] id=)", body):
            m = re.match(r'<h([1-3]) id="([^"]+)">(.*?)</h\1>(.*)', part, re.S)
            if m:
                index.append({"page": title, "heading": title if m[1] == "1" else text(m[3]), "url": f"{i}.html" + ("" if m[1] == "1" else f"#{m[2]}"), "text": text(m[4])})
        if i == "shortcuts":
            body = body.replace("</h1>", '</h1>\n<p class="tip">You are reading the manual on the website, which shows the standard keys. Press <kbd>F1</kbd> in the program to see the ones you have set.</p>', 1)
        pager = '<nav class="pager" aria-label="Previous and next page">'
        if n:
            pager += f'<a class="button" href="{order[n - 1]}.html" rel="prev">Back: {html.escape(pages[order[n - 1]]["title"])}</a>'
        if n + 1 < len(order):
            pager += f'<a class="button next" href="{order[n + 1]}.html" rel="next">Next: {html.escape(pages[order[n + 1]]["title"])}</a>'
        page(f"manual/{i}.html", title, first[:300], f'<div class="wrap reader">{side(i)}<article class="paper">{anchors(body)}{pager}</nav></article></div>',
             base="../", css="manual", current="manual/")
    groups = "".join(f'<fieldset class="group"><legend>{g}</legend><ul class="list">' + "".join(f'<li><a href="{i}.html">{html.escape(pages[i]["title"])}</a></li>' for i in ids) + "</ul></fieldset>" for g, ids in GROUPS.items())
    page("manual/index.html", "Manual", "The complete manual of Lavender Tracker: 20 pages, from what a tracker is to recipes, effects and a glossary.",
         f'<div class="wrap reader">{side("")}<article class="paper"><h1>Manual</h1>'
         '<p>New to trackers? Start with <a href="start.html">What is a tracker?</a>, or go straight to <a href="first-song.html">your first beat</a>. '
         "If you have the program, its <b>guided tour</b> under <b>Help</b> teaches the same while you do it.</p>"
         "<p>This is the manual that opens with <kbd>F1</kbd> in the program.</p>"
         f'<div class="toc-groups">{groups}</div></article></div>', base="../", css="manual", current="manual/")
    write("manual/search.json", json.dumps(index, ensure_ascii=False, separators=(",", ":")))


# --------------------------------------------------------------- other pages ---

def volume_commands():
    header = (main / "src/core/song.h").read_text()
    names = re.sub(r"\s", "", re.search(r"enum class VolCmd[^{]*\{(.*?)\}", header, re.S).group(1)).split(",")
    source = (main / "src/core/effects.cpp").read_text()
    info = dict((m[0], (m[1], m[2])) for m in re.findall(r'\{VolCmd::(\w+), "([^"]+)", "([^"]+)"\}', source))
    letters = re.search(r'kVolLetters\[\]\s*=\s*\{(.*?)\}', (main / "src/core/song.cpp").read_text(), re.S)
    letters = re.findall(r"'(.)'|\b0\b", letters.group(1))
    rows = "<tr><td>0</td><td></td><td>None</td><td></td><td></td></tr>"
    for n, name in enumerate(names[1:], 1):
        rows += f'<tr><td>{n}</td><td><span class="vol">{letters[n]}</span></td><td>{info[name][0]}</td><td>0 to {64 if name in ("Volume", "Panning") else 9}</td><td>{html.escape(info[name][1])}</td></tr>'
    return f'<div class="table"><table><thead><tr><th>Number</th><th>Letter</th><th>Name</th><th>Volume</th><th>Meaning</th></tr></thead><tbody>{rows}</tbody></table></div>'


def fill(name, extra=None):
    values = extra or {}
    s = (HERE / "pages" / name).read_text()
    s = s.replace("{{windows}}", values.get("windows", ""))
    s = re.sub(r"\{\{icon:([a-z]+)\}\}", lambda m: icon(m[1]), s)
    s = re.sub(r"\{\{shot:([a-z]+)\|([^}]+)\}\}", lambda m: shot(m[1], m[2]), s)
    named = lambda some: "".join(f'<li>"{html.escape(s["title"])}" by {html.escape(s["composer"])}</li>' for s in some)
    values["songs"] = named(s for s in data["others"] if not s["free"])
    values["free-songs"] = named(s for s in data["others"] if s["free"])
    included = {s["title"] for s in data["others"]}
    values["front-songs"] = "" if data["own"] else (
        "<p>These songs play on the front page. The files are the originals, unchanged:</p>\n<ul>"
        + "".join(f'<li><a href="source/song/{s["file"]}" download>"{html.escape(s["title"])}"</a> by {html.escape(s["artist"])}{"" if s["title"] in included else ". It does not come with the program."}</li>' for s in songs) + "</ul>\n")
    return re.sub(r"\{\{([a-z-]+)\}\}", lambda m: values[m[1]], s)


def theme():
    rules = lambda name, dark: "".join(f"  --{k}: {v};\n" for k, v in data["theme"][name].items()) + (
        "  --faint: rgb(165 155 189 / .42);\n  --cursor-wash: rgb(183 159 245 / .2);\n  --shadow: rgb(0 0 0 / .7);\n  color-scheme: dark;\n" if dark else
        "  --faint: rgb(108 97 136 / .42);\n  --cursor-wash: rgb(115 80 207 / .16);\n  --shadow: rgb(43 35 64 / .35);\n  color-scheme: light;\n")
    write("assets/theme.css", "/* The two colour themes of Lavender Tracker. Written by source/build.py from src/app/theme.cpp. */\n"
          ":root {\n" + rules("dark", True) + "}\n:root[data-theme=\"light\"] {\n" + rules("light", False) + "}\n")


def examples():
    folder = out / "examples"
    folder.mkdir(exist_ok=True)
    for name in ("read_lavender.py", "write_lavender.py"):
        shutil.copy(HERE / "examples" / name, folder / name)
    subprocess.run([sys.executable, folder / "write_lavender.py", folder / "scale.lavender"], check=True)
    subprocess.run([sys.executable, folder / "read_lavender.py", folder / "scale.lavender"], check=True, stdout=subprocess.DEVNULL)
    shutil.copy(export / "lavender-fields.lavender", folder)
    head = (folder / "scale.lavender").read_bytes()[:18]
    source = lambda n: html.escape((HERE / "examples" / n).read_text().rstrip())
    return {"hex-size": head[12:16].hex(" ").upper(), "body-size": str(struct.unpack(">I", head[12:16])[0]), "hex-zlib": head[16:18].hex(" ").upper(),
            "read-example": source("read_lavender.py"), "write-example": source("write_lavender.py")}


def downloads():
    """The files in the folder "download", which visitors get straight from the website."""
    version, folder = data["version"], out / "download"
    names = {
        "setup": f"LavenderTracker-{version}-windows-x64-setup.exe",
        "zip": f"LavenderTracker-{version}-windows-x64.zip",
        "deb": f"lavendertracker_{version}_amd64.deb",
        "appimage": f"LavenderTracker-{version}-linux-x86_64.AppImage",
        "source": f"lavendertracker-{version}-source.tar.gz",
    }
    present = {f.name for f in folder.iterdir()} - {"SHA256SUMS.txt"}
    if strange := present - set(names.values()):
        sys.exit(f"The folder download should only have the files of version {version}, but has {', '.join(sorted(strange))}")
    if names["setup"] not in present:
        del names["setup"]
    if missing := set(names.values()) - present:
        sys.exit(f"The folder download lacks {', '.join(sorted(missing))}")
    write("download/SHA256SUMS.txt", "".join(f"{hashlib.sha256((folder / n).read_bytes()).hexdigest()}  {n}\n" for n in sorted(names.values())))
    key = subprocess.run(["gpg", "--batch", "--with-colons", "--show-keys", out / "apt/dqfc.asc"], capture_output=True, text=True, check=True).stdout
    key = re.search(r"^fpr:+([0-9A-F]{40}):", key, re.M)[1]
    values = {"version": version, "site": SITE, "key": " ".join(re.findall("....", key)), "windows": (HERE / "pages" / ("windows-setup.html" if "setup" in names else "windows-zip.html")).read_text()}
    for key, name in names.items():
        values[key] = f"download/{name}"
        values[f"{key}-name"] = name
        values[f"{key}-size"] = f"{(folder / name).stat().st_size / 1e6:.0f} MB"
    return values


def main_program():
    (out / "assets").mkdir(parents=True, exist_ok=True)
    theme()
    pictures()
    page("index.html", "Lavender Tracker: a free music tracker that explains itself",
         "Make music by filling in a grid. A free, open source music tracker for Windows and Linux, made for people who have never used one.",
         fill("index.html", {"player": player(), "sounds": sound_groups(), "sound-count": str(len(data["sounds"])), **downloads()}),
         script='\n<script type="module" src="assets/player.js"></script>')
    manual()
    reading = lambda body: f'<div class="wrap reader wide-text"><article class="paper">{anchors(body)}</article>{on_this_page(body)}</div>'
    page("format.html", "The .lavender file format", "Specification of the .lavender song format, version 1, with example files and scripts in Python.",
         reading(fill("format.html", {**examples(), "volume-commands": volume_commands()})), current="format.html")
    page("source-code.html", "Source code", "Download the source code of Lavender Tracker, build it yourself and find your way in it.",
         reading(fill("source-code.html", downloads())), current="source-code.html")
    page("licence.html", "Licence and credits", "Lavender Tracker is free software under the MIT licence. Its sounds may be used in any music.",
         reading(fill("licence.html", {"licence": html.escape((main / "LICENSE").read_text().strip())})))
    # This one is shown at any address, so its links must be complete.
    page("404.html", "Page not found", "There is no page at this address.", f'<div class="wrap" style="padding-top:40px;padding-bottom:80px"><article class="paper">{fill("404.html")}</article></div>', listed=False)
    path = "/" + SITE.split("/", 3)[3]
    lost = (out / "404.html").read_text()
    write("404.html", re.sub(r'(href|src)="(?!https?:|#|/)(?:\./)?([^"]*)"', rf'\1="{path}\2"', lost))
    write("sitemap.xml", '<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n' + "".join(f"<url><loc>{u}</loc></url>\n" for u in urls) + "</urlset>\n")
    write(".nojekyll", "")
    # Browsers keep files for a while. An address that changes with the contents
    # stops them from using an old file together with a new page.
    known = {}
    def fresh(m):
        name = m[1].split("assets/")[-1]
        if name not in known:
            known[name] = hashlib.sha256((out / "assets" / name).read_bytes()).hexdigest()[:8]
        return f'"{m[1]}?v={known[name]}"'
    for f in [*out.glob("*.html"), *out.glob("manual/*.html")]:
        f.write_text(re.sub(r'"((?:\.\./|/lavendertracker/)?assets/[\w-]+\.(?:css|js|json|mp3))"', fresh, f.read_text()))
    print(f"{len(urls)} pages")


main_program()
