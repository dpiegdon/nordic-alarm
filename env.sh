# Build environment. Source it from anywhere:  . path/to/matter-ntw/env.sh
# Created by ./bootstrap.sh; everything it points to lives inside this
# repository (deps/, .venv/) and is not tracked by git.

_ntw_root="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"

if [ ! -x "$_ntw_root/.venv/bin/west" ]; then
	echo "matter-ntw: run ./bootstrap.sh first" >&2
else
	. "$_ntw_root/.venv/bin/activate"
	export PATH="$_ntw_root/deps/tools/gn:$PATH"
	# Optional: SEGGER J-Link tools, if unpacked to deps/tools/jlink
	[ -d "$_ntw_root/deps/tools/jlink" ] && export PATH="$_ntw_root/deps/tools/jlink:$PATH"
	export ZEPHYR_SDK_INSTALL_DIR="$_ntw_root/deps/toolchain/zephyr-sdk-1.0.1"
	export ZEPHYR_BASE="$_ntw_root/deps/zephyr"
fi
unset _ntw_root
