# Record input and output

Record I/O moves whole records between a file and a variable, with no
conversion: READ, WRITE, REWRITE and DELETE.  On MVS a record file is
a data set reached through the system's own access methods, so
PLI370 programs read and write the same data sets as PL/I (F)'s,
COBOL's and assembler's.  This chapter covers the statements, then
each kind of data set.

## Record files

A record file is declared FILE RECORD, with attributes that say how
it is used:

| Attribute | Meaning |
|---|---|
| `INPUT`, `OUTPUT`, `UPDATE` | read, write, or read and rewrite |
| `SEQUENTIAL` | records in order (the default) |
| `DIRECT` | records by key, in any order |
| `KEYED` | records have keys: KEY, KEYFROM and KEYTO may be used |
| `BUFFERED`, `UNBUFFERED` | SEQUENTIAL only; BUFFERED is the default.  The EVENT option needs UNBUFFERED (or DIRECT) |
| `EXCLUSIVE` | DIRECT UPDATE KEYED, its records locked for the task that reads them |
| `ENVIRONMENT(...)` | PL/I (F)'s options: CONSECUTIVE, INDEXED, REGIONAL(1), F(n), V(n), and the like are accepted and ignored |

INPUT, OUTPUT, UPDATE, SEQUENTIAL and DIRECT may be given on OPEN
instead, so one file can be loaded and then read in one run.  As in
PL/I (F), the DD decides what the data set is: a program declared
`ENVIRONMENT(INDEXED)` reads ISAM or VSAM depending on its DD.

The statements:

| Statement | Does |
|---|---|
| `READ FILE(f) INTO(v);` | the next record into v |
| `READ FILE(f) INTO(v) KEY(k);` | the record with key k |
| `READ FILE(f) SET(p);` | the next record, in a buffer p points to |
| `READ FILE(f) INTO(v) KEYTO(k);` | the next record, and its key into k |
| `WRITE FILE(f) FROM(v);` | v as a new record |
| `WRITE FILE(f) FROM(v) KEYFROM(k);` | v as a new record with key k |
| `REWRITE FILE(f) FROM(v);` | v over the record last read |
| `REWRITE FILE(f) FROM(v) KEY(k);` | v over the record with key k |
| `DELETE FILE(f) KEY(k);` | the record with key k, or the one last read |
| `UNLOCK FILE(f) KEY(k);` | an EXCLUSIVE file's record k unlocked |
| `LOCATE b FILE(f);` | a new record for the BASED variable b to be built in |
| `READ FILE(f) IGNORE(n);` | the next n records passed over |

`READ FILE(f);` alone is `IGNORE(1)`, as in PL/I (F).

READ, WRITE, REWRITE and DELETE take an `EVENT(e)` option on an
UNBUFFERED or DIRECT file.  PLIRT does the statement at once; a WAIT
for e then raises the ENDFILE, KEY, RECORD or TRANSMIT the statement
met, in the order the statements ran, as F does: e is complete with
STATUS 0 while the ON-unit runs, and 1 after.  CLOSE completes an
event still active on its file.  EVENT on a BUFFERED file (a
SEQUENTIAL file is BUFFERED unless declared UNBUFFERED) is ERROR,
ONCODE 1009, and on an event still active, ONCODE 1015.

An **EXCLUSIVE** file is a DIRECT UPDATE KEYED one whose records a
program may lock against other tasks.  PLIRT runs one task, so every
lock is granted at once: `READ ... NOLOCK` and `UNLOCK FILE(f)
KEY(k);` are taken and do nothing further.  Either on a file that is
not EXCLUSIVE is ERROR, ONCODE 1009.

A record is its variable's storage, byte for byte.  A structure's
layout therefore matters when the data set is shared with other
programs (section 1.2).  A `CHARACTER(n) VARYING` variable that is not
in a structure or array is a record of its current characters, as in
PL/I (F): WRITE writes them, and READ INTO sets its length to the
record's.

## Sequential data sets

