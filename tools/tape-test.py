#!/usr/bin/env python3
"""tape-test.py -- the MVS package installed from its tape, as
docs/INSTALL-MVS.txt says (pasc370's bench/tape-test.py is the model):
out/mvs/PLI370.aws mounted on drive 480 (the Hercules console's
devinit), one IEBCOPY job restoring the two libraries as
HERC01.PLI370.TAPE.LOAD and HERC01.PLI370.TAPE.PLIRT, and PLICLG and
PLICC -- read from the tape's third and fourth files -- used with them:

  RUN1  a program compiled, linked and run
  CC    an external procedure compiled into an object library by PLICC
  RUN2  a program linked with it through //LKED.SYSIN's INCLUDE
  RUN3  PARM='--strict': DO FOREVER refused, PLI's code 8 (an error), nothing after
  RUN4  the same program without it: compiled and run

It passes when each does what it should.

Run from the repository root after `make mvs`, with TK5 up."""
import os, re, sys, threading, time
from urllib.parse import quote_plus
from urllib.request import urlopen
import importlib.util

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location('run370', os.path.join(REPO, 'tools', 'run370.py'))
run370 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(run370)

CONSOLE = os.environ.get('HERC_CONSOLE', 'http://localhost:8038/cgi-bin/tasks/syslog')
HLOG = os.path.expanduser(os.environ.get('HERC_LOG', '~/tk5/log/3033.log'))
AWS = os.path.join(REPO, 'out', 'mvs', 'PLI370.aws')
JOB = 'PLITAPE'
JOBCARD = (f"//{JOB:<8} JOB (TEST),'PLI370 TAPE',CLASS=A,MSGCLASS=Z,\n"
           "//         USER=HERC01,PASSWORD=@HERC01PW@\n")
LIBS = ('LOAD', 'PLIRT', 'OBJ')


def console(cmd):
    urlopen(f"{CONSOLE}?command={quote_plus(cmd)}", timeout=10).read()


def mount_watcher(stop):
    """devinit again whenever MVS asks for the volume (IEF233A)"""
    seen = set()
    pos = os.path.getsize(HLOG)
    while not stop.is_set():
        with open(HLOG, 'rb') as f:
            f.seek(pos)
            data = f.read().decode('latin-1')
        for m in re.finditer(r'JOB +(\d+) +\*?IEF233A M 480,PLI370[^\n]*', data):
            if m.group(0) not in seen:
                seen.add(m.group(0))
                console(f'devinit 0480 {AWS}')
        time.sleep(2)


def proc(name):
    """jcl/NAME.jcl, its comments out, its libraries the tape's"""
    text = ''.join(l for l in open(os.path.join(REPO, 'jcl', name + '.jcl')) if not l.startswith('//*'))
    for lib in LIBS:
        text = text.replace(f"HERC01.PLI370.{lib}", f"HERC01.PLI370.TAPE.{lib}")
    return text


def step(text, invocation, pstep):
    """a procedure step's code: 'RC 0000', 'ABEND ...', or None if it did not run"""
    m = re.search(rf'IEF142I {JOB} {pstep} {invocation} - STEP WAS EXECUTED - COND CODE (\d+)', text)
    if m: return 'RC ' + m.group(1)
    m = re.search(rf'IEF450I {JOB} {pstep} {invocation} - ABEND (\S+)', text)
    return 'ABEND ' + m.group(1) if m else None


