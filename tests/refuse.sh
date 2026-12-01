#!/bin/bash
# refuse.sh -- tests/refuse with this compiler (out/pli), by pli's rule
# (tests/run-tests.sh, which needs SLOW-32's build and so is not run
# here): each refuse/NAME.pli must not compile, and must say what its
# first line's EXPECT: names; one whose first line is STRICT EXPECT: is
# what pli takes beyond Subset G, compiled without --strict and refused
# with it.  Exit status 0 when every one holds.
set -u
T="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$T")"
W="$(mktemp -d)"
trap 'rm -f "$W/r.s" "$W/r.err"; rmdir "$W"' EXIT
bad=0; n=0
for f in "$T"/refuse/*.pli; do
    n=$((n + 1))
    name=$(basename "$f" .pli)
    want=$(sed -n '1s/.*EXPECT: \(.*\) \*\//\1/p' "$f")
    st=()
    if head -1 "$f" | grep -q "STRICT EXPECT:"; then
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
echo "refuse: $((n - bad)) of $n"
[ $bad -eq 0 ]
