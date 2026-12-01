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
`9ec24657`).  Taking
the `#ifdef`s into pli would make `src/pli.c` a copy again.

## pli is written to SLOW-32's later contract (2026-12-01, S0)

fort370's back end and its `f77_contract.h` were copied from SLOW-32 at
`2245be78` (2026-10-12).  pli uses what came after: growable tables
(`hir_carg_room`, `hl_param_room`, `f77_alloca_add`), `ps_galign` and
`ps_gconst`, and the kinds `HI_GETSP`/`HI_SETSP`.  Nothing to fix in
pli; `s370/pli_s370_hir.h` supplies the first ones against fort370's
fixed tables, and `backend/hir.h` has the two kinds (74 and 75 here,
since fort370 gave 73 to `HI_FABS`).

## tests/p3/retstar.pli recurses without RECURSIVE (2026-12-01)

REPEAT and ONES there call themselves and are not RECURSIVE, which G
requires of a procedure activated while active (G 6.3.1).  pli370
gives such a procedure a static area (docs/PLAN.md, S1), so on MVS the
inner activation overwrites the outer's and the program loops to
S322; with RECURSIVE added it prints `.expected` byte for byte.
Asked of pli: RECURSIVE in the test, and the direct self-call of a
procedure without it refused, as G makes it an error.
