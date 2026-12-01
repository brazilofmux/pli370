# Front-end notes

What this side has found in the front end (src/, a copy of pli), for
the SLOW-32 side to fix there, and what was done here meanwhile.  An
entry goes when the fix has been pulled (PROVENANCE.md).

## The back-end selection in pli.c (2026-12-01, S0)

`src/pli.c` here differs from pli's at `214d6ffe` by its back-end
selection only, as the plan allows: with `-DPLI_TARGET_S370` it
includes `pli_s370.h`, `pli_s370_hir.h` and `pli_s370_main.h` (pli370's
`s370/`) around fort370's S/370 headers instead of SLOW-32's, skips
`hir_alias.h` (fort370's copy of the HIR predates it), and writes the
assembler through `pli_s370_emit` (fort370's emitter writes a `FILE *`,
SLOW-32's a descriptor).  Without the define it compiles to the same
SLOW-32 assembler as before, every program in `tests/p1` byte for byte.
Taking the `#ifdef`s into pli would make `src/pli.c` a copy again; they
name nothing that exists on the SLOW-32 side, so they cost it nothing.

## pli is written to SLOW-32's later contract (2026-12-01, S0)

fort370's back end and its `f77_contract.h` were copied from SLOW-32 at
`2245be78` (2026-10-12).  pli uses what came after: growable tables
(`hir_carg_room`, `hl_param_room`, `f77_alloca_add`), `ps_galign` and
`ps_gconst`, and the kinds `HI_GETSP`/`HI_SETSP`.  Nothing to fix in
pli; `s370/pli_s370_hir.h` supplies them against fort370's fixed
tables.  `HI_GETSP` and `HI_SETSP` are numbered 74 and 75 here, since
fort370 gave 73 to `HI_FABS`: the number is the back end's, and the
front end only names them.

## STATIC INITIAL images: byte order and characters (2026-12-01)

`tests/p1/init.pli` on MVS prints 16777216 for a FIXED BINARY STATIC
INITIAL(1), and `[` `Ø½½½` `]` for a CHARACTER(5) STATIC INITIAL('XY'):
the image pli lays into `ps_ginit_pool` is the host's, little-endian
and ASCII.

- **Byte order** pli has fixed since the copy: its P2b (`cbe4a3bb`)
  writes images big-endian under `PLI_TARGET_S370` (`image_int`), and
  asks this side for `pli_s370_float_image` for FLOAT.  A pull brings
  it.
- **Characters** are still the host's bytes there: its comment says
  "packed decimal and characters are the same bytes on both", which is
  so for packed decimal and not for characters.  An S/370 image wants
  the system's codes -- Hercules' default code page, 1047's but for the
  vertical bar at X'6A', as pasc370 and pli370's string constants
  (`s370_ebc_odd` in `backend/hir_codegen_s370.h`) have them -- for
  every character of a CHARACTER image, through a hook the S/370 build
  supplies as it does for floats (on MVS, where the compiler's own
  characters are EBCDIC, none).

## LENGTH and INDEX: PL/I (F) prints them narrower (2026-12-01)

`chars.pli` and `calls.pli` on MVS print LENGTH's and INDEX's results
as SLOW-32 does, wider than PL/I (F) (`chars.plif`: `        5`, pli:
`             5`): PL/I (F) gives them a smaller precision.  The
two runners pass them as G's answer, but ORACLE-NOTES does not say
why they part; which precision G gives the results is for that side
to settle and write down.

## The generated scanner names a host path (2026-12-01)

pli's `src/pli_lexer_gen.c` carries `#line` directives naming the
`.rl` by the absolute path of the tree it was generated in, because
`gen_lexer.sh` passes ragel absolute paths.  fort370's `gen_lexer.sh`
runs ragel from inside `src/` so that they are relative; pli's should
do the same.  Here the file was regenerated that way (only the
`#line` directives changed); `gen_lexer.sh` is left as pli has it.
