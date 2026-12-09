/* pli_float.h -- FLOAT in the attribute walk.
 *
 * FLOAT is the machine's (G 1.5.2 item 20): a short float, IEEE single,
 * for FLOAT BINARY(p <= 21) and FLOAT DECIMAL(p <= 6) -- S/370's short
 * hexadecimal form holds as much -- and a long one, IEEE double, past
 * them.  A short value is a TY_FLOAT HIR value; a long one two words,
 * v the low and vhi the high, as f77 carries DOUBLE PRECISION, its
 * arithmetic the __fp64_* calls the back end makes FP instructions of.
 * Arithmetic is done at the result's size; the libm functions and the
 * conversions to and from decimal are the run time's, in double.
 */

#define FLT_SHORT_BIN 21
#define FLT_SHORT_DEC 6


static int flt_long(PTy t) {
    return t.k == TK_FLTBIN ? t.p > FLT_SHORT_BIN : t.p > FLT_SHORT_DEC;
}

static PTy ty_flt(int k, int p) {
    PTy t;
    memset(&t, 0, sizeof(t));
    t.k = k;
    t.p = p;
    return t;
}

static int ty_float(PTy t) { return t.k == TK_FLTBIN || t.k == TK_FLTDEC; }
static int ty_bin(PTy t) { return t.k == TK_FIXBIN || t.k == TK_FLTBIN; }

/* the converted precision of t for a float target of base `bin`
 * (G 9.2.3.2, Figure 14) */
static PTy ty_conv_flt(PTy t, int bin) {
    int p;
    if (bin) p = ty_bin(t) ? t.p : dig_dec2bin(t.p);
    else p = ty_bin(t) ? dig_bin2dec(t.p) : t.p;
    if (bin && p > N_FLTBIN) p = N_FLTBIN;
    if (!bin && p > N_FLTDEC) p = N_FLTDEC;
    if (p < 1) p = 1;
    return ty_flt(bin ? TK_FLTBIN : TK_FLTDEC, p);
}

static Val v_flt(int lo, int hi, PTy t) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = lo;
    r.vhi = hi;
    r.t = t;
    return r;
}

/* a float constant from its source text: under PLI_FCONST_TEXT the
 * text itself, so the target converts it once (through an IEEE double
 * and then to hexadecimal would round twice -- fort370's lesson) */
static Val flt_const_text(char *text, PTy t) {
#ifdef PLI_FCONST_TEXT
    return v_flt(hi_emit(HI_FCONST, flt_long(t) ? TY_DOUBLE : TY_FLOAT, -1, -1, 0, text), -1, t);
#else
    return flt_const(strtod(text, NULL), t);
#endif
}

/* a float constant the front end makes or folds */
static Val flt_const(double d, PTy t) {
#ifdef PLI_FCONST_TEXT
    {
        char b[64];
        snprintf(b, sizeof(b), "%.17g", d);
        return v_flt(hi_emit(HI_FCONST, flt_long(t) ? TY_DOUBLE : TY_FLOAT, -1, -1, 0, pl_save(b, (int)strlen(b))),
                     -1, t);
    }
#endif
    if (flt_long(t)) {
        int w[2];
        int lo;
        memcpy(w, &d, 8);
        lo = hi_emit(HI_ICONST, TY_INT, -1, -1, w[0], NULL);
        return v_flt(lo, hi_emit(HI_ICONST, TY_INT, -1, -1, w[1], NULL), t);
    } else {
        float f;
        int bits;
        f = (float)d;
        memcpy(&bits, &f, 4);
        return v_flt(hi_emit(HI_ICONST, TY_FLOAT, -1, -1, bits, NULL), -1, t);
    }
}

/* a call whose arguments carry ABI tags (a double as an aligned pair:
 * 1, 2), returning a word or (with *hi) a double */
