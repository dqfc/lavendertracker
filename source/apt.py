#!/usr/bin/env python3
"""Keeps the old address of the package repository, in the folder "apt".

The repository is now in https://github.com/dqfc/apt. This one only gets new
versions of Lavender Tracker, for computers that were set up before the move.

    source/apt.py add FILE.deb ...        add packages, from any project
    source/apt.py remove NAME [VERSION]   take a package out again
    source/apt.py list                    show what is in it

Afterwards, commit and push the gh-pages branch. Computers that use the
repository then find the new versions with their normal system updates.

Needs dpkg and gpg, and the secret signing key of the repository in gpg. That is
the key whose public half is in apt/dqfc.asc. Computers that use the repository
trust only this one. To begin with another key, name it in the variable APT_KEY.
"""
import argparse
import gzip
import hashlib
import os
import re
import shutil
import subprocess
import sys
import time
from email.utils import formatdate
from functools import cmp_to_key
from pathlib import Path

ROOT = Path(os.environ.get("APT_ROOT", Path(__file__).resolve().parent.parent / "apt"))
URL = os.environ.get("APT_URL", "https://dqfc.github.io/lavendertracker/apt")
NAME = "dqfc"
SUITE = "stable"
KEEP = 3                        # versions of each package; older ones are deleted
LIMIT = 100 * 1000 * 1000       # GitHub refuses larger files
ARCHITECTURES = ["amd64", "arm64"]
SAFE = re.compile(r"[a-z0-9][a-z0-9+.-]+")


def run(*command, data=None):
    r = subprocess.run(command, input=data, capture_output=True)
    if r.returncode:
        sys.exit(f"{command[0]} failed: {r.stderr.decode().strip()}")
    return r.stdout.decode()


class Package:
    def __init__(self, path):
        self.path = Path(path)
        self.control = run("dpkg-deb", "--field", str(path)).strip()
        fields = dict(re.findall(r"^([A-Za-z0-9-]+):\s*(.*)$", self.control, re.M))
        self.name, self.version, self.arch = (fields.get(k, "") for k in ("Package", "Version", "Architecture"))
        if not SAFE.fullmatch(self.name) or not re.fullmatch(r"[A-Za-z0-9.+~:-]+", self.version):
            sys.exit(f"{path}: strange package name or version")
        if self.arch not in ARCHITECTURES + ["all"]:
            sys.exit(f"{path}: packages for {self.arch} are not supported. Add it to ARCHITECTURES in {Path(__file__).name}.")

    @property
    def file_name(self):
        return f"{self.name}_{self.version.split(':')[-1]}_{self.arch}.deb"

    def entry(self):
        data = self.path.read_bytes()
        return (f"{self.control}\nFilename: {self.path.relative_to(ROOT).as_posix()}\nSize: {len(data)}\n"
                f"SHA256: {hashlib.sha256(data).hexdigest()}\n")


def newest_first(packages):
    def compare(a, b):
        if a.version == b.version:
            return 0
        return -1 if subprocess.run(["dpkg", "--compare-versions", a.version, "gt", b.version]).returncode == 0 else 1
    return sorted(packages, key=cmp_to_key(compare))


def packages():
    found = {}
    for f in sorted((ROOT / "pool").rglob("*.deb")):
        p = Package(f)
        found.setdefault((p.name, p.arch), []).append(p)
    return {k: newest_first(v) for k, v in sorted(found.items())}


def signing_key():
    wanted, public = os.environ.get("APT_KEY"), ROOT / f"{NAME}.asc"
    if not wanted and public.exists():
        wanted = re.search(r"^fpr:+([0-9A-F]+):", run("gpg", "--batch", "--with-colons", "--show-keys", str(public)), re.M)[1]
        if subprocess.run(["gpg", "--batch", "--list-secret-keys", wanted], capture_output=True).returncode:
            sys.exit(f"gpg does not have the secret key {wanted}, which signs this repository.")
    listing = run("gpg", "--batch", "--with-colons", "--list-secret-keys", *filter(None, [wanted]))
    keys = re.findall(r"^sec:.*?\n(?:.*\n)*?fpr:+([0-9A-F]+):", listing, re.M)
    if len(keys) != 1:
        sys.exit(f"gpg has {len(keys)} secret keys. " + ("Name the one to use in APT_KEY." if keys else "Import the signing key of the repository first."))
    return keys[0]


