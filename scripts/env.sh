# Sourced by the other scripts: puts the repo-local toolchain on PATH and picks the build variant.
R=${R:-$(cd "$(dirname "$0")/.." && pwd)}
T=$R/.toolchain
export PATH="$T/blood:$PATH" XDG_CACHE_HOME="$T/cache"
QEMU_LIBS=$T/qemu/usr/lib/x86_64-linux-gnu:$T/qemu/lib/x86_64-linux-gnu
# Kernel, map and boot image of this variant: build/native (default) or build/freebsd.
if [ "${SANGUINALIS_COMPAT_FREEBSD:-0}" = 1 ]; then K=$R/build/freebsd; else K=$R/build/native; fi
