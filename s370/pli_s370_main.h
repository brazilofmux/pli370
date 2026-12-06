/* pli_s370_main.h -- after the S/370 code generator: the tables it and
 * the front end share, and the emission of a program, for pli.c's main.
 *
 * fort370 keeps its front end's tables and its back end's in one arena
 * the two phases take turns in (f77_arena.h).  pli's front end has its
 * own storage, so here only the back end's tables are in the arena,
 * which the code generator clears as each unit begins
 * (f77_arena_phase(1)); the global-data tables the front end fills for
 * gen_data, which fort370 lists among its front end's, live for the
 * whole program.
 */
#ifndef PLI_S370_MAIN_H
#define PLI_S370_MAIN_H

#include "f77_arena.h"

static char *pli_s370_arena;
static unsigned int pli_s370_arena_size;

static void f77_arena_phase(int be) {
    if (be) memset(pli_s370_arena, 0, pli_s370_arena_size);
}

#define PLI_S370_SIZE(n, d) off = (off + 7u) & ~7u; off += (unsigned int)(d) * (unsigned int)sizeof *n;
#define PLI_S370_PLACE(n, d) off = (off + 7u) & ~7u; n = (void *)(pli_s370_arena + off); off += (unsigned int)(d) * (unsigned int)sizeof *n;
#define PLI_S370_ALLOC(n, d) n = calloc((size_t)(d), sizeof *n); if (!n) return -1;

/* the tables, before the front end runs; -1 if there is no room */
static int pli_s370_init(void) {
    unsigned int off;
    off = 0;
    F77_BE_TABLES(PLI_S370_SIZE)
    F77_BE_S370_TABLES(PLI_S370_SIZE)
    pli_s370_arena_size = off;
    pli_s370_arena = (char *)calloc(1, pli_s370_arena_size);
    if (!pli_s370_arena) return -1;
    off = 0;
    F77_BE_TABLES(PLI_S370_PLACE)
    F77_BE_S370_TABLES(PLI_S370_PLACE)
    PLI_S370_ALLOC(ps_gtype, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_ginit, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_ginit_hi, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_gstr, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_glocal, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_girel_start, P_MAX_GLOBALS)
    PLI_S370_ALLOC(ps_girel_off, PS_MAX_INIT_RELOCS)
    PLI_S370_ALLOC(ps_girel_kind, PS_MAX_INIT_RELOCS)
    PLI_S370_ALLOC(ps_girel_idx, PS_MAX_INIT_RELOCS)
    PLI_S370_ALLOC(ps_girel_size, PS_MAX_INIT_RELOCS)
    PLI_S370_ALLOC(ps_girel_add, PS_MAX_INIT_RELOCS)
    PLI_S370_ALLOC(ps_girel_name, PS_MAX_INIT_RELOCS)
    return 0;
}

/* A FLOAT value's image in a STATIC INITIAL, as hexadecimal floating
 * point: n = 8 long, n = 4 short (pli_lower.h, image_float).  From the
 * constant's own text when the front end has it (text: a source
 * constant, a '-' before it when the INITIAL is negated), converted as
 * the compiler converts every FLOAT constant (s370_hfp.h, as HI_FCONST);
 * otherwise from the host's double, for a value the front end made or
 * folded.  An IEEE double's 53 bits fit a long fraction's 56 exactly,
 * so a long image is the double's own value and a short one its first
 * 24 bits, truncated.  On MVS the host's double is HFP already. */
