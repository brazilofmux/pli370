#!/usr/bin/env python3
"""clg370.py -- programs compiled, assembled, linked and run on MVS
through jcl/PLICLG.jcl, with no host in the loop but to submit the job
(fort370's bench/clg-test.py is the model).

    python3 -I tools/clg370.py [--out DIR] [--no-install | --upd] PROG.pli[:INPUT] ...

1. install (unless --no-install), as docs/INSTALL-MVS.txt says:
   out/mvs/PLI370.xmit RECEIVEd into HERC01.PLI370.LOAD and
   out/mvs/PLIRT.xmit into the library HERC01.PLI370.PLIRT -- or, with
   --upd, PLIRT made by IEBUPDTE from out/mvs/PLIRT.upd -- all put
   aboard through fort370's HEXIN; `make mvs` makes them;
2. one job a batch: PLICLG as an instream procedure, an invocation a
   program -- its source //PLI.SYSIN DD *, the .inc files beside it a
   PDS at //PLI.SYSLIB if it has %INCLUDE, the sources its first line
   names (/* WITH: ... */, in lib/) compiled and assembled first and
   linked after it, its INPUT //GO.SYSIN, the DDs its PROG.dd gives
   (tools/run370.py's dd_specs)
   as scratch data sets, and GO's SYSPRINT and SYSTERM to data sets
   that marker steps print, as tools/run370.py prints them;
3. DIR/NAME.out, .gout, .SYSTERM and .rc as tools/run370.py writes them,
   so that tests/run370.sh (CLG=1) holds them to the same answers.  The
   .rc is GO's, or which step stopped short.
"""
import glob, importlib.util, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location('run370', os.path.join(ROOT, 'tools', 'run370.py'))
r3 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r3)

JOBNAME = 'PLI370'
MARK = '====PLI370'


