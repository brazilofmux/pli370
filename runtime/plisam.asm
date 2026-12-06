*
* plisam -- ISAM for pli370's KEYED files (docs/PLAN.md, S4).
*
* The run time (runtime/port.py) calls these with OS linkage, R1 on a
* list of values, the result in R15.  Each file has a control block
* the run time allocates (CB below: what C reads first, then a DECB
* and the DCB), the DCB copied into it from one of three models:
*
*   PLIISOP(cb, ddname, mode)  OPEN.  mode 1 the load (QISAM PUT,
*                              SEQUENTIAL OUTPUT), 2 a scan (QISAM GET,
*                              SEQUENTIAL INPUT), 3 a scan that updates
*                              (GET, PUTX), 4 direct (BISAM READ), 5
*                              direct that updates (READ KU, WRITE K,
*                              WRITE KN).  0, or 8 when OPEN failed.
*                              The CB's first words then say the data
*                              set's LRECL, BLKSIZE, KEYLEN, RKP, RECFM
*                              and OPTCD.
*   PLIISPUT(cb, rec)          the load's PUT
*   PLIISGET(cb)               GET: CBREC the record, CBKEYP R0
*   PLIISSET(cb, key)          SETL K (ESETL first), or B with no key
*   PLIISPX(cb)                PUTX of the record GET gave
*   PLIISRD(cb, key, upd)      READ K, or KU when upd: CBREC the
*                              record, CBKEYP its key, in CBAREA
*   PLIISWK(cb)                WRITE K of what READ KU read
*   PLIISWN(cb, rec, key)      WRITE KN
*   PLIISCL(cb)                CLOSE
*   PLIISORG(ddname)           the DD's DSORG, JFCDSORG or DS1DSORG:
*                              X'8000' IS, X'2000' DA; 0 for no DD
*
* The result of the others is 0, 1 at the end of a scan, or X'10000'
* plus the exception bytes: DCBEXCD1 and DCBEXCD2 for QISAM (as SYNAD
* left them), DECBEXC1 and DECBEXC2 for BISAM.
*
* What it took (cobc370's docs/ISAM-NOTES.md has the rest), measured
* on MVS 3.8j:
* - BISAM is waited for with WAIT on the DECB, not CHECK, which in an
*   ISAM DCB branches through DCBOPTCD.  Its requests are the READ and
*   WRITE macros' own: the DECB (length 'S') and a call through the
*   DCB, DCBLRAN for READ K, KU and WRITE K, DCBLWKN for WRITE KN.
* - A QISAM error comes through SYNAD, which here only says it came,
*   the reason read from the DCB after the macro.
* - The load's PUT of an unblocked record takes its key before it;
*   GET gives an unblocked record's key in R0, the data in R1.
* - WRITE KN's area is 16 bytes BISAM keeps, then the record (its
*   data alone, unblocked); the record anywhere else is refused (an
*   invalid request, DECBEXC1 X'10').
* - READ K finds a record deleted (OPTCD=L, X'FF' first) still; a
*   scan skips it; WRITE KN of its key replaces it.
* - A scan opened needs SETL B before its first GET.
* - DECBEXC1 X'02' says only that the record is an overflow record:
*   not an error.  The ISAM Interface Program, ISAM's macros on a
*   VSAM KSDS, sets it on READ K's records; and in a load it reports
*   a duplicate key as out of sequence (DCBEXCD2 X'80', not X'40'),
*   which the run time tells apart by the last key.  The load's
*   sequence and duplicate bits are DCBEXCD2's, the result's low byte.
*
* Not reentrant: one module's save area and SYNAD flag, as the run
* time is.  Each file's DECB is its own, in its CB.
*
         MACRO
&L       ISENT
&L       DS    0H
         STM   14,12,12(13)
         LR    12,15
         LA    0,&L-PLISAM
         SR    12,0
         USING PLISAM,12
         LR    11,13
         LA    13,SAVE
         ST    11,SAVE+4
         MEND
*
         MACRO
&L       ISRET
&L       L     13,SAVE+4
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         MEND
*
PLISAM   CSECT
         ENTRY PLIISOP,PLIISPUT,PLIISGET,PLIISSET,PLIISPX
         ENTRY PLIISRD,PLIISWK,PLIISWN,PLIISCL,PLIISORG
*
* --- OPEN
PLIISOP  ISENT
         L     2,0(,1)
         LA    2,0(,2)               the CB
         USING CB,2
         L     5,4(,1)
         LA    5,0(,5)               the DD name, 8 characters
         L     4,8(,1)
         N     4,=X'7FFFFFFF'        the mode
         ST    4,CBMODE
         XC    CBEXC,CBEXC
         LA    3,CBDCB
         USING IHADCB,3
         C     4,=F'1'
         BNE   OP2
         MVC   CBDCB(LOADLEN),LOADDCB
         MVC   DCBDDNAM,0(5)
         OPEN  ((3),(OUTPUT))
         B     OPDONE
OP2      C     4,=F'2'
         BNE   OP3
         MVC   CBDCB(SCANLEN),SCANDCB
         MVC   DCBDDNAM,0(5)
         OPEN  ((3),(INPUT))
         B     OPDONE