static int call_t(char *name, int n, int *args, int *tags, int *hi) {
    int cb;
    int r;
    int i;
    cb = h_ncarg;
    for (i = 0; i < n; i++) carg(args[i], tags[i]);
    r = hi_emit(HI_CALL, TY_INT, -1, -1, n, name);
    h_cbase[r] = cb;
#ifdef PLI_NATIVE_F64
    if (hi) { h_ty[r] = TY_DOUBLE; *hi = -1; }
#else
    if (hi) *hi = hi_emit(HI_CALLHI, TY_INT, r, -1, 0, NULL);
#endif
    return r;
}

/* a double argument for a C function: an aligned pair of words on
 * SLOW-32 (tags 1, 2), one value natively */
static void push_dbl(int *args, int *tags, int *n, int lo, int hi) {
#ifdef PLI_NATIVE_F64
    (void)hi;
    args[*n] = lo; tags[*n] = 0; *n = *n + 1;
#else
    args[*n] = lo; tags[*n] = 1; *n = *n + 1;
    args[*n] = hi; tags[*n] = 2; *n = *n + 1;
#endif
}

/* the __fp64_* pseudo-calls: plain words, no tags */
static int fp64(char *name, int n, int a, int ahi, int b, int bhi, int *hi) {
#ifdef PLI_NATIVE_F64
    (void)n; (void)ahi; (void)bhi;
    if (hi) *hi = -1;
    if (strcmp(name, "__fp64_add") == 0) return hi_emit(HI_FADD, TY_DOUBLE, a, b, 0, NULL);
    if (strcmp(name, "__fp64_sub") == 0) return hi_emit(HI_FSUB, TY_DOUBLE, a, b, 0, NULL);
    if (strcmp(name, "__fp64_mul") == 0) return hi_emit(HI_FMUL, TY_DOUBLE, a, b, 0, NULL);
    if (strcmp(name, "__fp64_div") == 0) return hi_emit(HI_FDIV, TY_DOUBLE, a, b, 0, NULL);
    if (strcmp(name, "__fp64_neg") == 0) return hi_emit(HI_FNEG, TY_DOUBLE, a, -1, 0, NULL);
    if (strcmp(name, "__fp64_eq") == 0) return hi_emit(HI_FEQ, TY_INT, a, b, 0, NULL);
    if (strcmp(name, "__fp64_lt") == 0) return hi_emit(HI_FLT, TY_INT, a, b, 0, NULL);
    if (strcmp(name, "__fp64_le") == 0) return hi_emit(HI_FLE, TY_INT, a, b, 0, NULL);
    if (strcmp(name, "__fp64_cvt_itoD") == 0) return hi_emit(HI_FCVT_ItoF, TY_DOUBLE, a, -1, 0, NULL);
    if (strcmp(name, "__fp64_cvt_ftoD") == 0) return hi_emit(HI_FCVT_FtoD, TY_DOUBLE, a, -1, 0, NULL);
    if (strcmp(name, "__fp64_cvt_DtoF") == 0) return hi_emit(HI_FCVT_DtoF, TY_FLOAT, a, -1, 0, NULL);
    if (strcmp(name, "__fp64_cvt_DtoI") == 0) return hi_emit(HI_FCVT_FtoI, TY_INT, a, -1, 0, NULL);
    w_error("internal: an fp64 operation without a native form");
    return a;
#else
    int args[4];
    int tags[4];
    args[0] = a; args[1] = ahi; args[2] = b; args[3] = bhi;
    tags[0] = tags[1] = tags[2] = tags[3] = 0;
    return call_t(name, n, args, tags, hi);
#endif
}

/* x as a double: lo, *hi */
static int flt_wide(Val x, int *hi);

