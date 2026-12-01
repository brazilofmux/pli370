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

/* --- the HIR's later kinds ------------------------------------------- */

/* The stack pointer, read and set: the run-time-sized temporaries
 * (pli_lower.h, dyn_begin/dyn_alloc).  SLOW-32 numbers them 73 and 74;
 * fort370 gave 73 to HI_FABS, so here they follow it.  fort370's back
 * end knows neither: dyn_end makes an unused one a NOP, and a unit
 * that keeps one stops in the code generator ("unhandled instruction
 * kind") until the storage model of S1 gives the frame a stack top to
 * move. */
#define HI_GETSP    74
#define HI_SETSP    75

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

/* C's _Alignas on a global, and const: the S/370 data layout aligns
 * every object to a doubleword and has no read-only section, so the
 * front end's answers are kept and not read. */
static int ps_galign[P_MAX_GLOBALS];
static int ps_gconst[P_MAX_GLOBALS];

/* --- what the code generator reads of fort370's front end -------------- */

/* fort370's LIST option: the assembler copied into the listing.  pli
 * has no listing yet. */
static int f77_lst_asm_on;
static void f77_lst_asm_c(int ch) { (void)ch; }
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
