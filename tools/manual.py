#!/usr/bin/env python3
"""manual.py -- the PLI370 reference manual (docs/manual): its examples
held to the compiler, and the book made from its chapters.

    python3 -I tools/manual.py check          # every example, by out/pli
    python3 -I tools/manual.py build [html|pdf|all]
    python3 -I tools/manual.py run            # the .run examples on MVS

The chapters are docs/manual/*.md in the order docs/manual/manual.yaml
lists them.  An example is a fenced code block whose first class is
`pli`; what it must do is in its other classes and attributes:

    ```{.pli .compile}      a whole program: compiles, no message at all
    ```{.pli .warn expect="is not declared"}
                            compiles, return code 0, with that message
    ```{.pli .refuse expect="COMPLEX"}
                            refused (an error), with that message
    ```{.pli .strict expect="is not Subset G"}
                            compiles, and --strict refuses it so
    ```{.pli .stmts ...}    the block is statements: wrapped in
                            EX: PROCEDURE OPTIONS(MAIN); ... END EX;
    ```{.pli}               a fragment: shown, not compiled
    ```{.pli .compile .run} also run on MVS by `run`: the code block
                            after it, ```{.output}```, is what SYSPRINT
                            must hold, its blank lines before the first
                            line of print and trailing blanks aside;
                            a ```{.input}``` block between them is the
                            program's SYSIN; dd="NAME DCB;..." gives its
                            GO step scratch data sets (run370's NAME.dd
                            lines, ; between them)

`margins="2,72"` compiles a card-image example as PLI370 on MVS reads
SYSIN.  `check` also holds every line of a code block to 72 columns.
It runs in `make test` and needs only the host compiler.

`build` writes out/manual/pli370.md (the chapters joined, the release
and commit in the title block), pli370.html by the host's pandoc, and
pli370.pdf by pandoc and xelatex in a container (podman, the image
localhost/pandoc, --network=none: no TeX on the host).
"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAN = os.path.join(ROOT, 'docs', 'manual')
OUT = os.path.join(ROOT, 'out', 'manual')
PLI = os.path.join(ROOT, 'out', 'pli.exe' if os.name == 'nt' else 'pli')


def config():
    """manual.yaml: a few `key: value` lines and a `chapters:` list of
    `- file.md` (no YAML library: the stdlib only, as the tests are)."""
    meta, chapters, inlist = {}, [], False
    for line in open(os.path.join(MAN, 'manual.yaml'), encoding='utf-8'):
        line = line.rstrip('\n')
        if not line.strip() or line.lstrip().startswith('#'):
            continue
        if line.startswith('chapters:'):
            inlist = True
            continue
        if inlist and line.lstrip().startswith('- '):
            chapters.append(line.lstrip()[2:].split('#')[0].strip())
            continue
        inlist = False
        k, _, v = line.partition(':')
        meta[k.strip()] = v.strip().strip('"')
    return meta, chapters


FENCE = re.compile(r'^```\{([^}]*)\}[ \t]*\n(.*?)^```[ \t]*$', re.M | re.S)
ATTR = re.compile(r'(\.[\w-]+)|(#[\w-]+)|([\w-]+)="([^"]*)"')


CODE = re.compile(r'^```[^\n]*\n(.*?)^```[ \t]*$', re.M | re.S)


def long_lines(path):
    """Lines of code blocks past 72 columns: a card's text, and what
    the PDF's page holds (its code is not broken across lines)."""
    text = open(path, encoding='utf-8').read()
    for m in CODE.finditer(text):
        first = text.count('\n', 0, m.start(1)) + 1
        for i, l in enumerate(m.group(1).split('\n')):
            if len(l) > 72:
                yield first + i


def examples(path):
    text = open(path, encoding='utf-8').read()
    for m in FENCE.finditer(text):
        classes, attrs = [], {}
        for c, i, k, v in ATTR.findall(m.group(1)):
            if c: classes.append(c[1:])
            elif k: attrs[k] = v
        if not classes or classes[0] != 'pli':
            continue
        line = text.count('\n', 0, m.start()) + 1
        yield line, classes[1:], attrs, m.group(2)


INPUT = re.compile(r'\s*```\{\.input\}[ \t]*\n(.*?)^```[ \t]*$', re.M | re.S)
OUTPUT = re.compile(r'\s*```\{\.output\}[ \t]*\n(.*?)^```[ \t]*$', re.M | re.S)


