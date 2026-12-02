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

## A factored declaration loses FILE's attributes (2026-12-02, S4)

`DECLARE (A, B) FILE RECORD SEQUENTIAL;` gives A and B no file
attributes: the constant `pli_file_ref` is passed is 0, where
`DECLARE A FILE RECORD SEQUENTIAL;` gives 66.  `merge_attr`
(`src/pli_parse.h`, the factored attributes laid over each name's own)
copies every field of the outer `Attr` but `fattrs`; the fix is
`into->fattrs |= from->fattrs;` there.  A program so declared opens
its files STREAM INPUT by G's defaults, and its first WRITE raises
ERROR (ONCODE 1009, "a record statement on a file not open for
RECORD").  Meanwhile `tests/s370/qsam.pli` declares its files one at
a time.

## RECORD's ONCODEs 21 and 22 are the wrong way round (2026-12-02, S4)

PL/I (F), measured on TK5 (`tests/s370/qsam.pli` and a probe; the
notes in `docs/PLAN.md`, S4): 21 when the record variable is smaller
than the record, 22 when it is larger -- for READ INTO and for WRITE.
`pli_read_into` (pli's `runtime/libpli.c`) raises 21 when the record
is smaller than the variable and 22 when larger, and `impl.md`'s
record I/O item says so; both want swapping.  pli370's own WRITE and
REWRITE checks (runtime/port.py) give (F)'s already.  Meanwhile
`tests/s370/qsam.pli` reads no record into a variable of another size.

## A VARYING record variable (2026-12-02, S4; a question)

`rec_target` (`src/pli_stmt.h`) passes a VARYING variable as its whole
storage, the length halfword and the maximum length.  PL/I (F) writes
only its current characters, and READ INTO one sets its length to the
record's -- how a variable-length data set is read and written on MVS.
To do the same the run time must know the variable is VARYING: a flag
to `pli_write`, `pli_rewrite` and `pli_read_into`, or entries of their
own.  G 8.7.1.2 holds a record to its variable's size, so this is a
ruling for the SLOW-32 side to make, not taken here yet.
