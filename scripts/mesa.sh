#!/bin/sh
# Cross-build libdrm and Mesa for the FreeBSD personality: GBM, EGL and OpenGL ES over /dev/dri, with the software
# rasteriser and, with MESA_AMD=1, radeonsi (which compiles shaders with ACO, so no LLVM is needed).
# Result: .toolchain/mesa/root/data/mesa, to be copied to /data/mesa. Needs setup.sh first. Takes a few minutes; does nothing when it is up to date.
set -eu
. "$(dirname "$0")/env.sh"
M=$T/mesa; S=$T/freebsd/sysroot; D=$M/src
MESA=25.2.8 DRM=2.4.125 AMD=${MESA_AMD:-1}
OUT=$M/root/data/mesa; [ "$AMD" = 1 ] && B=$M/amd || B=$M/soft
mkdir -p "$M/bin" "$M/pc" "$D"
get() { # path in the Ubuntu archive, sha256, directory it unpacks to
	[ -d "$D/$3" ] && return
	f=$T/dl/${1##*/}
	[ -s "$f" ] || curl -fsSL "http://archive.ubuntu.com/ubuntu/pool/main/$1" -o "$f"
	echo "$2  $f" | sha256sum -c && tar xJf "$f" -C "$D"
}
get m/mesa/mesa_$MESA.orig.tar.xz 097842f3e49d996868b38688db87b006f7d4541e93ce86d2f341d8b3e7be7c93 mesa-$MESA
get libd/libdrm/libdrm_$DRM.orig.tar.xz d4bae92797a50f81a93524762e0410a49cd84cfa0f997795bc0172ac8fb1d96a libdrm-$DRM
[ -d "$T/py/mesonbuild" ] || python3 -m pip install -q --target "$T/py" meson==1.8.2 mako==1.3.10 packaging==25.0 pyyaml==6.0.2
if [ ! -x "$T/tools4/usr/bin/glslangValidator" ]; then
	mkdir -p "$T/debs4" "$T/tools4"
	(cd "$T/debs4" && apt-get -o Dir::State="$T/apt/state" -o Dir::State::status=/var/lib/dpkg/status -o Dir::Cache="$T/apt/cache" \
		-o APT::Sandbox::User=root download flex glslang-tools)
	for d in "$T"/debs4/*.deb; do dpkg -x "$d" "$T/tools4"; done
fi
export PYTHONPATH="$T/py" PATH="$M/bin:$T/tools4/usr/bin:$PATH" M4=m4 BISON_PKGDATADIR=/usr/share/bison
for c in clang clang++; do # one word per tool keeps the cross file simple
	printf '#!/bin/sh\nexec /usr/bin/%s --target=x86_64-unknown-freebsd15.0 --sysroot=%s %s "$@"\n' $c "$S" \
		"$([ $c = clang ] || echo -stdlib=libc++)" >"$M/bin/fbsd-$c"
done
printf '#!/bin/sh\nexec %s/tools4/usr/bin/flex "$@"\n' "$T" >"$M/bin/flex"
printf '#!/bin/sh\nexec python3 "%s/py/bin/meson" "$@"\n' "$T" >"$M/bin/meson"
printf '#!/bin/sh\nPKG_CONFIG_LIBDIR=%s:%s/libdata/pkgconfig PKG_CONFIG_PATH= exec /usr/bin/pkg-config --define-variable=prefix=%s "$@"\n' "$M/pc" "$OUT" "$OUT" >"$M/bin/fbsd-pkg-config"
chmod +x "$M"/bin/*
pc() { printf 'Name: %s\nDescription: base system\nVersion: %s\nLibs: %s\n' "$1" "$2" "$3" >"$M/pc/$1.pc"; }
pc zlib 1.3.1 "$S/usr/lib/libz.so"; pc libelf 0.8.13 "$S/usr/lib/libelf.so" # paths, or meson picks the static ones
cat >"$M/cross.ini" <<END
[binaries]
c = 'fbsd-clang'
cpp = 'fbsd-clang++'
ar = 'llvm-ar'
strip = 'llvm-strip'
pkg-config = 'fbsd-pkg-config'
[built-in options]
c_link_args = ['-fuse-ld=lld', '-Wl,-rpath,/data/mesa/lib']
cpp_link_args = ['-fuse-ld=lld', '-Wl,-rpath,/data/mesa/lib']
[host_machine]
system = 'freebsd'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
END
if [ ! -e "$OUT/lib/libdrm.so" ]; then
	meson setup --reconfigure "$M/drm" "$D/libdrm-$DRM" --cross-file "$M/cross.ini" --prefix /data/mesa --libdir lib --buildtype release \
		-Dintel=disabled -Dradeon=disabled -Dnouveau=disabled -Dvmwgfx=disabled -Damdgpu=enabled -Dcairo-tests=disabled -Dman-pages=disabled \
		-Dvalgrind=disabled -Dtests=false >"$M/drm.log" 2>&1 || { tail -30 "$M/drm.log"; exit 1; }
	DESTDIR=$M/root ninja -C "$M/drm" install >>"$M/drm.log" 2>&1 || { tail -30 "$M/drm.log"; exit 1; }
fi
drivers=softpipe; [ "$AMD" = 0 ] || drivers=softpipe,radeonsi
[ -e "$B/build.ninja" ] || meson setup "$B" "$D/mesa-$MESA" --cross-file "$M/cross.ini" --prefix /data/mesa --libdir lib --buildtype release \
	-Dplatforms= -Dgallium-drivers=$drivers -Dvulkan-drivers= -Dllvm=disabled -Damd-use-llvm=false -Dglx=disabled -Degl=enabled -Dgbm=enabled \
	-Dopengl=true -Dgles1=disabled -Dgles2=enabled -Dshader-cache=disabled -Dxmlconfig=disabled -Dexpat=disabled -Dzstd=disabled \
	-Dlibunwind=disabled -Dlmsensors=disabled -Dvalgrind=disabled -Dgallium-va=disabled -Dvideo-codecs= -Dbuild-tests=false -Dglvnd=disabled \
	-Dcpp_rtti=false -Dintel-rt=disabled -Dmicrosoft-clc=disabled -Dc_args=-Wno-error -Dcpp_args=-Wno-error >"$B.log" 2>&1 || { tail -40 "$B.log"; exit 1; }
DESTDIR=$M/root ninja -C "$B" install >>"$B.log" 2>&1 || { grep -E 'error|FAILED' -A6 "$B.log" | tail -60; exit 1; }
ls -l "$OUT/lib"
# the test client
mkdir -p "$OUT/bin"
fbsd-clang -O2 -Wall -I"$OUT/include" -I"$OUT/include/libdrm" "$R/tests/gl.c" -fuse-ld=lld -Wl,-s,-rpath,/data/mesa/lib,--allow-shlib-undefined \
	-L"$OUT/lib" -lEGL -lGLESv2 -lgbm -ldrm -lm -o "$OUT/bin/gl"
