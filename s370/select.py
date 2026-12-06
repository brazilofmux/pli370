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
        for (i = 1; i < argc; i++) {
            if (argv[i][0] == '-' || strncmp(argv[i], "dd:", 3) == 0 || strncmp(argv[i], "DD:", 3) == 0) argv[k++] = argv[i];
            else pli_opt_split(argv[i], pl_parm_item);
        }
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
rep('''        else if (strcmp(argv[1], "--pp") == 0) ppout = 1;
''', '''        else if (strcmp(argv[1], "--pp") == 0) ppout = 1;
#ifdef PLI_TARGET_S370
        else if (strncmp(argv[1], "--parm=", 7) == 0) pli_opt_split(argv[1] + 7, pl_parm_item);
        else if (strncmp(argv[1], "--list=", 7) == 0) {
            pli_lst = fopen(argv[1] + 7, "wb");   /* LF on every host, Windows too */
            if (!pli_lst) { fdputs("pli: cannot open the listing\\n", 2); return 1; }
        }
#endif
''')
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
rep('int main(int argc, char **argv) {', '''#ifdef PLI_TARGET_S370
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

/* One word of PARM (s370/pli_s370_list.h splits them): MARGINS and
 * PREFIX, SORMGIN=(m,n) as MARGINS, PL/I (F)'s options; anything else
 * a warning */
static void pl_parm_item(char *w) {
    char m[120];
    if (strncmp(w, "SORMGIN=(", 9) == 0 || strncmp(w, "SORMGIN(", 8) == 0) {
        int a;
        int b;
        char *p;
        p = strchr(w, '(') + 1;
        a = 0; b = 0;
        while (*p >= '0' && *p <= '9') a = a * 10 + (*p++ - '0');
        if (*p == ',') { p++; while (*p >= '0' && *p <= '9') b = b * 10 + (*p++ - '0'); }
        while (*p == ',' || (*p >= '0' && *p <= '9')) p++;     /* F's carriage-control column */
        if (*p != ')' || a < 1 || b < a || b > 100) {
            fdputs("pli: PARM SORMGIN=(m,n) wants 1 <= m <= n <= 100\\n", 2);
            exit(1);
        }
        pl_margin_l = a;
        pl_margin_r = b;
        pli_opt_shown(w);
        return;
    }
    if (pl_parm_margins(w) || pl_parm_prefix(w) || pli_opt_f(w)) { pli_opt_shown(w); return; }
    snprintf(m, sizeof m, "the option %.40s is not PL/I (F)'s; it is ignored", w);
    fdputs("pli: PARM: warning: ", 2);
    fdputs(m, 2);
    fdputc('\\n', 2);
    pl_nwarn = pl_nwarn + 1;
    pli_lst_note(0, 4, m);
}

#endif

int main(int argc, char **argv) {''')
# IBM's return codes on MVS (issue #1): the step ends with the worst
# severity, as PL/I (F) does -- 0 clean, 4 warnings, 8 errors (nothing
# assembled), 12 a table's limit (the back end's F77_RC_LIMIT), 16 no
# compile at all (no storage, no output; F77_RC_TERM).  pli ends with 1
# for any failure: its exit(1)s are all terminal (storage, a runaway
# %DO, a PARM it cannot take), and main's 1 is an error when pli
# reported one, else terminal.  On a host, 0 and 1 as before.
rep('#include <stdlib.h>\n',
    '#include <stdlib.h>\n'
    '#ifdef PLI_TARGET_S370\n'
    '/* pli\'s exit(n): the listing finished first, and on MVS 1, which\n'
    ' * is terminal, ends the step with 16 (s370/pli_s370_list.h) */\n'
    'static void pli_exit(int n);\n'
    '#define exit(n) pli_exit(n)\n'
    '#endif\n')
# the listing (s370/pli_s370_list.h): pli's hooks for its messages and
# its statements' numbers, and the module after the back end's
rep('#include "pli_parse.h"\n',
    '#ifdef PLI_TARGET_S370\n#define PLI_MSG_HOOK\n#define PLI_STMT_HOOK\n#define PLI_REF_HOOK\n#endif\n'
    '#include "pli_parse.h"\n')
rep('#include "pli_s370_main.h"\n', '#include "pli_s370_main.h"\n#include "pli_s370_list.h"\n')
# the source as read, kept for the listing
rep('    process_lines(src, n);\n',
    '#ifdef PLI_TARGET_S370\n    pli_lst_source(src, n);\n#endif\n    process_lines(src, n);\n')
rep('''int main(int argc, char **argv) {''', '''#ifdef PLI_TARGET_S370
static int pli_main(int argc, char **argv);
/* the return code IBM's compilers give, and the listing (s370/select.py) */
int main(int argc, char **argv) {
    int rc;
    int ibm;
    rc = pli_main(argc, argv);
    ibm = rc == 0 ? (pl_nwarn > 0 ? 4 : 0) : rc == 1 && pl_nerr > 0 ? 8 : 16;
    pli_lst_finish(ibm);
#ifdef __MVS__
    return ibm;
#else
    return rc;
#endif
}
static int pli_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif''')

if s.count('#ifdef PLI_TARGET_S370') != 12:
    sys.exit('select.py: the selection is not where it was')
if dst: open(dst, 'w').write(s)
else: sys.stdout.write(s)
