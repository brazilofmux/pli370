/* pli_pp.h -- the source before the lexer: margins, then the
 * preprocessor, on characters.
 *
 * MARGINS (--margins L,R): IBM's source form, card images whose
 * columns L..R are the text and whose records run on without a break
 * -- a string or an identifier may go on from column 72 into column 2.
 * The records are joined so; a line break is kept where one record
 * ends and the next begins outside a string and between tokens, so
 * most lines keep their numbers, and a line map says which record each
 * output line began in.
 *
 * THE PREPROCESSOR: IBM's compile-time facilities, PL/I (F)'s
 * (GC28-8201-4 chapter 16) with the Optimizer's additions (GC33-0009
 * chapter 16; the STATEMENT option and keyword arguments, SC26-3114
 * chapter 18).  Not Subset G: G has %INCLUDE alone.  Taken by the
 * user's ruling of 2026-12-02 for the CBT tape's programs; --strict
 * refuses every statement but %INCLUDE.  It works on characters, as
 * IBM's does, because what it makes is text: a replaced name comes out
 * with a blank on each side, a FIXED value as eight characters, and a
 * procedure's arguments are the text written, replacements made --
 * TWICE(D), D being 'Q', passes ' Q ', LENGTH 3 (PL/I (F)'s MACDCK
 * deck, measured on TK5 by pli370).
 *
 *   %DECLARE name CHARACTER|FIXED|ENTRY|BUILTIN, (a,b) ...;  activates
 *   %name = expr;   %IF e %THEN unit [%ELSE unit]   %DO; ... %END;
 *   %DO i = m1 [TO m2] [BY m3]; ... %END;   %GO TO label;   %label: ;
 *   %ACTIVATE name [RESCAN|NORESCAN], ...;   %DEACTIVATE name, ...;
 *   %name: PROCEDURE [(p, ...)] [STATEMENT] RETURNS(CHARACTER|FIXED);
 *      statements without % (DECLARE, assignment, IF, DO, GO TO,
 *      RETURN(e), null) ... %END [name];
 *   %INCLUDE name;   %REPLACE name BY constant;   (pli's, before)
 *   %PAGE; %SKIP [(n)]; %PRINT; %NOPRINT; %CONTROL(...); %NOTE(...);
 *      listing controls: nothing to list, so nothing done
 *
 * Expressions are FIXED (decimal integers), CHARACTER and BIT, with
 * PL/I's operators but **; built-ins SUBSTR, INDEX, LENGTH, COUNTER,
 * COMPILETIME, PARMSET.
 *
 * pp_run takes the source and gives back the text for the lexer and a
 * line map: out line k began in source line pp_lmap[k - 1]. */

typedef struct {
    char *s;
    int n;
    int cap;
    int *lm;       /* NULL: no map; else lm[k] = source line of line k+1 */
    int nl;
    int lcap;
} PPOut;

/* The most text the preprocessor makes: a %DO that never ends (a BY
 * with no TO, the %GO TO out of it lost) would otherwise grow the
 * output until its length wraps */
#define PP_OUT_MAX (1 << 28)

