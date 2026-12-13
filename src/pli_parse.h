/* pli_parse.h -- the PL/I parser: tokens to a tree.
 *
 * The whole translation unit is parsed before any of it is lowered: a
 * PL/I name may be declared after the statement that uses it, a label
 * after the GO TO that names it, a procedure after its CALL.  Section
 * numbers are the standard's, X3.74-1987 (Subset G), cited "G 2.4.6".
 *
 * Statements have no reserved words.  pl_stmt decides what a statement
 * is by looking ahead: an identifier followed by `=` (or a
 * parenthesized list and then `=`, or a qualifier) is the target of an
 * assignment, whatever its spelling; otherwise the first identifier is
 * the keyword.
 */

#include "pli_pic.h"

/* PLI_NATIVE_F64 (the S/370 build sets it, as fort370's F77_NATIVE_F64):
 * a long float is one HIR value of TY_DOUBLE, operated on by HI_FADD
 * and the rest, loaded and stored whole, returned in one register; the
 * __fp64_* names become those operations (pli_float.h's fp64).  And
 * every float constant is HI_FCONST with its text, which the S/370 back
 * end makes hexadecimal, as fort370's are.  Here, before every header
 * that tests them (pli_lower.h's loads and stores are the first). */
#ifdef PLI_TARGET_S370
#ifndef PLI_NATIVE_F64
#define PLI_NATIVE_F64 1
#endif
#ifndef PLI_FCONST_TEXT
#define PLI_FCONST_TEXT 1
#endif
#endif

/* --- The tree ------------------------------------------------------- */

/* statements */
#define S_PROC     1
#define S_BEGIN    2
#define S_DO       3
#define S_IF       4
#define S_SELECT   5
#define S_WHEN     6
#define S_DECL     7
#define S_ASSIGN   8
#define S_CALL     9
#define S_RETURN  10
#define S_GOTO    11
#define S_PUT     12
#define S_STOP    13
#define S_NULL    14
#define S_LEAVE   15
#define S_ALLOC   16   /* args: E_REF items, each SET in y, IN in rep */
#define S_FREE    17   /* args: E_REF items (a locator in cv), IN in rep */
#define S_PACKAGE 18   /* body: its declarations and procedures; args: EXPORTS
                        * names (E_REF), hasargs 2 for EXPORTS(*) */
#define S_ON      40   /* args: condition names; y: the ON-unit, a procedure
                        * of its own; flags ON_SNAP, ON_SYSTEM */
#define S_SIGNAL  41   /* args: the condition name */
#define S_REVERT  42   /* args: condition names */
#define S_OPEN    43   /* args: single openings, each an S_OPEN: x FILE, y TITLE,
                        * z LINESIZE, rep PAGESIZE, flags the attributes */
#define S_CLOSE   44   /* args: single closings, each x its FILE */
#define S_GET     45   /* x FILE, y SKIP's count (flags 2 SKIP), args the targets
                        * (hasargs 1 LIST, 2 EDIT), cv STRING's expression */

/* the file attributes (libpli's F_*) */
#define FA_STREAM 1
#define FA_RECORD 2
#define FA_INPUT 4
#define FA_OUTPUT 8
#define FA_UPDATE 16
#define FA_PRINT 32
#define FA_SEQUENTIAL 64
#define FA_DIRECT 128
#define FA_KEYED 256
#define FA_NONPRINT 512
#define FA_BUFFERED 1024     /* IBM's (GC28-8201-4): SEQUENTIAL RECORD files */
#define FA_UNBUFFERED 2048
#define FA_EXCLUSIVE 4096    /* IBM's: RECORD KEYED DIRECT UPDATE, its records locked */
#define FA_UNFORMATTED 8192  /* ENVIRONMENT(TYPE(U)), the workstation's: bytes, no records */

/* the I/O conditions: op of their condition name, C_IO + libpli's IO_* */
#define C_IO 20
#define IO_ENDFILE 0
#define IO_ENDPAGE 1
#define IO_UNDEFINEDFILE 2
#define IO_TRANSMIT 3
#define IO_KEY 4
#define IO_RECORD 5
#define IO_BEGINPAGE 6
#define IO_NAME 7       /* beyond G: GET DATA's, IBM's */
#define ON_SNAP    1
#define ON_SYSTEM  2

/* the conditions (G CH21, CH84): their run-time codes (libpli's C_*);
 * a condition name is an E_REF whose s is the full name, x the
 * identifier of CONDITION(x) */
#define C_CONVERSION 1
#define C_FIXEDOVERFLOW 2
#define C_OVERFLOW 3
#define C_SIZE 4
#define C_UNDERFLOW 5
#define C_ZERODIVIDE 6
#define C_AREA 7
#define C_ERROR 8
#define C_FINISH 9
#define C_STORAGE 10
#define C_NAMED 11
/* beyond G (P10): IBM's checkout conditions, disabled by default */
#define C_SUBSCRIPTRANGE 12
#define C_STRINGRANGE 13
#define C_STRINGSIZE 14
#define C_CHECK 15       /* CHECK(name): a condition node's op; x the name */
#define CHK_ALL 16       /* the cpoff bit of NOCHECK with no names */
/* expressions */
#define E_NUM     20   /* s: the constant's text */
#define E_STR     21   /* s, len */
#define E_BSTR    22   /* s: 0s and 1s, len */
#define E_REF     23   /* s: name; args (hasargs) */
#define E_UN      24   /* op, x */
#define E_BIN     25   /* op, x, y */

/* DO forms (op of S_DO) */
#define DO_SIMPLE  0   /* DO; */
#define DO_LOOP    1   /* DO LOOP; */
#define DO_WHILE   2   /* DO WHILE(...) UNTIL(...); */
#define DO_SPEC    3   /* DO v = ... */

/* PROCEDURE options (flags) */
#define F_MAIN       1
#define F_RECURSIVE  2

typedef struct Ast Ast;
typedef struct Attr Attr;
typedef struct Decl Decl;
typedef struct Blk Blk;
typedef struct Dft Dft;

struct Ast {
    int   k;
    int   line;
    int   op;
    char *s;
    int   len;
    Ast  *x, *y, *z;     /* operands; DO: x start, y TO, z BY; IF: x the test, y THEN */
    Ast  *rep, *wh, *un; /* DO: REPEAT, WHILE, UNTIL */
    Ast  *cv;            /* DO: the control variable; E_REF: its locator (P -> X) */
    Ast  *args;          /* reference: its subscripts or arguments; PROCEDURE: parameters */
    int   hasargs;       /* a reference written with a parenthesized list */
    Ast  *body;          /* group or block: its statements */
    Ast  *els;           /* IF: ELSE unit; SELECT: OTHERWISE unit, hasargs if present */
    Ast  *next;
    char **lbl;          /* statement labels */
    int   nlbl;
    Decl *decls;         /* DECLARE */
    Attr *ret;           /* PROCEDURE: RETURNS */
    int   flags;         /* PROCEDURE: F_*; PUT: PAGE; SKIP given */
    Blk  *blk;           /* PROCEDURE, BEGIN: the block, from sema */
    int   cpon, cpoff;   /* PROCEDURE, BEGIN: the computational conditions its
                          * prefix enables and disables, bit 1<<C_*; cpoff's
                          * CHK_ALL a NOCHECK with no names */
    Ast  *evt;           /* READ, WRITE, REWRITE, DELETE, DISPLAY: EVENT(e) (IBM's) */
    Ast  *chk, *nochk;   /* PROCEDURE, BEGIN: the names of its CHECK and
                          * NOCHECK prefixes (PL/I (F)'s), E_REFs */
    Dft  *dft;           /* DEFAULT: its rules */
    int   eidx;          /* ENTRY: its number in its procedure, 1 on;
                          * PROCEDURE: how many ENTRY statements it has */
    int   eblk;          /* ENTRY: where the body goes on, being lowered */
    Ast  *eproc;         /* ENTRY: its procedure; an entry's shape: the ENTRY */
    Ast  *esig;          /* ENTRY: its shape, the procedure callers see */
    int   stno;          /* a statement, and WHEN: its number as PL/I (F)
                          * numbers it (pl_stmt_begin) */
    int   nstar;         /* a reference: the asterisks of a subscript
                          * list of nothing else, dropped (A(*) is A) */
};

/* --- Declarations --------------------------------------------------- */

#define MAX_DIM 15

/* storage classes */
#define SC_NONE    0
#define SC_AUTO    1
#define SC_STATIC  2
#define SC_BASED   3
#define SC_PARAM   4
#define SC_DEFINED 5   /* DEFINED(ref): another's storage */

/* attribute bits (Attr.has) */
#define AT_FIXED     0x00001
#define AT_FLOAT     0x00002
#define AT_BINARY    0x00004
#define AT_DECIMAL   0x00008
#define AT_CHAR      0x00010
#define AT_BIT       0x00020
#define AT_VARYING   0x00040
#define AT_NONVAR    0x00080
#define AT_EXTERNAL  0x00100
#define AT_INTERNAL  0x00200
#define AT_BUILTIN   0x00400
#define AT_ENTRY     0x00800
#define AT_FILE      0x01000
#define AT_PRINT     0x02000
#define AT_LABEL     0x04000
#define AT_POINTER   0x08000
#define AT_ALIGNED   0x10000
#define AT_UNALIGNED 0x20000
#define AT_PREC      0x40000   /* a precision was given */
#define AT_INIT      0x80000
#define AT_RETURNS  0x100000
#define AT_STREAM   0x200000
#define AT_OUTPUT   0x400000
#define AT_INPUT    0x800000
#define AT_UNION   0x1000000
#define AT_VARIABLE 0x2000000
#define AT_AREA    0x4000000
#define AT_OFFSET  0x8000000
#define AT_CONDITION 0x10000000
#define AT_SYSTEM  0x20000000   /* SYSTEM: no DEFAULT rule applies */
#define AT_GENERIC 0x40000000   /* GENERIC(...): gname, gdesc, gnd */

struct Attr {
    int   has;
    int   p, q;          /* precision */
    Ast  *lenx;          /* CHARACTER/BIT length; NULL with lenstar for (*) */
    int   lenstar;
    int   sc;            /* SC_* */
    Ast  *init;          /* INITIAL items (via next): E_* or iteration nodes */
    int   ndim;
    Ast  *lo[MAX_DIM];   /* NULL: 1 */
    Ast  *hi[MAX_DIM];
    int   dimstar[MAX_DIM];
    Attr *ret;           /* ENTRY ... RETURNS */
    Ast  *based;         /* BASED(p): the pointer reference, or NULL */
    Ast  *defref;        /* DEFINED(ref): the base reference */
    Ast  *pos;           /* POSITION(e), IBM's: where in the base it begins */
    Ast  *value;         /* VALUE(e): a named constant's (DEFINE CONSTANT) */
    Ast  *offarea;       /* OFFSET(area): the area reference */
    int   fattrs;        /* FILE: its attributes, FA_* */
    int   env;           /* ENVIRONMENT written (a file description
                          * attribute, ignored) */
    char *pic;           /* PICTURE: the expanded picture */
    Ast  *refer;         /* REFER(member): the member (G CH36) */
    Ast  *referx;        /* ... the extent expression it is beside */
    int   referk;        /* ... which extent: 1 the length, 2+d dimension d's upper bound */
    Attr *desc;          /* ENTRY(descriptors): an array of them */
    int   ndesc;
    int   hasdesc;       /* ENTRY was given a list */
    int   nulldesc;      /* a descriptor: none written, ENTRY(,X); in WHEN, also * */
    int   ngen;          /* GENERIC: its members, each an entry's name */
    char **gname;
    Attr **gdesc;        /* ... and its WHEN descriptors */
    int  *gnd;
    char *bad;           /* an attribute P1 does not take yet: its name */
    char *badwhen;       /* ... and the milestone that takes it; NULL: bad is the whole reason */
    int   s370opts;      /* ENTRY OPTIONS(ASM, INTER, RETCODE ...): pli370's, 0 on SLOW-32 */
    int   ctl;           /* CONTROLLED (beyond G): sc is SC_BASED, the locator the run time's */
    int   event;         /* EVENT (IBM's, beyond G): an MVS ECB, a word */
    int   cplx;          /* 1 COMPLEX, 2 REAL written (IBM's mode attributes) */
    char *like;          /* LIKE s (beyond G): the structure whose members it copies, A.B qualified */
    int   likeline;
    int   likegen;       /* 1: LIKE written here; 2: a member LIKE made */
};

struct Decl {
    char *name;
    int   level;
    int   line;
    Attr  a;
    Decl *next;
};

/* an iteration factor in INITIAL: (n) item, or (n)(item, ...) */
#define E_ITER    26   /* x: the factor (NULL for *), args: the items */
/* a repetitive data item (G CH125, CH130): (items DO spec) -- args
 * the items, cv x y z rep wh un the DO specification as S_DO has it */
#define E_DOLIST  27
#define E_FMT     28   /* a format item (G CH133-CH152): op FK_* or FC_*; x w, y d,
                        * s an expanded picture, len a B item's radix; rep an
                        * iteration factor, args its list (op FK_ITER); z R's name */
#define E_PAIR    29   /* an EDIT pair: args the data list, y the format list */
#define E_ISUB    31   /* iSUB, a defined array's i-th subscript in its DEFINED
                        * base's subscripts (IBM's): op i */
#define E_IMAG    32   /* an imaginary constant, 27I (IBM's): x the real constant */
#define E_HV      30   /* a value already computed: len its HIR value, FIXED BIN(31);
                        * op 1, CHARACTER: len its address, eidx its length;
                        * op 2, any value: len its index in hv_pool */
#define S_FORMAT  46   /* label: FORMAT(list); args the format list */
#define S_READ    47   /* record I/O (G CH104-CH114): x FILE, y INTO or FROM,
                        * z SET, rep KEY or KEYFROM, cv KEYTO, wh SIZETO */
#define S_WRITE   48
#define S_REWRITE 49
#define S_DELETE  50
#define S_ITERATE 51
#define S_DEFAULT 52   /* dft: its rules (beyond G) */
#define S_WAIT    54   /* WAIT(events) [(n)] (IBM's): args the events, x n or NULL */
#define S_DISPLAY 55   /* x the message, y REPLY's target (IBM's) */
#define S_DELAY   58   /* DELAY(n) (IBM's): x n, milliseconds */
#define S_UNLOCK  57   /* UNLOCK FILE(f) KEY(k) (IBM's): x FILE, rep KEY */
#define S_LOCATE  56   /* LOCATE v (IBM's): args v (y its SET), x FILE,
                        * rep KEYFROM */
#define S_ENTRY   53   /* a secondary entry point (IBM's): args, ret, flags
                        * as PROCEDURE's */

/* DEFAULT's rules (full PL/I's, the Optimizer's; GC33-0009-3, 81-83):
 * the names a rule's RANGE takes, or the parameter descriptors, and
 * the attributes it completes their declarations with */
#define DR_STAR   1    /* RANGE(*) */
#define DR_LETTER 2    /* RANGE(A:J): first letters lo to hi */
#define DR_PREFIX 3    /* RANGE(ABC): names that begin so */
#define DR_DESC   4    /* DESCRIPTORS */
#define DFT_MAXR  32
struct Dft {
    int   nr;
    int   rk[DFT_MAXR];
    int   lo[DFT_MAXR], hi[DFT_MAXR];
    char *pfx[DFT_MAXR];
    Attr *a;             /* the attribute specification */
    Attr *val;           /* VALUE(...): an array */
    int   nval;
    int   line;
    Dft  *next;
};
#define FK_F 1
#define FK_E 2
#define FK_P 3
#define FK_A 4
#define FK_B 5
#define FK_L 6
#define FK_C 7      /* C(r[, r]): args the real items, IBM's */
#define FC_X 11
#define FC_SKIP 12
#define FC_LINE 13
#define FC_PAGE 14
#define FC_TAB 15
#define FC_COLUMN 16
#define FK_R 20
#define FK_ITER 30

/* --- Diagnostics ---------------------------------------------------- */

static int pl_nerr;
static int pl_nwarn;
static char *pl_inname;

/* A line of %INCLUDEd text is PL_INCL + its index here: the text's
 * name, its own line, and the line of the %INCLUDE (itself such a line
 * when the %INCLUDE was included).  A message names the text and its
 * line; the generated code, which tells the run time where it is, has
 * the main source's line (pl_rtline). */