/* any arithmetic value to the float type t (G 9.6.1.3) */
static Val to_flt(Val x, PTy t) {
    int lo;
    int hi;
    if (x.t.cx) x = cx_re(x);
    t.cx = 0;
    if (ty_float(x.t)) {
        if (flt_long(x.t) == flt_long(t)) { x.t = t; return x; }
        if (flt_long(t)) {
            lo = fp64("__fp64_cvt_ftoD", 1, x.v, 0, 0, 0, &hi);
            return v_flt(lo, hi, t);
        }
        lo = fp64("__fp64_cvt_DtoF", 2, x.v, x.vhi, 0, 0, NULL);
        h_ty[lo] = TY_FLOAT;
        return v_flt(lo, -1, t);
    }
    if (x.t.k == TK_FIXDEC && x.isk) {
#ifdef PLI_FCONST_TEXT
        /* its digits and scale as text, -123456789E-12: the target
         * converts it exactly, not a host double's rounding of it
         * (pli370: the compiler on MVS has HFP doubles) */
        char b[48];
        snprintf(b, sizeof(b), "%lldE%d", x.kv, -x.t.q);
        return flt_const_text(pl_save(b, (int)strlen(b)), t);
#else
        return flt_const(x.t.q < 0 ? (double)x.kv * (double)pow10ll(-x.t.q) : (double)x.kv / (double)pow10ll(x.t.q), t);
#endif
    }
    if (x.t.k == TK_FIXBIN && x.t.q) {
        /* IBM's scaled binary: the word, then times 2**-q, exactly */
        Val w;
        PTy u;
        u = x.t;
        u.q = 0;
        if (h_kind[x.v] == HI_ICONST) return flt_const(ldexp((double)h_val[x.v], -x.t.q), t);
        w = to_flt(v_arith(x.v, u), t);
        return flt_arith2(T_STAR, w, flt_const(ldexp(1.0, -x.t.q), t), t);
    }
    if (x.t.k == TK_FIXBIN) {
        if (h_kind[x.v] == HI_ICONST) return flt_const((double)h_val[x.v], t);
        if (!flt_long(t)) return v_flt(hi_emit(HI_FCVT_ItoF, TY_FLOAT, x.v, -1, 0, NULL), -1, t);
        lo = fp64("__fp64_cvt_itoD", 1, x.v, 0, 0, 0, &hi);
        return v_flt(lo, hi, t);
    }
    if (x.t.k == TK_FIXDEC) {
        int args[2];
        int tags[2];
        args[0] = dec_addr(&x); args[1] = ddesc(x.t);
        tags[0] = tags[1] = 0;
        lo = call_t("pli_dec2dbl", 2, args, tags, &hi);
        return to_flt(v_flt(lo, hi, ty_flt(TK_FLTDEC, N_FLTDEC)), t);
    }
    return v_bad();
}

static int flt_wide(Val x, int *hi) {
    Val w;
    w = to_flt(x, ty_flt(TK_FLTBIN, N_FLTBIN));
    *hi = w.vhi;
    return w.v;
}

/* a float to FIXED BINARY: truncated toward zero */
static int flt_to_int(Val x) {
    int r;
    if (!flt_long(x.t)) return hi_emit(HI_FCVT_FtoI, TY_INT, x.v, -1, 0, NULL);
    r = fp64("__fp64_cvt_DtoI", 2, x.v, x.vhi, 0, 0, NULL);
    return r;
}

/* a float to FIXED DECIMAL of type rt, by the run time */
static Val flt_to_dec(Val x, PTy rt) {
    Val r;
    int args[4];
    if (x.t.cx) x = cx_re(x);
    rt.cx = 0;
    int tags[4];
    int hi;
    memset(&r, 0, sizeof(r));
    r.t = rt;
    r.v = dec_temp(rt);
    {
        int na;
        int lo;
        args[0] = r.v; args[1] = ddesc(rt);
        tags[0] = tags[1] = 0;
        na = 2;
        lo = flt_wide(x, &hi);
        push_dbl(args, tags, &na, lo, hi);
        call_t("pli_dbl2dec", na, args, tags, NULL);
    }
    return r;
}

/* CONVERT-TO-CHARACTER of a float (G 9.6.1.5 Case 2): its decimal
 * precision's digits; p+6 characters, or p+7 past E+99 */
