/* pli_stmt.h -- the attribute walk, continued: built-in functions,
 * procedure calls, statements, and the backend's entry, hl_func. */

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
    return 1;
}

static Val builtin(Ast *e, int *done) {
    Val a[3];
    char *n;
    n = e->s;
    *done = 1;
    if (strcmp(n, "MOD") == 0) {
        int k; PTy x; PTy y; PTy r; int t; int c;
        if (!bif_args(e, 2, 2, a) || !need_arith(a[0], "MOD") || !need_arith(a[1], "MOD")) return v_bad();
        k = common_k(a[0].t, a[1].t);
        x = ty_conv_fixed(a[0].t, k);
        y = ty_conv_fixed(a[1].t, k);
        memset(&r, 0, sizeof(r));
        r.k = k;
        r.p = imin(nmax(k), y.p - y.q + imax(x.q, y.q));
        r.q = imax(x.q, y.q);
        /* u - w*floor(u/w): the remainder, moved by w when it and w
         * differ in sign (G 9.5.4.49) */
        t = bin(HI_REM, a[0].v, a[1].v);
        c = bin(HI_AND, bin(HI_SNE, t, iconst(0)), bin(HI_SLT, bin(HI_XOR, t, a[1].v), iconst(0)));
        return v_arith(bin(HI_ADD, t, bin(HI_MUL, c, a[1].v)), check_dec(r));
    }
    if (strcmp(n, "ABS") == 0) {
        int m;
        if (!bif_args(e, 1, 1, a) || !need_arith(a[0], "ABS")) return v_bad();
        m = bin(HI_SRA, a[0].v, iconst(31));
        return v_arith(bin(HI_SUB, bin(HI_XOR, a[0].v, m), m), a[0].t);
    }
    if (strcmp(n, "MAX") == 0 || strcmp(n, "MIN") == 0) {
        int k; PTy x; PTy y; PTy r; int c; int m;
        if (!bif_args(e, 2, 2, a) || !need_arith(a[0], n) || !need_arith(a[1], n)) return v_bad();
        k = common_k(a[0].t, a[1].t);
        x = ty_conv_fixed(a[0].t, k);
        y = ty_conv_fixed(a[1].t, k);
        memset(&r, 0, sizeof(r));
        r.k = k;
        r.p = imin(nmax(k), imax(x.p - x.q, y.p - y.q) + imax(x.q, y.q));
        r.q = imax(x.q, y.q);
        c = bin(n[1] == 'A' ? HI_SGT : HI_SLT, a[0].v, a[1].v);
        m = hi_emit(HI_NEG, TY_INT, c, -1, 0, NULL);
        return v_arith(bin(HI_OR, bin(HI_AND, a[0].v, m), bin(HI_AND, a[1].v, bin(HI_XOR, m, iconst(-1)))),
                       check_dec(r));
    }
    if (strcmp(n, "SIGN") == 0) {
        if (!bif_args(e, 1, 1, a) || !need_arith(a[0], "SIGN")) return v_bad();
        return v_arith(bin(HI_SUB, bin(HI_SGT, a[0].v, iconst(0)), bin(HI_SLT, a[0].v, iconst(0))),
                       ty_fixbin(INT_P));
    }
    if (strcmp(n, "LENGTH") == 0) {
        if (!bif_args(e, 1, 1, a)) return v_bad();
        if (a[0].t.k != TK_CHAR) { w_error("LENGTH of a BIT string is not yet taken (P2)"); return v_bad(); }
        return v_arith(a[0].len, ty_fixbin(INT_P));
    }
    if (strcmp(n, "SUBSTR") == 0) {
        Val r;
        if (!bif_args(e, 2, 3, a)) return v_bad();
        if (a[0].t.k != TK_CHAR) { w_error("SUBSTR of a BIT string is not yet taken (P2)"); return v_bad(); }
        if (!need_arith(a[1], "SUBSTR") || (nargs_of(e) == 3 && !need_arith(a[2], "SUBSTR"))) return v_bad();
        memset(&r, 0, sizeof(r));
        r.v = bin(HI_ADD, a[0].v, bin(HI_SUB, a[1].v, iconst(1)));
        if (nargs_of(e) == 3) r.len = a[2].v;
        else r.len = bin(HI_ADD, bin(HI_SUB, a[0].len, a[1].v), iconst(1));
        r.t = ty_char(a[0].t.len, 1);
        if (nargs_of(e) == 3 && h_kind[a[2].v] == HI_ICONST) { r.t.len = h_val[a[2].v]; r.t.var = 0; }
        return r;
    }
    if (strcmp(n, "INDEX") == 0) {
        if (!bif_args(e, 2, 2, a)) return v_bad();
        if (a[0].t.k != TK_CHAR || a[1].t.k != TK_CHAR) { w_error("INDEX of BIT strings is not yet taken (P2)"); return v_bad(); }
        return v_arith(call4("pli_index", a[0].v, a[0].len, a[1].v, a[1].len), ty_fixbin(INT_P));
    }
    *done = 0;
    return v_bad();
}

