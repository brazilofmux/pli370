#!/usr/bin/env python3
"""mvscc.py -- the compiler on MVS: PLI370 compiles programs on TK5, and
what it writes is held to the host's.

    python3 -I tools/mvscc.py [--out DIR] [--seq] [--f] PROG.pli ...

out/mvs/PLI370.xmit (make mvs) is put aboard as tools/run370.py puts a
program (fort370's HEXIN, RECEIVE).  For each program a step runs it
with the source as SYSIN (cards, as a user on MVS gives it) and SYSPUNCH
to a data set of cards, which the next step prints between markers;
SYSTERM's messages come back the same way; a program with %INCLUDE has
the .inc files beside it as a PDS at SYSLIB.  DIR/NAME.asm (NAME the program's
path, tests_p1_sieve) is what PLI370 wrote, DIR/NAME.host what out/pli-guest -- the host compiler with the
guest's table sizes, F77_ROOM=1 -- writes for the same source, both
without trailing blanks, and the two must be the same: the proof that
the compiler on MVS is the compiler (fort370's bench/port-sweep.py is
the model).

The margins (PARM MARGINS, 1 to 72 by default): --seq gives every card,
the program's and its %INCLUDE members', a sequence number in 73-80;
--f makes the deck PL/I (F)'s, each line a column to the right with an
X in column 1 (a *PROCESS line as it is), and runs PLI370 with
PARM='MARGINS(2,72)'.  A program whose first line is /* PREFIX: c,... */
is compiled with PARM PREFIX(c,...) on MVS and --prefix=c,... on the
host.  Either way what PLI370 writes must be what the
host writes from the program as it is.
"""
import glob, importlib.util, os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
spec = importlib.util.spec_from_file_location('run370', os.path.join(ROOT, 'tools', 'run370.py'))
r3 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(r3)

JOBNAME = 'PLI370'
MARK = '====PLI370'

def prefix_of(p):
    """the conditions a test's first line enables: /* PREFIX: SUBRG,STRZ */"""
    with open(p) as f:
        m = re.search(r'PREFIX: ([A-Z,]+) ', f.readline())
    return [m.group(1)] if m else []