static void pli_s370_float_image(unsigned char *o, double d, const char *text, int n) {
    if (text) {
        unsigned int th;
        unsigned int tl;
        int k;
        if (hfp_from_text_n(text, &th, &tl, n == 8 ? 56 : 24) >= 0) {
            for (k = 0; k < 4; k++) o[k] = (unsigned char)(th >> (24 - 8 * k));
            if (n == 8) for (k = 0; k < 4; k++) o[4 + k] = (unsigned char)(tl >> (24 - 8 * k));
            return;
        }
    }
#ifdef __MVS__
    if (n == 8) memcpy(o, &d, 8);
    else memcpy(o, &d, 4);
#else
    int e;
    int ex;
    int neg;
    double m;
    double f;
    unsigned int hi;
    unsigned int lo;
    int k;
    for (k = 0; k < n; k++) o[k] = 0;
    if (d == 0.0) return;
    neg = d < 0.0;
    if (neg) d = -d;
    m = frexp(d, &e);                  /* d = m * 2^e, 1/2 <= m < 1 */
    ex = e >= 0 ? (e + 3) / 4 : -((-e) / 4);    /* the least ex with 4ex >= e */
    f = ldexp(m, e - 4 * ex);          /* d = f * 16^ex, 1/16 <= f < 1: exact */
    if (ex + 64 > 127) { pl_error_at(wl_line, "a FLOAT constant past S/370's range"); return; }
    if (ex + 64 < 0) return;           /* past the smallest: zero */
    f = ldexp(f, 24);
    hi = (unsigned int)f;              /* the fraction's first 24 bits */
    lo = (unsigned int)ldexp(f - (double)hi, 32);   /* and the next 32: exact */
    o[0] = (unsigned char)((neg ? 0x80 : 0) | (ex + 64));
    o[1] = (unsigned char)(hi >> 16);
    o[2] = (unsigned char)(hi >> 8);
    o[3] = (unsigned char)hi;
    if (n == 8) {
        o[4] = (unsigned char)(lo >> 24);
        o[5] = (unsigned char)(lo >> 16);
        o[6] = (unsigned char)(lo >> 8);
        o[7] = (unsigned char)lo;
    }
#endif
}

/* A character's code on the system: Hercules' default code page, which
 * its card reader and printers translate by -- 1047's, but for the
 * vertical bar, X'6A' -- as pasc370 has it (gen.pas, initebc) and as
 * string constants are written (s370_ebc_odd: as370's code page 037
 * agrees but for [ ] ^ |).  For the bytes the front end lays into a
 * STATIC image itself (pli_lower.h, image_char).  A character outside
 * ASCII's printable ones is '?', as in a string constant.  On MVS the
 * compiler's characters are the system's already. */
static const unsigned char pli_s370_ebc[95] = {
    0x40, 0x5A, 0x7F, 0x7B, 0x5B, 0x6C, 0x50, 0x7D, 0x4D, 0x5D, 0x5C, 0x4E,
    0x6B, 0x60, 0x4B, 0x61, 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7,
    0xF8, 0xF9, 0x7A, 0x5E, 0x4C, 0x7E, 0x6E, 0x6F, 0x7C, 0xC1, 0xC2, 0xC3,
    0xC4, 0xC5, 0xC6, 0xC7, 0xC8, 0xC9, 0xD1, 0xD2, 0xD3, 0xD4, 0xD5, 0xD6,
    0xD7, 0xD8, 0xD9, 0xE2, 0xE3, 0xE4, 0xE5, 0xE6, 0xE7, 0xE8, 0xE9, 0xAD,
    0xE0, 0xBD, 0x5F, 0x6D, 0x79, 0x81, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87,
    0x88, 0x89, 0x91, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0xA2,
    0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xC0, 0x6A, 0xD0, 0xA1,
};
static int pli_s370_char_image(int c) {
#ifdef __MVS__
    return c;
#else
    if (c < 32 || c > 126) return 0x6F;
    return pli_s370_ebc[c - 32];
#endif
}

/* ISOCHAR(c, r)'s character (G 9.5.4.38; pli_lower.h, iso_char): the
 * system's code for ISO 8859-1's byte c*16+r -- the control
 * characters of columns 0, 1, 8 and 9, DEL (7/15) and 15/15 -- by the
 * standard mapping of ISO 8859-1 (CCSID 819) to code page 1047 (037
 * agrees for these): line feed X'25', new line X'15', DEL X'07'.  On
 * MVS too: the code is a number, not the compiler's own character. */
