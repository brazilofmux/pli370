/* pli_s370_list.h -- pli370: PL/I (F)'s options from PARM (issue #2)
 * and the compiler's listing on SYSPRINT (issue #3), laid out as F's.
 *
 * The options are F's names, as its listing prints them: separated by
 * commas or blanks, perhaps in parentheses.  SOURCE, LINECNT and FLAG
 * act; XREF, ATR and LIST are taken and shown, their parts of the
 * listing still to come; F's others are taken and shown, doing
 * nothing; anything else is a warning.  MARGINS(m,n) and PREFIX(c,...)
 * stay pli370's own, and SORMGIN=(m,n) is MARGINS by F's name.
 *
 * The listing: a heading on each page; the options; the source, each
 * line with the number of the first statement that begins on it, as
 * F numbers them (pli's PLI_STMT_HOOK), and its line, which the
 * messages on SYSTERM cite; each message under its line, W for a
 * warning, E for an error (PLI_MSG_HOOK); then F's table of the
 * diagnostics by severity, the statistics and the return code.  On MVS
 * it is SYSPRINT (libc370's stdout: without a DD, none); on a host,
 * --list=FILE.  The step's return code is IBM's: 0, 4 warnings, 8
 * errors, 12 a compiler limit, 16 no compile at all. */

#include <time.h>

/* pli_pp.h's, defined after this (a tentative definition, the same) */
static int pl_margin_l, pl_margin_r;

static int pli_opt_source = 1;
static int pli_opt_xref = 0;
static int pli_opt_atr = 0;
static int pli_opt_list = 0;
static int pli_opt_linecnt = 50;
static int pli_opt_flag = 0;          /* FLAGW 0, FLAGE 1, FLAGS 2 */
static char pli_opt_given[256];       /* as PARM gave them, for the listing */

static FILE *pli_lst;                 /* the listing, or 0 */
static int pli_lst_want;              /* on a host, --list=FILE given */
static int pli_lst_done;
static int pli_lst_page;
static int pli_lst_lines;
static char pli_lst_date[24];

static char *pli_lst_src;             /* the source as read, whole */
static int pli_lst_nsrc;
static int *pli_lst_lstart;           /* each line's offset */
static int pli_lst_nline;
static int *pli_lst_stno;             /* each line's first statement number, 0 */
static int pli_lst_nstmt;             /* statements, over every procedure */
static int pli_lst_lastn;

/* LIST: the generated assembler, as it was written (f77_lst_asm_c),
 * each statement's number at its code */
static char *pli_lst_asm;
static int pli_lst_nasm;
static int pli_lst_capasm;
static int pli_lst_asmline;           /* the last statement's line marked */

typedef struct { int line; int sev; char *text; } PliLstMsg;
#define PLI_LST_MAXMSG 2000
static PliLstMsg *pli_lst_msg;
static int pli_lst_nmsg;
static int pli_lst_lost;

/* --- the options ------------------------------------------------------ */

static void pli_opt_shown(const char *w) {
    size_t n;
    n = strlen(pli_opt_given);
    if (n + strlen(w) + 2 >= sizeof pli_opt_given) return;
    if (n) strcat(pli_opt_given, ",");
    strcat(pli_opt_given, w);
}

static int pli_opt_word(const char *w, const char *on, const char *off, int *v) {
    if (strcmp(w, on) == 0) { if (v) *v = 1; return 1; }
    if (off && strcmp(w, off) == 0) { if (v) *v = 0; return 1; }
    return 0;
}

/* KEY=n (or KEY=nK): 1, *v set, when w is one */
static int pli_opt_num(const char *w, const char *key, int *v) {
    size_t n;
    int k;
    n = strlen(key);
    if (strncmp(w, key, n) != 0) return 0;
    w = w + n;
    if (*w < '0' || *w > '9') return 0;
    k = 0;
    while (*w >= '0' && *w <= '9') { k = k * 10 + (*w - '0'); w++; }
    if (*w == 'K') w++;
    if (*w) return 0;
    if (v) *v = k;
    return 1;
}

static void pli_lst_note(int line, int sev, const char *text);

