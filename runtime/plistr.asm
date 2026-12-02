*
* plistr -- string functions of the run time in assembler
* (docs/PLAN.md, S5), in place of the C of ref/slow32/libpli.c, whose
* results they give exactly.  runtime/port.py drops the C definition
* and keeps its declaration, so the compiled code and the run time's
* own C both call these by the same names.
*
*   PLIINDEX(s, sl, t, tl)   pli_index: the position (from 1) of the
*                            first t in s, 0 for none or for tl <= 0
*                            or tl > sl
*
* cc370's linkage: R1 on the list of values, the result in R15, R2-R13
* kept.  Nothing here calls anything or takes a frame.
*
* INDEX: TRT finds the next byte that is t's first, up to 256 bytes at
* a time, in a table with that one byte set (and reset before return),
* and CLC (CLCL past 256) compares t there.  bench/strs spent 0.16 of
* its 0.22 seconds in the C loop of memcmp at each position.
*
* Not reentrant: the table is the module's, as the run time is.
*
PLISTR   CSECT
         ENTRY PLIINDEX
PLIINDEX DS    0H
         USING PLIINDEX,15
         STM   14,12,12(13)
         LR    12,15
         DROP  15
         USING PLIINDEX,12
         LM    3,6,0(1)              s, sl, t, tl
         SR    15,15
         LTR   6,6
         BNP   IXRET                 tl <= 0: 0
         CR    6,4
         BH    IXRET                 tl > sl (sl <= 0 too): 0
         LR    7,4
         SR    7,6
         AR    7,3                   R7: the last place t can begin
         SR    8,8
         IC    8,0(,5)
         LA    8,TAB(8)              t's first byte's place in TAB
         MVI   0(8),1
         BCTR  6,0                   tl - 1, for EX
         LR    9,3                   R9: where the scan goes on
IXSCAN   LR    10,7
         SR    10,9                  the places left, less one
         BM    IXNONE
         C     10,=F'255'
         BNH   IXTRT
         LA    10,255
IXTRT    EX    10,TRTI               R1 the first byte that may begin t
         BZ    IXNEXT
         C     6,=F'255'
         BH    IXLONG
         EX    6,CLCI
         BE    IXFOUND
IXMISS   LA    9,1(,1)               on past it
         B     IXSCAN
IXLONG   LR    10,1                  t longer than 256: CLCL
         LA    11,1(,6)
         LR    14,5
         LR    15,11
         CLCL  10,14
         BNE   IXMISS
IXFOUND  LR    15,1
         SR    15,3
         LA    15,1(,15)             its position
         B     IXOUT
IXNEXT   LA    9,1(10,9)             none in these: the next 256
         B     IXSCAN
IXNONE   SR    15,15
IXOUT    MVI   0(8),0
IXRET    L     14,12(,13)
         LM    0,12,20(13)
         BR    14
TRTI     TRT   0(0,9),TAB
CLCI     CLC   0(0,1),0(5)
         LTORG
TAB      DC    XL256'00'
         END