def runs():
    """The .run examples: (name, chapter:line, source, expected lines)."""
    meta, chapters = config()
    for ch in chapters:
        text = open(os.path.join(MAN, ch), encoding='utf-8').read()
        k = 0
        for m in FENCE.finditer(text):
            classes = re.findall(r'\.([\w-]+)', m.group(1))
            if not classes or classes[0] != 'pli' or 'run' not in classes:
                continue
            line = text.count('\n', 0, m.start()) + 1
            inp = INPUT.match(text, m.end())
            o = OUTPUT.match(text, inp.end() if inp else m.end())
            if not o:
                yield None, f'{ch}:{line}', None, None, None, None
                continue
            src = m.group(2)
            if 'stmts' in classes:
                src = 'EX: PROCEDURE OPTIONS(MAIN);\n' + src + 'END EX;\n'
            name = 'M' + ch[:2] + chr(ord('A') + k)
            k += 1
            dd = re.search(r'dd="([^"]*)"', m.group(1))
            yield (name, f'{ch}:{line}', src, o.group(1).rstrip('\n').split('\n'),
                   inp.group(1) if inp else None, dd.group(1) if dd else None)


def run():
    """Each .run example on MVS by tools/run370.py (TK5 up), its
    SYSPRINT held to the {.output} block after it."""
    d = os.path.join(OUT, 'run')
    os.makedirs(d, exist_ok=True)
    todo, bad = [], 0
    for name, where, src, want, inp, dd in runs():
        if name is None:
            print(f'FAIL {where}: a .run example with no {{.output}} block after it')
            bad += 1
            continue
        p = os.path.join(d, name + '.pli')
        open(p, 'w', encoding='utf-8').write(src)
        ddf = os.path.join(d, name + '.dd')
        if dd:
            open(ddf, 'w', encoding='utf-8').write(''.join(x.strip() + '\n' for x in dd.split(';')))
        elif os.path.exists(ddf):
            os.remove(ddf)
        arg = p
        if inp is not None:
            open(os.path.join(d, name + '.in'), 'w', encoding='utf-8').write(inp)
            arg = p + ':' + os.path.join(d, name + '.in')
        todo.append((name, where, arg, want))
    if todo:
        res = os.path.join(d, 'res')
        # A job holds 255 steps and run370 takes about ten a program:
        # twenty programs a job
        for i in range(0, len(todo), 20):
            r = subprocess.run([sys.executable, '-I', os.path.join(ROOT, 'tools', 'run370.py'),
                                '--out', res] + [t[2] for t in todo[i:i + 20]])
            if r.returncode:
                print(f'manual: run370 ended with {r.returncode}')
        for name, where, p, want in todo:
            try:
                got = open(os.path.join(res, name + '.out'), encoding='utf-8').read().split('\n')
            except OSError:
                got = []
            got = [l.rstrip() for l in got]
            while got and not got[0]: got.pop(0)
            while got and not got[-1]: got.pop()
            want = [l.rstrip() for l in want]
            if got != want:
                bad += 1
                print(f'FAIL {where} ({name}): SYSPRINT differs')
                for l in got: print('   got | ' + l)
                for l in want: print('  want | ' + l)
    print(f'manual: {len(todo)} run on MVS, {bad} failures')
    return bad == 0


def compile_one(src, opts):
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'ex.pli')
        open(p, 'w', encoding='utf-8').write(src)
        r = subprocess.run([PLI] + opts + [p, os.path.join(d, 'ex.s')],
                           capture_output=True, text=True)
        msgs = [l for l in r.stderr.splitlines() if l and 'compilation failed' not in l]
        return r.returncode, '\n'.join(msgs)