/* One of PL/I (F)'s options (upper case): 1 when it is one */
static int pli_opt_f(const char *w) {
    static const char *const taken[] = {
        "EBCDIC", "BCD", "CHAR60", "CHAR48", "MACRO", "NOMACRO", "SOURCE2", "NOSOURCE2",
        "MACDCK", "NOMACDCK", "COMP", "NOCOMP", "EXTREF", "NOEXTREF", "LOAD", "NOLOAD",
        "DECK", "NODECK", "STMT", "NOSTMT", "EXTDIC", "NOEXTDIC", "NEST", "NONEST",
        "OPLIST", "NOOPLIST", "SYNCHKT", "SYNCHKS", "SYNCHKE", 0 };
    int i;
    int v;
    if (pli_opt_word(w, "SOURCE", "NOSOURCE", &pli_opt_source)) return 1;
    if (pli_opt_word(w, "XREF", "NOXREF", &pli_opt_xref)) return 1;
    if (pli_opt_word(w, "ATR", "NOATR", &pli_opt_atr)) return 1;
    if (pli_opt_word(w, "LIST", "NOLIST", &pli_opt_list)) return 1;
    if (strcmp(w, "FLAGW") == 0) { pli_opt_flag = 0; return 1; }
    if (strcmp(w, "FLAGE") == 0) { pli_opt_flag = 1; return 1; }
    if (strcmp(w, "FLAGS") == 0) { pli_opt_flag = 2; return 1; }
    if (pli_opt_num(w, "LINECNT=", &v)) {
        pli_opt_linecnt = v < 10 ? 10 : v > 999 ? 999 : v;
        return 1;
    }
    if (pli_opt_num(w, "SIZE=", NULL) || pli_opt_num(w, "OPT=", NULL)) return 1;
    for (i = 0; taken[i]; i++)
        if (strcmp(w, taken[i]) == 0) return 1;
    return 0;
}

/* The options in s, as PARM gives them: each word handed to item,
 * upper case, its parentheses kept (MARGINS(2,72), SORMGIN=(2,72)) */
static void pli_opt_split(const char *s, void (*item)(char *)) {
    char w[200];
    int n;
    int depth;
    /* PARM=(A,B) arrives as A,B; a PARM of one parenthesized list too */
    for (;;) {
        while (*s == ',' || *s == ' ' || *s == '\'') s++;
        if (!*s) break;
        if (*s == '(' ) {
            /* a list in parentheses: its words, not one word */
            const char *e;
            int d;
            d = 0;
            for (e = s; *e; e++) {
                if (*e == '(') d++;
                else if (*e == ')' && --d == 0) break;
            }
            if (*e == ')' && (e[1] == 0 || e[1] == ',' || e[1] == ' ')) { s++; continue; }
        }
        if (*s == ')') { s++; continue; }
        n = 0;
        depth = 0;
        while (*s && (depth > 0 || (*s != ',' && *s != ' ' && *s != '\''))) {
            if (*s == '(') depth++;
            if (*s == ')') {
                if (depth == 0) break;
                depth--;
            }
            if (n < (int)sizeof w - 1) w[n++] = (char)toupper((unsigned char)*s);
            s++;
        }
        w[n] = 0;
        if (n) item(w);
    }
}

/* --- the listing ------------------------------------------------------ */

static void pli_lst_heading(void) {
    pli_lst_page = pli_lst_page + 1;
    fprintf(pli_lst, "1PLI370  PL/I FOR MVS 3.8J (ALPHA)%*sDATE %s%*sPAGE %4d\n",
            31, "", pli_lst_date, 20, "", pli_lst_page);
    fprintf(pli_lst, " \n");
    pli_lst_lines = 2;
}

/* One line of the listing, after skip blank lines (0, 1 or 2) */
static void pli_lst_put(int skip, const char *text) {
    if (!pli_lst) return;
    if (pli_lst_page == 0 || pli_lst_lines + 1 + skip > pli_opt_linecnt) pli_lst_heading();
    fprintf(pli_lst, "%c%s\n", skip == 2 ? '-' : skip ? '0' : ' ', text);
    pli_lst_lines = pli_lst_lines + 1 + skip;
}

/* A new page, unless this one has nothing on it but its heading */
static void pli_lst_eject(void) {
    if (pli_lst && pli_lst_lines > 2) pli_lst_lines = pli_opt_linecnt + 1;
}

