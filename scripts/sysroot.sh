#!/bin/sh
# Build the native sysroot (build/sysroot) and userland (build/user).
#   build/sysroot/usr/include, usr/lib/{crt0.o,libc.a}
#   build/sysroot/bin/x86_64-unknown-sanguinalis-cc   clang/lld driver: compiles, links statically, brands
set -eu
. "$(dirname "$0")/env.sh"
S=$R/build/sysroot; U=$R/build/user
mkdir -p "$S/bin" "$S/usr/lib" "$U/obj"
rm -rf "$S/usr/include"; cp -R "$R/user/include" "$S/usr/include"
CC=$S/bin/x86_64-unknown-sanguinalis-cc
cat >"$CC" <<'CC'
#!/bin/sh
# cc for the native target. With -c it only compiles; otherwise it links a static ET_EXEC with crt0 and libc
# and brands it (EI_OSABI = 'S'), as brandelf(1) does for BSD.
set -eu
S=$(cd "$(dirname "$0")/.." && pwd)
F="--target=x86_64-unknown-sanguinalis -D__sanguinalis__ -std=gnu17 -Oz -flto -ffreestanding -fno-pic -mno-red-zone
 -fno-stack-protector -fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections -isystem $S/usr/include"
out=a.out; link=1; objs=; flags=; srcs=; libs=; tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
while [ $# -gt 0 ]; do
	case $1 in -c) link= ;; -o) out=$2; shift ;; *.c | *.S) srcs="$srcs $1" ;; *.o | *.a) objs="$objs $1" ;; -l* | -L*) libs="$libs $1" ;; *) flags="$flags $1" ;; esac
	shift
done
[ -n "$link" ] || exec clang $F $flags -c $srcs -o "$out"
for s in $srcs; do o=$tmp/$(echo "$s" | tr / _).o; clang $F $flags -c "$s" -o "$o"; objs="$objs $o"; done
ld.lld -static -z noexecstack -z max-page-size=4096 -z separate-loadable-segments --build-id=none --gc-sections --icf=all -s \
	--lto-O2 -L "$S/usr/lib" "$S/usr/lib/crt0.o" $objs $libs -lc -o "$out"
printf 'S' | dd of="$out" bs=1 seek=7 conv=notrunc status=none
CC
chmod +x "$CC"
"$CC" -c "$R/user/lib/crt0.S" -o "$S/usr/lib/crt0.o"
"$CC" -c -fno-lto -fno-builtin "$R/user/lib/string.c" -o "$U/obj/string.o"
"$CC" -Wall -Wno-unused-parameter -c "$R/user/lib/libc.c" -o "$U/obj/libc.o"
"$CC" -Wall -c "$R/user/lib/net.c" -o "$U/obj/net.o"
rm -f "$S/usr/lib/libc.a"; llvm-ar rcs "$S/usr/lib/libc.a" "$U/obj/string.o" "$U/obj/libc.o" "$U/obj/net.o"
rm -f "$U/sh" "$U/box" "$U/net" "$U/desktop" "$U/abi" "$U/stress" "$U/kms" "$U/gpu"
python3 "$R/scripts/font.py" c <"$R/assets/spleen-8x16.hex" >"$U/obj/font.h"
for p in bin/sh bin/box bin/net bin/desktop bin/gpu tests/abi tests/stress tests/kms; do
	"$CC" -Wall -Wno-parentheses -I"$U/obj" "$R/user/$p.c" -o "$U/$(basename $p)" &
done
wait
for p in sh box net desktop abi stress kms gpu; do test -s "$U/$p"; done
llvm-size "$U/sh" "$U/box" "$U/net" "$U/desktop" "$U/abi" "$U/stress" "$U/kms" "$U/gpu"
