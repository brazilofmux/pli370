#!/bin/bash
# pli/ test harness.
#
#   run-tests.sh            all of it
#   run-tests.sh NAME ...   those tests of p1/ alone
#
# 1. p1/NAME.pli: compiled, run on slow32-dbt (EMU= another engine),
#    the output held to p1/NAME.expected byte for byte.
# 2. The oracles: beside a test, NAME.plif is what IBM PL/I (F) printed
#    for it on TK5 (tools/plfrun) and NAME.iron what Iron Spring PL/I
#    printed (tools/isrun), recorded once, not rerun here.  Our output
#    must print the same VALUES -- the words of the two outputs, blanks
#    and line ends aside, since the three lay a line out differently.
#    Where they differ, p1/ORACLE-NOTES must say why (a line
#    "NAME.plif ..." or "NAME.iron ..."); a difference not explained
#    there fails.  A difference is a question, not a verdict: Subset G
#    (X3.74-1987) is the authority, and the notes say which section.
# 3. refuse/NAME.pli: must not compile, and must say what its first
#    line's EXPECT: names.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
PDIR="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$PDIR/.." && pwd)"
EMU="${EMU:-$ROOT/tools/dbt/slow32-dbt}"
W="$(mktemp -d "${TMPDIR:-/tmp}/pli-tests.XXXXXX")"
trap 'rm -rf "${W:?}"' EXIT

"$PDIR/build.sh" >/dev/null || { echo "pli: build failed"; exit 1; }

PASS=0; FAIL=0
report() {
    if [ "$2" = 0 ]; then printf "  %-28s PASS\n" "$1:"; PASS=$((PASS + 1))
    else printf "  %-28s FAIL%s\n" "$1:" "${3:+ ($3)}"; FAIL=$((FAIL + 1)); fi
}

words() { tr -s ' \f\r\n' '\n\n\n\n' < "$1" | grep -v '^$'; }

names=("$@")
if [ ${#names[@]} -eq 0 ]; then
    for f in "$HERE"/p1/*.pli; do names+=("$(basename "$f" .pli)"); done
fi

echo "p1:"
for n in "${names[@]}"; do
    src="$HERE/p1/$n.pli"
    if ! "$PDIR/compile.sh" "$src" -o "$W/$n.s32x" >/dev/null 2>"$W/$n.cerr"; then
        report "$n" 1 "compile: $(head -1 "$W/$n.cerr")"
        continue
    fi
    "$EMU" "$W/$n.s32x" > "$W/$n.out" 2>&1
    if [ ! -f "$HERE/p1/$n.expected" ]; then
        report "$n" 1 "no $n.expected"
        continue
    fi
    if ! cmp -s "$W/$n.out" "$HERE/p1/$n.expected"; then
        report "$n" 1 "output differs"
        diff "$HERE/p1/$n.expected" "$W/$n.out" | head -6 | sed 's/^/      /'
        continue
    fi
    why=""
    for o in plif iron; do
        [ -f "$HERE/p1/$n.$o" ] || continue
        if ! diff -q <(words "$W/$n.out") <(words "$HERE/p1/$n.$o") >/dev/null; then
            grep -q "^$n\.$o " "$HERE/p1/ORACLE-NOTES" 2>/dev/null || why="$why $o"
        fi
    done
    if [ -n "$why" ]; then report "$n" 1 "values differ from:$why, not in ORACLE-NOTES"
    else report "$n" 0; fi
done

if [ $# -eq 0 ]; then
    echo "refuse:"
    for f in "$HERE"/refuse/*.pli; do
        n=$(basename "$f" .pli)
        want=$(sed -n '1s/.*EXPECT: \(.*\) \*\//\1/p' "$f")
        if "$PDIR/out/pli" "$f" "$W/r.s" 2>"$W/r.err"; then report "$n" 1 "compiled"
        elif grep -qF -- "$want" "$W/r.err"; then report "$n" 0
        else report "$n" 1 "said: $(head -1 "$W/r.err")"; fi
    done
fi

echo "$PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
