#!/usr/bin/env bash
#
# Print the firmware version a build of the current source reports to the
# controller:
#
#   0.5.2+0                  the commit tagged v0.5.2, nothing changed: a release
#   0.5.2+1a2b3c4            any other commit
#   0.5.2+1a2b3c4-dirty      with uncommitted changes
#
# The number comes from the file VERSION. Used by Kconfig (the version is
# fixed when a build directory is configured) and by tools/flash.sh.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

number="$(awk -F' *= *' '
	$1 == "VERSION_MAJOR" { major = $2 } $1 == "VERSION_MINOR" { minor = $2 }
	$1 == "PATCHLEVEL" { patch = $2 }
	END { printf "%d.%d.%d", major, minor, patch }' "$ROOT/VERSION")"

if ! hash="$(git -C "$ROOT" rev-parse --short=7 HEAD 2>/dev/null)"; then
	echo "$number+unknown"
	exit 0
fi

dirty=
[ -z "$(git -C "$ROOT" status --porcelain 2>/dev/null)" ] || dirty=-dirty

if [ -z "$dirty" ] && [ "$(git -C "$ROOT" tag --points-at HEAD --list "v$number")" = "v$number" ]; then
	echo "$number+0"
else
	echo "$number+$hash$dirty"
fi
