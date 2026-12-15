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
#define TK_STRUCT 10   /* a structure or union: its Sym has the members */
#define TK_PTR    11   /* POINTER: an address in a word */
#define TK_AREA   12   /* AREA(n): a size word, a word in use, n bytes; len is n */
#define TK_OFFSET 13   /* OFFSET(a): a word, from a's bytes */
#define TK_PIC    14   /* PICTURE (G 9.6.2): its len characters; its value FIXED DECIMAL(p,q),
                        * or, a floating-point picture (ty_fpic), FLOAT DECIMAL(p);
                        * a character-string picture is TK_CHAR, its pic set */
#define TK_EVENT  15   /* EVENT (IBM's): a word, an MVS ECB; 0 incomplete */

/* AREA's default size (G 1.5.2 item 26): PL/I (F)'s */
#define AREA_DEFAULT 1000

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
    char *pic;     /* PICTURE: the expanded picture (p, q its digits, len its characters) */
    int cx;        /* arithmetic: COMPLEX (IBM's), two parts of the type, real then imaginary */
} PTy;

/* a floating-point picture (PL/I (F)'s) */
static int ty_fpic(PTy t) {
    return t.k == TK_PIC && t.pic && pic_fdelim(t.pic, (int)strlen(t.pic)) >= 0;
}

static PTy ty_fixbin(int p) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_FIXBIN; t.p = p; return t; }
static PTy ty_fixdec(int p, int q) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_FIXDEC; t.p = p; t.q = q; return t; }
static PTy ty_bit(int n) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_BIT; t.len = n; return t; }
static PTy ty_char(int n, int var) { PTy t; memset(&t, 0, sizeof(t)); t.k = TK_CHAR; t.len = n; t.var = var; return t; }

static int ty_arith(PTy t) { return t.k >= TK_FIXBIN && t.k <= TK_FLTDEC; }
static int ty_fixed(PTy t) { return t.k == TK_FIXBIN || t.k == TK_FIXDEC; }

/* ceil(p / log2(10)) and ceil(p * log2(10)), exactly enough for p <= 64;
 * a negative scale's by its magnitude, as PL/I (F) converts it
 * (FIXED DECIMAL(5,-2) to binary is scale -7: a multiple of 128) */
static int dig_bin2dec(int p) { return p < 0 ? -dig_bin2dec(-p) : (p * 1000 + 3321) / 3322; }
static int dig_dec2bin(int p) { return p < 0 ? -dig_dec2bin(-p) : (p * 3322 + 999) / 1000; }

/* the characters of a fixed value converted (G 9.6.1.5 Case 1.1):
 * p + 3, and for a negative scale or one past the precision (IBM's)
 * the scale factor's too, "12345F+2", "123F-5" */
static int fix_width(int p, int q) {
    int k;
    if (q >= 0 && q <= p) return p + 3;
    if (q < 0) q = -q;
    for (k = 1; q >= 10; q = q / 10) k = k + 1;
    return p + 3 + k;
}

/* The converted precision (G 9.2.3.2, Figure 14), fixed to fixed. */
static PTy ty_conv_fixed(PTy t, int tk) {
    if (t.k == tk) return t;
    if (t.k == TK_FIXBIN && tk == TK_FIXDEC) {
        /* a scale factor too, IBM's (SC26-3114-01, Table 13):
         * ceil(q/3.32) digits */
        int p;
        int q;
        p = dig_bin2dec(t.p) + 1;
        q = dig_bin2dec(t.q);
        p = p < N_FIXDEC ? p : N_FIXDEC;
        return ty_fixdec(p, q);
    }
    /* decimal to binary: the scale must come out 0 (G 9.2.3.2); a
     * negative one (IBM's) is ceil(q * 3.32) by its magnitude */
    {
        int p;
        PTy r;
        p = dig_dec2bin(t.p) + 1;
        r = ty_fixbin(p < N_FIXBIN ? p : N_FIXBIN);
        if (t.q < 0) r.q = dig_dec2bin(t.q);
        return r;
    }
}

/* packed decimal: p digits and a sign, two to a byte */
static int dec_bytes(PTy t) { return t.p / 2 + 1; }

/* storage of a scalar of type t: size and alignment */
static int ty_bytes(PTy t) {
    if (t.cx) { t.cx = 0; return 2 * ty_bytes(t); }
    if (t.k == TK_FIXBIN) return t.p <= 15 ? 2 : 4;
    if (t.k == TK_FIXDEC) return dec_bytes(t);
    if (t.k == TK_PTR) return 4;
    if (t.k == TK_FILE) return 4;
    if (t.k == TK_PIC) return t.len;
    if (t.k == TK_OFFSET) return 4;
    if (t.k == TK_AREA) return 8 + (t.len > 0 ? (t.len + 3) & ~3 : 0);
    if (t.k == TK_LABEL) return 8;
    if (t.k == TK_ENTRY) return 8;
    if (t.k == TK_FLTBIN) return t.p > 21 ? 8 : 4;
    if (t.k == TK_FLTDEC) return t.p > 6 ? 8 : 4;
    if (t.k == TK_CHAR) return t.var ? 2 + t.len : t.len;
    if (t.k == TK_BIT) return (t.len + 7) / 8;
    return 4;
}
static int ty_align(PTy t) {
    if (t.k == TK_FIXBIN) return t.p <= 15 ? 2 : 4;
    if (t.k == TK_FIXDEC) return 1;
    if (t.k == TK_CHAR) return t.var ? 2 : 1;
    if (t.k == TK_BIT) return 1;
    if (t.k == TK_PIC) return 1;
    return 4;
}

static void ty_name(PTy t, char *b) {
    switch (t.k) {
    case TK_FIXBIN: if (t.q) sprintf(b, "FIXED BINARY(%d,%d)", t.p, t.q); else sprintf(b, "FIXED BINARY(%d)", t.p); break;
    case TK_FIXDEC: if (t.q) sprintf(b, "FIXED DECIMAL(%d,%d)", t.p, t.q); else sprintf(b, "FIXED DECIMAL(%d)", t.p); break;
    case TK_FLTBIN: sprintf(b, "FLOAT BINARY(%d)", t.p); break;
    case TK_FLTDEC: sprintf(b, "FLOAT DECIMAL(%d)", t.p); break;
    case TK_CHAR: if (t.len < 0) sprintf(b, "CHARACTER(*)%s", t.var ? " VARYING" : "");
                  else sprintf(b, "CHARACTER(%d)%s", t.len, t.var ? " VARYING" : ""); break;
    case TK_BIT: sprintf(b, "BIT(%d)", t.len); break;
    case TK_FILE: strcpy(b, "FILE"); break;
    case TK_LABEL: strcpy(b, "LABEL"); break;
    case TK_ENTRY: strcpy(b, "ENTRY"); break;
    case TK_PTR: strcpy(b, "POINTER"); break;
    case TK_AREA: strcpy(b, "AREA"); break;
    case TK_OFFSET: strcpy(b, "OFFSET"); break;
    case TK_PIC: strcpy(b, "PICTURE"); break;
    case TK_EVENT: strcpy(b, "EVENT"); break;
    case TK_STRUCT: strcpy(b, "a structure"); break;
    default: strcpy(b, "(no type)"); break;
    }
    if (t.cx && (t.k >= TK_FIXBIN && t.k <= TK_FLTDEC)) strcat(b, " COMPLEX");
}

/* --- Symbols and blocks (the inherited attribute) ------------------- */

#define SK_VAR     1
#define SK_LABEL   2
#define SK_PROC    3   /* an internal procedure: an entry constant */
#define SK_FILE    4
#define SK_BUILTIN 5
#define SK_CONST   6   /* DEFINE CONSTANT: at->value, ty its declared type (k 0: the value's) */
#define SK_GENERIC 7   /* GENERIC (beyond G): at->gname, gdesc -- a call picks one */

/* the block a restricted expression's names are read in (G App. B.6) */
static Blk *const_env;

typedef struct Sym Sym;
struct Sym {
    char *name;
    int   kind;
    int   chkid;         /* CHECK: its condition's word, a string pool index + 1; 0 none yet */
    int   line;
    PTy   ty;
    int   sc;            /* SC_AUTO, SC_STATIC, SC_PARAM */
    int   ndim;
    int   lo[MAX_DIM], ext[MAX_DIM];
    Attr *at;
    Blk  *blk;           /* the declaring block */
    Ast  *proc;          /* SK_PROC: its tree; SK_LABEL: the statement */
    int   pidx;          /* SC_PARAM: position in the parameter list */
    int   anyarg;        /* a parameter of a null descriptor: any argument */
    int   bare;          /* SK_PROC: declared ENTRY with no descriptor list */
    int   gname;         /* SC_STATIC: index into ps_g* */
    char *link;          /* SK_PROC, SC_STATIC: the name it links by */
    char *bad;           /* SK_PROC: an ENTRY declared with an attribute refused, why (when it is called) */
    int   s370opts;      /* SK_PROC: ENTRY OPTIONS(ASM ...), pli370's; 0 on SLOW-32 */
    int   defbad;        /* DEFINED refused already: said once, at its DECLARE */
    int   corr;          /* DEFINED by correspondence (iSUB, or arrays of one
                          * shape apart): 0 not known yet, 1 no, 2 yes */
    int   implicit;      /* declared implicitly (imp_declare, imp_entry): no
                          * DECLARE of the program's */
    /* per function being lowered */
    int   addr;          /* HIR value of its address (-1: not yet) */
    int   lenv;          /* CHARACTER(*) parameter: HIR value of its length */
    int   hblk;          /* SK_LABEL: HIR block */
    int   fn_gen;        /* the lowering these belong to */
    Sym  *next;
    Sym  *hnext;         /* the next in its block's hash chain */
    Ast  *edesc;         /* an ENTRY variable: its descriptors, as a procedure without a body */
    /* a structure (ty.k TK_STRUCT) and its members (G 2.4.11) */
    Sym  *parent;        /* the structure a member is in */
    Sym  *members;       /* the first member */
    Sym  *sib;           /* the next member */
    int   isunion;
    int   off;           /* a member's offset in its parent */
    int   upoff;         /* used by an inner procedure: its place in its
                          * procedure's up-level area (0: not) */
    /* extents known at run time (G 4.x): a parameter's asterisk bounds,
     * or an AUTOMATIC's bounds or length by expressions, evaluated as
     * its block is entered.  lov, extv and lenv are the values, per
     * procedure lowered. */
    int   dyn;           /* bounds known at run time */
    int   dynlen;        /* a CHARACTER length known at run time (not a parameter's (*)) */
    int   dimstar;       /* a parameter's bounds are (*): given by the caller */
    int   aggset;        /* an aggregate operation on it is under way: */
    int   aggbase;       /* ... its base address, computed once before the loop */
    int   bdyn;          /* BASED with extents by expressions: evaluated at
                          * ALLOCATE and at each reference (G 7.3.5, 7.7.5) */
    Ast  *lox[MAX_DIM];
    Ast  *hix[MAX_DIM];
    Ast  *lenx;
    int   lov[MAX_DIM];
    int   extv[MAX_DIM];
    /* REFER (G 4.7.3, 7.3.8, 7.7.5): a BASED structure's member whose
     * length (referk 1) or dimension's upper bound (2+d) is its
     * generation's member referto; referx gives it at ALLOCATE.  The
     * major structure's refm is the first such member, nextref the
     * next.  G has one, the structure's last; beyond G there may be
     * more and anywhere (IBM's), and then the major structure is
     * dynlay: a member after one has its offset at run time. */
    int   referk;
    Sym  *referto;
    Ast  *referx;
    Ast  *referref;      /* the REFER(member) reference */
    Sym  *refm;
    Sym  *nextref;
    int   dynlay;        /* the major structure: offsets at run time */
    /* AUTOMATIC structures with members' extents by expressions (IBM's,
     * beyond G; GC28-8201-4, storage class attributes: only STATIC is
     * kept from them): adyn on the major structure and every member.
     * Laid out in order as its block is entered, the extents evaluated
     * first: offv a member's offset in its structure's element, eszv
     * one element's bytes, values of the procedure lowered then (laygen
     * its fn_gen). */
    int   adyn;
    int   offv;
    int   eszv;
    int   laygen;
    int   hasref;        /* a minor structure holding a REFER member */
    int   allocset;      /* at ALLOCATE: the extent is allocv, not read */
    int   allocv;
    int   isext;         /* EXTERNAL: one variable for every compilation, by its name */
    int   iscond;        /* a CONDITION: a STATIC word, its address the condition */
    int   lidx;          /* a label reached by longjmp: its number (1..), else 0 */
    int   size;          /* one element's bytes (a structure: laid out) */
    int   align;
    int   dwoff;         /* a structure: its start's offset in bits from
                          * a doubleword boundary in IBM's mapping */
    int   bits;          /* a structure: its length in bits */
    int   abits;         /* a structure: its alignment in bits */
    int   relbits;       /* a member: its position in bits from its
                          * structure's start (struct_layout's) */
    int   boff;          /* a member: the bit of its first byte it starts
                          * at (0 the high-order), off being that byte's
                          * offset from its structure's first byte */
    int   packed;        /* an UNALIGNED bit string packed to the bit */
    /* CONTROLLED (beyond G): the run time keeps each generation with a
     * header -- the generation below it, then every dimension's lower
     * bound and extent, then a string's length -- and the variable's
     * STATIC anchor word the current one.  lox, hix and lenx are the
     * declared expressions, evaluated at ALLOCATE; an asterisk takes
     * the current generation's. */
    int   ctlstar;       /* the dimensions declared (*): every one, or none */
    int   ctllstar;      /* the length declared (*) */
    char *ctllink;       /* the anchor's name */
};

