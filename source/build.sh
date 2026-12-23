#!/bin/sh
# Rebuilds the website from a checkout of the main branch:
#   source/build.sh ../lavendertracker
# On Ubuntu or Debian it needs:
#   sudo apt install build-essential cmake qtbase5-dev libsdl2-dev xvfb ffmpeg python3-pil fonts-noto-core fonts-dejavu-core
set -e
main=$(cd "${1:?Give the folder with a checkout of the main branch}" && pwd)
site=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cmake -S "$site/source" -B "$work/build" -DLAVENDER_SOURCE="$main" > /dev/null
cmake --build "$work/build" --target export -j"$(nproc)"
mkdir "$work/export"
QT_QPA_PLATFORM=xcb xvfb-run -a -s "-screen 0 1600x1000x24" "$work/build/export" "$work/export"
python3 "$site/source/build.py" "$work/export" "$main" "$site"
python3 "$site/source/check.py" "$site"
