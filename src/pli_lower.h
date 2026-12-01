/* pli_lower.h -- the attribute walk's statements and expressions:
 * each node visited once, its type and HIR value synthesized as the
 * HIR is emitted.  The backend calls hl_func once per procedure.
 *
 * Values (Val): an arithmetic value is a HIR value of its PL/I type --
 * FIXED BINARY in a word, whatever its precision; a FIXED DECIMAL
 * integer constant likewise (P1: no decimal storage yet).  A string is
 * its address and its length (a HIR value each).  BIT(1) is 0 or 1.
 *
 * Conditions are P4's: FIXEDOVERFLOW and SIZE are not raised yet, and
 * a value too wide for its target is cut to it.
 */

typedef struct {
    int v;      /* the value; a string's address */
    PTy t;
    int len;    /* a string's length (HIR value) */
} Val;

/* --- per function --------------------------------------------------- */

static Ast *cur_proc;       /* the procedure being lowered */
static int  cur_live;       /* the current HIR block can be reached */
static int  frame;          /* frame bytes used, from 8 (fp, ra) */
static Blk *cur_env;        /* the innermost block the walk is in */

/* LEAVE's targets: the DO groups the walk is inside */
#define MAX_NEST 256
static Ast *lv_do[MAX_NEST];
static int  lv_exit[MAX_NEST];
static int  lv_n;

#define KCACHE 64
static int kc_val[KCACHE];
static int kc_inst[KCACHE];
static int kc_n;

static void begin_blk(int b) {
    hl_switch_block(b);
    cur_live = 1;
    kc_n = 0;
}

/* a new block after a terminator: what follows is unreachable until a
 * label begins one, and gets a block of its own, ended as any other */
static void dead_blk(void) {
    begin_blk(hir_new_block());
}

static void goto_blk(int b) {
    if (cur_live) hi_emit(HI_BR, TY_VOID, -1, -1, b, NULL);
    cur_live = 0;
}

static int iconst(int v) {
    int i;
    for (i = 0; i < kc_n; i++)
        if (kc_val[i] == v) return kc_inst[i];
    i = hi_emit(HI_ICONST, TY_INT, -1, -1, v, NULL);
    if (kc_n < KCACHE) { kc_val[kc_n] = v; kc_inst[kc_n] = i; kc_n = kc_n + 1; }
    return i;
}

static void carg(int v, int tag) {
    hir_carg_room(1);
    h_carg[h_ncarg] = v;
    h_carg_tag[h_ncarg] = tag;
    h_ncarg = h_ncarg + 1;
}

static int call_n(char *name, int n, int *args) {
    int cb;
    int r;
    int i;
    cb = h_ncarg;
    for (i = 0; i < n; i++) carg(args[i], 0);
    r = hi_emit(HI_CALL, TY_INT, -1, -1, n, name);
    h_cbase[r] = cb;
    return r;
}
static int call0(char *name) { return call_n(name, 0, NULL); }
static int call1(char *name, int a) { int x[1]; x[0] = a; return call_n(name, 1, x); }
static int call2(char *name, int a, int b) { int x[2]; x[0] = a; x[1] = b; return call_n(name, 2, x); }
static int call3(char *name, int a, int b, int c) { int x[3]; x[0] = a; x[1] = b; x[2] = c; return call_n(name, 3, x); }
static int call4(char *name, int a, int b, int c, int d) {
    int x[4]; x[0] = a; x[1] = b; x[2] = c; x[3] = d; return call_n(name, 4, x);
}

/* frame storage of n bytes, aligned to al */
static int frame_alloc(int n, int al) {
    int t;
    frame = frame + n;
    frame = (frame + al - 1) & ~(al - 1);
    if (frame & 3) frame = (frame + 3) & ~3;
    t = hi_emit(HI_ALLOCA, TY_INT, -1, -1, 0 - frame, NULL);
    f77_alloca_add(t, 0 - frame);
    return t;
}