def main():
    args = sys.argv[1:]
    out = os.path.join(ROOT, 'out', 'mvscc')
    progs = []
    seq = fmt = False
    while args:
        a = args.pop(0)
        if a == '--out': out = args.pop(0)
        elif a == '--seq': seq = True
        elif a == '--f': fmt = True
        else: progs.append(a)
    def cards(path):
        """path's lines as the deck's cards: --f's column, --seq's numbers"""
        r = []
        for n, l in enumerate(open(path).read().splitlines(), 1):
            if fmt and not l.upper().startswith('*PROCESS'): l = 'X' + l
            if (seq or fmt) and len(l) > 72:
                sys.exit(f'mvscc.py: {path}: line {n} past column 72 as a card')
            if seq: l = l.ljust(72) + f'{n * 10:08d}'
            if len(l) > 80: sys.exit(f'mvscc.py: {path}: a line past column 80, which a card cannot hold')
            r.append(l)
        return r
    if not progs: sys.exit(__doc__)
    os.makedirs(out, exist_ok=True)
    xmit = os.path.join(ROOT, 'out', 'mvs', 'PLI370.xmit')
    if not os.path.exists(xmit): sys.exit('mvscc.py: no out/mvs/PLI370.xmit (make mvs)')
    import shutil
    shutil.copy(xmit, os.path.join(out, 'PLI370.xmit'))
    jcl = r3.JOBCARD + r3.install_jcl(0, 'PLI370', out)
    names = []
    for k, p in enumerate(progs):
        # the files and markers by the program's path: two programs of
        # one name (tests/p1/sieve.pli, bench/sieve.pli) stay apart
        name = re.sub(r'[^A-Za-z0-9]', '_', os.path.splitext(os.path.relpath(os.path.abspath(p), ROOT))[0])
        names.append((k, name, p))
        # SYSPUNCH's data set written empty first: a compile that fails
        # before it opens leaves no end-of-file mark, and the print step
        # would read the disk's old contents (as run370.py's SYSTERM)
        jcl += (f"//I{k}       EXEC PGM=IEBGENER,COND=EVEN\n"
                f"//SYSPRINT DD DUMMY\n"
                f"//SYSIN    DD DUMMY\n"
                f"//SYSUT1   DD DUMMY,DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                f"//SYSUT2   DD DSN=&&PCH{k},DISP=(NEW,PASS),UNIT=SYSDA,\n"
                f"//            SPACE=(CYL,(5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n")
        # %INCLUDE's texts: the .inc files beside the program, a PDS at
        # SYSLIB, a member each (DEFS.inc DEFS), as tools/clg370.py
        incs = sorted(glob.glob(os.path.join(os.path.dirname(p), '*.inc')))
        syslib = '%INCLUDE' in open(p).read().upper() and incs
        if syslib:
            jcl += (f"//N{k}       EXEC PGM=IEBUPDTE,PARM=NEW\n"
                    "//SYSPRINT DD DUMMY\n"
                    f"//SYSUT2   DD DSN=&&INC{k},DISP=(NEW,PASS),UNIT=SYSDA,\n"
                    "//            SPACE=(TRK,(5,5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
                    "//SYSIN    DD *\n")
            for f in incs:
                jcl += f"./ ADD NAME={os.path.basename(f).split('.')[0].upper()[:8]}\n"
                jcl += ''.join(l + '\n' for l in cards(f))
            jcl += "./ ENDUP\n/*\n"
        # PARM: the margins, and the conditions IBM's PREFIX option
        # enables (/* PREFIX: c,... */ on the program's first line)
        parm = (['MARGINS(2,72)'] if fmt else []) + [f'PREFIX({c})' for c in prefix_of(p)]
        # (on a card of its own: with both the EXEC card is past 71)
        jcl += (f"//C{k}       EXEC PGM=PLI370,REGION=8192K,COND=EVEN"
                + (",\n//             PARM='" + ' '.join(parm) + "'" if parm else "") + "\n"
                f"//STEPLIB  DD DSN=HERC01.PLI370.L0,DISP=SHR\n"
                f"//SYSPUNCH DD DSN=&&PCH{k},DISP=(OLD,PASS)\n"
                f"//SYSPRINT DD SYSOUT=Z\n"
                f"//SYSTERM  DD SYSOUT=Z\n"
                f"//SYSUDUMP DD {os.environ.get('DUMP', 'DUMMY')}\n"
                + (f"//SYSLIB   DD DSN=&&INC{k},DISP=(OLD,DELETE)\n" if syslib else "") +
                f"//SYSIN    DD *\n")
        for line in cards(p):
            jcl += line + '\n'
        jcl += "/*\n"
        jcl += r3.mark_jcl(f'B{k}', f'{MARK} BEGIN {name}====')
        jcl += (f"//P{k}       EXEC PGM=IEBGENER,COND=EVEN\n"
                f"//SYSPRINT DD DUMMY\n"
                f"//SYSIN    DD DUMMY\n"
                f"//SYSUT2   DD SYSOUT=Z\n"
                f"//SYSUT1   DD DSN=&&PCH{k},DISP=(OLD,DELETE)\n")
        jcl += r3.mark_jcl(f'E{k}', f'{MARK} END {name}====')
    deck = os.path.join(out, 'job.jcl')
    open(deck, 'w').write(jcl)
    joblist = os.path.join(out, 'job.out')
    r3.run_deck(deck, joblist)
    raw = open(joblist, 'rb').read().decode('latin-1')
    lines = [l.rstrip(' ') for l in re.sub(r'\r\n', '\n', raw).replace('\f', '\n').replace('\r', '\n').split('\n')]
    fails = 0
    for k, name, p in names:
        body = r3.between(lines, f'{MARK} BEGIN {name}====', f'{MARK} END {name}====') or []
        body = [l for l in body if l != '']
        open(os.path.join(out, name + '.asm'), 'w').write(''.join(l + '\n' for l in body))
        host = os.path.join(out, name + '.host')
        r = subprocess.run([os.path.join(ROOT, 'out', 'pli-guest')] + [f'--prefix={c}' for c in prefix_of(p)] +
                           [p, host + '.raw'], capture_output=True, text=True)
        hl = [l.rstrip(' ') for l in open(host + '.raw').read().split('\n')] if os.path.exists(host + '.raw') else []
        hl = [l for l in hl if l != '']
        open(host, 'w').write(''.join(l + '\n' for l in hl))
        cc = re.search(rf'IEF142I {JOBNAME}\s+C{k}\s+-\s+STEP WAS EXECUTED - COND CODE (\d+)', raw)
        ab = re.search(rf'IEF450I {JOBNAME} C{k} - ABEND (\S+)', raw)
        rc = 'cond ' + cc.group(1) if cc else ('ABEND ' + ab.group(1) if ab else '?')
        same = body == hl and body
        print(f'{name} {rc} {"same as the host" if same else "DIFFERS from the host"} ({len(body)} lines, host {len(hl)})')
        if not same: fails += 1
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
