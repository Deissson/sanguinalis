#!/bin/sh
# Build ramfs.img for the current variant: the native userland, plus /compat/freebsd when that ABI is on.
set -eu
. "$(dirname "$0")/env.sh"
U=$R/build/user; B=$T/freebsd/bin; F=compat/freebsd
mkdir -p "$K"
set -- tmp= etc/motd="$R/rootfs/etc/motd" etc/rc="$R/rootfs/etc/rc" bin/sh="$U/sh" bin/abi="$U/abi"
for t in echo cat ls pwd uname wc kill mkdir rm mv cp sync sleep true false; do set -- "$@" "bin/$t=$U/box"; done
if [ "${SANGUINALIS_COMPAT_FREEBSD:-0}" = 1 ]; then
	set -- "$@" "etc/rc.freebsd=$R/rootfs/etc/rc.freebsd" "$F/usr/sbin/nologin=$B/nologin"
	for f in echo cat ls sh pwd uname abi; do set -- "$@" "$F/bin/$f=$B/$f"; done
fi
exec python3 "$R/scripts/mkramfs.py" "$K/ramfs.img" "$@"
