#!/bin/bash
# pli/ test harness.
#
#   run-tests.sh            all of it
#   run-tests.sh pN/NAME ...   those tests alone
#
# 1. pN/NAME.pli (p1, p2, ...: the milestone that brought the test):
#    compiled, run on slow32-dbt (EMU= another engine), the output held
#    to pN/NAME.expected byte for byte.
# 2. The oracles: beside a test, NAME.plif is what IBM PL/I (F) printed
#    for it on TK5 (tools/plfrun) and NAME.iron what Iron Spring PL/I
#    printed (tools/isrun), recorded once, not rerun here.  Our output
#    must print the same VALUES -- the words of the two outputs, blanks
#    and line ends aside, since the three lay a line out differently.
#    Where they differ, pN/ORACLE-NOTES must say why (a line
#    "NAME.plif ..." or "NAME.iron ..."); a difference not explained
#    there fails.  A difference is a question, not a verdict: Subset G
#    (X3.74-1987) is the authority, and the notes say which section.
# 3. refuse/NAME.pli: must not compile, and must say what its first
#    line's EXPECT: names.  A first line "STRICT EXPECT:" marks what
#    pli takes beyond Subset G: refused so under --strict, compiled
#    without it.
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
PDIR="$(cd "$HERE/.." && pwd)"
ROOT="$(cd "$PDIR/.." && pwd)"
EMU="${EMU:-$ROOT/tools/dbt/slow32-dbt}"
W="$(mktemp -d "${TMPDIR:-/tmp}/pli-tests.XXXXXX")"
trap 'rm -rf "${W:?}"' EXIT

# S32_PLI= given (an installed pli, as tests/run-image.sh gives
# slow32:pli's, with S32_LIBPLI= and the tools compile.sh takes): nothing
# is built
if [ -z "${S32_PLI:-}" ]; then
    "$PDIR/build.sh" >/dev/null || { echo "pli: build failed"; exit 1; }
fi
PLI="${S32_PLI:-$PDIR/out/pli}"

PASS=0; FAIL=0
report() {
    if [ "$2" = 0 ]; then printf "  %-28s PASS\n" "$1:"; PASS=$((PASS + 1))
    else printf "  %-28s FAIL%s\n" "$1:" "${3:+ ($3)}"; FAIL=$((FAIL + 1)); fi
}

words() { tr -s ' \f\r\n' '\n\n\n\n' < "$1" | grep -v '^$'; }

