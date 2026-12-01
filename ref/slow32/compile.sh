#!/bin/bash
# compile.sh -- PL/I to a SLOW-32 executable.
#   ./compile.sh prog.pli [-o prog.s32x]
# pli -> .s -> slow32asm; then s32-ld with libpli and the MMIO libc.
# Run the result with tools/dbt/slow32-dbt or tools/emulator/slow32.
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
: "${S32_PLI:=$HERE/out/pli}"
: "${S32_LIBPLI:=$HERE/runtime/libpli.s32o}"
: "${S32_AS:=$ROOT/tools/assembler/slow32asm}"
: "${S32_LD:=$ROOT/tools/linker/s32-ld}"
: "${S32_RT:=$ROOT/runtime}"
USAGE="usage: compile.sh prog.pli [-o prog.s32x]"
src=""; out=""
while [ $# -gt 0 ]; do
    case "$1" in
        -o) [ $# -ge 2 ] || { echo "$USAGE" >&2; exit 2; }; out="$2"; shift ;;
        *.pli|*.pl1|*.PLI|*.PL1) [ -z "$src" ] || { echo "$USAGE" >&2; exit 2; }; src="$1" ;;
        *) echo "compile.sh: what is $1?" >&2; exit 2 ;;
    esac
    shift
done
[ -n "$src" ] || { echo "$USAGE" >&2; exit 2; }
[ -n "$out" ] || out="${src%.*}.s32x"
[ -x "$S32_PLI" ] && [ -f "$S32_LIBPLI" ] || "$HERE/build.sh" >/dev/null
W="$(mktemp -d "${TMPDIR:-/tmp}/s32pli.XXXXXX")"
trap 'rm -rf "${W:?}"' EXIT
"$S32_PLI" "$src" "$W/p.s"
"$S32_AS" "$W/p.s" "$W/p.s32o" >"$W/as.log" 2>&1 || { cat "$W/as.log" >&2; exit 1; }
"$S32_LD" -o "$out" --mmio 64K "$S32_RT/crt0.s32o" "$W/p.s32o" "$S32_LIBPLI" \
    "$S32_RT/libc_mmio.s32a" "$S32_RT/libs32.s32a" >"$W/ld.log" 2>&1 || { cat "$W/ld.log" >&2; exit 1; }
echo "$out"
