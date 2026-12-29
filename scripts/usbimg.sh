#!/bin/sh
# Whole-disk image: GPT with an EFI system partition (Limine, kernel, read-only system) and a persistent ext2
# partition for /data. Usage: usbimg.sh OUT DATA_MIB [kernel command line]
set -eu
. "$(dirname "$0")/env.sh"
out=$1 data=$2; shift 2
tmp=$(mktemp -d "$K/img.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
"$R/scripts/esp.sh" "$tmp/esp" "$*"
truncate -s "${data}M" "$tmp/data"
# the features kernel/ext2.blood implements, and no others
PATH=$PATH:/sbin:/usr/sbin mkfs.ext2 -q -F -b 4096 -I 256 -m 0 -O none,filetype,sparse_super,large_file -L sanguinalis "$tmp/data"
esp=$(($(stat -c %s "$tmp/esp") / 512)); size=$((data * 2048))
rm -f "$out"; truncate -s $(((2048 + esp + size + 2048) * 512)) "$out"
LD_LIBRARY_PATH=$T/tools3/usr/lib/x86_64-linux-gnu "$T/tools3/usr/sbin/sfdisk" -q "$out" <<-END
	label: gpt
	start=2048, size=$esp, type=uefi, name="sanguinalis-esp"
	start=$((2048 + esp)), size=$size, type=linux, name="sanguinalis-data"
END
dd if="$tmp/esp" of="$out" bs=1M seek=1 conv=notrunc,sparse status=none
dd if="$tmp/data" of="$out" bs=512 seek=$((2048 + esp)) conv=notrunc,sparse status=none
echo "$out: $(stat -c %s "$out") bytes"