OP3      C     4,=F'3'
         BNE   OP4
         MVC   CBDCB(SCANLEN),SCANDCB
         MVC   DCBDDNAM,0(5)
         OPEN  ((3),(UPDAT))
         B     OPDONE
OP4      C     4,=F'4'
         BNE   OP5
         MVC   CBDCB(DIRLEN),DIRDCB
         MVC   DCBDDNAM,0(5)
         OPEN  ((3),(INPUT))
         B     OPDONE
OP5      MVC   CBDCB(DIRLEN),DIRDCB
         MVC   DCBDDNAM,0(5)
         GETMAIN R,LV=MSWALEN        the work area for adding records
         ST    1,CBMSWA
         ST    1,DCBMSWA
         MVC   DCBSMSW,=AL2(MSWALEN)
         OPEN  ((3),(OUTPUT))
OPDONE   TM    DCBOFLGS,X'10'
         BO    OPOK
         LA    15,8
         B     OPRET
OPOK     L     4,CBMODE
         C     4,=F'2'
         BL    OPINFO
         C     4,=F'3'
         BH    OPINFO
         SETL  (3),B                 a scan from the first record
OPINFO   LH    0,DCBLRECL
         ST    0,CBLRECL
         LH    0,DCBBLKSI
         ST    0,CBBLKSI
         SR    0,0
         IC    0,DCBKEYLE
         ST    0,CBKEYLEN
         LH    0,DCBRKP
         ST    0,CBRKP
         SR    0,0
         IC    0,DCBRECFM
         ST    0,CBRECFM
         SR    0,0
         IC    0,DCBOPTCD
         ST    0,CBOPTCD
         SR    15,15
OPRET    ISRET
         DROP  2,3
*
* --- the load's PUT
PLIISPUT ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     4,4(,1)
         LA    4,0(,4)               the record
         LA    3,CBDCB
         USING IHADCB,3
         MVI   SYNFLAG,0
         XC    DCBEXCD1(2),DCBEXCD1
         PUT   (3),(4)
         SR    15,15
         CLI   SYNFLAG,0
         BE    PUTRET
         LH    15,DCBEXCD1
         N     15,=X'0000FFFF'
         A     15,=X'00010000'
PUTRET   ISRET
         DROP  2,3
*
* --- a scan's GET, locate mode
PLIISGET ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         LA    3,CBDCB
         USING IHADCB,3
         MVI   SYNFLAG,0
         XC    DCBEXCD1(2),DCBEXCD1
         GET   (3)
         ST    1,CBREC
         ST    0,CBKEYP
         SR    15,15
         CLI   SYNFLAG,0
         BE    GETRET
         LH    15,DCBEXCD1
         N     15,=X'0000FFFF'
         A     15,=X'00010000'
         B     GETRET
GETEOF   LA    15,1                  EODAD: the registers as at GET
GETRET   ISRET
         DROP  2,3
*
* --- SETL K, or B for no key
PLIISSET ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     4,4(,1)
         LA    4,0(,4)               the key, or 0
         LA    3,CBDCB
         USING IHADCB,3
         ESETL (3)
         MVI   SYNFLAG,0
         XC    DCBEXCD1(2),DCBEXCD1
         LTR   4,4
         BNZ   SETK
         SETL  (3),B
         B     SETDONE
SETK     SETL  (3),K,(4)
SETDONE  SR    15,15
         CLI   SYNFLAG,0
         BE    SETRET
         LH    15,DCBEXCD1
         N     15,=X'0000FFFF'
         A     15,=X'00010000'
SETRET   ISRET
         DROP  2,3
*
* --- PUTX of the record the last GET gave
PLIISPX  ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         LA    3,CBDCB
         USING IHADCB,3
         MVI   SYNFLAG,0
         XC    DCBEXCD1(2),DCBEXCD1
         PUTX  (3)
         SR    15,15
         CLI   SYNFLAG,0
         BE    PXRET
         LH    15,DCBEXCD1
         N     15,=X'0000FFFF'
         A     15,=X'00010000'
PXRET    ISRET
         DROP  2,3
*
* --- BISAM READ K, or KU
PLIISRD  ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     6,4(,1)
         LA    6,0(,6)               the key
         L     4,8(,1)
         N     4,=X'7FFFFFFF'        update
         L     5,CBAREA
         LA    7,X'80'               READ K
         LTR   4,4
         BZ    RDGO
         LA    7,X'20'               READ KU
RDGO     LA    8,88                  DCBLRAN: the read-write K module
         BAL   10,BISAM
         L     0,CBDECB+16           DECBLOGR
         ST    0,CBREC
         L     0,CBDECB+20           DECBKEY
         ST    0,CBKEYP
         ISRET
         DROP  2
*
* --- BISAM WRITE K: what READ KU read, back in place
PLIISWK  ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     5,CBAREA
         L     6,CBKEYP              the key READ KU found
         LA    7,X'08'               WRITE K
         LA    8,88
         BAL   10,BISAM
         ISRET
         DROP  2
