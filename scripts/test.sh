#!/bin/sh
# Host-side gate: type/effect check, lint-free load, and the full test suite.
set -eu
. "$(dirname "$0")/env.sh"
cd "$R/kernel"
blood check
exec timeout "${LIMIT:-120}" blood test "$@"
