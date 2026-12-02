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

/* A unit's storage is on the PL/I stack, a frame an activation, when
 * the procedure is RECURSIVE (G 6.3.1: only such a procedure may be
 * active twice at once); otherwise it is a static area, as fort370's
 * units have, and its AUTOMATIC storage is allocated -- and its
 * INITIAL evaluated -- at each entry all the same, by the code the
 * front end makes.  The C entry, `main', is static. */
static int s370_front_dynamic(Node *fn) {
    Ast *p;
    if (fn->unit < 0 || fn->unit >= pu_n) return 0;
    p = pu_ast[fn->unit];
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
    gen_program(prog);
    cg_flush();
    fclose(cg_fp);
    cg_fp = NULL;
    return 0;
}

#endif