static int addi(int a, int k) {
    if (k == 0) return a;
    return hi_emit(HI_ADDI, TY_INT, a, -1, k, NULL);
}

static int bin(int op, int a, int b) { return hi_emit(op, TY_INT, a, b, 0, NULL); }

/* --- errors in the walk --------------------------------------------- */

static int wl_line;
static void w_error(char *msg) { pl_error_at(wl_line, msg); }

static Val v_bad(void) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = iconst(0);
    r.t = ty_fixbin(15);
    r.len = iconst(0);
    return r;
}

/* --- static storage ------------------------------------------------- */

static int g_add(char *name, int size) {
    int i;
    i = ps_nglobals;
    if (i >= P_MAX_GLOBALS) { w_error("too many STATIC variables"); return 0; }
    ps_gname[i] = name;
    ps_gtype[i] = TY_INT;
    ps_gsize[i] = size > 0 ? size : 1;
    ps_ginit[i] = 0;
    ps_ginit_hi[i] = 0;
    ps_gstr[i] = -1;
    ps_glocal[i] = 1;
    ps_gextern[i] = 0;
    ps_galign[i] = 0;
    ps_gconst[i] = 0;
    ps_ginit_start[i] = -1;
    ps_ginit_count[i] = 0;
    ps_girel_start[i] = 0;
    ps_girel_count[i] = 0;
    ps_nglobals = i + 1;
    return i;
}

static int sym_nelem(Sym *s) {
    int n;
    int i;
    n = 1;
    for (i = 0; i < s->ndim; i++) n = n * s->ext[i];
    return n;
}

static int sym_bytes(Sym *s) {
    return sym_nelem(s) * ty_bytes(s->ty);
}

/* --- INITIAL -------------------------------------------------------- */

/* The scalar values an INITIAL list gives, in order, at most n (the
 * element count): items, iteration factors, `*` skips one.  Calls fn
 * with each element's index and item (NULL to leave it). */
typedef void (*init_fn)(Sym *s, int idx, Ast *item, void *cx);

static int init_walk(Sym *s, Ast *items, int idx, int n, init_fn fn, void *cx) {
    Ast *it;
    for (it = items; it && idx < n; it = it->next) {
        if (it->k == E_ITER) {
            int k;
            int r;
            if (!it->x) k = n - idx;
            else if (!const_int(it->x, &k) || k < 0) {
                pl_error_at(it->line, "an iteration factor not a constant is not yet taken (P3)");
                k = 1;
            }
            for (r = 0; r < k && idx < n; r++) {
                if (it->args && it->args->next == NULL && it->args->k != E_ITER) {
                    fn(s, idx, it->args, cx);
                    idx = idx + 1;
                } else idx = init_walk(s, it->args, idx, n, fn, cx);
            }
        } else if (it->k == E_REF && strcmp(it->s, "*") == 0) {
            idx = idx + 1;
        } else {
            fn(s, idx, it, cx);
            idx = idx + 1;
        }
    }
    return idx;
}

static void init_static_one(Sym *s, int idx, Ast *item, void *cx) {
    int base;
    int sz;
    (void)cx;
    sz = ty_bytes(s->ty);
    base = ps_ginit_pool_len + idx * sz;
    if (s->ty.k == TK_FIXBIN || s->ty.k == TK_BIT) {
        int v;
        int k;
        if (s->ty.k == TK_BIT && item->k == E_BSTR) v = item->s[0] == '1';
        else if (!const_int(item, &v)) {
            pl_error_at(item->line, "STATIC INITIAL takes constants");
            return;
        }
        for (k = 0; k < sz; k++) ps_ginit_pool[base + k] = (unsigned char)((unsigned)v >> (8 * k));
    } else if (s->ty.k == TK_CHAR) {
        int k;
        int o;
        if (item->k != E_STR) { pl_error_at(item->line, "INITIAL of a CHARACTER variable takes strings here (P2 converts)"); return; }
        o = 0;
        if (s->ty.var) {
            int n;
            n = item->len < s->ty.len ? item->len : s->ty.len;
            ps_ginit_pool[base] = (unsigned char)n;
            ps_ginit_pool[base + 1] = (unsigned char)(n >> 8);
            o = 2;
        }
        for (k = 0; k < s->ty.len; k++)
            ps_ginit_pool[base + o + k] = (unsigned char)(k < item->len ? item->s[k] : ' ');
    }
}

