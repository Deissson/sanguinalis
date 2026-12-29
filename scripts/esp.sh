#!/bin/sh
# EFI system partition image: Limine, the kernel and the boot image. Usage: esp.sh OUT [kernel command line]
set -eu
. "$(dirname "$0")/env.sh"
out=$1; shift
P=$T/tools3/usr; export LD_LIBRARY_PATH=$P/lib/x86_64-linux-gnu MTOOLS_SKIP_CHECK=1
size=$(($(stat -c %s "$K/ramfs.img") / 1048576 + 40)) # MiB; FAT32 needs at least 33
rm -f "$out"; truncate -s ${size}M "$out"
"$P/bin/mformat" -i "$out" -F -v SANGUINALIS ::
"$P/bin/mmd" -i "$out" ::/EFI ::/EFI/BOOT ::/boot
printf 'timeout: 0\nserial: yes\nquiet: yes\n/Sanguinalis\n    protocol: limine\n    path: boot():/boot/kernel.elf\n    module_path: boot():/boot/ramfs.img\n    cmdline: %s\n' "$*" >"$K/limine.conf"
"$P/bin/mcopy" -i "$out" "$T/limine/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
"$P/bin/mcopy" -i "$out" "$K/limine.conf" ::/boot/limine.conf
"$P/bin/mcopy" -i "$out" "$K/kernel.elf" "$K/ramfs.img" ::/boot/