/* The source as read: kept for the listing, its lines found */
static void pli_lst_source(const char *src, int n) {
    int i;
    int k;
    pli_lst_src = (char *)malloc((size_t)n + 1);
    if (!pli_lst_src) return;
    memcpy(pli_lst_src, src, (size_t)n);
    pli_lst_src[n] = 0;
    pli_lst_nsrc = n;
    k = 1;
    for (i = 0; i < n; i++) if (src[i] == '\n' && i + 1 < n) k = k + 1;
    pli_lst_lstart = (int *)malloc(sizeof(int) * ((size_t)k + 1));
    pli_lst_stno = (int *)calloc((size_t)k + 2, sizeof(int));
    if (!pli_lst_lstart || !pli_lst_stno) { pli_lst_nline = 0; return; }
    pli_lst_lstart[0] = 0;
    k = 1;
    for (i = 0; i < n; i++) if (src[i] == '\n' && i + 1 < n) pli_lst_lstart[k++] = i + 1;
    pli_lst_nline = n ? k : 0;
}

static void pli_lst_note(int line, int sev, const char *text) {
    if (!pli_lst_msg) pli_lst_msg = (PliLstMsg *)malloc(sizeof(PliLstMsg) * PLI_LST_MAXMSG);
    if (!pli_lst_msg) return;
    if (pli_lst_nmsg >= PLI_LST_MAXMSG) { pli_lst_lost = pli_lst_lost + 1; return; }
    pli_lst_msg[pli_lst_nmsg].line = line;
    pli_lst_msg[pli_lst_nmsg].sev = sev;
    pli_lst_msg[pli_lst_nmsg].text = (char *)malloc(strlen(text) + 1);
    if (!pli_lst_msg[pli_lst_nmsg].text) return;
    strcpy(pli_lst_msg[pli_lst_nmsg].text, text);
    pli_lst_nmsg = pli_lst_nmsg + 1;
}

/* pli's hooks (pli_parse.h) */
static void pli_msg_hook(int line, char *kind, char *msg) {
    pli_lst_note(line, strcmp(kind, "warning: ") == 0 ? 4 : 8, msg);
}

static void pli_stmt_hook(int line, int n) {
    if (n != pli_lst_lastn) pli_lst_nstmt = pli_lst_nstmt + 1;
    pli_lst_lastn = n;
    if (line >= 1 && line <= pli_lst_nline && pli_lst_stno && !pli_lst_stno[line])
        pli_lst_stno[line] = n;
}

static void pli_lst_asm_add(int ch) {
    if (pli_lst_nasm >= pli_lst_capasm) {
        int nc;
        char *nb;
        nc = pli_lst_capasm ? pli_lst_capasm * 2 : 1 << 16;
        nb = (char *)realloc(pli_lst_asm, (size_t)nc);
        if (!nb) { f77_lst_asm_on = 0; return; }   /* no storage: no LIST, the code as ever */
        pli_lst_asm = nb;
        pli_lst_capasm = nc;
    }
    pli_lst_asm[pli_lst_nasm++] = (char)ch;
}

/* the back end's every character, with LIST (backend/hir_codegen_s370.h) */
static void f77_lst_asm_c(int ch) { pli_lst_asm_add(ch); }

static int pli_lst_stmt_of(int line);

/* a statement's code begins (HI_LINE): its number, F's * STATEMENT
 * NUMBER, in the listing's copy alone -- SYSPUNCH is the same */
static void pli_lst_asm_mark(int line) {
    char b[80];
    const char *p;
    if (line == pli_lst_asmline) return;
    pli_lst_asmline = line;
    if (pli_lst_nasm > 0 && pli_lst_asm[pli_lst_nasm - 1] != '\n') pli_lst_asm_add('\n');
    snprintf(b, sizeof b, "* STATEMENT NUMBER %5d   (LINE %d)\n", pli_lst_stmt_of(line), line);
    for (p = b; *p; p++) pli_lst_asm_add(*p);
}

/* LIST asked for, and a listing to put it in */
static int pli_lst_wants_asm(void) {
#ifdef __MVS__
    return pli_opt_list;
#else
    return pli_opt_list && pli_lst != 0;
#endif
}

/* The source line a message belongs under: its own, or for included
 * text the line of the %INCLUDE */
static int pli_lst_home(int line) {
    return line >= PL_INCL ? pl_rtline(line) : line;
}

/* The statement number on a line of the source, or the last before */
static int pli_lst_stmt_of(int line) {
    int i;
    if (!pli_lst_stno) return 0;
    for (i = line; i >= 1 && i <= pli_lst_nline; i--)
        if (pli_lst_stno[i]) return pli_lst_stno[i];
    return 0;
}

static int pli_lst_shown(int sev) {
    return sev >= (pli_opt_flag == 0 ? 4 : pli_opt_flag == 1 ? 8 : 12);
}

