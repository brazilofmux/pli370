/* pli_walk.h -- the attribute walk: the tree to HIR in one pass.
 *
 * One visit per node.  Attributes:
 *
 *   inherited   the environment: each block's symbols, made when the
 *               walk enters the block from the declarations, labels and
 *               procedures it immediately contains -- so a name may be
 *               declared after the statement that uses it (G 4.x) --
 *               chained to the enclosing block's;
 *   synthesized an expression's PL/I type (base, scale, precision;
 *               string kind and length) and its HIR value, computed
 *               bottom-up as the HIR for it is emitted.
 *
 * Each PROCEDURE is one HIR function; the backend asks for them one at
 * a time (hl_func), and the walk lowers that procedure's statements,
 * BEGIN blocks inline.  A procedure's environment is made at most once
 * and kept: a CALL needs the callee's parameter types before (or
 * without) lowering it.
 *
 * Section numbers are X3.74-1987's (Subset G).
 */

/* --- PL/I types ----------------------------------------------------- */

#define TK_NONE    0
#define TK_FIXBIN  1
#define TK_FIXDEC  2
#define TK_FLTBIN  3
#define TK_FLTDEC  4
#define TK_CHAR    5
#define TK_BIT     6
#define TK_FILE    7
#define TK_LABEL   8
#define TK_ENTRY   9

/* The maximum precisions -- G's N for each base and scale, the
 * implementation's (G 1.5.2 item 18): PL/I (F)'s, so a program within
 * them means the same there. */
#define N_FIXBIN 31
#define N_FIXDEC 15
#define N_FLTBIN 53
#define N_FLTDEC 16

/* The precision of integer-type (G 9.2.2; 1.5.2 item 19): FIXED
 * BINARY(31), a machine word. */
#define INT_P 31

typedef struct {
    int k;
    int p, q;      /* arithmetic precision */
    int len;       /* string: maximum length; -1 for (*) */
    int var;       /* string: VARYING */
} PTy;

static PTy ty_fixbin(int p) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_FIXBIN; t.p = p; return t; }
static PTy ty_fixdec(int p, int q) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_FIXDEC; t.p = p; t.q = q; return t; }
static PTy ty_bit(int n) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_BIT; t.len = n; return t; }
static PTy ty_char(int n, int var) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_CHAR; t.len = n; t.var = var; return t; }

static int ty_arith(PTy t) { return t.k >= TK_FIXBIN && t.k <= TK_FLTDEC; }
static int ty_fixed(PTy t) { return t.k == TK_FIXBIN || t.k == TK_FIXDEC; }

/* ceil(p / log2(10)) and ceil(p * log2(10)), exactly enough for p <= 64 */
static int dig_bin2dec(int p) { return (p * 1000 + 3321) / 3322; }
static int dig_dec2bin(int p) { return (p * 3322 + 999) / 1000; }

/* The converted precision (G 9.2.3.2, Figure 14), fixed to fixed. */
static PTy ty_conv_fixed(PTy t, int tk) {
    if (t.k == tk) return t;
    if (t.k == TK_FIXBIN && tk == TK_FIXDEC) {
        int p;
        p = dig_bin2dec(t.p) + 1;
        return ty_fixdec(p < N_FIXDEC ? p : N_FIXDEC, 0);
    }
    /* decimal to binary: the scale must come out 0 (G 9.2.3.2) */
    {
        int p;
        p = dig_dec2bin(t.p) + 1;
        return ty_fixbin(p < N_FIXBIN ? p : N_FIXBIN);
    }
}

/* storage of a scalar of type t: size and alignment */
static int ty_bytes(PTy t) {
    if (t.k == TK_FIXBIN) return t.p <= 15 ? 2 : 4;
    if (t.k == TK_CHAR) return t.var ? 2 + t.len : t.len;
    if (t.k == TK_BIT) return 1;     /* BIT(1) as a byte: P1 */
    return 4;
}
static int ty_align(PTy t) {
    if (t.k == TK_FIXBIN) return t.p <= 15 ? 2 : 4;
    if (t.k == TK_CHAR) return t.var ? 2 : 1;
    if (t.k == TK_BIT) return 1;
    return 4;
}

