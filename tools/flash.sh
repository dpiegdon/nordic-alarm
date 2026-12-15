#!/usr/bin/env bash
#
# Flash one board with a SEGGER J-Link and print its pairing codes.
#
#   tools/flash.sh [full|sensor|debug-full|...] [J-Link options]
#
#   tools/flash.sh                         # full variant, J-Link on USB
#   tools/flash.sh sensor
#   tools/flash.sh full -ip 192.168.1.50   # J-Link on Ethernet
#   NTW_JLINK_OPTS="-ip 192.168.1.50" tools/flash.sh
#
# Needs JLinkExe in PATH (env.sh adds deps/tools/jlink) and a finished build
# in build/<variant>. The settings area (pairing) of the board is kept.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

variant=full
case "${1:-}" in
full | sensor | debug-*) variant=$1; shift ;;
esac
# shellcheck disable=SC2206
jlink_opts=(${NTW_JLINK_OPTS:-} "$@")

hex="$ROOT/build/$variant/matter-ntw/zephyr/zephyr.hex"
[ -f "$hex" ] || { echo "no build found: $hex" >&2; exit 1; }

# The version a build reports (VERSION and the git commit, see version.sh) is
# fixed when its directory is configured, and the Matter library that holds
# it is not rebuilt afterwards. Refuse a build that reports something else
# than the current source would.
version="$("$ROOT/tools/version.sh")"
case "$variant" in debug-*) version="$version-debug" ;; esac
bin="${hex%.hex}.bin"
# (no grep -q: it would end the pipe early and fail it under pipefail)
if [ -f "$bin" ] && ! strings -a "$bin" | grep -x -F -- "$version" > /dev/null; then
	echo "build/$variant does not report version $version: rebuild it with 'west build -p always ...'" >&2
	exit 1
fi
echo "Version: $version"

command -v JLinkExe >/dev/null || { echo "JLinkExe not in PATH (source env.sh?)" >&2; exit 1; }

script="$(mktemp)"
log="$(mktemp)"
trap 'rm -f "$script" "$log"' EXIT

cat > "$script" <<EOF
connect
mem32 0x10000060 2
loadfile $hex
r
g
exit
EOF

if ! JLinkExe "${jlink_opts[@]}" -device nRF52840_xxAA -if SWD -speed 4000 \
	-autoconnect 1 -NoGui 1 -ExitOnError 1 -CommandFile "$script" > "$log" 2>&1; then
	grep -v '^$' "$log" | tail -15 >&2
	echo "flashing failed" >&2
	exit 1
fi

read -r id0 id1 < <(awk '/^10000060 = /{print $3, $4}' "$log")
[ -n "${id0:-}" ] && [ -n "${id1:-}" ] || { cat "$log" >&2; echo "could not read the chip ID" >&2; exit 1; }
grep 'Flash download: Bank 0' "$log" | grep -qv 'Skipped' && echo "Flashed $variant firmware." \
	|| echo "Flash contents were already up to date ($variant firmware)."

echo
if [ "$variant" = sensor ]; then
	python3 "$ROOT/tools/pairing_code.py" --sensor "0x$id0" "0x$id1"
else
	python3 "$ROOT/tools/pairing_code.py" "0x$id0" "0x$id1"
fi