static int is_ctl(Sym *s) { return s && !s->parent && s->at && s->at->ctl; }
static Sym *auto_struct(Sym *s);

struct Blk {
    int   nuparm;        /* a procedure's with ENTRY statements: its
                          * parameters and theirs, each once */
    Blk  *up;
    Ast  *node;          /* S_PROC or S_BEGIN */
    Ast  *proc;          /* the procedure the block is in (itself for one) */
    Sym  *syms;
    char *link;          /* a procedure's block: the name it links by */
    int   done;          /* the environment is made */
    int   upsize;        /* a procedure's block: its up-level area's bytes */
    int   njmp;          /* ... its labels reached by longjmp */
    int   jboff;         /* ... where its jmp_buf's address is in the area */
    int   haskids;       /* ... and whether it has internal procedures */
    int   has_on;        /* it executes ON (G 6.5.2.1): an activation serial */
    int   cpon, cpoff;   /* its condition prefix (bits 1<<C_*) */
    Ast  *chk, *nochk;   /* its CHECK and NOCHECK prefixes' names */
    int   onslot;        /* lowering: the frame slot of its serial, or -1 */
    Blk  *allnext;       /* every block, made in order */
    Dft  *dft;           /* its DEFAULT statements' rules, in order */
    Dft **dfttail;
    int   nsyms;         /* the names in syms */
    int   hcap;          /* hsh's buckets, a power of two; 0 none yet */
    Sym **hsh;           /* syms by name, once there are many of them */
};

static Blk *blk_all;
static Blk *blk_all_tail;

/* The block around the external procedure: its name alone, so that
 * it can call itself. */
static Blk pl_outer_blk;
static Blk *pl_outer = &pl_outer_blk;

static int fn_gen;       /* bumped per procedure lowered */

/* a block's names are a list, newest first, and once there are more
 * than BLK_HASH_MIN of them a hash index besides, its chains newest
 * first too: a procedure of thousands of labels looked each name up
 * along the whole list, and compiled in quadratic time */
#define BLK_HASH_MIN 32
static unsigned sym_hash(const char *n) {
    unsigned h;
    h = 2166136261u;
    while (*n) { h = (h ^ (unsigned char)*n) * 16777619u; n++; }
    return h;
}

static void blk_rehash(Blk *b, int cap) {
    Sym **all;
    Sym *s;
    int i;
    int n;
    all = malloc(sizeof(Sym *) * (size_t)(b->nsyms > 0 ? b->nsyms : 1));
    free(b->hsh);
    b->hsh = calloc((size_t)cap, sizeof(Sym *));
    if (!all || !b->hsh) { fdputs("pli: out of memory\n", 2); exit(1); }
    b->hcap = cap;
    n = 0;
    for (s = b->syms; s; s = s->next) all[n++] = s;
    for (i = n - 1; i >= 0; i--) {        /* oldest first, so newest heads its chain */
        unsigned h;
        h = sym_hash(all[i]->name) & (unsigned)(cap - 1);
        all[i]->hnext = b->hsh[h];
        b->hsh[h] = all[i];
    }
    free(all);
}

static Sym *blk_find(Blk *b, char *name) {
    Sym *s;
    if (b->hsh) {
        for (s = b->hsh[sym_hash(name) & (unsigned)(b->hcap - 1)]; s; s = s->hnext)
            if (strcmp(s->name, name) == 0) return s;
        return NULL;
    }
    for (s = b->syms; s; s = s->next)
        if (strcmp(s->name, name) == 0) return s;
    return NULL;
}

static Sym *new_sym(Blk *b, char *name, int kind, int line) {
    Sym *s;
    Sym *old;
    old = blk_find(b, name);
    if (old) {
        char m[400], lb[160];
        sprintf(m, "%s is already declared in this block (line %s)", name, pl_linestr(old->line, lb));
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
    b->nsyms++;
    if (b->hsh && b->nsyms <= b->hcap / 2) {
        unsigned h;
        h = sym_hash(name) & (unsigned)(b->hcap - 1);
        s->hnext = b->hsh[h];
        b->hsh[h] = s;
    } else if (b->hsh) blk_rehash(b, b->hcap * 2);
    else if (b->nsyms > BLK_HASH_MIN) blk_rehash(b, 128);
    return s;
}

/* A restricted expression's integer value (G App. B.6): constants and
 * the arithmetic operators, for extents and precisions.  P1 takes
 * integer constants and + - * on them. */
static Sym *lookup(Blk *b, char *name);

static int const_int(Ast *e, int *v) {
    int a;
    int b;
    if (!e) return 0;
    if (e->k == E_REF && !e->hasargs && !e->z && const_env) {
        Sym *s;
        s = lookup(const_env, e->s);
        if (s && s->kind == SK_CONST && s->at && s->at->value) return const_int(s->at->value, v);
        return 0;
    }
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
static void sym_type1(Sym *s, Attr *a, int line);

/* COMPLEX (IBM's, GC28-8201-4 Chapter 3): an arithmetic type's two
 * parts; COMPLEX with no base or scale is IBM's FLOAT DECIMAL(6) (G,
 * which has no COMPLEX, gives no default for it) */
static void sym_type(Sym *s, Attr *a, int line) {
    char m[200];
    if (a->cplx == 1 && !(a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL)) && !a->pic &&
        !(a->has & (AT_CHAR | AT_BIT | AT_POINTER | AT_LABEL | AT_ENTRY | AT_FILE | AT_AREA | AT_OFFSET)) && !a->event)
        a->has |= AT_FLOAT | AT_DECIMAL;
    sym_type1(s, a, line);
    if (a->cplx != 1) return;
    if (((s->ty.k >= TK_FIXBIN && s->ty.k <= TK_FLTDEC) || s->ty.k == TK_PIC) && !(a->has & AT_FILE) && !a->event) {
        s->ty.cx = 1;
        return;
    }
    sprintf(m, "%s: COMPLEX is for arithmetic data (GC28-8201-4 Chapter 3)", s->name);
    pl_error_at(line, m);
}

static void sym_type1(Sym *s, Attr *a, int line) {
    char m[200];
    int scale;
    int base;
    s->at = a;
    if (a->bad) {
        if (a->badwhen) sprintf(m, "%s: %s is not yet taken (%s)", s->name, a->bad, a->badwhen);
        else sprintf(m, "%s: %s", s->name, a->bad);
        pl_error_at(line, m);
    }
    if (!(a->has & AT_FILE) && (a->fattrs || a->env) && !pl_strict &&
        !(a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT | AT_POINTER | AT_LABEL | AT_ENTRY |
                    AT_AREA | AT_OFFSET)) && !a->pic && !a->event)
        /* FILE implied by the other file description attributes, as
         * IBM's have it (GC28-8201-4 Section I, FILE: "can be implied
         * by any of the other file description attributes") */
        a->has |= AT_FILE;
    if (a->has & AT_FILE) {
        /* a file constant (G 8.3), or with VARIABLE, or a parameter, a
         * variable holding a file value: a pointer to the run time's */
        s->ty.k = TK_FILE;
        if (!(a->has & AT_VARIABLE) && s->pidx < 0 && a->sc != SC_PARAM) s->kind = SK_FILE;
        return;
    }
    if (a->has & AT_BUILTIN) { s->kind = SK_BUILTIN; return; }
    if (a->pic) {
        /* PICTURE (G 4.6.6): checked when parsed */
        Pic pc;
        if (a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT)) {
            sprintf(m, "%s: PICTURE is the data type alone", s->name);
            pl_error_at(line, m);
        }
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_PIC;
        s->ty.pic = a->pic;
        if (pic_parse(&pc, a->pic, (int)strlen(a->pic))) { s->ty.p = pc.p; s->ty.q = pc.q; s->ty.len = pc.nc; }
        else if (pic_ischar(a->pic, (int)strlen(a->pic))) {
            /* a character-string picture (PL/I (F)'s): CHARACTER(n),
             * each value it is given checked against the picture */
            s->ty.k = TK_CHAR;
            s->ty.len = (int)strlen(a->pic);
        } else {
            /* a floating-point one: its value FLOAT DECIMAL(p), p the
             * mantissa's digits */
            static Pic fe;
            if (pic_fparse(&pc, &fe, a->pic, (int)strlen(a->pic))) {
                s->ty.p = pc.p;
                s->ty.q = pc.q;
                s->ty.len = pic_fnc(&pc, &fe, a->pic, (int)strlen(a->pic));
            } else s->ty.len = 1;
        }
        return;
    }
    if (a->has & (AT_CHAR | AT_BIT)) {
        int n;
        if (a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL)) {
            sprintf(m, "%s is both a string and arithmetic", s->name);
            pl_error_at(line, m);
        }
        n = 1;
        if (a->ctl && !s->parent && (a->lenstar || (a->lenx && !const_int(a->lenx, &n)))) {
            /* CONTROLLED: each generation's, set at ALLOCATE -- the
             * ALLOCATE's, the declared expression's, or for (*) the
             * current generation's; a constant is the type's */
            if (a->lenstar) s->ctllstar = 1;
            else s->lenx = a->lenx;
            n = -1;
        }
        else if (a->lenstar) n = -1;
        else if (a->referk == 1) n = -1;      /* REFER: its generation's */
        else if (a->lenx && !const_int(a->lenx, &n)) {
            if (s->sc == SC_AUTO && !(a->has & AT_BIT) && (!s->parent || auto_struct(s))) {
                /* an AUTOMATIC's length by an expression: on entry */
                s->dynlen = 1;
                s->lenx = a->lenx;
                n = -1;
            } else if (a->sc == SC_BASED && !s->parent) {
                /* a BASED one's: at each reference */
                s->bdyn = 1;
                s->lenx = a->lenx;
                n = -1;
            } else {
                sprintf(m, "%s: a length not a constant is taken for an AUTOMATIC CHARACTER variable alone", s->name);
                pl_error_at(line, m);
                n = 1;
            }
        }
        if (n == 0 || n > 32767) {
            sprintf(m, "%s: a length of %d is outside 1 to 32767", s->name, n);
            pl_error_at(line, m);
            n = 1;
        }
        if (a->has & AT_BIT) {
            if (a->has & AT_VARYING) pl_error_at(line, "BIT VARYING is not Subset G (G App. D.5.3)");
            s->ty = ty_bit(n);
        } else s->ty = ty_char(n, (a->has & AT_VARYING) != 0);
        if (n < 0 && a->sc != SC_PARAM && s->pidx < 0 && !s->dynlen && !s->bdyn && a->referk != 1 && !is_ctl(s)) {
            sprintf(m, "%s: CHARACTER(*) is for parameters", s->name);
            pl_error_at(line, m);
        }
        return;
    }
    scale = (a->has & AT_FLOAT) ? AT_FLOAT : AT_FIXED;
    /* G 4.5.5.3 Step 2.1: FIXED and BINARY where neither of their
     * kind is given -- FIXED alone is FIXED BINARY, DECIMAL(14) is
     * FIXED DECIMAL(14), FLOAT is FLOAT BINARY.  (IBM's compilers
     * make the base DECIMAL; G does not.) */
    base = (a->has & AT_DECIMAL) ? AT_DECIMAL : AT_BINARY;
    if (a->has & AT_AREA) {
        int n;
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_AREA;
        n = AREA_DEFAULT;
        if (a->lenstar) n = -1;
        else if (a->lenx && !const_int(a->lenx, &n)) {
            sprintf(m, "%s: an AREA size not a constant is not yet taken", s->name);
            pl_error_at(line, m);
            n = AREA_DEFAULT;
        }
        if (n < 0 && s->pidx < 0) { sprintf(m, "%s: AREA(*) is for a parameter", s->name); pl_error_at(line, m); n = AREA_DEFAULT; }
        s->ty.len = n;
        return;
    }
    if (a->has & AT_OFFSET) {
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_OFFSET;
        return;
    }
    if (a->event) {
        if (a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT | AT_POINTER | AT_LABEL | AT_ENTRY | AT_AREA | AT_OFFSET) || a->pic) {
            sprintf(m, "%s: EVENT is the data type alone", s->name);
            pl_error_at(line, m);
        }
        if (a->init) { sprintf(m, "%s: an EVENT has no INITIAL", s->name); pl_error_at(line, m); }
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_EVENT;
        return;
    }
    if (a->has & AT_LABEL) {
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_LABEL;
        return;
    }
    if (a->has & AT_POINTER) {
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = TK_PTR;
        return;
    }
    if (!(a->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL))) {
        if (a->has & (AT_ENTRY | AT_LABEL)) return;
        /* G App. D.5.2: every name's type is declared */
        sprintf(m, "%s has no data type: Subset G declares every name's (G App. D.5.2)", s->name);
        pl_error_at(line, m);
        s->ty = ty_fixbin(15);
        return;
    }
    if (scale == AT_FLOAT) {
        int n;
        /* default precisions (G 1.5.2 item 17): PL/I (F)'s */
        n = base == AT_BINARY ? N_FLTBIN : N_FLTDEC;
        if (!(a->has & AT_PREC)) a->p = base == AT_BINARY ? 21 : 6;
        if (a->p < 1 || a->p > n) {
            sprintf(m, "%s: FLOAT %s(%d) is outside 1 to %d", s->name, base == AT_BINARY ? "BINARY" : "DECIMAL", a->p, n);
            pl_error_at(line, m);
            a->p = n;
        }
        if ((a->has & AT_PREC) && a->q != 0) {
            sprintf(m, "%s: FLOAT has no scale factor", s->name);
            pl_error_at(line, m);
        }
        memset(&s->ty, 0, sizeof(s->ty));
        s->ty.k = base == AT_BINARY ? TK_FLTBIN : TK_FLTDEC;
        s->ty.p = a->p;
        return;
    }
    if (base == AT_DECIMAL) {
        /* the default precision (G 1.5.2 item 17): PL/I (F)'s (5,0) */
        if (!(a->has & AT_PREC)) { a->p = 5; a->q = 0; }
        if (a->p < 1 || a->p > N_FIXDEC) {
            sprintf(m, "%s: FIXED DECIMAL(%d) is outside 1 to %d", s->name, a->p, N_FIXDEC);
            pl_error_at(line, m);
            a->p = 15;
        }
        if (a->q < 0 && (pl_strict || a->q < -128)) {
            /* IBM's -128 to -1 (GC28-8201-4 Section F): the value a
             * multiple of 10**-q, p digits of it held */
            sprintf(m, a->q < -128 ? "%s: a scale factor below -128" : "%s: a negative scale factor is not Subset G (G App. D.5.1)", s->name);
            pl_error_at(line, m);
            a->q = 0;
        }
        if (a->q > a->p && (pl_strict || a->q > 127)) {
            /* IBM's to 127 (GC28-8201-4 Section F): FIXED DECIMAL(3,5)
             * holds 0.00123, its digits all after the point */
            sprintf(m, a->q > 127 ? "%s: a scale factor past 127" : "%s: a scale factor past the precision is not Subset G (G 4.x)", s->name);
            pl_error_at(line, m);
            a->q = a->p;
        }
        s->ty = ty_fixdec(a->p, a->q);
        return;
    }
    /* the default precisions (G 1.5.2 item 17): PL/I (F)'s */
    if (!(a->has & AT_PREC)) { a->p = 15; a->q = 0; }
    if (a->q != 0 && pl_strict) {
        sprintf(m, "%s: a scale factor is for FIXED DECIMAL alone (G App. D.5.1)", s->name);
        pl_error_at(line, m);
    }
    if (a->p < 1 || a->p > N_FIXBIN) {
        sprintf(m, "%s: FIXED BINARY(%d) is outside 1 to %d", s->name, a->p, N_FIXBIN);
        pl_error_at(line, m);
        a->p = 31;
    }
    /* IBM's FIXED BINARY(p,q): the word holds the value times 2**q */
    if (a->q < -128 || a->q > N_FIXBIN) {
        sprintf(m, "%s: a binary scale factor past %d is not yet taken", s->name, N_FIXBIN);
        pl_error_at(line, m);
        a->q = 0;
    }
    s->ty = ty_fixbin(a->p);
    s->ty.q = a->q;
}