names=("$@")
if [ ${#names[@]} -eq 0 ]; then
    for f in "$HERE"/p[0-9]*/*.pli; do d=$(basename "$(dirname "$f")"); names+=("$d/$(basename "$f" .pli)"); done
fi

echo "programs:"
for dn in "${names[@]}"; do
    d=$(dirname "$dn"); n=$(basename "$dn")
    src="$HERE/$dn.pli"
    # a test's first line may name other sources it is linked with,
    # in its directory's lib/: /* WITH: a.pli b.pli */
    with=$(sed -n '1s/.*WITH: \(.*\) \*\//\1/p' "$src")
    more=(); for w in $with; do more+=("$HERE/$d/lib/$w"); done
    # or that it is card images: /* MARGINS: 2,72 */ (columns 73-80
    # sequence numbers, a token running on from 72 into column 2)
    mg=$(sed -n '1s/.*MARGINS: \([0-9]*,[0-9]*\) .*/--margins=\1/p' "$src")
    # or the conditions IBM's PREFIX option enables: /* PREFIX: SUBRG */
    mg="$mg $(sed -n '1s/.*PREFIX: \([A-Z,]*\) .*/--prefix=\1/p' "$src")"
    if ! "$PDIR/compile.sh" $mg "$src" ${more[@]+"${more[@]}"} -o "$W/$n.s32x" >/dev/null 2>"$W/$n.cerr"; then
        report "$dn" 1 "compile: $(head -1 "$W/$n.cerr")"
        continue
    fi
    # its warnings: those in NAME.warn, if there is one, else none
    grep 'warning:' "$W/$n.cerr" | sed 's|^.*/||' > "$W/$n.warn"
    if ! diff -q "$W/$n.warn" "${HERE}/$d/$n.warn" >/dev/null 2>&1 && \
       { [ -f "$HERE/$d/$n.warn" ] || [ -s "$W/$n.warn" ]; }; then
        report "$dn" 1 "warnings not as in $n.warn: $(diff "$HERE/$d/$n.warn" "$W/$n.warn" 2>/dev/null | head -2 | tr '\n' ' ')$(head -1 "$W/$n.warn")"
        continue
    fi
    # NAME.in, if there is one, is SYSIN; the program runs in the
    # scratch directory, where the datasets it makes are left
    inp=/dev/null; [ -f "$HERE/$d/$n.in" ] && inp="$HERE/$d/$n.in"
    (cd "$W" && "$EMU" "$W/$n.s32x" < "$inp" > "$W/$n.out" 2>&1)
    rc=$?
    # NAME.rc, if there is one, is the exit status the program must end with
    if [ -f "$HERE/$d/$n.rc" ] && [ "$rc" != "$(cat "$HERE/$d/$n.rc")" ]; then
        report "$dn" 1 "exit status $rc, not $(cat "$HERE/$d/$n.rc")"
        continue
    fi
    if [ ! -f "$HERE/$d/$n.expected" ]; then
        report "$dn" 1 "no $n.expected"
        continue
    fi
    if ! cmp -s "$W/$n.out" "$HERE/$d/$n.expected"; then
        report "$dn" 1 "output differs"
        diff "$HERE/$d/$n.expected" "$W/$n.out" | head -6 | sed 's/^/      /'
        continue
    fi
    why=""
    for o in plif iron; do
        [ -f "$HERE/$d/$n.$o" ] || continue
        if ! diff -q <(words "$W/$n.out") <(words "$HERE/$d/$n.$o") >/dev/null; then
            grep -q "^$n\.$o " "$HERE/$d/ORACLE-NOTES" 2>/dev/null || why="$why $o"
        fi
    done
    if [ -n "$why" ]; then report "$dn" 1 "values differ from:$why, not in ORACLE-NOTES"
    else report "$dn" 0; fi
done

if [ $# -eq 0 ]; then
    echo "refuse:"
    for f in "$HERE"/refuse/*.pli; do
        n=$(basename "$f" .pli)
        want=$(sed -n '1s/.*EXPECT: \(.*\) \*\//\1/p' "$f")
        # STRICT EXPECT: what pli takes beyond G -- refused under
        # --strict alone, and compiled without it
        st=(); if head -1 "$f" | grep -q "STRICT EXPECT:"; then
            st=(--strict)
            if ! "$PLI" "$f" "$W/r.s" 2>"$W/r.err"; then
                report "refuse/$n" 1 "beyond G, but refused: $(head -1 "$W/r.err")"; continue
            fi
        fi
        if "$PLI" ${st[@]+"${st[@]}"} "$f" "$W/r.s" 2>"$W/r.err"; then report "refuse/$n" 1 "compiled"
        elif grep -qF -- "$want" "$W/r.err"; then report "refuse/$n" 0
        else report "refuse/$n" 1 "said: $(head -1 "$W/r.err")"; fi
    done
fi

# PLI_LEX_KEY's values are ASCII (on MVS it maps EBCDIC to them), and
# a C character constant there is EBCDIC: in pli_pp.h a keyed value is
# compared with a PK_ code, never with 'x' -- a host build cannot tell
if [ $# -eq 0 ]; then
    echo "keyed compares:"
    bad=$(awk '/switch \(PLI_LEX_KEY/ { on = 1 } /^static int pt_peek/ { on = 0 }
               on && /case '"'"'|PT_KEY\([^)]*\) *[!=]= *'"'"'/ { print FNR }
               !on && /(PLI_LEX_KEY|PT_KEY)\([^)]*\)\)? *[!=]= *'"'"'/ { print FNR }' "$PDIR/src/pli_pp.h")
    if [ -n "$bad" ]; then report "pli_pp.h PK_ codes" 1 "a character constant at line $(echo $bad)"
    else report "pli_pp.h PK_ codes" 0; fi
fi

# every test source fits columns 1-71: PL/I (F) reads 2-72 and pli370
# on MVS 1-72, and a longer line loses its end there -- but a test of
# card images (MARGINS: on its first line) is 80 columns already
if [ $# -eq 0 ]; then
    echo "margins:"
    long=$(find "$HERE" \( -name '*.pli' -o -name '*.inc' -o -name '*.INC' \) -print0 |
           xargs -0 awk 'FNR == 1 { cards = index($0, "MARGINS:") > 0 }
                         !cards && length($0) > 71 { print FILENAME ":" FNR }' | sed "s|$HERE/||")
    if [ -n "$long" ]; then report "columns 1-71" 1 "past column 71: $(echo $long)"
    else report "columns 1-71" 0; fi
    # and a test's name is its own in 8 characters: pli370 names an MVS
    # job's steps and data sets by it, letters and digits, upper case
    dup=$(for f in "$HERE"/p*/*.pli; do
              b=$(basename "$f" .pli | tr -cd 'A-Za-z0-9' | tr a-z A-Z | cut -c1-8)
              echo "$b ${f#$HERE/}"
          done | sort | awk '$1 == prev { print last, $2 } { prev = $1; last = $2 }')
    if [ -n "$dup" ]; then report "names in 8 characters" 1 "the same on MVS: $(echo $dup)"
    else report "names in 8 characters" 0; fi
fi

echo "$PASS passed, $FAIL failed"
[ "$FAIL" -eq 0 ]