static const unsigned char pli_s370_iso_c0[32] = {
    0x00, 0x01, 0x02, 0x03, 0x37, 0x2D, 0x2E, 0x2F, 0x16, 0x05, 0x25, 0x0B,
    0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x3C, 0x3D, 0x32, 0x26,
    0x18, 0x19, 0x3F, 0x27, 0x1C, 0x1D, 0x1E, 0x1F,
};
static const unsigned char pli_s370_iso_c1[32] = {
    0x20, 0x21, 0x22, 0x23, 0x24, 0x15, 0x06, 0x17, 0x28, 0x29, 0x2A, 0x2B,
    0x2C, 0x09, 0x0A, 0x1B, 0x30, 0x31, 0x1A, 0x33, 0x34, 0x35, 0x36, 0x08,
    0x38, 0x39, 0x3A, 0x3B, 0x04, 0x14, 0x3E, 0xFF,
};
static int pli_s370_isochar(int code) {
    if (code < 0x20) return pli_s370_iso_c0[code];
    if (code >= 0x80 && code < 0xA0) return pli_s370_iso_c1[code - 0x80];
    if (code == 0x7F) return 0x07;
    if (code == 0xFF) return 0xDF;
    return 0x6F;   /* not an ISOCHAR the front end takes */
}

/* A unit's storage is on the PL/I stack, a frame an activation, when
 * the procedure is RECURSIVE (G 6.3.1: only such a procedure may be
 * active twice at once); otherwise it is a static area, as fort370's
 * units have, and its AUTOMATIC storage is allocated -- and its
 * INITIAL evaluated -- at each entry all the same, by the code the
 * front end makes.  The C entry, `main', is static.  An entry's stub
 * (pli's ENTRY statement: the procedure's name and each entry's, each
 * calling NAME.body) is as its procedure is: COUNTDN calling itself
 * through its stub in a RECURSIVE procedure is that stub active twice.
 * A thunk for an entry passed as an argument has no body of its own
 * (pu_ebody is null); thunk_for left the procedure in pu_ast. */
static int s370_front_dynamic(Node *fn) {
    Ast *p;
    if (fn->unit < 0 || fn->unit >= MAX_UNIT) return 0;
    p = NULL;
    if (fn->unit >= pu_n) p = pu_ebody[fn->unit];
    if (!p) p = pu_ast[fn->unit];
    return p && (p->flags & F_RECURSIVE) != 0;
}

/* The program to IFOX00 assembler at path; 0, or 1 if the output could
 * not be opened.  Errors in the program are counted in pl_nerr. */
static int pli_s370_emit(Node *prog, char *path) {
#ifdef _WIN32
    cg_fp = fopen(path, "wb");  /* LF, as on every other host (tools/check-asm.py) */
#else
    cg_fp = fopen(path, "w");   /* on MVS, records */
#endif
    if (!cg_fp) return 1;
    cg_outpath = path;
    f77_lst_asm_on = pli_lst_wants_asm();      /* LIST (s370/pli_s370_list.h) */
    gen_program(prog);
    f77_lst_asm_on = 0;
    cg_flush();
    fclose(cg_fp);
    cg_fp = NULL;
    return 0;
}

#endif

/* --- ENTRY OPTIONS(ASSEMBLER, INTER, RETCODE): MVS's linkage ---------
 *
 * The Optimizer's way to call an assembler routine or a system
 * service (ISPLINK and the like): OS linkage, R1 on a list of the
 * arguments' addresses alone -- no hidden lengths, no link, no result
 * word -- the last marked X'80' (the back end marks every list so).
 * A constant, an expression, or an argument whose type is not the
 * descriptor's goes as a dummy; with no descriptors each argument goes
 * as it is, a variable its own storage.  A VARYING string's address
 * is its length's.  RETCODE keeps R15 as the PL/I return code
 * (PLIRETV); INTER, and NOMAP, NOMAPIN, NOMAPOUT, change nothing here
 * (no interrupts are trapped for the routine, and aggregates are
 * mapped as an assembler routine sees them).  Beyond Subset G:
 * refused under --strict.  The front end calls these through its
 * hooks (pli_parse.h p_attrs, pli_stmt.h call_proc). */
