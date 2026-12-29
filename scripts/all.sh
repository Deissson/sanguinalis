#!/bin/sh
# Build the native userland, then the kernel and boot image of both variants.
set -eu
cd "$(dirname "$0")"
./sysroot.sh
for v in 1 0; do export SANGUINALIS_COMPAT_FREEBSD=$v; ./build.sh; ./image.sh; done