/* s an AUTOMATIC structure or a member of one, not CONTROLLED: its
 * extents may be expressions (IBM's), and its major structure is then
 * adyn.  0 under the strict option: not Subset G (G 4.x takes them for
 * AUTOMATIC arrays alone). */
static Sym *auto_struct(Sym *s) {
    Sym *maj;
    if (pl_strict) return NULL;
    if (!s->parent && s->ty.k != TK_STRUCT) return NULL;
    for (maj = s; maj->parent; maj = maj->parent) ;
    if (maj->sc != SC_AUTO || (maj->at && maj->at->ctl)) return NULL;
    maj->adyn = 1;
    return maj;
}

static void sym_dims(Sym *s, Attr *a, int line) {
    int i;
    char m[200];
    s->ndim = a->ndim;
    for (i = 0; i < a->ndim; i++) {
        int lo;
        int hi;
        lo = 1;
        if (is_ctl(s) && s->ty.k != TK_STRUCT) {
            /* CONTROLLED: each generation's bounds, set at ALLOCATE --
             * the ALLOCATE's, the declared ones, or for (*) the current
             * generation's */
            s->dyn = 1;
            if (a->dimstar[i]) s->ctlstar = 1;
            else { s->lox[i] = a->lo[i]; s->hix[i] = a->hi[i]; }
            lo = 1; hi = 1;
        } else if (a->dimstar[i]) {
            if (s->pidx < 0 || s->parent) {
                sprintf(m, "%s: asterisk bounds are for a parameter (G 2.4.11.1)", s->name);
                pl_error_at(line, m);
            } else { s->dyn = 1; s->dimstar = 1; }
            hi = 1;
        } else if (a->referk == 2 + i) {
            /* REFER: the upper bound is its generation's */
            if (a->lo[i] && !const_int(a->lo[i], &lo)) pl_error_at(line, "a lower bound beside REFER is a constant here");
            s->dyn = 1;
            hi = lo;
        } else if ((a->lo[i] && !const_int(a->lo[i], &lo)) || !const_int(a->hi[i], &hi)) {
            if ((s->sc == SC_AUTO || s->sc == SC_BASED) && !s->parent && s->ty.k != TK_STRUCT) {
                s->dyn = 1;
                if (s->sc == SC_BASED) s->bdyn = 1;
                s->lox[i] = a->lo[i];
                s->hix[i] = a->hi[i];
            } else if (auto_struct(s)) {
                s->dyn = 1;
                s->lox[i] = a->lo[i];
                s->hix[i] = a->hi[i];
            } else {
                sprintf(m, "%s: bounds not constants are taken for AUTOMATIC arrays and parameters", s->name);
                pl_error_at(line, m);
            }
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

static void entry_syms(Ast *proc, Blk *b);

/* --- DEFAULT (beyond G; GC33-0009-3, 81-83) -------------------------
 *
 * A block's DEFAULT statements, wherever in it they stand, hold for
 * it and the blocks within; a block that has a rule for a name holds
 * it alone, its rules and not its container's (B's DECIMAL for I
 * leaves A's FIXED behind).  A rule only completes: what a declaration
 * gives, or SYSTEM, is never changed.  The data type for a variable,
 * a parameter, a member, a parameter descriptor (DESCRIPTORS); the
 * storage class, scope and alignment for a level-1 variable that is no
 * parameter; then VALUE's precision, length or size for a type that
 * has none.  The base a declaration still lacks is G's BINARY (4.5.5.3
 * Step 2.1), as without DEFAULT -- IBM's DECIMAL is not taken back. */

#define DM_VAR    1    /* a level-1 variable */
#define DM_STRUCT 2    /* a level-1 structure: storage, scope, alignment */
#define DM_DATA   3    /* a parameter or a member: the data type */
#define DM_DESC   4    /* a parameter descriptor */

static void dft_collect(Blk *b, Ast *list);

/* one statement's rules -- of a group or a unit too; not a block's
 * within, which has its own */
static void dft_collect1(Blk *b, Ast *s) {
    Dft *r;
    switch (s->k) {
    case S_DEFAULT:
        for (r = s->dft; r; r = r->next) {
            *b->dfttail = r;
            b->dfttail = &r->next;
        }
        s->dft = NULL;      /* the rules are the block's list now */
        break;
    case S_DO:
    case S_SELECT:
        dft_collect(b, s->body);
        if (s->els) dft_collect1(b, s->els);
        break;
    case S_IF:
        if (s->y) dft_collect1(b, s->y);
        if (s->els) dft_collect1(b, s->els);
        break;
    case S_WHEN:
        if (s->y) dft_collect1(b, s->y);
        break;
    default:
        break;
    }
}

static void dft_collect(Blk *b, Ast *list) {
    for (; list; list = list->next) dft_collect1(b, list);
}

static int dft_matches(Dft *r, char *name, int desc) {
    int i;
    for (i = 0; i < r->nr; i++) {
        if (r->rk[i] == DR_DESC) { if (desc) return 1; continue; }
        if (desc) continue;
        if (r->rk[i] == DR_STAR) return 1;
        if (r->rk[i] == DR_LETTER && name[0] >= r->lo[i] && name[0] <= r->hi[i]) return 1;
        if (r->rk[i] == DR_PREFIX && strncmp(name, r->pfx[i], strlen(r->pfx[i])) == 0) return 1;
    }
    return 0;
}

#define AT_ARITH (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL)

static void dft_complete(Attr *a, Attr *d, int mode) {
    int typed;
    if (mode != DM_STRUCT) {
        typed = (a->has & (AT_ARITH | AT_CHAR | AT_BIT | AT_AREA | AT_OFFSET | AT_LABEL | AT_POINTER | AT_ENTRY |
                           AT_FILE | AT_BUILTIN | AT_CONDITION | AT_RETURNS)) || a->pic || a->fattrs || a->env || a->event;
        if (!typed) {
            if (d->has & (AT_CHAR | AT_BIT)) {
                a->has |= d->has & (AT_CHAR | AT_BIT);
                if (!a->lenx && !a->lenstar) { a->lenx = d->lenx; a->lenstar = d->lenstar; }
            } else if (d->pic) a->pic = d->pic;
            else if (d->has & AT_BUILTIN) a->has |= AT_BUILTIN;
            else if (d->has & (AT_POINTER | AT_LABEL | AT_AREA | AT_OFFSET)) {
                a->has |= d->has & (AT_POINTER | AT_LABEL | AT_AREA | AT_OFFSET);
                if ((d->has & AT_AREA) && !a->lenx && !a->lenstar) a->lenx = d->lenx;
                if (d->has & AT_OFFSET) a->offarea = d->offarea;
            } else if (d->has & AT_ARITH) {
                a->has |= d->has & AT_ARITH;
                if ((d->has & AT_PREC) && !(a->has & AT_PREC)) { a->has |= AT_PREC; a->p = d->p; a->q = d->q; }
            }
        } else if (a->has & AT_ARITH) {
            int had;
            had = a->has;
            if (!(a->has & (AT_FIXED | AT_FLOAT))) a->has |= d->has & (AT_FIXED | AT_FLOAT);
            if (!(a->has & (AT_BINARY | AT_DECIMAL))) a->has |= d->has & (AT_BINARY | AT_DECIMAL);
            /* a precision written beside the rule's attributes, for the
             * type they make: FIXED BIN(31) */
            if ((d->has & AT_PREC) && !(had & AT_PREC) &&
                (a->has & (AT_FIXED | AT_FLOAT)) == (d->has & (AT_FIXED | AT_FLOAT)) &&
                (a->has & (AT_BINARY | AT_DECIMAL)) == (d->has & (AT_BINARY | AT_DECIMAL))) {
                a->has |= AT_PREC; a->p = d->p; a->q = d->q;
            }
        }
        if ((a->has & AT_CHAR) && !(a->has & (AT_VARYING | AT_NONVAR))) a->has |= d->has & (AT_VARYING | AT_NONVAR);
        if (mode == DM_VAR && !a->ndim && d->ndim) {
            int i;
            a->ndim = d->ndim;
            for (i = 0; i < d->ndim; i++) { a->lo[i] = d->lo[i]; a->hi[i] = d->hi[i]; a->dimstar[i] = d->dimstar[i]; }
        }
    }
    if ((mode == DM_VAR || mode == DM_STRUCT) && !(a->has & (AT_FILE | AT_CONDITION | AT_BUILTIN | AT_ENTRY)) && !a->fattrs && !a->env) {
        if (!a->sc && d->sc && !((a->has & AT_EXTERNAL) && d->sc != SC_STATIC)) { a->sc = d->sc; a->based = d->based; a->ctl = d->ctl; }
        if (!(a->has & (AT_EXTERNAL | AT_INTERNAL)) && !(d->has & AT_EXTERNAL && a->sc && a->sc != SC_STATIC))
            a->has |= d->has & (AT_EXTERNAL | AT_INTERNAL);
    }
    if (mode != DM_DESC && !(a->has & (AT_ALIGNED | AT_UNALIGNED))) a->has |= d->has & (AT_ALIGNED | AT_UNALIGNED);
}

/* VALUE: the precision, length or size of a type that has none */
static void dft_value(Attr *a, Dft *r) {
    int i;
    for (i = 0; i < r->nval; i++) {
        Attr *v;
        v = &r->val[i];
        if ((a->has & AT_ARITH) && !(a->has & AT_PREC) && !a->pic && (v->has & AT_ARITH) && (v->has & AT_PREC)) {
            int sc, ba;
            sc = (a->has & AT_FLOAT) ? AT_FLOAT : AT_FIXED;
            ba = (a->has & AT_DECIMAL) ? AT_DECIMAL : AT_BINARY;
            if ((v->has & (AT_FIXED | AT_FLOAT)) && !(v->has & sc)) continue;
            if ((v->has & (AT_BINARY | AT_DECIMAL)) && !(v->has & ba)) continue;
            a->has |= AT_PREC;
            a->p = v->p;
            a->q = v->q;
        } else if ((a->has & (AT_CHAR | AT_BIT)) && !a->lenx && !a->lenstar && (v->has & a->has & (AT_CHAR | AT_BIT)) && v->lenx) {
            a->lenx = v->lenx;
        } else if ((a->has & AT_AREA) && !a->lenx && !a->lenstar && (v->has & AT_AREA) && v->lenx) {
            a->lenx = v->lenx;
        }
    }
}

static void dft_apply(Blk *b, char *name, Attr *a, int mode) {
    Dft *hit[64];
    int n;
    int i;
    if (a->has & AT_SYSTEM) return;
    if (mode == DM_DESC && !a->has && !a->ndim && !a->pic && !a->sc) return;   /* a null descriptor */
    n = 0;
    for (; b && n == 0; b = b->up) {
        Dft *r;
        for (r = b->dft; r && n < 64; r = r->next)
            if (dft_matches(r, name, mode == DM_DESC)) hit[n++] = r;
    }
    for (i = 0; i < n; i++) dft_complete(a, hit[i]->a, mode);
    if (mode != DM_STRUCT)
        for (i = 0; i < n; i++) dft_value(a, hit[i]);
}
static Sym *struct_decl(Blk *b, Decl **dp);
static void entry_decl(Blk *b, Decl *d);
static Ast *entry_shape(Decl *d, Blk *b);
static char *proc_link(Ast *proc, Blk *b);
static char *link_spelling(char *nm);

/* IBM's subscripted label prefixes (beyond G): each label named
 * "L(i,j)" sets that element of the block's LABEL array L, made its
 * INITIAL -- * for the elements no prefix names, which are not set. */
static int sym_nelem(Sym *s);
static int len_dyn(Sym *s);

static int lbl_of_array(Sym *k, char *nm, int n) {
    return k->kind == SK_LABEL && strncmp(k->name, nm, (size_t)n) == 0 && k->name[n] == '(';
}

static void lbl_array(Blk *b, Sym *l, char *nm, int nl) {
    Sym *a;
    Sym *k;
    Ast **items;
    Ast *last;
    int n;
    int i;
    char m[300];
    a = blk_find(b, nm);
    if (!a || a->kind != SK_VAR || a->ty.k != TK_LABEL || a->ndim == 0) {
        sprintf(m, "%s: a subscripted label prefix sets an element of a LABEL array this block declares", l->name);
        pl_error_at(l->line, m);
        return;
    }
    if (a->sc != SC_AUTO || a->dyn || !a->at || (a->at->has & AT_INIT)) {
        sprintf(m, "%s: the LABEL array label prefixes set is AUTOMATIC, its bounds constants, with no INITIAL", a->name);
        pl_error_at(l->line, m);
        return;
    }
    n = sym_nelem(a);
    if (n > 65536) { pl_error_at(l->line, "a LABEL array set by label prefixes has at most 65536 elements"); return; }
    items = calloc((size_t)n, sizeof(Ast *));
    if (!items) { fdputs("pli: out of memory\n", 2); exit(1); }
    for (k = b->syms; k; k = k->next) {
        int sub[MAX_DIM];
        int ns;
        int idx;
        char *q;
        if (!lbl_of_array(k, nm, nl)) continue;
        ns = 0;
        for (q = k->name + nl + 1; *q && *q != ')' && ns < MAX_DIM; ) {
            sub[ns++] = (int)strtol(q, &q, 10);
            if (*q == ',') q++;
        }
        if (ns != a->ndim) {
            sprintf(m, "%s has %d subscript%s; %s has %d dimension%s", k->name, ns, ns == 1 ? "" : "s",
                    a->name, a->ndim, a->ndim == 1 ? "" : "s");
            pl_error_at(k->line, m);
            continue;
        }
        idx = 0;
        for (i = 0; i < ns && idx >= 0; i++) {
            if (sub[i] < a->lo[i] || sub[i] >= a->lo[i] + a->ext[i]) idx = -1;
            else idx = idx * a->ext[i] + (sub[i] - a->lo[i]);
        }
        if (idx < 0) { sprintf(m, "%s is outside %s's bounds", k->name, a->name); pl_error_at(k->line, m); continue; }
        if (items[idx]) { sprintf(m, "%s is a label prefix twice", k->name); pl_error_at(k->line, m); continue; }
        items[idx] = new_ast(E_REF, k->line);
        items[idx]->s = k->name;
    }
    last = NULL;
    for (i = 0; i < n; i++) {
        Ast *e;
        e = items[i];
        if (!e) { e = new_ast(E_REF, l->line); e->s = "*"; }
        if (last) last->next = e; else a->at->init = e;
        last = e;
    }
    a->at->has |= AT_INIT;
    free(items);
}

static void lbl_arrays(Blk *b) {
    Sym *l;
    for (l = b->syms; l; l = l->next) {
        Sym *k;
        char *p;
        int nl;
        if (l->kind != SK_LABEL || !(p = strchr(l->name, '('))) continue;
        nl = (int)(p - l->name);
        /* each array once, at the first of its prefixes */
        for (k = b->syms; k != l && !lbl_of_array(k, l->name, nl); k = k->next) ;
        if (k == l) {
            char nm[256];
            snprintf(nm, sizeof(nm), "%.*s", nl, l->name);
            lbl_array(b, l, nm, nl);
        }
    }
}

/* Enter the declarations, labels and internal procedures one
 * statement immediately holds; for a group, those of its body too (a
 * DO group is no block: its names are the block's). */
/* IBM's LIKE (beyond G).  The structure a LIKE names: in a DECLARE of
 * the statements (not inside a nested block), qualified A.B as a
 * reference is; its major structure in *majp.  NULL if none. */
static Decl *like_in(Ast *list, char *nm, Decl **majp) {
    Decl *d;
    Decl *f;
    Decl *maj;
    char first[256];
    char *dot;
    snprintf(first, sizeof(first), "%s", nm);
    dot = strchr(first, '.');
    if (dot) *dot = 0;
    for (; list; list = list->next) {
        if (list->k == S_DECL && !(list->flags & 1)) {
            maj = NULL;
            for (d = list->decls; d; d = d->next) {
                if (d->level <= 1) maj = d;
                if (!d->level || strcmp(d->name, first) != 0) continue;
                if (dot) {
                    /* A.B.C: each name a member, at any depth, of the one before */
                    char *rest;
                    Decl *at;
                    rest = nm + (dot - first) + 1;
                    at = d;
                    while (at && *rest) {
                        char part[256];
                        char *e;
                        Decl *m;
                        snprintf(part, sizeof(part), "%s", rest);
                        e = strchr(part, '.');
                        if (e) *e = 0;
                        rest = rest + strlen(part) + (e ? 1 : 0);
                        for (m = at->next; m && m->level > at->level; m = m->next)
                            if (strcmp(m->name, part) == 0) break;
                        at = m && m->level > at->level ? m : NULL;
                    }
                    if (!at) continue;
                    d = at;
                }
                if (d->a.likegen || (d->next && d->next->level > d->level)) { *majp = maj; return d; }
            }
        }
        if (list->k == S_PROC || list->k == S_BEGIN || list->k == S_PACKAGE) continue;
        if (list->body && (f = like_in(list->body, nm, majp))) return f;
        if (list->els && (f = like_in(list->els, nm, majp))) return f;
        if (list->y && list->k != S_ON && (f = like_in(list->y, nm, majp))) return f;
    }
    return NULL;
}

/* d LIKE s: copies of s's members after d, their levels under d's
 * (IBM's rules: s major or minor, known in d's block; neither s nor
 * anything in its major structure has LIKE, written or made) */
static void like_expand(Blk *b, Decl *d) {
    Decl *t;
    Decl *maj;
    Decl *m;
    Decl *x;
    Decl **tail;
    Decl *after;
    Blk *bb;
    char em[300];
    if (d->a.likegen != 1 || !d->a.like) return;
    if (d->next && d->next->level > d->level) {
        pl_error_at(d->a.likeline, "a structure with LIKE has no members of its own (IBM's rule)");
        d->a.like = NULL;
        return;
    }
    t = NULL;
    maj = NULL;
    for (bb = b; bb && !t; bb = bb->up)
        if (bb->node) t = like_in(bb->node->body, d->a.like, &maj);
    if (!t) {
        snprintf(em, sizeof(em), "%.60s: LIKE names no structure", d->a.like);
        d->a.like = NULL;
        pl_error_at(d->a.likeline, em);
        return;
    }
    d->a.like = NULL;
    for (m = maj; m && (m == maj || m->level > maj->level); m = m->next)
        if (m->a.likegen || m->a.refer) {
            snprintf(em, sizeof(em), "LIKE %.60s: a structure %s (IBM's rule)", t->name,
                     m->a.refer ? "with a REFER" : "LIKE has made, or with a LIKE in it, is not LIKE's to copy");
            pl_error_at(d->a.likeline, em);
            return;
        }
    /* no level number: a major structure, as GC28-8201-4's own
     * DCL A LIKE B (INITIAL, rule 15) */
    if (d->level == 0) d->level = 1;
    after = d->next;
    tail = &d->next;
    for (m = t->next; m && m->level > t->level; m = m->next) {
        x = malloc(sizeof(Decl));
        if (!x) { fdputs("pli: out of memory\n", 2); exit(1); }
        *x = *m;
        x->level = d->level + (m->level - t->level);
        x->line = d->line;
        x->a.likegen = 2;
        *tail = x;
        tail = &x->next;
    }
    *tail = after;
}

static void env_stmt(Blk *b, Ast *s) {
    int i;
    for (i = 0; i < s->nlbl; i++) {
        Sym *l;
        if (s->k == S_PROC) break;   /* the procedure's name: below */
        if (s->k == S_ENTRY) break;  /* an entry constant, declared with the procedure's */
        l = new_sym(b, s->lbl[i], SK_LABEL, s->line);
        l->ty.k = TK_LABEL;
        l->proc = s;
    }
    switch (s->k) {
    case S_DECL: {
        Decl *d;
        const_env = b;
        if (!(s->flags & 1))
            for (d = s->decls; d; d = d->next)
                if (d->a.like) like_expand(b, d);
        if (s->flags & 1) {
            /* DEFINE CONSTANT: each name's VALUE, its type declared or
             * the value's own */
            for (d = s->decls; d; d = d->next) {
                Sym *v;
                v = new_sym(b, d->name, SK_CONST, d->line);
                v->at = &d->a;
                if (!d->a.value) { pl_error_at(d->line, "a named constant needs VALUE(e) (G 2.4.11.2)"); continue; }
                if (d->a.has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT)) sym_type(v, &d->a, d->line);
                v->kind = SK_CONST;
            }
            break;
        }
        for (d = s->decls; d; d = d->next) {
            Sym *v;
            if (d->level == 1 && !(d->next && d->next->level > 1) && !pl_strict) {
                /* IBM's: a level 1 with no members is the name alone
                 * (beyond G, where a level number begins a structure,
                 * G 4.3.3) */
                d->level = 0;
            }
            if (d->level) {
                /* a structure: this declaration and those deeper after it */
                Decl *dd;
                dd = d;
                struct_decl(b, &dd);
                d = dd;
                continue;
            }
            if (d->a.value) pl_error_at(d->line, "VALUE is for DEFINE CONSTANT");
            if (d->a.has & AT_GENERIC) {
                if (d->a.has & ~(AT_GENERIC | AT_INTERNAL | AT_EXTERNAL)) pl_error_at(d->line, "GENERIC is a name's only attribute");
                v = new_sym(b, d->name, SK_GENERIC, d->line);
                v->at = &d->a;
                continue;
            }
            if ((d->a.has & (AT_ENTRY | AT_RETURNS)) && !(d->a.has & AT_BUILTIN)) {
                Sym *pv;
                pv = blk_find(b, d->name);
                if ((d->a.has & AT_VARIABLE) || d->a.ndim || (pv && pv->pidx >= 0 && !pv->at)) {
                    /* an ENTRY variable or parameter: a value, its
                     * descriptors kept for calls through it */
                    Sym *v;
                    if (pv && pv->pidx >= 0 && !pv->at) { v = pv; v->sc = SC_PARAM; v->line = d->line; }
                    else { v = new_sym(b, d->name, SK_VAR, d->line); v->sc = d->a.sc ? d->a.sc : SC_AUTO; }
                    v->at = &d->a;
                    memset(&v->ty, 0, sizeof(v->ty));
                    v->ty.k = TK_ENTRY;
                    sym_dims(v, &d->a, d->line);
                    v->edesc = entry_shape(d, b);
                    continue;
                }
                entry_decl(b, d);
                continue;
            }
            v = blk_find(b, d->name);
            dft_apply(b, d->name, &d->a, v && v->kind == SK_VAR && v->pidx >= 0 && !v->at ? DM_DATA : DM_VAR);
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
            if ((d->a.has & AT_EXTERNAL) && v->sc == SC_AUTO && !d->a.sc) v->sc = SC_STATIC;
            if (d->a.has & AT_CONDITION) {
                /* a programmer-named condition (G CH87): a STATIC word
                 * whose address names it, the same word for EXTERNAL
                 * ones of every compilation */
                if (d->a.sc || d->a.ndim || (d->a.has & ~(AT_CONDITION | AT_EXTERNAL | AT_INTERNAL)))
                    pl_error_at(d->line, "a CONDITION has no other attributes but EXTERNAL or INTERNAL");
                v->sc = SC_STATIC;
                v->iscond = 1;
                v->at = &d->a;
                v->ty = ty_fixbin(31);
            } else
            sym_type(v, &d->a, d->line);
            sym_dims(v, &d->a, d->line);
            if (d->a.has & AT_EXTERNAL) {
                if (v->kind == SK_FILE) {
                    /* below */
                } else if (v->kind == SK_VAR) {
                    if (v->sc != SC_STATIC && !is_ctl(v)) pl_error_at(d->line, "an EXTERNAL variable is STATIC (G 4.x)");
                    v->isext = 1;
                }
            }
            if (v->kind == SK_FILE) {
                /* a file constant: a STATIC word the run time's file is
                 * kept in; EXTERNAL unless INTERNAL (G 4.5.5), one for
                 * every compilation, by its name */
                v->sc = SC_STATIC;
                if (!(d->a.has & AT_INTERNAL)) v->isext = 1;
            }
            if (b->node && b->node->k == S_PACKAGE && v->kind == SK_VAR && v->sc != SC_STATIC && v->sc != SC_BASED)
                pl_error_at(d->line, "a package holds STATIC and BASED variables and constants (G App. B.3 item 6)");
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
        entry_syms(s, b);
        break;
    }
    case S_ENTRY:
        if (!s->eidx) pl_error_at(s->line, "an ENTRY statement is in its procedure's own block, not in a group, a BEGIN block or an IF");
        break;
    case S_ON:
        b->has_on = 1;
        if (s->y) env_stmt(b, s->y);     /* the ON-unit's procedure */
        break;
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
    if (blk_all_tail) blk_all_tail->allnext = b; else blk_all = b;
    blk_all_tail = b;
    b->proc = node->k == S_PROC ? node : node->k == S_PACKAGE ? NULL : up->proc;
    b->cpon = node->cpon;
    b->cpoff = node->cpoff;
    b->chk = node->chk;
    b->nochk = node->nochk;
    b->onslot = -1;
    node->blk = b;
    b->dfttail = &b->dft;
    dft_collect(b, node->body);
    if (node->k == S_PROC) b->link = proc_link(node, up);
    if (node->k == S_PACKAGE) b->link = link_spelling(node->lbl[0]);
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
        {
            /* ENTRY statements (IBM's): numbered, and their parameters
             * the procedure's too, after its own -- the body's list */
            Ast *e;
            int k;
            k = 0;
            for (e = node->body; e; e = e->next) {
                if (e->k != S_ENTRY) continue;
                k = k + 1;
                e->eidx = k;
                e->eproc = node;
                for (pa = e->args; pa; pa = pa->next) {
                    if (blk_find(b, pa->s)) continue;
                    s = new_sym(b, pa->s, SK_VAR, pa->line);
                    s->pidx = i;
                    s->sc = SC_PARAM;
                    i = i + 1;
                }
            }
            node->eidx = k;
            b->nuparm = i;
        }
    }
    env_stmts(b, node->body);
    lbl_arrays(b);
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
static Sym *pu_thunk[MAX_UNIT];    /* a thunk unit: the procedure it calls */
static Ast *pu_esig[MAX_UNIT];     /* an entry's stub: the entry's shape, or
                                    * the procedure for its primary entry */
static Ast *pu_ebody[MAX_UNIT];    /* ... and the procedure whose body it calls */
static int pl_nunits;              /* the units the backend is given, thunks too */
static Node pl_program;
static Ast *pl_main;               /* the OPTIONS(MAIN) procedure */

static char *pl_strcat3(char *a, char *b, char *c) {
    char *p;
    p = malloc(strlen(a) + strlen(b) + strlen(c) + 1);
    if (!p) { fdputs("pli: out of memory\n", 2); exit(1); }
    strcpy(p, a); strcat(p, b); strcat(p, c);
    return p;
}

/* A name as the assembler takes it.  PL/I's # is SLOW-32's
 * assembler's comment, and an operand's name ends at @, so they are
 * spelled _hash_ and _at_ there: no PL/I name has a lower-case letter,
 * so none is spelled so.  pli370's back end has its own (an MVS name
 * keeps its # and @) */
static char *link_spelling(char *nm) {
#ifdef PLI_TARGET_S370
    return nm;
#else
    char *p;
    char *q;
    int n;
    if (!strchr(nm, '#') && !strchr(nm, '@')) return nm;
    n = 0;
    for (q = nm; *q; q++) n += *q == '#' ? 6 : *q == '@' ? 4 : 1;
    p = malloc((size_t)n + 1);
    if (!p) { fdputs("pli: out of memory\n", 2); exit(1); }
    n = 0;
    for (q = nm; *q; q++) {
        if (*q == '#') { memcpy(p + n, "_hash_", 6); n += 6; }
        else if (*q == '@') { memcpy(p + n, "_at_", 4); n += 4; }
        else p[n++] = *q;
    }
    p[n] = 0;
    return p;
#endif
}

/* An external procedure links by its name, of any length (pli370's
 * back end hashes one past 8 characters); an internal one by
 * HOST.NAME, local to the object. */
static int pkg_exports(Ast *pkg, char *name) {
    Ast *e;
    if (pkg->hasargs == 2) return 1;
    for (e = pkg->args; e; e = e->next)
        if (strcmp(e->s, name) == 0) return 1;
    return 0;
}

static char *proc_link(Ast *proc, Blk *b) {
    if (b != pl_outer && b->node && b->node->k == S_PACKAGE) {
        /* a package's procedure: exported, its own name; else local */
        if (!pkg_exports(b->node, proc->lbl[0])) return pl_strcat3(b->link, ".", link_spelling(proc->lbl[0]));
        b = pl_outer;
    }
    if (b == pl_outer) return link_spelling(proc->lbl[0]);
    return pl_strcat3(b->proc->blk->link, ".", link_spelling(proc->lbl[0]));
}

/* A procedure's ENTRY statements' names, declared where its own is:
 * entry constants that link by their names.  Each is given its shape
 * (entry_shapes) once the procedure's block is made. */
static void entry_syms(Ast *proc, Blk *b) {
    Ast *e;
    for (e = proc->body; e; e = e->next) {
        Sym *p;
        if (e->k != S_ENTRY || e->nlbl != 1) continue;
        p = new_sym(b, e->lbl[0], SK_PROC, e->line);
        p->ty.k = TK_ENTRY;
        p->proc = e;
        p->link = proc_link(e, b);
    }
}

/* An ENTRY's shape: the procedure its callers see -- its parameters,
 * copies of the procedure's at their places in its own list, and its
 * RETURNS -- as entry_shape makes one of a declared ENTRY.  Its stub
 * (lower_entry_stub) calls the procedure's body. */
static Ast *entry_sig(Ast *e, Sym *es) {
    Ast *proc;
    Ast *fake;
    Blk *fb;
    Ast *pa;
    Ast *last;
    int i;
    proc = e->eproc;
    fake = new_ast(S_PROC, e->line);
    fake->lbl = e->lbl;
    fake->nlbl = 1;
    fake->ret = e->ret;
    fake->flags = e->flags & F_RECURSIVE;
    fake->eproc = e;
    fake->eidx = e->eidx;
    fb = calloc(1, sizeof(Blk));
    if (!fb) { fdputs("pli: out of memory\n", 2); exit(1); }
    fb->up = proc->blk->up;    /* an internal one's callers pass the link they pass it */
    fb->node = fake;
    fb->proc = fake;
    fb->link = es->link;
    fb->done = 1;
    fake->blk = fb;
    last = NULL;
    i = 0;
    for (pa = e->args; pa; pa = pa->next, i++) {
        Sym *o;
        Sym *ns;
        Sym *nx;
        Ast *a2;
        a2 = new_ast(E_REF, pa->line);
        a2->s = pa->s;
        if (last) last->next = a2; else fake->args = a2;
        last = a2;
        o = blk_find(proc->blk, pa->s);
        ns = new_sym(fb, pa->s, SK_VAR, pa->line);
        if (!o) continue;
        nx = ns->next;
        *ns = *o;
        ns->next = nx;
        ns->blk = fb;
        ns->pidx = i;
    }
    return fake;
}

/* the unit of a procedure with ENTRY statements: its body */
static char *body_link(Ast *proc) {
    return pl_strcat3(proc->blk->link, ".body", "");
}

/* every ENTRY statement's name given its shape, the blocks all made */
static void entry_shapes(void) {
    Blk *b;
    for (b = pl_outer; b; b = b == pl_outer ? blk_all : b->allnext) {
        Sym *s;
        for (s = b->syms; s; s = s->next)
            if (s->kind == SK_PROC && s->proc && s->proc->k == S_ENTRY && s->proc->eproc) {
                Ast *e;
                e = s->proc;
                e->esig = entry_sig(e, s);
                s->proc = e->esig;
            }
    }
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
        case S_ON: if (list->y) unit_add(list->y, up); break;
        case S_DO: case S_SELECT: units_in(list->body, up); if (list->els) units_in(list->els, up); break;
        case S_WHEN: units_in(list->y, up); break;
        case S_IF: units_in(list->y, up); if (list->els) units_in(list->els, up); break;
        default: break;
        }
    }
}

/* --- structures and unions (G 2.4.11; App. B.2 item 3) --------------- */

static int align_up(int v, int a) { return a > 1 ? (v + a - 1) / a * a : v; }

static int own_nelem(Sym *s) {
    int n;
    int i;
    n = 1;
    for (i = 0; i < s->ndim; i++) n = n * s->ext[i];
    return n;
}

/* UNALIGNED in effect for a member: its own ALIGNED or UNALIGNED, else
 * the nearest containing structure's, else the default -- UNALIGNED
 * for strings and pictures, ALIGNED for the rest (GC28-8201-4) */
static int mem_unaligned(Sym *m) {
    Sym *x;
    for (x = m; x; x = x->parent)
        if (x->at && (x->at->has & (AT_ALIGNED | AT_UNALIGNED))) return (x->at->has & AT_UNALIGNED) != 0;
    return m->ty.k == TK_CHAR || m->ty.k == TK_BIT || m->ty.k == TK_PIC;
}

/* a member element's alignment in a structure, IBM's (GC28-8201-4
 * Figures K-1, K-2): halfword FIXED BINARY(15), fullword the longer and
 * short floats, doubleword the long, byte the rest; UNALIGNED takes
 * arithmetic data and strings to the byte (pointers, files, labels,
 * entries, areas and events cannot be unaligned).  A VARYING string
 * ALIGNED is halfword, as the Optimizer has it: its length prefix */
static int mem_align(Sym *m) {
    PTy t;
    int un;
    t = m->ty;
    un = mem_unaligned(m);
    switch (t.k) {
    case TK_FIXBIN: return un ? 1 : t.p <= 15 ? 2 : 4;
    case TK_FLTBIN: return un ? 1 : t.p > 21 ? 8 : 4;
    case TK_FLTDEC: return un ? 1 : t.p > 6 ? 8 : 4;
    case TK_FIXDEC: case TK_BIT: case TK_PIC: return 1;
    case TK_CHAR: return t.var && !un ? 2 : 1;
    default: return ty_align(t);
    }
}

/* G leaves a structure's layout to the implementation; pli maps it as
 * IBM's compilers do (GC28-8201-4 Section K, "Structure Mapping"; the
 * Optimizer and PL/I for MVS & VM the same), so that a record or a
 * control block a PL/I (F) program shares has the same offsets.  Minor
 * structures first, each then a unit of known length, alignment and
 * offset from a doubleword boundary; a structure's members are combined
 * in pairs: the next member at the first position after the unit that
 * its alignment (and, a minor structure, its offset) allows, and the
 * unit shifted toward it as far as the unit's own alignment allows, so
 * that the padding between members is the least.  A structure's length
 * is its members' and the padding between them; dimensioned, each
 * element is padded to its alignment, so that every element has the
 * same offset.  Differences from PL/I (F)'s: a VARYING string keeps its
 * two-byte length in its storage, as the Optimizer's does (F keeps it
 * in a descriptor), and an UNALIGNED bit string takes whole bytes.  A
 * structure holding REFER is laid out in order, each member at its
 * alignment, as lay_walk finds offsets at run time. */
/* a member's alignment in bits: a packed bit string's 1 */
static int mem_abits(Sym *m) {
    if (m->packed) return 1;
    if (m->ty.k == TK_STRUCT) return m->abits;
    return m->align * 8;
}

/* its length in bits, every element */
static int mem_lbits(Sym *m) {
    if (m->packed) return m->ty.len;
    if (m->ty.k == TK_STRUCT && !m->ndim) return m->bits;
    return m->size * own_nelem(m) * 8;
}

/* the major structure's members' byte offsets and first bits, from
 * their positions in bits: off from the parent's first byte, boff the
 * bit of the member's first byte */
static void struct_fix_offsets(Sym *s, int abs) {
    Sym *m;
    for (m = s->members; m; m = m->sib) {
        int a;
        a = abs + m->relbits;
        m->off = a / 8 - abs / 8;
        m->boff = a % 8;
        if (m->ty.k == TK_STRUCT) struct_fix_offsets(m, m->ndim ? a - a % 8 : a);
    }
}

static void struct_layout(Sym *s) {
    Sym *m;
    Sym *maj;
    int al;
    if (s->ty.k != TK_STRUCT) {
        s->size = ty_bytes(s->ty);
        s->align = s->parent ? mem_align(s) : ty_align(s->ty);
        if (s->size < 1) s->size = 1;
        s->dwoff = 0;
        /* an UNALIGNED bit string of a known length, not dimensioned,
         * in a structure that is neither a union nor laid out at run
         * time: packed to the bit (GC28-8201-4 Figure K-2) */
        s->packed = s->parent && s->ty.k == TK_BIT && s->ty.len > 0 && s->ndim == 0 && !s->parent->isunion &&
                    mem_unaligned(s);
        for (maj = s; maj->parent; maj = maj->parent) ;
        if (s->packed && (maj->refm || maj->adyn)) s->packed = 0;
        return;
    }
    for (maj = s; maj->parent; maj = maj->parent) ;
    for (m = s->members; m; m = m->sib) struct_layout(m);
    al = 1;
    if (s->isunion || maj->refm || maj->adyn) {
        int off;
        int max;
        off = 0;
        max = 0;
        for (m = s->members; m; m = m->sib) {
            int sz;
            if (m->align > al) al = m->align;
            sz = m->referk ? 0 : m->size * own_nelem(m);   /* REFER: the generation's */
            if (s->isunion) {
                m->off = 0;
                if (sz > max) max = sz;
            } else {
                off = align_up(off, m->align);
                m->off = off;
                off = off + sz;
            }
            m->relbits = m->off * 8;
        }
        s->align = al;
        s->dwoff = 0;
        s->size = align_up(s->isunion ? max : off, al);
        s->bits = s->size * 8;
    } else {
        /* the pairing, in bits: positions in a model of doublewords
         * (begin and end of the unit, ub and ue); a member's relbits
         * is its position until the unit's start is known */
        int ub, ue, ab;
        ub = ue = 0;
        ab = 1;
        for (m = s->members; m; m = m->sib) {
            int lb;
            int a;
            lb = mem_lbits(m);
            a = mem_abits(m);
            if (m == s->members) {
                ub = m->ty.k == TK_STRUCT ? m->dwoff % a : 0;
                m->relbits = ub;
                ue = ub + lb;
                ab = a;
            } else {
                int p;
                int sh;
                int want;
                Sym *x;
                want = m->ty.k == TK_STRUCT ? m->dwoff % a : 0;
                p = ue;
                while (p % a != want) p++;
                /* the unit toward it: by its alignment's multiples */
                sh = (p - ue) / ab * ab;
                if (sh) {
                    for (x = s->members; x != m; x = x->sib) x->relbits += sh;
                    ub += sh;
                }
                m->relbits = p;
                ue = p + lb;
                if (a > ab) ab = a;
            }
        }
        for (m = s->members; m; m = m->sib) m->relbits -= ub;
        s->bits = ue - ub;
        /* dimensioned, each element begins at a byte */
        if (s->ndim) {
            int d;
            d = ub % 8;
            for (m = s->members; m; m = m->sib) m->relbits += d;
            s->bits += d;
            ub -= d;
            if (ab < 8) ab = 8;
        }
        s->dwoff = ub % 64;
        s->abits = ab;
        s->align = ab / 8 > 1 ? ab / 8 : 1;
        s->size = (ub % 8 + s->bits + 7) / 8;
        if (s->ndim > 0) s->size = align_up(s->size, s->align);
    }
    if (s->isunion || maj->refm || maj->adyn) s->abits = s->align * 8;
    if (s->size < 1) s->size = 1;
    if (!s->parent) struct_fix_offsets(s, s->dwoff % 8);
}

/* A major structure's storage begins where IBM's mapping puts it: its
 * first byte dwoff/8 bytes past a boundary of its alignment, so every
 * member is on its own boundary in storage, not only relative to the
 * others -- an EVENT a fullword, as MVS's CS needs (GC28-8201-4 Section
 * K).  These pad bytes come before the structure in what is allocated
 * for it; its address is past them.  A BASED structure laid over storage
 * the program did not allocate is where the pointer says. */
static int str_pad(Sym *s) {
    if (s->ty.k != TK_STRUCT || s->parent || s->align <= 1) return 0;
    return (s->dwoff / 8) % s->align;
}

/* the members of s in order, depth first, into v (n of them) */
static void flat_members(Sym *s, Sym **v, int *n, int cap) {
    Sym *x;
    for (x = s->members; x; x = x->sib) {
        if (*n < cap) v[(*n)++] = x;
        if (x->members) flat_members(x, v, n, cap);
    }
}

/* G 4.7.3 Step 2: REFER in a BASED structure, its member last, the
 * member it names before it, FIXED BINARY, not in an array or union.
 * Beyond G (IBM's): more than one, and not last -- the structure's
 * offsets after one are then its generation's (dynlay). */
static void refer_check(Sym *major, Decl *d0) {
    Sym *r;
    Sym *t;
    Sym *o;
    Ast *ref;
    Sym *fl[1024];
    int nf;
    int i;
    char m[200];
    (void)d0;
    if (!(major->at && major->at->sc == SC_BASED) && major->sc != SC_BASED) {
        pl_error_at(major->refm->line, "REFER is in a BASED structure (G 4.7.2-4.7.6)");
        return;
    }
    nf = 0;
    flat_members(major, fl, &nf, 1024);
    if (nf >= 1024) { pl_error_at(major->refm->line, "a structure with REFER has at most 1023 members"); return; }
    for (r = major->refm; r; r = r->nextref) {
        int last;
        last = fl[nf - 1] == r;
        if (major->refm->nextref || !last) {
            if (pl_strict) {
                pl_error_at(r->line, "REFER's member is the structure's last, and not in an array or union (G 4.7.3 Steps 2.3, 2.5)");
                return;
            }
            major->dynlay = 1;
        }
        for (t = r; t != major; t = t->parent)
            if ((t != r && t->ndim) || t->parent->isunion) {
                pl_error_at(r->line, "REFER's member is not in an array or union (G 4.7.3 Steps 2.3, 2.5)");
                return;
            }
        for (t = r->parent; t != major; t = t->parent) t->hasref = 1;
        ref = r->referref;
        o = NULL;
        if (ref && ref->k == E_REF && !ref->args) {
            /* a member before it, by its name, qualified perhaps
             * (REFER(HY.LONG), IBM's): the names before the last its
             * structures', outermost first, some left out */
            Ast *nm[32];
            int nn;
            Ast *c;
            int bad;
            nn = 0;
            bad = 0;
            for (c = ref; c; c = c->z) {
                if (c->args || nn >= 32) bad = 1;
                else nm[nn++] = c;
            }
            for (i = 0; !bad && i < nf && fl[i] != r; i++) {
                int k;
                if (fl[i]->ty.k == TK_STRUCT || !fl[i]->name || strcmp(fl[i]->name, nm[nn - 1]->s) != 0) continue;
                k = nn - 2;
                for (t = fl[i]->parent; t && k >= 0; t = t->parent)
                    if (t->name && strcmp(t->name, nm[k]->s) == 0) k--;
                if (k >= 0) continue;
                if (o) {
                    sprintf(m, "%s: REFER's %s names more than one member: qualify it", r->name, nm[nn - 1]->s);
                    pl_error_at(r->line, m);
                    return;
                }
                o = fl[i];
            }
        }
        if (!o) { sprintf(m, "%s: REFER names a member before it (G 4.7.3 Step 2.4)", r->name); pl_error_at(r->line, m); return; }
        if (o->ty.k != TK_FIXBIN || o->ndim) {
            sprintf(m, "%s: REFER's member %s is FIXED BINARY and not an array (G 4.7.3 Step 2.3)", r->name, o->name);
            pl_error_at(r->line, m);
            return;
        }
        for (t = o->parent; t && t != major; t = t->parent)
            if (t->ndim || t->isunion) { pl_error_at(r->line, "REFER's member is not in an array or union (G 4.7.3 Step 2.3)"); return; }
        r->referto = o;
    }
}

/* every member of an adyn structure adyn too; no unions among them
 * (a union's bytes, the most of its members', are not yet found at
 * run time) */
static void adyn_mark(Sym *major, Sym *s) {
    Sym *m;
    s->adyn = 1;
    if (s->isunion) {
        char msg[200];
        sprintf(msg, "%s: a union in a structure with extents by expressions is not yet taken", s->name);
        pl_error_at(s->line, msg);
    }
    for (m = s->members; m; m = m->sib) adyn_mark(major, m);
}

/* Build the structure that begins at *dp (its level number the major
 * structure's); *dp is left at its last declaration.  The major
 * structure is the block's name; its members are reached through it. */
static Sym *struct_decl(Blk *b, Decl **dp) {
    Decl *d;
    Sym *stack[64];
    int lev[64];
    int n;
    Sym *major;
    d = *dp;
    major = blk_find(b, d->name);
    if (!(major && major->pidx >= 0 && !major->at)) dft_apply(b, d->name, &d->a, DM_STRUCT);
    if (major && major->pidx >= 0 && !major->at) {
        /* a parameter's declaration: the structure it is */
        major->line = d->line;
        major->sc = SC_PARAM;
    } else {
        major = new_sym(b, d->name, SK_VAR, d->line);
        major->sc = d->a.sc ? d->a.sc : SC_AUTO;
    }
    major->at = &d->a;
    n = 0;
    for (;;) {
        Sym *m;
        Decl *nx;
        if (d == *dp) m = major;
        else {
            m = calloc(1, sizeof(Sym));
            if (!m) { fdputs("pli: out of memory\n", 2); exit(1); }
            m->name = d->name;
            m->kind = SK_VAR;
            m->line = d->line;
            m->blk = b;
            m->addr = -1; m->lenv = -1; m->hblk = -1; m->pidx = -1; m->gname = -1;
            m->sc = major->sc;
            while (n > 0 && lev[n - 1] >= d->level) n = n - 1;
            if (n == 0) { pl_error_at(d->line, "a member's level is not below its structure's"); break; }
            m->parent = stack[n - 1];
            /* append in order */
            {
                Sym **pp;
                pp = &stack[n - 1]->members;
                while (*pp) pp = &(*pp)->sib;
                *pp = m;
            }
            if (d->a.sc) pl_error_at(d->line, "a member has its structure's storage class");
        }
        nx = d->next;
        if (nx && nx->level > d->level) {
            /* d is a structure (or a union) */
            if (d->a.has & ~(AT_UNION | AT_ALIGNED | AT_UNALIGNED | AT_INIT))
                if (d->a.has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT))
                    pl_error_at(d->line, "a structure has no data type of its own");
            m->ty.k = TK_STRUCT;
            m->isunion = (d->a.has & AT_UNION) != 0;
            m->at = &d->a;
            sym_dims(m, &d->a, d->line);
            if (n >= 64) { pl_error_at(d->line, "structures nest too deep"); break; }
            stack[n] = m;
            lev[n] = d->level;
            n = n + 1;
        } else {
            if (d == *dp) pl_error_at(d->line, "a structure without members");
            else dft_apply(b, d->name, &d->a, DM_DATA);
            sym_type(m, &d->a, d->line);
            if ((d->a.has & (AT_ENTRY | AT_RETURNS)) && !(d->a.has & AT_BUILTIN)) {
                /* an ENTRY member: a value, its descriptors kept for
                 * calls through it, as an ENTRY variable's */
                memset(&m->ty, 0, sizeof(m->ty));
                m->ty.k = TK_ENTRY;
                m->edesc = entry_shape(d, b);
            }
            sym_dims(m, &d->a, d->line);
            if (d->a.has & AT_UNION) pl_error_at(d->line, "UNION is for a structure with members");
            if (d->a.refer) {
                Sym **tl;
                m->referk = d->a.referk;
                m->referx = d->a.referx;
                m->referref = d->a.refer;
                m->line = d->line;
                if (major->refm && pl_strict) pl_error_at(d->line, "more than one REFER in a declaration (G 4.7.3 Step 1)");
                for (tl = &major->refm; *tl; tl = &(*tl)->nextref) ;
                *tl = m;
            }
        }
        if (!nx || nx->level <= (*dp)->level || nx->level == 0) break;
        d = nx;
    }
    if (major->refm) refer_check(major, *dp);
    if (major->adyn) adyn_mark(major, major);
    struct_layout(major);
    *dp = d;
    return major;
}

/* the members named nm at any depth under s, the first found */
static Sym *member_find(Sym *s, char *nm, int *count, Sym **found) {
    Sym *m;
    for (m = s->members; m; m = m->sib) {
        if (strcmp(m->name, nm) == 0) {
            *count = *count + 1;
            if (!*found) *found = m;
        }
        if (m->ty.k == TK_STRUCT) member_find(m, nm, count, found);
    }
    return *found;
}

/* --- up-level references (G 4.x; a static link) ---------------------- */

/* the procedure a procedure is declared in, NULL for the external one */
static Ast *proc_parent(Ast *p) {
    Blk *u;
    u = p->blk->up;
    if (!u || u == pl_outer) return NULL;
    return u->proc;
}

static void up_ref(Ast *r, Blk *env, Ast *proc);
static int up_in_goto;     /* the reference is a GO TO's target */

static void up_tree(Ast *e, Blk *env, Ast *proc) {
    for (; e; e = e->next) {
        if (e->k == S_PROC) continue;              /* a unit of its own */
        if (e->k == S_BEGIN) { up_tree(e->body, e->blk, proc); continue; }
        if (e->k == S_ALLOC || e->k == S_FREE) {
            /* each item: the variable, SET's and IN's, a locator, and a
             * CONTROLLED one's bounds, length and INITIAL */
            Ast *it;
            for (it = e->args; it; it = it->next) {
                up_ref(it, env, proc);
                if (it->y) up_tree(it->y, env, proc);
                if (it->rep) up_tree(it->rep, env, proc);
                if (it->els) up_tree(it->els, env, proc);
                if (it->wh) up_tree(it->wh, env, proc);
            }
            continue;
        }
        if (e->k == S_GOTO && e->x && e->x->k == E_REF) {
            up_in_goto = 1;
            up_ref(e->x, env, proc);
            up_in_goto = 0;
            continue;
        }
        if (e->k == E_FMT) {
            /* a format item: its expressions; R's name is a FORMAT
             * statement's, not a label used as a value */
            if (e->x) up_tree(e->x, env, proc);
            if (e->y) up_tree(e->y, env, proc);
            if (e->rep) up_tree(e->rep, env, proc);
            if (e->args) up_tree(e->args, env, proc);
            continue;
        }
        if (e->k == E_REF) up_ref(e, env, proc);
        else {
            if (e->x) up_tree(e->x, env, proc);
            if (e->z && e->k != E_REF) up_tree(e->z, env, proc);
            if (e->args) up_tree(e->args, env, proc);
        }
        if (e->k == E_REF) continue;
        if (e->y) up_tree(e->y, env, proc);
        if (e->rep) up_tree(e->rep, env, proc);
        if (e->wh) up_tree(e->wh, env, proc);
        if (e->un) up_tree(e->un, env, proc);
        if (e->cv) up_tree(e->cv, env, proc);
        if (e->body && e->k != S_SELECT) up_tree(e->body, env, proc);
        if (e->body && e->k == S_SELECT) up_tree(e->body, env, proc);
        if (e->els) up_tree(e->els, env, proc);
        if (e->k == S_DECL) {
            Decl *d;
            for (d = e->decls; d; d = d->next) {
                int i;
                if (d->a.lenx) up_tree(d->a.lenx, env, proc);
                for (i = 0; i < d->a.ndim; i++) {
                    if (d->a.lo[i]) up_tree(d->a.lo[i], env, proc);
                    if (d->a.hi[i]) up_tree(d->a.hi[i], env, proc);
                }
                if (d->a.init) up_tree(d->a.init, env, proc);
            }
        }
    }
}

/* a name used in proc: if it is another procedure's AUTOMATIC or
 * parameter, that procedure keeps it in its up-level area */
static void up_ref(Ast *r, Blk *env, Ast *proc) {
    Blk *b;
    Sym *s;
    Ast *c;
    s = NULL;
    for (b = env; b && b != pl_outer && !s; b = b->up) {
        Sym *t;
        s = blk_find(b, r->s);
        if (s) break;
        for (t = b->syms; t && !s; t = t->next)
            if (t->ty.k == TK_STRUCT) {
                int cnt;
                Sym *f;
                cnt = 0;
                f = NULL;
                member_find(t, r->s, &cnt, &f);
                if (f) s = t;     /* the major structure holds it */
            }
    }
    if (s && s->kind == SK_VAR && (s->sc == SC_AUTO || s->sc == SC_PARAM) && s->blk->proc != proc)
        s->upoff = 1;            /* placed below, when all are known */
    /* a label reached from another procedure, or used as a value: its
     * procedure keeps a jmp_buf, and it a number for longjmp */
    if (s && s->kind == SK_LABEL && (s->blk->proc != proc || !up_in_goto)) s->lidx = -1;
    for (c = r; c; c = c->z)
        if (c->args) up_tree(c->args, env, proc);
    if (r->cv) up_ref(r->cv, env, proc);
    if (s && s->sc == SC_BASED && s->at && s->blk->proc != proc) {
        /* its pointer, and the extents each reference evaluates (a
         * CONTROLLED one's, an ALLOCATE) */
        int i;
        if (s->at->based) up_tree(s->at->based, s->blk, proc);
        if (s->bdyn || is_ctl(s)) {
            if (s->lenx) up_tree(s->lenx, s->blk, proc);
            for (i = 0; i < s->ndim; i++) {
                if (s->lox[i]) up_tree(s->lox[i], s->blk, proc);
                if (s->hix[i]) up_tree(s->hix[i], s->blk, proc);
            }
        }
    }
    if (s && s->ty.k == TK_OFFSET && s->at && s->at->offarea)
        up_tree(s->at->offarea, s->blk, proc);     /* its area, which its value carries */
    if (s && s->sc == SC_DEFINED && s->at && s->at->defref && s->blk->proc != proc)
        up_tree(s->at->defref, s->blk, proc);
    if (s && s->sc == SC_DEFINED && s->at && s->at->pos && s->blk->proc != proc)
        up_tree(s->at->pos, s->blk, proc);
}

/* the words an adyn structure's extents take: for s and each member
 * in order, a lower bound and an extent a dimension by expressions,
 * a length by one */
static int adyn_words(Sym *s) {
    Sym *m;
    int n;
    n = (s->dyn ? 2 * s->ndim : 0) + (s->dynlen ? 1 : 0);
    for (m = s->members; m; m = m->sib) n += adyn_words(m);
    return n;
}

/* Mark every up-level reference, then lay out each procedure's area:
 * its incoming link at 0, then each variable so used -- an AUTOMATIC
 * one itself, a parameter by its address (and a CHARACTER(*) one's
 * length after it). */
static void uplevel_layout(void) {
    int u;
    Blk *b;
    for (u = 0; u < pu_n; u++) {
        Ast *par;
        up_tree(pu_ast[u]->body, pu_ast[u]->blk, pu_ast[u]);
        par = proc_parent(pu_ast[u]);
        if (par) par->blk->haskids = 1;
    }
    for (b = blk_all; b; b = b->allnext) {
        Sym *s;
        Blk *pb;
        if (!b->proc) continue;
        pb = b->proc->blk;
        if (!pb->upsize) pb->upsize = 4;
        for (s = b->syms; s; s = s->next)
            if (s->kind == SK_LABEL && s->lidx) {
                pb->njmp = pb->njmp + 1;
                s->lidx = pb->njmp;
                if (!pb->jboff) { pb->jboff = align_up(pb->upsize, 4); pb->upsize = pb->jboff + 4; }
            }
        for (s = b->syms; s; s = s->next) {
            int sz;
            int al;
            if (!s->upoff) continue;
            if (s->adyn && !s->parent) {
                /* its address, then every extent of it and its members
                 * (adyn_up): an inner procedure lays it out again */
                sz = 4 + 4 * adyn_words(s);
                al = 4;
            } else if (s->sc == SC_PARAM || s->dyn || s->dynlen) {
                /* by its address, then its bounds, then its length */
                sz = 4 + (s->dyn ? 8 * s->ndim : 0) + (len_dyn(s) ? 4 : 0);   /* what up_store stores */
                al = 4;
            } else {
                sz = s->ty.k == TK_STRUCT ? s->size * own_nelem(s) : own_nelem(s) * ty_bytes(s->ty);
                al = s->ty.k == TK_STRUCT ? s->align : ty_align(s->ty);
            }
            pb->upsize = align_up(pb->upsize, al > 0 ? al : 1);
            if (!(s->sc == SC_PARAM || s->dyn || s->dynlen)) pb->upsize += str_pad(s);
            s->upoff = pb->upsize;
            pb->upsize = pb->upsize + (sz > 0 ? sz : 1);
        }
    }
}

/* --- ENTRY declarations (G 2.4.11.3, CH44) --------------------------- */

/* DECLARE F ENTRY(descriptors) [RETURNS(...)] [EXTERNAL]: a procedure
 * compiled elsewhere, its parameters described.  It is given the shape
 * of a procedure without a body -- a tree with parameters named P1..Pn
 * and a block holding them, typed by the descriptors -- so that a call
 * to it is a call to an internal procedure but for the name. */
static void entry_decl(Blk *b, Decl *d) {
    Sym *p;
    p = new_sym(b, d->name, SK_PROC, d->line);
    p->ty.k = TK_ENTRY;
    if (d->a.bad) {
        /* an attribute refused: when the entry is called, as a shared
         * include declares entries a program need not use */
        char m[300];
        if (d->a.badwhen) snprintf(m, sizeof(m), "%s: %s is not yet taken (%s)", d->name, d->a.bad, d->a.badwhen);
        else snprintf(m, sizeof(m), "%s: %s", d->name, d->a.bad);
        p->bad = pl_save(m, (int)strlen(m));
    }
    p->s370opts = d->a.s370opts;
    p->bare = !d->a.hasdesc;
    p->proc = entry_shape(d, b);
    p->link = link_spelling(d->name);
}

/* the descriptors of an ENTRY attribute as a procedure without a body */
static Ast *entry_shape(Decl *d, Blk *b) {
    Ast *fake;
    Blk *fb;
    Ast *last;
    int i;
    (void)b;
    fake = new_ast(S_PROC, d->line);
    fake->lbl = malloc(sizeof(char *));
    fake->lbl[0] = d->name;
    fake->nlbl = 1;
    fake->ret = d->a.ret;
    fb = calloc(1, sizeof(Blk));
    if (!fb) { fdputs("pli: out of memory\n", 2); exit(1); }
    fb->up = pl_outer;
    fb->node = fake;
    fb->proc = fake;
    fb->link = link_spelling(d->name);
    fb->done = 1;
    fake->blk = fb;
    last = NULL;
    for (i = 0; i < d->a.ndesc; i++) {
        Sym *ps;
        Ast *pa;
        char nm[16];
        sprintf(nm, "P%d", i + 1);
        pa = new_ast(E_REF, d->line);
        pa->s = pl_save(nm, (int)strlen(nm));
        if (last) last->next = pa; else fake->args = pa;
        last = pa;
        ps = new_sym(fb, pa->s, SK_VAR, d->line);
        ps->pidx = i;
        ps->sc = SC_PARAM;
        if (d->a.desc[i].nulldesc) {
            /* no type: the argument goes as it is, and DEFAULT does
             * not give one (SC26-3114, DESCRIPTORS) */
            ps->anyarg = 1;
            ps->ty = ty_fixbin(31);
            continue;
        }
        dft_apply(b, "", &d->a.desc[i], DM_DESC);
        sym_type(ps, &d->a.desc[i], d->line);
        sym_dims(ps, &d->a.desc[i], d->line);
    }
    return fake;
}

/* --- implicit declaration (IBM's, full PL/I's; beyond G) -------------
 *
 * G declares every name (App. D.5.2).  IBM's compilers, and full PL/I,
 * declare a name that is not declared where it is used: in the
 * external procedure, AUTOMATIC, with what the DEFAULT statements in
 * force there give it, and then by its first letter, I to N FIXED
 * BINARY(15), any other FLOAT DECIMAL(6).  Its context may say more: in
 * FILE(...) or an I/O condition it is a FILE, EXTERNAL; as a locator
 * (P -> X, BASED(P), SET(P)) a POINTER.  A name written with an argument
 * list is left to G 4.5.4 (a built-in, or no declaration); so is a
 * built-in IBM's compilers take with no arguments, written alone (NULL,
 * DATE), which is the built-in.  Each draws a warning; --strict leaves
 * them all undeclared, as G has them.  Run once, after every block is
 * made, before any is laid out. */

#define IMP_VAR  0
#define IMP_FILE 1
#define IMP_PTR  2
#define IMP_COND 3   /* ON, SIGNAL or REVERT CONDITION(X): IBM's CONDITION EXTERNAL */

static Blk *imp_outer;
static int imp_ctxpass;    /* the first pass: FILE and locator contexts only */

/* IBM's built-ins that take no argument */
static int imp_bare_builtin(const char *nm) {
    static const char *bif[] = {
        "DATE", "TIME", "DATETIME", "NULL", "NULLO", "SYSNULL", "EMPTY", "ONCODE", "ONSOURCE",
        "ONCHAR", "ONFILE", "ONKEY", "ONLOC", "ONCOUNT", "ONSUBCODE", "PLIRETV",
        "PRIORITY", "STATUS", "COMPLETION", "ONFIELD", "DATAFIELD", NULL };
    int i;
    for (i = 0; bif[i]; i++)
        if (strcmp(nm, bif[i]) == 0) return 1;
    return 0;
}

/* a name declared in b or around it, or a member of a structure there */
static int imp_known(Blk *b, char *nm) {
    for (; b; b = b->up) {
        Sym *t;
        if (blk_find(b, nm)) return 1;
        for (t = b->syms; t; t = t->next)
            if (t->ty.k == TK_STRUCT) {
                int cnt;
                Sym *f;
                cnt = 0;
                f = NULL;
                member_find(t, nm, &cnt, &f);
                if (f) return 1;
            }
    }
    return 0;
}

static void imp_declare(char *nm, int ctx, int line) {
    Ast *s;
    Decl *d;
    char m[300];
    const char *what;
    s = new_ast(S_DECL, line);
    d = calloc(1, sizeof(Decl));
    if (!d) { fdputs("pli: out of memory\n", 2); exit(1); }
    d->name = nm;
    d->line = line;
    if (ctx == IMP_FILE) {
        d->a.has = AT_FILE | AT_EXTERNAL;
        what = "FILE EXTERNAL";
    } else if (ctx == IMP_PTR) {
        d->a.has = AT_POINTER;
        what = "POINTER";
    } else if (ctx == IMP_COND) {
        d->a.has = AT_CONDITION | AT_EXTERNAL;
        what = "CONDITION EXTERNAL";
    } else {
        dft_apply(imp_outer, nm, &d->a, DM_VAR);
        if ((d->a.has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT | AT_POINTER | AT_FILE |
                         AT_LABEL | AT_ENTRY | AT_AREA | AT_OFFSET | AT_BUILTIN | AT_CONDITION)) || d->a.pic || d->a.event || d->a.cplx == 1)
            what = "what the DEFAULT statements give it";
        else if (nm[0] >= 'I' && nm[0] <= 'N') {
            d->a.has |= AT_FIXED | AT_BINARY | AT_PREC;
            d->a.p = 15;
            what = "FIXED BINARY(15)";
        } else {
            d->a.has |= AT_FLOAT | AT_DECIMAL | AT_PREC;
            d->a.p = 6;
            what = "FLOAT DECIMAL(6)";
        }
    }
    s->decls = d;
    snprintf(m, sizeof(m), "%.60s is not declared: %s, as IBM's compilers declare it implicitly (G declares every name, App. D.5.2)", nm, what);
    pl_msg_at(line, "warning: ", m);
    env_stmt(imp_outer, s);
    {
        Sym *is;
        is = blk_find(imp_outer, nm);
        if (is) is->implicit = 1;
    }
}

