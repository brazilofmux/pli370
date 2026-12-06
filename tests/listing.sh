#!/bin/bash
# listing.sh -- the compiler's listing on a host (--list=FILE), as on
# MVS's SYSPRINT (s370/pli_s370_list.h):
#   stmtno/NAME.pli: each line's first statement number in the listing
#     is PL/I (F)'s, NAME.fstno (from F's own listings, by pli's tests);
#   listing/NAME.pli: the whole listing, its date masked, is NAME.listing,
#     with PARM from the first line's /* PARM: ... */ if it has one.
# Judged by exit status: 0 when every one agrees.
P="$(cd "$(dirname "$0")/.." && pwd)"
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
fail=0; n=0
for f in "$P"/tests/stmtno/*.pli; do
  b=$(basename "$f" .pli); n=$((n + 1))
  "$P/out/pli" --list="$W/$b.lst" "$f" "$W/$b.s" 2>/dev/null
  awk '/^ +[0-9]+ +[0-9]+  / { print $2, $1 }' "$W/$b.lst" > "$W/$b.got"
  if ! cmp -s "$W/$b.got" "$P/tests/stmtno/$b.fstno"; then
    echo "FAIL stmtno/$b: not F's numbers"; diff "$P/tests/stmtno/$b.fstno" "$W/$b.got" | head -4
    fail=$((fail + 1))
  fi
done
for f in "$P"/tests/listing/*.pli; do
  b=$(basename "$f" .pli); n=$((n + 1))
  parm=$(sed -n '1s/.*PARM: \([^*]*\) \*\/.*/\1/p' "$f")
  "$P/out/pli" ${parm:+--parm="$parm"} --margins=2,72 --list="$W/$b.lst" "$f" "$W/$b.s" 2>/dev/null
  sed -e 's/DATE [0-9][0-9]\.[0-9][0-9][0-9]/DATE YY.DDD/' "$W/$b.lst" > "$W/$b.got"
  if ! cmp -s "$W/$b.got" "$P/tests/listing/$b.listing"; then
    echo "FAIL listing/$b"; diff "$P/tests/listing/$b.listing" "$W/$b.got" | head -6
    fail=$((fail + 1))
  fi
done
echo "listing: $((n - fail)) of $n"
[ $fail -eq 0 ]