#define PL_INCL 0x40000000
typedef struct { char *name; int line; int at; } PlIncl;
static PlIncl *pl_incl;
static int pl_nincl;
static int pl_cincl;

/* n lines of text `name', its line i being lines[i] (or i + 1), included
 * at `at': the first's number, the rest following it */
static int pl_incl_lines(char *name, int *lines, int n, int at) {
    int i;
    int base;
    if (pl_nincl + n > pl_cincl) {
        while (pl_nincl + n > pl_cincl) pl_cincl = pl_cincl ? pl_cincl * 2 : 4096;
        pl_incl = realloc(pl_incl, (size_t)pl_cincl * sizeof(PlIncl));
        if (!pl_incl) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
    base = pl_nincl;
    for (i = 0; i < n; i++) {
        pl_incl[base + i].name = name;
        pl_incl[base + i].line = lines ? lines[i] : i + 1;
        pl_incl[base + i].at = at;
    }
    pl_nincl += n;
    return PL_INCL + base;
}

static int pl_rtline(int line) {
    while (line >= PL_INCL) line = pl_incl[line - PL_INCL].at;
    return line;
}

/* "12", or "CPINIT line 12" for included text */
static char *pl_linestr(int line, char *b) {
    char *s;
    if (line < PL_INCL) { sprintf(b, "%d", line); return b; }
    s = strrchr(pl_incl[line - PL_INCL].name, '/');
    snprintf(b, 160, "%s line %d", s ? s + 1 : pl_incl[line - PL_INCL].name, pl_incl[line - PL_INCL].line);
    return b;
}

/* A target may keep the messages and number the statements for a
 * listing of its own (pli370's, laid out as PL/I (F)'s): it defines
 * PLI_MSG_HOOK and PLI_STMT_HOOK and the functions, before this.  The
 * line is as pl_msg_at is given it, PL_INCL-coded for included text. */
#ifdef PLI_MSG_HOOK
static void pli_msg_hook(int line, char *kind, char *msg);
#endif
#ifdef PLI_STMT_HOOK
static void pli_stmt_hook(int line, int n);
#endif

static void pl_msg_at(int line, char *kind, char *msg) {
    char b[32];
    int at;
#ifdef PLI_MSG_HOOK
    pli_msg_hook(line, kind, msg);
#endif
    if (strcmp(kind, "warning: ") == 0) pl_nwarn = pl_nwarn + 1;
    at = 0;
    if (line >= PL_INCL) {
        at = pl_rtline(line);
        fdputs(pl_incl[line - PL_INCL].name, 2);
        line = pl_incl[line - PL_INCL].line;
    } else fdputs(pl_inname, 2);
    fdputc(':', 2);
    sprintf(b, "%d", line);
    fdputs(b, 2);
    fdputs(": ", 2);
    fdputs(kind, 2);
    fdputs(msg, 2);
    if (at) {
        sprintf(b, "%d", at);
        fdputs(" (included at ", 2);
        fdputs(pl_inname, 2);
        fdputc(':', 2);
        fdputs(b, 2);
        fdputc(')', 2);
    }
    fdputc('\n', 2);
}

static void pl_error_at(int line, char *msg) {
    pl_msg_at(line, "", msg);
    pl_nerr = pl_nerr + 1;
}

static void pl_lex_error(int line, char *msg) { pl_error_at(line, msg); }

/* Statements numbered as PL/I (F) numbers them, from 1 in each
 * external procedure (each a compilation of its own to F): every
 * statement the parser reads, an IF and the units after its THEN and
 * ELSE, an ON and its unit, each END; a label is no statement of its
 * own, and L: END; is one.  An ELSE's line is given its unit's
 * number as well, so a number may come twice.  WHEN and OTHERWISE count, as the later
 * compilers count them (F has no SELECT). */
static int pl_nstmt;

static void pl_stmt_mark(int line, int n) {
#ifdef PLI_STMT_HOOK
    pli_stmt_hook(line, n);
#else
    (void)line; (void)n;
#endif
}

static void pl_stmt_begin(int line) {
    pl_nstmt = pl_nstmt + 1;
    pl_stmt_mark(line, pl_nstmt);
}

/* --- Token cursor --------------------------------------------------- */

static int tp;   /* the current token's index */

/* IBM's string repetition factor, beyond G: (n)'...' or (n)'...'B, n
 * an integer constant, is one string, the constant n times (GC33-0009
 * "String constants"; G CH52 has (n)('...') for an iteration factor
 * and no repetition).  Only the factor next to the string: in
 * INITIAL((18)(1)' ') the 18 is an iteration factor.  tk_rep marks
 * such a string, which INITIAL then takes after an iteration factor. */
static int pl_strict;
static unsigned char *tk_rep;

static void pl_strrep(void) {
    int i;
    int o;
    tk_rep = calloc((size_t)tk_n + 1, 1);
    if (!tk_rep) { fdputs("pli: out of memory\n", 2); exit(1); }
    o = 0;
    for (i = 0; i < tk_n; i++) {
        if (tk_kind[i] == T_LP && i + 3 < tk_n && tk_kind[i + 1] == T_NUM && tk_kind[i + 2] == T_RP &&
            (tk_kind[i + 3] == T_STR || tk_kind[i + 3] == T_BSTR) &&
            strspn(tk_s[i + 1], "0123456789") == strlen(tk_s[i + 1]) &&
            !(o > 0 && tk_kind[o - 1] == T_ID)) {
            long k;
            long j;
            int len;
            char *s;
            k = atol(tk_s[i + 1]);
            len = tk_len[i + 3];
            if (pl_strict) pl_error_at(tk_line[i], "a string repetition factor, (n)'...', is IBM's, not Subset G: an iteration factor before a string is (n)('...') (G CH52)");
            /* k * len overflows a signed multiplication before the compare */
            if (k < 0 || (len > 0 && k > 32767 / len)) { pl_error_at(tk_line[i], "a string repetition factor makes more than 32767 characters"); k = 0; }
            s = malloc((size_t)(k * len) + 1);
            if (!s) { fdputs("pli: out of memory\n", 2); exit(1); }
            for (j = 0; j < k; j++) memcpy(s + j * len, tk_s[i + 3], (size_t)len);
            s[k * len] = 0;
            tk_kind[o] = tk_kind[i + 3];
            tk_line[o] = tk_line[i];
            tk_s[o] = s;
            tk_len[o] = (int)(k * len);
            tk_rep[o] = 1;
            o++;
            i += 3;
            continue;
        }
        tk_kind[o] = tk_kind[i];
        tk_line[o] = tk_line[i];
        tk_s[o] = tk_s[i];
        tk_len[o] = tk_len[i];
        o++;
    }
    tk_n = o;
}

static int tk(void) { return tk_kind[tp]; }
static int tk_at(int i) { return i < tk_n ? tk_kind[i] : T_EOF; }
static int tline(void) { return tk_line[tp]; }
static void adv(void) { if (tk_kind[tp] != T_EOF) tp = tp + 1; }
static void p_error(char *msg) { pl_error_at(tline(), msg); }

/* Beyond Subset G: pli takes another spelling of what G already has,
 * from full PL/I (X3.74's parent, X3.53-1976) or IBM's -- DO FOREVER,
 * PUT (list), A, B = e, ITERATE, *PROCESS -- and nothing that changes
 * a G program's meaning.  --strict refuses them with G's reasons
 * (docs/impl.md, "Beyond G"). */
static void p_beyond(char *msg) { if (pl_strict) p_error(msg); }

/* is nm one of statement s's labels (IBM's: a statement may have
 * several, beyond G) */
static int has_label(Ast *s, char *nm) {
    int i;
    for (i = 0; i < s->nlbl; i++) if (strcmp(s->lbl[i], nm) == 0) return 1;
    return 0;
}

/* the current token is the identifier w (or its abbreviation a) */
static int is_kw(char *w) { return tk() == T_ID && strcmp(tk_s[tp], w) == 0; }
static int is_kw2(char *w, char *a) { return tk() == T_ID && (strcmp(tk_s[tp], w) == 0 || (a && strcmp(tk_s[tp], a) == 0)); }
static int kw_at(int i, char *w) { return tk_at(i) == T_ID && strcmp(tk_s[i], w) == 0; }

static int accept(int k) {
    if (tk() == k) { adv(); return 1; }
    return 0;
}

static int expect(int k, char *what) {
    char m[128];
    if (accept(k)) return 1;
    sprintf(m, "expected %s", what);
    p_error(m);
    return 0;
}

/* Skip to just past the next `;` at this nesting level (error recovery). */
static void skip_stmt(void) {
    int depth;
    depth = 0;
    while (tk() != T_EOF) {
        if (tk() == T_LP) depth = depth + 1;
        else if (tk() == T_RP && depth > 0) depth = depth - 1;
        else if (tk() == T_SEMI && depth == 0) { adv(); return; }
        adv();
    }
}

/* the index just past the parenthesized list opening at i */
static int match_paren(int i) {
    int depth;
    depth = 0;
    while (tk_at(i) != T_EOF) {
        if (tk_at(i) == T_LP) depth = depth + 1;
        else if (tk_at(i) == T_RP) { depth = depth - 1; if (depth == 0) return i + 1; }
        else if (tk_at(i) == T_SEMI) return i;
        i = i + 1;
    }
    return i;
}

/* ENVIRONMENT's option list, the implementation's (G 8.6.1.2 Step 2.5),
 * at its ( if it has one: the file attributes it makes.  SLOW-32 has
 * TYPE(U), from IBM's PL/I for Windows (SC18-9977, Chapter 12): a file of
 * bytes, FILEREAD's and FILEWRITE's.  The other TYPEs say how a dataset's
 * records lie and are not taken yet, which is said; any other option is
 * the mainframe's and ignored, as that compiler ignores it.  An S/370
 * has datasets, and no TYPE. */
static int p_environment(void) {
    int end;
    int fa;
    fa = 0;
    if (tk() != T_LP) return 0;
    end = match_paren(tp);
#ifndef PLI_TARGET_S370
    for (adv(); tp < end; adv()) {
        if (is_kw("TYPE") && tk_at(tp + 1) == T_LP && tk_at(tp + 2) == T_ID && tk_at(tp + 3) == T_RP) {
            adv();
            adv();
            if (is_kw("U")) fa = fa | FA_UNFORMATTED;
            else pl_msg_at(tline(), "warning: ", "ENVIRONMENT(TYPE(...)) is taken for TYPE(U) alone, and ignored here");
            adv();
        } else if (tk() == T_LP) tp = match_paren(tp) - 1;
    }
#endif
    tp = end;
    return fa;
}

static Ast *new_ast(int k, int line) {
    Ast *a;
    a = calloc(1, sizeof(Ast));
    if (!a) { fdputs("pli: out of memory\n", 2); exit(1); }
    a->k = k;
    a->line = line;
    return a;
}

/* --- Expressions (G 2.4.21, CH154-CH178) ---------------------------- */

static Ast *p_expr(void);

static Ast *p_list_after_lp(void) {
    /* the current token follows a `(`: a comma list up to `)` */
    Ast *first;
    Ast *last;
    Ast *e;
    first = NULL;
    last = NULL;
    if (accept(T_RP)) return NULL;
    for (;;) {
        if (tk() == T_STAR && (tk_at(tp + 1) == T_COMMA || tk_at(tp + 1) == T_RP)) {
            /* an asterisk argument: a cross-section, P2's */
            e = new_ast(E_REF, tline());
            e->s = "*";
            adv();
        } else e = p_expr();
        if (!e) return first;
        if (last) last->next = e; else first = e;
        last = e;
        if (accept(T_COMMA)) continue;
        expect(T_RP, ")");
        return first;
    }
}

/* A reference (G CH169-CH173): a name, its subscripts or arguments,
 * and qualified names after it -- S(2).A.B: each component an E_REF,
 * the next in z. */
static Ast *p_ref1(void);

static Ast *p_ref(void) {
    Ast *r;
    r = p_ref1();
    /* P -> X: the reference after -> is qualified by this one, its
     * locator (G CH169-CH170), left to right: P -> Q -> X */
    while (tk() == T_ARROW && tk_at(tp + 1) == T_ID) {
        Ast *n;
        adv();
        n = p_ref1();
        n->cv = r;
        r = n;
    }
    return r;
}

/* one reference without a locator */
static Ast *p_ref1(void) {
    Ast *r;
    Ast *c;
    r = new_ast(E_REF, tline());
    r->s = tk_s[tp];
    adv();
    if (tk() == T_LP) {
        adv();
        r->hasargs = 1;
        r->args = p_list_after_lp();
    }
    c = r;
    while (tk() == T_DOT && tk_at(tp + 1) == T_ID) {
        Ast *q;
        adv();
        q = new_ast(E_REF, tline());
        q->s = tk_s[tp];
        adv();
        if (tk() == T_LP) {
            adv();
            q->hasargs = 1;
            q->args = p_list_after_lp();
        }
        c->z = q;
        c = q;
    }
    /* every subscript an asterisk, A(*,*) or S(*).X(*): the whole
     * array, as IBM's take it -- the name without them, the count kept
     * for resolve to check against the dimensions */
    {
        int any;
        int all;
        any = 0;
        all = 1;
        for (c = r; c; c = c->z) {
            Ast *a;
            if (!c->hasargs) continue;
            any = 1;
            for (a = c->args; a; a = a->next)
                if (a->k != E_REF || !a->s || strcmp(a->s, "*") != 0 || a->hasargs || a->z) all = 0;
            if (!c->args) all = 0;
        }
        if (any && all)
            for (c = r; c; c = c->z) {
                Ast *a;
                if (!c->hasargs) continue;
                for (a = c->args; a; a = a->next) c->nstar++;
                c->hasargs = 0;
                c->args = NULL;
            }
    }
    return r;
}

#define PIC_BAD "this picture is not one this implementation takes: numeric (G 4.6.6.1), " \
                "floating-point or character-string (GC28-8201-4 Section D)"

/* a picture's kind: 1 numeric (G's), 2 floating-point, 3 character-
 * string (PL/I (F)'s, beyond G); 0 if it is none of them */
static int pic_kind(Pic *pc, const char *s, int n) {
    static Pic fe;
    if (pic_parse(pc, s, n)) {
        int i;
        if (pc->hassf) p_beyond("the scaling factor F(n) in a picture is IBM's, not Subset G (G 4.6.6.1)");
        for (i = 0; i < pc->n; i++)
            if (pic_isover(pc->el[i].k) || pc->el[i].k == 'Y') {
                p_beyond("the picture characters T, I, R and Y are IBM's, not Subset G (G 4.6.6.1)");
                break;
            }
        return 1;
    }
    if (pic_ischar(s, n)) {
        p_beyond("a character-string picture is IBM's, not Subset G (G 4.6.6.1)");
        return 3;
    }
    if (pic_fparse(pc, &fe, s, n)) {
        p_beyond("a floating-point picture is IBM's, not Subset G (G 4.6.6.1)");
        return 2;
    }
    return 0;
}

static Ast *p_primary(void) {
    Ast *e;
    int line;
    line = tline();
    if (tk() == T_NUM && tk_at(tp + 1) == T_ID && strcmp(tk_s[tp + 1], "SUB") == 0 &&
        strspn(tk_s[tp], "0123456789") == strlen(tk_s[tp]) && atoi(tk_s[tp]) >= 1) {
        /* iSUB (IBM's): the defined array's i-th subscript, in the
         * subscripts of its DEFINED base (GC28-8201-4 Section I) */
        p_beyond("iSUB defining is IBM's, not Subset G (G App. D)");
        e = new_ast(E_ISUB, line);
        e->op = atoi(tk_s[tp]);
        adv();
        adv();
        return e;
    }
    if (tk() == T_NUM && (tk_s[tp][strlen(tk_s[tp]) - 1] == 'I' || tk_s[tp][strlen(tk_s[tp]) - 1] == 'i')) {
        /* an imaginary constant, a real one and I (GC28-8201-4 Chapter
         * 3): its real constant parsed as one, then wrapped */
        Ast *im;
        char *t;
        p_beyond("an imaginary constant (27I) is IBM's COMPLEX, not Subset G (G App. D.5.3)");
        t = tk_s[tp];
        tk_s[tp] = pl_save(t, (int)strlen(t) - 1);
        im = p_primary();
        if (!im) return NULL;
        e = new_ast(E_IMAG, line);
        e->x = im;
        return e;
    }
    if (tk() == T_NUM) {
        e = new_ast(E_NUM, line);
        e->s = tk_s[tp];
        if (e->s[strlen(e->s) - 1] == 'B' || e->s[strlen(e->s) - 1] == 'b') {
            /* IBM's binary constant, beyond G: FIXED BINARY, a digit to
             * a bit of precision; the text kept as the decimal value */
            char *c;
            long v;
            char b[64];
            p_beyond("a binary constant (101B) is IBM's, not Subset G (G App. D)");
            if (strchr(e->s, '.') || strchr(e->s, 'E') || strchr(e->s, 'e')) {
                /* PL/I (F)'s 1.1B, FIXED BINARY(p,q), and 101E3B, FLOAT
                 * BINARY(p): p the digits, q those after the point; the
                 * text kept as the exact decimal value (flags 0x400
                 * fixed, op q; 0x200 float) */
                double m;
                double f;
                int nd;
                int nq;
                int dot;
                nd = 0; nq = 0; dot = 0; m = 0;
                for (c = e->s; *c == '0' || *c == '1' || *c == '.'; c++) {
                    if (*c == '.') { dot = 1; continue; }
                    m = m * 2 + (*c - '0');
                    nd++;
                    if (dot) nq++;
                }
                f = ldexp(m, -nq);
                if (*c == 'E' || *c == 'e') {
                    f = ldexp(f, atoi(c + 1));
                    if (nd > 53) p_error("a binary float constant has at most 53 digits");
                    snprintf(b, sizeof b, "%.17E", f);
                    e->flags |= 0x200;
                } else {
                    if (nd > 31) p_error("a binary constant has at most 31 digits");
                    snprintf(b, sizeof b, "%.*f", nq, f);
                    e->flags |= 0x400;
                    e->op = nq;
                }
                e->len = nd > 0 ? nd : 1;
                e->s = pl_save(b, (int)strlen(b));
                adv();
                return e;
            }
            v = 0;
            for (c = e->s; *c == '0' || *c == '1'; c++) v = v * 2 + (*c - '0');
            e->len = (int)(c - e->s);
            if (e->len > 31) p_error("a binary constant has at most 31 digits");
            sprintf(b, "%ld", v);
            e->s = pl_save(b, (int)strlen(b));
            e->flags |= 0x100;
        }
        adv();
        return e;
    }
    if (tk() == T_STR || tk() == T_BSTR) {
        e = new_ast(tk() == T_STR ? E_STR : E_BSTR, line);
        e->s = tk_s[tp];
        e->len = tk_len[tp];
        adv();
        return e;
    }
    if (tk() == T_ID) return p_ref();
    if (accept(T_LP)) {
        e = p_expr();
        expect(T_RP, ")");
        if (e) e->flags |= 4;      /* parenthesized: an argument so is a dummy */
        return e;
    }
    p_error("expected an expression");
    return NULL;
}

static Ast *mk_bin(int op, Ast *x, Ast *y, int line) {
    Ast *e;
    e = new_ast(E_BIN, line);
    e->op = op;
    e->x = x;
    e->y = y;
    return e;
}

/* expression-two: prefix operators, and ** (right to left) */
static Ast *p_e2(void) {
    Ast *e;
    int line;
    line = tline();
    if (tk() == T_PLUS || tk() == T_MINUS || tk() == T_NOT) {
        int op;
        op = tk();
        adv();
        e = new_ast(E_UN, line);
        e->op = op;
        e->x = p_e2();
        return e;
    }
    e = p_primary();
    if (tk() == T_POWER) {
        adv();
        return mk_bin(T_POWER, e, p_e2(), line);
    }
    return e;
}

static Ast *p_e3(void) {
    Ast *e;
    e = p_e2();
    while (tk() == T_STAR || tk() == T_SLASH) {
        int op;
        int line;
        op = tk(); line = tline(); adv();
        e = mk_bin(op, e, p_e2(), line);
    }
    return e;
}

static Ast *p_e4(void) {
    Ast *e;
    e = p_e3();
    while (tk() == T_PLUS || tk() == T_MINUS) {
        int op;
        int line;
        op = tk(); line = tline(); adv();
        e = mk_bin(op, e, p_e3(), line);
    }
    return e;
}

static Ast *p_e5(void) {
    Ast *e;
    e = p_e4();
    while (tk() == T_CAT) {
        int line;
        line = tline(); adv();
        e = mk_bin(T_CAT, e, p_e4(), line);
    }
    return e;
}

static int is_cmp(int k) {
    return k == T_EQ || k == T_NE || k == T_LT || k == T_GT || k == T_LE ||
           k == T_GE || k == T_NLT || k == T_NGT;
}

static Ast *p_e6(void) {
    Ast *e;
    e = p_e5();
    while (is_cmp(tk())) {
        int op;
        int line;
        op = tk(); line = tline(); adv();
        e = mk_bin(op, e, p_e5(), line);
    }
    return e;
}

static Ast *p_e7(void) {
    Ast *e;
    e = p_e6();
    while (tk() == T_AND) {
        int line;
        line = tline(); adv();
        e = mk_bin(T_AND, e, p_e6(), line);
    }
    return e;
}

/* expression-eight: | and binary ^ (exclusive or) */
static Ast *p_e8(void) {
    Ast *e;
    e = p_e7();
    while (tk() == T_OR || tk() == T_NOT) {
        int op;
        int line;
        op = tk(); line = tline(); adv();
        e = mk_bin(op, e, p_e7(), line);
    }
    return e;
}

static Ast *p_e9(void) {
    Ast *e;
    e = p_e8();
    while (tk() == T_ANDTHEN) {
        int line;
        line = tline(); adv();
        e = mk_bin(T_ANDTHEN, e, p_e8(), line);
    }
    return e;
}

static Ast *p_expr(void) {
    Ast *e;
    e = p_e9();
    while (tk() == T_ORELSE) {
        int line;
        line = tline(); adv();
        e = mk_bin(T_ORELSE, e, p_e9(), line);
    }
    return e;
}

/* --- Attributes (G 2.4.11) ------------------------------------------ */

static void at_bad(Attr *a, char *name, char *when) {
    if (!a->bad) { a->bad = name; a->badwhen = when; }
}

/* (p) or (p,q) after FIXED/FLOAT/BINARY/DECIMAL/PRECISION */
static int p_int_tok(int *v) {
    int neg;
    neg = 0;
    if (accept(T_MINUS)) neg = 1;
    else accept(T_PLUS);
    if (tk() != T_NUM || strchr(tk_s[tp], '.') || strchr(tk_s[tp], 'E') || strchr(tk_s[tp], 'e')) {
        p_error("expected an integer");
        return 0;
    }
    *v = atoi(tk_s[tp]);
    if (neg) *v = -*v;
    adv();
    return 1;
}

static void p_precision(Attr *a) {
    if (tk() != T_LP) return;
    adv();
    if (!p_int_tok(&a->p)) { skip_stmt(); return; }
    a->q = 0;
    if (accept(T_COMMA)) p_int_tok(&a->q);
    a->has |= AT_PREC;
    expect(T_RP, ")");
}

static void p_attrs(Attr *a);
#ifdef PLI_TARGET_S370
/* pli370's (s370/pli_s370_main.h): OPTIONS(...) on a declaration, MVS's
 * linkage to assembler routines, into a->s370opts */
static void pli_s370_options(Attr *a);
#endif

/* ENTRY(descriptors) and RETURNS(descriptor): P1 takes RETURNS */
static Attr *p_returns(void) {
    Attr *r;
    r = calloc(1, sizeof(Attr));
    if (!r) { fdputs("pli: out of memory\n", 2); exit(1); }
    expect(T_LP, "( after RETURNS");
    p_attrs(r);
    expect(T_RP, ")");
    return r;
}

static void p_dims(Attr *a);

/* descriptors, after ENTRY( or WHEN(, to their ), each a dimension
 * suffix and attributes as a parameter's declaration (G CH38, CH44):
 * how many, the array of them in *out.  None written is full PL/I's
 * null descriptor: in ENTRY the argument passed as it is (X3.53
 * 4.3.6.1; GC33-0009 "ENTRY attribute"), in WHEN, as * is, any. */
static int p_descs(Attr **out, int when) {
    int n;
    n = 0;
    *out = NULL;
    if (accept(T_RP)) return 0;
    for (;;) {
        Attr *d;
        *out = realloc(*out, (size_t)(n + 1) * sizeof(Attr));
        if (!*out) { fdputs("pli: out of memory\n", 2); exit(1); }
        d = &(*out)[n];
        memset(d, 0, sizeof(Attr));
        if (when && tk() == T_STAR) { adv(); d->nulldesc = 1; }
        else if (tk() == T_COMMA || tk() == T_RP) {
            if (!when) p_beyond("a null descriptor, ENTRY(,X), is full PL/I's, not Subset G (G App. D)");
            d->nulldesc = 1;
        } else {
            if (tk() == T_NUM) { adv(); p_error("structure descriptors are not yet taken"); }
            if (tk() == T_LP) p_dims(d);
            p_attrs(d);
        }
        n++;
        if (accept(T_COMMA)) continue;
        expect(T_RP, ")");
        return n;
    }
}

/* INITIAL (G CH50-CH55): items, iteration factors, (*) */
static Ast *p_init_items(void) {
    Ast *first;
    Ast *last;
    Ast *e;
    first = NULL;
    last = NULL;
    for (;;) {
        int line;
        line = tline();
        if (tk() == T_LP) {
            /* (factor) item or (factor)(items) -- or a parenthesized
             * expression, which G allows as an item */
            int j;
            j = match_paren(tp);
            if (tk_at(j) != T_COMMA && tk_at(j) != T_RP) {
                e = new_ast(E_ITER, line);
                adv();
                if (tk() == T_STAR) { adv(); e->x = NULL; }
                else e->x = p_expr();
                expect(T_RP, ")");
                if (accept(T_LP)) e->args = p_init_items();
                else if (tk() == T_STAR) { adv(); e->args = NULL; }
                else if ((tk() == T_STR || tk() == T_BSTR) && tk_rep && tk_rep[tp]) e->args = p_e2();
                else if (tk() == T_STR || tk() == T_BSTR) {
                    /* G CH52: after an iteration factor a string is in
                     * parentheses, (n)('..'), so it cannot be read as
                     * a repetition of the string */
                    p_error("a string after an iteration factor is parenthesized: (n)('...') (G CH52)");
                    e->args = p_e2();
                }
                else e->args = p_e2();
            } else e = p_expr();
        } else if (tk() == T_STAR) {
            e = new_ast(E_REF, line);
            e->s = "*";
            adv();
        } else e = p_expr();
        if (!e) return first;
        if (last) last->next = e; else first = e;
        last = e;
        if (accept(T_COMMA)) continue;
        expect(T_RP, ")");
        return first;
    }
}

/* [REFER(member)] after an extent expression x (G CH35-CH36) */
static void p_refer(Attr *a, Ast *x, int k) {
    if (!is_kw("REFER")) return;
    adv();
    if (a->refer) p_error("more than one REFER in a declaration (G 4.7.3 Step 1)");
    expect(T_LP, "(");
    a->refer = p_ref();
    a->referx = x;
    a->referk = k;
    expect(T_RP, ")");
}

static void p_dims(Attr *a) {
    /* the current token is `(`: bound pairs */
    adv();
    for (;;) {
        Ast *e;
        if (a->ndim >= MAX_DIM) { p_error("more than 15 dimensions"); skip_stmt(); return; }
        if (tk() == T_STAR) {
            adv();
            a->dimstar[a->ndim] = 1;
            a->lo[a->ndim] = NULL;
            a->hi[a->ndim] = NULL;
        } else {
            e = p_expr();
            if (accept(T_COLON)) {
                a->lo[a->ndim] = e;
                a->hi[a->ndim] = p_expr();
            } else {
                a->lo[a->ndim] = NULL;
                a->hi[a->ndim] = e;
            }
        }
        if (a->hi[a->ndim]) p_refer(a, a->hi[a->ndim], 2 + a->ndim);
        a->ndim = a->ndim + 1;
        if (accept(T_COMMA)) continue;
        expect(T_RP, ")");
        return;
    }
}

static int p_attrs_dft;   /* in DEFAULT: VALUE( is its own, not a constant's */

static void p_attrs(Attr *a) {
    for (;;) {
        if (p_attrs_dft && is_kw("VALUE") && tk_at(tp + 1) == T_LP) return;
        if (tk() != T_ID) {
            if (tk() == T_LP && a->ndim == 0) { p_dims(a); continue; }
            return;
        }
        if (is_kw("FIXED")) { adv(); a->has |= AT_FIXED; p_precision(a); }
        else if (is_kw("FLOAT")) { adv(); a->has |= AT_FLOAT; p_precision(a); }
        else if (is_kw2("BINARY", "BIN")) { adv(); a->has |= AT_BINARY; p_precision(a); }
        else if (is_kw2("DECIMAL", "DEC")) { adv(); a->has |= AT_DECIMAL; p_precision(a); }
        else if (is_kw2("PRECISION", "PREC")) { adv(); p_precision(a); }
        else if (is_kw2("CHARACTER", "CHAR") || is_kw("BIT")) {
            a->has |= is_kw("BIT") ? AT_BIT : AT_CHAR;
            adv();
            if (accept(T_LP)) {
                if (tk() == T_STAR && tk_at(tp + 1) == T_RP) { adv(); a->lenstar = 1; }
                else { a->lenx = p_expr(); p_refer(a, a->lenx, 1); }
                expect(T_RP, ")");
            }
        }
        else if (is_kw2("VARYING", "VAR")) { adv(); a->has |= AT_VARYING; }
        else if (is_kw2("NONVARYING", "NONVAR")) { adv(); a->has |= AT_NONVAR; }
        else if (is_kw2("AUTOMATIC", "AUTO")) { adv(); a->sc = SC_AUTO; }
        else if (is_kw("STATIC")) { adv(); a->sc = SC_STATIC; }
        else if (is_kw("BASED")) {
            adv();
            a->sc = SC_BASED;
            if (accept(T_LP)) { a->based = p_expr(); expect(T_RP, ")"); }
        }
        else if (is_kw2("PARAMETER", "PARM")) { adv(); a->sc = SC_PARAM; }
        else if (is_kw2("EXTERNAL", "EXT")) {
            adv(); a->has |= AT_EXTERNAL;
            if (tk() == T_LP) { at_bad(a, "EXTERNAL('name')", "P3"); tp = match_paren(tp); }
        }
        else if (is_kw2("INTERNAL", "INT")) { adv(); a->has |= AT_INTERNAL; }
        else if (is_kw("BUILTIN")) { adv(); a->has |= AT_BUILTIN; }
        else if (is_kw("ENTRY")) {
            /* ENTRY(descriptors) (G CH38, CH44): each a dimension
             * suffix and attributes, as a parameter's declaration */
            adv();
            a->has |= AT_ENTRY;
            if (accept(T_LP)) {
                a->hasdesc = 1;
                a->ndesc = p_descs(&a->desc, 0);
            }
        }
        else if (is_kw("GENERIC")) {
            /* full PL/I's GENERIC: entries, each chosen when its
             * descriptors match the arguments */
            adv();
            p_beyond("GENERIC is full PL/I's, not Subset G (G App. D)");
            a->has |= AT_GENERIC;
            expect(T_LP, "(");
            for (;;) {
                if (tk() != T_ID) { p_error("GENERIC lists entries: name WHEN(descriptors)"); break; }
                a->gname = realloc(a->gname, (size_t)(a->ngen + 1) * sizeof(char *));
                a->gdesc = realloc(a->gdesc, (size_t)(a->ngen + 1) * sizeof(Attr *));
                a->gnd = realloc(a->gnd, (size_t)(a->ngen + 1) * sizeof(int));
                if (!a->gname || !a->gdesc || !a->gnd) { fdputs("pli: out of memory\n", 2); exit(1); }
                a->gname[a->ngen] = tk_s[tp];
                a->gdesc[a->ngen] = NULL;
                adv();
                /* name WHEN(descriptors), the Optimizer's; name
                 * ENTRY(descriptors), PL/I (F)'s (GC28-8201-4) */
                if (!is_kw("WHEN") && !is_kw("ENTRY")) {
                    p_error("a GENERIC member is name WHEN(descriptors), or name ENTRY(descriptors) as PL/I (F) writes it");
                    break;
                }
                adv();
                expect(T_LP, "(");
                a->gnd[a->ngen] = p_descs(&a->gdesc[a->ngen], 1);
                a->ngen++;
                if (accept(T_COMMA)) continue;
                expect(T_RP, ")");
                break;
            }
        }
        else if (is_kw("RETURNS")) { adv(); a->has |= AT_RETURNS; a->ret = p_returns(); }
        else if (is_kw("FILE")) { adv(); a->has |= AT_FILE; }
        else if (is_kw("PRINT")) { adv(); a->has |= AT_PRINT; a->fattrs |= FA_PRINT; }
        else if (is_kw("STREAM")) { adv(); a->has |= AT_STREAM; a->fattrs |= FA_STREAM; }
        else if (is_kw("OUTPUT")) { adv(); a->has |= AT_OUTPUT; a->fattrs |= FA_OUTPUT; }
        else if (is_kw("INPUT")) { adv(); a->has |= AT_INPUT; a->fattrs |= FA_INPUT; }
        else if (is_kw("RECORD")) { adv(); a->fattrs |= FA_RECORD; }
        else if (is_kw("UPDATE")) { adv(); a->fattrs |= FA_UPDATE; }
        else if (is_kw("KEYED")) { adv(); a->fattrs |= FA_KEYED; }
        else if (is_kw("DIRECT")) { adv(); a->fattrs |= FA_DIRECT; }
        else if (is_kw2("SEQUENTIAL", "SEQL")) { adv(); a->fattrs |= FA_SEQUENTIAL; }
        else if (is_kw("NONPRINT")) { adv(); a->fattrs |= FA_NONPRINT; }
        else if (is_kw2("BUFFERED", "BUF")) { p_beyond("BUFFERED is IBM's, not Subset G"); adv(); a->fattrs |= FA_BUFFERED; }
        else if (is_kw2("UNBUFFERED", "UNBUF")) { p_beyond("UNBUFFERED is IBM's, not Subset G"); adv(); a->fattrs |= FA_UNBUFFERED; }
        else if (is_kw2("EXCLUSIVE", "EXCL")) { p_beyond("EXCLUSIVE is IBM's, not Subset G"); adv(); a->fattrs |= FA_EXCLUSIVE; }
        else if (is_kw2("ENVIRONMENT", "ENV")) {
            adv();
            a->env = 1;
            a->fattrs |= p_environment();
        }
        else if (is_kw("LABEL")) { adv(); a->has |= AT_LABEL; }
        else if (is_kw2("POINTER", "PTR")) { adv(); a->has |= AT_POINTER; }
        else if (is_kw("ALIGNED")) { adv(); a->has |= AT_ALIGNED; }
        else if (is_kw2("UNALIGNED", "UNAL")) { adv(); a->has |= AT_UNALIGNED; }
        else if (is_kw2("INITIAL", "INIT")) {
            adv();
            a->has |= AT_INIT;
            if (expect(T_LP, "( after INITIAL")) a->init = p_init_items();
        }
        else if (is_kw2("DIMENSION", "DIM")) { adv(); if (tk() == T_LP) p_dims(a); }
        else if (is_kw2("DEFINED", "DEF")) {
            /* DEFINED(ref) (G CH37); the parentheses as full PL/I may omit them */
            adv();
            a->sc = SC_DEFINED;
            if (accept(T_LP)) { if (tk() == T_ID) a->defref = p_ref(); else p_error("expected a reference"); expect(T_RP, ")"); }
            else if (tk() == T_ID) a->defref = p_ref();
            else p_error("expected a reference after DEFINED");
        }
        else if (is_kw2("POSITION", "POS") && tk_at(tp + 1) == T_LP) {
            /* IBM's, beyond G: string overlay defining from the e-th
             * character or bit of the base (SC26-3114 "POSITION") */
            p_beyond("POSITION is IBM's, not Subset G (G App. D.5.2)");
            adv(); adv();
            a->pos = p_expr();
            expect(T_RP, ")");
        }
        else if (is_kw("VALUE") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            a->value = p_expr();
            expect(T_RP, ")");
        }
        else if (is_kw2("PICTURE", "PIC")) {
            /* PICTURE 'picture' (G CH37, 4.6.6): expanded and checked now */
            char buf[PIC_MAX * 2];
            int k;
            Pic pc;
            adv();
            if (tk() != T_STR) p_error("PICTURE is followed by a picture string");
            else {
                k = pic_expand(tk_s[tp], tk_len[tp], buf, (int)sizeof(buf));
                if (k < 0 || !pic_kind(&pc, buf, k)) p_error(PIC_BAD);
                else a->pic = pl_save(buf, k);
                adv();
            }
        }
        else if (is_kw("CONTROLLED") || is_kw("CTL")) {
            /* IBM's (beyond G): generations stacked by ALLOCATE and
             * FREE, each with its own extents */
            p_beyond("CONTROLLED is IBM's, not Subset G (G App. D.5.3)");
            adv();
            a->sc = SC_BASED;
            a->ctl = 1;
        }
        else if (is_kw("COMPLEX") || is_kw("CPLX")) {
            /* IBM's mode attribute (GC28-8201-4 Chapter 3): a precision may follow */
            p_beyond("COMPLEX is IBM's, not Subset G (G App. D.5.3)");
            adv();
            if (a->cplx == 2) p_error("REAL and COMPLEX together");
            a->cplx = 1;
            p_precision(a);
        }
        else if (is_kw("LIKE")) {
            /* IBM's LIKE s: the members of the structure s (beyond G) */
            p_beyond("LIKE (not Subset G: G App. D.5.3)");
            a->likeline = tk_line[tp];
            adv();
            if (tk() == T_ID) {
                char q[256];
                snprintf(q, sizeof(q), "%s", tk_s[tp]);
                adv();
                while (tk() == T_DOT && tk_at(tp + 1) == T_ID) {
                    adv();
                    if (strlen(q) + strlen(tk_s[tp]) + 2 < sizeof(q)) { strcat(q, "."); strcat(q, tk_s[tp]); }
                    adv();
                }
                a->like = strdup(q);
                a->likegen = 1;
                if (tk() == T_LP) p_error("LIKE names a structure, not an element of an array of them (IBM's rule)");
            } else p_error("expected the structure LIKE copies");
        }
        else if (is_kw("REAL")) {
            adv();
            if (a->cplx == 1) p_error("REAL and COMPLEX together");
            a->cplx = 2;
            p_precision(a);
        }
        else if (is_kw("UNION")) { adv(); a->has |= AT_UNION; }
        else if (is_kw("AREA")) {
            /* AREA[(size | *)] (G CH38-CH39) */
            adv();
            a->has |= AT_AREA;
            if (accept(T_LP)) {
                if (tk() == T_STAR && tk_at(tp + 1) == T_RP) { adv(); a->lenstar = 1; }
                else a->lenx = p_expr();
                expect(T_RP, ")");
            }
        }
        else if (is_kw("OFFSET")) {
            adv();
            a->has |= AT_OFFSET;
            if (accept(T_LP)) { if (tk() == T_ID) a->offarea = p_ref(); expect(T_RP, ")"); }
        }
        else if (is_kw("VARIABLE")) { adv(); a->has |= AT_VARIABLE; }
        else if (is_kw("SYSTEM")) {
            /* SYSTEM: the standard defaults, no DEFAULT rule (beyond G) */
            p_beyond("SYSTEM is full PL/I's DEFAULT, not Subset G (G App. D)");
            adv(); a->has |= AT_SYSTEM;
        }
        else if (is_kw("STRUCTURE") || is_kw("MEMBER")) {
            /* G's own words, not to be written (G 2.4.11.3 Note) */
            at_bad(a, tk_s[tp], NULL);
            adv();
        }
        else if (is_kw("CONDITION") || is_kw("COND")) { adv(); a->has |= AT_CONDITION; }
        else if (is_kw("TASK")) {
            /* IBM's task variable (GC28-8201-4 Chapter 15): not done,
               as CALL ... TASK is not */
            p_error("the TASK attribute is IBM's multitasking, not supported");
            adv();
        }
        else if (is_kw("EVENT")) {
            /* IBM's EVENT: on MVS an ECB, a word WAIT waits on
             * (beyond G; the user's ruling, 2026-12-05: declared on
             * both targets, WAIT on MVS alone) */
            p_beyond("EVENT is IBM's, not Subset G (G App. D.5.3)");
            adv();
            a->event = 1;
        }
#ifndef PLI_TARGET_S370
        else if (is_kw("OPTIONS")) {
            /* ENTRY ... OPTIONS(ASM, INTER, RETCODE): MVS's linkage to
             * assembler routines and its services -- pli370's, never
             * SLOW-32's (the user's ruling, 2026-12-02) */
            at_bad(a, "OPTIONS on a declaration (ASSEMBLER, INTER, RETCODE) is MVS's linkage: pli370 takes it, not SLOW-32", NULL);
            adv();
            if (tk() == T_LP) tp = match_paren(tp);
        }
#else
        else if (is_kw("OPTIONS")) pli_s370_options(a);
#endif
        else if (is_kw("FORMAT") || is_kw("RESERVED") || is_kw("VALUE") || is_kw("OPTIONS")) {
            at_bad(a, tk_s[tp], "a later milestone");
            adv();
            if (tk() == T_LP) tp = match_paren(tp);
        }
        else return;
    }
}

/* One declaration (G CH27), its factored attributes applied: a list
 * `(A, B) attrs` declares each with the attributes after the list on
 * top of its own. */
static void merge_attr(Attr *into, Attr *from) {
    int i;
    into->has |= from->has;
    if (from->has & AT_PREC) { into->p = from->p; into->q = from->q; }
    if (from->lenx || from->lenstar) { into->lenx = from->lenx; into->lenstar = from->lenstar; }
    if (from->sc) { into->sc = from->sc; into->ctl = from->ctl; }
    if (from->init) into->init = from->init;
    if (from->ret) into->ret = from->ret;
    if (from->based) into->based = from->based;
    if (from->defref) into->defref = from->defref;
    if (from->pos) into->pos = from->pos;
    if (from->value) into->value = from->value;
    if (from->offarea) into->offarea = from->offarea;
    into->fattrs |= from->fattrs;
    into->env |= from->env;
    if (from->pic) into->pic = from->pic;
    if (from->refer) { into->refer = from->refer; into->referx = from->referx; into->referk = from->referk; }
    if (from->hasdesc) { into->desc = from->desc; into->ndesc = from->ndesc; into->hasdesc = 1; }
    if (from->ndim && !into->ndim) {
        into->ndim = from->ndim;
        for (i = 0; i < from->ndim; i++) {
            into->lo[i] = from->lo[i]; into->hi[i] = from->hi[i]; into->dimstar[i] = from->dimstar[i];
        }
    }
    if (from->bad && !into->bad) { into->bad = from->bad; into->badwhen = from->badwhen; }
    if (from->s370opts) into->s370opts = from->s370opts;
    if (from->event) into->event = 1;
    if (from->cplx) into->cplx = from->cplx;
    if (from->like) { into->like = from->like; into->likeline = from->likeline; into->likegen = from->likegen; }
}

static Decl *p_declaration(Decl **tail) {
    int level;
    Decl *first;
    Decl *d;
    level = 0;
    if (tk() == T_NUM) {
        level = atoi(tk_s[tp]);
        adv();
    }
    if (accept(T_LP)) {
        Decl *in;
        Decl *q;
        Decl *intail;
        Attr outer;
        in = NULL;
        intail = NULL;
        for (;;) {
            Decl *one;
            one = p_declaration(&intail);
            if (!in) in = one;
            if (!one) break;
            if (accept(T_COMMA)) continue;
            expect(T_RP, ")");
            break;
        }
        memset(&outer, 0, sizeof(outer));
        p_attrs(&outer);
        for (q = in; q; q = q->next) {
            merge_attr(&q->a, &outer);
            if (level && !q->level) q->level = level;
        }
        if (in) {
            if (*tail) (*tail)->next = in;
            *tail = intail;
        }
        return in;
    }
    if (tk() != T_ID) { p_error("expected a name to declare"); return NULL; }
    d = calloc(1, sizeof(Decl));
    if (!d) { fdputs("pli: out of memory\n", 2); exit(1); }
    d->name = tk_s[tp];
    d->line = tline();
    d->level = level;
    adv();
    if (tk() == T_LP) p_dims(&d->a);
    p_attrs(&d->a);
    first = d;
    if (*tail) (*tail)->next = d;
    *tail = d;
    return first;
}

/* DEFAULT's attribute specification: attributes, and VALUE(attrs, ...)
 * for the precisions, lengths and sizes they complete */
static void p_dft_attrs(Dft *r) {
    for (;;) {
        p_attrs_dft = 1;
        p_attrs(r->a);
        p_attrs_dft = 0;
        if (is_kw("VALUE") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            for (;;) {
                Attr *v;
                r->val = realloc(r->val, sizeof(Attr) * (size_t)(r->nval + 1));
                if (!r->val) { fdputs("pli: out of memory\n", 2); exit(1); }
                v = &r->val[r->nval++];
                memset(v, 0, sizeof(*v));
                p_attrs(v);
                if (!(v->has & (AT_FIXED | AT_FLOAT | AT_BINARY | AT_DECIMAL | AT_CHAR | AT_BIT | AT_AREA)))
                    p_error("VALUE gives a precision, length or size: FIXED BINARY(31), CHARACTER(10), AREA(2000) ...");
                if (!accept(T_COMMA)) break;
            }
            expect(T_RP, ")");
            continue;
        }
        break;
    }
    if (r->a->has & (AT_ENTRY | AT_RETURNS | AT_VARIABLE | AT_FILE | AT_CONDITION) || r->a->fattrs || r->a->env)
        p_error("DEFAULT does not give ENTRY, RETURNS, VARIABLE, CONDITION or a file's attributes");
    if (r->a->has & AT_INIT) p_error("INITIAL in DEFAULT is not yet taken");
    if (r->a->sc == SC_PARAM || r->a->sc == SC_DEFINED || (r->a->sc == SC_BASED && !r->a->based))
        p_error("DEFAULT's storage class is AUTOMATIC, STATIC or BASED(p)");
}

/* DEFAULT spec, ...;  a spec RANGE(r, ...) or DESCRIPTORS and its
 * attributes, or (spec, ...) attributes: those factored onto each */
static Dft *p_dft_list(int line) {
    Dft *first;
    Dft **tail;
    first = NULL;
    tail = &first;
    for (;;) {
        Dft *r;
        if (accept(T_LP)) {
            Dft *in;
            Dft *f;
            Dft fac;
            in = p_dft_list(line);
            expect(T_RP, ")");
            memset(&fac, 0, sizeof(fac));
            fac.a = calloc(1, sizeof(Attr));
            if (!fac.a) { fdputs("pli: out of memory\n", 2); exit(1); }
            p_dft_attrs(&fac);
            for (f = in; f; f = f->next) {
                int i;
                merge_attr(f->a, fac.a);
                for (i = 0; i < fac.nval; i++) {
                    f->val = realloc(f->val, sizeof(Attr) * (size_t)(f->nval + 1));
                    if (!f->val) { fdputs("pli: out of memory\n", 2); exit(1); }
                    f->val[f->nval++] = fac.val[i];
                }
            }
            *tail = in;
            while (*tail) tail = &(*tail)->next;
        } else {
            r = calloc(1, sizeof(Dft));
            if (r) r->a = calloc(1, sizeof(Attr));
            if (!r || !r->a) { fdputs("pli: out of memory\n", 2); exit(1); }
            r->line = line;
            if (is_kw2("DESCRIPTORS", "DESC")) {
                adv();
                r->rk[r->nr++] = DR_DESC;
            } else if (is_kw("RANGE") && tk_at(tp + 1) == T_LP) {
                adv(); adv();
                for (;;) {
                    int k;
                    if (r->nr >= DFT_MAXR) { p_error("too many ranges in one RANGE"); break; }
                    k = r->nr;
                    if (tk() == T_STAR) { adv(); r->rk[k] = DR_STAR; }
                    else if (tk() == T_ID && tk_at(tp + 1) == T_COLON && tk_at(tp + 2) == T_ID) {
                        if (strlen(tk_s[tp]) != 1 || strlen(tk_s[tp + 2]) != 1 || !isalpha((unsigned char)tk_s[tp][0]) || !isalpha((unsigned char)tk_s[tp + 2][0]))
                            p_error("RANGE(l:l) is two letters");
                        r->rk[k] = DR_LETTER;
                        r->lo[k] = tk_s[tp][0];
                        r->hi[k] = tk_s[tp + 2][0];
                        if (r->lo[k] > r->hi[k]) p_error("RANGE(l:l) goes from the first letter to a later one");
                        adv(); adv(); adv();
                    } else if (tk() == T_ID) {
                        r->rk[k] = DR_PREFIX;
                        r->pfx[k] = tk_s[tp];
                        adv();
                    } else { p_error("RANGE takes *, letter:letter or a name's beginning"); break; }
                    r->nr++;
                    if (!accept(T_COMMA)) break;
                }
                expect(T_RP, ")");
            } else {
                p_error("expected RANGE(...) or DESCRIPTORS in DEFAULT");
                return first;
            }
            p_dft_attrs(r);
            *tail = r;
            tail = &r->next;
        }
        if (tk() == T_COMMA) { adv(); continue; }
        return first;
    }
}

static Ast *p_declare(int line) {
    Ast *s;
    Decl *tail;
    s = new_ast(S_DECL, line);
    tail = NULL;
    for (;;) {
        Decl *d;
        d = p_declaration(&tail);
        if (!s->decls) s->decls = d;
        if (!d) { skip_stmt(); return s; }
        if (accept(T_COMMA)) continue;
        break;
    }
    if (!accept(T_SEMI)) {
        p_error("expected , or ; in DECLARE (an attribute not known?)");
        skip_stmt();
    }
    return s;
}

/* --- Statements ----------------------------------------------------- */

static Ast *p_stmt(void);

/* statements up to the END that closes the group or block `owner`;
 * END's label, if any, must name it (G App. D.1.1: one END closes
 * one group) */
/* set by p_body for the statement it reads next: a label may be on an
 * END there (G CH75), and only there */
static int p_end_label;
/* L: END; -- p_stmt counted the statement at its label */
static int p_end_counted;

static Ast *p_body(Ast *owner) {
    Ast *first;
    Ast *last;
    Ast *s;
    first = NULL;
    last = NULL;
    for (;;) {
        if (tk() == T_EOF) {
            pl_error_at(owner->line, "no END for this group or block");
            return first;
        }
        if (is_kw("END") && (tk_at(tp + 1) == T_SEMI || (tk_at(tp + 1) == T_ID && tk_at(tp + 2) == T_SEMI))) {
            if (!p_end_counted) pl_stmt_begin(tline());
            p_end_counted = 0;
            adv();
            if (tk() == T_ID) {
                if (!has_label(owner, tk_s[tp])) {
                    char m[400], lb[160];
                    sprintf(m, "END %s does not close the group or block of line %s", tk_s[tp], pl_linestr(owner->line, lb));
                    p_error(m);
                }
                adv();
            }
            expect(T_SEMI, ";");
            return first;
        }
        p_end_label = 1;
        s = p_stmt();
        if (!s) continue;
        if (last) last->next = s; else first = s;
        last = s;
    }
}

/* a specification after its `=` (G CH63-CH66): the start, then TO and
 * BY in either order or REPEAT, then WHILE and UNTIL in either order */
static void p_spec_rest(Ast *e) {
    e->x = p_expr();
    if (is_kw("TO")) { adv(); e->y = p_expr(); if (is_kw("BY")) { adv(); e->z = p_expr(); } }
    else if (is_kw("BY")) { adv(); e->z = p_expr(); if (is_kw("TO")) { adv(); e->y = p_expr(); } }
    else if (is_kw("REPEAT")) { adv(); e->rep = p_expr(); }
    for (;;) {
        if (is_kw("WHILE") && !e->wh) {
            adv();
            if (expect(T_LP, "( after WHILE")) { e->wh = p_expr(); expect(T_RP, ")"); }
        } else if (is_kw("UNTIL") && !e->un) {
            adv();
            if (expect(T_LP, "( after UNTIL")) { e->un = p_expr(); expect(T_RP, ")"); }
        } else break;
    }
}

/* full PL/I's further specifications, `, spec, spec ...` (beyond G,
 * App. D.2.1): each a node of e's kind on e->els, by next, the control
 * variable e's */
static void p_more_specs(Ast *e) {
    Ast *last;
    last = NULL;
    while (tk() == T_COMMA) {
        Ast *n;
        p_beyond("a DO with several specifications is not Subset G (G App. D.2.1)");
        adv();
        n = new_ast(e->k, tline());
        n->op = e->op;
        n->cv = e->cv;
        p_spec_rest(n);
        if (last) last->next = n; else e->els = n;
        last = n;
    }
}

static Ast *p_do(int line) {
    Ast *s;
    s = new_ast(S_DO, line);
    if (accept(T_SEMI)) { s->op = DO_SIMPLE; return s; }
    if (is_kw("LOOP") && tk_at(tp + 1) == T_SEMI) {
        adv(); adv();
        s->op = DO_LOOP;
        return s;
    }
    if (is_kw("FOREVER") && tk_at(tp + 1) == T_SEMI) {
        p_beyond("DO FOREVER is not Subset G: G spells it DO LOOP");
        adv(); adv();
        s->op = DO_LOOP;
        return s;
    }
    if ((is_kw("WHILE") || is_kw("UNTIL")) && tk_at(tp + 1) == T_LP) {
        s->op = DO_WHILE;
    } else {
        s->op = DO_SPEC;
        if (tk() != T_ID) { p_error("expected a control variable"); skip_stmt(); return s; }
        s->cv = p_ref();
        if (!expect(T_EQ, "= in DO")) { skip_stmt(); return s; }
        p_spec_rest(s);
        p_more_specs(s);
    }
    for (;;) {
        if (is_kw("WHILE") && !s->wh) {
            adv();
            if (expect(T_LP, "( after WHILE")) { s->wh = p_expr(); expect(T_RP, ")"); }
        } else if (is_kw("UNTIL") && !s->un) {
            adv();
            if (expect(T_LP, "( after UNTIL")) { s->un = p_expr(); expect(T_RP, ")"); }
        } else break;
    }
    if (tk() == T_COMMA) {
        p_error("a DO with several specifications is not Subset G (G App. D.2.1)");
        skip_stmt();
        return s;
    }
    if (!expect(T_SEMI, "; at the end of DO")) skip_stmt();
    return s;
}

/* Is the `(` at i a repetitive item: DO at its own depth before its `)`? */
static int is_dolist(int i) {
    int depth;
    depth = 0;
    for (; tk_at(i) != T_EOF && tk_at(i) != T_SEMI; i++) {
        if (tk_at(i) == T_LP) depth = depth + 1;
        else if (tk_at(i) == T_RP) { depth = depth - 1; if (depth == 0) return 0; }
        else if (depth == 1 && kw_at(i, "DO")) return 1;
    }
    return 0;
}

/* one data item (G CH125, CH130): an expression, or (items DO spec),
 * whose items are data items themselves */
static Ast *p_data_item(void) {
    Ast *e;
    Ast *il;
    if (!(tk() == T_LP && is_dolist(tp))) return p_expr();
    e = new_ast(E_DOLIST, tline());
    adv();
    il = NULL;
    for (;;) {
        Ast *it;
        it = p_data_item();
        if (!it) return NULL;
        if (il) il->next = it; else e->args = it;
        il = it;
        if (accept(T_COMMA)) continue;
        break;
    }
    if (!is_kw("DO")) { p_error("expected DO in a repetitive item"); return NULL; }
    adv();
    if (tk() != T_ID) { p_error("expected a control variable"); return NULL; }
    e->cv = p_ref();
    if (!expect(T_EQ, "= in DO")) return NULL;
    p_spec_rest(e);
    p_more_specs(e);
    expect(T_RP, ") after the DO specification");
    return e;
}

/* a data list, the cursor past its `(` */
static Ast *p_data_list(void) {
    Ast *first;
    Ast *last;
    Ast *e;
    first = NULL;
    last = NULL;
    if (accept(T_RP)) return NULL;
    for (;;) {
        e = p_data_item();
        if (!e) return first;
        if (last) last->next = e; else first = e;
        last = e;
        if (accept(T_COMMA)) continue;
        expect(T_RP, ")");
        return first;
    }
}

/* PUT [FILE(f)] [PAGE] [SKIP[(n)]] [LINE(n)] [LIST(items)] in any order */
/* --- format lists (G CH133-CH153) ----------------------------------- */

static Ast *p_fmt_list(void);

static Ast *p_fmt_paren_expr(void) {
    Ast *e;
    expect(T_LP, "(");
    e = p_expr();
    expect(T_RP, ")");
    return e;
}

/* a format item (CH136-CH152) */
static Ast *p_fmt_item(void) {
    Ast *f;
    char *n;
    f = new_ast(E_FMT, tline());
    if (tk() != T_ID) { p_error("expected a format item"); return NULL; }
    n = tk_s[tp];
    adv();
    if (!strcmp(n, "F") || !strcmp(n, "E")) {
        f->op = n[0] == 'F' ? FK_F : FK_E;
        expect(T_LP, "(");
        f->x = p_expr();
        if (accept(T_COMMA)) f->y = p_expr();
        expect(T_RP, ")");
    } else if (!strcmp(n, "P")) {
        /* P 'picture' (CH141): expanded and checked now */
        char buf[PIC_MAX * 2];
        int k;
        Pic pc;
        f->op = FK_P;
        if (tk() != T_STR) { p_error("P is followed by a picture string"); return NULL; }
        k = pic_expand(tk_s[tp], tk_len[tp], buf, (int)sizeof(buf));
        if (k < 0 || !pic_kind(&pc, buf, k)) p_error(PIC_BAD);
        f->s = pl_save(buf, k < 0 ? 0 : k);
        f->len = k < 0 ? 0 : k;
        adv();
    } else if (!strcmp(n, "C")) {
        /* C(real-item[, real-item]) (GC28-8201-4 Chapter 9): F, E or P
         * each, the second the first's when omitted */
        Ast *r;
        f->op = FK_C;
        expect(T_LP, "(");
        f->args = p_fmt_item();
        if (accept(T_COMMA)) { if (f->args) f->args->next = p_fmt_item(); }
        expect(T_RP, ")");
        for (r = f->args; r; r = r->next)
            if (r->op != FK_F && r->op != FK_E && r->op != FK_P) p_error("C's format items are F, E or P");
        if (!f->args) return NULL;
    } else if (!strcmp(n, "A")) {
        f->op = FK_A;
        if (tk() == T_LP) f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "B") || !strcmp(n, "B1") || !strcmp(n, "B2") || !strcmp(n, "B3") || !strcmp(n, "B4")) {
        f->op = FK_B;
        f->len = n[1] ? n[1] - '0' : 1;
        if (tk() == T_LP) f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "L")) {
        f->op = FK_L;
    } else if (!strcmp(n, "X")) {
        f->op = FC_X;
        f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "SKIP")) {
        f->op = FC_SKIP;
        if (tk() == T_LP) f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "LINE")) {
        f->op = FC_LINE;
        f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "PAGE")) {
        f->op = FC_PAGE;
    } else if (!strcmp(n, "TAB")) {
        f->op = FC_TAB;
        if (tk() == T_LP) f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "COLUMN") || !strcmp(n, "COL")) {
        f->op = FC_COLUMN;
        f->x = p_fmt_paren_expr();
    } else if (!strcmp(n, "R")) {
        f->op = FK_R;
        expect(T_LP, "(");
        if (tk() == T_ID) { f->z = new_ast(E_REF, tline()); f->z->s = tk_s[tp]; adv(); }
        else p_error("R names a FORMAT statement");
        expect(T_RP, ")");
    } else {
        char m[160];
        sprintf(m, "%s is not a format item (G CH136)", n);
        p_error(m);
        return NULL;
    }
    return f;
}

