*
* plishim -- PLICALLU, the run time's call of an ON-unit (pli's
* pli_call_unit(unit, link), runtime/port.py).
*
* An ON-unit is a PL/I procedure: its prologue takes the PL/I stack's
* top and floor from its caller's save area (words at 176 and 180,
* backend/hir_codegen_s370.h, S370_HDR_DTOP), and the C stack pointer
* from word 76.  The run time calls it from C, whose save areas have
* no PL/I words.  So this walks the save-area chain back from its C
* caller to the latest PL/I one -- every PL/I unit's save area begins
* with the mark X'D7D3C9F3' -- takes a save area of its own from the C
* stack, gives it that area's top and floor and the C stack pointer,
* and calls the unit with the link as its one argument, as a PL/I
* caller passes an internal procedure's.  No PL/I save area on the
* chain is a fault of the run time's: ABEND U4001.
*
* Entered by cc370's convention: R1 -> (unit, link), R13 the caller's
* save area, whose word 76 is the C stack's next free byte.
*
PLICALLU CSECT
         STM   14,12,12(13)
         LR    12,15
         USING PLICALLU,12
         L     2,0(,1)               the unit
         L     3,4(,1)               its link
         LR    4,13
WALK     CLC   0(4,4),MARK           a PL/I unit's save area?
         BE    FOUND
         L     4,4(,4)               the one before it
         LA    4,0(,4)
         LTR   4,4
         BNZ   WALK
         LA    1,4001
         SVC   13                    ABEND U4001
FOUND    L     5,76(,13)             a save area from the C stack
         ST    13,4(,5)
         ST    5,8(,13)
         LA    6,AREALEN(,5)
         ST    6,76(,5)              the C stack goes on past it
         MVC   176(8,5),176(4)       the PL/I stack's top and floor
         LR    13,5
         ST    3,PLIST(,13)          the parameter list: the link
         OI    PLIST(13),X'80'
         LA    1,PLIST(,13)
         LR    15,2
         BALR  14,15
         L     13,4(,13)
         LM    14,12,12(13)
         BR    14
MARK     DC    X'D7D3C9F3'
PLIST    EQU   216
AREALEN  EQU   224
         END
