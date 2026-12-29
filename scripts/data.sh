#!/bin/sh
# data.sh OUT MIB [mesa] [firmware]: an ext2 partition for /data, empty or with Mesa (its libraries, base-system
# libraries and test client, from mesa.sh) and the RX 6700's firmware (from firmware.sh).
set -eu
. "$(dirname "$0")/env.sh"
out=$1 mib=$2; shift 2
tmp=$(mktemp -d "$R/build/data.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
for what; do
	case $what in
	mesa)
		mkdir -p "$tmp/mesa/lib" "$tmp/mesa/bin"
		M=$T/mesa/root/data/mesa
		for f in "$M"/lib/*.so*; do # one file per soname: the file system driver has no symbolic links
			[ -L "$f" ] || { so=$(llvm-readelf -d "$f" | sed -n 's/.*soname: \[\(.*\)\]/\1/p'); llvm-strip --strip-unneeded "$f" -o "$tmp/mesa/lib/${so:-${f##*/}}"; }
		done
		cp -R "$M/lib/gbm" "$tmp/mesa/lib/gbm"
		cp "$M/bin/gl" "$tmp/mesa/bin/gl"
		for f in libc++.so.1 libcxxrt.so.1 libz.so.6 libelf.so.2 libgcc_s.so.1; do cp "$T/freebsd/rel/lib/$f" "$tmp/mesa/lib/"; done ;;
	firmware) mkdir -p "$tmp/firmware"; cp -R "$T/fw/navi22" "$tmp/firmware/amdgpu" ;;
	*) echo "data.sh: unknown content $what" >&2; exit 2 ;;
	esac
done
rm -f "$out"; truncate -s "${mib}M" "$out"
# the features kernel/ext2.blood implements, and no others
PATH=$PATH:/sbin:/usr/sbin mkfs.ext2 -q -F -b 4096 -I 256 -m 0 -O none,filetype,sparse_super,large_file -L sanguinalis -d "$tmp" "$out"
