#!/bin/sh
# Fetch the pinned toolchain and FreeBSD fixtures into .toolchain/ (gitignored). Installs nothing on the
# host. Host needs: clang/lld/llvm 16+, git, curl, python3, and (Debian/Ubuntu) apt-get + dpkg.
set -eu
. "$(dirname "$0")/env.sh"
mkdir -p "$T/dl" "$T/freebsd" && cd "$T"

BLOOD=0.0.25
if [ ! -x blood/blood ]; then
	a=blood-$BLOOD-linux-x86_64.tar.gz
	curl -fsSL "https://github.com/anomalyco/blood/releases/download/v$BLOOD/$a" -o "dl/$a"
	echo "0c5e90877eda2a174500dbe02f37b35b0c5e771a7e60919b3eb42cb517fd7e84  dl/$a" | sha256sum -c
	mkdir -p blood && tar xzf "dl/$a" -C blood
fi

O="-o Dir::State=$T/apt/state -o Dir::State::status=/var/lib/dpkg/status -o Dir::Cache=$T/apt/cache -o APT::Sandbox::User=root"
index() { [ -d apt/state ] || { mkdir -p apt/state/lists/partial apt/cache/archives/partial; apt-get $O update >/dev/null; }; }
if [ ! -x qemu/usr/bin/qemu-system-x86_64 ]; then # Ubuntu packages, unpacked rather than installed
	mkdir -p debs qemu; index
	(cd debs && apt-get $O download $(apt-get $O -s install --no-install-recommends qemu-system-x86 | awk '/^Inst/{print $2}'))
	for d in debs/*.deb; do dpkg -x "$d" qemu; done
fi

if [ ! -x tools3/usr/sbin/sfdisk ]; then # UEFI firmware for QEMU and disk-image tools
	mkdir -p debs3 tools3; index
	(cd debs3 && apt-get $O download ovmf mtools fdisk libfdisk1 parted libparted2t64 dosfstools meson)
	for d in debs3/*.deb; do dpkg -x "$d" tools3; done
fi
if [ ! -s limine/BOOTX64.EFI ]; then
	git clone -q --depth 1 -b v9.6.7-binary https://github.com/limine-bootloader/limine limine
	echo "c1d6c34cf827e0c5cb0f3546d2db8568dd29aae26833a6332db5532b823503c3  limine/BOOTX64.EFI" | sha256sum -c
fi

blob() { # image layer-digest output: official FreeBSD images on Docker Hub
	[ -s "$3" ] || curl -fsSL -H "Authorization: Bearer $(curl -fsS "https://auth.docker.io/token?service=registry.docker.io&scope=repository:$1:pull" |
		python3 -Ic 'import sys,json;print(json.load(sys.stdin)["token"])')" "https://registry-1.docker.io/v2/$1/blobs/sha256:$2" -o "$3"
	echo "$2  $3" | sha256sum -c
}
# Unmodified files of the 15.0 amd64 release used by the boot image.
FBSD_FILES="usr/sbin/nologin bin usr/bin/env libexec/ld-elf.so.1 lib/libc.so.7 lib/libsys.so.7 lib/libthr.so.3 lib/libm.so.5
 lib/libutil.so.10 lib/libedit.so.8 lib/libtinfow.so.9 lib/libgcc_s.so.1 lib/libc++.so.1 lib/libcxxrt.so.1 lib/libz.so.6 lib/libelf.so.2"
if [ ! -d freebsd/sysroot/usr/lib ] || [ ! -e freebsd/rel/libexec/ld-elf.so.1 ]; then
	blob freebsd/freebsd-notoolchain 61a187f008e6a80d7d6d62af1e5b1f86d514c15ca243c33568f5eb29ff389193 dl/fbsd-base.tgz
	blob freebsd/freebsd-toolchain 10769504cceb4e7490f1f61d312cb534b232142888ac9d285402b75c075c1c5c dl/fbsd-toolchain.tgz
	mkdir -p freebsd/rel freebsd/sysroot
	tar xzf dl/fbsd-base.tgz -C freebsd/rel --no-same-owner $FBSD_FILES 2>/dev/null
	tar xzf dl/fbsd-toolchain.tgz -C freebsd/sysroot --no-same-owner usr/include usr/lib 2>/dev/null
	ln -sfn ../rel/lib freebsd/sysroot/lib # the shared libraries behind usr/lib/*.so
fi
if [ ! -d freebsd/src ]; then
	git clone -q --depth 1 --filter=blob:none --sparse -b release/15.0.0 https://github.com/freebsd/freebsd-src freebsd/src
	git -C freebsd/src sparse-checkout set bin/echo bin/ls bin/sh bin/cat bin/kill bin/test bin/pwd usr.bin/printf usr.bin/uname sys/kern sys/sys sys/x86/include
fi
"$R/scripts/fixtures.sh"
echo "toolchain ready: $T"