static Val flt_to_char(Val x) {
    Val r;
    int p;
    int args[4];
    int tags[4];
    int hi;
    p = ty_conv_flt(x.t, 0).p;
    memset(&r, 0, sizeof(r));
    r.v = char_temp(p + 8);
    {
        int na;
        int lo;
        args[0] = r.v; args[1] = iconst(p);
        tags[0] = tags[1] = 0;
        na = 2;
        lo = flt_wide(x, &hi);
        push_dbl(args, tags, &na, lo, hi);
        r.len = call_t("pli_flt2char", na, args, tags, NULL);
    }
    r.t = ty_char(p + 7, 1);
    return r;
}

/* CONVERT of characters to arithmetic (G 9.6.1.7 Case 3): the run
 * time parses the numeric string, raising CONVERSION if it is none */
static Val char_to_arith(Val x, PTy t) {
    int args[5];
    int tags[5];
    if (t.k == TK_FIXBIN && t.q) {
        /* to IBM's scaled binary through FIXED DECIMAL(N,d): every
         * place left from the integer digits, so that the truncation
         * to q binary places is the exact value's (2**-q has q decimal
         * places, and q <= d is the usual case) */
        int ip;
        ip = dig_bin2dec(t.p - t.q) + 1;
        return char_to_arith(x, ty_fixdec(N_FIXDEC, imax(0, N_FIXDEC - ip)));
    }
    if (t.k == TK_FIXBIN) {
        args[0] = x.v; args[1] = x.len; args[2] = iconst(pl_rtline(wl_line));
        return v_arith(call_n("pli_char2int", 3, args), ty_fixbin(N_FIXBIN));
    }
    if (t.k == TK_FIXDEC) {
        Val r;
        memset(&r, 0, sizeof(r));
        r.t = t;
        r.v = dec_temp(t);
        args[0] = r.v; args[1] = ddesc(t); args[2] = x.v; args[3] = x.len; args[4] = iconst(pl_rtline(wl_line));
        call_n("pli_char2dec", 5, args);
        return r;
    }
    {
        int lo;
        int hi;
        args[0] = x.v; args[1] = x.len; args[2] = iconst(pl_rtline(wl_line));
        tags[0] = tags[1] = tags[2] = 0;
        lo = call_t("pli_char2dbl", 3, args, tags, &hi);
        return to_flt(v_flt(lo, hi, ty_flt(TK_FLTBIN, N_FLTBIN)), t);
    }
}

static void put_flt(int f, Val x) {
    int args[4];
    int tags[4];
    int hi;
    {
        int na;
        int lo;
        args[0] = f; args[1] = iconst(ty_conv_flt(x.t, 0).p);
        tags[0] = tags[1] = 0;
        na = 2;
        lo = flt_wide(x, &hi);
        push_dbl(args, tags, &na, lo, hi);
        call_t("pli_put_flt", na, args, tags, NULL);
    }
}

/* the result type of a float operation on x and y: the derived common
 * base (binary if either is), max of the converted precisions */
static PTy flt_common(PTy a, PTy b) {
    int bin;
    PTy x;
    PTy y;
    bin = ty_bin(a) || ty_bin(b);
    x = ty_conv_flt(a, bin);
    y = ty_conv_flt(b, bin);
    return ty_flt(bin ? TK_FLTBIN : TK_FLTDEC, imax(x.p, y.p));
}

static int flt_compare(int op, Val x, Val y);

/* OVERFLOW and UNDERFLOW of a float result (G 9.4.2 ARITHMETIC-RESULT
 * Case 2): past the largest finite value, or nonzero and below the
 * smallest normal one, or 0 where zu (a 0/1 value, or -1) says the
 * exact result was not: a product of nonzero operands, a quotient of
 * a nonzero dividend.  The test in line; the run time (pli_fltchk)
 * raises the condition and, for UNDERFLOW, makes the value 0 */