/* a format specification (CH133-CH135): an item, or an iteration
 * factor -- an integer, or a parenthesized expression -- and an item or
 * a parenthesized list */
static Ast *p_fmt_spec(void) {
    Ast *it;
    Ast *factor;
    factor = NULL;
    if (tk() == T_NUM) {
        factor = new_ast(E_NUM, tline());
        factor->s = tk_s[tp];
        adv();
    } else if (tk() == T_LP) factor = p_fmt_paren_expr();
    if (!factor) return p_fmt_item();
    it = new_ast(E_FMT, tline());
    it->op = FK_ITER;
    it->rep = factor;
    if (tk() == T_LP) {
        adv();
        it->args = p_fmt_list();
        expect(T_RP, ")");
    } else it->args = p_fmt_item();
    return it;
}

/* a format specification list, to the ) after it (not taken) */
static Ast *p_fmt_list(void) {
    Ast *first;
    Ast *last;
    first = last = NULL;
    for (;;) {
        Ast *f;
        f = p_fmt_spec();
        if (f) { if (last) last->next = f; else first = f; last = f; }
        if (!accept(T_COMMA)) return first;
    }
}

/* EDIT (data list) (format list) ... (CH126-CH127, CH131-CH132) */
static Ast *p_edit_pairs(void) {
    Ast *first;
    Ast *last;
    first = last = NULL;
    while (tk() == T_LP) {
        Ast *pr;
        pr = new_ast(E_PAIR, tline());
        adv();
        pr->args = p_data_list();
        expect(T_LP, "( and the format list of an EDIT pair");
        pr->y = p_fmt_list();
        expect(T_RP, ")");
        if (last) last->next = pr; else first = pr;
        last = pr;
    }
    if (!first) p_error("EDIT needs (data list) (format list)");
    return first;
}

