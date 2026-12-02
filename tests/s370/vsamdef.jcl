//PLIVSDEF JOB (TEST),'PLI370',CLASS=A,MSGCLASS=Z,MSGLEVEL=(1,1),
//             REGION=4096K,USER=HERC01,PASSWORD=@HERC01PW@
//*
//* The VSAM clusters tests/s370/vsam*.pli use (docs/PLAN.md S4),
//* defined once: each test's OUTPUT resets its cluster (REUSE), so
//* the tests can run again and again.  Submit with tk5-run, which
//* fills in the password.
//*
//* They go in a user catalog of their own, UCVSTEST on WORK01, which
//* the master catalog's alias VSTEST reaches, so a test's DD needs no
//* STEPCAT; a DEFINE CLUSTER gone wrong then costs that catalog, not
//* the system's.  Where there is none yet:
//*   DEFINE USERCATALOG (NAME(UCVSTEST) VOLUME(WORK01) CYLINDERS(5 1))
//*   DEFINE ALIAS (NAME(VSTEST) RELATE(UCVSTEST))
//*   DEFINE SPACE (VOLUMES(WORK01) CYLINDERS(30 5)) CATALOG(UCVSTEST)
//* (a catalog's own space is not a data space: the clusters need the
//* third).
//*
//DEF      EXEC PGM=IDCAMS
//STEPCAT  DD DSN=UCVSTEST,DISP=SHR
//SYSPRINT DD SYSOUT=Z
//SYSIN    DD *
  DEFINE CLUSTER (NAME(VSTEST.PLI370.KSDS) INDEXED KEYS(8 0) -
         RECORDSIZE(80 80) TRACKS(3 3) REUSE VOLUMES(WORK01)) -
         DATA (NAME(VSTEST.PLI370.KSDS.DATA)) -
         INDEX (NAME(VSTEST.PLI370.KSDS.INDEX)) -
         CATALOG(UCVSTEST)
  DEFINE CLUSTER (NAME(VSTEST.PLI370.ESDS) NONINDEXED -
         RECORDSIZE(80 80) TRACKS(3 3) REUSE VOLUMES(WORK01)) -
         DATA (NAME(VSTEST.PLI370.ESDS.DATA)) -
         CATALOG(UCVSTEST)
  DEFINE CLUSTER (NAME(VSTEST.PLI370.RRDS) NUMBERED -
         RECORDSIZE(80 80) TRACKS(3 3) REUSE VOLUMES(WORK01)) -
         DATA (NAME(VSTEST.PLI370.RRDS.DATA)) -
         CATALOG(UCVSTEST)
  LISTCAT LEVEL(VSTEST.PLI370) CATALOG(UCVSTEST)
/*
//
