#!/usr/bin/env python3
"""select.py -- pli's pli.c with the S/370 back-end selection.

    python3 -I s370/select.py PLI_C [OUT]

pli's own pli.c (the SLOW-32 tree's pli/src/pli.c) includes SLOW-32's
back end.  This writes it with -DPLI_TARGET_S370 choosing fort370's
(backend/) and pli370's headers around it (s370/), each replacement
asserted to match once, as runtime/port.py does for the run time; on a
pull, `python3 -I s370/select.py ../slow-32/pli/src/pli.c src/pli.c`
makes src/pli.c.  Without the define the file compiles as pli's does.
"""
import sys

src = sys.argv[1]
dst = sys.argv[2] if len(sys.argv) > 2 else None
s = open(src).read()

def rep(a, b):
    global s
    c = s.count(a)
    if c != 1:
        sys.exit(f'select.py: expected 1 of {a!r}, found {c}')
    s = s.replace(a, b)

def wrap(lines, s370, comment=''):
    """lines, one each, become the SLOW-32 arm of an #ifdef whose S/370 arm
    is s370"""
    rep(lines, comment + '#ifdef PLI_TARGET_S370\n' + s370 + '#else\n' + lines + '#endif\n')

wrap('#include "f77_shim.h"\n#include "f77_contract.h"\n', '#include "pli_s370.h"\n',
     '/* The back end: SLOW-32\'s (fortran/src), or with -DPLI_TARGET_S370\n'
     ' * fort370\'s S/370 one for IFOX00, and the headers that fit pli\'s front\n'
     ' * end to it (pli370\'s s370/; s370/select.py made this file). */\n')
wrap('#include "hir_alias.h"\n', '#include "pli_s370_hir.h"\n')
wrap('#include "hir_burg.h"\n#include "hir_regalloc.h"\n',
     '#include "s370_hfp.h"\n#include "hir_burg_s370.h"\n#include "hir_regalloc_s370.h"\n')
wrap('#include "hir_codegen.h"\n', '#include "hir_codegen_s370.h"\n#include "pli_s370_main.h"\n')
rep('    pl_inname = argv[1];\n', '    pl_inname = argv[1];\n'
    '#ifdef PLI_TARGET_S370\n'
    '    if (pli_s370_init() != 0) { fdputs("pli: out of memory\\n", 2); return 1; }\n'
    '#endif\n')
# the emission: pli_s370_emit, whose back end gives EXTERNAL variables
# its own form (pl_ext_comm writes SLOW-32's .comm)
i = s.index('    fd = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);\n')
j = s.index('    close(fd);\n', i) + len('    close(fd);\n')
s = (s[:i] + '#ifdef PLI_TARGET_S370\n'
     '    (void)fd;\n'
     '    if (pli_s370_emit(&pl_program, argv[2]) != 0) { fdputs("pli: cannot open output\\n", 2); return 1; }\n'
     '#else\n' + s[i:j] + '#endif\n' + s[j:])
if s.count('#ifdef PLI_TARGET_S370') != 6:
    sys.exit('select.py: the selection is not where it was')
if dst: open(dst, 'w').write(s)
else: sys.stdout.write(s)