static Val flt_check(Val r, int zu) {
#ifndef PLI_HW_CONDITIONS
    int ofl;
    int ufl;
    int bad;
    int slot;
    int isd;
    Val mx;
    Val mn;
    Val z;
    ofl = cond_enabled(C_OVERFLOW);
    ufl = cond_enabled(C_UNDERFLOW);
    if (!ofl && !ufl) return r;
    isd = flt_long(r.t);
    mx = flt_const(isd ? 1.7976931348623157e308 : 3.4028234663852886e38, r.t);
    mn = flt_const(isd ? 2.2250738585072014e-308 : 1.1754943508222875e-38, r.t);
    z = flt_const(0.0, r.t);
    if (!isd) {
        int t;
        t = hi_emit(HI_AND, TY_FLOAT, r.v, iconst(0x7fffffff), 0, NULL);
        bad = ofl ? bin(HI_XOR, hi_emit(HI_FLE, TY_INT, t, mx.v, 0, NULL), iconst(1)) : iconst(0);
        if (ufl)
            bad = bin(HI_OR, bad, bin(HI_AND, hi_emit(HI_FLT, TY_INT, t, mn.v, 0, NULL),
                                      hi_emit(HI_FLT, TY_INT, z.v, t, 0, NULL)));
    } else {
        int thi;
        thi = r.vhi >= 0 ? bin(HI_AND, r.vhi, iconst(0x7fffffff)) : -1;
#ifdef PLI_NATIVE_F64
        {
            /* -max <= r <= max; and 0 < |r| < min as -min < r < min, r ^= 0 */
            Val nmx;
            Val nmn;
            nmx = flt_const(-1.7976931348623157e308, r.t);
            nmn = flt_const(-2.2250738585072014e-308, r.t);
            bad = ofl ? bin(HI_XOR, bin(HI_AND, hi_emit(HI_FLE, TY_INT, r.v, mx.v, 0, NULL),
                                        hi_emit(HI_FLE, TY_INT, nmx.v, r.v, 0, NULL)), iconst(1))
                      : iconst(0);
            if (ufl)
                bad = bin(HI_OR, bad,
                          bin(HI_AND, bin(HI_AND, hi_emit(HI_FLT, TY_INT, r.v, mn.v, 0, NULL),
                                          hi_emit(HI_FLT, TY_INT, nmn.v, r.v, 0, NULL)),
                              bin(HI_XOR, hi_emit(HI_FEQ, TY_INT, r.v, z.v, 0, NULL), iconst(1))));
        }
#else
        bad = ofl ? bin(HI_XOR, fp64("__fp64_le", 4, r.v, thi, mx.v, mx.vhi, NULL), iconst(1)) : iconst(0);
        if (ufl)
            bad = bin(HI_OR, bad, bin(HI_AND, fp64("__fp64_lt", 4, r.v, thi, mn.v, mn.vhi, NULL),
                                      fp64("__fp64_lt", 4, z.v, z.vhi, r.v, thi, NULL)));
#endif
    }
    if (ufl && zu >= 0)
        bad = bin(HI_OR, bad, bin(HI_AND, zu, flt_compare(T_EQ, r, z)));
    slot = frame_alloc(8, 8);
    store_at(slot, r.t, r, NULL);
    {
        int br;
        int bok;
        br = hir_new_block();
        bok = hir_new_block();
        hi_emit(HI_BRC, TY_VOID, bad, br, bok, NULL);
        begin_blk(br);
        call3("pli_fltchk", slot, iconst(isd), iconst(pl_rtline(wl_line)));
        goto_blk(bok);
        begin_blk(bok);
    }
    return load_at(slot, r.t, NULL);
#else
    (void)zu;
    return r;
#endif
}

