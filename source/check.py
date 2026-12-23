"""Checks the finished website: links, anchors, ids and pictures.   python3 check.py <website folder>"""
import re
import sys
from html.parser import HTMLParser
from pathlib import Path

root = Path(sys.argv[1]).resolve()
problems, pages = [], {}
VOID = {"meta", "link", "img", "input", "br", "hr", "path", "rect", "circle"}


class Page(HTMLParser):
    def __init__(self, text):
        super().__init__()
        self.ids, self.links, self.stack, self.errors, self.headings = [], [], [], [], []
        self.feed(text)
        if self.stack:
            self.errors.append(f"not closed: {self.stack}")

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if "id" in a:
            self.ids.append(a["id"])
        for k in ("href", "src"):
            if k in a and tag != "path":
                self.links.append(a[k])
        for part in a.get("srcset", "").split(","):
            if part.strip():
                self.links.append(part.split()[0])
        if tag == "img" and "alt" not in a:
            self.errors.append(f"picture without a description: {a.get('src')}")
        if re.fullmatch("h[1-6]", tag):
            self.headings.append(int(tag[1]))
        if tag not in VOID:
            self.stack.append(tag)

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in VOID:
            self.stack.pop()

    def handle_endtag(self, tag):
        if tag in VOID:
            return
        if tag == "p" and self.stack[-1:] != ["p"]:
            self.errors.append(f"stray </p> at {self.getpos()}")
        elif not self.stack or self.stack.pop() != tag:
            self.errors.append(f"wrong nesting at </{tag}> {self.getpos()}")


for f in root.rglob("*.html"):
    if "source" not in f.relative_to(root).parts:
        pages[f] = Page(f.read_text())
for f, p in pages.items():
    name = f.relative_to(root)
    problems += [f"{name}: {e}" for e in p.errors]
    if "{{" in f.read_text():
        problems.append(f"{name}: a {{{{placeholder}}}} is left")
    problems += [f"{name}: id used twice: {i}" for i in {i for i in p.ids if p.ids.count(i) > 1}]
    if p.headings.count(1) != 1:
        problems.append(f"{name}: {p.headings.count(1)} main headings")
    for link in p.links:
        if re.match(r"https?://([a-z]+\.)*github(usercontent)?\.com", link):
            problems.append(f"{name}: the website should not link to GitHub: {link}")
        if re.match(r"https?:|data:", link):
            continue
        to, _, anchor = link.partition("#")
        to = to.partition("?")[0]
        if to.startswith("/lavendertracker/"):
            target = root / to.removeprefix("/lavendertracker/")
        else:
            target = (f.parent / to).resolve() if to else f
        if target.is_dir():
            target = target / "index.html"
        if not target.exists():
            problems.append(f"{name}: broken link {link}")
        elif anchor and anchor not in pages[target].ids:
            problems.append(f"{name}: no such place {link}")
print("\n".join(problems) or f"{len(pages)} pages are in order")
sys.exit(bool(problems))
