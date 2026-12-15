/* pli_lower.h -- the attribute walk's statements and expressions:
 * each node visited once, its type and HIR value synthesized as the
 * HIR is emitted.  The backend calls hl_func once per procedure.
 *
 * Values (Val): FIXED BINARY is a word in a register, whatever its
 * precision.  FIXED DECIMAL is packed decimal in memory, as on S/370:
 * the value is its address (a variable's own, or a temporary's), and
 * its arithmetic is the run time's (pli_dec); a constant is known at
 * compile time (isk, kv scaled by its q) and put in memory only when
 * a run-time operation needs it.  A string is its address and its
 * length (a HIR value each).  BIT(1) is 0 or 1.
 *
 * Conditions (G 6.5) are raised by the run time alone (pli_raise),
 * the compiler emitting the tests G requires where they are enabled;
 * FIXEDOVERFLOW, optional in G, is not raised on SLOW-32 (impl.md).
 */

/* Constants in the string pool: character strings, which a target
 * writes in its character code (S/370: the system's), and binary ones
 * -- packed decimal, BIT strings -- which are their bytes on every
 * machine.  The binary ones go through intern_bin, so that an S/370
 * back end can tell them apart (pli370's pli_s370_intern_bin). */
#ifdef PLI_TARGET_S370
/* WAIT(e, ...) [(n)]: the n ECBs' addresses (HIR values), and the
 * count wanted or -1 for all of them (pli370's) */
static void pli_s370_wait(int n, int *ecb, int cnt);
static int pli_s370_intern_bin(char *b, int n);
#define intern_bin(b, n) pli_s370_intern_bin(b, n)
#else
#define intern_bin(b, n) f77_intern_str(b, n)
#endif

typedef struct {
    int v;      /* the value; a string's or a decimal's address (-1: a
                 * decimal constant not yet in memory) */
    PTy t;
    int len;    /* a string's length (HIR value) */
    int vhi;    /* a long float's high word */
    int mem;    /* a bit string in memory (else BIT(1) as 0 or 1) */
    int isk;    /* a constant, known now: kv */
    long long kv;   /* its value, scaled by t.q */
    int pica;   /* a pictured variable's value: the address of its
                 * characters, which are its value as a character string
                 * (G 9.6.2, CONVERT-TO-CHARACTER Case 4).  Only a
                 * reference to the variable has it (ex_ref). */
    int picn;   /* and their number; 0: not one (a HIR value can be 0) */
    int cxi;    /* COMPLEX (t.cx): the imaginary part, cx_pool's; the
                 * fields above are the real part's */
} Val;

static Val cx_make(Val re, Val im);
static Val *hv_pool;
static Ast *hv_ast(Val v, int line);
static Val cx_re(Val x);
static Val cx_im(Val x);
static PTy ty_re(PTy t) { t.cx = 0; return t; }

/* pli_dec's operations (runtime/libpli.c) */
#define DOP_ADD    0
#define DOP_SUB    1
#define DOP_MUL    2
#define DOP_DIV    3
#define DOP_MOD    4
#define DOP_MAX    5
#define DOP_MIN    6
#define DOP_NEG    7
#define DOP_ABS    8
#define DOP_CEIL   9
#define DOP_FLOOR 10
#define DOP_TRUNC 11
#define DOP_ROUND 12
#define DOP_MOVE  13

static int to_int(Val x);
static Val ex(Ast *e);
static int area_addr(Ast *r, Blk *env);
static Val file_const(Sym *s);
static int ddesc(PTy t);
static int dec_addr(Val *x);
static int ty_float(PTy t);
static int flt_long(PTy t);
static Val to_flt(Val x, PTy t);
static Val bin_operand(Val x);
static int flt_to_int(Val x);
static Val flt_to_dec(Val x, PTy rt);
static int char_temp(int n);
static Val flt_to_char(Val x);
static PTy flt_common(PTy a, PTy b);
static Val flt_arith2(int op, Val x, Val y, PTy rt);
static Val flt_neg(Val x);
static int flt_compare(int op, Val x, Val y);
static Val ex_power(Val x, Val y);
static Val flt_const(double d, PTy t);
static Val flt_const_text(char *text, PTy t);
static PTy ty_flt(int k, int p);
static Val bit_const(Ast *e);
static int bit_reg(Val x);
static Val bit_logic(int op, Val x, Val y);
static Val bit_not(Val x);
static Val bit_cat(Val x, Val y);
static int bit_compare(int op, Val x, Val y);
static Val bit_to_char(Val x);
static Val bit_to_fix(Val x);
static int bin_at(Val x, int q);
static PTy ty_conv_flt(PTy t, int bin);
static int ty_bin(PTy t);
static long long dec_scaled(long long kv, int dq, int q);
static void bit_store(int addr, PTy t, Val x);
static Val v_bitmem(int addr, int lenv, int slen);
static Val to_bits(Val x);
static Val bit_mem(Val x);
static int bit_place(int slen, int lenv);
static int path_dims(Sym *m);

/* --- per function --------------------------------------------------- */

static Ast *cur_proc;       /* the procedure being lowered */
static int  cur_live;       /* the current HIR block can be reached */
static int  frame;          /* frame bytes used, from 8 (fp, ra) */
/* the strictest alignment frame_alloc gave: past 4, the frame is
 * realigned (fn->bit_width; hir_codegen.h, hcg_align).  The convention
 * keeps sp to 4 only, and IBM's mapping puts a FLOAT DEC(16) member on
 * a doubleword: it had been on one only because the caller, clang's,
 * kept 16. */
static int  frame_align;
static Blk *cur_env;        /* the innermost block the walk is in */
static int  cur_up = -1;    /* this activation's up-level area (if it has one) */
static Ast *cur_loc;        /* the locator of the reference being addressed (P -> X) */
static int  cur_jb = -1;    /* this activation's jmp_buf, if its labels are reached by longjmp */
static int addi(int a, int k);
static int chain_to(Ast *T);

/* the jmp_buf of procedure T's activation: this one's, or by the link */
static int jb_of(Ast *T) {
    if (T == cur_proc) return cur_jb;
    return hi_emit(HI_LOAD, TY_INT, addi(chain_to(T), T->blk->jboff), -1, 0, NULL);
}
static int  cur_link = -1;  /* the area of the procedure it is in, given by the caller */

/* the up-level area of procedure T, an enclosing one or this one:
 * the incoming link, then slot 0 of each area between */
static int chain_to(Ast *T) {
    Ast *P;
    int a;
    if (T == cur_proc) return cur_up;
    a = cur_link;
    P = proc_parent(cur_proc);
    while (P && P != T) {
        a = hi_emit(HI_LOAD, TY_INT, a, -1, 0, NULL);
        P = proc_parent(P);
    }
    return a;
}

/* LEAVE's targets: the DO groups the walk is inside */
#define MAX_NEST 256
static Ast *lv_do[MAX_NEST];
static int  lv_exit[MAX_NEST];
static int  lv_next[MAX_NEST];   /* ITERATE's: before UNTIL and the step; -1 where no ITERATE is */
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

/* --- conditions (G 6.5) --------------------------------------------- */

static int wl_line;     /* the line being lowered */

/* PLI_HW_CONDITIONS: the machine raises ZERODIVIDE, OVERFLOW and
 * UNDERFLOW itself (S/370's program interrupts, pli370's SPIE routine
 * calling pli_raise), so the compiler emits no tests for them */
#ifdef PLI_TARGET_S370
#define PLI_HW_CONDITIONS 1
#endif

/* is computational condition k enabled here (G 6.5.1.2): the nearest
 * prefix that names it, block by block outward; SIZE is disabled when
 * none does, and so are IBM's checkout conditions (SUBSCRIPTRANGE,
 * STRINGRANGE, STRINGSIZE), which --prefix enables everywhere */
static int pl_prefix_on;    /* --prefix: conditions enabled outside every prefix */
static int st_on, st_off;   /* the prefix of the statement being lowered (beyond G) */
static int cond_enabled(int k) {
    Blk *b;
    if (st_on & (1 << k)) return 1;
    if (st_off & (1 << k)) return 0;
    for (b = cur_env; b; b = b->up) {
        if (b->cpon & (1 << k)) return 1;
        if (b->cpoff & (1 << k)) return 0;
    }
    if (pl_prefix_on & (1 << k)) return 1;
    return k != C_SIZE && k != C_SUBSCRIPTRANGE && k != C_STRINGRANGE && k != C_STRINGSIZE;
}

/* The line a software raiser of a hardware condition is told.  Decimal
 * division, MOD and the math built-ins do not go through the SPIE exit,
 * so the statement's prefix travels in the line: bit 24 NOOVERFLOW,
 * 25 NOUNDERFLOW, 26 NOZERODIVIDE.  The line itself is the low 24 bits. */
static int hw_cond_line_at(int at) {
    int line;
    line = pl_rtline(at);
#ifdef PLI_HW_CONDITIONS
    if (!cond_enabled(C_OVERFLOW)) line |= 1 << 24;
    if (!cond_enabled(C_UNDERFLOW)) line |= 1 << 25;
    if (!cond_enabled(C_ZERODIVIDE)) line |= 1 << 26;
#endif
    return line;
}
static int hw_cond_line(void) { return hw_cond_line_at(wl_line); }

/* STRINGSIZE (beyond G): a string of slen characters or bits assigned
 * to a target whose maximum is dlen, the rest cut after the ON-unit */
static void raise_if(int cond, int k, int c);
static int bin(int op, int a, int b);
static void char_move(int addr, int len, int v, int vlen);
static void strz_check(int slen, int dlen) {
    if (cond_enabled(C_STRINGSIZE)) raise_if(bin(HI_SGT, slen, dlen), C_STRINGSIZE, 150);
}

/* raise condition k with ONCODE c here: the run time's pli_raise */
static void raise_call(int k, int c) {
    int a[5];
    a[0] = iconst(k);
    a[1] = iconst(c);
    a[2] = iconst(pl_rtline(wl_line));
    a[3] = iconst(0);
    a[4] = iconst(0);
    call_n("pli_raise", 5, a);
}

/* if cond (a 0/1 value): raise k with ONCODE c, then go on */
static void raise_if(int cond, int k, int c) {
    int br;
    int bok;
    br = hir_new_block();
    bok = hir_new_block();
    hi_emit(HI_BRC, TY_VOID, cond, br, bok, NULL);
    begin_blk(br);
    raise_call(k, c);
    goto_blk(bok);
    begin_blk(bok);
}

/* ZERODIVIDE before a binary divide or remainder by w (G 9.4.2.5,
 * 9.5.4.49) */
static void check_zdiv(int w) {
#ifndef PLI_HW_CONDITIONS
    if (h_kind[w] == HI_ICONST && h_val[w] != 0) return;
    if (cond_enabled(C_ZERODIVIDE)) raise_if(hi_emit(HI_SEQ, TY_INT, w, iconst(0), 0, NULL), C_ZERODIVIDE, 320);
#else
    (void)w;
#endif
}

/* frame storage of n bytes, aligned to al */
static int frame_alloc(int n, int al) {
    int t;
    frame = frame + n;
    frame = (frame + al - 1) & ~(al - 1);
    if (al > frame_align) frame_align = al;
    if (frame & 3) frame = (frame + 3) & ~3;
    t = hi_emit(HI_ALLOCA, TY_INT, -1, -1, 0 - frame, NULL);
    /* registered as a named local (slot 1): in a procedure that calls
     * setjmp -- one with labels a GO TO reaches from elsewhere -- the
     * SSA pass then keeps it in memory, where a longjmp finds what was
     * last stored (hir_ssa.h, ssa_fn_setjmp); elsewhere the slot is
     * not looked at */
    f77_alloca_add(t, 0 - frame);
    hl_aslot[hl_nalloca - 1] = 1;
    return t;
}

static int addi(int a, int k) {
    if (k == 0) return a;
    return hi_emit(HI_ADDI, TY_INT, a, -1, k, NULL);
}

static int bin(int op, int a, int b) { return hi_emit(op, TY_INT, a, b, 0, NULL); }

/* --- errors in the walk --------------------------------------------- */

static void w_error(char *msg) { pl_error_at(wl_line, msg); }

static Val v_bad(void) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = iconst(0);
    r.vhi = -1;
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

/* EXTERNAL variables no INITIAL defines here: common symbols, which
 * the linker makes one of across compilations (as f77's COMMON) */
static void cg_s(char *s);
static void cg_n(int v);
static void pl_ext_comm(void) {
    int i;
    for (i = 0; i < ps_nglobals; i++) {
        if (!ps_gextern[i] || ps_glocal[i]) continue;
        cg_s(".comm ");
        cg_s(ps_gname[i]);
        cg_s(", ");
        cg_n(ps_gsize[i] > 0 ? ps_gsize[i] : 4);
        cg_s(", 8\n");
    }
}

static int sym_nelem(Sym *s) {
    int n;
    int i;
    n = 1;
    for (i = 0; i < s->ndim; i++) n = n * s->ext[i];
    return n;
}

static int sym_bytes(Sym *s) {
    if (s->ty.k == TK_STRUCT) return sym_nelem(s) * s->size;
    return sym_nelem(s) * ty_bytes(s->ty);
}

static int sym_align(Sym *s) {
    return s->ty.k == TK_STRUCT ? s->align : ty_align(s->ty);
}

/* an AUTOMATIC variable's place in the frame (a structure's past its
 * pad, str_pad) */
static int auto_alloc(Sym *s) {
    int n;
    n = sym_bytes(s) + str_pad(s);
    return addi(frame_alloc(n > 0 ? n : 1, sym_align(s)), str_pad(s));
}

/* --- extents, constant or known at run time -------------------------- */

static int vmul(int a, int b) {
    if (h_kind[a] == HI_ICONST && h_kind[b] == HI_ICONST) return iconst(h_val[a] * h_val[b]);
    if (h_kind[a] == HI_ICONST && h_val[a] == 1) return b;
    if (h_kind[b] == HI_ICONST && h_val[b] == 1) return a;
    return bin(HI_MUL, a, b);
}

static int dim_lo(Sym *s, int d) { return s->dyn ? s->lov[d] : iconst(s->lo[d]); }
static int dim_ext(Sym *s, int d) { return s->dyn ? s->extv[d] : iconst(s->ext[d]); }

/* a string element's length known at run time: a CHARACTER(*)
 * parameter's, or an AUTOMATIC's by an expression */
/* a CHARACTER(*) or BIT(*) parameter's length: its lenv, characters or bits */
static int len_dyn(Sym *s) { return (s->ty.k == TK_CHAR || s->ty.k == TK_BIT) && s->ty.len < 0; }

/* kept in an up-level area by its address and descriptors, not itself */
static int up_byref(Sym *s) { return s->sc == SC_PARAM || s->dyn || s->dynlen; }

/* an adyn structure's layout values are its block's entry's, in the
 * procedure that block is lowered in */
static int adyn_val(Sym *s, int v) {
    if (s->laygen != fn_gen || v < 0) {
        char m[200];
        sprintf(m, "%s: a structure with extents by expressions is used where its layout is not known "
                   "(an inner procedure or ON-unit's reference to it is not yet taken)", s->name);
        w_error(m);
        return iconst(0);
    }
    return v;
}

/* one element's bytes */
static int elem_bytes_v(Sym *s) {
    if (s->ty.k == TK_STRUCT) return s->adyn ? adyn_val(s, s->eszv) : iconst(s->size);
    if (len_dyn(s) && s->ty.k == TK_BIT) return bin(HI_SRL, addi(s->lenv, 7), iconst(3));
    if (len_dyn(s)) return s->ty.var ? addi(s->lenv, 2) : s->lenv;
    return iconst(ty_bytes(s->ty));
}

static int nelem_v(Sym *s) {
    int n;
    int d;
    n = iconst(1);
    for (d = 0; d < s->ndim; d++) n = vmul(n, dim_ext(s, d));
    return n;
}

/* member m at its structure's element at addr */
static int m_at(Sym *m, int addr) {
    if (m->adyn) return bin(HI_ADD, addr, adyn_val(m, m->offv));
    return addi(addr, m->off);
}

