#!/usr/bin/env python3
"""run370.py -- compile PL/I programs on the host and run them on MVS.

    python3 -I tools/run370.py [--out DIR] PROG.pli[:INPUT] ...

A PROG.dd beside a program gives its GO step DDs (dd_specs): a TITLE is
a DD name on MVS.  A line of names gives each a scratch data set, VB
255; a line `NAME RECFM=FB,LRECL=80,BLKSIZE=800` a scratch data set with
that DCB; a line `NAME <FILE` the cards of FILE, beside the program, as
//NAME DD *; a line `NAME DSN=DSNAME` a cataloged data set, DISP=OLD
(the VSAM clusters of tests/s370/vsam*.pli, docs/PLAN.md S4).
`run370.py --dd-cards PROG.pli` prints them as DD cards (PLFDD for
tools/plfrun, so PL/I (F) runs with the same).  A PROG.args, one
argument to a line as pli's tests give a main procedure's (IBM's PARM),
is the GO step's PARM, the arguments joined by blanks (go_parm), which
libc370 splits into argv again.

Each program is compiled by out/pli (the S/370 build), assembled by
as370 and linked by cc370 with the run time (out/rt, `make runtime`)
into a load module and its XMIT.  One job carries them all: for each,
HEXIN (fort370's, installed in HERC01.FORT370.UTIL) writes the XMIT back
as a data set, RECEIVE makes it a load library, and the GO step runs it
with SYSIN from INPUT (or DUMMY).

SYSPRINT goes to the printer as PL/I (F)'s does (RECFM=VBA, LRECL=125),
between marker steps, and is taken from the printer file the way
tools/plfrun takes PL/I (F)'s -- carriage returns and form feeds made
line ends, trailing blanks dropped -- so DIR/NAME.out compares byte for
byte with tests/*/NAME.plif.  DIR/NAME.rc has the GO step's completion
("cond N", "ABEND Sxxx", or why the program did not get that far),
DIR/NAME.SYSTERM what it wrote there, and DIR/job.out the whole job.

The runner is tk5-run (RUNNER, else ~/mvsops/bin/tk5-run): it submits a
deck and returns its MSGCLASS=Z output.  The job and step machinery is
pasc370's bench/run370.py (PROVENANCE.md).
"""
import os, re, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RUNNER = os.environ.get('RUNNER') or (
    'tk5-run' if subprocess.run(['sh', '-c', 'command -v tk5-run'], capture_output=True).returncode == 0
    else os.path.expanduser('~/mvsops/bin/tk5-run'))
PLI = os.environ.get('PLI370', os.path.join(ROOT, 'out', 'pli'))
RT = ['plirt.o', 'f77dtoa.o', 'f77math.o', 'f77xsum.o', 'plishim.o', 'plispie.o', 'plisqrt.o', 'plisam.o', 'plibdam.o', 'plivsam.o', 'plistr.o', 'pliwait.o']
JOBNAME = 'PLI370'
JOBCARD = (f"//{JOBNAME:<8} JOB (TEST),'PLI370',CLASS=A,MSGCLASS=Z,REGION=8192K,\n"
           "//         USER=HERC01,PASSWORD=@HERC01PW@\n")
MARK = '====PLI370'

def sh(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, text=True, **kw)

