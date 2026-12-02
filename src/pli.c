/* pli.c -- PL/I compiler for SLOW-32 (Subset G, X3.74-1987, first).
 *
 * One translation unit, as the tree's compilers are: this file
 * includes the rest.  Source in, SLOW-32 assembly out.
 *
 *     pli prog.pli prog.s
 *
 * Ragel scans (pli_lexer.rl), recursive descent parses the whole
 * procedure into a tree (pli_parse.h), and one attribute walk over the
 * tree makes the HIR (pli_walk.h, pli_lower.h, pli_stmt.h) for the
 * optimizer and back end fortran/ already has -- its headers by include
 * path, not a copy: f77_shim.h and f77_contract.h are the backend's
 * view of a front end, which pli fills as f77 does.
 *
 * The OPTIONS(MAIN) procedure links by its own name; a `main` the
 * compiler adds starts the run time (libpli), calls it, and finishes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef __MVS__
#include <unistd.h>
#include <fcntl.h>
#endif
#include <math.h>
#include <ctype.h>

/* The back end: SLOW-32's (fortran/src), or with -DPLI_TARGET_S370
 * fort370's S/370 one for IFOX00, and the headers that fit pli's front
 * end to it (pli370's s370/; s370/select.py made this file). */
#ifdef PLI_TARGET_S370
#include "pli_s370.h"
#else
#include "f77_shim.h"
#include "f77_contract.h"
#endif

#include "pli_lexer_gen.c"
#include "hir.h"
#ifdef PLI_TARGET_S370
#include "pli_s370_hir.h"
#else
#include "hir_alias.h"
#endif
#include "hir_ssa.h"
#include "hir_opt.h"
#include "hir_licm.h"
#ifdef PLI_TARGET_S370
#include "s370_hfp.h"
#include "hir_burg_s370.h"
#include "hir_regalloc_s370.h"
#else
#include "hir_burg.h"
#include "hir_regalloc.h"
#endif
#include "pli_parse.h"
#include "pli_walk.h"
#include "pli_lower.h"
#include "pli_float.h"
#include "pli_bits.h"
#include "pli_stmt.h"
#ifdef PLI_TARGET_S370
#include "hir_codegen_s370.h"
#include "pli_s370_main.h"
#else
#include "hir_codegen.h"
#endif

static char *read_file(char *path, int *np);

/* --- %INCLUDE and %REPLACE, between the lexer and the parser ----------
 *
 * %INCLUDE text-name; (G CL23-CL24): the text-name's form is the
 * implementation's (G 1.5.1 item 9) -- an identifier, looked for as
 * NAME, NAME.pli, name.pli, NAME.inc and name.inc beside the file that
 * includes it, or a string, a path from there.  The file's tokens take
 * the place of the statement, its own % statements done, each with the
 * line of the %INCLUDE (an error inside it names that line).
 * %REPLACE name BY constant; is not Subset G: PL/I-80's and IBM's,
 * taken as an extension -- every later name token is the constant. */

typedef struct { int *k; int *l; char **s; int *n; int cnt; int cap; } TokArr;

static void tok_take(TokArr *t) {
    t->k = tk_kind; t->l = tk_line; t->s = tk_s; t->n = tk_len; t->cnt = tk_n; t->cap = tk_cap;
    tk_kind = NULL; tk_line = NULL; tk_s = NULL; tk_len = NULL; tk_n = 0; tk_cap = 0;
}

static void tok_put(TokArr *t) {
    tk_kind = t->k; tk_line = t->l; tk_s = t->s; tk_len = t->n; tk_n = t->cnt; tk_cap = t->cap;
}

#define MAX_REPL 256
static char *repl_name[MAX_REPL];
static int repl_tok0[MAX_REPL];     /* its constant's tokens, in repl_t */
static int repl_ntok[MAX_REPL];
static int n_repl;
static TokArr repl_t;

static char *dir_of(char *path) {
    char *d;
    char *sl;
    d = pl_save(path, (int)strlen(path));
    sl = strrchr(d, '/');
    if (sl) sl[1] = 0; else d[0] = 0;
    return d;
}

/* the one place %INCLUDE's text is found and read, with stdio:
 * NULL if it is not there.  An identifier is looked for beside the
 * including file as NAME, NAME.pli, name.pli, NAME.inc, name.inc; a
 * string is a path from there.  pli370 replaces it (a PDS member of
 * SYSLIB on MVS); *where is the file found, for its own inclusions */
