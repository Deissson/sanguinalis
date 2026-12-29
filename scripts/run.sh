#!/bin/sh
# scripts/run.sh [kernel command line]   (default: /bin/sh /etc/rc); env: MEM, CPU, LIMIT seconds, QEMU_ARGS
# Exit status is the init program's status (99 = kernel panic, 124 = timeout).
set -u
. "$(dirname "$0")/env.sh"
[ $# -gt 0 ] || set -- /bin/sh /etc/rc
initrd=; [ -f "$R/build/ramfs.img" ] && initrd="-initrd $R/build/ramfs.img"
export LD_LIBRARY_PATH=$QEMU_LIBS QEMU_MODULE_DIR=$T/qemu/usr/lib/x86_64-linux-gnu/qemu
# shellcheck disable=SC2086
timeout "${LIMIT:-30}" "$T/qemu/usr/bin/qemu-system-x86_64" -L "$T/qemu/usr/share/qemu" -L "$T/qemu/usr/share/seabios" \
	-cpu "${CPU:-qemu64}" -m "${MEM:-128}" -display none -monitor none -serial stdio -no-reboot -net none \
	-device isa-debug-exit,iobase=0xf4,iosize=1 -kernel "$R/build/kernel.elf" $initrd -append "$*" ${QEMU_ARGS:-}
rc=$?
[ $rc -eq 124 ] && exit 124
exit $((rc >> 1))
