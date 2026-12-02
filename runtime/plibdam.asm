*
* plibdam -- BDAM for pli370's REGIONAL(1) files (docs/PLAN.md, S4).
*
* The run time (runtime/port.py) calls these with OS linkage, R1 on a
* list of values, the result in R15.  Each file has a control block
* the run time allocates (CB below), the DCB copied into it from one
* of two models:
*
*   PLIBDOP(cb, ddname, mode)  OPEN.  mode 1 the load (BSAM, MACRF=WL,
*                              the data set made, a block a region),
*                              2 BDAM INPUT, 3 BDAM UPDAT (READ and
*                              WRITE DI by relative block, OPTCD=R).
*                              0, or 8 when OPEN failed.  The CB's
*                              first words then say the BLKSIZE and
*                              RECFM; CBCAP the load's blocks, the
*                              space's capacity (0 if unknown).
*   PLIBDPUT(cb)               the load's WRITE SF of CBBUF, and its
*                              CHECK: 0, or 4 when SYNAD was taken
*   PLIBDRD(cb, rbn)           READ DI of block rbn into CBBUF
*   PLIBDWR(cb, rbn)           WRITE DI of CBBUF as block rbn
*   PLIBDCL(cb)                CLOSE
*
* PLIBDRD and PLIBDWR wait on the DECB's ECB and give 0, or X'10000'
* and the exception code BDAM leaves in its second and third bytes
* (X'1010' for a block outside the data set).
*
* What it took, measured on MVS 3.8j:
* - BSAM's load (MACRF=WL) ends the program, D37, at the end of the
*   space, so the load counts its blocks: the extents' tracks (the
*   DEB's, its basic section where DCBDEBAD points, X'24' into the
*   IEZDEB DSECT) times the blocks a track holds, TRKCALC FUNCTN=
*   TRKCAP on the first extent's UCB.  TRKCALC's STAR routine stores
*   into the save area R13 points to, so not REGSAVE=YES.
* - Every block is written at the load: BDAM reads a block past the
*   last written as whatever the track held before.
* - libc370's own BDAM calls (osdread, osdwrite) neither wait for the
*   request nor say its exception, so these do both.
* - The READ and WRITE macros' own requests: the DECB (type X'48'
*   READ DI, X'40' WRITE DI; for WRITE SF X'8020'), a call through
*   DCB+48, the block reference a 3-byte relative block (OPTCD=R).
*
* Not reentrant: one module's save area and SYNAD flag, as the run
* time is.  Each file's DECB is its own, in its CB.
*
         MACRO
&L       BDENT
&L       DS    0H
         STM   14,12,12(13)
         LR    12,15
         LA    0,&L-PLIBD
         SR    12,0
         USING PLIBD,12
         LR    11,13
         LA    13,SAVE
         ST    11,SAVE+4
         MEND
*
         MACRO
&L       BDRET
&L       L     13,SAVE+4
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         MEND
*
PLIBD    CSECT
         ENTRY PLIBDOP,PLIBDPUT,PLIBDRD,PLIBDWR,PLIBDCL
*
* --- OPEN
PLIBDOP  BDENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     5,4(,1)
         LA    5,0(,5)               the DD name, 8 characters
         L     4,8(,1)
         N     4,=X'7FFFFFFF'
         ST    4,CBMODE
         LA    3,CBDCB
         USING IHADCB,3
         C     4,=F'1'
         BNE   OP2
         MVC   CBDCB(LOADLEN),LOADDCB
         MVC   DCBDDNAM,0(5)
         OPEN  ((3),(OUTPUT))
         B     OPCHK
OP2      MVC   CBDCB(DIRLEN),DIRDCB
         MVC   DCBDDNAM,0(5)
         C     4,=F'2'
         BNE   OP3
         OPEN  ((3),(INPUT))
         B     OPCHK
OP3      OPEN  ((3),(UPDAT))
OPCHK    TM    DCBOFLGS,X'10'
         BO    OPOK
         LA    15,8
         B     OPRET
OPOK     LH    0,DCBBLKSI
         ST    0,CBBLKSI
         SR    0,0
         IC    0,DCBRECFM
         ST    0,CBRECFM
         XC    CBCAP,CBCAP
         CLC   CBMODE,=F'1'
         BNE   OPDONE