static char *slurp(FILE *fp, int *n) {
    char *buf;
    int cap;
    int k;
    int c;
    cap = 4096;
    buf = malloc((size_t)cap + 1);
    if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
    k = 0;
    while ((c = getc(fp)) != EOF) {
        if (k == cap) {
            cap = cap * 2;
            buf = realloc(buf, (size_t)cap + 1);
            if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
        }
        buf[k++] = (char)c;
    }
    buf[k] = 0;
    *n = k;
    return buf;
}

#ifdef __MVS__
/* the source's margins on MVS (cards): the columns read, PARM
 * MARGINS(m,n); 1 to 72 unless it says, so that sequence numbers in
 * 73-80 are not read, and PL/I (F)'s decks (blank in column 1) and
 * pli370's (from column 1) are read alike; MARGINS(2,72) is (F)'s.  A
 * *PROCESS line keeps its column 1, as IBM's compilers have it. */
static int pl_mleft = 1;
static int pl_mright = 72;

/* each line of b (n bytes) cut to the margins, in place */
static void pl_margins(char *b, int *n) {
    int i;
    int o;
    i = 0;
    o = 0;
    while (i < *n) {
        int e;
        int col;
        int left;
        e = i;
        while (e < *n && b[e] != '\n') e++;
        left = pl_mleft;
        if (left > 1 && e - i >= 8 && b[i] == '*' && toupper((unsigned char)b[i + 1]) == 'P' &&
            toupper((unsigned char)b[i + 2]) == 'R' && toupper((unsigned char)b[i + 3]) == 'O' &&
            toupper((unsigned char)b[i + 4]) == 'C' && toupper((unsigned char)b[i + 5]) == 'E' &&
            toupper((unsigned char)b[i + 6]) == 'S' && toupper((unsigned char)b[i + 7]) == 'S')
            left = 1;
        for (col = 1; i + col - 1 < e; col++)
            if (col >= left && col <= pl_mright) b[o++] = b[i + col - 1];
        if (e < *n) b[o++] = '\n';
        i = e + 1;
    }
    *n = o;
    b[o] = 0;
}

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
        fdputs("pli: PARM MARGINS(m,n) wants 1 <= m <= n <= 100\n", 2);
        exit(1);
    }
    pl_mleft = m;
    pl_mright = r;
    return 1;
}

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
        if (b) pl_margins(b, n);
        *where = pl_save(path, (int)strlen(path));
        return b;
    }
}
#else
static char *pl_include_read(const char *dir, const char *name, int isstring, int *n, char **where) {
    static char path[1024];
    char low[256];
    int i;
    FILE *fp;
    static const char *form[5] = { "%s%s", "%s%s.pli", "%s%s.pli", "%s%s.inc", "%s%s.inc" };
    if (isstring) {
        if (name[0] == '/') snprintf(path, sizeof(path), "%s", name);
        else snprintf(path, sizeof(path), "%s%s", dir, name);
        fp = fopen(path, "r");
    } else {
        for (i = 0; name[i] && i < 255; i++) low[i] = (char)tolower((unsigned char)name[i]);
        low[i] = 0;
        fp = NULL;
        for (i = 0; i < 5 && !fp; i++) {
            snprintf(path, sizeof(path), form[i], dir, (i == 2 || i == 4) ? low : name);
            fp = fopen(path, "r");
        }
    }
    if (!fp) return NULL;
    {
        char *b;
        b = slurp(fp, n);
        fclose(fp);
        *where = pl_save(path, (int)strlen(path));
        return b;
    }
}
#endif

static void pp_tokens(TokArr *in, char *path, int depth, int atline);