static void po_need(PPOut *o, int k) {
    if (k > PP_OUT_MAX - o->n - 1) {
        fdputs("pli: the preprocessor's output passed 256 MB: a %DO that never ends?\n", 2);
        exit(1);
    }
    if (o->n + k + 1 > o->cap) {
        o->cap = (o->n + k + 1) * 2 + 256;
        o->s = realloc(o->s, (size_t)o->cap);
        if (!o->s) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
}

static void po_putc(PPOut *o, int c) {
    po_need(o, 1);
    o->s[o->n++] = (char)c;
    o->s[o->n] = 0;
}

static void po_puts(PPOut *o, const char *s, int n) {
    po_need(o, n);
    memcpy(o->s + o->n, s, (size_t)n);
    o->n += n;
    o->s[o->n] = 0;
}

static void po_mark(PPOut *o, int line) {
    if (!o->lm) return;
    if (o->nl == o->lcap) {
        o->lcap = o->lcap ? o->lcap * 2 : 1024;
        o->lm = realloc(o->lm, (size_t)o->lcap * sizeof(int));
        if (!o->lm) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
    o->lm[o->nl++] = line;
}

/* a line break, the next line from source line `line' */
static void po_nl(PPOut *o, int line) {
    po_putc(o, '\n');
    po_mark(o, line);
}

static void po_init(PPOut *o, int map, int line) {
    memset(o, 0, sizeof(*o));
    po_need(o, 64);
    o->s[0] = 0;
    if (map) {
        o->lm = malloc(1024 * sizeof(int));
        o->lcap = 1024;
        po_mark(o, line);
    }
}

static int pp_idstart(int c) { return isalpha(c) || c == '$' || c == '@' || c == '#'; }
static int pp_idchar(int c) { return isalnum(c) || c == '$' || c == '@' || c == '#' || c == '_'; }

/* --- margins ------------------------------------------------------- */

static int pl_margin_l, pl_margin_r;    /* 0: none */

/* A source is UTF-8 only where characters are ASCII: under EBCDIC
 * (pli370's cc370, 'A' X'C1') a capital is X'C1'-X'E9' and a small
 * letter X'81'-X'A9', which as UTF-8 would be a lead byte and its
 * continuation -- "Bs" one column.  A C expression, not #if: it is
 * the execution character set that counts. */
#define PP_UTF8 ('A' == 0x41)

static void margins_apply(char *src, int n, PPOut *o) {
    int i;
    int line;
    int instr;      /* in a string */
    int incmt;      /* in a comment */
    char rec[1024];
    int rl;
    int first;
    int full;       /* the record before was not blank in column R */
    po_init(o, 1, 1);
    full = 0;
    i = 0;
    line = 1;
    instr = 0;
    incmt = 0;
    first = 1;
    while (i < n) {
        int j;
        int k;
        int w;
        j = i;
        while (j < n && src[j] != '\n') j++;
        /* the record, blank to column R: a string's blanks run on.
         * Columns are characters: a UTF-8 sequence (the not sign) is one */
        w = (int)sizeof(rec) - 8;
        rl = 0;
        {
            int col;
            int b;
            col = 1;
            b = i;
            while (col <= pl_margin_r && rl < w) {
                int len;
                len = 1;
                if (PP_UTF8 && b < j && ((unsigned char)src[b] & 0xC0) == 0xC0)
                    while (b + len < j && ((unsigned char)src[b + len] & 0xC0) == 0x80) len++;
                if (col >= pl_margin_l) {
                    if (b < j && src[b] != '\r') { memcpy(rec + rl, src + b, (size_t)len); rl += len; }
                    else rec[rl++] = ' ';
                }
                if (b < j) b += len;
                col++;
            }
        }
        if (!first) {
            /* the break before this record: none within a string, or
             * within a name that reaches column R and goes on in L;
             * else a line break */
            int prev;
            prev = o->n > 0 ? (unsigned char)o->s[o->n - 1] : ' ';
            if (instr || (full && pp_idchar(prev) && rl > 0 && pp_idchar((unsigned char)rec[0])))
                ;
            else
                po_nl(o, line);
        }
        first = 0;
        /* the string and comment state at the record's end */
        for (k = 0; k < rl; k++) {
            int c;
            c = rec[k];
            if (incmt) {
                if (c == '*' && k + 1 < rl && rec[k + 1] == '/') { incmt = 0; k++; }
            } else if (instr) {
                if (c == '\'') instr = 0;
            } else if (c == '\'') instr = 1;
            else if (c == '/' && k + 1 < rl && rec[k + 1] == '*') { incmt = 1; k++; }
        }
        full = rl > 0 && rec[rl - 1] != ' ';
        /* trailing blanks off, but not a string's that runs on */
        if (!instr) while (rl > 0 && rec[rl - 1] == ' ') rl--;
        po_puts(o, rec, rl);
        i = j + 1;
        line++;
    }
    po_nl(o, line);
}

/* --- the preprocessor's values ------------------------------------ */

#define PV_CHAR 1
#define PV_FIXED 2
#define PV_BIT 3

typedef struct {
    int t;
    char *s;        /* CHAR, BIT ('0'/'1' characters) */
    int n;
    long v;         /* FIXED */
} PVal;

static PVal pv_char(const char *s, int n) {
    PVal r;
    r.t = PV_CHAR;
    r.s = malloc((size_t)n + 1);
    if (!r.s) { fdputs("pli: out of memory\n", 2); exit(1); }
    memcpy(r.s, s, (size_t)n);
    r.s[n] = 0;
    r.n = n;
    r.v = 0;
    return r;
}

static PVal pv_fixed(long v) {
    PVal r;
    r.t = PV_FIXED;
    r.s = NULL;
    r.n = 0;
    r.v = v;
    return r;
}

static PVal pv_bit(const char *s, int n) {
    PVal r;
    r = pv_char(s, n);
    r.t = PV_BIT;
    return r;
}

static int pp_errline;
static void pp_err(char *msg) { pl_error_at(pp_errline, msg); }

/* FIXED DECIMAL(5,0) to CHARACTER: eight wide, the number at the right,
 * a minus before it (GC33-0009 ch. 16, "Preprocessor Expressions") */
static PVal pv_tochar(PVal a) {
    char b[32];
    if (a.t == PV_FIXED) {
        snprintf(b, sizeof(b), "%8ld", a.v);
        return pv_char(b, (int)strlen(b));
    }
    return pv_char(a.s, a.n);
}

static long pv_tofixed(PVal a) {
    if (a.t == PV_FIXED) return a.v;
    if (a.t == PV_BIT) {
        long v;
        int i;
        v = 0;
        for (i = 0; i < a.n; i++) v = v * 2 + (a.s[i] == '1');
        return v;
    }
    {
        int i;
        int neg;
        long v;
        int any;
        i = 0;
        while (i < a.n && a.s[i] == ' ') i++;
        neg = 0;
        if (i < a.n && (a.s[i] == '+' || a.s[i] == '-')) { neg = a.s[i] == '-'; i++; }
        while (i < a.n && a.s[i] == ' ') i++;
        v = 0;
        any = 0;
        while (i < a.n && isdigit((unsigned char)a.s[i])) { v = v * 10 + (a.s[i] - '0'); i++; any = 1; }
        while (i < a.n && a.s[i] == ' ') i++;
        if (i < a.n || (!any && a.n > 0 && neg)) {
            char m[160];
            snprintf(m, sizeof(m), "'%.60s' is not a decimal integer, to make FIXED of it (CONVERSION)", a.s);
            pp_err(m);
        }
        return neg ? -v : v;
    }
}

static int pv_true(PVal a) {
    int i;
    if (a.t == PV_FIXED) return a.v != 0;
    if (a.t == PV_CHAR) return pv_tofixed(a) != 0;
    for (i = 0; i < a.n; i++)
        if (a.s[i] == '1') return 1;
    return 0;
}

/* --- symbols -------------------------------------------------------- */

#define PS_VAR 1
#define PS_PROC 2
#define PS_BUILTIN 3
#define PS_ENTRY 4      /* declared ENTRY, the procedure not yet seen */

#define PP_MAXPARM 64

struct PPSrc;

typedef struct PPSym {
    char *name;
    int kind;
    int active;
    int rescan;
    PVal val;           /* PS_VAR: t is PV_CHAR or PV_FIXED */
    /* PS_PROC */
    struct PPSrc *src;
    int body;           /* the body: src->s[body .. bend) */
    int bend;
    int bline;
    int ret;            /* PV_CHAR or PV_FIXED */
    int stmt;           /* the STATEMENT option */
    int np;
    char *parm[PP_MAXPARM];
    struct PPSym *ref;  /* a parameter passed a variable: that variable */
    struct PPSym *next;
} PPSym;

static PPSym *pp_glob;

typedef struct PPFrame {
    PPSym *locals;
} PPFrame;

static PPSym *pp_find(PPSym *list, const char *nm) {
    for (; list; list = list->next)
        if (strcmp(list->name, nm) == 0) return list;
    return NULL;
}

static PPSym *pp_new(PPSym **list, const char *nm) {
    PPSym *s;
    s = calloc(1, sizeof(PPSym));
    if (!s) { fdputs("pli: out of memory\n", 2); exit(1); }
    s->name = pl_save(nm, (int)strlen(nm));
    s->rescan = 1;
    s->next = *list;
    *list = s;
    return s;
}

/* A name a preprocessor statement uses that no %DECLARE declared:
 * beyond G (and an error in IBM's compilers too), taken as they
 * recover -- CHARACTER, not activated, so it is not replaced in the
 * text until an %ACTIVATE names it (GC33-0009-3 p. 232; SC26-3114,
 * "Preprocessor Variables").  --strict refuses it, as G does. */
static PPSym *pp_implicit(const char *nm, const char *what) {
    PPSym *s;
    char m[300];
    if (pl_strict) {
        snprintf(m, sizeof(m), "%.60s is not a preprocessor variable%s (declare it with %%DECLARE)", nm, what);
        pp_err(m);
        return NULL;
    }
    snprintf(m, sizeof(m), "%.60s is not declared: CHARACTER, not activated, as IBM's compilers take it "
             "(an error there; declare it with %%DECLARE)", nm);
    pl_msg_at(pp_errline, "warning: ", m);
    s = pp_new(&pp_glob, nm);
    s->kind = PS_VAR;
    s->val = pv_char("", 0);
    s->active = 0;
    return s;
}

static int pp_is_builtin(const char *nm) {
    return strcmp(nm, "SUBSTR") == 0 || strcmp(nm, "INDEX") == 0 || strcmp(nm, "LENGTH") == 0 ||
           strcmp(nm, "COUNTER") == 0 || strcmp(nm, "COMPILETIME") == 0 || strcmp(nm, "PARMSET") == 0;
}

/* --- sources and their tokens -------------------------------------- */

typedef struct PPSrc {
    char *s;
    int n;
    char *path;
    int fix;        /* > 0: replacement text, every line reported as this one */
    int vbase;      /* > 0: included text, its line 1's number (PL_INCL) */
    int *lm;        /* the main source's margins map, or NULL */
} PPSrc;

typedef struct {
    PPSrc *src;
    int i;          /* the cursor */
    int line;       /* lines from the source's start, 1 first */
} PPCur;

static int pc_line(PPCur *c) {
    if (c->src->fix) return c->src->fix;
    if (c->src->vbase) return c->src->vbase + c->line - 1;
    if (c->src->lm) return c->src->lm[c->line - 1];
    return c->line;
}

static void pc_seek(PPCur *c, int to) {
    int k;
    c->i = 0;
    c->line = 1;
    for (k = 0; k < to; k++)
        if (c->src->s[k] == '\n') c->line++;
    c->i = to;
}

/* a token of a preprocessor statement: T_ kinds; the text in pt_s */
static char pt_s[4096];
static int pt_n;

static void pc_skipblank(PPCur *c) {
    char *s;
    int n;
    s = c->src->s;
    n = c->src->n;
    for (;;) {
        while (c->i < n && (s[c->i] == ' ' || s[c->i] == '\t' || s[c->i] == '\r' || s[c->i] == '\n' || s[c->i] == '\f')) {
            if (s[c->i] == '\n') c->line++;
            c->i++;
        }
        if (c->i + 1 < n && s[c->i] == '/' && s[c->i + 1] == '*') {
            c->i += 2;
            while (c->i + 1 < n && !(s[c->i] == '*' && s[c->i + 1] == '/')) {
                if (s[c->i] == '\n') c->line++;
                c->i++;
            }
            c->i = c->i + 2 <= n ? c->i + 2 : n;
            continue;
        }
        break;
    }
}

/* Punctuation is classed through PLI_LEX_KEY, as the lexer classes it:
 * on MVS (pli370) it maps the source's EBCDIC to ASCII, where the bar
 * and the not sign are not the bytes the C compiler gives '|' and '^'.
 * The text itself -- names, strings -- is kept as its own bytes. */
#ifndef PLI_LEX_KEY
#define PLI_LEX_KEY(c) (c)
#endif
#define PT_KEY(j) PLI_LEX_KEY((unsigned char)s[j])
/* PLI_LEX_KEY's values are ASCII codes (the lexer's tables are ASCII),
 * so they are compared with ASCII codes, never with character constants:
 * under cc370 ';' is X'5E', and the key of a semicolon is 0x3B */
#define PK_EXCL   0x21  /* ! */
#define PK_PCT    0x25  /* % */
#define PK_AND    0x26  /* & */
#define PK_LP     0x28  /* ( */
#define PK_RP     0x29  /* ) */
#define PK_STAR   0x2A  /* * */
#define PK_PLUS   0x2B  /* + */
#define PK_COMMA  0x2C  /* , */
#define PK_MINUS  0x2D  /* - */
#define PK_DOT    0x2E  /* . */
#define PK_SLASH  0x2F  /* / */
#define PK_COLON  0x3A  /* : */
#define PK_SEMI   0x3B  /* ; */
#define PK_LT     0x3C  /* < */
#define PK_EQ     0x3D  /* = */
#define PK_GT     0x3E  /* > */
#define PK_CARET  0x5E  /* ^ */
#define PK_BAR    0x7C  /* | */
#define PK_TILDE  0x7E  /* ~ */

static int pt_next(PPCur *c) {
    char *s;
    int n;
    int ch;
    s = c->src->s;
    n = c->src->n;
    pc_skipblank(c);
    pp_errline = pc_line(c);
    pt_n = 0;
    pt_s[0] = 0;
    if (c->i >= n) return T_EOF;
    ch = (unsigned char)s[c->i];
    if (pp_idstart(ch)) {
        while (c->i < n && pp_idchar((unsigned char)s[c->i])) {
            if (pt_n < (int)sizeof(pt_s) - 1) pt_s[pt_n++] = (char)toupper((unsigned char)s[c->i]);
            c->i++;
        }
        pt_s[pt_n] = 0;
        return T_ID;
    }
    if (isdigit(ch)) {
        while (c->i < n && isdigit((unsigned char)s[c->i])) {
            if (pt_n < (int)sizeof(pt_s) - 1) pt_s[pt_n++] = s[c->i];
            c->i++;
        }
        pt_s[pt_n] = 0;
        return T_NUM;
    }
    if (ch == '\'') {
        c->i++;
        for (;;) {
            if (c->i >= n) { pp_err("a string is not closed"); break; }
            if (s[c->i] == '\'') {
                if (c->i + 1 < n && s[c->i + 1] == '\'') { if (pt_n < (int)sizeof(pt_s) - 1) pt_s[pt_n++] = '\''; c->i += 2; continue; }
                c->i++;
                break;
            }
            if (s[c->i] == '\n') c->line++;
            if (pt_n < (int)sizeof(pt_s) - 1) pt_s[pt_n++] = s[c->i];
            c->i++;
        }
        pt_s[pt_n] = 0;
        if (c->i < n && (s[c->i] == 'B' || s[c->i] == 'b') && !(c->i + 1 < n && pp_idchar((unsigned char)s[c->i + 1]))) {
            c->i++;
            return T_BSTR;
        }
        return T_STR;
    }
    c->i++;
    switch (PLI_LEX_KEY(ch)) {
    case PK_LP: return T_LP;
    case PK_RP: return T_RP;
    case PK_COMMA: return T_COMMA;
    case PK_SEMI: return T_SEMI;
    case PK_COLON: return T_COLON;
    case PK_DOT: return T_DOT;
    case PK_EQ: return T_EQ;
    case PK_PLUS: return T_PLUS;
    case PK_MINUS: return T_MINUS;
    case PK_PCT: return T_PCT;
    case PK_AND: return T_AND;
    case PK_STAR:
        if (c->i < n && PT_KEY(c->i) == PK_STAR) { c->i++; return T_POWER; }
        return T_STAR;
    case PK_SLASH: return T_SLASH;
    case PK_LT:
        if (c->i < n && PT_KEY(c->i) == PK_EQ) { c->i++; return T_LE; }
        return T_LT;
    case PK_GT:
        if (c->i < n && PT_KEY(c->i) == PK_EQ) { c->i++; return T_GE; }
        return T_GT;
    case PK_BAR: case PK_EXCL:
        if (c->i < n && (PT_KEY(c->i) == PK_BAR || PT_KEY(c->i) == PK_EXCL)) { c->i++; return T_CAT; }
        return T_OR;
    case PK_CARET: case PK_TILDE:
        goto not;
    case 0xC2:
        if (c->i < n && (unsigned char)s[c->i] == 0xAC) { c->i++; goto not; }
        if (c->i < n && (unsigned char)s[c->i] == 0xA6) {
            c->i++;
            if (c->i + 1 < n && (unsigned char)s[c->i] == 0xC2 && (unsigned char)s[c->i + 1] == 0xA6) { c->i += 2; return T_CAT; }
            return T_OR;
        }
        break;
    }
    pp_err("a character the preprocessor does not take");
    return T_SEMI;
not:
    if (c->i < n && PT_KEY(c->i) == PK_EQ) { c->i++; return T_NE; }
    if (c->i < n && PT_KEY(c->i) == PK_LT) { c->i++; return T_NLT; }
    if (c->i < n && PT_KEY(c->i) == PK_GT) { c->i++; return T_NGT; }
    return T_NOT;
}

static int pt_peek(PPCur *c) {
    PPCur save;
    int k;
    char ss[4096];
    int sn;
    save = *c;
    memcpy(ss, pt_s, sizeof(ss));
    sn = pt_n;
    k = pt_next(c);
    *c = save;
    memcpy(pt_s, ss, sizeof(ss));
    pt_n = sn;
    return k;
}

/* the next token is ID nm: take it */
static int pt_take_id(PPCur *c, const char *nm) {
    PPCur save;
    save = *c;
    if (pt_next(c) == T_ID && strcmp(pt_s, nm) == 0) return 1;
    *c = save;
    return 0;
}

static int pt_take(PPCur *c, int k) {
    PPCur save;
    save = *c;
    if (pt_next(c) == k) return 1;
    *c = save;
    return 0;
}

/* to the statement's ; (strings and parentheses passed) */
static void pt_skip_stmt(PPCur *c) {
    int k;
    for (;;) {
        k = pt_next(c);
        if (k == T_SEMI || k == T_EOF) return;
    }
}

/* --- execution state ----------------------------------------------- */

#define PP_MAXDO 64

typedef struct {
    int body;       /* the cursor at the group's first statement */
    int bline;
    int end;        /* after its END statement */
    int iter;
    PPSym *var;
    long to;
    long by;
    int hasto;
    int hasby;      /* DO I = 1; -- neither: once */
    int skip_else;  /* THEN units ending with this group: as many ELSEs
                       are passed after its END */
} PPDo;

typedef struct {
    PPCur cur;
    int pct;        /* statements begin with % and text is between */
    PPFrame *fr;
    PPDo d[PP_MAXDO];
    int nd;
    int returned;
    PVal result;
    int depth;      /* of procedure calls */
    int lo;         /* a procedure's body: its labels are in [lo, hi) */
    int hi;
} PPCtx;

static PPOut *pp_out;   /* where text goes */
static int pp_counter;

#define PX_NORMAL 0
#define PX_JUMP 1       /* the cursor is set: carry on from it */
#define PX_RETURN 2

static void pp_text(PPCur *c, PPOut *o, int pct, int depth, PPCtx *x);
static int pp_stmt(PPCtx *x, int then_unit);
static PVal pp_expr(PPCtx *x);
static PVal pp_call(PPSym *p, PVal *args, PPSym **refs, int na, int depth);

static PPSym *pp_lookup(PPCtx *x, const char *nm) {
    PPSym *s;
    if (x && x->fr) {
        s = pp_find(x->fr->locals, nm);
        if (s) return s->ref ? s->ref : s;
    }
    return pp_find(pp_glob, nm);
}

/* --- expressions ---------------------------------------------------- */

static PVal pp_builtin(const char *nm, PVal *a, int na) {
    char m[200];
    if (strcmp(nm, "LENGTH") == 0) {
        if (na != 1) { pp_err("LENGTH takes one argument"); return pv_fixed(0); }
        a[0] = pv_tochar(a[0]);
        return pv_fixed(a[0].n);
    }
    if (strcmp(nm, "INDEX") == 0) {
        char *p;
        if (na != 2) { pp_err("INDEX takes two arguments"); return pv_fixed(0); }
        a[0] = pv_tochar(a[0]);
        a[1] = pv_tochar(a[1]);
        if (a[1].n == 0) return pv_fixed(0);
        for (p = a[0].s; p + a[1].n <= a[0].s + a[0].n; p++)
            if (memcmp(p, a[1].s, (size_t)a[1].n) == 0) return pv_fixed((long)(p - a[0].s) + 1);
        return pv_fixed(0);
    }
    if (strcmp(nm, "SUBSTR") == 0) {
        long i;
        long j;
        if (na != 2 && na != 3) { pp_err("SUBSTR takes two arguments or three"); return pv_char("", 0); }
        a[0] = pv_tochar(a[0]);
        i = pv_tofixed(a[1]);
        j = na == 3 ? pv_tofixed(a[2]) : a[0].n - i + 1;
        if (i < 1 || j < 0 || i - 1 + j > a[0].n) {
            snprintf(m, sizeof(m), "SUBSTR(string of %d, %ld, %ld) is outside the string", a[0].n, i, j);
            pp_err(m);
            return pv_char("", 0);
        }
        return pv_char(a[0].s + i - 1, (int)j);
    }
    if (strcmp(nm, "COUNTER") == 0) {
        char b[16];
        pp_counter++;
        snprintf(b, sizeof(b), "%05d", pp_counter % 100000);
        return pv_char(b, 5);
    }
    if (strcmp(nm, "COMPILETIME") == 0) {
        char b[32];
        time_t t;
        struct tm *tm;
        static const char *mon[12] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
        t = time(NULL);
        tm = localtime(&t);
        snprintf(b, sizeof(b), "%2d %s %02d %02d.%02d.%02d", tm->tm_mday, mon[tm->tm_mon], tm->tm_year % 100,
                 tm->tm_hour, tm->tm_min, tm->tm_sec);
        return pv_char(b, 18);
    }
    /* PARMSET: no compile-time PARM here */
    return pv_bit("0", 1);
}

/* (e, e, ...) after a name in a preprocessor expression */
static int pp_args(PPCtx *x, PVal *a, PPSym **refs) {
    int na;
    na = 0;
    if (!pt_take(&x->cur, T_LP)) return 0;
    if (pt_take(&x->cur, T_RP)) return 0;
    for (;;) {
        PVal v;
        PPSym *ref;
        PPCur save;
        /* a variable alone is passed itself (by reference), as PL/I
         * passes a variable whose attributes match; else a dummy */
        ref = NULL;
        save = x->cur;
        if (pt_next(&x->cur) == T_ID) {
            PPSym *s;
            s = pp_lookup(x, pt_s);
            if (s && s->kind == PS_VAR) {
                int k;
                k = pt_peek(&x->cur);
                if (k == T_COMMA || k == T_RP) ref = s;
            }
        }
        x->cur = save;
        v = pp_expr(x);
        if (na < PP_MAXPARM) { refs[na] = ref; a[na++] = v; }
        if (pt_take(&x->cur, T_COMMA)) continue;
        if (!pt_take(&x->cur, T_RP)) pp_err("expected , or ) in the argument list");
        break;
    }
    return na;
}

static PVal pp_primary(PPCtx *x) {
    int k;
    PVal a[PP_MAXPARM];
    PPSym *refs[PP_MAXPARM];
    char m[160];
    k = pt_next(&x->cur);
    if (k == T_NUM) return pv_fixed(atol(pt_s));
    if (k == T_STR) return pv_char(pt_s, pt_n);
    if (k == T_BSTR) return pv_bit(pt_s, pt_n);
    if (k == T_LP) {
        PVal v;
        v = pp_expr(x);
        if (!pt_take(&x->cur, T_RP)) pp_err("expected )");
        return v;
    }
    if (k == T_ID) {
        char nm[256];
        PPSym *s;
        int na;
        snprintf(nm, sizeof(nm), "%s", pt_s);
        s = pp_lookup(x, nm);
        if (s && s->kind == PS_VAR) return s->kind == PS_VAR && s->val.t == PV_FIXED ? s->val : pv_char(s->val.s ? s->val.s : "", s->val.n);
        if (s && (s->kind == PS_PROC || s->kind == PS_ENTRY)) {
            na = pp_args(x, a, refs);
            if (s->kind == PS_ENTRY) {
                snprintf(m, sizeof(m), "%.60s is declared ENTRY and no %%PROCEDURE of that name has been seen", nm);
                pp_err(m);
                return pv_char("", 0);
            }
            return pp_call(s, a, refs, na, x->depth);
        }
        if ((!s || s->kind == PS_BUILTIN) && pp_is_builtin(nm)) {
            na = pp_args(x, a, refs);
            return pp_builtin(nm, a, na);
        }
        if (!s && pt_peek(&x->cur) != T_LP) {
            /* --strict: refused there */
            s = pp_implicit(nm, " or procedure");
            return s ? s->val : pv_char("", 0);
        }
        snprintf(m, sizeof(m), "%.60s is not a preprocessor variable or procedure (declare it with %%DECLARE)", nm);
        pp_err(m);
        return pv_char("", 0);
    }
    pp_err("expected a preprocessor expression");
    return pv_fixed(0);
}

static PVal pp_prefix(PPCtx *x) {
    PPCur save;
    int k;
    save = x->cur;
    k = pt_next(&x->cur);
    if (k == T_PLUS) return pv_fixed(pv_tofixed(pp_prefix(x)));
    if (k == T_MINUS) return pv_fixed(-pv_tofixed(pp_prefix(x)));
    if (k == T_NOT) {
        PVal v;
        int i;
        v = pp_prefix(x);
        if (v.t != PV_BIT) v = pv_bit(pv_true(v) ? "1" : "0", 1);
        v = pv_bit(v.s, v.n);
        for (i = 0; i < v.n; i++) v.s[i] = v.s[i] == '1' ? '0' : '1';
        return v;
    }
    x->cur = save;
    return pp_primary(x);
}

static PVal pp_mul(PPCtx *x) {
    PVal a;
    a = pp_prefix(x);
    for (;;) {
        PPCur save;
        int k;
        long l;
        long r;
        save = x->cur;
        k = pt_next(&x->cur);
        if (k == T_POWER) { pp_err("** is not a preprocessor operator"); k = T_STAR; }
        if (k != T_STAR && k != T_SLASH) { x->cur = save; return a; }
        l = pv_tofixed(a);
        r = pv_tofixed(pp_prefix(x));
        if (k == T_SLASH && r == 0) { pp_err("division by zero in a preprocessor expression (ZERODIVIDE)"); r = 1; }
        a = pv_fixed(k == T_STAR ? l * r : l / r);
    }
}

static PVal pp_add(PPCtx *x) {
    PVal a;
    a = pp_mul(x);
    for (;;) {
        PPCur save;
        int k;
        long r;
        save = x->cur;
        k = pt_next(&x->cur);
        if (k != T_PLUS && k != T_MINUS) { x->cur = save; return a; }
        r = pv_tofixed(pp_mul(x));
        a = pv_fixed(k == T_PLUS ? pv_tofixed(a) + r : pv_tofixed(a) - r);
    }
}

static PVal pp_cat(PPCtx *x) {
    PVal a;
    a = pp_add(x);
    for (;;) {
        PPCur save;
        PVal b;
        PVal r;
        int bit;
        save = x->cur;
        if (pt_next(&x->cur) != T_CAT) { x->cur = save; return a; }
        b = pp_add(x);
        bit = a.t == PV_BIT && b.t == PV_BIT;
        if (!bit) { a = pv_tochar(a); b = pv_tochar(b); }
        r = pv_char("", 0);
        r.s = realloc(r.s, (size_t)(a.n + b.n) + 1);
        memcpy(r.s, a.s, (size_t)a.n);
        memcpy(r.s + a.n, b.s, (size_t)b.n);
        r.n = a.n + b.n;
        r.s[r.n] = 0;
        r.t = bit ? PV_BIT : PV_CHAR;
        a = r;
    }
}

static int pv_compare(PVal a, PVal b) {
    if (a.t == PV_FIXED || b.t == PV_FIXED) {
        long l;
        long r;
        l = pv_tofixed(a);
        r = pv_tofixed(b);
        return l < r ? -1 : l > r;
    }
    {
        int n;
        int i;
        int pad;
        pad = a.t == PV_BIT && b.t == PV_BIT ? '0' : ' ';
        n = a.n > b.n ? a.n : b.n;
        for (i = 0; i < n; i++) {
            int ca;
            int cb;
            ca = i < a.n ? (unsigned char)a.s[i] : pad;
            cb = i < b.n ? (unsigned char)b.s[i] : pad;
            if (ca != cb) return ca < cb ? -1 : 1;
        }
        return 0;
    }
}

static PVal pp_cmp(PPCtx *x) {
    PVal a;
    a = pp_cat(x);
    for (;;) {
        PPCur save;
        int k;
        int c;
        int r;
        save = x->cur;
        k = pt_next(&x->cur);
        if (k != T_EQ && k != T_NE && k != T_LT && k != T_GT && k != T_LE && k != T_GE && k != T_NLT && k != T_NGT) {
            x->cur = save;
            return a;
        }
        c = pv_compare(a, pp_cat(x));
        r = k == T_EQ ? c == 0 : k == T_NE ? c != 0 : k == T_LT ? c < 0 : k == T_GT ? c > 0 :
            k == T_LE || k == T_NGT ? c <= 0 : c >= 0;
        a = pv_bit(r ? "1" : "0", 1);
    }
}

/* op 1 is &, 0 is |, 2 is exclusive or (infix ^, as in a statement) */
static PVal pv_logic(PVal a, PVal b, int op) {
    PVal r;
    int n;
    int i;
    if (a.t != PV_BIT) a = pv_bit(pv_true(a) ? "1" : "0", 1);
    if (b.t != PV_BIT) b = pv_bit(pv_true(b) ? "1" : "0", 1);
    n = a.n > b.n ? a.n : b.n;
    r = pv_bit("", 0);
    r.s = realloc(r.s, (size_t)n + 1);
    for (i = 0; i < n; i++) {
        int x;
        int y;
        int z;
        x = i < a.n && a.s[i] == '1';
        y = i < b.n && b.s[i] == '1';
        z = op == 2 ? x != y : op ? x && y : x || y;
        r.s[i] = (char)(z ? '1' : '0');
    }
    r.s[n] = 0;
    r.n = n;
    return r;
}

static PVal pp_and(PPCtx *x) {
    PVal a;
    a = pp_cmp(x);
    for (;;) {
        PPCur save;
        save = x->cur;
        if (pt_next(&x->cur) != T_AND) { x->cur = save; return a; }
        a = pv_logic(a, pp_cmp(x), 1);
    }
}

/* | and infix ^, one precedence.  A ^ before a term is prefix, in pp_prefix. */
static PVal pp_expr(PPCtx *x) {
    PVal a;
    a = pp_and(x);
    for (;;) {
        PPCur save;
        int k;
        save = x->cur;
        k = pt_next(&x->cur);
        if (k != T_OR && k != T_NOT) { x->cur = save; return a; }
        a = pv_logic(a, pp_and(x), k == T_NOT ? 2 : 0);
    }
}

/* --- statements ------------------------------------------------------ */

static void pp_assign(PPSym *s, PVal v) {
    if (s->val.t == PV_FIXED) s->val = pv_fixed(pv_tofixed(v));
    else s->val = pv_tochar(v);
}

/* skip a unit -- a statement or a DO group, or IF with its clauses --
 * from just after its % (pct) or its start */
static void pp_skip_unit(PPCtx *x);

/* the cursor at a statement; in pct mode a % first */
static void pp_skip_pct(PPCtx *x) {
    if (x->pct) {
        if (!pt_take(&x->cur, T_PCT)) pp_err("expected % before a statement of the %IF");
    }
}

static void pp_skip_labels(PPCtx *x) {
    for (;;) {
        PPCur save;
        save = x->cur;
        if (pt_next(&x->cur) == T_ID && pt_take(&x->cur, T_COLON)) continue;
        x->cur = save;
        return;
    }
}

/* after a DO statement: to after its END, nested groups counted */
static void pp_skip_group(PPCtx *x) {
    int depth;
    depth = 1;
    for (;;) {
        int k;
        if (x->pct) {
            /* the text between is passed; only % statements count */
            char *s;
            int n;
            s = x->cur.src->s;
            n = x->cur.src->n;
            while (x->cur.i < n && s[x->cur.i] != '%') {
                char ch;
                ch = s[x->cur.i];
                if (ch == '\'') { pt_next(&x->cur); continue; }
                if (ch == '/' && x->cur.i + 1 < n && s[x->cur.i + 1] == '*') { pc_skipblank(&x->cur); continue; }
                if (ch == '\n') x->cur.line++;
                x->cur.i++;
            }
            if (x->cur.i >= n) { pp_err("no %END for this %DO"); return; }
            x->cur.i++;
            pp_skip_labels(x);
        } else {
            pp_skip_labels(x);
        }
        {
            PPCur save;
            save = x->cur;
            k = pt_next(&x->cur);
            if (k == T_EOF) { pp_err("no END for this DO"); return; }
            if (k == T_ID && strcmp(pt_s, "DO") == 0) { depth++; pt_skip_stmt(&x->cur); continue; }
            if (k == T_ID && strcmp(pt_s, "END") == 0) {
                pt_skip_stmt(&x->cur);
                if (--depth == 0) return;
                continue;
            }
            if (k == T_ID && strcmp(pt_s, "IF") == 0) {
                /* IF e THEN: the units after it are statements of their own */
                for (;;) {
                    k = pt_next(&x->cur);
                    if (k == T_EOF) return;
                    if (k == T_ID && strcmp(pt_s, "THEN") == 0) break;
                }
                continue;
            }
            if (k == T_ID && strcmp(pt_s, "ELSE") == 0) continue;
            if (k == T_ID && strcmp(pt_s, "THEN") == 0) continue;
            x->cur = save;
            pt_skip_stmt(&x->cur);
        }
    }
}

static void pp_skip_unit(PPCtx *x) {
    int k;
    PPCur save;
    pp_skip_pct(x);
    pp_skip_labels(x);
    save = x->cur;
    k = pt_next(&x->cur);
    if (k == T_ID && strcmp(pt_s, "DO") == 0) {
        pt_skip_stmt(&x->cur);
        pp_skip_group(x);
        return;
    }
    if (k == T_ID && strcmp(pt_s, "IF") == 0) {
        for (;;) {
            k = pt_next(&x->cur);
            if (k == T_EOF) return;
            if (x->pct && k == T_PCT && pt_take_id(&x->cur, "THEN")) break;
            if (!x->pct && k == T_ID && strcmp(pt_s, "THEN") == 0) break;
        }
        pp_skip_unit(x);
        save = x->cur;
        if (x->pct ? pt_take(&x->cur, T_PCT) && pt_take_id(&x->cur, "ELSE") : pt_take_id(&x->cur, "ELSE"))
            pp_skip_unit(x);
        else
            x->cur = save;
        return;
    }
    x->cur = save;
    pt_skip_stmt(&x->cur);
}

/* %ELSE after a THEN unit that ran: pass it */
static void pp_pass_else(PPCtx *x) {
    PPCur save;
    save = x->cur;
    if (x->pct ? pt_take(&x->cur, T_PCT) && pt_take_id(&x->cur, "ELSE") : pt_take_id(&x->cur, "ELSE"))
        pp_skip_unit(x);
    else
        x->cur = save;
}

/* the label's statement in this source; -1 if none.  pct: % label: */
static int pp_find_label(PPCtx *x, const char *lab, int from, int to) {
    PPCur c;
    int prev;
    c.src = x->cur.src;
    c.i = from;
    c.line = 1;
    prev = T_SEMI;
    while (c.i < to) {
        int k;
        if (x->pct) {
            char *s;
            s = c.src->s;
            if (s[c.i] == '\'' ) { pt_next(&c); continue; }
            if (s[c.i] == '/' && c.i + 1 < to && s[c.i + 1] == '*') { pc_skipblank(&c); continue; }
            if (s[c.i] != '%') { c.i++; continue; }
            c.i++;
            for (;;) {
                PPCur save;
                save = c;
                k = pt_next(&c);
                if (k == T_ID) {
                    char nm[256];
                    snprintf(nm, sizeof(nm), "%s", pt_s);
                    if (pt_take(&c, T_COLON)) {
                        if (strcmp(nm, lab) == 0) return c.i;
                        continue;
                    }
                }
                c = save;
                break;
            }
            continue;
        }
        k = pt_next(&c);
        if (k == T_EOF) break;
        if (k == T_ID && (prev == T_SEMI || prev == T_COLON)) {
            char nm[256];
            snprintf(nm, sizeof(nm), "%s", pt_s);
            if (pt_take(&c, T_COLON)) {
                if (strcmp(nm, lab) == 0) return c.i;
                prev = T_COLON;
                continue;
            }
        }
        prev = k;
    }
    return -1;
}

static int pp_attr_type(PPCur *c, int *kind) {
    /* CHARACTER, FIXED, ENTRY [(...)] [RETURNS(...)], BUILTIN */
    int t;
    t = 0;
    for (;;) {
        PPCur save;
        save = *c;
        if (pt_next(c) != T_ID) { *c = save; return t; }
        if (strcmp(pt_s, "CHARACTER") == 0 || strcmp(pt_s, "CHAR") == 0) { t = PV_CHAR; *kind = PS_VAR; }
        else if (strcmp(pt_s, "FIXED") == 0) { t = PV_FIXED; *kind = PS_VAR; }
        else if (strcmp(pt_s, "BUILTIN") == 0) *kind = PS_BUILTIN;
        else if (strcmp(pt_s, "ENTRY") == 0 || strcmp(pt_s, "RETURNS") == 0) {
            if (strcmp(pt_s, "ENTRY") == 0) *kind = PS_ENTRY;
            if (pt_take(c, T_LP)) {
                int depth;
                depth = 1;
                while (depth > 0) {
                    int k;
                    k = pt_next(c);
                    if (k == T_EOF) return t;
                    if (k == T_LP) depth++;
                    if (k == T_RP) depth--;
                }
            }
        } else {
            char m[160];
            snprintf(m, sizeof(m), "%.60s is not a preprocessor attribute: CHARACTER, FIXED, ENTRY or BUILTIN", pt_s);
            pp_err(m);
        }
    }
}

static void pp_declare(PPCtx *x) {
    for (;;) {
        char names[PP_MAXPARM][256];
        int nn;
        int kind;
        int t;
        int i;
        int k;
        nn = 0;
        if (pt_take(&x->cur, T_LP)) {
            for (;;) {
                if (pt_next(&x->cur) != T_ID) { pp_err("expected a name in %DECLARE"); pt_skip_stmt(&x->cur); return; }
                if (nn < PP_MAXPARM) snprintf(names[nn++], 256, "%s", pt_s);
                if (pt_take(&x->cur, T_COMMA)) continue;
                if (!pt_take(&x->cur, T_RP)) { pp_err("expected , or ) in %DECLARE"); pt_skip_stmt(&x->cur); return; }
                break;
            }
        } else {
            if (pt_next(&x->cur) != T_ID) { pp_err("expected a name in %DECLARE"); pt_skip_stmt(&x->cur); return; }
            snprintf(names[nn++], 256, "%s", pt_s);
        }
        kind = 0;
        t = pp_attr_type(&x->cur, &kind);
        if (!kind) { pp_err("a preprocessor name is declared CHARACTER, FIXED, ENTRY or BUILTIN"); kind = PS_VAR; t = PV_CHAR; }
        for (i = 0; i < nn; i++) {
            PPSym *s;
            PPSym **list;
            list = x->fr ? &x->fr->locals : &pp_glob;
            s = pp_find(*list, names[i]);
            if (!s) {
                s = pp_new(list, names[i]);
                s->val = t == PV_FIXED ? pv_fixed(0) : pv_char("", 0);
                s->kind = kind;
            } else if (kind == PS_VAR && s->ref) {
                /* a parameter passed a variable: that variable if its
                 * type is the parameter's, else a dummy of its value */
                if (s->ref->val.t == t) continue;
                s->val = s->ref->val;
                s->ref = NULL;
            } else if (kind == PS_VAR) {
                /* a parameter's type, or a name declared again */
                if (s->kind != PS_VAR) s->val = pv_char("", 0);
                s->kind = PS_VAR;
            } else if (!(kind == PS_ENTRY && s->kind == PS_PROC)) s->kind = kind;
            if (kind == PS_VAR) s->val = t == PV_FIXED ? pv_fixed(pv_tofixed(s->val)) : pv_tochar(s->val);
            if (!x->fr) { s->active = 1; s->rescan = 1; }
        }
        k = pt_next(&x->cur);
        if (k == T_COMMA) continue;
        if (k != T_SEMI) { pp_err("expected , or ; in %DECLARE"); pt_skip_stmt(&x->cur); }
        return;
    }
}

static void pp_activate(PPCtx *x, int on) {
    for (;;) {
        PPSym *s;
        int k;
        if (pt_next(&x->cur) != T_ID) { pp_err("expected a name to activate or deactivate"); pt_skip_stmt(&x->cur); return; }
        s = pp_find(pp_glob, pt_s);
        if (!s) {
            s = pp_new(&pp_glob, pt_s);
            s->kind = pp_is_builtin(pt_s) ? PS_BUILTIN : PS_ENTRY;
            s->val = pv_char("", 0);
        }
        s->active = on;
        k = pt_next(&x->cur);
        if (on && k == T_ID && (strcmp(pt_s, "RESCAN") == 0 || strcmp(pt_s, "NORESCAN") == 0 || strcmp(pt_s, "SCAN") == 0)) {
            s->rescan = strcmp(pt_s, "NORESCAN") != 0;
            k = pt_next(&x->cur);
        }
        if (k == T_COMMA) continue;
        if (k != T_SEMI) { pp_err("expected , or ; in %ACTIVATE or %DEACTIVATE"); pt_skip_stmt(&x->cur); }
        return;
    }
}

/* %name: PROCEDURE ...;  ...  %END [name]; -- recorded, and passed */
static void pp_procedure(PPCtx *x, const char *name) {
    PPSym *s;
    int k;
    char m[200];
    s = pp_find(pp_glob, name);
    if (!s) { s = pp_new(&pp_glob, name); s->active = 0; }
    s->kind = PS_PROC;
    s->np = 0;
    s->ret = PV_CHAR;
    s->stmt = 0;
    if (pt_take(&x->cur, T_LP)) {
        for (;;) {
            if (pt_next(&x->cur) != T_ID) { pp_err("expected a parameter's name"); break; }
            if (s->np < PP_MAXPARM) s->parm[s->np++] = pl_save(pt_s, pt_n);
            if (pt_take(&x->cur, T_COMMA)) continue;
            if (!pt_take(&x->cur, T_RP)) pp_err("expected , or ) after a parameter");
            break;
        }
    }
    for (;;) {
        k = pt_next(&x->cur);
        if (k == T_SEMI || k == T_EOF) break;
        if (k == T_ID && strcmp(pt_s, "STATEMENT") == 0) s->stmt = 1;
        else if (k == T_ID && strcmp(pt_s, "RETURNS") == 0) {
            if (pt_take(&x->cur, T_LP)) {
                if (pt_next(&x->cur) == T_ID && strcmp(pt_s, "FIXED") == 0) s->ret = PV_FIXED;
                pt_take(&x->cur, T_RP);
            }
        } else {
            snprintf(m, sizeof(m), "%.60s is not an option of a preprocessor procedure", pt_s);
            pp_err(m);
        }
    }
    s->src = x->cur.src;
    s->body = x->cur.i;
    s->bline = x->cur.line;
    /* its end: the first % that is END (statements within have no %) */
    for (;;) {
        char *src;
        int n;
        src = x->cur.src->s;
        n = x->cur.src->n;
        while (x->cur.i < n && src[x->cur.i] != '%') {
            char ch;
            ch = src[x->cur.i];
            if (ch == '\'') { pt_next(&x->cur); continue; }
            if (ch == '/' && x->cur.i + 1 < n && src[x->cur.i + 1] == '*') { pc_skipblank(&x->cur); continue; }
            if (ch == '\n') x->cur.line++;
            x->cur.i++;
        }
        if (x->cur.i >= n) {
            snprintf(m, sizeof(m), "no %%END for the preprocessor procedure %.60s", name);
            pp_err(m);
            s->bend = n;
            return;
        }
        s->bend = x->cur.i;
        x->cur.i++;
        pp_skip_labels(x);
        if (pt_take_id(&x->cur, "END")) {
            pt_skip_stmt(&x->cur);
            return;
        }
        snprintf(m, sizeof(m), "a %% statement within the preprocessor procedure %.60s (its statements have none)", name);
        pp_err(m);
    }
}

static int pp_include(PPCtx *x);

static int pp_do(PPCtx *x) {
    PPDo *d;
    PPSym *v;
    if (x->nd == PP_MAXDO) { pp_err("preprocessor DO groups nest too deep"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
    d = &x->d[x->nd];
    memset(d, 0, sizeof(*d));
    if (!pt_take(&x->cur, T_SEMI)) {
        PVal m1;
        if (pt_next(&x->cur) != T_ID) { pp_err("expected ; or a variable after DO"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
        v = pp_lookup(x, pt_s);
        if (!v) v = pp_implicit(pt_s, ", to control a DO");
        if (v && v->kind != PS_VAR) {
            char m[160];
            snprintf(m, sizeof(m), "%.60s is not a preprocessor variable, to control a DO", pt_s);
            pp_err(m);
            pt_skip_stmt(&x->cur);
            return PX_NORMAL;
        }
        if (!v) { pt_skip_stmt(&x->cur); return PX_NORMAL; }     /* --strict: refused */
        if (!pt_take(&x->cur, T_EQ)) { pp_err("expected = after the DO's variable"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
        m1 = pp_expr(x);
        d->iter = 1;
        d->var = v;
        d->by = 1;
        for (;;) {
            if (pt_take_id(&x->cur, "TO")) { d->to = pv_tofixed(pp_expr(x)); d->hasto = 1; continue; }
            if (pt_take_id(&x->cur, "BY")) { d->by = pv_tofixed(pp_expr(x)); d->hasby = 1; continue; }
            break;
        }
        if (!pt_take(&x->cur, T_SEMI)) { pp_err("expected ; after the DO's specification"); pt_skip_stmt(&x->cur); }
        pp_assign(v, m1);
    }
    d->body = x->cur.i;
    d->bline = x->cur.line;
    /* its end, for a GO TO out of it and to leave it */
    {
        PPCur save;
        save = x->cur;
        pp_skip_group(x);
        d->end = x->cur.i;
        if (d->iter && d->hasto && (d->by >= 0 ? pv_tofixed(d->var->val) > d->to : pv_tofixed(d->var->val) < d->to))
            return PX_NORMAL;
        x->cur = save;
    }
    x->nd++;
    return PX_NORMAL;
}

static int pp_end(PPCtx *x) {
    PPDo *d;
    pt_skip_stmt(&x->cur);
    if (x->nd == 0) { pp_err("a preprocessor END with no DO"); return PX_NORMAL; }
    d = &x->d[x->nd - 1];
    if (d->iter) {
        long v;
        v = pv_tofixed(d->var->val) + d->by;
        pp_assign(d->var, pv_fixed(v));
        /* to the next iteration: BY with no TO is endless; a
         * specification with neither runs once */
        if (pl_nerr == 0 && (d->hasto ? (d->by >= 0 ? v <= d->to : v >= d->to) : d->hasby)) {
            x->cur.i = d->body;
            x->cur.line = d->bline;
            return PX_NORMAL;
        }
    }
    x->nd--;
    while (d->skip_else-- > 0) pp_pass_else(x);
    return PX_NORMAL;
}

static int pp_goto(PPCtx *x) {
    int at;
    char lab[256];
    char m[200];
    pt_take_id(&x->cur, "TO");
    if (pt_next(&x->cur) != T_ID) { pp_err("expected a label after GO TO"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
    snprintf(lab, sizeof(lab), "%s", pt_s);
    pt_skip_stmt(&x->cur);
    if (x->fr) at = pp_find_label(x, lab, x->lo, x->hi);
    else at = pp_find_label(x, lab, 0, x->cur.src->n);
    if (at < 0) {
        snprintf(m, sizeof(m), "%%GO TO %.60s: no such preprocessor label here", lab);
        pp_err(m);
        return PX_NORMAL;
    }
    /* after an error, never back: the program is refused already, and
     * a loop whose way out the error broke would not end */
    if (pl_nerr > 0 && at < x->cur.i) return PX_NORMAL;
    /* out of the groups it is not in */
    while (x->nd > 0 && !(at >= x->d[x->nd - 1].body && at < x->d[x->nd - 1].end)) x->nd--;
    pc_seek(&x->cur, at);
    return PX_JUMP;
}

static int pp_if(PPCtx *x) {
    PVal c;
    int r;
    c = pp_expr(x);
    if (x->pct ? !(pt_take(&x->cur, T_PCT) && pt_take_id(&x->cur, "THEN")) : !pt_take_id(&x->cur, "THEN")) {
        pp_err(x->pct ? "expected %THEN" : "expected THEN");
        pt_skip_stmt(&x->cur);
        return PX_NORMAL;
    }
    if (pv_true(c)) {
        pp_skip_pct(x);
        r = pp_stmt(x, 1);
        return r;
    }
    pp_skip_unit(x);
    {
        PPCur save;
        save = x->cur;
        if (x->pct ? pt_take(&x->cur, T_PCT) && pt_take_id(&x->cur, "ELSE") : pt_take_id(&x->cur, "ELSE")) {
            pp_skip_pct(x);
            return pp_stmt(x, 0);
        }
        x->cur = save;
    }
    return PX_NORMAL;
}

/* one statement, the cursor after its % (pct) or at it.  then_unit: it
 * is an IF's THEN unit, whose ELSE is passed when it is done */
static int pp_stmt(PPCtx *x, int then_unit) {
    int k;
    char kw[256];
    char m[300];
    int r;
    int nd0;
    PPCur start;
    nd0 = x->nd;
    for (;;) {
        start = x->cur;
        k = pt_next(&x->cur);
        if (k == T_SEMI) { r = PX_NORMAL; goto done; }
        if (k != T_ID) {
            pp_err("expected a preprocessor statement");
            x->cur = start;
            pt_skip_stmt(&x->cur);
            return PX_NORMAL;
        }
        snprintf(kw, sizeof(kw), "%s", pt_s);
        if (pt_peek(&x->cur) == T_COLON) {
            pt_next(&x->cur);
            /* a procedure, or a label on a statement */
            if (pt_take_id(&x->cur, "PROCEDURE") || pt_take_id(&x->cur, "PROC")) {
                if (x->fr || !x->pct) { pp_err("a preprocessor procedure within a procedure"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
                if (pl_strict) pp_err("%PROCEDURE is IBM's preprocessor, not Subset G (G has %INCLUDE)");
                pp_procedure(x, kw);
                return PX_NORMAL;
            }
            continue;
        }
        break;
    }
    if (pt_peek(&x->cur) == T_EQ && strcmp(kw, "IF") != 0) {
        PPSym *s;
        PVal v;
        pt_next(&x->cur);
        v = pp_expr(x);
        s = pp_lookup(x, kw);
        if (!s) s = pp_implicit(kw, "");
        if (s && s->kind != PS_VAR) {
            snprintf(m, sizeof(m), "%.60s is not a preprocessor variable (declare it with %%DECLARE)", kw);
            pp_err(m);
        } else if (s) pp_assign(s, v);
        if (!pt_take(&x->cur, T_SEMI)) { pp_err("expected ; after a preprocessor assignment"); pt_skip_stmt(&x->cur); }
        r = PX_NORMAL;
        goto done;
    }
    if (x->pct && strcmp(kw, "INCLUDE") == 0) { r = pp_include(x); goto done; }
    if (pl_strict && x->pct && strcmp(kw, "REPLACE") != 0) {
        snprintf(m, sizeof(m), "%%%.60s is IBM's preprocessor, not Subset G (G has %%INCLUDE)", kw);
        pp_err(m);
    }
    if (strcmp(kw, "DECLARE") == 0 || strcmp(kw, "DCL") == 0) { pp_declare(x); r = PX_NORMAL; goto done; }
    if (x->pct && (strcmp(kw, "ACTIVATE") == 0 || strcmp(kw, "ACT") == 0)) { pp_activate(x, 1); r = PX_NORMAL; goto done; }
    if (x->pct && (strcmp(kw, "DEACTIVATE") == 0 || strcmp(kw, "DEACT") == 0)) { pp_activate(x, 0); r = PX_NORMAL; goto done; }
    if (strcmp(kw, "IF") == 0) { r = pp_if(x); goto done; }
    if (strcmp(kw, "DO") == 0) { r = pp_do(x); goto done; }
    if (strcmp(kw, "END") == 0) return pp_end(x);
    if (strcmp(kw, "GOTO") == 0 || strcmp(kw, "GO") == 0) return pp_goto(x);
    if (!x->pct && strcmp(kw, "RETURN") == 0) {
        if (!pt_take(&x->cur, T_LP)) { pp_err("RETURN in a preprocessor procedure takes (a value)"); pt_skip_stmt(&x->cur); return PX_NORMAL; }
        x->result = pp_expr(x);
        if (!pt_take(&x->cur, T_RP) || !pt_take(&x->cur, T_SEMI)) { pp_err("expected ); after RETURN's value"); pt_skip_stmt(&x->cur); }
        x->returned = 1;
        return PX_RETURN;
    }
    if (x->pct && (strcmp(kw, "PAGE") == 0 || strcmp(kw, "SKIP") == 0 || strcmp(kw, "PRINT") == 0 ||
                   strcmp(kw, "NOPRINT") == 0 || strcmp(kw, "CONTROL") == 0 || strcmp(kw, "NOTE") == 0 ||
                   strcmp(kw, "PROCESS") == 0)) {
        pt_skip_stmt(&x->cur);
        r = PX_NORMAL;
        goto done;
    }
    if (x->pct && strcmp(kw, "REPLACE") == 0) {
        /* %REPLACE name BY constant; -- a name always replaced by the
         * constant (pli's, beyond G, before the preprocessor) */
        PPSym *s;
        char nm[256];
        char val[512];
        int vn;
        int sign;
        if (pt_next(&x->cur) != T_ID) goto badrepl;
        snprintf(nm, sizeof(nm), "%s", pt_s);
        if (!pt_take_id(&x->cur, "BY")) goto badrepl;
        sign = 0;
        k = pt_next(&x->cur);
        if (k == T_MINUS || k == T_PLUS) { sign = k == T_MINUS ? '-' : '+'; k = pt_next(&x->cur); }
        vn = 0;
        if (sign) val[vn++] = (char)sign;
        if (k == T_STR && !sign) {
            int i;
            val[vn++] = '\'';
            for (i = 0; i < pt_n && vn < (int)sizeof(val) - 4; i++) {
                if (pt_s[i] == '\'') val[vn++] = '\'';
                val[vn++] = pt_s[i];
            }
            val[vn++] = '\'';
        } else if (k == T_NUM) {
            /* the whole constant: digits, a point, an exponent */
            char *s;
            int i;
            s = x->cur.src->s;
            i = x->cur.i - pt_n;
            while (x->cur.i < x->cur.src->n && (isalnum((unsigned char)s[x->cur.i]) || s[x->cur.i] == '.' ||
                   ((s[x->cur.i] == '+' || s[x->cur.i] == '-') && (s[x->cur.i - 1] == 'E' || s[x->cur.i - 1] == 'e'))))
                x->cur.i++;
            while (i < x->cur.i && vn < (int)sizeof(val) - 1) val[vn++] = s[i++];
        } else goto badrepl;
        if (!pt_take(&x->cur, T_SEMI)) goto badrepl;
        s = pp_find(pp_glob, nm);
        if (!s) s = pp_new(&pp_glob, nm);
        s->kind = PS_VAR;
        s->val = pv_char(val, vn);
        s->active = 1;
        s->rescan = 0;
        r = PX_NORMAL;
        goto done;
    badrepl:
        pp_err("%REPLACE's value is a constant, signed or not");
        pt_skip_stmt(&x->cur);
        return PX_NORMAL;
    }
    snprintf(m, sizeof(m), x->pct ? "%%%.60s is not a preprocessor statement" : "%.60s is not a statement of a preprocessor procedure", kw);
    pp_err(m);
    pt_skip_stmt(&x->cur);
    return PX_NORMAL;
done:
    /* a THEN unit done: its ELSE passed -- or, when it began a DO group
     * (itself, or the unit of an IF within it), when that group ends */
    if (then_unit && r == PX_NORMAL) {
        if (x->nd > nd0) x->d[x->nd - 1].skip_else++;
        else pp_pass_else(x);
    }
    return r;
}

/* --- calling a procedure ------------------------------------------- */

static PVal pp_call(PPSym *p, PVal *args, PPSym **refs, int na, int depth) {
    PPCtx *x;
    PPFrame fr;
    PVal r;
    int i;
    int saveline;
    char m[200];
    saveline = pp_errline;
    if (depth > 50) {
        snprintf(m, sizeof(m), "preprocessor procedure %.60s calls itself too deep", p->name);
        pp_err(m);
        return pv_char("", 0);
    }
    fr.locals = NULL;
    for (i = 0; i < p->np; i++) {
        PPSym *s;
        s = pp_new(&fr.locals, p->parm[i]);
        s->kind = PS_VAR;
        s->val = i < na ? pv_tochar(args[i]) : pv_char("", 0);
        if (i < na && args[i].t == PV_FIXED) s->val = args[i];
        if (i < na && refs && refs[i]) s->ref = refs[i];
    }
    x = calloc(1, sizeof(PPCtx));
    if (!x) { fdputs("pli: out of memory\n", 2); exit(1); }
    x->cur.src = p->src;
    x->cur.i = p->body;
    x->cur.line = p->bline;
    x->pct = 0;
    x->fr = &fr;
    x->depth = depth + 1;
    x->lo = p->body;
    x->hi = p->bend;
    while (!x->returned) {
        PPCur save;
        save = x->cur;
        if (x->cur.i >= p->bend) break;
        pp_skip_labels(x);
        if (x->cur.i >= p->bend) break;
        (void)save;
        if (pp_stmt(x, 0) == PX_RETURN) break;
    }
    if (!x->returned) {
        snprintf(m, sizeof(m), "preprocessor procedure %.60s ended without RETURN", p->name);
        pp_err(m);
        r = pv_char("", 0);
    } else r = x->result;
    free(x);
    pp_errline = saveline;
    if (p->ret == PV_FIXED) return pv_fixed(pv_tofixed(r));
    return pv_tochar(r);
}

/* --- the text between statements -------------------------------------- */

/* a reference in text: the arguments, as text, each scanned for
 * replacement; with STATEMENT, keyword arguments and the ; that ends it */
static int pp_text_args(PPCur *c, PPSym *p, PVal *a, int depth) {
    char *s;
    int n;
    int na;
    int i;
    s = c->src->s;
    n = c->src->n;
    na = 0;
    for (i = 0; i < PP_MAXPARM; i++) a[i] = pv_char("", 0);
    for (;;) {
        PPCur save;
        int kwi;
        save = *c;
        pc_skipblank(c);
        kwi = -1;
        if (c->i < n && s[c->i] == '(' && na == 0) kwi = -2;     /* positional */
        else if (p && p->stmt && c->i < n && pp_idstart((unsigned char)s[c->i])) {
            PPCur s2;
            s2 = *c;
            if (pt_next(&s2) == T_ID) {
                int j;
                for (j = 0; j < p->np; j++)
                    if (strcmp(pt_s, p->parm[j]) == 0) break;
                if (j < p->np && pt_peek(&s2) == T_LP) { kwi = j; *c = s2; pc_skipblank(c); }
            }
        }
        if (kwi == -1) { *c = save; break; }
        /* ( arg, arg ) at this level: commas and parentheses written */
        c->i++;
        {
            int pos;
            int depthp;
            int start;
            pos = 0;
            depthp = 0;
            start = c->i;
            for (;;) {
                int ch;
                if (c->i >= n) { pp_err("an argument list is not closed"); return na; }
                ch = (unsigned char)s[c->i];
                if (ch == '\'') { PPCur t; t = *c; pt_next(&t); *c = t; continue; }
                if (ch == '/' && c->i + 1 < n && s[c->i + 1] == '*') { pc_skipblank(c); continue; }
                if (ch == '(') depthp++;
                /* a keyword argument is the whole text in its
                 * parentheses, commas and all: PARMS(A,B,C) is "A,B,C"
                 * (CBT's macros build parameter lists from it) */
                if (depthp == 0 && (ch == ')' || (ch == ',' && kwi < 0))) {
                    PPOut o;
                    PPCur sub;
                    PPSrc ss;
                    int slot;
                    po_init(&o, 0, 0);
                    ss = *c->src;
                    ss.s = s;
                    ss.n = c->i;
                    sub.src = &ss;
                    sub.i = start;
                    sub.line = c->line;
                    pp_text(&sub, &o, 0, depth + 1, NULL);
                    /* a line break within an argument is one blank */
                    {
                        int q;
                        for (q = 0; q < o.n; q++) if (o.s[q] == '\n') o.s[q] = ' ';
                    }
                    slot = kwi >= 0 ? kwi : pos;
                    if (slot < PP_MAXPARM) a[slot] = pv_char(o.s, o.n);
                    if (kwi < 0 && pos + 1 > na) na = pos + 1;
                    if (kwi >= 0 && kwi + 1 > na) na = kwi + 1;
                    free(o.s);
                    pos++;
                    c->i++;
                    start = c->i;
                    if (ch == ')') break;
                    continue;
                }
                if (ch == ')') depthp--;
                if (ch == '\n') c->line++;
                c->i++;
            }
        }
        if (!(p && p->stmt)) break;
    }
    if (na > PP_MAXPARM) {
        pp_err("a preprocessor reference with more than 64 arguments");
        na = PP_MAXPARM;
    }
    if (p && p->stmt) {
        pc_skipblank(c);
        if (c->i < n && s[c->i] == ';') c->i++;
        else pp_err("a STATEMENT procedure's reference ends with ;");
    }
    return na;
}

static void pp_replace(PPOut *o, PVal v, int rescan, int depth, PPCur *at) {
    po_putc(o, ' ');
    if (rescan) {
        PPSrc ss;
        PPCur sub;
        v = pv_tochar(v);
        memset(&ss, 0, sizeof(ss));
        ss.s = v.s;
        ss.n = v.n;
        ss.fix = pc_line(at);
        sub.src = &ss;
        sub.i = 0;
        sub.line = 1;
        pp_text(&sub, o, 0, depth + 1, NULL);
    } else {
        v = pv_tochar(v);
        po_puts(o, v.s, v.n);
    }
    po_putc(o, ' ');
}

/* text from the cursor to the source's end: names replaced, and in pct
 * mode the % statements done.  x is the statements' context (pct) */
static void pp_text(PPCur *c, PPOut *o, int pct, int depth, PPCtx *x) {
    char *s;
    int n;
    if (depth > 100) { pp_err("replacement goes on and on (a name whose value holds it?)"); return; }
    s = c->src->s;
    n = c->src->n;
    while (c->i < n) {
        int ch;
        ch = (unsigned char)s[c->i];
        if (ch == '\n') {
            c->line++;
            c->i++;
            po_nl(o, pc_line(c));
            continue;
        }
        if (ch == '/' && c->i + 1 < n && s[c->i + 1] == '*') {
            int b;
            b = c->i;
            c->i += 2;
            while (c->i + 1 < n && !(s[c->i] == '*' && s[c->i + 1] == '/')) c->i++;
            c->i = c->i + 2 <= n ? c->i + 2 : n;
            /* the comment as written, its line breaks in the map */
            while (b < c->i) {
                if (s[b] == '\n') { c->line++; po_nl(o, pc_line(c)); }
                else po_putc(o, s[b]);
                b++;
            }
            continue;
        }
        if (ch == '\'') {
            int b;
            b = c->i;
            c->i++;
            while (c->i < n) {
                if (s[c->i] == '\'') {
                    if (c->i + 1 < n && s[c->i + 1] == '\'') { c->i += 2; continue; }
                    c->i++;
                    break;
                }
                c->i++;
            }
            /* a suffix (B, X, ...) is the string's own */
            while (c->i < n && pp_idchar((unsigned char)s[c->i])) c->i++;
            while (b < c->i) {
                if (s[b] == '\n') { c->line++; po_nl(o, pc_line(c)); }
                else po_putc(o, s[b]);
                b++;
            }
            continue;
        }
        if (isdigit(ch)) {
            int b;
            b = c->i;
            while (c->i < n && (pp_idchar((unsigned char)s[c->i]) || s[c->i] == '.' ||
                   ((s[c->i] == '+' || s[c->i] == '-') && (s[c->i - 1] == 'E' || s[c->i - 1] == 'e'))))
                c->i++;
            po_puts(o, s + b, c->i - b);
            continue;
        }
        if (pp_idstart(ch)) {
            int b;
            char nm[256];
            int k;
            PPSym *sym;
            b = c->i;
            k = 0;
            while (c->i < n && pp_idchar((unsigned char)s[c->i])) {
                if (k < 255) nm[k++] = (char)toupper((unsigned char)s[c->i]);
                c->i++;
            }
            nm[k] = 0;
            sym = pp_find(pp_glob, nm);
            if (sym && sym->active) {
                pp_errline = pc_line(c);
                if (sym->kind == PS_VAR) { pp_replace(o, sym->val, sym->rescan, depth, c); continue; }
                if (sym->kind == PS_PROC || (sym->kind == PS_BUILTIN && pp_is_builtin(nm))) {
                    PVal a[PP_MAXPARM];
                    int na;
                    PVal r;
                    PPSym *pr;
                    pr = sym->kind == PS_PROC ? sym : NULL;
                    na = pp_text_args(c, pr, a, depth);
                    if (pr) {
                        int i;
                        /* to the parameters' types: done by their DECLAREs */
                        for (i = 0; i < na; i++) a[i] = pv_tochar(a[i]);
                        r = pp_call(pr, a, NULL, na, depth);
                    } else r = pp_builtin(nm, a, na);
                    pp_replace(o, r, sym->rescan, depth, c);
                    continue;
                }
                if (sym->kind == PS_ENTRY) {
                    char m[200];
                    snprintf(m, sizeof(m), "%.60s is active and no %%PROCEDURE of that name has been seen", nm);
                    pp_err(m);
                }
            }
            po_puts(o, s + b, c->i - b);
            continue;
        }
        if (ch == '%' && pct) {
            int r;
            c->i++;
            x->cur = *c;
            r = pp_stmt(x, 0);
            while (r == PX_JUMP) r = pp_stmt(x, 0);
            *c = x->cur;
            continue;
        }
        po_putc(o, ch);
        c->i++;
    }
}

/* the statements and text of one source: the main one or included */
static void pp_source(PPSrc *src, int depth) {
    PPCtx *x;
    PPCur c;
    x = calloc(1, sizeof(PPCtx));
    if (!x) { fdputs("pli: out of memory\n", 2); exit(1); }
    x->pct = 1;
    x->depth = depth;
    c.src = src;
    c.i = 0;
    c.line = 1;
    x->cur = c;
    pp_text(&c, pp_out, 1, 0, x);
    if (x->nd > 0) { pp_errline = pc_line(&c); pp_err("no %END for a %DO"); }
    free(x);
}

/* %INCLUDE text-name [, text-name] ...;  G's one name (CL23), or IBM's
 * list, each [ddname(]member[)]: the member is the name looked for */
static void pp_include_one(PPCtx *x, char *nm, int isstr, int line) {
    char *file;
    char *text;
    int n;
    PPSrc *ss;
    char m[600];
    int *cards;
    int nl;
    int k;
    text = x->depth < 16 ? pl_include_read(dir_of(x->cur.src->path), nm, isstr, &n, &file) : NULL;
    if (!text) {
        snprintf(m, sizeof(m), x->depth < 16 ? "%%INCLUDE %.200s: no such text" : "%%INCLUDE nests too deep", nm);
        pl_error_at(line, m);
        return;
    }
    cards = NULL;
    nl = 1;
    for (k = 0; k < n; k++)
        if (text[k] == '\n') nl++;
    if (pl_margin_l) {
        /* included text is card images too: each line's card */
        PPOut mo;
        margins_apply(text, n, &mo);
        cards = mo.lm;
        nl = mo.nl;
        text = mo.s;
        n = mo.n;
    }
    ss = calloc(1, sizeof(PPSrc));
    if (!ss) { fdputs("pli: out of memory\n", 2); exit(1); }
    ss->s = text;
    ss->n = n;
    ss->path = file;
    ss->vbase = pl_incl_lines(file, cards, nl, line);
    free(cards);
    pp_source(ss, x->depth + 1);
}

static int pp_include(PPCtx *x) {
    int line;
    char names[32][256];
    int isstr[32];
    int nn;
    int i;
    int k;
    line = pc_line(&x->cur);
    nn = 0;
    for (;;) {
        k = pt_next(&x->cur);
        if (k != T_ID && k != T_STR) break;
        if (nn < 32) { snprintf(names[nn], 256, "%s", pt_s); isstr[nn] = k == T_STR; }
        if (k == T_ID && pt_take(&x->cur, T_LP)) {
            /* ddname(member) */
            if (pl_strict) pp_err("%INCLUDE ddname(member) is IBM's, not Subset G (G CL23)");
            if (pt_next(&x->cur) != T_ID) break;
            /* the member, before pt_take moves pt_s on to the ) */
            if (nn < 32) snprintf(names[nn], 256, "%s", pt_s);
            if (!pt_take(&x->cur, T_RP)) break;
        }
        nn++;
        k = pt_next(&x->cur);
        if (k == T_COMMA) {
            if (pl_strict && nn == 1) pp_err("%INCLUDE of a list is IBM's, not Subset G (G CL23)");
            continue;
        }
        break;
    }
    if (k != T_SEMI || nn == 0 || nn > 32) {
        pp_err("%INCLUDE text-name; (G CL23)");
        if (k != T_SEMI) pt_skip_stmt(&x->cur);
        return PX_NORMAL;
    }
    for (i = 0; i < nn; i++) pp_include_one(x, names[i], isstr[i], line);
    return PX_NORMAL;
}

/* is there a % outside strings and comments? */
static int pp_needed(char *s, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (s[i] == '\'') {
            i++;
            while (i < n && s[i] != '\'') i++;
            continue;
        }
        if (s[i] == '/' && i + 1 < n && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) i++;
            i++;
            continue;
        }
        if (s[i] == '%') return 1;
    }
    return 0;
}

/* the main source: preprocessed into *o, with its line map */
static void pp_run(char *s, int n, int *lm, char *path, PPOut *o) {
    PPSrc *src;
    src = calloc(1, sizeof(PPSrc));
    if (!src) { fdputs("pli: out of memory\n", 2); exit(1); }
    src->s = s;
    src->n = n;
    src->path = path;
    src->lm = lm;
    po_init(o, 1, lm ? lm[0] : 1);
    pp_out = o;
    pp_source(src, 0);
}