#define S370_OPT_ASM     1
#define S370_OPT_INTER   2
#define S370_OPT_RETCODE 4

static void pli_s370_options(Attr *a) {
    int o;
    adv();      /* OPTIONS */
    p_beyond("ENTRY OPTIONS(ASSEMBLER ...) is MVS's linkage, not Subset G (G App. D)");
    if (!accept(T_LP)) { at_bad(a, "OPTIONS without its list", NULL); return; }
    o = 0;
    while (tk() != T_RP && tk() != T_EOF && tk() != T_SEMI) {
        if (is_kw("ASM") || is_kw("ASSEMBLER")) o |= S370_OPT_ASM;
        else if (is_kw("INTER")) o |= S370_OPT_INTER;
        else if (is_kw("RETCODE")) o |= S370_OPT_RETCODE;
        else if (is_kw("NOMAP") || is_kw("NOMAPIN") || is_kw("NOMAPOUT")) {
            adv();
            if (tk() == T_LP) tp = match_paren(tp);
            accept(T_COMMA);
            continue;
        } else if (tk() == T_ID) {
            char m[200];
            snprintf(m, sizeof(m), "OPTIONS(%s) on an ENTRY is not taken: ASSEMBLER, INTER, RETCODE and NOMAP are", tk_s[tp]);
            at_bad(a, pl_save(m, (int)strlen(m)), NULL);
        }
        adv();
        accept(T_COMMA);
    }
    expect(T_RP, ")");
    if (!(o & S370_OPT_ASM)) { at_bad(a, "OPTIONS on an ENTRY without ASSEMBLER is not taken", NULL); return; }
    a->s370opts |= o;
}

/* A VARYING value's characters are at x.v, its length in x.len.  A
 * concatenation or STRING has no length prefix before them, and an
 * ASSEMBLER entry is given the prefix's address, so the value is
 * moved into a dummy that has one.  A variable's own storage is the
 * prefix already (ref_addr) and does not come here. */
static int asm_varying(Val x) {
    int t;
    int max;
    if (x.t.len >= 0) {
        t = frame_alloc(2 + x.t.len, 2);
        max = iconst(x.t.len);
    } else {
        max = x.len;
        t = dyn_alloc(bin(HI_ADD, x.len, iconst(2)));
    }
    call4("pli_vmove", t, max, x.v, x.len);
    return t;
}

/* an argument with no descriptor (or a null one): a variable's own
 * storage, else a dummy of the expression's own type */
static int s370_asm_arg_any(Ast *a) {
    Sym *s;
    Sym *as;
    int addr;
    PTy at;
    Val x;
    int t;
    if (a->k == E_REF && !(a->flags & 4)) {
        s = whole_struct(a);
        if (!s) s = whole_array(a);
        if (s) return base_addr(s);
        as = lookup(cur_env, a->s);
        if (as && as->kind == SK_VAR && ref_addr(a, &addr, &at, &as)) return addr;
    }
    x = ex(a);
    wl_line = a->line;
    if (x.t.k == TK_CHAR && x.t.var) return asm_varying(x);
    if (x.t.k == TK_CHAR && x.t.len < 0) return x.v;     /* a temporary already */
    if (x.t.k == TK_BIT) x = bit_mem(x);
    if (x.t.k == TK_BIT && x.t.len < 0) {
        w_error("a bit string expression of no fixed length to an ASSEMBLER entry is not yet taken");
        return iconst(0);
    }
    t = frame_alloc(ty_bytes(x.t), ty_align(x.t));
    store_at(t, x.t, x, NULL);
    return t;
}

/* an argument to descriptor ps: by reference when a variable of its
 * type (a CHARACTER(*) or BIT(*) one any string of the kind), else a
 * dummy of the descriptor's type */