static void ty_name(PTy t, char *b) {
    switch (t.k) {
    case TK_FIXBIN: sprintf(b, "FIXED BINARY(%d)", t.p); break;
    case TK_FIXDEC: if (t.q) sprintf(b, "FIXED DECIMAL(%d,%d)", t.p, t.q); else sprintf(b, "FIXED DECIMAL(%d)", t.p); break;
    case TK_FLTBIN: sprintf(b, "FLOAT BINARY(%d)", t.p); break;
    case TK_FLTDEC: sprintf(b, "FLOAT DECIMAL(%d)", t.p); break;
    case TK_CHAR: if (t.len < 0) sprintf(b, "CHARACTER(*)%s", t.var ? " VARYING" : "");
                  else sprintf(b, "CHARACTER(%d)%s", t.len, t.var ? " VARYING" : ""); break;
    case TK_BIT: sprintf(b, "BIT(%d)", t.len); break;
    case TK_FILE: strcpy(b, "FILE"); break;
    case TK_LABEL: strcpy(b, "LABEL"); break;
    case TK_ENTRY: strcpy(b, "ENTRY"); break;
    default: strcpy(b, "(no type)"); break;
    }
}

/* --- Symbols and blocks (the inherited attribute) ------------------- */

#define SK_VAR     1
#define SK_LABEL   2
#define SK_PROC    3   /* an internal procedure: an entry constant */
#define SK_FILE    4
#define SK_BUILTIN 5

typedef struct Sym Sym;
struct Sym {
    char *name;
    int   kind;
    int   line;
    PTy   ty;
    int   sc;            /* SC_AUTO, SC_STATIC, SC_PARAM */
    int   ndim;
    int   lo[MAX_DIM], ext[MAX_DIM];
    Attr *at;
    Blk  *blk;           /* the declaring block */
    Ast  *proc;          /* SK_PROC: its tree; SK_LABEL: the statement */
    int   pidx;          /* SC_PARAM: position in the parameter list */
    int   gname;         /* SC_STATIC: index into ps_g* */
    char *link;          /* SK_PROC, SC_STATIC: the name it links by */
    /* per function being lowered */
    int   addr;          /* HIR value of its address (-1: not yet) */
    int   lenv;          /* CHARACTER(*) parameter: HIR value of its length */
    int   hblk;          /* SK_LABEL: HIR block */
    int   fn_gen;        /* the lowering these belong to */
    Sym  *next;
};

struct Blk {
    Blk  *up;
    Ast  *node;          /* S_PROC or S_BEGIN */
    Ast  *proc;          /* the procedure the block is in (itself for one) */
    Sym  *syms;
    char *link;          /* a procedure's block: the name it links by */
    int   done;          /* the environment is made */
};

/* The block around the external procedure: its name alone, so that
 * it can call itself. */
static Blk pl_outer_blk;
static Blk *pl_outer = &pl_outer_blk;

static int fn_gen;       /* bumped per procedure lowered */

static Sym *blk_find(Blk *b, char *name) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (strcmp(s->name, name) == 0) return s;
    return NULL;
}

static Sym *new_sym(Blk *b, char *name, int kind, int line) {
    Sym *s;
    Sym *old;
    old = blk_find(b, name);
    if (old) {
        char m[200];
        sprintf(m, "%s is already declared in this block (line %d)", name, old->line);
        pl_error_at(line, m);
    }
    s = calloc(1, sizeof(Sym));
    if (!s) { fdputs("pli: out of memory\n", 2); exit(1); }
    s->name = name;
    s->kind = kind;
    s->line = line;
    s->blk = b;
    s->addr = -1;
    s->lenv = -1;
    s->hblk = -1;
    s->pidx = -1;
    s->gname = -1;
    s->next = b->syms;
    b->syms = s;
    return s;
}

/* A restricted expression's integer value (G App. B.6): constants and
 * the arithmetic operators, for extents and precisions.  P1 takes
 * integer constants and + - * on them. */
