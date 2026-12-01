/* pli.c -- PL/I compiler for SLOW-32 (Subset G, X3.74-1987, first).
 *
 * One translation unit, as the tree's compilers are: this file
 * includes the rest.  Source in, SLOW-32 assembly out.
 *
 *     pli prog.pli prog.s
 *
 * Ragel scans (pli_lexer.rl), recursive descent parses the whole
 * procedure into a tree (pli_parse.h), and one attribute walk over the
 * tree makes the HIR (pli_walk.h, pli_lower.h, pli_stmt.h) for the
 * optimizer and back end fortran/ already has -- its headers by include
 * path, not a copy: f77_shim.h and f77_contract.h are the backend's
 * view of a front end, which pli fills as f77 does.
 *
 * The OPTIONS(MAIN) procedure links by its own name; a `main` the
 * compiler adds starts the run time (libpli), calls it, and finishes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <math.h>

/* The back end: SLOW-32's (fortran/src), or with -DPLI_TARGET_S370
 * fort370's S/370 one for IFOX00, and the headers that fit pli's front
 * end to it (pli370's s370/; s370/select.py made this file). */
#ifdef PLI_TARGET_S370
#include "pli_s370.h"
#else
#include "f77_shim.h"
#include "f77_contract.h"
#endif

#include "pli_lexer_gen.c"
#include "hir.h"
#ifdef PLI_TARGET_S370
#include "pli_s370_hir.h"
#else
#include "hir_alias.h"
#endif
#include "hir_ssa.h"
#include "hir_opt.h"
#include "hir_licm.h"
#ifdef PLI_TARGET_S370
#include "s370_hfp.h"
#include "hir_burg_s370.h"
#include "hir_regalloc_s370.h"
#else
#include "hir_burg.h"
#include "hir_regalloc.h"
#endif
#include "pli_parse.h"
#include "pli_walk.h"
#include "pli_lower.h"
#include "pli_float.h"
#include "pli_bits.h"
#include "pli_stmt.h"
#ifdef PLI_TARGET_S370
#include "hir_codegen_s370.h"
#include "pli_s370_main.h"
#else
#include "hir_codegen.h"
#endif

static char *read_file(char *path, int *np) {
    int fd;
    int cap;
    int n;
    char *buf;
    fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    cap = 1 << 16;
    buf = malloc((size_t)cap + 1);
    n = 0;
    for (;;) {
        int r;
        if (n == cap) {
            cap = cap * 2;
            buf = realloc(buf, (size_t)cap + 1);
            if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
        }
        r = (int)read(fd, buf + n, (size_t)(cap - n));
        if (r <= 0) break;
        n = n + r;
    }
    close(fd);
    buf[n] = 0;
    *np = n;
    return buf;
}

int main(int argc, char **argv) {
    char *src;
    int n;
    int fd;
    int i;
    Ast *root;
    Sym *ext;

    if (argc != 3) {
        fdputs("usage: pli source.pli output.s\n", 2);
        return 2;
    }
    pl_inname = argv[1];
#ifdef PLI_TARGET_S370
    if (pli_s370_init() != 0) { fdputs("pli: out of memory\n", 2); return 1; }
#endif
    src = read_file(argv[1], &n);
    if (!src) {
        fdputs("pli: cannot open ", 2);
        fdputs(argv[1], 2);
        fdputc('\n', 2);
        return 1;
    }
    pl_lex(src, n);
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    root = pl_parse();
    if (!root || pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    if (root->k == S_PROC) {
        /* the external procedure's name, in the block around it */
        ext = new_sym(pl_outer, root->lbl[0], SK_PROC, root->line);
        ext->ty.k = TK_ENTRY;
        ext->proc = root;
        ext->link = proc_link(root, pl_outer);
        unit_add(root, pl_outer);
    } else {
        /* a package: its declarations and procedures in one block */
        Blk *pk;
        pk = blk_make(root, pl_outer);
        units_in(root->body, pk);
    }
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }
    uplevel_layout();

    /* OPTIONS(MAIN), if a procedure has it, is the program's start; a
     * compilation without one is procedures for another to call */
    pl_main = NULL;
    for (i = 0; i < pu_n; i++)
        if (pu_ast[i]->flags & F_MAIN) {
            if (pl_main) pl_error_at(pu_ast[i]->line, "a second OPTIONS(MAIN)");
            else if (strchr(pu_ast[i]->blk->link, '.')) pl_error_at(pu_ast[i]->line, "OPTIONS(MAIN) is for an external procedure");
            else pl_main = pu_ast[i];
        }
    if (pl_nerr > 0) { fdputs("pli: compilation failed\n", 2); return 1; }

    /* the units: every procedure, then the C entry if there is a MAIN;
     * a procedure linking by HOST.NAME or PACKAGE.NAME is local */
    {
        int nu;
        nu = pu_n + (pl_main ? 1 : 0);
        pl_nunits = nu;
        for (i = 0; i < nu; i++) {
            pu_node[i].unit = i;
            pu_node[i].next = i + 1 < nu ? &pu_node[i + 1] : NULL;
            pu_node[i].body = NULL;
            pu_node[i].is_varargs = 0;
            if (i < pu_n) {
                pu_node[i].name = pu_ast[i]->blk->link;
                pu_node[i].is_static = strchr(pu_ast[i]->blk->link, '.') != NULL;
            } else {
                pu_ast[i] = NULL;
                pu_node[i].name = "main";
                pu_node[i].is_static = 0;
            }
        }
    }
    pl_program.body = &pu_node[0];

#ifdef PLI_TARGET_S370
    (void)fd;
    if (pli_s370_emit(&pl_program, argv[2]) != 0) { fdputs("pli: cannot open output\n", 2); return 1; }
#else
    fd = open(argv[2], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) { fdputs("pli: cannot open output\n", 2); return 1; }
    cg_fd = fd;
    cg_outpath = argv[2];
    gen_program(&pl_program);
    pl_ext_comm();
    cg_flush();
    close(fd);
#endif
    if (pl_nerr > 0) {
        fdputs("pli: compilation failed\n", 2);
        unlink(argv[2]);
        return 1;
    }
    return 0;
}