/* one element of member m: its bytes */
static int m_esz(Sym *m) {
    if (m->adyn) return elem_bytes_v(m);
    return iconst(m->ty.k == TK_STRUCT ? m->size : ty_bytes(m->ty));
}

/* --- INITIAL -------------------------------------------------------- */

/* The scalar values an INITIAL list gives, in order, at most n (the
 * element count): items, iteration factors, `*` skips one.  Calls fn
 * with each element's index and item (NULL to leave it). */
typedef void (*init_fn)(Sym *s, int idx, Ast *item, void *cx);

/* A run of k elements given one constant (an iteration factor over a
 * single constant item), where a caller sets init_run: it takes the
 * run whole -- AUTOMATIC INITIAL fills it at run time rather than with
 * k stores -- and returns 0 when it cannot, the elements then given
 * one at a time. */
typedef int (*init_run_fn)(Sym *s, int idx, int k, Ast *item);
static init_run_fn init_run;

static int init_const_item(Ast *e) {
    if (!e) return 0;
    if (e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS)) e = e->x;
    return e && (e->k == E_NUM || e->k == E_STR || e->k == E_BSTR);
}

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
            if (init_run && k >= 16 && it->args && it->args->next == NULL && init_const_item(it->args)) {
                int m;
                m = k < n - idx ? k : n - idx;
                if (init_run(s, idx, m, it->args)) {
                    idx = idx + m;
                    continue;
                }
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

static void pack_dec(unsigned char *o, long long v, int p, int q);

/* an arithmetic constant's value scaled by its q, signed (STATIC
 * INITIAL): digits, a point, a prefix sign */
static int const_dec(Ast *e, long long *kv, int *q) {
    char *c;
    int dot;
    int n;
    if (!e) return 0;
    if (e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS)) {
        if (!const_dec(e->x, kv, q)) return 0;
        if (e->op == T_MINUS) *kv = -*kv;
        return 1;
    }
    if (e->k != E_NUM) return 0;
    *kv = 0; *q = 0; dot = 0; n = 0;
    for (c = e->s; *c; c++) {
        if (*c == '.') { dot = 1; continue; }
        if (*c < '0' || *c > '9') return 0;
        if (++n > 18) return 0;
        *kv = *kv * 10 + (*c - '0');
        if (dot) *q = *q + 1;
    }
    return 1;
}

/* A STATIC image is in the target's representation, not the host's:
 * SLOW-32's words are little-endian, its floats IEEE and its
 * characters the source's codes; an S/370 build (PLI_TARGET_S370,
 * pli370) has big-endian words, hexadecimal floats and the system's
 * character codes, the last two from its own pli_s370_float_image and
 * pli_s370_char_image.  Packed decimal is the same bytes on both. */
#ifdef PLI_TARGET_S370
static void pli_s370_float_image(unsigned char *o, double d, const char *text, int n);
static int pli_s370_char_image(int c);
static int pli_s370_isochar(int code);   /* the target's code for ISO 8859-1 byte code */
#endif

/* ISOCHAR's character (G 9.5.4.38): the ISO 8859-1 byte code, or on
 * S/370 the system's code for that control character */
static int iso_char(int code) {
#ifdef PLI_TARGET_S370
    return pli_s370_isochar(code);
#else
    return code;
#endif
}

static unsigned char image_char(int c) {
#ifdef PLI_TARGET_S370
    return (unsigned char)pli_s370_char_image(c & 255);
#else
    return (unsigned char)c;
#endif
}

static void image_int(unsigned char *o, unsigned int v, int n) {
    int k;
    for (k = 0; k < n; k++) {
#ifdef PLI_TARGET_S370
        o[k] = (unsigned char)(v >> (8 * (n - 1 - k)));
#else
        o[k] = (unsigned char)(v >> (8 * k));
#endif
    }
}

/* text: the constant's source text, NULL for a value made or folded --
 * so that a FLOAT's INITIAL and the same constant in an expression
 * convert alike on S/370 */
static void image_float(unsigned char *o, double d, const char *text, int n) {
#ifdef PLI_TARGET_S370
    pli_s370_float_image(o, d, text, n);
#else
    (void)text;
    if (n == 8) memcpy(o, &d, 8);
    else { float f; f = (float)d; memcpy(o, &f, 4); }
#endif
}

/* the elements of s counting its structures' dimensions as well as
 * its own: what an INITIAL on a member of an array of structures
 * covers, T(1).A, T(2).A, ... in row-major order (G 7.4.1) */
static int path_nelem(Sym *s) {
    int n;
    for (n = 1; s; s = s->parent) n = n * own_nelem(s);
    return n;
}

/* the idx-th of those elements: its bytes from the first */
static int elem_off(Sym *s, int idx) {
    Sym *path[64];
    int np;
    int i;
    int off;
    int first;
    np = 0;
    for (; s && np < 64; s = s->parent) path[np++] = s;
    off = 0;
    first = 0;
    /* subscripts from the last dimension (s's own innermost) out */
    for (i = 0; i < np; i++) {
        Sym *L;
        int d;
        int stride;
        L = path[i];
        stride = L->size > 0 ? L->size : ty_bytes(L->ty);
        for (d = L->ndim - 1; d >= 0; d--) {
            off = off + (idx % L->ext[d]) * stride;
            idx = idx / L->ext[d];
            stride = stride * L->ext[d];
        }
    }
    (void)first;
    return off;
}

/* The precision of a STATIC INITIAL's integer constant, as const_int
 * takes it: *bin 1 for FIXED BINARY (101B), else FIXED DECIMAL; an
 * operation's result precision by G's rules for p+q and p*q (scale 0),
 * a decimal operand converted when the other is binary.  0 when it
 * cannot be told. */
static int init_prec(Ast *e, int *bin) {
    int p;
    int q;
    int bq;
    if (!e) return 0;
    *bin = 0;
    if (e->k == E_REF && !e->hasargs && !e->z && const_env) {
        Sym *s;
        s = lookup(const_env, e->s);
        if (s && s->kind == SK_CONST && s->at && s->at->value) return init_prec(s->at->value, bin);
        return 0;
    }
    if (e->k == E_NUM) {
        if (e->flags & (0x100 | 0x200 | 0x400)) { *bin = 1; return e->len; }
        return (int)strlen(e->s);
    }
    if (e->k == E_UN && (e->op == T_PLUS || e->op == T_MINUS)) return init_prec(e->x, bin);
    if (e->k == E_BIN && (e->op == T_PLUS || e->op == T_MINUS || e->op == T_STAR)) {
        p = init_prec(e->x, bin);
        q = init_prec(e->y, &bq);
        if (p < 1 || q < 1) return 0;
        if (*bin != bq) {
            if (!*bin) p = dig_dec2bin(p);
            else q = dig_dec2bin(q);
            *bin = 1;
        }
        p = e->op == T_STAR ? p + q + 1 : (p > q ? p : q) + 1;
        q = *bin ? N_FIXBIN : N_FIXDEC;
        return p < q ? p : q;
    }
    return 0;
}

/* a COMPLEX INITIAL constant's parts: a real constant (imaginary part
 * 0), an imaginary one, or the two joined by + or -; 0 if not one */
static Ast *cx_zero_ast;

static int cx_init_parts(Ast *e, Ast **re, Ast **im) {
    Ast *y;
    int neg;
    if (!cx_zero_ast) {
        cx_zero_ast = new_ast(E_NUM, e->line);
        cx_zero_ast->s = "0";
    }
    /* [-] I-constant */
    y = e;
    neg = 0;
    while (y->k == E_UN && (y->op == T_MINUS || y->op == T_PLUS)) { if (y->op == T_MINUS) neg = !neg; y = y->x; }
    if (y->k == E_IMAG) {
        *re = cx_zero_ast;
        *im = e == y ? y->x : NULL;
        if (!*im) {
            Ast *u;
            u = new_ast(E_UN, e->line);
            u->op = neg ? T_MINUS : T_PLUS;
            u->x = y->x;
            *im = u;
        }
        return 1;
    }
    /* real +|- I-constant */
    if (e->k == E_BIN && (e->op == T_PLUS || e->op == T_MINUS) && e->y && e->y->k == E_IMAG) {
        Ast *u;
        *re = e->x;
        u = new_ast(E_UN, e->line);
        u->op = e->op;
        u->x = e->y->x;
        *im = u;
        return 1;
    }
    *re = e;
    *im = cx_zero_ast;
    return 1;
}

static void init_static_one(Sym *s, int idx, Ast *item, void *cx) {
    int base;
    int sz;
    (void)cx;
    sz = ty_bytes(s->ty);
    base = ps_ginit_pool_len + elem_off(s, idx);
    if (s->ty.cx) {
        /* COMPLEX: each part as a variable of the real type there */
        Sym part;
        Ast *re;
        Ast *im;
        int save;
        cx_init_parts(item, &re, &im);
        part = *s;
        part.ty.cx = 0;
        part.ndim = 0;
        part.parent = NULL;
        part.size = 0;
        save = ps_ginit_pool_len;
        ps_ginit_pool_len = base;
        init_static_one(&part, 0, re, cx);
        ps_ginit_pool_len = base + ty_bytes(part.ty);
        init_static_one(&part, 0, im, cx);
        ps_ginit_pool_len = save;
        return;
    }
    if (s->ty.k == TK_FIXBIN || s->ty.k == TK_BIT) {
        int v;
        int k;
        if (s->ty.k == TK_BIT && item->k == E_BSTR) {
            int i;
            for (i = 0; i < sz; i++) ps_ginit_pool[base + i] = 0;
            for (i = 0; i < item->len && i < s->ty.len; i++)
                if (item->s[i] == '1') ps_ginit_pool[base + (i >> 3)] |= (unsigned char)(0x80 >> (i & 7));
            return;
        }
        if (s->ty.k == TK_FIXBIN && s->ty.q) {
            long long dv;
            int dq;
            if (!const_dec(item, &dv, &dq)) {
                pl_error_at(item->line, "STATIC INITIAL takes constants");
                return;
            }
            v = (int)dec_scaled(dv, dq, s->ty.q);
        } else if (!const_int(item, &v)) {
            pl_error_at(item->line, "STATIC INITIAL takes constants");
            return;
        }
        if (s->ty.k == TK_BIT) {
            /* arithmetic to bit (as to_bits and pli_int2bit): |v| in a
             * string of the source's precision, BIT(p) from FIXED
             * BINARY(p), BIT(CEIL(p*3.32)) from FIXED DECIMAL(p), high
             * bit leftmost; the target keeps the leftmost of it */
            int p;
            int bin;
            int i;
            unsigned u;
            p = init_prec(item, &bin);
            if (p < 1) { pl_error_at(item->line, "STATIC INITIAL takes constants"); return; }
            if (!bin) p = dig_dec2bin(p);
            if (p > N_FIXBIN) p = N_FIXBIN;
            for (i = 0; i < sz; i++) ps_ginit_pool[base + i] = 0;
            u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
            for (i = p - 1; i >= 0; i--) {
                if ((u & 1) && i < s->ty.len)
                    ps_ginit_pool[base + (i >> 3)] |= (unsigned char)(0x80 >> (i & 7));
                u = u >> 1;
            }
        } else image_int(ps_ginit_pool + base, (unsigned)v, sz);
    } else if (s->ty.k == TK_FLTBIN || s->ty.k == TK_FLTDEC) {
        double d;
        int neg;
        Ast *e;
        e = item;
        neg = 0;
        while (e && e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS)) { if (e->op == T_MINUS) neg = !neg; e = e->x; }
        if (!e || e->k != E_NUM) { pl_error_at(item->line, "STATIC INITIAL takes constants"); return; }
        d = strtod(e->s, NULL);
        if (neg) d = -d;
        if (neg) {
            /* the sign in the text too */
            char *t;
            t = malloc(strlen(e->s) + 2);
            if (!t) { fdputs("pli: out of memory\n", 2); exit(1); }
            t[0] = '-';
            strcpy(t + 1, e->s);
            image_float(ps_ginit_pool + base, d, t, sz);
        } else image_float(ps_ginit_pool + base, d, e->s, sz);
    } else if (ty_fpic(s->ty)) {
        /* a floating-point picture: edited now, as pli_fpic_store would */
        static Pic fm, fe;
        char out[PIC_MAX * 2];
        Ast *e;
        int neg;
        int t;
        double d;
        e = item;
        neg = 0;
        while (e && e->k == E_UN && (e->op == T_MINUS || e->op == T_PLUS)) { if (e->op == T_MINUS) neg = !neg; e = e->x; }
        if (!e || e->k != E_NUM) { pl_error_at(item->line, "STATIC INITIAL takes constants"); return; }
        d = strtod(e->s, NULL);
        if (neg) d = -d;
        if (!pic_fparse(&fm, &fe, s->ty.pic, (int)strlen(s->ty.pic))) return;
        if (!pic_fedit(&fm, &fe, s->ty.pic[pic_fdelim(s->ty.pic, (int)strlen(s->ty.pic))], d, out))
            pl_error_at(item->line, "this picture has no place for the INITIAL's sign or exponent");
        for (t = 0; t < s->ty.len; t++) ps_ginit_pool[base + t] = image_char(out[t]);
    } else if (s->ty.k == TK_PIC) {
        /* edited now, as pli_pic_store would (G 9.6.2.1) */
        long long v;
        int q;
        Pic pc;
        char dig[32];
        char out[PIC_MAX * 2];
        int t;
        unsigned long long u;
        if (!const_dec(item, &v, &q)) {
            pl_error_at(item->line, "STATIC INITIAL takes constants");
            return;
        }
        while (q > s->ty.q) { v = v / 10; q = q - 1; }
        while (q < s->ty.q) { v = v * 10; q = q + 1; }
        if (!pic_parse(&pc, s->ty.pic, (int)strlen(s->ty.pic))) return;
        u = v < 0 ? 0ull - (unsigned long long)v : (unsigned long long)v;
        for (t = pc.p - 1; t >= 0; t--) { dig[t] = (char)('0' + u % 10); u = u / 10; }
        dig[pc.p] = 0;
        if (u) pl_error_at(item->line, "this INITIAL has more digits than the picture holds");
        if (!pic_edit(&pc, dig, v < 0 ? -1 : 1, out)) pl_error_at(item->line, "this picture has no place for the INITIAL's sign");
        for (t = 0; t < pc.nc; t++) ps_ginit_pool[base + t] = image_char(out[t]);
    } else if (s->ty.k == TK_FIXDEC) {
        long long v;
        int q;
        if (!const_dec(item, &v, &q)) {
            pl_error_at(item->line, "STATIC INITIAL takes constants");
            return;
        }
        /* to the variable's scale: truncation toward zero (G 9.6.1.2) */
        while (q > s->ty.q) { v = v / 10; q = q - 1; }
        while (q < s->ty.q) { v = v * 10; q = q + 1; }
        pack_dec(ps_ginit_pool + base, v, s->ty.p, s->ty.q);
    } else if (s->ty.k == TK_CHAR) {
        int k;
        int o;
        if (item->k != E_STR) { pl_error_at(item->line, "INITIAL of a CHARACTER variable takes strings here (P2 converts)"); return; }
        o = 0;
        if (s->ty.var) {
            int n;
            n = item->len < s->ty.len ? item->len : s->ty.len;
            image_int(ps_ginit_pool + base, (unsigned)n, 2);
            o = 2;
        }
        for (k = 0; k < s->ty.len; k++)
            ps_ginit_pool[base + o + k] = image_char(k < item->len ? item->s[k] : ' ');
        if (s->ty.pic) {
            char v[PIC_MAX * 2];
            for (k = 0; k < s->ty.len && k < (int)sizeof(v); k++) v[k] = k < item->len ? item->s[k] : ' ';
            if (!pic_cvalid(s->ty.pic, v, s->ty.len))
                pl_error_at(item->line, "this INITIAL does not fit the character-string picture (GC28-8201-4 Section D)");
        }
    }
}

/* a structure's members' STATIC INITIAL, at their offsets in the image
 * that starts at base */
