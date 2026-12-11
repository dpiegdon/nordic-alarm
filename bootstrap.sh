#!/usr/bin/env bash
#
# Sets up everything needed to build the firmware, inside this repository:
#
#   .venv/                    Python environment with west and the build tools
#   .west/                    west configuration (this repository is the workspace)
#   deps/                     nRF Connect SDK, Zephyr, Matter SDK, ... (west update)
#   deps/toolchain/           Zephyr SDK (arm-zephyr-eabi compiler)
#   deps/tools/gn/            gn, in the version the Matter SDK pins
#
# None of that is tracked by git. Needs about 6 GB of disk and git, python3
# (with venv), cmake, curl and unzip on a x86-64 Linux host. Safe to run again:
# finished steps are skipped, `west update` brings deps/ in line with west.yml.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"

ZEPHYR_SDK_VERSION=1.0.1
# From deps/modules/lib/matter/scripts/setup/pigweed.json. Newer gn releases
# reject the Matter SDK's build files.
GN_REVISION=97b68a0bb62b7528bc3491c7949d6804223c2b82

step() { printf '\n== %s\n' "$*"; }

for tool in git python3 cmake curl unzip; do
	command -v "$tool" >/dev/null || { echo "missing: $tool" >&2; exit 1; }
done

step "Python environment (.venv)"
[ -x .venv/bin/python ] || python3 -m venv .venv
. .venv/bin/activate
pip -q install --upgrade pip
pip -q install west ninja

step "west workspace (.west)"
if [ ! -f .west/config ]; then
	# `west init -l` cannot make a repository its own workspace, so the
	# configuration is written directly.
	mkdir -p .west
	printf '[manifest]\npath = .\nfile = west.yml\n\n[zephyr]\nbase = deps/zephyr\n' > .west/config
fi

step "SDK sources (deps/), several GB on the first run"
west update --narrow -o=--depth=1

step "Python packages of the SDK"
pip -q install \
	-r deps/zephyr/scripts/requirements-base.txt \
	-r deps/nrf/scripts/requirements-build.txt \
	-r deps/modules/lib/matter/scripts/setup/requirements.build.txt \
	-r deps/modules/lib/matter/scripts/setup/requirements.nrfconnect.txt

step "Compiler (deps/toolchain)"
if [ ! -d "deps/toolchain/zephyr-sdk-$ZEPHYR_SDK_VERSION" ]; then
	west sdk install --version "$ZEPHYR_SDK_VERSION" -t arm-zephyr-eabi -H \
		-d "$ROOT/deps/toolchain/zephyr-sdk-$ZEPHYR_SDK_VERSION"
fi

step "gn (deps/tools/gn)"
if [ ! -x deps/tools/gn/gn ]; then
	mkdir -p deps/tools/gn
	curl -fsSL -o deps/tools/gn/gn.zip \
		"https://chrome-infra-packages.appspot.com/dl/gn/gn/linux-amd64/+/git_revision:$GN_REVISION"
	unzip -q -o deps/tools/gn/gn.zip gn -d deps/tools/gn
	rm deps/tools/gn/gn.zip
	chmod +x deps/tools/gn/gn
fi

cat <<'EOF'

Done. To build:

    . ./env.sh
    west build -b ntw/nrf52840        --sysbuild -d build/full   .
    west build -b ntw/nrf52840/sensor --sysbuild -d build/sensor .
EOF
