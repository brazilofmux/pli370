# Front-end notes

What this side has found in the front end (src/, a copy of pli), for
the SLOW-32 side to fix there, and what was done here meanwhile.  An
entry goes when the fix has been pulled (PROVENANCE.md).

## The back-end selection in pli.c (2026-12-01, S0)

`src/pli.c` here differs from pli's by its back-end selection only, as
the plan allows, which `s370/select.py` applies to pli's file at each
pull: with `-DPLI_TARGET_S370` it includes `pli_s370.h`,
`pli_s370_hir.h` and `pli_s370_main.h` (pli370's `s370/`) around
fort370's S/370 headers instead of SLOW-32's, skips `hir_alias.h`
(fort370's copy of the HIR predates it), and writes the assembler
through `pli_s370_emit` (fort370's emitter writes a `FILE *`,
SLOW-32's a descriptor).  Without the define it compiles to the same
SLOW-32 assembler as pli's own, every program in `tests/p1` and
`tests/p2` and `tests/p3` byte for byte (checked at the pull of
`e77c9038`).  Taking
the `#ifdef`s into pli would make `src/pli.c` a copy again.

## pli is written to SLOW-32's later contract (2026-12-01, S0)

fort370's back end and its `f77_contract.h` were copied from SLOW-32 at
`2245be78` (2026-10-12).  pli uses what came after: growable tables
(`hir_carg_room`, `hl_param_room`, `f77_alloca_add`), `ps_galign` and
`ps_gconst`, and the kinds `HI_GETSP`/`HI_SETSP`.  Nothing to fix in
pli; `s370/pli_s370_hir.h` supplies the first ones against fort370's
fixed tables, and `backend/hir.h` has the two kinds (74 and 75 here,
since fort370 gave 73 to `HI_FABS`).

## DO ... TO ... BY with a step of unknown sign (2026-12-02, S5)

`do_test_to` (`pli_stmt.h`) tests a BY whose sign is not a constant
as one value, `(up & cv > TO) | (~up & cv < TO)`: both comparisons
made 0 or 1 and combined, every iteration.  On S/370 that is thirteen
instructions a time round (`bench/sieve.pli`'s `DO K = I + PRIME TO
8190 BY PRIME`, where they are most of the inner loop).  Branching on
`up` first, which LICM already holds outside the loop, to a block that
tests `cv > TO` and one that tests `cv < TO`, each a BRC to the exit
or the body, would be about four.  Asked of pli: the same semantics
(G 6.4.4.3), the shape a branch rather than a value.  Done in pli at
`55371a5b` (2026-12-02, its test `p7/dobysign`), pulled.

## The output depends on C's order of argument evaluation (2026-12-02)

C leaves open the order a call's arguments are evaluated in, and the
lowering has calls whose arguments each emit HIR or intern a constant,
so the assembler depends on the host's C compiler.  clang (on every
target), gcc on aarch64 and cc370 (PLI370 on MVS) take them left to
right and agree byte for byte; gcc on x86_64 (Linux, and MinGW on
Windows) does not, and six of the 71 test programs compile to other
assembler, as valid but not the same (pli370's CI, `make check-asm`,
found it).  Known so far:

- `pli_lower.h:1748`, `pli_stmt.h:349` and `pli_stmt.h:1379`:
  `call4("pli_dec_cmp", dec_addr(&x), ddesc(x.t), dec_addr(&y), ...)`,
  where each `dec_addr` of a constant interns it; the two constants'
  labels swap (`tests/p1/bifs.pli`, `p2/decbifs.pli`, `p2/decimal.pli`);
- in `tests/p3/retstr.pli`, `p4/conds.pli` and `p7/beyond.pli` the
  instructions and registers differ, from a call not yet found (it may
  be in the back end, which is this side's to fix).

The fix is to take each such argument into a local first, in order.
To find the rest: build with gcc on x86_64 and with clang, and compare
the assembler of every test program.  Meanwhile pli370's CI and
release builds use clang everywhere.
