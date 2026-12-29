#!/bin/sh
# Build the native userland, then the kernel and boot image of both variants (at the same time), or with an argument
# of 0 or 1 of that SANGUINALIS_COMPAT_FREEBSD setting only.
set -eu
cd "$(dirname "$0")"
[ ../.toolchain/freebsd/bin/abi -nt ../tests/abi.c ] && [ ../.toolchain/freebsd/bin/dyn -nt ../tests/dyn.c ] && [ ../.toolchain/freebsd/bin/thr -nt ../tests/thr.c ] || ./fixtures.sh
./sysroot.sh
one() { export SANGUINALIS_COMPAT_FREEBSD=$1; ./build.sh; ./image.sh; }
[ $# = 0 ] || { one "$1"; exit; }
one 1 & a=$!
one 0 & b=$!
rc=0; wait $a || rc=1; wait $b || rc=1
exit $rc
