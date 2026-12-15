# Provenance

The front end here is a copy of pli, the PL/I compiler in the SLOW-32
tree (`pli/`, to be published in
[slow32-public](https://github.com/brazilofmux/slow32-public)), taken at
the SLOW-32 tree's commit `458d0136` on 2026-12-14: its milestones P2
(PL/I's data), P3 (storage and procedures), P4 (conditions), P5 (stream
I/O, EDIT, pictures), P6 (record I/O, %INCLUDE, %REPLACE), and the three
seams this side asked for to run the compiler on MVS, and decimal
constants made FLOAT as their text (storage and procedures: up-level references,
BASED, DEFINED, separate compilation, non-local GO TO, ENTRY
variables, AREA and OFFSET, RETURNS(CHARACTER(*)), REFER, INITIAL in
arrays of structures, BASED extents by expressions), with the S/370 forms this side asked for (native long
FLOAT, FLOAT constants as their text, STATIC images in S/370's bytes,
binary constants apart from text).  Taken first at `214d6ffe`, its
milestone P1, then at `96421976`, `8a91f40a`, `ae945b3c`, `188b2639`,
`9ec24657`, `e656fad5`, `5ee7e166`, `f066a8a5`, `41e3bd37`, `0a4e2761` and
`e77c9038`, the same day.  At `ecea0844` (P7's first): external names of
any length, which the back end hashes, and G's default base, BINARY
(4.5.5.3 Step 2.1: FIXED alone is FIXED BINARY(15)), which changed
nothing any test here compiles to; `tests/p7` and `tests/refuse/bindivc`
came with it, and `tests/refuse/nomain` and `replace`, which pli
dropped at its P6, went.  At `64e02e7b`: IBM's spellings of what G has
(*PROCESS, DO FOREVER, PUT (list), A, B = e, ITERATE), refused under
`--strict`; and AUTOMATIC INITIAL's runs of one constant replicated at
run time (`pli_replicate`, here `PLIREPL`).  `tests/p7/beyond`,
`initrun` and the refusals' STRICT EXPECT: came with it;
`tests/refuse.sh` checks the refusals here by pli's rule.  At
`0d6d17b6`: ITERATE's block only in a loop with an ITERATE, so that a
loop without one has its old shape (all 67 test sources an earlier
compiler takes compile as they did before `64e02e7b`).  At `6c282594`
(2026-12-02), what this side found with QSAM (S4): a factored FILE
declaration keeps its attributes, RECORD's ONCODEs are (F)'s (21 the
variable smaller than the record), and a scalar CHARACTER VARYING is a
record of its current characters (READ INTO one is the new
`pli_read_into_var`, here `PLIRINTV`); with them an AUTOMATIC
structure's padding zeroed at block entry and ALLOCATE's storage by
calloc, and a DEFINED base neither DEFINED nor BASED (G A14).
`tests/p6/factfile`, `recvar` and `tests/refuse/defbased`, `defdef`
came with it; the two p6 tests' DDs are this side's `.dd`.  At
`1c6dc566` (tests only, the front end unchanged): every test source
within columns 1-71, which PLI370 on MVS reads (1-72) and PL/I (F)
(2-72) both hold -- `tests/p3/entries.pli`, `separate.pli`,
`tests/refuse/barenull.pli` -- and `tests/run-tests.sh`, which now
fails a longer line.  At `55371a5b` (`src/pli_stmt.h` alone): a DO
whose BY has no known sign branches on the sign rather than testing
both comparisons as a value (asked from here, S5:
`bench/sieve.pli` 1.13 seconds to 0.70), and `tests/p7/dobysign`.
At `415b9617` (2026-12-02), pli's P9a: IBM's preprocessor, on
characters, before the lexer (`src/pli_pp.h`, new; the old token pass
over %INCLUDE and %REPLACE went from `pli.c`), taken beyond Subset G
for the CBT tape's programs and refused under `--strict` but for
%INCLUDE; card images (`--margins=L,R`, the records running on as
IBM's do), which on MVS PARM MARGINS(m,n) now gives (`s370/select.py`,
1,72 by default, where pli370's own reading of the margins was);
`--pp`, the preprocessed text; and `HALT;` a null statement
(`ab19659d`).  Three things this side found on MVS were fixed there
first: a short card's last name joined to the next (`2b6d8568`), the
preprocessor's punctuation classed through `PLI_LEX_KEY` against ASCII
codes (`ad6c8f39`), and its UTF-8 column count kept off EBCDIC
(`415b9617`) -- `docs/FRONTEND-NOTES.md`.  `tests/p9`, with PL/I (F)'s
runs (`cards`, `ppf`, `ppref` `.plif`) made here for pli, and
`tests/refuse/pp*` and `halt` came with it; a card-image test says so
on its first line (`/* MARGINS: 2,72 */`), and `tools/run370.py`,
`clg370.py` and `check-asm.py` pass that on.  At `72293e95`, P9b:
the Optimizer's DEFAULT statement, beyond G for the CBT tape (PL/I (F)
has none, so no oracle run), refused under `--strict`; `tests/p9/dft`
and `tests/refuse/dftentry`, `dftstrict`, `dftsystem` came with it.
At `a874e2e3` (2026-12-02), more for the CBT tape, beyond G:
`%INCLUDE`d text's own line numbers in messages; binary constants
(101B) and the string repetition factor (n)'...'; null descriptors,
ENTRY(,X); REFER on more than one member, and not the last; GENERIC;
LABEL INITIAL and subscripted label prefixes; POSITION in DEFINED;
an undeclared % variable taken as CHARACTER; a %DO with neither TO
nor BY done once.  BIT(*) parameters now carry their length, as
CHARACTER(*) ones do -- with `506782b8`, room for it in an up-level
area, which this side found on MVS (`tests/p3/bitstar`).  Seven
programs' assembler changed with it, an INITIAL's store after the
block's jmp_buf slot is allocated (`e35180d1`), nothing else.  Test
names are unique in eight characters on both sides now (pli's
`run-tests.sh`, and `tests/run370.sh` here: on MVS a program's steps
and data sets are named for it); `tests/p9/refer` became `refermny`.
At `c47b9018` (2026-12-03), Subset G's last built-ins and
pseudo-variables: SUBSTR, UNSPEC, STRING and EXPONENT as targets
(`1962eeae`, `cfdc90ed`); STRING, EXPONENT, IDENTICAL, ISOCHAR and
CURRENTSIZE.  The run time's part is this side's: `pli_bitput` (here
`PLIBPUT`), and EXPONENT in S/370's base, 16, where pli's is 2
(`runtime/port.py`).  ISOCHAR's character goes through a target hook
asked from here (`c47b9018`), `pli_s370_isochar` in
`s370/pli_s370_main.h`: the system's code for the ISO control
character, line feed X'25'.  `tests/p2/expon` and `identic` have
`.exp370`s for the two (`tests/EXP370-NOTES`); `tests/p2/strbif.plif`
is PL/I (F)'s run, made here (`8e7d5dbb`).  `tests/refuse/entopts`,
ENTRY OPTIONS(ASM, INTER, RETCODE) refused on SLOW-32, is that side's
only: pli370 is to take it, and `tests/refuse.sh` skips it.
At `37c68781` (2026-12-03): the hooks this side asked for to take
ENTRY OPTIONS(ASSEMBLER, INTER, RETCODE), MVS's linkage, which the
user ruled pli370's (`913839c5`: `s370opts` on an attribute list and
an entry, `pli_s370_options` from `p_attrs` and `pli_s370_call` from
`call_proc`, both defined here in `s370/pli_s370_main.h`); and IBM's
return code on both targets, PLIRETC and PLIRETV (`pli_retc`,
`pli_retv`, here `PLIRETC`, `PLIRETV`), the main stub's result now
the program's -- on MVS the step's completion code, R15 at the C
main's return (`backend/hir_codegen_s370.h`).  `tests/p9/pliretc`,
`pliretc2` (with a `.rc`, the completion code `tests/run370.sh` holds
the step to) and `tests/refuse/pliretc`, `pliretv` came with it.
`tests/s370/asmcall`, `asmrc`, their routines in
`tests/s370/lib/asmsub.asm`, and `tests/refuse/asmfunc`, `asmonly`,
`asmopts` are this side's own.
At `61a1ad60` (2026-12-03): a label on END (G CH75, `e308f162`);
and implicit declaration, IBM's rule, beyond G with a warning
(`07403107`): an undeclared name is the external procedure's,
AUTOMATIC, by the DEFAULT statements and then I-N FIXED BINARY(15),
else FLOAT DECIMAL(6); a FILE or a locator by its use, an IBM
built-in's bare name the built-in.  Link names keep `#` and `@` here
(pli spells them out on SLOW-32 alone).  At first the pass took
INITIAL's `*` for a name, which this side found by two programs'
assembler changing; fixed there first (`61a1ad60`), and a test's
warnings are now held to its `NAME.warn`, or none, on both sides
(`tools/check-asm.py` here).  `tests/p3/endlbl`, `tests/p9/implicit`,
`hashname` and their `.warn`s came with it; the two p9 tests' DDs are
this side's `.dd`.
At `5b145386` (2026-12-04): a SYSIN or SYSPRINT declared with file
attributes keeps them (`pli_file_std`, here `PLIFSTD`), where SYSIN
declared RECORD INPUT had stayed a stream file -- found on this side
by Jay Moseley's KSDSRAND (`tests/vsamio`), PL/I (F) the oracle; and
SYSIN as a RECORD file on standard input is read a card a line,
blanks to 80 (`card_load`), which on MVS is an untitled SYSIN's too.
`tests/p6/sysinrec` came with it, and at `1ebc7075` its PL/I (F)
answer, this side's run (`.plif`, and p6's ORACLE-NOTES line).
At `9d9839b7` (2026-12-04): a pictured value converted to a character
string is its characters (X3.74 9.6.1.5 Case 4), where it had been the
number's conversion -- found on this side by KEYFROM of a PICTURE
key, PL/I (F) the oracle; A and L format of a picture through a new
run-time entry, `pli_eout_pic` (here `PLIEOPIC`).  `tests/p6/picchar`
came with it; its keyed data set's DD is this side's `.dd`.  Its tests
at `1721dd4a`: p2/strbif's `.plif` single-spaced, as PL/I (F) prints
it (this side's run).
At `99d6a8b4` (2026-12-05), pli's P10 so far, beyond G: IBM's
checkout conditions SUBSCRIPTRANGE, STRINGRANGE and STRINGSIZE, and
condition prefixes on statements (`--prefix=` IBM's PREFIX option); DO
with several specifications; SIGNAL of a disabled condition a null
statement; PUT DATA and GET DATA, NAME(file) and DATAFIELD -- the run
time's new entries `pli_strg`, `pli_put_data`, `pli_put_data_name`,
`pli_put_data_pic`, `pli_put_data_end`, `pli_get_data_name`,
`pli_gd_is`, `pli_gd_sub`, `pli_gd_noname` and `pli_datafield` (here
`PLISTRG`, `PLIPDATA`, `PLIPDNAM`, `PLIPDPIC`, `PLIPDEND`, `PLIGDNAM`,
`PLIGDIS`, `PLIGDSUB`, `PLIGDNON`, `PLIDATAF`).  Their PL/I (F)
answers (the `.plif`s, p10's ORACLE-NOTES) are this side's runs.
`tests/p10` and seven refusals came with it; three tests' assembler
changed only in order and registers (SUBSTR's lowering), and all
three run as before.  `tests/run370.sh` and `tools/check-asm.py` read
a test's `/* PREFIX: c,... */` as they read MARGINS, and
`s370/select.py` makes PARM PREFIX(c,...) pli's `--prefix=` on MVS
(`tools/clg370.py` and `tools/mvscc.py` pass it).
At `a77d9d63`, `9d632e5b` and `616a0940` (2026-12-05), more of P10:
CONTROLLED variables and parameters, ALLOCATE (extents, `*`, INITIAL),
FREE and ALLOCATION, each generation from the run time's heap
(`pli_ctl_alloc`, `pli_ctl_cur`, `pli_ctl_free`, `pli_ctl_count`, here
`PLICTLA`, `PLICTLC`, `PLICTLF`, `PLICTLN`); and IBM's FIXED BINARY
division and FIXED BINARY(p,q) (`pli_bin2dec`, `pli_dec2bin`, here
`PLIB2D`, `PLID2B`).  The CONTROLLED tests' PL/I (F) answers are this
side's runs (batch 4; p10's ORACLE-NOTES says where F's own faults
shaped the decks).  `tests/p10/ctl`, `ctl2`, `ctlparm`, `bindiv`,
`bindivr` and eleven refusals came with them; `refuse/ctl` went.  No
earlier test's assembler changed.
At `db2c0f9c`, `ebfb63ed`, `ccc1710f` and `69faef86` (2026-12-05), more of P10:
PL/I (F)'s POLY, ERF, ERFC, COUNT and NULLO, and REPEAT of a bit
string (`pli_count`, `pli_bitrep`, here `PLICOUNT`, `PLIBREP`); GET
LIST leaving the linemark after a line's last item; IBM's implicit
conversions among computational types (`--strict` refuses them); and
several external procedures in one source, with an ENTRY declared
bare called with arguments; DO with a control variable not arithmetic
(`DO P = HEAD REPEAT P->NEXT`, the Optimizer's; PL/I (F) has no
REPEAT).  `tests/p10/convspec`, `fbif`, `getskip`, `implconv`,
`multproc`, `dorepptr` and eleven refusals came with them.  ERF and
ERFC are PLIRT's own (`runtime/port.py`), from fort370's EXP, SQRT
and ATAN: libc370 and fort370's library have neither.  Two tests'
assembler changed: `p3/areas` (POINTER of an offset now tests for
NULLO, -1) and `p3/areas2` (registers only).  This side's `gen_data`
writes an EXTERNAL once per assembly now, as several procedures in a
source need (`multproc`'s TOTAL was a CSECT and a COM, which IFOX00
refuses); `p10/ctl2` lost a second, harmless COM of its E.
At `97840ae3` and `bb6b8c80` (2026-12-05), the ENTRY statement: a
procedure with entries is one local unit, NAME.body (hashed, as
HOST.NAME is), and its name and each entry's are stubs that call it.
This side's `s370/pli_s370_main.h` gives a stub its procedure's
storage: a RECURSIVE procedure's stubs take a frame on the PL/I stack
(`p10/entryrec`'s COUNTDN calls itself through its stub).  Also a
preprocessor fix (a STATEMENT procedure's keyword argument whole).
`tests/p10/secentry`, `intentry`, `entryrec` and two refusals came
with them; `p9/ppproc` grew a case.  No new run-time entries.
At `9880ca60`, `a4352603` and `379689b8` (2026-12-05), the rest of
P10 as this side asked for it: contextual external entries, a level
1 alone, LIKE, several labels on a statement, CONDITION implicit,
BY NAME, RETURNS of POINTER and the rest, ENTRY members; EVENT, and
WAIT on MVS alone, through this side's `pli_s370_wait`
(`s370/pli_s370_main.h`) and `runtime/pliwait.asm` (PLIWAIT, MVS's
WAIT on an ECB list; `tests/s370/wait`).  Also two fixes this side
reported or needed: a statement's labels placed before its saved
stack top (CBT269/ADVNTOPT), and a structure member as an argument
passed by reference.  Labels and line numbers now come first in
every labelled statement, so 67 tests' assembler moved; all run as
before.  `refuse/eventwt` is SLOW-32's alone here (`tests/refuse.sh`).
At `21c570e8` (2026-12-06), fixes a review made on this side and sent
back: a statement's NOOVERFLOW, NOUNDERFLOW and NOZERODIVIDE ride in
the high byte of the line the run time and HI_LINE are given
(`hw_cond_line`; PLI_HW_CONDITIONS alone), a prefix on SELECT is
kept, a repetition factor's overflow is caught before the multiply,
and STATIC BIT INITIAL converts its constant as an assignment would;
pli also made a picture's `)` a pair with `(`, and bounded the
preprocessor's output.  `p10/bitinit`, `bitineg`, `selpfx` and four
refusals came with it.  No new run-time entries.
At `07f0e1e7`, the hooks this side asked for its listing (issues #1
and #3): `pl_nwarn`, the warnings counted for return code 4;
PLI_MSG_HOOK, each message to `pli_msg_hook`; and PLI_STMT_HOOK, each
statement's number as PL/I (F) numbers it to `pli_stmt_hook`
(`s370/pli_s370_list.h`).  `tests/stmtno` came with them, F's numbers
for three probes, which `tests/listing.sh` holds the listing to.
At `866dda95`, the reference hook for XREF (issue #3): under
PLI_REF_HOOK each name written in a statement, resolved again after the
statement is lowered, goes to `pli_ref_hook` with F's statement number,
once an appearance; the standard files and the built-ins used
undeclared with no Sym; and `implicit` on the Syms implicit declaration
makes, F's blank DCL NO.  pli's `tests/stmtno/xref.refs` is pli's own
output; this side holds the table to PL/I (F)'s, `tests/listing/atr1`,
`atr2` and `xr3`, measured on TK5.
At `1670a642`, a DEFINED refused says why and what to write instead,
once at the DECLARE (a user's report); `tests/refuse/defredef` came
with it.
At `91573ae7` and `58e13487`, asked for from this side's manual
(docs/FRONTEND-NOTES.md, 2026-12-06): structures mapped by IBM's
structure-mapping algorithm, UNALIGNED honoured (`tests/p10/structmap`,
held to PL/I (F)'s run); ONCHAR, ANY, ALL, PRECISION and MAX and MIN
of any number of arguments (`tests/p10/fbifs`); F's built-ins pli does
not take refused by name; an unused bad DEFINED refused; and a
nonvarying argument to a CHARACTER(*) VARYING parameter passed as a
VARYING dummy (`tests/p10/varydum`).  libpli's `pli_onchar` and
`pli_onchar_set` are PLIONCHR and PLIONCST here.
At `2118a421`, `09a3d425` and `5d7c4a5c`: a structure assigned a
scalar (`tests/p10/structsc`); binary constants with a fraction or
exponent, EXIT, and F's GENERIC(E ENTRY(...)) (`bincon`, `genf`); and
UNALIGNED bit strings packed to the bit, as F packs them (`bitpack`,
`bitpack2`), through `pli_bitsub` and `pli_bitput`.  libpli unchanged.
At `00697289`: array expressions and cross-sections, rewritten by
the front end into loops of scalar statements (`arrexpr`, `strxsec`,
`strxsec2`).
At `102b59c8`, `89786e61` and `f7d88b2d`, for the CBT tape: REFER
naming a qualified member (`referq`); a complete qualification
naming its item where partial ones are ambiguous (`fullq`); FILE
implied by the other file description attributes (`fileimp`).
At `9f14efc4`, asked for from this side (an ECB in a structure 2 off
its fullword, measured on MVS): a major structure placed at its
alignment plus dwoff/8, as F places it, in every kind of storage
(`strpad`); `fullq` and `fileimp` held to F's run.
At `810b8d68` (`src/pli_stmt.h` alone): a string, arithmetic or
mathematical built-in applied to each element of an array argument
(`arrbif`); a structure assigned another of the same structuring, its
members converted, and an array assigned an array of other attributes
(`strpos`), all IBM's, `--strict` keeping G's rule.
At `6d89a1db`, asked for from this side: SUM and PROD of an array
expression, as F takes them (`sumax`).
At `356cbbe3`, for a reporter's sample programs: an AUTOMATIC
structure's members with bounds and lengths by expressions, as F takes
them (`adjstr`, `adjup`, `adjio`; refused with INITIAL, STATIC,
DEFINED and under `--strict`); LIKE without a level number; LBOUND,
HBOUND and DIM of a member of an array of structures; PUT DATA of a
member array named whole (`pdmemb`).
At `43eb8b71` and `da70967d`, asked for from this side: DISPLAY and
REPLY (`display`, `dispreply`), LOCATE and READ IGNORE (`locate`);
with them, the block prologue in dependency order, INITIAL and a
VARYING array's lengths set in every element (`initdyn`, `varyarr`),
PUT STRING into SUBSTR (`pstrsub`) and partial qualification matched
along the whole path (`qualpath`).
At `d4e21677`, asked for from this side: the prologue's dependency
matrix never a request for 0 bytes (libc370's calloc(0) is NULL, and
PLI370 on MVS stopped with "out of memory" on a block without
variables).
At `571b2ca5`, `ad1cf250` and `49b3d073`, asked for from this side:
a `*PROCESS` statement continued onto the lines after it (`proccont`,
`procnosc`); iSUB defining, and a correspondence-defined array of
strings of another length mapped element by element (`isub`,
`isubbif`); PL/I (F)'s character-string and floating-point pictures
(`picchr`, `picflt`, `picval`).
At `c9e4e9cf`, asked for from this side: negative scale factors,
FIXED DECIMAL(7,-2) and FIXED BINARY (`negscale`); the decimal
descriptor's scale a signed byte, which the back end's packed decimal
decodes so too.
At `ade0ff9f`, asked for from this side: the sort interface, F's
IHESRTA to IHESRTD and the later PLISRTA to PLISRTD (`sortabc`,
`sortd`, `sortplis`).
At `293b16f0`, `f8693dd8`, `4eabd8c5` and `79990d2f`: UNSPEC of a
CHARACTER(*) or BIT(*) parameter, a bit string's UNSPEC its own bits
and a VARYING string's its prefix and current characters
(`unspstar`); a scale factor past the precision, FIXED DECIMAL(3,5)
(`scalebig`); the overpunched T, I and R and the Y picture characters
(`picover`).
At `6187dc42`, `b733409f` and `1cfcd8d5`: the picture scaling factor F(n)
(`picscale`); F's dump and checkpoint calls, IHEDUMC/J/P/T, IHECKPS/T
and IHEREST/N, and the later PLIDUMP, PLICKPT, PLIREST and PLICANC
(`dumps`, `ckptf`, `restart`).
At `20e6b37d`: the CHECK condition and prefix, ON, SIGNAL and REVERT
CHECK (`check1`, `check2`).
At `e03a9092`, `66254921`, `b83aec76`, `0a9b2841`, `cfba7bb2`,
`255bc2c8` and `3661fd26`: EVENT on record I/O and DISPLAY, WAIT's
input/output events, COMPLETION and STATUS, BUFFERED and UNBUFFERED
(`evio`, `evbuf`, `evuse`, `evkey`, and `evwait`, split from evio
at `82646b53`, pli's tests alone); EXCLUSIVE files, READ NOLOCK and
UNLOCK (`excl`); COMPLEX data, its arithmetic, built-ins, input and
output and the C format item, pictures and STATIC INITIAL (`cplx1` to
`cplx3`, `cplxabs`, `cplxbif`, `cplxchar`, `cplxcnv`, `cplxerr`,
`cplxget`, `cplxini`, `cplxio`, `cplxmath`, `cplxpic`, `cplxpoly`,
`cplxret`); PUT LIST of a pictured element (`picput`); DELAY
(`delay`).
At `8424f8f1`: IBM's tasks refused by name, `CALL ... TASK` and the
TASK attribute (`refuse/calltask`, `refuse/dcltask`).
At `dac3924d`, `16be8ba6`, `a86dbd07` and `14158562`: A and L format
items a run at a time, CHAR(1) moved and compared in place, a carriage
return data but before the line's end (`linecr`); ENVIRONMENT(TYPE(U)),
whose FILEREAD and FILEWRITE an S/370 build refuses by name
(`refuse/fileread`; pli's P11 tests of TYPE(U) and of its 16 MB heap
are not copied, being the workstation's).
At `325cb6fa`, `d9756126`, `4b5fc782` and `c7f66a11`: a frame realigned
for a doubleword member (`fn->bit_width`, which S/370 does not need:
`backend/f77_shim.h` below); a main procedure's parameter, IBM's PARM
(`mainparm`, `mparmstr`, `mparmnon`; the GO step's PARM from
`NAME.args`, `tools/run370.py`), whose refusals of other parameter
lists pli refuses on S/370 too since `062be216` (`refuse/mparm2`,
`refuse/mparmch`); hexadecimal strings refused by name
(`refuse/hexstr`, `refuse/bitradix`); `%INCLUDE SYSLIB(NAME)` includes
the member, which it had lost (`incdd`).
At `498cea40` a block's names are hashed once it has many (the
output unchanged); at `458d0136` the string table of SLOW-32's
`f77_contract.h` grows, which `backend/f77_contract.h` does too
(below; `p10/strtab`, one procedure of 9000 statements, is past
PLI370's own limit there: `.no370`, held as return code 12 by
`tools/check-asm.py`, and `s370/strtab30` instead).
`ref/slow32/libpli.c`, the run time's reference, is at `c7f66a11`
(the PARM, PLIMPARM, from libc370's argv); before it at `14158562`
(output runs; the line read by getc in PLIRT, libc370 having no
getline; FILEREAD and FILEWRITE ported, never called); before it at
`3661fd26` (DELAY; PLIRT's sleeps by libc370's usleep; COMPLEX's hypot is
PLIRT's); before it at `20e6b37d` (CHECK); before it at `1cfcd8d5` (dumps and checkpoints, each dump
closed when written); before it at `79990d2f` (a scale past the precision); before it at `ade0ff9f` (the sort; PLIRT's SORTIN and SORTOUT are MVS records); before it at
`c9e4e9cf` (negative scales); before it at `49b3d073` (F's pictures; PLIRT converts their decimals to FLOAT exactly);
before it at `da70967d`
(DISPLAY, LOCATE, READ IGNORE; PLIRT's DISPLAY is WTO and WTOR);
before it at `91573ae7` (ONCHAR's position); before it at `ccc1710f`
(COUNT, REPEAT of bits, GET LIST's linemark); before it at `616a0940`
(CONTROLLED, FIXED BINARY(p,q)); before it at `99d6a8b4`
(P10's first entries); before it at `9d9839b7` (`pli_eout_pic`); before it at `5b145386` (`pli_file_std`,
`card_load`); before it at `37c68781`
(`pli_retc`, `pli_retv`; at `cfdc90ed` `pli_bitput` and EXPONENT's
`MF_` codes); before it at `6c282594`, and at `64e02e7b`
(after `e285ba9f`, 0**0 is 0, G 9.4.2.15 Case 2.2; then FIXEDOVERFLOW
for a decimal result past its precision), neither of which changed
`pli/src/`; `tests/p2/power0.pli` and `tests/p4/fofl.pli` came with them.
It is a copy, not a submodule: the S/370 port must be able to change
without breaking SLOW-32, and the other way round.  Front-end fixes are
made in pli first, gated there (`pli/tests/run-tests.sh`), and pulled
here by hand; each pull updates the commit and the table below.

| here | there |
|---|---|
| `src/pli.c`, `src/pli_*.h`, `src/pli_lexer.rl`, `src/gen_lexer.sh` | `pli/src/` -- the front end, unchanged; `pli_pic.h` is the run time's too (`runtime/plirt.c` includes it as pli's `libpli.c` does) |
| `src/pli_lexer_gen.c` | `pli/src/`, generated there from the `.rl`; regenerate with `src/gen_lexer.sh` |
| `tests/p1` ... `tests/p9`, `tests/refuse`, `tests/run-tests.sh` | `pli/tests/`: the programs, their SLOW-32 output (`.expected`), what PL/I (F) (`.plif`) and Iron Spring (`.iron`) printed for them, and `ORACLE-NOTES` |
| `tools/plfrun`, `tools/isrun`, `tools/ironspring.Containerfile`, `tools/README.md` | `pli/tools/`: the oracle runners; `plfrun` here adds `PLFDD`, a file of DD cards for GO (`tools/run370.py --dd-cards`) |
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
| `runtime/f77dtoa.c`, `runtime/f77dtoa.h` | `runtime/s370/` at `96cb407`: exact decimal digits of an HFP double (FLOAT's output, `runtime/port.py`); unchanged, SHA-256 `bd229107d5104abfb462661fc1f8234a1b309caa73f3a268e66f9a52f25f4edd` and `87757ab78424d7fda6daa16c7aa1c6bf102e1bfc84c58b5dfa064c9d906b6ffc` |
| `runtime/f77math.c`, `f77m.h`, `f77msum.h`, `f77xsum.asm` | `runtime/s370/` at `96cb407`: the mathematical functions' cores, written for HFP (`runtime/port.py`); unchanged, SHA-256 `3fd349f0c00df6d30c26cf997bbe17aff3db84a48a7d347121222760aa07409c`, `14c0633b973a6af865e444f51e133377e10239272b8534884b6558dab135a5f4`, `39ddc17945dbebcd4b82fe7042471710d13e7e2da428617752255a20960587a1`, `f11469708a7c2b5d6937a331985a5623ff1c2ec96ec463789be8c43905be167c` |
| `tools/mkrtlib.py` | fort370's `bench/mkrtlib.py` at `1078982`: the run time as a PDS of object decks (PLIRT), IEBUPDTE input, zero-filled, libc370's names made private -- with `$`, not `#`, which pli370's internal names begin with; the probe a PL/I program; the proof every test main program |
| `jcl/PLICLG.jcl` | fort370's `jcl/F77CLG.jcl` at `1078982`: compile, assemble, link, go; `jcl/PLICC.jcl` this repository's, compile and assemble into an object library |
| `tools/xmitpds.py` | fort370's `bench/xmitpds.py` at `a7262e0`: a PDS of 80-byte members as a TSO TRANSMIT file (PLIRT.xmit) |
| `tools/mktape.py`, `tools/tape-test.py` | pasc370's `bench/mktape.py` and `bench/tape-test.py`, both at `9e594e9`: the package on a standard-label AWS tape, and its install from it on TK5 |
| `tools/run370.py` | pasc370's `bench/run370.py` at `9c60113`: the job that puts a host-linked module aboard through fort370's HEXIN and runs it; SYSPRINT and its capture are this repository's (as `tools/plfrun` has PL/I (F)'s) |

`s370/` (what fits pli's front end to that back end), `runtime/` and
`tests/run370.sh` are this repository's own; `runtime/plisam.asm`
(ISAM) follows the recipe of cobc370's `docs/ISAM-NOTES.md`.

Changed here, each change marked `pli370:` in the file:

- `backend/s370_rtnames.h`: the PL/I run time's entry points, called
  by C's convention; `main` is C's `MAIN`, not fort370's `F77MAIN`.
  On MVS, `s370/select.py` makes PLI370's PARM `--strict` alone mean
  --strict with SYSIN and SYSPUNCH.
- `backend/hir_codegen_s370.h`: data another module defines (the run
  time's `pli_sysprint`) is declared `EXTRN`; the storage model of S1
  (the PL/I stack, RECURSIVE procedures' frames on it, `HI_GETSP` and
  `HI_SETSP`); string constants in the system's code page; FIXED
  DECIMAL in line; internal procedures' names; `s370_pre_operand`, a
  fix to fort370's `s370_hoist_bases` (below); and the compilation with
  C's `main` (OPTIONS(MAIN)) given an entry point, `PLI@GO`, which goes
  to libc370's `@@CRT0` and which its END card names, as fort370's
  `F77@GO` for a main program, so that IEWL links it from PLIRT.  An
  external name longer than eight characters is hashed as an internal
  procedure's is (# and seven base-36 digits), so that every
  compilation that names it agrees.  In-line decimal arithmetic tests
  its result against its precision before storing it, and on overflow
  makes the call, whose run time raises FIXEDOVERFLOW
  (`s370_dec_put`).  A fourth data base when three do not reach a
  procedure's static area; past the four bases' 16K the compile ends
  with return code 12, a compiler limit (Appendix A of the manual).
- `backend/f77_contract.h`: the string table grows, as SLOW-32's at
  458d0136: it held 8192 constants unchecked, and past them a
  compilation lost its last procedures' constants without a word.
  The S/370 code generator's per-string tables (`s370_str_lbl`,
  `s370_str_unit`, `s370_str_bin`, from `hir_codegen_s370.h` and
  `s370/pli_s370_hir.h`) grow with it.
- `backend/f77_shim.h`: `bit_width` on the unit's Node, which pli's
  lowering sets (325cb6fa) and the S/370 code generator does not read:
  every object of a unit's area is on a doubleword, and a frame, a
  multiple of 8, is taken below a top that starts on one (five
  activations of a RECURSIVE procedure checked on MVS).
- `backend/hir.h`: `HI_GETSP` and `HI_SETSP`, as SLOW-32's HIR has
  them; `HI_LINE`.
- `backend/hir_opt.h`: a divide whose value is unused is kept (its
  ZERODIVIDE).
- `backend/hir_burg_s370.h`: `REG: ADDI(FADDR)` only when the ADDI
  itself is a static address (`bg_faddr_ok`), as its LA is emitted
  from the ADDI's own chain; an ADDI on an ALLOCA-plus-index ADD of
  another block is not (fort370 has the same code).
- `backend/hir_licm.h`: a loop's body the union of every latch's, as
  SLOW-32's `fortran/src` has it since `1719cdfb` (selfhost ISSUES-122;
  fort370 has the per-latch code still).

The others are byte-identical to fort370's at `96cb407`; their
SHA-256 at the copy (and of those changed above, before their changes):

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

The copied front end is byte-identical to its original at `458d0136`,
but for `src/pli.c`, which is pli's with the S/370 back-end selection
made by `s370/select.py` (`python3 -I s370/select.py
../slow-32/pli/src/pli.c src/pli.c`; `docs/FRONTEND-NOTES.md`).
Its SHA-256 at the copy (`src/pli.c`'s before that change):

```
6b19dd191f31ae0bd26198d5dccc77aad26793817e55ee5b9136781dc297a8be  src/gen_lexer.sh
54e68aa6c13b2d27f7096b65e8555a9045871b7ebf3548c59fb242ddd0a2ed73  src/pli_lexer_gen.c
b89a4b7dd828a999757925dd650603d34b71f24248c00205bf85a133023f1dd3  src/pli_lexer.rl
c0d56d32681eba8e854deb53a39ea0fabbcba89c9a7de81e25cb489b346b83c3  src/pli_bits.h
276f9542e5b17ac9f0068611c3dc946714a3cb1edf7e8d49228a7136c5e76885  src/pli_float.h
83d908bd112e27ae4a1b668bf5eed82d16a7c4b1cdfb928e66e6a779d1980f2e  src/pli_pic.h
7104f4a0d5cea18a807d935cdc7d8941247f52ccb81d641a89877d552d21e898  src/pli_lower.h
f3ce7d0c5e1b8fa4fa3cc52bf3afad5bb8bb112d53632c163b261dd77fe440a6  src/pli_parse.h
44bfd1dfa7d3d8a0c63c47ed7cc22de5f87e99ecf8709c431f7fe55890ef51b4  src/pli_pp.h
dc4e8c0a5e8105e04bc6e1b8011d900a1b691b1bf19f3ecb282492ae1e761dfe  src/pli_stmt.h
11e3a8d7cb27135491d35d770c777b152385c2ef6844f5446461f40da661ceeb  src/pli_walk.h
8abbf39cbbb64ca124eb23d753c27f359601ea5a7b51ee3c30d8a3f003741d09  src/pli.c
```

To see what pli has changed since:

    for f in src/pli.c src/pli_*.h src/pli_lexer.rl; do
      diff "$f" ../slow-32/pli/src/$(basename "$f")
    done
