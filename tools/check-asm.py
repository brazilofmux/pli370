#!/usr/bin/env python3
"""check-asm.py -- every test program compiles to the assembler
tests/asm.sha256 names, byte for byte.

    python3 -I tools/check-asm.py [--update] [PLI]

Each tests/p*/NAME.pli and tests/s370/NAME.pli is compiled by out/pli
(or PLI) and the SHA256 of its assembler compared with the file's.
CI runs it on every platform a release ships for, so a host compiler
built there writes what the one that wrote the file does -- what
PLI370 on MVS writes too (tools/mvscc.py).  --update rewrites the file
after a deliberate change.  Its warnings are held as pli's run-tests.sh
holds them: those NAME.warn lists, or none.  A program whose
NAME.no370 says "compiler limit" is pli's but past one of PLI370's
(Appendix A of the manual): it must end with return code 12, and has
no assembler.  Exit status 0 when every one holds."""
import glob, hashlib, os, re, subprocess, sys, tempfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SUMS = os.path.join(REPO, 'tests', 'asm.sha256')

def main():
    args = sys.argv[1:]
    update = '--update' in args
    args = [a for a in args if a != '--update']
    pli = args[0] if args else os.path.join(REPO, 'out', 'pli')
    srcs = sorted(glob.glob(os.path.join(REPO, 'tests', 'p[0-9]*', '*.pli')) +
                  glob.glob(os.path.join(REPO, 'tests', 's370', '*.pli')))
    got = {}
    bad = 0
    with tempfile.TemporaryDirectory() as w:
        out = os.path.join(w, 'out.s')
        for src in srcs:
            name = os.path.relpath(src, REPO).replace(os.sep, '/')
            if os.path.exists(out): os.remove(out)
            # card images: /* MARGINS: L,R */ on the first line, as the
            # runners and pli's run-tests.sh read it
            # and the conditions IBM's PREFIX option enables: /* PREFIX: SUBRG */
            with open(src) as f:
                l1 = f.readline()
            m = re.search(r'MARGINS: (\d+,\d+) ', l1)
            mg = ['--margins=' + m.group(1)] if m else []
            m = re.search(r'PREFIX: ([A-Z,]+) ', l1)
            mg += ['--prefix=' + m.group(1)] if m else []
            r = subprocess.run([pli] + mg + [src, out], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            no = os.path.splitext(src)[0] + '.no370'
            if os.path.exists(no) and 'compiler limit' in open(no).read():
                if r.returncode != 12:
                    print(f'FAIL {name}: past a compiler limit, but ended with {r.returncode}, not 12')
                    bad += 1
                continue
            if r.returncode != 0 or not os.path.exists(out):
                print(f'FAIL {name}: did not compile: {r.stdout.decode(errors="replace").strip()[:200]}')
                bad += 1
                continue
            got[name] = hashlib.sha256(open(out, 'rb').read()).hexdigest()
            # its warnings: those in NAME.warn, if there is one, else none
            # (as pli's run-tests.sh holds them)
            warns = [re.sub(r'^.*/', '', l) for l in r.stdout.decode(errors='replace').splitlines() if 'warning:' in l]
            # and the sources it is linked with, lib/'s (/* WITH: a.pli */),
            # whose warnings follow, as compile.sh gives them
            m = re.search(r'WITH: (.*) \*/', l1)
            for wsrc in (m.group(1).split() if m else []):
                lo = os.path.join(w, 'lib.s')
                rl = subprocess.run([pli] + mg + [os.path.join(os.path.dirname(src), 'lib', wsrc), lo],
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
                warns += [re.sub(r'^.*/', '', l) for l in rl.stdout.decode(errors='replace').splitlines() if 'warning:' in l]
            wf = os.path.splitext(src)[0] + '.warn'
            want = open(wf).read().splitlines() if os.path.exists(wf) else []
            if warns != want:
                print(f'FAIL {name}: warnings not as in {os.path.basename(wf)}: {(warns or want)[0][:160]}')
                bad += 1
    if update:
        with open(SUMS, 'w', newline='\n') as f:
            for name in sorted(got): f.write(f'{got[name]}  {name}\n')
        print(f'check-asm: {len(got)} written')
        return 1 if bad else 0
    want = {}
    for line in open(SUMS, newline=''):
        h, name = line.rstrip('\n').split('  ', 1)
        want[name] = h
    for name in sorted(set(want) | set(got)):
        if name not in got:
            if name in want and not any(name == os.path.relpath(s, REPO).replace(os.sep, '/') for s in srcs):
                print(f'FAIL {name}: in tests/asm.sha256, no such program'); bad += 1
        elif name not in want:
            print(f'FAIL {name}: not in tests/asm.sha256'); bad += 1
        elif got[name] != want[name]:
            print(f'FAIL {name}: its assembler differs'); bad += 1
    print(f'check-asm: {len(got)} compiled, {bad} failed')
    return 1 if bad else 0

if __name__ == '__main__':
    sys.exit(main())
