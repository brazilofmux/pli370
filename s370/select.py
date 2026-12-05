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
# On MVS (cc370's __MVS__: the compiler itself on the guest, S3) there
# is no open, read or unlink: the source is SYSIN, read as standard
# input (a second open of instream data is refused, S013-C0, as fort370
# found), the assembler goes to SYSPUNCH, and with no PARM those are
# the defaults.
rep('#include <unistd.h>\n#include <fcntl.h>\n',
    '#ifndef __MVS__\n#include <unistd.h>\n#include <fcntl.h>\n#endif\n')
i = s.index('static char *read_file(char *path, int *np) {')
j = s.index('\n}\n', i) + len('\n}\n')
s = (s[:i] + '''#ifdef __MVS__
/* the source through stdio: SYSIN is standard input */
static char *read_file(char *path, int *np) {
    FILE *fp;
    int cap;
    int n;
    char *buf;
    fp = strcmp(path, "SYSIN") == 0 ? stdin : fopen(path, "r");
    if (!fp) return NULL;
    cap = 1 << 16;
    buf = malloc((size_t)cap + 1);
    if (!buf) { fdputs("pli: out of memory\\n", 2); exit(1); }
    n = 0;
    for (;;) {
        size_t r;
        if (n == cap) {
            cap = cap * 2;
            buf = realloc(buf, (size_t)cap + 1);
            if (!buf) { fdputs("pli: out of memory\\n", 2); exit(1); }
        }
        r = fread(buf + n, 1, (size_t)(cap - n), fp);
        if (r == 0) break;
        n = n + (int)r;
    }
    if (fp != stdin) fclose(fp);
    buf[n] = 0;
    *np = n;
    return buf;
}
#else
''' + s[i:j] + '#endif\n' + s[j:])
rep('''    int ppout;
    ppout = 0;
''', '''    int ppout;
    ppout = 0;
#ifdef __MVS__
    {
        /* PARM's MARGINS(m,n) and PREFIX(c,...), wherever they are,
         * taken out */
        int i;
        int k;
        k = 1;
        for (i = 1; i < argc; i++)
            if (!pl_parm_margins(argv[i]) && !pl_parm_prefix(argv[i])) argv[k++] = argv[i];
        argc = k;
    }
    if (argc < 3) {
        /* on MVS with no PARM, or PARM='--strict': SYSIN to SYSPUNCH */
        static char *dflt[3] = { "pli", "SYSIN", "dd:SYSPUNCH" };
        static char *dfls[4] = { "pli", "--strict", "SYSIN", "dd:SYSPUNCH" };
        if (argc == 2 && strcmp(argv[1], "--strict") == 0) { argv = dfls; argc = 4; }
        else { argv = dflt; argc = 3; }
    }
    if (!pl_margin_l) { pl_margin_l = 1; pl_margin_r = 72; }
#endif
''')
# --pp's output on MVS: stdio (no open or write there)
rep('''            fo = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fo < 0 || write(fo, src, (size_t)n) != n) { fdputs("pli: cannot write output\\n", 2); return 1; }
            close(fo);
''', '''#ifdef __MVS__
            {
                FILE *fp;
                (void)fo;
                fp = fopen(argv[2], "w");
                if (!fp || fwrite(src, 1, (size_t)n, fp) != (size_t)n) { fdputs("pli: cannot write output\\n", 2); return 1; }
                fclose(fp);
            }
#else
            fo = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fo < 0 || write(fo, src, (size_t)n) != n) { fdputs("pli: cannot write output\\n", 2); return 1; }
            close(fo);
#endif
''')
rep('''        unlink(argv[2]);''', '''#ifndef __MVS__
        unlink(argv[2]);
#endif''')