def build(src, name, work):
    """src -> work/NAME.xmit; None, or what went wrong.  A .c source
    is a C program linked with the run time (a test of the run time
    itself), and a .xmit a module linked elsewhere, as pasc370's
    run370.py takes them."""
    if src.endswith('.xmit'):
        # a module linked elsewhere: its member is its file's name
        import shutil
        dst = os.path.join(work, name + '.xmit')
        if os.path.abspath(src) != os.path.abspath(dst): shutil.copy(src, dst)
        return None
    if src.endswith('.c'):
        rt = [os.path.join(ROOT, 'out', 'rt', f) for f in RT]
        xmit = os.path.join(work, name + '.xmit')
        if os.path.exists(xmit): os.remove(xmit)
        r = sh(['cc370', '-O1', '-o', name, os.path.abspath(src)] + rt +
               ['-Wl,--sparse-text', '-flinker-output=xmit'], cwd=work)
        if r.returncode != 0 or not os.path.exists(xmit):
            return 'cc370: ' + r.stdout[-2000:] + r.stderr[-2000:]
        return None
    # the sources a test is linked with, from its first line, in its
    # directory's lib/: /* WITH: a.pli b.pli */ (as pli's run-tests.sh);
    # here a .asm too, an assembler routine
    srcs = [src]
    first = open(src).readline()
    m = re.search(r'WITH: (.*) \*/', first)
    if m:
        srcs += [os.path.join(os.path.dirname(src), 'lib', w) for w in m.group(1).split()]
    objs = []
    for k, f in enumerate(srcs):
        stem = name if k == 0 else f'{name}.{k}'
        if f.endswith('.asm'):
            # an assembler routine a test calls (ENTRY OPTIONS(ASM)):
            # assembled as it is
            r = sh(['as370', '-o', os.path.join(work, stem + '.o'), f])
            if r.returncode > 4:
                return 'assemble: ' + os.path.basename(f) + ': ' + r.stdout[-2000:] + r.stderr[-2000:]
            objs.append(stem + '.o')
            continue
        asm = os.path.join(work, stem + '.asm')
        if os.path.exists(asm): os.remove(asm)
        # a test of card images says so on its first line, as pli's
        # run-tests.sh reads it: /* MARGINS: 2,72 */; and the conditions
        # IBM's PREFIX option enables: /* PREFIX: SUBRG */
        l1 = open(f).readline()
        m = re.search(r'MARGINS: (\d+,\d+) ', l1)
        x = re.search(r'PREFIX: ([A-Z,]+) ', l1)
        r = sh([PLI] + (['--margins=' + m.group(1)] if m else []) +
               (['--prefix=' + x.group(1)] if x else []) + [f, asm])
        if r.returncode != 0 or not os.path.exists(asm):
            return 'compile: ' + os.path.basename(f) + ': ' + r.stdout + r.stderr
        r = sh(['as370', '-o', os.path.join(work, stem + '.o'), asm])
        # 4 is warnings only: a double in a C call's parameter list
        # where cc370 itself puts it, at a word boundary (IFO220)
        if r.returncode > 4:
            return 'assemble: ' + os.path.basename(f) + ': ' + r.stdout[-2000:] + r.stderr[-2000:]
        objs.append(stem + '.o')
    rt = [os.path.join(ROOT, 'out', 'rt', f) for f in RT]
    xmit = os.path.join(work, name + '.xmit')
    if os.path.exists(xmit): os.remove(xmit)
    r = sh(['cc370', '-o', name] + objs + rt +
           ['-Wl,--sparse-text', '-flinker-output=xmit'], cwd=work)
    if r.returncode != 0 or not os.path.exists(xmit):
        return 'link: ' + r.stdout[-2000:] + r.stderr[-2000:]
    return None

PRT = os.path.expanduser(os.environ.get('TK5_PRT', '~/tk5/prt/prt00f.txt'))

def run_deck(deck, out):
    """Submit through the runner; then, since JES2 may still be printing
    the steps' output when the runner returns, wait for the printer file
    to be still and take everything from the job's first line through
    its last END JOB trailer, unaltered (pasc370's run_deck)."""
    r = sh([RUNNER, deck, out])
    if r.returncode != 0:
        sys.exit(f'{RUNNER} failed: {r.stderr[-400:]}')
    text = open(out, 'rb').read()
    m = re.search(rb'JOB +(\d+)', text)
    if not m or not os.path.exists(PRT):
        sys.exit('run370.py: no job number in the output, or no printer file')
    job = m.group(1)
    head = text[:200].split(b'\n')[0]
    trailer = re.compile(rb'\*\*\*\*Z\s+END\s+JOB\s+' + job + rb'\s')
    deadline = time.time() + 300
    last = -1
    still = 0
    while time.time() < deadline:
        size = os.path.getsize(PRT)
        if size == last: still += 1
        else: still = 0; last = size
        if still >= 3:
            # this job's own END JOB trailer first, then the last job
            # head before it: the head is JES2's banner, the same for
            # every job, and another job (TK5 is shared) may have printed
            # after this one
            prt = open(PRT, 'rb').read()
            ends = [mm.end() for mm in trailer.finditer(prt)]
            if ends:
                e = ends[-1]
                start = prt.rfind(head, 0, e)
                if start >= 0:
                    nl = prt.find(b'\n', e)
                    open(out, 'wb').write(prt[start:nl + 1 if nl >= 0 else len(prt)])
                    return
        time.sleep(2)
    sys.exit('run370.py: the job\'s output did not finish printing')

