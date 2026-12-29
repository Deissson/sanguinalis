#!/bin/sh
# Build build/ramfs.img: rootfs/ plus the static FreeBSD programs.
set -eu
. "$(dirname "$0")/env.sh"
B=$T/freebsd/bin
exec python3 "$R/scripts/mkramfs.py" "$R/build/ramfs.img" tmp= etc/motd="$R/rootfs/etc/motd" etc/rc="$R/rootfs/etc/rc" \
	usr/sbin/nologin="$B/nologin" $(for f in echo cat ls sh pwd uname abi; do echo "bin/$f=$B/$f"; done)