def add(files):
    old = packages()
    for f in files:
        p = Package(f)
        size = p.path.stat().st_size
        if size > LIMIT:
            sys.exit(f"{f}: GitHub does not accept files over 100 MB")
        target = ROOT / "pool" / p.name / p.file_name
        if any(o.version == p.version for o in old.get((p.name, p.arch), [])):
            if target.exists() and target.read_bytes() == p.path.read_bytes():
                print(f"{p.name} {p.version} is already there")
                continue
            sys.exit(f"{p.name} {p.version} is already there with other contents. Computers that have it would never "
                     "notice the change, so give the package a new version.")
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(p.path, target)
        print(f"added {p.name} {p.version} ({p.arch})")
    for versions in packages().values():
        for p in versions[KEEP:]:
            p.path.unlink()
            print(f"deleted the old version {p.name} {p.version}")


def remove(name, version):
    gone = [p for v in packages().values() for p in v if p.name == name and version in (None, p.version)]
    if not gone:
        sys.exit("There is no such package.")
    for p in gone:
        p.path.unlink()
        print(f"removed {p.name} {p.version} ({p.arch})")
        if not any(p.path.parent.iterdir()):
            p.path.parent.rmdir()


def write_index():
    key = signing_key()
    dist = ROOT / "dists" / SUITE
    everything = [p for v in packages().values() for p in v]
    sums = []
    for arch in ARCHITECTURES:
        folder = dist / "main" / f"binary-{arch}"
        by_hash = folder / "by-hash" / "SHA256"
        by_hash.mkdir(parents=True, exist_ok=True)
        text = "\n".join(p.entry() for p in everything if p.arch in (arch, "all")).encode()
        for name, data in (("Packages", text), ("Packages.gz", gzip.compress(text, mtime=0))):
            digest = hashlib.sha256(data).hexdigest()
            (folder / name).write_bytes(data)
            # GitHub's servers may hand out an old and a new file side by side for some
            # minutes. Under its hash, each version can always be found.
            (by_hash / digest).write_bytes(data)
            os.utime(by_hash / digest)
            sums.append(f" {digest} {len(data)} main/binary-{arch}/{name}")
        current = {s.split()[0] for s in sums}
        # A fresh checkout gives all files the same age, so ask git which are older.
        others = [f for f in by_hash.iterdir() if f.name not in current]
        for f in sorted(others, key=age, reverse=True)[6:]:
            f.unlink()
    release = (f"Origin: {NAME}\nLabel: {NAME}\nSuite: {SUITE}\nCodename: {SUITE}\nDate: {formatdate(usegmt=True)}\n"
               f"Architectures: {' '.join(ARCHITECTURES)}\nComponents: main\nDescription: Lavender Tracker and friends\n"
               f"Acquire-By-Hash: yes\nSHA256:\n" + "\n".join(sums) + "\n").encode()
    (dist / "Release").write_bytes(release)
    sign = ["gpg", "--batch", "--yes", "--local-user", key, "--digest-algo", "SHA256", "--armor"]
    (dist / "InRelease").write_text(run(*sign, "--clearsign", data=release))
    (dist / "Release.gpg").write_text(run(*sign, "--detach-sign", data=release))

    # One file with the address and the public key is all that a computer needs.
    public = run("gpg", "--batch", "--armor", "--export-options", "export-minimal", "--export", key)
    (ROOT / f"{NAME}.asc").write_text(public)
    lines = "".join(f" {line or '.'}\n" for line in public.strip().splitlines())
    (ROOT / f"{NAME}.sources").write_text(f"Types: deb\nURIs: {URL}\nSuites: {SUITE}\nComponents: main\nArchitectures: {' '.join(ARCHITECTURES)}\nSigned-By:\n{lines}")
    print(f"signed with {key}")


def age(path):
    r = subprocess.run(["git", "log", "-1", "--format=%ct", "--", str(path)], cwd=path.parent, capture_output=True, text=True)
    return int(r.stdout) if r.returncode == 0 and r.stdout.strip() else time.time()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("add").add_argument("files", nargs="+")
    c = commands.add_parser("remove")
    c.add_argument("name")
    c.add_argument("version", nargs="?")
    commands.add_parser("list")
    a = parser.parse_args()
    if a.command == "list":
        for versions in packages().values():
            for p in versions:
                print(f"{p.name} {p.version} {p.arch}")
        return
    signing_key()  # before anything is changed
    add(a.files) if a.command == "add" else remove(a.name, a.version)
    write_index()


if __name__ == "__main__":
    main()