def hex_cards(data):
    h = data.hex().upper()
    return '\n'.join(h[i:i+64] for i in range(0, len(h), 64)) + '\n'

def go_parm(src):
    """PROG.args as a PARM's text, quoted for JCL, or None: the
    arguments joined by single blanks, an empty one lost (MVS's PARM
    cannot hold one), at most 100 characters."""
    f = os.path.splitext(src)[0] + '.args'
    if not os.path.exists(f): return None
    words = [w for w in open(f).read().splitlines() if w]
    text = ' '.join(words)[:100]
    return "'" + text.replace("'", "''") + "'"


def dd_specs(src):
    """PROG.dd's DDs: (NAME, None) a scratch VB 255 data set, (NAME,
    'RECFM=...') one with that DCB, (NAME, 'DSORG=IS,...') an indexed
    one (ISAM), (NAME, '<FILE') FILE's cards, (NAME, 'DSN=X') data set
    X, cataloged"""
    ddf = os.path.splitext(src)[0] + '.dd'
    specs = []
    if not os.path.exists(ddf): return specs
    for line in open(ddf).read().splitlines():
        t = line.split()
        if not t or t[0].startswith('#'): continue
        if len(t) == 2 and (t[1].startswith(('RECFM=', 'DSORG=', 'DSN=')) or t[1].startswith('<')):
            specs.append((t[0].upper(), t[1]))
        else:
            specs += [(w.upper(), None) for w in t]
    return specs


def dd_jcl(src, specs, k, step=''):
    """the DD cards of dd_specs, STEP. before each name (GO. in a
    procedure); data set names &&T<k>X<i>"""
    jcl = ''
    for i, (dn, arg) in enumerate(specs):
        name = step + dn
        if arg and arg.startswith('<'):
            cards = open(os.path.join(os.path.dirname(src), arg[1:])).read().splitlines()
            jcl += f"//{name:<8} DD *\n" + ''.join(l[:80] + '\n' for l in cards) + "/*\n"
        elif arg and arg.startswith('DSN='):
            jcl += f"//{name:<8} DD {arg},DISP=OLD\n"
        elif arg and arg.startswith('DSORG=IS'):
            # ISAM: a cylinder, no secondary; its DCB on as many cards
            # as it takes
            jcl += (f"//{name:<8} DD DSN=&&T{k}X{i}(PRIME),DISP=(NEW,DELETE),\n"
                    f"//            UNIT=SYSDA,SPACE=(CYL,1),\n")
            card = "//            DCB=("
            for j, p in enumerate(arg.split(',')):
                p += ')' if j == len(arg.split(',')) - 1 else ','
                if len(card) + len(p) > 71:
                    jcl += card + '\n'
                    card = "//            "
                card += p
            jcl += card + '\n'
        else:
            jcl += (f"//{name:<8} DD DSN=&&T{k}X{i},DISP=(NEW,DELETE),UNIT=SYSDA,\n"
                    f"//            SPACE=(CYL,(1,1)),\n"
                    f"//            DCB=({arg or 'RECFM=VB,LRECL=255,BLKSIZE=3120'})\n")
    return jcl