# %INCLUDE on MVS: an identifier text-name is a member of the PDS at
# DD SYSLIB (upper case, eight characters at most); a string is used as
# given if it begins DD: or names a member in parentheses, and is
# otherwise a member of SYSLIB too, named by its part before the first
# point ('tail.inc' is SYSLIB(TAIL)); the directory of the including
# text means nothing there.
i = s.index('static char *pl_include_read(const char *dir, const char *name, int isstring, int *n, char **where) {')
j = s.index('\n}\n', i) + len('\n}\n')
s = (s[:i] + '''#ifdef __MVS__
static char *pl_include_read(const char *dir, const char *name, int isstring, int *n, char **where) {
    static char path[300];
    int i;
    int k;
    FILE *fp;
    (void)dir;
    if (isstring && (strncmp(name, "DD:", 3) == 0 || strncmp(name, "dd:", 3) == 0 || strchr(name, '('))) {
        for (i = 0; name[i] && i < 290; i++) path[i] = name[i];
        path[i] = 0;
    } else if (isstring) {
        /* a host-style name, 'tail.inc': its part before the first
         * point names the member, as an identifier does */
        strcpy(path, "DD:SYSLIB(");
        k = (int)strlen(path);
        for (i = 0; name[i] && name[i] != '.' && k < 18; i++)
            if (isalnum((unsigned char)name[i]) || name[i] == '@' || name[i] == '#' || name[i] == '$')
                path[k++] = (char)toupper((unsigned char)name[i]);
        path[k++] = ')';
        path[k] = 0;
    } else {
        strcpy(path, "DD:SYSLIB(");
        k = (int)strlen(path);
        for (i = 0; name[i] && i < 8; i++) path[k++] = (char)toupper((unsigned char)name[i]);
        path[k++] = ')';
        path[k] = 0;
    }
    fp = fopen(path, "r");
    if (!fp) return NULL;
    {
        char *b;
        b = slurp(fp, n);
        fclose(fp);
        *where = pl_save(path, (int)strlen(path));
        return b;
    }
}
#else
''' + s[i:j] + '#endif\n' + s[j:])

# PARM's MARGINS(m,n) on MVS: pli's --margins (pli_pp.h), 1 to 72
# unless it says, so that sequence numbers in 73-80 are not read, and
# PL/I (F)'s decks (blank in column 1) and pli370's (from column 1) are
# read alike; MARGINS(2,72) is (F)'s.  Records run on, as IBM's do.
# PARM's PREFIX(c,...): pli's --prefix=c,..., through its set_prefix.
rep('int main(int argc, char **argv) {', '''#ifdef __MVS__
/* PARM's MARGINS(m,n): 1 when a is one (and taken), 0 when a is not */
static int pl_parm_margins(const char *a) {
    int m;
    int r;
    int i;
    const char *w;
    w = "MARGINS(";
    for (i = 0; w[i]; i++)
        if (toupper((unsigned char)a[i]) != w[i]) return 0;
    m = 0;
    r = 0;
    for (; a[i] >= '0' && a[i] <= '9'; i++) m = m * 10 + (a[i] - '0');
    if (a[i] == ',') for (i++; a[i] >= '0' && a[i] <= '9'; i++) r = r * 10 + (a[i] - '0');
    if (a[i] != ')' || a[i + 1] || m < 1 || r < m || r > 100) {
        fdputs("pli: PARM MARGINS(m,n) wants 1 <= m <= n <= 100\\n", 2);
        exit(1);
    }
    pl_margin_l = m;
    pl_margin_r = r;
    return 1;
}

/* PARM's PREFIX(c,...): pli's --prefix=c,... (IBM's PREFIX option, the
 * conditions named enabled where no prefix of the program disables
 * them); 1 when a is one (and taken), 0 when a is not */
static int pl_parm_prefix(const char *a) {
    char buf[200];
    int i;
    int n;
    const char *w;
    w = "PREFIX(";
    for (i = 0; w[i]; i++)
        if (toupper((unsigned char)a[i]) != w[i]) return 0;
    n = 0;
    while (a[i] && a[i] != ')' && n < (int)sizeof(buf) - 1) buf[n++] = a[i++];
    buf[n] = 0;
    if (a[i] != ')' || a[i + 1] || n == 0 || !set_prefix(buf)) {
        fdputs("pli: PARM PREFIX(c,...) wants the names of conditions\\n", 2);
        exit(1);
    }
    return 1;
}

#endif

int main(int argc, char **argv) {''')

if s.count('#ifdef PLI_TARGET_S370') != 6:
    sys.exit('select.py: the selection is not where it was')
if dst: open(dst, 'w').write(s)
else: sys.stdout.write(s)
