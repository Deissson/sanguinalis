#!/bin/sh
# Host-side gate: type/effect check and the full test suite, for both FreeBSD settings at once.
# Arguments go to `blood test`. Logs: build/test-0.log, build/test-1.log.
set -eu
. "$(dirname "$0")/env.sh"
mkdir -p "$R/build"
# modern hardware only: no PS/2 controller (0x60, 0x64), ISA/ATA (0x1f0, 0x170) or CMOS (0x70) ports
if grep -nE 'port_(in|out)\(0x(6[04]|1f[0-7]|17[0-7]|7[01])\b' "$R"/kernel/*.blood; then exit 1; fi
one() {
	D=$R/build/test-$1/kernel
	CONFIG_MEMDISK=1 SANGUINALIS_COMPAT_FREEBSD=$1 "$R/scripts/config.sh" "$D"
	v=$1; shift
	cd "$D" && { echo "== SANGUINALIS_COMPAT_FREEBSD=$v"; blood check && timeout "${LIMIT:-120}" blood test "$@"; } >"$R/build/test-$v.log" 2>&1
}
one 0 "$@" & a=$!
one 1 "$@" & b=$!
rc=0; wait $a || rc=1; wait $b || rc=1
grep -hvE 'query-v2|pass cases|, Direct\) native$|original:' "$R/build/test-0.log" "$R/build/test-1.log" || :
exit $rc