def install_jcl(k, name, out):
    """steps that put work/NAME.xmit on the guest as load library
    HERC01.PLI370.L<k>"""
    jcl = (f"//DEL{k}     EXEC PGM=IEFBR14\n"
           f"//DD1      DD DSN=HERC01.PLI370.X{k},DISP=(MOD,DELETE),\n"
           f"//            SPACE=(TRK,(1)),UNIT=SYSDA\n"
           f"//DD2      DD DSN=HERC01.PLI370.L{k},DISP=(MOD,DELETE),\n"
           f"//            SPACE=(TRK,(1)),UNIT=SYSDA\n"
           f"//HEX{k}     EXEC PGM=HEXIN,REGION=1024K\n"
           f"//STEPLIB  DD DSN=HERC01.FORT370.UTIL,DISP=SHR\n"
           f"//SYSPRINT DD SYSOUT=Z\n"
           f"//SYSTERM  DD SYSOUT=Z\n"
           f"//SYSUT2   DD DSN=HERC01.PLI370.X{k},DISP=(NEW,CATLG),UNIT=SYSDA,\n"
           f"//            SPACE=(CYL,(5,5)),DCB=(RECFM=FB,LRECL=80,BLKSIZE=3120)\n"
           f"//SYSIN    DD *\n")
    jcl += hex_cards(open(os.path.join(out, name + '.xmit'), 'rb').read())
    jcl += (f"/*\n"
            f"//RCV{k}     EXEC PGM=IKJEFT01,DYNAMNBR=60,COND=(0,NE,HEX{k})\n"
            f"//SYSTSPRT DD SYSOUT=Z\n"
            f"//SYSPRINT DD SYSOUT=Z\n"
            f"//SYSTSIN  DD *\n"
            f"RECEIVE INDATASET('HERC01.PLI370.X{k}') -\n"
            f"  DATASET('HERC01.PLI370.L{k}') DIR(5) NOPROMPT\n"
            f"/*\n")
    return jcl

def mark_jcl(step, text):
    return (f"//{step:<8} EXEC PGM=IEBGENER,COND=EVEN\n"
            f"//SYSPRINT DD DUMMY\n"
            f"//SYSIN    DD DUMMY\n"
            f"//SYSUT2   DD SYSOUT=Z\n"
            f"//SYSUT1   DD *\n"
            f"{text}\n"
            f"/*\n")

def between(lines, begin, end):
    """the lines after the one that is begin, up to the one that is end"""
    out, on = [], False
    for l in lines:
        if l == begin: on = True; continue
        if l == end and on: return out
        if on: out.append(l)
    return out if on else None

