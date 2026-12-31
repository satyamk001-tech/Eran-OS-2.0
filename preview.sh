#!/bin/sh
set -eu
cd "$(dirname "$0")"
test -x build/bin/eran-desktop || make -s desktop
exec ./build/bin/eran-desktop "$@"