* the load: the space's blocks, its extents' tracks (the DEB's) times
* the blocks a track holds (TRKCALC, from the first extent's UCB)
         L     6,DCBDEBAD            its basic section
         LA    6,0(,6)
         SH    6,=Y(DEBBASIC-DEB)    the prefix before it
         USING DEB,6
         SR    8,8
         IC    8,DEBNMEXT
         LA    7,DEBBASND
         DROP  6
         USING DEBDASD,7
         L     4,DEBUCBAD
         LA    4,0(,4)
         SR    6,6
CAPX     SR    0,0
         ICM   0,3,DEBNMTRK
         AR    6,0
         LA    7,16(,7)
         BCT   8,CAPX
         DROP  7
         ST    6,CBCAP               the tracks, for now
         L     5,=X'01000000'        R 1, K 0
         AH    5,DCBBLKSI            DD the block
         TRKCALC FUNCTN=TRKCAP,UCB=(4),RKDD=(5)  R0,1,9-11,14 used
         LTR   15,15
         BNZ   OPCAPX
         L     1,CBCAP
         LR    15,0
         MR    0,15                  tracks times blocks a track
         ST    1,CBCAP
         B     OPDONE
OPCAPX   XC    CBCAP,CBCAP           unknown: 0
OPDONE   SR    15,15
OPRET    BDRET
         DROP  2,3
*
* --- the load's WRITE SF, and CHECK
PLIBDPUT BDENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         LA    3,CBDCB
         XC    CBDECB(28),CBDECB
         MVI   CBDECB+4,X'80'
         MVI   CBDECB+5,X'20'        WRITE SF
         ST    3,CBDECB+8
         MVC   CBDECB+12(4),CBBUF
         MVI   SYNFLAG,0
         LA    1,CBDECB
         L     15,48(,3)             DCBWRITE
         BALR  14,15
         LA    1,CBDECB
         L     15,52(,3)             DCBCHECK
         BALR  14,15
         SR    15,15
         CLI   SYNFLAG,0
         BE    PUTRET
         LA    15,4
PUTRET   BDRET
         DROP  2
*
* --- BDAM READ DI and WRITE DI, waited for
PLIBDRD  BDENT
         LA    7,X'48'               READ DI
         B     BDIO
PLIBDWR  BDENT
         LA    7,X'40'               WRITE DI
BDIO     L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     0,4(,1)
         ST    0,CBRBN               its last 3 bytes the block's
         LA    3,CBDCB
         XC    CBDECB(28),CBDECB
         STC   7,CBDECB+5
         ST    3,CBDECB+8
         MVC   CBDECB+12(4),CBBUF
         LA    0,CBRBN+1
         ST    0,CBDECB+24           the block reference
         LA    1,CBDECB
         L     15,48(,3)             DCBREAD, DCBWRITE
         BALR  14,15
         LA    4,CBDECB
         WAIT  ECB=(4)
         SR    15,15
         ICM   15,3,CBDECB+1         the exception code
         BZ    IORET
         A     15,=X'00010000'
IORET    BDRET
         DROP  2
*
* --- CLOSE
PLIBDCL  BDENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         LA    3,CBDCB
         CLOSE ((3))
         SR    15,15
         BDRET
         DROP  2
*
* --- SYNAD: the flag set; back to the CHECK's caller
SYNEX    DS    0H
         USING SYNEX,15
         MVI   SYNFLAG,1
         BR    14
         DROP  15
SYNFLAG  DC    X'00'
         DS    0F
SAVE     DC    18F'0'
         LTORG
*
* --- the models
LOADDCB  DCB   DSORG=PS,MACRF=WL,DDNAME=PLIBDAM,SYNAD=SYNEX
LOADLEN  EQU   *-LOADDCB
DIRDCB   DCB   DSORG=DA,MACRF=(RI,WI),OPTCD=R,DDNAME=PLIBDAM
DIRLEN   EQU   *-DIRDCB
*
* --- a file's control block, which the run time allocates (CBLEN)
CB       DSECT
CBBLKSI  DS    F                     0
CBRECFM  DS    F                     4
CBEXC    DS    F                     8
CBBUF    DS    A                     12 a block, the run time's
CBMODE   DS    F                     16
CBRBN    DS    F                     20
CBDECB   DS    7F                    24
CBCAP    DS    F                     52 the load: the space's blocks
CBDCB    DS    0D                    56
         DS    32D
CBLEN    EQU   *-CB                  312
         DCBD  DSORG=(PS,DA),DEVD=DA
         IEZDEB
         END
