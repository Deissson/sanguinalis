#!/bin/sh
# Fetch AMD's firmware for Navi 22 (RX 6700) into .toolchain/fw/navi22, with its licence. The files are AMD's and not
# free software, so they are not part of this repository. The download is Ubuntu's whole firmware package (475 MB).
set -eu
. "$(dirname "$0")/env.sh"
out=$T/fw/navi22
[ -s "$out/LICENSE" ] && { echo "firmware ready: $out"; exit; }
mkdir -p "$T/dl" "$T/fw"
f=$T/dl/linux-firmware_20240318.git3b128b60-0ubuntu2_amd64.deb
[ -s "$f" ] || { curl -fSL "http://archive.ubuntu.com/ubuntu/pool/main/l/linux-firmware/${f##*/}" -o "$f.part" && mv "$f.part" "$f"; }
echo "7b2d9bdf5a4b494d6200f6b925508530f6c8e67ee6e2e4d5dcd79b8d2f281f5f  $f" | sha256sum -c
[ -d "$T/py/zstandard" ] || python3 -m pip install -q --target "$T/py" zstandard
tmp=$(mktemp -d "$T/fw/new.XXXXXX"); trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/in" "$tmp/out"
dpkg-deb --fsys-tarfile "$f" | tar xf - -C "$tmp/in" --wildcards './lib/firmware/amdgpu/navy_flounder_*' ./usr/share/doc/linux-firmware/licenses/LICENSE.amdgpu.gz
gzip -dc "$tmp/in/usr/share/doc/linux-firmware/licenses/LICENSE.amdgpu.gz" >"$tmp/out/LICENSE"
python3 -I - "$T/py" "$tmp/in/lib/firmware/amdgpu" "$tmp/out" <<'PY'
import sys
sys.path.insert(0, sys.argv[1])
import zstandard
for n in "sos smc sdma ce pfp me mec rlc".split():  # the ones kernel/gpu.blood loads
    d = open(f"{sys.argv[2]}/navy_flounder_{n}.bin.zst", "rb").read()
    open(f"{sys.argv[3]}/navy_flounder_{n}.bin", "wb").write(zstandard.ZstdDecompressor().decompressobj().decompress(d))
PY
rm -rf "$out"; mv "$tmp/out" "$out"
echo "firmware ready: $out"