static void imp_list(Ast *n, Blk *b);
static void imp_one(Ast *n, Blk *b, int ctx);

static void imp_ref(Ast *r, Blk *b, int ctx) {
    Ast *c;
    for (c = r; c; c = c->z) imp_list(c->args, b);
    if (r->cv) imp_ref(r->cv, b, IMP_PTR);
    /* an identifier: INITIAL's * (no value) is an E_REF named * */
    if (!r->s || !(isalpha((unsigned char)r->s[0]) || strchr("$@#", r->s[0]))) return;
    if (imp_known(b, r->s) || r->z) return;
    /* G's standard files, known undeclared */
    if (strcmp(r->s, "SYSPRINT") == 0 || strcmp(r->s, "SYSIN") == 0) return;
    if (ctx == IMP_FILE) { imp_declare(r->s, IMP_FILE, r->line); return; }
    if (r->hasargs || imp_bare_builtin(r->s)) return;
    if (imp_ctxpass && ctx != IMP_PTR && ctx != IMP_COND) return;
    imp_declare(r->s, ctx, r->line);
}

static void imp_attr(Attr *a, Blk *b) {
    int i;
    if (a->lenx) imp_one(a->lenx, b, IMP_VAR);
    imp_list(a->init, b);
    for (i = 0; i < a->ndim; i++) {
        if (a->lo[i]) imp_one(a->lo[i], b, IMP_VAR);
        if (a->hi[i]) imp_one(a->hi[i], b, IMP_VAR);
    }
    if (a->based) imp_one(a->based, b, IMP_PTR);
    if (a->defref) imp_one(a->defref, b, IMP_VAR);
    if (a->pos) imp_one(a->pos, b, IMP_VAR);
    if (a->value) imp_one(a->value, b, IMP_VAR);
    if (a->offarea) imp_one(a->offarea, b, IMP_VAR);
}

