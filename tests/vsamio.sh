#!/bin/bash
# vsamio.sh -- Jay Moseley's VSAMIO tests, in PL/I (tests/vsamio), on
# MVS (TK5 up).  VSAMIO is his assembler routine that gives MVT COBOL
# programs VSAM: a call with three blocks, the command, the data set's
# and the record.  pli370 calls it as an IBM PL/I program calls an
# assembler routine, ENTRY OPTIONS(ASSEMBLER), and his KSDS tests,
# KSDSLOAD, KSDSREAD and KSDSRAND, translated, must print what his
# COBOL ones print.
#
# His package is not redistributed here: the routine (SOURCE/VSAMIOS),
# the test data (CNTL/VSTEST01's) and the action cards (CNTL/VSTESTK5's)
# are read from a copy of it, $VSAMIO_DIR (~/mvsops/reference/vsamio by
# default), and without one the tests are skipped.  What his programs
# print is held here as a SHA-256 of each answer (tests/vsamio/
# expected.sha256), blank lines left out and trailing blanks taken off:
# cobc370's ksdsnatl.expected, ksdsnat.expected and ksdsnatr.expected,
# which are his COBOL programs' output through VSAMIO, the cards and
# data as cobc370 has them, cut at column 72.
#
# The KSDS, VSTEST.PLI370.VSIOKS in the fixture catalog (tests/s370/
# vsamdef.jcl), is deleted and defined again first: VSAMIO's OUTPUT
# does not reset a cluster, and his own jobs define it each time.
set -uo pipefail
T="$(cd "$(dirname "$0")" && pwd)"
P="$(dirname "$T")"
V="${VSAMIO_DIR:-$HOME/mvsops/reference/vsamio}"
MVS="${MVS:-$HOME/mvsops/bin}"
if [ ! -f "$V/SOURCE/VSAMIOS" ] || [ ! -f "$V/CNTL/VSTEST01" ] || [ ! -f "$V/CNTL/VSTESTK5" ]; then
    echo "vsamio.sh: no VSAMIO package at $V -- skipped"
    exit 0
fi
make -s -C "$P" out/pli runtime || exit 1
W="$P/out/vsamio"
mkdir -p "$W/lib" "$W/out"
for n in vsioload vsioread vsiorand; do
    cp "$T/vsamio/$n.pli" "$T/vsamio/$n.dd" "$W/"
    rm -f "$W/out/$(echo $n | tr a-z A-Z).out" "$W/out/$(echo $n | tr a-z A-Z).rc"
done
cp "$T/vsamio/vsioblk.inc" "$W/"
cp "$V/SOURCE/VSAMIOS" "$W/lib/VSAMIOS.asm"
# the in-stream data of a job's DD *, each card cut at column 72
cards() {
    awk '/^\/\/'"$2"' +DD +\*/ { on = 1; next }
         on && /^\/\*/ { exit }
         on { print substr($0, 1, 72) }' "$1"
}
cards "$V/CNTL/VSTEST01" SYSUT1 > "$W/vsioload.dat"
cards "$V/CNTL/VSTESTK5" SYSIN > "$W/vsiorand.in"
[ -s "$W/vsioload.dat" ] && [ -s "$W/vsiorand.in" ] || { echo "vsamio.sh: no cards in $V/CNTL"; exit 1; }
cat > "$W/define.jcl" <<'J'
//PLIVSIOD JOB (TEST),'PLI370',CLASS=A,MSGCLASS=Z,MSGLEVEL=(1,1),
//             REGION=4096K,USER=HERC01,PASSWORD=@HERC01PW@
//DEF      EXEC PGM=IDCAMS
//STEPCAT  DD DSN=UCVSTEST,DISP=SHR
//SYSPRINT DD SYSOUT=Z
//SYSIN    DD *
  DELETE VSTEST.PLI370.VSIOKS CLUSTER CATALOG(UCVSTEST)
  SET MAXCC = 0
  DEFINE CLUSTER (NAME(VSTEST.PLI370.VSIOKS) INDEXED KEYS(10 0) -
         RECORDSIZE(80 80) TRACKS(3 3) VOLUMES(WORK01)) -
         DATA (NAME(VSTEST.PLI370.VSIOKS.DATA)) -
         INDEX (NAME(VSTEST.PLI370.VSIOKS.INDEX)) -
         CATALOG(UCVSTEST)
/*
//
J
"$MVS/tk5-run" "$W/define.jcl" > "$W/define.out" 2>&1 || { echo "vsamio.sh: the define job failed"; exit 1; }
grep -q "MAXIMUM CONDITION CODE WAS 0" "$W/define.out" || { echo "vsamio.sh: the KSDS was not defined ($W/define.out)"; exit 1; }
python3 -I "$P/tools/run370.py" --out "$W/out" "$W/vsioload.pli" "$W/vsioread.pli" "$W/vsiorand.pli:$W/vsiorand.in" > "$W/run.log" 2>&1
pass=0; fail=0
for n in vsioload vsioread vsiorand; do
    N="$(echo $n | tr a-z A-Z)"
    rc="$(cat "$W/out/$N.rc" 2>/dev/null)"
    if [ "$rc" != "cond 0000" ]; then
        echo "FAIL $n: ${rc:-no result}"; fail=$((fail + 1)); continue
    fi
    sed -e 's/ *$//' -e '/^$/d' "$W/out/$N.out" > "$W/$n.norm"
    want="$(awk -v n="$n" '$2 == n { print $1 }' "$T/vsamio/expected.sha256")"
    got="$(shasum -a 256 "$W/$n.norm" | cut -d' ' -f1)"
    if [ -n "$want" ] && [ "$got" = "$want" ]; then pass=$((pass + 1))
    else echo "FAIL $n (its output: $W/$n.norm)"; fail=$((fail + 1))
    fi
done
echo "$pass passed, $fail failed"
[ $fail = 0 ]
