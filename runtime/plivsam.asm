*
* plivsam -- VSAM for pli370's RECORD files (docs/PLAN.md, S4).
*
* A RECORD file whose DD is a VSAM cluster (the JFCB's DSORG X'0008',
* AM: PLIISORG) is that cluster through these, with OS linkage, R1 on
* a list of values, the result in R15.  Each file has a control block
* the run time allocates (CB below), its ACB and RPL copied in from
* the models at the end:
*
*   PLIVSOP(cb, ddname, mode)  OPEN.  mode: 1 OUTPUT, 2 reset the
*                              cluster (RST: empty, as OUTPUT makes
*                              a data set new), 4 sequential only.
*                              0, else X'10000' + R15 * 256 + the
*                              ACB's ERROR code.  CB's first words
*                              then hold LRECL, KEYLEN, RKP and the
*                              kind: 1 KSDS, 2 ESDS, 3 RRDS.
*   PLIVSRQ(cb, req, opt, len) a request: req 1 GET, 2 PUT (len
*                              bytes), 3 ERASE, 4 POINT; opt the
*                              RPL's OPTCD, one of OPTTAB's.  0,
*                              else R15 * 256 + the RPL's FDBK
*                              (X'804' the end of the data, X'808'
*                              a duplicate key, X'80C' a key out of
*                              sequence, X'810' no record).  A GET
*                              leaves its record at CBAREA, its
*                              length in CBRECL; an RRDS's record
*                              number goes to and from CBRRN.
*   PLIVSCL(cb)                CLOSE
*
* An ESDS is opened with KEY first (OPEN takes it, and TESTCB then
* says what the cluster is), then closed and opened again with ADR.
* No exit list: without EODAD, LERAD or SYNAD VSAM returns to the
* request with R15 and the feedback code, which are tested here, as
* cobc370 found best.
*
* Not reentrant: one module's save area, and the macros' lists, as
* the run time is.  Each file's ACB and RPL are its own, in its CB.
*
         MACRO
&L       VSENT
&L       DS    0H
         STM   14,12,12(13)
         LR    12,15
         LA    0,&L-PLIVSAM
         SR    12,0
         USING PLIVSAM,12
         LR    11,13
         LA    13,SAVE
         ST    11,SAVE+4
         MEND
*
         MACRO
&L       VSRET
&L       L     13,SAVE+4
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         MEND
*
CB       DSECT
CBLRECL  DS    F                     SHOWCB's LRECL,
CBKEYLEN DS    F                     KEYLEN,
CBRKP    DS    F                     RKP: in this order
CBKIND   DS    F                     1 KSDS, 2 ESDS, 3 RRDS
CBRECL   DS    F                     the record GET gave: its length
CBRRN    DS    F                     ARG: an RRDS's number, ESDS RBA
CBAREA   DS    A                     the record's area, AREALEN bytes
CBKBUF   DS    A                     ARG: a KSDS's key, KEYLEN bytes
CBERR    DS    F
CBLOPT   DS    F                     the RPL's OPTCD now: OPTTAB's
CBMODE   DS    F
CBACB    DS    XL96
CBRPL    DS    XL96
*
PLIVSAM  CSECT
         ENTRY PLIVSOP,PLIVSRQ,PLIVSCL
*
* --- OPEN
PLIVSOP  VSENT
         LM    2,4,0(1)              cb, ddname, mode
         LA    2,0(,2)
         USING CB,2
         MVC   DDN,0(3)
         ST    4,CBMODE
         MVC   CBACB(ACBLEN),MACB
         MVC   CBRPL(RPLLEN),MRPL
         MVC   CBLOPT,=F'-1'
         LA    3,CBACB
         LA    4,CBRPL
         MODCB ACB=(3),DDNAME=(*,DDN)
         LTR   15,15
         BNZ   OPMOD
         SR    9,9                   KEY
         BAL   10,OPMAC
         LTR   15,15
         BNZ   OPFAIL
         TESTCB ACB=(3),ATRB=ESDS
         BNE   OPKIND
         CLOSE ((3))
         LA    9,16                  ADR, for an ESDS
         BAL   10,OPMAC
         LTR   15,15
         BNZ   OPFAIL
OPKIND   LA    5,1
         TESTCB ACB=(3),ATRB=KSDS
         BE    OPK
         LA    5,2
         TESTCB ACB=(3),ATRB=ESDS
         BE    OPK
         LA    5,3
OPK      ST    5,CBKIND
         SHOWCB ACB=(3),AREA=(2),LENGTH=12,FIELDS=(LRECL,KEYLEN,RKP)
         L     5,CBAREA
         LA    7,CBRRN
         CLC   CBKIND,=F'1'
         BNE   OPARG
         L     7,CBKBUF
OPARG    MODCB RPL=(4),ACB=(3),AREA=(5),AREALEN=32760,ARG=(7)
         LTR   15,15
         BNZ   OPMOD
         SR    15,15
         B     OPRET
OPMOD    L     15,=X'00020000'       MODCB refused
         B     OPRET
OPFAIL   ST    15,CBERR
         SHOWCB ACB=(3),AREA=W,LENGTH=4,FIELDS=(ERROR)
         L     15,CBERR
         SLL   15,8
         IC    15,W+3
         A     15,=X'00010000'