static int const_int(Ast *e, int *v) {
    int a;
    int b;
    if (!e) return 0;
    if (e->k == E_NUM) {
        char *c;
        for (c = e->s; *c; c++) if (*c < '0' || *c > '9') return 0;
        *v = atoi(e->s);
        return 1;
    }
    if (e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS) && const_int(e->x, &a)) {
        *v = e->op == T_MINUS ? -a : a;
        return 1;
    }
    if (e->k == E_BIN && const_int(e->x, &a) && const_int(e->y, &b)) {
        if (e->op == T_PLUS) { *v = a + b; return 1; }
        if (e->op == T_MINUS) { *v = a - b; return 1; }
        if (e->op == T_STAR) { *v = a * b; return 1; }
    }
    return 0;
}

/* The declared attributes, completed with the defaults (G 4.5.5) and
 * checked against what G allows and P1 takes. */
static void sym_type(Sym *s, Attr *a, int line) {
    char m[200];
    int scale;
    int base;
    s->at = a;
    if (a->bad) {
        if (a->badwhen) sprintf(m, "%s: %s is not yet taken (%s)", s->name, a->bad, a->badwhen);
        else sprintf(m, "%s: %s", s->name, a->bad);
        pl_error_at(line, m);
    }
    if (a->has & AT_FILE) { s->kind = SK_FILE; s->ty.k = TK_FILE; return; }
    if (a->has & AT_BUILTIN) { s->kind = SK_BUILTIN; return; }
    if (a->has & (AT_CHAR | AT_BIT)) {
        int n;
        if (a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL)) {
            sprintf(m, "%s is both a string and arithmetic", s->name);
            pl_error_at(line, m);
        }
        n = 1;
        if (a->lenstar) n = -1;
        else if (a->lenx && !const_int(a->lenx, &n)) {
            sprintf(m, "%s: a length not a constant is not yet taken (P3)", s->name);
            pl_error_at(line, m);
            n = 1;
        }
        if (n == 0 || n > 32767) {
            sprintf(m, "%s: a length of %d is outside 1 to 32767", s->name, n);
            pl_error_at(line, m);
            n = 1;
        }
        if (a->has & AT_BIT) {
            if (a->has & AT_VARYING) pl_error_at(line, "BIT VARYING is not Subset G (G App. D.5.3)");
            if (n != 1) {
                sprintf(m, "%s: BIT(%d) is not yet taken (P2); BIT(1) is", s->name, n);
                pl_error_at(line, m);
            }
            s->ty = ty_bit(1);
        } else s->ty = ty_char(n, (a->has & AT_VARYING) != 0);
        if (n < 0 && a->sc != SC_PARAM && s->pidx < 0) {
            sprintf(m, "%s: CHARACTER(*) is for parameters", s->name);
            pl_error_at(line, m);
        }
        return;
    }
    scale = (a->has & AT_FLOAT) ? AT_FLOAT : AT_FIXED;
    base = (a->has & AT_BINARY) ? AT_BINARY : AT_DECIMAL;
    if (!(a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL))) {
        if (a->has & (AT_ENTRY | AT_LABEL | AT_POINTER)) return;
        /* G App. D.5.2: every name's type is declared */
        sprintf(m, "%s has no data type: Subset G declares every name's (G App. D.5.2)", s->name);
        pl_error_at(line, m);
        s->ty = ty_fixbin(15);
        return;
    }
    if (scale == AT_FLOAT) {
        sprintf(m, "%s: FLOAT is not yet taken (P2)", s->name);
        pl_error_at(line, m);
        s->ty = ty_fixbin(15);
        return;
    }
    if (base == AT_DECIMAL) {
        sprintf(m, "%s: FIXED DECIMAL variables are not yet taken (P2)", s->name);
        pl_error_at(line, m);
        s->ty = ty_fixbin(15);
        return;
    }
    /* the default precisions (G 1.5.2 item 17): PL/I (F)'s */
    if (!(a->has & AT_PREC)) { a->p = 15; a->q = 0; }
    if (a->q != 0) {
        sprintf(m, "%s: a scale factor is for FIXED DECIMAL alone (G App. D.5.1)", s->name);
        pl_error_at(line, m);
    }
    if (a->p < 1 || a->p > N_FIXBIN) {
        sprintf(m, "%s: FIXED BINARY(%d) is outside 1 to %d", s->name, a->p, N_FIXBIN);
        pl_error_at(line, m);
        a->p = 31;
    }
    s->ty = ty_fixbin(a->p);
}