/* n empty areas: each its size word, nothing in use (G 7.3) */
static void area_images(unsigned char *o, PTy t, int n) {
    int k;
    for (k = 0; k < n; k++) image_int(o + k * ty_bytes(t), (unsigned)t.len, 4);
}

static void init_static_members(Sym *st, int base) {
    Sym *m;
    for (m = st->members; m; m = m->sib) {
        int b;
        b = base + m->off;
        if (m->ty.k == TK_STRUCT) { init_static_members(m, b); continue; }
        if ((m->ty.k == TK_CHAR && !m->ty.var) || m->ty.k == TK_PIC) {
            int k;
            int e;
            for (e = 0; e < path_nelem(m); e++)
                for (k = 0; k < m->size; k++) ps_ginit_pool[b + elem_off(m, e) + k] = image_char(' ');
        }
        if (m->ty.k == TK_AREA) {
            int e;
            for (e = 0; e < path_nelem(m); e++) area_images(ps_ginit_pool + b + elem_off(m, e), m->ty, 1);
        }
        if (m->at && (m->at->has & AT_INIT) && m->packed) {
            /* packed to the bit: its elements' images made at the
             * pool's end, then each one's bits put at the boff'th bit of
             * its byte */
            int save;
            int sc;
            int ne;
            int e;
            int k;
            ne = path_nelem(m);
            sc = PS_MAX_INIT_POOL - (elem_off(m, ne - 1) + m->size);
            if (sc <= b + elem_off(m, ne - 1) + m->size + 8) { w_error("too much STATIC INITIAL data"); continue; }
            for (k = 0; k < elem_off(m, ne - 1) + m->size; k++) ps_ginit_pool[sc + k] = 0;
            save = ps_ginit_pool_len;
            ps_ginit_pool_len = sc;
            init_walk(m, m->at->init, 0, ne, init_static_one, NULL);
            ps_ginit_pool_len = save;
            for (e = 0; e < ne; e++) {
                unsigned char *d;
                unsigned char *f;
                d = ps_ginit_pool + b + elem_off(m, e);
                f = ps_ginit_pool + sc + elem_off(m, e);
                for (k = 0; k < m->ty.len; k++) {
                    int at;
                    at = m->boff + k;
                    if ((f[k / 8] >> (7 - k % 8)) & 1) d[at / 8] = (unsigned char)(d[at / 8] | (0x80 >> (at % 8)));
                    else d[at / 8] = (unsigned char)(d[at / 8] & ~(0x80 >> (at % 8)));
                }
            }
        } else if (m->at && (m->at->has & AT_INIT)) {
            int save;
            save = ps_ginit_pool_len;
            ps_ginit_pool_len = b;
            init_walk(m, m->at->init, 0, path_nelem(m), init_static_one, NULL);
            ps_ginit_pool_len = save;
        }
    }
}

static void init_static(Sym *s, int g) {
    int n;
    int sz;
    int k;
    sz = sym_bytes(s);
    if (s->ty.k == TK_STRUCT) {
        sz = sz + str_pad(s);
        if (ps_ginit_pool_len + sz > PS_MAX_INIT_POOL) { w_error("too much STATIC INITIAL data"); return; }
        for (k = 0; k < sz; k++) ps_ginit_pool[ps_ginit_pool_len + k] = 0;
        init_static_members(s, ps_ginit_pool_len + str_pad(s));
        ps_ginit_start[g] = ps_ginit_pool_len;
        ps_ginit_count[g] = sz;
        ps_girel_start[g] = 0;
        ps_girel_count[g] = 0;
        ps_ginit_pool_len = ps_ginit_pool_len + sz;
        return;
    }
    if (ps_ginit_pool_len + sz > PS_MAX_INIT_POOL) { w_error("too much STATIC INITIAL data"); return; }
    n = sym_nelem(s);
    /* the elements not given: zero, and a CHARACTER one blank */
    for (k = 0; k < sz; k++) ps_ginit_pool[ps_ginit_pool_len + k] = 0;
    if ((s->ty.k == TK_CHAR && !s->ty.var) || s->ty.k == TK_PIC)
        for (k = 0; k < sz; k++) ps_ginit_pool[ps_ginit_pool_len + k] = image_char(' ');
    if (s->ty.k == TK_AREA) area_images(ps_ginit_pool + ps_ginit_pool_len, s->ty, n);
    else init_walk(s, s->at->init, 0, n, init_static_one, NULL);
    ps_ginit_start[g] = ps_ginit_pool_len;
    ps_ginit_count[g] = sz;
    ps_girel_start[g] = 0;
    ps_girel_count[g] = 0;
    ps_ginit_pool_len = ps_ginit_pool_len + sz;
}

/* --- addresses ------------------------------------------------------ */

static int struct_has_init(Sym *s) {
    Sym *m;
    for (m = s->members; m; m = m->sib) {
        if (m->ty.k == TK_STRUCT && struct_has_init(m)) return 1;
        if (m->at && (m->at->has & AT_INIT) && m->ty.k != TK_STRUCT) return 1;
        if (m->ty.k == TK_CHAR) return 1;   /* blanks, not zeros */
        if (m->ty.k == TK_AREA) return 1;   /* its size word */
    }
    return 0;
}

static void sym_fresh(Sym *s) {
    if (s->fn_gen != fn_gen) {
        s->fn_gen = fn_gen;
        s->addr = -1;
        s->lenv = -1;
        s->hblk = -1;
    }
}

static int defined_addr(Sym *s);
static int adyn_lay(Sym *s);

/* an adyn structure's extents from the up-level area at a, from
 * offset *k on, in adyn_words' order */
static void adyn_load(Sym *s, int a, int *k) {
    Sym *m;
    int d;
    sym_fresh(s);
    for (d = 0; s->dyn && d < s->ndim; d++) {
        s->lov[d] = hi_emit(HI_LOAD, TY_INT, addi(a, *k), -1, 0, NULL);
        s->extv[d] = hi_emit(HI_LOAD, TY_INT, addi(a, *k + 4), -1, 0, NULL);
        *k += 8;
    }
    if (s->dynlen) { s->lenv = hi_emit(HI_LOAD, TY_INT, addi(a, *k), -1, 0, NULL); *k += 4; }
    for (m = s->members; m; m = m->sib) adyn_load(m, a, k);
}

/* a BASED variable's extents by expressions, evaluated where it is
 * declared, at each reference and at ALLOCATE (G 7.3.5, 7.7.5) */
static void based_extents(Sym *s) {
    Blk *save;
    Ast *lsave;
    int i;
    save = cur_env;
    lsave = cur_loc;
    cur_loc = NULL;
    cur_env = s->blk;
    if (s->lenx) s->lenv = to_int(ex(s->lenx));
    for (i = 0; i < s->ndim && s->dyn; i++) {
        int lo;
        lo = s->lox[i] ? to_int(ex(s->lox[i])) : iconst(s->lo[i]);
        s->lov[i] = lo;
        s->extv[i] = s->hix[i] ? addi(bin(HI_SUB, to_int(ex(s->hix[i])), lo), 1) : iconst(s->ext[i]);
    }
    cur_env = save;
    cur_loc = lsave;
}

/* CONTROLLED (beyond G): a generation's header bytes -- the one
 * below it, each dimension's lower bound and extent, a string's length
 * -- kept a doubleword multiple, the data after it */
static int ctl_str(Sym *s) { return s->ty.k == TK_CHAR || s->ty.k == TK_BIT; }
static int ctl_hdr(Sym *s) { return ((4 + 8 * s->ndim + (ctl_str(s) ? 4 : 0) + 7) & ~7) + str_pad(s); }

/* the address of its anchor, a STATIC word holding the current
 * generation (0: none); EXTERNAL, one for every compilation.  A
 * CONTROLLED parameter's is its argument's, passed as its address. */
static int ctl_anchor(Sym *s) {
    if (s->sc == SC_PARAM) {
        sym_fresh(s);
        if (s->blk->proc == cur_proc) return s->addr;
        if (!s->upoff) { w_error("a CONTROLLED parameter up-level the pre-pass did not see"); return iconst(0); }
        return hi_emit(HI_LOAD, TY_INT, addi(chain_to(s->blk->proc), s->upoff), -1, 0, NULL);
    }
    if (!s->ctllink) {
        char nb[32];
        sprintf(nb, ".%d", ps_nglobals);
        if (s->isext) s->ctllink = link_spelling(s->name);
        else s->ctllink = pl_strcat3(s->blk->proc ? s->blk->proc->blk->link : s->blk->link, ".",
                                     pl_strcat3(link_spelling(s->name), nb, ".ctl"));
        s->gname = g_add(s->ctllink, 4);
        if (s->isext) { ps_glocal[s->gname] = 0; ps_gextern[s->gname] = 1; }
    }
    return hi_emit(HI_GADDR, TY_INT, -1, -1, 0, s->ctllink);
}

/* the current generation's header, its extents read from it */
static int ctl_cur(Sym *s) {
    int b;
    int d;
    b = hi_emit(HI_LOAD, TY_INT, ctl_anchor(s), -1, 0, NULL);
    for (d = 0; s->dyn && d < s->ndim; d++) {
        s->lov[d] = hi_emit(HI_LOAD, TY_INT, addi(b, 4 + 8 * d), -1, 0, NULL);
        s->extv[d] = hi_emit(HI_LOAD, TY_INT, addi(b, 8 + 8 * d), -1, 0, NULL);
    }
    if (len_dyn(s)) s->lenv = hi_emit(HI_LOAD, TY_INT, addi(b, 4 + 8 * s->ndim), -1, 0, NULL);
    return b;
}

