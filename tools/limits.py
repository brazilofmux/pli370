#!/usr/bin/env python3
"""limits.py -- the largest procedure of each shape that compiles.

    python3 -I tools/limits.py [--shape NAME]

Each shape is a main procedure of n statements of one kind; a binary
search finds the largest n that compiles, with out/pli-guest (the
compiler built with the MVS compiler's table sizes, F77_ROOM=1, run on
the host) and with out/pli (the host's, F77_ROOM=4).  A compile that
stops at a table ends with return code 12 (F77_RC_LIMIT); any other
failure is reported, since it is not a limit.  The manual's Appendix A
gives the figures (fort370's bench/limits.py, for PL/I).
"""
import os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMPILERS = [('MVS', os.path.join(ROOT, 'out', 'pli-guest')),
             ('host', os.path.join(ROOT, 'out', 'pli'))]


def scalars(n):
    d = ''.join(f'   DCL V{i} FIXED BIN(31);\n' for i in range(n))
    return d + ''.join(f'   V{i} = {i};\n' for i in range(n))


def arrays(n):
    return ('   DCL A(100) FIXED BIN(31);\n' +
            ''.join(f'   A({i % 100 + 1}) = {i};\n' for i in range(n)))


def ifs(n):
    return ('   DCL A(2) FIXED BIN(31);\n' +
            ''.join(f'   IF A(1) > {i} THEN A(2) = {i};\n' for i in range(n)))


def labels(n):
    return ('   DCL X FIXED BIN(31);\n' +
            ''.join(f' L{i}: X = {i};\n' for i in range(n)))


def puts(n):
    return ''.join(f'   PUT SKIP LIST({i});\n' for i in range(n))


def decimals(n):
    return ('   DCL (P, Q) FIXED DEC(9,2);\n' +
            ''.join(f'   P = Q * {i}.5 + P;\n' for i in range(n)))


SHAPES = [('scalar assignments, a new variable each', scalars),
          ('array assignments, constant subscripts', arrays),
          ('IF statements', ifs),
          ('labelled statements', labels),
          ('PUT SKIP LIST statements', puts),
          ('FIXED DECIMAL assignments, P = Q * c + P', decimals)]


def compiles(pli, body, work):
    src = os.path.join(work, 'lim.pli')
    with open(src, 'w') as f:
        f.write(' LIM: PROC OPTIONS(MAIN);\n' + body + ' END LIM;\n')
    r = subprocess.run([pli, src, os.path.join(work, 'lim.s')],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode in (0, 4): return True
    if r.returncode == 12: return False
    sys.exit(f'limits.py: rc {r.returncode}, not a limit: '
             f'{r.stdout.decode(errors="replace")[-300:]}')


def largest(pli, shape, work):
    lo, hi = 1, 2
    while compiles(pli, shape(hi), work):
        lo, hi = hi, hi * 2
        if hi > 1 << 17: return f'{lo} or more'
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if compiles(pli, shape(mid), work): lo = mid
        else: hi = mid
    return str(lo)


def main():
    only = sys.argv[sys.argv.index('--shape') + 1] if '--shape' in sys.argv else None
    with tempfile.TemporaryDirectory() as work:
        print(f"{'A procedure of':45} " + ' '.join(f'{n:>8}' for n, _ in COMPILERS))
        for name, shape in SHAPES:
            if only and only not in name: continue
            got = [largest(p, shape, work) for _, p in COMPILERS]
            print(f'{name:45} ' + ' '.join(f'{g:>8}' for g in got), flush=True)


if __name__ == '__main__':
    main()