def main():
    out = os.path.join(REPO, 'out', 'tape')
    os.makedirs(out, exist_ok=True)
    if not os.path.exists(AWS): sys.exit('tape-test: no out/mvs/PLI370.aws (make mvs)')
    jcl = JOBCARD
    for lib in LIBS:
        jcl += (f"//DEL{lib:<5} EXEC PGM=IEFBR14\n"
                f"//DD1      DD DSN=HERC01.PLI370.TAPE.{lib},DISP=(MOD,DELETE),\n"
                f"//            SPACE=(TRK,(1)),UNIT=SYSDA\n")
    jcl += """\
//RESTORE  EXEC PGM=IEBCOPY
//SYSPRINT DD SYSOUT=Z
//TAPE1    DD DSN=PLI370.LOAD,UNIT=TAPE,VOL=SER=PLI370,
//            LABEL=(1,SL),DISP=OLD
//TAPE2    DD DSN=PLI370.PLIRT,UNIT=TAPE,VOL=SER=PLI370,
//            LABEL=(2,SL),DISP=OLD
//LOADLIB  DD DSN=HERC01.PLI370.TAPE.LOAD,DISP=(NEW,CATLG),
//            UNIT=SYSDA,SPACE=(CYL,(3,1,10))
//PLIRT    DD DSN=HERC01.PLI370.TAPE.PLIRT,DISP=(NEW,CATLG),
//            UNIT=SYSDA,SPACE=(CYL,(2,1,60))
//SYSUT3   DD UNIT=SYSDA,SPACE=(CYL,(1,1))
//SYSIN    DD *
 COPY INDD=TAPE1,OUTDD=LOADLIB
 COPY INDD=TAPE2,OUTDD=PLIRT
/*
//PROC     EXEC PGM=IEBGENER,COND=(0,NE)
//SYSPRINT DD SYSOUT=Z
//SYSIN    DD DUMMY
//SYSUT1   DD DSN=PLICLG.JCL,UNIT=TAPE,VOL=SER=PLI370,
//            LABEL=(3,SL),DISP=OLD
//SYSUT2   DD SYSOUT=Z
//PROC2    EXEC PGM=IEBGENER,COND=(0,NE)
//SYSPRINT DD SYSOUT=Z
//SYSIN    DD DUMMY
//SYSUT1   DD DSN=PLICC.JCL,UNIT=TAPE,VOL=SER=PLI370,
//            LABEL=(4,SL),DISP=OLD
//SYSUT2   DD SYSOUT=Z
//OBJLIB   EXEC PGM=IEFBR14
//DD1      DD DSN=HERC01.PLI370.TAPE.OBJ,DISP=(NEW,CATLG),
//            UNIT=SYSDA,SPACE=(TRK,(10,10,10)),
//            DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)
"""
    jcl += proc('PLICLG') + proc('PLICC')
    jcl += """\
//RUN1     EXEC PLICLG
//PLI.SYSIN DD *
 TAPE: PROCEDURE OPTIONS(MAIN);
    DECLARE (I, S) FIXED BINARY(31);
    DECLARE D FIXED DECIMAL(7,2);
    S = 0; D = 0;
    DO I = 1 TO 100;
       S = S + I;
       D = D + 0.25;
    END;
    PUT SKIP LIST('INSTALLED FROM TAPE', S, D);
 END TAPE;
/*
//CC       EXEC PLICC,MEM=TWICE
//PLI.SYSIN DD *
 TWICE: PROCEDURE(N) RETURNS(FIXED BINARY(31));
    DECLARE N FIXED BINARY(31);
    RETURN(N + N);
 END TWICE;
/*
//RUN2     EXEC PLICLG
//PLI.SYSIN DD *
 USES: PROCEDURE OPTIONS(MAIN);
    DECLARE TWICE ENTRY(FIXED BINARY(31)) RETURNS(FIXED BINARY(31))
       EXTERNAL;
    PUT SKIP LIST('LINKED WITH PLICC', TWICE(21));
 END USES;
/*
//LKED.OBJ   DD DSN=HERC01.PLI370.TAPE.OBJ,DISP=SHR
//LKED.SYSIN DD *
 INCLUDE OBJ(TWICE)
/*
//RUN3     EXEC PLICLG,PARM.PLI='--strict'
//PLI.SYSIN DD *
 LOOP: PROCEDURE OPTIONS(MAIN);
    DECLARE I FIXED BINARY(31) INITIAL(0);
    DO FOREVER;
       I = I + 1;
       IF I = 3 THEN LEAVE;
    END;
    PUT SKIP LIST('FOREVER LEFT AT', I);
 END LOOP;
/*
//RUN4     EXEC PLICLG
//PLI.SYSIN DD *
 LOOP: PROCEDURE OPTIONS(MAIN);
    DECLARE I FIXED BINARY(31) INITIAL(0);
    DO FOREVER;
       I = I + 1;
       IF I = 3 THEN LEAVE;
    END;
    PUT SKIP LIST('FOREVER LEFT AT', I);
 END LOOP;
/*
"""
    deck = os.path.join(out, 'tape.jcl')
    open(deck, 'w').write(jcl)
    console(f'devinit 0480 {AWS}')
    stop = threading.Event()
    w = threading.Thread(target=mount_watcher, args=(stop,), daemon=True)
    w.start()
    try:
        run370.run_deck(deck, os.path.join(out, 'tape.out'))
    finally:
        stop.set()
    text = open(os.path.join(out, 'tape.out'), 'rb').read().decode('latin-1')
    flat = re.sub(r'\s+', ' ', text)
    ok = True

    def want(what, cond):
        nonlocal ok
        print(('ok    ' if cond else 'FAIL  ') + what)
        ok = ok and bool(cond)
    for s in ('RESTORE', 'PROC', 'PROC2', 'OBJLIB'):
        m = re.search(rf'IEF142I {JOB} {s} - STEP WAS EXECUTED - COND CODE (\d+)', text)
        want(f'{s} RC 0000', m and m.group(1) == '0000')
    want(f'IEBCOPY loaded {len(re.findall(r"IEB154I", text))} members', len(re.findall(r'IEB154I', text)) > 100)
    want('PLICLG and PLICC read from the tape', 'PLICLG   PROC' in text and 'PLICC    PROC' in text)
    for inv, steps in (('RUN1', 'PLI ASM LKED GO'), ('CC', 'PLI ASM'), ('RUN2', 'PLI ASM LKED GO'), ('RUN4', 'PLI ASM LKED GO')):
        for s in steps.split():
            r = step(text, inv, s)
            want(f'{inv} {s} {r}', r == 'RC 0000')
    want('RUN1 printed', 'INSTALLED FROM TAPE 5050 25.00' in flat)
    want('RUN2 printed', 'LINKED WITH PLICC 42' in flat)
    want(f'RUN3 PLI {step(text, "RUN3", "PLI")} (refused under --strict)', step(text, 'RUN3', 'PLI') == 'RC 0008')
    want('RUN3 ASM did not run', step(text, 'RUN3', 'ASM') is None)
    want('RUN3 said why', 'DO FOREVER is not Subset G' in text)
    want('RUN4 printed', 'FOREVER LEFT AT 3' in flat)
    print('tape-test: ' + ('the package installed from PLI370.aws compiles, links and runs programs'
                           if ok else f'FAIL, see {out}/tape.out'))
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
