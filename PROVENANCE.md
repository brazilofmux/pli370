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
are copied here.  The S/370 back end will come from fort370's
`backend/` and its contract, with this file saying from which commit.

## Checking a copy

The copied front end is byte-identical to its original at `214d6ffe`.
Its SHA-256 at the copy:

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