def install(out, upd=False):
    """PLI370 and PLIRT onto the guest, as docs/INSTALL-MVS.txt says:
    both RECEIVEd from their XMITs; with upd, PLIRT made by IEBUPDTE
    from PLIRT.upd instead"""
    comp = os.path.join(ROOT, 'out', 'mvs', 'PLI370.xmit')
    rt = os.path.join(ROOT, 'out', 'mvs', 'PLIRT.upd' if upd else 'PLIRT.xmit')
    for f in (comp, rt):
        if not os.path.exists(f): sys.exit(f'clg370.py: no {f} (make mvs)')
    jcl = r3.JOBCARD
    jcl += ("//DEL      EXEC PGM=IEFBR14\n"
            "//DD1      DD DSN=HERC01.PLI370.CLGX,DISP=(MOD,DELETE),\n"
            "//            SPACE=(TRK,(1)),UNIT=SYSDA\n"
            "//DD2      DD DSN=HERC01.PLI370.LOAD,DISP=(MOD,DELETE),\n"
            "//            SPACE=(TRK,(1)),UNIT=SYSDA\n"
            "//DD3      DD DSN=HERC01.PLI370.PLIRT,DISP=(MOD,DELETE),\n"
            "//            SPACE=(TRK,(1)),UNIT=SYSDA\n"
            "//DD4      DD DSN=HERC01.PLI370.PLIUPD,DISP=(MOD,DELETE),\n"
            "//            SPACE=(TRK,(1)),UNIT=SYSDA\n")
    for k, (dsn, f) in enumerate((('HERC01.PLI370.CLGX', comp), ('HERC01.PLI370.PLIUPD', rt))):
        jcl += (f"//HEX{k}     EXEC PGM=HEXIN,REGION=1024K\n"
                "//STEPLIB  DD DSN=HERC01.FORT370.UTIL,DISP=SHR\n"
                "//SYSPRINT DD SYSOUT=Z\n"
                "//SYSTERM  DD SYSOUT=Z\n"
                f"//SYSUT2   DD DSN={dsn},DISP=(NEW,CATLG),UNIT=SYSDA,\n"
                "//            SPACE=(CYL,(5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                "//SYSIN    DD *\n" + r3.hex_cards(open(f, 'rb').read()) + "/*\n")
    jcl += ("//RCV      EXEC PGM=IKJEFT01,DYNAMNBR=60,COND=(0,NE)\n"
            "//SYSTSPRT DD SYSOUT=Z\n"
            "//SYSPRINT DD SYSOUT=Z\n"
            "//SYSTSIN  DD *\n"
            "RECEIVE INDATASET('HERC01.PLI370.CLGX') -\n"
            "  DATASET('HERC01.PLI370.LOAD') DIR(5) NOPROMPT\n"
            + ("" if upd else "RECEIVE INDATASET('HERC01.PLI370.PLIUPD') -\n"
                              "  DATASET('HERC01.PLI370.PLIRT') NOPROMPT\n") +
            "/*\n")
    if upd:
        jcl += ("//LIB      EXEC PGM=IEBUPDTE,PARM=NEW,COND=(0,NE)\n"
                "//SYSPRINT DD SYSOUT=Z\n"
                "//SYSUT2   DD DSN=HERC01.PLI370.PLIRT,DISP=(NEW,CATLG),UNIT=SYSDA,\n"
                "//            SPACE=(CYL,(2,1,60)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                "//SYSIN    DD DSN=HERC01.PLI370.PLIUPD,DISP=SHR\n")
    deck = os.path.join(out, 'install.jcl')
    open(deck, 'w').write(jcl)
    lst = os.path.join(out, 'install.out')
    r3.run_deck(deck, lst)
    t = open(lst, 'rb').read().decode('latin-1')
    ok = (re.search(r'IEF142I PLI370 RCV - STEP WAS EXECUTED - COND CODE 0000', t) and
          (not upd or re.search(r'IEF142I PLI370 LIB - STEP WAS EXECUTED - COND CODE 0000', t)))
    if not ok: sys.exit('clg370.py: the install failed; see ' + lst)
    print('installed: HERC01.PLI370.LOAD(PLI370), HERC01.PLI370.PLIRT, by ' + ('IEBUPDTE' if upd else 'RECEIVE'))


def init_jcl(step, dsn, dcb):
    """an IEBGENER step that writes dsn empty, with its end-of-file mark"""
    return (f"//{step:<8} EXEC PGM=IEBGENER,COND=EVEN\n"
            "//SYSPRINT DD DUMMY\n"
            "//SYSIN    DD DUMMY\n"
            f"//SYSUT1   DD DUMMY,DCB=({dcb})\n"
            f"//SYSUT2   DD DSN={dsn},DISP=(NEW,PASS),UNIT=SYSDA,\n"
            f"//            SPACE=(CYL,(1,1)),DCB=({dcb})\n")


def print_jcl(step, dsn):
    return (f"//{step:<8} EXEC PGM=IEBGENER,COND=EVEN\n"
            "//SYSPRINT DD DUMMY\n"
            "//SYSIN    DD DUMMY\n"
            "//SYSUT2   DD SYSOUT=Z\n"
            f"//SYSUT1   DD DSN={dsn},DISP=(OLD,DELETE)\n")


def main():
    args = sys.argv[1:]
    out = os.path.join(ROOT, 'out', 'clg370')
    inst = True
    upd = False
    progs = []
    while args:
        a = args.pop(0)
        if a == '--out': out = args.pop(0)
        elif a == '--no-install': inst = False
        elif a == '--upd': upd = True
        else: progs.append(a)
    if not progs: sys.exit(__doc__)
    os.makedirs(out, exist_ok=True)
    if inst: install(out, upd)
    proc = open(os.path.join(ROOT, 'jcl', 'PLICLG.jcl')).read()
    i = proc.index('//PLICLG   PROC')
    proc = proc[i:proc.index('//         PEND')] + '//         PEND\n'
    jcl = r3.JOBCARD.replace('REGION=8192K', 'REGION=8192K') + proc
    runs = []
    vba = 'RECFM=VBA,LRECL=125,BLKSIZE=129'
    vb = 'RECFM=VB,LRECL=255,BLKSIZE=3120'
    for k, p in enumerate(progs):
        src, _, inp = p.partition(':')
        name = re.sub(r'[^A-Z0-9]', '', os.path.splitext(os.path.basename(src))[0].upper())[:8] or 'P'
        if name[0].isdigit(): name = 'P' + name[:7]
        for f in ('.out', '.gout', '.rc', '.SYSTERM'):
            if os.path.exists(os.path.join(out, name + f)): os.remove(os.path.join(out, name + f))
        lines = open(src).read().splitlines()
        if any(len(l) > 80 for l in lines): sys.exit(f'clg370.py: {src}: a line past column 80')
        dds = r3.dd_jcl(src, r3.dd_specs(src), k, 'GO.')
        runs.append((k, name, src))
        # %INCLUDE's texts: the .inc files beside the program, a PDS at
        # //PLI.SYSLIB, each a member named for its file (DEFS.inc DEFS)
        incs = sorted(glob.glob(os.path.join(os.path.dirname(src), '*.inc')))
        uses_inc = '%INCLUDE' in open(src).read().upper()
        if uses_inc and incs:
            jcl += (f"//IN{k:<6} EXEC PGM=IEBUPDTE,PARM=NEW\n"
                    "//SYSPRINT DD DUMMY\n"
                    f"//SYSUT2   DD DSN=&&INC{k},DISP=(NEW,PASS),UNIT=SYSDA,\n"
                    "//            SPACE=(TRK,(5,5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                    "//SYSIN    DD *\n")
            for f in incs:
                jcl += f"./ ADD NAME={os.path.basename(f).split('.')[0].upper()[:8]}\n"
                jcl += ''.join(l[:80] + '\n' for l in open(f).read().splitlines())
            jcl += "./ ENDUP\n/*\n"
        # the sources it is linked with (/* WITH: a.pli b.pli */, from its
        # directory's lib/), compiled and assembled here first, their
        # objects after its own at //LKED.SYSLIN
        m = re.search(r'WITH: (.*) \*/', open(src).readline())
        withs = [os.path.join(os.path.dirname(src), 'lib', w) for w in m.group(1).split()] if m else []
        for j, w in enumerate(withs):
            if w.endswith('.asm'):
                # an assembler routine (ENTRY OPTIONS(ASM)): IFOX00 alone
                jcl += (f"//WA{k}X{j:<4} EXEC PGM=IFOX00,PARM='OBJ,NODECK',REGION=2048K,COND=EVEN\n"
                        "//SYSLIB   DD DSN=SYS1.MACLIB,DISP=SHR\n"
                        f"//SYSGO    DD DSN=&&WO{k},DISP=(MOD,PASS),UNIT=SYSDA,\n"
                        "//            SPACE=(CYL,(1,1)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                        "//SYSUT1   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                        "//SYSUT2   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                        "//SYSUT3   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                        "//SYSPRINT DD DUMMY\n"
                        "//SYSIN    DD *\n" + ''.join(l + '\n' for l in open(w).read().splitlines()) + "/*\n")
                continue
            jcl += init_jcl(f'WI{k}X{j}', f'&&WP{k}X{j}', 'RECFM=FB,LRECL=80,BLKSIZE=3120')
            jcl += (f"//WC{k}X{j:<4} EXEC PGM=PLI370,REGION=8192K,COND=EVEN\n"
                    "//STEPLIB  DD DSN=HERC01.PLI370.LOAD,DISP=SHR\n"
                    "//SYSPRINT DD SYSOUT=Z\n"
                    "//SYSTERM  DD SYSOUT=Z\n"
                    f"//SYSPUNCH DD DSN=&&WP{k}X{j},DISP=(OLD,PASS)\n"
                    "//SYSIN    DD *\n" + ''.join(l + '\n' for l in open(w).read().splitlines()) + "/*\n")
            jcl += (f"//WA{k}X{j:<4} EXEC PGM=IFOX00,PARM='OBJ,NODECK',REGION=2048K,COND=EVEN\n"
                    "//SYSLIB   DD DSN=SYS1.MACLIB,DISP=SHR\n"
                    f"//SYSGO    DD DSN=&&WO{k},DISP=(MOD,PASS),UNIT=SYSDA,\n"
                    "//            SPACE=(CYL,(1,1)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                    "//SYSUT1   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                    "//SYSUT2   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                    "//SYSUT3   DD UNIT=SYSDA,SPACE=(CYL,(5,5))\n"
                    "//SYSPRINT DD DUMMY\n"
                    f"//SYSIN    DD DSN=&&WP{k}X{j},DISP=(OLD,DELETE)\n")
        jcl += init_jcl(f'IO{k}', f'&&OUT{k}', vba)
        jcl += init_jcl(f'IT{k}', f'&&TRM{k}', vb)
        # card images (/* MARGINS: 2,72 */ on the first line): PARM's
        # MARGINS(2,72), as PL/I (F) reads them
        mg = re.search(r'MARGINS: (\d+,\d+) ', lines[0] if lines else '')
        # and the conditions IBM's PREFIX option enables (/* PREFIX:
        # SUBRG */): PLI370's PARM PREFIX(SUBRG)
        px = re.search(r'PREFIX: ([A-Z,]+) ', lines[0] if lines else '')
        # and PL/I (F)'s options (/* PARM: ATR,XREF */, as tests/listing.sh
        # reads them): PLI370's PARM, the listing on SYSPRINT
        po = re.search(r'PARM: ([A-Z0-9=(),]+) ', lines[0] if lines else '')
        pp = ([f'MARGINS({mg.group(1)})'] if mg else []) + ([f'PREFIX({px.group(1)})'] if px else []) + \
             ([po.group(1)] if po else [])
        parm = ",PARM.PLI='" + ' '.join(pp) + "'" if pp else ''
        # and the program's own PARM (PROG.args, run370.py's go_parm)
        gp = r3.go_parm(src)
        if gp: parm += f",\n//             PARM.GO={gp}"
        jcl += f"//P{k:<7} EXEC PLICLG{parm}\n//PLI.SYSIN DD *\n"
        jcl += ''.join(l + '\n' for l in lines) + "/*\n"
        if uses_inc and incs:
            jcl += f"//PLI.SYSLIB DD DSN=&&INC{k},DISP=(OLD,PASS)\n"
        if withs:
            jcl += (f"//LKED.SYSLIN DD DSN=*.P{k}.ASM.SYSGO,DISP=(OLD,DELETE)\n"
                    f"//         DD DSN=&&WO{k},DISP=(OLD,DELETE)\n")
        # GO's overrides in the procedure's order, then its additions
        jcl += f"//GO.SYSPRINT DD DSN=&&OUT{k},DISP=(OLD,PASS)\n"
        jcl += f"//GO.SYSTERM DD DSN=&&TRM{k},DISP=(OLD,PASS)\n"
        if inp:
            jcl += "//GO.SYSIN DD *\n" + ''.join(l[:80] + '\n' for l in open(inp).read().splitlines()) + "/*\n"
        jcl += dds
        jcl += r3.mark_jcl(f'B{k}', f'{MARK} BEGIN {name}====')
        jcl += print_jcl(f'PO{k}', f'&&OUT{k}')
        jcl += r3.mark_jcl(f'E{k}', f'{MARK} END {name}====')
        jcl += r3.mark_jcl(f'TB{k}', f'{MARK} BEGIN {name}.SYSTERM====')
        jcl += print_jcl(f'PT{k}', f'&&TRM{k}')
        jcl += r3.mark_jcl(f'TE{k}', f'{MARK} END {name}.SYSTERM====')
    deck = os.path.join(out, 'job.jcl')
    open(deck, 'w').write(jcl)
    joblist = os.path.join(out, 'job.out')
    r3.run_deck(deck, joblist)
    raw = open(joblist, 'rb').read().decode('latin-1')
    text = re.sub(r'\r\n', '\n', raw).replace('\f', '\n').replace('\r', '\n')
    lines = [l.rstrip(' ') for l in text.split('\n')]
    gtext = re.sub(r'\r\n', '\n', raw).replace('\r\f', '\f').replace('\f', '\n').replace('\r', '\n')
    glines = [l.rstrip(' ') for l in gtext.split('\n')]
    fails = 0
    for k, name, src in runs:
        for ls, ext in ((lines, '.out'), (glines, '.gout')):
            body = r3.between(ls, f'{MARK} BEGIN {name}====', f'{MARK} END {name}====')
            open(os.path.join(out, name + ext), 'w').write(''.join(l + '\n' for l in body or []))
        term = r3.between(lines, f'{MARK} BEGIN {name}.SYSTERM====', f'{MARK} END {name}.SYSTERM====')
        open(os.path.join(out, name + '.SYSTERM'), 'w').write(''.join(l + '\n' for l in (term or []) if l))
        rc = '?'
        for step in ('PLI', 'ASM', 'LKED', 'GO'):
            # a procedure's step: the procedure step's name, then the
            # invocation's (IEF142I PLI370 GO P0 - ...)
            cc = re.search(rf'IEF142I {JOBNAME} {step} P{k} - STEP WAS EXECUTED - COND CODE (\d+)', raw)
            ab = re.search(rf'IEF450I {JOBNAME} {step} P{k} - ABEND (S\S+)(?: (U\d+))?', raw)
            if ab:
                rc = 'ABEND ' + (ab.group(2) if ab.group(2) and ab.group(1) == 'S000' else ab.group(1))
                if step != 'GO': rc = f'{step} {rc}'
                break
            if not cc:
                rc = f'{step} did not run'
                break
            if step == 'GO': rc = 'cond ' + cc.group(1)
            elif int(cc.group(1)) > 4:
                # past what PLICLG's COND= lets on (4, a warning, from
                # PLI, ASM or LKED): the steps after it are
                # flushed, so this is why
                rc = f'{step} cond {cc.group(1)}'
                break
        open(os.path.join(out, name + '.rc'), 'w').write(rc + '\n')
        print(name, rc)
        if rc not in ('cond 0000', 'cond 0001'): fails += 1
    return 1 if fails else 0


if __name__ == '__main__':
    sys.exit(main())
