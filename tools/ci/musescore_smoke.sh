#!/bin/sh
# MuseScore smoke test (plan §10.2, §11; task P8.5): opens every score the notation tests wrote with the pinned
# MuseScore Studio AppImage and exports it as PDF; fails when MuseScore exits with an error or writes an empty PDF.
# MuseScore Studio is GPL-3.0: it is downloaded here for the check only and never shipped (plan §7).
# MuseScore needs an X display even to convert (it ignores Qt's offscreen platform), so it runs under xvfb-run
# (packages xvfb, xauth and libxcb-cursor0).
#
#   tools/ci/musescore_smoke.sh <folder with .musicxml files> <folder that keeps the AppImage>
set -eu

version=4.7.8
build=261202124
sha256=afd44bd4917225b6ec6e7030ed2e9085250ac5f33e5ff617d7f9cdab7b4d5979

if [ "$#" -ne 2 ]; then
    echo "usage: $0 <folder with .musicxml files> <folder that keeps the AppImage>" >&2
    exit 2
fi
if ! command -v xvfb-run > /dev/null; then
    echo "xvfb-run is missing: install the xvfb and xauth packages" >&2
    exit 2
fi
scores=$1
cache=$2
name="MuseScore-Studio-$version.$build-x86_64.AppImage"
appimage="$cache/$name"
mkdir -p "$cache"
if [ ! -f "$appimage" ]; then
    curl -fsSL -o "$appimage.part" "https://github.com/musescore/MuseScore/releases/download/v$version/$name"
    mv "$appimage.part" "$appimage"
fi
echo "$sha256  $appimage" | sha256sum --check --quiet
chmod +x "$appimage"

out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
count=0
for score in "$scores"/*.musicxml; do
    if [ ! -e "$score" ]; then
        echo "no scores in $scores" >&2
        exit 1
    fi
    pdf="$out/$(basename "$score" .musicxml).pdf"
    if ! xvfb-run -a "$appimage" --appimage-extract-and-run -o "$pdf" "$score" > "$out/log.txt" 2>&1; then
        cat "$out/log.txt"
        echo "MuseScore failed on $score" >&2
        exit 1
    fi
    if [ ! -s "$pdf" ]; then
        echo "MuseScore wrote no PDF for $score" >&2
        exit 1
    fi
    count=$((count + 1))
done
echo "MuseScore Studio $version opened and exported $count scores"
