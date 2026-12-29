# Sourced by the other scripts: puts the repo-local toolchain on PATH.
R=${R:-$(cd "$(dirname "$0")/.." && pwd)}
T=$R/.toolchain
export PATH="$T/blood:$PATH" XDG_CACHE_HOME="$T/cache"
QEMU_LIBS=$T/qemu/usr/lib/x86_64-linux-gnu:$T/qemu/lib/x86_64-linux-gnu