static int sym_addr(Sym *s) {
    sym_fresh(s);
    if (s->sc == SC_DEFINED) return defined_addr(s);
    if (is_ctl(s)) {
        /* its current generation (an unallocated one's: undefined,
         * as IBM's) */
        if (cur_loc) {
            char m[200];
            sprintf(m, "%s is CONTROLLED: a locator qualifies BASED variables", s->name);
            w_error(m);
            cur_loc = NULL;
        }
        return addi(ctl_cur(s), ctl_hdr(s));
    }
    if (s->sc == SC_BASED) {
        /* its locator's value, P -> X, or its BASED(p) pointer's,
         * read in the declaring block's environment (G 4.x) */
        Ast *loc;
        Blk *save;
        Val p;
        loc = cur_loc;
        cur_loc = NULL;
        save = cur_env;
        if (!loc) {
            loc = s->at ? s->at->based : NULL;
            if (loc) cur_env = s->blk;
        }
        if (!loc) {
            char m[200];
            sprintf(m, "%s is BASED without a pointer: it needs a locator, P -> %s", s->name, s->name);
            w_error(m);
            return iconst(0);
        }
        p = ex(loc);
        cur_env = save;
        if (s->bdyn) based_extents(s);
        if (p.t.k == TK_OFFSET) {
            /* an OFFSET: its area's bytes, plus it */
            if (p.vhi < 0) { w_error("this OFFSET has no area to be read in"); return iconst(0); }
            return bin(HI_ADD, addi(p.vhi, 8), p.v);
        }
        if (p.t.k != TK_PTR) { w_error("a locator is a POINTER or an OFFSET"); return iconst(0); }
        return p.v;
    }
    if (s->sc == SC_STATIC) {
        if (s->gname < 0) {
            char nb[32];
            int init;
            init = (s->at && (s->at->has & AT_INIT)) || (s->ty.k == TK_STRUCT && struct_has_init(s)) ||
                   s->ty.k == TK_AREA;
            sprintf(nb, ".%d", ps_nglobals);
            if (s->isext) s->link = link_spelling(s->name);   /* EXTERNAL: its own name, every compilation's */
            else s->link = pl_strcat3(s->blk->proc ? s->blk->proc->blk->link : s->blk->link, ".",
                                      pl_strcat3(link_spelling(s->name), nb, ""));
            s->gname = g_add(s->link, sym_bytes(s) + str_pad(s));
            if (s->ty.k == TK_STRUCT && s->align > 4) ps_galign[s->gname] = s->align;
            if (s->isext) {
                /* defined here if INITIAL is here, else common: the
                 * linker makes one of every compilation's (pl_ext_comm) */
                ps_glocal[s->gname] = 0;
                if (!init) ps_gextern[s->gname] = 1;
            }
            if (init) init_static(s, s->gname);
        }
        if (s->addr < 0 || h_blk[s->addr] != hl_cur_blk)
            s->addr = addi(hi_emit(HI_GADDR, TY_INT, -1, -1, 0, s->link), str_pad(s));
        return s->addr;
    }
    if (s->adyn && s->blk->proc == cur_proc && s->addr < 0) {
        /* its layout and storage are its block's entry's */
        adyn_val(s, -1);
        return frame_alloc(4, 4);
    }
    if (s->adyn && s->blk->proc != cur_proc && s->upoff) {
        /* an enclosing procedure's: its address and extents as the
         * owner left them, its layout found again (afresh at each use,
         * as the loads must be where they are used) */
        int a;
        int k;
        a = chain_to(s->blk->proc);
        k = s->upoff + 4;
        adyn_load(s, a, &k);
        s->laygen = fn_gen;
        s->eszv = adyn_lay(s);
        s->addr = -1;
        return hi_emit(HI_LOAD, TY_INT, addi(a, s->upoff), -1, 0, NULL);
    }
    if (s->blk->proc != cur_proc) {
        /* an enclosing procedure's: through the static link, afresh
         * at each use (the loads must be where they are used) */
        int a;
        if (!s->upoff) {
            char m[200];
            sprintf(m, "%s: an up-level reference the pre-pass did not see", s->name);
            w_error(m);
            return frame_alloc(4, 4);
        }
        a = chain_to(s->blk->proc);
        s->addr = -1;
        if (up_byref(s)) {
            /* its address, its bounds, its length, as the owner left them */
            int d;
            for (d = 0; s->dyn && d < s->ndim; d++) {
                s->lov[d] = hi_emit(HI_LOAD, TY_INT, addi(a, s->upoff + 4 + 8 * d), -1, 0, NULL);
                s->extv[d] = hi_emit(HI_LOAD, TY_INT, addi(a, s->upoff + 8 + 8 * d), -1, 0, NULL);
            }
            if (len_dyn(s))
                s->lenv = hi_emit(HI_LOAD, TY_INT, addi(a, s->upoff + 4 + (s->dyn ? 8 * s->ndim : 0)), -1, 0, NULL);
            return hi_emit(HI_LOAD, TY_INT, addi(a, s->upoff), -1, 0, NULL);
        }
        return addi(a, s->upoff);
    }
    if (s->addr < 0) {
        /* allocated at the procedure's entry (proc_frame); a name this
         * late is one the walk did not reach there */
        s->addr = auto_alloc(s);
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
    if (t.cx) {
        /* COMPLEX: the real part, then the imaginary beside it */
        PTy u;
        u = ty_re(t);
        return cx_make(load_at(addr, u, NULL), load_at(addi(addr, ty_bytes(u)), u, NULL));
    }
    if (s && s->packed && t.k == TK_BIT) {
        /* an UNALIGNED bit string packed to the bit: its bits from
         * the boff'th of the byte at addr, to a place of its own */
        int place;
        place = bit_place(t.len, iconst(t.len));
        call4("pli_bitsub", place, addr, iconst(s->boff), iconst(t.len));
        return v_bitmem(place, iconst(t.len), t.len);
    }
    memset(&r, 0, sizeof(r));
    r.t = t;
    switch (t.k) {
    case TK_FIXBIN:
        r.v = hi_emit(HI_LOAD, t.p <= 15 ? TY_SHORT : TY_INT, addr, -1, 0, NULL);
        break;
    case TK_BIT:
        if (t.len == 1) {
            r.v = hi_emit(HI_LOAD, TY_CHAR | TY_UNSIGNED, addr, -1, 0, NULL);
            r.v = bin(HI_SRL, r.v, iconst(7));
        } else if (t.len < 0) return v_bitmem(addr, s ? s->lenv : iconst(0), -1);    /* BIT(*) */
        else return v_bitmem(addr, iconst(t.len), t.len);
        break;
    case TK_FIXDEC:
        r.v = addr;          /* packed, in place */
        break;
    case TK_PTR:
        r.v = hi_emit(HI_LOAD, TY_INT, addr, -1, 0, NULL);
        break;
    case TK_FILE:
        /* a file value: the run time's file */
        r.v = hi_emit(HI_LOAD, TY_INT, addr, -1, 0, NULL);
        break;
    case TK_PIC: {
        /* a pictured value is its FIXED DECIMAL(p,q), the characters
         * validated (G 9.6.2.3; CONVERSION if they are not valid) */
        int a[5];
        PTy d;
        if (ty_fpic(t)) {
            /* a floating-point one: FLOAT DECIMAL(p), by way of a
             * double the run time fills */
            PTy dt;
            int tmp;
            dt = ty_flt(TK_FLTDEC, N_FLTDEC);
            tmp = char_temp(8);
            a[0] = tmp;
            a[1] = addr;
            a[2] = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL);
            a[3] = iconst(pl_rtline(wl_line));
            call_n("pli_fpic_value", 4, a);
            r = load_at(tmp, dt, NULL);
            return to_flt(r, ty_flt(TK_FLTDEC, t.p));
        }
        d = ty_fixdec(t.p, t.q);
        r.t = d;
        r.v = char_temp(ty_bytes(d));
        a[0] = r.v;
        a[1] = ddesc(d);
        a[2] = addr;
        a[3] = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL);
        a[4] = iconst(pl_rtline(wl_line));
        call_n("pli_pic_value", 5, a);
        return r;
    }
    case TK_OFFSET:
        /* the offset, and its declared area's address beside it */
        r.v = hi_emit(HI_LOAD, TY_INT, addr, -1, 0, NULL);
        r.vhi = s && s->at && s->at->offarea ? area_addr(s->at->offarea, s->blk) : -1;
        break;
    case TK_AREA:
    case TK_EVENT:
        r.v = addr;
        break;
    case TK_ENTRY:
    case TK_LABEL:
        r.v = hi_emit(HI_LOAD, TY_INT, addr, -1, 0, NULL);
        r.vhi = hi_emit(HI_LOAD, TY_INT, addi(addr, 4), -1, 0, NULL);
        break;
    case TK_FLTBIN:
    case TK_FLTDEC:
        r.vhi = -1;
#ifdef PLI_NATIVE_F64
        if (flt_long(t)) r.v = hi_emit(HI_LOAD, TY_DOUBLE, addr, -1, 0, NULL);
        else
#else
        if (flt_long(t)) {
            r.v = hi_emit(HI_LOAD, TY_INT, addr, -1, 0, NULL);
            r.vhi = hi_emit(HI_LOAD, TY_INT, addi(addr, 4), -1, 0, NULL);
        } else
#endif
        r.v = hi_emit(HI_LOAD, TY_FLOAT, addr, -1, 0, NULL);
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
static Val fix_to(Val x, PTy rt);
static Val char_to_arith(Val x, PTy t);

/* Assign x to the scalar at addr of type t (G 7.x ASSIGN, the
 * conversions of 9.6). */
static void store_at(int addr, PTy t, Val x, Sym *s) {
    char m[200];
    char a[64];
    char b[64];
    if (t.cx) {
        /* COMPLEX: each part, a real value's imaginary part 0 (GC28-8201-4
         * Section F, Mode Conversion) */
        PTy u;
        u = ty_re(t);
        if (x.t.k == TK_CHAR) {
            /* each part's string converted to the part's type */
            int pt;
            Val r;
            Val i;
            if (x.v < 0 || x.len < 0) x = to_char_val(x);
            pt = frame_alloc(16, 4);
            call3("pli_cx_split", x.v, x.len, pt);
            r = x;
            r.v = bin(HI_ADD, x.v, hi_emit(HI_LOAD, TY_INT, pt, -1, 0, NULL));
            r.len = hi_emit(HI_LOAD, TY_INT, addi(pt, 4), -1, 0, NULL);
            r.t = ty_char(-1, 0);
            i = r;
            i.v = bin(HI_ADD, x.v, hi_emit(HI_LOAD, TY_INT, addi(pt, 8), -1, 0, NULL));
            i.len = hi_emit(HI_LOAD, TY_INT, addi(pt, 12), -1, 0, NULL);
            store_at(addr, u, char_to_arith(r, u), NULL);
            store_at(addi(addr, ty_bytes(u)), u, char_to_arith(i, u), NULL);
            return;
        }
        if (x.t.k == TK_BIT) x = bit_to_fix(x);
        if (!ty_arith(x.t)) {
            ty_name(x.t, a); ty_name(t, b);
            sprintf(m, "%s to %s is not possible", a, b);
            w_error(m);
            return;
        }
        store_at(addr, u, cx_re(x), NULL);
        store_at(addi(addr, ty_bytes(u)), u, cx_im(x), NULL);
        return;
    }
    if (x.t.cx && t.k == TK_CHAR) x = to_char_val(x);     /* COMPLEX to characters: both parts */
    if (x.t.cx) x = cx_re(x);      /* COMPLEX to real: its real part */
    if (x.t.k == TK_BIT && ty_arith(t)) x = bit_to_fix(x);
    if (x.t.k == TK_CHAR && ty_arith(t)) x = char_to_arith(x, t);
    switch (t.k) {
    case TK_FIXBIN:
        if (!ty_arith(x.t)) {
            ty_name(x.t, a); ty_name(t, b);
            sprintf(m, "%s to %s is not yet taken (P2)", a, b);
            w_error(m);
            return;
        }
        {
            int v;
            v = bin_at(x, t.q);
            if (t.p < 31 && cond_enabled(C_SIZE)) {
                /* SIZE (G 9.6.1.2 Step 4): past 2**p in magnitude --
                 * v + 2**p not below 2**(p+1), unsigned */
                int ok;
                ok = bin(HI_SLTU, addi(v, 1 << t.p), iconst((int)(1u << (t.p + 1))));
                raise_if(bin(HI_XOR, ok, iconst(1)), C_SIZE, 340);
            }
            hi_emit(HI_STORE, t.p <= 15 ? TY_SHORT : TY_INT, addr, narrow(v, t), 0, NULL);
        }
        return;
    case TK_FLTBIN:
    case TK_FLTDEC:
        if (!ty_arith(x.t)) {
            ty_name(x.t, a); ty_name(t, b);
            sprintf(m, "%s to %s is not yet taken (P2)", a, b);
            w_error(m);
            return;
        }
        x = to_flt(x, t);
#ifdef PLI_NATIVE_F64
        if (flt_long(t)) hi_emit(HI_STORE, TY_DOUBLE, addr, x.v, 0, NULL);
        else
#else
        if (flt_long(t)) {
            hi_emit(HI_STORE, TY_INT, addr, x.v, 0, NULL);
            hi_emit(HI_STORE, TY_INT, addi(addr, 4), x.vhi, 0, NULL);
        } else
#endif
        hi_emit(HI_STORE, TY_FLOAT, addr, x.v, 0, NULL);
        return;
    case TK_FIXDEC:
        if (ty_float(x.t)) {
            Val d;
            d = flt_to_dec(x, t);
            x = d;
        }
        if (!ty_fixed(x.t)) {
            ty_name(x.t, a); ty_name(t, b);
            sprintf(m, "%s to %s is not yet taken (P2)", a, b);
            w_error(m);
            return;
        }
        if (cond_enabled(C_SIZE)) {
            /* SIZE (G 9.6.1.2 Step 4): integer digits beyond the target's */
            if (x.t.k == TK_FIXBIN) call3("pli_size_int", to_int(x), ddesc(t), iconst(pl_rtline(wl_line)));
            else call4("pli_size_dec", dec_addr(&x), ddesc(x.t), ddesc(t), iconst(pl_rtline(wl_line)));
        }
        if (x.t.k == TK_FIXBIN && x.t.q) { call4("pli_bin2dec", addr, ddesc(t), x.v, iconst(x.t.q)); return; }
        if (x.t.k == TK_FIXBIN) { call3("pli_int2dec", addr, ddesc(t), x.v); return; }
        {
            int args[8];
            args[0] = iconst(DOP_MOVE);
            args[1] = addr;
            args[2] = ddesc(t);
            args[3] = dec_addr(&x);
            args[4] = ddesc(x.t);
            args[5] = iconst(0);
            args[6] = iconst(0);
            args[7] = iconst(pl_rtline(wl_line));
            call_n("pli_dec", 8, args);
        }
        return;
    case TK_BIT:
        if (t.len < 0) {
            /* a BIT(*) parameter: its length the caller's */
            if (x.t.k != TK_BIT) x = to_bits(x);
            x = bit_mem(x);
            strz_check(x.len, s ? s->lenv : iconst(0));
            call4("pli_bitmove", addr, s ? s->lenv : iconst(0), x.v, x.len);
            return;
        }
        if (cond_enabled(C_STRINGSIZE)) {
            if (x.t.k != TK_BIT) x = to_bits(x);
            if (x.mem) strz_check(x.len, iconst(t.len));
        }
        if (s && s->packed) {
            /* packed to the bit: from the boff'th bit of the byte */
            int a[5];
            if (x.t.k != TK_BIT) x = to_bits(x);
            x = bit_mem(x);
            a[0] = addr; a[1] = iconst(s->boff); a[2] = iconst(t.len); a[3] = x.v; a[4] = x.len;
            call_n("pli_bitput", 5, a);
            return;
        }
        bit_store(addr, t, x);
        return;
    case TK_ENTRY:
    case TK_LABEL:
        if (x.t.k != t.k) { w_error(t.k == TK_LABEL ? "a LABEL variable is assigned a label" : "an ENTRY variable is assigned an entry"); return; }
        hi_emit(HI_STORE, TY_INT, addr, x.v, 0, NULL);
        hi_emit(HI_STORE, TY_INT, addi(addr, 4), x.vhi, 0, NULL);
        return;
    case TK_PIC: {
        /* the value as FIXED DECIMAL(p,q), edited (G 9.6.1 Case 4) */
        int a[6];
        PTy d;
        if (ty_fpic(t)) {
            /* a floating-point picture: the value as a double, edited
             * by the run time */
            PTy dt;
            int tmp;
            dt = ty_flt(TK_FLTDEC, N_FLTDEC);
            if (x.t.k == TK_CHAR) x = char_to_arith(x, dt);
            if (x.t.k == TK_BIT) x = bit_to_fix(x);
            if (!ty_arith(x.t)) { w_error("a PICTURE variable is assigned an arithmetic value"); return; }
            tmp = char_temp(8);
            store_at(tmp, dt, to_flt(x, dt), NULL);
            a[0] = addr;
            a[1] = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL);
            a[2] = tmp;
            a[3] = iconst(cond_enabled(C_SIZE));
            a[4] = iconst(pl_rtline(wl_line));
            call_n("pli_fpic_store", 5, a);
            return;
        }
        if (x.t.k == TK_CHAR) x = char_to_arith(x, ty_fixdec(t.p, t.q));
        if (x.t.k == TK_BIT) x = bit_to_fix(x);
        if (!ty_arith(x.t)) { w_error("a PICTURE variable is assigned an arithmetic value"); return; }
        d = ty_fixdec(t.p, t.q);
        if (ty_float(x.t)) x = flt_to_dec(x, d);
        else x = fix_to(x, d);
        a[0] = addr;
        a[1] = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL);
        a[2] = dec_addr(&x);
        a[3] = ddesc(x.t);
        a[4] = iconst(cond_enabled(C_SIZE));
        a[5] = iconst(pl_rtline(wl_line));
        call_n("pli_pic_store", 6, a);
        return;
    }
    case TK_FILE:
        if (x.t.k != TK_FILE) { w_error("a FILE variable is assigned a file"); return; }
        hi_emit(HI_STORE, TY_INT, addr, x.v, 0, NULL);
        return;
    case TK_OFFSET:
        if (x.t.k != TK_OFFSET) { w_error("an OFFSET is assigned an offset (G App. D.7.2 item 9)"); return; }
        hi_emit(HI_STORE, TY_INT, addr, x.v, 0, NULL);
        return;
    case TK_EVENT:
        /* both values, completion and status (GC28-8201-4 Section I) */
        if (x.t.k != TK_EVENT) { w_error("an EVENT is assigned an event: conversion to or from one is not possible (IBM's)"); return; }
        call3("pli_ev_assign", addr, x.v, iconst(pl_rtline(wl_line)));
        return;
    case TK_AREA:
        if (x.t.k != TK_AREA) { w_error("an AREA is assigned an area"); return; }
        if (x.isk) call2("pli_area_init", addr, iconst(t.len));      /* EMPTY() */
        else call3("pli_area_copy", addr, x.v, iconst(pl_rtline(wl_line)));
        return;
    case TK_PTR:
        if (x.t.k != TK_PTR) {
            ty_name(x.t, a);
            sprintf(m, "%s to POINTER: no conversion (G App. D.7.2)", a);
            w_error(m);
            return;
        }
        hi_emit(HI_STORE, TY_INT, addr, x.v, 0, NULL);
        return;
    case TK_CHAR:
        if (x.t.k != TK_CHAR) {
            if (ty_arith(x.t) || x.t.k == TK_BIT) x = to_char_val(x);
            else {
                ty_name(x.t, a);
                sprintf(m, "%s to CHARACTER is not yet taken (P2)", a);
                w_error(m);
                return;
            }
        }
        strz_check(x.len, t.len < 0 ? (s ? s->lenv : iconst(0)) : iconst(t.len));
        if (t.var) call4("pli_vmove", addr, t.len < 0 ? (s ? s->lenv : iconst(0)) : iconst(t.len), x.v, x.len);
        else if (t.pic) {
            /* a character-string picture (PL/I (F)'s): the characters
             * checked, CONVERSION (618) if one does not fit */
            int a6[6];
            a6[0] = addr; a6[1] = iconst(t.len); a6[2] = x.v; a6[3] = x.len;
            a6[4] = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(t.pic, (int)strlen(t.pic) + 1), NULL);
            a6[5] = iconst(pl_rtline(wl_line));
            call_n("pli_cpic_move", 6, a6);
        }
        else char_move(addr, t.len < 0 ? (s ? s->lenv : iconst(0)) : iconst(t.len), x.v, x.len);
        return;
    default:
        w_error("this assignment is not yet taken");
        return;
    }
}

/* --- arithmetic types (G 9.2.3, 9.4.2) ------------------------------ */

/* The derived common base of two fixed operands (G 9.2.3.1): binary
 * if either is binary and neither is a decimal with a fraction. */
static int common_k(PTy a, PTy b) {
    if ((a.k == TK_FIXDEC && a.q > 0) || (b.k == TK_FIXDEC && b.q > 0)) return TK_FIXDEC;
    return (a.k == TK_FIXBIN || b.k == TK_FIXBIN) ? TK_FIXBIN : TK_FIXDEC;
}