static Val flt_arith2(int op, Val x, Val y, PTy rt) {
    x = to_flt(x, rt);
    y = to_flt(y, rt);
#ifndef PLI_HW_CONDITIONS
    if (op == T_SLASH && cond_enabled(C_ZERODIVIDE))
        raise_if(flt_compare(T_EQ, y, flt_const(0.0, rt)), C_ZERODIVIDE, 320);
#endif
    {
        /* a 0 from nonzero operands is UNDERFLOW too */
        int zu;
        zu = -1;
#ifndef PLI_HW_CONDITIONS
        if (cond_enabled(C_UNDERFLOW)) {
            if (op == T_STAR)
                zu = bin(HI_AND, flt_compare(T_NE, x, flt_const(0.0, rt)), flt_compare(T_NE, y, flt_const(0.0, rt)));
            else if (op == T_SLASH)
                zu = flt_compare(T_NE, x, flt_const(0.0, rt));
        }
#endif
        if (!flt_long(rt)) {
            int k;
            k = op == T_PLUS ? HI_FADD : op == T_MINUS ? HI_FSUB : op == T_STAR ? HI_FMUL : HI_FDIV;
            return flt_check(v_flt(hi_emit(k, TY_FLOAT, x.v, y.v, 0, NULL), -1, rt), zu);
        }
        {
            int lo;
            int hi;
            lo = fp64(op == T_PLUS ? "__fp64_add" : op == T_MINUS ? "__fp64_sub" :
                      op == T_STAR ? "__fp64_mul" : "__fp64_div", 4, x.v, x.vhi, y.v, y.vhi, &hi);
            return flt_check(v_flt(lo, hi, rt), zu);
        }
    }
}

static Val flt_neg(Val x) {
    int hi;
    int lo;
    if (!flt_long(x.t)) return v_flt(hi_emit(HI_FNEG, TY_FLOAT, x.v, -1, 0, NULL), -1, x.t);
    lo = fp64("__fp64_neg", 2, x.v, x.vhi, 0, 0, &hi);
    return v_flt(lo, hi, x.t);
}

/* a comparison of two arithmetic values, one at least a float */
static int flt_compare(int op, Val x, Val y) {
    PTy t;
    int a;
    int b;
    int swap;
    int k;
    t = flt_common(x.t, y.t);
    x = to_flt(x, t);
    y = to_flt(y, t);
    /* only EQ, LT, LE exist: GT and GE swap, NE negates */
    swap = op == T_GT || op == T_GE || op == T_NLT;
    k = op == T_EQ || op == T_NE ? 0 : (op == T_LT || op == T_GT) ? 1 : 2;
    if (op == T_NGT) k = 2;      /* ^> is <= */
    if (op == T_NLT) k = 2;      /* ^< is >=, swapped */
    if (!flt_long(t)) {
        a = swap ? y.v : x.v;
        b = swap ? x.v : y.v;
        k = hi_emit(k == 0 ? HI_FEQ : k == 1 ? HI_FLT : HI_FLE, TY_INT, a, b, 0, NULL);
    } else {
        Val p;
        Val q;
        p = swap ? y : x;
        q = swap ? x : y;
        k = fp64(k == 0 ? "__fp64_eq" : k == 1 ? "__fp64_lt" : "__fp64_le", 4, p.v, p.vhi, q.v, q.vhi, NULL);
    }
    if (op == T_NE) k = bin(HI_XOR, k, iconst(1));
    return k;
}

/* the mathematical built-ins (G 9.5.4): x converted to float of its
 * derived base, the result that type; computed in double by the run
 * time's pli_math, which raises ERROR on a domain difficulty */
#define MF_SQRT  0
#define MF_EXP   1
#define MF_LOG   2
#define MF_LOG2  3
#define MF_LOG10 4
#define MF_SIN   5
#define MF_COS   6
#define MF_TAN   7
#define MF_ASIN  8
#define MF_ACOS  9
#define MF_ATAN 10
#define MF_SINH 11
#define MF_COSH 12
#define MF_TANH 13
#define MF_ATANH 14
#define MF_SIND 15
#define MF_COSD 16
#define MF_TAND 17
#define MF_ATAND 18
#define MF_ATAN2 19
#define MF_ATAND2 20
#define MF_POW  21
#define MF_POWI 22
#define MF_ABS  23
#define MF_CEIL 24
#define MF_FLOOR 25
#define MF_TRUNC 26
#define MF_ROUND 27   /* y: the digits */
#define MF_MOD  28
#define MF_MAX  29
#define MF_MIN  30
#define MF_SIGN 31
#define MF_EXPONENT 32   /* the run time's: libpli.c */
#define MF_SETEXP 33
#define MF_ERF  34   /* PL/I (F)'s, not G's */
#define MF_ERFC 35

