/* run-tests.sh's host build with pli370's hooks: each statement's
 * number and line, as PL/I (F)'s listing has them (NAME.fstno, taken
 * from F's own listing of NAME.pli by plfrun), on stderr */
#include <stdio.h>
static void pli_stmt_hook(int line, int n) { fprintf(stderr, "STMT %d %d\n", line, n); }
static void pli_msg_hook(int line, char *kind, char *msg) { (void)line; (void)kind; (void)msg; }