static void init_static(Sym *s, int g) {
    int n;
    int sz;
    int k;
    sz = sym_bytes(s);
    if (ps_ginit_pool_len + sz > PS_MAX_INIT_POOL) { w_error("too much STATIC INITIAL data"); return; }
    n = sym_nelem(s);
    /* the elements not given: zero, and a CHARACTER one blank */
    for (k = 0; k < sz; k++) ps_ginit_pool[ps_ginit_pool_len + k] = 0;
    if (s->ty.k == TK_CHAR && !s->ty.var)
        for (k = 0; k < sz; k++) ps_ginit_pool[ps_ginit_pool_len + k] = ' ';
    init_walk(s, s->at->init, 0, n, init_static_one, NULL);
    ps_ginit_start[g] = ps_ginit_pool_len;
    ps_ginit_count[g] = sz;
    ps_girel_start[g] = 0;
    ps_girel_count[g] = 0;
    ps_ginit_pool_len = ps_ginit_pool_len + sz;
}

/* --- addresses ------------------------------------------------------ */

static void sym_fresh(Sym *s) {
    if (s->fn_gen != fn_gen) {
        s->fn_gen = fn_gen;
        s->addr = -1;
        s->lenv = -1;
        s->hblk = -1;
    }
}

static int sym_addr(Sym *s) {
    sym_fresh(s);
    if (s->sc == SC_STATIC) {
        if (s->gname < 0) {
            char nb[32];
            sprintf(nb, ".%d", ps_nglobals);
            s->link = pl_strcat3(s->blk->proc->blk->link, ".", pl_strcat3(s->name, nb, ""));
            s->gname = g_add(s->link, sym_bytes(s));
            if (s->at && (s->at->has & AT_INIT)) init_static(s, s->gname);
        }
        if (s->addr < 0 || h_blk[s->addr] != hl_cur_blk)
            s->addr = hi_emit(HI_GADDR, TY_INT, -1, -1, 0, s->link);
        return s->addr;
    }
    if (s->blk->proc != cur_proc) {
        char m[200];
        sprintf(m, "%s is %s's: a reference to another procedure's AUTOMATIC or parameter is not yet taken (P3)",
                s->name, s->blk->proc->lbl[0]);
        w_error(m);
        s->addr = frame_alloc(sym_bytes(s) > 0 ? sym_bytes(s) : 4, 4);
        return s->addr;
    }
    if (s->addr < 0) {
        /* allocated at the procedure's entry (proc_frame); a name this
         * late is one the walk did not reach there */
        s->addr = frame_alloc(sym_bytes(s), ty_align(s->ty));
    }
    return s->addr;
}

/* --- reading and writing scalars ------------------------------------ */

static int narrow(int v, PTy t) {
    if (t.k == TK_FIXBIN && t.p <= 15) {
        if (h_kind[v] == HI_ICONST) return iconst(((h_val[v] & 0xFFFF) ^ 0x8000) - 0x8000);
        v = bin(HI_SLL, v, iconst(16));
        return bin(HI_SRA, v, iconst(16));
    }
    return v;
}