/* A message's text, folded at 100 columns after lead, the lines after
 * the first under its text */
static void pli_lst_msgtext(int skip, const char *lead, const PliLstMsg *m) {
    char b[240];
    char full[600];
    const char *t;
    int k;
    int ind;
    if (m->line >= PL_INCL)
        snprintf(full, sizeof full, "%s (%.40s line %d)", m->text, pl_incl[m->line - PL_INCL].name,
                 pl_incl[m->line - PL_INCL].line);
    else
        snprintf(full, sizeof full, "%s", m->text);
    ind = (int)strlen(lead);
    t = full;
    do {
        k = (int)strlen(t);
        if (k > 100) {
            k = 100;
            while (k > 40 && t[k] != ' ') k--;
            if (t[k] != ' ') k = 100;
        }
        snprintf(b, sizeof b, "%s%.*s", lead, k, t);
        pli_lst_put(skip, b);
        skip = 0;
        t = t + k;
        while (*t == ' ') t++;
        {
            static char pad[120];
            if (ind > 100) ind = 100;
            memset(pad, ' ', (size_t)ind);
            pad[ind] = 0;
            lead = pad;
        }
    } while (*t);
}

static void pli_lst_options(void) {
    char b[200];
    pli_lst_put(1, "PLI370 OPTIONS SPECIFIED ARE AS FOLLOWS--");
    snprintf(b, sizeof b, "     %s", pli_opt_given[0] ? pli_opt_given : "NONE");
    pli_lst_put(1, b);
    {
        char mg[40];
        mg[0] = 0;
        if (pl_margin_l) snprintf(mg, sizeof mg, ",SORMGIN=(%03d,%03d)", pl_margin_l, pl_margin_r);
        snprintf(b, sizeof b, "*OPTIONS IN EFFECT*     %s,%s,%s,%s,LINECNT=%03d%s,%s%s",
                 pli_opt_source ? "SOURCE" : "NOSOURCE", pli_opt_atr ? "ATR" : "NOATR",
                 pli_opt_xref ? "XREF" : "NOXREF", pli_opt_list ? "LIST" : "NOLIST",
                 pli_opt_linecnt, mg,
                 pli_opt_flag == 0 ? "FLAGW" : pli_opt_flag == 1 ? "FLAGE" : "FLAGS",
                 pl_strict ? ",--STRICT" : "");
    }
    pli_lst_put(2, b);
    if (pli_opt_xref || pli_opt_atr)
        pli_lst_put(1, "(XREF AND ATR ARE TAKEN; THEIR PARTS OF THE LISTING ARE STILL TO COME: PLI370 ISSUE #3)");
}

