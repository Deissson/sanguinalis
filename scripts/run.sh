#!/bin/sh
# scripts/run.sh [kernel command line]   (default: /bin/sh /etc/rc)
# env: MEM MiB, CPU, LIMIT seconds, MACHINE (more -machine options), QEMU_ARGS; UEFI=1 boots through OVMF and Limine instead of `-kernel`;
# USB=image boots that whole-disk image the same way and lets the machine write to it.
# Exit status is the init program's status (99 = kernel panic, 124 = timeout).
set -u
. "$(dirname "$0")/env.sh"
[ $# -gt 0 ] || set -- /bin/sh /etc/rc
if [ "${UEFI:-0}" = 1 ] || [ -n "${USB:-}" ]; then
	tmp=$(mktemp -d "$R/build/uefi.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
	[ -n "${USB:-}" ] || "$R/scripts/esp.sh" "$tmp/esp.img" "$*" || exit 97
	cp "$T/tools3/usr/share/OVMF/OVMF_VARS_4M.fd" "$tmp/vars.fd"
	set -- -drive "if=pflash,format=raw,readonly=on,file=$T/tools3/usr/share/OVMF/OVMF_CODE_4M.fd" \
		-drive "if=pflash,format=raw,file=$tmp/vars.fd" -device qemu-xhci,id=boot \
		-drive "if=none,id=esp,format=raw,file=${USB:-$tmp/esp.img}" -device usb-storage,bus=boot.0,drive=esp,bootindex=0
else
	set -- -kernel "$K/kernel.elf" -initrd "$K/ramfs.img" -append "$*"
fi
export LD_LIBRARY_PATH=$QEMU_LIBS QEMU_MODULE_DIR=$T/qemu/usr/lib/x86_64-linux-gnu/qemu
# shellcheck disable=SC2086
timeout "${LIMIT:-30}" "$T/qemu/usr/bin/qemu-system-x86_64" -L "$T/qemu/usr/share/qemu" -L "$T/qemu/usr/share/seabios" \
	-machine "q35,memory-backend=ram${MACHINE:+,$MACHINE}" -object "memory-backend-ram,id=ram,size=${MEM:-128}M,reserve=off" \
	-cpu "${CPU:-qemu64}" -m "${MEM:-128}" -display none -monitor none -serial stdio -no-reboot -net none \
	-device isa-debug-exit,iobase=0xf4,iosize=1 "$@" ${QEMU_ARGS:-}
rc=$?
[ $rc -eq 124 ] && exit 124
exit $((rc >> 1))