static Val load_at(int addr, PTy t, Sym *s) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.t = t;
    switch (t.k) {
    case TK_FIXBIN:
        r.v = hi_emit(HI_LOAD, t.p <= 15 ? TY_SHORT : TY_INT, addr, -1, 0, NULL);
        break;
    case TK_BIT:
        r.v = hi_emit(HI_LOAD, TY_CHAR | TY_UNSIGNED, addr, -1, 0, NULL);
        break;
    case TK_CHAR:
        if (t.var) {
            r.len = hi_emit(HI_LOAD, TY_SHORT | TY_UNSIGNED, addr, -1, 0, NULL);
            r.v = addi(addr, 2);
        } else {
            r.v = addr;
            if (t.len < 0) r.len = s ? s->lenv : iconst(0);
            else r.len = iconst(t.len);
        }
        break;
    default:
        r.v = iconst(0);
        break;
    }
    return r;
}

static Val to_char_val(Val x);

/* Assign x to the scalar at addr of type t (G 7.x ASSIGN, the
 * conversions of 9.6). */
static void store_at(int addr, PTy t, Val x, Sym *s) {
    char m[200];
    char a[64];
    char b[64];
    switch (t.k) {
    case TK_FIXBIN:
        if (!ty_fixed(x.t)) {
            ty_name(x.t, a); ty_name(t, b);
            sprintf(m, "%s to %s is not yet taken (P2)", a, b);
            w_error(m);
            return;
        }
        hi_emit(HI_STORE, t.p <= 15 ? TY_SHORT : TY_INT, addr, narrow(x.v, t), 0, NULL);
        return;
    case TK_BIT:
        if (x.t.k != TK_BIT) {
            ty_name(x.t, a);
            sprintf(m, "%s to BIT(1) is not yet taken (P2)", a);
            w_error(m);
            return;
        }
        hi_emit(HI_STORE, TY_CHAR, addr, x.v, 0, NULL);
        return;
    case TK_CHAR:
        if (x.t.k != TK_CHAR) {
            if (ty_fixed(x.t)) x = to_char_val(x);
            else {
                ty_name(x.t, a);
                sprintf(m, "%s to CHARACTER is not yet taken (P2)", a);
                w_error(m);
                return;
            }
        }
        if (t.var) call4("pli_vmove", addr, iconst(t.len), x.v, x.len);
        else call4("pli_cmove", addr, t.len < 0 ? (s ? s->lenv : iconst(0)) : iconst(t.len), x.v, x.len);
        return;
    default:
        w_error("this assignment is not yet taken");
        return;
    }
}

/* --- arithmetic types (G 9.2.3, 9.4.2) ------------------------------ */

/* the derived common type of two fixed operands, each converted */
static int common_k(PTy a, PTy b) {
    /* binary if either is binary (no fractional decimal in P1) */
    return (a.k == TK_FIXBIN || b.k == TK_FIXBIN) ? TK_FIXBIN : TK_FIXDEC;
}

static int nmax(int k) { return k == TK_FIXBIN ? N_FIXBIN : N_FIXDEC; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

/* P1 keeps every fixed value in a word: decimal past 9 digits is P2's */
static PTy check_dec(PTy t) {
    if (t.k == TK_FIXDEC && t.p > 9) {
        w_error("FIXED DECIMAL past 9 digits is not yet taken (P2)");
        t.p = 9;
    }
    return t;
}

static int need_arith(Val x, char *what) {
    char m[160];
    char a[64];
    if (ty_fixed(x.t)) return 1;
    ty_name(x.t, a);
    if (ty_arith(x.t)) sprintf(m, "%s: %s is not yet taken (P2)", what, a);
    else sprintf(m, "%s needs an arithmetic operand, not %s (G App. D.7.2)", what, a);
    w_error(m);
    return 0;
}

static int need_bit(Val x, char *what) {
    char m[160];
    char a[64];
    if (x.t.k == TK_BIT) return 1;
    ty_name(x.t, a);
    sprintf(m, "%s needs a BIT operand, not %s (G App. D.7.2)", what, a);
    w_error(m);
    return 0;
}

/* --- expressions ---------------------------------------------------- */

static Val ex(Ast *e);
static Val call_proc(Sym *p, Ast *ref, int want_value);
static Val builtin(Ast *e, int *done);

static Val v_arith(int v, PTy t) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = v;
    r.t = t;
    return r;
}