def check():
    if not os.path.exists(PLI):
        sys.exit('manual: out/pli is not built (make)')
    meta, chapters = config()
    n = bad = 0
    for ch in chapters:
        for line in long_lines(os.path.join(MAN, ch)):
            bad += 1
            print(f'FAIL {ch}:{line}: a line of code past 72 columns')
        for line, cls, attrs, body in examples(os.path.join(MAN, ch)):
            kinds = [c for c in cls if c in ('compile', 'warn', 'refuse', 'strict')]
            if not kinds:
                continue                       # a fragment
            src = body
            if 'stmts' in cls:
                src = 'EX: PROCEDURE OPTIONS(MAIN);\n' + body + 'END EX;\n'
            opts = []
            if 'margins' in attrs:
                opts.append('--margins=' + attrs['margins'])
            want = attrs.get('expect', '')
            where = f'{ch}:{line}'
            n += 1
            rc, msg = compile_one(src, opts)
            why = None
            k = kinds[0]
            if k == 'compile' and (rc != 0 or msg):
                why = f'expected a clean compile, got rc {rc}: {msg[:200]}'
            elif k == 'warn' and (rc != 0 or want not in msg):
                why = f'expected rc 0 and "{want}", got rc {rc}: {msg[:200]}'
            elif k == 'refuse' and (rc == 0 or want not in msg):
                why = f'expected a refusal with "{want}", got rc {rc}: {msg[:200]}'
            elif k == 'strict':
                if rc != 0:
                    why = f'expected it to compile without --strict, got rc {rc}: {msg[:200]}'
                else:
                    rc2, msg2 = compile_one(src, opts + ['--strict'])
                    if rc2 == 0 or want not in msg2:
                        why = f'expected --strict to refuse it with "{want}", got rc {rc2}: {msg2[:200]}'
            if why:
                bad += 1
                print(f'FAIL {where}: {why}')
    print(f'manual: {n} examples, {bad} failures')
    return bad == 0


def assemble():
    meta, chapters = config()
    os.makedirs(OUT, exist_ok=True)
    commit = subprocess.run(['git', '-C', ROOT, 'log', '-1', '--format=%h %cs'],
                            capture_output=True, text=True).stdout.split()
    head = ['---']
    for k in ('title', 'subtitle', 'author'):
        if k in meta:
            head.append(f'{k}: "{meta[k]}"')
    if commit:
        head.append(f'date: "{meta.get("status", "")} -- from {commit[0]}, {commit[1]}"')
    head.append('---\n')
    parts = ['\n'.join(head)]
    for ch in chapters:
        parts.append(open(os.path.join(MAN, ch), encoding='utf-8').read().rstrip('\n') + '\n')
    md = os.path.join(OUT, 'pli370.md')
    open(md, 'w', encoding='utf-8').write('\n'.join(parts))
    return md


def build(what):
    md = assemble()
    common = ['-f', 'markdown', '--toc', '--toc-depth=2', '--number-sections']
    if what in ('html', 'all'):
        r = subprocess.run(['pandoc'] + common + [
            '-s', '--embed-resources', '--css', os.path.join(MAN, 'manual.css'),
            md, '-o', os.path.join(OUT, 'pli370.html')])
        if r.returncode: sys.exit('manual: pandoc (html) failed')
        print('manual: out/manual/pli370.html')
    if what in ('pdf', 'all'):
        rel = lambda p: os.path.relpath(p, ROOT)
        r = subprocess.run(['podman', 'run', '--rm', '--network=none',
                            '-v', f'{ROOT}:/data', '-w', '/data', 'localhost/pandoc'] + common + [
            '--pdf-engine=xelatex',
            '-V', 'documentclass=report', '-V', 'papersize=letter',
            '-V', 'geometry=margin=1in', '-V', 'fontsize=10pt',
            '-V', 'mainfont=DejaVu Serif', '-V', 'sansfont=DejaVu Sans',
            '-V', 'monofont=DejaVu Sans Mono', '-V', 'monofontoptions=Scale=0.85',
            '-V', 'colorlinks=true',
            '--include-in-header', rel(os.path.join(MAN, 'header.tex')),
            rel(md), '-o', rel(os.path.join(OUT, 'pli370.pdf'))])
        if r.returncode: sys.exit('manual: pandoc (pdf, in the container) failed')
        print('manual: out/manual/pli370.pdf')


def main():
    a = sys.argv[1:]
    if not a: sys.exit(__doc__)
    if a[0] == 'check':
        sys.exit(0 if check() else 1)
    if a[0] == 'run':
        sys.exit(0 if run() else 1)
    if a[0] == 'build':
        build(a[1] if len(a) > 1 else 'all')
        return
    sys.exit(__doc__)


if __name__ == '__main__':
    main()