static Ast *p_put(int line) {
    Ast *s;
    s = new_ast(S_PUT, line);
    for (;;) {
        if (accept(T_SEMI)) return s;
        if (is_kw("FILE") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            if (tk() == T_ID) s->x = p_ref(); else p_error("expected a file name");
            expect(T_RP, ")");
        } else if (is_kw("PAGE")) {
            adv();
            s->flags |= 1;
        } else if (is_kw("SKIP")) {
            adv();
            s->flags |= 2;
            if (accept(T_LP)) { s->y = p_expr(); expect(T_RP, ")"); }
        } else if (is_kw("LINE") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            s->z = p_expr();
            expect(T_RP, ")");
        } else if (is_kw("LIST") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            s->args = p_data_list();
            s->hasargs = 1;
        } else if (is_kw("EDIT")) {
            adv();
            s->args = p_edit_pairs();
            s->hasargs = 2;
        } else if (is_kw("DATA")) {
            /* data-directed output (beyond G, G App. D.4.3) */
            p_beyond("PUT DATA is not Subset G (G App. D.4.3)");
            adv();
            s->hasargs = 3;
            if (accept(T_LP)) s->args = p_data_list();
        } else if (is_kw("STRING") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            s->cv = p_ref();
            expect(T_RP, ")");
        } else if (tk() == T_LP) {
            /* PUT (list): LIST understood (beyond G) */
            p_beyond("PUT (list) is not Subset G: G spells it PUT LIST (list)");
            adv();
            s->args = p_data_list();
            s->hasargs = 1;
        } else {
            p_error("expected FILE, PAGE, SKIP, LINE or LIST in PUT");
            skip_stmt();
            return s;
        }
    }
}

