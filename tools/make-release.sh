#!/bin/sh
# Builds a StreamCube release: the firmware, the files for the GitHub release, and the copy on the project
# site that the update page's "Download and install" button uses.
#
#   tools/make-release.sh
#
# The version comes from platformio.ini. Writes:
#   release/<version>/   the files for the GitHub release (git-ignored)
#   site/firmware/       latest.json and the update file, served by GitHub Pages from the site repo
# Then commit and push this repo and site/ (its own repo), and publish release/<version>/* with
# `gh release create`. Cubes see the new version once the site is pushed.
set -eu
cd "$(dirname "$0")/.."

PIO=${PIO:-pio}
V=$(sed -n 's/.*STREAMCUBE_VERSION=\\"\([^\\]*\)\\".*/\1/p' platformio.ini | head -1)
[ -n "$V" ] || { echo "no STREAMCUBE_VERSION in platformio.ini" >&2; exit 1; }
case "$V" in *-dev*) echo "$V is a test build; drop -dev for a release" >&2; [ "${ALLOW_DEV:-}" = 1 ] || exit 1;; esac
echo "StreamCube $V"

"$PIO" run -e weather_clock
make -C test/host test

OUT=release/$V
rm -rf "$OUT"
mkdir -p "$OUT"
cp .pio/build/weather_clock/firmware.bin "$OUT/streamcube-$V.bin"
gzip -9 -n -c .pio/build/weather_clock/firmware.bin > "$OUT/streamcube-$V.bin.gz"
(cd "$OUT" && shasum -a 256 ./*.bin ./*.bin.gz | sed 's| \./| |' > SHA256SUMS.txt)

# The stock ElegantOTA page on a new cube only has room for about 550 KB.
GZ=$(wc -c < "$OUT/streamcube-$V.bin.gz")
[ "$GZ" -lt 563200 ] || { echo "streamcube-$V.bin.gz is $GZ bytes: too big for a stock cube's update page" >&2; exit 1; }

# The project site keeps only the newest update file.
FW=${FEED_DIR:-site/firmware}
rm -rf "$FW"
mkdir -p "$FW"
cp "$OUT/streamcube-$V.bin.gz" "$FW/"
python3 - "$V" "$FW" <<'PY'
import hashlib, json, pathlib, sys
v, fw = sys.argv[1], pathlib.Path(sys.argv[2])
name = f"streamcube-{v}.bin.gz"
data = (fw / name).read_bytes()
latest = {"version": v,
          "esp8266": {"file": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}}
(fw / "latest.json").write_text(json.dumps(latest, indent=2) + "\n")
PY

echo
ls -l "$OUT" "$FW"
echo
echo "Next: commit the version bump here and site/firmware in site/, push both, then:"
echo "  gh release create v$V --title \"StreamCube $V\" --notes-file <notes.md> --latest $OUT/*"
