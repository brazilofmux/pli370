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
    cg_fp = fopen(path, "w");
    if (!cg_fp) return 1;
    cg_outpath = path;
    gen_program(prog);
    cg_flush();
    fclose(cg_fp);
    cg_fp = NULL;
    return 0;
}

#endif
