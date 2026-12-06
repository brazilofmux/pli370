*
* plispie -- the conditions the hardware raises, as PL/I conditions.
*
* PLISPIE, called once from pli_start (runtime/port.py), sets a SPIE
* exit for fixed-point divide (9), decimal divide (11), exponent
* overflow (12), exponent underflow (13) and floating-point divide
* (15), with exponent underflow unmasked and fixed-point and decimal
* overflow and significance masked, as PL/I (F) and FORTLIB have them.
* pli emits no tests for these on S/370 (its PLI_HW_CONDITIONS).
*
* The exit takes FORTLIB's fixup (fort370's f77spie, whose code this
* is): an overflow's result register gets the largest magnitude with
* the result's sign, an underflow's zero, a divide is left as it was.
* Then it does not call the run time itself -- an ON-unit may end in
* a GO TO out of it, which must not leave a SPIE exit in control --
* but resumes the program at TRAMP, the interrupted state kept in PEND.
*
* TRAMP, in the program's own state, takes an area from the C stack
* (word 76 of the interrupted save area), copies PEND into it, finds
* the statement's line in the latest PL/I save area on the chain (its
* mark X'D7D3C9F3', its line at 216: backend/hir_codegen_s370.h), and
* calls pli_raise(cond, oncode, line, 0, 0).  A statement's prefix can
* disable that condition: the line word's high byte, X'01' NOOVERFLOW,
* X'02' NOUNDERFLOW, X'04' NOZERODIVIDE (bits 24-26 of the word, as the
* run time's software raisers are told; the line is the low 24 bits).
* When the bit is on, the result stays the fixup's and pli_raise is not
* called.  If
* pli_raise returns -- an ON-unit for UNDERFLOW may -- TRAMP divides by
* zero on purpose: the exit knows that address, and resumes the
* interrupted program from the area, every register as it was, after
* the instruction.
*
* The exit is not reentrant: an interrupt in it abends.  TRAMP is, its
* state on the C stack until it has copied PEND.
*
* pli's conditions (ref/slow32/libpli.c): 3 OVERFLOW, 5 UNDERFLOW,
* 6 ZERODIVIDE; ONCODEs PL/I (F)'s: 300, 330, 320.
*
PLISPIE  CSECT
         STM   14,12,12(13)
         LR    12,15
         USING PLISPIE,12
         LA    1,PICA
         SVC   14                    SPIE
         LM    14,12,12(13)
         SR    15,15
         BR    14
         DROP  12
*
* --- the exit: R1 the PIE (+4 the old PSW, +12 R14-R2), R14 the
* --- return to the supervisor, R3-R13 the program's
PIEXIT   DS    0H
         USING PIEXIT,15
         STM   0,15,XREGS
         LR    12,15
         DROP  15
         USING PIEXIT,12
         LR    11,1                  the PIE
         L     2,8(,11)
         LA    2,0(,2)               where the program resumes
         C     2,=A(TRAPNXT)
         BE    RESUME                TRAMP's own: back to the program
         SR    3,3
         IC    3,8(,11)
         SRL   3,6                   the instruction's length code
         SLL   3,1                   in bytes
         SR    2,3                   the instruction
         SR    4,4
         IC    4,7(,11)              the interrupt code
         LA    5,6                   ZERODIVIDE
         LA    6,320
         C     4,=F'11'
         BNE   PINDP
         BAL   10,DPFIX              a DP's operand made packed
PINDP    C     4,=F'12'
         BL    PISAVE                9 and 11: the division suppressed
         C     4,=F'15'
         BE    PISAVE                FP divide: the dividend stays
         LA    5,3                   OVERFLOW
         LA    6,300
         C     4,=F'13'
         BNE   PIX
         LA    5,5                   UNDERFLOW
         LA    6,330
PIX      ST    5,PCOND
         ST    6,PONCODE
         XC    PIREG(8),PIREG
         SR    5,5
         IC    5,1(,2)
         N     5,=X'000000F0'        R1 of the instruction, for EX
         EX    5,STDX                its register, before the fixup
         SR    6,6
         IC    6,0(,2)               the operation code
         LA    7,XOPS
PIXOP    CLI   0(7),0
         BE    PIFIX                 not an extended operation
         CLM   6,1,0(7)
         BE    PIXFIX
         LA    7,1(,7)
         B     PIXOP
PIXFIX   LA    7,X'20'(,5)           extended: R1+2, the low half, too
         C     4,=F'13'
         BE    PIXZ
         TM    PIREG,X'80'
         BO    PIXN
         EX    7,LDXMAX
         B     PIFIX
PIXN     EX    7,LDXMAXN
         B     PIFIX
PIXZ     EX    7,LDZERO
PIFIX    C     4,=F'13'
         BE    PIUND
         TM    PIREG,X'80'
         BO    PIOVN
         EX    5,LDMAX               overflow: the largest, its sign
         B     PIPEND
PIOVN    EX    5,LDMAXN
         B     PIPEND
PIUND    EX    5,LDZERO              underflow: zero
         B     PIPEND
PISAVE   ST    5,PCOND
         ST    6,PONCODE
* the interrupted state, for TRAMP, which runs next
PIPEND   MVC   PPSW(8),4(11)         the old PSW
         MVC   PR14(20),12(11)       R14, R15, R0, R1, R2
         MVC   PR3(44),XREGS+12      R3-R13
         MVC   9(3,11),=AL3(TRAMP)   the program resumes at TRAMP,
         LA    2,PEND
         ST    2,28(,11)             with R2 the pending state
         LM    0,15,XREGS
         BR    14
* TRAMP's trap: R2 the area it made, the interrupted state in it
RESUME   L     3,28(,11)             the area (R2 at the trap)
         MVC   4(8,11),APSW(3)       the interrupted PSW
         MVC   12(20,11),AR14(3)     its R14-R2
         L     14,XREGS+56           the return to the supervisor
         LM    3,13,AR3(3)           its R3-R13
         BR    14
*
* --- DPFIX: a DP the interrupt suppressed (decimal divide, code 11)
* --- left the shifted dividend where its quotient and remainder go,
* --- which the code after it reads as packed (S0C7): both are made
* --- zero, each with its sign, whether the condition is disabled or
* --- an ON-unit returns.  R2 the instruction, R7-R9 work, R10 back.
DPFIX    MVC   DPREGS(64),XREGS      the program's R3-R13
         MVC   DPREGS+56(8),12(11)   its R14 and R15, from the PIE
         MVC   DPREGS(12),20(11)     its R0, R1 and R2
         SR    8,8
         SR    7,7
         IC    7,2(,2)
         SRL   7,4                   B1
         LTR   7,7
         BZ    DPNOB
         SLL   7,2
         L     8,DPREGS(7)           its contents
DPNOB    LH    7,2(,2)
         N     7,=X'00000FFF'        D1
         AR    8,7
         LA    8,0(,8)               the first operand
         SR    7,7
         IC    7,1(,2)
         SRL   7,4                   L1, its length less one
         EX    7,DPXC
         LA    9,0(7,8)
         OI    0(9),X'0C'            the remainder's sign, at the end
         SR    9,9
         IC    9,1(,2)
         N     9,=X'0000000F'        L2
         SR    7,9                   L1-L2, the quotient's length
         LA    9,0(7,8)
         BCTR  9,0
         OI    0(9),X'0C'            the quotient's sign
         BR    10
DPXC     XC    0(0,8),0(8)
*
STDX     STD   0,PIREG
LDMAX    LD    0,MAXP
LDMAXN   LD    0,MAXN
LDXMAX   LD    0,XMAXP
LDXMAXN  LD    0,XMAXN
LDZERO   LD    0,ZERO
         LTORG
         DROP  12
*
* --- TRAMP: the program's state but R2, which is PEND; the PSW's
* --- condition code and mask as they were
TRAMP    DS    0H
         USING PEND,2
         STD   0,PF0                 the floating-point registers,
         STD   2,PF2                 with the fixup's result
         STD   4,PF4
         STD   6,PF6
         BALR  12,0
         USING *,12
         L     3,PR13                the interrupted save area
         L     4,76(,3)              the C stack's next free byte
         MVC   ASTATE(PENDLEN,4),PEND
         DROP  2
         ST    3,4(,4)               chained back to the program's
         LA    5,AREALEN(,4)
         ST    5,76(,4)              the C stack past it
         LR    13,4
* the line: the latest PL/I save area's
         LR    7,3
         SR    6,6
WLOOP    CLC   0(4,7),MARK
         BE    WFOUND
         L     7,4(,7)
         LA    7,0(,7)
         LTR   7,7
         BNZ   WLOOP
         B     WDONE
WFOUND   L     6,216(,7)             the line, the prefix's bits above
         N     6,=X'00FFFFFF'        the line alone
         L     5,ASTATE+PCONDO(13)   the condition
         C     5,=F'3'               OVERFLOW
         BE    WOF
         C     5,=F'5'               UNDERFLOW
         BE    WUF
         C     5,=F'6'               ZERODIVIDE
         BNE   WDONE
         TM    216(7),X'04'          NOZERODIVIDE
         BO    WSKIP
         B     WDONE
WOF      TM    216(7),X'01'          NOOVERFLOW
         BO    WSKIP
         B     WDONE
WUF      TM    216(7),X'02'          NOUNDERFLOW
         BO    WSKIP
WDONE    MVC   APL(4,13),ASTATE+PCONDO(13)   cond
         MVC   APL+4(4,13),ASTATE+PONCO(13)  oncode
         ST    6,APL+8(,13)          line
         XC    APL+12(8,13),APL+12(13)       no name, no detail
         LA    1,APL(,13)
         L     15,=V(PLIRAISE)
         BALR  14,15
* pli_raise returned, or the condition was disabled: the program goes
* on after the instruction, with the fixup's result
WSKIP    LD    0,ASTATE+PF0O(,13)
         LD    2,ASTATE+PF0O+8(,13)
         LD    4,ASTATE+PF0O+16(,13)
         LD    6,ASTATE+PF0O+24(,13)
         LR    2,13                  the area, for the exit
         SR    3,3
         DR    0,3                   the exit's sign to resume
TRAPNXT  DS    0H
         DC    H'0'                  never reached
MARK     DC    X'D7D3C9F3'
         LTORG
*
         DS    0D
MAXP     DC    X'7FFFFFFFFFFFFFFF'
MAXN     DC    X'FFFFFFFFFFFFFFFF'
XMAXP    DC    X'71FFFFFFFFFFFFFF'   the low half of the largest
XMAXN    DC    X'F1FFFFFFFFFFFFFF'
ZERO     DC    D'0'
* the extended operations: AXR SXR MXR MXDR MXD
XOPS     DC    X'3637262767',X'00'
         DS    0F
PICA     DC    X'02'                 the mask: exponent underflow on
         DC    AL3(PIEXIT)
         DC    X'005D'               interrupts 9, 11, 12, 13, 15
         DS    0D
PIREG    DS    D                     the register before the fixup
XREGS    DS    16F                   the exit's own registers
DPREGS   DS    16F                   DPFIX: the program's registers
* the interrupted state, from the exit to TRAMP
         DS    0D
PEND     DS    0D
PPSW     DS    2F                    +0   the PSW
PR14     DS    5F                    +8   R14, R15, R0, R1, R2
PR3      DS    10F                   +28  R3-R12
PR13     DS    F                     +68  R13
PF0      DS    D                     +72  the floating-point registers
PF2      DS    D
PF4      DS    D
PF6      DS    D
PCOND    DS    F                     +104 pli's condition
PONCODE  DS    F                     +108 its ONCODE
PENDLEN  EQU   112
PF0O     EQU   72
PCONDO   EQU   104
PONCO    EQU   108
* TRAMP's area on the C stack: a save area (to word 76, the C stack
* pointer, inclusive), the state, the parameters
ASTATE   EQU   80                    past word 76, the C stack pointer
APSW     EQU   ASTATE
AR14     EQU   ASTATE+8
AR3      EQU   ASTATE+28
APL      EQU   ASTATE+PENDLEN
AREALEN  EQU   APL+24
         END
