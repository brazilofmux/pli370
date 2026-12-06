//*  PLICLG -- compile, assemble, link and go, all on MVS 3.8j.
//*
//*  PLI370 compiles PL/I to S/370 assembler; IFOX00 and IEWL are the
//*  system's own.  IEWL takes what the program calls from PLIRT, the
//*  pli370 run time as a library, by automatic call: the program's
//*  object names the startup and its entry point (PLI@GO), and only
//*  the run time it uses is linked.  Adjust the data set names to
//*  where PLI370, PLIRT and the source live.  (fort370's F77CLG is the
//*  model.)
//*
//*  SYSIN of PLI is the source: member MEM of SRCLIB, or
//*  //PLI.SYSIN DD *, read as the compiler's standard input.
//*  %INCLUDE NAME reads member NAME of the PDS at //PLI.SYSLIB;
//*  give one if the program includes text.
//*  The compiler's listing is SYSPRINT's, laid out as PL/I (F)'s: the
//*  options, the source numbered, each message with its severity;
//*  PARM.PLI takes F's options (SOURCE, LINECNT=n, FLAGW/E/S, ...).
//*  The messages are SYSTERM's too.  The return code is IBM's: 0
//*  clean, 4 warnings, 8 errors, 12 a compiler limit, 16 no compile
//*  at all.  After a 4 the job goes on; after an 8 nothing runs.
//*  REGION=8192K for the compiler.  IFOX00 needs PARM='OBJ,NODECK'
//*  or it assembles cleanly and produces nothing.
//*
//*  LKED: SYSLIN is the program's object, then //LKED.SYSIN if the
//*  job gives one: INCLUDE cards for procedures compiled apart by
//*  PLICC, with a DD for their object library.
//*
//*  GO: SYSPRINT is a printer file, RECFM=VBA as PL/I (F) has it;
//*  SYSTERM has the run time's comments (a condition's, ERROR's);
//*  SYSIN is //GO.SYSIN DD *, DUMMY if not given.  A file's TITLE is
//*  a DD name (its characters a DD name can hold, in upper case,
//*  eight at most: TITLE('RECS.SEQ') is //GO.RECSSEQ).  Without a
//*  TITLE it is the file's name, the same way: two files whose names
//*  agree in those eight characters share one DD.
//*
//*  Each step tests only its own invocation's steps, so one job may
//*  run PLICLG once a program, and a program that fails to compile
//*  stops only itself; GO deletes the load module as it ends
//*  (//LOADLIB), so that many runs in one job do not fill the work
//*  volumes.  The assembly's listing is DUMMY: IFOX00 checks
//*  what PLI370 wrote, and a clean compile assembles cleanly; if ASM
//*  ends with RC 8 anyway, which is a compiler bug worth reporting,
//*  add //ASM.SYSPRINT DD SYSOUT=* to see IFOX00's messages.
//*
//PLICLG   PROC SRCLIB='HERC01.PLI370.SRC',MEM=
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
//SYSGO    DD DISP=(NEW,PASS),UNIT=SYSDA,
//            SPACE=(CYL,(1,1)),
//            DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)
//SYSUT1   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSUT2   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSUT3   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSPRINT DD DUMMY
//SYSIN    DD DSN=*.PLI.SYSPUNCH,DISP=(OLD,DELETE)
//LKED     EXEC PGM=IEWL,PARM='MAP,LET,LIST',REGION=2048K,
//            COND=((4,LT,PLI),(8,LE,ASM))
//SYSLIN   DD DSN=*.ASM.SYSGO,DISP=(OLD,DELETE)
//         DD DDNAME=SYSIN
//SYSLIB   DD DSN=HERC01.PLI370.PLIRT,DISP=SHR
//SYSLMOD  DD DSN=&&LOAD(GO),DISP=(NEW,PASS),UNIT=SYSDA,
//            SPACE=(TRK,(30,10,5))
//SYSUT1   DD UNIT=SYSDA,SPACE=(CYL,(5,5))
//SYSPRINT DD SYSOUT=*
//GO       EXEC PGM=*.LKED.SYSLMOD,REGION=8192K,
//            COND=((4,LT,PLI),(8,LE,ASM),(4,LT,LKED))
//SYSPRINT DD SYSOUT=*,DCB=(RECFM=VBA,LRECL=125,BLKSIZE=129)
//SYSTERM  DD SYSOUT=*
//SYSIN    DD DUMMY
//SYSUDUMP DD SYSOUT=*
//LOADLIB  DD DSN=*.LKED.SYSLMOD,DISP=(OLD,DELETE)
//         PEND
//*
//*  A run: //RUN EXEC PLICLG,MEM=HELLO
//*  With procedures compiled apart (PLICC) into HERC01.PLI370.OBJ:
//*    //RUN      EXEC PLICLG,MEM=MAIN
//*    //LKED.OBJ   DD DSN=HERC01.PLI370.OBJ,DISP=SHR
//*    //LKED.SYSIN DD *
//*     INCLUDE OBJ(MATHPKG)
//*    /*
