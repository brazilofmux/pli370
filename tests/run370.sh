#!/bin/bash
# run370.sh [NAME ...] -- tests/{p1,p2,...,s370}/NAME.pli through pli370 and run on MVS
# (tools/run370.py, through tk5-run; TK5 up), each held to what IBM PL/I
# (F) printed for it, NAME.plif, byte for byte ("= F").  Where G and
# PL/I (F) part (ORACLE-NOTES), what SLOW-32 printed, NAME.expected,
# passes too ("= G"), framed as the printer frames it: SYSPRINT starts
# at the top of a page, which the printer file shows as a line end
# before the first line, and the job's next data set's page eject as
# one after the last, and without trailing blanks, which the printer
# drops.  A NAME.exp370 is MVS's own answer, where EBCDIC
# or the hexadecimal floating point legitimately change one; it wins.
# The reasons for each are in tests/EXP370-NOTES.  The run time's
# comments (pli: lines in .expected) are SYSTERM's on MVS, held to the
# .expected's; the step ends then with 0 or 1.  A program with none of
# them is skipped, as is one with a NAME.no370 (its reason in it),
# and under CLG=1 one with a NAME.noclg: a program the host compiler
# takes and PLI370 on MVS cannot, for room (its reason in it).
# Every program, or the NAMEs given.
set -uo pipefail
T="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$T")"
make -s -C "$P" out/pli runtime || exit 1
OUT="$P/out/tests"
mkdir -p "$OUT"
pass=0; fail=0; skip=0; asg=0
run=()
# On MVS a program's job steps, data sets and output files are named
# for it (its basename, upper case, letters and digits, eight at most),
# so two tests with one name would run as one: refuse that outright.
dup=$(python3 -I -c '
import os, re, sys
seen = {}
for p in sys.argv[1:]:
    n = re.sub(r"[^A-Z0-9]", "", os.path.splitext(os.path.basename(p))[0].upper())[:8] or "P"
    if n[0].isdigit(): n = "P" + n[:7]
    seen.setdefault(n, []).append(os.path.relpath(p))
print(" ".join(n + " (" + ", ".join(v) + ")" for n, v in seen.items() if len(v) > 1))
' "$T"/p[0-9]*/*.pli "$T"/s370/*.pli)
[ -z "$dup" ] || { echo "run370.sh: tests with one name on MVS: $dup"; exit 1; }
for src in "$T"/p[0-9]*/*.pli "$T"/s370/*.pli; do
    n="$(basename "${src%.pli}")"
    if [ $# -gt 0 ]; then
        hit=0; for a in "$@"; do [ "$a" = "$n" ] && hit=1; done
        [ $hit = 1 ] || continue
    fi
    d="$(dirname "$src")"
    # NAME.no370: not run on MVS, for the reason the file gives (a
    # program that waits on the operator)
    if [ -f "$d/$n.no370" ]; then skip=$((skip + 1)); continue; fi
    if [ "${CLG:-0}" = 1 ] && [ -f "$d/$n.noclg" ]; then skip=$((skip + 1)); continue; fi
    if [ ! -f "$d/$n.exp370" ] && [ ! -f "$d/$n.plif" ] && [ ! -f "$d/$n.expected" ]; then
        skip=$((skip + 1)); continue
    fi
    # NAME.in: its SYSIN, as pli's run-tests.sh gives it
    if [ -f "$d/$n.in" ]; then run+=("$src:$d/$n.in"); else run+=("$src"); fi
done
[ ${#run[@]} -gt 0 ] || { echo "run370.sh: nothing to run"; exit 1; }
# a job of twenty at most: each program is twelve steps, a job 255.
# CLG=1: each compiled, assembled, linked and run on MVS through
# jcl/PLICLG.jcl (tools/clg370.py), PLI370 and PLIRT installed first
# (make mvs); otherwise compiled on the host and run
# there (tools/run370.py).
CLG="${CLG:-0}"
if [ "$CLG" = 1 ]; then
    make -s -C "$P" mvs || exit 1
fi
i=0
while [ $i -lt ${#run[@]} ]; do
    if [ "$CLG" = 1 ]; then
        inst=--no-install; [ $i = 0 ] && inst=
        python3 -I "$P/tools/clg370.py" --out "$OUT" $inst "${run[@]:$i:10}" > "$OUT/batch$i.log" 2>&1
        i=$((i + 10))     # ten: a run's work data sets live until its GO ends
    else
        python3 -I "$P/tools/run370.py" --out "$OUT" "${run[@]:$i:20}" > "$OUT/batch$i.log" 2>&1
        i=$((i + 20))
    fi
done
for arg in "${run[@]}"; do
    src="${arg%%:*}"
    n="$(basename "${src%.pli}")"; d="$(dirname "$src")"
    N="$(echo "$n" | tr a-z A-Z | tr -cd 'A-Z0-9' | cut -c1-8)"
    rc="$(cat "$OUT/$N.rc" 2>/dev/null)"
    # the run time's comments (a condition's, or an ERROR's that ends the
    # program): G's answer has them among its output; on MVS they are
    # SYSTERM's, and the step ends with 0 or, after ERROR, 1 -- the
    # comments say which, and pli's own runner does not look
    wantrc="cond 0000"
    # NAME.rc: the exit status pli's run-tests.sh holds it to (PLIRETC's
    # return code), here the GO step's completion code
    [ -f "$d/$n.rc" ] && wantrc="cond $(printf '%04d' "$(cat "$d/$n.rc")")"
    if [ -f "$d/$n.expected" ] && grep -q '^pli: ' "$d/$n.expected"; then
        case "$rc" in "cond 0000"|"cond 0001") wantrc="$rc" ;; esac
        # without trailing blanks, which SYSTERM drops as the printer
        # does (a NAME comment ends with DATAFIELD's delimiter, a blank)
        grep '^pli: ' "$d/$n.expected" | sed 's/ *$//' > "$OUT/$n.terr"
        sed 's/ *$//' "$OUT/$N.SYSTERM" > "$OUT/$n.tgot" 2>/dev/null
        if ! cmp -s "$OUT/$n.terr" "$OUT/$n.tgot"; then
            echo "FAIL $n (SYSTERM)"; diff "$OUT/$n.terr" "$OUT/$n.tgot" | head -5
            fail=$((fail + 1)); continue
        fi
    fi
    if [ "$rc" != "$wantrc" ]; then
        echo "FAIL $n: ${rc:-no result}" | head -3
        fail=$((fail + 1)); continue
    fi
    if [ -f "$d/$n.exp370" ]; then
        if cmp -s "$d/$n.exp370" "$OUT/$N.out"; then pass=$((pass + 1))
        else echo "FAIL $n"; diff "$d/$n.exp370" "$OUT/$N.out" | head -10; fail=$((fail + 1))
        fi
        continue
    fi
    if [ -f "$d/$n.plif" ] && cmp -s "$d/$n.plif" "$OUT/$N.out"; then
        pass=$((pass + 1)); continue
    fi
    # G's answer as MVS prints it: SLOW-32's stream as port.py's
    # records, rendered as the printer file and plfrun render them
    # (tools/grender.py, the comments taken out: they are SYSTERM's)
    if [ -f "$d/$n.expected" ]; then python3 -I "$P/tools/grender.py" "$d/$n.expected" > "$OUT/$n.g"; fi
    if [ -f "$d/$n.expected" ] && cmp -s "$OUT/$n.g" "$OUT/$N.gout"; then
        if [ -f "$d/$n.plif" ]; then echo "pass $n = G (PL/I (F) parts: ORACLE-NOTES)"
        else echo "pass $n = G"; fi
        pass=$((pass + 1)); asg=$((asg + 1)); continue
    fi
    echo "FAIL $n"
    if [ -f "$d/$n.plif" ]; then diff "$d/$n.plif" "$OUT/$N.out" | head -10
    else diff "$OUT/$n.g" "$OUT/$N.gout" | head -10; fi
    fail=$((fail + 1))
done
sum="$pass passed"; [ $asg -gt 0 ] && sum="$sum ($asg as G)"
sum="$sum, $fail failed"; [ $skip -gt 0 ] && sum="$sum, $skip skipped"
echo "$sum"
[ $fail = 0 ]
