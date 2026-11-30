#!/bin/sh
# Builds the rns tests and runs the unit tests and the interop tests against Python RNS and LXMF.
#   SODIUM_ROOT=<libsodium prefix> PY=<python with rns and lxmf installed> ./run_interop.sh [build dir]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
BUILD=${1:-$HERE/../../../build-rns}
PY=${PY:-python3}
if [ -n "$SODIUM_ROOT" ]; then EXTRA="-DSODIUM_ROOT=$SODIUM_ROOT"; else EXTRA=""; fi
cmake -S "$HERE" -B "$BUILD" $EXTRA >/dev/null
cmake --build "$BUILD" -j2
"$BUILD/rns-test"
"$BUILD/lxmf-test"
"$PY" "$HERE/interop.py" run "$BUILD/rns-bridge" "$BUILD/interop-run"
"$PY" "$HERE/lxmf_interop.py" run "$BUILD/lxmf-bridge" "$BUILD/lxmf-interop-run"
