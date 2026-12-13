#!/usr/bin/env bash
# Back up a device's whole flash over a USB-serial adapter, in small chunks with retries, then verify it.
#
#   tools/flash-backup.sh <serial port> <output file>
#   tools/flash-backup.sh /dev/cu.usbserial-0001 backups/dev-unit-stock.bin
#
# Cheap adapters (CH340 especially) drop bytes on long reads at any speed, so a single `read-flash`
# of the whole chip often fails part-way. 256 KB chunks at 115200 baud with retries get through, and
# `verify-flash` then checks the finished file against the chip with the chip's own checksum.
#
# The device must be in download mode for every esptool call: GPIO0 held to GND while it powers up.
# On boards without an auto-reset circuit, keep GPIO0 grounded for the whole backup.
# Set ESPTOOL to use a specific esptool (default: `esptool` on PATH).
set -euo pipefail

PORT=${1:?usage: flash-backup.sh <serial port> <output file>}
OUT=${2:?usage: flash-backup.sh <serial port> <output file>}
ESPTOOL=${ESPTOOL:-esptool}
BAUD=115200
CHUNK=$((0x40000))

if [[ -e $OUT ]]; then
    echo "ERROR: $OUT already exists; choose a new name so no backup is overwritten." >&2
    exit 1
fi
mkdir -p "$(dirname "$OUT")"

echo "Reading chip details..."
info=$("$ESPTOOL" --port "$PORT" --baud "$BAUD" flash-id 2>&1) || { echo "$info" >&2; echo "ERROR: no answer. Is GPIO0 held to GND at power-up?" >&2; exit 1; }
chip=$(grep -m1 -E '^Chip type:|^Chip is' <<<"$info" | sed -E 's/^Chip (type:|is) *//')
mac=$(grep -m1 -E '^MAC:' <<<"$info" | awk '{print $2}')
size_mb=$(grep -m1 -E 'Detected flash size:' <<<"$info" | grep -oE '[0-9]+MB' | tr -d MB)
if [[ -z $size_mb ]]; then
    echo "ERROR: could not read the flash size:" >&2
    echo "$info" >&2
    exit 1
fi
size=$((size_mb * 1024 * 1024))
chunks=$((size / CHUNK))
echo "Chip: $chip   MAC: $mac   Flash: ${size_mb} MB ($chunks chunks of 256 KB)"

tmp=$(mktemp -d)
for ((i = 0; i < chunks; i++)); do
    part=$(printf '%s/%03d.bin' "$tmp" "$i")
    offset=$((i * CHUNK))
    for try in 1 2 3 4 5; do
        if "$ESPTOOL" --port "$PORT" --baud "$BAUD" read-flash "$offset" "$CHUNK" "$part" >/dev/null 2>&1 &&
            [[ $(stat -f%z "$part" 2>/dev/null || stat -c%s "$part") -eq $CHUNK ]]; then
            break
        fi
        if [[ $try -eq 5 ]]; then
            echo "ERROR: chunk $i at $(printf '0x%06X' "$offset") failed 5 times. Check the wiring and power." >&2
            exit 1
        fi
        echo "  chunk $i: retry $try"
    done
    printf '\r  %d/%d chunks read' "$((i + 1))" "$chunks"
done
echo
cat "$tmp"/*.bin >"$OUT"

echo "Verifying the backup against the chip..."
if "$ESPTOOL" --port "$PORT" --baud "$BAUD" verify-flash 0 "$OUT" >/dev/null 2>&1; then
    echo "Verified."
else
    echo "ERROR: $OUT does not match the chip. Do not rely on it; run the backup again." >&2
    exit 1
fi

sum=$(shasum -a 256 "$OUT" | awk '{print $1}')
printf '%s  %s  chip=%s mac=%s size=%sMB date=%s\n' "$sum" "$(basename "$OUT")" "$chip" "$mac" "$size_mb" \
    "$(date +%Y-%m-%d)" >>"$(dirname "$OUT")/SHA256SUMS"
echo "Saved $OUT"
echo "SHA-256 $sum (also recorded in $(dirname "$OUT")/SHA256SUMS)"
echo "Chunk files were left in $tmp; delete them when you no longer need them."