/* the tokens of in, the % statements done, appended to the globals */
static void pp_tokens(TokArr *in, char *path, int depth, int atline) {
    int i;
    char m[300];
    i = 0;
    while (i < in->cnt && in->k[i] != T_EOF) {
        int line;
        line = atline > 0 ? atline : in->l[i];
        if (in->k[i] == T_PCT && i + 1 < in->cnt && in->k[i + 1] == T_ID && strcmp(in->s[i + 1], "INCLUDE") == 0) {
            char *nm;
            int isstr;
            char *file;
            char *src;
            int n;
            TokArr out;
            TokArr sub;
            if (i + 3 >= in->cnt || (in->k[i + 2] != T_ID && in->k[i + 2] != T_STR) || in->k[i + 3] != T_SEMI) {
                pl_error_at(in->l[i], "%INCLUDE text-name; (G CL23)");
                i = i + 2;
                continue;
            }
            isstr = in->k[i + 2] == T_STR;
            nm = in->s[i + 2];
            src = depth < 16 ? pl_include_read(dir_of(path), nm, isstr, &n, &file) : NULL;
            if (!src) {
                sprintf(m, depth < 16 ? "%%INCLUDE %.200s: no such text" : "%%INCLUDE nests too deep", nm);
                pl_error_at(in->l[i], m);
                i = i + 4;
                continue;
            }
            tok_take(&out);
            pl_lex(src, n);
            tok_take(&sub);
            tok_put(&out);
            pp_tokens(&sub, file, depth + 1, line);
            i = i + 4;
            continue;
        }
        if (in->k[i] == T_PCT && i + 1 < in->cnt && in->k[i + 1] == T_ID && strcmp(in->s[i + 1], "REPLACE") == 0) {
            /* %REPLACE name BY constant; */
            int j;
            if (i + 4 >= in->cnt || in->k[i + 2] != T_ID || in->k[i + 3] != T_ID || strcmp(in->s[i + 3], "BY") != 0) {
                pl_error_at(in->l[i], "%REPLACE name BY constant;");
                i = i + 2;
                continue;
            }
            j = i + 4;
            while (j < in->cnt && in->k[j] != T_SEMI && in->k[j] != T_EOF) j++;
            if (j - (i + 4) < 1 || j - (i + 4) > 2 || n_repl >= MAX_REPL) {
                pl_error_at(in->l[i], "%REPLACE's value is a constant, signed or not");
                i = j + 1;
                continue;
            }
            {
                TokArr save;
                int t;
                repl_name[n_repl] = in->s[i + 2];
                tok_take(&save);
                tok_put(&repl_t);
                repl_tok0[n_repl] = tk_n;
                for (t = i + 4; t < j; t++) tk_add(in->k[t], in->l[t], in->s[t], in->n[t]);
                repl_ntok[n_repl] = j - (i + 4);
                tok_take(&repl_t);
                tok_put(&save);
                n_repl = n_repl + 1;
            }
            i = j + 1;
            continue;
        }
        if (in->k[i] == T_ID && n_repl > 0) {
            int r;
            for (r = n_repl - 1; r >= 0; r--)
                if (strcmp(repl_name[r], in->s[i]) == 0) break;
            if (r >= 0) {
                int t;
                for (t = 0; t < repl_ntok[r]; t++)
                    tk_add(repl_t.k[repl_tok0[r] + t], line, repl_t.s[repl_tok0[r] + t], repl_t.n[repl_tok0[r] + t]);
                i++;
                continue;
            }
        }
        tk_add(in->k[i], line, in->s[i], in->n[i]);
        i++;
    }
}

static void pl_preprocess(char *path) {
    TokArr in;
    int i;
    int any;
    any = 0;
    for (i = 0; i < tk_n; i++)
        if (tk_kind[i] == T_PCT) any = 1;
    if (!any) return;
    tok_take(&in);
    pp_tokens(&in, path, 0, 0);
    tk_add(T_EOF, in.cnt > 0 ? in.l[in.cnt - 1] : 1, 0, 0);
}

#ifdef __MVS__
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
    if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
    n = 0;
    for (;;) {
        size_t r;
        if (n == cap) {
            cap = cap * 2;
            buf = realloc(buf, (size_t)cap + 1);
            if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
        }
        r = fread(buf + n, 1, (size_t)(cap - n), fp);
        if (r == 0) break;
        n = n + (int)r;
    }
    if (fp != stdin) fclose(fp);
    buf[n] = 0;
    pl_margins(buf, &n);
    *np = n;
    return buf;
}
#else
static char *read_file(char *path, int *np) {
    int fd;
    int cap;
    int n;
    char *buf;
    fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    cap = 1 << 16;
    buf = malloc((size_t)cap + 1);
    n = 0;
    for (;;) {
        int r;
        if (n == cap) {
            cap = cap * 2;
            buf = realloc(buf, (size_t)cap + 1);
            if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
        }
        r = (int)read(fd, buf + n, (size_t)(cap - n));
        if (r <= 0) break;
        n = n + r;
    }
    close(fd);
    buf[n] = 0;
    *np = n;
    return buf;
}
#endif

/* *PROCESS and %PROCESS lines (IBM's, beyond G): compiler options,
 * not PL/I; blanked to their line end, so the lines keep their numbers.
 * *PROCESS is in column 1; %PROCESS may follow blanks. */
static void process_lines(char *src, int n) {
    int i;
    int j;
    int k;
    int ok;
    int line;
    i = 0;
    line = 1;
    while (i < n) {
        j = i;
        while (j < n && (src[j] == ' ' || src[j] == '\t')) j++;
        ok = j + 8 <= n && (src[j] == '%' || (src[j] == '*' && j == i));
        for (k = 0; ok && k < 7; k++)
            if (toupper((unsigned char)src[j + 1 + k]) != "PROCESS"[k]) ok = 0;
        if (ok && j + 8 < n && (isalnum((unsigned char)src[j + 8]) || src[j + 8] == '_')) ok = 0;
        if (ok) {
            if (pl_strict) pl_error_at(line, "*PROCESS is not PL/I: a compiler's options");
            while (j < n && src[j] != '\n') src[j++] = ' ';
        }
        while (i < n && src[i] != '\n') i++;
        i++;
        line++;
    }
}