/* PROCEDURE [(params)] [OPTIONS(...)] [RECURSIVE] [RETURNS(...)]; */
/* PROCEDURE's and ENTRY's: the parameters, then OPTIONS, RECURSIVE,
 * RETURNS ... to the semicolon */
static void p_proc_head(Ast *s, char *what) {
    Ast *last;
    last = NULL;
    if (accept(T_LP)) {
        for (;;) {
            Ast *pa;
            if (tk() != T_ID) { p_error("expected a parameter name"); break; }
            pa = new_ast(E_REF, tline());
            pa->s = tk_s[tp];
            adv();
            if (last) last->next = pa; else s->args = pa;
            last = pa;
            if (accept(T_COMMA)) continue;
            break;
        }
        expect(T_RP, ")");
    }
    for (;;) {
        if (is_kw("OPTIONS") && tk_at(tp + 1) == T_LP) {
            adv(); adv();
            while (tk() != T_RP && tk() != T_EOF && tk() != T_SEMI) {
                if (is_kw("MAIN")) s->flags |= F_MAIN;
                else if (tk() == T_ID) {
                    char m[160];
                    sprintf(m, "OPTIONS(%s) is not known; ignored", tk_s[tp]);
                    pl_msg_at(tline(), "warning: ", m);
                }
                adv();
                accept(T_COMMA);
            }
            expect(T_RP, ")");
        } else if (is_kw("RECURSIVE")) {
            adv(); s->flags |= F_RECURSIVE;
        } else if (is_kw("NONRECURSIVE")) {
            adv();
        } else if (is_kw("REORDER") || is_kw("ORDER")) {
            /* the Optimizer's: may it move code across statements --
             * a hint, a G program's meaning the same either way */
            p_beyond("REORDER and ORDER are IBM's, not Subset G");
            adv();
        } else if (is_kw("RETURNS")) {
            adv();
            s->ret = p_returns();
        } else if (is_kw2("EXTERNAL", "EXT")) {
            char m[80];
            sprintf(m, "EXTERNAL on %s is not yet taken (P3)", what);
            p_error(m);
            adv();
            if (tk() == T_LP) tp = match_paren(tp);
        } else break;
    }
}