/* --- procedure calls ------------------------------------------------ */

/* the type a RETURNS (or any attribute set) gives */
static PTy attr_type(Attr *at, char *who, int line) {
    Sym t;
    memset(&t, 0, sizeof(t));
    t.name = who;
    t.pidx = -1;
    sym_type(&t, at, line);
    return t.ty;
}

static Sym *param_sym(Blk *b, int i) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (s->pidx == i) return s;
    return NULL;
}

static int same_type(PTy a, PTy b) {
    if (a.k != b.k) return 0;
    if (a.k == TK_FIXBIN) return a.p == b.p;
    if (a.k == TK_FIXDEC) return a.p == b.p && a.q == b.q;
    if (a.k == TK_CHAR) return a.var == b.var && (a.len == b.len || b.len < 0);
    if (a.k == TK_BIT) return a.len == b.len;
    return 1;
}

static Val call_proc(Sym *p, Ast *ref, int want_value) {
    Ast *callee;
    Blk *cb;
    int slots[64];
    int ns;
    int i;
    Ast *a;
    int np;
    char m[200];
    Val r;
    callee = p->proc;
    cb = callee->blk;
    np = 0;
    for (a = callee->args; a; a = a->next) np = np + 1;
    if (nargs_of(ref) != np) {
        sprintf(m, "%s takes %d argument%s; %d given", p->name, np, np == 1 ? "" : "s", nargs_of(ref));
        w_error(m);
        return v_bad();
    }
    if (want_value && !callee->ret) {
        sprintf(m, "%s has no RETURNS: it is called by CALL", p->name);
        w_error(m);
        return v_bad();
    }
    ns = 0;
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
        if (ps->ndim > 0) {
            /* an array parameter: the same array, connected */
            Sym *s;
            int k;
            s = a->k == E_REF ? lookup(cur_env, a->s) : NULL;
            if (!s || s->kind != SK_VAR || a->hasargs || s->ndim != ps->ndim || !same_type(s->ty, ps->ty)) {
                sprintf(m, "argument %d of %s must be an array like parameter %s (P3 makes dummies of arrays)", i + 1, p->name, ps->name);
                w_error(m);
                slots[ns++] = iconst(0);
                continue;
            }
            for (k = 0; k < s->ndim; k++)
                if (s->lo[k] != ps->lo[k] || s->ext[k] != ps->ext[k]) {
                    sprintf(m, "argument %d of %s has other bounds than parameter %s", i + 1, p->name, ps->name);
                    w_error(m);
                    break;
                }
            slots[ns++] = sym_addr(s);
            continue;
        }
        /* by reference when the argument is a variable of the
         * parameter's type, not parenthesized; else a dummy (G 6.4.7) */
        if (a->k == E_REF && !(a->flags & 4)) {
            as = lookup(cur_env, a->s);
            if (as && as->kind == SK_VAR && (as->ndim == 0 || a->hasargs) && same_type(as->ty, ps->ty) &&
                ref_addr(a, &addr, &at, &as)) {
                slots[ns++] = addr;
                if (ps->ty.k == TK_CHAR && ps->ty.len < 0) {
                    sym_fresh(as);
                    slots[ns++] = as->ty.len < 0 ? as->lenv : iconst(as->ty.len);
                }
                continue;
            }
        }
        {
            Val x;
            x = ex(a);
            wl_line = a->line;
            if (ps->ty.k == TK_CHAR && ps->ty.len < 0) {
                if (x.t.k != TK_CHAR) {
                    if (ty_fixed(x.t)) x = to_char_val(x);
                    else { w_error("this argument to CHARACTER(*) is not yet taken (P2)"); x = v_bad(); }
                }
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
    r.v = call_n(p->link, ns, slots);
    r.len = iconst(0);
    if (callee->ret) {
        r.t = attr_type(callee->ret, p->name, callee->line);
        if (r.t.k == TK_CHAR) {
            w_error("RETURNS(CHARACTER) is not yet taken (P3)");
            return v_bad();
        }
    } else r.t = ty_fixbin(INT_P);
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

/* the return from the current procedure */
static void emit_return(int v) {
    if (v < 0) hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    else hi_emit(HI_RET, 0, v, -1, 0, NULL);
    dead_blk();
}

/* AUTOMATIC INITIAL, each time the block is entered */
static void init_auto_one(Sym *s, int idx, Ast *item, void *cx) {
    int addr;
    Val x;
    (void)cx;
    addr = addi(sym_addr(s), idx * ty_bytes(s->ty));
    x = ex(item);
    store_at(addr, s->ty, x, s);
}

static void block_init(Blk *b) {
    Sym *v[1024];
    int n;
    Sym *s;
    n = 0;
    for (s = b->syms; s && n < 1024; s = s->next) v[n++] = s;
    while (n > 0) {
        n = n - 1;
        s = v[n];
        if (s->kind != SK_VAR || s->sc != SC_AUTO) continue;
        if (s->ty.k == TK_CHAR && !s->ty.var) {
            /* nothing: an uninitialized CHARACTER is undefined */
        }
        if (s->ty.k == TK_CHAR && s->ty.var && !(s->at->has & AT_INIT)) {
            /* a VARYING string's length: 0, so it reads as '' */
            hi_emit(HI_STORE, TY_SHORT, sym_addr(s), iconst(0), 0, NULL);
        }
        if (s->at && (s->at->has & AT_INIT)) {
            wl_line = s->line;
            init_walk(s, s->at->init, 0, sym_nelem(s), init_auto_one, NULL);
        }
    }
}

static void do_test_to(int cvaddr, PTy cvt, int to, int by, int bexit) {
    int c;
    int cv;
    Val x;
    x = load_at(cvaddr, cvt, NULL);
    cv = x.v;
    if (h_kind[by] == HI_ICONST)
        c = bin(h_val[by] >= 0 ? HI_SGT : HI_SLT, cv, to);
    else {
        int up;
        up = bin(HI_SGE, by, iconst(0));
        c = bin(HI_OR, bin(HI_AND, up, bin(HI_SGT, cv, to)),
                bin(HI_AND, bin(HI_XOR, up, iconst(1)), bin(HI_SLT, cv, to)));
    }
    {
        int bgo;
        bgo = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, c, bexit, bgo, NULL);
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

static void w_do(Ast *s) {
    int bhead;
    int bexit;
    bexit = hir_new_block();
    if (lv_n >= MAX_NEST) { w_error("DO groups nest too deep"); return; }
    lv_do[lv_n] = s;
    lv_exit[lv_n] = bexit;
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
        if (s->un) { wl_line = s->line; branch_if(truth(s->un), bexit); }
        goto_blk(bhead);
        break;
    case DO_SPEC: {
        int cvaddr;
        PTy cvt;
        Sym *cs;
        Val start;
        int to;
        int by;
        wl_line = s->line;
        if (!ref_addr(s->cv, &cvaddr, &cvt, &cs)) { w_error("the control variable is no scalar variable"); break; }
        if (cvt.k != TK_FIXBIN) { w_error("a control variable other than FIXED BINARY is not yet taken (P2)"); break; }
        start = ex(s->x);
        to = -1;
        by = -1;
        if (s->y) { Val t; t = ex(s->y); if (need_arith(t, "TO")) to = t.v; }
        if (s->z) { Val b; b = ex(s->z); if (need_arith(b, "BY")) by = b.v; }
        if (s->y && by < 0) by = iconst(1);
        wl_line = s->line;
        store_at(cvaddr, cvt, start, cs);
        bhead = hir_new_block();
        goto_blk(bhead);
        begin_blk(bhead);
        if (to >= 0) do_test_to(cvaddr, cvt, to, by, bexit);
        if (s->wh) branch_unless(truth(s->wh), bexit);
        w_stmts(s->body);
        wl_line = s->line;
        if (s->un) branch_if(truth(s->un), bexit);
        if (s->rep) {
            store_at(cvaddr, cvt, ex(s->rep), cs);
            goto_blk(bhead);
        } else if (by >= 0) {
            Val cv;
            cv = load_at(cvaddr, cvt, cs);
            store_at(cvaddr, cvt, v_arith(bin(HI_ADD, cv.v, by), cvt), cs);
            goto_blk(bhead);
        }
        /* DO I = e; without TO, BY or REPEAT: once (G 6.4.4.4 Case 3.3) */
        break;
    }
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
        call1("pli_select_error", iconst(s->line));
    }
    goto_blk(bend);
    begin_blk(bend);
}

static int file_addr(Ast *f) {
    Sym *s;
    if (!f) return hi_emit(HI_GADDR, TY_INT, -1, -1, 0, "pli_sysprint");
    s = lookup(cur_env, f->s);
    if (s && s->kind != SK_FILE) { w_error("FILE( ) names no file"); return iconst(0); }
    if (strcmp(f->s, "SYSPRINT") != 0) { w_error("files other than SYSPRINT are not yet taken (P5)"); return iconst(0); }
    return hi_emit(HI_GADDR, TY_INT, -1, -1, 0, "pli_sysprint");
}

static void w_put(Ast *s) {
    int f;
    Ast *a;
    f = file_addr(s->x);
    if (s->flags & 1) call1("pli_put_page", f);
    if (s->z) {
        Val n;
        n = ex(s->z);
        if (need_arith(n, "LINE")) call2("pli_put_line", f, n.v);
    }
    if (s->flags & 2) {
        int n;
        n = iconst(1);
        if (s->y) { Val x; x = ex(s->y); if (need_arith(x, "SKIP")) n = x.v; }
        call2("pli_put_skip", f, n);
    }
    if (s->hasargs) call1("pli_put_list", f);
    for (a = s->args; a; a = a->next) {
        Val x;
        x = ex(a);
        wl_line = a->line;
        if (ty_fixed(x.t)) {
            PTy d;
            d = x.t.k == TK_FIXBIN ? ty_conv_fixed(x.t, TK_FIXDEC) : x.t;
            call4("pli_put_fixed", f, x.v, iconst(d.p), iconst(d.q));
        } else if (x.t.k == TK_CHAR) call3("pli_put_char", f, x.v, x.len);
        else if (x.t.k == TK_BIT) call2("pli_put_bit1", f, x.v);
        else w_error("this PUT LIST item is not yet taken");
    }
}

static void w_return(Ast *s) {
    if (cur_proc->ret) {
        Val x;
        PTy rt;
        if (!s->x) { w_error("RETURN in a procedure with RETURNS needs a value"); emit_return(-1); return; }
        rt = attr_type(cur_proc->ret, cur_proc->lbl[0], cur_proc->line);
        x = ex(s->x);
        wl_line = s->line;
        if (rt.k != TK_FIXBIN) { w_error("RETURNS other than FIXED BINARY is not yet taken (P2, P3)"); emit_return(-1); return; }
        if (!need_arith(x, "RETURN")) { emit_return(-1); return; }
        emit_return(narrow(x.v, rt));
        return;
    }
    if (s->x) w_error("RETURN with a value in a procedure without RETURNS");
    emit_return(-1);
}

static void w_stmt1(Ast *s);

/* the statements whose expressions are all evaluated on one path get
 * one save of sp around them */
static void w_stmt(Ast *s) {
    DynSave save;
    switch (s->k) {
    case S_ASSIGN: case S_CALL: case S_PUT:
        save = dyn_begin();
        w_stmt1(s);
        dyn_end(save);
        return;
    default:
        w_stmt1(s);
    }
}

static void w_stmt1(Ast *s) {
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
    }
    switch (s->k) {
    case S_PROC:
    case S_DECL:
    case S_NULL:
        return;
    case S_BEGIN: {
        Blk *save;
        save = cur_env;
        cur_env = s->blk;
        block_init(s->blk);
        w_stmts(s->body);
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
        if (!ref_addr(s->x, &addr, &t, &ts)) {
            if (ts && ts->kind == SK_VAR && ts->ndim > 0) w_error("assignment to a whole array is not yet taken (P2)");
            else if (ts) w_error("the target of an assignment is a variable");
            return;
        }
        x = ex(s->y);
        wl_line = s->line;
        sym_fresh(ts);
        store_at(addr, t, x, ts);
        return;
    }
    case S_CALL: {
        Sym *p;
        if (!s->x) return;
        p = lookup(cur_env, s->x->s);
        if (!p) {
            char m[160];
            sprintf(m, "%s is not declared: external procedures are not yet taken (P3)", s->x->s);
            w_error(m);
            return;
        }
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
        l = lookup(cur_env, s->x->s);
        if (!l || l->kind != SK_LABEL) { w_error("GO TO names no label"); return; }
        if (l->blk->proc != cur_proc) { w_error("GO TO out of a procedure is not yet taken (P3)"); return; }
        goto_blk(label_blk(l));
        dead_blk();
        return;
    }
    case S_PUT:
        w_put(s);
        return;
    case S_STOP:
        call0("pli_stop");
        return;
    case S_LEAVE: {
        int k;
        for (k = lv_n - 1; k >= 0; k--)
            if (!s->s || (lv_do[k]->nlbl && strcmp(lv_do[k]->lbl[0], s->s) == 0)) break;
        if (k < 0) { w_error(s->s ? "LEAVE names no DO group around it" : "LEAVE outside a DO group"); return; }
        goto_blk(lv_exit[k]);
        dead_blk();
        return;
    }
    default:
        w_error("a statement the walk does not know");
    }
}

/* --- the procedure's entry ------------------------------------------ */

/* Every AUTOMATIC variable of the procedure, its BEGIN blocks' too, in
 * the entry block, where its address dominates every use. */
static void frame_vars(Blk *b) {
    Sym *s;
    for (s = b->syms; s; s = s->next)
        if (s->kind == SK_VAR && s->sc == SC_AUTO) {
            sym_fresh(s);
            s->addr = frame_alloc(sym_bytes(s) > 0 ? sym_bytes(s) : 1, ty_align(s->ty));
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

static int proc_params(Ast *proc) {
    int i;
    int slot;
    Sym *s;
    Ast *a;
    slot = 0;
    i = 0;
    for (a = proc->args; a; a = a->next, i++) {
        s = param_sym(proc->blk, i);
        if (!s) continue;
        sym_fresh(s);
        s->addr = hi_emit(HI_PARAM, TY_INT, -1, -1, slot, NULL);
        slot = slot + 1;
        if (s->ty.k == TK_CHAR && s->ty.len < 0) {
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
    fn->nparams = proc_params(proc);
    assign_params(fn->nparams);
    frame_vars(proc->blk);
    frame_begins(proc->body);
    block_init(proc->blk);
    w_stmts(proc->body);
    if (cur_live) {
        wl_line = proc->line;
        if (proc->ret) {
            /* the END of a function reached: ERROR (G 6.x) */
            call1("pli_no_return", iconst(proc->line));
        }
        hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
        cur_live = 0;
    }
}

/* the C entry: start the run time, the MAIN procedure, finish */
static void lower_main_stub(Node *fn) {
    fn->nparams = 0;
    assign_params(0);
    call0("pli_start");
    call0(pl_main->blk->link);
    call0("pli_finish");
    hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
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
    fn_gen = fn_gen + 1;
    lv_n = 0;
    begin_blk(hir_new_block());
    if (pu_ast[u]) lower_proc(fn, pu_ast[u]);
    else lower_main_stub(fn);
    if (pl_nerr > 0) {
        /* no HIR worth optimizing after an error: a bare return */
        hir_reset();
        hl_nalloca = 0;
        frame = 8;
        begin_blk(hir_new_block());
        hi_emit(HI_RET, TY_INT, iconst(0), -1, 0, NULL);
    }
    hl_cur_blk = -1;
    fn->locals_size = frame;
}