def main():
    args = sys.argv[1:]
    out = os.path.join(ROOT, 'out', 'run370')
    progs = []
    while args:
        a = args.pop(0)
        if a == '--out': out = args.pop(0)
        elif a == '--dd-cards':
            src = args.pop(0)
            sys.stdout.write(dd_jcl(src, dd_specs(src), 0))
            return 0
        else: progs.append(a)
    if not progs: sys.exit(__doc__)
    os.makedirs(out, exist_ok=True)
    jobs = []
    parms = {}
    for k, p in enumerate(progs):
        src, _, inp = p.partition(':')
        name = re.sub(r'[^A-Z0-9]', '', os.path.splitext(os.path.basename(src))[0].upper())[:8] or 'P'
        if name[0].isdigit(): name = 'P' + name[:7]
        for f in ('.out', '.rc', '.SYSTERM'):
            if os.path.exists(os.path.join(out, name + f)): os.remove(os.path.join(out, name + f))
        err = build(src, name, out)
        if err:
            open(os.path.join(out, name + '.rc'), 'w').write(err + '\n')
            print(name, err.split('\n')[0])
            continue
        # NAME.dd beside a test: its DDs (a TITLE is a DD name on MVS:
        # runtime/port.py)
        jobs.append((k, name, inp, dd_jcl(src, dd_specs(src), k)))
        parms[k] = go_parm(src)
    if not jobs: return 1
    jcl = JOBCARD
    for k, name, inp, dds in jobs:
        jcl += install_jcl(k, name, out)
    for k, name, inp, dds in jobs:
        # SYSTERM's data set written empty first: a program that never
        # opens it leaves no end-of-file mark, and the step that prints
        # it then reads what was on the disk before
        jcl += (f"//TI{k}      EXEC PGM=IEBGENER,COND=EVEN\n"
                f"//SYSPRINT DD DUMMY\n"
                f"//SYSIN    DD DUMMY\n"
                f"//SYSUT1   DD DUMMY,DCB=(RECFM=VB,LRECL=255,BLKSIZE=3120)\n"
                f"//SYSUT2   DD DSN=&&TRM{k},DISP=(NEW,PASS),UNIT=SYSDA,\n"
                f"//            SPACE=(TRK,(5,5)),\n"
                f"//            DCB=(RECFM=VB,LRECL=255,BLKSIZE=3120)\n")
        jcl += mark_jcl(f'B{k}', f'{MARK} BEGIN {name}====')
        gp = parms.get(k)
        jcl += (f"//GO{k}      EXEC PGM={name},REGION=8192K,COND=EVEN,TIME={os.environ.get('GOTIME', '(0,30)')}"
                + (f",\n//             PARM={gp}\n" if gp else "\n") +
                f"//STEPLIB  DD DSN=HERC01.PLI370.L{k},DISP=SHR\n"
                f"//SYSPRINT DD SYSOUT=Z,DCB=(RECFM=VBA,LRECL=125,BLKSIZE=129)\n"
                f"//SYSTERM  DD DSN=&&TRM{k},DISP=(OLD,PASS)\n"
                f"//SYSUDUMP DD {os.environ.get('DUMP', 'DUMMY')}\n")
        jcl += dds
        if inp:
            jcl += "//SYSIN    DD *\n"
            # a card a line, and none for the newline that ends the file
            for line in open(inp).read().splitlines():
                jcl += line[:80] + '\n'
            jcl += "/*\n"
        else:
            jcl += "//SYSIN    DD DUMMY\n"
        jcl += mark_jcl(f'E{k}', f'{MARK} END {name}====')
        jcl += mark_jcl(f'TB{k}', f'{MARK} BEGIN {name}.SYSTERM====')
        jcl += (f"//TP{k}      EXEC PGM=IEBGENER,COND=EVEN\n"
                f"//SYSPRINT DD DUMMY\n"
                f"//SYSIN    DD DUMMY\n"
                f"//SYSUT2   DD SYSOUT=Z\n"
                f"//SYSUT1   DD DSN=&&TRM{k},DISP=(OLD,DELETE)\n")
        jcl += mark_jcl(f'TE{k}', f'{MARK} END {name}.SYSTERM====')
    deck = os.path.join(out, 'job.jcl')
    open(deck, 'w').write(jcl)
    joblist = os.path.join(out, 'job.out')
    run_deck(deck, joblist)
    raw = open(joblist, 'rb').read().decode('latin-1')
    # as tools/plfrun: a CR ending a line goes, then form feeds and
    # carriage returns are line ends; trailing blanks go
    text = re.sub(r'\r\n', '\n', raw).replace('\f', '\n').replace('\r', '\n')
    lines = [l.rstrip(' ') for l in text.split('\n')]
    # and with a skip to a new page one line end whether JES2 wrote it
    # with the line before it or after a carriage return (\r\f): the
    # form tests/run370.sh holds to G's answer (tools/grender.py)
    gtext = re.sub(r'\r\n', '\n', raw).replace('\r\f', '\f').replace('\f', '\n').replace('\r', '\n')
    glines = [l.rstrip(' ') for l in gtext.split('\n')]
    fails = 0
    for k, name, inp, dds in jobs:
        body = between(lines, f'{MARK} BEGIN {name}====', f'{MARK} END {name}====')
        open(os.path.join(out, name + '.out'), 'w').write(''.join(l + '\n' for l in body or []))
        gbody = between(glines, f'{MARK} BEGIN {name}====', f'{MARK} END {name}====')
        open(os.path.join(out, name + '.gout'), 'w').write(''.join(l + '\n' for l in gbody or []))
        term = between(lines, f'{MARK} BEGIN {name}.SYSTERM====', f'{MARK} END {name}.SYSTERM====')
        term = [l for l in (term or []) if l]
        open(os.path.join(out, name + '.SYSTERM'), 'w').write(''.join(l + '\n' for l in term))
        cc = re.search(rf'IEF142I {JOBNAME}\s+GO{k}\s+-\s+STEP WAS EXECUTED - COND CODE (\d+)', raw)
        ab = re.search(rf'IEF450I {JOBNAME} GO{k} - ABEND (S\S+)(?: (U\d+))?', raw)
        # a user abend is S000 Unnnn: the U code is the one that says
        rc = 'cond ' + cc.group(1) if cc else \
             ('ABEND ' + (ab.group(2) if ab.group(2) and ab.group(1) == 'S000' else ab.group(1)) if ab else '?')
        open(os.path.join(out, name + '.rc'), 'w').write(rc + '\n')
        print(name, rc)
        if rc != 'cond 0000': fails += 1
    return 1 if fails else 0

if __name__ == '__main__':
    sys.exit(main())