static Ast *p_proc(int line, char **lbl, int nlbl) {
    Ast *s;
    s = new_ast(S_PROC, line);
    s->lbl = lbl;
    s->nlbl = nlbl;
    p_proc_head(s, "PROCEDURE");
    if (!expect(T_SEMI, "; after PROCEDURE")) skip_stmt();
    s->body = p_body(s);
    return s;
}

/* An IF's THEN or ELSE unit: one statement, compound ones whole. */
static Ast *p_unit(void) {
    Ast *s;
    s = p_stmt();
    if (!s) s = new_ast(S_NULL, tline());
    return s;
}

static Ast *p_if(int line) {
    Ast *s;
    s = new_ast(S_IF, line);
    s->x = p_expr();
    if (!is_kw("THEN")) { p_error("expected THEN"); skip_stmt(); return s; }
    adv();
    s->y = p_unit();
    if (is_kw("ELSE")) {
        /* F's listing gives an ELSE the number of the unit after it,
         * on the ELSE's line as on the unit's (a THEN has none) */
        pl_stmt_mark(tline(), pl_nstmt + 1);
        adv();
        s->els = p_unit();
    }
    return s;
}

/* SELECT's END [label]; */
static void p_select_end(Ast *s) {
    if (is_kw("END")) {
        pl_stmt_begin(tline());
        adv();
        if (tk() == T_ID) {
            if (!has_label(s, tk_s[tp])) p_error("END's label does not name this SELECT");
            adv();
        }
        expect(T_SEMI, ";");
    } else {
        p_error("expected WHEN, OTHERWISE or END in SELECT");
        skip_stmt();
    }
}

static Ast *p_select(Ast *s) {
    /* SELECT [(e)]; WHEN(...) unit ... [OTHERWISE unit] END; */
    Ast *last;
    if (accept(T_LP)) { s->x = p_expr(); expect(T_RP, ")"); }
    if (!expect(T_SEMI, "; after SELECT")) skip_stmt();
    last = NULL;
    for (;;) {
        if (is_kw("WHEN")) {
            Ast *w;
            w = new_ast(S_WHEN, tline());
            pl_stmt_begin(tline());
            w->stno = pl_nstmt;
            adv();
            if (is_kw("ANY")) { w->op = 1; adv(); }
            else if (is_kw("ALL")) { w->op = 2; adv(); }
            if (expect(T_LP, "( after WHEN")) w->args = p_list_after_lp();
            w->y = p_unit();
            if (last) last->next = w; else s->body = w;
            last = w;
        } else if (is_kw("OTHERWISE") || is_kw("OTHER")) {
            if (is_kw("OTHER")) p_error("OTHER is not Subset G's spelling: OTHERWISE");
            pl_stmt_begin(tline());
            adv();
            s->els = p_unit();
            s->hasargs = 1;
        } else break;
    }
    if (tk() == T_ID && tk_at(tp + 1) == T_COLON && kw_at(tp + 2, "END")) {
        /* G CH11, CH75: a label on the END.  It names a null statement
         * after the SELECT, the two in a simple DO of their own: a GO TO
         * to it leaves the SELECT, as one to its END does */
        Ast *d;
        Ast *n;
        n = new_ast(S_NULL, tline());
        n->lbl = malloc(sizeof(char *));
        n->lbl[0] = tk_s[tp];
        n->nlbl = 1;
        adv(); adv();
        d = new_ast(S_DO, s->line);
        d->op = DO_SIMPLE;
        d->body = s;
        s->next = n;
        p_select_end(s);
        return d;
    }
    p_select_end(s);
    return s;
}

/* Is the statement at the cursor an assignment?  Its first token is an
 * identifier; skip a parenthesized list and qualifiers and look for `=`. */
static int is_assignment(void) {
    int i;
    i = tp + 1;
    if (tk_at(i) == T_LP) i = match_paren(i);
    while (tk_at(i) == T_DOT || tk_at(i) == T_ARROW) {
        i = i + 1;
        if (tk_at(i) == T_ID) i = i + 1;
        if (tk_at(i) == T_LP) i = match_paren(i);
    }
    if (tk_at(i) == T_COMMA) return 1;   /* A, B = ...: refused as an assignment */
    if (tk_at(i) != T_EQ) return 0;
    /* IF (A) = B THEN ...: an IF all the same */
    if (is_kw("IF")) {
        int j;
        int depth;
        depth = 0;
        for (j = tp + 1; tk_at(j) != T_SEMI && tk_at(j) != T_EOF; j++) {
            if (tk_at(j) == T_LP) depth = depth + 1;
            else if (tk_at(j) == T_RP) depth = depth - 1;
            else if (depth == 0 && kw_at(j, "THEN")) return 0;
        }
    }
    return 1;
}

/* a computational condition's name, full or abbreviated (G 2.7);
 * its code, or 0 */
static int comp_cond(char *n) {
    if (!strcmp(n, "CONVERSION") || !strcmp(n, "CONV")) return C_CONVERSION;
    if (!strcmp(n, "FIXEDOVERFLOW") || !strcmp(n, "FOFL")) return C_FIXEDOVERFLOW;
    if (!strcmp(n, "OVERFLOW") || !strcmp(n, "OFL")) return C_OVERFLOW;
    if (!strcmp(n, "SIZE")) return C_SIZE;
    if (!strcmp(n, "UNDERFLOW") || !strcmp(n, "UFL")) return C_UNDERFLOW;
    if (!strcmp(n, "ZERODIVIDE") || !strcmp(n, "ZDIV")) return C_ZERODIVIDE;
    return 0;
}

/* IBM's checkout conditions (beyond G, App. D.2.3): SUBSCRIPTRANGE,
 * STRINGRANGE, STRINGSIZE; prefixes take them as G's own */
static int check_cond(char *n) {
    int k;
    k = 0;
    if (!strcmp(n, "SUBSCRIPTRANGE") || !strcmp(n, "SUBRG")) k = C_SUBSCRIPTRANGE;
    else if (!strcmp(n, "STRINGRANGE") || !strcmp(n, "STRG")) k = C_STRINGRANGE;
    else if (!strcmp(n, "STRINGSIZE") || !strcmp(n, "STRZ")) k = C_STRINGSIZE;
    if (k) {
        char m[160];
        sprintf(m, "%s is not Subset G (G App. D.2.3)", n);
        p_beyond(m);
    }
    return k;
}

static int prefix_cond(char *n) {
    int k;
    k = comp_cond(n);
    return k ? k : check_cond(n);
}

static char *cond_full[] = { "", "CONVERSION", "FIXEDOVERFLOW", "OVERFLOW", "SIZE", "UNDERFLOW",
                             "ZERODIVIDE", "AREA", "ERROR", "FINISH", "STORAGE", "CONDITION",
                             "SUBSCRIPTRANGE", "STRINGRANGE", "STRINGSIZE" };

static Ast *p_checknames(Ast *list);

/* a condition name (G CH84): its E_REF, op its code */
static Ast *p_condname(void) {
    Ast *c;
    int k;
    if (tk() != T_ID) { p_error("expected a condition name"); return NULL; }
    c = new_ast(E_REF, tline());
    if (is_kw("CHECK")) {
        /* CHECK(name, ...) (PL/I (F)'s): one condition node a name */
        Ast *names;
        Ast *n;
        Ast *first;
        Ast *last;
        p_beyond("CHECK is not Subset G (G App. D.2.3)");
        adv();
        names = p_checknames(NULL);
        first = last = NULL;
        for (n = names; n; ) {
            Ast *nx;
            Ast *cn;
            nx = n->next;
            n->next = NULL;
            cn = new_ast(E_REF, n->line);
            cn->op = C_CHECK;
            cn->s = "CHECK";
            cn->x = n;
            if (last) last->next = cn; else first = cn;
            last = cn;
            n = nx;
        }
        return first;
    }
    k = prefix_cond(tk_s[tp]);
    if (!k) {
        if (is_kw("AREA")) k = C_AREA;
        else if (is_kw("ERROR")) k = C_ERROR;
        else if (is_kw("FINISH")) k = C_FINISH;
        else if (is_kw("STORAGE")) k = C_STORAGE;
        else if (is_kw("CONDITION") || is_kw("COND")) k = C_NAMED;
        else if (is_kw("ENDFILE") || is_kw("ENDPAGE") || is_kw("KEY") || is_kw("RECORD") ||
                 is_kw("TRANSMIT") || is_kw("UNDEFINEDFILE") || is_kw("UNDF") || is_kw("BEGINPAGE") ||
                 (is_kw("NAME") && tk_at(tp + 1) == T_LP)) {
            /* io-condition(file) (G CH85-CH86); NAME(file) IBM's, for
             * GET DATA */
            int io;
            io = is_kw("ENDFILE") ? IO_ENDFILE : is_kw("ENDPAGE") ? IO_ENDPAGE : is_kw("KEY") ? IO_KEY :
                 is_kw("RECORD") ? IO_RECORD : is_kw("TRANSMIT") ? IO_TRANSMIT : is_kw("BEGINPAGE") ? IO_BEGINPAGE :
                 is_kw("NAME") ? IO_NAME : IO_UNDEFINEDFILE;
            if (io == IO_NAME) p_beyond("NAME is not Subset G (G App. D.4.3: no GET DATA)");
            adv();
            c->op = C_IO + io;
            c->s = "IO";
            expect(T_LP, "( and the file of an I/O condition");
            c->x = p_ref();
            expect(T_RP, ")");
            return c;
        } else {
            char m[160];
            sprintf(m, "%s is not a condition name (G CH84)", tk_s[tp]);
            p_error(m);
            adv();
            return NULL;
        }
    }
    adv();
    c->op = k;
    c->s = cond_full[k];
    if (k == C_NAMED) {
        expect(T_LP, "( after CONDITION");
        if (tk() == T_ID) { c->x = new_ast(E_REF, tline()); c->x->s = tk_s[tp]; adv(); }
        else p_error("CONDITION names an identifier");
        expect(T_RP, ")");
    }
    return c;
}

static Ast *p_condlist(void) {
    Ast *first;
    Ast *last;
    first = last = NULL;
    for (;;) {
        Ast *c;
        c = p_condname();
        if (c) { if (last) last->next = c; else first = c; last = c; }
        while (last && last->next) last = last->next;     /* CHECK(A, B): a node each */
        if (!accept(T_COMMA)) return first;
    }
}

/* a condition prefix list, (c, NOc, ...): (G CH19-CH22) */
/* a CHECK or NOCHECK prefix's names (GC28-8201-4 Section H): element,
 * array, structure, label and entry names, qualified as may be */
static int pl_has_check;    /* the program names CHECK somewhere */

static Ast *p_checknames(Ast *list) {
    Ast *last;
    pl_has_check = 1;
    for (last = list; last && last->next; last = last->next) ;
    expect(T_LP, "( and CHECK's names");
    for (;;) {
        Ast *r;
        if (tk() != T_ID) { p_error("CHECK names a variable, a label or an entry"); break; }
        r = p_ref();
        if (r->hasargs) p_error("a CHECK name is not subscripted");
        if (last) last->next = r; else list = r;
        last = r;
        if (!accept(T_COMMA)) break;
    }
    expect(T_RP, ")");
    return list;
}

static void p_prefix(int *on, int *off, Ast **chk, Ast **nochk) {
    adv();
    for (;;) {
        int k;
        int no;
        if (tk() != T_ID) { p_error("expected a condition in the prefix"); break; }
        if (!strcmp(tk_s[tp], "CHECK") || !strcmp(tk_s[tp], "NOCHECK")) {
            no = tk_s[tp][0] == 'N';
            p_beyond("CHECK is not Subset G (G App. D.2.3)");
            adv();
            if (tk() == T_LP) {
                if (no) *nochk = p_checknames(*nochk);
                else *chk = p_checknames(*chk);
            } else p_error(no ? "NOCHECK takes the names it disables, NOCHECK(A, B) (GC28-8201-4: IEM0244I)"
                              : "CHECK takes the names it checks, CHECK(A, B)");
            if (!accept(T_COMMA)) break;
            continue;
        }
        no = 0;
        k = prefix_cond(tk_s[tp]);
        if (!k && tk_s[tp][0] == 'N' && tk_s[tp][1] == 'O') { k = prefix_cond(tk_s[tp] + 2); no = 1; }
        if (!k) {
            char m[160];
            sprintf(m, "%s is not a computational condition (G CH21-CH22)", tk_s[tp]);
            p_error(m);
        } else if (no) { *off |= 1 << k; *on &= ~(1 << k); }
        else { *on |= 1 << k; *off &= ~(1 << k); }
        adv();
        if (!accept(T_COMMA)) break;
    }
    expect(T_RP, ")");
    expect(T_COLON, ":");
}

static int on_count;
static Ast *p_stmt(void);

/* ON conditions [SNAP] (unit | SYSTEM;) (G CH17-CH18): the unit is an
 * executable single statement or a BEGIN block, made a procedure of
 * its own, on.N, RECURSIVE (an ON-unit may be entered again) */
static Ast *p_on(int line) {
    Ast *s;
    Ast *u;
    Ast *p;
    char nb[32];
    s = new_ast(S_ON, line);
    s->args = p_condlist();
    if (is_kw("SNAP")) { adv(); s->flags |= ON_SNAP; }
    if (is_kw("SYSTEM") && tk_at(tp + 1) == T_SEMI) {
        adv(); adv();
        s->flags |= ON_SYSTEM;
        return s;
    }
    u = p_stmt();
    if (!u) return s;
    switch (u->k) {
    case S_BEGIN: case S_ASSIGN: case S_CALL: case S_FREE: case S_ALLOC: case S_GOTO: case S_NULL:
    case S_PUT: case S_RETURN: case S_REVERT: case S_SIGNAL: case S_STOP: case S_DISPLAY:
        break;
    default:
        pl_error_at(u->line, "an ON-unit is a single statement (not a DO, IF, SELECT, LEAVE or declaration) or a BEGIN block (G CH18)");
        return s;
    }
    if (u->k == S_RETURN && u->x) pl_error_at(u->line, "an ON-unit returns no value");
    on_count = on_count + 1;
    sprintf(nb, "on.%d", on_count);
    p = new_ast(S_PROC, line);
    p->lbl = malloc(sizeof(char *));
    if (!p->lbl) { fdputs("pli: out of memory\n", 2); exit(1); }
    p->lbl[0] = strdup(nb);
    p->nlbl = 1;
    p->flags = F_RECURSIVE;
    p->body = u;
    s->y = p;
    return s;
}

static Ast *p_stmt1(void);

/* a statement, with its number: the first p_stmt1 counts is its own,
 * those of the statements in it come after */
static Ast *p_stmt(void) {
    Ast *s;
    int n0;
    n0 = pl_nstmt;
    s = p_stmt1();
    if (s) s->stno = n0 + 1;
    return s;
}

