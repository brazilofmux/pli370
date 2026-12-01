# Provenance

The front end here is a copy of pli, the PL/I compiler in the SLOW-32
tree (`pli/`, to be published in
[slow32-public](https://github.com/brazilofmux/slow32-public)), taken at
the SLOW-32 tree's commit `214d6ffe` on 2026-12-01, its milestone P1.
It is a copy, not a submodule: the S/370 port must be able to change
without breaking SLOW-32, and the other way round.  Front-end fixes are
made in pli first, gated there (`pli/tests/run-tests.sh`), and pulled
here by hand; each pull updates the commit and the table below.

| here | there |
|---|---|
| `src/pli.c`, `src/pli_*.h`, `src/pli_lexer.rl`, `src/gen_lexer.sh` | `pli/src/` -- the front end, unchanged |
| `src/pli_lexer_gen.c` | `pli/src/`, generated there from the `.rl`; regenerate with `src/gen_lexer.sh` |
| `tests/p1`, `tests/refuse`, `tests/run-tests.sh` | `pli/tests/`: the programs, their SLOW-32 output (`.expected`), what PL/I (F) (`.plif`) and Iron Spring (`.iron`) printed for them, and `ORACLE-NOTES` |
| `tools/plfrun`, `tools/isrun`, `tools/ironspring.Containerfile`, `tools/README.md` | `pli/tools/`: the oracle runners |
| `ref/slow32/` | `pli/runtime/libpli.c`, `pli/runtime/build.sh`, `pli/build.sh`, `pli/compile.sh`, `pli/README.md`, `pli/docs/impl.md`, as they were: the reference for `runtime/` and the build here |

`pli.c` includes the HIR optimizer and the SLOW-32 back end from
`fortran/src` in the SLOW-32 tree, by include path, together with
f77's contract headers (`f77_shim.h`, `f77_contract.h`); none of those
are copied here.  That build is pli's own and stays possible
(`cc -I ../slow-32/fortran/src src/pli.c`); the build here is the
S/370 one.

## The back end: fort370

The S/370 back end is fort370's ([fort370](https://github.com/brazilofmux/fort370)),
copied at fort370's commit `96cb407` (2026-11-03) on 2026-12-01.  Like the front end, a copy: it will grow
what PL/I needs (frames on a stack, packed decimal) that FORTRAN never
will.

| here | there |
|---|---|
| `backend/hir.h`, `hir_ssa.h`, `hir_opt.h`, `hir_licm.h` | `backend/` -- the optimizer, target-independent, as fort370 has it |
| `backend/hir_burg_s370.h`, `hir_regalloc_s370.h`, `hir_codegen_s370.h`, `s370_hfp.h`, `s370_rtnames.h` | `backend/` -- the S/370 target |
| `backend/f77_shim.h`, `f77_contract.h`, `f77_arena.h` | `src/` -- the contract between fort370's front end and its back end, and its table arena |
| `tools/run370.py` | pasc370's `bench/run370.py` at `9c60113`: the job that puts a host-linked module aboard through fort370's HEXIN and runs it; SYSPRINT and its capture are this repository's (as `tools/plfrun` has PL/I (F)'s) |

`s370/` (what fits pli's front end to that back end), `runtime/` and
`tests/run370.sh` are this repository's own.

Changed here, each change marked `pli370:` in the file:

- `backend/s370_rtnames.h`: the PL/I run time's entry points, called
  by C's convention; `main` is C's `MAIN`, not fort370's `F77MAIN`.
- `backend/hir_codegen_s370.h`: data another module defines (the run
  time's `pli_sysprint`) is declared `EXTRN`; the storage model of S1
  (the PL/I stack, RECURSIVE procedures' frames on it, `HI_GETSP` and
  `HI_SETSP`); string constants in the system's code page.
- `backend/hir.h`: `HI_GETSP` and `HI_SETSP`, as SLOW-32's HIR has
  them.

The other nine are byte-identical to fort370's at `96cb407`; their
SHA-256 at the copy (and of the three above before their changes):

```
0ebda56e79db1f766a646c2fb88658d27ce0091a739ea1963cc6615de1c94ad4  backend/f77_arena.h
6d0787d8812dca2627847df8e33567672de1fc571bec26e73a9392a2f5e727ce  backend/f77_contract.h
24d21217c7ec90d2a1fb037cab33b959940f81016dc0eefa5d60c9489b8cf930  backend/f77_shim.h
405822511ee422ea02fa608a0d129e83eb78cf23ab305329ab9e355cc8e6a247  backend/hir_burg_s370.h
732b804885f4bc89d8f75f445cb066e58e0898edff644753918633b3ad80effa  backend/hir_codegen_s370.h
1cd3cf45cf7969e0f1e2413f0c94f8c7fbe0b6f2df94bc31be2576e934d1c993  backend/hir_licm.h
5e5ddac1405633f1be0330475973f433bf85e82f73e9926cf08fe847ae3e0360  backend/hir_opt.h
a3dfbf5707ff54f56086e681360e0fae2c2918b36f90071db1cea95102e86246  backend/hir_regalloc_s370.h
5aa9213f2a139709e423bed7ea379dd4c01ad7451d55dc776cd03eddcbb38eb9  backend/hir_ssa.h
e90d9e2a31dd1530906b1345651f334fbf426c1817c864665c5e72b4d744943f  backend/hir.h
95e7971c259b3157fcdba0170a2c7febac40fe230fe543163773553d92a422ec  backend/s370_hfp.h
7609530302edbcbdba35b366548c516ed7ce04e85aefcd4520c3511d26498d54  backend/s370_rtnames.h
```

To see what fort370 has changed since, or what this side has:

    for f in backend/*.h; do
      case $f in */f77_*) o=../fort370/src ;; *) o=../fort370/backend ;; esac
      diff "$f" "$o/$(basename "$f")"
    done

## Checking a copy

The copied front end is byte-identical to its original at `214d6ffe`,
but for `src/pli.c`'s back-end selection (`docs/FRONTEND-NOTES.md`)
and `src/pli_lexer_gen.c`'s `#line` directives, which pli's named by
the path of the tree it was generated in; here it is generated from
inside `src/` (`cd src && ragel -G2 -o pli_lexer_gen.c pli_lexer.rl`),
so they name the `.rl` relatively.  Its SHA-256 at the copy (those
two files' before the changes):

```
065d652b5fd1f00d3e7c9d8c4b0730ecb2a3508cda3623e0fd68b19c2ebd2c94  src/gen_lexer.sh
fba7c2fd87ccbb340ced9a4bfbe4b3347aa6ee0cca27e91747cd0646129b37fe  src/pli_lexer_gen.c
4928ee115727c92a04630817930ebfa5a62f720528149eb00180ea8897b97b7f  src/pli_lexer.rl
34a9a46ce2ccbcc42fe1cf68fe07339a6b938ca910d1765785213fe425394ddc  src/pli_lower.h
9139971aa6f50f27cb3416012615c89d259a003f22aa0d293762a8d949346bbc  src/pli_parse.h
cd985358771795b246d6191301df022f48ee7c92dfec2c6f2f745393b46ce455  src/pli_stmt.h
ceec6ce30212b62b6627d1c8a1c126f9fd5ea8bbbefe47bd0e988d3c11f52479  src/pli_walk.h
7e5c5d0e09be0d95a8259815a6886b2d48b49c4e132d931a8e1ba97d0d6c178f  src/pli.c
```

To see what pli has changed since:

    for f in src/pli.c src/pli_*.h src/pli_lexer.rl; do
      diff "$f" ../slow-32/pli/src/$(basename "$f")
    done
