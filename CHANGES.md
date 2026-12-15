# Changes

Releases are named for their date.  The MVS package is built by
`make mvs` with its clock pinned, so that the SHA256s beside it
reproduce, and `make zip` puts it, the procedures, INSTALL.txt
(`docs/INSTALL-MVS.txt`), this file, the license and the reference
manual's PDF in `pli370-mvs.zip`.

## 2026-12-14

A bug fix that matters, and the front end at pli's latest.  PLIRT has
changed (a main procedure's PARM, stream output a run at a time):
reinstall it with PLI370.

- Wrong code, fixed: an assignment to a VARYING string more than 4K
  into a procedure's code (about 60 such assignments before it) took
  its length's MIN with a branch that went through R15, the length
  itself, and the MVCL then ran wild (S0C4 or S0C1).  The MIN has no
  branch now.
- More than 8192 string constants in one compilation are kept, where
  those past 8192 were lost without a message.  PLI370 on MVS holds
  3000 in its region and not 6000, and ends with an abend S80A or
  return code 16 (Appendix A).
- `%INCLUDE SYSLIB(NAME)` includes the member (it failed, "no such
  text").
- A main procedure's `CHARACTER VARYING` parameter is the GO step's
  PARM (section 2.7); other parameter lists on a main procedure are
  refused.
- Hexadecimal strings, `'C1'X` and `'F'B4`, are refused by name.
- CHARACTER(1) is moved and compared in line, by a byte's load and
  store; A and L format items move a whole run at a time.
- `ENVIRONMENT(TYPE(U))`, the workstation's FILEREAD and FILEWRITE, is
  refused by name on S/370.

## 2026-12-13

The reference manual, revisited, and in the zip.  The compiler differs
from 2026-12-08's only in what it refuses and how; the run time
(PLIRT) does the same as before, and its members differ only in the
build's date, so reinstalling it is optional.

- **The manual's PDF is in the MVS zip,** `pli370-manual.pdf`, beside
  INSTALL.txt, so whoever has the package has the book for its
  compiler.
- **Appendix A, Limits:** the compiler's tables, on MVS and on a host;
  the largest procedure of each of six shapes that compiles, measured
  by `tools/limits.py`; and a running program's.
- **The manual, read through as a PDF:** two-digit chapters and
  sections fit the contents; a heading is kept with what follows it;
  two lines that began "(F)" are no longer taken for lettered lists.
- **IBM's tasking refused by name.**  TASK, EVENT or PRIORITY on a
  CALL, and the TASK attribute, are refused with a message that says
  multitasking is not taken; they were a syntax error and an unknown
  attribute.
- **A procedure too large for its static area** ends the compile with
  return code 12, a compiler limit, as a table's does; it was 16.
- INSTALL.txt lists the PDF, says what PL/I (F) language is refused
  now (multitasking, ONLOC, ONCOUNT), and counts PLIRT's 192 members
  and 55 aliases.

## 2026-12-08

Most of what PL/I (F) had that PLI370 did not: COMPLEX data, CHECK,
the sort interface, DISPLAY, EVENT on record I/O, EXCLUSIVE files,
dumps and checkpoints, and the rest of F's pictures.  Of F's language
only multitasking (`CALL ... TASK`, PRIORITY) and the built-ins ONLOC
and ONCOUNT are still refused.  The run time (PLIRT) changed:
reinstall it with the compiler.

- **A PRINT file's empty line (#4).**  A line with no characters was
  written as its control byte alone, which some readers of the data
  set took apart; it is the byte and one blank, as F writes it.
- **COMPLEX data:** FIXED and FLOAT, BINARY and DECIMAL; imaginary
  constants, `1.5 + 2I`; the arithmetic, `**`, `=` and `^=`; REAL,
  IMAG, CONJG and COMPLEX, as pseudo-variables too, and ABS; the
  mathematical built-ins SQRT to ATANH of a complex value; the
  arithmetic built-ins part by part; PUT and GET, the **C format
  item**, COMPLEX pictures and STATIC INITIAL.
- **CHECK:** the CHECK and NOCHECK prefixes on a PROCEDURE or BEGIN,
  ON, SIGNAL and REVERT CHECK(name), and the standard action,
  data-directed on SYSPRINT, as F prints it.
- **The sort interface,** F's IHESRTA to IHESRTD and the later
  PLISRTA to PLISRTD, with E15 and E35 exits written in PL/I.  PLIRT
  sorts in storage, so no SORTLIB or SORTWK data sets are needed.
- **DISPLAY** to the operator, a WTO, and **DISPLAY ... REPLY**, a
  WTOR; **LOCATE** and **READ ... IGNORE(n)**.
- **EVENT** on READ, WRITE, REWRITE, DELETE and DISPLAY;
  **COMPLETION** and **STATUS**, as pseudo-variables too; event
  assignment; the BUFFERED and UNBUFFERED attributes.  **EXCLUSIVE**
  files, **READ ... NOLOCK** and **UNLOCK**.  **DELAY(n)**, by
  STIMER.
- **Dumps and checkpoints:** IHEDUMC/J/P/T and PLIDUMP write what the
  run time knows (the ON-units established, the files open) on the
  PL1DUMP or PLIDUMP DD; IHECKPS and PLICKPT return F's codes for a
  checkpoint not taken; IHEREST ends the program.
- **Pictures:** F's floating-point and character pictures, the
  overpunched T, I and R and the zero-blanking Y, and the scaling
  factor F(n).  **Scale factors** below zero, FIXED DECIMAL(7,-2), and
  past the precision, FIXED DECIMAL(3,5).
- **Declarations:** structure members whose bounds and lengths are
  expressions (a reporter's programs, 2026-12-08), iSUB defining and
  correspondence defining, LIKE without a level number, UNSPEC of a
  `CHARACTER(*)` or `BIT(*)` parameter.  `*PROCESS` cards continued.
- **PUT LIST of a pictured array element or structure member** printed
  its numeric value, `$07` as 7; it prints the picture's characters.
- A whole-array GET into a COMPLEX FIXED DECIMAL array stopped the
  compiler ("not a static address"): a back-end fix.
- **TIME and DATETIME have their thousandths** on MVS, from the TOD
  clock; they were always 000.

`--strict` refuses all of these that Subset G does not have.  The
manual covers each, and its first chapter now lists what is taken but
works differently in a program that is one task.

## 2026-12-07.1

More of PL/I (F)'s array and structure assignment, the same day,
found by pli's random test programs run under F on TK5.  The run
time (PLIRT) is unchanged; only the compiler needs reinstalling.

- **Built-ins of arrays:** a string, arithmetic or mathematical
  built-in given an array applies to each element, `B = MOD(A, 7)`;
  SUM and PROD take an array expression, `SUM(A * 2)`.
- **A structure assigned another of the same structuring,** its
  members of other types, each converted; **an array assigned an
  array of other attributes,** element by element.  Both are IBM's;
  `--strict` keeps G's rule.
- One difference stays, the standard's (G 7.6.3): an array assigned
  an expression with no array in it, `D = D(1) * 10 + 1`, gets the
  value computed once; PL/I (F) computes it again for each element.
  The manual's section 1.3.5.

## 2026-12-07

PL/I (F)'s language, asked for while the reference manual was
written: structures laid out and placed as F lays them out, F's
built-ins, array expressions, and more of the CBT tape's programs
compile.  The run time (PLIRT) changed: reinstall it with the
compiler.  The manual is attached to the release
(`pli370-manual.pdf`; `make manual` builds it from `docs/manual`).

- **Structures as PL/I (F) maps them,** by IBM's structure-mapping
  algorithm, held to F's own runs on TK5: members packed with the
  least padding, the structure shifted within its doubleword, an
  UNALIGNED structure's members to the byte and its bit strings to the
  bit.  `1 S, 2 C CHAR(1), 2 W FIXED BIN(31)` puts W at offset 1, as
  F does; it was 4.  And each structure is placed in storage where F
  places it, so every member is on its own boundary: an EVENT in a
  structure is a fullword MVS can POST.  **Records and BASED overlays
  written for the old layout change:** a structure whose members
  already fell on their boundaries is laid out as before.  A VARYING
  member still keeps its length before its characters (the manual's
  section 1.2).
- **F's built-ins:** ONCHAR (also a pseudo-variable), ANY, ALL,
  PRECISION, and MAX and MIN of any number of arguments.  F's
  built-ins still not taken -- ONLOC, the tasking ones, COMPLEX's --
  are refused by name, where they became an EXTERNAL ENTRY the link
  step could not find.
- **Array expressions and cross-sections,** `A = B * 2 - 1`,
  `A = A / A(1)`, `M(I, *) = V`, in assignments, PUT and GET.
- **A structure assigned a scalar,** `S = 0`; **binary constants with
  a fraction or exponent,** `1.1B`, `101E3B` (40); **EXIT**; **F's
  GENERIC form,** `GENERIC(E1 ENTRY(...), ...)`.
- For the CBT tape: REFER naming a qualified member; a complete
  qualification names its member where partial ones are ambiguous;
  FILE implied by the other file attributes (`DCL F RECORD
  SEQUENTIAL KEYED`).
- A nonvarying argument to a `CHARACTER(*) VARYING` parameter is
  passed as a VARYING dummy; it was passed as its characters.

`--strict` refuses all of these that Subset G does not have.

## 2026-12-06

Requests from the first user's weekend with PLI370 (issues #1, #2 and
#3 on GitHub): IBM's return codes, PL/I (F)'s options from PARM, and a
listing on SYSPRINT laid out as F's, with ATR, XREF and LIST.  The
disabled overflow and divide conditions as F has them, and a few code
fixes.  The run time (PLIRT) changed: reinstall it with the compiler.

- **Return codes by severity (#1),** as IBM's compilers give them: 0
  clean, 4 warnings, 8 errors (nothing to assemble), 12 a compiler
  limit, 16 no compile at all.  Every error ended the step with 1.
  PLICLG and PLICC go on after a 4 and stop at an 8, `COND=(4,LT,PLI)`.
- **PL/I (F)'s options from PARM (#2),** by its names, separated by
  commas or blanks, in parentheses or not: `PARM.PLI=(LIST,XREF,SOURCE)`
  is read, where it was ignored.  SOURCE/NOSOURCE, LINECNT=n,
  FLAGW/FLAGE/FLAGS and SORMGIN=(m,n) act; LIST puts the generated
  assembler in the listing, each statement's code under its number;
  ATR and XREF F's attribute and cross-reference table, and with ATR
  its aggregate-length table, in F's words and order, held to F's own
  listings of three probes on TK5; F's others are
  taken and do nothing; a word F does not have is a warning.
- **A listing on SYSPRINT (#3),** laid out as F's: the options; the
  source, each line with the number of the first statement on it, as
  F numbers them, and its line, which the messages on SYSTERM cite;
  each message under its line, W or E; F's table of the diagnostics;
  the statistics and the return code.  PLICLG's and PLICC's SYSPRINT
  have the DCB it needs (FBA, 133).  On a host, `--list=FILE` and
  `--parm=OPTIONS` (`tests/listing.sh`).
- **NOOVERFLOW, NOUNDERFLOW and NOZERODIVIDE on a statement.**  The
  prefix disables the condition where the hardware raises it (the
  program-interrupt exit), and where the run time does (decimal
  division, MOD, the math built-ins): the bits ride in the high byte
  of the statement's line word, so a statement costs no more than it
  did (`tests/s370/nocond.pli`, held to PL/I (F)).
- **A decimal divide by zero that goes on.**  When ZERODIVIDE is
  disabled, or its ON-unit returns, the DP that the interrupt
  suppressed left the shifted dividend where its quotient goes, and
  the next ZAP abended S0C7; the exit now leaves a quotient and a
  remainder of zero.
- **A multiply or divide by an indexed operand** took its address
  after the register pair, which overwrote an index in R1, was loaded.
- **An even precision's spare digit, as PL/I (F) has it.**  FIXED
  DECIMAL(2) is two bytes, room for three digits; with SIZE disabled
  50 + 50 leaves X'100C' there, as F's code does, and the run time's
  conversions now read that digit back as a move does, so the value
  prints 100, not 0 (`tests/s370/decspare.pli`, held to PL/I (F)).
- **STATIC BIT INITIAL** from an arithmetic constant converts it as
  an assignment does, not as `'1'B` for any value but 0; a condition
  prefix on SELECT holds; a picture's `)` needs its `(`.
- **A DEFINED refused says why,** once, at the DECLARE: the member
  that breaks a string overlay, and BASED(ADDR(base)) for another view
  of the storage, COBOL's REDEFINES (a user's report).
- A RECURSIVE procedure passed as an entry argument gets its dynamic
  frame; a VARYING value passed to an ASSEMBLER entry gets its length
  prefix; a statement from `%INCLUDE` text reports its own line when
  the hardware raises a condition.

## 2026-12-05

Beyond Subset G, most of IBM's PL/I (F) and Optimizer language for
MVS programs: the checkout conditions, PUT and GET DATA, CONTROLLED,
IBM's FIXED BINARY, implicit conversions, several procedures in a
source, the ENTRY statement, contextual external entries, LIKE, BY
NAME, EVENT and WAIT; INDEXED files on VSAM through the ISAM
Interface Program; and a code generator that takes bigger
procedures.  Of the CBT tape's 908 PL/I members PLI370 compiles and
assembles 262.  The run time (PLIRT) changed: reinstall it with the
compiler.

- **INDEXED files on VSAM, as PL/I (F) had them.**  A KEYED file whose
  DD is a KSDS with `AMP=('RECFM=F')` or `('RECFM=FB')` goes through
  ISAM's macros, which OPEN gives to MVS's ISAM Interface Program: an
  INDEXED program moves from ISAM to VSAM by its DD alone, and does
  there what PL/I (F)'s does (`tests/s370/vsamisu.pli`, `vsamisb.pli`,
  held to PL/I (F)'s own runs on a KSDS).  Without the AMP, a KSDS is
  VSAM's directly, as before.
- **SYSIN declared RECORD.**  The front end is pli at `5b145386`: a
  SYSIN declared `FILE RECORD INPUT` is a record file of cards, as in
  PL/I (F), where it had stayed a stream file.
- **Pictures as character strings.**  The front end is pli at
  `9d9839b7`: a pictured value assigned or converted to CHARACTER, or
  written with A format, or used as a KEY or KEYFROM, is its
  characters (`PICTURE '9999'` holding 2 is `'0002'`), as in PL/I (F),
  where it had been the number's conversion (`'      2'`).
- **Beyond G: IBM's checkout conditions, PUT DATA and GET DATA.**  The
  front end is pli at `99d6a8b4` (its P10 so far): SUBSCRIPTRANGE,
  STRINGRANGE and STRINGSIZE, enabled by a condition prefix on a
  statement or by IBM's PREFIX option (PLI370's `PARM='PREFIX(c,...)'`,
  the host compiler's `--prefix=c,...`); DO with several specifications;
  SIGNAL of a disabled condition does nothing; PUT DATA, GET DATA, the
  NAME condition and DATAFIELD, held to PL/I (F)'s runs.
- **CONTROLLED, and IBM's FIXED BINARY.**  The front end is pli at
  `616a0940`: CONTROLLED variables and parameters, ALLOCATE with
  extents, `*` and INITIAL, FREE and ALLOCATION; FIXED BINARY(p,q)
  and IBM's FIXED BINARY division.
- **PL/I (F)'s built-ins, implicit conversions, several procedures.**
  The front end is pli at `ccc1710f`: POLY, ERF, ERFC, COUNT and
  NULLO (ERF and ERFC PLIRT's own), and REPEAT of a bit string; IBM's implicit conversions among
  computational types (`N || 'X'`, `C + 1`, `IF N`), as assignment
  would convert, which `--strict` refuses; several external procedures
  in one source, and an ENTRY declared bare called with arguments.
  GET SKIP after GET LIST no longer skips a line too many.  A STATIC
  EXTERNAL declared in several procedures of one source is named once
  in the assembly (its CSECT where one has INITIAL, else one COM):
  IFOX00 had flagged the second definition.
- **DO over a chain.**  The front end is pli at `69faef86`: DO with
  a control variable not arithmetic, `DO P = HEAD REPEAT P->NEXT
  WHILE(P ^= NULL)`, as the Optimizer has it.
- **The ENTRY statement.**  The front end is pli at `bb6b8c80`:
  secondary entry points, in external and internal procedures, with
  their own parameters and RETURNS (CHARACTER(*) too); an external
  procedure's entries are external names of their own, as in PL/I (F).
- **The rest of IBM's language for MVS programs.**  The front end is
  pli at `379689b8`: a name CALLed or used with arguments, never
  declared, is an external entry; a level 1 that is not a structure;
  LIKE; several labels on a statement; ON CONDITION(X) with X never
  declared; BY NAME; RETURNS of POINTER, LABEL, ENTRY, FILE, AREA,
  OFFSET and PICTURE; ENTRY members of structures.  A structure member
  passed as an argument is passed by reference, as it should always
  have been (a callee's assignment to it was lost).
- **EVENT and WAIT.**  An EVENT is an ECB; WAIT (E, ...) (N) is MVS's
  WAIT on their list (PLIRT's new PLIWAIT), until N of them are
  complete -- posted by a system service or an assembler routine the
  program passed them to.
- **Big procedures, and doubles in argument lists.**  A procedure whose
  data, spills and constants pass the 12K three data bases reach gets a
  fourth, R9 (`tests/s370/base4`; the CBT tape's MSSDUMP); past 16K
  the compiler says so rather than writing code IFOX00 cannot address.
  A double passed to the run time off a doubleword boundary in its
  argument list (`pli_math`'s x at +4) goes through a scratch
  doubleword and an MVC: STD there was IFOX00's IFO220.
- **Long strings of bars.**  A character constant with many characters
  written as X'..' beside its C'..' pieces (`|`, X'6A') counts those
  pieces' commas and quotes, so no statement passes column 71
  (`tests/s370/strbar`; the CBT tape's TSJESSMF stopped the compiler).
- **ISAM:** a DIRECT READ of a record in an overflow area no longer
  raises TRANSMIT (BISAM's "overflow record" flag is not an error).
- **`tools/plfrun`** runs its job as HERC01, so PL/I (F) can open the
  test catalog's VSAM clusters, and ends an input whose last line has
  no newline before its `/*` (the last card had taken the `/*` in).
- **VSAMIO from PL/I.**  Jay Moseley's VSAMIO, the assembler routine
  MVT COBOL programs reach VSAM through, works from pli370 by ENTRY
  OPTIONS(ASSEMBLER): `tests/vsamio.sh` runs his KSDS tests,
  translated to PL/I, and they print what his COBOL ones print.  His
  package is not included; the script reads it from a local copy and
  skips without one.
- **VSAM out of space is a KEY condition.**  A WRITE that VSAM finds
  no room for raises KEY 56 for an RRDS (a record number past the
  cluster's space, as REGIONAL(1)'s region past the extent) and KEY 57
  for a KSDS, directly or as an INDEXED file through the ISAM
  Interface Program (as PL/I (F) does there), where it had raised
  TRANSMIT 41 (`tests/s370/vsamfull.pli`, three new clusters in
  `tests/s370/vsamdef.jcl`).  A TRANSMIT from ISAM now gives the
  exception bytes.

## 2026-12-03

Subset G's built-ins complete, and what the CBT tape's programs use
from IBM's PL/I: calls to assembler routines and system services,
the return code, DEFAULT, GENERIC and implicit declaration.  The run
time (PLIRT) changed: reinstall it with the compiler.

- **DEFAULT.**  The front end is pli at `72293e95`, its P9b: the
  Optimizer's DEFAULT statement, beyond Subset G for the CBT tape's
  programs (`--strict` refuses it).
- **More of IBM's PL/I for the CBT tape** (pli at `a874e2e3`): GENERIC;
  binary constants and (n)'...'; REFER on any member; null descriptors;
  LABEL INITIAL and subscripted label prefixes; DEFINED POSITION;
  messages in %INCLUDEd text with its own line numbers.
- **BIT(*) parameters** carry their length, as CHARACTER(*) ones do.
- **Subset G's last built-ins** (pli at `c47b9018`): SUBSTR, UNSPEC,
  STRING and EXPONENT as pseudo-variables; STRING, EXPONENT,
  IDENTICAL, ISOCHAR and CURRENTSIZE.  EXPONENT is in S/370's base,
  16; ISOCHAR gives the system's code (ISOCHAR(0, 10) is X'25').
- **ENTRY OPTIONS(ASSEMBLER, INTER, RETCODE).**  Calls to assembler
  routines and system services (ISPLINK and the like) by MVS's
  linkage: R1 on a list of the arguments' addresses, the last marked;
  a constant or a converted argument as a dummy, a VARYING string at
  its length.  RETCODE keeps the routine's R15 as the PL/I return
  code.  Beyond Subset G (`--strict` refuses it).
- **PLIRETC and PLIRETV**, IBM's return code: the program's END,
  RETURN or STOP makes it the step's completion code.
- **Implicit declaration**, IBM's rule, with a warning (`--strict`
  refuses it): an undeclared name is FIXED BINARY(15) from I to N,
  FLOAT DECIMAL(6) otherwise, after any DEFAULT statements; a FILE or
  POINTER by its use.  And a label on END.

## 2026-12-02.1

The preprocessor, the same day: PLI370 takes the CBT tape's programs'
% statements, not only %INCLUDE.

- **The preprocessor.**  The front end is pli at `415b9617`, its P9a:
  IBM's compile-time facilities, PL/I (F)'s and the Optimizer's --
  %DECLARE, %IF, %DO, %GO TO, %ACTIVATE, %PROCEDURE and the rest --
  beyond Subset G, for the CBT tape's programs (`--strict` takes
  %INCLUDE alone).  It works on characters as IBM's does: PL/I (F)'s
  MACDCK decks, made on TK5, are its oracle, character for character
  (`tests/p9`).  `HALT;` is a null statement.
- **Margins.**  PARM MARGINS(m,n) is now pli's reading of card images:
  a string or a name that reaches column n runs on into the next card,
  as in IBM's compilers.  The default, 1 to 72, is unchanged for every
  deck that worked before (`tools/mvscc.py --seq` and `--f`, every
  test).

## 2026-12-02

The first release: a PL/I compiler that runs on MVS 3.8j, for the
language of ANSI X3.74-1987, PL/I's General-Purpose Subset (Subset G).
PLI370 compiles a program on the guest to S/370 assembler, IFOX00
assembles it, IEWL links it with PLIRT, the run time as an automatic
call library, and it runs: `PLICLG` does the four steps, `PLICC` the
first two for an external procedure compiled apart.  Install from the
tape (`PLI370.aws`, one IEBCOPY job) or the XMIT files
(`docs/INSTALL-MVS.txt`).

The front end is pli, the PL/I compiler of the SLOW-32 tree, at its
P7 (`0d6d17b6`); the back end fort370's, its optimizer and S/370 code
generator, with what PL/I adds to it (`PROVENANCE.md`).

- **The language**: Subset G's data -- FIXED BINARY, FIXED DECIMAL
  (packed decimal, its arithmetic in line), FLOAT short and long
  (hexadecimal, converted exactly both ways), CHARACTER and BIT
  strings, VARYING, PICTURE -- in arrays and structures; procedures
  RECURSIVE or not, up-level references, ENTRY and LABEL variables,
  non-local GO TO; BASED, ALLOCATE, AREA and OFFSET, DEFINED, REFER;
  the conditions and ON-units, ZERODIVIDE, OVERFLOW and UNDERFLOW from
  the hardware's interrupts, FIXEDOVERFLOW for a decimal result past
  its precision; stream I/O, LIST and EDIT, with SYSPRINT a printer
  file as PL/I (F)'s; record I/O, SEQUENTIAL and KEYED; %INCLUDE from
  a library; external procedures, EXTERNAL variables and conditions
  shared between compilations, by names of any length.
- **Beyond Subset G**, IBM's spellings of what G has: *PROCESS lines,
  DO FOREVER, PUT (list), A, B = e, ITERATE, %REPLACE; `--strict`
  refuses them.
- **Held to IBM's PL/I (F)** on the same system: every test program
  runs on MVS to PL/I (F)'s output where (F) can take the program,
  and to the standard's answer where it cannot or the two part
  (`tests/`, their notes); all 71 pass both compiled on the host and
  through PLICLG on the guest.  PLI370 on MVS writes the host
  compiler's assembler byte for byte for every test program.
- **Record files are MVS's data sets.**  A RECORD file that is not
  KEYED reads and writes its DD's data set, sequential (QSAM), one
  record a READ or WRITE: F, V and U, blocked or not, the DCB the
  DD's or the label's; //DD * cards; data sets of any size, INPUT
  and OUTPUT a record at a time.  A WRITE or REWRITE the data set
  cannot hold raises RECORD with PL/I (F)'s ONCODEs
  (`tests/s370/qsam.pli`, byte for byte (F)'s), READ's as well.  A
  CHARACTER VARYING variable is a record of its current characters,
  as in (F).
- **KEYED files on INDEXED data sets are ISAM's.**  A KEYED file whose
  DD is an ISAM data set (DSORG=IS, F or FB) loads it (SEQUENTIAL
  OUTPUT), scans it (SEQUENTIAL INPUT and UPDATE: READ, READ KEY,
  REWRITE, DELETE) and reads, adds, rewrites and deletes by key
  (DIRECT), through QISAM and BISAM, with PL/I (F)'s KEY ONCODEs
  (`tests/s370/isam.pli` and `isamb.pli`, byte for byte (F)'s):
  the same program and DD serve both compilers.
- **KEYED files on direct data sets are REGIONAL(1), through BDAM.**  A
  KEYED file whose DD is DSORG=DA, RECFM=F, is (F)'s REGIONAL(1): a
  record a region, its key the region's number.  SEQUENTIAL OUTPUT
  makes the data set (the regions not written, and the rest of the
  space, dummy records); DIRECT reads and writes by region; SEQUENTIAL
  INPUT reads every region in order, and SEQUENTIAL UPDATE, which (F)
  lacks, rewrites and deletes as it goes.  (F)'s KEY ONCODEs
  (`tests/s370/regional.pli`, byte for byte (F)'s).  KEYED files on
  sequential data sets are still pli370's own form.
- **VSAM.**  A RECORD file whose DD is a VSAM cluster is that cluster,
  which (F) never had.  A KSDS is as an INDEXED data set: a load, a
  scan, READ KEY, and by key READ, WRITE, REWRITE and DELETE, with the
  same KEY ONCODEs.  An RRDS is as REGIONAL(1), its key a record's
  number, from 1, and a slot without a record not found.  An ESDS is
  a sequential file.  OUTPUT empties a REUSE cluster first
  (`tests/s370/vsamk.pli`, `vsamr.pli`, `vsame.pli`; the clusters
  from `tests/s370/vsamdef.jcl`).
- **Margins.**  PLI370 reads columns 1 to 72 of each card, so that
  sequence numbers in 73-80 are passed by and decks written for PL/I
  (F) (from column 2) read as pli370's own do; PARM MARGINS(m,n)
  reads others, MARGINS(2,72) being (F)'s.
- **Speed** against PL/I (F) (GO step CPU seconds on TK5,
  `bench/results-2026-12-01.txt`): procedure calls nearly six times
  faster, decimal 1.2 times slower, strings 1.3 times faster, FLOAT with SQRT 1.5 times slower, an integer sieve
  1.8 times faster (a DO with a BY of unknown sign branches on it).
  A decimal result goes straight to its target, X = X + Y is one AP,
  INDEX is assembler, SQRT (still correctly rounded) does less, and a
  statement that can raise nothing stores no statement number.
- **The host compiler** for Linux (x86_64, arm64), macOS (arm64,
  x86_64) and Windows, built by CI with clang, each checked to compile
  every test program to the same assembler as PLI370 on MVS.

Built with cc370 at e11b81c (1.6.4-dev; brazilofmux/cc370, a fork kept
even with mvslovers') and its libc370: 1.6.3's as370 keeps 131,072
statements, and the compiler's own assembler is past that
(cc370#955).
