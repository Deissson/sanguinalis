#!/bin/sh
# Build the native userland, then the kernel and boot image of both variants (at the same time).
set -eu
cd "$(dirname "$0")"
[ ../.toolchain/freebsd/bin/abi -nt ../tests/abi.c ] && [ ../.toolchain/freebsd/bin/dyn -nt ../tests/dyn.c ] && [ ../.toolchain/freebsd/bin/thr -nt ../tests/thr.c ] || ./fixtures.sh
./sysroot.sh
one() { export SANGUINALIS_COMPAT_FREEBSD=$1; ./build.sh; ./image.sh; }
one 1 & a=$!
one 0 & b=$!
rc=0; wait $a || rc=1; wait $b || rc=1
exit $rc