static Val v_bit(int v) { return v_arith(v, ty_bit(1)); }

static Val ex_num(Ast *e) {
    char *c;
    int p;
    int q;
    int dot;
    long long v;
    p = 0; q = 0; dot = 0; v = 0;
    for (c = e->s; *c; c++) {
        if (*c == '.') { dot = 1; continue; }
        if (*c == 'E' || *c == 'e') {
            w_error("FLOAT constants are not yet taken (P2)");
            return v_bad();
        }
        p = p + 1;
        if (dot) q = q + 1;
        if (v < 100000000000LL) v = v * 10 + (*c - '0');
    }
    if (q > 0) {
        w_error("FIXED DECIMAL constants with a fraction are not yet taken (P2)");
        return v_bad();
    }
    if (v > 2147483647LL) {
        w_error("a FIXED DECIMAL constant past 2147483647 is not yet taken (P2)");
        return v_bad();
    }
    if (p > N_FIXDEC) w_error("a FIXED DECIMAL constant has at most 15 digits");
    return v_arith(iconst((int)v), ty_fixdec(p, 0));
}

/* the element address of an array reference r to s */
static int elem_addr(Sym *s, Ast *r) {
    int base;
    int off;
    int i;
    int stride;
    Ast *a;
    int n;
    char m[160];
    base = sym_addr(s);
    n = 0;
    for (a = r->args; a; a = a->next) n = n + 1;
    if (n != s->ndim) {
        sprintf(m, "%s has %d dimension%s; %d subscript%s given", s->name, s->ndim, s->ndim == 1 ? "" : "s", n, n == 1 ? "" : "s");
        w_error(m);
        return base;
    }
    /* row-major (G's connected storage): the last subscript varies
     * fastest */
    off = -1;
    stride = ty_bytes(s->ty);
    {
        int strides[MAX_DIM];
        Ast *sub[MAX_DIM];
        for (i = s->ndim - 1; i >= 0; i--) { strides[i] = stride; stride = stride * s->ext[i]; }
        i = 0;
        for (a = r->args; a; a = a->next) { sub[i] = a; i = i + 1; }
        for (i = 0; i < s->ndim; i++) {
            Val x;
            int t;
            if (sub[i]->k == E_REF && strcmp(sub[i]->s, "*") == 0) {
                w_error("cross-sections are not yet taken (P2)");
                continue;
            }
            x = ex(sub[i]);
            if (!need_arith(x, "a subscript")) continue;
            t = bin(HI_SUB, x.v, iconst(s->lo[i]));
            if (strides[i] != 1) t = bin(HI_MUL, t, iconst(strides[i]));
            off = off < 0 ? t : bin(HI_ADD, off, t);
        }
    }
    if (off < 0) return base;
    return hi_emit(HI_ADD, TY_INT, base, off, 0, NULL);
}

/* A reference as a target or an argument: its address and type.  0 if
 * it is no variable. */
static int ref_addr(Ast *r, int *addr, PTy *t, Sym **sp) {
    Sym *s;
    char m[200];
    s = lookup(cur_env, r->s);
    *sp = s;
    if (!s) {
        sprintf(m, "%s is not declared (G App. D.5.2)", r->s);
        w_error(m);
        return 0;
    }
    if (s->kind != SK_VAR) return 0;
    *t = s->ty;
    if (s->ndim > 0) {
        if (!r->hasargs) return 0;   /* the whole array: an aggregate */
        *addr = elem_addr(s, r);
        return 1;
    }
    if (r->hasargs) {
        sprintf(m, "%s is not an array", s->name);
        w_error(m);
    }
    *addr = sym_addr(s);
    return 1;
}

