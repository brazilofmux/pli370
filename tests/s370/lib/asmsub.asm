*
* asmsub -- assembler routines tests/s370/asmcall.pli calls through
* ENTRY OPTIONS(ASM): OS linkage, R1 on a list of the arguments'
* addresses, the last word's high-order bit on; R15 back, which
* OPTIONS(RETCODE) keeps for PLIRETV.  Leaf routines: no save area of
* their own, the caller's registers restored; R15, the entry
* address, their base.
*
* ASMADD(A, B, C)   C = A + B, each FIXED BINARY(31)
ASMADD   CSECT
         STM   14,12,12(13)
         LM    2,4,0(1)
         L     5,0(,2)
         A     5,0(,3)
         ST    5,0(,4)
         LM    14,12,12(13)
         SR    15,15
         BR    14
*
* ASMCNT(...)   R15 = the number of arguments, by the high-order bit
ASMCNT   CSECT
         USING ASMCNT,15
         STM   14,12,12(13)
         SR    2,2
CNTLOOP  LA    2,1(,2)
         TM    0(1),X'80'
         BO    CNTDONE
         LA    1,4(,1)
         B     CNTLOOP
CNTDONE  LR    15,2
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         DROP  15
*
* ASMSET(S)   S's first eight bytes = 'ASSEMBLR'
ASMSET   CSECT
         USING ASMSET,15
         STM   14,12,12(13)
         L     2,0(,1)
         MVC   0(8,2),=C'ASSEMBLR'
         LM    14,12,12(13)
         SR    15,15
         BR    14
         LTORG
         DROP  15
*
* ASMHW(V)   R15 = the halfword V's address holds: a VARYING string's
*            current length
ASMHW    CSECT
         STM   14,12,12(13)
         L     2,0(,1)
         LH    15,0(,2)
         L     14,12(,13)
         LM    0,12,20(13)
         BR    14
         END
