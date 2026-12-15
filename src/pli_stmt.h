/* pli_stmt.h -- the attribute walk, continued: built-in functions,
 * procedure calls, statements, and the backend's entry, hl_func. */

static int ret_hidden(Ast *proc);
static int ret_other(PTy t);
static int file_val(Ast *f, int in);
static int ret_star(PTy t);
static void dyn_var(Sym *s);
static void adyn_var(Sym *s);
static int init_dyn_walk(Sym *s, int base, int n, Ast *items, int idx);
static void assign_params(int n);
static int vary_bits(int addr);
static int same_type(PTy a, PTy b);

/* --- built-in functions (G 9.5.4) ----------------------------------- */

static int nargs_of(Ast *e) {
    int n;
    Ast *a;
    n = 0;
    for (a = e->args; a; a = a->next) n = n + 1;
    return n;
}

static int bif_args(Ast *e, int lo, int hi, Val *v) {
    int n;
    Ast *a;
    char m[160];
    n = nargs_of(e);
    if (!e->hasargs || n < lo || n > hi) {
        if (lo == hi) sprintf(m, "%s takes %d argument%s", e->s, lo, lo == 1 ? "" : "s");
        else sprintf(m, "%s takes %d to %d arguments", e->s, lo, hi);
        w_error(m);
        return 0;
    }
    n = 0;
    for (a = e->args; a; a = a->next) { v[n] = ex(a); n = n + 1; }
    wl_line = e->line;
    {
        /* COMPLEX arguments: the built-ins that take them (GC28-8201-4
         * Section G), the rest not yet */
        static const char *cxok[] = { "ABS", "REAL", "IMAG", "CONJG", "COMPLEX", "SQRT", "EXP", "LOG",
                                      "SIN", "COS", "TAN", "SINH", "COSH", "TANH", "ATAN", "ATANH", NULL };
        int i;
        int j;
        for (i = 0; i < n; i++)
            if (v[i].t.cx) {
                for (j = 0; cxok[j] && strcmp(cxok[j], e->s) != 0; j++) ;
                if (!cxok[j]) {
                    /* those whose argument must be real (Section G) */
                    static const char *realonly[] = { "CEIL", "FLOOR", "TRUNC", "SIGN", "MOD", "MAX", "MIN",
                                                      "LOG2", "LOG10", "ASIN", "ACOS", "SIND", "COSD", "TAND",
                                                      "ATAND", "ERF", "ERFC", NULL };
                    for (j = 0; realonly[j] && strcmp(realonly[j], e->s) != 0; j++) ;
                    if (realonly[j]) sprintf(m, "%s takes a real value, not a COMPLEX one (GC28-8201-4 Section G)", e->s);
                    else sprintf(m, "%s of a COMPLEX value is not yet taken", e->s);
                    w_error(m);
                    return 0;
                }
            }
    }
    return 1;
}

/* the symbol of a whole-array reference (no subscripts), else NULL */
static Sym *whole_array(Ast *a) {
    Sym *s;
    Ast *c;
    Sym *p;
    if (!a || a->k != E_REF) return NULL;
    for (c = a; c; c = c->z) if (c->hasargs) return NULL;
    s = lookup(cur_env, a->s);
    if (s && (s->kind == SK_PROC || s->kind == SK_BUILTIN)) return NULL;
    if (!s && !a->z) {
        /* a member alone? only if one is visible by that name */
        Blk *b;
        int cnt;
        Sym *f;
        cnt = 0;
        f = NULL;
        for (b = cur_env; b && !f; b = b->up) {
            Sym *x;
            for (x = b->syms; x; x = x->next)
                if (x->ty.k == TK_STRUCT) member_find(x, a->s, &cnt, &f);
        }
        if (!f) return NULL;
    }
    s = resolve(a);
    if (!s || s->kind != SK_VAR || s->ndim == 0) return NULL;
    for (p = s->parent; p; p = p->parent)
        if (p->ndim) return NULL;   /* an array of structures' member: a cross-section */
    if (s->sc == SC_DEFINED && !s->parent && def_corr(s))
        return NULL;                /* not in storage of its own: element by element */
    cur_loc = a->cv;                /* for the base_addr that follows */
    return s;
}

/* a whole structure reference (no subscripts), else NULL */
static Sym *whole_struct(Ast *a) {
    Sym *s;
    Ast *c;
    if (!a || a->k != E_REF) return NULL;
    for (c = a; c; c = c->z) if (c->hasargs) return NULL;
    s = lookup(cur_env, a->s);
    if (s && s->kind != SK_VAR) return NULL;
    if (s && s->ty.k != TK_STRUCT && !a->z) return NULL;
    s = resolve(a);
    if (!s || s->ty.k != TK_STRUCT || path_dims(s) > 0) return NULL;
    cur_loc = a->cv;                /* for the base_addr that follows */
    return s;
}

/* two structures described alike: the same members, types, dimensions
 * and layout (G App. D.7.2 item 12) */
static int struct_same(Sym *a, Sym *b) {
    Sym *x;
    Sym *y;
    int k;
    if (a->ty.k != b->ty.k || a->ndim != b->ndim || a->size != b->size || a->isunion != b->isunion) return 0;
    if (a->adyn || b->adyn) return 0;     /* the layout is the block entry's: by members */
    for (k = 0; k < a->ndim; k++) if (a->lo[k] != b->lo[k] || a->ext[k] != b->ext[k]) return 0;
    if (a->ty.k != TK_STRUCT) return same_type(a->ty, b->ty) && same_type(b->ty, a->ty);
    for (x = a->members, y = b->members; x && y; x = x->sib, y = y->sib)
        if (x->off != y->off || x->boff != y->boff || x->packed != y->packed || !struct_same(x, y)) return 0;
    return !x && !y;
}

/* a loop over an array's n elements, its index (from 0) a HIR value
 * the body is given */
static void elem_loop(int nv, void (*body)(int, void *), void *cx) {
    int islot;
    int bhead;
    int bbody;
    int bexit;
    int i;
    islot = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, islot, iconst(0), 0, NULL);
    bhead = hir_new_block();
    bbody = hir_new_block();
    bexit = hir_new_block();
    goto_blk(bhead);
    begin_blk(bhead);
    i = hi_emit(HI_LOAD, TY_INT, islot, -1, 0, NULL);
    hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, i, nv), bbody, bexit, NULL);
    begin_blk(bbody);
    i = hi_emit(HI_LOAD, TY_INT, islot, -1, 0, NULL);
    body(i, cx);
    i = hi_emit(HI_LOAD, TY_INT, islot, -1, 0, NULL);
    hi_emit(HI_STORE, TY_INT, islot, addi(i, 1), 0, NULL);
    goto_blk(bhead);
    begin_blk(bexit);
}

/* an aggregate operation on s: its base address -- through the
 * locator whole_array left in cur_loc -- and with it any extents
 * known only at run time, once, before the loop over its elements */
static int agg_begin(Sym *s) {
    s->aggbase = base_addr(s);
    s->aggset = 1;
    return s->aggbase;
}

static void agg_end(Sym *s) { s->aggset = 0; }

static int elem_at(Sym *s, int i) {
    int base;
    base = s->aggset ? s->aggbase : base_addr(s);
    return bin(HI_ADD, base, vmul(i, elem_bytes_v(s)));
}

/* SUM and PROD's accumulation */
typedef struct { Sym *s; int acc; PTy rt; int op; } AccCx;

static void acc_body(int i, void *p) {
    AccCx *c;
    Val cur;
    Val el;
    c = p;
    cur = load_at(c->acc, c->rt, NULL);
    el = load_at(elem_at(c->s, i), c->s->ty, c->s);
    store_at(c->acc, c->rt, ex_arith2(c->op, cur, el), NULL);
}

/* POLY's: a(m) + a(m+1)*x + ... + a(n)*x**(n-m), a power kept */
typedef struct { Sym *s; int acc; int pw; Val x; PTy rt; } PolyCx;

static void poly_body(int i, void *p) {
    PolyCx *c;
    Val pw;
    c = p;
    pw = load_at(c->pw, c->rt, NULL);
    store_at(c->acc, c->rt, ex_arith2(T_PLUS, load_at(c->acc, c->rt, NULL),
                                      ex_arith2(T_STAR, load_at(elem_at(c->s, i), c->s->ty, c->s), pw)), NULL);
    store_at(c->pw, c->rt, ex_arith2(T_STAR, pw, c->x), NULL);
}

/* ANY and ALL's accumulation */
typedef struct { Sym *s; int acc; PTy bt; int op; } BitAccCx;

static void bitacc_body(int i, void *p) {
    BitAccCx *c;
    c = p;
    store_at(c->acc, c->bt, bit_logic(c->op, load_at(c->acc, c->bt, NULL), load_at(elem_at(c->s, i), c->s->ty, c->s)), NULL);
}

static int ax_has(Ast *e);
static Val ax_sum(Ast *x, int op);
#define AX_MAX (MAX_DIM * 4)
static int ax_dims(Sym *s, Sym **lv, int *dv);
/* HBOUND LBOUND DIMENSION SUM PROD (G 9.5.4), EVERY SOME: 1 if e is one */
static int aggregate_bif(Ast *e, Val *r) {
    char *n;
    Sym *s;
    n = e->s;
    if (strcmp(n, "HBOUND") == 0 || strcmp(n, "LBOUND") == 0 || strcmp(n, "DIMENSION") == 0 ||
        strcmp(n, "DIM") == 0) {
        int d;
        int nd;
        Sym *lv[AX_MAX];
        int dv[AX_MAX];
        Ast *c;
        s = NULL;
        nd = 0;
        if (e->hasargs && nargs_of(e) >= 1 && nargs_of(e) <= 2) {
            if ((s = whole_array(e->args)) != NULL ||
                (e->args->k == E_REF && !e->args->hasargs && !e->args->z && (s = resolve(e->args)) != NULL &&
                 s->kind == SK_VAR && s->sc == SC_DEFINED && !s->parent && def_corr(s))) {
                /* a correspondence-defined array too: its own bounds */
                for (nd = 0; nd < s->ndim; nd++) { lv[nd] = s; dv[nd] = nd; }
            } else if (e->args->k == E_REF && !pl_strict) {
                /* an array of structures' member, its dimensions its
                 * structures' first (IBM's) */
                for (c = e->args; c && !c->hasargs; c = c->z) ;
                if (!c && (s = resolve(e->args)) != NULL && s->kind == SK_VAR && s->parent && path_dims(s) > 0)
                    nd = ax_dims(s, lv, dv);
                else s = NULL;
            }
        }
        if (!s) {
            w_error("this takes an array and, optionally, a dimension (G 9.5.4.34)");
            *r = v_bad();
            return 1;
        }
        d = 1;   /* App. B.8 item 13: the first by default */
        if (nargs_of(e) == 2 && (!const_int(e->args->next, &d) || d < 1 || d > nd)) {
            w_error("the dimension is a constant from 1 to the array's");
            *r = v_bad();
            return 1;
        }
        d = d - 1;
        if (s->dyn || (s->parent && major_of(s)->dyn)) base_addr(s);     /* its bounds: an up-level one's loaded, a BASED one's evaluated */
        cur_loc = NULL;
        s = lv[d];
        d = dv[d];
        if (n[0] == 'L') *r = v_arith(dim_lo(s, d), ty_fixbin(INT_P));
        else if (n[0] == 'H') *r = v_arith(addi(bin(HI_ADD, dim_lo(s, d), dim_ext(s, d)), -1), ty_fixbin(INT_P));
        else *r = v_arith(dim_ext(s, d), ty_fixbin(INT_P));
        return 1;
    }
    if (strcmp(n, "SUM") == 0 || strcmp(n, "PROD") == 0) {
        AccCx c;
        PTy et;
        if (e->hasargs && nargs_of(e) == 1 && !whole_array(e->args) && !pl_strict && ax_has(e->args)) {
            /* IBM's: of an array expression, SUM(MOD(A, 7)) */
            *r = ax_sum(e->args, n[0] == 'S' ? T_PLUS : T_STAR);
            return 1;
        }
        if (!e->hasargs || nargs_of(e) != 1 || !(s = whole_array(e->args)) || !ty_arith(s->ty)) {
            w_error("SUM and PROD take an arithmetic array (G 9.5.4.72, .59)");
            *r = v_bad();
            return 1;
        }
        et = s->ty;
        if (n[0] == 'S') c.rt = ty_fixed(et) ? ty_fixed_k(et.k, nmax(et.k), et.q) : et;
        else c.rt = (ty_fixed(et) && et.q == 0) ? ty_fixed_k(et.k, nmax(et.k), 0) : ty_conv_flt(et, ty_bin(et));
        c.rt.cx = et.cx;          /* COMPLEX: a complex sum */
        c.s = s;
        c.op = n[0] == 'S' ? T_PLUS : T_STAR;
        c.acc = frame_alloc(ty_bytes(c.rt), 4);
        store_at(c.acc, c.rt, v_deck(n[0] == 'S' ? 0 : 1, ty_fixdec(1, 0)), NULL);
        agg_begin(s);
        elem_loop(nelem_v(s), acc_body, &c);
        agg_end(s);
        *r = load_at(c.acc, c.rt, NULL);
        return 1;
    }
    if (strcmp(n, "POLY") == 0) {
        /* PL/I (F)'s POLY(a, x) (GC28-8201-4), x an element: float, the
         * common type of a's and x's (an array x is not yet taken) */
        PolyCx c;
        Val x;
        if (pl_strict) { w_error("POLY is PL/I (F)'s, not Subset G's"); *r = v_bad(); return 1; }
        if (!e->hasargs || nargs_of(e) != 2 || !(s = whole_array(e->args)) || s->ndim != 1 || !ty_arith(s->ty)) {
            w_error("POLY takes a one-dimensional arithmetic array and an element");
            *r = v_bad();
            return 1;
        }
        if (whole_array(e->args->next)) { w_error("POLY with an array x is not yet taken"); *r = v_bad(); return 1; }
        x = ex(e->args->next);
        if (!need_arith(&x, "POLY")) { *r = v_bad(); return 1; }
        c.rt = flt_common(ty_float(s->ty) ? s->ty : ty_conv_flt(s->ty, ty_bin(s->ty)),
                          ty_float(x.t) ? x.t : ty_conv_flt(x.t, ty_bin(x.t)));
        c.rt.cx = 0;
        c.s = s;
        c.x = x.t.cx ? cx_make(to_flt(cx_re(x), c.rt), to_flt(cx_im(x), c.rt)) : to_flt(x, c.rt);
        c.rt.cx = x.t.cx || s->ty.cx;     /* COMPLEX: a complex sum */
        c.acc = frame_alloc(ty_bytes(c.rt), 8);
        c.pw = frame_alloc(ty_bytes(c.rt), 8);
        store_at(c.acc, c.rt, v_deck(0, ty_fixdec(1, 0)), NULL);
        store_at(c.pw, c.rt, v_deck(1, ty_fixdec(1, 0)), NULL);
        agg_begin(s);
        elem_loop(nelem_v(s), poly_body, &c);
        agg_end(s);
        *r = load_at(c.acc, c.rt, NULL);
        return 1;
    }
    if (strcmp(n, "ANY") == 0 || strcmp(n, "ALL") == 0) {
        /* PL/I (F)'s ANY and ALL (GC28-8201-4): of an array of bit
         * strings, the string whose bits are the elements' or-ed (ANY)
         * or and-ed (ALL); an element is refused, as F refuses it
         * (IEM1058I) */
        BitAccCx c;
        if (pl_strict) { w_error("ANY and ALL are PL/I (F)'s, not Subset G's (EVERY and SOME are G's)"); *r = v_bad(); return 1; }
        if (!e->hasargs || nargs_of(e) != 1) { w_error("ANY and ALL take one argument, a bit string array"); *r = v_bad(); return 1; }
        if (!(s = whole_array(e->args)) || s->ty.k != TK_BIT || s->ty.len < 0 || len_dyn(s)) {
            w_error("ANY and ALL take an array of bit strings of a constant length");
            *r = v_bad();
            return 1;
        }
        c.s = s;
        c.op = n[1] == 'N' ? T_OR : T_AND;
        c.bt = ty_bit(s->ty.len);
        c.acc = frame_alloc((s->ty.len + 7) / 8 > 4 ? (s->ty.len + 7) / 8 : 4, 4);
        agg_begin(s);
        /* ANY from zeros; ALL from the first element (and-ed again) */
        if (c.op == T_OR) store_at(c.acc, c.bt, v_bit(iconst(0)), NULL);
        else store_at(c.acc, c.bt, load_at(elem_at(s, iconst(0)), s->ty, s), NULL);
        elem_loop(nelem_v(s), bitacc_body, &c);
        agg_end(s);
        *r = load_at(c.acc, c.bt, NULL);
        return 1;
    }
    if (strcmp(n, "EVERY") == 0 || strcmp(n, "SOME") == 0) {
        Val a[1];
        Val x;
        if (!bif_args(e, 1, 1, a)) { *r = v_bad(); return 1; }
        if (a[0].t.k != TK_BIT) { w_error("EVERY and SOME take a bit string (G 9.5.4.27)"); *r = v_bad(); return 1; }
        x = bit_mem(a[0]);
        *r = v_bit(call3("pli_every", x.v, x.len, iconst(n[0] == 'S')));
        return 1;
    }
    return 0;
}

/* a precision argument of a built-in: an integer constant (G 9.5.2.2) */
static int bif_prec(Val v, int *out) {
    if (v.t.k == TK_FIXDEC && v.isk && v.t.q == 0) { *out = (int)v.kv; return 1; }
    w_error("a precision argument is an integer constant (G 9.5.2.2)");
    return 0;
}

/* x converted to the fixed type rt (G 9.6.1.2): binary to a word,
 * decimal by the run time; a fraction going to binary is truncated */
static Val fix_to(Val x, PTy rt) {
    if (x.t.cx) x = cx_re(x);
    rt.cx = 0;
    if (ty_float(x.t) && rt.k == TK_FIXDEC) return flt_to_dec(x, rt);
    if (rt.k == TK_FIXBIN) return v_arith(bin_at(x, rt.q), rt);
    x = to_dec(x);
    if (x.isk && x.t.q <= rt.q && x.kv > -pow10ll(rt.p - rt.q + x.t.q) && x.kv < pow10ll(rt.p - rt.q + x.t.q))
        return v_deck(x.kv * pow10ll(rt.q - x.t.q), rt);
    return dec_op(DOP_MOVE, rt, x, NULL, 0);
}

/* the result type of DIVIDE, ADD, MULTIPLY, SUBTRACT, DECIMAL, BINARY,
 * FIXED: p and q given, or x's converted ones (G 9.5.2.2.2) */
static int bif_pq(Ast *e, Val *a, int ip, int k, PTy conv, PTy *rt) {
    int n;
    int p;
    int q;
    n = nargs_of(e);
    *rt = conv;
    rt->k = k;
    if (n <= ip) return 1;
    if (!bif_prec(a[ip], &p)) return 0;
    q = 0;
    if (n > ip + 1 && !bif_prec(a[ip + 1], &q)) return 0;
    if (p < 1 || p > nmax(k)) { w_error("a precision outside 1 to N (G 9.5.2.2.1)"); return 0; }
    if (q != 0 && k == TK_FIXBIN && pl_strict) { w_error("a scale factor for a binary result (G 9.5.2.2.1)"); return 0; }
    if (q < 0 && (pl_strict || q < -128)) { w_error("a negative scale factor (G 9.5.2.2.1)"); return 0; }
    if (q > p && (pl_strict || q > (k == TK_FIXBIN ? N_FIXBIN : 127))) {
        w_error(pl_strict ? "a scale factor past the precision (G 9.5.2.2.1)" : "a scale factor past what this implementation holds");
        return 0;
    }
    *rt = ty_fixed_k(k, p, q);
    return 1;
}

/* a float built-in through pli_math: x (and y) to rt, the result rt */
static Val bif_flt(int fn, PTy rt, Val x, Val *y) {
    return flt_math(fn, x, y, rt);
}

/* --- an aggregate's scalar elements, in order -------------------------- */

typedef void (*ScalFn)(int addr, Sym *el, void *cx);
typedef struct { Sym *m; int base; ScalFn fn; void *cx; } ScalCx;

static void scal_one(Sym *s, int addr, ScalFn fn, void *cx);

static void scal_elem(int i, void *p) {
    ScalCx *c;
    int sz;
    c = p;
    sz = m_esz(c->m);
    scal_one(c->m, bin(HI_ADD, c->base, vmul(i, sz)), c->fn, c->cx);
}

/* the elements of one of s (an element of it, if s is an array) */
static void scal_one(Sym *s, int addr, ScalFn fn, void *cx) {
    Sym *m;
    if (s->ty.k != TK_STRUCT) { fn(addr, s, cx); return; }
    for (m = s->members; m; m = m->sib) {
        int a;
        a = m_at(m, addr);
        if (m->ndim > 0) {
            ScalCx c;
            c.m = m; c.base = a; c.fn = fn; c.cx = cx;
            elem_loop(m->adyn ? nelem_v(m) : iconst(own_nelem(m)), scal_elem, &c);
        } else scal_one(m, a, fn, cx);
    }
}

/* every scalar element of the variable s, from addr */
static void scal_walk(Sym *s, int addr, ScalFn fn, void *cx) {
    if (s->ndim > 0) {
        ScalCx c;
        c.m = s; c.base = addr; c.fn = fn; c.cx = cx;
        elem_loop(iconst(own_nelem(s)), scal_elem, &c);
    } else scal_one(s, addr, fn, cx);
}

/* a string aggregate (G TEST-STRING-CLASS): 1 bit, 2 character
 * (CHARACTER or PICTURE), 0 neither or mixed; *var if any element is
 * VARYING; *maxl the sum of the elements' maximum lengths */
static int agg_class(Sym *s, int *var, int *maxl) {
    int c;
    int n;
    int l;
    Sym *m;
    n = own_nelem(s);
    if (s->ty.k == TK_STRUCT) {
        if (s->isunion || !s->members) return 0;
        c = -1;
        l = 0;
        for (m = s->members; m; m = m->sib) {
            int cm;
            int lm;
            cm = agg_class(m, var, &lm);
            if (!cm || (c >= 0 && cm != c)) return 0;
            c = cm;
            l += lm;
        }
        *maxl = n * l;
        return c;
    }
    if (s->ty.len < 0 && s->ty.k != TK_PIC) return 0;
    if (s->ty.k == TK_BIT) { *maxl = n * s->ty.len; return 1; }
    if (s->ty.k == TK_PIC) { *maxl = n * ty_bytes(s->ty); return 2; }
    if (s->ty.k == TK_CHAR) { if (s->ty.var) *var = 1; *maxl = n * s->ty.len; return 2; }
    return 0;
}

/* STRING's operand (G 9.5.4.69, 7.6.4.4): a variable of a string
 * class, connected, its extents known here; 0 with an error if not */
static Sym *string_operand(Ast *x, int *addr, int *cls, int *var, int *maxl) {
    Sym *s;
    PTy t;
    *var = 0;
    if ((s = whole_struct(x)) != NULL || (s = whole_array(x)) != NULL) {
        if (s->refm || s->dyn || s->dynlen || len_dyn(s) || s->adyn) { w_error("STRING of an aggregate with extents known at run time is not yet taken"); return NULL; }
        *addr = base_addr(s);
    } else if (!ref_addr(x, addr, &t, &s) || !s) {
        w_error("STRING's argument is a variable (G 9.5.4.69)");
        return NULL;
    } else if (s->ty.k == TK_STRUCT || s->ndim) {
        w_error("STRING of a part of an aggregate is not yet taken");
        return NULL;
    }
    if (s->ty.k != TK_STRUCT && s->ndim == 0) {
        /* a scalar: its own class and length */
        if (s->ty.k == TK_BIT) *cls = 1;
        else if (s->ty.k == TK_CHAR || s->ty.k == TK_PIC) *cls = 2;
        else *cls = 0;
        *var = s->ty.var;
        *maxl = s->ty.k == TK_PIC ? ty_bytes(s->ty) : s->ty.len;
    } else *cls = agg_class(s, var, maxl);
    if (!*cls) { w_error("STRING's argument is all bit strings or all characters and pictures (G 9.5.4.69)"); return NULL; }
    return s;
}

typedef struct { int buf; int pos; int src; } StrCx;

/* STRING's value: the elements' values concatenated */
static void str_get(int addr, Sym *el, void *p) {
    StrCx *c;
    Val x;
    int pos;
    c = p;
    pos = hi_emit(HI_LOAD, TY_INT, c->pos, -1, 0, NULL);
    if (el->ty.k == TK_BIT) {
        x = bit_mem(load_at(addr, el->ty, el));
        {
            int a[5];
            a[0] = c->buf; a[1] = pos; a[2] = x.len; a[3] = x.v; a[4] = x.len;
            call_n("pli_bitput", 5, a);
        }
    } else {
        if (el->ty.k == TK_PIC) { x.v = addr; x.len = iconst(ty_bytes(el->ty)); }
        else x = load_at(addr, el->ty, el);
        call3("memmove", bin(HI_ADD, c->buf, pos), x.v, x.len);
    }
    hi_emit(HI_STORE, TY_INT, c->pos, bin(HI_ADD, pos, x.len), 0, NULL);
}

/* STRING as a target: each element its maximum length's share */
static void str_put(int addr, Sym *el, void *p) {
    StrCx *c;
    int pos;
    int k;
    c = p;
    pos = hi_emit(HI_LOAD, TY_INT, c->pos, -1, 0, NULL);
    k = el->ty.k == TK_PIC ? ty_bytes(el->ty) : el->ty.len;
    if (el->ty.k == TK_BIT && el->packed) {
        int place;
        place = bit_place(k, iconst(k));
        call4("pli_bitsub", place, c->src, pos, iconst(k));
        store_at(addr, el->ty, v_bitmem(place, iconst(k), k), el);
    } else if (el->ty.k == TK_BIT) {
        call4("pli_bitsub", addr, c->src, pos, iconst(k));      /* BIT VARYING is not G's */
    } else if (el->ty.k == TK_PIC) call3("memmove", addr, bin(HI_ADD, c->src, pos), iconst(k));
    else if (el->ty.var) call4("pli_vmove", addr, iconst(k), bin(HI_ADD, c->src, pos), iconst(k));
    else call4("pli_cmove", addr, iconst(k), bin(HI_ADD, c->src, pos), iconst(k));
    hi_emit(HI_STORE, TY_INT, c->pos, addi(pos, k), 0, NULL);
}

/* STRING(x) (G 9.5.4.69): x's elements as one string, in place when
 * they are nonvarying characters, which lie together */
static int string_xsec(Ast *x, Val *r);

static int string_of(Ast *x, Val *r) {
    Sym *s;
    int addr;
    int cls;
    int var;
    int maxl;
    StrCx c;
    if (string_xsec(x, r)) return r->t.k != 0;
    s = string_operand(x, &addr, &cls, &var, &maxl);
    if (!s) return 0;
    memset(r, 0, sizeof(*r));
    if (cls == 2 && !var) {
        r->v = addr; r->len = iconst(maxl); r->t = ty_char(maxl, 0);
        return 1;
    }
    if (s->ty.k != TK_STRUCT && s->ndim == 0) { *r = load_at(addr, s->ty, s); return 1; }
    c.pos = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, c.pos, iconst(0), 0, NULL);
    c.buf = cls == 1 ? bit_place(maxl, iconst(maxl)) : char_temp(maxl > 0 ? maxl : 1);
    c.src = -1;
    scal_walk(s, addr, str_get, &c);
    if (cls == 1) {
        *r = v_bitmem(c.buf, var ? hi_emit(HI_LOAD, TY_INT, c.pos, -1, 0, NULL) : iconst(maxl), var ? -1 : maxl);
        return 1;
    }
    r->v = c.buf;
    r->len = hi_emit(HI_LOAD, TY_INT, c.pos, -1, 0, NULL);
    r->t = ty_char(maxl, 1);
    return 1;
}

/* IDENTICAL (G 9.5.4.36): '1'B if x and y, described alike, hold the
 * same values -- strings the same characters and length, not equal
 * after padding as = has it; arithmetic by comparison */
typedef struct { int delta; int acc; } IdCx;

static int same_scalar(Val x, Val y) {
    switch (x.t.k) {
    case TK_CHAR:
        return bin(HI_AND, bin(HI_SEQ, x.len, y.len),
                   bin(HI_SEQ, call4("pli_ccmp", x.v, x.len, y.v, y.len), iconst(0)));
    case TK_BIT:
        x = bit_mem(x);
        y = bit_mem(y);
        return bin(HI_AND, bin(HI_SEQ, x.len, y.len), bit_compare(T_EQ, x, y));
    case TK_FILE:
    case TK_PTR:
    case TK_OFFSET:
        return bin(HI_SEQ, x.v, y.v);
    default:
        return ex_compare(T_EQ, x, y).v;
    }
}

static Val id_load(int addr, Sym *el) {
    Val v;
    if (el->ty.k != TK_PIC) return load_at(addr, el->ty, el);
    /* a picture: its characters (G Case 8.2.1) */
    memset(&v, 0, sizeof(v));
    v.v = addr;
    v.len = iconst(ty_bytes(el->ty));
    v.t = ty_char(ty_bytes(el->ty), 0);
    return v;
}

static void id_elem(int addr, Sym *el, void *p) {
    IdCx *c;
    int eq;
    c = p;
    if (el->ty.k == TK_AREA) { w_error("IDENTICAL of an AREA is not yet taken"); return; }
    eq = same_scalar(id_load(addr, el), id_load(bin(HI_ADD, addr, c->delta), el));
    hi_emit(HI_STORE, TY_INT, c->acc, bin(HI_AND, hi_emit(HI_LOAD, TY_INT, c->acc, -1, 0, NULL), eq), 0, NULL);
}

/* x and y described alike, extents aside (G 9.5.4.36 Step 3); *ext
 * cleared where an extent differs (Step 5: then '0'B) */
static int desc_alike(Sym *a, Sym *b, int *ext) {
    Sym *x;
    Sym *y;
    int d;
    if (a->ty.k != b->ty.k || a->ndim != b->ndim || a->isunion != b->isunion) return 0;
    for (d = 0; d < a->ndim; d++)
        if (a->lo[d] != b->lo[d] || a->ext[d] != b->ext[d]) *ext = 0;
    if (a->ty.k == TK_STRUCT) {
        for (x = a->members, y = b->members; x && y; x = x->sib, y = y->sib)
            if (!desc_alike(x, y, ext)) return 0;
        return !x && !y;
    }
    if (a->ty.k == TK_CHAR || a->ty.k == TK_BIT) {
        if (a->ty.var != b->ty.var) return 0;
        if (a->ty.len != b->ty.len) *ext = 0;
        return 1;
    }
    return same_type(a->ty, b->ty) && same_type(b->ty, a->ty);
}

static int identical(Ast *xa, Ast *ya, Val *r) {
    Sym *xs;
    Sym *ys;
    int xaddr;
    int yaddr;
    PTy xt;
    PTy yt;
    char m[200];
    if (((xs = whole_struct(xa)) != NULL || (xs = whole_array(xa)) != NULL) &&
        ((ys = whole_struct(ya)) != NULL || (ys = whole_array(ya)) != NULL)) {
        IdCx c;
        if (xs->refm || ys->refm || xs->dyn || ys->dyn || len_dyn(xs) || len_dyn(ys)) {
            w_error("IDENTICAL of aggregates with extents known at run time is not yet taken");
            return 0;
        }
        {
            int ext;
            ext = 1;
            if (xs->isunion || ys->isunion || !desc_alike(xs, ys, &ext)) {
                sprintf(m, "IDENTICAL's %s and %s are described alike, extents aside (G 9.5.4.36)", xs->name, ys->name);
                w_error(m);
                return 0;
            }
            if (!ext) { *r = v_bit(iconst(0)); return 1; }
        }
        xaddr = base_addr(xs);
        c.delta = bin(HI_SUB, base_addr(ys), xaddr);
        c.acc = frame_alloc(4, 4);
        hi_emit(HI_STORE, TY_INT, c.acc, iconst(1), 0, NULL);
        scal_walk(xs, xaddr, id_elem, &c);
        *r = v_bit(hi_emit(HI_LOAD, TY_INT, c.acc, -1, 0, NULL));
        return 1;
    }
    if (!ref_addr(xa, &xaddr, &xt, &xs) || !ref_addr(ya, &yaddr, &yt, &ys) || !xs || !ys ||
        xt.k == TK_STRUCT || yt.k == TK_STRUCT) {
        w_error("IDENTICAL's arguments are two variables described alike (G 9.5.4.36)");
        return 0;
    }
    /* extents aside (G Step 3): strings of a kind, compared with their
     * lengths below */
    if ((xt.k == TK_CHAR || xt.k == TK_BIT) ? (xt.k != yt.k || xt.var != yt.var)
                                            : (!same_type(xt, yt) || !same_type(yt, xt))) {
        w_error("IDENTICAL's arguments are two variables described alike (G 9.5.4.36)");
        return 0;
    }
    if (xt.k == TK_AREA) { w_error("IDENTICAL of an AREA is not yet taken"); return 0; }
    *r = v_bit(same_scalar(id_load(xaddr, xs), id_load(yaddr, ys)));
    return 1;
}

static void strg_revise(int *i, int *n, int k, int hasj);
static int ev_addr(Ast *r, const char *what);

/* 1 of a real type */
static Val one_of(PTy t) {
    t.cx = 0;
    if (ty_float(t)) return flt_const(1.0, t);
    if (t.k == TK_FIXDEC) return v_deck(t.q > 0 && t.q < 18 ? pow10ll(t.q) : 1, t);
    return v_arith(iconst(t.q > 0 && t.q < 31 ? 1 << t.q : 1), t);
}

/* e with its first argument, or its first two, the values given */
static Ast *bif_with(Ast *e, Val x, Val *y) {
    Ast *c;
    Ast *a;
    c = new_ast(E_REF, e->line);
    *c = *e;
    a = hv_ast(x, e->line);
    a->next = e->args->next;
    if (y) {
        Ast *b;
        b = hv_ast(*y, e->line);
        b->next = e->args->next->next;
        a->next = b;
    }
    c->args = a;
    return c;
}

/* the built-ins that take a COMPLEX value part by part (GC28-8201-4
 * Section G): FLOAT, FIXED, BINARY, DECIMAL, PRECISION and ROUND
 * each part, their other arguments the same; ADD, SUBTRACT, MULTIPLY
 * and DIVIDE the complex operation fitted to the type the real one
 * gives; CHAR the value's string, BIT its real part's */
static int cx_bif(Ast *e, Val *r) {
    static const char *each[] = { "FLOAT", "FIXED", "BINARY", "BIN", "DECIMAL", "DEC", "PRECISION", "PREC",
                                  "ROUND", NULL };
    static const char *ops[] = { "ADD", "SUBTRACT", "MULTIPLY", "DIVIDE", NULL };
    int i;
    int d;
    int kind;
    Val x;
    Val y;
    Ast *a;
    if (!e->hasargs || !e->args || e->z) return 0;
    if (e->args->k == E_HV && e->args->op == 2) return 0;     /* bif_with's: evaluated */
    kind = 0;
    for (i = 0; each[i]; i++) if (strcmp(e->s, each[i]) == 0) kind = 1;
    for (i = 0; ops[i]; i++) if (strcmp(e->s, ops[i]) == 0) kind = 2;
    if (strcmp(e->s, "CHAR") == 0 || strcmp(e->s, "CHARACTER") == 0 || strcmp(e->s, "BIT") == 0) kind = 3;
    if (!kind || (kind == 2 && !e->args->next)) return 0;
    if (whole_array(e->args) || (kind == 2 && whole_array(e->args->next))) return 0;
    x = ex(e->args);
    y = x;
    if (kind == 2) y = ex(e->args->next);
    wl_line = e->line;
    if (!x.t.cx && !(kind == 2 && y.t.cx)) {
        /* real: the built-in itself, its arguments evaluated already */
        a = bif_with(e, x, kind == 2 ? &y : NULL);
        *r = builtin(a, &d);
        return 1;
    }
    if (pl_strict) { w_error("COMPLEX is IBM's, not Subset G's"); *r = v_bad(); return 1; }
    if (kind == 1) {
        Val re;
        Val im;
        re = builtin(bif_with(e, cx_re(x), NULL), &d);
        im = builtin(bif_with(e, cx_im(x), NULL), &d);
        if (re.t.k == 0 || im.t.k == 0) { *r = v_bad(); return 1; }
        *r = cx_make(re, cx_fit(im, re.t));
        return 1;
    }
    if (kind == 3) {
        a = bif_with(e, e->s[0] == 'B' ? cx_re(x) : to_char_val(x), NULL);
        *r = builtin(a, &d);
        return 1;
    }
    {
        /* the real built-in on constants of the parts' types gives
         * the type (1s: DIVIDE's divisor not 0) */
        Val t;
        Val v;
        int op;
        Val zx;
        Val zy;
        zx = one_of(x.t);
        zy = one_of(y.t);
        t = builtin(bif_with(e, zx, &zy), &d);
        if (t.t.k == 0) { *r = v_bad(); return 1; }
        op = e->s[0] == 'A' ? T_PLUS : e->s[0] == 'S' ? T_MINUS : e->s[0] == 'M' ? T_STAR : T_SLASH;
        v = cx_arith2(op, x, y);
        if (v.t.k == 0) { *r = v_bad(); return 1; }
        *r = cx_make(cx_fit(cx_re(v), t.t), cx_fit(cx_im(v), t.t));
        return 1;
    }
}

static Val builtin(Ast *e, int *done) {
    Val a[4];
    char *n;
    int i;
    char m_cx[120];
    n = e->s;
    *done = 1;
    {
        Val r;
        if (aggregate_bif(e, &r)) return r;
        if (cx_bif(e, &r)) return r;
    }
    if (strcmp(n, "PLIRETV") == 0) {
        /* IBM's, beyond G: the return code PLIRETC set */
        if (pl_strict) { w_error("PLIRETV is IBM's, not Subset G's"); return v_bad(); }
        if (e->hasargs && nargs_of(e) != 0) { w_error("PLIRETV takes no argument"); return v_bad(); }
        return v_arith(call0("pli_retv"), ty_fixbin(INT_P));
    }
    if ((strcmp(n, "COMPLETION") == 0 || strcmp(n, "STATUS") == 0) && e->hasargs) {
        /* IBM's: an event's completion value, BIT(1), and its status,
         * FIXED BINARY(15) (GC28-8201-4 Section G) */
        int ev;
        if (pl_strict) { w_error("COMPLETION and STATUS are IBM's, not Subset G's"); return v_bad(); }
        if (nargs_of(e) != 1) { w_error("COMPLETION and STATUS take one argument, an EVENT"); return v_bad(); }
        ev = ev_addr(e->args, n);
        if (ev < 0) return v_bad();
        if (n[0] == 'C') return v_bit(call1("pli_ev_completion", ev));
        return v_arith(call1("pli_ev_status", ev), ty_fixbin(15));
    }
    if (strcmp(n, "STRING") == 0) {
        Val r;
        if (!e->hasargs || nargs_of(e) != 1) { w_error("STRING takes one argument"); return v_bad(); }
        if (!string_of(e->args, &r)) return v_bad();
        return r;
    }
    if (strcmp(n, "EXPONENT") == 0) {
        /* G 9.5.4.29: of a float, FIXED BINARY(31) */
        Val x;
        if (!bif_args(e, 1, 1, a)) return v_bad();
        if (!ty_float(a[0].t)) { w_error("EXPONENT takes a FLOAT value (G 9.5.4.29)"); return v_bad(); }
        x = flt_math(MF_EXPONENT, a[0], NULL, ty_flt(TK_FLTBIN, N_FLTBIN));
        return v_arith(flt_to_int(x), ty_fixbin(INT_P));
    }
    for (i = 0; math_bifs[i].name; i++)
        if (strcmp(n, math_bifs[i].name) == 0) {
            PTy rt;
            int na;
            if (pl_strict && (math_bifs[i].fn == MF_ERF || math_bifs[i].fn == MF_ERFC)) {
                w_error("ERF and ERFC are PL/I (F)'s, not Subset G's");
                return v_bad();
            }
            if (!bif_args(e, 1, math_bifs[i].nargs, a) || !need_arith(&a[0], n)) return v_bad();
            na = nargs_of(e);
            if (a[0].t.cx || (na == 2 && a[1].t.cx)) {
                /* of a COMPLEX value: float, its mode, base and
                 * precision (GC28-8201-4 Figure G-1) */
                if (na == 2) { w_error("ATAN of two arguments takes real values (GC28-8201-4 Section G)"); return v_bad(); }
                rt = ty_conv_flt(a[0].t, ty_bin(a[0].t));
                return cx_math(math_bifs[i].fn, a[0], NULL, rt);
            }
            if (na == 2) {
                /* ATAN(y,x), ATAND(y,x): the common base (G 9.5.4.6) */
                if (!need_arith(&a[1], n)) return v_bad();
                rt = flt_common(a[0].t, a[1].t);
                return flt_math(math_bifs[i].fn == MF_ATAN ? MF_ATAN2 : MF_ATAND2, a[0], &a[1], rt);
            }
            /* float of x's derived base, its converted precision */
            rt = ty_conv_flt(a[0].t, ty_bin(a[0].t));
            return flt_math(math_bifs[i].fn, a[0], NULL, rt);
        }
    if (strcmp(n, "FLOAT") == 0) {
        PTy rt;
        int p;
        if (!bif_args(e, 1, 2, a)) return v_bad();
        if (a[0].t.k == TK_CHAR) a[0] = char_to_arith(a[0], ty_fixdec(N_FIXDEC, 0));
        if (!need_arith(&a[0], n)) return v_bad();
        rt = ty_conv_flt(a[0].t, ty_bin(a[0].t));
        if (nargs_of(e) == 2) {
            if (!bif_prec(a[1], &p)) return v_bad();
            if (p < 1 || p > (ty_bin(a[0].t) ? N_FLTBIN : N_FLTDEC)) { w_error("a precision outside 1 to N (G 9.5.2.2.1)"); return v_bad(); }
            rt.p = p;
        }
        return to_flt(a[0], rt);
    }
    if ((strcmp(n, "MAX") == 0 || strcmp(n, "MIN") == 0) && e->hasargs && nargs_of(e) > 2) {
        /* PL/I (F)'s: any number of arguments, MAX(MAX(a,b),c): the
         * precision rules compose (the most integer digits, the
         * largest scale; the common float) */
        Ast *inner, *last, *c, *t, **tail;
        if (pl_strict) { w_error("MAX and MIN of more than two arguments are PL/I (F)'s, not Subset G's"); return v_bad(); }
        inner = new_ast(E_REF, e->line);
        *inner = *e;
        inner->next = NULL;
        inner->args = NULL;
        tail = &inner->args;
        for (c = e->args; c->next; c = c->next) {
            t = new_ast(c->k, c->line);
            *t = *c;
            t->next = NULL;
            *tail = t;
            tail = &t->next;
        }
        last = new_ast(c->k, c->line);
        *last = *c;
        last->next = NULL;
        inner->next = last;
        t = new_ast(E_REF, e->line);
        *t = *e;
        t->next = NULL;
        t->args = inner;
        return builtin(t, done);
    }
    if (strcmp(n, "PRECISION") == 0 || strcmp(n, "PREC") == 0) {
        /* PL/I (F)'s PRECISION(x, p[, q]): x of its own base and scale,
         * at precision (p,q) */
        PTy rt;
        int p;
        if (pl_strict) { w_error("PRECISION is PL/I (F)'s, not Subset G's"); return v_bad(); }
        if (!bif_args(e, 2, 3, a)) return v_bad();
        if (a[0].t.k == TK_CHAR) a[0] = char_to_arith(a[0], ty_fixdec(N_FIXDEC, 0));
        if (!need_arith(&a[0], n)) return v_bad();
        if (ty_float(a[0].t)) {
            if (nargs_of(e) == 3) { w_error("q is for a fixed value (GC28-8201-4 PRECISION)"); return v_bad(); }
            if (!bif_prec(a[1], &p)) return v_bad();
            rt = a[0].t;
            if (p < 1 || p > (ty_bin(rt) ? N_FLTBIN : N_FLTDEC)) { w_error("a precision outside 1 to N (G 9.5.2.2.1)"); return v_bad(); }
            rt.p = p;
            return to_flt(a[0], rt);
        }
        if (nargs_of(e) != 3) { w_error("PRECISION of a fixed value takes p and q, as PL/I (F)'s does (IEM1061I)"); return v_bad(); }
        if (!bif_pq(e, a, 1, a[0].t.k, a[0].t, &rt)) return v_bad();
        return fix_to(a[0], rt);
    }
    if (strcmp(n, "MOD") == 0 || strcmp(n, "MAX") == 0 || strcmp(n, "MIN") == 0) {
        int k; PTy x; PTy y; PTy r;
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[0], n) || !need_arith(&a[1], n)) return v_bad();
        if (ty_float(a[0].t) || ty_float(a[1].t))
            return bif_flt(n[1] == 'O' ? MF_MOD : n[1] == 'A' ? MF_MAX : MF_MIN, flt_common(a[0].t, a[1].t), a[0], &a[1]);
        k = common_k(a[0].t, a[1].t);
        if (k == TK_FIXBIN) { a[0] = bin_operand(a[0]); a[1] = bin_operand(a[1]); }
        x = ty_conv_fixed(a[0].t, k);
        y = ty_conv_fixed(a[1].t, k);
        r = ty_fixed_k(k, 0, imax(x.q, y.q));
        if (n[1] == 'O') r.p = imin(nmax(k), y.p - y.q + r.q);            /* G 9.5.4.49 */
        else r.p = imin(nmax(k), imax(x.p - x.q, y.p - y.q) + r.q);        /* G 9.5.4.46 */
        if (r.p < 1) r.p = 1;
        if (k == TK_FIXDEC) {
            a[0] = to_dec(a[0]);
            a[1] = to_dec(a[1]);
            return dec_op(n[1] == 'O' ? DOP_MOD : n[1] == 'A' ? DOP_MAX : DOP_MIN, r, a[0], &a[1], 0);
        }
        {
            int u; int w; int t; int c; int m;
            u = bin_at(a[0], r.q);
            w = bin_at(a[1], r.q);
            if (n[1] == 'O') {
                /* u - w*floor(u/w): the remainder, moved by w when it and
                 * w differ in sign */
                check_zdiv(w);
                t = bin(HI_REM, u, w);
                c = bin(HI_AND, bin(HI_SNE, t, iconst(0)), bin(HI_SLT, bin(HI_XOR, t, w), iconst(0)));
                return v_arith(bin(HI_ADD, t, bin(HI_MUL, c, w)), r);
            }
            c = bin(n[1] == 'A' ? HI_SGT : HI_SLT, u, w);
            m = hi_emit(HI_NEG, TY_INT, c, -1, 0, NULL);
            return v_arith(bin(HI_OR, bin(HI_AND, u, m), bin(HI_AND, w, bin(HI_XOR, m, iconst(-1)))), r);
        }
    }
    if ((strcmp(n, "REAL") == 0 || strcmp(n, "IMAG") == 0 || strcmp(n, "CONJG") == 0) && e->hasargs) {
        /* COMPLEX's parts, and the conjugate (GC28-8201-4 Section G) */
        if (pl_strict) { sprintf(m_cx, "%s is IBM's COMPLEX, not Subset G's", n); w_error(m_cx); return v_bad(); }
        if (!bif_args(e, 1, 1, a)) return v_bad();
        if (!a[0].t.cx) { sprintf(m_cx, "%s takes a COMPLEX value", n); w_error(m_cx); return v_bad(); }
        if (n[0] == 'R') return cx_re(a[0]);
        if (n[0] == 'I') return cx_im(a[0]);
        return cx_make(cx_re(a[0]), ex_neg(cx_im(a[0])));
    }
    if (strcmp(n, "COMPLEX") == 0 && e->hasargs) {
        /* COMPLEX(a, b): a + bI, both of their common type -- the base
         * and scale arithmetic would give, the precision the larger
         * (GC28-8201-4 Section G) */
        PTy r;
        if (pl_strict) { w_error("COMPLEX is IBM's, not Subset G's"); return v_bad(); }
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[0], "COMPLEX") || !need_arith(&a[1], "COMPLEX")) return v_bad();
        if (a[0].t.cx || a[1].t.cx) { w_error("COMPLEX takes two real values"); return v_bad(); }
        if (ty_float(a[0].t) || ty_float(a[1].t)) r = flt_common(a[0].t, a[1].t);
        else {
            int k;
            PTy x;
            PTy y;
            k = common_k(a[0].t, a[1].t);
            x = ty_conv_fixed(a[0].t, k);
            y = ty_conv_fixed(a[1].t, k);
            r = ty_fixed_k(k, 0, 0);
            r.q = imax(x.q, y.q);
            r.p = imin(nmax(k), imax(x.p - x.q, y.p - y.q) + r.q);
        }
        return cx_make(cx_fit(a[0], r), cx_fit(a[1], r));
    }
    if (strcmp(n, "ABS") == 0) {
        int m;
        if (!bif_args(e, 1, 1, a) || !need_arith(&a[0], "ABS")) return v_bad();
        if (a[0].t.cx) {
            /* |a+bi|, real: in floating point, a fixed argument's
             * fitted to its type a digit longer */
            Val re;
            Val im;
            PTy f;
            PTy r;
            r = ty_re(a[0].t);
            f = ty_float(r) ? r : ty_flt(TK_FLTBIN, N_FLTBIN);
            re = to_flt(cx_re(a[0]), f);
            im = to_flt(cx_im(a[0]), f);
            re = bif_flt(MF_SQRT, f, flt_arith2(T_PLUS, flt_arith2(T_STAR, re, re, f), flt_arith2(T_STAR, im, im, f), f), NULL);
            if (ty_float(r)) return re;
            /* fixed: rounded to its scale, as PL/I (F) has it (ABS(2+3I)
             * of FIXED BINARY(15) is 4, ABS(999+999I) 1413) */
            r.p = imin(nmax(r.k), r.p + 1);
            re = flt_arith2(T_PLUS, re, flt_const(r.k == TK_FIXDEC ? 0.5 * pow(10.0, -r.q) : ldexp(0.5, -r.q), f), f);
            return fix_to(re, r);
        }
        if (ty_float(a[0].t)) return bif_flt(MF_ABS, a[0].t, a[0], NULL);
        if (a[0].t.k == TK_FIXDEC) {
            if (a[0].isk) return v_deck(a[0].kv < 0 ? -a[0].kv : a[0].kv, a[0].t);
            return dec_op(DOP_ABS, a[0].t, a[0], NULL, 0);
        }
        m = bin(HI_SRA, a[0].v, iconst(31));
        return v_arith(bin(HI_SUB, bin(HI_XOR, a[0].v, m), m), a[0].t);
    }
    if (strcmp(n, "SIGN") == 0) {
        int c;
        if (!bif_args(e, 1, 1, a) || !need_arith(&a[0], "SIGN")) return v_bad();
        if (ty_float(a[0].t)) return v_arith(bin(HI_SUB, flt_compare(T_GT, a[0], v_deck(0, ty_fixdec(1, 0))),
                                                  flt_compare(T_LT, a[0], v_deck(0, ty_fixdec(1, 0)))), ty_fixbin(INT_P));
        if (a[0].t.k == TK_FIXDEC) {
            Val z;
            z = v_deck(0, ty_fixdec(1, 0));
            c = call4("pli_dec_cmp", dec_addr(&a[0]), ddesc(a[0].t), dec_addr(&z), ddesc(z.t));
            return v_arith(c, ty_fixbin(INT_P));
        }
        return v_arith(bin(HI_SUB, bin(HI_SGT, a[0].v, iconst(0)), bin(HI_SLT, a[0].v, iconst(0))),
                       ty_fixbin(INT_P));
    }
    if (strcmp(n, "CEIL") == 0 || strcmp(n, "FLOOR") == 0 || strcmp(n, "TRUNC") == 0) {
        PTy r;
        if (!bif_args(e, 1, 1, a) || !need_arith(&a[0], n)) return v_bad();
        if (ty_float(a[0].t)) return bif_flt(n[0] == 'C' ? MF_CEIL : n[0] == 'F' ? MF_FLOOR : MF_TRUNC, a[0].t, a[0], NULL);
        /* G 9.5.4.12, .33, .80: min(N, max(r-s+1, 1)) digits, scale 0 */
        r = ty_fixed_k(a[0].t.k, imin(nmax(a[0].t.k), imax(a[0].t.p - a[0].t.q + 1, 1)), 0);
        if (a[0].t.k == TK_FIXBIN && a[0].t.q) {
            /* the binary point's place: FLOOR the arithmetic shift,
             * CEIL its negation's, TRUNC toward zero */
            int v;
            v = a[0].v;
            if (a[0].t.q < 0) v = bin(HI_SLL, v, iconst(-a[0].t.q));    /* an integer already */
            else if (n[0] == 'F') v = bin(HI_SRA, v, iconst(a[0].t.q));
            else if (n[0] == 'C') v = hi_emit(HI_NEG, TY_INT, bin(HI_SRA, hi_emit(HI_NEG, TY_INT, v, -1, 0, NULL), iconst(a[0].t.q)), -1, 0, NULL);
            else v = to_int(a[0]);
            return v_arith(v, r);
        }
        if (a[0].t.k == TK_FIXBIN || a[0].t.q == 0) { a[0].t = r; return a[0]; }
        return dec_op(n[0] == 'C' ? DOP_CEIL : n[0] == 'F' ? DOP_FLOOR : DOP_TRUNC, r, a[0], NULL, 0);
    }
    if (strcmp(n, "ROUND") == 0) {
        PTy r;
        int d;
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[0], "ROUND") || !bif_prec(a[1], &d)) return v_bad();
        if (ty_float(a[0].t)) {
            /* to n digits of the model (G 9.5.4.61 Case 2): min(n,N) */
            PTy rt;
            Val dv;
            rt = a[0].t;
            if (d < 1) { w_error("ROUND of a float takes n > 0 (G 9.5.4.61)"); return v_bad(); }
            if (d < rt.p) rt.p = d;
            dv = v_arith(iconst(d), ty_fixbin(INT_P));
            return bif_flt(MF_ROUND, rt, a[0], &dv);
        }
        if (a[0].t.k != TK_FIXDEC) { w_error("ROUND takes DECIMAL or FLOAT (G 9.5.4.61)"); return v_bad(); }
        r = ty_fixdec(imax(1, imin(a[0].t.p - a[0].t.q + 1 + d, N_FIXDEC)), d);
        return dec_op(DOP_ROUND, r, a[0], NULL, d);
    }
    if (strcmp(n, "DIVIDE") == 0 || strcmp(n, "ADD") == 0 || strcmp(n, "SUBTRACT") == 0 ||
        strcmp(n, "MULTIPLY") == 0) {
        int k;
        PTy r;
        if (!bif_args(e, 3, 4, a) || !need_arith(&a[0], n) || !need_arith(&a[1], n)) return v_bad();
        if (ty_float(a[0].t) || ty_float(a[1].t)) {
            int p;
            r = flt_common(a[0].t, a[1].t);
            if (!bif_prec(a[2], &p)) return v_bad();
            if (nargs_of(e) == 4) { w_error("q is for a fixed result (G 9.5.2.2.1)"); return v_bad(); }
            r.p = p;
            return flt_arith2(n[0] == 'D' ? T_SLASH : n[0] == 'A' ? T_PLUS : n[0] == 'S' ? T_MINUS : T_STAR,
                              a[0], a[1], r);
        }
        k = common_k(a[0].t, a[1].t);
        if (k == TK_FIXBIN) { a[0] = bin_operand(a[0]); a[1] = bin_operand(a[1]); }
        if (!bif_pq(e, a, 2, k, ty_conv_fixed(a[0].t, k), &r)) return v_bad();
        if (k == TK_FIXBIN) {
            int op;
            int u;
            int w;
            op = n[0] == 'D' ? HI_DIV : n[0] == 'A' ? HI_ADD : n[0] == 'S' ? HI_SUB : HI_MUL;
            if (op == HI_MUL) {
                /* the product at the operands' scales together, then r's */
                int qa;
                int qb;
                qa = a[0].t.k == TK_FIXBIN ? a[0].t.q : 0;
                qb = a[1].t.k == TK_FIXBIN ? a[1].t.q : 0;
                if (qa + qb > N_FIXBIN) { w_error("this product would have a binary scale past 31: not yet taken"); return v_bad(); }
                return v_arith(bin_rescale(bin(HI_MUL, bin_at(a[0], qa), bin_at(a[1], qb)), qa + qb, r.q), r);
            }
            if (op == HI_DIV) {
                /* the quotient at r's scale: the dividend at r's plus the divisor's */
                int qb;
                qb = a[1].t.k == TK_FIXBIN ? a[1].t.q : 0;
                if (r.q + qb > N_FIXBIN) { w_error("this quotient would need a binary scale past 31: not yet taken"); return v_bad(); }
                u = bin_at(a[0], r.q + qb);
                w = bin_at(a[1], qb);
                check_zdiv(w);
                return v_arith(bin(op, u, w), r);
            }
            u = bin_at(a[0], r.q);
            w = bin_at(a[1], r.q);
            return v_arith(bin(op, u, w), r);
        }
        a[0] = to_dec(a[0]);
        a[1] = to_dec(a[1]);
        return dec_op(n[0] == 'D' ? DOP_DIV : n[0] == 'A' ? DOP_ADD : n[0] == 'S' ? DOP_SUB : DOP_MUL,
                      r, a[0], &a[1], 0);
    }
    if (strcmp(n, "DECIMAL") == 0 || strcmp(n, "DEC") == 0 || strcmp(n, "BINARY") == 0 ||
        strcmp(n, "BIN") == 0 || strcmp(n, "FIXED") == 0) {
        int k;
        PTy r;
        if (!bif_args(e, n[0] == 'F' ? 2 : 1, 3, a)) return v_bad();
        /* characters: their converted precision is FIXED DECIMAL(N,0)
         * (G 9.2.3.2) */
        if (a[0].t.k == TK_CHAR) a[0] = char_to_arith(a[0], ty_fixdec(N_FIXDEC, 0));
        if (!need_arith(&a[0], n)) return v_bad();
        if (ty_float(a[0].t) && n[0] != 'F') {
            /* DECIMAL or BINARY of a float: a float of that base */
            PTy rt;
            int p;
            rt = ty_conv_flt(a[0].t, n[0] == 'B');
            if (nargs_of(e) == 3) { w_error("q is for a fixed result (G 9.5.2.2.1)"); return v_bad(); }
            if (nargs_of(e) >= 2) { if (!bif_prec(a[1], &p)) return v_bad(); rt.p = p; }
            return to_flt(a[0], rt);
        }
        if (ty_float(a[0].t)) {
            /* FIXED(x,p,q): fixed of x's base */
            PTy rt;
            if (!bif_pq(e, a, 1, ty_bin(a[0].t) ? TK_FIXBIN : TK_FIXDEC, ty_fixbin(15), &rt)) return v_bad();
            if (rt.k == TK_FIXBIN) return v_arith(bin_at(a[0], rt.q), rt);
            return flt_to_dec(a[0], rt);
        }
        k = n[0] == 'D' ? TK_FIXDEC : n[0] == 'B' ? TK_FIXBIN : a[0].t.k;
        if (!bif_pq(e, a, 1, k, ty_conv_fixed(a[0].t, k), &r)) return v_bad();
        return fix_to(a[0], r);
    }
    if (strcmp(n, "ONCHAR") == 0) {
        /* PL/I (F)'s: the character of ONSOURCE that the conversion
         * failed at, CHARACTER(1); a blank outside a CONVERSION ON-unit */
        Val r;
        int lp;
        if (pl_strict) { w_error("ONCHAR is PL/I (F)'s, not Subset G's"); return v_bad(); }
        if (e->hasargs && e->args) { w_error("this built-in takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.t = ty_char(-1, 0);
        lp = frame_alloc(4, 4);
        r.v = call1("pli_onchar", lp);
        r.len = hi_emit(HI_LOAD, TY_INT, lp, -1, 0, NULL);
        return r;
    }
    if (strcmp(n, "ONCODE") == 0 || strcmp(n, "ONSOURCE") == 0 || strcmp(n, "ONFILE") == 0 ||
        strcmp(n, "ONKEY") == 0) {
        /* the condition built-ins (G 9.5.4.53-56): the interrupt in
         * progress's, else 0 and the null string.  ONFILE and ONKEY
         * have no file conditions to report before P5 */
        Val r;
        if (e->hasargs && e->args) { w_error("this built-in takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        if (n[2] == 'C') return v_arith(call0("pli_oncode"), ty_fixbin(INT_P));
        r.t = ty_char(-1, 0);
        if (n[2] == 'S' || n[2] == 'F' || n[2] == 'K') {
            int lp;
            lp = frame_alloc(4, 4);
            r.v = call1(n[2] == 'S' ? "pli_onsource" : n[2] == 'F' ? "pli_onfile" : "pli_onkey", lp);
            r.len = hi_emit(HI_LOAD, TY_INT, lp, -1, 0, NULL);
        } else {
            r.v = iconst(0);
            r.len = iconst(0);
        }
        return r;
    }
    if (strcmp(n, "ALLOCATION") == 0 || strcmp(n, "ALLOCN") == 0) {
        /* IBM's: a CONTROLLED variable's generations, FIXED BINARY(31)
         * (SC26-3114-01; PL/I (F)'s is BIT(1), whether there is one) */
        Sym *s;
        if (pl_strict) { w_error("ALLOCATION is IBM's, not Subset G's"); return v_bad(); }
        s = NULL;
        if (!e->hasargs || nargs_of(e) != 1 || e->args->k != E_REF || e->args->hasargs || e->args->z || e->args->cv ||
            !(s = resolve(e->args)) || !is_ctl(s)) {
            w_error("ALLOCATION takes a level-1 CONTROLLED variable, unsubscripted");
            return v_bad();
        }
        return v_arith(call1("pli_ctl_count", ctl_anchor(s)), ty_fixbin(31));
    }
    if (strcmp(n, "DATAFIELD") == 0) {
        /* IBM's: the field NAME was raised for (beyond G) */
        Val r;
        int lp;
        if (pl_strict) { w_error("DATAFIELD is IBM's, not Subset G's"); return v_bad(); }
        if (e->hasargs && e->args) { w_error("this built-in takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.t = ty_char(-1, 0);
        lp = frame_alloc(4, 4);
        r.v = call1("pli_datafield", lp);
        r.len = hi_emit(HI_LOAD, TY_INT, lp, -1, 0, NULL);
        return r;
    }
    if (strcmp(n, "PAGENO") == 0 || strcmp(n, "LINENO") == 0 || strcmp(n, "FILEOPEN") == 0) {
        /* a file's page, line, or whether it is open (G 9.5.4.57,
         * .41, .30) */
        int f;
        if (!e->hasargs || nargs_of(e) != 1) { w_error("this built-in takes a file"); return v_bad(); }
        f = file_val(e->args, 0);
        if (n[0] == 'F') return v_bit(call1("pli_fileopen", f));
        return v_arith(call2(n[0] == 'P' ? "pli_pageno" : "pli_lineno", f, iconst(pl_rtline(e->line))), ty_fixbin(INT_P));
    }
    if (strcmp(n, "FILEREAD") == 0 || strcmp(n, "FILEWRITE") == 0) {
        /* FILEREAD(f, p, n), FILEWRITE(f, p, n), IBM's (SC27-1460,
         * Chapter 19): n bytes of a TYPE(U) file to or from the storage
         * at p, a pointer or an offset declared with its area; how many
         * were moved, FIXED BINARY(31) */
        int f;
        Val p;
        Val k;
        if (pl_strict) { w_error("FILEREAD and FILEWRITE are IBM's, not Subset G's"); return v_bad(); }
#ifdef PLI_TARGET_S370
        w_error("FILEREAD and FILEWRITE are the workstation's: an S/370 has no file of bytes");
        return v_bad();
#endif
        if (!e->hasargs || nargs_of(e) != 3) { w_error("FILEREAD and FILEWRITE take a file, a locator and a number of bytes"); return v_bad(); }
        f = file_val(e->args, n[4] == 'R');
        p = ex(e->args->next);
        if (p.t.k == TK_OFFSET) {
            if (p.vhi < 0) { w_error("this OFFSET has no area to be read in"); return v_bad(); }
            p.v = bin(HI_ADD, addi(p.vhi, 8), p.v);
        } else if (p.t.k != TK_PTR) { w_error("a locator is a POINTER or an OFFSET"); return v_bad(); }
        k = ex(e->args->next->next);
        if (!need_arith(&k, n)) return v_bad();
        return v_arith(call4(n[4] == 'R' ? "pli_fileread" : "pli_filewrite", f, p.v, to_int(k), iconst(pl_rtline(e->line))),
                       ty_fixbin(31));
    }
    if (strcmp(n, "VALID") == 0) {
        /* VALID(x), x pictured (G 9.5.4.82) */
        int addr;
        PTy t;
        Sym *ts;
        if (!e->hasargs || nargs_of(e) != 1 || e->args->k != E_REF || !ref_addr(e->args, &addr, &t, &ts) ||
            !(t.k == TK_PIC || (t.k == TK_CHAR && t.pic))) {
            w_error("VALID takes a PICTURE variable (G 9.5.4.82)");
            return v_bad();
        }
        return v_bit(call2("pli_pic_valid", addr,
                           hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL)));
    }
    if (strcmp(n, "EDIT") == 0) {
        /* EDIT(x, picture) (G 9.5.4.25): the picture's, known at run time */
        Val x;
        Val ps;
        Val r;
        int n2;
        int ia[6];
        if (!bif_args(e, 2, 2, a)) return v_bad();
        x = a[0];
        ps = a[1];
        if (ps.t.k != TK_CHAR) { w_error("EDIT's picture is a character string"); return v_bad(); }
        if (x.t.k == TK_BIT) x = bit_to_fix(x);
        n2 = call3("pli_pic_len", ps.v, ps.len, iconst(pl_rtline(e->line)));
        memset(&r, 0, sizeof(r));
        r.v = dyn_alloc(addi(n2, 1));
        r.len = n2;
        r.t = ty_char(-1, 0);
        if (x.t.k == TK_CHAR) {
            ia[0] = r.v; ia[1] = ps.v; ia[2] = ps.len; ia[3] = x.v; ia[4] = x.len; ia[5] = iconst(pl_rtline(e->line));
            call_n("pli_edit_char", 6, ia);
        } else if (ty_float(x.t)) {
            int args[8];
            int tags[8];
            int na;
            int lo;
            int hi;
            args[0] = r.v; args[1] = ps.v; args[2] = ps.len;
            tags[0] = tags[1] = tags[2] = 0;
            na = 3;
            lo = flt_wide(x, &hi);
            push_dbl(args, tags, &na, lo, hi);
            args[na] = iconst(pl_rtline(e->line)); tags[na] = 0; na++;
            call_t("pli_edit_dbl", na, args, tags, NULL);
        } else if (ty_fixed(x.t)) {
            x = to_dec(x);
            ia[0] = r.v; ia[1] = ps.v; ia[2] = ps.len; ia[3] = dec_addr(&x); ia[4] = ddesc(x.t); ia[5] = iconst(pl_rtline(e->line));
            call_n("pli_edit_dec", 6, ia);
        } else { w_error("EDIT edits a computational value"); return v_bad(); }
        return r;
    }
    if (strcmp(n, "EMPTY") == 0) {
        /* an area with nothing allocated in it (G 9.5.4.26) */
        Val r;
        if (e->hasargs && e->args) { w_error("EMPTY takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.t.k = TK_AREA;
        r.isk = 1;
        r.v = iconst(0);
        return r;
    }
    if (strcmp(n, "POINTER") == 0 || strcmp(n, "PTR") == 0 || strcmp(n, "OFFSET") == 0) {
        /* POINTER(o, a), OFFSET(p, a) (G 9.5.4.58, .52) */
        Val r;
        Val x;
        int ar;
        if (!e->hasargs || nargs_of(e) != 2 || e->args->next->k != E_REF) { w_error("this takes a locator and an area"); return v_bad(); }
        x = ex(e->args);
        ar = area_addr(e->args->next, cur_env);
        memset(&r, 0, sizeof(r));
        if (n[0] == 'P') {
            if (x.t.k != TK_OFFSET) { w_error("POINTER's first argument is an OFFSET"); return v_bad(); }
            r.t.k = TK_PTR;
            /* the null offset (NULLO, -1) to the null pointer */
            r.v = bin(HI_AND, bin(HI_ADD, addi(ar, 8), x.v),
                      hi_emit(HI_NEG, TY_INT, bin(HI_SNE, x.v, iconst(-1)), -1, 0, NULL));
        } else {
            if (x.t.k != TK_PTR) { w_error("OFFSET's first argument is a POINTER, ADDR's (G App. D.7.2 item 9)"); return v_bad(); }
            r.t.k = TK_OFFSET;
            /* the null pointer to the null offset, -1 */
            r.v = bin(HI_OR, bin(HI_SUB, x.v, addi(ar, 8)),
                      hi_emit(HI_NEG, TY_INT, bin(HI_SEQ, x.v, iconst(0)), -1, 0, NULL));
            r.vhi = ar;
        }
        return r;
    }
    if (strcmp(n, "NULLO") == 0) {
        /* PL/I (F)'s null offset (GC28-8201-4): -1, as no offset into
         * an area is; POINTER of it is NULL, OFFSET of NULL it */
        Val r;
        if (pl_strict) { w_error("NULLO is PL/I (F)'s, not Subset G's"); return v_bad(); }
        if (e->hasargs && e->args) { w_error("NULLO takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.v = iconst(-1);
        r.vhi = -1;
        r.t.k = TK_OFFSET;
        return r;
    }
    if (strcmp(n, "COUNT") == 0) {
        /* PL/I (F)'s COUNT(file): the data items the last GET or PUT
         * on it transmitted */
        if (pl_strict) { w_error("COUNT is PL/I (F)'s, not Subset G's"); return v_bad(); }
        if (!e->hasargs || nargs_of(e) != 1) { w_error("COUNT takes a file"); return v_bad(); }
        return v_arith(call1("pli_count", file_val(e->args, 0)), ty_fixbin(15));
    }
    if (strcmp(n, "NULL") == 0) {
        /* the null pointer value (G 9.5.4.51): address 0 */
        Val r;
        if (e->hasargs && e->args) { w_error("NULL takes no arguments"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.v = iconst(0);
        r.t.k = TK_PTR;
        return r;
    }
    if (strcmp(n, "ADDR") == 0) {
        /* a variable's address (G 9.5.4.4): a scalar element, or an
         * array or structure whole */
        Val r;
        int addr;
        PTy t;
        Sym *s;
        if (!e->hasargs || nargs_of(e) != 1 || e->args->k != E_REF) { w_error("ADDR takes a variable"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.t.k = TK_PTR;
        if ((s = whole_struct(e->args)) != NULL || (s = whole_array(e->args)) != NULL) {
            r.v = base_addr(s);
            return r;
        }
        addr = -1;
        if (!ref_addr(e->args, &addr, &t, &s) && !(addr >= 0 && s && s->ty.k == TK_STRUCT)) {
            /* (a structure's element, S(2), has its address) */
            w_error("ADDR takes a variable");
            return v_bad();
        }
        r.v = addr;
        return r;
    }
    if (strcmp(n, "LENGTH") == 0) {
        if (!bif_args(e, 1, 1, a)) return v_bad();
        ibm_str(&a[0]);
        if (a[0].t.k == TK_BIT) return v_arith(a[0].mem ? a[0].len : iconst(1), ty_fixbin(INT_P));
        if (a[0].t.k != TK_CHAR) { w_error("LENGTH takes a string"); return v_bad(); }
        return v_arith(a[0].len, ty_fixbin(INT_P));
    }
    if (strcmp(n, "MAXLENGTH") == 0) {
        /* the declared length (G 9.5.4.47) */
        if (!bif_args(e, 1, 1, a)) return v_bad();
        if (a[0].t.k != TK_CHAR && a[0].t.k != TK_BIT) { w_error("MAXLENGTH takes a string"); return v_bad(); }
        if (a[0].t.len < 0) return v_arith(a[0].len, ty_fixbin(INT_P));
        return v_arith(iconst(a[0].t.len), ty_fixbin(INT_P));
    }
    if (strcmp(n, "SUBSTR") == 0) {
        Val r;
        int i;
        if (!bif_args(e, 2, 3, a)) return v_bad();
        ibm_str(&a[0]);
        if (a[0].t.k != TK_CHAR && a[0].t.k != TK_BIT) { w_error("SUBSTR takes a string"); return v_bad(); }
        if (!need_arith(&a[1], "SUBSTR") || (nargs_of(e) == 3 && !need_arith(&a[2], "SUBSTR"))) return v_bad();
        memset(&r, 0, sizeof(r));
        i = to_int(a[1]);
        if (a[0].t.k == TK_BIT) {
            Val x;
            int n2;
            int sl;
            x = bit_mem(a[0]);
            n2 = nargs_of(e) == 3 ? to_int(a[2]) : bin(HI_ADD, bin(HI_SUB, x.len, i), iconst(1));
            sl = h_kind[n2] == HI_ICONST ? h_val[n2] : -1;
            /* STRINGRANGE's revised length is the value's; the type
             * keeps the length written, and a revised null BIT(1) is
             * a zero byte */
            if (cond_enabled(C_STRINGRANGE)) strg_revise(&i, &n2, x.len, nargs_of(e) == 3);
            r = v_bitmem(bit_place(sl < 0 ? x.t.len : sl, n2), n2, sl);
            if (sl == 1 && cond_enabled(C_STRINGRANGE)) hi_emit(HI_STORE, TY_CHAR, r.v, iconst(0), 0, NULL);
            call4("pli_bitsub", r.v, x.v, bin(HI_SUB, i, iconst(1)), n2);
            if (sl == 1) r.t.len = 1;
            return r;
        }
        if (nargs_of(e) == 3) r.len = to_int(a[2]);
        else r.len = bin(HI_ADD, bin(HI_SUB, a[0].len, i), iconst(1));
        if (cond_enabled(C_STRINGRANGE)) strg_revise(&i, &r.len, a[0].len, nargs_of(e) == 3);
        r.v = bin(HI_ADD, a[0].v, bin(HI_SUB, i, iconst(1)));
        r.t = ty_char(a[0].t.len, 1);
        if (nargs_of(e) == 3 && h_kind[r.len] == HI_ICONST) { r.t.len = h_val[r.len]; r.t.var = 0; }
        return r;
    }
    if (strcmp(n, "INDEX") == 0 || strcmp(n, "VERIFY") == 0 || strcmp(n, "SEARCH") == 0) {
        int st;
        if (!bif_args(e, 2, 3, a)) return v_bad();
        if (n[0] == 'I') { ibm_str(&a[0]); ibm_str(&a[1]); }
        else { ibm_chr(&a[0]); ibm_chr(&a[1]); }
        if (ibm_conv() && a[0].t.k != a[1].t.k) { a[0] = ibm_char(a[0]); a[1] = ibm_char(a[1]); }
        if (nargs_of(e) == 3 && !need_arith(&a[2], n)) return v_bad();
        st = nargs_of(e) == 3 ? to_int(a[2]) : iconst(1);
        if (a[0].t.k == TK_BIT && a[1].t.k == TK_BIT && n[0] == 'I' && nargs_of(e) == 2) {
            Val x;
            Val y;
            x = bit_mem(a[0]);
            y = bit_mem(a[1]);
            return v_arith(call4("pli_bitindex", x.v, x.len, y.v, y.len), ty_fixbin(INT_P));
        }
        if (a[0].t.k != TK_CHAR || a[1].t.k != TK_CHAR) { w_error("this takes character strings here (bit strings: P2's INDEX alone)"); return v_bad(); }
        if (n[0] == 'I') {
            int args[5];
            args[0] = a[0].v; args[1] = a[0].len; args[2] = a[1].v; args[3] = a[1].len; args[4] = st;
            return v_arith(call_n("pli_index_from", 5, args), ty_fixbin(INT_P));
        }
        {
            int args[6];
            args[0] = a[0].v; args[1] = a[0].len; args[2] = a[1].v; args[3] = a[1].len; args[4] = st;
            args[5] = iconst(n[0] == 'S');
            return v_arith(call_n("pli_verify", 6, args), ty_fixbin(INT_P));
        }
    }
    if (strcmp(n, "TALLY") == 0) {
        if (!bif_args(e, 2, 2, a)) return v_bad();
        ibm_chr(&a[0]);
        ibm_chr(&a[1]);
        if (a[0].t.k != TK_CHAR || a[1].t.k != TK_CHAR) { w_error("TALLY takes character strings here"); return v_bad(); }
        return v_arith(call4("pli_tally", a[0].v, a[0].len, a[1].v, a[1].len), ty_fixbin(INT_P));
    }
    if (strcmp(n, "TRANSLATE") == 0 || strcmp(n, "REVERSE") == 0 || strcmp(n, "TRIM") == 0) {
        Val r;
        if (!bif_args(e, n[1] == 'E' ? 1 : n[1] == 'R' && n[2] == 'I' ? 1 : 2, n[1] == 'E' ? 1 : 3, a)) return v_bad();
        {
            int i;
            for (i = 0; i < nargs_of(e); i++) ibm_chr(&a[i]);
        }
        if (a[0].t.k != TK_CHAR) { w_error("this takes a character string"); return v_bad(); }
        memset(&r, 0, sizeof(r));
        r.v = a[0].t.len >= 0 && a[0].t.len <= 4096 ? char_temp(a[0].t.len) : dyn_alloc(a[0].len);
        r.t = ty_char(a[0].t.len, 1);
        r.len = a[0].len;
        if (n[1] == 'E') { call3("pli_reverse", r.v, a[0].v, a[0].len); return r; }
        if (n[1] == 'R' && n[2] == 'A') {
            int args[7];
            if (a[1].t.k != TK_CHAR || (nargs_of(e) == 3 && a[2].t.k != TK_CHAR)) { w_error("TRANSLATE takes character strings"); return v_bad(); }
            args[0] = r.v; args[1] = a[0].v; args[2] = a[0].len; args[3] = a[1].v; args[4] = a[1].len;
            args[5] = nargs_of(e) == 3 ? a[2].v : iconst(0);
            args[6] = nargs_of(e) == 3 ? a[2].len : iconst(-1);
            call_n("pli_translate", 7, args);
            return r;
        }
        {
            /* TRIM: blanks by default, each side */
            int args[7];
            Val blank;
            Ast sp;
            memset(&sp, 0, sizeof(sp));
            sp.k = E_STR; sp.s = " "; sp.len = 1; sp.line = e->line;
            blank = ex(&sp);
            if (nargs_of(e) < 2) a[1] = blank;
            if (nargs_of(e) < 3) a[2] = blank;
            if (a[1].t.k != TK_CHAR || a[2].t.k != TK_CHAR) { w_error("TRIM takes character strings"); return v_bad(); }
            args[0] = r.v; args[1] = a[0].v; args[2] = a[0].len; args[3] = a[1].v; args[4] = a[1].len;
            args[5] = a[2].v; args[6] = a[2].len;
            r.len = call_n("pli_trim", 7, args);
            return r;
        }
    }
    if (strcmp(n, "REPEAT") == 0) {
        /* PL/I (F)'s REPEAT(s, i) (GC28-8201-4): s and i copies more of
         * it, s alone for i <= 0; of characters or bits */
        Val r;
        int k;
        int sl;
        if (pl_strict) { w_error("REPEAT is PL/I (F)'s, not Subset G's"); return v_bad(); }
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[1], "REPEAT")) return v_bad();
        ibm_str(&a[0]);
        if (a[0].t.k != TK_CHAR && a[0].t.k != TK_BIT) { w_error("REPEAT takes a string"); return v_bad(); }
        k = to_int(a[1]);
        /* the copies: max(i, 0) + 1 */
        k = addi(bin(HI_AND, k, bin(HI_XOR, bin(HI_SRA, k, iconst(31)), iconst(-1))), 1);
        memset(&r, 0, sizeof(r));
        if (a[0].t.k == TK_BIT) {
            Val x;
            int nb;
            x = bit_mem(a[0]);
            nb = bin(HI_MUL, x.len, k);
            sl = (x.t.len >= 0 && h_kind[k] == HI_ICONST) ? x.t.len * h_val[k] : -1;
            r = v_bitmem(bit_place(sl, nb), nb, sl);
            call4("pli_bitrep", r.v, x.v, x.len, k);
            return r;
        }
        sl = (a[0].t.len >= 0 && h_kind[k] == HI_ICONST) ? a[0].t.len * h_val[k] : -1;
        r.v = sl >= 0 && sl <= 4096 ? char_temp(sl) : dyn_alloc(bin(HI_MUL, a[0].len, k));
        {
            int args[5];
            args[0] = r.v; args[1] = a[0].v; args[2] = a[0].len; args[3] = k; args[4] = iconst(pl_rtline(wl_line));
            r.len = call_n("pli_copy", 5, args);
        }
        r.t = ty_char(sl, sl < 0);
        return r;
    }
    if (strcmp(n, "COPY") == 0) {
        Val r;
        int k;
        int sl;
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[1], "COPY")) return v_bad();
        ibm_chr(&a[0]);
        if (a[0].t.k != TK_CHAR) { w_error("COPY of a bit string is not yet taken"); return v_bad(); }
        k = to_int(a[1]);
        memset(&r, 0, sizeof(r));
        sl = (a[0].t.len >= 0 && h_kind[k] == HI_ICONST) ? a[0].t.len * h_val[k] : -1;
        r.v = sl >= 0 && sl <= 4096 ? char_temp(sl) : dyn_alloc(bin(HI_MUL, a[0].len, k));
        {
            int args[5];
            args[0] = r.v; args[1] = a[0].v; args[2] = a[0].len; args[3] = k; args[4] = iconst(pl_rtline(wl_line));
            r.len = call_n("pli_copy", 5, args);
        }
        r.t = ty_char(sl, sl < 0);
        return r;
    }
    if (strcmp(n, "ISOCHAR") == 0) {
        /* G 9.5.4.38: the control character at column c, row r of the
         * ISO tables -- the byte c*16+r in SLOW-32's ISO 8859-1, the
         * target's code for it on S/370 (iso_char) */
        Val r;
        int c;
        int w;
        if (!bif_args(e, 2, 2, a) || !need_arith(&a[0], n) || !need_arith(&a[1], n)) return v_bad();
        c = to_int(a[0]);
        w = to_int(a[1]);
        if (h_kind[c] != HI_ICONST || h_kind[w] != HI_ICONST) { w_error("ISOCHAR's arguments are integer constants (G 9.5.4.38)"); return v_bad(); }
        c = h_val[c];
        w = h_val[w];
        if (!(((c == 0 || c == 1 || c == 8 || c == 9) && w >= 0 && w <= 15) || (c == 7 && w == 15) || (c == 15 && w == 15))) {
            w_error("ISOCHAR(c, r): c is 0, 1, 8 or 9 and r 0 to 15, or c and r 7 and 15 or 15 and 15 (G 9.5.4.38)");
            return v_bad();
        }
        memset(&r, 0, sizeof(r));
        r.t = ty_char(1, 0);
        r.v = char_temp(1);
        r.len = iconst(1);
        call3("pli_fill", r.v, iconst(1), iconst(iso_char(c * 16 + w)));
        return r;
    }
    if (strcmp(n, "CURRENTSIZE") == 0) {
        /* G 9.5.4.19: the bytes x's generation occupies, FIXED
         * BINARY(31) -- what ALLOCATE took for it */
        Sym *s;
        int addr;
        PTy ty;
        if (!e->hasargs || nargs_of(e) != 1) { w_error("CURRENTSIZE takes one argument"); return v_bad(); }
        if ((s = whole_struct(e->args)) != NULL) {
            if (s->dynlay && !s->parent) return v_arith(lay_size(s, base_addr(s)), ty_fixbin(INT_P));
            if (s->refm) { w_error("CURRENTSIZE of a structure with REFER is of its major structure here"); return v_bad(); }
            if (s->adyn) base_addr(s);     /* an up-level one's layout found here */
            return v_arith(vmul(nelem_v(s), elem_bytes_v(s)), ty_fixbin(INT_P));
        }
        if ((s = whole_array(e->args)) != NULL) return v_arith(vmul(nelem_v(s), elem_bytes_v(s)), ty_fixbin(INT_P));
        if (!ref_addr(e->args, &addr, &ty, &s) || !s) { w_error("CURRENTSIZE's argument is a variable (G 9.5.4.19)"); return v_bad(); }
        if (s->hasref) { w_error("CURRENTSIZE of a structure with REFER is of its major structure here"); return v_bad(); }
        return v_arith(elem_bytes_v(s), ty_fixbin(INT_P));
    }
    if (strcmp(n, "IDENTICAL") == 0) {
        Val r;
        if (!e->hasargs || nargs_of(e) != 2) { w_error("IDENTICAL takes two arguments"); return v_bad(); }
        if (!identical(e->args, e->args->next, &r)) return v_bad();
        return r;
    }
    if (strcmp(n, "HIGH") == 0 || strcmp(n, "LOW") == 0) {
        Val r;
        int k;
        if (!bif_args(e, 1, 1, a) || !need_arith(&a[0], n)) return v_bad();
        k = to_int(a[0]);
        memset(&r, 0, sizeof(r));
        r.t = ty_char(h_kind[k] == HI_ICONST ? h_val[k] : -1, 0);
        r.v = r.t.len >= 0 && r.t.len <= 4096 ? char_temp(r.t.len) : dyn_alloc(k);
        call3("pli_fill", r.v, k, iconst(n[0] == 'H' ? 255 : 0));
        r.len = k;
        return r;
    }
    if (strcmp(n, "COLLATE") == 0 || strcmp(n, "DATE") == 0 || strcmp(n, "TIME") == 0 ||
        strcmp(n, "DATETIME") == 0) {
        Val r;
        int len;
        if (e->hasargs && e->args) { w_error("this takes no arguments"); return v_bad(); }
        len = n[0] == 'C' ? 256 : strcmp(n, "DATE") == 0 ? 6 : strcmp(n, "TIME") == 0 ? 9 : 17;
        memset(&r, 0, sizeof(r));
        r.v = char_temp(len);
        r.len = iconst(len);
        r.t = ty_char(len, 0);
        if (n[0] == 'C') call1("pli_collate", r.v);
        else call2("pli_datetime", r.v, iconst(strcmp(n, "DATE") == 0 ? 0 : strcmp(n, "TIME") == 0 ? 1 : 2));
        return r;
    }
    if (strcmp(n, "CHARACTER") == 0 || strcmp(n, "CHAR") == 0 || strcmp(n, "BIT") == 0) {
        /* explicit conversion, to a length if given (G 9.5.4.10, .13) */
        Val x;
        int ln;
        if (!bif_args(e, 1, 2, a)) return v_bad();
        x = n[0] == 'B' ? to_bits(a[0]) : (a[0].t.k == TK_CHAR ? a[0] : to_char_val(a[0]));
        if (nargs_of(e) == 2) {
            PTy t;
            int place;
            if (!bif_prec(a[1], &ln)) return v_bad();
            if (n[0] == 'B') {
                t = ty_bit(ln);
                place = bit_place(ln, iconst(ln));
                bit_store(place, t, x);
                return v_bitmem(place, iconst(ln), ln);
            }
            t = ty_char(ln, 0);
            place = char_temp(ln);
            store_at(place, t, x, NULL);
            x.v = place; x.len = iconst(ln); x.t = t;
        }
        return x;
    }
    if (strcmp(n, "BOOL") == 0) {
        Val x;
        Val y;
        int z;
        int place;
        int args[7];
        if (!bif_args(e, 3, 3, a)) return v_bad();
        if (a[2].t.k != TK_BIT) { w_error("BOOL's third argument is a bit string, its truth table"); return v_bad(); }
        x = bit_mem(to_bits(a[0]));
        y = bit_mem(to_bits(a[1]));
        z = bit_to_fix(a[2]).v;
        /* z is BIT(4); fewer bits are padded on the right (G 9.5.4.11) */
        if (a[2].t.len >= 0 && a[2].t.len < 4) z = bin(HI_SLL, z, iconst(4 - a[2].t.len));
        place = bit_place((x.t.len >= 0 && y.t.len >= 0) ? imax(x.t.len, y.t.len) : -1, bin(HI_ADD, x.len, y.len));
        args[0] = place; args[1] = x.v; args[2] = x.len; args[3] = y.v; args[4] = y.len; args[5] = z;
        return v_bitmem(place, call_n("pli_bool", 6, args),
                        (x.t.len >= 0 && y.t.len >= 0) ? imax(x.t.len, y.t.len) : -1);
    }
    if (strcmp(n, "UNSPEC") == 0) {
        /* the bits of a variable's storage (G 9.5.4.81; 1.5.2 item 11) */
        int addr;
        PTy t;
        Sym *s;
        int nb;
        if (!e->hasargs || nargs_of(e) != 1) { w_error("UNSPEC takes one argument"); return v_bad(); }
        s = e->args->k == E_REF ? lookup(cur_env, e->args->s) : NULL;
        if (!s || s->kind != SK_VAR || !ref_addr(e->args, &addr, &t, &s)) {
            /* a value, not a variable: its own bits */
            Val x;
            x = ex(e->args);
            wl_line = e->line;
            if (x.t.k == TK_CHAR) return v_bitmem(x.v, bin(HI_SLL, x.len, iconst(3)), x.t.len >= 0 ? x.t.len * 8 : -1);
            if (x.t.k == TK_BIT) return x;
            if (!ty_arith(x.t) && x.t.k != TK_PTR) { w_error("UNSPEC of this value is not yet taken"); return v_bad(); }
            t = x.t;
            addr = frame_alloc(ty_bytes(t) > 0 ? ty_bytes(t) : 1, 4);
            store_at(addr, t, x, NULL);
        }
        if ((t.k == TK_CHAR || t.k == TK_BIT) && t.len < 0) {
            /* a parameter of (*) length: its storage, as long as its
             * argument's (a VARYING one's as vary_bits has it) */
            int nbv;
            if (!s) { w_error("UNSPEC of this (*) value is not yet taken"); return v_bad(); }
            if (t.var) nbv = vary_bits(addr);
            else if (t.k == TK_CHAR) nbv = bin(HI_SLL, s->lenv, iconst(3));
            else nbv = s->lenv;
            return v_bitmem(addr, nbv, -1);
        }
        if (t.k == TK_CHAR && t.var) return v_bitmem(addr, vary_bits(addr), -1);
        if (s && s->packed) return load_at(addr, t, s);    /* its own bits, packed */
        if (t.k == TK_BIT) return v_bitmem(addr, iconst(t.len), t.len);    /* n bits, not its bytes' */
        nb = ty_bytes(t) * 8;
        return v_bitmem(addr, iconst(nb), nb);
    }
    *done = 0;
    return v_bad();
}

/* UNSPEC of a VARYING string at addr: its two bytes of length and its
 * current characters, as IBM's compilers give it -- not the bytes past
 * them, which hold nothing defined */
static int vary_bits(int addr) {
    return bin(HI_SLL, addi(hi_emit(HI_LOAD, TY_SHORT | TY_UNSIGNED, addr, -1, 0, NULL), 2), iconst(3));
}

/* IBM's contextual declaration (beyond G, which declares every name):
 * a name CALLed, or written with arguments and no built-in, and not
 * declared, is an EXTERNAL ENTRY with no descriptor list, declared in
 * the external procedure as implicit declarations are.  Its arguments
 * go as bare_entry has them; a function's result has the attributes
 * of the name's first letter, I to N FIXED BINARY(15), any other FLOAT
 * DECIMAL(6), as PL/I (F) gives them. */
static Sym *imp_entry(Ast *r, int func) {
    Blk *b;
    Decl *d;
    char m[300];
    b = cur_env;
    while (b->up && b->up != pl_outer && !(b->up->node && b->up->node->k == S_PACKAGE)) b = b->up;
    d = calloc(1, sizeof(Decl));
    if (!d) { fdputs("pli: out of memory\n", 2); exit(1); }
    d->name = r->s;
    d->line = r->line;
    d->a.has = AT_ENTRY | AT_EXTERNAL;
    if (func) {
        Attr *ra;
        ra = calloc(1, sizeof(Attr));
        if (!ra) { fdputs("pli: out of memory\n", 2); exit(1); }
        if (r->s[0] >= 'I' && r->s[0] <= 'N') { ra->has = AT_FIXED | AT_BINARY | AT_PREC; ra->p = 15; }
        else { ra->has = AT_FLOAT | AT_DECIMAL | AT_PREC; ra->p = 6; }
        d->a.ret = ra;
    }
    snprintf(m, sizeof(m), "%.60s is not declared: EXTERNAL ENTRY%s, as IBM's compilers declare a name %s (G declares every name, App. D.5.2)",
             r->s, func ? (r->s[0] >= 'I' && r->s[0] <= 'N' ? " RETURNS(FIXED BINARY(15))" : " RETURNS(FLOAT DECIMAL(6))") : "",
             func ? "used with arguments" : "CALLed");
    pl_msg_at(r->line, "warning: ", m);
    entry_decl(b, d);
    {
        Sym *is;
        is = blk_find(b, r->s);
        if (is) is->implicit = 1;
        return is;
    }
}

/* --- pseudo-variables (G 7.6.4) ------------------------------------ */

/* SUBSTR, UNSPEC, STRING or EXPONENT written with arguments as an
 * assignment's target, not declared otherwise: the pseudo-variable
 * (G 4.5.4 Case 2.2.2 makes it BUILTIN); PAGENO and ONSOURCE are
 * taken in S_ASSIGN itself */
static int pseudo_target(Ast *x) {
    Sym *b;
    if (x->k != E_REF || !x->hasargs || x->z || x->cv) return 0;
    if (strcmp(x->s, "SUBSTR") != 0 && strcmp(x->s, "UNSPEC") != 0 &&
        strcmp(x->s, "STRING") != 0 && strcmp(x->s, "EXPONENT") != 0) return 0;
    b = lookup(cur_env, x->s);
    return !b || b->kind == SK_BUILTIN;
}

/* the run time's ERROR (ONCODE 3) unless 0 <= i-1 <= i-1+n <= k: what
 * G 7.6.4.5 Case 3.2 says MUST NOT occur, which would write outside
 * the string */
/* STRINGRANGE (beyond G): SUBSTR(s, *i, *n) of a string k long is
 * checked by the run time, which raises the condition and gives back
 * the arguments forced within the limits (IBM's normal return) */
static void strg_revise(int *i, int *n, int k, int hasj) {
    int a[6];
    int t;
    t = char_temp(4);
    a[0] = *i; a[1] = *n; a[2] = k; a[3] = iconst(hasj); a[4] = t; a[5] = iconst(pl_rtline(wl_line));
    *i = call_n("pli_strg", 6, a);
    *n = hi_emit(HI_LOAD, TY_INT, t, -1, 0, NULL);
}

static void substr_range(int i, int n, int k) {
    int bad;
    if (cond_enabled(C_STRINGRANGE)) return;     /* strg_revise has checked */
    bad = bin(HI_OR, bin(HI_SLT, addi(i, -1), iconst(0)),
              bin(HI_OR, bin(HI_SLT, n, iconst(0)),
                  bin(HI_SGT, bin(HI_ADD, addi(i, -1), n), k)));
    raise_if(bad, C_ERROR, 3);
}

/* SUBSTR(t, i[, j]) = v (G 7.6.4.5): v converted to t's string type,
 * j long, set into t from its i-th character or bit; t keeps its
 * length */
static void assign_substr(Ast *s) {
    Ast *pv;
    int addr;
    PTy t;
    Sym *ts;
    Val iv;
    Val jv;
    Val x;
    Val str;
    int i;
    int n;
    int k;
    int na;
    pv = s->x;
    na = nargs_of(pv);
    if (na < 2 || na > 3) { w_error("SUBSTR takes two or three arguments"); return; }
    if (!ref_addr(pv->args, &addr, &t, &ts)) {
        w_error("SUBSTR as a target is of a string variable (G 7.6.4.5)");
        return;
    }
    if (t.k != TK_CHAR && t.k != TK_BIT) { w_error("SUBSTR as a target is of a string variable (G 7.6.4.5)"); return; }
    iv = ex(pv->args->next);
    jv = na == 3 ? ex(pv->args->next->next) : iv;
    if (!need_arith(&iv, "SUBSTR") || (na == 3 && !need_arith(&jv, "SUBSTR"))) return;
    x = ex(s->y);
    wl_line = s->line;
    i = to_int(iv);
    if (t.k == TK_CHAR) {
        str = load_at(addr, t, ts);
        k = str.len;
        n = na == 3 ? to_int(jv) : bin(HI_ADD, bin(HI_SUB, k, i), iconst(1));
        if (cond_enabled(C_STRINGRANGE)) strg_revise(&i, &n, k, na == 3);
        substr_range(i, n, k);
        if (x.t.k != TK_CHAR) {
            if (ty_arith(x.t) || x.t.k == TK_BIT) x = to_char_val(x);
            else { w_error("SUBSTR of a character string is assigned a value convertible to characters"); return; }
        }
        strz_check(x.len, n);
        char_move(bin(HI_ADD, str.v, addi(i, -1)), n, x.v, x.len);
        return;
    }
    if (t.var) { w_error("SUBSTR of a BIT VARYING target is not yet taken"); return; }
    k = t.len < 0 ? (ts ? ts->lenv : iconst(0)) : iconst(t.len);
    n = na == 3 ? to_int(jv) : bin(HI_ADD, bin(HI_SUB, k, i), iconst(1));
    if (cond_enabled(C_STRINGRANGE)) strg_revise(&i, &n, k, na == 3);
    substr_range(i, n, k);
    if (x.t.k != TK_BIT) x = to_bits(x);
    x = bit_mem(x);
    strz_check(x.len, n);
    {
        int a[5];
        /* a packed member's bits begin at its boff'th */
        a[0] = addr; a[1] = addi(i, ts && ts->packed ? ts->boff - 1 : -1); a[2] = n; a[3] = x.v; a[4] = x.len;
        call_n("pli_bitput", 5, a);
    }
}

/* STRING(x) = v (G 7.6.4.4): v converted to x's string class, as
 * long as all x's elements' maximum lengths, and shared out to them
 * in order -- a VARYING one takes its maximum */
static void assign_string(Ast *s) {
    Sym *sy;
    int addr;
    int cls;
    int var;
    int maxl;
    Val x;
    StrCx c;
    if (nargs_of(s->x) != 1) { w_error("STRING takes one argument"); return; }
    sy = string_operand(s->x->args, &addr, &cls, &var, &maxl);
    if (!sy) return;
    x = ex(s->y);
    wl_line = s->line;
    if (cls == 1) {
        if (x.t.k != TK_BIT) x = to_bits(x);
        x = bit_mem(x);
        c.src = bit_place(maxl, iconst(maxl));
        call4("pli_bitmove", c.src, iconst(maxl), x.v, x.len);
    } else {
        if (x.t.k != TK_CHAR) {
            if (ty_arith(x.t) || x.t.k == TK_BIT) x = to_char_val(x);
            else { w_error("STRING of characters is assigned a value convertible to characters"); return; }
        }
        if (!var) { call4("pli_cmove", addr, iconst(maxl), x.v, x.len); return; }
        c.src = char_temp(maxl > 0 ? maxl : 1);
        call4("pli_cmove", c.src, iconst(maxl), x.v, x.len);
    }
    c.pos = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, c.pos, iconst(0), 0, NULL);
    c.buf = -1;
    scal_walk(sy, addr, str_put, &c);
}

/* EXPONENT(x) = n (G 7.6.4.1): x's fraction kept, its exponent n --
 * OVERFLOW or UNDERFLOW past what x's precision holds */
static void assign_exponent(Ast *s) {
    int addr;
    PTy t;
    Sym *ts;
    Val n;
    Val r;
    if (nargs_of(s->x) != 1) { w_error("EXPONENT takes one argument"); return; }
    if (!ref_addr(s->x->args, &addr, &t, &ts) || !ty_float(t)) {
        w_error("EXPONENT as a target is of a FLOAT variable (G 7.6.4.1)");
        return;
    }
    n = ex(s->y);
    wl_line = s->line;
    if (!need_arith(&n, "EXPONENT")) return;
    n = to_flt(v_arith(to_int(n), ty_fixbin(INT_P)), ty_flt(TK_FLTBIN, N_FLTBIN));
    r = flt_math(MF_SETEXP, load_at(addr, t, ts), &n, t);
    store_at(addr, t, r, ts);
}

/* UNSPEC(x) = v (G 7.6.4.6): v converted to a bit string as long as
 * x's storage, which it becomes -- the bits UNSPEC(x) gives */
static void assign_unspec(Ast *s) {
    Ast *pv;
    int addr;
    PTy t;
    Sym *ts;
    Sym *agg;
    int nb;
    Val x;
    pv = s->x;
    if (nargs_of(pv) != 1) { w_error("UNSPEC takes one argument"); return; }
    if ((agg = whole_struct(pv->args)) != NULL || (agg = whole_array(pv->args)) != NULL) {
        if (agg->refm || agg->dyn || len_dyn(agg) || agg->adyn) { w_error("UNSPEC of this aggregate as a target is not yet taken"); return; }
        addr = base_addr(agg);
        nb = sym_bytes(agg) * 8;
    } else {
        if (!ref_addr(pv->args, &addr, &t, &ts)) { w_error("UNSPEC as a target is of a variable (G 7.6.4.6)"); return; }
        if (len_dyn(ts)) { w_error("UNSPEC of a CHARACTER(*) or BIT(*) parameter is not yet taken"); return; }
        nb = ty_bytes(t) * 8;
    }
    x = ex(s->y);
    wl_line = s->line;
    if (x.t.k != TK_BIT) x = to_bits(x);
    x = bit_mem(x);
    if (!agg && ts && ts->packed) {
        /* packed to the bit: its own bits */
        int a[5];
        a[0] = addr; a[1] = iconst(ts->boff); a[2] = iconst(t.len); a[3] = x.v; a[4] = x.len;
        call_n("pli_bitput", 5, a);
        return;
    }
    call4("pli_bitmove", addr, iconst(nb), x.v, x.len);
}

/* --- procedure calls ------------------------------------------------ */

/* the type a RETURNS (or any attribute set) gives */
static PTy attr_type(Attr *at, char *who, int line) {
    Sym t;
    memset(&t, 0, sizeof(t));
    t.name = who;
    t.pidx = 0;     /* a descriptor: (*) is allowed (G 7.3.5) */
    sym_type(&t, at, line);
    if ((at->has & AT_ENTRY) && t.ty.k == TK_NONE) t.ty.k = TK_ENTRY;   /* RETURNS(ENTRY) */
    return t.ty;
}

static Sym *param_sym(Blk *b, int i) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (s->pidx == i) return s;
    return NULL;
}

/* an argument that names a scalar variable or one element (a member
 * of a structure included, its subscripts anywhere in the qualified
 * name): its Sym, else NULL -- nothing emitted */
static Sym *arg_var(Ast *a) {
    Sym *v;
    Ast *c;
    Ast *x;
    int n;
    v = lookup(cur_env, a->s);
    if (!(v && v->kind == SK_VAR && !a->z && v->ty.k != TK_STRUCT)) {
        if (!(v && v->kind == SK_VAR) && !a->z && v) return NULL;   /* a procedure, a built-in */
        v = resolve(a);
    }
    if (!v || v->kind != SK_VAR || v->ty.k == TK_STRUCT) return NULL;
    n = 0;
    for (c = a; c; c = c->z)
        if (c->hasargs) for (x = c->args; x; x = x->next) n++;
    if (n != path_dims(v)) return NULL;
    return v;
}

static int same_type(PTy a, PTy b) {
    if (a.k != b.k || a.cx != b.cx) return 0;
    if (a.k == TK_FIXBIN) return a.p == b.p && a.q == b.q;
    if (a.k == TK_FIXDEC) return a.p == b.p && a.q == b.q;
    if (a.k == TK_CHAR) return a.var == b.var && (a.len == b.len || b.len < 0);
    if (a.k == TK_BIT) return a.len == b.len || b.len < 0;
    if (ty_float(a)) return a.p == b.p;
    return 1;
}

/* a call through an ENTRY value: set around call_proc */
static Val *call_ev;

#ifdef PLI_TARGET_S370
/* pli370's (s370/pli_s370_main.h): a call to an ENTRY OPTIONS(ASM ...),
 * MVS's linkage */
static Val pli_s370_call(Sym *p, Ast *ref, int want_value);
#endif

/* A call to an ENTRY declared with no descriptor list (IBM's; G has it
 * take no arguments).  A procedure of the name in the
 * same source -- a package's, or one of several external procedures --
 * is the one called, its parameters known; else, given arguments, each
 * goes as it is, as to null descriptors (SC26-3114, DESCRIPTORS).
 * G 4.6.5.9 Case 2.2. */
static Sym *bare_entry(Sym *p, Ast *ref) {
    Blk *b;
    Sym *q;
    Decl d;
    int n;
    int i;
    if (!p->bare || pl_strict || call_ev) return p;
    for (b = cur_env; b && b != pl_outer; b = b->up)
        if (b->node && b->node->k == S_PACKAGE) {
            q = blk_find(b, p->name);
            if (q && q != p && q->kind == SK_PROC && !q->bare && q->proc && q->proc->blk && q->proc->blk->up == b) return q;
            break;
        }
    n = nargs_of(ref);
    if (n == 0) return p;
    memset(&d, 0, sizeof(d));
    d.name = p->name;
    d.line = p->proc->line;
    d.a.ret = p->proc->ret;
    d.a.ndesc = n;
    d.a.desc = calloc((size_t)n, sizeof(Attr));
    if (!d.a.desc) { fdputs("pli: out of memory\n", 2); exit(1); }
    for (i = 0; i < n; i++) d.a.desc[i].nulldesc = 1;
    q = malloc(sizeof(Sym));
    if (!q) { fdputs("pli: out of memory\n", 2); exit(1); }
    *q = *p;
    q->proc = entry_shape(&d, p->blk);
    return q;
}

/* PUT LIST's: a RETURNS(PICTURE) function's value as its characters
 * (G 8.8.2.4 Step 5), not its numeric value -- for the call itself,
 * taken and cleared before its arguments are evaluated */
static int call_pic_chars;

/* CHECK (below w_put) */
/* the variables a statement changed, to raise CHECK for after it */
#define CHK_MAX 256
static Sym *chk_pend[CHK_MAX];   /* NULL: GET DATA's names, chk_gd[chk_flag] */
static int chk_flag[CHK_MAX];    /* -1, or a GET DATA's number in chk_gd */
static int chk_np;
static Ast *chk_dosrc[CHK_MAX];

/* GET DATA's checked names: those of its list CHECK is enabled for
 * (GET DATA's own rule), each with its number in the list; what the
 * statement read is raised in the order read (pli_chk_note) */
typedef struct { int n; Sym *m[512]; int idx[512]; } ChkGd;
static ChkGd *chk_gd[CHK_MAX];
static int chk_ngd;

static int check_on(Sym *u);
static void chk_add(Sym *t);
static void chk_now_ref(Ast *ref, int line);
static void chk_cv(Ast *d, int line);
static void chk_raise(Sym *u, int line);
static int check_on2(Sym *u, int anywhere);
static void chk_add_if(Sym *t, int flag);
static int chk_cond(Sym *u);
static int chk_units(Ast *c, Sym **u, int max);

static Val call_proc(Sym *p, Ast *ref, int want_value) {
    Ast *callee;
    Blk *cb;
    int slots[64];
    int ns;
    /* packed bit strings passed by reference: by a copy, put back
     * after the call (PL/I (F) passes them by reference, with their bit
     * offset; pli's arguments are addresses) */
    Sym *cbs[64];
    int cbaddr[64];
    int cbtmp[64];
    int ncb;
    int i;
    Ast *a;
    int np;
    char m[200];
    Val r;
    int picchars;
    Sym *named;
    named = p;
    picchars = call_pic_chars;
    call_pic_chars = 0;
    ncb = 0;
    if (p->bad) { w_error(p->bad); return v_bad(); }
#ifdef PLI_TARGET_S370
    if (p->s370opts) return pli_s370_call(p, ref, want_value);
#endif
    p = bare_entry(p, ref);
    callee = p->proc;
    cb = callee->blk;
    np = 0;
    for (a = callee->args; a; a = a->next) np = np + 1;
    if (nargs_of(ref) != np) {
        if (p->bare) sprintf(m, "%s is declared ENTRY with no descriptor list: no arguments in Subset G (G 4.6.5.9 Case 2.2)", p->name);
        else sprintf(m, "%s takes %d argument%s; %d given", p->name, np, np == 1 ? "" : "s", nargs_of(ref));
        w_error(m);
        return v_bad();
    }
    if (!call_ev && !(callee->flags & F_RECURSIVE)) {
        /* G 6.3.1: a procedure active already MUST be RECURSIVE.  The
         * one being lowered is, and so is every procedure containing
         * it; a call that goes round through others cannot be seen */
        Ast *q;
        for (q = cur_proc; q; q = proc_parent(q))
            if (q == callee) {
                sprintf(m, "%s is called while active and is not RECURSIVE (G 6.3.1)", p->name);
                w_error(m);
                return v_bad();
            }
    }
    if (want_value && !callee->ret) {
        sprintf(m, "%s has no RETURNS: it is called by CALL", p->name);
        w_error(m);
        return v_bad();
    }
    ns = 0;
    memset(&r, 0, sizeof(r));
    if (callee->ret) r.t = attr_type(callee->ret, p->name, callee->line);
    if (ret_hidden(callee)) {
        /* a (*) result: a pair the callee fills, its generation's
         * address and length */
        if (ret_star(r.t)) r.v = frame_alloc(8, 4);
        else r.v = frame_alloc(ty_bytes(r.t), ty_align(r.t));
        if (r.t.k == TK_AREA) call2("pli_area_init", r.v, iconst(r.t.len));   /* empty, its size known */
        slots[ns++] = r.v;
    }
    if (call_ev) slots[ns++] = call_ev->vhi;            /* the value's link, always */
    else if (proc_parent(callee)) slots[ns++] = chain_to(proc_parent(callee));
    i = 0;
    for (a = ref->args; a; a = a->next, i++) {
        Sym *ps;
        Sym *as;
        int addr;
        PTy at;
        ps = param_sym(cb, i);
        if (!ps) return v_bad();
        if (ns + 2 > 64) { w_error("too many arguments"); return v_bad(); }
        wl_line = a->line;
        if (ps->anyarg) {
            /* a null descriptor: the argument as it is, unconverted --
             * a variable's own storage, else a dummy of the
             * expression's own type */
            Sym *s;
            Val x;
            int t;
            if (a->k == E_REF && !(a->flags & 4)) {
                s = whole_struct(a);
                if (!s) s = whole_array(a);
                if (s) { slots[ns++] = base_addr(s); chk_add(s); continue; }
                as = arg_var(a);
                if (as && ref_addr(a, &addr, &at, &as)) { slots[ns++] = addr; chk_add(as); continue; }
            }
            x = ex(a);
            wl_line = a->line;
            if ((x.t.k == TK_CHAR && x.t.len < 0) || x.t.k == TK_BIT) {
                w_error("a string expression of no fixed length to a null descriptor is not yet taken");
                slots[ns++] = iconst(0);
                continue;
            }
            t = frame_alloc(ty_bytes(x.t), ty_align(x.t));
            store_at(t, x.t, x, NULL);
            slots[ns++] = t;
            continue;
        }
        if (is_ctl(ps)) {
            /* a CONTROLLED parameter (IBM's): a CONTROLLED variable
             * described alike, its asterisk extents any; passed as its
             * anchor's address, so that the parameter is its stack */
            Sym *s;
            int ok;
            s = NULL;
            ok = a->k == E_REF && !(a->flags & 4) && !a->hasargs && !a->cv && (s = resolve(a)) && is_ctl(s) &&
                 s->ndim == ps->ndim;
            if (ok && ps->ty.k == TK_STRUCT) ok = s->ty.k == TK_STRUCT && struct_same(s, ps);
            else if (ok && ctl_str(ps)) ok = s->ty.k == ps->ty.k && s->ty.var == ps->ty.var && (len_dyn(ps) || s->ty.len == ps->ty.len);
            else if (ok) ok = same_type(s->ty, ps->ty);
            if (!ok) {
                sprintf(m, "argument %d of %s must be a CONTROLLED variable described as parameter %s is", i + 1, p->name, ps->name);
                w_error(m);
                slots[ns++] = iconst(0);
                continue;
            }
            slots[ns++] = ctl_anchor(s);
            chk_add(s);
            continue;
        }
        if (ps->ty.k == TK_STRUCT) {
            /* a structure parameter: a structure described alike */
            Sym *st;
            st = whole_struct(a);
            if (!st || !struct_same(st, ps)) {
                sprintf(m, "argument %d of %s must be a structure described as parameter %s is", i + 1, p->name, ps->name);
                w_error(m);
                slots[ns++] = iconst(0);
                continue;
            }
            slots[ns++] = base_addr(st);
            chk_add(st);
            continue;
        }
        if (ps->ndim > 0) {
            /* an array parameter: an array of its element type, its
             * bounds the parameter's or, for (*), whatever they are --
             * passed after its address */
            Sym *s;
            int k;
            s = whole_array(a);
            if (!s && a->k == E_REF && !a->hasargs && !a->z) {
                Sym *ds;
                resolve_quiet = 1;
                ds = resolve(a);
                resolve_quiet = 0;
                if (ds && ds->kind == SK_VAR && ds->sc == SC_DEFINED && !ds->parent && def_corr(ds)) {
                    sprintf(m, "argument %d of %s: %s, DEFINED by correspondence, is no argument "
                               "(GC28-8201-4 Section I): pass its base, and define it on the parameter",
                            i + 1, p->name, ds->name);
                    w_error(m);
                    slots[ns++] = iconst(0);
                    continue;
                }
            }
            if (!s || s->ndim != ps->ndim || !same_type(s->ty, ps->ty)) {
                sprintf(m, "argument %d of %s must be an array like parameter %s (no dummy arrays in Subset G)", i + 1, p->name, ps->name);
                w_error(m);
                slots[ns++] = iconst(0);
                continue;
            }
            if (ns + 2 + 2 * s->ndim > 64) { w_error("too many arguments"); return v_bad(); }
            for (k = 0; k < s->ndim && !ps->dimstar && !s->dyn; k++)
                if (s->lo[k] != ps->lo[k] || s->ext[k] != ps->ext[k]) {
                    sprintf(m, "argument %d of %s has other bounds than parameter %s", i + 1, p->name, ps->name);
                    w_error(m);
                    break;
                }
            slots[ns++] = base_addr(s);
            chk_add(s);
            for (k = 0; ps->dimstar && k < s->ndim; k++) {
                slots[ns++] = dim_lo(s, k);
                slots[ns++] = dim_ext(s, k);
            }
            if (len_dyn(ps)) slots[ns++] = len_dyn(s) ? s->lenv : iconst(s->ty.len);
            continue;
        }
        /* by reference when the argument is a variable of the
         * parameter's type, not parenthesized -- a structure's member
         * too, qualified or not, an element of an array of them
         * subscripted anywhere in the name; else a dummy (G 6.4.7) */
        if (a->k == E_REF && !(a->flags & 4)) {
            as = arg_var(a);
            if (as && same_type(as->ty, ps->ty) && ref_addr(a, &addr, &at, &as)) {
                chk_add(as);      /* by reference: CHECK after the statement (GC28-8201-4 Section H) */
                if (as->packed && ncb < 64) {
                    Val x;
                    x = load_at(addr, as->ty, as);
                    cbs[ncb] = as;
                    cbaddr[ncb] = addr;
                    cbtmp[ncb] = x.v;
                    ncb++;
                    slots[ns++] = x.v;
                    if (len_dyn(ps)) slots[ns++] = iconst(as->ty.len);
                    continue;
                }
                slots[ns++] = addr;
                if (len_dyn(ps)) {
                    sym_fresh(as);
                    slots[ns++] = as->ty.len < 0 ? as->lenv : iconst(as->ty.len);
                }
                continue;
            }
        }
        {
            Val x;
            if (!(ps->ty.k == TK_ENTRY && entry_ref_value(a, &x))) x = ex(a);
            wl_line = a->line;
            if (ps->ty.k == TK_BIT && ps->ty.len < 0) {
                /* BIT(*): a dummy of the argument's bits, and their count */
                int t;
                if (x.t.k != TK_BIT) x = to_bits(x);
                x = bit_mem(x);
                t = bit_place(x.t.len, x.len);
                call4("pli_bitmove", t, x.len, x.v, x.len);
                slots[ns++] = t;
                slots[ns++] = x.len;
            } else if (ps->ty.k == TK_CHAR && ps->ty.len < 0) {
                if (x.t.k != TK_CHAR) {
                    if (ty_fixed(x.t)) x = to_char_val(x);
                    else { w_error("this argument to CHARACTER(*) is not yet taken (P2)"); x = v_bad(); }
                }
                if (ps->ty.var) {
                    /* CHARACTER(*) VARYING: a VARYING dummy (G 6.4.7),
                     * its length prefix and the characters, its maximum
                     * length theirs */
                    int t;
                    t = dyn_alloc(addi(x.len, 2));
                    hi_emit(HI_STORE, TY_SHORT, t, x.len, 0, NULL);
                    call3("memmove", addi(t, 2), x.v, x.len);
                    slots[ns++] = t;
                } else
                    slots[ns++] = x.v;
                slots[ns++] = x.len;
            } else {
                int t;
                t = frame_alloc(ty_bytes(ps->ty), ty_align(ps->ty));
                store_at(t, ps->ty, x, NULL);
                slots[ns++] = t;
            }
        }
    }
    wl_line = ref->line;
    if (!call_ev && check_on(named)) chk_raise(named, ref->line);   /* CHECK for an entry: before the call */
    {
        int c;
        if (call_ev) {
            int cb2;
            int k;
            cb2 = h_ncarg;
            for (k = 0; k < ns; k++) carg(slots[k], 0);
            c = hi_emit(HI_CALLP, TY_INT, call_ev->v, -1, ns, NULL);
            h_cbase[c] = cb2;
        } else c = call_n(p->link, ns, slots);
        for (i = 0; i < ncb; i++)
            store_at(cbaddr[i], cbs[i]->ty, v_bitmem(cbtmp[i], iconst(cbs[i]->ty.len), cbs[i]->ty.len), cbs[i]);
        if (!ret_hidden(callee)) r.v = c;
        if (callee->ret && ty_float(r.t) && !r.t.cx) {
            r.vhi = -1;
#ifdef PLI_NATIVE_F64
            h_ty[c] = flt_long(r.t) ? TY_DOUBLE : TY_FLOAT;
#else
            if (flt_long(r.t)) r.vhi = hi_emit(HI_CALLHI, TY_INT, c, -1, 0, NULL);
            else h_ty[c] = TY_FLOAT;
#endif
        }
    }
    r.len = iconst(0);
    if (callee->ret && ret_star(r.t)) {
        /* into a temporary of this statement's, and the generation
         * freed */
        int p;
        int n;
        int bytes;
        int t;
        p = hi_emit(HI_LOAD, TY_INT, r.v, -1, 0, NULL);
        n = hi_emit(HI_LOAD, TY_INT, addi(r.v, 4), -1, 0, NULL);
        bytes = r.t.k == TK_BIT ? bin(HI_SRL, addi(n, 7), iconst(3)) : n;
        t = dyn_alloc(bytes);
        call3("memmove", t, p, bytes);
        call2("pli_free", p, iconst(pl_rtline(wl_line)));
        if (r.t.k == TK_BIT) return v_bitmem(t, n, -1);
        r.v = t;
        r.len = n;
        r.t = ty_char(-1, 0);
        return r;
    }
    if (picchars && callee->ret && r.t.k == TK_PIC) {
        r.len = iconst(ty_bytes(r.t));
        r.t = ty_char(ty_bytes(r.t), 0);
        return r;
    }
    if (callee->ret && ret_hidden(callee) && (r.t.k != TK_FIXDEC || r.t.cx)) {
        /* the value is in the temporary, read as a variable of the
         * declared type would be */
        return load_at(r.v, r.t, NULL);
    }
    if (!callee->ret) r.t = ty_fixbin(INT_P);
    return r;
}

/* the hidden and parameter words a procedure takes (proc_params's) */
/* a parameter's words: its address, then (*) bounds, then a length */
static int param_nwords(Sym *s) {
    int n;
    n = 1;
    if (s && s->dimstar) n = n + 2 * s->ndim;
    if (s && len_dyn(s) && !is_ctl(s)) n = n + 1;
    return n;
}

static int param_words(Ast *proc) {
    int n;
    int i;
    Ast *a;
    n = ret_hidden(proc) ? 1 : 0;
    if (proc_parent(proc)) n = n + 1;
    i = 0;
    for (a = proc->args; a; a = a->next, i++) n = n + param_nwords(param_sym(proc->blk, i));
    return n;
}

/* An ENTRY value (G 4.x): the code and the static link.  An internal
 * procedure is its own code and its parent's area; one that takes no
 * link -- external, or declared ENTRY -- is reached by a thunk this
 * compilation adds, which takes the link with the rest and drops it,
 * so that every call through a value passes the same words. */
static char *thunk_for(Sym *p) {
    int i;
    for (i = 0; i < pl_nunits; i++)
        if (pu_thunk[i] && strcmp(pu_thunk[i]->link, p->link) == 0) return pu_node[i].name;
    if (pl_nunits >= MAX_UNIT) { w_error("too many procedures"); return p->link; }
    i = pl_nunits;
    pl_nunits = pl_nunits + 1;
    pu_ast[i] = p->proc;
    pu_thunk[i] = p;
    pu_node[i].unit = i;
    pu_node[i].name = pl_strcat3("pli.thunk.", p->link, "");
    pu_node[i].is_static = 1;
    pu_node[i].next = NULL;
    pu_node[i].body = NULL;
    pu_node[i].is_varargs = 0;
    pu_node[i - 1].next = &pu_node[i];
    return pu_node[i].name;
}

static Val entry_value(Sym *p) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.t.k = TK_ENTRY;
    if (proc_parent(p->proc)) {
        r.v = hi_emit(HI_FADDR, TY_INT, -1, -1, 0, p->link);
        r.vhi = chain_to(proc_parent(p->proc));
    } else {
        r.v = hi_emit(HI_FADDR, TY_INT, -1, -1, 0, thunk_for(p));
        r.vhi = iconst(0);
    }
    return r;
}

/* a thunk's body: its words but the link, to the procedure, its result
 * back as the procedure gives it */
static void lower_thunk(Node *fn, Sym *p) {
    Ast *proc;
    int n;
    int i;
    int k;
    int prm[64];
    int out[64];
    int c;
    PTy rt;
    proc = p->proc;
    n = param_words(proc) + (proc_parent(proc) ? 0 : 1);
    if (n > 64) { w_error("too many arguments for a thunk"); n = 64; }
    fn->nparams = n;
    assign_params(n);
    for (i = 0; i < n; i++) prm[i] = hi_emit(HI_PARAM, TY_INT, -1, -1, i, NULL);
    /* the link is after the hidden result, if there is one */
    k = 0;
    for (i = 0; i < n; i++)
        if (i != (ret_hidden(proc) ? 1 : 0)) out[k++] = prm[i];
    c = call_n(p->link, k, out);
    if (proc->ret && !ret_hidden(proc)) {
        rt = attr_type(proc->ret, p->name, proc->line);
        if (ty_float(rt) && flt_long(rt)) {
#ifdef PLI_NATIVE_F64
            h_ty[c] = TY_DOUBLE;
            hi_emit(HI_RET, 0, c, -1, 0, NULL);
#else
            hi_emit(HI_RET, 0, c, hi_emit(HI_CALLHI, TY_INT, c, -1, 0, NULL), 0, NULL);
#endif
            cur_live = 0;
            return;
        }
        if (ty_float(rt)) h_ty[c] = TY_FLOAT;
        hi_emit(HI_RET, 0, c, -1, 0, NULL);
        cur_live = 0;
        return;
    }
    hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    cur_live = 0;
}

/* A call through an ENTRY variable (G 6.4.x): its value -- code and
 * link -- and its descriptors for the arguments */
/* a call through an ENTRY member of a structure, qualified or named
 * alone, its argument list on the reference's last name: the member,
 * else NULL (nothing emitted) */
static Sym *entry_member(Ast *e) {
    Sym *v;
    Sym *g;
    Ast *last;
    if (!e || e->k != E_REF) return NULL;
    g = e->z ? NULL : lookup(cur_env, e->s);
    if (g) return NULL;                    /* a name declared itself */
    for (last = e; last->z; last = last->z) ;
    if (!last->hasargs && e->z) return NULL;
    v = resolve(e);
    if (!v || v->kind != SK_VAR || v->ty.k != TK_ENTRY || !v->parent) return NULL;
    return v;
}

static Val call_entry_var(Sym *v, Ast *ref, int want) {
    Val ev;
    Val r;
    Sym fake;
    int addr;
    Ast *last;
    if (!v->edesc) { w_error("an ENTRY variable without descriptors"); return v_bad(); }
    for (last = ref; last->z; last = last->z) ;
    {
        /* the subscripts before the call's argument list: an element
         * of an array of structures, T(2).F(X) */
        int n;
        Ast *c;
        Ast *x;
        n = 0;
        for (c = ref; c != last; c = c->z) for (x = c->args; x; x = x->next) n++;
        if (v->ndim || n != path_dims(v)) { w_error("calls through an array of ENTRY values are not yet taken"); return v_bad(); }
    }
    if (v->parent) {
        /* a member: its address from the reference without the call's
         * argument list, which the last name carries */
        Ast *h;
        Ast **tl;
        Ast *c;
        PTy t;
        Sym *ts;
        h = NULL;
        tl = &h;
        for (c = ref; c; c = c->z) {
            Ast *n;
            n = malloc(sizeof(Ast));
            if (!n) { fdputs("pli: out of memory\n", 2); exit(1); }
            *n = *c;
            n->z = NULL;
            if (c == last) { n->args = NULL; n->hasargs = 0; }
            *tl = n;
            tl = &n->z;
        }
        if (!ref_addr(h, &addr, &t, &ts)) return v_bad();
    } else {
        sym_fresh(v);
        addr = sym_addr(v);
    }
    ev = load_at(addr, v->ty, v);
    ref = last;
    memset(&fake, 0, sizeof(fake));
    fake.name = v->name;
    fake.proc = v->edesc;
    fake.kind = SK_PROC;
    call_ev = &ev;
    r = call_proc(&fake, ref, want);
    call_ev = NULL;
    return r;
}

/* --- statements ----------------------------------------------------- */

static void w_stmt(Ast *s);

static void w_stmts(Ast *s) {
    for (; s; s = s->next) w_stmt(s);
}

static int label_blk(Sym *l) {
    sym_fresh(l);
    if (l->hblk < 0) l->hblk = hir_new_block();
    return l->hblk;
}

static int ret_addr;    /* a FIXED DECIMAL result's place, given by the caller */
static int cur_entry;   /* a body's: the number of the entry called, 0 its own */

/* --- ON-units' activations (G 6.5.2) --------------------------------- */

/* the serial of the innermost block here that has one (its activation
 * can establish ON-units, or be a longjmp's landing), -1 if none */
static int ser_of(Blk *b) {
    for (; b && b->proc == cur_proc; b = b->up)
        if (b->onslot >= 0) return hi_emit(HI_LOAD, TY_INT, b->onslot, -1, 0, NULL);
    return -1;
}

/* a procedure has a serial if it or a BEGIN block in it executes ON,
 * or a GO TO lands in it by longjmp */
static int need_ser(Ast *proc) {
    Blk *b;
    if (proc->blk->njmp) return 1;
    for (b = blk_all; b; b = b->allnext)
        if (b->proc == proc && b->has_on) return 1;
    return 0;
}

/* leaving the procedure: the main one raises FINISH while it is
 * active (G 6.4.10 Step 1.1, 6.4.11 Step 1.1.2), and the ON-units of
 * its activation go */
static void proc_exit(void) {
    if (cur_proc == pl_main) call1("pli_end_main", iconst(pl_rtline(wl_line)));
    if (cur_proc->blk->onslot >= 0)
        call1("pli_blk_exit", hi_emit(HI_LOAD, TY_INT, cur_proc->blk->onslot, -1, 0, NULL));
}

/* a condition name's code: a built-in one's number, a programmer-named
 * one's word's address */
static int cond_val(Ast *c) {
    Sym *cs;
    char m[200];
    if (c->op >= C_IO) return call2("pli_iocond", file_val(c->x, 0), iconst(c->op - C_IO));
    if (c->op != C_NAMED) return iconst(c->op);
    cs = c->x ? lookup(cur_env, c->x->s) : NULL;
    if (!cs || cs->kind != SK_VAR || !cs->iscond) {
        sprintf(m, "%s is not declared a CONDITION (G 4.6.2 Case 7)", c->x ? c->x->s : "?");
        w_error(m);
        return iconst(0);
    }
    return sym_addr(cs);
}

static void w_on(Ast *s) {
    Ast *c;
    int ser;
    Val ev;
    ser = ser_of(cur_env);
    if (ser < 0) { w_error("internal: an ON with no activation serial"); return; }
    memset(&ev, 0, sizeof(ev));
    if (!(s->flags & ON_SYSTEM)) {
        Sym *ps;
        if (!s->y) return;
        ps = lookup(cur_env, s->y->lbl[0]);
        if (!ps || ps->kind != SK_PROC) { w_error("internal: the ON-unit's procedure is not found"); return; }
        ev = entry_value(ps);
    } else {
        ev.v = iconst(0);
        ev.vhi = iconst(0);
    }
    for (c = s->args; c; c = c->next) {
        int a[5];
        if (c->op == C_CHECK) {
            Sym *u[256];
            int n;
            int i;
            n = chk_units(c, u, 256);
            for (i = 0; i < n; i++) {
                a[0] = chk_cond(u[i]);
                a[1] = ev.v;
                a[2] = ev.vhi;
                a[3] = ser;
                a[4] = iconst((s->flags & ON_SNAP ? 1 : 0) | (s->flags & ON_SYSTEM ? 2 : 0));
                call_n("pli_on", 5, a);
            }
            continue;
        }
        a[0] = cond_val(c);
        a[1] = ev.v;
        a[2] = ev.vhi;
        a[3] = ser;
        a[4] = iconst((s->flags & ON_SNAP ? 1 : 0) | (s->flags & ON_SYSTEM ? 2 : 0));
        call_n("pli_on", 5, a);
    }
}

/* DISPLAY(e) [REPLY(c)] (PL/I (F)'s, GC28-8201-4 Section J): e
 * converted to characters for the operator (the run time cuts it to
 * F's 72 and raises ERROR, ONCODE 1005, for none); REPLY's target, a
 * CHARACTER element, gets the operator's answer -- blank-padded, or a
 * VARYING one's length what was typed.  On SLOW-32 the operator is
 * stderr and the answer stdin's next line; on S/370, WTO and WTOR. */
/* an EVENT element's address: what EVENT(e), WAIT, COMPLETION and
 * STATUS name; -1 and an error for anything else */
static int ev_addr(Ast *r, const char *what) {
    int addr;
    PTy t;
    Sym *es;
    char m[200];
    if (r && r->k == E_REF && ref_addr(r, &addr, &t, &es) && t.k == TK_EVENT) return addr;
    sprintf(m, "%s names an EVENT variable, an element (IBM's)", what);
    w_error(m);
    return -1;
}

static void w_display(Ast *s) {
    Val x;
    int a[5];
    int addr;
    PTy t;
    Sym *ts;
    int ev;
    ev = -1;
    if (s->evt) {
        ev = ev_addr(s->evt, "DISPLAY's EVENT");
        if (ev < 0) return;
    }
    x = ex(s->x);
    wl_line = s->line;
    if (x.t.k == 0) return;
    if (x.t.k != TK_CHAR) {
        if (ty_arith(x.t) || x.t.k == TK_BIT || x.t.k == TK_PIC) x = to_char_val(x);
        else { w_error("DISPLAY's message is a value convertible to characters (GC28-8201-4)"); return; }
    }
    a[0] = x.v;
    a[1] = x.len;
    if (!s->y) {
        call3("pli_display", a[0], a[1], iconst(pl_rtline(s->line)));
        return;
    }
    if (!ref_addr(s->y, &addr, &t, &ts) || t.k != TK_CHAR) {
        w_error("REPLY's target is a CHARACTER variable, an element (GC28-8201-4)");
        return;
    }
    a[2] = t.var ? addi(addr, 2) : addr;
    a[3] = t.len >= 0 ? iconst(t.len) : ts->lenv;
    a[4] = iconst(pl_rtline(s->line));
    if (ev >= 0) call2("pli_display_event", ev, a[4]);
    {
        int n;
        n = call_n("pli_display_reply", 5, a);
        if (t.var) hi_emit(HI_STORE, TY_SHORT, addr, n, 0, NULL);
    }
    if (ev >= 0) call1("pli_display_event_end", ev);     /* the reply is in: complete */
}

static void w_revert(Ast *s) {
    Ast *c;
    int ser;
    /* no serial: nothing was established in this activation */
    ser = ser_of(cur_env);
    for (c = s->args; c; c = c->next) {
        int k;
        if (c->op == C_CHECK) {
            Sym *u[256];
            int n;
            int i;
            n = chk_units(c, u, 256);
            for (i = 0; i < n && ser >= 0; i++) call2("pli_revert", chk_cond(u[i]), ser);
            continue;
        }
        k = cond_val(c);
        if (ser >= 0) call2("pli_revert", k, ser);
    }
}

static void w_signal(Ast *s) {
    Ast *c;
    int nm;
    c = s->args;
    if (!c) return;
    if (c->op == C_CHECK) {
        /* each name CHECK is enabled for here; nothing for the rest */
        Sym *u[256];
        int n;
        int i;
        n = chk_units(c, u, 256);
        for (i = 0; i < n; i++)
            if (check_on(u[i])) chk_raise(u[i], s->line);
        return;
    }
    /* a disabled computational condition: nothing (G 6.5.1.3 Case 1.1);
     * IBM's checkout conditions alike (PL/I (F), GC28-8201-4, SIGNAL) */
    if (((c->op >= C_CONVERSION && c->op <= C_ZERODIVIDE) ||
         (c->op >= C_SUBSCRIPTRANGE && c->op <= C_STRINGSIZE)) && !cond_enabled(c->op)) return;
    nm = iconst(0);
    if (c->op == C_NAMED && c->x)
        nm = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(c->x->s, (int)strlen(c->x->s) + 1), NULL);
    call3("pli_signal", cond_val(c), iconst(pl_rtline(s->line)), nm);
}

/* the return from the current procedure */
static void emit_return(int v) {
    proc_exit();
    if (v < 0) hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    else hi_emit(HI_RET, 0, v, -1, 0, NULL);
    dead_blk();
}

static void init_auto_one(Sym *s, int idx, Ast *item, void *cx);

/* the bytes of one element of a structure its members hold, padding
 * between them left out */
static int member_bytes(Sym *st) {
    Sym *m;
    int n;
    n = 0;
    for (m = st->members; m; m = m->sib)
        n += (m->ty.k == TK_STRUCT ? member_bytes(m) : ty_bytes(m->ty)) * sym_nelem(m);
    return n;
}

/* a structure's members' INITIAL (not in arrays of structures) */
static void init_auto_members(Sym *st) {
    Sym *m;
    for (m = st->members; m; m = m->sib) {
        if (m->ty.k == TK_STRUCT) { init_auto_members(m); continue; }
        if (m->adyn) {
            /* zeroed already: a VARYING string '', an EVENT incomplete */
            Sym *t;
            char msg[200];
            if (m->ty.k == TK_AREA) {
                sprintf(msg, "%s: an AREA in a structure with extents by expressions is not yet taken", m->name);
                w_error(msg);
                continue;
            }
            if (!(m->at && (m->at->has & AT_INIT))) continue;
            for (t = m->parent; t && !t->ndim; t = t->parent) ;
            if (t) {
                sprintf(msg, "%s: INITIAL in a structure with extents by expressions is for a member "
                             "in no array of structures, here", m->name);
                w_error(msg);
                continue;
            }
            wl_line = m->line;
            init_dyn_walk(m, base_addr(m), nelem_v(m), m->at->init, 0);
            continue;
        }
        if (m->ty.k == TK_CHAR && m->ty.var && !(m->at && (m->at->has & AT_INIT))) {
            /* every element's length 0, so each reads as '' */
            int k;
            for (k = 0; k < path_nelem(m); k++)
                hi_emit(HI_STORE, TY_SHORT, addi(base_addr(m), elem_off(m, k)), iconst(0), 0, NULL);
        }
        if (m->ty.k == TK_EVENT) {
            /* an event begins incomplete: its ECB 0 */
            int k;
            for (k = 0; k < path_nelem(m); k++)
                hi_emit(HI_STORE, TY_INT, addi(base_addr(m), elem_off(m, k)), iconst(0), 0, NULL);
        }
        if (m->ty.k == TK_AREA) {
            /* an area member begins empty too */
            int k;
            for (k = 0; k < path_nelem(m); k++)
                call2("pli_area_init", addi(base_addr(m), elem_off(m, k)), iconst(m->ty.len));
        }
        if (m->at && (m->at->has & AT_INIT)) {
            /* over every element, its structures' arrays too (G 7.4.1) */
            wl_line = m->line;
            init_walk(m, m->at->init, 0, path_nelem(m), init_auto_one, NULL);
        }
    }
}

/* AUTOMATIC INITIAL, each time the block is entered */
static void init_auto_one(Sym *s, int idx, Ast *item, void *cx) {
    int addr;
    Val x;
    (void)cx;
    addr = addi(base_addr(s), elem_off(s, idx));
    x = ex(item);
    store_at(addr, s->ty, x, s);
}

/* a run of one constant, AUTOMATIC: the first element stored, then
 * copied over the rest by the run time (pli_replicate), where the elements
 * lie one after another */
static int init_auto_run(Sym *s, int idx, int k, Ast *item) {
    int size;
    int first;
    size = ty_bytes(s->ty);
    if (s->ty.k == TK_STRUCT || size <= 0 || s->dyn || s->dynlen) return 0;
    first = elem_off(s, idx);
    if (elem_off(s, idx + 1) - first != size || elem_off(s, idx + k - 1) - first != (k - 1) * size) return 0;
    init_auto_one(s, idx, item, NULL);
    call3("pli_replicate", addi(base_addr(s), first), iconst(size), iconst(k));
    return 1;
}

static int vadd(int a, int b) {
    if (h_kind[b] == HI_ICONST) return addi(a, h_val[b]);
    if (h_kind[a] == HI_ICONST) return addi(b, h_val[a]);
    return bin(HI_ADD, a, b);
}

static int valign(int v, int a) {
    if (a <= 1) return v;
    if (h_kind[v] == HI_ICONST) return iconst(align_up(h_val[v], a));
    return bin(HI_AND, addi(v, a - 1), iconst(-a));
}

/* a value not below 0 */
static int vnonneg(int v) {
    return bin(HI_AND, v, bin(HI_XOR, bin(HI_SRA, v, iconst(31)), iconst(-1)));
}

/* At block entry, elements of s -- contiguous, from base: a
 * variable, or a member in no array of structures -- from element
 * `from` (a constant), cnt of them (a value): each a VARYING string's
 * length 0, an EVENT incomplete, an AREA empty, or an INITIAL item's
 * value, evaluated for each. */
#define EACH_VAR  0
#define EACH_EVT  1
#define EACH_AREA 2
#define EACH_INIT 3
typedef struct { Sym *s; int base; int what; Ast *item; } EachCx;

static void each_body(int i, void *p) {
    EachCx *c;
    int a;
    c = p;
    a = vadd(c->base, vmul(i, elem_bytes_v(c->s)));
    if (c->what == EACH_VAR) hi_emit(HI_STORE, TY_SHORT, a, iconst(0), 0, NULL);
    else if (c->what == EACH_EVT) hi_emit(HI_STORE, TY_INT, a, iconst(0), 0, NULL);
    else if (c->what == EACH_AREA) call2("pli_area_init", a, iconst(c->s->ty.len));
    else store_at(a, c->s->ty, ex(c->item), c->s);
}

static void each_elem(Sym *s, int base, int from, int cnt, int what, Ast *item) {
    EachCx c;
    c.s = s;
    c.base = from ? vadd(base, vmul(iconst(from), elem_bytes_v(s))) : base;
    c.what = what;
    c.item = item;
    elem_loop(cnt, each_body, &c);
}

/* INITIAL where the number of elements, n, is known at run time (G
 * 7.4.1): each item to its element if there is one, (k) items k times,
 * (*) to every element left -- a run of one item as a loop */
static void init_dyn_one(Sym *s, int base, int n, int idx, Ast *item) {
    int a;
    int b1;
    int b2;
    if (h_kind[n] == HI_ICONST && idx >= h_val[n]) return;
    b1 = b2 = -1;
    if (h_kind[n] != HI_ICONST) {
        b1 = hir_new_block();
        b2 = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, iconst(idx), n), b1, b2, NULL);
        begin_blk(b1);
    }
    a = vadd(base, vmul(iconst(idx), elem_bytes_v(s)));
    store_at(a, s->ty, ex(item), s);
    if (b2 >= 0) { goto_blk(b2); begin_blk(b2); }
}

static int init_dyn_walk(Sym *s, int base, int n, Ast *items, int idx) {
    Ast *it;
    for (it = items; it && idx >= 0; it = it->next) {
        if (it->k == E_ITER) {
            int k;
            int r;
            int one;
            one = it->args && it->args->next == NULL && it->args->k != E_ITER;
            if (!it->x) {
                if (!one) {
                    w_error("(*) before a list of items, where the bounds are known at run time, is not yet taken");
                    return -1;
                }
                each_elem(s, base, idx, vnonneg(bin(HI_SUB, n, iconst(idx))), EACH_INIT, it->args);
                return -1;
            }
            if (!const_int(it->x, &k) || k < 0) {
                w_error("an iteration factor not a constant is not yet taken (P3)");
                k = 1;
            }
            if (one && k >= 16) {
                /* min(k, n - idx) elements, in a loop */
                int m;
                int d;
                m = bin(HI_SUB, n, iconst(idx));
                d = bin(HI_SUB, m, iconst(k));
                each_elem(s, base, idx, vnonneg(vadd(iconst(k), bin(HI_AND, d, bin(HI_SRA, d, iconst(31))))),
                          EACH_INIT, it->args);
                idx = idx + k;
                continue;
            }
            for (r = 0; r < k && idx >= 0; r++) {
                if (one) { init_dyn_one(s, base, n, idx, it->args); idx = idx + 1; }
                else idx = init_dyn_walk(s, base, n, it->args, idx);
            }
        } else if (it->k == E_REF && strcmp(it->s, "*") == 0) {
            idx = idx + 1;
        } else {
            init_dyn_one(s, base, n, idx, it);
            idx = idx + 1;
        }
    }
    return idx;
}

/* one AUTOMATIC variable's work as its block is entered: its extents
 * and storage, if known only now, then its INITIAL */
static void block_init1(Sym *s) {
    if (s->kind != SK_VAR || s->sc != SC_AUTO) return;
    if (s->ty.k == TK_STRUCT && s->adyn) {
        adyn_var(s);
        init_auto_members(s);
        return;
    }
    if (s->ty.k == TK_STRUCT) {
        /* padding zeroed, so a record or UNSPEC of the structure
         * is the same bytes each run */
        if (!s->dyn && member_bytes(s) < s->size)
            call3("pli_fill", base_addr(s), iconst(sym_bytes(s)), iconst(0));
        init_auto_members(s);
        return;
    }
    if (s->dyn || s->dynlen) dyn_var(s);
    if (s->ty.k == TK_EVENT) {
        /* an event begins incomplete: its ECB 0 */
        if (s->ndim) each_elem(s, sym_addr(s), 0, nelem_v(s), EACH_EVT, NULL);
        else hi_emit(HI_STORE, TY_INT, sym_addr(s), iconst(0), 0, NULL);
    }
    if (s->ty.k == TK_AREA) {
        /* an area begins empty (G 7.3) */
        if (s->ndim) each_elem(s, sym_addr(s), 0, nelem_v(s), EACH_AREA, NULL);
        else call2("pli_area_init", sym_addr(s), iconst(s->ty.len));
    }
    if (s->ty.k == TK_CHAR && !s->ty.var) {
        /* nothing: an uninitialized CHARACTER is undefined */
    }
    if (s->ty.k == TK_CHAR && s->ty.var && !(s->at->has & AT_INIT)) {
        /* a VARYING string's length: 0, so it reads as '' -- every
         * element's */
        if (s->ndim) each_elem(s, sym_addr(s), 0, nelem_v(s), EACH_VAR, NULL);
        else hi_emit(HI_STORE, TY_SHORT, sym_addr(s), iconst(0), 0, NULL);
    }
    if (s->at && (s->at->has & AT_INIT) && (s->dyn || s->dynlen)) {
        wl_line = s->line;
        init_dyn_walk(s, sym_addr(s), nelem_v(s), s->at->init, 0);
    } else if (s->at && (s->at->has & AT_INIT)) {
        wl_line = s->line;
        init_run = init_auto_run;
        init_walk(s, s->at->init, 0, sym_nelem(s), init_auto_one, NULL);
        init_run = NULL;
    }
}

/* The prologue (GC28-8201-4, "Prologues and Epilogues"): each
 * variable's extents, storage and INITIAL, a variable another's
 * depends on first -- DCL A(N), N INIT(3) evaluates N's INITIAL before
 * A's bound, and a pointer INIT(ADDR(KEY)) of a structure laid out now
 * waits for it.  Otherwise, and where they depend on each other (F's
 * manual calls that invalid), in the order declared. */
static int pro_work(Sym *s) {
    if (s->kind != SK_VAR || s->sc != SC_AUTO) return 0;
    if (s->dyn || s->dynlen || s->adyn) return 1;
    if (s->at && (s->at->has & AT_INIT)) return 1;
    return s->ty.k == TK_STRUCT && struct_has_init(s);
}

static int pro_names(Sym *s, char *nm) {
    Sym *m;
    if (s->name && strcmp(s->name, nm) == 0) return 1;
    for (m = s->members; m; m = m->sib) if (pro_names(m, nm)) return 1;
    return 0;
}

/* the variables of d (nd of them) e refers to by name, marked in dep */
static void pro_refs(Ast *e, Sym **d, int nd, char *dep) {
    for (; e; e = e->next) {
        if (e->k == E_REF) {
            Ast *c;
            int k;
            for (c = e; c; c = c->z) {
                if (c->s)
                    for (k = 0; k < nd; k++)
                        if (!dep[k] && pro_work(d[k]) && pro_names(d[k], c->s)) dep[k] = 1;
                pro_refs(c->args, d, nd, dep);
            }
            pro_refs(e->cv, d, nd, dep);
            continue;
        }
        pro_refs(e->x, d, nd, dep);
        pro_refs(e->y, d, nd, dep);
        pro_refs(e->z, d, nd, dep);
        pro_refs(e->args, d, nd, dep);
        pro_refs(e->rep, d, nd, dep);
    }
}

/* the expressions of s's prologue: its extents and INITIAL, its
 * members' too */
static void pro_exprs(Sym *s, Sym **d, int nd, char *dep) {
    Sym *m;
    int i;
    for (i = 0; i < s->ndim && (s->dyn || s->bdyn); i++) {
        pro_refs(s->lox[i], d, nd, dep);
        pro_refs(s->hix[i], d, nd, dep);
    }
    if (s->dynlen) pro_refs(s->lenx, d, nd, dep);
    if (s->at && (s->at->has & AT_INIT)) pro_refs(s->at->init, d, nd, dep);
    for (m = s->members; m; m = m->sib) pro_exprs(m, d, nd, dep);
}

static void block_init(Blk *b) {
    Sym *v[1024];
    Sym *d[1024];
    char *dep;
    char done[1024];
    int n;
    int nd;
    int i;
    int k;
    int more;
    Sym *s;
    n = 0;
    for (s = b->syms; s && n < 1024; s = s->next) v[n++] = s;
    nd = 0;
    while (n > 0) d[nd++] = v[--n];          /* the order declared */
    dep = calloc((size_t)nd * (size_t)nd + 1, 1);     /* never 0: a libc may give NULL */
    if (!dep) { fdputs("pli: out of memory\n", 2); exit(1); }
    for (i = 0; i < nd; i++) {
        done[i] = 0;
        if (pro_work(d[i])) {
            pro_exprs(d[i], d, nd, dep + (size_t)i * nd);
            dep[(size_t)i * nd + i] = 0;
        }
    }
    do {
        more = 0;
        for (i = 0; i < nd; i++) {
            if (done[i]) continue;
            for (k = 0; k < nd; k++) if (dep[(size_t)i * nd + k] && !done[k]) break;
            if (k < nd) continue;
            block_init1(d[i]);
            done[i] = 1;
            more = 1;
        }
    } while (more);
    for (i = 0; i < nd; i++) if (!done[i]) block_init1(d[i]);
    free(dep);
}

/* a TO or BY value, evaluated once (G 6.4.4.2): a decimal one copied,
 * so that the loop does not see its variable change */
static Val do_once(Ast *e, char *what) {
    Val x;
    x = ex(e);
    if (!need_arith(&x, what)) return v_bad();
    if (x.t.k == TK_FIXDEC && !x.isk) x = dec_op(DOP_MOVE, x.t, x, NULL, 0);
    return x;
}

/* the BY value's sign as 0 or 1: is it >= 0 */
static int by_upward(Val by) {
    if (by.isk) return iconst(by.kv >= 0);
    if (ty_float(by.t)) return flt_compare(T_GE, by, v_deck(0, ty_fixdec(1, 0)));
    if (by.t.k == TK_FIXBIN) return h_kind[by.v] == HI_ICONST ? iconst(h_val[by.v] >= 0) : bin(HI_SGE, by.v, iconst(0));
    {
        Val z;
        z = v_deck(0, ty_fixdec(1, 0));
        return bin(HI_SGE, call4("pli_dec_cmp", dec_addr(&by), ddesc(by.t), dec_addr(&z), ddesc(z.t)), iconst(0));
    }
}

static void branch_if(int c, int bexit);

/* TEST-SPEC (G 6.4.4.3): out if BY >= 0 and cv > TO, or BY < 0 and cv < TO */
static void do_test_to(int cvaddr, PTy cvt, Sym *cs, Val to, Val by, int bexit) {
    int c;
    int up;
    Val cv;
    cv = load_at(cvaddr, cvt, cs);
    up = by_upward(by);
    if (h_kind[up] == HI_ICONST) {
        c = ex_compare(h_val[up] ? T_GT : T_LT, cv, to).v;
        branch_if(c, bexit);
        return;
    }
    {
        /* BY's sign not known here: a branch on it to one compare or
         * the other (the sign loop-invariant, so hoisted), not both
         * compares made values and combined each time round */
        int bup;
        int bdown;
        int bgo;
        bup = hir_new_block();
        bdown = hir_new_block();
        bgo = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, up, bup, bdown, NULL);
        begin_blk(bup);
        hi_emit(HI_BRC, TY_VOID, ex_compare(T_GT, cv, to).v, bexit, bgo, NULL);
        begin_blk(bdown);
        hi_emit(HI_BRC, TY_VOID, ex_compare(T_LT, cv, to).v, bexit, bgo, NULL);
        begin_blk(bgo);
    }
}

static void branch_unless(int c, int bexit) {
    int bgo;
    bgo = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, c, bgo, bexit, NULL);
    begin_blk(bgo);
}

static void branch_if(int c, int bexit) {
    int bgo;
    bgo = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, c, bexit, bgo, NULL);
    begin_blk(bgo);
}

/* A controlled iteration (G 6.4.4.1-6.4.4.4): the control variable
 * set from the start value, TO and BY evaluated once, TO tested and
 * then WHILE before each pass, UNTIL after it, then the step -- for a
 * DO group and for a repetitive data item alike; body(s, cx) is the
 * pass.  Control leaves to bexit. */
static int do_next = -1;   /* ITERATE's block, made by w_do for spec_loop */

/* whether an ITERATE is anywhere inside: only then has a loop a block
 * of its own before UNTIL and the step, so that a loop without one is
 * laid out as it always was */
static int has_iterate(Ast *a) {
    for (; a; a = a->next) {
        if (a->k == S_ITERATE) return 1;
        if (has_iterate(a->x) || has_iterate(a->y) || has_iterate(a->z) || has_iterate(a->body) ||
            has_iterate(a->els) || has_iterate(a->args) || has_iterate(a->wh) || has_iterate(a->un))
            return 1;
    }
    return 0;
}

static void spec_loop(Ast *s, int bexit, void (*body)(Ast *, int), int cx) {
    int bnext;
    int cvaddr;
    PTy cvt;
    Sym *cs;
    Val start;
    Val to;
    Val by;
    int has_by;
    int bhead;
    wl_line = s->line;
    if (!ref_addr(s->cv, &cvaddr, &cvt, &cs)) { w_error("the control variable is no scalar variable"); return; }
    /* with REPEAT or alone, any scalar (IBM's, beyond G): a POINTER
     * walking a chain, DO P = HEAD REPEAT P->NEXT WHILE(P ^= NULL) */
    if (!ty_arith(cvt) && (pl_strict || s->y || s->z)) { w_error("the control variable of DO ... TO, BY or REPEAT is arithmetic (G 6.4.4)"); return; }
    start = ex(s->x);
    has_by = s->z || s->y;
    if (s->y) to = do_once(s->y, "TO");
    if (s->z) by = do_once(s->z, "BY");
    else if (s->y) by = v_deck(1, ty_fixdec(1, 0));   /* G 6.4.4.2 Step 2.3.1.2 */
    wl_line = s->line;
    store_at(cvaddr, cvt, start, cs);
    chk_cv(s, s->line);    /* CHECK: each value the control variable takes */
    bhead = hir_new_block();
    goto_blk(bhead);
    begin_blk(bhead);
    if (s->y) do_test_to(cvaddr, cvt, cs, to, by, bexit);
    if (s->wh) branch_unless(truth(s->wh), bexit);
    bnext = do_next;
    do_next = -1;
    body(s, cx);
    if (bnext >= 0) {
        goto_blk(bnext);
        begin_blk(bnext);
    }
    wl_line = s->line;
    if (s->un) branch_if(truth(s->un), bexit);
    if (s->rep) {
        store_at(cvaddr, cvt, ex(s->rep), cs);
        chk_cv(s, s->line);    /* CHECK: each value the control variable takes */
        goto_blk(bhead);
    } else if (has_by) {
        Val cv;
        cv = load_at(cvaddr, cvt, cs);
        store_at(cvaddr, cvt, ex_arith2(T_PLUS, cv, by), cs);
        chk_cv(s, s->line);    /* CHECK: each value the control variable takes */
        goto_blk(bhead);
    }
    /* DO I = e; without TO, BY or REPEAT: once (G 6.4.4.4 Case 3.3) */
}

/* a literal: written again where it is used rather than kept */
static int is_lit(Ast *e) {
    if (!e) return 1;
    if (e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS)) e = e->x;
    return e->k == E_NUM;
}

#define MAX_SPECS 64
#define SPEC_SLOT 16        /* bytes for a TO or BY value: FIXED DECIMAL(31) */

typedef struct { int cva; int to; int by; PTy tot; PTy byt; int bhead; int bstep; int bout; } SpecK;

/* a TO or BY value of spec k, where it is used: a literal written
 * again, any other loaded from the slot it was kept in */
static Val spec_val(Ast *e, int slot, PTy t) {
    if (!e) return v_deck(1, ty_fixdec(1, 0));      /* G 6.4.4.2 Step 2.3.1.2 */
    if (is_lit(e)) return do_once(e, "TO or BY");
    return load_at(slot, t, NULL);
}

/* DO with several specifications (beyond G, full PL/I's): each in
 * turn, as spec_loop does one, the group's body lowered once.  The
 * body's end goes to the step of the specification running, by a
 * word set as each begins.  What a specification evaluates once --
 * the control variable's address, TO, BY -- is kept in the frame, in
 * slots made before the first, since its test and step are reached
 * from the body, which its own start does not dominate. */
static void specs_loop(Ast *s, int bexit, void (*body)(Ast *, int), int cx) {
    SpecK sp[MAX_SPECS];
    Ast *spec[MAX_SPECS];
    Ast *a;
    int n;
    int k;
    int which;
    int bbody;
    int bnext;
    PTy cvt;
    Sym *cs;
    if (!s->els) { spec_loop(s, bexit, body, cx); return; }
    n = 0;
    spec[n++] = s;
    for (a = s->els; a; a = a->next) {
        if (n >= MAX_SPECS) { w_error("a DO with more than 64 specifications"); return; }
        spec[n++] = a;
    }
    which = frame_alloc(4, 4);
    for (k = 0; k < n; k++) {
        sp[k].cva = frame_alloc(4, 4);
        sp[k].to = frame_alloc(SPEC_SLOT, 8);
        sp[k].by = frame_alloc(SPEC_SLOT, 8);
        sp[k].bhead = hir_new_block();
        sp[k].bstep = hir_new_block();
        sp[k].bout = k + 1 < n ? hir_new_block() : bexit;
    }
    bbody = hir_new_block();
    bnext = do_next >= 0 ? do_next : hir_new_block();
    do_next = -1;
    cs = NULL;
    memset(&cvt, 0, sizeof(cvt));
    /* each specification's start and test; a test that fails goes on
     * to the next specification's start */
    for (k = 0; k < n; k++) {
        Ast *e;
        int cvaddr;
        Val start;
        e = spec[k];
        wl_line = e->line;
        hi_emit(HI_STORE, TY_INT, which, iconst(k), 0, NULL);
        if (!ref_addr(s->cv, &cvaddr, &cvt, &cs)) { w_error("the control variable is no scalar variable"); return; }
        if (!ty_arith(cvt) && (pl_strict || e->y || e->z)) { w_error("the control variable of DO ... TO, BY or REPEAT is arithmetic (G 6.4.4)"); return; }
        hi_emit(HI_STORE, TY_INT, sp[k].cva, cvaddr, 0, NULL);
        start = ex(e->x);
        if (e->y && !is_lit(e->y)) {
            Val to;
            to = do_once(e->y, "TO");
            if (ty_bytes(to.t) > SPEC_SLOT) { w_error("this TO value is too long to keep"); return; }
            sp[k].tot = to.t;
            store_at(sp[k].to, to.t, to, NULL);
        }
        if (e->z && !is_lit(e->z)) {
            Val by;
            by = do_once(e->z, "BY");
            if (ty_bytes(by.t) > SPEC_SLOT) { w_error("this BY value is too long to keep"); return; }
            sp[k].byt = by.t;
            store_at(sp[k].by, by.t, by, NULL);
        }
        wl_line = e->line;
        store_at(cvaddr, cvt, start, cs);
        chk_cv(s, e->line);    /* CHECK: each value the control variable takes */
        goto_blk(sp[k].bhead);
        begin_blk(sp[k].bhead);
        if (e->y) {
            Val to;
            Val by;
            to = spec_val(e->y, sp[k].to, sp[k].tot);
            by = spec_val(e->z, sp[k].by, sp[k].byt);
            do_test_to(hi_emit(HI_LOAD, TY_INT, sp[k].cva, -1, 0, NULL), cvt, cs, to, by, sp[k].bout);
        }
        if (e->wh) branch_unless(truth(e->wh), sp[k].bout);
        goto_blk(bbody);
        if (k + 1 < n) begin_blk(sp[k].bout);
    }
    /* the body, once; then the step of the specification running */
    begin_blk(bbody);
    body(s, cx);
    goto_blk(bnext);
    begin_blk(bnext);
    for (k = 0; k + 1 < n; k++) {
        int bno;
        bno = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, hi_emit(HI_SEQ, TY_INT, hi_emit(HI_LOAD, TY_INT, which, -1, 0, NULL), iconst(k), 0, NULL),
                sp[k].bstep, bno, NULL);
        begin_blk(bno);
    }
    goto_blk(sp[n - 1].bstep);
    for (k = 0; k < n; k++) {
        Ast *e;
        int cvaddr;
        e = spec[k];
        begin_blk(sp[k].bstep);
        wl_line = e->line;
        if (e->un) branch_if(truth(e->un), sp[k].bout);
        cvaddr = hi_emit(HI_LOAD, TY_INT, sp[k].cva, -1, 0, NULL);
        if (e->rep) {
            store_at(cvaddr, cvt, ex(e->rep), cs);
            chk_cv(s, e->line);    /* CHECK: each value the control variable takes */
            goto_blk(sp[k].bhead);
        } else if (e->z || e->y) {
            Val cv;
            Val by;
            by = spec_val(e->z, sp[k].by, sp[k].byt);
            cv = load_at(cvaddr, cvt, cs);
            store_at(cvaddr, cvt, ex_arith2(T_PLUS, cv, by), cs);
            chk_cv(s, e->line);    /* CHECK: each value the control variable takes */
            goto_blk(sp[k].bhead);
        } else goto_blk(sp[k].bout);       /* DO I = e: once */
    }
}

static void do_body(Ast *s, int cx) {
    (void)cx;
    w_stmts(s->body);
}

static void w_do(Ast *s) {
    int bhead;
    int bexit;
    bexit = hir_new_block();
    if (lv_n >= MAX_NEST) { w_error("DO groups nest too deep"); return; }
    lv_do[lv_n] = s;
    lv_exit[lv_n] = bexit;
    lv_next[lv_n] = s->op != DO_SIMPLE && has_iterate(s->body) ? hir_new_block() : -1;
    lv_n = lv_n + 1;
    switch (s->op) {
    case DO_SIMPLE:
        w_stmts(s->body);
        break;
    case DO_LOOP:
    case DO_WHILE:
        bhead = hir_new_block();
        goto_blk(bhead);
        begin_blk(bhead);
        if (s->wh) branch_unless(truth(s->wh), bexit);
        w_stmts(s->body);
        if (lv_next[lv_n - 1] >= 0) {
            goto_blk(lv_next[lv_n - 1]);
            begin_blk(lv_next[lv_n - 1]);
        }
        if (s->un) { wl_line = s->line; branch_if(truth(s->un), bexit); }
        goto_blk(bhead);
        break;
    case DO_SPEC:
        do_next = lv_next[lv_n - 1];
        specs_loop(s, bexit, do_body, 0);
        break;
    }
    lv_n = lv_n - 1;
    goto_blk(bexit);
    begin_blk(bexit);
}

static void w_select(Ast *s) {
    int bend;
    Val sel;
    Ast *w;
    bend = hir_new_block();
    memset(&sel, 0, sizeof(sel));
    if (s->x) sel = ex(s->x);
    for (w = s->body; w; w = w->next) {
        int bmatch;
        int bnext;
        Ast *a;
        bmatch = hir_new_block();
        bnext = hir_new_block();
        for (a = w->args; a; a = a->next) {
            int c;
            wl_line = a->line;
            if (s->x) {
                Val y;
                y = ex(a);
                c = ex_compare(T_EQ, sel, y).v;
            } else c = truth(a);
            if (w->op == 2) branch_unless(c, bnext);       /* WHEN ALL */
            else {
                int bgo;
                bgo = hir_new_block();
                hi_emit(HI_BRC, TY_VOID, c, bmatch, bgo, NULL);
                begin_blk(bgo);
            }
        }
        if (w->op == 2) goto_blk(bmatch); else goto_blk(bnext);
        begin_blk(bmatch);
        w_stmt(w->y);
        goto_blk(bend);
        begin_blk(bnext);
    }
    if (s->hasargs) w_stmt(s->els);
    else {
        /* no WHEN matched and no OTHERWISE: ERROR (G 6.4.5 Step 3.2) */
        call1("pli_select_error", iconst(pl_rtline(s->line)));
    }
    goto_blk(bend);
    begin_blk(bend);
}

/* --- files (G 8.3) ---------------------------------------------------- */

/* a NUL-terminated string constant, for the run time */
static int cstr(char *s) {
    return hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(s, (int)strlen(s) + 1), NULL);
}

/* a file constant's value: the run time's file, made on first use in
 * the constant's STATIC word; SYSPRINT and SYSIN, EXTERNAL, are the run
 * time's own, with the attributes they are declared with (DECLARE SYSIN
 * FILE RECORD INPUT: they were dropped, and SYSIN read as a stream) */
static Val file_const(Sym *s) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.t.k = TK_FILE;
    if (s->isext && (strcmp(s->name, "SYSPRINT") == 0 || strcmp(s->name, "SYSIN") == 0)) {
        r.v = hi_emit(HI_GADDR, TY_INT, -1, -1, 0, s->name[3] == 'P' ? "pli_sysprint" : "pli_sysin");
        if (s->at && s->at->fattrs) r.v = call2("pli_file_std", r.v, iconst(s->at->fattrs));
        return r;
    }
    r.v = call3("pli_file_ref", sym_addr(s), cstr(s->name), iconst(s->at ? s->at->fattrs : 0));
    return r;
}

/* FILE(f)'s file, or SYSPRINT or SYSIN for none (G 8.5); SYSPRINT and
 * SYSIN undeclared are declared by the context (G 4.5.4 Case 2.2.1.1.2) */
static int file_val(Ast *f, int in) {
    Sym *s;
    Val x;
    if (!f) return hi_emit(HI_GADDR, TY_INT, -1, -1, 0, in ? "pli_sysin" : "pli_sysprint");
    s = f->k == E_REF && !f->hasargs && !f->z ? lookup(cur_env, f->s) : NULL;
    if (!s && f->k == E_REF && !f->hasargs && !f->z && (strcmp(f->s, "SYSPRINT") == 0 || strcmp(f->s, "SYSIN") == 0))
        return hi_emit(HI_GADDR, TY_INT, -1, -1, 0, f->s[3] == 'P' ? "pli_sysprint" : "pli_sysin");
    x = ex(f);
    if (x.t.k != TK_FILE) { w_error("FILE( ) names no file"); return iconst(0); }
    return x.v;
}

static int file_addr(Ast *f) { return file_val(f, 0); }

/* OPEN, CLOSE (G 8.6) */
static void w_open(Ast *s) {
    Ast *o;
    for (o = s->args; o; o = o->next) {
        int a[7];
        wl_line = o->line;
        if (!o->x) continue;
        a[0] = file_val(o->x, 0);
        if (s->k == S_CLOSE) { call2("pli_close", a[0], iconst(pl_rtline(o->line))); continue; }
        a[1] = iconst(o->flags);
        a[2] = iconst(0);
        a[3] = iconst(0);
        if (o->y) {
            Val t;
            t = ex(o->y);
            if (t.t.k != TK_CHAR) t = to_char_val(t);
            a[2] = t.v;
            a[3] = t.len;
        }
        a[4] = iconst(-1);
        a[5] = iconst(-1);
        if (o->z) { Val x; x = ex(o->z); if (need_arith(&x, "LINESIZE")) a[4] = to_int(x); }
        if (o->rep) { Val x; x = ex(o->rep); if (need_arith(&x, "PAGESIZE")) a[5] = to_int(x); }
        a[6] = iconst(pl_rtline(o->line));
        call_n("pli_open", 7, a);
    }
}

/* GET LIST's targets (G 8.8.1.4): each item read, then assigned to its
 * target as characters (or a bit string); a null item leaves it, and
 * the end of the data ends the statement */
/* --- EDIT (G 8.8.1.5, 8.8.2.5) ----------------------------------------
 *
 * A pair's format list is flattened now: R items written out, an
 * iteration a START and an END around its items, with a counter.  At
 * each data item the code finds the next data format item from the
 * position the last one left (ESTABLISH-NEXT-FORMAT-ITEM): control
 * items done on the way, each item's expressions evaluated as it is
 * reached, the list begun again at its end.  The data item's format
 * goes to the run time in six words: kind, w, d, picture, radix,
 * SIZE enabled. */
#define FE_DATA 1
#define FE_CTRL 2
#define FE_START 3
#define FE_END 4
#define MAX_FE 256
typedef struct { int type; Ast *node; int slot; int target; } FEnt;
typedef struct {
    FEnt prog[MAX_FE];
    int n;
    int pos;        /* the frame word: the position */
    int fm;         /* the six words; a seventh, 1 for C, and six more:
                     * its imaginary part's format, at fm + 28 */
    int f;
    int isget;
    int hasc;       /* a C item in the list */
} EditCx;
static EditCx *ecx;
static int get_end;

static void fmt_flatten(EditCx *c, Ast *list, int depth) {
    char m[200];
    for (; list; list = list->next) {
        if (c->n + 2 >= MAX_FE) { w_error("this format list is too long"); return; }
        if (list->op == FK_R) {
            Sym *l;
            l = list->z ? lookup(cur_env, list->z->s) : NULL;
            if (!l || l->kind != SK_LABEL || !l->proc || l->proc->k != S_FORMAT) {
                sprintf(m, "R(%s) names no FORMAT statement (G CH152)", list->z ? list->z->s : "?");
                w_error(m);
                continue;
            }
            if (depth > 16) { w_error("FORMAT statements name each other in a ring"); return; }
            fmt_flatten(c, l->proc->args, depth + 1);
            continue;
        }
        if (list->op == FK_ITER) {
            int st;
            int slot;
            st = c->n;
            slot = frame_alloc(4, 4);
            c->prog[c->n].type = FE_START; c->prog[c->n].node = list; c->prog[c->n].slot = slot; c->n++;
            fmt_flatten(c, list->args, depth);
            c->prog[c->n].type = FE_END; c->prog[c->n].node = list; c->prog[c->n].slot = slot; c->prog[c->n].target = st;
            c->prog[st].target = c->n;
            c->n++;
            continue;
        }
        c->prog[c->n].type = list->op < FC_X ? FE_DATA : FE_CTRL;
        c->prog[c->n].node = list;
        c->n++;
    }
}

static int fmt_int(Ast *e, int dflt) {
    Val x;
    if (!e) return iconst(dflt);
    x = ex(e);
    if (!need_arith(&x, "a format item's value")) return iconst(dflt);
    return to_int(x);
}

/* a real data format item's six words at base */
static void fmt_words(int base, Ast *nd) {
    int w;
    int d;
    w = fmt_int(nd->x, -1);
    d = fmt_int(nd->y, -1);
    hi_emit(HI_STORE, TY_INT, base, iconst(nd->op), 0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(base, 4), w, 0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(base, 8), d, 0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(base, 12),
            nd->op == FK_P ? hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(nd->s, nd->len + 1), NULL) : iconst(0),
            0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(base, 16), iconst(nd->len), 0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(base, 20), iconst(cond_enabled(C_SIZE)), 0, NULL);
}

/* the next data format item into ecx->fm (ESTABLISH-NEXT-FORMAT-ITEM) */
static void edit_next(void) {
    EditCx *c;
    int bloop;
    int bdone;
    int bwrap;
    int *bent;
    int i;
    c = ecx;
    bent = malloc(sizeof(int) * (size_t)(c->n + 1));
    if (!bent) { fdputs("pli: out of memory\n", 2); exit(1); }
    bloop = hir_new_block();
    bdone = hir_new_block();
    bwrap = hir_new_block();
    for (i = 0; i < c->n; i++) bent[i] = hir_new_block();
    goto_blk(bloop);
    begin_blk(bloop);
    {
        int pos;
        pos = hi_emit(HI_LOAD, TY_INT, c->pos, -1, 0, NULL);
        for (i = 0; i < c->n; i++) {
            int bn;
            bn = hir_new_block();
            hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, pos, iconst(i)), bent[i], bn, NULL);
            begin_blk(bn);
        }
        goto_blk(bwrap);
    }
    begin_blk(bwrap);
    hi_emit(HI_STORE, TY_INT, c->pos, iconst(0), 0, NULL);
    goto_blk(bloop);
    for (i = 0; i < c->n; i++) {
        FEnt *e;
        Ast *nd;
        e = &c->prog[i];
        nd = e->node;
        begin_blk(bent[i]);
        wl_line = nd->line;
        switch (e->type) {
        case FE_DATA: {
            if (nd->op == FK_C) {
                fmt_words(c->fm, nd->args);
                fmt_words(addi(c->fm, 28), nd->args->next ? nd->args->next : nd->args);
            } else fmt_words(c->fm, nd);
            if (c->hasc) hi_emit(HI_STORE, TY_INT, addi(c->fm, 24), iconst(nd->op == FK_C), 0, NULL);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(i + 1), 0, NULL);
            goto_blk(bdone);
            break;
        }
        case FE_CTRL: {
            int w;
            int a[4];
            int r;
            w = fmt_int(nd->x, -1);
            a[0] = c->f;
            a[1] = iconst(nd->op);
            a[2] = w;
            a[3] = iconst(pl_rtline(nd->line));
            r = call_n("pli_fmt_ctl", 4, a);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(i + 1), 0, NULL);
            if (c->isget) {
                hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, r, iconst(0)), get_end, bloop, NULL);
                cur_live = 0;
            } else goto_blk(bloop);
            break;
        }
        case FE_START: {
            int k;
            int bskip;
            int bin_;
            k = fmt_int(nd->rep, 0);
            hi_emit(HI_STORE, TY_INT, e->slot, k, 0, NULL);
            bskip = hir_new_block();
            bin_ = hir_new_block();
            hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, iconst(0), k), bin_, bskip, NULL);
            begin_blk(bskip);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(e->target + 1), 0, NULL);
            goto_blk(bloop);
            begin_blk(bin_);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(i + 1), 0, NULL);
            goto_blk(bloop);
            break;
        }
        case FE_END: {
            int k;
            int bagain;
            int bout;
            k = addi(hi_emit(HI_LOAD, TY_INT, e->slot, -1, 0, NULL), -1);
            hi_emit(HI_STORE, TY_INT, e->slot, k, 0, NULL);
            bagain = hir_new_block();
            bout = hir_new_block();
            hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, iconst(0), k), bagain, bout, NULL);
            begin_blk(bagain);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(e->target + 1), 0, NULL);
            goto_blk(bloop);
            begin_blk(bout);
            hi_emit(HI_STORE, TY_INT, c->pos, iconst(i + 1), 0, NULL);
            goto_blk(bloop);
            break;
        }
        }
    }
    free(bent);
    begin_blk(bdone);
}

/* a pair's context: its list flattened, the position at its start */
static void edit_begin(EditCx *c, Ast *pair, int f, int isget, int line) {
    int i;
    int has;
    c->n = 0;
    c->f = f;
    c->isget = isget;
    fmt_flatten(c, pair->y, 0);
    has = 0;
    c->hasc = 0;
    for (i = 0; i < c->n; i++) {
        Ast *nd;
        nd = c->prog[i].node;
        if (c->prog[i].type == FE_DATA) has = 1;
        if (c->prog[i].type == FE_DATA && nd->op == FK_C) {
            Ast *r;
            if (pl_strict) pl_error_at(nd->line, "the C format item is IBM's, not Subset G's");
            c->hasc = 1;
            for (r = nd->args; r; r = r->next)
                if (!isget && r->op != FK_P && !r->x) pl_error_at(nd->line, "F and E have a width (G CH139-CH140)");
            continue;
        }
        if (c->prog[i].type == FE_CTRL && isget && (nd->op == FC_LINE || nd->op == FC_PAGE || nd->op == FC_TAB))
            pl_error_at(nd->line, "PAGE, LINE and TAB are output's format items (G 8.8.1.5.1 Step 1.1)");
        if (c->prog[i].type == FE_DATA && !isget && nd->op != FK_A && nd->op != FK_B && nd->op != FK_L && !nd->x && nd->op != FK_P)
            pl_error_at(nd->line, "F and E have a width (G CH139-CH140)");
    }
    if (!has) pl_error_at(line, "a format list needs a data format item (G 8.8.3.5)");
    c->pos = frame_alloc(4, 4);
    c->fm = frame_alloc(52, 4);
    hi_emit(HI_STORE, TY_INT, c->pos, iconst(0), 0, NULL);
}

static void edit_put1(int f, int fm, Val x);

/* a COMPLEX value's real part by a real format item; a COMPLEX
 * picture's images stay with it, both parts' (A writes them, as F
 * does) */
static Val cx_re_pic(Val x) {
    Val r;
    r = cx_re(x);
    r.pica = x.pica;
    r.picn = x.picn;
    return r;
}

/* a data item's output by its format item: a COMPLEX value's real
 * part by a real item (as F has it), both parts by C, a real value's
 * imaginary part 0 there (GC28-8201-4 Chapter 9) */
static void edit_put_value(int f, Val x) {
    int bc;
    int br;
    int bj;
    edit_next();
    if (!ecx->hasc) { edit_put1(f, ecx->fm, x.t.cx ? cx_re_pic(x) : x); return; }
    bc = hir_new_block();
    br = hir_new_block();
    bj = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_LOAD, TY_INT, addi(ecx->fm, 24), -1, 0, NULL), bc, br, NULL);
    begin_blk(bc);
    edit_put1(f, ecx->fm, x.t.cx ? cx_re(x) : x);
    if (ty_arith(x.t)) edit_put1(f, addi(ecx->fm, 28), cx_im(x));
    goto_blk(bj);
    begin_blk(br);
    edit_put1(f, ecx->fm, x.t.cx ? cx_re_pic(x) : x);
    goto_blk(bj);
    begin_blk(bj);
}

/* one value's output by the format item at fm */
static void edit_put1(int f, int fm, Val x) {
    if (ty_float(x.t)) {
        int args[8];
        int tags[8];
        int hi;
        int na;
        int lo;
        args[0] = f; args[1] = fm;
        tags[0] = tags[1] = 0;
        na = 2;
        lo = flt_wide(x, &hi);
        push_dbl(args, tags, &na, lo, hi);
        args[na] = iconst(ty_conv_flt(x.t, 0).p); tags[na] = 0; na++;
        if (x.picn > 0) {
            /* a floating-point picture's value: for A, its characters */
            args[na] = x.pica; tags[na] = 0; na++;
            args[na] = iconst(x.picn); tags[na] = 0; na++;
            call_t("pli_eout_fltpic", na, args, tags, NULL);
        } else call_t("pli_eout_flt", na, args, tags, NULL);
    } else if (x.t.k == TK_FIXDEC && x.picn > 0) {
        int a[6];
        a[0] = f; a[1] = fm; a[2] = dec_addr(&x); a[3] = ddesc(x.t);
        a[4] = x.pica; a[5] = iconst(x.picn);
        call_n("pli_eout_pic", 6, a);
    } else if (x.t.k == TK_FIXDEC || (x.t.k == TK_FIXBIN && x.t.q)) {
        x = to_dec(x);
        call4("pli_eout_dec", f, fm, dec_addr(&x), ddesc(x.t));
    } else if (ty_fixed(x.t)) {
        int a[5];
        a[0] = f; a[1] = fm; a[2] = to_int(x);
        a[3] = iconst(ty_conv_fixed(x.t, TK_FIXDEC).p);
        a[4] = iconst(x.t.p);
        call_n("pli_eout_int", 5, a);
    } else if (x.t.k == TK_CHAR) {
        int a[5];
        a[0] = f; a[1] = fm; a[2] = x.v; a[3] = x.len; a[4] = iconst(pl_rtline(wl_line));
        call_n("pli_eout_char", 5, a);
    } else if (x.t.k == TK_BIT) {
        x = bit_mem(x);
        call4("pli_eout_bits", f, fm, x.v, x.len);
    } else w_error("this EDIT item has no conversion to a stream");
}

static int get_sp, get_np; /* the item's text and length, from the run time */

typedef struct { Sym *s; int f; } GetArr;
static void get_struct(int f, Sym *s, int addr);
/* --- array expressions and cross-sections (IBM's, beyond G: App.
 * D.7.2 item 11) -----------------------------------------------------
 * A = B + 1, M(I,*) = 0, S.X = V(*): the assignment once for each
 * element of the target, row-major, each array of the expression given
 * the loop's subscripts -- appended to a name written without them, in
 * place of the asterisks of a cross-section.  An element of the target
 * assigned before another is read is read new, as IBM's do (A = A/A(1)
 * divides A(1) by itself first).  A computational built-in given an
 * array is applied to each element (GC28-8201-4: "an argument of an
 * arithmetic built-in function may be an element or array
 * expression"), MOD(A, 7) an array; SUM and PROD of one
 * accumulate its elements (ax_sum); the arguments of anything else are
 * not looked into: F(A) passes the array. */


/* s's dimensions, its major structure's first: level and dimension */
static int ax_dims(Sym *s, Sym **lv, int *dv) {
    Sym *path[64];
    int np;
    int n;
    int i;
    int d;
    np = 0;
    for (; s && np < 64; s = s->parent) path[np++] = s;
    n = 0;
    for (i = np - 1; i >= 0; i--)
        for (d = 0; d < path[i]->ndim && n < AX_MAX; d++) {
            lv[n] = path[i];
            dv[n] = d;
            n++;
        }
    return n;
}

static int ax_star(Ast *a) { return a->k == E_REF && a->s && strcmp(a->s, "*") == 0 && !a->hasargs && !a->z; }

/* a reference's free dimensions, their positions among its subscripts
 * in pos (all of them when it is written without); 0 for an element or
 * anything not a variable, -1 when its subscripts are not its
 * dimensions' number (the reference's own lowering says so) */
static int ax_free(Ast *r, Sym **sp, int *pos) {
    Sym *s;
    Ast *c;
    Ast *a;
    int d;
    int g;
    int f;
    int k;
    if (!r || r->k != E_REF || !r->s || strcmp(r->s, "*") == 0) return 0;
    resolve_quiet = 1;
    s = resolve(r);
    resolve_quiet = 0;
    if (!s || s->kind != SK_VAR || s->ty.k == TK_ENTRY || s->ty.k == TK_STRUCT) return 0;
    d = path_dims(s);
    if (d == 0) return 0;
    g = 0;
    for (c = r; c; c = c->z)
        for (a = c->args; a; a = a->next) g++;
    *sp = s;
    if (g == 0) {
        for (k = 0; k < d; k++) pos[k] = k;
        return d;
    }
    if (g != d) return -1;
    f = 0;
    k = 0;
    for (c = r; c; c = c->z)
        for (a = c->args; a; a = a->next, k++)
            if (ax_star(a)) pos[f++] = k;
    return f;
}

/* a reference to a built-in function that is applied to each element
 * of an array argument: the string, arithmetic and mathematical ones */
static int ax_bif(Ast *e) {
    static const char *bif[] = {
        "BIT", "BOOL", "CHAR", "CHARACTER", "HIGH", "INDEX", "LENGTH", "LOW", "REPEAT", "SUBSTR",
        "TRANSLATE", "UNSPEC", "VERIFY",
        "ABS", "ADD", "BINARY", "CEIL", "DECIMAL", "DIVIDE", "FIXED", "FLOAT", "FLOOR", "MAX", "MIN",
        "MOD", "MULTIPLY", "PRECISION", "ROUND", "SIGN", "TRUNC",
        "ACOS", "ASIN", "ATAN", "ATAND", "ATANH", "COS", "COSD", "COSH", "ERF", "ERFC", "EXP", "LOG",
        "LOG2", "LOG10", "SIN", "SIND", "SINH", "SQRT", "TAN", "TAND", "TANH", NULL };
    Sym *b;
    int i;
    if (!e || e->k != E_REF || !e->s || !e->hasargs || e->z || e->cv) return 0;
    for (i = 0; bif[i]; i++)
        if (strcmp(e->s, bif[i]) == 0) break;
    if (!bif[i]) return 0;
    b = lookup(cur_env, e->s);
    return !b || b->kind == SK_BUILTIN;
}

static int ax_has(Ast *e) {
    Sym *s;
    Ast *a;
    int pos[AX_MAX];
    if (!e) return 0;
    if (e->k == E_BIN) return ax_has(e->x) || ax_has(e->y);
    if (e->k == E_UN) return ax_has(e->x);
    if (ax_bif(e)) {
        for (a = e->args; a; a = a->next)
            if (ax_has(a)) return 1;
        return 0;
    }
    if (e->k == E_REF) return ax_free(e, &s, pos) > 0;
    return 0;
}

typedef struct {
    int nf;               /* the target's free dimensions */
    Sym *lv[AX_MAX];      /* each one's level and dimension */
    int dv[AX_MAX];
    int idx[AX_MAX];      /* each one's subscript, this element's */
    int bad;
} AxCx;

static Ast *ax_hv(int v, int line) {
    Ast *h;
    h = new_ast(E_HV, line);
    h->len = v;
    return h;
}

/* e with each array given the element's subscripts */
static Ast *ax_sub(Ast *e, AxCx *c) {
    Ast *n;
    Sym *s;
    int pos[AX_MAX];
    int f;
    char m[200];
    if (!e || c->bad) return e;
    if (e->k == E_BIN || e->k == E_UN) {
        n = new_ast(e->k, e->line);
        *n = *e;
        n->x = ax_sub(e->x, c);
        if (e->k == E_BIN) n->y = ax_sub(e->y, c);
        return n;
    }
    if (ax_bif(e)) {
        /* the built-in of this element's arguments */
        Ast *a;
        Ast *t;
        Ast *al;
        n = new_ast(e->k, e->line);
        *n = *e;
        n->args = NULL;
        al = NULL;
        for (a = e->args; a; a = a->next) {
            Ast *x;
            x = ax_sub(a, c);
            t = new_ast(x->k, x->line);
            *t = *x;
            t->next = NULL;
            if (al) al->next = t; else n->args = t;
            al = t;
        }
        return n;
    }
    if (e->k != E_REF) return e;
    f = ax_free(e, &s, pos);
    if (f <= 0) return e;
    if (f != c->nf) {
        sprintf(m, "%s has %d free dimension%s where the target has %d: an array expression's arrays have as many", s->name, f,
                f == 1 ? "" : "s", c->nf);
        w_error(m);
        c->bad = 1;
        return e;
    }
    {
        Sym *lv[AX_MAX];
        int dv[AX_MAX];
        int k;
        ax_dims(s, lv, dv);
        for (k = 0; k < f; k++) {
            Sym *a;
            Sym *b;
            a = lv[pos[k]];
            b = c->lv[k];
            if (!a->dyn && !b->dyn &&
                (a->lo[dv[pos[k]]] != b->lo[c->dv[k]] || a->ext[dv[pos[k]]] != b->ext[c->dv[k]])) {
                sprintf(m, "%s's bounds are not the target's: an array expression's arrays have the same bounds", s->name);
                w_error(m);
                c->bad = 1;
                return e;
            }
        }
    }
    {
        /* the reference again, its subscripts the element's */
        Ast *r;
        Ast *p;
        Ast *q;
        Ast *last;
        int g;
        int k;
        r = NULL;
        last = NULL;
        g = 0;
        for (p = e; p; p = p->z) if (p->args) g = 1;
        k = 0;
        for (p = e; p; p = p->z) {
            q = new_ast(E_REF, p->line);
            *q = *p;
            q->z = NULL;
            q->nstar = 0;
            if (g) {
                Ast *a;
                Ast *t;
                Ast *al;
                q->args = NULL;
                al = NULL;
                for (a = p->args; a; a = a->next) {
                    if (ax_star(a)) t = ax_hv(c->idx[k++], a->line);
                    else {
                        t = new_ast(a->k, a->line);
                        *t = *a;
                    }
                    t->next = NULL;
                    if (al) al->next = t; else q->args = t;
                    al = t;
                }
            }
            if (last) last->z = q; else r = q;
            last = q;
        }
        if (!g) {
            /* written without subscripts: all of them, on the last name
             * (S.X(I) is S(I).X) */
            Ast *al;
            al = NULL;
            last->hasargs = 1;
            last->args = NULL;
            for (k = 0; k < f; k++) {
                Ast *t;
                t = ax_hv(c->idx[k], e->line);
                if (al) al->next = t; else last->args = t;
                al = t;
            }
        }
        return r;
    }
}

/* the first array of e, its free dimensions' number (0 for none) */
static int ax_first(Ast *e, Sym **sp, int *pos) {
    int f;
    if (!e) return 0;
    if (e->k == E_BIN) {
        f = ax_first(e->x, sp, pos);
        return f ? f : ax_first(e->y, sp, pos);
    }
    if (e->k == E_UN) return ax_first(e->x, sp, pos);
    if (ax_bif(e)) {
        Ast *a;
        for (a = e->args; a; a = a->next)
            if ((f = ax_first(a, sp, pos)) > 0) return f;
        return 0;
    }
    if (e->k == E_REF) {
        f = ax_free(e, sp, pos);
        return f > 0 ? f : 0;
    }
    return 0;
}

static void put_items(int f, Ast *a);
static void get_items(int f, Ast *a);
static void w_stmt1(Ast *s);

/* what the loop does with each element: an assignment (its value once,
 * or the expression each time), or a data list's item put or got */
#define AX_ASSIGN 0
#define AX_PUT    1
#define AX_GET    2
#define AX_EACH   3   /* fn on each element's address */
#define AX_VAL    4   /* vfn on each element's value */

typedef struct {
    int mode;
    Ast *s;
    Val x;
    int once;
    int f;
    void (*fn)(int, Sym *, void *);
    void (*vfn)(Val, void *);
    void *cx;
    int slot[AX_MAX];
    AxCx c;
} AxAsg;

static void ax_loop(AxAsg *a, int k) {
    int lo;
    int hi;
    int bhead;
    int bbody;
    int bexit;
    int i;
    lo = dim_lo(a->c.lv[k], a->c.dv[k]);
    hi = bin(HI_ADD, lo, dim_ext(a->c.lv[k], a->c.dv[k]));
    a->slot[k] = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, a->slot[k], lo, 0, NULL);
    bhead = hir_new_block();
    bbody = hir_new_block();
    bexit = hir_new_block();
    goto_blk(bhead);
    begin_blk(bhead);
    i = hi_emit(HI_LOAD, TY_INT, a->slot[k], -1, 0, NULL);
    hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, i, hi), bbody, bexit, NULL);
    begin_blk(bbody);
    if (k + 1 < a->c.nf) ax_loop(a, k + 1);
    else {
        int j;
        Ast *t;
        for (j = 0; j < a->c.nf; j++) a->c.idx[j] = hi_emit(HI_LOAD, TY_INT, a->slot[j], -1, 0, NULL);
        t = ax_sub(a->s->x, &a->c);
        if (a->mode == AX_VAL) {
            if (!a->c.bad) a->vfn(ex(t), a->cx);
        } else if (a->mode == AX_EACH) {
            int addr;
            PTy ty;
            Sym *ts;
            if (!a->c.bad && ref_addr(t, &addr, &ty, &ts)) a->fn(addr, ts, a->cx);
        } else if (a->mode != AX_ASSIGN) {
            if (!a->c.bad) {
                t->next = NULL;
                if (a->mode == AX_PUT) put_items(a->f, t);
                else get_items(a->f, t);
            }
        } else if (a->once) {
            int addr;
            PTy ty;
            Sym *ts;
            if (!a->c.bad && ref_addr(t, &addr, &ty, &ts)) store_at(addr, ty, a->x, ts);
        } else {
            Ast one;
            Ast *y;
            y = ax_sub(a->s->y, &a->c);
            if (!a->c.bad) {
                one = *a->s;
                one.x = t;
                one.y = y;
                one.args = NULL;
                w_stmt1(&one);
            }
        }
    }
    i = hi_emit(HI_LOAD, TY_INT, a->slot[k], -1, 0, NULL);
    hi_emit(HI_STORE, TY_INT, a->slot[k], addi(i, 1), 0, NULL);
    goto_blk(bhead);
    begin_blk(bexit);
}

/* SUM and PROD of an array expression (IBM's: PL/I (F) takes them):
 * each element's value accumulated, the first assigned -- the
 * accumulator's type is known from it -- and none 0 (SUM) or 1 (PROD) */
static void ax_shape(AxAsg *a, Sym *ts, int *pos, int f);
typedef struct { int acc; int first; PTy rt; int op; int set; } AxSum;

static void ax_sum_el(Val v, void *p) {
    AxSum *c;
    int b1;
    int b2;
    int bj;
    c = p;
    if (v.t.k == 0) return;
    if (!need_arith(&v, c->op == T_PLUS ? "SUM" : "PROD")) return;
    if (!c->set) {
        PTy et;
        et = v.t;
        if (c->op == T_PLUS) c->rt = ty_fixed(et) ? ty_fixed_k(et.k, nmax(et.k), et.q) : et;
        else c->rt = (ty_fixed(et) && et.q == 0) ? ty_fixed_k(et.k, nmax(et.k), 0) : ty_conv_flt(et, ty_bin(et));
        c->rt.cx = et.cx;
        c->acc = frame_alloc(ty_bytes(c->rt), 8);
        c->set = 1;
    }
    if (v.t.k == TK_FIXDEC) dec_addr(&v);
    b1 = hir_new_block();
    b2 = hir_new_block();
    bj = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_LOAD, TY_INT, c->first, -1, 0, NULL), b1, b2, NULL);
    begin_blk(b1);
    store_at(c->acc, c->rt, v, NULL);
    hi_emit(HI_STORE, TY_INT, c->first, iconst(0), 0, NULL);
    goto_blk(bj);
    begin_blk(b2);
    store_at(c->acc, c->rt, ex_arith2(c->op, load_at(c->acc, c->rt, NULL), v), NULL);
    goto_blk(bj);
    begin_blk(bj);
}

static Val ax_sum(Ast *x, int op) {
    AxAsg a;
    AxSum c;
    Sym *s;
    int pos[AX_MAX];
    int f;
    int b1;
    int bj;
    memset(&a, 0, sizeof(a));
    memset(&c, 0, sizeof(c));
    f = ax_first(x, &s, pos);
    a.mode = AX_VAL;
    a.s = new_ast(S_ASSIGN, x->line);
    a.s->x = x;
    ax_shape(&a, s, pos, f);
    c.op = op;
    c.first = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, c.first, iconst(1), 0, NULL);
    a.vfn = ax_sum_el;
    a.cx = &c;
    ax_loop(&a, 0);
    if (!c.set || a.c.bad) return v_bad();
    b1 = hir_new_block();
    bj = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_LOAD, TY_INT, c.first, -1, 0, NULL), b1, bj, NULL);
    begin_blk(b1);
    store_at(c.acc, c.rt, v_deck(op == T_PLUS ? 0 : 1, ty_fixdec(1, 0)), NULL);
    goto_blk(bj);
    begin_blk(bj);
    return load_at(c.acc, c.rt, NULL);
}

/* the loop's dimensions: those of ts the free ones of a reference to
 * it at pos */
static void ax_shape(AxAsg *a, Sym *ts, int *pos, int f) {
    Sym *lv[AX_MAX];
    int dv[AX_MAX];
    int k;
    a->c.nf = f;
    ax_dims(ts, lv, dv);
    for (k = 0; k < f; k++) {
        a->c.lv[k] = lv[pos[k]];
        a->c.dv[k] = dv[pos[k]];
    }
}

/* a data list's item that is an array expression, a cross-section or
 * an array of structures' member: 1 when transmitted here, element by
 * element */
static int ax_item(int mode, int f, Ast *it) {
    AxAsg a;
    Sym *s;
    int pos[AX_MAX];
    int n;
    if (it->k != E_REF && it->k != E_BIN && it->k != E_UN) return 0;
    if (whole_array(it) || whole_struct(it)) return 0;
    n = ax_first(it, &s, pos);
    if (n <= 0) return 0;
    if (pl_strict) {
        w_error("array expressions and cross-sections are not Subset G (G App. D.7.2 item 11)");
        return 1;
    }
    memset(&a, 0, sizeof(a));
    a.mode = mode;
    a.f = f;
    a.s = new_ast(S_ASSIGN, it->line);
    a.s->x = it;
    ax_shape(&a, s, pos, n);
    ax_loop(&a, 0);
    return 1;
}

/* STRING of a cross-section or of an array of structures' member
 * (IBM's, beyond G): its elements concatenated, as of an array, the
 * number of them known perhaps only at run time.  1 when it is one
 * (r's type 0 after an error), else 0 */
static int string_xsec(Ast *x, Val *r) {
    AxAsg a;
    Sym *s;
    int pos[AX_MAX];
    int n;
    int k;
    int ne;
    int el;
    int cls;
    StrCx c;
    if (x->k != E_REF || whole_array(x) || whole_struct(x)) return 0;
    n = ax_free(x, &s, pos);
    if (n <= 0) return 0;
    memset(r, 0, sizeof(*r));
    if (pl_strict) {
        w_error("array expressions and cross-sections are not Subset G (G App. D.7.2 item 11)");
        return 1;
    }
    if (s->ty.k == TK_BIT) cls = 1;
    else if (s->ty.k == TK_CHAR || s->ty.k == TK_PIC) cls = 2;
    else {
        w_error("STRING's argument is all bit strings or all characters and pictures (G 9.5.4.69)");
        return 1;
    }
    if (len_dyn(s)) {
        w_error("STRING of a cross-section of strings of run-time lengths is not yet taken");
        return 1;
    }
    memset(&a, 0, sizeof(a));
    a.mode = AX_EACH;
    a.s = new_ast(S_ASSIGN, x->line);
    a.s->x = x;
    ax_shape(&a, s, pos, n);
    ne = iconst(1);
    for (k = 0; k < n; k++) ne = vmul(ne, dim_ext(a.c.lv[k], a.c.dv[k]));
    el = s->ty.k == TK_PIC ? ty_bytes(s->ty) : s->ty.len;
    c.pos = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, c.pos, iconst(0), 0, NULL);
    c.buf = cls == 1 ? bit_place(-1, vmul(ne, iconst(el))) : dyn_alloc(addi(vmul(ne, iconst(el)), 1));
    c.src = -1;
    a.fn = str_get;
    a.cx = &c;
    ax_loop(&a, 0);
    if (cls == 1) {
        *r = v_bitmem(c.buf, hi_emit(HI_LOAD, TY_INT, c.pos, -1, 0, NULL), -1);
        return 1;
    }
    r->v = c.buf;
    r->len = hi_emit(HI_LOAD, TY_INT, c.pos, -1, 0, NULL);
    r->t = ty_char(-1, 1);
    return 1;
}

/* an assignment to an array or cross-section that assign_array does
 * not take: 1 when lowered here */
static int ax_assign(Ast *s) {
    AxAsg a;
    Sym *ts;
    int pos[AX_MAX];
    int f;
    f = ax_free(s->x, &ts, pos);
    if (f <= 0) return 0;
    if (whole_array(s->x) && !ax_has(s->y)) return 0;
    if (whole_array(s->x) && whole_array(s->y)) {
        /* an array assigned one described alike: its bytes; otherwise
         * (IBM's) element by element, converted */
        Sym *ws;
        ws = whole_array(s->y);
        if (pl_strict || (ws->ndim == ts->ndim && same_type(ws->ty, ts->ty) && same_type(ts->ty, ws->ty))) return 0;
    }
    if (pl_strict) {
        w_error("array expressions and cross-sections are not Subset G (G App. D.7.2 item 11)");
        return 1;
    }
    memset(&a, 0, sizeof(a));
    a.s = s;
    ax_shape(&a, ts, pos, f);
    if (!ax_has(s->y)) {
        /* a scalar: evaluated once, as for a whole array */
        a.once = 1;
        a.x = ex(s->y);
        wl_line = s->line;
        if (a.x.t.k == TK_FIXDEC) dec_addr(&a.x);
        if (a.x.t.k == 0) return 1;
    }
    ax_loop(&a, 0);
    return 1;
}

static void get_items(int f, Ast *a);
static void get_at(int f, int addr, PTy ty, Sym *ts);

static void get_target(int f, Ast *t) {
    int addr;
    PTy ty;
    Sym *ts;
    wl_line = t->line;
    if (!ref_addr(t, &addr, &ty, &ts)) { w_error("a GET target is a scalar variable here"); return; }
    get_at(f, addr, ty, ts);
}

static void get_field(int f, int fm, int addr, PTy ty, Sym *ts);

/* an element at addr of type t: as a target -- by C, a COMPLEX one's
 * parts from two fields, a real one's from the first, the second
 * read past (GC28-8201-4 Chapter 9) */
static void get_at(int f, int addr, PTy ty, Sym *ts) {
    int bc;
    int br;
    int bj;
    if (!ecx) { get_field(f, -1, addr, ty, ts); return; }
    edit_next();
    if (!ecx->hasc) { get_field(f, ecx->fm, addr, ty, ts); return; }
    bc = hir_new_block();
    br = hir_new_block();
    bj = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_LOAD, TY_INT, addi(ecx->fm, 24), -1, 0, NULL), bc, br, NULL);
    begin_blk(bc);
    {
        /* both fields at once: CONVERSION in either is one, ONSOURCE
         * the two (pli_ein_cx) */
        int a[6];
        int k;
        int sp2;
        int np2;
        int bok;
        Val r;
        Val im;
        sp2 = frame_alloc(4, 4);
        np2 = frame_alloc(4, 4);
        a[0] = f; a[1] = ecx->fm; a[2] = get_sp; a[3] = get_np; a[4] = sp2; a[5] = np2;
        k = call_n("pli_ein_cx", 6, a);
        bok = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, k, iconst(0)), get_end, bok, NULL);
        begin_blk(bok);
        memset(&r, 0, sizeof(r));
        r.v = hi_emit(HI_LOAD, TY_INT, get_sp, -1, 0, NULL);
        r.len = hi_emit(HI_LOAD, TY_INT, get_np, -1, 0, NULL);
        r.t = ty_char(-1, 0);
        im = r;
        im.v = hi_emit(HI_LOAD, TY_INT, sp2, -1, 0, NULL);
        im.len = hi_emit(HI_LOAD, TY_INT, np2, -1, 0, NULL);
        if (ty.cx) {
            PTy u;
            u = ty_re(ty);
            store_at(addr, u, r, NULL);
            store_at(addi(addr, ty_bytes(u)), u, im, NULL);
        } else store_at(addr, ty, r, ts);
    }
    goto_blk(bj);
    begin_blk(br);
    get_field(f, ecx->fm, addr, ty, ts);
    goto_blk(bj);
    begin_blk(bj);
}

/* one field (fm, edit-directed) or item (fm < 0) into addr */
static void get_field(int f, int fm, int addr, PTy ty, Sym *ts) {
    int k;
    int bnull;
    int bnext;
    int b3;
    int bbit;
    int bchar;
    Val v;
    if (fm >= 0) k = call4("pli_ein", f, fm, get_sp, get_np);
    else k = call3("pli_get_item", f, get_sp, get_np);
    bnull = hir_new_block();
    bnext = hir_new_block();
    b3 = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_SLT, TY_INT, k, iconst(0), 0, NULL), get_end, bnull, NULL);
    begin_blk(bnull);
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_SEQ, TY_INT, k, iconst(0), 0, NULL), bnext, b3, NULL);
    begin_blk(b3);
    memset(&v, 0, sizeof(v));
    v.v = hi_emit(HI_LOAD, TY_INT, get_sp, -1, 0, NULL);
    v.len = hi_emit(HI_LOAD, TY_INT, get_np, -1, 0, NULL);
    v.t = ty_char(-1, 0);
    bbit = hir_new_block();
    bchar = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, hi_emit(HI_SEQ, TY_INT, k, iconst(2), 0, NULL), bbit, bchar, NULL);
    begin_blk(bbit);
    store_at(addr, ty, to_bits(v), ts);
    goto_blk(bnext);
    begin_blk(bchar);
    store_at(addr, ty, v, ts);
    goto_blk(bnext);
    begin_blk(bnext);
}

static void get_elem(int i, void *p) {
    GetArr *c;
    c = p;
    if (c->s->ty.k == TK_STRUCT) get_struct(c->f, c->s, elem_at(c->s, i));
    else get_at(c->f, elem_at(c->s, i), c->s->ty, c->s);
}

typedef struct { Sym *m; int base; int f; } GetStr;
static void get_str_elem(int i, void *p) {
    GetStr *c;
    int sz;
    c = p;
    sz = m_esz(c->m);
    get_struct(c->f, c->m, bin(HI_ADD, c->base, vmul(i, sz)));
}

static void get_struct(int f, Sym *s, int addr) {
    Sym *m;
    if (s->ty.k != TK_STRUCT) { get_at(f, addr, s->ty, s); return; }
    for (m = s->members; m; m = m->sib) {
        int a;
        a = m_at(m, addr);
        if (m->ndim > 0) {
            GetStr c;
            c.m = m;
            c.base = a;
            c.f = f;
            elem_loop(m->adyn ? nelem_v(m) : iconst(own_nelem(m)), get_str_elem, &c);
        } else get_struct(f, m, a);
    }
}

static void get_dolist_body(Ast *s, int f) {
    get_items(f, s->args);
}

static void get_items(int f, Ast *a) {
    for (; a; a = a->next) {
        Sym *arr;
        wl_line = a->line;
        if (a->k == E_DOLIST) {
            int bexit;
            bexit = hir_new_block();
            specs_loop(a, bexit, get_dolist_body, f);
            goto_blk(bexit);
            begin_blk(bexit);
        } else if (a->k != E_REF) {
            w_error("a GET target is a variable (G CH125)");
        } else if (ax_item(AX_GET, f, a)) {
            continue;
        } else if ((arr = whole_struct(a)) != NULL) {
            if (arr->refm) { w_error("a structure with REFER is transmitted by its members here"); continue; }
            get_struct(f, arr, base_addr(arr));
        } else if ((arr = whole_array(a)) != NULL) {
            GetArr c;
            c.s = arr;
            c.f = f;
            agg_begin(arr);
            elem_loop(nelem_v(arr), get_elem, &c);
            agg_end(arr);
        } else get_target(f, a);
    }
}

/* --- GET DATA (beyond G; GC28-8201-4 "Data-Directed Input Format") --
 *
 * The scalars the data list covers, each with its full name and the
 * dimensions of all its levels; a name read from the stream is held
 * to each in turn, its subscripts to the levels' bounds, and the
 * element it names is the next item's target.  The list names whole
 * variables, arrays and structures, never an element. */
#define MAX_GDL 512
static void qual_name(Sym *m, char *b, int max);
typedef struct { Sym *m[MAX_GDL]; int n; } GdList;

static void gd_leaves(GdList *l, Sym *m) {
    Sym *x;
    if (m->ty.k != TK_STRUCT) {
        if (l->n >= MAX_GDL) { w_error("GET DATA: more than 512 elements in the data list"); return; }
        l->m[l->n++] = m;
        return;
    }
    for (x = m->members; x; x = x->sib) gd_leaves(l, x);
}

static void get_data(int f, Ast *list) {
    GdList *l;
    ChkGd *gdc;
    Ast *a;
    int bloop;
    int bdone;
    int bname;
    int k;
    int e;
    l = malloc(sizeof(GdList));
    if (!l) { fdputs("pli: out of memory\n", 2); exit(1); }
    l->n = 0;
    for (a = list; a; a = a->next) {
        Sym *s;
        Ast *c;
        int sub;
        wl_line = a->line;
        sub = 0;
        for (c = a; c && a->k == E_REF; c = c->z) if (c->hasargs) sub = 1;
        s = a->k == E_REF && !sub && !a->cv ? resolve(a) : NULL;
        if (!s || s->kind != SK_VAR) { w_error("GET DATA's list names variables, arrays and structures, not elements (GC28-8201-4)"); continue; }
        if (major_of(s)->refm || (major_of(s)->sc == SC_BASED && !is_ctl(major_of(s)))) { w_error("GET DATA of a BASED variable is not taken (GC28-8201-4)"); continue; }
        gd_leaves(l, s);
    }
    gdc = NULL;
    if (pl_has_check) {
        /* CHECK: the names it is enabled for, each noted as it is read */
        int e2;
        for (e2 = 0; e2 < l->n; e2++) {
            if (!check_on2(l->m[e2], 1)) continue;
            if (!gdc) {
                gdc = calloc(1, sizeof(ChkGd));
                if (!gdc) { fdputs("pli: out of memory\n", 2); exit(1); }
            }
            gdc->m[gdc->n] = l->m[e2];
            gdc->idx[gdc->n] = e2;
            gdc->n++;
        }
        if (gdc) call1("free", call0("pli_chk_take"));    /* none read yet */
    }
    bloop = hir_new_block();
    bdone = hir_new_block();
    bname = hir_new_block();
    goto_blk(bloop);
    begin_blk(bloop);
    k = call1("pli_get_data_name", f);
    {
        int b1;
        int b2;
        b1 = hir_new_block();
        b2 = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, k, iconst(0)), get_end, b1, NULL);
        begin_blk(b1);
        hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, k, iconst(0)), bdone, b2, NULL);
        begin_blk(b2);
        b1 = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, k, iconst(2)), bloop, b1, NULL);
        begin_blk(b1);
    }
    for (e = 0; e < l->n; e++) {
        Sym *m;
        Sym *path[64];
        int np;
        int nd;
        int bhit;
        int bnext;
        int bad;
        int i;
        int d;
        char nm[300];
        Ast hv[64];
        Ast *hp[64];
        m = l->m[e];
        nd = path_dims(m);
        if (nd > 64) continue;
        qual_name(m, nm, sizeof(nm));
        bhit = hir_new_block();
        bnext = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, call2("pli_gd_is", cstr(nm), iconst(nd)), bhit, bnext, NULL);
        begin_blk(bhit);
        /* the subscripts, major structure's first, each in its bounds */
        np = 0;
        for (path[0] = m; path[np] && np < 63; np++) path[np + 1] = path[np]->parent;
        if (major_of(m)->dyn) base_addr(major_of(m));
        bad = iconst(0);
        i = 0;
        for (d = np - 1; d >= 0; d--) {
            int j;
            for (j = 0; j < path[d]->ndim; j++) {
                int v;
                v = call1("pli_gd_sub", iconst(i));
                memset(&hv[i], 0, sizeof(Ast));
                hv[i].k = E_HV;
                hv[i].len = v;
                hp[i] = &hv[i];
                bad = bin(HI_OR, bad, bin(HI_XOR, bin(HI_SLTU, bin(HI_SUB, v, dim_lo(path[d], j)), dim_ext(path[d], j)), iconst(1)));
                i++;
            }
        }
        {
            int bok;
            bok = hir_new_block();
            hi_emit(HI_BRC, TY_VOID, bad, bname, bok, NULL);
            begin_blk(bok);
            get_at(f, member_addr(m, hp, nd), m->ty, m);
            if (gdc) {
                int j;
                for (j = 0; j < gdc->n; j++)
                    if (gdc->idx[j] == e) call1("pli_chk_note", iconst(e));
            }
            goto_blk(bloop);
        }
        begin_blk(bnext);
    }
    goto_blk(bname);
    begin_blk(bname);
    call2("pli_gd_noname", f, iconst(1));
    goto_blk(bloop);
    begin_blk(bdone);
    if (gdc && chk_np < CHK_MAX && chk_ngd < CHK_MAX) {
        /* raised after the statement, in the order read */
        chk_gd[chk_ngd] = gdc;
        chk_pend[chk_np] = NULL;
        chk_flag[chk_np] = chk_ngd;
        chk_dosrc[chk_np] = NULL;
        chk_np++;
        chk_ngd++;
    } else free(gdc);
    free(l);
}

static void w_get(Ast *s) {
    int f;
    int save_end;
    int save_sp;
    int save_np;
    save_end = get_end;
    save_sp = get_sp;
    save_np = get_np;
    if (s->cv) {
        Val x;
        x = ex(s->cv);
        if (x.t.k != TK_CHAR) x = to_char_val(x);
        f = call3("pli_sfile_in", x.v, x.len, iconst(pl_rtline(s->line)));
    } else {
        f = file_val(s->x, 1);
        call2("pli_get_begin", f, iconst(pl_rtline(s->line)));
    }
    if (s->flags & 2) {
        int n;
        n = iconst(1);
        if (s->y) { Val x; x = ex(s->y); if (need_arith(&x, "SKIP")) n = to_int(x); }
        call2("pli_get_skip", f, n);
    }
    get_end = hir_new_block();
    get_sp = frame_alloc(4, 4);
    get_np = frame_alloc(4, 4);
    if (s->hasargs == 2) {
        Ast *pr;
        for (pr = s->args; pr; pr = pr->next) {
            EditCx *c;
            EditCx *save;
            c = malloc(sizeof(EditCx));
            if (!c) { fdputs("pli: out of memory\n", 2); exit(1); }
            edit_begin(c, pr, f, 1, s->line);
            save = ecx;
            ecx = c;
            get_items(f, pr->args);
            ecx = save;
            free(c);
        }
    } else if (s->hasargs == 3) {
        if (!s->args) w_error("GET DATA without a data list is not yet taken");
        else get_data(f, s->args);
    } else get_items(f, s->args);
    goto_blk(get_end);
    begin_blk(get_end);
    call0("pli_io_end");
    get_end = save_end;
    get_sp = save_sp;
    get_np = save_np;
}

/* one scalar PUT LIST item (G 8.8.2.4 Steps 5-9) */
static void put_value(int f, Val x) {
    if (ecx) { edit_put_value(f, x); return; }
    if (x.t.cx) { x = to_char_val(x); call3("pli_put_text", f, x.v, x.len); return; }    /* its string, as F writes it */
    if (ty_float(x.t)) put_flt(f, x);
    else if (x.t.k == TK_FIXDEC || (x.t.k == TK_FIXBIN && x.t.q)) { x = to_dec(x); call3("pli_put_dec", f, dec_addr(&x), ddesc(x.t)); }
    else if (ty_fixed(x.t)) {
        PTy d;
        d = x.t.k == TK_FIXBIN ? ty_conv_fixed(x.t, TK_FIXDEC) : x.t;
        call4("pli_put_fixed", f, x.v, iconst(d.p), iconst(d.q));
    } else if (x.t.k == TK_CHAR) call3("pli_put_char", f, x.v, x.len);
    else if (x.t.k == TK_BIT) put_bits(f, x);
    else w_error("this PUT LIST item is not yet taken");
}

typedef struct { Sym *s; int f; } PutArr;
static void put_struct(int f, Sym *s, int addr);

/* the scalar at addr, an element or a member: a pictured one's
 * characters in PUT LIST (G 8.8.2.4 Step 5) as a pictured variable's
 * are, and with its value for EDIT's A (a COMPLEX one's both images) */
static void put_at(int f, int addr, PTy ty, Sym *s) {
    Val v;
    if (ty.k == TK_PIC && !ecx) { call3("pli_put_char", f, addr, iconst(ty_bytes(ty))); return; }
    v = load_at(addr, ty, s);
    if (ty.k == TK_PIC) { v.pica = addr; v.picn = ty_bytes(ty); }
    put_value(f, v);
}

static void put_elem(int i, void *p) {
    PutArr *c;
    c = p;
    if (c->s->ty.k == TK_STRUCT) put_struct(c->f, c->s, elem_at(c->s, i));
    else put_at(c->f, elem_at(c->s, i), c->s->ty, c->s);
}



static void put_items(int f, Ast *a);

/* a structure's scalar members, in order, arrays element by element */
typedef struct { Sym *m; int base; int f; } PutStr;

static void put_str_elem(int i, void *p) {
    PutStr *c;
    int sz;
    c = p;
    sz = m_esz(c->m);
    put_struct(c->f, c->m, bin(HI_ADD, c->base, vmul(i, sz)));
}

static void put_struct(int f, Sym *s, int addr) {
    Sym *m;
    if (s->ty.k != TK_STRUCT) { put_at(f, addr, s->ty, s); return; }
    for (m = s->members; m; m = m->sib) {
        int a;
        a = m_at(m, addr);
        if (m->ndim > 0) {
            PutStr c;
            c.m = m;
            c.base = a;
            c.f = f;
            elem_loop(m->adyn ? nelem_v(m) : iconst(own_nelem(m)), put_str_elem, &c);
        } else put_struct(f, m, a);
    }
}

static void put_dolist_body(Ast *s, int f) {
    put_items(f, s->args);
}

/* the items of a data list: an array is its elements in row-major
 * order, a repetitive item its items each pass (G 8.8.1, ESTABLISH-
 * NEXT-DATA-ITEM) */
static void put_items(int f, Ast *a) {
    for (; a; a = a->next) {
        Sym *arr;
        wl_line = a->line;
        if (a->k == E_DOLIST) {
            int bexit;
            bexit = hir_new_block();
            specs_loop(a, bexit, put_dolist_body, f);
            goto_blk(bexit);
            begin_blk(bexit);
        } else if (ax_item(AX_PUT, f, a)) {
            continue;
        } else if ((arr = whole_struct(a)) != NULL) {
            if (arr->refm) { w_error("a structure with REFER is transmitted by its members here"); continue; }
            put_struct(f, arr, base_addr(arr));
        } else if ((arr = whole_array(a)) != NULL) {
            PutArr c;
            c.s = arr;
            c.f = f;
            agg_begin(arr);
            elem_loop(nelem_v(arr), put_elem, &c);
            agg_end(arr);
        } else {
            Val x;
            Sym *ps;
            ps = (!ecx && a->k == E_REF && !a->z) ? resolve(a) : NULL;
            if (ps && ps->kind == SK_VAR && ps->ty.k == TK_PIC) {
                /* PUT LIST of a pictured value: its characters (G
                 * 8.8.2.4 Step 5, CONVERT-TO-CHARACTER of a picture) */
                int addr;
                PTy t;
                Sym *ts;
                if (ref_addr(a, &addr, &t, &ts)) {
                    /* COMPLEX: both parts' images, as F writes them */
                    call3("pli_put_char", f, addr, iconst(t.cx ? ty_bytes(t) : t.len));
                    continue;
                }
            }
            if (!ecx && a->k == E_REF && !a->z && (ps = lookup(cur_env, a->s)) != NULL && ps->kind == SK_PROC &&
                ps->proc && ps->proc->ret && attr_type(ps->proc->ret, ps->name, ps->line).k == TK_PIC)
                call_pic_chars = 1;
            x = ex(a);
            call_pic_chars = 0;
            wl_line = a->line;
            put_value(f, x);
        }
    }
}

/* --- PUT DATA (beyond G; PL/I (F), GC28-8201-4 "Data-Directed Output
 * Format") ---------------------------------------------------------
 *
 * Each scalar the list names is written as NAME= and its value: the
 * name qualified in full, the subscripts of every level moved to the
 * right of it (Y.Q(1,-3)); an array is its elements in row-major
 * order, a structure its members, as PUT LIST takes them.  A
 * subscript written in the list is evaluated once, its value the
 * element's and the name's. */
#define MAX_DSUB 32
typedef struct { int f; Sym *m; int base; int sz; int ns; int subs[MAX_DSUB]; } DataCx;

static void data_walk(int f, Sym *m, int addr, int *subs, int ns, int top);

/* the name with every structure above it, A.B.C */
static void qual_name(Sym *m, char *b, int max) {
    Sym *p[64];
    int n;
    int k;
    int l;
    n = 0;
    for (; m && n < 64; m = m->parent) p[n++] = m;
    l = 0;
    b[0] = 0;
    for (k = n - 1; k >= 0 && l < max - 40; k--)
        l += snprintf(b + l, (size_t)(max - l), "%s%s", k == n - 1 ? "" : ".", p[k]->name);
}

static void data_scalar(int f, Sym *m, int addr, int *subs, int ns) {
    char nm[300];
    int sa;
    int i;
    qual_name(m, nm, sizeof(nm));
    sa = iconst(0);
    if (ns > 0) {
        sa = frame_alloc(4 * ns, 4);
        for (i = 0; i < ns; i++) hi_emit(HI_STORE, TY_INT, addi(sa, 4 * i), subs[i], 0, NULL);
    }
    {
        int a[4];
        a[0] = f; a[1] = cstr(nm); a[2] = iconst(ns); a[3] = sa;
        call_n("pli_put_data_name", 4, a);
    }
    if (m->ty.k == TK_PIC) { call3("pli_put_data_pic", f, addr, iconst(ty_bytes(m->ty))); return; }
    put_value(f, load_at(addr, m->ty, m));
}

/* element i of m (from 0): its address, and its subscripts after the
 * levels' above it -- i taken apart by m's extents, the last fastest */
static void data_elem(int i, void *p) {
    DataCx *c;
    int subs[MAX_DSUB];
    int d;
    int r;
    c = p;
    memcpy(subs, c->subs, sizeof(int) * (size_t)c->ns);
    r = i;
    for (d = c->m->ndim - 1; d >= 0; d--) {
        int ext;
        ext = dim_ext(c->m, d);
        subs[c->ns + d] = bin(HI_ADD, bin(HI_REM, r, ext), dim_lo(c->m, d));
        if (d > 0) r = bin(HI_DIV, r, ext);
    }
    data_walk(c->f, c->m, bin(HI_ADD, c->base, vmul(i, c->sz)), subs, c->ns + c->m->ndim, 0);
}

/* m at addr: an array element by element (top: the walk begins at m,
 * not at one of its elements), a structure member by member, a scalar
 * written */
static void data_walk(int f, Sym *m, int addr, int *subs, int ns, int top) {
    Sym *x;
    if (top && m->ndim > 0) {
        DataCx *c;
        if (ns + m->ndim > MAX_DSUB) { w_error("PUT DATA: too many subscripts"); return; }
        c = malloc(sizeof(DataCx));
        if (!c) { fdputs("pli: out of memory\n", 2); exit(1); }
        c->f = f;
        c->m = m;
        c->base = addr;
        c->sz = m->parent ? m_esz(m) : elem_bytes_v(m);
        c->ns = ns;
        memcpy(c->subs, subs, sizeof(int) * (size_t)ns);
        elem_loop(m->parent && !m->adyn ? iconst(own_nelem(m)) : nelem_v(m), data_elem, c);
        free(c);
        return;
    }
    if (m->ty.k != TK_STRUCT) { data_scalar(f, m, addr, subs, ns); return; }
    for (x = m->members; x; x = x->sib) data_walk(f, x, m_at(x, addr), subs, ns, 1);
}

static void put_data_items(int f, Ast *a);
static void put_data_dolist_body(Ast *s, int f) { put_data_items(f, s->args); }

static void put_data_items(int f, Ast *a) {
    for (; a; a = a->next) {
        Sym *s;
        Ast *subs[64];
        int n;
        int i;
        int sv[MAX_DSUB];
        Ast hv[MAX_DSUB];
        Ast *hp[MAX_DSUB];
        wl_line = a->line;
        if (a->k == E_DOLIST) {
            int bexit;
            bexit = hir_new_block();
            specs_loop(a, bexit, put_data_dolist_body, f);
            goto_blk(bexit);
            begin_blk(bexit);
            continue;
        }
        s = a->k == E_REF ? resolve(a) : NULL;
        if (!s || s->kind != SK_VAR) { w_error("a PUT DATA item is a variable, an array or a structure (GC28-8201-4)"); continue; }
        if (major_of(s)->refm) { w_error("a structure with REFER is not yet taken in PUT DATA"); continue; }
        n = ref_subs(a, subs, 64);
        if (n == 0) {
            /* the whole of it: through member_addr with no subscripts
             * when no level above has dimensions */
            Sym *p;
            int dims_above;
            dims_above = 0;
            for (p = s->parent; p; p = p->parent) if (p->ndim) dims_above = 1;
            if (dims_above) { w_error("PUT DATA of a member of an array of structures needs its subscripts (a cross-section)"); continue; }
            cur_loc = a->cv;
            if (s->ndim > 0 && !s->parent) data_walk(f, s, agg_begin(s), sv, 0, 1), agg_end(s);
            else data_walk(f, s, base_addr(s), sv, 0, 1);      /* a member, an array of them too */
            cur_loc = NULL;
            continue;
        }
        if (n != path_dims(s) || n > MAX_DSUB) { w_error("PUT DATA takes an element with all its subscripts, or the whole of an array"); continue; }
        for (i = 0; i < n; i++) {
            Val x;
            if (subs[i]->k == E_REF && strcmp(subs[i]->s, "*") == 0) { w_error("cross-sections are not taken in PUT DATA"); break; }
            x = ex(subs[i]);
            if (!need_arith(&x, "a subscript")) break;
            sv[i] = to_int(x);
            memset(&hv[i], 0, sizeof(Ast));
            hv[i].k = E_HV;
            hv[i].line = a->line;
            hv[i].len = sv[i];
            hp[i] = &hv[i];
        }
        if (i < n) continue;
        cur_loc = a->cv;
        {
            int addr;
            addr = member_addr(s, hp, n);
            cur_loc = NULL;
            data_walk(f, s, addr, sv, n, 0);
        }
    }
}

/* --- CHECK (PL/I (F)'s, GC28-8201-4 Section H) -----------------------
 * A CHECK prefix on a PROCEDURE or BEGIN names variables, labels and
 * entries; within its scope (the block and those it contains, a
 * NOCHECK prefix aside) the condition is raised for a variable each
 * statement that changes it -- after the statement, in the order the
 * names appear -- for a DO's control variable at each value it takes,
 * for a label before its statement, for an entry before each call by
 * its name.  A structure is checked member by member.  Each checked
 * name has a word of its own, the condition ON, SIGNAL and REVERT
 * name; the run time calls an established ON-unit (pli_check), and
 * the compiled code otherwise prints the name, and a variable's value
 * data-directed, on SYSPRINT -- an array's whole value when an
 * element of it changed, as F does. */

/* the Sym a CHECK name of block b names */
static Sym *chk_resolve(Blk *b, Ast *n) {
    Blk *save;
    Sym *s;
    save = cur_env;
    cur_env = b;
    resolve_quiet = 1;
    s = resolve(n);
    resolve_quiet = 0;
    cur_env = save;
    return s;
}

/* does name n cover u: u itself, or a structure u is a member of */
static int chk_covers(Sym *n, Sym *u) {
    for (; u && n; u = u->parent)
        if (u == n) return 1;
    return 0;
}

/* is CHECK enabled for u here: the nearest prefix that names it, or a
 * NOCHECK with no names, block by block outward.  anywhere: GET DATA's
 * rule (GC28-8201-4's Programmer's Guide, GC28-6594 Appendix) -- with
 * no prefix here that says, enabled if a CHECK prefix anywhere in the
 * program names it */
static int check_on2(Sym *u, int anywhere) {
    Blk *b;
    Ast *a;
    if (!pl_has_check || !u) return 0;
    for (b = cur_env; b; b = b->up) {
        if (b->cpoff & (1 << CHK_ALL)) return 0;
        for (a = b->nochk; a; a = a->next)
            if (chk_covers(chk_resolve(b, a), u)) return 0;
        for (a = b->chk; a; a = a->next)
            if (chk_covers(chk_resolve(b, a), u)) return 1;
    }
    if (anywhere)
        for (b = blk_all; b; b = b->allnext)
            for (a = b->chk; a; a = a->next)
                if (chk_covers(chk_resolve(b, a), u)) return 1;
    return 0;
}

static int check_on(Sym *u) { return check_on2(u, 0); }

/* a block's CHECK and NOCHECK names, once: each a name known there,
 * not a parameter, DEFINED or BASED (GC28-8201-4 Section H) */
static void chk_validate(Blk *b) {
    Ast *a;
    int pass;
    char m[200];
    for (pass = 0; pass < 2; pass++)
        for (a = pass ? b->nochk : b->chk; a; a = a->next) {
            Sym *s;
            Sym *p;
            s = chk_resolve(b, a);
            wl_line = a->line;
            if (!s) { sprintf(m, "%s, in a CHECK prefix, is not known here", a->s); w_error(m); continue; }
            if (s->kind == SK_LABEL || s->kind == SK_PROC) continue;
            if (s->kind != SK_VAR) { sprintf(m, "%s, in a CHECK prefix, is no variable, label or entry", s->name); w_error(m); continue; }
            if (major_of(s)->sc == SC_PARAM || major_of(s)->sc == SC_DEFINED || major_of(s)->sc == SC_BASED) {
                sprintf(m, "%s, in a CHECK prefix, is a parameter, DEFINED or BASED (GC28-8201-4 Section H)", s->name);
                w_error(m);
                continue;
            }
            for (p = s->parent; p; p = p->parent)
                if (p->ndim) break;
            if (p || (s->ty.k == TK_STRUCT && s->ndim)) {
                sprintf(m, "CHECK of %s, in an array of structures, is not yet taken", s->name);
                w_error(m);
            }
        }
}

/* u's word, the condition's code: a string of its own, made once
 * (chkid its pool index + 1) */
static int chk_n;
static int chk_cond(Sym *u) {
    if (!u->chkid) {
        char nm[48];
        chk_n = chk_n + 1;
        sprintf(nm, "\001CHECK %d", chk_n);
        u->chkid = f77_intern_str(nm, (int)strlen(nm) + 1) + 1;
    }
    return hi_emit(HI_SADDR, TY_INT, -1, -1, u->chkid - 1, NULL);
}

/* raise CHECK for u now: an ON-unit, else the standard action */
static void chk_raise(Sym *u, int line) {
    int r;
    int bstd;
    int bon;
    int ln;
    if (!cur_live) return;
    ln = iconst(pl_rtline(line));
    r = call3("pli_check", chk_cond(u), iconst(u->kind == SK_VAR ? 511 : 510), ln);
    bstd = hir_new_block();
    bon = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, r, bstd, bon, NULL);
    begin_blk(bstd);
    if (u->kind == SK_VAR) {
        int f;
        int sv[1];
        f = call1("pli_check_data", ln);
        if (u->ndim > 0 && !u->parent) { data_walk(f, u, agg_begin(u), sv, 0, 1); agg_end(u); }
        else data_walk(f, u, base_addr(u), sv, 0, 1);
        call1("pli_check_data_end", f);
    } else {
        char nm[300];
        if (u->kind == SK_VAR) qual_name(u, nm, sizeof(nm));
        else snprintf(nm, sizeof(nm), "%s", u->name);
        call2("pli_check_name", cstr(nm), ln);
    }
    goto_blk(bon);
    begin_blk(bon);
}

static void chk_add_if(Sym *t, int flag) {
    Sym *x;
    if (!pl_has_check || !t || t->kind != SK_VAR) return;
    if (t->ty.k == TK_STRUCT) {
        for (x = t->members; x; x = x->sib) chk_add_if(x, flag);
        return;
    }
    if (check_on2(t, 0) && chk_np < CHK_MAX) {
        chk_pend[chk_np] = t;
        chk_flag[chk_np] = flag;
        chk_dosrc[chk_np] = NULL;
        chk_np++;
    }
}

static void chk_add(Sym *t) { chk_add_if(t, -1); }

/* the variable a target names -- a pseudo-variable's, SUBSTR(C, ...)
 * C's */
static Sym *chk_sym(Ast *ref) {
    Sym *s;
    if (!ref || ref->k != E_REF) return NULL;
    if (pseudo_target(ref)) return ref->args ? chk_sym(ref->args) : NULL;
    resolve_quiet = 1;
    s = resolve(ref);
    resolve_quiet = 0;
    return s;
}

static void chk_target(Ast *ref) {
    if (pl_has_check) chk_add(chk_sym(ref));
}

/* a data list's targets, those in its repetitive specifications too */
static void chk_items(Ast *a) {
    for (; a; a = a->next) {
        if (a->k == E_DOLIST) chk_items(a->args);
        else chk_target(a);
    }
}

/* GET DATA's names read, in the order read: the run time's list of
 * their numbers taken, and each raised */
static void chk_gd_raise(ChkGd *g, int line) {
    int q;
    int is;
    int bhead;
    int bbody;
    int bout;
    int iv;
    int k;
    int j;
    if (!g || !cur_live) return;
    q = call0("pli_chk_take");
    is = frame_alloc(4, 4);
    hi_emit(HI_STORE, TY_INT, is, iconst(1), 0, NULL);
    bhead = hir_new_block();
    bbody = hir_new_block();
    bout = hir_new_block();
    goto_blk(bhead);
    begin_blk(bhead);
    iv = hi_emit(HI_LOAD, TY_INT, is, -1, 0, NULL);
    hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, hi_emit(HI_LOAD, TY_INT, q, -1, 0, NULL), iv), bout, bbody, NULL);
    begin_blk(bbody);
    k = hi_emit(HI_LOAD, TY_INT, bin(HI_ADD, q, bin(HI_SLL, iv, iconst(2))), -1, 0, NULL);
    for (j = 0; j < g->n; j++) {
        int bdo;
        int bnext;
        bdo = hir_new_block();
        bnext = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, k, iconst(g->idx[j])), bdo, bnext, NULL);
        begin_blk(bdo);
        chk_raise(g->m[j], line);
        goto_blk(bnext);
        begin_blk(bnext);
    }
    hi_emit(HI_STORE, TY_INT, is, addi(hi_emit(HI_LOAD, TY_INT, is, -1, 0, NULL), 1), 0, NULL);
    goto_blk(bhead);
    begin_blk(bout);
    call1("free", q);
}

/* the statement is over: CHECK for what it changed */
static void chk_flush(int line) {
    Sym *p[CHK_MAX];
    int fl[CHK_MAX];
    int n;
    int i;
    n = chk_np;
    if (!n) return;
    memcpy(p, chk_pend, sizeof(Sym *) * (size_t)n);
    memcpy(fl, chk_flag, sizeof(int) * (size_t)n);
    chk_np = 0;
    for (i = 0; i < n && cur_live; i++) {
        if (!p[i]) chk_gd_raise(chk_gd[fl[i]], line);
        else chk_raise(p[i], line);
    }
    if (!chk_np)
        for (i = 0; i < chk_ngd; i++) { free(chk_gd[i]); chk_gd[i] = NULL; }
    if (!chk_np) chk_ngd = 0;
}

/* a DO's control variable has a new value: CHECK now */
static void chk_now_ref(Ast *ref, int line) {
    int n0;
    if (!pl_has_check) return;
    n0 = chk_np;
    chk_target(ref);
    if (chk_np > n0) {
        Sym *p[CHK_MAX];
        int n;
        int i;
        n = chk_np - n0;
        memcpy(p, chk_pend + n0, sizeof(Sym *) * (size_t)n);
        chk_np = n0;
        for (i = 0; i < n; i++) chk_raise(p[i], line);
    }
}

/* a DO's control variable stored: CHECK at each value a DO group's
 * takes; a data list's repetitive specification's once, after the
 * statement, with its last value, as PL/I (F) does */
static void chk_cv(Ast *d, int line) {
    int i;
    int n0;
    if (!pl_has_check || !d->cv) return;
    if (d->k != E_DOLIST) { chk_now_ref(d->cv, line); return; }
    for (i = 0; i < chk_np; i++)
        if (chk_dosrc[i] == d) return;
    n0 = chk_np;
    chk_target(d->cv);
    for (i = n0; i < chk_np; i++) chk_dosrc[i] = d;
}

/* ON, SIGNAL, REVERT CHECK(name): the words of what name covers */
static int chk_units(Ast *c, Sym **u, int max) {
    Sym *s;
    int n;
    char m[200];
    s = chk_sym(c->x);
    if (!s || (s->kind != SK_VAR && s->kind != SK_LABEL && s->kind != SK_PROC)) {
        sprintf(m, "%s, in CHECK, is no variable, label or entry known here", c->x ? c->x->s : "?");
        w_error(m);
        return 0;
    }
    n = 0;
    if (s->kind == SK_VAR && s->ty.k == TK_STRUCT) {
        /* its members, depth first */
        Sym *st[64];
        int sp;
        sp = 0;
        st[sp++] = s;
        while (sp > 0) {
            Sym *x;
            Sym *rev[64];
            int k;
            s = st[--sp];
            if (s->ty.k != TK_STRUCT) { if (n < max) u[n++] = s; continue; }
            k = 0;
            for (x = s->members; x && k < 64; x = x->sib) rev[k++] = x;
            while (k > 0 && sp < 64) st[sp++] = rev[--k];
        }
        return n;
    }
    u[0] = s;
    return 1;
}

static void w_put(Ast *s) {
    int f;
    Ast *a;
    int buf;
    int addr;
    PTy t;
    Sym *ts;
    buf = -1;
    addr = -1;
    if (s->cv) {
        /* PUT STRING (G 8.8.2.3): into the target's maximum length,
         * then assigned */
        int lim;
        if (pseudo_target(s->cv) && strcmp(s->cv->s, "SUBSTR") == 0 && s->cv->args) {
            /* SUBSTR(c, i, j) (PL/I (F) takes it): at most c's maximum
             * length, the characters then assigned to the
             * pseudo-variable, its arguments evaluated then */
            Sym *b;
            b = s->cv->args->k == E_REF ? resolve(s->cv->args) : NULL;
            if (!b || b->kind != SK_VAR || b->ty.k != TK_CHAR || b->ty.len < 0) {
                w_error("PUT STRING(SUBSTR(c, ...)): c is a CHARACTER variable of a constant length, here");
                return;
            }
            ts = NULL;
            t = b->ty;
        } else if (!ref_addr(s->cv, &addr, &t, &ts) || t.k != TK_CHAR) {
            w_error("PUT STRING's target is a CHARACTER variable, or SUBSTR of one");
            return;
        }
        lim = t.len >= 0 ? iconst(t.len) : ts->lenv;
        buf = t.len >= 0 ? char_temp(t.len) : dyn_alloc(lim);
        f = call3("pli_sfile_out", buf, lim, iconst(pl_rtline(s->line)));
    } else {
        f = file_addr(s->x);
        call2("pli_put_begin", f, iconst(pl_rtline(s->line)));
    }
    if (s->flags & 1) call1("pli_put_page", f);
    if (s->z) {
        Val n;
        n = ex(s->z);
        if (need_arith(&n, "LINE")) call2("pli_put_line", f, to_int(n));
    }
    if (s->flags & 2) {
        int n;
        n = iconst(1);
        if (s->y) { Val x; x = ex(s->y); if (need_arith(&x, "SKIP")) n = to_int(x); }
        call2("pli_put_skip", f, n);
    }
    if (s->hasargs == 2) {
        Ast *pr;
        for (pr = s->args; pr; pr = pr->next) {
            EditCx *c;
            EditCx *save;
            c = malloc(sizeof(EditCx));
            if (!c) { fdputs("pli: out of memory\n", 2); exit(1); }
            edit_begin(c, pr, f, 0, s->line);
            save = ecx;
            ecx = c;
            put_items(f, pr->args);
            ecx = save;
            free(c);
        }
    } else if (s->hasargs == 3) {
        if (!s->args) w_error("PUT DATA without a data list is not yet taken");
        call1("pli_put_data", f);
        put_data_items(f, s->args);
        call1("pli_put_data_end", f);
    } else {
        if (s->hasargs) call1("pli_put_list", f);
        (void)a;
        put_items(f, s->args);
        if (s->hasargs) call1("pli_put_list_end", f);
    }
    if (s->cv) {
        Val v;
        memset(&v, 0, sizeof(v));
        v.v = buf;
        v.len = call1("pli_sfile_len", f);
        v.t = ty_char(-1, 0);
        if (addr < 0) {
            Ast as;
            Ast hv;
            memset(&as, 0, sizeof(as));
            memset(&hv, 0, sizeof(hv));
            hv.k = E_HV;
            hv.op = 1;
            hv.line = s->line;
            hv.len = v.v;
            hv.eidx = v.len;
            as.k = S_ASSIGN;
            as.line = s->line;
            as.x = s->cv;
            as.y = &hv;
            assign_substr(&as);
        } else store_at(addr, t, v, ts);
    }
    call0("pli_io_end");
}

/* RETURNS(CHARACTER(*)) or (BIT(*)): the value's own length (G 6.4.10
 * Step 1.2.2, 7.3.5), in a generation of the run time's the caller
 * frees, its address and length in the caller's pair */
static void ret_star_store(Val x, PTy rt) {
    int bytes;
    int p;
    if (rt.k == TK_CHAR) x = x.t.k == TK_CHAR ? x : to_char_val(x);
    else x = bit_mem(to_bits(x));
    bytes = rt.k == TK_BIT ? bin(HI_SRL, addi(x.len, 7), iconst(3)) : x.len;
    p = call2("pli_alloc", addi(bytes, 1), iconst(pl_rtline(wl_line)));
    call3("memmove", p, x.v, bytes);
    hi_emit(HI_STORE, TY_INT, ret_addr, p, 0, NULL);
    hi_emit(HI_STORE, TY_INT, addi(ret_addr, 4), x.len, 0, NULL);
}

/* RETURN in a procedure with ENTRY statements: the value converted to
 * the RETURNS of the entry called (IBM's), into its stub's place */
static void w_return_entries(Ast *s) {
    Val x;
    Ast *e;
    int bdone;
    if (!s->x) { emit_return(-1); return; }
    {
        /* an entry's value, if any entry returns one (as an assignment
         * to an ENTRY variable takes it) */
        int ent;
        ent = 0;
        for (e = cur_proc; e; e = e == cur_proc ? cur_proc->body : e->next)
            if ((e == cur_proc || e->k == S_ENTRY) && e->ret && attr_type(e->ret, e->lbl[0], e->line).k == TK_ENTRY) ent = 1;
        if (!(ent && entry_ref_value(s->x, &x))) x = ex(s->x);
    }
    wl_line = s->line;
    bdone = hir_new_block();
    for (e = cur_proc; e; e = e == cur_proc ? cur_proc->body : e->next) {
        PTy rt;
        int bs;
        int bn;
        if (e != cur_proc && e->k != S_ENTRY) continue;
        if (!e->ret) continue;
        rt = attr_type(e->ret, e->lbl[0], e->line);
        bs = hir_new_block();
        bn = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, cur_entry, iconst(e == cur_proc ? 0 : e->eidx)), bs, bn, NULL);
        begin_blk(bs);
        if (ret_star(rt)) ret_star_store(x, rt);
        else store_at(ret_addr, rt, x, NULL);
        goto_blk(bdone);
        begin_blk(bn);
    }
    goto_blk(bdone);
    begin_blk(bdone);
    emit_return(-1);
}

static void w_return(Ast *s) {
    if (cur_proc->eidx) { w_return_entries(s); return; }
    if (cur_proc->ret) {
        Val x;
        PTy rt;
        if (!s->x) { w_error("RETURN in a procedure with RETURNS needs a value"); emit_return(-1); return; }
        rt = attr_type(cur_proc->ret, cur_proc->lbl[0], cur_proc->line);
        if (!(rt.k == TK_ENTRY && entry_ref_value(s->x, &x))) x = ex(s->x);
        wl_line = s->line;
        if (rt.cx) {
            /* COMPLEX: through the hidden result, as FIXED DECIMAL */
            if (!need_arith(&x, "RETURN")) { emit_return(-1); return; }
            store_at(ret_addr, rt, x, NULL);
            emit_return(-1);
            return;
        }
        if (ty_float(rt)) {
            if (!need_arith(&x, "RETURN")) { emit_return(-1); return; }
            x = to_flt(x, rt);
            proc_exit();
            hi_emit(HI_RET, 0, x.v, flt_long(rt) ? x.vhi : -1, 0, NULL);
            dead_blk();
            return;
        }
        if (rt.k == TK_CHAR || rt.k == TK_BIT) {
            if (ret_star(rt)) {
                ret_star_store(x, rt);
                emit_return(-1);
                return;
            }
            if (rt.k == TK_BIT && rt.len == 1) { emit_return(bit_reg(to_bits(x))); return; }
            store_at(ret_addr, rt, x, NULL);
            emit_return(-1);
            return;
        }
        if (ret_other(rt)) {
            store_at(ret_addr, rt, x, NULL);
            emit_return(-1);
            return;
        }
        if (!ty_fixed(rt)) { w_error("RETURNS of this type is not taken"); emit_return(-1); return; }
        if (!need_arith(&x, "RETURN")) { emit_return(-1); return; }
        if (rt.k == TK_FIXDEC) {
            /* into the caller's temporary, the hidden first argument */
            store_at(ret_addr, rt, x, NULL);
            emit_return(-1);
            return;
        }
        emit_return(narrow(bin_at(x, rt.q), rt));
        return;
    }
    if (s->x) w_error("RETURN with a value in a procedure without RETURNS");
    emit_return(-1);
}

/* An array assigned whole (G App. D.7.2 items 11, 12): from an array
 * of the same description, its bytes; from a scalar, evaluated once
 * and assigned to each element. */
typedef struct { Sym *s; Val x; } ArrAsg;

static void asg_elem(int i, void *p) {
    ArrAsg *c;
    c = p;
    store_at(elem_at(c->s, i), c->s->ty, c->x, c->s);
}

typedef struct { Sym *s; Val x; } StsCx;
static void sts_elem(int i, void *p);

/* a structure assigned a scalar (IBM's, beyond G: App. D.7.2 item 12):
 * the value, evaluated once as for an array, to every element of every
 * member, the structure's at base (a HIR address) */
static int sts_members(Sym *st, int base, Val x) {
    Sym *m;
    for (m = st->members; m; m = m->sib) {
        int a;
        if (m->referk || m->hasref) { w_error("a structure with REFER is assigned by its members here"); return 0; }
        a = m_at(m, base);
        if (m->ty.k == TK_STRUCT) {
            if (m->ndim && m->adyn) {
                StsCx c;
                c.s = m;
                c.x = x;
                m->aggbase = a;
                m->aggset = 1;
                elem_loop(nelem_v(m), sts_elem, &c);
                agg_end(m);
            } else if (m->ndim) {
                int i;
                if (sym_nelem(m) > 4096) { w_error("a scalar to a structure's array of structures this large is not yet taken"); return 0; }
                for (i = 0; i < sym_nelem(m); i++)
                    if (!sts_members(m, addi(a, i * m->size), x)) return 0;
            } else if (!sts_members(m, a, x)) return 0;
        } else if (m->ndim) {
            ArrAsg c;
            c.s = m;
            c.x = x;
            m->aggbase = a;
            m->aggset = 1;
            elem_loop(nelem_v(m), asg_elem, &c);
            agg_end(m);
        } else store_at(a, m->ty, x, m);
    }
    return 1;
}

static void sts_elem(int i, void *p) {
    StsCx *c;
    c = p;
    sts_members(c->s, elem_at(c->s, i), c->x);
}

static void assign_struct_scalar(Sym *ts, int base, Ast *src) {
    Val x;
    x = ex(src);
    wl_line = src->line;
    if (x.t.k == TK_STRUCT || x.t.k == 0) { w_error("a structure is assigned a structure or a scalar"); return; }
    if (x.t.k == TK_FIXDEC) dec_addr(&x);
    if (ts->ndim) {
        StsCx c;
        c.s = ts;
        c.x = x;
        ts->aggbase = base;
        ts->aggset = 1;
        elem_loop(nelem_v(ts), sts_elem, &c);
        agg_end(ts);
    } else sts_members(ts, base, x);
}

static void assign_array(Sym *ts, Ast *tloc, Ast *src) {
    Sym *ss;
    ArrAsg c;
    int k;
    int dst;
    int sa;
    /* each base once, the target's through its own locator */
    cur_loc = tloc;
    dst = base_addr(ts);
    cur_loc = NULL;
    ss = whole_array(src);
    sa = ss ? base_addr(ss) : -1;
    cur_loc = NULL;
    if (ts->ty.k == TK_STRUCT) {
        if (!ss && !pl_strict && !whole_struct(src)) {
            assign_struct_scalar(ts, dst, src);
            return;
        }
        if (!ss || !struct_same(ss, ts)) {
            w_error("an array of structures is assigned one described alike in Subset G (G App. D.7.2 item 12)");
            return;
        }
        call3("memmove", dst, sa, iconst(sym_bytes(ts)));
        return;
    }
    if (ss) {
        if (ss->ndim != ts->ndim || !same_type(ss->ty, ts->ty)) {
            w_error("an array assigned an array: the two are described alike in Subset G (G App. D.7.2 item 12)");
            return;
        }
        for (k = 0; k < ss->ndim && !ss->dyn && !ts->dyn; k++)
            if (ss->lo[k] != ts->lo[k] || ss->ext[k] != ts->ext[k]) {
                w_error("an array assigned an array: the bounds are the same in Subset G (G App. D.7.2 item 12)");
                return;
            }
        call3("memmove", dst, sa, vmul(nelem_v(ts), elem_bytes_v(ts)));
        return;
    }
    c.s = ts;
    c.x = ex(src);
    wl_line = src->line;
    if (c.x.t.k == TK_FIXDEC) dec_addr(&c.x);
    ts->aggbase = dst;
    ts->aggset = 1;
    elem_loop(nelem_v(ts), asg_elem, &c);
    agg_end(ts);
}

static int blk_has_dyn(Blk *b) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (s->kind == SK_VAR && s->sc == SC_AUTO && (s->dyn || s->dynlen || s->adyn)) return 1;
    return 0;
}

/* ALLOCATE and FREE of BASED variables (G 7.3): the storage is the run
 * time's (pli_alloc, pli_free); ALLOCATE sets SET's pointer, or the
 * variable's own BASED one, and applies its INITIAL */
static void init_based_one(Sym *s, int idx, Ast *item, void *cx) {
    int base;
    Val x;
    base = *(int *)cx;
    x = ex(item);
    store_at(bin(HI_ADD, base, iconst(elem_off(s, idx))), s->ty, x, s);
}

/* a new generation of a BASED structure: its members' INITIAL, empty
 * areas, VARYING strings of length 0 (G 7.3) */
static void init_based_members(Sym *st, int p) {
    Sym *m;
    for (m = st->members; m; m = m->sib) {
        int b;
        int k;
        if (m->ty.k == TK_STRUCT) { init_based_members(m, p); continue; }
        if (m->referk) {
            if (m->at && (m->at->has & AT_INIT)) pl_error_at(m->line, "INITIAL on a member with REFER is not yet taken");
            continue;
        }
        b = bin(HI_ADD, p, lay_off(m, p));
        if (m->ty.k == TK_CHAR && m->ty.var && !(m->at && (m->at->has & AT_INIT)))
            for (k = 0; k < path_nelem(m); k++) hi_emit(HI_STORE, TY_SHORT, addi(b, elem_off(m, k)), iconst(0), 0, NULL);
        if (m->ty.k == TK_AREA)
            for (k = 0; k < path_nelem(m); k++) call2("pli_area_init", addi(b, elem_off(m, k)), iconst(m->ty.len));
        if (m->ty.k == TK_EVENT)
            for (k = 0; k < path_nelem(m); k++) hi_emit(HI_STORE, TY_INT, addi(b, elem_off(m, k)), iconst(0), 0, NULL);
        if (m->at && (m->at->has & AT_INIT)) {
            wl_line = m->line;
            init_walk(m, m->at->init, 0, path_nelem(m), init_based_one, &b);
        }
    }
}

static void init_based(Sym *s, int p) {
    wl_line = s->line;
    if (s->bdyn && s->ndim) { w_error("INITIAL on a BASED array with bounds by expressions is not yet taken"); return; }
    init_walk(s, s->at->init, 0, sym_nelem(s), init_based_one, &p);
}

/* a generation's bytes at p: with REFER, by what it holds */
static int gen_bytes(Sym *s, int p) {
    Sym *r;
    r = s->refm;
    if (!r || !r->referto) return iconst(sym_bytes(s));
    if (s->dynlay) return lay_size(s, p);
    refer_values(r, p);
    return bin(HI_ADD, iconst(root_off(r)),
               refer_bytes(r, r->referk == 1 ? r->lenv : bin(HI_ADD, r->extv[r->referk - 2], iconst(r->lo[r->referk - 2] - 1))));
}

/* an area variable's address, its reference read in env */
static int area_addr(Ast *r, Blk *env) {
    Blk *save;
    int addr;
    PTy t;
    Sym *s;
    save = cur_env;
    cur_env = env;
    if (!ref_addr(r, &addr, &t, &s) || t.k != TK_AREA) {
        cur_env = save;
        w_error("an area reference names an AREA variable");
        return iconst(0);
    }
    cur_env = save;
    return addr;
}

/* CONTROLLED (IBM's, beyond G; SC26-3114-01 ch. 8): ALLOCATE pushes
 * a generation, FREE pops one (none: no action), ALLOCATION counts
 * them.  The storage is the run time's (pli_ctl_alloc, a header before
 * the data); each extent is the ALLOCATE's, else the declaration's
 * evaluated now where it is declared, an asterisk the current
 * generation's -- none, ERROR.  INITIAL is the ALLOCATE's, else the
 * declaration's, read where it is declared. */
typedef struct { int data; int eb; int nv; int known; } CtlInit;

static void init_ctl_one(Sym *s, int idx, Ast *item, void *cx) {
    CtlInit *c;
    int bs;
    int bk;
    Val x;
    c = cx;
    bs = bk = -1;
    if (!c->known) {
        /* past the generation's elements, nothing */
        bs = hir_new_block();
        bk = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, iconst(idx), c->nv), bs, bk, NULL);
        begin_blk(bs);
    }
    x = ex(item);
    store_at(bin(HI_ADD, c->data, vmul(iconst(idx), c->eb)), s->ty, x, s);
    if (!c->known) { goto_blk(bk); begin_blk(bk); }
}

static int init_has_star(Ast *items) {
    Ast *it;
    for (it = items; it; it = it->next)
        if (it->k == E_ITER && (!it->x || init_has_star(it->args))) return 1;
    return 0;
}

static void area_init_body(int i, void *cx) {
    CtlInit *c;
    c = cx;
    call2("pli_area_init", bin(HI_ADD, c->data, vmul(i, c->eb)), iconst(c->known));
}

static int ctl_extent(Ast *lo, Ast *hi, int klo, int *lov) {
    Val l;
    Val h;
    int lv;
    lv = iconst(klo);
    if (lo) {
        l = ex(lo);
        if (!need_arith(&l, "a bound")) return -1;
        lv = to_int(l);
    }
    h = ex(hi);
    if (!need_arith(&h, "a bound")) return -1;
    *lov = lv;
    return addi(bin(HI_SUB, to_int(h), lv), 1);
}

static void w_alloc_ctl(Ast *it, Sym *s) {
    char m[200];
    int lov[MAX_DIM];
    int extv[MAX_DIM];
    int lenv;
    int cur;
    int anchor;
    int line;
    int d;
    int nb;
    int g;
    int data;
    int szv;
    Ast *b;
    Ast *items;
    Blk *ienv;
    Blk *save;
    line = pl_rtline(wl_line);
    if (it->y || it->rep) { w_error("SET and IN are for BASED variables, not CONTROLLED ones"); return; }
    nb = 0;
    for (b = it->args; b; b = b->next) nb++;
    if (it->hasargs && (s->ty.k == TK_STRUCT || nb != s->ndim)) {
        if (s->ty.k == TK_STRUCT) sprintf(m, "ALLOCATE %s: bounds for a structure are not yet taken", s->name);
        else sprintf(m, "ALLOCATE %s: it has %d dimension%s", s->name, s->ndim, s->ndim == 1 ? "" : "s");
        w_error(m);
        return;
    }
    if (((it->op & 1) && s->ty.k != TK_CHAR) || ((it->op & 2) && s->ty.k != TK_BIT)) {
        sprintf(m, "ALLOCATE %s: CHARACTER and BIT are for a variable declared so", s->name);
        w_error(m);
        return;
    }
    anchor = ctl_anchor(s);
    cur = -1;
    save = cur_env;
    b = it->args;
    for (d = 0; d < s->ndim; d++) {
        int bad;
        bad = 0;
        if ((b && b->op == 1) || (!b && s->ctlstar)) {
            if (cur < 0) cur = call2("pli_ctl_cur", anchor, iconst(line));
            lov[d] = hi_emit(HI_LOAD, TY_INT, addi(cur, 4 + 8 * d), -1, 0, NULL);
            extv[d] = hi_emit(HI_LOAD, TY_INT, addi(cur, 8 + 8 * d), -1, 0, NULL);
        } else if (b) {
            if ((extv[d] = ctl_extent(b->x, b->y, 1, &lov[d])) < 0) bad = 1;
        } else if (s->hix[d]) {
            cur_env = s->blk;
            if ((extv[d] = ctl_extent(s->lox[d], s->hix[d], 1, &lov[d])) < 0) bad = 1;
            cur_env = save;
        } else {
            lov[d] = iconst(s->lo[d]);
            extv[d] = iconst(s->ext[d]);
        }
        if (bad) return;
        if (h_kind[extv[d]] != HI_ICONST)
            raise_if(bin(HI_SLT, extv[d], iconst(1)), C_ERROR, 3);
        else if (h_val[extv[d]] < 1) {
            sprintf(m, "ALLOCATE %s: an upper bound below the lower", s->name);
            w_error(m);
            return;
        }
        if (b) b = b->next;
    }
    lenv = -1;
    if (ctl_str(s) && !len_dyn(s)) {
        /* the declared constant length, the type's: kept in the header
         * too, for a CONTROLLED parameter of length (*) */
        int k;
        if ((it->op & 3) && !(it->op & 4) && (!const_int(it->els, &k) || k != s->ty.len)) {
            sprintf(m, "ALLOCATE %s: a length other than its declared constant is not yet taken", s->name);
            w_error(m);
            return;
        }
        lenv = iconst(s->ty.len);
    } else if (len_dyn(s)) {
        Val l;
        if ((it->op & 4) || (!(it->op & 3) && s->ctllstar)) {
            if (cur < 0) cur = call2("pli_ctl_cur", anchor, iconst(line));
            lenv = hi_emit(HI_LOAD, TY_INT, addi(cur, 4 + 8 * s->ndim), -1, 0, NULL);
        } else if ((it->op & 3) || s->lenx) {
            if (!(it->op & 3)) cur_env = s->blk;
            l = ex((it->op & 3) ? it->els : s->lenx);
            cur_env = save;
            if (!need_arith(&l, "a length")) return;
            lenv = to_int(l);
            /* a negative length is 0 (G 4.x, as an AUTOMATIC's) */
            lenv = bin(HI_AND, lenv, hi_emit(HI_XOR, TY_INT, bin(HI_SRA, lenv, iconst(31)), iconst(-1), 0, NULL));
        } else lenv = iconst(1);
    }
    sym_fresh(s);
    for (d = 0; d < s->ndim; d++) { s->lov[d] = lov[d]; s->extv[d] = extv[d]; }
    if (lenv >= 0 && len_dyn(s)) s->lenv = lenv;
    szv = s->ty.k == TK_STRUCT ? iconst(sym_bytes(s)) : vmul(nelem_v(s), elem_bytes_v(s));
    {
        int a[4];
        a[0] = anchor; a[1] = iconst(ctl_hdr(s)); a[2] = szv; a[3] = iconst(line);
        g = call_n("pli_ctl_alloc", 4, a);
    }
    for (d = 0; d < s->ndim; d++) {
        hi_emit(HI_STORE, TY_INT, addi(g, 4 + 8 * d), lov[d], 0, NULL);
        hi_emit(HI_STORE, TY_INT, addi(g, 8 + 8 * d), extv[d], 0, NULL);
    }
    if (lenv >= 0) hi_emit(HI_STORE, TY_INT, addi(g, 4 + 8 * s->ndim), lenv, 0, NULL);
    data = addi(g, ctl_hdr(s));
    if (s->ty.k == TK_EVENT) {
        if (s->ndim == 0) hi_emit(HI_STORE, TY_INT, data, iconst(0), 0, NULL);
        else call3("memset", data, iconst(0), bin(HI_MUL, nelem_v(s), iconst(4)));
    }
    if (s->ty.k == TK_AREA) {
        CtlInit c;
        c.data = data; c.eb = iconst(ty_bytes(s->ty)); c.known = s->ty.len;
        elem_loop(nelem_v(s), area_init_body, &c);
    }
    if (s->ty.k == TK_STRUCT) {
        init_based_members(s, data);
        if (it->op & 8) w_error("INITIAL in ALLOCATE of a structure is not yet taken");
        return;
    }
    items = NULL;
    ienv = cur_env;
    if (it->op & 8) items = it->wh;
    else if (s->at && (s->at->has & AT_INIT)) { items = s->at->init; ienv = s->blk; }
    if (items) {
        CtlInit c;
        init_run_fn rsave;
        int n;
        c.data = data;
        c.eb = elem_bytes_v(s);
        c.nv = nelem_v(s);
        c.known = h_kind[c.nv] == HI_ICONST;
        n = c.known ? h_val[c.nv] : 0x3FFFFFFF;
        if (!c.known && init_has_star(items)) { w_error("INITIAL with (*) for bounds known at run time is not yet taken"); return; }
        rsave = init_run;
        init_run = NULL;
        cur_env = ienv;
        init_walk(s, items, 0, n, init_ctl_one, &c);
        cur_env = save;
        init_run = rsave;
    }
}

/* LOCATE's file and key while w_alloc lowers it, and the block its
 * statement ends in, there when LOCATE ended in an error */
static int loc_f = -1;
static Val loc_k;
static int loc_haskey;
static int loc_end;

/* a based generation's storage: szv bytes, pad before them; in an
 * area, the heap, or LOCATE's record */
static int gen_storage(int ar, int szv, int pad) {
    int p;
    if (loc_f >= 0) {
        int a[7];
        int bok;
        a[0] = loc_f; a[1] = szv; a[2] = iconst(pad); a[3] = loc_k.v; a[4] = loc_k.len;
        a[5] = iconst(loc_haskey); a[6] = iconst(pl_rtline(wl_line));
        p = call_n("pli_locate", 7, a);
        bok = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, p, iconst(0)), loc_end, bok, NULL);
        begin_blk(bok);
        return p;
    }
    if (ar >= 0) p = call3("pli_area_alloc", ar, addi(szv, pad), iconst(pl_rtline(wl_line)));
    else p = call2("pli_alloc", addi(szv, pad), iconst(pl_rtline(wl_line)));
    return addi(p, pad);
}

static void w_alloc(Ast *st);
static Val rec_key(Ast *e);

/* LOCATE v FILE(f) [SET(p)] [KEYFROM(e)] (GC28-8201-4): ALLOCATE's
 * work, its storage the file's next record */
static void w_locate(Ast *st) {
    Sym *s;
    char m[200];
    wl_line = st->line;
    s = resolve(st->args);
    if (s && (s->sc != SC_BASED || s->parent || is_ctl(s))) {
        sprintf(m, "LOCATE's variable, %s, is a level-1 BASED variable (GC28-8201-4)", s->name);
        w_error(m);
        return;
    }
    loc_f = file_val(st->x, 0);
    call3("pli_rec_begin", loc_f, iconst(1), iconst(pl_rtline(st->line)));
    memset(&loc_k, 0, sizeof(loc_k));
    loc_k.v = iconst(0);
    loc_k.len = iconst(0);
    loc_haskey = st->rep != NULL;
    if (loc_haskey) loc_k = rec_key(st->rep);
    loc_end = hir_new_block();
    w_alloc(st);
    loc_f = -1;
    goto_blk(loc_end);
    begin_blk(loc_end);
}

static void w_alloc(Ast *st) {
    Ast *it;
    for (it = st->args; it; it = it->next) {
        Sym *s;
        char m[200];
        wl_line = it->line;
        s = resolve(it);
        if (!s) {
            sprintf(m, "%s is not declared (G App. D.5.2)", it->s);
            w_error(m);
            continue;
        }
        if (is_ctl(s)) {
            if (st->k != S_FREE) w_alloc_ctl(it, s);
            else if (it->cv || it->rep) w_error("a locator and IN are for BASED variables, not CONTROLLED ones");
            else call2("pli_ctl_free", ctl_anchor(s), iconst(pl_rtline(wl_line)));
            continue;
        }
        if (s->sc != SC_BASED || s->parent) {
            sprintf(m, "%s is neither BASED nor CONTROLLED", s->name);
            w_error(m);
            continue;
        }
        if (it->hasargs == 2 || (it->op & 15)) {
            sprintf(m, "ALLOCATE %s: bounds, lengths and INITIAL are for CONTROLLED variables", s->name);
            w_error(m);
            continue;
        }
        if (st->k != S_FREE) {
            int p;
            Ast *tgt;
            int addr;
            PTy t;
            Sym *ts;
            if (s->dyn && !s->bdyn) { w_error("a BASED variable's extents are constants here"); continue; }
            /* the target first: SET's, or the variable's own BASED one */
            tgt = it->y ? it->y : (s->at ? s->at->based : NULL);
            if (!tgt || tgt->k != E_REF) {
                sprintf(m, "ALLOCATE %s: SET(p) is needed, its BASED names no pointer variable", s->name);
                w_error(m);
                continue;
            }
            {
                Blk *save;
                int ar;
                int sz;
                int szv;
                int refn;
                save = cur_env;
                if (!it->y) cur_env = s->blk;
                if (!ref_addr(tgt, &addr, &t, &ts) || (t.k != TK_PTR && t.k != TK_OFFSET)) {
                    cur_env = save;
                    w_error("SET names a POINTER or OFFSET variable");
                    continue;
                }
                cur_env = save;
                /* the area: IN's, or the one the OFFSET is declared in;
                 * none, the run time's heap */
                ar = it->rep ? area_addr(it->rep, cur_env) : -1;
                if (ar < 0 && t.k == TK_OFFSET && ts && ts->at && ts->at->offarea)
                    ar = area_addr(ts->at->offarea, ts->blk);
                if (t.k == TK_OFFSET && ar < 0) { w_error("an OFFSET is set by ALLOCATE in an area"); continue; }
                sz = sym_bytes(s) > 0 ? sym_bytes(s) : 1;
                szv = iconst(sz);
                if (s->bdyn) {
                    /* the extents now, where it is declared */
                    sym_fresh(s);
                    based_extents(s);
                    szv = vmul(nelem_v(s), elem_bytes_v(s));
                }
                refn = -1;
                if (s->dynlay) {
                    /* REFER beyond G: each extent from its expression,
                     * where the structure is declared; the generation's
                     * bytes and its REFER members' places by them */
                    Blk *sv2;
                    Sym *r;
                    int bad;
                    bad = 0;
                    sv2 = cur_env;
                    cur_env = s->blk;
                    for (r = s->refm; r; r = r->nextref) {
                        Val nx;
                        nx = ex(r->referx);
                        if (!need_arith(&nx, "a REFER extent")) { bad = 1; break; }
                        r->allocv = to_int(nx);
                        r->allocset = 1;
                    }
                    cur_env = sv2;
                    if (bad) { for (r = s->refm; r; r = r->nextref) r->allocset = 0; continue; }
                    szv = lay_size(s, -1);
                    p = gen_storage(ar, szv, 0);
                    for (r = s->refm; r; r = r->nextref)
                        store_at(bin(HI_ADD, p, lay_off(r->referto, p)), r->referto->ty,
                                 v_arith(r->allocv, ty_fixbin(N_FIXBIN)), r->referto);
                    if (t.k == TK_OFFSET) hi_emit(HI_STORE, TY_INT, addr, bin(HI_SUB, p, addi(ar, 8)), 0, NULL);
                    else hi_emit(HI_STORE, TY_INT, addr, p, 0, NULL);
                    init_based_members(s, p);
                    for (r = s->refm; r; r = r->nextref) r->allocset = 0;
                    continue;
                }
                if (s->refm && s->refm->referto) {
                    /* REFER (G 7.3.5 Step 5, 7.3.8): the extent from its
                     * expression, read where the structure is declared */
                    Blk *sv2;
                    Val nx;
                    sv2 = cur_env;
                    cur_env = s->blk;
                    nx = ex(s->refm->referx);
                    cur_env = sv2;
                    if (!need_arith(&nx, "a REFER extent")) continue;
                    refn = to_int(nx);
                    szv = bin(HI_ADD, iconst(root_off(s->refm)), refer_bytes(s->refm, refn));
                }
                p = gen_storage(ar, szv, str_pad(s));
                if (refn >= 0)
                    store_at(addi(p, root_off(s->refm->referto)), s->refm->referto->ty,
                             v_arith(refn, ty_fixbin(N_FIXBIN)), s->refm->referto);
                if (t.k == TK_OFFSET) hi_emit(HI_STORE, TY_INT, addr, bin(HI_SUB, p, addi(ar, 8)), 0, NULL);
                else hi_emit(HI_STORE, TY_INT, addr, p, 0, NULL);
            }
            if (s->ty.k == TK_EVENT) {
                /* a new event generation is incomplete */
                int k;
                for (k = 0; k < sym_nelem(s); k++)
                    hi_emit(HI_STORE, TY_INT, addi(p, k * 4), iconst(0), 0, NULL);
            }
            if (s->ty.k == TK_AREA) {
                /* a new area generation is empty */
                int k;
                for (k = 0; k < sym_nelem(s); k++)
                    call2("pli_area_init", addi(p, k * ty_bytes(s->ty)), iconst(s->ty.len));
            }
            if (s->ty.k == TK_STRUCT) init_based_members(s, p);
            if (s->ty.k != TK_STRUCT && s->at && (s->at->has & AT_INIT)) {
                init_based(s, p);    /* INITIAL, at the new generation */
            }
        } else {
            Ast *loc;
            Val pv;
            Blk *save;
            loc = it->cv ? it->cv : (s->at ? s->at->based : NULL);
            if (!loc) { sprintf(m, "FREE %s: it needs a locator, P -> %s", s->name, s->name); w_error(m); continue; }
            save = cur_env;
            if (!it->cv) cur_env = s->blk;
            pv = ex(loc);
            cur_env = save;
            if (pv.t.k == TK_OFFSET) {
                if (pv.vhi < 0) { w_error("this OFFSET has no area"); continue; }
                pv.v = bin(HI_ADD, addi(pv.vhi, 8), pv.v);
                if (!it->rep) {
                    int args[4];
                    args[0] = pv.vhi; args[1] = addi(pv.v, -str_pad(s)); args[2] = addi(gen_bytes(s, pv.v), str_pad(s));
                    args[3] = iconst(pl_rtline(wl_line));
                    call_n("pli_area_free", 4, args);
                    continue;
                }
            } else if (pv.t.k != TK_PTR) { w_error("a locator is a POINTER or an OFFSET"); continue; }
            if (it->rep) {
                int args[4];
                args[0] = area_addr(it->rep, cur_env); args[1] = addi(pv.v, -str_pad(s));
                args[2] = addi(gen_bytes(s, pv.v), str_pad(s)); args[3] = iconst(pl_rtline(wl_line));
                call_n("pli_area_free", 4, args);
            } else call2("pli_free", addi(pv.v, -str_pad(s)), iconst(pl_rtline(wl_line)));
        }
    }
}

static void w_stmt1(Ast *s);

/* A, B, ... = e (full PL/I; beyond G): scalar targets' addresses
 * first, then e once, then each target its own conversion of it.  An
 * array or structure among them takes the value only when it is a
 * constant, each as its own assignment then, nothing evaluated twice
 * that could tell. */
/* --- BY NAME (IBM's; beyond G, App. D.3.3) ------------------------- */

/* a reference to one structure -- a whole one, or one element of an
 * array of them, subscripted anywhere in the name: its Sym; NULL for
 * anything else.  *arr: an array of structures named whole */
static Sym *bn_struct(Ast *a, int *arr) {
    Sym *v;
    Ast *c;
    Ast *x;
    int n;
    *arr = 0;
    if (!a || a->k != E_REF) return NULL;
    v = lookup(cur_env, a->s);
    if (v && v->kind != SK_VAR) return NULL;
    if (v && v->ty.k != TK_STRUCT && !a->z) return NULL;
    v = resolve(a);
    if (!v || v->kind != SK_VAR || v->ty.k != TK_STRUCT) return NULL;
    n = 0;
    for (c = a; c; c = c->z)
        if (c->hasargs) for (x = c->args; x; x = x->next) n++;
    if (n == 0 && path_dims(v) > 0) { *arr = 1; return NULL; }
    if (n != path_dims(v)) return NULL;
    return v;
}

/* the reference a, then .nm */
static Ast *bn_member(Ast *a, char *nm) {
    Ast *h;
    Ast **tl;
    Ast *c;
    Ast *m;
    h = NULL;
    tl = &h;
    for (c = a; c; c = c->z) {
        Ast *n;
        n = malloc(sizeof(Ast));
        if (!n) { fdputs("pli: out of memory\n", 2); exit(1); }
        *n = *c;
        n->z = NULL;
        *tl = n;
        tl = &n->z;
    }
    m = new_ast(E_REF, a->line);
    m->s = nm;
    *tl = m;
    return h;
}

static Sym *bn_child(Sym *s, char *nm) {
    Sym *m;
    for (m = s->members; m; m = m->sib) if (strcmp(m->name, nm) == 0) return m;
    return NULL;
}

/* does every structure operand of e have a member nm (*any: is there one) */
static int bn_has(Ast *e, char *nm, int *any) {
    Sym *v;
    int arr;
    Ast *c;
    if (!e) return 1;
    if (e->k == E_REF && (v = bn_struct(e, &arr)) != NULL) { *any = 1; return bn_child(v, nm) != NULL; }
    if (e->k == E_REF) {
        for (c = e; c; c = c->z) { Ast *x; for (x = c->args; x; x = x->next) if (!bn_has(x, nm, any)) return 0; }
        return 1;
    }
    if (!bn_has(e->x, nm, any) || !bn_has(e->y, nm, any)) return 0;
    for (c = e->args; c; c = c->next) if (!bn_has(c, nm, any)) return 0;
    return 1;
}

/* a copy of the list l, each item through bn_subst */
static Ast *bn_subst(Ast *e, char *nm);
static Ast *bn_list(Ast *l, char *nm) {
    Ast *h;
    Ast **tl;
    h = NULL;
    tl = &h;
    for (; l; l = l->next) { *tl = bn_subst(l, nm); tl = &(*tl)->next; }
    return h;
}

/* e with each structure operand replaced by its member nm */
static Ast *bn_subst(Ast *e, char *nm) {
    Ast *n;
    int arr;
    if (!e) return NULL;
    if (e->k == E_REF && bn_struct(e, &arr)) return bn_member(e, nm);
    n = malloc(sizeof(Ast));
    if (!n) { fdputs("pli: out of memory\n", 2); exit(1); }
    *n = *e;
    n->next = NULL;
    n->args = bn_list(e->args, nm);    /* a function's or a subscript's arguments too */
    if (e->k == E_REF) n->z = bn_subst(e->z, nm);
    else {
        n->x = bn_subst(e->x, nm);
        n->y = bn_subst(e->y, nm);
    }
    return n;
}

/* t = e, BY NAME: for each member of t in order, an assignment of the
 * members of that name where every structure on the right has one;
 * itself BY NAME where it assigns a structure from structures (PL/I
 * for MVS & VM, "Assignment", steps 1-3) */
static void w_byname(Ast *s, Ast *t, Ast *e) {
    Sym *ts;
    Sym *m;
    int arr;
    int any;
    ts = bn_struct(t, &arr);
    if (!ts) {
        w_error(arr ? "BY NAME of an array of structures is not yet taken" : "BY NAME assigns a structure (IBM's)");
        return;
    }
    any = 0;
    bn_has(e, "", &any);
    if (!any) { w_error("BY NAME needs a structure on the right (IBM's)"); return; }
    for (m = ts->members; m; m = m->sib) {
        Ast one;
        if (!bn_has(e, m->name, &any)) continue;
        one = *s;
        one.nlbl = 0;
        one.op = 0;
        one.args = NULL;
        one.x = bn_member(t, m->name);
        one.y = bn_subst(e, m->name);
        any = 0;
        if (m->ty.k == TK_STRUCT) bn_has(one.y, "", &any);
        if (any) w_byname(&one, one.x, one.y);
        else w_stmt1(&one);
    }
}

/* IBM's identical structuring (GC28-8201-4, "Structure Expressions"):
 * the same minor structures, as many members in each, arrays where the
 * other has arrays of the same bounds; names and types aside */
static int struct_shape(Sym *a, Sym *b) {
    Sym *x;
    Sym *y;
    int d;
    for (x = a->members, y = b->members; x && y; x = x->sib, y = y->sib) {
        if ((x->ty.k == TK_STRUCT) != (y->ty.k == TK_STRUCT) || x->ndim != y->ndim) return 0;
        if (x->ndim && (x->dyn || y->dyn) && !x->adyn && !y->adyn) return 0;
        for (d = 0; d < x->ndim && !x->dyn && !y->dyn; d++)
            if (x->lo[d] != y->lo[d] || x->ext[d] != y->ext[d]) return 0;
        if (x->ty.k == TK_STRUCT && !struct_shape(x, y)) return 0;
    }
    return !x && !y;
}

/* t = e of identical structuring: each member of t assigned e's in the
 * same place, in order */
static void w_bypos(Ast *s, Ast *t, Sym *ts, Ast *e, Sym *es) {
    Sym *x;
    Sym *y;
    for (x = ts->members, y = es->members; x && y; x = x->sib, y = y->sib) {
        Ast one;
        one = *s;
        one.nlbl = 0;
        one.op = 0;
        one.args = NULL;
        one.x = bn_member(t, x->name);
        one.y = bn_member(e, y->name);
        if (x->ty.k == TK_STRUCT) w_bypos(&one, one.x, x, one.y, y);
        else w_stmt1(&one);
    }
}

static void w_assign_many(Ast *s) {
    int addr[64];
    PTy t[64];
    Sym *ts[64];
    Ast *tg[64];
    int n;
    int i;
    int scalar;
    Ast *a;
    Val x;
    n = 0;
    tg[n++] = s->x;
    for (a = s->args; a && n < 64; a = a->next) tg[n++] = a;
    if (a) { w_error("an assignment has at most 64 targets here"); return; }
    scalar = 1;
    for (i = 0; i < n && scalar; i++)
        if (!ref_addr(tg[i], &addr[i], &t[i], &ts[i]) || !ts[i] || ts[i]->kind != SK_VAR) scalar = 0;
    if (!scalar) {
        Ast one;
        if (s->y->k != E_NUM && s->y->k != E_STR && s->y->k != E_BSTR &&
            !(s->y->k == E_UN && s->y->x && s->y->x->k == E_NUM)) {
            w_error("several targets with an array or a structure among them take a constant here");
            return;
        }
        for (i = 0; i < n; i++) {
            one = *s;
            one.x = tg[i];
            one.args = NULL;
            w_stmt1(&one);
        }
        return;
    }
    x = ex(s->y);
    wl_line = s->line;
    for (i = 0; i < n; i++) {
        sym_fresh(ts[i]);
        store_at(addr[i], t[i], x, ts[i]);
    }
}

/* --- record I/O (G 8.7) ----------------------------------------------- */

/* a record's variable: its address and bytes (8.7.5.11 EVALUATE-SIZE:
 * its storage) */
/* A record's variable: its address and size (G 8.7.5.11's size, which
 * is ours to say).  A scalar CHARACTER VARYING is a record of its
 * current characters, as PL/I (F)'s is -- how a variable-length dataset
 * is read and written on MVS: *var is set, *addr is the variable (its
 * length halfword) and *size its maximum length.  In a structure or an
 * array a VARYING string is its whole storage, as the rest is. */
static int rec_target(Ast *r, int *addr, int *size, int *var) {
    Sym *s;
    PTy t;
    *var = 0;
    if ((s = whole_struct(r)) != NULL) {
        *addr = base_addr(s);
        *size = s->refm ? gen_bytes(s, *addr) : s->adyn ? vmul(nelem_v(s), elem_bytes_v(s)) : iconst(sym_bytes(s));    /* REFER: the generation's */
        return 1;
    }
    if ((s = whole_array(r)) != NULL) {
        *addr = agg_begin(s);
        *size = vmul(nelem_v(s), elem_bytes_v(s));
        agg_end(s);
        return 1;
    }
    if (!ref_addr(r, addr, &t, &s)) {
        if (s && s->sc == SC_DEFINED && !s->parent && def_corr(s))
            w_error("a record's variable has storage of its own: one DEFINED by correspondence has not (GC28-8201-4 Section I)");
        else if (t.k == TK_STRUCT || (s && s->ty.k == TK_STRUCT))
            /* IX(2), an element of an array of structures: PL/I (F)
             * refuses the subscript (IEM0236I) */
            w_error("a record's variable is unsubscripted, an element of an array of structures not (GC28-8201-4)");
        else w_error("a record's variable is a variable");
        return 0;
    }
    if (t.k == TK_CHAR && t.var) {
        *var = 1;
        *size = t.len < 0 ? s->lenv : iconst(t.len);
        return 1;
    }
    if (t.k == TK_CHAR && t.len < 0) *size = s->ty.var ? addi(s->lenv, 2) : s->lenv;
    else *size = iconst(ty_bytes(t));
    return 1;
}

/* KEY's and KEYFROM's value as characters */
static Val rec_key(Ast *e) {
    Val k;
    k = ex(e);
    if (k.t.k != TK_CHAR) k = to_char_val(k);
    return k;
}

static void w_record2(Ast *s, int ev);

/* a record statement; with EVENT (IBM's), its ENDFILE, KEY, RECORD
 * and TRANSMIT kept for the WAIT (pli_io_event) */
static void w_record(Ast *s) {
    int ev;
    if (!s->evt) { w_record2(s, -1); return; }
    ev = ev_addr(s->evt, "EVENT");
    if (ev < 0) return;
    w_record2(s, ev);
    if (cur_live) call0("pli_io_event_end");
}

static void w_record2(Ast *s, int ev) {
    int f;
    int a[8];
    int haskey;
    Val k;
    memset(&k, 0, sizeof(k));
    k.v = iconst(0);
    k.len = iconst(0);
    f = file_val(s->x, 0);
    call3("pli_rec_begin", f, iconst(s->k == S_READ ? 0 : s->k == S_WRITE ? 1 : s->k == S_REWRITE ? 2 : 3), iconst(pl_rtline(s->line)));
    if (s->k == S_READ && (s->flags & 1)) call2("pli_nolock", f, iconst(pl_rtline(s->line)));    /* NOLOCK */
    if (ev >= 0) call3("pli_io_event", f, ev, iconst(pl_rtline(s->line)));
    haskey = s->rep != NULL;
    if (haskey) k = rec_key(s->rep);
    if (s->k == S_READ) {
        int n;
        int bend;
        int bok;
        if (s->un) {
            /* IGNORE(n): n records passed over */
            Val nv;
            nv = ex(s->un);
            if (need_arith(&nv, "IGNORE's count"))
                call3("pli_read_ignore", f, to_int(nv), iconst(pl_rtline(s->line)));
            return;
        }
        a[0] = f; a[1] = k.v; a[2] = k.len; a[3] = iconst(haskey); a[4] = iconst(pl_rtline(s->line));
        n = call_n("pli_read", 5, a);
        bend = hir_new_block();
        bok = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bin(HI_SLT, n, iconst(0)), bend, bok, NULL);
        begin_blk(bok);
        if (s->y) {
            int addr;
            int size;
            int var;
            if (rec_target(s->y, &addr, &size, &var))
                call4(var ? "pli_read_into_var" : "pli_read_into", f, addr, size, iconst(pl_rtline(s->line)));
        }
        if (s->z) {
            int addr;
            PTy t;
            Sym *ts;
            Val p;
            if (!ref_addr(s->z, &addr, &t, &ts) || t.k != TK_PTR) w_error("SET names a POINTER variable");
            else {
                memset(&p, 0, sizeof(p));
                p.t.k = TK_PTR;
                p.v = call1("pli_read_set", f);
                store_at(addr, t, p, ts);
            }
        }
        if (s->wh) {
            int addr;
            PTy t;
            Sym *ts;
            if (ref_addr(s->wh, &addr, &t, &ts)) store_at(addr, t, v_arith(n, ty_fixbin(INT_P)), ts);
        }
        if (s->cv) {
            int addr;
            PTy t;
            Sym *ts;
            Val kv;
            int lp;
            if (ref_addr(s->cv, &addr, &t, &ts)) {
                lp = frame_alloc(4, 4);
                memset(&kv, 0, sizeof(kv));
                kv.v = call2("pli_read_keyto", f, lp);
                kv.len = hi_emit(HI_LOAD, TY_INT, lp, -1, 0, NULL);
                kv.t = ty_char(-1, 0);
                store_at(addr, t, kv, ts);
            }
        }
        goto_blk(bend);
        begin_blk(bend);
        return;
    }
    if (s->k == S_WRITE || s->k == S_REWRITE) {
        int addr;
        int size;
        int var;
        addr = iconst(0);
        size = iconst(0);
        if (s->y && !rec_target(s->y, &addr, &size, &var)) return;
        if (s->y && var) {
            /* a VARYING string: its current characters */
            Val cv;
            PTy vt;
            vt = ty_char(-1, 1);
            cv = load_at(addr, vt, NULL);
            addr = cv.v;
            size = cv.len;
        }
        a[0] = f; a[1] = addr; a[2] = size;
        if (s->k == S_WRITE) {
            a[3] = k.v; a[4] = k.len; a[5] = iconst(haskey); a[6] = iconst(pl_rtline(s->line));
            call_n("pli_write", 7, a);
        } else {
            a[3] = iconst(s->y != NULL); a[4] = k.v; a[5] = k.len; a[6] = iconst(haskey); a[7] = iconst(pl_rtline(s->line));
            call_n("pli_rewrite", 8, a);
        }
        return;
    }
    a[0] = f; a[1] = k.v; a[2] = k.len; a[3] = iconst(haskey); a[4] = iconst(pl_rtline(s->line));
    call_n("pli_delete", 5, a);
}

/* the statements whose expressions are all evaluated on one path get
 * one save of sp around them */
static void w_stmt2(Ast *s);
/* --- references, for a cross-reference listing (pli370's XREF) ------
 * Under PLI_REF_HOOK each appearance of a name in a statement --
 * variables, members (the member's Sym), labels, entries, files,
 * builtins, a condition's file or CONDITION name, a PROCEDURE's or
 * ENTRY's parameters -- is resolved again, quietly, after the statement
 * is lowered (so an implicit entry exists), and given to
 * pli_ref_hook(sym, name as written, line, statement number), once an
 * appearance, as PL/I (F)'s XREF lists them (A = A + 1 is two).  The
 * Sym is NULL for what has none: SYSPRINT or SYSIN undeclared, a
 * builtin undeclared.  A GET or PUT with no FILE or STRING refers to
 * SYSIN or SYSPRINT, at its own line.  The statements in a statement come through
 * w_stmt themselves; a DECLARE gives none. */
#ifdef PLI_REF_HOOK
static void pli_ref_hook(Sym *s, char *name, int line, int stno);

static void ref_expr(Ast *e, int stno);

static void ref_list(Ast *e, int stno) {
    for (; e; e = e->next) ref_expr(e, stno);
}

static void ref_expr(Ast *e, int stno) {
    Ast *c;
    if (!e || e->k == E_NUM || e->k == E_STR || e->k == E_BSTR) return;
    if (e->k == E_REF) {
        Sym *s;
        if (e->s && strcmp(e->s, "*") != 0) {
            resolve_quiet = 1;
            s = resolve(e);
            resolve_quiet = 0;
            pli_ref_hook(s, e->s, e->line, stno);
        }
        for (c = e; c; c = c->z) ref_list(c->args, stno);
        ref_expr(e->cv, stno);
        return;
    }
    ref_expr(e->x, stno);
    ref_expr(e->y, stno);
    ref_expr(e->z, stno);
    ref_expr(e->rep, stno);
    ref_expr(e->wh, stno);
    ref_expr(e->un, stno);
    ref_expr(e->cv, stno);
    ref_list(e->args, stno);
}

static void ref_stmt(Ast *s) {
    Ast *a;
    switch (s->k) {
    case S_PROC:
        /* its parameters, in its own block */
        for (a = s->args; a; a = a->next)
            if (a->k == E_REF && a->s && s->blk) pli_ref_hook(blk_find(s->blk, a->s), a->s, a->line, s->stno);
        return;
    case S_ENTRY:
        for (a = s->args; a; a = a->next)
            if (a->k == E_REF && a->s) pli_ref_hook(lookup(cur_env, a->s), a->s, a->line, s->stno);
        return;
    case S_BEGIN: case S_DECL: case S_PACKAGE: case S_DEFAULT: case S_NULL:
        return;
    case S_IF:
        ref_expr(s->x, s->stno);
        return;
    case S_SELECT:
        ref_expr(s->x, s->stno);
        for (a = s->body; a; a = a->next)
            if (a->k == S_WHEN) ref_list(a->args, a->stno ? a->stno : s->stno);
        return;
    case S_ON: case S_SIGNAL: case S_REVERT:
        /* the condition's file, or CONDITION's name; not the condition */
        for (a = s->args; a; a = a->next) ref_expr(a->x, s->stno);
        return;
    default:
        /* GET or PUT with neither FILE nor STRING: SYSIN's or
         * SYSPRINT's, implied (G 8.5), a reference as F's XREF has it */
        if ((s->k == S_PUT || s->k == S_GET) && !s->x && !s->cv) {
            char *nm;
            nm = s->k == S_PUT ? "SYSPRINT" : "SYSIN";
            pli_ref_hook(lookup(cur_env, nm), nm, s->line, s->stno);
        }
        /* a DO's specification (further ones on els), and every other
         * statement's operands; never a body */
        ref_expr(s->x, s->stno);
        ref_expr(s->y, s->stno);
        ref_expr(s->z, s->stno);
        ref_expr(s->rep, s->stno);
        ref_expr(s->wh, s->stno);
        ref_expr(s->un, s->stno);
        ref_expr(s->cv, s->stno);
        ref_list(s->args, s->stno);
        if (s->k == S_DO) ref_list(s->els, s->stno);
        if (s->k == S_ALLOC || s->k == S_LOCATE || s->k == S_FREE)
            /* each item's SET and IN, a CONTROLLED one's length and
             * INITIAL */
            for (a = s->args; a; a = a->next) {
                ref_expr(a->y, s->stno);
                ref_expr(a->rep, s->stno);
                ref_expr(a->els, s->stno);
                ref_list(a->wh, s->stno);
            }
        return;
    }
}
#endif

static void w_stmt(Ast *s) {
    int on;
    int off;
    /* a prefix on a statement that is no block (beyond G) holds for
     * that statement alone -- an IF's test, not its THEN or ELSE, a
     * DO's specification, not its group: each of those statements
     * comes through here with its own */
    on = st_on;
    off = st_off;
    if (s->k == S_PROC || s->k == S_BEGIN || s->k == S_PACKAGE) st_on = st_off = 0;
    else { st_on = s->cpon; st_off = s->cpoff; }
    chk_flush(s->line);           /* what the statement around it changed: an IF's test */
    w_stmt2(s);
    if (pl_has_check && cur_live) {
        /* CHECK for what the statement changed (GC28-8201-4 Section H) */
        Ast *a;
        switch (s->k) {
        case S_ASSIGN:
            chk_target(s->x);
            for (a = s->args; a; a = a->next) chk_target(a);
            break;
        case S_GET:
            if (s->hasargs != 3) chk_items(s->args);    /* GET DATA's: get_data */
            break;
        case S_PUT:
            if (s->cv) chk_target(s->cv);
            break;
        case S_DISPLAY:
            if (s->y) chk_target(s->y);
            break;
        case S_READ:
            if (s->y) chk_target(s->y);
            if (s->cv) chk_target(s->cv);
            if (s->z) chk_target(s->z);
            break;
        case S_LOCATE: case S_ALLOC:
            for (a = s->args; a; a = a->next) if (a->y) chk_target(a->y);
            break;
        default:
            break;
        }
    }
    chk_flush(s->line);
#ifdef PLI_REF_HOOK
    ref_stmt(s);
#endif
    st_on = on;
    st_off = off;
}

/* a statement's labels: each begins a block of its own, the statement
 * the first in it.  Before anything the statement emits -- the stack
 * level dyn_begin saves above all, which a GOTO to the label would
 * otherwise pass by (pli370 found it: CBT269/ADVNTOPT) */
static void w_labels(Ast *s) {
    int i;
    wl_line = s->line;
    if (s->k != S_PROC) {
        for (i = 0; i < s->nlbl; i++) {
            Sym *l;
            l = blk_find(cur_env, s->lbl[i]);
            if (l && l->kind == SK_LABEL) {
                int b;
                b = label_blk(l);
                goto_blk(b);
                begin_blk(b);
            }
        }
        /* CHECK for a label: before its statement, not a DECLARE's or
         * a FORMAT's (GC28-8201-4 Section H) */
        if (pl_has_check && s->k != S_DECL && s->k != S_FORMAT)
            for (i = 0; i < s->nlbl; i++) {
                Sym *l;
                l = blk_find(cur_env, s->lbl[i]);
                if (l && l->kind == SK_LABEL && check_on(l)) chk_raise(l, s->line);
            }
    }
#ifdef PLI_HW_CONDITIONS
    /* the statement's line in the frame, for a program interrupt's
     * condition to report (pli370's back end: HI_LINE), with the
     * OVERFLOW, UNDERFLOW and ZERODIVIDE bits this statement has off
     * in its high byte, as the run time's software raisers are told */
    if (cur_live && s->k != S_PROC && s->k != S_DECL && s->k != S_DEFAULT)
        hi_emit(HI_LINE, TY_INT, -1, -1, hw_cond_line_at(s->line), NULL);
#endif
}

static void w_stmt2(Ast *s) {
    DynSave save;
    w_labels(s);
    switch (s->k) {
    case S_ASSIGN: case S_CALL: case S_PUT: case S_RETURN: case S_GET: case S_OPEN: case S_CLOSE:
    case S_READ: case S_WRITE: case S_REWRITE: case S_DELETE: case S_LOCATE: case S_UNLOCK: case S_DELAY:
        save = dyn_begin();
        w_stmt1(s);
        dyn_end(save);
        return;
    default:
        w_stmt1(s);
    }
}

/* --- dumps and checkpoints (PL/I (F)'s IHEDUMC/J/P/T, IHECKPS/T and
 * IHEREST/N, GC28-6594 Chapter 14; IBM's later PLIDUMP, PLICKPT,
 * PLIREST and PLICANC): what each is on SLOW-32 is the run time's
 * (pli_dump) ------------------------------------------------------- */

/* which: 'C' 'J' 'P' 'T' IHEDUMx, 'D' PLIDUMP, 'K' IHECKPS or PLICKPT,
 * 'k' IHECKPT, 'R' IHEREST or PLIREST, 'N' IHERESN or PLICANC; 0 none */
static int dump_kind(const char *n) {
    if (strncmp(n, "IHEDUM", 6) == 0 && n[6] && strchr("CJPT", n[6]) && !n[7]) return n[6];
    if (strcmp(n, "PLIDUMP") == 0) return 'D';
    if (strcmp(n, "IHECKPS") == 0 || strcmp(n, "PLICKPT") == 0) return 'K';
    if (strcmp(n, "IHECKPT") == 0) return 'k';
    if (strcmp(n, "IHEREST") == 0 || strcmp(n, "PLIREST") == 0) return 'R';
    if (strcmp(n, "IHERESN") == 0 || strcmp(n, "PLICANC") == 0) return 'N';
    return 0;
}

static Ast *sort_hv(int v, int len, int line);

static void w_dump(Ast *s, int kind) {
    Ast *av[8];
    Ast *a;
    Val v[3];
    int n;
    int i;
    int args[7];
    char m[160];
    if (pl_strict) {
        sprintf(m, "%s is IBM's, not Subset G's", s->x->s);
        w_error(m);
        return;
    }
    n = 0;
    for (a = s->x->hasargs ? s->x->args : NULL; a && n < 8; a = a->next) av[n++] = a;
    if (a || n > (kind == 'K' ? 4 : kind == 'D' ? 2 : strchr("CJPT", kind) ? 1 : 0)) {
        sprintf(m, "%s takes %s", s->x->s,
                kind == 'K' ? "a ddname, a checkid, an organization and the variable for its code, at most" :
                kind == 'D' ? "the dump's options and its title, at most" :
                strchr("CJPT", kind) ? "one argument, the dump's number, at most" : "no arguments");
        w_error(m);
        return;
    }
    if (kind == 'K' && n == 4 && av[3]->k != E_REF) {
        sprintf(m, "%s's fourth argument is the variable for its code", s->x->s);
        w_error(m);
        return;
    }
    for (i = 0; i < n && i < 3; i++) {
        v[i] = ex(av[i]);
        if (strchr("CJPT", kind)) {
            if (!need_arith(&v[i], s->x->s)) return;
        } else if (v[i].t.k != TK_CHAR) v[i] = to_char_val(v[i]);
    }
    wl_line = s->line;
    switch (kind) {
    case 'D': case 'C': case 'J': case 'P': case 'T':
        args[0] = iconst(kind == 'D' ? 5 : (int)(strchr("CJPT", kind) - "CJPT") + 1);   /* a number: the run time's character set is not the host's */
        args[1] = strchr("CJPT", kind) && n ? to_int(v[0]) : iconst(-1);
        args[2] = kind == 'D' && n > 0 ? v[0].v : iconst(0);
        args[3] = kind == 'D' && n > 0 ? v[0].len : iconst(0);
        args[4] = kind == 'D' && n > 1 ? v[1].v : iconst(0);
        args[5] = kind == 'D' && n > 1 ? v[1].len : iconst(0);
        args[6] = iconst(pl_rtline(s->line));
        call_n("pli_dump", 7, args);
        return;
    case 'K': {
        int code;
        code = call2("pli_ckpt", n > 0 ? v[0].v : iconst(0), n > 0 ? v[0].len : iconst(0));
        if (n == 4) {
            Ast *as;
            as = new_ast(S_ASSIGN, s->line);
            as->x = av[3];
            as->y = sort_hv(code, -1, s->line);
            w_stmt1(as);
        }
        return;
    }
    case 'R':
        call1("pli_restart", iconst(pl_rtline(s->line)));
        return;
    default:
        return;      /* IHECKPT, IHERESN, PLICANC: nothing to do */
    }
}

/* --- the sort interface (PL/I (F)'s IHESRTA-D, IBM's later PLISRTA-D;
 * GC28-6594 Chapter 14) ----------------------------------------------- */

/* PLISRTA-D or IHESRTA-D: 1-4; 0 if neither */
static int sort_kind(const char *n) {
    if ((strncmp(n, "PLISRT", 6) == 0 || strncmp(n, "IHESRT", 6) == 0) && n[6] >= 'A' && n[6] <= 'D' && !n[7])
        return n[6] - 'A' + 1;
    return 0;
}

/* a name of IBM's library as the program has it: undeclared, BUILTIN,
 * or an ENTRY declared and compiled elsewhere (F's programs declare
 * IHESRTA and IHESARC so) */
static int ibm_lib(Sym *p) {
    return !p || p->kind == SK_BUILTIN || (p->kind == SK_PROC && p->ty.k == TK_ENTRY);
}

/* the exit procedure x called, with arg its argument (NULL: none) */
static Ast *sort_exit_ref(Ast *x, Ast *arg) {
    Ast *c;
    c = new_ast(E_REF, x->line);
    *c = *x;
    c->hasargs = 1;
    c->args = arg;
    c->next = NULL;
    return c;
}

static Ast *sort_hv(int v, int len, int line) {
    Ast *h;
    h = new_ast(E_HV, line);
    h->len = v;
    if (len >= 0) { h->op = 1; h->eidx = len; }
    return h;
}

/* CALL PLISRTx(sort, record, storage, rc [, E15] [, E35] [, prefix
 * [, message level [, technique]]]) -- IHESRTx the same, with the
 * prefix alone after the exits: the sort statement and the record
 * statement read by the run time, its return code (0, 16) assigned to
 * rc; E15 called for each record it gives, E35 for each record sorted.
 * The storage, message level and technique have no use here. */
static void w_sort(Ast *s, int kind, int fnames) {
    Ast *av[12];
    Ast *a;
    Val v[12];
    int n;
    int nx;
    int fixed;
    int i;
    int hs;
    int args[8];
    int b1;
    int b2;
    int b3;
    char m[160];
    if (pl_strict) {
        sprintf(m, "%s is IBM's, not Subset G's", s->x->s);
        w_error(m);
        return;
    }
    nx = kind == 2 || kind == 3 ? 1 : kind == 4 ? 2 : 0;
    fixed = 4 + nx;
    n = 0;
    for (a = s->x->args; a && n < 12; a = a->next) av[n++] = a;
    if (!s->x->hasargs || n < fixed || n > fixed + (fnames ? 1 : 4) || a) {
        sprintf(m, "%s takes %d arguments, and %s", s->x->s, fixed,
                fnames ? "a data set prefix after them" : "a prefix, a message level and a technique after them");
        w_error(m);
        return;
    }
    for (i = 0; i < n; i++) {
        if (i == 3) {
            if (av[i]->k != E_REF) { sprintf(m, "%s's fourth argument is the variable for its return code", s->x->s); w_error(m); return; }
            continue;
        }
        if (i >= 4 && i < fixed) {
            if (av[i]->k != E_REF || av[i]->hasargs) { sprintf(m, "%s's exits are procedures, named", s->x->s); w_error(m); return; }
            continue;
        }
        v[i] = ex(av[i]);
        if (i == 2 ? !ty_arith(v[i].t) : v[i].t.k != TK_CHAR) {
            sprintf(m, "%s's argument %d is %s", s->x->s, i + 1, i == 2 ? "arithmetic, the storage for the sort" : "a character string");
            w_error(m);
            return;
        }
    }
    wl_line = s->line;
    hs = frame_alloc(4, 4);
    args[0] = v[0].v; args[1] = v[0].len;
    args[2] = v[1].v; args[3] = v[1].len;
    args[4] = n > fixed ? v[fixed].v : iconst(0);
    args[5] = n > fixed ? v[fixed].len : iconst(0);
    args[6] = iconst(kind);
    args[7] = iconst(pl_rtline(s->line));
    hi_emit(HI_STORE, TY_INT, hs, call_n("pli_sort_open", 8, args), 0, NULL);
    if (kind == 2 || kind == 4) {
        /* E15, while the sort takes its records */
        Val r;
        b1 = hir_new_block();
        b2 = hir_new_block();
        b3 = hir_new_block();
        goto_blk(b1);
        begin_blk(b1);
        hi_emit(HI_BRC, TY_VOID, call1("pli_sort_more", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL)), b2, b3, NULL);
        begin_blk(b2);
        r = ex(sort_exit_ref(av[4], NULL));
        if (r.t.k != TK_CHAR) {
            sprintf(m, "%s's E15 exit returns a character string, the record", s->x->s);
            w_error(m);
            return;
        }
        wl_line = s->line;
        call3("pli_sort_put", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL), r.v, r.len);
        goto_blk(b1);
        begin_blk(b3);
    }
    call1("pli_sort_run", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL));
    if (kind == 3 || kind == 4) {
        /* E35, for each record sorted until it says to stop */
        Ast *cs;
        int h;
        b1 = hir_new_block();
        b2 = hir_new_block();
        b3 = hir_new_block();
        goto_blk(b1);
        begin_blk(b1);
        hi_emit(HI_BRC, TY_VOID, call1("pli_sort_next", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL)), b2, b3, NULL);
        begin_blk(b2);
        h = hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL);
        cs = new_ast(S_CALL, s->line);
        cs->x = sort_exit_ref(av[fixed - 1], sort_hv(call1("pli_sort_rec", h), call1("pli_sort_len", h), s->line));
        w_stmt1(cs);
        if (!cur_live) return;
        wl_line = s->line;
        call1("pli_sort_got", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL));
        goto_blk(b1);
        begin_blk(b3);
    }
    {
        Ast *as;
        as = new_ast(S_ASSIGN, s->line);
        as->x = sort_exit_ref(av[3], av[3]->args);
        as->x->hasargs = av[3]->hasargs;
        as->y = sort_hv(call1("pli_sort_close", hi_emit(HI_LOAD, TY_INT, hs, -1, 0, NULL)), -1, s->line);
        w_stmt1(as);
    }
}

static void w_stmt1(Ast *s) {
    int i;
    wl_line = s->line;
    const_env = cur_env;
    switch (s->k) {
    case S_PROC:
    case S_DECL:
    case S_DEFAULT:
    case S_NULL:
        return;
    case S_BEGIN: {
        Blk *save;
        int sp0;
        save = cur_env;
        cur_env = s->blk;
        sp0 = blk_has_dyn(s->blk) ? hi_emit(HI_GETSP, TY_INT, -1, -1, 0, NULL) : -1;
        if (s->blk->onslot >= 0)
            hi_emit(HI_STORE, TY_INT, s->blk->onslot, call0("pli_blk_enter"), 0, NULL);
        block_init(s->blk);
        w_stmts(s->body);
        if (s->blk->onslot >= 0 && cur_live)
            call1("pli_blk_exit", hi_emit(HI_LOAD, TY_INT, s->blk->onslot, -1, 0, NULL));
        if (sp0 >= 0 && cur_live) hi_emit(HI_SETSP, TY_INT, sp0, -1, 0, NULL);
        cur_env = save;
        return;
    }
    case S_DO:
        w_do(s);
        return;
    case S_IF: {
        int c;
        int bthen;
        int belse;
        int bend;
        c = truth(s->x);
        bthen = hir_new_block();
        belse = hir_new_block();
        bend = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, c, bthen, s->els ? belse : bend, NULL);
        begin_blk(bthen);
        w_stmt(s->y);
        goto_blk(bend);
        if (s->els) {
            begin_blk(belse);
            w_stmt(s->els);
            goto_blk(bend);
        }
        begin_blk(bend);
        return;
    }
    case S_SELECT:
        w_select(s);
        return;
    case S_ASSIGN: {
        int addr;
        PTy t;
        Sym *ts;
        Val x;
        if (s->op == 1) {
            if (s->args) { w_error("BY NAME with several targets is not yet taken"); return; }
            w_byname(s, s->x, s->y);
            return;
        }
        if (s->args) { w_assign_many(s); return; }
        if (ax_assign(s)) return;
        if (s->x->k == E_REF && strcmp(s->x->s, "PAGENO") == 0 && s->x->hasargs && s->x->args && !s->x->args->next &&
            (!lookup(cur_env, "PAGENO") || lookup(cur_env, "PAGENO")->kind == SK_BUILTIN)) {
            /* PAGENO(f) as a pseudo-variable (G 7.6.4.3) */
            int f;
            f = file_val(s->x->args, 0);
            x = ex(s->y);
            wl_line = s->line;
            if (!need_arith(&x, "PAGENO")) return;
            call3("pli_set_pageno", f, to_int(x), iconst(pl_rtline(s->line)));
            return;
        }
        if (s->x->k == E_REF && (strcmp(s->x->s, "ONSOURCE") == 0 || strcmp(s->x->s, "ONCHAR") == 0) &&
            !s->x->args && !s->x->z && !s->x->cv &&
            ((s->x->hasargs && !lookup(cur_env, s->x->s)) ||
             (!pl_strict && !lookup(cur_env, s->x->s)) ||
             (lookup(cur_env, s->x->s) && lookup(cur_env, s->x->s)->kind == SK_BUILTIN))) {
            /* ONSOURCE() undeclared, or ONSOURCE declared BUILTIN (G 4.5.4);
             * IBM's: ONSOURCE alone, and PL/I (F)'s ONCHAR */
            /* ONSOURCE() as a pseudo-variable (G 7.6.4.2): the value as
             * characters, to ONSOURCE's length; ONCHAR: its first
             * character, in the place of the one that failed */
            int och;
            och = s->x->s[2] == 'C';
            if (och && pl_strict) { w_error("ONCHAR is PL/I (F)'s, not Subset G's"); return; }
            x = ex(s->y);
            wl_line = s->line;
            if (x.t.k != TK_CHAR) {
                if (ty_arith(x.t) || x.t.k == TK_BIT) x = to_char_val(x);
                else { w_error(och ? "ONCHAR is assigned a value convertible to characters"
                                   : "ONSOURCE is assigned a value convertible to characters"); return; }
            }
            call3(och ? "pli_onchar_set" : "pli_onsource_set", x.v, x.len, iconst(pl_rtline(s->line)));
            return;
        }
        if (s->x->k == E_REF && (strcmp(s->x->s, "REAL") == 0 || strcmp(s->x->s, "IMAG") == 0 || strcmp(s->x->s, "COMPLEX") == 0) &&
            s->x->hasargs && !s->x->z && !s->x->cv &&
            (!lookup(cur_env, s->x->s) || lookup(cur_env, s->x->s)->kind == SK_BUILTIN)) {
            /* REAL(c) = v, IMAG(c) = v: one part of c; COMPLEX(a, b) = v:
             * v's parts to a and b (GC28-8201-4 Section G) */
            int pa[2];
            PTy pt[2];
            Sym *ps;
            int na;
            int k;
            Ast *ar;
            if (pl_strict) { w_error("REAL, IMAG and COMPLEX are IBM's, not Subset G's"); return; }
            na = s->x->s[0] == 'C' ? 2 : 1;
            if (nargs_of(s->x) != na) { w_error(na == 2 ? "COMPLEX takes two arguments" : "REAL and IMAG take one argument"); return; }
            for (k = 0, ar = s->x->args; ar; ar = ar->next, k++)
                if (ar->k != E_REF || !ref_addr(ar, &pa[k], &pt[k], &ps) || !ty_arith(pt[k]) || (na == 1) != (pt[k].cx != 0)) {
                    w_error(na == 2 ? "COMPLEX's pseudo-variable names two real arithmetic variables"
                                    : "REAL and IMAG name a COMPLEX variable, an element");
                    return;
                }
            x = ex(s->y);
            wl_line = s->line;
            if (!need_arith(&x, s->x->s)) return;
            if (na == 1) {
                PTy u;
                u = ty_re(pt[0]);
                store_at(s->x->s[0] == 'R' ? pa[0] : addi(pa[0], ty_bytes(u)), u, cx_re(x), NULL);
            } else {
                if (!x.t.cx) { w_error("COMPLEX's pseudo-variable is assigned a COMPLEX value"); return; }
                store_at(pa[0], pt[0], cx_re(x), NULL);
                store_at(pa[1], pt[1], cx_im(x), NULL);
            }
            return;
        }
        if (s->x->k == E_REF && (strcmp(s->x->s, "COMPLETION") == 0 || strcmp(s->x->s, "STATUS") == 0) &&
            s->x->hasargs && !s->x->z && !s->x->cv &&
            (!lookup(cur_env, s->x->s) || lookup(cur_env, s->x->s)->kind == SK_BUILTIN)) {
            /* COMPLETION(e) = b, STATUS(e) = n: IBM's pseudo-variables */
            int ev;
            if (pl_strict) { w_error("COMPLETION and STATUS are IBM's, not Subset G's"); return; }
            if (nargs_of(s->x) != 1) { w_error("COMPLETION and STATUS take one argument, an EVENT"); return; }
            ev = ev_addr(s->x->args, s->x->s);
            if (ev < 0) return;
            x = ex(s->y);
            wl_line = s->line;
            if (s->x->s[0] == 'C') {
                int b;
                if (x.t.k != TK_BIT) {
                    if (ty_arith(x.t) || x.t.k == TK_CHAR) x = to_bits(x);
                    else { w_error("COMPLETION is assigned a bit string"); return; }
                }
                if (x.mem) b = bin(HI_AND, bit_reg(x), bin(HI_SLT, iconst(0), x.len));    /* '' is '0'B */
                else b = x.v;
                call3("pli_ev_set_completion", ev, b, iconst(pl_rtline(s->line)));
            } else {
                if (!need_arith(&x, "STATUS")) return;
                call2("pli_ev_set_status", ev, to_int(x));
            }
            return;
        }
        if (pseudo_target(s->x)) {
            if (strcmp(s->x->s, "SUBSTR") == 0) assign_substr(s);
            else if (strcmp(s->x->s, "STRING") == 0) assign_string(s);
            else if (strcmp(s->x->s, "EXPONENT") == 0) assign_exponent(s);
            else assign_unspec(s);
            return;
        }
        addr = -1;
        if (!ref_addr(s->x, &addr, &t, &ts)) {
            Sym *ss;
            if (ts && ts->kind == SK_VAR && ts->ty.k == TK_STRUCT && path_dims(ts) > 0 && addr >= 0 && !pl_strict &&
                !whole_struct(s->y) && !whole_array(s->y)) {
                /* an element of an array of structures, S(2) = 0 */
                Val x;
                x = ex(s->y);
                wl_line = s->line;
                if (x.t.k == TK_FIXDEC) dec_addr(&x);
                sts_members(ts, addr, x);
                return;
            }
            if (ts && ts->kind == SK_VAR && ts->ty.k == TK_STRUCT && path_dims(ts) == 0) {
                /* a structure assigned a structure described alike
                 * (G App. D.7.2 item 12): its bytes */
                ss = whole_struct(s->y);
                if (!ss && !pl_strict && !whole_array(s->y)) {
                    cur_loc = s->x->cv;
                    assign_struct_scalar(ts, base_addr(ts), s->y);
                    cur_loc = NULL;
                    return;
                }
                if (ss && !struct_same(ts, ss) && !pl_strict && struct_shape(ts, ss)) {
                    /* IBM's: identical structuring, the members' types
                     * aside -- each assigned its fellow, converted */
                    w_bypos(s, s->x, ts, s->y, ss);
                    return;
                }
                if (!ss || !struct_same(ts, ss)) {
                    w_error(pl_strict ? "a structure is assigned a structure described alike in Subset G (G App. D.7.2 item 12)"
                                      : "a structure is assigned a structure of the same structuring: as many members, minor structures and arrays alike, in the same places (GC28-8201-4, \"Structure Expressions\")");
                    return;
                }
                if (ts->refm || ss->refm) {
                    w_error("a structure with REFER is assigned by its members here");
                    return;
                }
                call3("memmove", base_addr(ts), base_addr(ss), iconst(ts->size));
            } else if (ts && ts->kind == SK_VAR && ts->ty.k == TK_STRUCT && ts->ndim > 0 && !pl_strict &&
                       (ss = whole_array(s->y)) != NULL && ss->ty.k == TK_STRUCT && (ts->adyn || ss->adyn) &&
                       ss->ndim == ts->ndim && struct_shape(ts, ss)) {
                /* arrays of structures laid out at block entry: member
                 * by member, each a cross-section */
                w_bypos(s, s->x, ts, s->y, ss);
            } else if (ts && ts->kind == SK_VAR && ts->ndim > 0) assign_array(ts, s->x->cv, s->y);
            else if (ts && ts->kind == SK_VAR) w_error("an element of an array of structures is assigned by its members");
            else if (ts) w_error("the target of an assignment is a variable");
            return;
        }
        if (!(t.k == TK_ENTRY && entry_ref_value(s->y, &x))) x = ex(s->y);
        wl_line = s->line;
        sym_fresh(ts);
        store_at(addr, t, x, ts);
        return;
    }
    case S_CALL: {
        Sym *p;
        if (!s->x) return;
        p = lookup(cur_env, s->x->s);
        if (sort_kind(s->x->s) && ibm_lib(p)) { w_sort(s, sort_kind(s->x->s), s->x->s[0] == 'I'); return; }
        if (dump_kind(s->x->s) && ibm_lib(p)) { w_dump(s, dump_kind(s->x->s)); return; }
        if ((strcmp(s->x->s, "PLIRETC") == 0 || strcmp(s->x->s, "IHESARC") == 0 || strcmp(s->x->s, "IHETSAC") == 0) &&
            ibm_lib(p)) {
            /* IBM's, beyond G: the return code, the program's exit
             * status at its END, RETURN or STOP */
            Val a[1];
            if (pl_strict) { w_error("PLIRETC is IBM's, not Subset G's"); return; }
            if (!bif_args(s->x, 1, 1, a) || !need_arith(&a[0], "PLIRETC")) return;
            call1("pli_retc", to_int(a[0]));
            return;
        }
        {
            Sym *em;
            /* an ENTRY member: S.G, or G named alone */
            em = (s->x->z || !p) ? resolve(s->x) : NULL;
            if (em && em->kind == SK_VAR && em->ty.k == TK_ENTRY && em->parent) {
                call_entry_var(em, s->x, 0);
                return;
            }
        }
        if (!p && !pl_strict) p = imp_entry(s->x, 0);
        if (!p) {
            char m[160];
            sprintf(m, "%s is not declared: a procedure called is declared ENTRY in Subset G (G App. D.5.2)", s->x->s);
            w_error(m);
            return;
        }
        if (p->kind == SK_GENERIC && !(p = generic_pick(p, s->x))) return;
        if (p->kind == SK_VAR && p->ty.k == TK_ENTRY) { call_entry_var(p, s->x, 0); return; }
        if (p->kind != SK_PROC) { w_error("CALL names no procedure"); return; }
        call_proc(p, s->x, 0);
        return;
    }
    case S_RETURN:
        w_return(s);
        return;
    case S_GOTO: {
        Sym *l;
        if (!s->x) return;
        l = s->x->z || s->x->hasargs ? NULL : lookup(cur_env, s->x->s);
        if (!l || l->kind != SK_LABEL) {
            /* a LABEL variable: longjmp to its activation, its number */
            Val x;
            x = ex(s->x);
            wl_line = s->line;
            if (x.t.k != TK_LABEL) { w_error("GO TO names no label"); return; }
            call2("longjmp", x.v, x.vhi);
            dead_blk();
            return;
        }
        if (l->blk->proc != cur_proc) {
            /* out of this procedure to an enclosing one's label: its
             * activation's jmp_buf, by the static link (G 6.4.x) */
            call2("longjmp", jb_of(l->blk->proc), iconst(l->lidx));
            dead_blk();
            return;
        }
        {
            /* out of BEGIN blocks: the outermost one left with ON-units
             * ends its activation's, and every later one's */
            Blk *b;
            Blk *out;
            out = NULL;
            for (b = cur_env; b && b != l->blk && b->proc == cur_proc; b = b->up)
                if (b->onslot >= 0) out = b;
            if (b == l->blk && out)
                call1("pli_blk_exit", hi_emit(HI_LOAD, TY_INT, out->onslot, -1, 0, NULL));
        }
        goto_blk(label_blk(l));
        dead_blk();
        return;
    }
    case S_ON:
        w_on(s);
        return;
    case S_REVERT:
        w_revert(s);
        return;
    case S_SIGNAL:
        w_signal(s);
        return;
    case S_DISPLAY:
        w_display(s);
        return;
    case S_OPEN:
    case S_CLOSE:
        w_open(s);
        return;
    case S_FORMAT:
        return;     /* a format constant: executed only through R */
    case S_READ:
    case S_WRITE:
    case S_REWRITE:
    case S_DELETE:
        w_record(s);
        return;
    case S_DELAY: {
        /* IBM's DELAY(n) (GC28-8201-4 Section J): n converted to an
         * integer, execution suspended n milliseconds -- the one task
         * here, by the run time's pli_delay */
        Val x;
        x = ex(s->x);
        wl_line = s->line;
        if (!need_arith(&x, "DELAY")) return;
        call2("pli_delay", to_int(x), iconst(pl_rtline(s->line)));
        return;
    }
    case S_UNLOCK: {
        /* one task: no record is locked by another, so UNLOCK lets go
         * of nothing; the file must be EXCLUSIVE (ERROR, 1009, as F
         * has it), implicitly opened so (GC28-8201-4) */
        int f;
        Val k;
        f = file_val(s->x, 0);
        call3("pli_rec_begin", f, iconst(4), iconst(pl_rtline(s->line)));
        k = rec_key(s->rep);
        (void)k;
        call2("pli_unlock", f, iconst(pl_rtline(s->line)));
        return;
    }
    case S_GET:
        w_get(s);
        return;
    case S_PUT:
        w_put(s);
        return;
    case S_STOP:
        call1("pli_stop", iconst(pl_rtline(s->line)));
        return;
    case S_ALLOC:
    case S_FREE:
        w_alloc(s);
        return;
    case S_LOCATE:
        w_locate(s);
        return;
    case S_ENTRY:
        /* reached in turn: on, as if it were not there */
        if (s->eblk > 0) {
            if (cur_live) goto_blk(s->eblk);
            begin_blk(s->eblk);
        }
        return;
    case S_WAIT: {
        /* IBM's WAIT(e, ...) [(n)]: until n of the events (all of them
         * without n) are complete.  An input/output event is completed
         * here first, the conditions its statement raised raised now
         * (pli_wait_mark, pli_wait_io), on both targets.  Then on MVS a WAIT on the
         * ECBs, pli370's back end (pli_s370_wait: their addresses, and
         * n or -1); SLOW-32 runs one task, so an event still incomplete
         * would never be completed: ERROR, F's ONCODE 3900 */
        int ecb[64];
        int n;
        int cnt;
        int i;
        Ast *a;
        n = 0;
        for (a = s->args; a; a = a->next) {
            if (n >= 64) { w_error("WAIT names at most 64 events here"); return; }
            ecb[n] = ev_addr(a, "WAIT");
            if (ecb[n] < 0) return;
            n++;
        }
        cnt = -1;
        if (s->x) {
            Val v;
            v = ex(s->x);
            if (!need_arith(&v, "WAIT's count")) return;
            cnt = to_int(v);
        }
        for (i = 0; i < n; i++) call1("pli_wait_mark", ecb[i]);
        call0("pli_wait_io");
#ifdef PLI_TARGET_S370
        pli_s370_wait(n, ecb, cnt);
#else
        {
            int done;
            int b[4];
            done = iconst(0);
            for (i = 0; i < n; i++) done = bin(HI_ADD, done, call1("pli_ev_completion", ecb[i]));
            b[0] = done;
            b[1] = s->x ? cnt : iconst(-1);
            b[2] = iconst(n);
            b[3] = iconst(pl_rtline(s->line));
            call_n("pli_wait_check", 4, b);
        }
#endif
        return;
    }
    case S_ITERATE: {
        /* to the END of the iterative DO group named, or the innermost
         * one: its UNTIL, then its step (full PL/I; beyond G) */
        int k;
        for (k = lv_n - 1; k >= 0; k--) {
            if (s->s) { if (has_label(lv_do[k], s->s)) break; }
            else if (lv_do[k]->op != DO_SIMPLE) break;
        }
        if (k < 0) { w_error(s->s ? "ITERATE names no DO group around it" : "ITERATE outside an iterative DO group"); return; }
        if (lv_do[k]->op == DO_SIMPLE) { w_error("ITERATE names a DO group that does not repeat"); return; }
        goto_blk(lv_next[k]);
        dead_blk();
        return;
    }
    case S_LEAVE: {
        int k;
        for (k = lv_n - 1; k >= 0; k--)
            if (!s->s || has_label(lv_do[k], s->s)) break;
        if (k < 0) { w_error(s->s ? "LEAVE names no DO group around it" : "LEAVE outside a DO group"); return; }
        goto_blk(lv_exit[k]);
        dead_blk();
        return;
    }
    default:
        w_error("a statement the walk does not know");
    }
}

/* a string overlay's class: 1 bit, 2 character (nonvarying CHARACTER
 * or PICTURE), 0 neither; a structure is 2 if every element is
 * (beyond G) */
static int str_class(Sym *s) {
    Sym *x;
    if (s->ty.k == TK_STRUCT) {
        if (s->isunion || !s->members) return 0;
        for (x = s->members; x; x = x->sib)
            if (str_class(x) != 2) return 0;
        return 2;
    }
    if (s->ty.len < 0) return 0;
    return s->ty.k == TK_BIT ? 1 : ((s->ty.k == TK_CHAR && !s->ty.var) || s->ty.k == TK_PIC) ? 2 : 0;
}

/* the first element of s that is not of string class cs (a structure's
 * members in order), or NULL */
static Sym *str_breaker(Sym *s, int cs) {
    Sym *x, *b;
    if (s->ty.k != TK_STRUCT) return str_class(s) == cs ? NULL : s;
    if (s->isunion || !s->members) return s;
    for (x = s->members; x; x = x->sib)
        if ((b = str_breaker(x, cs)) != NULL) return b;
    return NULL;
}

/* why s DEFINED on bs is neither simple defining nor a string overlay,
 * and what to write instead, at s's DECLARE, once */
static void defined_refused(Sym *s, Sym *bs, int nb) {
    char m[600];
    char why[200];
    char tn[80];
    int cs;
    Sym *b;
    if (s->defbad) return;
    s->defbad = 1;
    cs = str_class(bs) ? str_class(bs) : 2;
    if (str_class(s) && str_class(bs) && str_class(s) != str_class(bs)) {
        snprintf(why, sizeof why, "it is %s data and %s %s, the overlay one class on both sides",
                 str_class(s) == 1 ? "BIT" : "CHARACTER", bs->name, str_class(bs) == 1 ? "BIT" : "CHARACTER");
    } else if ((b = str_breaker(s, cs)) != NULL) {
        ty_name(b->ty, tn);
        if (b->ty.k == TK_STRUCT) strcpy(tn, b->isunion ? "a UNION" : "an empty structure");
        else if (b->ty.k == TK_CHAR && b->ty.var) strcpy(tn, "CHARACTER VARYING");
        snprintf(why, sizeof why, "%s%s is %s", b == s ? "" : b->name, b == s ? "it" : "", tn);
    } else if ((b = str_breaker(bs, str_class(s))) != NULL) {
        ty_name(b->ty, tn);
        if (b->ty.k == TK_STRUCT) strcpy(tn, b->isunion ? "a UNION" : "a structure not of strings");
        snprintf(why, sizeof why, "%s is %s", b->name, tn);
    } else {
        /* longer than its base: no other view of the base holds it */
        snprintf(m, sizeof m,
                 "%s DEFINED(%s): a string overlay is no longer than its base, and %s is %d bytes, %s only %d "
                 "(G App. D.5.2)", s->name, bs->name, s->name, sym_bytes(s), bs->name, nb);
        pl_error_at(s->line, m);
        return;
    }
    snprintf(m, sizeof m,
             "%s DEFINED(%s): a variable is DEFINED on one described alike, or as a string overlay of "
             "CHARACTER (or BIT) data only, no longer than its base, and %s (G App. D.5.2); to view %s's "
             "storage another way, declare %s BASED(ADDR(%s))",
             s->name, bs->name, why, bs->name, s->name, bs->name);
    pl_error_at(s->line, m);
}

/* a DEFINED variable checked as its procedure is lowered, used or not
 * (PL/I (F) refuses it at the DECLARE, IEM0152I): simple defining or a
 * string overlay; what defined_addr says of a base DEFINED or BASED,
 * or of POSITION, it says at a use */
static void defined_check(Sym *s) {
    Ast *r;
    Sym *bs;
    Blk *save;
    int simple, nb;
    r = s->at ? s->at->defref : NULL;
    if (!r || s->at->pos || s->defbad) return;
    if (def_corr(s) || s->defbad) return;       /* correspondence: its own rules */
    save = cur_env;
    cur_env = s->blk;
    resolve_quiet = 1;
    bs = resolve(r);
    resolve_quiet = 0;
    cur_env = save;
    if (!bs || major_of(bs)->sc == SC_DEFINED || major_of(bs)->sc == SC_BASED) return;
    if (major_of(bs)->adyn) {
        char m[200];
        sprintf(m, "%s DEFINED(%s): a base in a structure with extents by expressions is not yet taken", s->name, bs->name);
        pl_error_at(s->line, m);
        s->defbad = 1;
        return;
    }
    simple = s->ty.k == TK_STRUCT ? (bs->ty.k == TK_STRUCT && struct_same(s, bs)) : same_type(s->ty, bs->ty);
    if (simple && s->ndim != (r->hasargs ? 0 : bs->ndim)) simple = 0;
    nb = r->hasargs ? (bs->ty.k == TK_STRUCT ? bs->size : ty_bytes(bs->ty)) : sym_bytes(bs);
    if (!simple && !(str_class(s) && str_class(s) == str_class(bs) && sym_bytes(s) <= nb))
        defined_refused(s, bs, nb);
}

/* the largest i of an iSUB in e, 0 if it has none */
static int has_isub(Ast *e) {
    int m;
    int k;
    m = 0;
    for (; e; e = e->next) {
        if (e->k == E_ISUB && e->op > m) m = e->op;
        if ((k = has_isub(e->x)) > m) m = k;
        if ((k = has_isub(e->y)) > m) m = k;
        if ((k = has_isub(e->args)) > m) m = k;
        if (e->k == E_REF && (k = has_isub(e->z)) > m) m = k;
    }
    return m;
}

/* Correspondence defining (GC28-8201-4 Section I): s an array, element
 * by element the base's -- with iSUB in the base's subscripts, the
 * element they give with iSUB the defined element's i-th subscript;
 * or an array of as many dimensions, unsubscripted, no POSITION: the
 * element of the same subscripts.  Where that is the same storage as
 * laid one over the other -- the same attributes and bounds -- it is
 * the simple defining defined_addr has.  The elements alike but for
 * a string's length, the defined's no longer. */
static int def_corr(Sym *s) {
    Ast *r;
    Sym *bs;
    Blk *save;
    char m[300];
    int d;
    PTy a, b;
    if (s->corr) return s->corr == 2;
    s->corr = 1;
    r = s->at ? s->at->defref : NULL;
    if (!r || s->at->pos || !s->ndim || s->ty.k == TK_STRUCT) return 0;
    save = cur_env;
    cur_env = s->blk;
    resolve_quiet = 1;
    bs = resolve(r);
    resolve_quiet = 0;
    cur_env = save;
    if (!bs || bs->ty.k == TK_STRUCT || major_of(bs)->sc == SC_DEFINED || major_of(bs)->sc == SC_BASED) return 0;
    if ((d = has_isub(r->args)) > 0) {
        Ast *c;
        int ns;
        if (d > s->ndim) {
            snprintf(m, sizeof m, "%s DEFINED %s: %dSUB, and %s has %d dimension%s (GC28-8201-4 Section I)",
                     s->name, bs->name, d, s->name, s->ndim, s->ndim == 1 ? "" : "s");
            pl_error_at(s->line, m);
            s->defbad = 1;
            return 0;
        }
        ns = 0;
        for (c = r; c; c = c->z) ns += nargs_of(c);
        if (ns != path_dims(bs)) {
            snprintf(m, sizeof m, "%s DEFINED %s: a subscript for each of %s's %d dimension%s (GC28-8201-4 Section I)",
                     s->name, bs->name, bs->name, path_dims(bs), path_dims(bs) == 1 ? "" : "s");
            pl_error_at(s->line, m);
            s->defbad = 1;
            return 0;
        }
    } else {
        if (r->hasargs || path_dims(bs) != s->ndim || bs->parent) return 0;
        if (same_type(s->ty, bs->ty) && !s->dyn && !bs->dyn) {
            for (d = 0; d < s->ndim; d++)
                if (s->lo[d] != bs->lo[d] || s->ext[d] != bs->ext[d]) break;
            if (d == s->ndim) return 0;     /* simple defining */
        }
    }
    a = s->ty;
    b = bs->ty;
    if ((a.k == TK_CHAR || a.k == TK_BIT) && a.k == b.k && !a.var && !b.var && a.len >= 0 && b.len >= 0) {
        if (a.len > b.len) {
            snprintf(m, sizeof m, "%s DEFINED %s: an element is no longer than the base's (GC28-8201-4 Section I)", s->name, bs->name);
            pl_error_at(s->line, m);
            s->defbad = 1;
            return 0;
        }
    } else if (!same_type(a, b)) {
        snprintf(m, sizeof m, "%s DEFINED %s: by correspondence, the elements have the same attributes (GC28-8201-4 Section I)",
                 s->name, bs->name);
        pl_error_at(s->line, m);
        s->defbad = 1;
        return 0;
    }
    s->corr = 2;
    s->defbad = 1;          /* defined_check's overlay rules are not these */
    return 1;
}

/* the address of s(subs), s correspondence-defined: its base's element */
static int corr_addr(Sym *s, Ast **subs, int nsub) {
    int v[MAX_DIM];
    int sv[MAX_DIM];
    int svn;
    int d;
    int addr;
    PTy t;
    Sym *ts;
    Ast *r;
    Ast rr;
    Ast hv[MAX_DIM];
    Blk *save;
    char msg[200];
    if (nsub != s->ndim) {
        sprintf(msg, "%s has %d dimension%s; %d subscript%s given", s->name, s->ndim, s->ndim == 1 ? "" : "s",
                nsub, nsub == 1 ? "" : "s");
        w_error(msg);
        return iconst(0);
    }
    for (d = 0; d < nsub; d++) {
        Val x;
        if (subs[d]->k == E_REF && strcmp(subs[d]->s, "*") == 0) {
            w_error("cross-sections are not Subset G here (G App. D.7.2 item 11)");
            return iconst(0);
        }
        x = ex(subs[d]);
        if (!need_arith(&x, "a subscript")) return iconst(0);
        v[d] = to_int(x);
        if (cond_enabled(C_SUBSCRIPTRANGE))
            raise_if(bin(HI_XOR, bin(HI_SLTU, bin(HI_SUB, v[d], dim_lo(s, d)), dim_ext(s, d)), iconst(1)),
                     C_SUBSCRIPTRANGE, 520);
    }
    r = s->at->defref;
    if (!r->hasargs) {
        /* the same subscripts */
        rr = *r;
        rr.z = NULL;
        rr.args = NULL;
        rr.hasargs = 1;
        for (d = 0; d < nsub; d++) {
            memset(&hv[d], 0, sizeof(Ast));
            hv[d].k = E_HV;
            hv[d].line = r->line;
            hv[d].len = v[d];
            hv[d].next = d + 1 < nsub ? &hv[d + 1] : NULL;
        }
        rr.args = &hv[0];
        r = &rr;
    }
    svn = isub_n;
    for (d = 0; d < svn; d++) sv[d] = isub_v[d];
    for (d = 0; d < nsub; d++) isub_v[d] = v[d];
    isub_n = nsub;
    save = cur_env;
    cur_env = s->blk;
    if (!ref_addr(r, &addr, &t, &ts)) addr = iconst(0);
    cur_env = save;
    isub_n = svn;
    for (d = 0; d < svn; d++) isub_v[d] = sv[d];
    return addr;
}

/* DEFINED (G 4.x; App. D.5.2): the base reference's address, read in
 * the declaring block each time; the two described alike (simple
 * defining), or both nonvarying strings of a kind and the defined one
 * no longer (string overlay defining) */
static int defined_addr(Sym *s) {
    Blk *save;
    Ast *r;
    Sym *bs;
    int addr;
    PTy t;
    char m[200];
    r = s->at ? s->at->defref : NULL;
    if (!r) { w_error("DEFINED needs a base reference"); return iconst(0); }
    save = cur_env;
    cur_env = s->blk;
    /* a <base-item> is neither DEFINED nor BASED (G A14), which also
     * keeps a cycle of DEFINED names from being followed forever */
    bs = resolve(r);
    if (bs && (major_of(bs)->sc == SC_DEFINED || major_of(bs)->sc == SC_BASED)) {
        cur_env = save;
        sprintf(m, "%s DEFINED %s: the base is %s, which a base may not be (G A14)", s->name, bs->name,
                major_of(bs)->sc == SC_DEFINED ? "DEFINED" : is_ctl(major_of(bs)) ? "CONTROLLED" : "BASED");
        w_error(m);
        return iconst(0);
    }
    if (bs && major_of(bs)->adyn) {
        cur_env = save;
        if (!s->defbad) {
            sprintf(m, "%s DEFINED %s: a base in a structure with extents by expressions is not yet taken", s->name, bs->name);
            w_error(m);
        }
        return iconst(0);
    }
    bs = NULL;
    addr = -1;
    if ((bs = whole_struct(r)) != NULL || (bs = whole_array(r)) != NULL) addr = base_addr(bs);
    else if (!ref_addr(r, &addr, &t, &bs)) addr = -1;
    cur_env = save;
    if (addr < 0 || !bs) { w_error("DEFINED's base is a variable"); return iconst(0); }
    {
        int simple;
        int overlay;
        simple = s->ty.k == TK_STRUCT ? (bs->ty.k == TK_STRUCT && struct_same(s, bs)) : same_type(s->ty, bs->ty);
        if (simple && s->ndim != (r->hasargs ? 0 : bs->ndim)) simple = 0;
        int cs;
        int nb;
        /* the same string class (G 7.7.1.2): bit, or character -- a
         * nonvarying CHARACTER or a PICTURE; beyond G (IBM's), a
         * structure of character strings either side */
        cs = str_class(s);
        nb = r->hasargs ? (bs->ty.k == TK_STRUCT ? bs->size : ty_bytes(bs->ty)) : sym_bytes(bs);
        overlay = cs && cs == str_class(bs) && sym_bytes(s) <= nb;
        if (s->at->pos) {
            /* POSITION (IBM's): overlay from the e-th character or bit
             * of the base, e evaluated at each reference, from 1 to
             * N(base) - N(defined) + 1 */
            int p;
            int room;
            if (!overlay) {
                sprintf(m, "%s DEFINED %s POSITION: both strings of one class, the defined no longer (SC26-3114 \"POSITION\")", s->name, bs->name);
                w_error(m);
                return addr;
            }
            if (cs == 1 && (s->ndim || bs->ndim)) {
                w_error("POSITION in a bit string overlay of an array is not taken");
                return addr;
            }
            room = cs == 1 ? bs->ty.len - s->ty.len + 1 : nb - sym_bytes(s) + 1;
            save = cur_env;
            cur_env = s->blk;
            p = to_int(ex(s->at->pos));
            cur_env = save;
            if (h_kind[p] == HI_ICONST) {
                int k;
                k = h_val[p];
                if (k < 1 || k > room) {
                    sprintf(m, "%s POSITION(%d) is outside %s: 1 to %d", s->name, k, bs->name, room);
                    w_error(m);
                    return addr;
                }
                if (cs == 1 && (k - 1) % 8 != 0) {
                    sprintf(m, "%s POSITION(%d): a bit overlay begins at a byte's first bit here (1, 9, 17, ...)", s->name, k);
                    w_error(m);
                    return addr;
                }
                return addi(addr, cs == 1 ? (k - 1) / 8 : k - 1);
            }
            if (cs == 1) { w_error("POSITION in a bit string overlay is a constant here"); return addr; }
            /* outside the base at run time: ERROR, ONCODE 3 */
            raise_if(bin(HI_SEQ, bin(HI_SLTU, addi(p, -1), iconst(room)), iconst(0)), C_ERROR, 3);
            return bin(HI_ADD, addr, addi(p, -1));
        }
        if (!simple && !overlay) defined_refused(s, bs, nb);
    }
    return addr;
}

/* --- the procedure's entry ------------------------------------------ */

/* a variable kept in the up-level area by reference: its address, its
 * bounds, its length (G 4.x; the layout uplevel_layout made) */
static void up_store(Sym *s) {
    int d;
    hi_emit(HI_STORE, TY_INT, addi(cur_up, s->upoff), s->addr, 0, NULL);
    if (is_ctl(s)) return;     /* its anchor's address alone */
    for (d = 0; s->dyn && d < s->ndim; d++) {
        hi_emit(HI_STORE, TY_INT, addi(cur_up, s->upoff + 4 + 8 * d), s->lov[d], 0, NULL);
        hi_emit(HI_STORE, TY_INT, addi(cur_up, s->upoff + 8 + 8 * d), s->extv[d], 0, NULL);
    }
    if (len_dyn(s))
        hi_emit(HI_STORE, TY_INT, addi(cur_up, s->upoff + 4 + (s->dyn ? 8 * s->ndim : 0)), s->lenv, 0, NULL);
}

/* An AUTOMATIC with extents known at run time, as its block is
 * entered: bounds and length evaluated, in declaration order, and its
 * storage taken from the stack (the procedure's end, or its BEGIN
 * block's, gives it back). */
static void dyn_var(Sym *s) {
    int d;
    int bytes;
    int sp;
    wl_line = s->line;
    for (d = 0; s->dyn && d < s->ndim; d++) {
        int lo;
        int hi;
        lo = s->lox[d] ? to_int(ex(s->lox[d])) : iconst(1);
        hi = to_int(ex(s->hix[d]));
        s->lov[d] = lo;
        /* an upper bound below the lower: no elements */
        s->extv[d] = addi(bin(HI_SUB, hi, lo), 1);
        s->extv[d] = bin(HI_AND, s->extv[d], bin(HI_XOR, bin(HI_SRA, s->extv[d], iconst(31)), iconst(-1)));
    }
    if (s->dynlen) {
        int n;
        n = to_int(ex(s->lenx));
        /* a negative length is 0 (G 4.x) */
        s->lenv = bin(HI_AND, n, bin(HI_XOR, bin(HI_SRA, n, iconst(31)), iconst(-1)));
    }
    bytes = addi(vmul(nelem_v(s), elem_bytes_v(s)), str_pad(s));
    sp = hi_emit(HI_GETSP, TY_INT, -1, -1, 0, NULL);
    sp = bin(HI_SUB, sp, bin(HI_AND, addi(bytes, 7), iconst(-8)));
    hi_emit(HI_SETSP, TY_INT, sp, -1, 0, NULL);
    s->addr = addi(sp, str_pad(s));
    if (s->upoff) up_store(s);
}

/* an adyn structure's extents, s's and its members', in order */
static void adyn_extents(Sym *s) {
    Sym *m;
    int d;
    sym_fresh(s);
    wl_line = s->line;
    for (d = 0; s->dyn && d < s->ndim; d++) {
        int lo;
        lo = s->lox[d] ? to_int(ex(s->lox[d])) : iconst(s->lo[d]);
        s->lov[d] = lo;
        s->extv[d] = s->hix[d] ? vnonneg(addi(bin(HI_SUB, to_int(ex(s->hix[d])), lo), 1)) : iconst(s->ext[d]);
    }
    if (s->dynlen) s->lenv = vnonneg(to_int(ex(s->lenx)));
    for (m = s->members; m; m = m->sib) adyn_extents(m);
}

/* the bytes of one element of s, its members' offsets and elements'
 * bytes found on the way: each member at its alignment, in order (as
 * a structure with REFER is laid out; GC28-8201-4 Section K maps one
 * with adjustable extents at run time too) */
static int adyn_lay(Sym *s) {
    Sym *m;
    int cur;
    cur = iconst(0);
    for (m = s->members; m; m = m->sib) {
        int esz;
        cur = valign(cur, m->align);
        m->offv = cur;
        m->laygen = fn_gen;
        if (m->ty.k == TK_STRUCT) m->eszv = esz = adyn_lay(m);
        else esz = elem_bytes_v(m);
        cur = vadd(cur, vmul(esz, nelem_v(m)));
    }
    return valign(cur, s->align);
}

/* its extents to the up-level area, from offset *k on (adyn_load's) */
static void adyn_up(Sym *s, int *k) {
    Sym *m;
    int d;
    for (d = 0; s->dyn && d < s->ndim; d++) {
        hi_emit(HI_STORE, TY_INT, addi(cur_up, *k), s->lov[d], 0, NULL);
        hi_emit(HI_STORE, TY_INT, addi(cur_up, *k + 4), s->extv[d], 0, NULL);
        *k += 8;
    }
    if (s->dynlen) { hi_emit(HI_STORE, TY_INT, addi(cur_up, *k), s->lenv, 0, NULL); *k += 4; }
    for (m = s->members; m; m = m->sib) adyn_up(m, k);
}

/* An AUTOMATIC structure with extents by expressions, as its block is
 * entered: the extents evaluated, in order, the layout found, the
 * storage taken from the stack and zeroed (a VARYING member's length
 * 0, an EVENT incomplete; the padding the same bytes each run) */
static void adyn_var(Sym *s) {
    int bytes;
    int sp;
    adyn_extents(s);
    s->laygen = fn_gen;
    s->eszv = adyn_lay(s);
    bytes = vmul(nelem_v(s), s->eszv);
    sp = hi_emit(HI_GETSP, TY_INT, -1, -1, 0, NULL);
    sp = bin(HI_SUB, sp, bin(HI_AND, addi(bytes, 7), iconst(-8)));
    hi_emit(HI_SETSP, TY_INT, sp, -1, 0, NULL);
    s->addr = sp;
    call3("pli_fill", sp, bytes, iconst(0));
    if (s->upoff) {
        int k;
        k = s->upoff + 4;
        hi_emit(HI_STORE, TY_INT, addi(cur_up, s->upoff), sp, 0, NULL);
        adyn_up(s, &k);
    }
}

/* Every AUTOMATIC variable of the procedure, its BEGIN blocks' too, in
 * the entry block, where its address dominates every use. */
static void frame_vars(Blk *b) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (s->kind == SK_VAR && s->sc == SC_AUTO) {
            sym_fresh(s);
            if (s->dyn || s->dynlen || s->adyn) continue;          /* on block entry */
            if (s->upoff) { s->addr = addi(cur_up, s->upoff); continue; }
            s->addr = auto_alloc(s);
        }
}

static void frame_begins(Ast *list) {
    for (; list; list = list->next) {
        switch (list->k) {
        case S_BEGIN: frame_vars(list->blk); frame_begins(list->body); break;
        case S_DO: case S_SELECT: frame_begins(list->body); if (list->els) frame_begins(list->els); break;
        case S_WHEN: frame_begins(list->y); break;
        case S_IF: frame_begins(list->y); if (list->els) frame_begins(list->els); break;
        default: break;
        }
    }
}

/* A function returning FIXED DECIMAL, CHARACTER or BIT(n) gets its
 * result's address as a hidden first argument: the value does not fit
 * a register.  The caller's temporary has the declared type. */
static int ret_star(PTy t) {
    return (t.k == TK_CHAR || t.k == TK_BIT) && t.len < 0;
}

/* RETURNS of a type not arithmetic nor a string -- POINTER, OFFSET,
 * LABEL, ENTRY, FILE, AREA, PICTURE (any data attributes, G CH62):
 * through the hidden result, as FIXED DECIMAL */
static int ret_other(PTy t) {
    return t.cx || t.k == TK_PTR || t.k == TK_OFFSET || t.k == TK_LABEL || t.k == TK_ENTRY ||
           t.k == TK_FILE || t.k == TK_AREA || t.k == TK_PIC;
}

static int ret_hidden(Ast *proc) {
    PTy t;
    if (!proc->ret) return 0;
    t = attr_type(proc->ret, proc->lbl[0], proc->line);
    return t.k == TK_FIXDEC || t.k == TK_CHAR || (t.k == TK_BIT && t.len != 1) || ret_other(t);
}

static int proc_params(Ast *proc) {
    int i;
    int slot;
    Sym *s;
    Ast *a;
    slot = 0;
    ret_addr = -1;
    cur_link = -1;
    cur_entry = -1;
    if (proc->eidx) {
        /* a body (lower_entry_stub calls it): the result's place, the
         * static link of an internal one, the entry's number, then
         * every entry's parameters, each once */
        ret_addr = hi_emit(HI_PARAM, TY_INT, -1, -1, 0, NULL);
        slot = 1;
        if (proc_parent(proc)) {
            cur_link = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
            slot = slot + 1;
        }
        cur_entry = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
        slot = slot + 1;
        for (i = 0; i < proc->blk->nuparm; i++) {
            s = param_sym(proc->blk, i);
            if (!s) continue;
            sym_fresh(s);
            s->addr = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
            slot = slot + 1;
            if (s->dimstar) {
                int d;
                for (d = 0; d < s->ndim; d++) {
                    s->lov[d] = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
                    s->extv[d] = hi_emit(HI_PARAM, TY_INT, -1, -1, slot + 1, NULL);
                    slot = slot + 2;
                }
            }
            if (len_dyn(s) && !is_ctl(s)) {
                s->lenv = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
                slot = slot + 1;
            }
        }
        return slot;
    }
    if (ret_hidden(proc)) {
        ret_addr = hi_emit(HI_PARAM, TY_INT, -1, -1, 0, NULL);
        slot = 1;
    }
    if (proc_parent(proc)) {
        /* the static link: the area of the procedure this one is in */
        cur_link = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
        slot = slot + 1;
    }
    i = 0;
    for (a = proc->args; a; a = a->next, i++) {
        s = param_sym(proc->blk, i);
        if (!s) continue;
        sym_fresh(s);
        s->addr = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
        slot = slot + 1;
        if (s->dimstar) {
            /* (*) bounds: each dimension's lower bound and extent */
            int d;
            for (d = 0; d < s->ndim; d++) {
                s->lov[d] = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
                s->extv[d] = hi_emit(HI_PARAM, TY_INT, -1, -1, slot + 1, NULL);
                slot = slot + 2;
            }
        }
        if (len_dyn(s) && !is_ctl(s)) {
            s->lenv = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
            slot = slot + 1;
        }
    }
    return slot;
}

/* Where the n incoming words arrive (hi_abi_assign), which the
 * backend's entry sequence reads: without it the argument registers
 * are never moved to where the allocator put the parameters.  Every
 * PL/I argument word is an address or a hidden length, tag 0 -- as
 * f77_assign_params has it for Fortran. */
static void assign_params(int n) {
    int i;
    int ord;
    hl_param_room(n);
    hl_param_nflat = n;
    hl_nparams = n;
    hi_abi_assign(hl_param_tags, hl_param_nflat, hl_param_map);
    ord = 0;
    for (i = 0; i < hl_param_nflat; i++) {
        if (hl_param_map[i] < 0) { hl_param_stkord[i] = ord; ord = ord + 4; }
        else hl_param_stkord[i] = -1;
    }
}

static void lower_proc(Node *fn, Ast *proc) {
    cur_proc = proc;
    cur_env = proc->blk;
    {
        Blk *b;
        Sym *l;
        for (b = blk_all; b; b = b->allnext)
            if (b->proc == proc) {
                for (l = b->syms; l; l = l->next)
                    if (l->sc == SC_DEFINED && !l->parent) defined_check(l);
                if (b->chk || b->nochk) chk_validate(b);
            }
    }
    fn->nparams = proc_params(proc);
    assign_params(fn->nparams);
    cur_up = -1;
    if (proc->blk->haskids) {
        /* the up-level area: the incoming link at 0, then what inner
         * procedures use */
        Sym *s;
        Ast *a;
        int i;
        cur_up = frame_alloc(proc->blk->upsize, 8);
        hi_emit(HI_STORE, TY_INT, cur_up, cur_link >= 0 ? cur_link : iconst(0), 0, NULL);
        i = 0;
        for (a = proc->args; a; a = a->next, i++) {
            s = param_sym(proc->blk, i);
            if (!s || !s->upoff) continue;
            up_store(s);
        }
    }
    frame_vars(proc->blk);
    frame_begins(proc->body);
    {
        /* serials: the procedure's, and each BEGIN block's that
         * executes ON (set as it is entered) */
        Blk *b;
        for (b = blk_all; b; b = b->allnext)
            if (b->proc == proc && b != proc->blk) b->onslot = b->has_on ? frame_alloc(4, 4) : -1;
        proc->blk->onslot = -1;
        if (need_ser(proc)) {
            proc->blk->onslot = frame_alloc(4, 4);
            hi_emit(HI_STORE, TY_INT, proc->blk->onslot, call0("pli_blk_enter"), 0, NULL);
        }
    }
    /* the jmp_buf's place before INITIAL, which may hold a label value
     * (its activation's jmp_buf and its number) */
    cur_jb = -1;
    if (proc->blk->njmp) {
        cur_jb = frame_alloc(84, 4);          /* jmp_buf: 21 words */
        if (cur_up >= 0) hi_emit(HI_STORE, TY_INT, addi(cur_up, proc->blk->jboff), cur_jb, 0, NULL);
    }
    block_init(proc->blk);
    if (proc->blk->njmp) {
        /* labels reached by longjmp: setjmp here, after INITIAL; a
         * nonzero return is a label's number, and control goes there */
        int r;
        int bgo;
        Blk *b;
        r = call1("setjmp", cur_jb);
        bgo = hir_new_block();
        {
            int bdisp;
            bdisp = hir_new_block();
            hi_emit(HI_BRC, TY_VOID, r, bdisp, bgo, NULL);
            begin_blk(bdisp);
        }
        for (b = blk_all; b; b = b->allnext) {
            Sym *l;
            if (b->proc != proc) continue;
            for (l = b->syms; l; l = l->next)
                if (l->kind == SK_LABEL && l->lidx) {
                    /* landed: the activations after the label's block's
                     * are gone, and their ON-units with them */
                    int bnext;
                    int bland;
                    Blk *save;
                    bnext = hir_new_block();
                    bland = hir_new_block();
                    hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, r, iconst(l->lidx)), bland, bnext, NULL);
                    begin_blk(bland);
                    save = cur_env;
                    cur_env = l->blk;
                    call1("pli_blk_resume", ser_of(l->blk));
                    cur_env = save;
                    goto_blk(label_blk(l));
                    begin_blk(bnext);
                }
        }
        hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
        begin_blk(bgo);
    }
    if (proc->eidx) {
        /* a body: on at the ENTRY statement of the entry called */
        Ast *e;
        for (e = proc->body; e; e = e->next)
            if (e->k == S_ENTRY) {
                int bnext;
                e->eblk = hir_new_block();
                bnext = hir_new_block();
                hi_emit(HI_BRC, TY_VOID, bin(HI_SEQ, cur_entry, iconst(e->eidx)), e->eblk, bnext, NULL);
                begin_blk(bnext);
            }
    }
    w_stmts(proc->body);
    if (cur_live) {
        wl_line = proc->line;
        if (proc->ret && !proc->eidx) {
            /* the END of a function reached: ERROR (G 6.x) */
            call1("pli_no_return", iconst(pl_rtline(proc->line)));
        }
        proc_exit();
        hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
        cur_live = 0;
    }
}

/* An entry's stub: the procedure its callers see, sig (an ENTRY's
 * shape, or the procedure itself for its own name).  Its words go to
 * the body in the body's places, 0 for a parameter it lacks; a result
 * comes back in the caller's place, or in the stub's, and is returned
 * as a procedure returns it. */
static void lower_entry_stub(Node *fn, Ast *sig, Ast *proc) {
    int prm[256];
    int out[256];
    int n;
    int no;
    int i;
    int rbuf;
    int first;
    PTy rt;
    Ast *a;
    cur_proc = sig;
    cur_env = sig->blk;
    memset(&rt, 0, sizeof(rt));
    n = param_words(sig);
    if (n > 256 || 3 + param_words(proc) > 256) { w_error("too many parameters for an entry"); return; }
    fn->nparams = n;
    assign_params(n);
    for (i = 0; i < n; i++) prm[i] = hi_emit(HI_PARAM, TY_INT, -1, -1, i, NULL);
    rbuf = iconst(0);
    if (sig->ret) {
        rt = attr_type(sig->ret, sig->lbl[0], sig->line);
        rbuf = ret_hidden(sig) ? prm[0] : frame_alloc(8, 8);
    }
    first = ret_hidden(sig) ? 1 : 0;
    no = 0;
    out[no++] = rbuf;
    if (proc_parent(sig)) out[no++] = prm[first++];     /* the static link */
    out[no++] = iconst(sig == proc ? 0 : sig->eidx);
    for (i = 0; i < proc->blk->nuparm; i++) {
        Sym *u;
        int at;
        int slot;
        int j;
        int w;
        u = param_sym(proc->blk, i);
        w = param_nwords(u);
        at = -1;
        slot = first;
        for (j = 0, a = sig->args; a; a = a->next, j++) {
            if (u && strcmp(a->s, u->name) == 0) { at = slot; break; }
            slot = slot + param_nwords(param_sym(sig->blk, j));
        }
        for (j = 0; j < w; j++) out[no++] = at >= 0 ? prm[at + j] : iconst(0);
    }
    call_n(body_link(proc), no, out);
    if (sig->ret && !ret_hidden(sig)) {
        Val x;
        x = load_at(rbuf, rt, NULL);
        if (ty_float(rt)) hi_emit(HI_RET, 0, x.v, flt_long(rt) ? x.vhi : -1, 0, NULL);
        else if (rt.k == TK_BIT) hi_emit(HI_RET, 0, bit_reg(x), -1, 0, NULL);
        else hi_emit(HI_RET, 0, x.v, -1, 0, NULL);
    } else hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    cur_live = 0;
}

/* the C entry, main(argc, argv): start the run time, the MAIN
 * procedure, finish.  A MAIN procedure's one parameter, CHARACTER(n)
 * VARYING or CHARACTER(*) VARYING (pli.c has checked), is IBM's PARM:
 * here the arguments, joined by blanks, at most n of them (libpli's
 * pli_main_parm); a (*) one is given its length as its maximum. */
static void lower_main_stub(Node *fn) {
    int av[3];
    int out[2];
    int no;
    fn->nparams = 2;
    assign_params(2);
    av[0] = hi_emit(HI_PARAM, TY_INT, -1, -1, 0, NULL);
    av[1] = hi_emit(HI_PARAM, TY_INT, -1, -1, 1, NULL);
    call0("pli_start");
    no = 0;
    if (pl_main->args) {
        Sym *s;
        s = param_sym(pl_main->blk, 0);
        av[2] = iconst(s->ty.len);
        out[no++] = call_n("pli_main_parm", 3, av);
        if (len_dyn(s)) out[no++] = call0("pli_main_parm_len");
    }
    call_n(pl_main->blk->link, no, out);
    call0("pli_finish");
    /* the exit status: the return code PLIRETC set, 0 if none */
    hi_emit(HI_RET, TY_INT, call0("pli_retv"), -1, 0, NULL);
    cur_live = 0;
}

static void hl_func(Node *fn) {
    int u;
    u = fn->unit;
    hl_cur_fn_dbg = fn->name;
    hir_reset();
    hl_nalloca = 0;
    hl_temp_stack = 0;
    frame = 8;
    frame_align = 4;
    fn_gen = fn_gen + 1;
    lv_n = 0;
    begin_blk(hir_new_block());
    if (pu_esig[u]) lower_entry_stub(fn, pu_esig[u], pu_ebody[u]);
    else if (pu_thunk[u]) lower_thunk(fn, pu_thunk[u]);
    else if (pu_ast[u]) lower_proc(fn, pu_ast[u]);
    else lower_main_stub(fn);
    if (pl_nerr > 0) {
        /* no HIR worth optimizing after an error: a bare return */
        hir_reset();
        hl_nalloca = 0;
        frame = 8;
        frame_align = 4;
        begin_blk(hir_new_block());
        hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    }
    hl_cur_blk = -1;
    fn->locals_size = frame;
    fn->bit_width = frame_align > 4 ? frame_align : 0;
}