static Val ex_ref(Ast *e) {
    Sym *s;
    int addr;
    PTy t;
    char m[200];
    if (strcmp(e->s, "*") == 0) { w_error("* is not an expression here"); return v_bad(); }
    s = lookup(cur_env, e->s);
    if (!s || s->kind == SK_BUILTIN) {
        int done;
        Val r;
        r = builtin(e, &done);
        if (done) return r;
        sprintf(m, "%s is not declared (G App. D.5.2)", e->s);
        w_error(m);
        return v_bad();
    }
    if (s->kind == SK_PROC) return call_proc(s, e, 1);
    if (s->kind != SK_VAR) {
        sprintf(m, "%s is not a value here", s->name);
        w_error(m);
        return v_bad();
    }
    if (s->ndim > 0 && !e->hasargs) {
        sprintf(m, "%s is an array: array expressions are not yet taken (P2)", s->name);
        w_error(m);
        return v_bad();
    }
    if (!ref_addr(e, &addr, &t, &s)) return v_bad();
    sym_fresh(s);
    return load_at(addr, t, s);
}

/* A character temporary of n bytes (n known now) */
static int char_temp(int n) { return frame_alloc(n > 0 ? n : 1, 4); }

/* A temporary whose length is known only at run time (a CHARACTER(*)
 * operand's): sp moved down, as C's variable length arrays move it.
 * Each statement that may need one saves sp first (dyn_begin) and
 * takes it back when it ends (dyn_end), so a loop does not grow the
 * stack; an unused save is made a NOP. */
static int dyn_sp = -1;
static int dyn_used;

typedef struct { int sp; int used; } DynSave;

static DynSave dyn_begin(void) {
    DynSave sv;
    sv.sp = dyn_sp;
    sv.used = dyn_used;
    dyn_sp = hi_emit(HI_GETSP, TY_INT, -1, -1, 0, NULL);
    dyn_used = 0;
    return sv;
}

static void dyn_end(DynSave sv) {
    if (dyn_used) { if (cur_live) hi_emit(HI_SETSP, TY_INT, dyn_sp, -1, 0, NULL); }
    else h_kind[dyn_sp] = HI_NOP;
    dyn_sp = sv.sp;
    dyn_used = sv.used;
}

static int dyn_alloc(int lenv) {
    int t;
    int sp;
    if (dyn_sp < 0) { w_error("a string whose length is known at run time, here: not yet taken (P3)"); return char_temp(4); }
    dyn_used = 1;
    t = bin(HI_AND, addi(lenv, 3), iconst(-4));
    sp = hi_emit(HI_GETSP, TY_INT, -1, -1, 0, NULL);
    sp = bin(HI_SUB, sp, t);
    hi_emit(HI_SETSP, TY_INT, sp, -1, 0, NULL);
    return sp;
}

/* CONVERT-TO-CHARACTER of a fixed value (G 9.6.1.5): binary through
 * its converted decimal precision, then the picture '(2)B(p)-9' --
 * p+3 characters, right-justified. */
static Val to_char_val(Val x) {
    Val r;
    PTy d;
    int buf;
    d = x.t.k == TK_FIXBIN ? ty_conv_fixed(x.t, TK_FIXDEC) : x.t;
    buf = char_temp(d.p + 3);
    call4("pli_fix2char", buf, x.v, iconst(d.p), iconst(d.q));
    memset(&r, 0, sizeof(r));
    r.v = buf;
    r.t = ty_char(d.p + 3, 0);
    r.len = iconst(d.p + 3);
    return r;
}

