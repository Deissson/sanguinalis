#!/bin/sh
# Host-side gate: type/effect check and the full test suite, for both FreeBSD settings at once.
# Arguments go to `blood test`. Logs: build/test-0.log, build/test-1.log.
set -eu
. "$(dirname "$0")/env.sh"
mkdir -p "$R/build"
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
