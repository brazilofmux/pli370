#!/bin/bash
# Build pli (host) and libpli (guest).
#
# The front end includes fortran/src's HIR optimizer and back end by
# include path -- one copy of them, not another (docs/plans/pli.md).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$HERE/out"
CC="${CC:-cc}"
$CC -O1 -w -I"$HERE/../fortran/src" -o "$HERE/out/pli" "$HERE/src/pli.c" -lm
echo "built: $HERE/out/pli"
"$HERE/runtime/build.sh"