A RECORD file that is not KEYED is the DD's data set read and written
sequentially through QSAM, PL/I (F)'s CONSECUTIVE.  It can be any data
set another program wrote, cards in the job stream among them.  The
DCB is the DD's, or the data set's label's.  A new data set whose DD
gives none is RECFM=VB, LRECL=136, BLKSIZE=32760.

| RECFM | A record is |
|---|---|
| F, FB | LRECL bytes |
| V, VB | its data, without its RDW: up to LRECL-4 bytes |
| U | its block |

READ INTO a variable whose size differs from the record raises RECORD,
ONCODE 21 when the variable is smaller and 22 when it is larger, and
leaves the variable as it was.  WRITE of a variable that does not fit
an F record pads it with blanks, or cuts it, and raises RECORD with
the same codes.

```{.pli .compile .run dd="CARDS RECFM=FB,LRECL=80,BLKSIZE=800"}
SEQ: PROCEDURE OPTIONS(MAIN);
   DECLARE CARDS FILE RECORD,
           1 CARD,
             2 NAME   CHARACTER(10),
             2 AMOUNT PICTURE '99999V99',
             2 REST   CHARACTER(63),
           SHORT CHARACTER(40) INITIAL(''),
           MORE BIT(1) INITIAL('1'B);
   ON ENDFILE(CARDS) MORE = '0'B;
   ON RECORD(CARDS) PUT SKIP LIST('RECORD, ONCODE', ONCODE());
   OPEN FILE(CARDS) OUTPUT;
   REST = '';
   NAME = 'SMITH'; AMOUNT = 125.50;
   WRITE FILE(CARDS) FROM(CARD);
   NAME = 'JONES'; AMOUNT = 42;
   WRITE FILE(CARDS) FROM(CARD);
   CLOSE FILE(CARDS);
   OPEN FILE(CARDS) INPUT;
   READ FILE(CARDS) INTO(CARD);
   DO WHILE(MORE);
      PUT SKIP LIST(NAME, AMOUNT);
      READ FILE(CARDS) INTO(CARD);
   END;
   CLOSE FILE(CARDS);
   OPEN FILE(CARDS) INPUT;
   READ FILE(CARDS) INTO(SHORT);
   PUT SKIP LIST('SHORT IS UNCHANGED:', SHORT = '');
END SEQ;
```

```{.output}
SMITH                   0012550
JONES                   0004200
RECORD, ONCODE                      21
SHORT IS UNCHANGED:     '1'B
```

AMOUNT, a picture, is printed as its characters: `0012550`, the V
marking the point without printing one.  The 80-byte record does not
fit SHORT, so the READ raises RECORD and leaves SHORT as it was.

The DD in PLICLG's GO step for a data set the program creates:

```
//GO.CARDS DD DSN=HERC01.AMOUNTS,DISP=(NEW,CATLG),UNIT=SYSDA,
//            SPACE=(TRK,(5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=800)
```