int main(int argc, char **argv) {
    char *src;
    int n;
    int fd;
    int i;
    Ast *root;
    Sym *ext;

#ifdef __MVS__
    {
        /* PARM's MARGINS(m,n), wherever it is, taken out */
        int i;
        int k;
        k = 1;
        for (i = 1; i < argc; i++)
            if (!pl_parm_margins(argv[i])) argv[k++] = argv[i];
        argc = k;
    }
    if (argc < 3) {
        /* on MVS with no PARM, or PARM='--strict': SYSIN to SYSPUNCH */
        static char *dflt[3] = { "pli", "SYSIN", "dd:SYSPUNCH" };
        static char *dfls[4] = { "pli", "--strict", "SYSIN", "dd:SYSPUNCH" };
        if (argc == 2 && strcmp(argv[1], "--strict") == 0) { argv = dfls; argc = 4; }
        else { argv = dflt; argc = 3; }
    }
#endif
    if (argc == 4 && strcmp(argv[1], "--strict") == 0) {
        pl_strict = 1;
        argv++;
        argc--;
    }
    if (argc != 3) {
        fdputs("usage: pli [--strict] source.pli output.s\n", 2);
        return 2;
    }
    pl_inname = argv[1];
#ifdef PLI_TARGET_S370
    if (pli_s370_init() != 0) { fdputs("pli: out of memory\n", 2); return 1; }
#endif
    src = read_file(argv[1], &n);
    if (!src) {
        fdputs("pli: cannot open ", 2);
        fdputs(argv[1], 2);
        fdputc('\n', 2);
        return 1;
    }
    process_lines(src, n);
    pl_lex(src, n);
    pl_preprocess(argv[1]);
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    root = pl_parse();
    if (!root || pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    if (root->k == S_PROC) {
        /* the external procedure's name, in the block around it */
        ext = new_sym(pl_outer, root->lbl[0], SK_PROC, root->line);
        ext->ty.k = TK_ENTRY;
        ext->proc = root;
        ext->link = proc_link(root, pl_outer);
        unit_add(root, pl_outer);
    } else {
        /* a package: its declarations and procedures in one block */
        Blk *pk;
        pk = blk_make(root, pl_outer);
        units_in(root->body, pk);
    }
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    uplevel_layout();

    /* OPTIONS(MAIN), if a procedure has it, is the program's start; a
     * compilation without one is procedures for another to call */
    pl_main = NULL;
    for (i = 0; i < pu_n; i++)
        if (pu_ast[i]->flags & F_MAIN) {
            if (pl_main) pl_error_at(pu_ast[i]->line, "a second OPTIONS(MAIN)");
            else if (strchr(pu_ast[i]->blk->link, '.')) pl_error_at(pu_ast[i]->line, "OPTIONS(MAIN) is for an external procedure");
            else pl_main = pu_ast[i];
        }
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }

    /* the units: every procedure, then the C entry if there is a MAIN;
     * a procedure linking by HOST.NAME or PACKAGE.NAME is local */
    {
        int nu;
        nu = pu_n + (pl_main ? 1 : 0);
        pl_nunits = nu;
        for (i = 0; i < nu; i++) {
            pu_node[i].unit = i;
            pu_node[i].next = i + 1 < nu ? &pu_node[i + 1] : NULL;
            pu_node[i].body = NULL;
            pu_node[i].is_varargs = 0;
            if (i < pu_n) {
                pu_node[i].name = pu_ast[i]->blk->link;
                pu_node[i].is_static = strchr(pu_ast[i]->blk->link, '.') != NULL;
            } else {
                pu_ast[i] = NULL;
                pu_node[i].name = "main";
                pu_node[i].is_static = 0;
            }
        }
    }
    pl_program.body = &pu_node[0];

#ifdef PLI_TARGET_S370
    (void)fd;
    if (pli_s370_emit(&pl_program, argv[2]) != 0) { fdputs("pli: cannot open output\n", 2); return 1; }
#else
    fd = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { fdputs("pli: cannot open output\n", 2); return 1; }
    cg_fd = fd;
    cg_outpath = argv[2];
    gen_program(&pl_program);
    pl_ext_comm();
    cg_flush();
    close(fd);
#endif
    if (pl_nerr > 0) {
        fdputs("pli: compilation failed\n", 2);
#ifndef __MVS__
        unlink(argv[2]);
#endif
        return 1;
    }
    return 0;
}