static void sym_dims(Sym *s, Attr *a, int line) {
    int i;
    char m[200];
    s->ndim = a->ndim;
    for (i = 0; i < a->ndim; i++) {
        int lo;
        int hi;
        lo = 1;
        if (a->dimstar[i]) {
            sprintf(m, "%s: asterisk bounds are not yet taken (P3)", s->name);
            pl_error_at(line, m);
            hi = 1;
        } else if ((a->lo[i] && !const_int(a->lo[i], &lo)) || !const_int(a->hi[i], &hi)) {
            sprintf(m, "%s: bounds not constants are not yet taken (P3)", s->name);
            pl_error_at(line, m);
            lo = 1; hi = 1;
        }
        if (hi < lo) {
            sprintf(m, "%s: upper bound %d is below the lower, %d", s->name, hi, lo);
            pl_error_at(line, m);
            hi = lo;
        }
        s->lo[i] = lo;
        s->ext[i] = hi - lo + 1;
    }
}

static void env_stmts(Blk *b, Ast *list);
static char *proc_link(Ast *proc, Blk *b);

/* Enter the declarations, labels and internal procedures one
 * statement immediately holds; for a group, those of its body too (a
 * DO group is no block: its names are the block's). */
static void env_stmt(Blk *b, Ast *s) {
    int i;
    for (i = 0; i < s->nlbl; i++) {
        Sym *l;
        if (s->k == S_PROC) break;   /* the procedure's name: below */
        l = new_sym(b, s->lbl[i], SK_LABEL, s->line);
        l->ty.k = TK_LABEL;
        l->proc = s;
    }
    switch (s->k) {
    case S_DECL: {
        Decl *d;
        for (d = s->decls; d; d = d->next) {
            Sym *v;
            if (d->level) {
                pl_error_at(d->line, "structures are not yet taken (P2)");
                continue;
            }
            v = blk_find(b, d->name);
            if (v && v->kind == SK_VAR && v->pidx >= 0 && !v->at) {
                /* a parameter's declaration */
                v->line = d->line;
                v->sc = SC_PARAM;
            } else {
                v = new_sym(b, d->name, SK_VAR, d->line);
                v->sc = d->a.sc ? d->a.sc : SC_AUTO;
                if (v->sc == SC_PARAM) {
                    pl_error_at(d->line, "PARAMETER on a name not in the PROCEDURE statement's list");
                    v->sc = SC_AUTO;
                }
            }
            sym_type(v, &d->a, d->line);
            sym_dims(v, &d->a, d->line);
            if (d->a.has & AT_EXTERNAL) {
                if (v->kind == SK_FILE) {
                    /* SYSPRINT and SYSIN are the run time's */
                } else if (v->kind == SK_VAR) {
                    pl_error_at(d->line, "EXTERNAL variables are not yet taken (P3)");
                }
            }
            if (v->sc == SC_PARAM && (d->a.has & AT_INIT))
                pl_error_at(d->line, "a parameter has no INITIAL");
        }
        break;
    }
    case S_PROC: {
        Sym *p;
        p = new_sym(b, s->lbl[0], SK_PROC, s->line);
        p->ty.k = TK_ENTRY;
        p->proc = s;
        p->link = proc_link(s, b);
        break;
    }
    case S_DO:
    case S_SELECT:
        env_stmts(b, s->body);
        if (s->els) env_stmt(b, s->els);
        break;
    case S_WHEN:
        env_stmt(b, s->y);
        break;
    case S_IF:
        env_stmt(b, s->y);
        if (s->els) env_stmt(b, s->els);
        break;
    default:
        break;
    }
}