static Val flt_math(int fn, Val x, Val *y, PTy rt) {
    int args[6];
    int tags[6];
    int lo;
    int hi;
    {
        int na;
        int a;
        args[0] = iconst(fn); tags[0] = 0;
        na = 1;
        a = flt_wide(x, &hi);
        push_dbl(args, tags, &na, a, hi);
        if (y) a = flt_wide(*y, &hi);
        else { Val z; z = flt_const(0.0, ty_flt(TK_FLTBIN, N_FLTBIN)); a = z.v; hi = z.vhi; }
        push_dbl(args, tags, &na, a, hi);
        args[na] = iconst(hw_cond_line()); tags[na] = 0; na = na + 1;
        lo = call_t("pli_math", na, args, tags, &hi);
    }
    /* OVERFLOW and UNDERFLOW of the result in its own precision; EXP
     * is never 0, so a 0 from it is UNDERFLOW too */
    return flt_check(to_flt(v_flt(lo, hi, ty_flt(TK_FLTBIN, N_FLTBIN)), rt), fn == MF_EXP ? iconst(1) : -1);
}

/* a mathematical function of a COMPLEX value, or x ** y, by the run
 * time's pli_cmath (GC28-8201-4 Figure G-1): x and y, COMPLEX FLOAT
 * BINARY(53), in a buffer of the frame's, the value back in it; rt
 * the value's type */
static Val cx_math(int fn, Val x, Val *y, PTy rt) {
    PTy f;
    int buf;
    Val v;
    f = ty_flt(TK_FLTBIN, N_FLTBIN);
    f.cx = 1;
    buf = frame_alloc(32, 8);
    store_at(buf, f, x, NULL);
    if (y) store_at(addi(buf, 16), f, *y, NULL);
    call3("pli_cmath", iconst(fn), buf, iconst(hw_cond_line()));
    v = load_at(buf, f, NULL);
    rt.cx = 0;
    return cx_make(flt_check(to_flt(cx_re(v), rt), -1), flt_check(to_flt(cx_im(v), rt), -1));
}

static struct { char *name; int fn; int nargs; } math_bifs[] = {
    { "SQRT", MF_SQRT, 1 }, { "EXP", MF_EXP, 1 }, { "LOG", MF_LOG, 1 }, { "LOG2", MF_LOG2, 1 },
    { "LOG10", MF_LOG10, 1 }, { "SIN", MF_SIN, 1 }, { "COS", MF_COS, 1 }, { "TAN", MF_TAN, 1 },
    { "ASIN", MF_ASIN, 1 }, { "ACOS", MF_ACOS, 1 }, { "ATAN", MF_ATAN, 2 }, { "SINH", MF_SINH, 1 },
    { "COSH", MF_COSH, 1 }, { "TANH", MF_TANH, 1 }, { "ATANH", MF_ATANH, 1 }, { "SIND", MF_SIND, 1 },
    { "COSD", MF_COSD, 1 }, { "TAND", MF_TAND, 1 }, { "ATAND", MF_ATAND, 2 },
    { "ERF", MF_ERF, 1 }, { "ERFC", MF_ERFC, 1 }, { NULL, 0, 0 }
};

static Val fix_to(Val x, PTy rt);

/* x ** y (G 9.4.2.15) */
static Val cx_power(Val x, Val y);

