#!/bin/bash
# refuse.sh -- tests/refuse with this compiler (out/pli), by pli's rule
# (tests/run-tests.sh, which needs SLOW-32's build and so is not run
# here): each refuse/NAME.pli must not compile, and must say what its
# first line's EXPECT: names; one whose first line is STRICT EXPECT: is
# what pli takes beyond Subset G, compiled without --strict and refused
# with it.  Exit status 0 when every one holds.  SLOW32ONLY: refusals
# of what pli370 takes and SLOW-32 never will, skipped here: entopts,
# ENTRY OPTIONS(ASM, INTER, RETCODE), MVS's linkage; eventwt, WAIT,
# MVS's alone (runtime/pliwait.asm).  S370REFUSED: what pli takes
# beyond G and an S/370 build refuses even without --strict, each with
# the words of the refusal it must give: fileread, FILEREAD and
# FILEWRITE, the workstation's files of bytes.  PENDING: refusals
# pli370 should make too and does not yet, each named with why, and
# counted apart: mparm2 and mparmch, a main procedure's parameters
# other than one CHARACTER VARYING, which pli.c checks only off S/370
# (#ifndef PLI_TARGET_S370), where the C entry passes the PARM alike
# (docs/FRONTEND-NOTES.md; asked of pli).
set -u
T="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$T")"
W="$(mktemp -d)"
trap 'rm -f "$W/r.s" "$W/r.err"; rmdir "$W"' EXIT
SLOW32ONLY=" entopts eventwt "
PENDING=" mparm2 mparmch "
pend=0
s370_refused() {
    case "$1" in
    fileread) echo "an S/370 has no file of bytes" ;;
    esac
}
bad=0; n=0; skip=0
for f in "$T"/refuse/*.pli; do
    name=$(basename "$f" .pli)
    case "$SLOW32ONLY" in *" $name "*) skip=$((skip + 1)); continue ;; esac
    case "$PENDING" in *" $name "*) pend=$((pend + 1)); continue ;; esac
    n=$((n + 1))
    want=$(sed -n '1s/.*EXPECT: \(.*\) \*\//\1/p' "$f")
    st=()
    s370=$(s370_refused "$name")
    if [ -n "$s370" ]; then
        want=$s370
    elif head -1 "$f" | grep -q "STRICT EXPECT:"; then
        st=(--strict)
        if ! "$P/out/pli" "$f" "$W/r.s" 2>"$W/r.err"; then
            echo "FAIL refuse/$name: beyond G, but refused: $(head -1 "$W/r.err")"; bad=$((bad + 1)); continue
        fi
    fi
    if "$P/out/pli" ${st[@]+"${st[@]}"} "$f" "$W/r.s" 2>"$W/r.err"; then
        echo "FAIL refuse/$name: compiled"; bad=$((bad + 1))
    elif ! grep -qF -- "$want" "$W/r.err"; then
        echo "FAIL refuse/$name: said: $(head -1 "$W/r.err")"; bad=$((bad + 1))
    fi
done
s=""; [ $skip -gt 0 ] && s=", $skip SLOW-32 only"
[ $pend -gt 0 ] && s="$s, $pend pending here"
echo "refuse: $((n - bad)) of $n$s"
[ $bad -eq 0 ]
