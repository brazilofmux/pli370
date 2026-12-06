//*  PLICC -- compile and assemble only: an external procedure compiled
//*  apart, into an object library, for PLICLG to link with a program.
//*
//*  The source is member MEM of SRCLIB, or //PLI.SYSIN DD *; its
//*  %INCLUDE texts, if any, members of the PDS at //PLI.SYSLIB.  The
//*  object goes to OBJLIB(MEM), a PDS of FB 80 records (allocate it
//*  once: SPACE=(TRK,(10,10,10)), DCB=(RECFM=FB,LRECL=80,
//*  BLKSIZE=3120)), or wherever //ASM.SYSGO says.
//*
//*  The program that calls it declares it ENTRY ... EXTERNAL, and
//*  PLICLG links them: //LKED.OBJ DD for OBJLIB and an INCLUDE card
//*  in //LKED.SYSIN.  An external name of eight characters or fewer
//*  is the procedure's name in upper case (_ as @); a longer one is
//*  # and seven characters of a hash of it, the same in every
//*  compilation, so the two sides agree without either naming it.
//*
//PLICC    PROC SRCLIB='HERC01.PLI370.SRC',MEM=,
//            OBJLIB='HERC01.PLI370.OBJ'
//PLI      EXEC PGM=PLI370,REGION=8192K
//STEPLIB  DD DSN=HERC01.PLI370.LOAD,DISP=SHR
//SYSPRINT DD SYSOUT=*,DCB=(RECFM=FBA,LRECL=133,BLKSIZE=1330)
//SYSTERM  DD SYSOUT=*
//SYSIN    DD DSN=&SRCLIB(&MEM),DISP=SHR
//SYSPUNCH DD DISP=(NEW,PASS),UNIT=SYSDA,
//            SPACE=(CYL,(5,5)),
//            DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)
//ASM      EXEC PGM=IFOX00,PARM='OBJ,NODECK',REGION=2048K,
//            COND=(4,LT,PLI)
//SYSLIB   DD DSN=SYS1.MACLIB,DISP=SHR
//SYSGO    DD DSN=&OBJLIB(&MEM),DISP=SHR
//SYSUT1   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSUT2   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSUT3   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSPRINT DD DUMMY
//SYSIN    DD DSN=*.PLI.SYSPUNCH,DISP=(OLD,DELETE)
//         PEND
//*
//*  A procedure: //CC EXEC PLICC,MEM=MATHPKG
