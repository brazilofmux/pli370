*
* pliwait -- PLIWAIT, PL/I's WAIT statement on MVS (pli's S_WAIT,
* through s370/pli_s370_main.h's pli_s370_wait).
*
* An EVENT is one word, an ECB, 0 (incomplete) when its storage is
* allocated; what completes it is a POST, by a system service or an
* assembler routine the program passed the EVENT to.  WAIT (E1, ...)
* (N) waits until N of them are complete, all of them without (N);
* N zero or less is no wait, N past their number is all of them (the
* Optimizer's rule).  The ECBs go to MVS's WAIT as an ECB list: R0
* the count, R1 the list's address complemented, the last entry
* marked X'80' -- as SYS1.MACLIB's WAIT n,ECBLIST= expands.  A
* complete ECB counts at once, as MVS has it.
*
* Entered by cc370's convention: R1 -> (list, n, count), the list n
* words of ECB addresses in the caller's storage, n at least 1.
*
PLIWAIT  CSECT
         STM   14,12,12(13)
         LR    12,15
         USING PLIWAIT,12
         L     2,0(,1)               the list
         L     3,4(,1)               its entries
         L     4,8(,1)               the count wanted
         LTR   3,3
         BNP   DONE                  no events
         LTR   4,4
         BNP   DONE                  N <= 0: no wait
         CR    4,3
         BNH   COUNTOK
         LR    4,3                   N past their number: all of them
COUNTOK  LR    5,3
         BCTR  5,0
         SLL   5,2
         LA    5,0(5,2)              the last entry
         OI    0(5),X'80'            marked last
         LR    1,2
         LR    0,4
         LCR   1,1                   an ECB list
         SVC   1                     WAIT
         NI    0(5),X'7F'            the list as it was
DONE     LM    14,12,12(13)
         SR    15,15
         BR    14
         END