static void env_stmts(Blk *b, Ast *list) {
    for (; list; list = list->next) env_stmt(b, list);
}

/* Make the environment of the block that `node` (PROCEDURE or BEGIN)
 * begins, inside `up`. */
static Blk *blk_make(Ast *node, Blk *up) {
    Blk *b;
    Sym *s;
    if (node->blk) return node->blk;
    b = calloc(1, sizeof(Blk));
    if (!b) { fdputs("pli: out of memory\n", 2); exit(1); }
    b->up = up;
    b->node = node;
    b->proc = node->k == S_PROC ? node : up->proc;
    node->blk = b;
    if (node->k == S_PROC) b->link = proc_link(node, up);
    if (node->k == S_PROC) {
        Ast *pa;
        int i;
        i = 0;
        for (pa = node->args; pa; pa = pa->next) {
            s = new_sym(b, pa->s, SK_VAR, pa->line);
            s->pidx = i;
            s->sc = SC_PARAM;
            i = i + 1;
        }
    }
    env_stmts(b, node->body);
    /* parameters G requires declared (G App. D.5.2) */
    for (s = b->syms; s; s = s->next)
        if (s->pidx >= 0 && !s->at) {
            char m[160];
            sprintf(m, "parameter %s is not declared (G App. D.5.2)", s->name);
            pl_error_at(s->line, m);
            s->ty = ty_fixbin(15);
        }
    b->done = 1;
    return b;
}

/* The names a reference can mean: lexically, innermost block out;
 * then the built-in functions and the standard files (G App. D.5.2). */
static Sym *lookup(Blk *b, char *name) {
    Sym *s;
    for (; b; b = b->up) {
        s = blk_find(b, name);
        if (s) return s;
    }
    return NULL;
}

/* --- Procedures: the units the backend asks for --------------------- */

#define MAX_UNIT 1024
static Ast *pu_ast[MAX_UNIT];      /* procedure, or NULL for the main stub */
static Blk *pu_up[MAX_UNIT];       /* the block the procedure is declared in */
static Node pu_node[MAX_UNIT];
static int pu_n;
static Node pl_program;
static Ast *pl_main;               /* the OPTIONS(MAIN) procedure */

static char *pl_strcat3(char *a, char *b, char *c) {
    char *p;
    p = malloc(strlen(a) + strlen(b) + strlen(c) + 1);
    if (!p) { fdputs("pli: out of memory\n", 2); exit(1); }
    strcpy(p, a); strcat(p, b); strcat(p, c);
    return p;
}

/* An external procedure links by its name, which must fit the S/370
 * linkage editor (8 characters); an internal one by HOST.NAME, local
 * to the object. */
static char *proc_link(Ast *proc, Blk *b) {
    if (b == pl_outer) {
        if (strlen(proc->lbl[0]) > 8)
            pl_error_at(proc->line, "an external name is at most 8 characters (pli370's linkage editor)");
        return proc->lbl[0];
    }
    return pl_strcat3(b->proc->blk->link, ".", proc->lbl[0]);
}

/* Collect every procedure into the unit list, outermost first. */
static void units_in(Ast *list, Blk *up);
static void unit_add(Ast *proc, Blk *up) {
    if (pu_n >= MAX_UNIT) { pl_error_at(proc->line, "too many procedures"); return; }
    pu_ast[pu_n] = proc;
    pu_up[pu_n] = up;
    pu_n = pu_n + 1;
    blk_make(proc, up);
    units_in(proc->body, proc->blk);
}

static void units_in(Ast *list, Blk *up) {
    for (; list; list = list->next) {
        switch (list->k) {
        case S_PROC: unit_add(list, up); break;
        case S_BEGIN: blk_make(list, up); units_in(list->body, list->blk); break;
        case S_DO: case S_SELECT: units_in(list->body, up); if (list->els) units_in(list->els, up); break;
        case S_WHEN: units_in(list->y, up); break;
        case S_IF: units_in(list->y, up); if (list->els) units_in(list->els, up); break;
        default: break;
        }
    }
}