*
* --- BISAM WRITE KN: a record added
PLIISWN  ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         L     5,4(,1)
         LA    5,0(,5)               the record
         L     6,8(,1)
         LA    6,0(,6)               its key
         LA    7,X'04'               WRITE KN
         LA    8,92                  DCBLWKN: the write KN module
         BAL   10,BISAM
         ISRET
         DROP  2
*
* --- one BISAM request as the READ and WRITE macros make it, on the
* --- CB's DECB, and its wait: R2 the CB, R5 the area, R6 the key, R7
* --- the type, R8 the module's offset in the DCB; R15 0 or X'10000'
* --- and the exception bytes; back on R10
BISAM    DS    0H
         USING CB,2
         LA    3,CBDCB
         XC    CBDECB(28),CBDECB
         MVI   CBDECB+4,X'02'        length coded 'S'
         STC   7,CBDECB+5
         ST    3,CBDECB+8
         ST    5,CBDECB+12
         ST    6,CBDECB+20
         LA    1,CBDECB
         L     15,0(8,3)
         BALR  14,15
         LA    4,CBDECB
         WAIT  ECB=(4)
         SR    15,15
         ICM   15,3,CBDECB+24        DECBEXC1, DECBEXC2
         N     15,=X'0000FDFE'       not EXC1 X'02', an overflow
*                                    record; nor EXC2 X'01', the last
*                                    was READ KU: neither an error
         BZR   10
         A     15,=X'00010000'
         BR    10
         DROP  2
*
* --- the DD's DSORG: the JFCB's, from the DD, or else the data set's
* --- label's (OBTAIN); 0 when there is no such DD or no label
PLIISORG ISENT
         L     5,0(,1)
         LA    5,0(,5)               the DD name, 8 characters
         MVC   JDCB+40(8),0(5)       DCBDDNAM
         RDJFCB (JDCB)
         LTR   15,15
         BNZ   ORGNONE
         SR    15,15
         ICM   15,3,JFCB+98          JFCDSORG
         BNZ   ORGRET
         OBTAIN CAML                 the format-1 DSCB
         LTR   15,15
         BNZ   ORGNONE
         LA    1,DSCBA
         CLI   0(1),X'F1'
         BE    ORGD                  its data part first
         LA    1,44(,1)              or after its 44-byte key
ORGD     SR    15,15
         ICM   15,3,38(1)            DS1DSORG
         B     ORGRET
ORGNONE  SR    15,15
ORGRET   ISRET
*
* --- CLOSE
PLIISCL  ISENT
         L     2,0(,1)
         LA    2,0(,2)
         USING CB,2
         LA    3,CBDCB
         CLOSE ((3))
         L     1,CBMSWA
         LTR   1,1
         BZ    CLRET
         FREEMAIN R,LV=MSWALEN,A=(1)
         XC    CBMSWA,CBMSWA
CLRET    SR    15,15
         ISRET
         DROP  2
*
* --- SYNAD: only that it came; R15 its address, R14 the return
SYNEX    DS    0H
         USING SYNEX,15
         MVI   SYNFLAG,1
         BR    14
         DROP  15
SYNFLAG  DC    X'00'
*
         DS    0F
SAVE     DC    18F'0'
         LTORG
*
* --- the models, copied into a file's CB
LOADDCB  DCB   DSORG=IS,MACRF=(PM),DDNAME=PLIISAM,SYNAD=SYNEX
LOADLEN  EQU   *-LOADDCB
SCANDCB  DCB   DSORG=IS,MACRF=(GL,SK,PU),DDNAME=PLIISAM,SYNAD=SYNEX,   X
               EODAD=GETEOF
SCANLEN  EQU   *-SCANDCB
DIRDCB   DCB   DSORG=IS,MACRF=(RU,WUA),DDNAME=PLIISAM,SYNAD=SYNEX
DIRLEN   EQU   *-DIRDCB
JDCB     DCB   DDNAME=PLIISAM,DSORG=PS,MACRF=GM,EXLST=JEXL
JEXL     DC    X'87',AL3(JFCB)       RDJFCB's JFCB, the last entry
JFCB     DS    0F
         DS    CL176
CAML     CAMLST SEARCH,JFCB,JFCB+118,DSCBA
DSCBA    DS    0D
         DS    CL140
*
* --- a file's control block, which the run time allocates (CBLEN)
CB       DSECT
CBLRECL  DS    F                     0
CBBLKSI  DS    F                     4
CBKEYLEN DS    F                     8
CBRKP    DS    F                     12
CBRECFM  DS    F                     16
CBOPTCD  DS    F                     20
CBREC    DS    A                     24 the record
CBKEYP   DS    A                     28 its key
CBEXC    DS    F                     32
CBAREA   DS    A                     36 a block and 16 bytes
CBMODE   DS    F                     40
CBDECB   DS    7F                    44 the BISAM DECB
CBDCB    DS    0D                    72
         DS    32D
CBMSWA   DS    A                     328 the adds' work area, or 0
CBLEN    EQU   *-CB                  332
MSWALEN  EQU   32760
         DCBD  DSORG=IS
         END
