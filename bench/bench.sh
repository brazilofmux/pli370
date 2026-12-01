#!/bin/bash
# bench.sh [NAME ...] -- the GO step's CPU seconds of each bench/NAME.pli
# compiled by pli370 and by IBM PL/I (F), on the same MVS 3.8j (TK5 up),
# and whether their answers agree.  PL/I (F) runs through tools/plfrun
# at its default optimization and, through a copy of it made here with
# OPT=2 in the PARM, at its best.  Each program prints one checksum.
#
# The figures come from each step's IEF374I line; TK5's clock has a
# hundredth of a second's grain, and a run varies by a few per cent.
set -uo pipefail
B="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$B")"
make -s -C "$P" out/pli runtime || exit 1
OUT="$P/out/bench"
mkdir -p "$OUT"
names=("$@")
if [ ${#names[@]} -eq 0 ]; then
    for f in "$B"/*.pli; do names+=("$(basename "$f" .pli)"); done
fi
srcs=(); for n in "${names[@]}"; do srcs+=("$B/$n.pli"); done
# pli370: one job, a GO step each
python3 -I "$P/tools/run370.py" --out "$OUT" "${srcs[@]}" > "$OUT/pli370.log" 2>&1
sed "s/PARM='LOAD,NODECK'/PARM='LOAD,NODECK,OPT=2'/" "$P/tools/plfrun" > "$OUT/plfrun2"
grep -q "OPT=2" "$OUT/plfrun2" || { echo "bench.sh: plfrun's PARM is not where it was"; exit 1; }
cpu() {   # the CPU seconds of a step's IEF374I line in a listing
    grep -a "IEF374I STEP /$2 " "$1" | head -1 |
        sed 's/.*CPU *\([0-9]*\)MIN \([0-9.]*\)SEC.*/\1 \2/' | awk '{ printf "%.2f", $1 * 60 + $2 }'
}
printf "%-8s %8s %10s %10s  %s\n" program pli370 "PL/I(F)" "(F) OPT=2" "answers"
k=0
for n in "${names[@]}"; do
    N="$(echo "$n" | tr a-z A-Z | tr -cd 'A-Z0-9' | cut -c1-8)"
    mine="$(cpu "$OUT/job.out" "GO$k")"
    cp "$B/$n.pli" "$OUT/$n.pli"
    bash "$P/tools/plfrun" "$OUT/$n.pli" > "$OUT/$n.f1" 2>/dev/null
    f1="$(cpu "$OUT/$n.plflst" GO)"
    cp "$OUT/$n.plflst" "$OUT/$n.f1lst"
    bash "$OUT/plfrun2" "$OUT/$n.pli" > "$OUT/$n.f2" 2>/dev/null
    f2="$(cpu "$OUT/$n.plflst" GO)"
    a="$(grep -v '^$' "$OUT/$N.out" | tr -s ' ')"
    b="$(grep -v '^$' "$OUT/$n.f1" | tr -s ' ')"
    c="$(grep -v '^$' "$OUT/$n.f2" | tr -s ' ')"
    if [ "$a" = "$b" ] && [ "$b" = "$c" ]; then same="same:$a"
    else same="pli370:$a (F):$b (F)OPT=2:$c"; fi
    printf "%-8s %8s %10s %10s  %s\n" "$n" "$mine" "$f1" "$f2" "$same"
    k=$((k + 1))
done