static int s370_asm_arg(Ast *a, Sym *ps) {
    Sym *as;
    Sym *s;
    int addr;
    PTy at;
    Val x;
    int t;
    if (ps->anyarg) return s370_asm_arg_any(a);
    if (ps->ty.k == TK_STRUCT || ps->ndim > 0) {
        s = ps->ty.k == TK_STRUCT ? whole_struct(a) : whole_array(a);
        if (!s) { w_error("an aggregate parameter of an ASSEMBLER entry takes an aggregate"); return iconst(0); }
        return base_addr(s);
    }
    if (a->k == E_REF && !(a->flags & 4)) {
        as = lookup(cur_env, a->s);
        if (as && as->kind == SK_VAR && (as->ndim == 0 || a->hasargs) &&
            (same_type(as->ty, ps->ty) ||
             ((ps->ty.k == TK_CHAR || ps->ty.k == TK_BIT) && ps->ty.len < 0 && as->ty.k == ps->ty.k)) &&
            ref_addr(a, &addr, &at, &as)) return addr;
    }
    x = ex(a);
    wl_line = a->line;
    if (ps->ty.len < 0 && ps->ty.k == TK_CHAR) {
        if (x.t.k != TK_CHAR) x = to_char_val(x);
        /* a non-varying value into a VARYING descriptor gets a prefix */
        if (ps->ty.var && !x.t.var) x.t.var = 1;
        if (x.t.var) return asm_varying(x);
        return x.v;
    }
    if (ps->ty.len < 0 && ps->ty.k == TK_BIT) {
        if (x.t.k != TK_BIT) x = to_bits(x);
        x = bit_mem(x);
        t = bit_place(x.t.len, x.len);
        call4("pli_bitmove", t, x.len, x.v, x.len);
        return t;
    }
    t = frame_alloc(ty_bytes(ps->ty), ty_align(ps->ty));
    store_at(t, ps->ty, x, NULL);
    return t;
}

static Val pli_s370_call(Sym *p, Ast *ref, int want_value) {
    Ast *a;
    int np;
    int i;
    int ns;
    int slots[64];
    int c;
    char m[200];
    Val r;
    memset(&r, 0, sizeof(r));
    if (want_value) {
        snprintf(m, sizeof(m), "%s is an ASSEMBLER entry: it is called by CALL", p->name);
        w_error(m);
        return v_bad();
    }
    np = 0;
    for (a = p->proc->args; a; a = a->next) np = np + 1;
    if (np > 0 && nargs_of(ref) != np) {
        snprintf(m, sizeof(m), "%s takes %d argument%s; %d given", p->name, np, np == 1 ? "" : "s", nargs_of(ref));
        w_error(m);
        return v_bad();
    }
    ns = 0;
    i = 0;
    for (a = ref->args; a; a = a->next, i++) {
        if (ns >= 64) { w_error("too many arguments"); return v_bad(); }
        wl_line = a->line;
        if (np > 0) {
            Sym *ps;
            ps = param_sym(p->proc->blk, i);
            if (!ps) return v_bad();
            slots[ns++] = s370_asm_arg(a, ps);
        } else slots[ns++] = s370_asm_arg_any(a);
    }
    wl_line = ref->line;
    c = call_n(p->link, ns, slots);
    if (p->s370opts & S370_OPT_RETCODE) {
        s370_r15_add(p->link);      /* its result is R15 (hir_codegen_s370.h) */
        call1("pli_retc", c);
    }
    r.v = c;
    r.t = ty_fixbin(INT_P);
    r.len = iconst(0);
    return r;
}

/* --- WAIT: MVS's, on the events' ECBs ----------------------------
 *
 * pli's S_WAIT (IBM's WAIT (e, ...) [(n)]; SLOW-32 refuses it, the
 * user's ruling of 2026-12-05) hands the ECBs' addresses and the count
 * here: a list of the addresses in the frame, and runtime/pliwait.asm
 * (PLIWAIT) issues the WAIT.  No count is all of them. */
static void pli_s370_wait(int n, int *ecb, int cnt) {
    int list;
    int i;
    list = frame_alloc(4 * n, 4);
    for (i = 0; i < n; i++)
        hi_emit(HI_STORE, TY_INT, i ? addi(list, 4 * i) : list, ecb[i], 0, NULL);
    call3("pli_wait", list, iconst(n), cnt < 0 ? iconst(n) : cnt);
}