OPRET    VSRET
*
* the ACB's MACRF for CBMODE (R9 0 KEY, 16 ADR), then OPEN; R15
* OPEN's, 0 when a warning (4) left it open
OPMAC    LA    6,0                   INPUT, UPDATE as OUTPUT
         TM    CBMODE+3,1
         BZ    OPM1
         LA    6,4                   OUTPUT
         TM    CBMODE+3,2
         BZ    OPM1
         LA    6,8                   OUTPUT, RST
         TM    CBMODE+3,4
         BZ    OPM1
         LA    6,12                  OUTPUT, RST, sequential only
OPM1     AR    6,9
         B     MACTAB(6)
MACTAB   B     MK0
         B     MK1
         B     MK2
         B     MK3
         B     MA0
         B     MA1
         B     MA2
         B     MA3
MK0      MODCB ACB=(3),MACRF=(KEY,SEQ,SKP,DIR,IN)
         B     OPMO
MK1      MODCB ACB=(3),MACRF=(KEY,SEQ,SKP,DIR,OUT)
         B     OPMO
MK2      MODCB ACB=(3),MACRF=(KEY,SEQ,SKP,DIR,OUT,RST)
         B     OPMO
MK3      MODCB ACB=(3),MACRF=(KEY,SEQ,SKP,OUT,RST)
         B     OPMO
MA0      MODCB ACB=(3),MACRF=(ADR,SEQ,DIR,IN)
         B     OPMO
MA1      MODCB ACB=(3),MACRF=(ADR,SEQ,DIR,OUT)
         B     OPMO
MA2      MODCB ACB=(3),MACRF=(ADR,SEQ,DIR,OUT,RST)
         B     OPMO
MA3      MODCB ACB=(3),MACRF=(ADR,SEQ,OUT,RST)
OPMO     LTR   15,15
         BNZ   OPMOD
         OPEN  ((3))
         C     15,=F'4'
         BNE   OPMR
         SR    15,15                 open, with a warning
OPMR     BR    10
*
* --- a request
PLIVSRQ  VSENT
         LM    2,5,0(1)              cb, req, opt, len
         LA    2,0(,2)
         LR    6,5                   len
         LR    5,4                   opt
         LA    4,CBRPL
         C     5,CBLOPT
         BE    RQGO
         ST    5,CBLOPT
         SLL   5,2
         B     OPTTAB(5)
* OPTTAB: the OPTCDs the run time asks for, in its order (port.py's
* VS_ names)
OPTTAB   B     OP0
         B     OP1
         B     OP2
         B     OP3
         B     OP4
         B     OP5
         B     OP6
         B     OP7
OP0      MODCB RPL=(4),OPTCD=(KEY,SEQ,NUP,KEQ)
         B     OPDONE
OP1      MODCB RPL=(4),OPTCD=(KEY,SEQ,UPD,KEQ)
         B     OPDONE
OP2      MODCB RPL=(4),OPTCD=(KEY,DIR,NUP,KEQ)
         B     OPDONE
OP3      MODCB RPL=(4),OPTCD=(KEY,DIR,UPD,KEQ)
         B     OPDONE
OP4      MODCB RPL=(4),OPTCD=(KEY,SKP,NUP,KEQ)
         B     OPDONE
OP5      MODCB RPL=(4),OPTCD=(KEY,SEQ,NUP,KGE)
         B     OPDONE
OP6      MODCB RPL=(4),OPTCD=(ADR,SEQ,NUP)
         B     OPDONE
OP7      MODCB RPL=(4),OPTCD=(ADR,SEQ,UPD)
OPDONE   LTR   15,15
         BZ    RQGO
         MVC   CBLOPT,=F'-1'
         L     15,=X'00020000'       MODCB refused
         B     RQRET
RQGO     C     3,=F'2'
         BE    RQPUT
         C     3,=F'3'
         BE    RQERA
         C     3,=F'4'
         BE    RQPNT
         GET   RPL=(4)
         LTR   15,15
         BNZ   RQFAIL
         SHOWCB RPL=(4),AREA=W,LENGTH=4,FIELDS=(RECLEN)
         MVC   CBRECL,W
         SR    15,15
         B     RQRET
RQPUT    MODCB RPL=(4),RECLEN=(6)
         LTR   15,15
         BNZ   OPDONE
         PUT   RPL=(4)
         B     RQEND
RQERA    ERASE RPL=(4)
         B     RQEND
RQPNT    POINT RPL=(4)
RQEND    LTR   15,15
         BZ    RQRET
RQFAIL   ST    15,CBERR
         SHOWCB RPL=(4),AREA=W,LENGTH=4,FIELDS=(FDBK)
         L     15,CBERR
         SLL   15,8
         IC    15,W+3
RQRET    VSRET
*
* --- CLOSE
PLIVSCL  VSENT
         L     2,0(,1)
         LA    2,0(,2)
         LA    3,CBACB
         CLOSE ((3))
         VSRET
         DROP  2
*
         DS    0F
SAVE     DC    18F'0'
W        DC    F'0'
DDN      DC    CL8' '
         LTORG
*
* --- the models, copied into a file's CB
MACB     ACB   DDNAME=PLIVSAM,MACRF=(KEY,SEQ,IN)
ACBLEN   EQU   *-MACB
MRPL     RPL   ACB=MACB,AREA=SAVE,AREALEN=4,OPTCD=(KEY,SEQ,NUP,MVE,KEQ,X
               FKS)
RPLLEN   EQU   *-MRPL
         END
