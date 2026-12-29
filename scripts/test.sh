#!/bin/sh
# Host-side gate: type/effect check and the full test suite, for both FreeBSD settings.
set -eu
. "$(dirname "$0")/env.sh"
for v in ${SANGUINALIS_COMPAT_FREEBSD:-0 1}; do
	SANGUINALIS_COMPAT_FREEBSD=$v "$R/scripts/config.sh"
	echo "== SANGUINALIS_COMPAT_FREEBSD=$v"
	(cd "$R/kernel" && blood check && timeout "${LIMIT:-120}" blood test "$@")
done
"$R/scripts/config.sh"