static Val ex_arith2(int op, Val x, Val y) {
    int k;
    PTy a;
    PTy b;
    PTy r;
    int v;
    k = common_k(x.t, y.t);
    a = ty_conv_fixed(x.t, k);
    b = ty_conv_fixed(y.t, k);
    memset(&r, 0, sizeof(r));
    r.k = k;
    switch (op) {
    case T_PLUS:
    case T_MINUS:
        r.p = imin(nmax(k), imax(a.p - a.q, b.p - b.q) + imax(a.q, b.q) + 1);
        r.q = imax(a.q, b.q);
        v = bin(op == T_PLUS ? HI_ADD : HI_SUB, x.v, y.v);
        break;
    case T_STAR:
        r.p = imin(nmax(k), a.p + b.p + 1);
        r.q = a.q + b.q;
        v = bin(HI_MUL, x.v, y.v);
        break;
    default:
        return v_bad();
    }
    return v_arith(v, check_dec(r));
}

static int cmp_op(int op) {
    switch (op) {
    case T_EQ: return HI_SEQ;
    case T_NE: return HI_SNE;
    case T_LT: case T_NGT: return op == T_LT ? HI_SLT : HI_SLE;
    case T_GT: case T_NLT: return op == T_GT ? HI_SGT : HI_SGE;
    case T_LE: return HI_SLE;
    case T_GE: return HI_SGE;
    }
    return HI_SEQ;
}

static Val ex_compare(int op, Val x, Val y) {
    char m[200];
    char a[64];
    char b[64];
    if (ty_fixed(x.t) && ty_fixed(y.t))
        return v_bit(bin(cmp_op(op), x.v, y.v));
    if (x.t.k == TK_CHAR && y.t.k == TK_CHAR) {
        int c;
        c = call4("pli_ccmp", x.v, x.len, y.v, y.len);
        return v_bit(bin(cmp_op(op), c, iconst(0)));
    }
    if (x.t.k == TK_BIT && y.t.k == TK_BIT)
        return v_bit(bin(cmp_op(op), x.v, y.v));
    ty_name(x.t, a); ty_name(y.t, b);
    if (ty_arith(x.t) && ty_arith(y.t)) sprintf(m, "comparing %s with %s is not yet taken (P2)", a, b);
    else sprintf(m, "%s and %s are not comparable: both arithmetic, both strings of a kind (G App. D.7.2)", a, b);
    w_error(m);
    return v_bit(iconst(0));
}

/* a value held in a frame word across blocks (SSA makes it a phi) */
static Val ex_shortcircuit(Ast *e) {
    int t;
    int bthen;
    int bend;
    Val x;
    Val y;
    t = frame_alloc(4, 4);
    x = ex(e->x);
    if (!need_bit(x, e->op == T_ANDTHEN ? "&:" : "|:")) return v_bit(iconst(0));
    hi_emit(HI_STORE, TY_INT, t, x.v, 0, NULL);
    bthen = hir_new_block();
    bend = hir_new_block();
    if (e->op == T_ANDTHEN) hi_emit(HI_BRC, TY_VOID, x.v, bthen, bend, NULL);
    else hi_emit(HI_BRC, TY_VOID, x.v, bend, bthen, NULL);
    begin_blk(bthen);
    y = ex(e->y);
    if (need_bit(y, e->op == T_ANDTHEN ? "&:" : "|:")) hi_emit(HI_STORE, TY_INT, t, y.v, 0, NULL);
    goto_blk(bend);
    begin_blk(bend);
    return v_bit(hi_emit(HI_LOAD, TY_INT, t, -1, 0, NULL));
}

static Val ex_cat(Val x, Val y) {
    Val r;
    int n;
    int buf;
    if (x.t.k != TK_CHAR || y.t.k != TK_CHAR) {
        if (x.t.k == TK_BIT || y.t.k == TK_BIT) w_error("|| of BIT strings is not yet taken (P2)");
        else w_error("|| takes character strings in Subset G (G App. D.7.2)");
        return v_bad();
    }
    n = -1;
    if (x.t.len >= 0 && y.t.len >= 0 && x.t.len + y.t.len <= 4096) {
        n = x.t.len + y.t.len;
        buf = char_temp(n);
    } else buf = dyn_alloc(bin(HI_ADD, x.len, y.len));
    memset(&r, 0, sizeof(r));
    r.v = buf;
    {
        int args[5];
        args[0] = buf; args[1] = x.v; args[2] = x.len; args[3] = y.v; args[4] = y.len;
        r.len = call_n("pli_cat", 5, args);
    }
    r.t = ty_char(n, 1);   /* its length is the operands' */
    return r;
}