static int nmax(int k) { return k == TK_FIXBIN ? N_FIXBIN : N_FIXDEC; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

static PTy ty_fixed_k(int k, int p, int q) {
    PTy t;
    memset(&t, 0, sizeof(t));
    t.k = k;
    t.p = p;
    t.q = q;
    return t;
}

/* IBM's implicit conversions (beyond G, which App. D.7.2 forbids; P10):
 * an operand of the wrong kind is converted, not refused -- characters
 * and bits to arithmetic, arithmetic and bits to characters, arithmetic
 * and characters to bits -- each as assignment would convert it.  The
 * converted precision of characters is FIXED DECIMAL(N,0) (G 9.2.3.2),
 * so '2.5' + 1 is 3, as on IBM's compilers.  --strict refuses them. */
static int ibm_conv(void) { return !pl_strict; }

static Val ibm_arith(Val x) {
    if (x.t.k == TK_CHAR) return char_to_arith(x, ty_fixdec(N_FIXDEC, 0));
    if (x.t.k == TK_BIT) {
        /* bits in an expression are FIXED BINARY(31) on IBM's (B+1 of
         * a BIT(3) prints as PL/I (F)'s 31 bits do) */
        x = bit_to_fix(x);
        x.t = ty_fixbin(N_FIXBIN);
    }
    return x;
}

static Val ibm_char(Val x) {
    if (x.t.k == TK_BIT) return bit_to_char(x);
    if (ty_arith(x.t)) return to_char_val(x);
    return x;
}

/* an arithmetic value where a string is wanted (LENGTH, SUBSTR, INDEX,
 * REPEAT): a binary one its bits, a decimal one its characters, as
 * PL/I (F) has it (LENGTH of a FIXED BINARY(15) is 15) */
static void ibm_str(Val *x) {
    if (!ibm_conv() || !ty_arith(x->t)) return;
    if ((x->t.k == TK_FIXBIN || x->t.k == TK_FLTBIN) && !x->picn) *x = to_bits(*x);
    else *x = to_char_val(*x);
}

/* where characters alone are wanted (TRANSLATE, VERIFY, TRIM, ...) */
static void ibm_chr(Val *x) {
    if (ibm_conv() && (ty_arith(x->t) || x->t.k == TK_BIT)) *x = ibm_char(*x);
}

/* characters beside a float: converted straight to float, of the
 * float's base at FIXED DECIMAL(N,0)'s converted precision (PL/I (F):
 * '2.5' = 2.5E0 is true, where '2.5' = 2.5 is false) */
static void ibm_pair(Val *x, Val *y) {
    if (!ibm_conv()) return;
    if (x->t.k == TK_CHAR && ty_float(y->t))
        *x = char_to_arith(*x, ty_conv_flt(ty_fixdec(N_FIXDEC, 0), ty_bin(y->t)));
    else if (y->t.k == TK_CHAR && ty_float(x->t))
        *y = char_to_arith(*y, ty_conv_flt(ty_fixdec(N_FIXDEC, 0), ty_bin(x->t)));
}

static int need_arith(Val *xp, char *what) {
    char m[160];
    char a[64];
    Val x;
    x = *xp;
    if (ty_arith(x.t)) return 1;
    if (ibm_conv() && (x.t.k == TK_CHAR || x.t.k == TK_BIT)) { *xp = ibm_arith(x); return 1; }
    ty_name(x.t, a);
    if (0) sprintf(m, "%s: %s is not yet taken (P2)", what, a);
    else sprintf(m, "%s needs an arithmetic operand, not %s (G App. D.7.2)", what, a);
    w_error(m);
    return 0;
}

static int need_bit(Val *xp, char *what) {
    char m[160];
    char a[64];
    Val x;
    x = *xp;
    if (x.t.k == TK_BIT) return 1;
    if (ibm_conv() && (ty_arith(x.t) || x.t.k == TK_CHAR)) { *xp = to_bits(x); return 1; }
    ty_name(x.t, a);
    sprintf(m, "%s needs a BIT operand, not %s (G App. D.7.2)", what, a);
    w_error(m);
    return 0;
}

/* --- expressions ---------------------------------------------------- */

static Val ex(Ast *e);
static Val call_proc(Sym *p, Ast *ref, int want_value);
static Val call_entry_var(Sym *v, Ast *ref, int want);
static Sym *entry_member(Ast *e);
static Val entry_value(Sym *p);
static Val builtin(Ast *e, int *done);
static Sym *imp_entry(Ast *r, int func);

static Val v_arith(int v, PTy t) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = v;
    r.t = t;
    return r;
}

static Val v_bit(int v) { return v_arith(v, ty_bit(1)); }

/* PL/I (F)'s built-ins (GC28-8201-4) that pli does not take: written
 * undeclared they are the built-in to IBM's compilers, so they are
 * refused by name, not declared an EXTERNAL ENTRY the link step cannot
 * find */
static int f_builtin_untaken(const char *nm) {
    static const char *bif[] = {
        "ONLOC", "ONCOUNT", "PRIORITY", NULL };
    int i;
    for (i = 0; bif[i]; i++)
        if (strcmp(nm, bif[i]) == 0) return 1;
    return 0;
}

static void f_builtin_msg(char *m, const char *nm) {
    const char *why;
    why = strcmp(nm, "ONLOC") == 0 ? "" :
          (strcmp(nm, "ONCOUNT") == 0 || strcmp(nm, "PRIORITY") == 0) ? " (a tasking built-in)" : "";
    sprintf(m, "%s is PL/I (F)'s built-in%s, which pli does not take: declare it ENTRY if it is a procedure of yours", nm, why);
}

/* --- FIXED DECIMAL values ------------------------------------------ */

static long long pow10ll(int n) {
    long long v;
    v = 1;
    while (n-- > 0) v = v * 10;
    return v;
}

/* p in the low byte, q (-128 to 127) the next */
static int ddesc(PTy t) { return iconst(t.p | ((t.q & 255) << 8)); }
static int dec_temp(PTy t) { return frame_alloc(dec_bytes(t), 1); }

/* a value packed, at compile time: as the run time's dec_pack */
static void pack_dec(unsigned char *o, long long v, int p, int q) {
    int nb;
    int neg;
    int i;
    unsigned long long u;
    unsigned char dig[40];
    (void)q;
    nb = p / 2 + 1;
    neg = v < 0;
    u = neg ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    for (i = 0; i < 2 * nb; i++) { dig[i] = (unsigned char)(i < p ? u % 10 : 0); if (i < p) u = u / 10; }
    o[nb - 1] = (unsigned char)((dig[0] << 4) | (neg && v != 0 ? 0xD : 0xC));
    for (i = nb - 2; i >= 0; i--) {
        int k;
        k = 1 + 2 * (nb - 2 - i);
        o[i] = (unsigned char)(dig[k] | (dig[k + 1] << 4));
    }
}

static Val v_deck(long long kv, PTy t) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = -1;
    r.t = t;
    r.isk = 1;
    r.kv = kv;
    return r;
}

/* --- COMPLEX (IBM's, GC28-8201-4) ----------------------------------
 * A complex value is two real ones of one type: the Val's own fields
 * the real part, cx_pool[cxi] the imaginary.  Every operation is its
 * parts' real ones; a complex value where a real one is wanted is its
 * real part (Section F, Mode Conversion), which the conversions take
 * themselves. */
static Val *cx_pool;
static int cx_n;
static int cx_cap;

/* a value already computed, as an expression (E_HV, op 2): a
 * built-in applied to each part of a COMPLEX argument evaluates it
 * once */
static Val *hv_pool;
static int hv_n;
static int hv_cap;