static Ast *p_stmt1(void) {
    Ast *s;
    char **lbl;
    int nlbl;
    int line;
    int cpon;
    Ast *cpchk;
    Ast *cpnochk;
    int cpoff;
    int endok;

    endok = p_end_label;
    p_end_label = 0;
    /* labels (G CH23): one per statement in G, App. D.1.1 */
    lbl = NULL;
    nlbl = 0;
    cpon = cpoff = 0;
    cpchk = cpnochk = NULL;
    line = tline();
    /* labels and condition prefixes, in any order (G CH3, CH16) */
    for (;;) {
        if (tk() == T_ID && tk_at(tp + 1) == T_COLON) {
            lbl = realloc(lbl, (size_t)(nlbl + 1) * sizeof(char *));
            lbl[nlbl] = tk_s[tp];
            nlbl = nlbl + 1;
            adv(); adv();
            continue;
        }
        if (tk() == T_ID && tk_at(tp + 1) == T_LP && tk_at(match_paren(tp + 1)) == T_COLON) {
            /* IBM's subscripted label prefix, beyond G: L(3): sets
             * element 3 of the LABEL array L as its block is entered
             * (GC33-0009 "LABEL attribute").  Its name is "L(3)",
             * which no identifier can be; the block makes it L's
             * INITIAL (lbl_arrays) */
            char nm[256];
            int n;
            int end;
            end = match_paren(tp + 1) - 1;      /* the ) */
            p_beyond("a subscripted label prefix, L(n):, is IBM's, not Subset G (G App. D.1.1)");
            n = snprintf(nm, sizeof(nm), "%s(", tk_s[tp]);
            adv(); adv();
            while (tp < end) {
                int neg;
                neg = accept(T_MINUS);
                if (tk() != T_NUM || strspn(tk_s[tp], "0123456789") != strlen(tk_s[tp])) {
                    p_error("a label prefix's subscripts are integer constants");
                    tp = end;
                    break;
                }
                n += snprintf(nm + n, sizeof(nm) - (size_t)n, "%s%s", neg ? "-" : "", tk_s[tp]);
                adv();
                if (tk() == T_COMMA) { adv(); n += snprintf(nm + n, sizeof(nm) - (size_t)n, ","); }
                else if (tp != end) { p_error("a label prefix's subscripts are integer constants"); tp = end; }
                if (n >= (int)sizeof(nm) - 16) { p_error("a label prefix's subscripts are too long"); tp = end; }
            }
            adv(); adv();          /* ) : */
            snprintf(nm + n, sizeof(nm) - (size_t)n, ")");
            lbl = realloc(lbl, (size_t)(nlbl + 1) * sizeof(char *));
            lbl[nlbl] = pl_save(nm, (int)strlen(nm));
            nlbl = nlbl + 1;
            continue;
        }
        if (tk() == T_LP && tk_at(match_paren(tp)) == T_COLON) {
            p_prefix(&cpon, &cpoff, &cpchk, &cpnochk);
            continue;
        }
        break;
    }
    if (nlbl > 1 && pl_strict) pl_error_at(line, "a statement has one label in Subset G (G App. D.1.1)");
    else if (nlbl > 1 && (is_kw2("PROCEDURE", "PROC") || is_kw("PACKAGE") || (is_kw("ENTRY") && tk_at(tp + 1) != T_EQ)))
        pl_error_at(line, "several names of one PROCEDURE, ENTRY or PACKAGE are not yet taken");
    if ((cpchk || cpnochk || (cpoff & (1 << CHK_ALL))) && !is_kw2("PROCEDURE", "PROC") && !is_kw("BEGIN")) {
        pl_error_at(line, "a CHECK or NOCHECK prefix is on a PROCEDURE or BEGIN statement (GC28-8201-4 Section H)");
        cpchk = cpnochk = NULL;
        cpoff &= ~(1 << CHK_ALL);
    }
    if ((cpon | cpoff) && !is_kw2("PROCEDURE", "PROC") && !is_kw("BEGIN") && !is_kw("PACKAGE")) {
        /* IBM's prefix on any statement, beyond G: it holds for that
         * statement alone (w_stmt) */
        if (pl_strict) pl_error_at(line, "a condition prefix is on a PROCEDURE, BEGIN or PACKAGE statement in Subset G (G CH2, CH3, CH16)");
        if (is_kw2("DECLARE", "DCL") || is_kw("DEFAULT") || is_kw("DFT") || is_kw("ENTRY") || is_kw("END") || is_kw("FORMAT")) {
            pl_error_at(line, "a condition prefix is not on a DECLARE, DEFAULT, ENTRY, FORMAT or END statement");
            cpon = cpoff = 0;
        }
    }
    /* the statement's number, at its first label's line */
    pl_stmt_begin(line);
    if (nlbl && endok && is_kw("END")) p_end_counted = 1;
    line = tline();
    if (nlbl && endok && is_kw("END")) {
        /* G CH75: <ending> ::= [<statement-name>] <end-statement>.  The
         * label names a null statement just before the END, which p_body
         * reads next: a GO TO to it ends the group, or goes on to a DO's
         * next iteration, as a GO TO to the END does */
        s = new_ast(S_NULL, line);
    } else if (tk() == T_SEMI) {
        adv();
        s = new_ast(S_NULL, line);
    } else if (tk() == T_PCT) {
        p_error("a % statement other than %INCLUDE and %REPLACE");
        skip_stmt();
        return NULL;
    } else if (tk() != T_ID) {
        p_error("expected a statement");
        skip_stmt();
        return NULL;
    } else if (is_assignment()) {
        s = new_ast(S_ASSIGN, line);
        s->x = p_ref();
        if (tk() == T_COMMA) {
            /* A, B = e: full PL/I's (beyond G); the targets in args */
            Ast *last;
            p_beyond("an assignment has one target in Subset G (G App. D.3.1)");
            last = NULL;
            while (accept(T_COMMA)) {
                Ast *t;
                t = p_ref();
                if (last) last->next = t; else s->args = t;
                last = t;
            }
        }
        expect(T_EQ, "=");
        s->y = p_expr();
        if (accept(T_COMMA) && is_kw("BY")) {
            /* , BY NAME: IBM's (beyond G) -- the members of like names */
            p_beyond("BY NAME is not Subset G (G App. D.3.3)");
            adv();
            if (!is_kw("NAME")) { p_error("expected NAME after BY"); skip_stmt(); return s; }
            adv();
            s->op = 1;
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("ENTRY") && tk_at(tp + 1) != T_EQ) {
        /* NAME: ENTRY [(parameters)] [RETURNS(...)] [OPTIONS(...)];
         * a second way into the procedure (IBM's; G App. D leaves it out) */
        p_beyond("the ENTRY statement is not Subset G (G App. D)");
        adv();
        s = new_ast(S_ENTRY, line);
        p_proc_head(s, "ENTRY");
        if (!expect(T_SEMI, "; after ENTRY")) skip_stmt();
        if (nlbl != 1) p_error("an ENTRY statement has one label, its name");
    } else if (is_kw2("PROCEDURE", "PROC")) {
        adv();
        s = p_proc(line, lbl, nlbl);
        s->cpon = cpon; s->cpoff = cpoff;
        s->chk = cpchk; s->nochk = cpnochk;
    } else if (is_kw("PACKAGE")) {
        /* PACKAGE EXPORTS(names | *) [OPTIONS(...)]; (G CH56-CH58) */
        adv();
        s = new_ast(S_PACKAGE, line);
        s->cpon = cpon; s->cpoff = cpoff;
        s->lbl = lbl;
        s->nlbl = nlbl;
        if (is_kw("EXPORTS") && tk_at(tp + 1) == T_LP) {
            Ast *last;
            adv(); adv();
            last = NULL;
            if (tk() == T_STAR) { adv(); s->hasargs = 2; }
            else for (;;) {
                Ast *n;
                if (tk() != T_ID) { p_error("expected a procedure name in EXPORTS"); break; }
                n = new_ast(E_REF, tline());
                n->s = tk_s[tp];
                adv();
                if (is_kw2("EXTERNAL", "EXT")) { adv(); if (tk() == T_LP) tp = match_paren(tp); p_error("EXTERNAL('name') in EXPORTS is not yet taken"); }
                if (last) last->next = n; else s->args = n;
                last = n;
                if (accept(T_COMMA)) continue;
                break;
            }
            expect(T_RP, ")");
        } else p_error("a PACKAGE has EXPORTS (G CH56)");
        if (is_kw("OPTIONS")) { adv(); if (tk() == T_LP) tp = match_paren(tp); }
        if (!expect(T_SEMI, "; after PACKAGE")) skip_stmt();
        s->body = p_body(s);
        return s;
    } else if (is_kw("BEGIN")) {
        adv();
        if (is_kw("OPTIONS")) { adv(); if (tk() == T_LP) tp = match_paren(tp); }
        if (!expect(T_SEMI, "; after BEGIN")) skip_stmt();
        s = new_ast(S_BEGIN, line);
        s->lbl = lbl; s->nlbl = nlbl;
        s->cpon = cpon; s->cpoff = cpoff;
        s->chk = cpchk; s->nochk = cpnochk;
        s->body = p_body(s);
        return s;
    } else if (is_kw("DO")) {
        adv();
        s = p_do(line);
        s->lbl = lbl; s->nlbl = nlbl;
        s->cpon = cpon; s->cpoff = cpoff;
        s->body = p_body(s);
        return s;
    } else if (is_kw("SELECT")) {
        adv();
        s = new_ast(S_SELECT, line);
        s->lbl = lbl; s->nlbl = nlbl;
        s->cpon = cpon; s->cpoff = cpoff;
        return p_select(s);
    } else if (is_kw("IF")) {
        adv();
        s = p_if(line);
    } else if (is_kw2("DECLARE", "DCL")) {
        adv();
        if (nlbl) pl_error_at(line, "a DECLARE has no label (G App. D.1.1)");
        s = p_declare(line);
    } else if (is_kw("CALL")) {
        adv();
        s = new_ast(S_CALL, line);
        if (tk() == T_ID) s->x = p_ref(); else p_error("expected a procedure name");
        /* IBM's multitasking (GC28-8201-4 Chapter 15): a CALL that
           attaches a task.  Not done, by ruling: one program in the
           CBT tape's 908 attaches one, none of Rosetta's 508. */
        if (tk() != T_SEMI && (is_kw("TASK") || is_kw("EVENT") || is_kw("PRIORITY"))) {
            p_error("CALL with TASK, EVENT or PRIORITY attaches a task -- IBM's multitasking, not supported");
            skip_stmt();
        } else if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("RETURN")) {
        adv();
        s = new_ast(S_RETURN, line);
        if (accept(T_LP)) { s->x = p_expr(); expect(T_RP, ")"); }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("GOTO") || (is_kw("GO") && kw_at(tp + 1, "TO"))) {
        if (is_kw("GO")) adv();
        adv();
        s = new_ast(S_GOTO, line);
        if (tk() == T_ID) s->x = p_ref(); else p_error("expected a label");
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("PUT")) {
        adv();
        s = p_put(line);
    } else if (is_kw("ON")) {
        adv();
        s = p_on(line);
    } else if (is_kw("SIGNAL")) {
        adv();
        s = new_ast(S_SIGNAL, line);
        s->args = p_condname();
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("REVERT")) {
        adv();
        s = new_ast(S_REVERT, line);
        s->args = p_condlist();
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("OPEN") || is_kw("CLOSE")) {
        int isopen;
        Ast *last;
        isopen = is_kw("OPEN");
        adv();
        s = new_ast(isopen ? S_OPEN : S_CLOSE, line);
        last = NULL;
        for (;;) {
            /* a single opening (G CH97) or closing (CH103), its options in any order */
            Ast *o;
            o = new_ast(isopen ? S_OPEN : S_CLOSE, tline());
            while (tk() == T_ID) {
                if (is_kw("FILE") && tk_at(tp + 1) == T_LP) { adv(); adv(); o->x = p_ref(); expect(T_RP, ")"); }
                else if (isopen && is_kw("TITLE") && tk_at(tp + 1) == T_LP) { adv(); adv(); o->y = p_expr(); expect(T_RP, ")"); }
                else if (isopen && is_kw("LINESIZE") && tk_at(tp + 1) == T_LP) { adv(); adv(); o->z = p_expr(); expect(T_RP, ")"); }
                else if (isopen && is_kw("PAGESIZE") && tk_at(tp + 1) == T_LP) { adv(); adv(); o->rep = p_expr(); expect(T_RP, ")"); }
                else if (is_kw2("ENVIRONMENT", "ENV")) {
                    int fa;
                    adv();
                    fa = p_environment();
                    if (isopen) o->flags |= fa;
                }
                else if (isopen && is_kw("STREAM")) { adv(); o->flags |= FA_STREAM; }
                else if (isopen && is_kw("RECORD")) { adv(); o->flags |= FA_RECORD; }
                else if (isopen && is_kw("INPUT")) { adv(); o->flags |= FA_INPUT; }
                else if (isopen && is_kw("OUTPUT")) { adv(); o->flags |= FA_OUTPUT; }
                else if (isopen && is_kw("UPDATE")) { adv(); o->flags |= FA_UPDATE; }
                else if (isopen && is_kw2("SEQUENTIAL", "SEQL")) { adv(); o->flags |= FA_SEQUENTIAL; }
                else if (isopen && is_kw("DIRECT")) { adv(); o->flags |= FA_DIRECT; }
                else if (isopen && is_kw2("BUFFERED", "BUF")) { p_beyond("BUFFERED is IBM's, not Subset G"); adv(); o->flags |= FA_BUFFERED; }
                else if (isopen && is_kw2("UNBUFFERED", "UNBUF")) { p_beyond("UNBUFFERED is IBM's, not Subset G"); adv(); o->flags |= FA_UNBUFFERED; }
                else if (isopen && is_kw2("EXCLUSIVE", "EXCL")) { p_beyond("EXCLUSIVE is IBM's, not Subset G"); adv(); o->flags |= FA_EXCLUSIVE; }
                else if (isopen && is_kw("PRINT")) { adv(); o->flags |= FA_PRINT; }
                else if (isopen && is_kw("NONPRINT")) { adv(); o->flags |= FA_NONPRINT; }
                else if (isopen && is_kw("KEYED")) { adv(); o->flags |= FA_KEYED; }
                else { p_error(isopen ? "expected an option of OPEN" : "expected FILE in CLOSE"); break; }
            }
            if (!o->x) p_error(isopen ? "OPEN needs FILE(f) (G CH97)" : "CLOSE needs FILE(f) (G CH103)");
            if (last) last->next = o; else s->args = o;
            last = o;
            if (!accept(T_COMMA)) break;
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("UNLOCK") && (tk_at(tp + 1) == T_ID)) {
        /* UNLOCK FILE(f) KEY(k): IBM's, an EXCLUSIVE file's record let go */
        p_beyond("UNLOCK is IBM's, not Subset G");
        adv();
        s = new_ast(S_UNLOCK, line);
        while (tk() == T_ID) {
            if (is_kw("FILE") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->x = p_ref(); expect(T_RP, ")"); }
            else if (is_kw("KEY") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->rep = p_expr(); expect(T_RP, ")"); }
            else { p_error("UNLOCK takes FILE and KEY"); skip_stmt(); return s; }
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
        if (!s->x || !s->rep) pl_error_at(line, "UNLOCK needs FILE(f) and KEY(k) (GC28-8201-4 Section J)");
    } else if (is_kw("READ") || is_kw("WRITE") || is_kw("REWRITE") || is_kw("DELETE")) {
        /* the record statements, their options in any order */
        char *w;
        w = tk_s[tp];
        adv();
        s = new_ast(w[0] == 'R' ? (w[2] == 'A' ? S_READ : S_REWRITE) : w[0] == 'W' ? S_WRITE : S_DELETE, line);
        while (tk() == T_ID) {
            int isread;
            isread = s->k == S_READ;
            if (is_kw("FILE") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->x = p_ref(); expect(T_RP, ")"); }
            else if (isread && is_kw("INTO") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->y = p_ref(); expect(T_RP, ")"); }
            else if ((s->k == S_WRITE || s->k == S_REWRITE) && is_kw("FROM") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->y = p_ref(); expect(T_RP, ")"); }
            else if (isread && is_kw("SET") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->z = p_ref(); expect(T_RP, ")"); }
            else if (isread && is_kw("SIZETO") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->wh = p_ref(); expect(T_RP, ")"); }
            else if (isread && is_kw("KEYTO") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->cv = p_ref(); expect(T_RP, ")"); }
            else if (isread && is_kw("IGNORE") && tk_at(tp + 1) == T_LP) {
                p_beyond("READ IGNORE is IBM's, not Subset G (G CH106)");
                adv(); adv(); s->un = p_expr(); expect(T_RP, ")");
            }
            else if (s->k != S_WRITE && is_kw("KEY") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->rep = p_expr(); expect(T_RP, ")"); }
            else if (s->k == S_WRITE && is_kw("KEYFROM") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->rep = p_expr(); expect(T_RP, ")"); }
            else if (is_kw2("ENVIRONMENT", "ENV")) { adv(); if (tk() == T_LP) tp = match_paren(tp); }
            else if (isread && is_kw("NOLOCK")) {
                /* IBM's: an EXCLUSIVE file's record read, not locked */
                p_beyond("NOLOCK is IBM's, not Subset G");
                adv();
                s->flags |= 1;
            }
            else if (is_kw("EVENT") && tk_at(tp + 1) == T_LP) {
                /* IBM's (GC28-8201-4 Chapter 10): its conditions at the WAIT */
                p_beyond("EVENT is IBM's, not Subset G (G App. D.5.3)");
                if (s->evt) p_error("a record statement has one EVENT");
                adv(); adv(); s->evt = p_ref(); expect(T_RP, ")");
            }
            else { p_error("an option this record statement does not take"); skip_stmt(); return s; }
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
        if (!s->x) pl_error_at(line, "a record statement needs FILE(f) (G CH104-CH111)");
        if (s->k == S_READ && !s->y && !s->z && !s->un && !pl_strict) {
            /* none of INTO, SET and IGNORE: IGNORE(1) (GC28-8201-4) */
            s->un = new_ast(E_NUM, line);
            s->un->s = "1";
        }
        if (s->k == S_READ && (!!s->y + !!s->z + !!s->un) != 1)
            pl_error_at(line, s->un ? "READ has INTO, SET or IGNORE, one of them (GC28-8201-4)"
                                    : "READ has INTO or SET, one of them (G CH106)");
        if (s->k == S_READ && s->un && (s->rep || s->cv || s->wh))
            pl_error_at(line, "READ IGNORE has no KEY, KEYTO or SIZETO (GC28-8201-4)");
        if (s->k == S_READ && s->rep && s->cv) pl_error_at(line, "READ has KEY or KEYTO, not both (G CH106)");
        if (s->k == S_READ && s->wh && !s->z) pl_error_at(line, "SIZETO goes with SET (G CH106)");
        if (s->k == S_WRITE && !s->y) pl_error_at(line, "WRITE needs FROM (G CH111)");
    } else if (is_kw("GET")) {
        adv();
        s = new_ast(S_GET, line);
        for (;;) {
            if (accept(T_SEMI)) break;
            if (is_kw("FILE") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->x = p_ref(); expect(T_RP, ")"); }
            else if (is_kw("STRING") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->cv = p_expr(); expect(T_RP, ")"); }
            else if (is_kw("SKIP")) {
                adv();
                s->flags |= 2;
                if (accept(T_LP)) { s->y = p_expr(); expect(T_RP, ")"); }
            } else if (is_kw("LIST") && tk_at(tp + 1) == T_LP) {
                adv(); adv();
                s->args = p_data_list();
                s->hasargs = 1;
            } else if (is_kw("EDIT")) {
                adv();
                s->args = p_edit_pairs();
                s->hasargs = 2;
            } else if (is_kw("DATA")) {
                /* data-directed input (beyond G, G App. D.4.3) */
                p_beyond("GET DATA is not Subset G (G App. D.4.3)");
                adv();
                s->hasargs = 3;
                if (accept(T_LP)) s->args = p_data_list();
            } else if (tk() == T_LP) {
                p_beyond("GET (list) is not Subset G: G spells it GET LIST (list)");
                adv();
                s->args = p_data_list();
                s->hasargs = 1;
            } else {
                p_error("expected FILE, STRING, SKIP or LIST in GET");
                skip_stmt();
                break;
            }
        }
        if (s->cv && (s->x || (s->flags & 2))) pl_error_at(line, "GET STRING has no FILE or SKIP (G CH115-CH118)");
    } else if (is_kw("FORMAT") && tk_at(tp + 1) == T_LP) {
        /* FORMAT (list); (CH153): the format constant its label names */
        adv(); adv();
        s = new_ast(S_FORMAT, line);
        s->args = p_fmt_list();
        expect(T_RP, ")");
        if (!expect(T_SEMI, ";")) skip_stmt();
        if (nlbl == 0) pl_error_at(line, "a FORMAT statement is named by its label");
    } else if (is_kw("STOP") || (is_kw("EXIT") && tk_at(tp + 1) == T_SEMI)) {
        /* EXIT (PL/I (F)'s): the task's end, its attached tasks'; in
         * the major task, the one pli has, STOP (GC28-8201-4) */
        if (is_kw("EXIT")) p_beyond("EXIT is PL/I (F)'s, not Subset G's (STOP is G's)");
        adv();
        s = new_ast(S_STOP, line);
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("LEAVE")) {
        adv();
        s = new_ast(S_LEAVE, line);
        if (tk() == T_ID) { s->s = tk_s[tp]; adv(); }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("LOCATE") && tk_at(tp + 1) == T_ID) {
        /* LOCATE v FILE(f) [SET(p)] [KEYFROM(e)] (IBM's): v allocated in
         * the file's next record, written at its next LOCATE, WRITE or
         * CLOSE (GC28-8201-4) */
        Ast *it;
        p_beyond("LOCATE is IBM's, not Subset G (G App. D)");
        adv();
        s = new_ast(S_LOCATE, line);
        it = new_ast(E_REF, tline());
        it->s = tk_s[tp];
        adv();
        s->args = it;
        if (tk() != T_ID) { p_error("LOCATE's variable is a name, unsubscripted (GC28-8201-4)"); skip_stmt(); return s; }
        while (tk() == T_ID) {
            if (is_kw("FILE") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->x = p_ref(); expect(T_RP, ")"); }
            else if (is_kw("SET") && tk_at(tp + 1) == T_LP) { adv(); adv(); it->y = p_ref(); expect(T_RP, ")"); }
            else if (is_kw("KEYFROM") && tk_at(tp + 1) == T_LP) { adv(); adv(); s->rep = p_expr(); expect(T_RP, ")"); }
            else { p_error("an option LOCATE does not take"); skip_stmt(); return s; }
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
        if (!s->x) pl_error_at(line, "LOCATE needs FILE(f) (GC28-8201-4)");
    } else if (is_kw2("ALLOCATE", "ALLOC") || is_kw("FREE")) {
        /* ALLOCATE X [SET(p)] [IN(a)], ...;  FREE [p ->] X [IN(a)], ...;
         * (G CH90-CH95) */
        int alloc;
        Ast *last;
        alloc = !is_kw("FREE");
        adv();
        s = new_ast(alloc ? S_ALLOC : S_FREE, line);
        last = NULL;
        for (;;) {
            Ast *it;
            if (alloc && tk() == T_NUM) { p_error("ALLOCATE of a structure described by level numbers is not yet taken"); skip_stmt(); break; }
            if (tk() != T_ID) { p_error("expected a name"); skip_stmt(); break; }
            if (alloc) {
                /* a CONTROLLED variable's bounds, lengths and INITIAL
                 * may follow its name (IBM's, beyond G): bounds in args
                 * (E_PAIR, x the lower or NULL, y the upper; op 1 for
                 * *), hasargs 2; CHAR or BIT (op 1, 2; 4 for *) and its
                 * length in els; INITIAL (op 8) its items in wh */
                it = new_ast(E_REF, tline());
                it->s = tk_s[tp];
                adv();
                if (tk() == T_LP) {
                    Ast *lastb;
                    lastb = NULL;
                    adv();
                    it->hasargs = 2;
                    for (;;) {
                        Ast *b;
                        b = new_ast(E_PAIR, tline());
                        if (tk() == T_STAR && (tk_at(tp + 1) == T_COMMA || tk_at(tp + 1) == T_RP)) { adv(); b->op = 1; }
                        else {
                            b->y = p_expr();
                            if (accept(T_COLON)) { b->x = b->y; b->y = p_expr(); }
                        }
                        if (lastb) lastb->next = b; else it->args = b;
                        lastb = b;
                        if (!accept(T_COMMA)) break;
                    }
                    expect(T_RP, ")");
                }
                for (;;) {
                    if (is_kw2("CHARACTER", "CHAR") || is_kw("BIT")) {
                        it->op |= is_kw("BIT") ? 2 : 1;
                        adv();
                        if (expect(T_LP, "( and a length")) {
                            if (tk() == T_STAR && tk_at(tp + 1) == T_RP) { adv(); it->op |= 4; }
                            else it->els = p_expr();
                            expect(T_RP, ")");
                        }
                    } else if (is_kw2("INITIAL", "INIT")) {
                        adv();
                        it->op |= 8;
                        if (expect(T_LP, "( after INITIAL")) it->wh = p_init_items();
                    } else if (is_kw("AREA") || is_kw("GRAPHIC")) {
                        p_error("ALLOCATE with AREA or GRAPHIC is not yet taken");
                        adv();
                        if (tk() == T_LP) tp = match_paren(tp);
                    } else break;
                }
            } else it = p_ref();
            for (;;) {
                if (alloc && is_kw("SET") && tk_at(tp + 1) == T_LP) {
                    adv(); adv(); it->y = p_ref(); expect(T_RP, ")");
                } else if (is_kw("IN") && tk_at(tp + 1) == T_LP) {
                    adv(); adv(); it->rep = p_ref(); expect(T_RP, ")");
                } else break;
            }
            if (last) last->next = it; else s->args = it;
            last = it;
            if (accept(T_COMMA)) continue;
            if (!expect(T_SEMI, ";")) skip_stmt();
            break;
        }
    } else if (is_kw("DEFINE") && kw_at(tp + 1, "CONSTANT")) {
        /* DEFINE CONSTANT (G CH29): named constants, by VALUE(e) */
        adv(); adv();
        s = p_declare(line);
        s->flags |= 1;
    } else if (is_kw2("DEFAULT", "DFT") && (kw_at(tp + 1, "RANGE") || kw_at(tp + 1, "DESCRIPTORS") || kw_at(tp + 1, "DESC") ||
               (tk_at(tp + 1) == T_LP && (kw_at(tp + 2, "RANGE") || kw_at(tp + 2, "DESCRIPTORS") || tk_at(tp + 2) == T_LP)))) {
        /* DEFAULT (full PL/I's; G App. D leaves it out): rules that
         * complete the declarations of the block and those within */
        p_beyond("DEFAULT is full PL/I's, not Subset G (G App. D)");
        adv();
        s = new_ast(S_DEFAULT, line);
        s->dft = p_dft_list(line);
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("HALT") && tk_at(tp + 1) == T_SEMI) {
        /* HALT; -- the Checkout compiler's: it suspends a program run
         * at a terminal; in batch and under the Optimizer it is a null
         * statement (GC33-0009-3, 446), and so it is here (beyond G) */
        p_beyond("HALT is the Checkout compiler's, not Subset G");
        adv(); adv();
        s = new_ast(S_NULL, line);
    } else if (is_kw("DISPLAY") && tk_at(tp + 1) == T_LP) {
        /* DISPLAY(e) [REPLY(c)]: to the operator, PL/I (F)'s (beyond G) */
        p_beyond("DISPLAY is IBM's, not Subset G (G App. D)");
        adv();
        s = new_ast(S_DISPLAY, line);
        adv();
        s->x = p_expr();
        if (!expect(T_RP, ")")) { skip_stmt(); return s; }
        while (is_kw("REPLY") || is_kw("EVENT")) {
            if (is_kw("EVENT")) {
                adv();
                if (s->evt) p_error("DISPLAY has one EVENT");
                if (!expect(T_LP, "( after EVENT")) { skip_stmt(); return s; }
                s->evt = p_ref();
                if (!expect(T_RP, ")")) { skip_stmt(); return s; }
                continue;
            }
            adv();
            if (s->y) p_error("DISPLAY has one REPLY");
            if (!expect(T_LP, "( after REPLY")) { skip_stmt(); return s; }
            s->y = p_ref();
            if (!expect(T_RP, ")")) { skip_stmt(); return s; }
        }
        if (s->evt && !s->y) pl_error_at(line, "DISPLAY's EVENT goes with REPLY (GC28-8201-4 Section J)");
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("DELAY") && tk_at(tp + 1) == T_LP) {
        /* DELAY(n): IBM's, its task suspended n milliseconds (beyond G) */
        p_beyond("DELAY is IBM's, not Subset G (G App. D.3.3)");
        adv();
        s = new_ast(S_DELAY, line);
        adv();
        s->x = p_expr();
        if (!expect(T_RP, ")")) { skip_stmt(); return s; }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("WAIT") && tk_at(tp + 1) == T_LP) {
        /* WAIT(e, ...) [(n)]: IBM's, for its tasks (beyond G) */
        Ast **tl;
        p_beyond("WAIT is IBM's, not Subset G (G App. D.3.3)");
        adv();
        s = new_ast(S_WAIT, line);
        adv();
        tl = &s->args;
        for (;;) {
            *tl = p_expr();
            if (*tl) tl = &(*tl)->next;
            if (!accept(T_COMMA)) break;
        }
        if (!expect(T_RP, ")")) { skip_stmt(); return s; }
        if (accept(T_LP)) {
            s->x = p_expr();
            if (!expect(T_RP, ")")) { skip_stmt(); return s; }
        }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("ITERATE")) {
        /* ITERATE [label]: to the END of the iterative DO group (beyond G) */
        p_beyond("ITERATE is not Subset G (G 2.4.5, CH6)");
        adv();
        s = new_ast(S_ITERATE, line);
        if (tk() == T_ID) { s->s = tk_s[tp]; adv(); }
        if (!expect(T_SEMI, ";")) skip_stmt();
    } else if (is_kw("END")) {
        p_error("END with no group or block to close");
        skip_stmt();
        return NULL;
    } else if (is_kw("ELSE")) {
        p_error("ELSE without IF");
        skip_stmt();
        return NULL;
    } else {
        char m[200];
        static char *later[] = {
             
            
            
            "LOCATE", NULL, "ENTRY", NULL, "DISPLAY", NULL, 0 };
        int i;
        for (i = 0; later[i]; i = i + 2)
            if (is_kw(later[i])) break;
        if (later[i] && later[i + 1])
            sprintf(m, "%s is not yet taken (%s)", tk_s[tp], later[i + 1]);
        else if (later[i])
            sprintf(m, "%s is not Subset G (G App. D)", tk_s[tp]);
        else
            sprintf(m, "%s is not a statement", tk_s[tp]);
        p_error(m);
        skip_stmt();
        return NULL;
    }
    s->lbl = lbl;
    s->nlbl = nlbl;
    s->cpon = cpon; s->cpoff = cpoff;
    return s;
}

/* The translation unit (G 2.4.1): one PROCEDURE. */
static Ast *pl_parse(void) {
    Ast *s;
    tp = 0;
    if (tk() == T_EOF) { pl_error_at(1, "empty source"); return NULL; }
    pl_nstmt = 0;
    s = p_stmt();
    if (s && s->k != S_PROC && s->k != S_PACKAGE) {
        pl_error_at(s->line, "a translation unit is one PROCEDURE or one PACKAGE (G 2.4.1)");
        return NULL;
    }
    if (s && s->nlbl != 1) {
        pl_error_at(s->line, "a PROCEDURE or PACKAGE needs its name as its label");
        return NULL;
    }
    if (s && s->k == S_PROC && tk() != T_EOF && !pl_strict) {
        /* several external procedures in one source (IBM's: Enterprise
         * PL/I takes them as a package with EXPORTS(*) and no
         * declarations of its own; beyond G, whose unit is one
         * procedure, G 2.4.1).  Each is linked by its own name, as if
         * compiled alone, and the others are known to it as entries */
        Ast *pkg;
        Ast *last;
        static char *pname[1] = { "PACKAGE*" };
        pkg = new_ast(S_PACKAGE, s->line);
        pkg->lbl = pname;
        pkg->nlbl = 1;
        pkg->hasargs = 2;
        pkg->body = s;
        last = s;
        while (tk() != T_EOF) {
            Ast *t;
            int at;
            at = tline();
            pl_nstmt = 0;           /* each a compilation of its own to F */
            t = p_stmt();
            if (!t) return NULL;
            if (t->k != S_PROC) {
                pl_error_at(at, "after a procedure's END, another external procedure or the end of the source");
                return NULL;
            }
            if (t->nlbl != 1) {
                pl_error_at(t->line, "a PROCEDURE needs its name as its label");
                return NULL;
            }
            last->next = t;
            last = t;
        }
        return pkg;
    }
    if (s && s->k == S_PROC && tk() == T_ID && tk_at(tp + 1) == T_COLON && (kw_at(tp + 2, "PROCEDURE") || kw_at(tp + 2, "PROC"))) {
        pl_error_at(tline(), "several external procedures in one source are not Subset G (G 2.4.1)");
        return NULL;
    }
    if (tk() != T_EOF) pl_error_at(tline(), "text after the program's END");
    return s;
}
