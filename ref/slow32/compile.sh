#!/bin/bash
# compile.sh -- PL/I to a SLOW-32 executable.
#   ./compile.sh prog.pli [more.pli ...] [-o prog.s32x]
# Each source (a procedure or a package; one has OPTIONS(MAIN)): pli ->
# .s -> slow32asm; then s32-ld with libpli and the MMIO libc.  The output
# is named for the first source unless -o names it.
# Run the result with tools/dbt/slow32-dbt or tools/emulator/slow32.
# A block's AUTOMATIC storage is in its frame, arrays and all, so the
# stack is 16 MB, not the linker's 64 KB: a sieve of 200,000 words is an
# ordinary PL/I program (the DBT does not check the stack's lower bound,
# and ran such programs over whatever lay below it; the interpreter
# faults).
set -eu
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
: "${S32_PLI:=$HERE/out/pli}"
: "${S32_LIBPLI:=$HERE/runtime/libpli.s32o}"
: "${S32_AS:=$ROOT/tools/assembler/slow32asm}"
: "${S32_LD:=$ROOT/tools/linker/s32-ld}"
: "${S32_RT:=$ROOT/runtime}"
USAGE="usage: compile.sh [--strict] [--margins=L,R] [--prefix=c,...] prog.pli [more.pli ...] [-o prog.s32x]"
# --strict: Subset G alone, refusing what pli takes beyond it
# --margins=L,R: card images, columns L-R the text (IBM's: 2,72)
# --prefix=c,...: IBM's PREFIX option, the conditions named enabled
#   wherever no prefix of the program disables them
srcs=(); out=""; strict=()
while [ $# -gt 0 ]; do
    case "$1" in
        -o) [ $# -ge 2 ] || { echo "$USAGE" >&2; exit 2; }; out="$2"; shift ;;
        --strict|--margins=*|--prefix=*) strict+=("$1") ;;
        *.pli|*.pl1|*.PLI|*.PL1) srcs+=("$1") ;;
        *) echo "compile.sh: what is $1?" >&2; exit 2 ;;
    esac
    shift
done
[ ${#srcs[@]} -gt 0 ] || { echo "$USAGE" >&2; exit 2; }
[ -n "$out" ] || out="${srcs[0]%.*}.s32x"
[ -x "$S32_PLI" ] && [ -f "$S32_LIBPLI" ] || "$HERE/build.sh" >/dev/null
W="$(mktemp -d "${TMPDIR:-/tmp}/s32pli.XXXXXX")"
trap 'rm -rf "${W:?}"' EXIT
objs=(); i=0
for src in "${srcs[@]}"; do
    o="$W/$i"; i=$((i + 1))
    "$S32_PLI" ${strict[@]+"${strict[@]}"} "$src" "$o.s" || exit 1
    "$S32_AS" "$o.s" "$o.s32o" >"$o.log" 2>&1 || { cat "$o.log" >&2; exit 1; }
    objs+=("$o.s32o")
done
"$S32_LD" -o "$out" --mmio 64K --stack-size 16M "$S32_RT/crt0.s32o" "${objs[@]}" "$S32_LIBPLI" \
    "$S32_RT/libc_mmio.s32a" "$S32_RT/libs32.s32a" >"$W/ld.log" 2>&1 || { cat "$W/ld.log" >&2; exit 1; }
echo "$out"