LOCATE, for a SEQUENTIAL OUTPUT file, gives the BASED variable new
storage of its size, sets its pointer (or SET's), and writes the
record at the file's next LOCATE, WRITE or CLOSE, so the program
fills in the fields between.  IGNORE passes over records without
reading them into anything; at the end of the data set it raises
ENDFILE:

```{.pli .compile .run dd="RECS RECFM=FB,LRECL=12,BLKSIZE=120"}
LOC: PROCEDURE OPTIONS(MAIN);
   DECLARE RECS FILE RECORD,
           1 R BASED(P), 2 NAME CHARACTER(8), 2 QTY FIXED BINARY(31),
           P POINTER,
           1 IN, 2 NAME CHARACTER(8), 2 QTY FIXED BINARY(31),
           I FIXED BINARY(31),
           MORE BIT(1) INITIAL('1'B);
   OPEN FILE(RECS) OUTPUT;
   DO I = 1 TO 4;
      LOCATE R FILE(RECS);
      R.NAME = SUBSTR('ABCD', I, 1);
      R.QTY = I * 10;
   END;
   CLOSE FILE(RECS);
   ON ENDFILE(RECS) MORE = '0'B;
   OPEN FILE(RECS) INPUT;
   READ FILE(RECS) IGNORE(2);
   READ FILE(RECS) INTO(IN);
   DO WHILE(MORE);
      PUT SKIP LIST(IN.NAME, IN.QTY);
      READ FILE(RECS) INTO(IN);
   END;
END LOC;
```

```{.output}
C                                   30
D                                   40
```

PLIRT builds a LOCATEd record in storage of its own and copies it out
when it is written, where PL/I (F) builds it in the output buffer; a
program sees no difference.

A SEQUENTIAL UPDATE file is read whole at OPEN and written back at
CLOSE, so give its DD `DISP=OLD`, not MOD.  SYSIN declared `FILE
RECORD INPUT` reads the job's cards as 80-byte records.

## Indexed data sets (ISAM)

A KEYED file whose DD is an indexed data set, DSORG=IS, is that data
set, through QISAM and BISAM: PL/I (F)'s INDEXED organization.  The
records are F or FB.

| Opened | Does |
|---|---|
| SEQUENTIAL OUTPUT | loads the data set: WRITE with KEYFROM, keys ascending |
| SEQUENTIAL INPUT | reads it in key order; READ with KEY starts at a key |
| SEQUENTIAL UPDATE | as INPUT, with REWRITE and DELETE of the record read |
| DIRECT INPUT, DIRECT UPDATE | READ, WRITE, REWRITE and DELETE by key |

A key is padded with blanks or cut to KEYLEN.  When the records are
blocked, the key is part of the record, at RKP, and KEYFROM must agree
with it; unblocked (RKP=0), the key is kept apart from the data.
DELETE needs OPTCD=L: it puts X'FF' in the record's first byte, so
keep that byte for it.  KEY's ONCODEs are PL/I (F)'s:

| ONCODE | KEY was raised because |
|---|---|
| 51 | no record has the key (a deleted one included) |
| 52 | a record has the key already |
| 53 | a load out of key order |
| 55 | KEYFROM does not match the key in a blocked record |
| 57 | no space for the record |

```{.pli .compile .run dd="KD DSORG=IS,RECFM=F,LRECL=12,BLKSIZE=12,KEYLEN=4,RKP=0,OPTCD=L,CYLOFL=1"}
INDEX: PROCEDURE OPTIONS(MAIN);
   DECLARE KD FILE RECORD KEYED ENVIRONMENT(INDEXED),
           1 R,
             2 ID   FIXED BINARY(31),
             2 NAME CHARACTER(8),
           K CHARACTER(4),
           MORE BIT(1);
   ON KEY(KD) PUT SKIP LIST('KEY [' || ONKEY() || '] ONCODE',
                            ONCODE());
   OPEN FILE(KD) SEQUENTIAL OUTPUT;
   ID = 1; NAME = 'FIRST';
   WRITE FILE(KD) FROM(R) KEYFROM('AAAA');
   ID = 2; NAME = 'SECOND';
   WRITE FILE(KD) FROM(R) KEYFROM('MMMM');
   ID = 3; NAME = 'THIRD';
   WRITE FILE(KD) FROM(R) KEYFROM('GGGG');
   CLOSE FILE(KD);
   OPEN FILE(KD) DIRECT UPDATE;
   ID = 4; NAME = 'FOURTH';
   WRITE FILE(KD) FROM(R) KEYFROM('GGGG');
   READ FILE(KD) INTO(R) KEY('MMMM');
   NAME = 'CHANGED';
   REWRITE FILE(KD) FROM(R) KEY('MMMM');
   DELETE FILE(KD) KEY('AAAA');
   CLOSE FILE(KD);
   MORE = '1'B;
   ON ENDFILE(KD) MORE = '0'B;
   OPEN FILE(KD) SEQUENTIAL INPUT;
   READ FILE(KD) INTO(R) KEYTO(K);
   DO WHILE(MORE);
      PUT SKIP LIST(K, ID, NAME);
      READ FILE(KD) INTO(R) KEYTO(K);
   END;
   CLOSE FILE(KD);
END INDEX;
```

```{.output}
KEY [GGGG] ONCODE                   53
GGGG                                 4          FOURTH
MMMM                                 2          CHANGED
```

The load's third WRITE is out of key order, so KEY 53 is raised and
GGGG is not loaded.  The DIRECT WRITE of GGGG then adds it, the
REWRITE changes MMMM, and the DELETE removes AAAA, which the
sequential read no longer finds.

A new indexed data set is allocated as for PL/I (F):

```
//GO.KD    DD DSN=&&KD(PRIME),DISP=(NEW,PASS),UNIT=SYSDA,
//            SPACE=(CYL,1),DCB=(DSORG=IS,RECFM=FB,LRECL=80,
//            BLKSIZE=800,KEYLEN=8,RKP=1,OPTCD=L,CYLOFL=1)
```

An existing one needs only DSN and DISP.

## Direct data sets: REGIONAL(1)

A KEYED file whose DD is a direct data set, DSORG=DA with RECFM=F, is
PL/I (F)'s REGIONAL(1), through BSAM and BDAM.  Each record is a
region, numbered from 0, and a key is the region's number as
characters: `KEYFROM('12')`, blanks around the digits allowed.  KEYTO
gives the number as eight characters, right-aligned.

SEQUENTIAL OUTPUT creates the data set, keys ascending; the regions it
skips, and the rest of the space, become dummy records, X'FF' in their
first byte.  DIRECT OUTPUT makes it all dummies at OPEN.  A READ
returns a dummy like any other record; WRITE and REWRITE write the
region whatever it held, and DELETE makes it a dummy.  A record is
padded with blanks or cut to the block size, without RECORD.

| ONCODE | KEY was raised because |
|---|---|
| 53 | SEQUENTIAL OUTPUT: a key not after the last |
| 54 | the key is not a number |
| 55 | the key is null |
| 56 | the region is past the data set's space |

```{.pli .compile .run dd="RG DSORG=DA,RECFM=F,LRECL=10,BLKSIZE=10"}
REGION: PROCEDURE OPTIONS(MAIN);
   DECLARE RG FILE RECORD KEYED ENVIRONMENT(REGIONAL(1)),
           REC CHARACTER(10),
           K CHARACTER(8);
   OPEN FILE(RG) DIRECT OUTPUT;
   REC = 'SEVEN';
   WRITE FILE(RG) FROM(REC) KEYFROM('7');
   REC = 'TWO';
   WRITE FILE(RG) FROM(REC) KEYFROM(' 2 ');
   CLOSE FILE(RG);
   OPEN FILE(RG) DIRECT INPUT;
   READ FILE(RG) INTO(REC) KEY('7');
   PUT SKIP LIST(REC);
   READ FILE(RG) INTO(REC) KEY('3');
   PUT SKIP LIST('REGION 3 IS A DUMMY:', UNSPEC(SUBSTR(REC, 1, 1)));
   CLOSE FILE(RG);
END REGION;
```

```{.output}
SEVEN
REGION 3 IS A DUMMY:    '11111111'B
```

A new direct data set, as for PL/I (F):

```
//GO.RG    DD DSN=&&RG,DISP=(NEW,PASS),UNIT=SYSDA,
//            SPACE=(TRK,10),DCB=(DSORG=DA,RECFM=F,BLKSIZE=80)
```

## VSAM

A RECORD file whose DD is a VSAM cluster is that cluster.  PL/I (F)
never had VSAM; PLI370 gives each kind of cluster the behaviour of the
organization it resembles:

| Cluster | Is used as | Key |
|---|---|---|
| KSDS | an INDEXED file: load, scan, READ KEY, and by key READ, WRITE, REWRITE, DELETE | the cluster's key, as characters |
| RRDS | a REGIONAL(1) file | the record's number, from 1 |
| ESDS | a sequential file | none |

KEY's ONCODEs are the same as ISAM's and REGIONAL(1)'s: 51 for a key
not found, 52 for a duplicate, 56 for an RRDS record number past the
cluster's space, and 57 for a KSDS with no room.  OUTPUT empties a
REUSE cluster first.

A KSDS whose DD has `AMP=('RECFM=F')` or `AMP=('RECFM=FB')` goes
instead through ISAM's macros, which OPEN hands to MVS's ISAM
Interface Program, exactly as a PL/I (F) INDEXED program on VSAM did.
So an INDEXED program moves from ISAM to VSAM by changing its DD alone:

```
//GO.KD    DD DSN=HERC01.CUSTOMER.KSDS,DISP=OLD,AMP=('RECFM=FB')
```

The cluster is defined beforehand with IDCAMS, as for any VSAM
program.

## Other keyed data sets

A KEYED file on any other data set, such as a sequential one, is
PLI370's own form: each record's key and data with their lengths, as
a stream of bytes, held in storage while the file is open.  It is for
data PLI370 programs share among themselves.  Give its DD
`RECFM=VB,LRECL=255,BLKSIZE=3120` or the like.

## Sorting

PL/I (F)'s sort interface, IHESRTA to IHESRTD, and the later
compilers' PLISRTA to PLISRTD, sort records by OS/360 Sort/Merge's
SORT and RECORD statements:

| Entry | The records come from | and go to |
|---|---|---|
| `IHESRTA`, `PLISRTA` | the data set at SORTIN | the data set at SORTOUT |
| `IHESRTB`, `PLISRTB` | an E15 procedure | SORTOUT |
| `IHESRTC`, `PLISRTC` | SORTIN | an E35 procedure |
| `IHESRTD`, `PLISRTD` | E15 | E35 |

The arguments are the SORT statement, the RECORD statement, the
storage the sort may use, the return code's variable (0, or 16 when
the sort failed), and then the exits, E15 before E35.  The IHESRT
names are declared ENTRY; the PLISRT names, with PLIRETC, BUILTIN.
E15 returns a record at a time, and sets the return code 12 (by
IHESARC or PLIRETC) to pass it, or 8 at the end; E35 is passed the
records in order, and sets 4 for the next or 8 to stop:

```{.pli .compile .run}
SORTS: PROCEDURE OPTIONS(MAIN);
   DECLARE (PLISRTD, PLIRETC) BUILTIN,
           RC FIXED BINARY(31), N FIXED BINARY(31) INITIAL(0),
           FRUIT(4) CHARACTER(6) INITIAL('PEAR', 'APPLE', 'FIG',
                                         'KIWI');
   CALL PLISRTD(' SORT FIELDS=(1,6,CH,A) ',
                ' RECORD TYPE=F,LENGTH=(6) ', 30000, RC, E15, E35);
   PUT SKIP LIST('RC', RC);
E15: PROCEDURE RETURNS(CHARACTER(6));
   N = N + 1;
   IF N > 4 THEN DO; CALL PLIRETC(8); RETURN(''); END;
   CALL PLIRETC(12);
   RETURN(FRUIT(N));
END E15;
E35: PROCEDURE(R);
   DECLARE R CHARACTER(6);
   PUT SKIP LIST(R);
   CALL PLIRETC(4);
END E35;
END SORTS;
```

```{.output}
APPLE
FIG
KIWI
PEAR
RC                                   0
```

PLIRT sorts the records itself, in storage, as Sort/Merge orders
them: CH, BI, FI, PD, ZD and FL fields, ascending or descending, at
most 64; records with equal keys stay in the order they came
(EQUALS); FIELDS=COPY, SKIPREC, and SIZE or FILSZ are taken.  So
SORTLIB and the SORTWK data sets are not needed, only SORTIN and
SORTOUT where the entry uses them (named with the prefix argument of
PLISRTA to PLISRTD when one is given: it takes the place of `SO`, so `PA` makes PARTIN and PARTOUT).
A V record's field positions count its four bytes of length, as
Sort/Merge counts them.  The sort's messages go to SYSTERM.

The exits' codes are the program's own return code, PLIRETC's: the
example's step ends with 4, the last code E35 set.  `CALL PLIRETC(0)`
after the sort ends it with 0.