static void imp_list(Ast *n, Blk *b) {
    for (; n; n = n->next) imp_one(n, b, IMP_VAR);
}

static void imp_one(Ast *n, Blk *b, int ctx) {
    Ast *c;
    Decl *d;
    switch (n->k) {
    case E_REF:
        imp_ref(n, b, ctx);
        return;
    case S_PROC: case S_BEGIN: case S_PACKAGE:
        if (n->blk) imp_list(n->body, n->blk);
        return;
    case S_DECL:
        for (d = n->decls; d; d = d->next) imp_attr(&d->a, b);
        return;
    case S_DEFAULT: case S_LEAVE: case S_ITERATE:
        return;
    case S_GOTO: case S_CALL:
        /* a label or an entry: its subscripts or arguments only */
        if (n->x && n->x->k == E_REF) {
            for (c = n->x; c; c = c->z) imp_list(c->args, b);
            if (n->x->cv) imp_ref(n->x->cv, b, IMP_PTR);
        } else if (n->x) imp_one(n->x, b, IMP_VAR);
        return;
    case S_ON: case S_SIGNAL: case S_REVERT:
        for (c = n->args; c; c = c->next) {
            if (c->op >= C_IO && c->x) imp_one(c->x, b, IMP_FILE);
            if (c->op == C_NAMED && c->x) imp_one(c->x, b, IMP_COND);
        }
        if (n->y) imp_one(n->y, b, IMP_VAR);
        return;
    case S_OPEN: case S_CLOSE:
        for (c = n->args; c; c = c->next) {
            if (c->x) imp_one(c->x, b, IMP_FILE);
            if (c->y) imp_one(c->y, b, IMP_VAR);
            if (c->z) imp_one(c->z, b, IMP_VAR);
            if (c->rep) imp_one(c->rep, b, IMP_VAR);
        }
        return;
    case S_ALLOC:
        for (c = n->args; c; c = c->next) {
            imp_one(c, b, IMP_VAR);
            if (c->y) imp_one(c->y, b, IMP_PTR);
            if (c->rep) imp_one(c->rep, b, IMP_VAR);
            if (c->els) imp_one(c->els, b, IMP_VAR);   /* a CONTROLLED one's length */
            imp_list(c->wh, b);                         /* ... and INITIAL */
        }
        return;
    case S_LOCATE:
        if (n->x) imp_one(n->x, b, IMP_FILE);
        imp_one(n->args, b, IMP_VAR);
        if (n->args->y) imp_one(n->args->y, b, IMP_PTR);
        return;
    case S_PUT: case S_GET: case S_READ: case S_WRITE: case S_REWRITE: case S_DELETE: case S_UNLOCK:
        if (n->x) imp_one(n->x, b, IMP_FILE);
        if (n->y) imp_one(n->y, b, IMP_VAR);
        if (n->z) imp_one(n->z, b, (n->k == S_READ) ? IMP_PTR : IMP_VAR);
        if (n->rep) imp_one(n->rep, b, IMP_VAR);
        if (n->cv) imp_one(n->cv, b, IMP_VAR);
        if (n->wh) imp_one(n->wh, b, IMP_VAR);
        imp_list(n->args, b);
        return;
    case E_FMT:
        /* R(label)'s name in z is a FORMAT statement's label */
        if (n->x) imp_one(n->x, b, IMP_VAR);
        if (n->y) imp_one(n->y, b, IMP_VAR);
        if (n->rep) imp_one(n->rep, b, IMP_VAR);
        imp_list(n->args, b);
        return;
    case E_PAIR:
        imp_list(n->args, b);
        imp_list(n->y, b);       /* the format list */
        return;
    default:
        if (n->x) imp_one(n->x, b, IMP_VAR);
        if (n->y) imp_one(n->y, b, IMP_VAR);
        if (n->z) imp_one(n->z, b, IMP_VAR);
        if (n->rep) imp_one(n->rep, b, IMP_VAR);
        if (n->wh) imp_one(n->wh, b, IMP_VAR);
        if (n->un) imp_one(n->un, b, IMP_VAR);
        if (n->cv) imp_one(n->cv, b, IMP_VAR);
        imp_list(n->args, b);
        imp_list(n->body, b);
        imp_list(n->els, b);     /* IF's ELSE; DO's further specifications */
        return;
    }
}

/* root: the external procedure or package, its block made */
static void implicit_decls(Ast *root) {
    Ast *n;
    if (pl_strict || !root->blk) return;
    /* two passes: a name's context decides wherever it stands in the
     * procedure (BASED(P) after P = ADDR(X) makes P a POINTER), so the
     * FILE and locator contexts go first, the default attributes after */
    for (imp_ctxpass = 1; imp_ctxpass >= 0; imp_ctxpass--) {
        if (root->k != S_PACKAGE) {
            imp_outer = root->blk;
            imp_one(root, root->blk, IMP_VAR);
            continue;
        }
        /* a package: a name is declared in the procedure that uses
         * it, as in the procedure compiled alone (the package holds
         * no AUTOMATIC) */
        for (n = root->body; n; n = n->next) {
            imp_outer = n->k == S_PROC && n->blk ? n->blk : root->blk;
            imp_one(n, root->blk, IMP_VAR);
        }
    }
    imp_ctxpass = 0;
}
