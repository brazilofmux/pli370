/* pli_s370_hir.h -- after hir.h: what pli's front end asks of the HIR
 * and the contract that fort370's copy (taken from SLOW-32 at 2245be78)
 * does not have, and what fort370's S/370 code generator reads of
 * fort370's own front end.
 *
 * pli was written against SLOW-32's later headers, whose tables grow
 * (tables.h); fort370's are fixed, sized by F77_ROOM.  The *_room
 * functions here check against the fixed sizes instead of growing.
 */
#ifndef PLI_S370_HIR_H
#define PLI_S370_HIR_H

/* HI_GETSP and HI_SETSP, which SLOW-32's HIR has and fort370's did
 * not, are backend/hir.h's now (S1). */

/* Is this unit's storage on the stack, a frame an activation, rather
 * than a static area?  The front end's answer (pli_s370_main.h). */
static int s370_front_dynamic(Node *fn);

/* --- the growable tables, at their fixed sizes ------------------------- */

static void pli_s370_limit(char *what) {
    fdputs("pli: too many ", 2);
    fdputs(what, 2);
    fdputs(" in one procedure\n", 2);
    exit(F77_RC_LIMIT);
}

/* room for n more call arguments at h_carg[h_ncarg] */
static void hir_carg_room(int n) {
    if (h_ncarg + n >= HIR_MAX_CARG) pli_s370_limit("call arguments");
}

/* room for n incoming parameter words, their tags 0 */
static void hl_param_room(int n) {
    int i;
    if (n > 64) pli_s370_limit("parameters");
    for (i = 0; i < n; i++) hl_param_tags[i] = 0;
}

/* register ALLOCA inst at frame offset off */
static void f77_alloca_add(int inst, int off) {
    if (hl_nalloca >= HL_MAX_ALLOCA) pli_s370_limit("frame slots");
    hl_ainst[hl_nalloca] = inst;
    hl_aoff[hl_nalloca] = off;
    hl_aslot[hl_nalloca] = 0;
    hl_nalloca = hl_nalloca + 1;
}

/* The string pool holds the front end's character strings, which the
 * back end writes in the system's code page, and its packed decimal
 * and BIT constants, which it writes as their own bytes: those come in
 * through here, marked (hir_codegen_s370.h, s370_emit_area). */
static char s370_str_bin[LEX_MAX_STRINGS];
static int pli_s370_intern_bin(char *b, int n) {
    int i;
    if (lex_str_count >= LEX_MAX_STRINGS || lex_strpool_len + n + 1 > LEX_STRPOOL_MAX)
        pli_s370_limit("constants");
    i = f77_intern_str(b, n);
    s370_str_bin[i] = 1;
    return i;
}

/* C's _Alignas on a global, and const: the S/370 data layout aligns
 * every object to a doubleword and has no read-only section, so the
 * front end's answers are kept and not read. */
static int ps_galign[P_MAX_GLOBALS];
static int ps_gconst[P_MAX_GLOBALS];

/* --- what the code generator reads of fort370's front end -------------- */

/* fort370's LIST option: the assembler copied into the listing as it
 * is written, and each statement's number at its code (HI_LINE);
 * s370/pli_s370_list.h has them. */
static int f77_lst_asm_on;
static void f77_lst_asm_c(int ch);
static void pli_lst_asm_mark(int line);
static int pli_lst_wants_asm(void);
static void f77_lst_unit_end(void) { }

/* The names of variables beside their storage operands (fort370 issue
 * 37), from fort370's symbol table.  Empty here: the remarks are
 * absent and the code the same. */
#define F77_MAX_NAME 32
static int f77_nsym;
static int f77_scope_base;
static int f77_avar[HIR_MAX_INST];
static char *f77_sname[1];
static int f77_sarg[1];
static int f77_sparam[1];
static int f77_sexternal[1];
static int f77_sintrinsic[1];
static int f77_sgidx[1];
static int f77_sgoff[1];
static int f77_sval[1];
static int f77_shi[1];
static int f77_esize(int s) { (void)s; return 0; }
static int f77_sym_nelem(int s) { (void)s; return 0; }

/* A Fortran main program's unit is F77MAIN, entered through F77@GO.
 * pli makes no such unit: its C entry, `main', is a unit of its own
 * (pli.c), which libc370's startup calls as C's MAIN. */
#define F77_UNIT_PROGRAM (-1)
static int f77_ukind[1024];     /* by Node.unit: pli_walk.h's MAX_UNIT */
static int f77_nunit;

/* errors the front end reports while it lowers a unit */
#define f77_nerr pl_nerr

#endif