static Val ex_power(Val x, Val y) {
    if (x.t.cx || y.t.cx) return cx_power(x, y);
    int yk;
    /* Case 1: x fixed, y a positive integer constant, and the result's
     * precision within N: fixed, by repeated multiplication */
    yk = 0;
    if (y.t.k == TK_FIXDEC && y.isk && y.t.q == 0 && y.kv > 0 && y.kv < 64) yk = (int)y.kv;
    if (y.t.k == TK_FIXBIN && h_kind[y.v] == HI_ICONST && h_val[y.v] > 0 && h_val[y.v] < 64) yk = h_val[y.v];
    if (ty_fixed(x.t) && yk > 0 && (x.t.p + 1) * yk - 1 <= nmax(x.t.k)) {
        if (x.t.k == TK_FIXBIN && x.t.q * yk > N_FIXBIN) {
            w_error("this ** would have a binary scale past 31: not yet taken");
            return v_bad();
        }
        PTy rt;
        Val r;
        int i;
        rt = ty_fixed_k(x.t.k, (x.t.p + 1) * yk - 1, x.t.q * yk);
        if (x.t.k == TK_FIXBIN) {
            int v;
            v = x.v;
            for (i = 1; i < yk; i++) v = bin(HI_MUL, v, x.v);
            return v_arith(v, rt);
        }
        r = x;
        for (i = 1; i < yk; i++) r = dec_op(DOP_MUL, rt, r, &x, 0);
        if (yk == 1) r = fix_to(x, rt);
        return r;
    }
    /* Case 2: y an integer (fixed, scale 0): float of x's base */
    if (ty_fixed(y.t) && y.t.q == 0) {
        PTy rt;
        rt = ty_conv_flt(x.t, ty_bin(x.t));
        return flt_math(MF_POWI, x, &y, rt);
    }
    /* Case 3: float of the common base */
    return flt_math(MF_POW, x, &y, flt_common(x.t, y.t));
}

/* x ** y, x or y COMPLEX (GC28-8201-4 Chapter 3; Figure G-1's
 * exponentiation): y a positive integer constant and x fixed, fixed by
 * repeated multiplication as a real x is (the result's precision
 * ((p+1)*n-1, q*n)); y real and an integer, float of x's base by
 * repeated multiplication at run time; else EXP(y*LOG(x)), float of
 * the common base -- 0 ** y ERROR unless y is real and positive */
static Val cx_power(Val x, Val y) {
    int yk;
    PTy rt;
    yk = 0;
    if (!y.t.cx) {
        if (y.t.k == TK_FIXDEC && y.isk && y.t.q == 0 && y.kv > 0 && y.kv < 64) yk = (int)y.kv;
        if (y.t.k == TK_FIXBIN && h_kind[y.v] == HI_ICONST && h_val[y.v] > 0 && h_val[y.v] < 64) yk = h_val[y.v];
    }
    if (ty_fixed(x.t) && yk > 0 && (x.t.p + 1) * yk - 1 <= nmax(x.t.k) &&
        !(x.t.k == TK_FIXBIN && x.t.q * yk > N_FIXBIN)) {
        Val r;
        int i;
        rt = ty_fixed_k(x.t.k, (x.t.p + 1) * yk - 1, x.t.q * yk);
        r = x;
        for (i = 1; i < yk; i++) r = cx_arith2(T_STAR, r, x);
        return cx_make(cx_fit(cx_re(r), rt), cx_fit(cx_im(r), rt));
    }
    if (!y.t.cx && ty_fixed(y.t) && y.t.q == 0) {
        rt = ty_conv_flt(x.t, ty_bin(x.t));
        return cx_math(MF_POWI, x, &y, rt);
    }
    {
        PTy xt;
        PTy yt;
        xt = ty_float(x.t) ? x.t : ty_conv_flt(x.t, ty_bin(x.t));
        yt = ty_float(y.t) ? y.t : ty_conv_flt(y.t, ty_bin(y.t));
        xt.cx = yt.cx = 0;
        rt = flt_common(xt, yt);
    }
    return cx_math(MF_POW, x, &y, rt);
}
