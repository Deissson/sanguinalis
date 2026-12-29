#!/bin/sh
# Build ramfs.img for the current variant: the native userland, plus /compat/freebsd when that ABI is on.
set -eu
. "$(dirname "$0")/env.sh"
U=$R/build/user; B=$T/freebsd/bin; F=compat/freebsd
mkdir -p "$K"
set -- tmp= etc/motd="$R/rootfs/etc/motd" etc/rc="$R/rootfs/etc/rc" bin/sh="$U/sh" bin/desktop="$U/desktop" bin/abi="$U/abi" bin/stress="$U/stress" bin/kms="$U/kms" bin/gpu="$U/gpu" \
	etc/rc.desktop="$R/rootfs/etc/rc.desktop" etc/rc.audio="$R/rootfs/etc/rc.audio" etc/rc.net="$R/rootfs/etc/rc.net" etc/rc.gpu="$R/rootfs/etc/rc.gpu" etc/rc.disk1="$R/rootfs/etc/rc.disk1" etc/rc.disk2="$R/rootfs/etc/rc.disk2"
for t in echo cat ls pwd uname wc kill mkdir rm mv cp sync sleep true false cmp events tone rec poweroff reboot; do set -- "$@" "bin/$t=$U/box"; done
for t in ifconfig dhcp ping host fetch httpd; do set -- "$@" "bin/$t=$U/net"; done
if [ "${SANGUINALIS_COMPAT_FREEBSD:-0}" = 1 ]; then
	set -- "$@" "etc/rc.freebsd=$R/rootfs/etc/rc.freebsd" "etc/rc.pipe=$R/rootfs/etc/rc.pipe" "etc/rc.dyn=$R/rootfs/etc/rc.dyn" "$F/usr/sbin/nologin=$B/nologin"
	for f in echo cat ls sh pwd uname abi; do set -- "$@" "$F/static/$f=$B/$f"; done
	set -- "$@" "$F/static/dyn=$B/dyn" "$F/static/thr=$B/thr"
	for f in bin/echo bin/cat bin/ls bin/sh bin/pwd usr/bin/env libexec/ld-elf.so.1 lib/libc.so.7 lib/libsys.so.7 lib/libthr.so.3 \
		lib/libm.so.5 lib/libutil.so.10 lib/libedit.so.8 lib/libtinfow.so.9; do set -- "$@" "$F/$f=$T/freebsd/rel/$f"; done
fi
exec python3 "$R/scripts/mkramfs.py" "$K/ramfs.img" "$@"