static Val ex(Ast *e) {
    Val x;
    Val y;
    char m[160];
    if (!e) return v_bad();
    wl_line = e->line;
    switch (e->k) {
    case E_NUM: return ex_num(e);
    case E_STR: {
        Val r;
        memset(&r, 0, sizeof(r));
        r.v = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(e->s, e->len), NULL);
        r.len = iconst(e->len);
        r.t = ty_char(e->len, 0);
        return r;
    }
    case E_BSTR:
        if (e->len != 1) { w_error("BIT strings longer than one are not yet taken (P2)"); return v_bit(iconst(0)); }
        return v_bit(iconst(e->s[0] == '1'));
    case E_REF: return ex_ref(e);
    case E_UN:
        x = ex(e->x);
        if (e->op == T_NOT) {
            if (!need_bit(x, "^")) return v_bit(iconst(0));
            return v_bit(bin(HI_XOR, x.v, iconst(1)));
        }
        if (!need_arith(x, e->op == T_MINUS ? "prefix -" : "prefix +")) return v_bad();
        if (e->op == T_MINUS) return v_arith(hi_emit(HI_NEG, TY_INT, x.v, -1, 0, NULL), x.t);
        return x;
    case E_BIN:
        if (e->op == T_ANDTHEN || e->op == T_ORELSE) return ex_shortcircuit(e);
        x = ex(e->x);
        y = ex(e->y);
        wl_line = e->line;
        switch (e->op) {
        case T_PLUS: case T_MINUS: case T_STAR:
            if (!need_arith(x, "+, - and *") || !need_arith(y, "+, - and *")) return v_bad();
            return ex_arith2(e->op, x, y);
        case T_SLASH:
            if (!need_arith(x, "/") || !need_arith(y, "/")) return v_bad();
            if (common_k(x.t, y.t) == TK_FIXBIN) {
                w_error("/ between FIXED BINARY operands is not Subset G (G 9.4.2.5): DIVIDE or MOD");
                return v_bad();
            }
            w_error("/ of FIXED DECIMAL makes a scaled result: not yet taken (P2)");
            return v_bad();
        case T_POWER:
            w_error("** is not yet taken (P2)");
            return v_bad();
        case T_CAT:
            return ex_cat(x, y);
        case T_AND: case T_OR: case T_NOT:
            if (!need_bit(x, "a logical operator") || !need_bit(y, "a logical operator")) return v_bit(iconst(0));
            return v_bit(bin(e->op == T_AND ? HI_AND : e->op == T_OR ? HI_OR : HI_XOR, x.v, y.v));
        default:
            if (is_cmp(e->op)) return ex_compare(e->op, x, y);
        }
        break;
    default:
        break;
    }
    sprintf(m, "an expression the walk does not know (kind %d)", e->k);
    w_error(m);
    return v_bad();
}

/* ESTABLISH-TRUTH-VALUE: G wants BIT(1) (G App. D.2.2) */
static int truth(Ast *e) {
    Val x;
    DynSave save;
    save = dyn_begin();
    x = ex(e);
    dyn_end(save);
    if (x.t.k != TK_BIT) {
        char m[160];
        char a[64];
        ty_name(x.t, a);
        sprintf(m, "a test is BIT(1) in Subset G, not %s (G App. D.2.2)", a);
        w_error(m);
        return iconst(0);
    }
    return x.v;
}