static Ast *hv_ast(Val v, int line) {
    Ast *a;
    if (hv_n == hv_cap) {
        hv_cap = hv_cap ? hv_cap * 2 : 64;
        hv_pool = realloc(hv_pool, (size_t)hv_cap * sizeof(Val));
        if (!hv_pool) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
    hv_pool[hv_n] = v;
    a = new_ast(E_HV, line);
    a->op = 2;
    a->len = hv_n++;
    return a;
}

static Val cx_make(Val re, Val im) {
    Val r;
    if (re.t.cx) re = cx_re(re);
    if (im.t.cx) im = cx_re(im);
    if (cx_n == cx_cap) {
        cx_cap = cx_cap ? cx_cap * 2 : 256;
        cx_pool = realloc(cx_pool, (size_t)cx_cap * sizeof(Val));
        if (!cx_pool) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
    cx_pool[cx_n] = im;
    r = re;
    r.pica = 0;
    r.picn = 0;
    r.t.cx = 1;
    r.cxi = cx_n++;
    return r;
}

static Val cx_re(Val x) {
    x.t.cx = 0;
    x.cxi = 0;
    x.pica = 0;     /* a COMPLEX picture's images are both parts' */
    x.picn = 0;
    return x;
}

/* 0 of a real type */
static Val zero_of(PTy t) {
    t.cx = 0;
    if (ty_float(t)) return flt_const(0.0, t);
    if (t.k == TK_FIXDEC) return v_deck(0, t);
    return v_arith(iconst(0), t);
}

static Val cx_im(Val x) {
    if (!x.t.cx) return zero_of(x.t);
    return cx_pool[x.cxi];
}

/* a part converted to the real type t */
static Val cx_fit(Val v, PTy t) {
    if (ty_float(t)) return to_flt(v, t);
    return fix_to(v, t);
}

/* the type FIXED / of a and b gives (ex_arith2's rule), none emitted */
static int fixdiv_type(PTy a, PTy b, PTy *r) {
    int k;
    k = common_k(a, b);
    a = ty_conv_fixed(a, k);
    b = ty_conv_fixed(b, k);
    *r = ty_fixed_k(k, 0, 0);
    r->p = nmax(k);
    r->q = nmax(k) - a.p + a.q - b.q;
    return r->q >= -128 && (k == TK_FIXBIN || r->q >= 0 || !pl_strict);
}

static Val ex_arith2(int op, Val x, Val y);
static Val ex_neg(Val x);

/* + - * / with a COMPLEX operand: (a+bi) op (c+di) */
static Val cx_arith2(int op, Val x, Val y) {
    Val a;
    Val b;
    Val c;
    Val d;
    PTy r;
    a = cx_re(x); b = cx_im(x);
    c = cx_re(y); d = cx_im(y);
    if (op == T_PLUS || op == T_MINUS) {
        if (!y.t.cx) return cx_make(ex_arith2(op, a, c), op == T_PLUS ? b : ex_arith2(op, b, zero_of(c.t)));
        if (!x.t.cx) return cx_make(ex_arith2(op, a, c), op == T_PLUS ? ex_arith2(op, zero_of(a.t), d) : ex_arith2(op, zero_of(a.t), d));
        return cx_make(ex_arith2(op, a, c), ex_arith2(op, b, d));
    }
    if (op == T_STAR) {
        Val ac;
        if (!y.t.cx) return cx_make(ex_arith2(T_STAR, a, c), ex_arith2(T_STAR, b, c));
        if (!x.t.cx) return cx_make(ex_arith2(T_STAR, a, c), ex_arith2(T_STAR, a, d));
        ac = ex_arith2(T_STAR, a, c);
        r = ac.t;
        return cx_make(cx_fit(ex_arith2(T_MINUS, ac, ex_arith2(T_STAR, b, d)), r),
                       cx_fit(ex_arith2(T_PLUS, ex_arith2(T_STAR, a, d), ex_arith2(T_STAR, b, c)), r));
    }
    /* / : by a real divisor part by part; else (ac+bd + (bc-ad)i) /
     * (c*c+d*d), in floating point -- of a fixed result, then fitted
     * to the type FIXED / gives */
    if (!y.t.cx) return cx_make(ex_arith2(T_SLASH, a, c), ex_arith2(T_SLASH, b, c));
    {
        Val den;
        PTy f;
        int fixed;
        fixed = !ty_float(a.t) && !ty_float(c.t);
        if (fixed) {
            if (!fixdiv_type(a.t, c.t, &r)) {
                w_error("this / would have a negative scale (G 9.4.2.5): DIVIDE gives the precision");
                return v_bad();
            }
            f = ty_flt(TK_FLTBIN, N_FLTBIN);
            a = to_flt(a, f); b = to_flt(b, f); c = to_flt(c, f); d = to_flt(d, f);
        } else {
            r = flt_common(a.t, c.t);
            f = r;
        }
        den = flt_arith2(T_PLUS, flt_arith2(T_STAR, c, c, f), flt_arith2(T_STAR, d, d, f), f);
        x = cx_make(flt_arith2(T_SLASH, flt_arith2(T_PLUS, flt_arith2(T_STAR, a, c, f), flt_arith2(T_STAR, b, d, f), f), den, f),
                    flt_arith2(T_SLASH, flt_arith2(T_MINUS, flt_arith2(T_STAR, b, c, f), flt_arith2(T_STAR, a, d, f), f), den, f));
        if (fixed) return cx_make(fix_to(cx_re(x), r), fix_to(cx_im(x), r));
        return x;
    }
}

/* a decimal value's address, a constant's put in the string pool */
static int dec_addr(Val *x) {
    if (x->v < 0) {
        unsigned char b[16];
        pack_dec(b, x->kv, x->t.p, x->t.q);
        x->v = hi_emit(HI_SADDR, TY_INT, -1, -1, intern_bin((char *)b, dec_bytes(x->t)), NULL);
    }
    return x->v;
}

/* IBM's FIXED BINARY(p,q) (SC26-3114-01): a word holding the value
 * times 2**q, 0 <= q <= 31.  Subset G has no binary scale factor (App.
 * D.5.1); IBM's / of FIXED BINARY operands makes one, as does a
 * declaration.  The conversions below are exact where the target
 * holds the value and truncate toward zero where it does not, as
 * every fixed conversion does (G 9.6.1.2). */

/* kv / 10**dq times 2**q, truncated toward zero */
static long long dec_scaled(long long kv, int dq, int q) {
    unsigned long long u;
    unsigned long long pw;
    unsigned long long f;
    unsigned long long r;
    int i;
    u = kv < 0 ? 0ull - (unsigned long long)kv : (unsigned long long)kv;
    if (dq < 0) { u = u * (unsigned long long)pow10ll(-dq); dq = 0; }
    pw = (unsigned long long)pow10ll(dq);
    r = u / pw;
    f = u % pw;
    for (i = 0; i < q; i++) {
        f = f * 2;
        r = r * 2 + (f >= pw);
        if (f >= pw) f = f - pw;
    }
    if (q < 0) r = r >> -q;
    return kv < 0 ? -(long long)r : (long long)r;
}

/* v / 2**q with dq decimal places, truncated toward zero */
static long long bin_scaled_dec(long long v, int q, int dq) {
    unsigned long long u;
    unsigned long long f;
    unsigned long long r;
    unsigned long long mask;
    int i;
    u = v < 0 ? 0ull - (unsigned long long)v : (unsigned long long)v;
    if (q < 0) { u = u << -q; q = 0; }
    if (dq < 0) {
        u = u / (unsigned long long)pow10ll(-dq);
        return v < 0 ? -(long long)u : (long long)u;
    }
    mask = (1ull << q) - 1;
    r = u >> q;
    f = u & mask;
    for (i = 0; i < dq; i++) {
        f = f * 10;
        r = r * 10 + (f >> q);
        f = f & mask;
    }
    return v < 0 ? -(long long)r : (long long)r;
}

/* a binary word scaled by 2**from, rescaled to 2**to: a fraction
 * dropped is truncated toward zero */
static int bin_rescale(int v, int from, int to) {
    int s;
    if (from == to) return v;
    if (to > from) {
        if (h_kind[v] == HI_ICONST) return iconst((int)((unsigned)h_val[v] << (to - from)));
        return bin(HI_SLL, v, iconst(to - from));
    }
    s = from - to;
    if (h_kind[v] == HI_ICONST) {
        int k;
        k = h_val[v];
        return iconst(k < 0 ? -(int)((0u - (unsigned)k) >> s) : k >> s);
    }
    /* a negative value biased by 2**s - 1 first, so the shift truncates */
    v = bin(HI_ADD, v, bin(HI_SRL, bin(HI_SRA, v, iconst(31)), iconst(32 - s)));
    return bin(HI_SRA, v, iconst(s));
}

/* CONVERT to FIXED BINARY with scale q: the word (G 9.6.1.2) */
static int bin_at(Val x, int q) {
    if (x.t.cx) x = cx_re(x);
    if (x.t.k == TK_FIXBIN) return bin_rescale(x.v, x.t.q, q);
    if (ty_float(x.t)) {
        if (q) x = flt_arith2(T_STAR, x, flt_const(ldexp(1.0, q), x.t), x.t);
        return flt_to_int(x);
    }
    if (x.t.k == TK_BIT) return bin_rescale(bit_to_fix(x).v, 0, q);
    if (x.t.k == TK_FIXDEC) {
        if (x.isk) return iconst((int)dec_scaled(x.kv, x.t.q, q));
        if (q) return call3("pli_dec2bin", dec_addr(&x), ddesc(x.t), iconst(q));
        return call2("pli_dec2int", dec_addr(&x), ddesc(x.t));
    }
    return x.v;
}

/* CONVERT to FIXED BINARY: the integer, a fraction truncated */
static int to_int(Val x) { return bin_at(x, 0); }

/* CONVERT to FIXED DECIMAL at the converted precision (G 9.2.3.2) */
static Val to_dec(Val x) {
    Val r;
    if (x.t.cx) x = cx_re(x);
    if (x.t.k == TK_FIXDEC) return x;
    memset(&r, 0, sizeof(r));
    r.t = ty_conv_fixed(x.t, TK_FIXDEC);
    if (h_kind[x.v] == HI_ICONST) return v_deck(bin_scaled_dec(h_val[x.v], x.t.q, r.t.q), r.t);
    r.v = dec_temp(r.t);
    if (x.t.q) call4("pli_bin2dec", r.v, ddesc(r.t), x.v, iconst(x.t.q));
    else call3("pli_int2dec", r.v, ddesc(r.t), x.v);
    return r;
}

/* r(rt) = a op b by the run time; b may be absent (unary), bd then
 * pli_dec's extra integer (ROUND's digits) */
static Val dec_op(int op, PTy rt, Val a, Val *b, int bd) {
    Val r;
    int args[8];
    memset(&r, 0, sizeof(r));
    r.t = rt;
    r.v = dec_temp(rt);
    args[0] = iconst(op);
    args[1] = r.v;
    args[2] = ddesc(rt);
    args[3] = dec_addr(&a);
    args[4] = ddesc(a.t);
    args[5] = b ? dec_addr(b) : iconst(0);
    args[6] = b ? ddesc(b->t) : iconst(bd);
    args[7] = iconst(hw_cond_line());
    call_n("pli_dec", 8, args);
    return r;
}

/* An arithmetic constant (G 2.5.4): FIXED DECIMAL(p,q), p every digit
 * written, q those after the point. */
static Val ex_num(Ast *e) {
    char *c;
    int p;
    int q;
    int dot;
    long long v;
    p = 0; q = 0; dot = 0; v = 0;
    if (e->flags & 0x100) return v_arith(iconst(atoi(e->s)), ty_fixbin(e->len));    /* 101B */
    if (e->flags & 0x200) return flt_const_text(e->s, ty_flt(TK_FLTBIN, e->len < N_FLTBIN ? e->len : N_FLTBIN));
    if (e->flags & 0x400) {
        /* 1.1B: the decimal value's exact, to FIXED BINARY(p,q) */
        Ast d;
        PTy t;
        d = *e;
        d.flags &= ~0x400;
        t = ty_fixbin(e->len);
        t.q = e->op;
        return fix_to(ex_num(&d), t);
    }
    for (c = e->s; *c; c++) {
        if (*c == '.') { dot = 1; continue; }
        if (*c == 'E' || *c == 'e') {
            /* FLOAT DECIMAL, its precision the mantissa's digits
             * (G 2.5.4, 4.x) */
            if (p < 1) p = 1;
            if (p > N_FLTDEC) p = N_FLTDEC;
            return flt_const_text(e->s, ty_flt(TK_FLTDEC, p));
        }
        p = p + 1;
        if (dot) q = q + 1;
        if (p <= 18) v = v * 10 + (*c - '0');
    }
    if (p > N_FIXDEC) {
        w_error("a FIXED DECIMAL constant has at most 15 digits (G 1.5.2 item 18: N is 15)");
        return v_bad();
    }
    return v_deck(v, ty_fixdec(p, q));
}

/* --- references: names, qualification, subscripts ------------------ */

static void ambiguous(char *nm) {
    char m[200];
    sprintf(m, "%s names more than one member here: qualify it (GC28-8201-4 Chapter 7)", nm);
    w_error(m);
}

/* The Sym a reference names (G 4.6.x): its first component a name of
 * an enclosing block, or a member of a structure declared there; each
 * later component a member, at any depth, of the last -- partial
 * qualification, which must name one member. */
/* set while a reference is resolved again for a listing (ref_visit):
 * the statement's own walk has said what was wrong with it */
static int resolve_quiet;

/* r a complete qualification: a major structure's name, then each
 * name a member directly of the last -- the one item it names, whatever
 * else it qualifies partially (GC28-8201-4 Chapter 7: "A.D refers to
 * the second D, since A.D is a complete qualification") */
static Sym *full_qual(Ast *r) {
    Blk *b;
    Sym *s;
    Ast *c;
    s = NULL;
    if (!r->z) return NULL;
    for (b = cur_env; b && !s; b = b->up) s = blk_find(b, r->s);
    if (!s || s->parent || s->ty.k != TK_STRUCT) return NULL;
    for (c = r->z; c; c = c->z) {
        Sym *m;
        if (s->ty.k != TK_STRUCT) return NULL;
        for (m = s->members; m; m = m->sib)
            if (m->name && strcmp(m->name, c->s) == 0) break;
        if (!m) return NULL;
        s = m;
    }
    return s;
}

/* A(*): as many asterisks as s has dimensions; s, or NULL if not */
static Sym *star_check(Ast *r, Sym *s) {
    Ast *c;
    int ns;
    ns = 0;
    for (c = r; c; c = c->z) ns += c->nstar;
    if (ns && ns != path_dims(s)) {
        char m[200];
        sprintf(m, "%s has %d dimension%s; %d subscript%s given", s->name, path_dims(s),
                path_dims(s) == 1 ? "" : "s", ns, ns == 1 ? "" : "s");
        if (!resolve_quiet) w_error(m);
        return NULL;
    }
    return s;
}

/* r = n1.n2...nk partially qualified: t a member named nk, and n1 ...
 * n(k-1) the names, in order, of some of its containing structures */
#define QUAL_MAX 16
static int qual_is(Sym *t, char **nm, int k) {
    int j;
    if (!t->name || strcmp(t->name, nm[k - 1]) != 0) return 0;
    j = k - 2;
    for (t = t->parent; t && j >= 0; t = t->parent)
        if (t->name && strcmp(t->name, nm[j]) == 0) j--;
    return j < 0;
}

static void qual_walk(Sym *t, char **nm, int k, int *cnt, Sym **f) {
    Sym *m;
    for (m = t->members; m; m = m->sib) {
        if (qual_is(m, nm, k)) { if (!*f) *f = m; *cnt = *cnt + 1; }
        if (m->members) qual_walk(m, nm, k, cnt, f);
    }
}

/* the one item a qualified reference names, the innermost block that
 * has any (GC28-8201-4 Chapter 7: unambiguous if it names one) --
 * HEAD.SKBF where several structures have a member HEAD and one of
 * them a SKBF; NULL, cnt 0, if there is none */
static Sym *qual_find(Ast *r, int *cnt) {
    char *nm[QUAL_MAX];
    int k;
    Ast *c;
    Blk *b;
    Sym *f;
    k = 0;
    for (c = r; c; c = c->z) {
        if (k == QUAL_MAX) { *cnt = 0; return NULL; }
        nm[k++] = c->s;
    }
    *cnt = 0;
    f = NULL;
    for (b = cur_env; b; b = b->up) {
        Sym *t;
        for (t = b->syms; t; t = t->next)
            if (t->ty.k == TK_STRUCT && !t->parent && t->name && strcmp(t->name, nm[0]) == 0) {
                /* a major structure named first: what it holds */
                qual_walk(t, nm + 1, k - 1, cnt, &f);
            } else if (t->ty.k == TK_STRUCT && !t->parent) qual_walk(t, nm, k, cnt, &f);
        if (*cnt) return f;
    }
    return NULL;
}

static Sym *resolve(Ast *r) {
    Sym *s;
    Blk *b;
    Ast *c;
    s = full_qual(r);
    if (s) return star_check(r, s);
    if (r->z) {
        int cnt;
        s = qual_find(r, &cnt);
        if (cnt > 1 && !resolve_quiet) {
            char nm[120];
            int n;
            n = 0;
            for (c = r; c && n < 100; c = c->z) n += snprintf(nm + n, sizeof(nm) - (size_t)n, "%s%s", c == r ? "" : ".", c->s);
            ambiguous(nm);
        }
        if (s) return star_check(r, s);
    }
    for (b = cur_env; b && !s; b = b->up) {
        Sym *t;
        int cnt;
        Sym *f;
        s = blk_find(b, r->s);
        if (s) break;
        cnt = 0;
        f = NULL;
        for (t = b->syms; t; t = t->next)
            if (t->ty.k == TK_STRUCT) member_find(t, r->s, &cnt, &f);
        if (cnt > 1 && !resolve_quiet) ambiguous(r->s);
        s = f;
    }
    if (!s) return NULL;
    for (c = r->z; c; c = c->z) {
        int cnt;
        Sym *f;
        if (s->ty.k != TK_STRUCT) {
            char m[200];
            sprintf(m, "%s is no structure: .%s qualifies nothing", s->name, c->s);
            if (!resolve_quiet) w_error(m);
            return NULL;
        }
        cnt = 0;
        f = NULL;
        member_find(s, c->s, &cnt, &f);
        if (!f) {
            char m[200];
            sprintf(m, "%s has no member %s", s->name, c->s);
            if (!resolve_quiet) w_error(m);
            return NULL;
        }
        if (cnt > 1 && !resolve_quiet) ambiguous(c->s);
        s = f;
    }
    return star_check(r, s);
}

/* the subscripts of a reference, from every component, in order */
static int ref_subs(Ast *r, Ast **subs, int max) {
    int n;
    Ast *c;
    Ast *a;
    n = 0;
    for (c = r; c; c = c->z)
        for (a = c->args; a; a = a->next)
            if (n < max) subs[n++] = a;
    return n;
}

static Sym *major_of(Sym *m) {
    while (m->parent) m = m->parent;
    return m;
}

/* the dimensions a member has with its structures' (an element of
 * an array of structures is subscripted by both) */
static int path_dims(Sym *m) {
    int n;
    n = 0;
    for (; m; m = m->parent) n = n + m->ndim;
    return n;
}

/* the address of the element m names with subscripts subs (all of its
 * dimensions and its structures'), or of m itself when it has none:
 * the major structure's base, each member's offset, each subscript
 * times its level's stride -- row-major, the last varying fastest */
/* a member's offset in its major structure */
static int root_off(Sym *m) {
    int off;
    off = 0;
    for (; m->parent; m = m->parent) off = off + m->off;
    return off;
}

static int lay_off(Sym *m, int root);
static int refer_bytes(Sym *r, int n);

/* REFER r's extent in the generation at root: what its REFER member
 * holds, or at ALLOCATE the value being given it */
static int refer_n(Sym *r, int root) {
    Sym *o;
    o = r->referto;
    if (r->allocset) return r->allocv;
    return to_int(load_at(bin(HI_ADD, root, lay_off(o, root)), o->ty, o));
}

/* REFER (G 7.7.5): the extent of member r is what the generation at
 * root holds in r's REFER member, read at each reference */
static void refer_values(Sym *r, int root) {
    Sym *o;
    int n;
    int i;
    o = r->referto;
    if (!o) return;
    sym_fresh(r);       /* first, or it would clear lenv after */
    n = refer_n(r, root);
    if (r->referk == 1) { r->lenv = n; return; }
    for (i = 0; i < r->ndim; i++) { r->lov[i] = iconst(r->lo[i]); r->extv[i] = iconst(r->ext[i]); }
    i = r->referk - 2;
    r->extv[i] = bin(HI_SUB, n, iconst(r->lo[i] - 1));
}

/* the bytes of the REFER member r when its extent is n (a value) */
static int refer_bytes(Sym *r, int n) {
    int b;
    int i;
    if (r->referk == 1) {
        if (r->ty.k == TK_BIT) return bin(HI_SRL, addi(n, 7), iconst(3));
        return r->ty.var ? addi(n, 2) : n;
    }
    b = iconst(r->size);
    for (i = 0; i < r->ndim; i++)
        b = vmul(b, i == r->referk - 2 ? bin(HI_SUB, n, iconst(r->lo[i] - 1)) : iconst(r->ext[i]));
    return b;
}

/* A dynlay structure's offsets (REFER not last, beyond G): the layout
 * struct_layout makes, walked in order at run time, each REFER member
 * its generation's bytes and every member after it aligned as there.
 * A constant until the first REFER member. */
typedef struct { int dyn; int c; int v; } LOff;

static LOff lo_align(LOff o, int a) {
    if (a <= 1) return o;
    if (!o.dyn) o.c = align_up(o.c, a);
    else o.v = bin(HI_AND, addi(o.v, a - 1), iconst(-a));
    return o;
}

static LOff lo_add(LOff o, int c, int v) {
    if (v < 0) {
        if (o.dyn) o.v = addi(o.v, c); else o.c += c;
        return o;
    }
    o.v = o.dyn ? bin(HI_ADD, o.v, v) : addi(v, o.c);
    o.dyn = 1;
    return o;
}

static int in_tree(Sym *m, Sym *x) {
    for (; m; m = m->parent) if (m == x) return 1;
    return 0;
}

/* through s's members from *cur to target (1) or the end (0) */
static int lay_walk(Sym *s, LOff *cur, Sym *target, int root) {
    Sym *x;
    for (x = s->members; x; x = x->sib) {
        *cur = lo_align(*cur, x->align);
        if (!x->hasref && !x->referk) {
            if (target && in_tree(target, x)) { *cur = lo_add(*cur, root_off(target) - root_off(x), -1); return 1; }
            *cur = lo_add(*cur, x->size * own_nelem(x), -1);
            continue;
        }
        if (x == target) return 1;
        if (x->referk) { *cur = lo_add(*cur, 0, refer_bytes(x, refer_n(x, root))); continue; }
        if (lay_walk(x, cur, target, root)) return 1;
        *cur = lo_align(*cur, x->align);
    }
    return 0;
}

/* member m's offset in the generation at root (a value) */
static int lay_off(Sym *m, int root) {
    LOff c;
    if (!major_of(m)->dynlay) return iconst(root_off(m));
    memset(&c, 0, sizeof(c));
    lay_walk(major_of(m), &c, m, root);
    return c.dyn ? c.v : iconst(c.c);
}

/* the bytes of a dynlay generation at root */
static int lay_size(Sym *s, int root) {
    LOff c;
    memset(&c, 0, sizeof(c));
    lay_walk(s, &c, NULL, root);
    c = lo_align(c, s->align);
    return c.dyn ? c.v : iconst(c.c);
}

/* iSUB's values while an element of a correspondence-defined array
 * is found in its base: the element's subscripts */
static int isub_v[MAX_DIM];
static int isub_n;

static int def_corr(Sym *s);
static int corr_addr(Sym *s, Ast **subs, int nsub);

static int member_addr(Sym *m, Ast **subs, int nsub) {
    Sym *path[64];
    int np;
    int i;
    int k;
    int addr;
    int off;
    char msg[200];
    int dynoff;
    if (!m->parent && m->sc == SC_DEFINED && def_corr(m)) return corr_addr(m, subs, nsub);
    np = 0;
    for (; m && np < 64; m = m->parent) path[np++] = m;
    addr = sym_addr(path[np - 1]);
    if (path[0]->referk) refer_values(path[0], addr);
    dynoff = path[np - 1]->dynlay ? lay_off(path[0], addr) : -1;
    off = 0;
    k = 0;
    if (nsub != path_dims(path[0])) {
        sprintf(msg, "%s has %d dimension%s; %d subscript%s given", path[0]->name, path_dims(path[0]),
                path_dims(path[0]) == 1 ? "" : "s", nsub, nsub == 1 ? "" : "s");
        w_error(msg);
        return addr;
    }
    for (i = np - 1; i >= 0; i--) {
        Sym *L;
        int strides[MAX_DIM];
        int stride;
        int d;
        L = path[i];
        if (L->parent && L->adyn) addr = m_at(L, addr);
        else if (L->parent) off = off + L->off;
        stride = (L->dyn || len_dyn(L) || L->adyn) ? elem_bytes_v(L) : iconst(L->size > 0 ? L->size : ty_bytes(L->ty));
        for (d = L->ndim - 1; d >= 0; d--) { strides[d] = stride; stride = vmul(stride, dim_ext(L, d)); }
        for (d = 0; d < L->ndim; d++) {
            Val x;
            int t;
            if (subs[k]->k == E_REF && strcmp(subs[k]->s, "*") == 0) {
                w_error("cross-sections are not Subset G here (G App. D.7.2 item 11)");
                k = k + 1;
                continue;
            }
            x = ex(subs[k]);
            k = k + 1;
            if (!need_arith(&x, "a subscript")) continue;
            t = bin(HI_SUB, to_int(x), dim_lo(L, d));
            if (cond_enabled(C_SUBSCRIPTRANGE))
                /* SUBSCRIPTRANGE (beyond G): t - lo not below the extent,
                 * unsigned; the ON-unit's normal return is ERROR */
                raise_if(bin(HI_XOR, bin(HI_SLTU, t, dim_ext(L, d)), iconst(1)), C_SUBSCRIPTRANGE, 520);
            t = vmul(t, strides[d]);
            addr = hi_emit(HI_ADD, TY_INT, addr, t, 0, NULL);
        }
    }
    if (dynoff >= 0) return bin(HI_ADD, addr, dynoff);
    return addi(addr, off);
}

/* a member's base address when none of its structures has dimensions
 * (whole-array operations on it) */
static int base_addr(Sym *m) {
    int off;
    int root;
    Sym *t;
    off = 0;
    for (t = m; t->parent; t = t->parent) off = off + t->off;
    root = sym_addr(t);
    if (m->referk) refer_values(m, root);
    if (t->dynlay && m != t) return bin(HI_ADD, root, lay_off(m, root));
    if (t->adyn && m != t) {
        Sym *path[64];
        int np;
        np = 0;
        for (t = m; t->parent && np < 64; t = t->parent) path[np++] = t;
        while (np > 0) root = m_at(path[--np], root);
        return root;
    }
    return addi(root, off);
}

/* A reference as a target or an argument: its address and type.  0 if
 * it names no scalar variable element (an aggregate: *sp says which). */
static int ref_addr(Ast *r, int *addr, PTy *t, Sym **sp) {
    Sym *s;
    Ast *subs[64];
    int n;
    char m[200];
    s = resolve(r);
    *sp = s;
    if (!s) {
        sprintf(m, "%s is not declared (G App. D.5.2)", r->s);
        w_error(m);
        return 0;
    }
    if (s->kind != SK_VAR) return 0;
    *t = s->ty;
    n = ref_subs(r, subs, 64);
    if (n == 0 && path_dims(s) > 0) return 0;        /* a whole array */
    if (s->ty.k == TK_STRUCT && n < path_dims(s)) return 0;
    if (s->ty.k == TK_STRUCT && n == 0) return 0;    /* a whole structure */
    if (n > 0 && path_dims(s) == 0) {
        sprintf(m, "%s is not an array", s->name);
        w_error(m);
        return 0;
    }
    if (r->cv && major_of(s)->sc != SC_BASED) {
        sprintf(m, "%s is not BASED: a locator qualifies BASED variables (G 4.x)", s->name);
        w_error(m);
    }
    cur_loc = r->cv;
    *addr = member_addr(s, subs, n);
    cur_loc = NULL;
    return s->ty.k != TK_STRUCT;
}

/* GENERIC (full PL/I's, beyond G): the first member whose WHEN
 * descriptors match the arguments, one each -- every attribute a
 * descriptor writes is the argument's, a precision or length written
 * equal, * anything (SC26-3114 "GENERIC attribute").  An argument's
 * type is known before code for it: a variable, member or element,
 * or a constant. */
static int static_ty(Ast *a, PTy *t, int *ndim) {
    Ast *c;
    Sym *s;
    *ndim = 0;
    while (a && a->k == E_UN && (a->op == T_MINUS || a->op == T_PLUS) && a->x && a->x->k == E_NUM) a = a->x;
    if (!a) return 0;
    if (a->k == E_NUM) {
        char *p;
        int n;
        int q;
        int dot;
        if (a->flags & 0x100) { *t = ty_fixbin(a->len); return 1; }
        if (a->flags & 0x200) { *t = ty_flt(TK_FLTBIN, a->len < N_FLTBIN ? a->len : N_FLTBIN); return 1; }
        if (a->flags & 0x400) { *t = ty_fixbin(a->len); t->q = a->op; return 1; }
        n = 0; q = 0; dot = 0;
        for (p = a->s; *p && *p != 'E' && *p != 'e'; p++) {
            if (*p == '.') { dot = 1; continue; }
            n++;
            if (dot) q++;
        }
        if (*p) { *t = ty_flt(TK_FLTDEC, n); return 1; }
        *t = ty_fixdec(n, q);
        return 1;
    }
    if (a->k == E_STR) { *t = ty_char(a->len, 0); return 1; }
    if (a->k == E_BSTR) { *t = ty_bit(a->len); return 1; }
    if (a->k != E_REF) return 0;
    s = resolve(a);
    if (!s || (s->kind != SK_VAR && s->kind != SK_CONST) || s->ty.k == 0) return 0;
    *t = s->ty;
    for (c = a; c; c = c->z) if (c->hasargs) return 1;
    *ndim = path_dims(s);
    return 1;
}

static int desc_match(Attr *d, PTy t, int ndim) {
    int h;
    int fixed;
    int n;
    if (d->nulldesc) return 1;
    if (d->ndim != ndim) return 0;
    h = d->has;
    fixed = t.k == TK_FIXBIN || t.k == TK_FIXDEC;
    if ((h & AT_FIXED) && !fixed) return 0;
    if ((h & AT_FLOAT) && t.k != TK_FLTBIN && t.k != TK_FLTDEC) return 0;
    if ((h & AT_BINARY) && t.k != TK_FIXBIN && t.k != TK_FLTBIN) return 0;
    if ((h & AT_DECIMAL) && t.k != TK_FIXDEC && t.k != TK_FLTDEC) return 0;
    if ((h & AT_CHAR) && t.k != TK_CHAR) return 0;
    if ((h & AT_BIT) && t.k != TK_BIT) return 0;
    if ((h & AT_VARYING) && !t.var) return 0;
    if ((h & AT_POINTER) && t.k != TK_PTR) return 0;
    if ((h & AT_PREC) && (d->p != t.p || (fixed && d->q != t.q))) return 0;
    if (d->lenx && (!const_int(d->lenx, &n) || n != t.len)) return 0;
    return 1;
}

static Sym *generic_pick(Sym *g, Ast *ref) {
    Attr *a;
    PTy t[64];
    int nd[64];
    int n;
    int i;
    int k;
    Ast *x;
    char m[300];
    a = g->at;
    n = 0;
    for (x = ref->hasargs ? ref->args : NULL; x; x = x->next) {
        if (n >= 64 || !static_ty(x, &t[n], &nd[n])) {
            sprintf(m, "an argument of GENERIC %s is a variable or a constant here, its type known before it is evaluated", g->name);
            w_error(m);
            return NULL;
        }
        n++;
    }
    for (i = 0; i < a->ngen; i++) {
        if (a->gnd[i] != n) continue;
        for (k = 0; k < n; k++)
            if (!desc_match(&a->gdesc[i][k], t[k], nd[k])) break;
        if (k == n) {
            Sym *s;
            s = lookup(g->blk, a->gname[i]);
            if (!s || (s->kind != SK_PROC && !(s->kind == SK_VAR && s->ty.k == TK_ENTRY))) {
                sprintf(m, "%s, of GENERIC %s, is not declared an entry", a->gname[i], g->name);
                w_error(m);
                return NULL;
            }
            return s;
        }
    }
    sprintf(m, "no entry of GENERIC %s is for these arguments", g->name);
    w_error(m);
    return NULL;
}

/* set by ex_ref_val's variable path, last: the value it returns is a
 * pictured variable's (a built-in or a call on such a reference gives a
 * value of its own, and must not keep the characters) */
static int ex_ref_picvar;

static Val ex_ref_val(Ast *e);

static Val ex_ref(Ast *e) {
    Val r;
    int mine;
    ex_ref_picvar = 0;
    r = ex_ref_val(e);
    mine = ex_ref_picvar;
    ex_ref_picvar = 0;
    if (!mine) { r.pica = 0; r.picn = 0; }
    return r;
}

static Val ex_ref_val(Ast *e) {
    Sym *s;
    int addr;
    PTy t;
    char m[200];
    if (strcmp(e->s, "*") == 0) { w_error("* is not an expression here"); return v_bad(); }
    if ((s = entry_member(e)) != NULL) return call_entry_var(s, e, 1);
    s = e->z ? NULL : lookup(cur_env, e->s);
    if (s && s->kind == SK_CONST) {
        /* a named constant: its VALUE, as the declared type (a
         * constant still, when it can be) */
        Val x;
        Blk *save;
        save = cur_env;
        cur_env = s->blk;
        x = ex(s->at->value);
        cur_env = save;
        if (s->ty.k == 0) return x;
        if (ty_fixed(s->ty) && ty_arith(x.t)) return fix_to(x, s->ty);
        if (ty_float(s->ty) && ty_arith(x.t)) return to_flt(x, s->ty);
        return x;
    }
    if (!s && !e->z) {
        /* a member named alone, or a built-in */
        Sym *f;
        Blk *b;
        int cnt;
        cnt = 0;
        f = NULL;
        for (b = cur_env; b && !f; b = b->up) {
            Sym *x;
            for (x = b->syms; x; x = x->next)
                if (x->ty.k == TK_STRUCT) member_find(x, e->s, &cnt, &f);
        }
        if (!f) {
            int done;
            Val r;
            if (!e->hasargs) {
                /* G 4.5.4 Case 2.2.2: only a name with arguments is
                 * declared BUILTIN by its context; NULL alone is
                 * undeclared, NULL() or DECLARE NULL BUILTIN is not */
                r = builtin(e, &done);
                if (done && !pl_strict) {
                    /* IBM's implicit declaration (beyond G): the
                     * built-in, as implicit_decls leaves it */
                    sprintf(m, "%s is not declared: the built-in, as IBM's compilers declare it implicitly (G 4.5.4: %s() or DECLARE %s BUILTIN)", e->s, e->s, e->s);
                    pl_msg_at(e->line, "warning: ", m);
                    return r;
                }
                if (done) sprintf(m, "%s is not declared: a built-in function is written %s() or declared BUILTIN (G 4.5.4)", e->s, e->s);
                else if (f_builtin_untaken(e->s)) f_builtin_msg(m, e->s);
                else sprintf(m, "%s is not declared (G App. D.5.2)", e->s);
                w_error(m);
                return v_bad();
            }
            r = builtin(e, &done);
            if (done) return r;
            if (f_builtin_untaken(e->s)) {
                /* IBM's would take it as the built-in: never an
                 * external entry that the link step cannot find */
                f_builtin_msg(m, e->s);
                w_error(m);
                return v_bad();
            }
            if (!pl_strict) {
                /* IBM's: a name with arguments, no built-in, is an
                 * external entry by its context */
                Sym *p;
                p = imp_entry(e, 1);
                return call_proc(p, e, 1);
            }
            sprintf(m, "%s is not declared (G App. D.5.2)", e->s);
            w_error(m);
            return v_bad();
        }
    }
    if (s && s->kind == SK_GENERIC) {
        s = generic_pick(s, e);
        if (!s) return v_bad();
        if (s->kind == SK_VAR && s->ty.k == TK_ENTRY && e->hasargs && !e->z) return call_entry_var(s, e, 1);
    }
    if (s && s->kind == SK_BUILTIN) {
        int done;
        Val r;
        r = builtin(e, &done);
        if (done) return r;
    }
    if (s && s->kind == SK_PROC) {
        if (!e->hasargs && !s->proc->ret) return entry_value(s);   /* no RETURNS: its value */
        return call_proc(s, e, 1);
    }
    if (s && s->kind == SK_VAR && s->ty.k == TK_ENTRY && e->hasargs && !e->z) return call_entry_var(s, e, 1);
    if (s && s->kind == SK_LABEL) {
        /* a label value: its activation's jmp_buf and its number */
        Val r;
        memset(&r, 0, sizeof(r));
        if (!s->lidx) { w_error("this label's value is not known here"); return v_bad(); }
        r.t.k = TK_LABEL;
        r.v = jb_of(s->blk->proc);
        r.vhi = iconst(s->lidx);
        return r;
    }
    if (s && s->kind == SK_FILE) return file_const(s);
    if (s && s->kind == SK_VAR && s->iscond) {
        sprintf(m, "%s is a CONDITION: it names a condition, it has no value", s->name);
        w_error(m);
        return v_bad();
    }
    if (s && s->kind != SK_VAR) {
        sprintf(m, "%s is not a value here", s->name);
        w_error(m);
        return v_bad();
    }
    if (!ref_addr(e, &addr, &t, &s)) {
        if (s && s->ty.k == TK_STRUCT) sprintf(m, "%s is a structure: structure expressions are not Subset G (G App. D.7.2)", s->name);
        else if (s && path_dims(s) > 0) sprintf(m, "%s is an array: array expressions are not Subset G (G App. D.7.2 item 11)", s->name);
        else return v_bad();
        w_error(m);
        return v_bad();
    }
    sym_fresh(s);
    if (t.k == TK_PIC) {
        Val r;
        r = load_at(addr, t, s);
        r.pica = addr;
        r.picn = ty_bytes(t);
        ex_ref_picvar = 1;
        return r;
    }
    return load_at(addr, t, s);
}

/* the ENTRY variable or procedure a reference names, for an ENTRY
 * target or argument: its value; 0 if it names neither */
static int entry_ref_value(Ast *e, Val *out) {
    Sym *s;
    if (!e || e->k != E_REF || e->hasargs || e->z || e->cv) return 0;
    s = lookup(cur_env, e->s);
    if (s && s->kind == SK_PROC) { *out = entry_value(s); return 1; }
    return 0;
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
 * its converted decimal precision, then the pictures of 9.6.1.5 --
 * p+3 characters, right-justified. */
static Val to_char_val(Val x) {
    Val r;
    PTy d;
    int buf;
    if (x.picn > 0) {
        /* a pictured variable (a COMPLEX one's: both images, as F
         * has it): its characters (CONVERT-TO-CHARACTER
         * Case 4), copied -- an argument's dummy, say, is not the
         * variable.  They were its FIXED DECIMAL value's: C = K, K
         * PICTURE '9999', gave '      2', and KEYFROM(K) blanks. */
        buf = char_temp(x.picn);
        call3("memmove", buf, x.pica, iconst(x.picn));
        memset(&r, 0, sizeof(r));
        r.v = buf;
        r.t = ty_char(x.picn, 0);
        r.len = iconst(x.picn);
        return r;
    }
    if (x.t.cx) {
        /* COMPLEX (GC28-8201-4 Section F): the real part's string, the
         * imaginary part's -- its blanks gone, signed -- and I, then
         * those blanks */
        Val a;
        Val b;
        int n;
        int args[5];
        a = to_char_val(cx_re(x));
        b = to_char_val(cx_im(x));
        n = a.t.len + b.t.len + 2;
        buf = char_temp(n);
        args[0] = buf; args[1] = a.v; args[2] = a.len; args[3] = b.v; args[4] = b.len;
        memset(&r, 0, sizeof(r));
        r.v = buf;
        r.len = call_n("pli_cx_char", 5, args);
        r.t = ty_char(n - 1, 0);      /* the parts' lengths and 1 */
        return r;
    }
    if (ty_float(x.t)) return flt_to_char(x);
    if (x.t.k == TK_BIT) return bit_to_char(x);
    if (x.t.k == TK_FIXBIN && x.t.q) x = to_dec(x);
    d = x.t.k == TK_FIXBIN ? ty_conv_fixed(x.t, TK_FIXDEC) : x.t;
    buf = char_temp(fix_width(d.p, d.q));
    if (x.t.k == TK_FIXDEC) call3("pli_dec2char", buf, dec_addr(&x), ddesc(x.t));
    else call4("pli_fix2char", buf, x.v, iconst(d.p), iconst(d.q));
    memset(&r, 0, sizeof(r));
    r.v = buf;
    r.t = ty_char(fix_width(d.p, d.q), 0);
    r.len = iconst(fix_width(d.p, d.q));
    return r;
}

/* a decimal operand of binary arithmetic: converted to FIXED BINARY
 * at its converted precision first (G 9.2.3.2) -- a negative scale's
 * a multiple of a power of 2 then, as PL/I (F) has it (FIXED
 * DECIMAL(5,-2) 1234500 is FIXED BINARY(18,-7) 1234432) */
static Val bin_operand(Val x) {
    PTy t;
    if (x.t.k != TK_FIXDEC) return x;
    t = ty_conv_fixed(x.t, TK_FIXBIN);
    return v_arith(bin_at(x, t.q), t);
}

/* + - * / of fixed operands (G 9.4.2.1, .5, .11, .16): the result's
 * base the derived common one, its precision G's rule for the
 * operator; binary in a register, decimal by the run time -- or now,
 * when both are constants and the result is exact in 18 digits. */
static Val ex_arith2(int op, Val x, Val y) {
    int k;
    PTy xt0;
    PTy yt0;
    PTy a;
    PTy b;
    PTy r;
    if (x.t.cx || y.t.cx) return cx_arith2(op, x, y);
    if (ty_float(x.t) || ty_float(y.t)) return flt_arith2(op, x, y, flt_common(x.t, y.t));
    k = common_k(x.t, y.t);
    xt0 = x.t;
    yt0 = y.t;
    if (k == TK_FIXBIN) { x = bin_operand(x); y = bin_operand(y); }
    a = ty_conv_fixed(x.t, k);
    b = ty_conv_fixed(y.t, k);
    r = ty_fixed_k(k, 0, 0);
    switch (op) {
    case T_PLUS:
    case T_MINUS:
        r.p = imin(nmax(k), imax(a.p - a.q, b.p - b.q) + imax(a.q, b.q) + 1);
        r.q = imax(a.q, b.q);
        break;
    case T_STAR:
        r.p = imin(nmax(k), a.p + b.p + 1);
        r.q = a.q + b.q;
        break;
    case T_SLASH:
        if (k == TK_FIXBIN) {
            /* G 9.4.2.5 forbids it: the quotient is FIXED BINARY(N,
             * N-p+q-s), and a scale is FIXED DECIMAL's alone (App.
             * D.5.1).  IBM takes it: the dividend shifted left N-p
             * places, which it holds, and divided (SC26-3114-01) */
            int u;
            int w;
            if (pl_strict) {
                if (xt0.k == TK_FIXBIN && yt0.k == TK_FIXBIN)
                    w_error("/ between FIXED BINARY operands is not Subset G (G 9.4.2.5): DIVIDE or MOD");
                else
                    w_error("this / is FIXED BINARY with a fraction, not Subset G (G 9.4.2.5, App. D.5.1): DIVIDE or MOD");
                return v_bad();
            }
            r.p = N_FIXBIN;
            r.q = N_FIXBIN - a.p + a.q - b.q;
            if (r.q < -128) {
                w_error("this / would have a binary scale below -128");
                return v_bad();
            }
            u = bin_rescale(bin_at(x, a.q), a.q, r.q + b.q);
            w = bin_at(y, b.q);
            check_zdiv(w);
            return v_arith(bin(HI_DIV, u, w), r);
        }
        r.p = N_FIXDEC;
        r.q = N_FIXDEC - a.p + a.q - b.q;
        if (r.q < 0 && (pl_strict || r.q < -128)) {
            /* IBM's: a negative scale, the quotient a multiple of
             * 10**-q (SC26-3114-01 Table 15) */
            w_error("this / would have a negative scale (G 9.4.2.5): DIVIDE gives the precision");
            return v_bad();
        }
        break;
    default:
        return v_bad();
    }
    if (k == TK_FIXBIN) {
        int xv;
        int yv;
        if (op == T_STAR && r.q > N_FIXBIN) {
            w_error("this * would have a binary scale past 31: not yet taken");
            return v_bad();
        }
        xv = bin_at(x, op == T_STAR ? a.q : r.q);
        yv = bin_at(y, op == T_STAR ? b.q : r.q);
        return v_arith(bin(op == T_PLUS ? HI_ADD : op == T_MINUS ? HI_SUB : HI_MUL, xv, yv), r);
    }
    x = to_dec(x);
    y = to_dec(y);
    if (x.isk && y.isk && op != T_SLASH) {
        long long u;
        long long w;
        long long z;
        if (op == T_STAR) {
            z = x.kv * y.kv;
            if ((x.kv == 0 || z / x.kv == y.kv) && z > -pow10ll(r.p) && z < pow10ll(r.p) && x.t.p + y.t.p <= 18)
                return v_deck(z, r);
        } else {
            u = x.kv * pow10ll(r.q - x.t.q);
            w = y.kv * pow10ll(r.q - y.t.q);
            z = op == T_PLUS ? u + w : u - w;
            if (z > -pow10ll(r.p) && z < pow10ll(r.p)) return v_deck(z, r);
        }
    }
    return dec_op(op == T_PLUS ? DOP_ADD : op == T_MINUS ? DOP_SUB : op == T_STAR ? DOP_MUL : DOP_DIV,
                  r, x, &y, 0);
}

/* prefix - (G 9.3.2.1) */
static Val ex_neg(Val x) {
    if (x.t.cx) return cx_make(ex_neg(cx_re(x)), ex_neg(cx_im(x)));
    if (ty_float(x.t)) return flt_neg(x);
    if (x.t.k == TK_FIXBIN) return v_arith(hi_emit(HI_NEG, TY_INT, x.v, -1, 0, NULL), x.t);
    if (x.isk) return v_deck(-x.kv, x.t);
    return dec_op(DOP_NEG, x.t, x, NULL, 0);
}

/* one character: a length known here to be 1 */
static int is_one(int len) { return h_kind[len] == HI_ICONST && h_val[len] == 1; }

static int char_at(int a) { return hi_emit(HI_LOAD, TY_CHAR | TY_UNSIGNED, a, -1, 0, NULL); }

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

/* v(1:vlen) into addr(1:len), blanks after it: one character into one
 * is a byte's load and store */
static void char_move(int addr, int len, int v, int vlen) {
    if (is_one(len) && is_one(vlen)) hi_emit(HI_STORE, TY_CHAR, addr, char_at(v), 0, NULL);
    else call4("pli_cmove", addr, len, v, vlen);
}

static Val ex_compare(int op, Val x, Val y) {
    char m[200];
    char a[64];
    char b[64];
    if ((x.t.cx || y.t.cx) && ty_arith(x.t) && ty_arith(y.t)) {
        /* COMPLEX: = and ^= alone, both parts (GC28-8201-4 Section F) */
        int r;
        if (op != T_EQ && op != T_NE) { w_error("COMPLEX values are compared by = and ^= alone (GC28-8201-4)"); return v_bad(); }
        r = bin(HI_AND, ex_compare(T_EQ, cx_re(x), cx_re(y)).v, ex_compare(T_EQ, cx_im(x), cx_im(y)).v);
        return v_bit(op == T_EQ ? r : bin(HI_XOR, r, iconst(1)));
    }
    if (ty_arith(x.t) && ty_arith(y.t) && (ty_float(x.t) || ty_float(y.t)))
        return v_bit(flt_compare(op, x, y));
    if (ty_fixed(x.t) && ty_fixed(y.t)) {
        int c;
        if (common_k(x.t, y.t) == TK_FIXBIN) {
            int q;
            x = bin_operand(x);
            y = bin_operand(y);
            q = imax(x.t.k == TK_FIXBIN ? x.t.q : 0, y.t.k == TK_FIXBIN ? y.t.q : 0);
            return v_bit(bin(cmp_op(op), bin_at(x, q), bin_at(y, q)));
        }
        x = to_dec(x);
        y = to_dec(y);
        c = call4("pli_dec_cmp", dec_addr(&x), ddesc(x.t), dec_addr(&y), ddesc(y.t));
        return v_bit(bin(cmp_op(op), c, iconst(0)));
    }
    if (x.t.k == TK_CHAR && y.t.k == TK_CHAR) {
        int c;
        if (is_one(x.len) && is_one(y.len))
            return v_bit(bin(cmp_op(op), char_at(x.v), char_at(y.v)));
        c = call4("pli_ccmp", x.v, x.len, y.v, y.len);
        return v_bit(bin(cmp_op(op), c, iconst(0)));
    }
    if (x.t.k == TK_BIT && y.t.k == TK_BIT)
        return v_bit(bit_compare(op, x, y));
    if ((x.t.k == TK_LABEL && y.t.k == TK_LABEL) || (x.t.k == TK_ENTRY && y.t.k == TK_ENTRY)) {
        int c;
        if (op != T_EQ && op != T_NE) { w_error("labels compare by = and ^= alone"); return v_bit(iconst(0)); }
        c = bin(HI_AND, bin(HI_SEQ, x.v, y.v), bin(HI_SEQ, x.vhi, y.vhi));
        return v_bit(op == T_EQ ? c : bin(HI_XOR, c, iconst(1)));
    }
    if (x.t.k == TK_OFFSET && y.t.k == TK_OFFSET) {
        if (op != T_EQ && op != T_NE) { w_error("offsets compare by = and ^= alone"); return v_bit(iconst(0)); }
        return v_bit(bin(cmp_op(op), x.v, y.v));
    }
    if (x.t.k == TK_PTR && y.t.k == TK_PTR) {
        if (op != T_EQ && op != T_NE) { w_error("pointers compare by = and ^= alone"); return v_bit(iconst(0)); }
        return v_bit(bin(cmp_op(op), x.v, y.v));
    }
    if (ibm_conv()) {
        /* IBM's: arithmetic with a string compares arithmetically, a
         * bit string with characters as characters */
        int sx;
        int sy;
        sx = x.t.k == TK_CHAR || x.t.k == TK_BIT;
        sy = y.t.k == TK_CHAR || y.t.k == TK_BIT;
        ibm_pair(&x, &y);
        if (ty_arith(x.t) && ty_arith(y.t)) return ex_compare(op, x, y);
        if (ty_arith(x.t) && sy) return ex_compare(op, x, ibm_arith(y));
        if (sx && ty_arith(y.t)) return ex_compare(op, ibm_arith(x), y);
        if (sx && sy) return ex_compare(op, ibm_char(x), ibm_char(y));
    }
    ty_name(x.t, a); ty_name(y.t, b);
    if (ty_arith(x.t) && ty_arith(y.t)) sprintf(m, "comparing %s with %s is not yet taken (P2)", a, b);
    else sprintf(m, "%s and %s are not comparable: both arithmetic, both strings of a kind (G App. D.7.2)", a, b);
    w_error(m);
    return v_bit(iconst(0));
}

/* a bit string's truth: BIT(1) its bit; IBM's BIT(n) any 1 in it */
static int bit_truth(Val x) {
    if (!x.mem || x.t.len == 1) return bit_reg(x);
    return call3("pli_every", x.v, x.len, iconst(1));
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
    if (!need_bit(&x, e->op == T_ANDTHEN ? "&:" : "|:")) return v_bit(iconst(0));
    x = v_bit(bit_truth(x));
    hi_emit(HI_STORE, TY_INT, t, x.v, 0, NULL);
    bthen = hir_new_block();
    bend = hir_new_block();
    if (e->op == T_ANDTHEN) hi_emit(HI_BRC, TY_VOID, x.v, bthen, bend, NULL);
    else hi_emit(HI_BRC, TY_VOID, x.v, bend, bthen, NULL);
    begin_blk(bthen);
    y = ex(e->y);
    if (need_bit(&y, e->op == T_ANDTHEN ? "&:" : "|:")) hi_emit(HI_STORE, TY_INT, t, bit_truth(y), 0, NULL);
    goto_blk(bend);
    begin_blk(bend);
    return v_bit(hi_emit(HI_LOAD, TY_INT, t, -1, 0, NULL));
}

static Val ex_cat(Val x, Val y) {
    Val r;
    int n;
    int buf;
    if (x.t.k == TK_BIT && y.t.k == TK_BIT) return bit_cat(x, y);
    if (ibm_conv() && (x.t.k != TK_CHAR || y.t.k != TK_CHAR) &&
        (x.t.k == TK_CHAR || x.t.k == TK_BIT || ty_arith(x.t)) && (y.t.k == TK_CHAR || y.t.k == TK_BIT || ty_arith(y.t))) {
        /* IBM's: not both bits, so both characters */
        x = ibm_char(x);
        y = ibm_char(y);
    }
    if (x.t.k != TK_CHAR || y.t.k != TK_CHAR) {
        w_error("|| takes two character strings or two bit strings in Subset G (G App. D.7.2)");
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
    case E_IMAG: {
        /* 27I: 0 and the constant (GC28-8201-4 Chapter 3) */
        Val im;
        im = ex(e->x);
        if (!ty_arith(im.t)) return v_bad();
        return cx_make(zero_of(im.t), im);
    }
    case E_ISUB:
        if (e->op > isub_n) {
            w_error(isub_n ? "iSUB: i is at most the defined array's dimensions (GC28-8201-4 Section I)"
                           : "iSUB is in the subscripts of a DEFINED attribute's base (GC28-8201-4 Section I)");
            return v_bad();
        }
        return v_arith(isub_v[e->op - 1], ty_fixbin(31));
    case E_HV:
        if (e->op == 2) return hv_pool[e->len];
        if (e->op == 1) {
            Val r;
            memset(&r, 0, sizeof(r));
            r.v = e->len;
            r.len = e->eidx;
            r.t = ty_char(-1, 0);
            return r;
        }
        return v_arith(e->len, ty_fixbin(31));
    case E_STR: {
        Val r;
        memset(&r, 0, sizeof(r));
        r.v = hi_emit(HI_SADDR, TY_INT, -1, -1, f77_intern_str(e->s, e->len), NULL);
        r.len = iconst(e->len);
        r.t = ty_char(e->len, 0);
        return r;
    }
    case E_BSTR:
        return bit_const(e);
    case E_REF: return ex_ref(e);
    case E_UN:
        x = ex(e->x);
        if (e->op == T_NOT) {
            if (!need_bit(&x, "^")) return v_bit(iconst(0));
            return bit_not(x);
        }
        if (!need_arith(&x, e->op == T_MINUS ? "prefix -" : "prefix +")) return v_bad();
        if (e->op == T_MINUS) return ex_neg(x);
        x.pica = 0;         /* +K is K's arithmetic value */
        x.picn = 0;
        return x;
    case E_BIN:
        if (e->op == T_ANDTHEN || e->op == T_ORELSE) return ex_shortcircuit(e);
        x = ex(e->x);
        y = ex(e->y);
        wl_line = e->line;
        switch (e->op) {
        case T_PLUS: case T_MINUS: case T_STAR: case T_SLASH:
            ibm_pair(&x, &y);
            if (!need_arith(&x, "+, -, * and /") || !need_arith(&y, "+, -, * and /")) return v_bad();
            return ex_arith2(e->op, x, y);
        case T_POWER:
            ibm_pair(&x, &y);
            if (!need_arith(&x, "**") || !need_arith(&y, "**")) return v_bad();
            return ex_power(x, y);
        case T_CAT:
            return ex_cat(x, y);
        case T_AND: case T_OR: case T_NOT:
            if (!need_bit(&x, "a logical operator") || !need_bit(&y, "a logical operator")) return v_bit(iconst(0));
            return bit_logic(e->op, x, y);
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
    int r;
    save = dyn_begin();
    x = ex(e);
    if (ibm_conv() && x.t.k != TK_BIT && (ty_arith(x.t) || x.t.k == TK_CHAR)) x = to_bits(x);
    if (ibm_conv() && x.t.k == TK_BIT && x.mem && x.t.len != 1) {
        /* IBM's: a test true if any bit is 1 */
        r = bit_truth(x);
        dyn_end(save);
        return r;
    }
    if (x.t.k != TK_BIT || (x.mem && x.t.len != 1)) {
        char m[160];
        char a[64];
        ty_name(x.t, a);
        sprintf(m, "a test is BIT(1) in Subset G, not %s (G App. D.2.2)", a);
        w_error(m);
        r = iconst(0);
    } else r = bit_reg(x);      /* read before its temporaries go */
    dyn_end(save);
    return r;
}