/* The listing, written once, however the compile ends */
static void pli_lst_finish(int rc) {
    char b[300];
    int i;
    int j;
    int sev;
    int nsev[3];
    if (pli_lst_done) return;
    pli_lst_done = 1;
#ifdef __MVS__
    pli_lst = stdout;
#else
    if (!pli_lst) return;
#endif
    {
        time_t t;
        struct tm *tm;
        t = time(0);
        tm = localtime(&t);
        strcpy(pli_lst_date, "00.000");
        if (tm) snprintf(pli_lst_date, sizeof pli_lst_date, "%02d.%03d", tm->tm_year % 100, tm->tm_yday + 1);
    }
    pli_lst_options();
    if (pli_opt_source && pli_lst_nline > 0) {
        pli_lst_eject();
        pli_lst_put(0, "  STMT   LINE");
        for (i = 1; i <= pli_lst_nline; i++) {
            char num[16];
            int s;
            int e;
            int n;
            s = pli_lst_lstart[i - 1];
            e = s;
            while (e < pli_lst_nsrc && pli_lst_src[e] != '\n') e++;
            n = 0;
            for (j = s; j < e && n < 110; j++) {
                char c;
                c = pli_lst_src[j];
                if (c == '\r') continue;
                b[20 + n] = c == '\t' ? ' ' : c;
                n = n + 1;
            }
            while (n > 0 && b[19 + n] == ' ') n = n - 1;
            b[20 + n] = 0;
            if (pli_lst_stno[i]) snprintf(num, sizeof num, "%6d", pli_lst_stno[i]);
            else strcpy(num, "      ");
            {
                char lead[24];
                snprintf(lead, sizeof lead, "%s %6d       ", num, i);
                memcpy(b, lead, 20);
            }
            pli_lst_put(0, b);
            for (j = 0; j < pli_lst_nmsg; j++) {
                if (pli_lst_home(pli_lst_msg[j].line) != i || !pli_lst_shown(pli_lst_msg[j].sev)) continue;
                pli_lst_msgtext(0, pli_lst_msg[j].sev >= 8 ? "      *** E ***      " : "      *** W ***      ",
                                &pli_lst_msg[j]);
            }
        }
    }
    snprintf(b, sizeof b, "*STATISTICS*     SOURCE RECORDS = %8d,PROG TEXT STMNTS = %8d",
             pli_lst_nline, pli_lst_nstmt);
    pli_lst_put(2, b);
    /* LIST: the generated assembler */
    if (pli_opt_list && pli_lst_nasm > 0) {
        int s;
        pli_lst_eject();
        pli_lst_put(0, "                      *****  G E N E R A T E D    A S S E M B L E R  *****");
        pli_lst_put(0, "");
        s = 0;
        for (i = 0; i <= pli_lst_nasm; i++) {
            if (i == pli_lst_nasm || pli_lst_asm[i] == '\n') {
                int n;
                n = i - s;
                if (n > 130) n = 130;
                if (i > s || i < pli_lst_nasm) {
                    memcpy(b, pli_lst_asm + s, (size_t)n);
                    b[n] = 0;
                    pli_lst_put(b[0] == '*' && strncmp(b, "* STATEMENT NUMBER", 18) == 0 ? 1 : 0, b);
                }
                s = i + 1;
            }
        }
    }
    /* F's table of the diagnostics, by severity */
    nsev[0] = nsev[1] = nsev[2] = 0;
    for (j = 0; j < pli_lst_nmsg; j++) {
        if (!pli_lst_shown(pli_lst_msg[j].sev)) continue;
        nsev[pli_lst_msg[j].sev >= 8 ? 1 : 0]++;
    }
    pli_lst_eject();
    pli_lst_put(1, "COMPILER DIAGNOSTICS.");
    if (nsev[0] + nsev[1] == 0 && rc < 12) pli_lst_put(1, "     NO MESSAGES.");
    for (sev = 4; sev <= 8; sev += 4) {
        int k;
        k = sev == 4 ? 0 : 1;
        if (!nsev[k]) continue;
        pli_lst_put(2, sev == 4 ? " WARNINGS." : " ERRORS.");
        for (j = 0; j < pli_lst_nmsg; j++) {
            int line;
            if ((pli_lst_msg[j].sev >= 8 ? 1 : 0) != k || !pli_lst_shown(pli_lst_msg[j].sev)) continue;
            line = pli_lst_home(pli_lst_msg[j].line);
            if (pli_lst_msg[j].line == 0) snprintf(b, sizeof b, "    PARM                    ");
            else snprintf(b, sizeof b, "    STMT %5d  LINE %5d  ", pli_lst_stmt_of(line), line);
            pli_lst_msgtext(1, b, &pli_lst_msg[j]);
        }
    }
    if (pli_lst_lost) {
        snprintf(b, sizeof b, "     %d MORE MESSAGES, NOT KEPT (SYSTERM HAS THEM ALL)", pli_lst_lost);
        pli_lst_put(1, b);
    }
    if (rc >= 12) {
        pli_lst_put(2, " SEVERE ERRORS.");
        pli_lst_put(1, rc == 12
            ? "     THE COMPILATION STOPPED AT A LIMIT OF THE COMPILER (A PROCEDURE TOO BIG): SYSTERM HAS THE MESSAGE."
            : "     THE COMPILATION COULD NOT BE DONE (NO STORAGE, OR THE SOURCE OR SYSPUNCH NOT TO BE HAD): SYSTERM HAS THE MESSAGE.");
    }
    snprintf(b, sizeof b, "*END OF COMPILATION*     RETURN CODE %d%s", rc,
             rc == 0 ? "" : rc == 4 ? ", WARNINGS" : rc == 8 ? ", ERRORS: NOTHING TO ASSEMBLE" :
             rc == 12 ? ", A COMPILER LIMIT" : ", NO COMPILE");
    pli_lst_put(2, b);
    fflush(pli_lst);
}

/* pli's exit(n) (select.py's macro): the listing finished, then the
 * step's end -- on MVS IBM's return code, pli's 1 being terminal */
static void pli_exit(int n) {
    int rc;
    rc = n == 1 ? 16 : n;
    pli_lst_finish(rc);
#ifdef __MVS__
    (exit)(rc);
#else
    (exit)(n);
#endif
}
