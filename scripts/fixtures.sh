#!/bin/sh
# Static FreeBSD/amd64 15.0 test programs -> .toolchain/freebsd/bin (needs setup.sh first).
#  nologin            unmodified static binary from the official 15.0 release image
#  echo cat ls sh pwd uname   FreeBSD release/15.0.0 sources + official 15.0 libc.a, linked -static
#  abi                tests/abi.c: checks of the ABI edges the tools above do not reach
#  dyn                tests/dyn.c: the same for dynamic linking, waiting and terminals; linked against libc.so.7
#  thr                tests/thr.c: pthreads
set -eu
. "$(dirname "$0")/env.sh"
cd "$T/freebsd"
S=$PWD/src B=$PWD/bin
mkdir -p "$B" shgen
CC="clang --target=x86_64-unknown-freebsd15.0 --sysroot=$PWD/sysroot -static -fuse-ld=lld -Os -w -ffunction-sections -Wl,--gc-sections,-s,--build-id=none"
cp -f rel/usr/sbin/nologin "$B/"
$CC "$S/bin/echo/echo.c" -o "$B/echo" &
$CC -DNO_CASPER "$S/bin/cat/cat.c" -o "$B/cat" &
$CC "$S/bin/pwd/pwd.c" -o "$B/pwd" &
$CC "$S/usr.bin/uname/uname.c" -o "$B/uname" &
$CC "$R/tests/abi.c" -o "$B/abi" &
clang --target=x86_64-unknown-freebsd15.0 --sysroot="$PWD/sysroot" -fuse-ld=lld -Os -w -Wl,-s "$R/tests/dyn.c" -o "$B/dyn" &
clang --target=x86_64-unknown-freebsd15.0 --sysroot="$PWD/sysroot" -fuse-ld=lld -O1 -w -Wl,-s "$R/tests/thr.c" -lpthread -o "$B/thr" &
(cd "$S/bin/ls" && $CC ls.c cmp.c print.c util.c -lutil -o "$B/ls") &
(
	cd shgen
	H=$S/bin/sh
	# host generators: neutralise BSD cdefs macros and BSD `mktemp -t prefix`
	H1="clang -w -D__unused= -D__dead2= -D__printf0like(a,b)="
	$H1 "$H/mknodes.c" -o mknodes && ./mknodes "$H/nodetypes" "$H/nodes.c.pat"
	$H1 "$H/mksyntax.c" -o mksyntax && ./mksyntax
	for g in mkbuiltins mktokens; do sed 's/mktemp -t ka/mktemp -t ka.XXXXXX/' "$H/$g" >$g; sh $g "$H" >/dev/null; done
	src=
	for f in alias arith_yacc arith_yylex cd error eval exec expand histedit input jobs mail main \
		memalloc miscbltin mystring options output parser redir show trap var bltin/echo; do src="$src $H/$f.c"; done
	$CC -DSHELL -DNO_HISTORY -I. -I"$H" $src "$S/bin/kill/kill.c" "$S/bin/test/test.c" \
		"$S/usr.bin/printf/printf.c" builtins.c nodes.c syntax.c -o "$B/sh"
) &
wait
for f in echo cat ls sh nologin pwd uname abi dyn thr; do test -s "$B/$f"; done
