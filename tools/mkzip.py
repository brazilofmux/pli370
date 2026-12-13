#!/usr/bin/env python3
"""mkzip.py OUT.zip -- the MVS package as one zip, as fort370's and
pasc370's are handed out: a folder pli370-mvs holding

  PLI370.xmit  PLIRT.xmit  PLIRT.upd  PLI370.aws   (out/mvs, make mvs)
  PLICLG.jcl  PLICC.jcl                             (jcl/)
  INSTALL.txt                                       (docs/INSTALL-MVS.txt)
  CHANGES.md  LICENSE
  pli370-manual.pdf                                 (out/manual/pli370.pdf)
  SHA256       the four MVS files' SHA-256, as sha256sum writes them

Every entry is dated by the package's clock (MVSDATE and MVSTIME, as the
Makefile gives them) and stored with the same attributes.  The PDF
carries xelatex's own timestamp, so the zip is not the same bytes twice;
what it holds of the package is (its SHA256 file), as fort370's is.

Run from the repository root after `make mvs` and `make manual`."""
import datetime, hashlib, os, sys, zipfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TOP = 'pli370-mvs'
MVS = ['PLI370.xmit', 'PLIRT.xmit', 'PLIRT.upd', 'PLI370.aws']


def clock():
    """(Y, M, D, h, m, s) of MVSDATE yyddd and MVSTIME hhmmss"""
    d, t = os.environ.get('MVSDATE'), os.environ.get('MVSTIME')
    for line in open(os.path.join(REPO, 'Makefile')):
        if line.startswith('MVSDATE ?=') and not d: d = line.split('=')[1].strip()
        if line.startswith('MVSTIME ?=') and not t: t = line.split('=')[1].strip()
    day = datetime.date(2000 + int(d[:2]), 1, 1) + datetime.timedelta(days=int(d[2:]) - 1)
    return (day.year, day.month, day.day, int(t[:2]), int(t[2:4]), int(t[4:6]))


def main():
    if len(sys.argv) != 2: sys.exit(__doc__)
    out = sys.argv[1]
    files = [(n, os.path.join(REPO, 'out', 'mvs', n)) for n in MVS]
    files += [('PLICLG.jcl', os.path.join(REPO, 'jcl', 'PLICLG.jcl')),
              ('PLICC.jcl', os.path.join(REPO, 'jcl', 'PLICC.jcl')),
              ('INSTALL.txt', os.path.join(REPO, 'docs', 'INSTALL-MVS.txt')),
              ('CHANGES.md', os.path.join(REPO, 'CHANGES.md')),
              ('LICENSE', os.path.join(REPO, 'LICENSE')),
              ('pli370-manual.pdf', os.path.join(REPO, 'out', 'manual', 'pli370.pdf'))]
    for n, p in files:
        if not os.path.exists(p): sys.exit(f'mkzip: no {p}')
    data = {n: open(p, 'rb').read() for n, p in files}
    sums = ''.join(f'{hashlib.sha256(data[n]).hexdigest()}  {n}\n' for n in MVS)
    when = clock()

    def entry(name, mode):
        zi = zipfile.ZipInfo(name, when)
        zi.create_system = 3                                   # Unix
        zi.external_attr = (mode << 16) | (0x10 if name.endswith('/') else 0)
        return zi
    tmp = out + '.tmp'
    with zipfile.ZipFile(tmp, 'w') as z:
        z.writestr(entry(TOP + '/', 0o40755), b'')
        for n, p in files:
            zi = entry(f'{TOP}/{n}', 0o100644)
            zi.compress_type = zipfile.ZIP_DEFLATED
            z.writestr(zi, data[n])
        zi = entry(f'{TOP}/SHA256', 0o100644)
        zi.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(zi, sums)
    os.replace(tmp, out)
    print(f'mkzip: {out}')
    print(sums, end='')


if __name__ == '__main__':
    main()
