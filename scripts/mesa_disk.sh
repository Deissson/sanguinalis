#!/bin/sh
# mesa_disk.sh OUT [MIB]: an ext2 data partition with Mesa, its base-system libraries and the test client.
set -eu
. "$(dirname "$0")/env.sh"
out=$1 mib=${2:-64}
tmp=$(mktemp -d "$R/build/mesadisk.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/mesa/lib" "$tmp/mesa/bin"
M=$T/mesa/root/data/mesa
for f in "$M"/lib/*.so*; do # one file per soname: the file system driver has no symbolic links
	[ -L "$f" ] || { so=$(llvm-readelf -d "$f" | sed -n 's/.*soname: \[\(.*\)\]/\1/p'); llvm-strip --strip-unneeded "$f" -o "$tmp/mesa/lib/${so:-${f##*/}}"; }
done
cp -R "$M/lib/gbm" "$tmp/mesa/lib/gbm"
cp "$M/bin/gl" "$tmp/mesa/bin/gl"
for f in libc++.so.1 libcxxrt.so.1 libz.so.6 libelf.so.2 libgcc_s.so.1; do cp "$T/freebsd/rel/lib/$f" "$tmp/mesa/lib/"; done
rm -f "$out"; truncate -s "${mib}M" "$out"
PATH=$PATH:/sbin:/usr/sbin mkfs.ext2 -q -F -b 4096 -I 256 -m 0 -O none,filetype,sparse_super,large_file -L sanguinalis -d "$tmp" "$out"
