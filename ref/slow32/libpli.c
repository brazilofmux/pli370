/* libpli.c -- the PL/I run time for SLOW-32, P1's part: the PRINT
 * file SYSPRINT, list-directed output, the conversion of fixed values
 * to characters, and the character string operations.
 *
 * Stream output follows the standard's model (X3.74-1987, 8.8.2 and
 * 8.8.3): a file has a current column (0 at the start of a line) and
 * line (1 at the top of a page); a linemark is "\n", a pagemark "\f",
 * a carriage return "\r".  What G leaves to the implementation
 * (1.5.2 items 44-46) is PL/I (F)'s, from its IHETAB: LINESIZE 120,
 * PAGESIZE 60, tab positions 25, 49, 73, 97 and 121 -- and 1, which G's
 * PUT-LIST needs to start a line's first item in column 1.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <sys/time.h>
#include "../src/pli_pic.h"

/* a floating-point picture's two fields, parsed for the call at hand
 * (each Pic is large: not on the stack) */
static Pic fpm, fpe;

/* conditions (G 6.5): see "the conditions" below */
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
/* 11 is the compiler's CONDITION(name), which comes here as an address;
 * beyond G, IBM's checkout conditions */
#define C_SUBSCRIPTRANGE 12
#define C_STRINGRANGE 13
#define C_STRINGSIZE 14
#define C_LAST 14
void pli_raise(int cond, int oncode, int line, const char *name, const char *detail);

struct pli_file {
    int col;        /* symbols on the current line */
    int line;       /* the current line of the page, from 1 */
    int page;       /* PAGENO */
    int linesize;
    int pagesize;
    int print;
    int ntab;
    int tab[8];
    int t;          /* PUT-LIST's t: the next item's tab count */
    int data;       /* in a PUT DATA: strings quoted on a PRINT file too */
    int glue;       /* PUT DATA: the next item is a name's value, at once */
    /* P5: the file and its opening (G 8.3, 8.6) */
    int open;
    int attrs;      /* declared: F_STREAM ... below */
    int oattrs;     /* the opening's, completed (G 8.6.1.3 Steps 2-6) */
    void *fp;       /* the dataset: a host stream */
    char name[32];  /* the file's name, ONFILE's */
    char *title;
    int pagetop;    /* the page-top-flag (8.8.2.7 Case 2.2.1) */
    /* stream input: the current line, and where in it */
    char *ibuf;
    int ilen;
    int icap;
    int ipos;
    int ihave;      /* a line is in ibuf */
    int iany;       /* the dataset had a symbol (8.8.1.4.1 Case 1.1.1) */
    int first_comma;
    int gdata;      /* in a GET DATA: a ; ends an item too, and is left */
    int gcap;       /* GET DATA: the symbols read kept, for DATAFIELD */
    int count;      /* COUNT: the data items of the last GET or PUT */
    /* a string file (G 8.8.1.3, 8.8.2.3): 1 input, 2 output */
    int sio;
    char *obuf;
    int olen;
    int olim;
    /* a record file (G 8.7): its dataset, held while it is open */
    struct pli_recds *rds;
    int rpos;       /* the current position: a record's index, -1 before the first */
    int rdirty;     /* to be written back at CLOSE */
    void *rbuf;     /* READ SET's allocated buffer (8.7.1.2 Step 2) */
    char *lbuf;     /* LOCATE's record, written at the next LOCATE, */
    int lpad;       /* WRITE or CLOSE (GC28-8201-4): str_pad's bytes */
    int llen;       /* before its bytes, */
    char *lkey;     /* its KEYFROM's key, */
    int lklen;
    int lhaskey;
    int lline;      /* and the LOCATE's line */
    char tok[8];    /* unused; keeps cond aligned for the port */
    char cond[8];   /* &cond[k]: the I/O condition k of this file */
    struct pli_file *next;
    int ulast;      /* a TYPE(U) file's last transfer: 1 read, 2 written */
};

/* a record dataset in memory: its records, in order (a keyed one in
 * key order) */
struct pli_rec {
    char *key;
    int klen;
    char *data;
    int len;
};
struct pli_recds {
    struct pli_rec *r;
    int n;
    int cap;
};

/* the file attributes (G CH37, CH97), as the compiler passes them */
#define F_STREAM 1
#define F_RECORD 2
#define F_INPUT 4
#define F_OUTPUT 8
#define F_UPDATE 16
#define F_PRINT 32
#define F_SEQUENTIAL 64
#define F_DIRECT 128
#define F_KEYED 256
#define F_NONPRINT 512
#define F_BUFFERED 1024
#define F_UNBUFFERED 2048
#define F_EXCLUSIVE 4096
#define F_UNFORMATTED 8192     /* ENVIRONMENT(TYPE(U)): bytes, no records */

/* the I/O conditions, by their place in cond[] */
#define IO_ENDFILE 0
#define IO_ENDPAGE 1
#define IO_UNDEFINEDFILE 2
#define IO_TRANSMIT 3
#define IO_KEY 4
#define IO_RECORD 5
#define IO_BEGINPAGE 6
#define IO_NAME 7       /* beyond G: GET DATA's (IBM's ONCODE 10) */

struct pli_file pli_sysprint = { 0, 1, 1, 120, 60, 1, 6, { 1, 25, 49, 73, 97, 121 }, 1 };
struct pli_file pli_sysin;
static struct pli_file *pli_files;
static void raise_io(struct pli_file *f, int k, int oncode, int line, const char *detail);
static int io_line;     /* the line of the I/O statement being executed */
static struct pli_file *io_cur;   /* its file: ONFILE for its CONVERSION (8.4.1 Case 3.1) */
static const char *onkey_s;       /* the key KEY and RECORD are raised with: ONKEY */
static int onkey_n;

/* every byte of a stream file goes out here, symbols and the marks
 * '\n' (linemark), '\f' (pagemark), '\r' (carriage return) alike: one
 * place, which pli370's port makes its record layer */
static void put_char(struct pli_file *f, int c) {
    if (f->sio == 2) {
        /* a string (8.8.2.8 Case 2): its limit, then ERROR */
        if (f->olen >= f->olim) {
            pli_raise(C_ERROR, 1002, io_line, NULL, "PUT STRING past the string's length");
            return;
        }
        f->obuf[f->olen++] = (char)c;
        return;
    }
    putc(c, (FILE *)f->fp);
}

/* --- the stream items (8.8.2.7, 8.8.2.8) --- */

static void put_linemark(struct pli_file *f) {
    put_char(f, '\n');
    f->col = 0;
    f->line = f->line + 1;
}

static void put_pagemark(struct pli_file *f) {
    put_char(f, '\f');
    f->col = 0;
    f->line = 1;
    f->page = f->page + 1;
    f->pagetop = 0;
}

/* ENDPAGE (8.8.2.7 Case 2.2.2), its standard system action a new page */
static void raise_endpage(struct pli_file *f) {
    raise_io(f, IO_ENDPAGE, 90, io_line, NULL);
}

static void out_symbol(struct pli_file *f, int c) {
    if (f->sio != 2) {
        for (;;) {
            if (f->print && f->col == 0 && f->line == 1 && !f->pagetop) {
                /* BEGINPAGE: the first symbol of a page */
                f->pagetop = 1;
                raise_io(f, IO_BEGINPAGE, 91, io_line, NULL);
                continue;
            }
            if (f->col >= f->linesize) {
                if (f->print && f->line == f->pagesize) {
                    put_linemark(f);
                    raise_endpage(f);
                    continue;
                }
                put_linemark(f);
            }
            break;
        }
    }
    put_char(f, c);
    f->col = f->col + 1;
    f->pagetop = 0;
}

/* n symbols: the first by out_symbol, which sees to the line's and the
 * page's end, then as many as the line has room for at once */
static void out_run(struct pli_file *f, const char *s, int n) {
    int m;
    while (n > 0) {
        out_symbol(f, (unsigned char)*s);
        s++;
        n--;
        if (f->sio == 2) continue;
        m = f->linesize - f->col;
        if (m > n) m = n;
        if (m <= 0) continue;
        fwrite(s, 1, (size_t)m, (FILE *)f->fp);
        f->col = f->col + m;
        s = s + m;
        n = n - m;
    }
}

/* --- files: declaring, opening, closing (G 8.3, 8.6) --- */

static void file_link(struct pli_file *f) {
    struct pli_file *g;
    for (g = pli_files; g; g = g->next)
        if (g == f) return;
    f->next = pli_files;
    pli_files = f;
}

/* a file constant: its run-time file, made on first use; the slot is
 * the constant's STATIC word (.comm under its name when EXTERNAL) */
struct pli_file *pli_file_ref(void **slot, const char *name, int attrs) {
    struct pli_file *f;
    if (*slot) return (struct pli_file *)*slot;
    f = calloc(1, sizeof(struct pli_file));
    if (!f) { fprintf(stderr, "pli: no storage for a file\n"); exit(1); }
    strncpy(f->name, name, sizeof(f->name) - 1);
    f->attrs = attrs;
    file_link(f);
    *slot = f;
    return f;
}

/* SYSPRINT or SYSIN declared with file attributes, DECLARE SYSIN FILE
 * RECORD INPUT: the run time's own file, the declaration's attributes
 * its own.  They went nowhere, and SYSIN stayed a stream file. */
struct pli_file *pli_file_std(struct pli_file *f, int attrs) {
    f->attrs = f->attrs | attrs;
    return f;
}

/* the dataset a title names (G 8.6.1.3 Step 9, the implementation's):
 * the environment's DD_<title> if it is set, else the title itself, a
 * host file.  The one place a dataset is opened: pli370's port maps a
 * title to a DD name here */
static const char *dataset_path(const char *title) {
    char env[64];
    const char *path;
    if (strlen(title) + 4 < sizeof(env)) {
        strcpy(env, "DD_");
        strcat(env, title);
        path = getenv(env);
        if (path && *path) return path;
    }
    return title;
}

static void *open_dataset(const char *title, int attrs) {
    title = dataset_path(title);
    if (attrs & F_RECORD) return fopen(title, (attrs & F_INPUT) ? "rb" : (attrs & F_UPDATE) ? "r+b" : "wb");
    return fopen(title, (attrs & F_INPUT) ? "r" : "w");
}

static int rec_load(struct pli_file *f);
static int card_load(struct pli_file *f);

/* OPEN (G 8.6.1.3): the attributes completed and checked, the dataset
 * found; 0 when it fails */
static int file_open(struct pli_file *f, int a, const char *title, int tlen, int ls, int ps) {
    char t[256];
    int n;
    if (f->open) return 1;
    a = a | f->attrs;
    /* TYPE(U) (IBM's, SC18-9977): consecutive bytes, so none of the
     * attributes of records by key or of pages.  STREAM or RECORD says
     * nothing of such a file -- no statement of either may use it */
    if (a & F_UNFORMATTED) {
        if (a & (F_PRINT | F_KEYED | F_DIRECT | F_EXCLUSIVE | F_NONPRINT)) return 0;
        if (!(a & F_STREAM)) a = a | F_RECORD;
    }
    /* Step 2: implied */
    if (a & F_EXCLUSIVE) a = a | F_RECORD | F_KEYED | F_DIRECT | F_UPDATE;    /* GC28-8201-4 */
    if (a & F_DIRECT) a = a | F_RECORD | F_KEYED;
    if (a & (F_KEYED | F_SEQUENTIAL | F_UPDATE | F_BUFFERED | F_UNBUFFERED)) a = a | F_RECORD;
    if ((a & (F_BUFFERED | F_UNBUFFERED)) && !(a & F_DIRECT)) a = a | F_SEQUENTIAL;
    if (a & (F_PRINT | F_NONPRINT)) a = a | F_STREAM | F_OUTPUT;
    /* Step 3: defaults */
    if (!(a & (F_STREAM | F_RECORD))) a = a | F_STREAM;
    if (!(a & (F_INPUT | F_OUTPUT | F_UPDATE))) a = a | F_INPUT;
    /* Step 4 */
    if ((a & F_RECORD) && !(a & (F_SEQUENTIAL | F_DIRECT))) a = a | F_SEQUENTIAL;
    if ((a & F_SEQUENTIAL) && !(a & F_UNBUFFERED)) a = a | F_BUFFERED;     /* F's default */
    /* BUFFERED and UNBUFFERED: SEQUENTIAL RECORD files' (GC28-8201-4) */
    if ((a & F_BUFFERED) && (a & F_UNBUFFERED)) return 0;
    if ((a & (F_BUFFERED | F_UNBUFFERED)) && (a & F_DIRECT)) return 0;
    /* Step 5: SYSPRINT is PRINT */
    if (f == &pli_sysprint && (a & F_STREAM) && (a & F_OUTPUT) && !(a & (F_NONPRINT | F_UNFORMATTED))) a = a | F_PRINT;
    /* Step 6 */
    if ((a & F_PRINT) && (a & F_NONPRINT)) return 0;
    /* Step 7 */
    if (((a & F_STREAM) && (a & F_RECORD)) || (!!(a & F_INPUT) + !!(a & F_OUTPUT) + !!(a & F_UPDATE)) > 1 ||
        ((a & F_DIRECT) && (a & F_SEQUENTIAL)))
        return 0;
    if ((a & F_STREAM) && (a & (F_UPDATE | F_KEYED | F_DIRECT | F_SEQUENTIAL))) return 0;
    /* Step 8: LINESIZE for stream output, PAGESIZE for PRINT */
    if (ls > 0 && !((a & F_STREAM) && (a & F_OUTPUT))) return 0;
    if (ps > 0 && !(a & F_PRINT)) return 0;
    /* the title: TITLE's, else the file's name */
    if (title) {
        n = tlen < (int)sizeof(t) - 1 ? tlen : (int)sizeof(t) - 1;
        memcpy(t, title, (size_t)n);
        t[n] = 0;
    } else strcpy(t, f->name);
    n = (int)strlen(t);
    while (n > 0 && t[n - 1] == ' ') t[--n] = 0;
    if (f == &pli_sysprint && !title) f->fp = stdout;
    else if (f == &pli_sysin && !title) f->fp = stdin;
    else {
        if (n == 0) return 0;
        f->fp = open_dataset(t, a & F_UNFORMATTED ? a | F_RECORD : a);
        if (!f->fp) return 0;
    }
    free(f->title);
    f->title = malloc(strlen(t) + 1);
    if (f->title) strcpy(f->title, t);
    if (a & F_UNFORMATTED) a = a & (F_UNFORMATTED | F_INPUT | F_OUTPUT | F_UPDATE);
    f->ulast = 0;
    f->oattrs = a;
    if (a & F_RECORD) {
        f->rds = calloc(1, sizeof(struct pli_recds));
        if (!f->rds) { fprintf(stderr, "pli: no storage for a dataset\n"); exit(1); }
        f->rpos = -1;
        f->rdirty = (a & F_OUTPUT) != 0;
        if (!(a & F_OUTPUT) && !(f->fp == stdin ? card_load(f) : rec_load(f))) {
            fclose((FILE *)f->fp);
            f->fp = NULL;
            return 0;
        }
    }
    f->open = 1;
    f->print = (a & F_PRINT) != 0;
    f->linesize = ls > 0 ? ls : 120;          /* G 1.5.2 item 44 */
    f->pagesize = ps > 0 ? ps : 60;           /* item 45 */
    f->col = 0;
    f->line = 1;
    f->page = 1;
    f->t = 1;
    f->pagetop = 0;
    f->ihave = 0;
    f->iany = 0;
    f->ipos = 0;
    f->first_comma = (a & F_STREAM) && (a & F_INPUT);    /* Step 10 */
    return 1;
}

/* the OPEN statement's single opening; UNDEFINEDFILE if it fails */
void pli_open(struct pli_file *f, int attrs, const char *title, int tlen, int ls, int ps, int line) {
    io_line = line;
    if (f->open) return;
    if (!file_open(f, attrs, title, tlen, ls, ps))
        raise_io(f, IO_UNDEFINEDFILE, 84, line, "the file cannot be opened");
}

/* CLOSE (G 8.6.2): a stream output file's last line ended */
static void rec_save(struct pli_file *f);
static void rec_free(struct pli_file *f);
static void loc_flush(struct pli_file *f);

static void evio_close(struct pli_file *f);

static void file_close(struct pli_file *f) {
    if (!f->open) return;
    evio_close(f);
    if (f->oattrs & F_RECORD) {
        loc_flush(f);
        if (f->rdirty) rec_save(f);
        rec_free(f);
    }
    if ((f->oattrs & F_STREAM) && (f->oattrs & F_OUTPUT) && f->col > 0) put_linemark(f);
    if (f->fp && f->fp != stdout && f->fp != stdin) fclose((FILE *)f->fp);
    else if (f->fp == stdout) fflush(stdout);
    f->fp = NULL;
    f->open = 0;
}

void pli_close(struct pli_file *f, int line) {
    io_line = line;
    file_close(f);
}

/* the implicit opening of GET and PUT (G 8.8.1.2 Step 3, 8.8.2.2
 * Step 3), and the attributes the statement needs (Step 4) */
static void io_begin(struct pli_file *f, int a, int line) {
    io_line = line;
    if (!f->open && !file_open(f, a, NULL, 0, -1, -1)) {
        raise_io(f, IO_UNDEFINEDFILE, 84, line, "the file cannot be opened");
        if (!f->open) pli_raise(C_ERROR, 84, line, NULL, "the file is not open after UNDEFINEDFILE");
    }
    if ((f->oattrs & a) != a)
        pli_raise(C_ERROR, a & F_INPUT ? 1001 : 1000, line, NULL,
                  a & F_INPUT ? "GET from a file not open for STREAM INPUT" : "PUT to a file not open for STREAM OUTPUT");
}

void pli_put_begin(struct pli_file *f, int line) { io_begin(f, F_STREAM | F_OUTPUT, line); io_cur = f; f->count = 0; }
void pli_get_begin(struct pli_file *f, int line) { io_begin(f, F_STREAM | F_INPUT, line); io_cur = f; f->count = 0; }

/* FILEREAD and FILEWRITE (IBM's, SC27-1460 Chapter 19): n bytes of a
 * TYPE(U) file, where it stands, to or from the storage at p; how many
 * were moved -- fewer at the file's end, where no condition is raised */
static FILE *bytes_begin(struct pli_file *f, int how, int n, int line) {
    const char *why;
    io_line = line;
    why = !f->open ? "FILEREAD or FILEWRITE of a file not open"
        : !(f->oattrs & F_UNFORMATTED) ? "FILEREAD or FILEWRITE of a file not ENVIRONMENT(TYPE(U))"
        : how == 1 && (f->oattrs & F_OUTPUT) ? "FILEREAD of a file open for OUTPUT"
        : how == 2 && (f->oattrs & F_INPUT) ? "FILEWRITE to a file open for INPUT"
        : n < 0 ? "FILEREAD or FILEWRITE of a negative number of bytes" : NULL;
    if (why) { pli_raise(C_ERROR, 3, line, NULL, why); return NULL; }
    /* UPDATE: C wants the position set between a read and a write */
    if (f->ulast && f->ulast != how) fseek((FILE *)f->fp, 0, SEEK_CUR);
    f->ulast = how;
    return (FILE *)f->fp;
}

int pli_fileread(struct pli_file *f, char *p, int n, int line) {
    FILE *fp = bytes_begin(f, 1, n, line);
    return fp ? (int)fread(p, 1, (size_t)n, fp) : 0;
}

int pli_filewrite(struct pli_file *f, const char *p, int n, int line) {
    FILE *fp = bytes_begin(f, 2, n, line);
    return fp ? (int)fwrite(p, 1, (size_t)n, fp) : 0;
}

/* COUNT(file) (PL/I (F), GC28-8201-4): the data items the last GET or
 * PUT on it transmitted -- a PUT DATA item its name and value, one */
int pli_count(struct pli_file *f) { return f->count; }

/* PAGENO, LINENO, FILEOPEN (G 9.5.4.57, .41, .30; 7.6.4.3): the file
 * open, and PRINT for the first two */
static void need_print(struct pli_file *f, int line, const char *what) {
    if (!f->open || !f->print) pli_raise(C_ERROR, 3, line, NULL, what);
}

int pli_pageno(struct pli_file *f, int line) { need_print(f, line, "PAGENO of a file not open for PRINT"); return f->page; }
int pli_lineno(struct pli_file *f, int line) { need_print(f, line, "LINENO of a file not open for PRINT"); return f->line; }
int pli_fileopen(struct pli_file *f) { return f->open != 0; }
void pli_set_pageno(struct pli_file *f, int v, int line) { need_print(f, line, "PAGENO of a file not open for PRINT"); f->page = v; }

/* the I/O statement is over */
void pli_io_end(void) {
    if (io_cur) io_cur->data = io_cur->glue = io_cur->gdata = io_cur->gcap = 0;
    io_cur = NULL;
}

/* --- stream input (8.8.1.6): symbols, a linemark between lines --- */

#define LINEMARK -2
#define ENDDATA -1

/* the one place a line is read: 0 at the dataset's end.  pli370's
 * port reads a record here */
static int get_line(struct pli_file *f) {
    size_t cap;
    ssize_t n;
    cap = (size_t)f->icap;
    n = getline(&f->ibuf, &cap, (FILE *)f->fp);
    f->icap = (int)cap;
    f->ilen = 0;
    if (n < 0) return 0;
    /* the line's end is '\n' or '\r\n'; any other '\r' is data */
    if (n > 0 && f->ibuf[n - 1] == '\n') {
        n--;
        if (n > 0 && f->ibuf[n - 1] == '\r') n--;
    }
    f->ibuf[n] = 0;
    f->ilen = (int)n;
    return 1;
}

static int in_peek(struct pli_file *f) {
    if (!f->ihave) {
        if (f->sio == 1) return ENDDATA;
        if (!get_line(f)) return ENDDATA;
        f->ihave = 1;
        f->ipos = 0;
    }
    if (f->ipos < f->ilen) return (unsigned char)f->ibuf[f->ipos];
    return f->sio == 1 ? ENDDATA : LINEMARK;
}

static void gd_rawadd(int c);
static int in_next(struct pli_file *f) {
    int c;
    c = in_peek(f);
    if (c == ENDDATA) return c;
    f->iany = 1;
    if (c == LINEMARK) { f->ihave = 0; return c; }
    f->ipos = f->ipos + 1;
    if (f->gcap) gd_rawadd(c);
    return c;
}

/* the end of the data: ENDFILE for a file, ERROR for a string (8.8.1.4.1
 * Case 1.2, 8.8.1.6 Case 1.2) */
static void end_of_data(struct pli_file *f) {
    if (f->sio == 1) pli_raise(C_ERROR, 1018, io_line, NULL, "GET STRING past the string's end");
    else raise_io(f, IO_ENDFILE, 70, io_line, NULL);
}

/* GET SKIP(n) (8.8.3.1): past n linemarks */
void pli_get_skip(struct pli_file *f, int n) {
    int c;
    if (n < 1) n = 1;
    while (n > 0) {
        c = in_next(f);
        if (c == ENDDATA) { end_of_data(f); return; }
        if (c == LINEMARK) n = n - 1;
    }
}

/* the next item of list-directed input (8.8.1.4, PARSE-LIST-INPUT):
 * 0 a null item, leaving its target as it is; 1 a quoted string; 2 a
 * bit string, as its 0s and 1s; 3 any other symbols, which are
 * assigned to the target as characters (Case 4.2); -1 the end, the
 * GET ended (ENDFILE's normal return, 8.4.1 Step 5).  The item is in
 * the file's token buffer, *s and *n */
static char *tokb;
static int tokcap;
static void tok_add(int *k, int c) {
    if (*k + 2 >= tokcap) {
        tokcap = tokcap ? tokcap * 2 : 256;
        tokb = realloc(tokb, (size_t)tokcap);
        if (!tokb) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
    }
    tokb[(*k)++] = (char)c;
}

static int is_delim(int c) { return c == ' ' || c == LINEMARK; }

static int hexval(int c) {
    static const char *dig = "0123456789ABCDEF";
    const char *p;
    c = toupper(c);
    p = strchr(dig, c);
    return p && c ? (int)(p - dig) : -1;
}

static int get_item(struct pli_file *f, char **s, int *n);

int pli_get_item(struct pli_file *f, char **s, int *n) {
    int k;
    k = get_item(f, s, n);
    if (k >= 0 && !f->gdata) f->count++;
    return k;
}

static int get_item(struct pli_file *f, char **s, int *n) {
    int c;
    int k;
    for (;;) {
        c = in_peek(f);
        while (is_delim(c)) { in_next(f); c = in_peek(f); }
        if (c == ENDDATA) {
            if (f->first_comma && f->iany && f->sio != 1) { f->first_comma = 0; *n = 0; *s = ""; return 0; }
            if (f->first_comma && f->sio == 1 && f->iany) { f->first_comma = 0; *n = 0; *s = ""; return 0; }
            end_of_data(f);
            return -1;
        }
        if (c == ',') {
            in_next(f);
            if (f->first_comma) { *n = 0; *s = ""; return 0; }
            f->first_comma = 1;
            continue;
        }
        break;
    }
    k = 0;
    if (c == '\'') {
        /* a string constant: its quotes off, '' one quote, linemarks gone */
        int kind;
        in_next(f);
        for (;;) {
            c = in_next(f);
            if (c == ENDDATA) {
                tokb[k] = 0;
                pli_raise(C_ERROR, 1018, io_line, NULL, "the end of the data inside a quoted string");
                return -1;
            }
            if (c == LINEMARK) continue;
            if (c == '\'') {
                if (in_peek(f) == '\'') { in_next(f); tok_add(&k, '\''); continue; }
                break;
            }
            tok_add(&k, c);
        }
        kind = 1;
        c = in_peek(f);
        if (c == 'B' || c == 'b') {
            /* a bit string: B, or B1 to B4 */
            int m;
            int i;
            int j;
            int bits;
            in_next(f);
            m = 1;
            c = in_peek(f);
            if (c == '1' || c == '2' || c == '3' || c == '4') { m = c == '1' ? 1 : c == '2' ? 2 : c == '3' ? 3 : 4; in_next(f); }
            bits = 0;
            {
                char *b;
                b = malloc((size_t)k * 4 + 1);
                if (!b) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
                for (i = 0; i < k; i++) {
                    int v;
                    v = hexval((unsigned char)tokb[i]);
                    if (v < 0 || v >= (1 << m)) {
                        free(b);
                        pli_raise(C_CONVERSION, 615, io_line, NULL, "a bit string with a digit its radix lacks");
                        return -1;
                    }
                    for (j = m - 1; j >= 0; j--) b[bits++] = (v >> j) & 1 ? '1' : '0';
                }
                k = 0;
                for (i = 0; i < bits; i++) tok_add(&k, b[i]);
                free(b);
            }
            kind = 2;
        }
        /* the item ends with a blank, a comma, a linemark or the end;
         * a blank or a comma goes with it, a linemark stays (G 8.8.1.4.1
         * Case 2.4), so that GET SKIP after the line's last item goes
         * to the next line, not past it */
        c = in_peek(f);
        f->first_comma = 0;
        if (c == ',') { in_next(f); f->first_comma = 1; }
        else if (c == ' ') in_next(f);
        else if (c == ';' && f->gdata) ;
        else if (c != ENDDATA) {
            /* symbols after the quote: CONVERSION of the whole item */
            while (c != ENDDATA && !is_delim(c) && c != ',' && !(c == ';' && f->gdata)) { tok_add(&k, c); in_next(f); c = in_peek(f); }
            kind = 3;
        }
        tokb[k] = 0;
        *s = tokb;
        *n = k;
        return kind;
    }
    while (c != ENDDATA && !is_delim(c) && c != ',' && !(c == ';' && f->gdata)) {
        tok_add(&k, c);
        in_next(f);
        c = in_peek(f);
    }
    f->first_comma = 0;
    if (c == ',') { in_next(f); f->first_comma = 1; }
    else if (c == ' ') in_next(f);      /* a linemark stays, as above */
    tokb[k] = 0;
    *s = tokb;
    *n = k;
    return 3;
}

/* --- GET DATA (beyond G; GC28-8201-4 "Data-Directed Input Format",
 * SC26-3114 "NAME condition") -------------------------------------
 *
 * The stream is element assignments, name = constant, separated by
 * blanks or commas, a semicolon after the last.  The run time reads a
 * name and its subscripts; the compiled code finds the element it
 * names among those the data list covers and reads its constant as
 * GET LIST reads an item.  A name it does not find -- or finds with
 * subscripts of the wrong number or outside the bounds -- is NAME's:
 * the field skipped, a comment, and on (on a string, ERROR). */
#define GD_MAXSUB 16
static char gd_name[300];
static int gd_nsub;
static int gd_subs[GD_MAXSUB];
static char *gd_field;          /* the name part, blanks and linemarks out */
static int gd_flen, gd_fcap;
static char *gd_raw;            /* DATAFIELD: the field as it was read, through its delimiter */
static int gd_rlen, gd_rcap;

static void gd_rawadd(int c) {
    if (gd_rlen + 2 >= gd_rcap) {
        gd_rcap = gd_rcap ? gd_rcap * 2 : 128;
        gd_raw = realloc(gd_raw, (size_t)gd_rcap);
        if (!gd_raw) { fprintf(stderr, "pli: no storage for GET DATA\n"); exit(1); }
    }
    gd_raw[gd_rlen++] = (char)c;
    gd_raw[gd_rlen] = 0;
}

static void gd_fadd(int c) {
    if (gd_flen + 2 >= gd_fcap) {
        gd_fcap = gd_fcap ? gd_fcap * 2 : 128;
        gd_field = realloc(gd_field, (size_t)gd_fcap);
        if (!gd_field) { fprintf(stderr, "pli: no storage for GET DATA\n"); exit(1); }
    }
    gd_field[gd_flen++] = (char)c;
}

/* the field's name part: a name, qualified, and integer subscripts */
static int gd_parse(void) {
    int i;
    int k;
    i = 0;
    k = 0;
    gd_nsub = 0;
    while (i < gd_flen && gd_field[i] != '(' && k < (int)sizeof(gd_name) - 1) {
        int c;
        c = toupper((unsigned char)gd_field[i++]);
        if (!(isalnum(c) || c == '_' || c == '.' || c == '#' || c == '@' || c == '$')) return 0;
        gd_name[k++] = (char)c;
    }
    gd_name[k] = 0;
    if (k == 0) return 0;
    if (i == gd_flen) return 1;
    i++;            /* ( */
    for (;;) {
        int neg;
        long v;
        int nd;
        neg = 0;
        if (i < gd_flen && (gd_field[i] == '+' || gd_field[i] == '-')) neg = gd_field[i++] == '-';
        v = 0;
        nd = 0;
        while (i < gd_flen && isdigit((unsigned char)gd_field[i])) {
            if (nd++ > 9) return 0;
            v = v * 10 + (gd_field[i++] - '0');
        }
        if (nd == 0 || gd_nsub >= GD_MAXSUB) return 0;
        gd_subs[gd_nsub++] = (int)(neg ? -v : v);
        if (i < gd_flen && gd_field[i] == ',') { i++; continue; }
        if (i < gd_flen && gd_field[i] == ')') { i++; break; }
        return 0;
    }
    return i == gd_flen;
}

/* NAME (or ERROR on a string): the rest of the field skipped, kept
 * as it was read through the delimiter that ends it -- a semicolon
 * too, though it is left to end the GET (PL/I (F)'s DATAFIELD) */
void pli_gd_noname(struct pli_file *f, int skipval) {
    if (skipval) {
        char *s;
        int n;
        f->gcap = 1;
        (void)pli_get_item(f, &s, &n);
        f->gcap = 0;
    }
    if (in_peek(f) == ';') gd_rawadd(';');
    if (!gd_raw) gd_rawadd(0), gd_rlen = 0;
    if (f->sio == 1) pli_raise(C_ERROR, 1018, io_line, NULL, "GET STRING DATA: a name not in the data list");
    else raise_io(f, IO_NAME, 10, io_line, gd_raw);
}

/* the next name: 1 one read (its = passed), 0 the semicolon that
 * ends the GET, 2 a field NAME has been raised for, -1 the data ended
 * (ENDFILE's normal return; the GET is over) */
static int get_data_name(struct pli_file *f);

int pli_get_data_name(struct pli_file *f) {
    int k;
    k = get_data_name(f);
    if (k == 1) f->count++;
    return k;
}

static int get_data_name(struct pli_file *f) {
    int c;
    f->gdata = 1;
    f->first_comma = 0;
    for (;;) {
        c = in_peek(f);
        if (c == ' ' || c == LINEMARK || c == ',') { in_next(f); continue; }
        break;
    }
    if (c == ENDDATA) { end_of_data(f); f->gdata = 0; return -1; }
    if (c == ';') { in_next(f); f->gdata = 0; return 0; }
    gd_flen = 0;
    gd_rlen = 0;
    f->gcap = 1;
    while (c != ENDDATA && c != '=' && c != ';') {
        if (c != ' ' && c != LINEMARK) gd_fadd(c);
        in_next(f);
        c = in_peek(f);
    }
    gd_fadd(0);
    gd_flen--;
    if (c != '=') { f->gcap = 0; pli_gd_noname(f, 0); return 2; }
    in_next(f);
    f->gcap = 0;
    if (!gd_parse()) { pli_gd_noname(f, 1); return 2; }
    return 1;
}

/* is the name read this one, with nsub subscripts */
int pli_gd_is(const char *name, int nsub) {
    return gd_nsub == nsub && strcmp(gd_name, name) == 0;
}

int pli_gd_sub(int i) { return gd_subs[i]; }

/* DATAFIELD (IBM's): the field NAME was last raised for */
char *pli_datafield(int *len) {
    *len = gd_raw ? gd_rlen : 0;
    return gd_raw ? gd_raw : "";
}

/* --- string files: GET STRING, PUT STRING (8.8.1.3, 8.8.2.3) --- */

static struct pli_file sfile_in;
static struct pli_file sfile_out;

struct pli_file *pli_sfile_in(const char *s, int n, int line) {
    struct pli_file *f;
    io_line = line;
    f = &sfile_in;
    free(f->ibuf);
    memset(f, 0, sizeof(*f));
    f->sio = 1;
    f->ibuf = malloc((size_t)(n > 0 ? n : 1));
    if (!f->ibuf) { fprintf(stderr, "pli: no storage for GET STRING\n"); exit(1); }
    memcpy(f->ibuf, s, (size_t)(n > 0 ? n : 0));
    f->ilen = n > 0 ? n : 0;
    f->icap = f->ilen;
    f->ihave = 1;
    f->iany = 1;
    f->first_comma = 1;
    f->open = 1;
    f->oattrs = F_STREAM | F_INPUT;
    f->linesize = 0x7fffffff;
    f->ntab = 0;
    return f;
}

/* PUT STRING into at most lim characters; pli_sfile_len gives them */
struct pli_file *pli_sfile_out(char *buf, int lim, int line) {
    struct pli_file *f;
    io_line = line;
    f = &sfile_out;
    memset(f, 0, sizeof(*f));
    f->sio = 2;
    f->obuf = buf;
    f->olim = lim;
    f->open = 1;
    f->oattrs = F_STREAM | F_OUTPUT;
    f->linesize = 0x7fffffff;
    f->pagesize = 0x7fffffff;
    f->ntab = 0;
    f->t = 0;
    return f;
}

int pli_sfile_len(struct pli_file *f) { return f->olen; }

/* --- SKIP, LINE, PAGE (8.8.3.1, 8.8.2.10, 8.8.2.11) --- */

void pli_put_skip(struct pli_file *f, int w) {
    int k;
    if (w == 0) {
        put_char(f, '\r');
        f->col = 0;
        return;
    }
    if (w < 0) w = 1;
    if (!f->print) {
        for (k = 0; k < w; k++) put_linemark(f);
        return;
    }
    if (f->pagesize >= f->line + w || f->line > f->pagesize) {
        for (k = 0; k < w; k++) put_linemark(f);
        return;
    }
    for (k = f->line; k <= f->pagesize; k++) put_linemark(f);
    raise_endpage(f);
}

void pli_put_page(struct pli_file *f) {
    put_pagemark(f);
}

void pli_put_line(struct pli_file *f, int w) {
    int k;
    if (f->col == 0 && f->line == w) return;
    if (f->line < w && w <= f->pagesize) {
        pli_put_skip(f, w - f->line);
        return;
    }
    if ((f->pagesize > f->line && f->line >= w) || (w > f->pagesize && f->pagesize >= f->line)) {
        for (k = f->line; k <= f->pagesize; k++) put_linemark(f);
        raise_endpage(f);
        return;
    }
    pli_put_page(f);
}

/* --- PUT LIST (8.8.2.4) --- */

static void output_tab(struct pli_file *f) {
    int i;
    int tv;
    tv = -1;
    for (i = 0; i < f->ntab; i++)
        if (f->tab[i] > f->col + 1) { tv = f->tab[i]; break; }
    if (tv < 0) return;
    while (f->col < tv - 1) out_symbol(f, ' ');
}

static void tab(struct pli_file *f, int w) {
    int i;
    int n;
    if (w == 0) return;
    n = 0;
    for (i = 0; i < f->ntab; i++)
        if (f->col < f->tab[i] - 1 && f->tab[i] - 1 < f->linesize) n = n + 1;
    if (n >= w) {
        for (i = 0; i < w; i++) output_tab(f);
        return;
    }
    pli_put_skip(f, 1);
    if (f->ntab > 0 && f->tab[0] != 1) output_tab(f);
}

/* PUT-LIST Step 3, once for the statement: no tab before its first
 * item if the column is at a tab position already; every later item
 * tabs once (Step 8). */
/* PUT-LIST Step 4: the items done, a blank after them (G 8.8.2.4) */
void pli_put_list_end(struct pli_file *f) {
    out_symbol(f, ' ');
}

/* PUT DATA (beyond G; PL/I (F), GC28-8201-4 "Data-Directed Output
 * Format"): items placed as PUT LIST's are, each NAME= and its value
 * as list-directed output writes it, a string quoted even on a PRINT
 * file; a semicolon after the last */
void pli_put_list(struct pli_file *f);
static void put_item(struct pli_file *f, const char *s, int n);
void pli_put_data(struct pli_file *f) {
    pli_put_list(f);
    f->data = 1;
}

/* the name of the next item, its subscripts nsub ints at subs */
void pli_put_data_name(struct pli_file *f, const char *name, int nsub, const int *subs) {
    char buf[600];
    int n;
    int i;
    n = snprintf(buf, sizeof(buf) - 40, "%s", name);
    if (n > (int)sizeof(buf) - 40) n = (int)sizeof(buf) - 40;
    for (i = 0; i < nsub && n < (int)sizeof(buf) - 16; i++)
        n += snprintf(buf + n, sizeof(buf) - (size_t)n, "%s%d", i ? "," : "(", subs[i]);
    if (nsub > 0) buf[n++] = ')';
    buf[n++] = '=';
    put_item(f, buf, n);
    f->glue = 1;
}

/* a numeric character (PICTURE) value: its characters, not quoted */
void pli_put_data_pic(struct pli_file *f, const char *s, int n) {
    put_item(f, s, n);
}

/* a COMPLEX value's string, written as a number is -- in PUT LIST and
 * PUT DATA alike, never quoted */
void pli_put_text(struct pli_file *f, const char *s, int n) {
    put_item(f, s, n);
}

void pli_put_data_end(struct pli_file *f) {
    out_symbol(f, ';');
    f->data = f->glue = 0;
}

void pli_put_list(struct pli_file *f) {
    int i;
    f->t = 1;
    if (!f->print) { f->t = f->col > 0; return; }
    for (i = 0; i < f->ntab; i++)
        if (f->col == f->tab[i] - 1) { f->t = 0; break; }
}

static void put_item(struct pli_file *f, const char *s, int n) {
    int i;
    if (!f->glue) f->count++;
    if (f->glue) {
        /* PUT DATA: a value right after its name's = */
        f->glue = 0;
        for (i = 0; i < n; i++) out_symbol(f, (unsigned char)s[i]);
        return;
    }
    if (f->print) tab(f, f->t);
    else if (f->t) out_symbol(f, ' ');
    f->t = 1;
    if (n > f->linesize - f->col && f->col != 0) pli_put_skip(f, 1);
    for (i = 0; i < n; i++) out_symbol(f, (unsigned char)s[i]);
}

void pli_put_char(struct pli_file *f, const char *s, int n) {
    if (n < 0) n = 0;
    if (f->print && !f->data) { put_item(f, s, n); return; }
    {
        /* a non-print file, or PUT DATA: quoted, quotes doubled */
        char *b;
        int i;
        int k;
        b = malloc((size_t)n * 2 + 3);
        k = 0;
        b[k++] = '\'';
        for (i = 0; i < n; i++) { b[k++] = s[i]; if (s[i] == '\'') b[k++] = '\''; }
        b[k++] = '\'';
        put_item(f, b, k);
        free(b);
    }
}

void pli_put_bit1(struct pli_file *f, int v) {
    char b[4];
    b[0] = '\'';
    b[1] = v ? '1' : '0';
    b[2] = '\'';
    b[3] = 'B';
    put_item(f, b, 4);
}

/* CONVERT-TO-CHARACTER of FIXED DECIMAL(p,q), p >= q >= 0 (9.6.1.5):
 * the pictures '(2)B(p)-9', '-9V.(q)9' for p = q, 'B(n)-9V.(q)9'
 * with n = p-q otherwise.  The digits drift: leading zeros blank, the
 * sign just before the first digit. */
static int fix_chars(char *buf, long long v, int p, int q) {
    char d[40];
    int nd;
    int w;
    int neg;
    unsigned long long u;
    int i;
    int k;
    int ip;    /* drifting integer positions */
    neg = v < 0;
    u = neg ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    nd = 0;
    do { d[nd++] = (char)('0' + u % 10); u = u / 10; } while (u);
    if (q < 0 || q > p) {
        /* a negative scale, or one past the precision (IBM's): the
         * digits held, then F and the scale factor, "12345F+2",
         * "123F-5", in p + 3 + its digits */
        char e[8];
        int ne;
        int t;
        t = q < 0 ? -q : q;
        ne = 0;
        do { e[ne++] = (char)('0' + t % 10); t = t / 10; } while (t);
        w = p + 3 + ne;
        for (i = 0; i < w; i++) buf[i] = ' ';
        k = w - 1;
        for (i = 0; i < ne; i++) buf[k--] = e[i];
        buf[k--] = q < 0 ? '+' : '-';
        buf[k--] = 'F';
        for (i = 0; i < nd; i++) buf[k--] = d[i];
        if (neg && k >= 0) buf[k--] = '-';
        return w;
    }
    while (nd < q + 1) d[nd++] = '0';     /* the 9 before V, and the fraction */
    if (q == 0) { w = p + 3; ip = p + 1; }
    else if (p == q) { w = q + 3; ip = 2; }
    else { w = (p - q) + 1 + 1 + 1 + q; ip = p - q + 1; }
    for (i = 0; i < w; i++) buf[i] = ' ';
    k = w - 1;
    for (i = 0; i < q; i++) buf[k--] = d[i];
    if (q > 0) buf[k--] = '.';
    for (i = q; i < nd; i++) buf[k--] = d[i];
    if (neg && k >= 0) buf[k--] = '-';
    (void)ip;
    return w;
}

void pli_fix2char(char *buf, int v, int p, int q) {
    fix_chars(buf, v, p, q);
}

void pli_put_fixed(struct pli_file *f, int v, int p, int q) {
    char b[48];
    int n;
    n = fix_chars(b, v, p, q);
    put_item(f, b, n);
}

/* --- FIXED DECIMAL ---
 *
 * A FIXED DECIMAL(p,q) variable is packed decimal, as on S/370: p/2+1
 * bytes, two digits a byte, the last byte's low half the sign (C plus,
 * D minus; F and A-F read as their usual signs).  A value is passed as
 * its address and a descriptor, p | q << 8.
 *
 * The arithmetic is on digit arrays, so that a product of two fifteen-
 * digit values, or a quotient scaled to fifteen digits (G 9.4.2.5),
 * is exact before ARITHMETIC-RESULT (G 9.2.4) cuts it to the result's
 * precision: truncated toward zero to q fraction digits, and to p
 * digits in all (the high ones lost, as S/370's AP loses them; the
 * FIXEDOVERFLOW and SIZE conditions are P4's). */

#define DEC_MAX 80

/* a decimal descriptor's scale: -128 to 127 in its second byte */
#define DQ(d) ((int)(signed char)(((d) >> 8) & 255))

typedef struct {
    int neg;
    int n;                      /* digits used */
    int q;                      /* fraction digits */
    unsigned char d[DEC_MAX];   /* d[0] the least significant */
} Dec;

static void raise_error(const char *what, int line);
static int conv_retry(const char **s, int *n, int oncode, int line);

static void dec_trim(Dec *x) {
    while (x->n > 0 && x->d[x->n - 1] == 0) x->n = x->n - 1;
    if (x->n == 0) x->neg = 0;
}

static void dec_unpack(Dec *x, const unsigned char *a, int desc) {
    int p;
    int nb;
    int i;
    int k;
    int s;
    p = desc & 255;
    nb = p / 2 + 1;
    x->q = DQ(desc);
    s = a[nb - 1] & 15;
    x->neg = s == 0xD || s == 0xB;
    k = 0;
    for (i = nb - 1; i >= 0; i--) {
        if (i != nb - 1) x->d[k++] = (unsigned char)(a[i] & 15);
        x->d[k++] = (unsigned char)(a[i] >> 4);
    }
    x->n = k < p ? k : p;
    for (i = 0; i < x->n; i++) if (x->d[i] > 9) x->d[i] = 0;
    dec_trim(x);
}

/* x to scale q: drop or add fraction digits (truncation toward 0) */
static void dec_rescale(Dec *x, int q) {
    int i;
    int s;
    if (x->q > q) {
        s = x->q - q;
        for (i = 0; i + s < x->n; i++) x->d[i] = x->d[i + s];
        x->n = x->n > s ? x->n - s : 0;
    } else if (x->q < q) {
        s = q - x->q;
        if (x->n + s > DEC_MAX) s = DEC_MAX - x->n;
        for (i = x->n - 1; i >= 0; i--) x->d[i + s] = x->d[i];
        for (i = 0; i < s; i++) x->d[i] = 0;
        if (x->n > 0) x->n = x->n + s;
    }
    x->q = q;
    dec_trim(x);
}

static void dec_pack(unsigned char *r, int desc, Dec *x) {
    int p;
    int nb;
    int i;
    int k;
    unsigned char dig[DEC_MAX];
    p = desc & 255;
    nb = p / 2 + 1;
    dec_rescale(x, DQ(desc));
    for (i = 0; i < 2 * nb; i++) dig[i] = (unsigned char)(i < x->n && i < p ? x->d[i] : 0);
    k = 0;
    for (i = nb - 1; i >= 0; i--) {
        if (i == nb - 1) {
            int nz;
            int j;
            nz = 0;
            for (j = 0; j < p && j < x->n; j++) if (x->d[j]) nz = 1;
            r[i] = (unsigned char)((dig[k++] << 4) | (x->neg && nz ? 0xD : 0xC));
        } else {
            r[i] = (unsigned char)(dig[k] | (dig[k + 1] << 4));
            k = k + 2;
        }
    }
}

static void dec_from_ll(Dec *x, long long v, int q) {
    unsigned long long u;
    x->neg = v < 0;
    u = x->neg ? (unsigned long long)(-(v + 1)) + 1 : (unsigned long long)v;
    x->n = 0;
    while (u) { x->d[x->n++] = (unsigned char)(u % 10); u = u / 10; }
    x->q = q;
}

/* the value truncated to an integer, as a long long (low digits kept) */
static long long dec_to_ll(const Dec *x, int q) {
    long long v;
    int i;
    Dec t;
    t = *x;
    dec_rescale(&t, q);
    v = 0;
    for (i = t.n - 1; i >= 0; i--) v = v * 10 + t.d[i];
    return t.neg ? -v : v;
}

static int mag_cmp(const Dec *a, const Dec *b) {
    int i;
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    for (i = a->n - 1; i >= 0; i--)
        if (a->d[i] != b->d[i]) return a->d[i] < b->d[i] ? -1 : 1;
    return 0;
}

/* a and b at one scale first */
static void dec_align(Dec *a, Dec *b) {
    int q;
    q = a->q > b->q ? a->q : b->q;
    dec_rescale(a, q);
    dec_rescale(b, q);
}

static void mag_add(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int c;
    int n;
    n = a->n > b->n ? a->n : b->n;
    c = 0;
    for (i = 0; i < n || c; i++) {
        int s;
        if (i >= DEC_MAX) break;
        s = c + (i < a->n ? a->d[i] : 0) + (i < b->n ? b->d[i] : 0);
        r->d[i] = (unsigned char)(s % 10);
        c = s / 10;
    }
    r->n = i;
}

/* |a| >= |b| */
static void mag_sub(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int c;
    c = 0;
    for (i = 0; i < a->n; i++) {
        int s;
        s = a->d[i] - c - (i < b->n ? b->d[i] : 0);
        c = s < 0;
        r->d[i] = (unsigned char)(s < 0 ? s + 10 : s);
    }
    r->n = a->n;
    dec_trim(r);
}

static void dec_addsub(Dec *r, Dec a, Dec b, int sub) {
    if (sub) b.neg = !b.neg && b.n > 0;
    dec_align(&a, &b);
    r->q = a.q;
    if (a.neg == b.neg) { mag_add(r, &a, &b); r->neg = a.neg; }
    else if (mag_cmp(&a, &b) >= 0) { mag_sub(r, &a, &b); r->neg = a.neg; }
    else { mag_sub(r, &b, &a); r->neg = b.neg; }
    dec_trim(r);
}

static void dec_mul(Dec *r, const Dec *a, const Dec *b) {
    int i;
    int j;
    int t[2 * DEC_MAX];
    int n;
    n = a->n + b->n;
    if (n > DEC_MAX) n = DEC_MAX;
    for (i = 0; i < n; i++) t[i] = 0;
    for (i = 0; i < a->n; i++)
        for (j = 0; j < b->n && i + j < n; j++) t[i + j] += a->d[i] * b->d[j];
    for (i = 0; i < n; i++) {
        if (i + 1 < n) t[i + 1] += t[i] / 10;
        r->d[i] = (unsigned char)(t[i] % 10);
    }
    r->n = n;
    r->q = a->q + b->q;
    r->neg = a->neg != b->neg;
    dec_trim(r);
}

/* the quotient's integer part, truncated, and the remainder:
 * magnitudes of integers (scales ignored) */
static void mag_divmod(Dec *quo, Dec *rem, const Dec *a, const Dec *b) {
    int i;
    Dec r;
    r.n = 0; r.neg = 0; r.q = 0;
    quo->n = a->n; quo->neg = 0; quo->q = 0;
    for (i = a->n - 1; i >= 0; i--) {
        int k;
        int dgt;
        /* r = r * 10 + a.d[i] */
        if (r.n > 0 || a->d[i]) {
            for (k = r.n; k > 0; k--) r.d[k] = r.d[k - 1];
            r.d[0] = a->d[i];
            r.n = r.n + 1;
            dec_trim(&r);
        }
        dgt = 0;
        while (mag_cmp(&r, b) >= 0) { Dec t; mag_sub(&t, &r, b); r = t; r.q = 0; dgt = dgt + 1; }
        quo->d[i] = (unsigned char)dgt;
    }
    dec_trim(quo);
    *rem = r;
}

/* a / b scaled to rq fraction digits, truncated (G 9.4.2.5) */
static void dec_div(Dec *r, Dec a, Dec b, int rq, int line) {
    int e;
    Dec rem;
    if (b.n == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
    /* value = (A / 10^qa) / (B / 10^qb); r = trunc(A * 10^(rq+qb-qa) / B) */
    e = rq + b.q - a.q;
    a.q = 0;
    b.q = 0;
    if (e >= 0) { a.q = 0; dec_rescale(&a, e); a.q = 0; }
    else { dec_rescale(&b, -e); b.q = 0; }
    mag_divmod(r, &rem, &a, &b);
    r->neg = (a.neg != b.neg) && r->n > 0;
    r->q = rq;
}

/* v = u - w*floor(u/w) (G 9.5.4.49) */
static void dec_mod(Dec *r, Dec u, Dec w, int line) {
    Dec quo;
    Dec rem;
    Dec a;
    Dec b;
    if (w.n == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
    dec_align(&u, &w);
    a = u; b = w;
    a.q = 0; b.q = 0;
    mag_divmod(&quo, &rem, &a, &b);
    rem.q = u.q;
    rem.neg = u.neg && rem.n > 0;
    /* rem has u's sign; floor wants w's */
    if (rem.n > 0 && rem.neg != w.neg) {
        Dec t;
        dec_addsub(&t, rem, w, 0);
        rem = t;
    }
    *r = rem;
}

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
#define DOP_ROUND 12   /* bd: the digit count n */
#define DOP_MOVE  13

static int dec_cmp(Dec a, Dec b) {
    int m;
    dec_align(&a, &b);
    if (a.neg != b.neg) return a.neg ? -1 : 1;
    m = mag_cmp(&a, &b);
    return a.neg ? -m : m;
}

/* r(rd) = a(ad) op b(bd); the line is the statement's, for a message */
void pli_dec(int op, unsigned char *r, int rd, const unsigned char *a, int ad,
             const unsigned char *b, int bd, int line) {
    Dec x;
    Dec y;
    Dec z;
    dec_unpack(&x, a, ad);
    if (op <= DOP_MIN) dec_unpack(&y, b, bd);
    switch (op) {
    case DOP_ADD: dec_addsub(&z, x, y, 0); break;
    case DOP_SUB: dec_addsub(&z, x, y, 1); break;
    case DOP_MUL: dec_mul(&z, &x, &y); break;
    case DOP_DIV: dec_div(&z, x, y, DQ(rd), line); break;
    case DOP_MOD: dec_mod(&z, x, y, line); break;
    case DOP_MAX: z = dec_cmp(x, y) >= 0 ? x : y; break;
    case DOP_MIN: z = dec_cmp(x, y) <= 0 ? x : y; break;
    case DOP_NEG: z = x; z.neg = !x.neg && x.n > 0; break;
    case DOP_ABS: z = x; z.neg = 0; break;
    case DOP_CEIL:
    case DOP_FLOOR:
    case DOP_TRUNC: {
        Dec t;
        int frac;
        t = x;
        dec_rescale(&t, 0);
        z = t;
        /* was anything cut off? */
        t.q = 0;
        dec_rescale(&t, x.q);
        frac = dec_cmp(t, x) != 0;
        if (frac && ((op == DOP_CEIL && !x.neg) || (op == DOP_FLOOR && x.neg))) {
            Dec one;
            dec_from_ll(&one, x.neg ? -1 : 1, 0);
            dec_addsub(&z, z, one, 0);
        }
        break;
    }
    case DOP_ROUND: {
        /* half away from zero at n fraction digits (G 9.5.4.61) */
        Dec h;
        int n;
        n = bd;
        z = x;
        if (z.q > n) {
            dec_from_ll(&h, 5, n + 1);
            h.neg = x.neg;
            dec_addsub(&z, x, h, 0);
            dec_rescale(&z, n);
        }
        break;
    }
    default:
        z = x;
        break;
    }
    if (op != DOP_MOVE) {
        /* ARITHMETIC-RESULT (G 9.4.2, Case 1.2): a result with more
         * digits than its precision holds may raise FIXEDOVERFLOW;
         * here it does, where the high digits would be lost (as on
         * S/370, where AP and MP take the decimal-overflow interrupt) */
        Dec t;
        t = z;
        dec_rescale(&t, DQ(rd));
        dec_trim(&t);
        if (t.n > (rd & 255)) pli_raise(C_FIXEDOVERFLOW, 310, line, NULL, "a decimal result past its precision");
    }
    dec_pack(r, rd, &z);
}

int pli_dec_cmp(const unsigned char *a, int ad, const unsigned char *b, int bd) {
    Dec x;
    Dec y;
    dec_unpack(&x, a, ad);
    dec_unpack(&y, b, bd);
    return dec_cmp(x, y);
}

/* CONVERT to FIXED BINARY: the fraction truncated (G 9.6.1.2) */
int pli_dec2int(const unsigned char *a, int ad) {
    Dec x;
    dec_unpack(&x, a, ad);
    return (int)dec_to_ll(&x, 0);
}

void pli_int2dec(unsigned char *r, int rd, int v) {
    Dec x;
    dec_from_ll(&x, v, 0);
    dec_pack(r, rd, &x);
}

/* IBM's FIXED BINARY(p,q), v holding the value times 2**q: to FIXED
 * DECIMAL exactly (q binary places are q decimal ones), then cut to
 * the target's scale as any fixed conversion is (G 9.6.1.2) */
void pli_bin2dec(unsigned char *r, int rd, int v, int q) {
    Dec x;
    unsigned int u;
    unsigned long long f;
    unsigned long long mask;
    unsigned char fr[32];
    int i;
    memset(&x, 0, sizeof(x));
    u = v < 0 ? 0u - (unsigned int)v : (unsigned int)v;
    if (q < 0) {
        /* a negative binary scale: the value is the word times 2**-q */
        unsigned long long w;
        w = (unsigned long long)u << -q;
        while (w) { x.d[x.n++] = (unsigned char)(w % 10); w = w / 10; }
        x.q = 0;
        x.neg = v < 0;
        dec_trim(&x);
        dec_pack(r, rd, &x);
        return;
    }
    mask = (1ull << q) - 1;
    f = u & mask;
    for (i = 0; i < q; i++) {
        f = f * 10;
        fr[i] = (unsigned char)(f >> q);
        f = f & mask;
    }
    for (i = q - 1; i >= 0; i--) x.d[x.n++] = fr[i];
    u = (unsigned int)((unsigned long long)u >> q);
    while (u) { x.d[x.n++] = (unsigned char)(u % 10); u = u / 10; }
    x.q = q;
    x.neg = v < 0;
    dec_trim(&x);
    dec_pack(r, rd, &x);
}

/* FIXED DECIMAL to IBM's FIXED BINARY(p,q): the value times 2**q,
 * truncated toward zero */
int pli_dec2bin(const unsigned char *a, int ad, int q) {
    Dec x;
    unsigned long long ip;
    unsigned long long f;
    unsigned long long pw;
    int i;
    dec_unpack(&x, a, ad);
    if (x.q < 0) dec_rescale(&x, 0);    /* a negative scale's zeros */
    ip = 0;
    for (i = x.n - 1; i >= x.q; i--) ip = ip * 10 + x.d[i];
    f = 0;
    pw = 1;
    for (i = x.q - 1; i >= 0; i--) { f = f * 10 + (i < x.n ? x.d[i] : 0); pw = pw * 10; }
    for (i = 0; i < q; i++) {
        f = f * 2;
        ip = ip * 2 + (f >= pw);
        if (f >= pw) f = f - pw;
    }
    if (q < 0) ip = ip >> -q;           /* a negative binary scale */
    return x.neg ? -(int)(unsigned int)ip : (int)(unsigned int)ip;
}

int pli_dec2char(char *buf, const unsigned char *a, int ad) {
    Dec x;
    int q;
    q = DQ(ad);
    dec_unpack(&x, a, ad);
    return fix_chars(buf, dec_to_ll(&x, q), ad & 255, q);
}

void pli_put_dec(struct pli_file *f, const unsigned char *a, int ad) {
    char b[48];
    int n;
    n = pli_dec2char(b, a, ad);
    put_item(f, b, n);
}

/* --- FLOAT ---
 *
 * FLOAT is the machine's: IEEE single for FLOAT BINARY(p <= 21) and
 * FLOAT DECIMAL(p <= 6), double past them (G 1.5.2 item 20).  The run
 * time works in double; the compiler narrows. */

double pli_dec2dbl(const unsigned char *a, int ad) {
    Dec x;
    double v;
    int i;
    dec_unpack(&x, a, ad);
    v = 0;
    for (i = x.n - 1; i >= 0; i--) v = v * 10 + x.d[i];
    for (i = 0; i < x.q; i++) v = v / 10;
    for (i = x.q; i < 0; i++) v = v * 10;
    return x.neg ? -v : v;
}

/* CONVERT to FIXED DECIMAL: truncated toward zero at rd's scale */
void pli_dbl2dec(unsigned char *r, int rd, double x) {
    char b[64];
    Dec z;
    int q;
    int i;
    int n;
    q = DQ(rd);
    /* the digits exactly enough: %.*f rounds, so one more digit,
     * then cut */
    snprintf(b, sizeof(b), "%.*f", q < 0 ? 1 : q + 1, x < 0 ? -x : x);
    n = (int)strlen(b);
    z.n = 0;
    z.neg = x < 0;
    z.q = q < 0 ? 0 : q;    /* a negative scale: cut when packed */
    for (i = n - 2; i >= 0 && z.n < DEC_MAX; i--)
        if (b[i] >= '0' && b[i] <= '9') z.d[z.n++] = (unsigned char)(b[i] - '0');
    dec_trim(&z);
    dec_pack(r, rd, &z);
}

/* CONVERT-TO-CHARACTER of FLOAT DECIMAL(p) (G 9.6.1.5 Case 2): the
 * value to p digits (9.6.1.6), then '-9V.(p-1)9' and '<E>S(k)9'.  The
 * exponent field k is two digits, three when the exponent needs it
 * (IEEE double's reach past 99; G 1.5.2 item 23). */
int pli_flt2char(char *buf, int p, double x) {
    char t[64];
    char d[32];
    char *e;
    int ex;
    int k;
    int n;
    int nd;
    if (p < 1) p = 1;
    if (p > 17) p = 17;
    /* 21 significant digits, then rounded half up at p by hand
     * (G 9.6.1.6: floor(10^(p-e)*|x| + 0.5)) -- printf would round a
     * tie to even */
    snprintf(t, sizeof(t), "%.20e", x < 0 ? -x : x);
    e = strchr(t, 'e');
    ex = e ? atoi(e + 1) : 0;
    nd = 0;
    for (k = 0; t + k < e && nd < 21; k++)
        if (t[k] >= '0' && t[k] <= '9') d[nd++] = t[k];
    if (d[p] >= '5') {
        for (k = p - 1; k >= 0; k--) {
            if (d[k] == '9') d[k] = '0';
            else { d[k] = (char)(d[k] + 1); break; }
        }
        if (k < 0) {
            /* 9.99... rounded to 10.0...: one more power of ten */
            for (k = p - 1; k > 0; k--) d[k] = d[k - 1];
            d[0] = '1';
            ex = ex + 1;
        }
    }
    if (x == 0) ex = 0;
    n = 0;
    buf[n++] = x < 0 ? '-' : ' ';
    buf[n++] = d[0];
    if (p > 1) {
        buf[n++] = '.';
        for (k = 1; k < p; k++) buf[n++] = d[k];
    }
    buf[n++] = 'E';
    buf[n++] = ex < 0 ? '-' : '+';
    if (ex < 0) ex = -ex;
    if (ex >= 100) buf[n++] = (char)('0' + ex / 100);
    buf[n++] = (char)('0' + (ex / 10) % 10);
    buf[n++] = (char)('0' + ex % 10);
    return n;
}

void pli_put_flt(struct pli_file *f, int p, double x) {
    char b[48];
    int n;
    n = pli_flt2char(b, p, x);
    put_item(f, b, n);
}

/* The mathematical built-in functions, in double.  A domain or range
 * difficulty raises ERROR (G App. C item 7). */
#define MF_SQRT  0
#define MF_EXP   1
#define MF_LOG   2
#define MF_LOG2  3
#define MF_LOG10 4
#define MF_SIN   5
#define MF_COS   6
#define MF_TAN   7
#define MF_ASIN  8
#define MF_ACOS  9
#define MF_ATAN 10
#define MF_SINH 11
#define MF_COSH 12
#define MF_TANH 13
#define MF_ATANH 14
#define MF_SIND 15
#define MF_COSD 16
#define MF_TAND 17
#define MF_ATAND 18
#define MF_ATAN2 19
#define MF_ATAND2 20
#define MF_POW  21   /* G 9.4.2.15, y not an integer */
#define MF_POWI 22   /* ... y an integer */
#define MF_ABS  23
#define MF_CEIL 24
#define MF_FLOOR 25
#define MF_TRUNC 26
#define MF_ROUND 27   /* y: the digits */
#define MF_MOD  28
#define MF_MAX  29
#define MF_MIN  30
#define MF_SIGN 31
#define MF_EXPONENT 32
#define MF_SETEXP 33
#define MF_ERF  34   /* PL/I (F)'s ERF and ERFC (GC28-8201-4) */
#define MF_ERFC 35

static const double pli_pi = 3.14159265358979323846;

/* --- COMPLEX mathematics (GC28-8201-4 Section G, Figure G-1) ------
 * z[0] + z[1]i the argument (x), z[2] + z[3]i the exponent of **; the
 * value into z[0], z[1].  Each function as the manual defines it,
 * from the real ones, principal values throughout. */
static void cx_div(double a, double b, double c, double d, double *re, double *im) {
    double den;
    den = c * c + d * d;
    *re = (a * c + b * d) / den;
    *im = (b * c - a * d) / den;
}

static void cx_log(double a, double b, double *re, double *im) {
    *re = log(hypot(a, b));
    *im = atan2(b == 0 ? 0.0 : b, a);     /* -pi < v <= pi */
}

/* ATANH(x) = LOG((1+x)/(1-x))/2 */
static void cx_atanh(double a, double b, double *re, double *im, int line) {
    double p;
    double q;
    if (b == 0 && (a == 1 || a == -1)) pli_raise(C_ERROR, 1559, line, NULL, "complex ATANH of 1 or -1, ATAN of 1I or -1I");
    cx_div(1 + a, b, 1 - a, -b, &p, &q);
    cx_log(p, q, re, im);
    *re = *re / 2;
    *im = *im / 2;
}

/* x ** n, n an integer: by squaring, the reciprocal for n < 0 */
static void cx_powi(double a, double b, long long n, double *re, double *im) {
    double rr;
    double ri;
    double t;
    unsigned long long k;
    rr = 1;
    ri = 0;
    k = n < 0 ? 0ull - (unsigned long long)n : (unsigned long long)n;
    while (k) {
        if (k & 1) { t = rr * a - ri * b; ri = rr * b + ri * a; rr = t; }
        t = a * a - b * b; b = 2 * a * b; a = t;
        k = k >> 1;
    }
    if (n < 0) cx_div(1, 0, rr, ri, &rr, &ri);
    *re = rr;
    *im = ri;
}

void pli_cmath(int fn, double *z, int line) {
    double a;
    double b;
    double re;
    double im;
    a = z[0];
    b = z[1];
    switch (fn) {
    case MF_SQRT: {
        /* w = u+vi with u > 0, or u = 0 and v >= 0 */
        double r;
        double u;
        r = hypot(a, b);
        if (r == 0) { re = 0; im = 0; break; }
        u = sqrt((r + fabs(a)) / 2);
        if (a >= 0) { re = u; im = b / (2 * u); }
        else { re = fabs(b) / (2 * u); im = b < 0 ? -u : u; }
        break;
    }
    case MF_EXP:  re = exp(a) * cos(b); im = exp(a) * sin(b); break;
    case MF_LOG:
        if (a == 0 && b == 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG of 0+0I");
        cx_log(a, b, &re, &im);
        break;
    case MF_SIN:  re = sin(a) * cosh(b); im = cos(a) * sinh(b); break;
    case MF_COS:  re = cos(a) * cosh(b); im = -sin(a) * sinh(b); break;
    case MF_TAN:  cx_div(sin(a) * cosh(b), cos(a) * sinh(b), cos(a) * cosh(b), -sin(a) * sinh(b), &re, &im); break;
    case MF_SINH: re = sinh(a) * cos(b); im = cosh(a) * sin(b); break;
    case MF_COSH: re = cosh(a) * cos(b); im = sinh(a) * sin(b); break;
    case MF_TANH: cx_div(sinh(a) * cos(b), cosh(a) * sin(b), cosh(a) * cos(b), sinh(a) * sin(b), &re, &im); break;
    case MF_ATANH: cx_atanh(a, b, &re, &im, line); break;
    case MF_ATAN: {
        /* -i * ATANH(i*x) */
        double p;
        double q;
        cx_atanh(-b, a, &p, &q, line);
        re = q;
        im = -p;
        break;
    }
    case MF_POWI: {
        /* the exponent an integer, z[2] */
        long long n;
        n = (long long)z[2];
        if (a == 0 && b == 0) {
            if (n <= 0) pli_raise(C_ERROR, 1555, line, NULL, "complex zero to a power not positive");
            re = 0; im = 0;
            break;
        }
        cx_powi(a, b, n, &re, &im);
        break;
    }
    case MF_POW: {
        /* EXP(y * LOG(x)); 0 ** y is 0 for y real and positive, else
         * ERROR */
        double c;
        double d;
        double p;
        double q;
        c = z[2];
        d = z[3];
        if (a == 0 && b == 0) {
            if (!(c > 0 && d == 0)) pli_raise(C_ERROR, 1557, line, NULL, "complex zero to a power whose real part is not positive or with an imaginary part");
            re = 0; im = 0;
            break;
        }
        cx_log(a, b, &p, &q);
        a = c * p - d * q;
        b = c * q + d * p;
        re = exp(a) * cos(b);
        im = exp(a) * sin(b);
        break;
    }
    default:
        re = a;
        im = b;
        break;
    }
    z[0] = re;
    z[1] = im;
}

double pli_math(int fn, double x, double y, int line) {
    double r;
    switch (fn) {
    case MF_SQRT:  if (x < 0) pli_raise(C_ERROR, 1501, line, NULL, "SQRT of a negative value"); return sqrt(x);
    case MF_EXP:   return exp(x);
    case MF_ERF:   return erf(x);
    case MF_ERFC:  return erfc(x);
    /* EXPONENT (G 9.5.4.29): e with 2**(e-1) <= |x| < 2**e, the
     * model's base being 2 here; as a pseudo-variable (G 7.6.4.1) the
     * fraction kept and that exponent set to y */
    case MF_EXPONENT: { int e; if (x == 0) return 0; frexp(x, &e); return e; }
    case MF_SETEXP:   { int e; double m; if (x == 0) return 0; m = frexp(x, &e); return ldexp(m, (int)y); }
    case MF_LOG:   if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG of a value not positive"); return log(x);
    case MF_LOG2:  if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG2 of a value not positive"); return log(x) / log(2.0);
    case MF_LOG10: if (x <= 0) pli_raise(C_ERROR, 1505, line, NULL, "LOG10 of a value not positive"); return log10(x);
    case MF_SIN:   return sin(x);
    case MF_COS:   return cos(x);
    case MF_TAN:   return tan(x);
    case MF_ASIN:  if (x < -1 || x > 1) pli_raise(C_ERROR, 1517, line, NULL, "ASIN outside -1 to 1"); return asin(x);
    case MF_ACOS:  if (x < -1 || x > 1) pli_raise(C_ERROR, 1517, line, NULL, "ACOS outside -1 to 1"); return acos(x);
    case MF_ATAN:  return atan(x);
    case MF_SINH:  return sinh(x);
    case MF_COSH:  return cosh(x);
    case MF_TANH:  return tanh(x);
    case MF_ATANH:
        if (x <= -1 || x >= 1) pli_raise(C_ERROR, 1515, line, NULL, "ATANH outside -1 to 1");
        return 0.5 * log((1 + x) / (1 - x));
    case MF_SIND:  return sin(x * pli_pi / 180);
    case MF_COSD:  return cos(x * pli_pi / 180);
    case MF_TAND:  return tan(x * pli_pi / 180);
    case MF_ATAND: return atan(x) * 180 / pli_pi;
    case MF_ATAN2:
        if (x == 0 && y == 0) pli_raise(C_ERROR, 1511, line, NULL, "ATAN(0,0)");
        return atan2(x, y);
    case MF_ATAND2:
        if (x == 0 && y == 0) pli_raise(C_ERROR, 1511, line, NULL, "ATAND(0,0)");
        return atan2(x, y) * 180 / pli_pi;
    case MF_POW:
        if (x < 0) pli_raise(C_ERROR, 1553, line, NULL, "a negative value to a power not an integer (G 9.4.2.15)");
        /* G 9.4.2.15 Case 2.2: a zero base is ERROR to a negative power,
         * else 0 -- 0**0 included, where C's pow gives 1 */
        if (x == 0 && y < 0) pli_raise(C_ERROR, 1553, line, NULL, "zero to a negative power (G 9.4.2.15)");
        if (x == 0) return 0;
        return pow(x, y);
    case MF_POWI:
        if (x == 0 && y < 0) pli_raise(C_ERROR, 1553, line, NULL, "zero to a negative power (G 9.4.2.15)");
        if (x == 0) return 0;
        return pow(x, y);
    case MF_ABS:   return x < 0 ? -x : x;
    case MF_CEIL:  return ceil(x);
    case MF_FLOOR: return floor(x);
    case MF_TRUNC: return x < 0 ? ceil(x) : floor(x);
    case MF_ROUND: {
        /* to y significant decimal digits */
        char b[64];
        int n;
        n = (int)y;
        if (n < 1) n = 1;
        if (n > 17) n = 17;
        snprintf(b, sizeof(b), "%.*e", n - 1, x);
        return strtod(b, NULL);
    }
    case MF_MOD:   /* u - w*floor(u/w) (G 9.5.4.49) */
        if (y == 0) pli_raise(C_ZERODIVIDE, 320, line, NULL, NULL);
        return x - y * floor(x / y);
    case MF_MAX:   return x > y ? x : y;
    case MF_MIN:   return x < y ? x : y;
    }
    r = 0;
    return r;
}

/* --- characters to arithmetic (G 9.6.1.7 Case 3, 9.6.1.8) ---
 *
 * A numeric string: blanks, an optional sign, an arithmetic constant
 * (digits, a point, an exponent), blanks; all blanks is 0.  Anything
 * else raises CONVERSION, whose standard system action (P4 adds
 * ON-units) ends the program. */

void pli_dbl2dec(unsigned char *r, int rd, double x);

/* where the last conversion failed, for ONCHAR: an index into the
 * string, -1 not known (the first character then) */
static int conv_pos = -1;

static int num_parse1(const char *s, int n, Dec *x, double *fv, int *isflt, int *at);

static int num_parse(const char *s, int n, Dec *x, double *fv, int *isflt) {
    int at;
    if (num_parse1(s, n, x, fv, isflt, &at)) return 1;
    conv_pos = at;
    return 0;
}

static int num_parse1(const char *s, int n, Dec *x, double *fv, int *isflt, int *at) {
    int i;
    int neg;
    int seen;
    int dot;
    i = 0;
    neg = 0;
    seen = 0;
    dot = 0;
    *isflt = 0;
    x->n = 0; x->q = 0; x->neg = 0;
    while (i < n && s[i] == ' ') i++;
    if (i == n) { *fv = 0; return 1; }
    if (s[i] == '+' || s[i] == '-') { neg = s[i] == '-'; i++; }
    {
        unsigned char dg[DEC_MAX];
        int nd;
        int k;
        nd = 0;
        for (; i < n; i++) {
            if (s[i] >= '0' && s[i] <= '9') {
                seen = 1;
                if (nd == 0 && s[i] == '0' && !dot) continue;   /* leading zeros */
                if (nd < DEC_MAX) dg[nd++] = (unsigned char)(s[i] - '0');
                if (dot) x->q++;
            } else if (s[i] == '.' && !dot) {
                dot = 1;
            } else break;
        }
        if (!seen) { *at = i; return 0; }
        for (k = 0; k < nd; k++) x->d[k] = dg[nd - 1 - k];
        x->n = nd;
        x->neg = neg;
        dec_trim(x);
    }
    if (i < n && (s[i] == 'E' || s[i] == 'e')) {
        int e;
        int esign;
        int edig;
        i++;
        esign = 1;
        if (i < n && (s[i] == '+' || s[i] == '-')) { esign = s[i] == '-' ? -1 : 1; i++; }
        e = 0;
        edig = 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') { e = e * 10 + (s[i] - '0'); i++; edig = 1; }
        if (!edig) { *at = i; return 0; }
        *isflt = 1;
        {
            double v;
            int k;
            v = 0;
            for (k = x->n - 1; k >= 0; k--) v = v * 10 + x->d[k];
            *fv = (neg ? -v : v) * pow(10.0, (double)(esign * e - x->q));
        }
    }
    while (i < n && s[i] == ' ') i++;
    *at = i;
    return i == n;
}

/* CONVERSION (G 9.6.1.7 Case 3.1.2): raised with ONSOURCE the string;
 * on the ON-unit's normal return, tried again with ONSOURCE as it left
 * it */
void pli_cx_split(const char *s, int n, int *part);

/* a complex constant's real part, its imaginary part a number too
 * (GC28-8201-4 Section F: characters to a real target, by way of
 * COMPLEX); 1 if so */
static int cx_real_part(const char *s, int n, Dec *x, double *fv, int *isflt) {
    int part[4];
    Dec y;
    double g;
    int isg;
    pli_cx_split(s, n, part);
    if (part[3] == 0) return 0;
    if (!num_parse(s + part[2], part[3], &y, &g, &isg)) return 0;
    if (part[1] == 0) { num_parse("0", 1, x, fv, isflt); return 1; }
    return num_parse(s + part[0], part[1], x, fv, isflt);
}

static void char_num(const char *s, int n, Dec *x, double *fv, int *isflt, int line) {
    while (!num_parse(s, n, x, fv, isflt) && !cx_real_part(s, n, x, fv, isflt))
        conv_retry(&s, &n, 612, line);
}

void pli_char2dec(unsigned char *r, int rd, const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) { pli_dbl2dec(r, rd, f); return; }
    dec_pack(r, rd, &x);
}

int pli_char2int(const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) return (int)f;
    return (int)dec_to_ll(&x, 0);
}

double pli_char2dbl(const char *s, int n, int line) {
    Dec x;
    double f;
    int isf;
    char_num(s, n, &x, &f, &isf, line);
    if (isf) return f;
    {
        double v;
        int k;
        v = 0;
        for (k = x.n - 1; k >= 0; k--) v = v * 10 + x.d[k];
        for (k = 0; k < x.q; k++) v = v / 10;
        return x.neg ? -v : v;
    }
}

/* EVERY and SOME (G 9.5.4.27, .67): every bit 1; some bit 1 */
int pli_every(const unsigned char *a, int n, int some);

/* --- BIT strings ---
 *
 * A bit string is its address and its length in bits, the first bit
 * the high-order bit of the first byte (as on S/370, and as UNSPEC
 * shows it).  Results go to a place the caller gives, its length
 * returned. */

static int bit_get(const unsigned char *a, int i) { return (a[i >> 3] >> (7 - (i & 7))) & 1; }

static void bit_set(unsigned char *a, int i, int v) {
    if (v) a[i >> 3] = (unsigned char)(a[i >> 3] | (0x80 >> (i & 7)));
    else a[i >> 3] = (unsigned char)(a[i >> 3] & ~(0x80 >> (i & 7)));
}

/* & | and exclusive or (G 9.4.2.2, .13, .17): the shorter padded with
 * zero bits on the right */
int pli_bitop(int op, unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        bit_set(r, i, op == 0 ? (x & y) : op == 1 ? (x | y) : (x ^ y));
    }
    return n;
}

void pli_bitnot(unsigned char *r, const unsigned char *a, int n) {
    int i;
    for (i = 0; i < n; i++) bit_set(r, i, !bit_get(a, i));
}

int pli_bitcat(unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl) {
    int i;
    unsigned char *t;
    /* b may be r itself in a chain: through a copy */
    t = malloc((size_t)((al + bl) / 8 + 2));
    for (i = 0; i < al; i++) bit_set(t, i, bit_get(a, i));
    for (i = 0; i < bl; i++) bit_set(t, al + i, bit_get(b, i));
    memcpy(r, t, (size_t)((al + bl + 7) / 8));
    free(t);
    return al + bl;
}

/* the shorter padded with zeros, compared from the left (G 9.4.2.6.1) */
int pli_bitcmp(const unsigned char *a, int al, const unsigned char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

/* assignment: cut, or padded with zero bits */
void pli_bitmove(unsigned char *d, int dl, const unsigned char *s, int sl) {
    int i;
    unsigned char t[512];
    unsigned char *u;
    /* the source may overlap the target: through a copy */
    u = sl / 8 + 1 <= (int)sizeof(t) ? t : malloc((size_t)(sl / 8 + 1));
    for (i = 0; i < sl; i++) bit_set(u, i, bit_get(s, i));
    for (i = 0; i < dl; i++) bit_set(d, i, i < sl ? bit_get(u, i) : 0);
    if (u != t) free(u);
}

/* SUBSTR of a bit string: n bits from bit i (from 0), to r */
void pli_bitsub(unsigned char *r, const unsigned char *a, int i, int n) {
    int k;
    for (k = 0; k < n; k++) bit_set(r, k, bit_get(a, i + k));
}

/* SUBSTR as a pseudo-variable (G 7.6.4.5): n bits of d from bit i
 * (from 0) set from s, cut or padded with zero bits */
void pli_bitput(unsigned char *d, int i, int n, const unsigned char *s, int sl) {
    int k;
    unsigned char t[512];
    unsigned char *u;
    u = sl / 8 + 1 <= (int)sizeof(t) ? t : malloc((size_t)(sl / 8 + 1));
    for (k = 0; k < sl; k++) bit_set(u, k, bit_get(s, k));
    for (k = 0; k < n; k++) bit_set(d, i + k, k < sl ? bit_get(u, k) : 0);
    if (u != t) free(u);
}

/* CONVERT-TO-ARITHMETIC of a bit string (G 9.6.1.7 Case 2): FIXED
 * BINARY, unsigned; past 32 bits the low ones */
int pli_bit2int(const unsigned char *a, int n) {
    unsigned int v;
    int i;
    v = 0;
    for (i = 0; i < n; i++) v = (v << 1) | (unsigned)bit_get(a, i);
    return (int)v;
}

/* CONVERT-TO-BIT of an integer (G 9.6.1.4 Case 1): |v| in n bits */
void pli_int2bit(unsigned char *r, int v, int n) {
    unsigned int u;
    int i;
    u = v < 0 ? 0u - (unsigned)v : (unsigned)v;
    for (i = n - 1; i >= 0; i--) { bit_set(r, i, (int)(u & 1)); u = u >> 1; }
}

/* CONVERT-TO-CHARACTER of a bit string: '0' and '1' */
void pli_bit2char(char *r, const unsigned char *a, int n) {
    int i;
    for (i = 0; i < n; i++) r[i] = bit_get(a, i) ? '1' : '0';
}

/* CONVERT-TO-BIT of characters (Case 3): 0 and 1 only, else the
 * CONVERSION condition (P4: its standard system action) */
void pli_char2bit(unsigned char *r, const char *s, int n, int line) {
    int i;
    int on;
    on = n;      /* the target's length: the original string's */
    for (;;) {
        for (i = 0; i < n; i++)
            if (s[i] != '0' && s[i] != '1') break;
        if (i == n) break;
        conv_pos = i;
        conv_retry(&s, &n, 615, line);
    }
    for (i = 0; i < on; i++) bit_set(r, i, i < n && s[i] == '1');
}

void pli_put_bits(struct pli_file *f, const unsigned char *a, int n) {
    char *b;
    int i;
    b = malloc((size_t)n + 4);
    b[0] = '\'';
    for (i = 0; i < n; i++) b[1 + i] = bit_get(a, i) ? '1' : '0';
    b[n + 1] = '\'';
    b[n + 2] = 'B';
    put_item(f, b, n + 3);
    free(b);
}

int pli_bitindex(const unsigned char *a, int al, const unsigned char *b, int bl) {
    int i;
    int k;
    if (bl <= 0 || bl > al) return 0;
    for (i = 0; i + bl <= al; i++) {
        for (k = 0; k < bl; k++) if (bit_get(a, i + k) != bit_get(b, k)) break;
        if (k == bl) return i + 1;
    }
    return 0;
}

int pli_every(const unsigned char *a, int n, int some) {
    int i;
    for (i = 0; i < n; i++)
        if (bit_get(a, i) == some) return some;
    return !some;
}

/* BOOL(x, y, z) (G 9.5.4.11): bit i is z's bit at 2*x(i) + y(i) */
int pli_bool(unsigned char *r, const unsigned char *a, int al, const unsigned char *b, int bl, int z) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        int x;
        int y;
        x = i < al ? bit_get(a, i) : 0;
        y = i < bl ? bit_get(b, i) : 0;
        bit_set(r, i, (z >> (3 - (2 * x + y))) & 1);
    }
    return n;
}

/* --- character strings --- */

/* dst(1:dlen) = src(1:slen), blank-padded or cut (G 7.x ASSIGN) */
void pli_cmove(char *dst, int dlen, const char *src, int slen) {
    if (slen > dlen) slen = dlen;
    if (slen > 0) memmove(dst, src, (size_t)slen);
    if (dlen > slen) memset(dst + slen, ' ', (size_t)(dlen - slen));
}

/* a VARYING target: its halfword length, then the characters */
void pli_vmove(char *dst, int max, const char *src, int slen) {
    unsigned short n;
    if (slen > max) slen = max;
    if (slen < 0) slen = 0;
    if (slen > 0) memmove(dst + 2, src, (size_t)slen);
    n = (unsigned short)slen;
    memcpy(dst, &n, 2);
}

int pli_cat(char *buf, const char *a, int al, const char *b, int bl) {
    if (al > 0) memmove(buf, a, (size_t)al);
    if (bl > 0) memmove(buf + al, b, (size_t)bl);
    return al + bl;
}

/* the shorter padded with blanks (G 9.4.2.6.1); the collating sequence
 * is the target's character codes */
int pli_ccmp(const char *a, int al, const char *b, int bl) {
    int n;
    int i;
    n = al > bl ? al : bl;
    for (i = 0; i < n; i++) {
        unsigned char x;
        unsigned char y;
        x = i < al ? (unsigned char)a[i] : ' ';
        y = i < bl ? (unsigned char)b[i] : ' ';
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}

int pli_index(const char *s, int sl, const char *t, int tl) {
    int i;
    if (tl <= 0 || sl <= 0 || tl > sl) return 0;
    for (i = 0; i + tl <= sl; i++)
        if (memcmp(s + i, t, (size_t)tl) == 0) return i + 1;
    return 0;
}

/* INDEX, VERIFY, SEARCH with a start (G 9.5.4.37, .83, .62; App. B.8
 * item 14): positions from 1; 0 for none */
int pli_index_from(const char *s, int sl, const char *t, int tl, int start) {
    int r;
    if (start < 1) start = 1;
    if (start > sl) return 0;
    r = pli_index(s + start - 1, sl - start + 1, t, tl);
    return r ? r + start - 1 : 0;
}

/* VERIFY (want 0): the first character not in c; SEARCH (want 1): the
 * first in c */
int pli_verify(const char *s, int sl, const char *c, int cl, int start, int want) {
    int i;
    if (start < 1) start = 1;
    for (i = start - 1; i < sl; i++)
        if ((memchr(c, s[i], (size_t)(cl > 0 ? cl : 0)) != NULL) == want) return i + 1;
    return 0;
}

int pli_tally(const char *s, int sl, const char *t, int tl) {
    int i;
    int n;
    if (sl <= 0 || tl <= 0) return 0;
    n = 0;
    for (i = 0; i + tl <= sl; i++)
        if (memcmp(s + i, t, (size_t)tl) == 0) n = n + 1;
    return n;
}

/* TRANSLATE(s, to, from) (G 9.5.4.78): each character of s found in
 * from (its first place) becomes to's character there, to padded with
 * blanks; from absent (fl < 0) is COLLATE(), every code in order */
void pli_translate(char *r, const char *s, int sl, const char *to, int tl, const char *from, int fl) {
    int i;
    for (i = 0; i < sl; i++) {
        int k;
        unsigned char c;
        c = (unsigned char)s[i];
        if (fl < 0) k = c;
        else {
            const char *p;
            p = memchr(from, c, (size_t)fl);
            k = p ? (int)(p - from) : -1;
        }
        r[i] = k < 0 ? (char)c : (k < tl ? to[k] : ' ');
    }
}

int pli_copy(char *r, const char *s, int sl, int n, int line) {
    int i;
    if (n < 0) raise_error("COPY with a negative count", line);
    for (i = 0; i < n; i++) memmove(r + i * sl, s, (size_t)sl);
    return n * sl;
}

/* REPEAT of bits: n copies of the sl bits at s */
void pli_bitrep(unsigned char *r, const unsigned char *s, int sl, int n) {
    int i;
    int j;
    int o;
    o = 0;
    for (i = 0; i < n; i++)
        for (j = 0; j < sl; j++, o++) {
            int b;
            b = (s[j >> 3] >> (7 - (j & 7))) & 1;
            if (b) r[o >> 3] = (unsigned char)(r[o >> 3] | (0x80 >> (o & 7)));
            else r[o >> 3] = (unsigned char)(r[o >> 3] & ~(0x80 >> (o & 7)));
        }
}

void pli_reverse(char *r, const char *s, int sl) {
    int i;
    char *t;
    t = malloc((size_t)sl + 1);
    for (i = 0; i < sl; i++) t[i] = s[sl - 1 - i];
    memcpy(r, t, (size_t)sl);
    free(t);
}

/* TRIM(s, la, ra) (G 9.5.4.79): leading characters in la, trailing in
 * ra, removed; the result moved to r, its length returned */
int pli_trim(char *r, const char *s, int sl, const char *la, int lal, const char *ra, int ral) {
    int b;
    int e;
    b = 0;
    e = sl;
    while (b < e && memchr(la, s[b], (size_t)lal)) b = b + 1;
    while (e > b && memchr(ra, s[e - 1], (size_t)ral)) e = e - 1;
    memmove(r, s + b, (size_t)(e - b));
    return e - b;
}

/* HIGH(n), LOW(n), COLLATE(): the collating sequence is the target's
 * codes, 0 to 255 (G 1.5.2 item 14) */
void pli_fill(char *r, int n, int c) {
    if (n > 0) memset(r, c, (size_t)n);
}

void pli_collate(char *r) {
    int i;
    for (i = 0; i < 256; i++) r[i] = (char)i;
}

/* DATE, TIME, DATETIME (G 9.5.4.20, .77, .21): yymmdd, hhmmssttt
 * (nine characters: G 1.5.2 item 12), yyyymmddhhmmssttt */
void pli_datetime(char *r, int which) {
    struct timeval tv;
    struct tm *t;
    time_t now;
    char b[32];
    gettimeofday(&tv, NULL);
    now = (time_t)tv.tv_sec;
    t = localtime(&now);
    snprintf(b, sizeof(b), "%04d%02d%02d%02d%02d%02d%03d", t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
             t->tm_hour, t->tm_min, t->tm_sec, (int)(tv.tv_usec / 1000));
    if (which == 0) memcpy(r, b + 2, 6);
    else if (which == 1) memcpy(r, b + 8, 9);
    else memcpy(r, b, 17);
}

/* --- the conditions (G 6.5) --- */

/* One stack holds the established ON-units of every active block (G
 * 6.5.2.1's established-on-unit-lists, the block-state-list's order
 * being the stack's) and a record of every interrupt in progress (its
 * ONCODE and ONSOURCE, what GET-ESTABLISHED-ONVALUE finds).  Each
 * entry has the serial of its block activation (pli_blk_enter, called
 * by a block that can establish ON-units) or of its interrupt; serials
 * grow, so the entries of an activation and of everything after it
 * are the top of the stack, and leaving it -- by its end, a RETURN, a
 * GO TO out, or a longjmp landing in an older one -- cuts the stack
 * back.  An ON-unit is called as an internal procedure, its static
 * link its only argument. */
#define K_ON 1
#define K_INT 2
#define F_SNAP 1
#define F_SYSTEM 2
typedef struct {
    int serial;
    int kind;
    int cond;
    int flags;
    int oncode;
    void *unit;
    void *link;
    char *src;          /* ONSOURCE: the string being converted */
    int srclen;
    int srcpos;         /* ONCHAR: the character of src it failed at */
    const char *onfile; /* ONFILE: the file's name, or NULL */
    char *onkey;        /* ONKEY: the key, or NULL */
    int onkeylen;
} OnEnt;
static OnEnt *on_st;
static int on_n;
static int on_cap;
static int on_serial;
static int finishing;

static void on_pop(void) {
    on_n = on_n - 1;
    free(on_st[on_n].src);
    free(on_st[on_n].onkey);
}

static int on_push(OnEnt *e) {
    if (on_n == on_cap) {
        on_cap = on_cap ? on_cap * 2 : 32;
        on_st = realloc(on_st, (size_t)on_cap * sizeof(OnEnt));
        if (!on_st) { fprintf(stderr, "pli: no storage for ON-units\n"); exit(1); }
    }
    on_st[on_n] = *e;
    on_n = on_n + 1;
    return on_n - 1;
}

int pli_blk_enter(void) {
    on_serial = on_serial + 1;
    return on_serial;
}

/* the activation ends: its entries and every later one go */
void pli_blk_exit(int serial) {
    while (on_n > 0 && on_st[on_n - 1].serial >= serial) on_pop();
}

/* a GO TO has landed in the activation: the later ones are gone */
void pli_blk_resume(int serial) {
    while (on_n > 0 && on_st[on_n - 1].serial > serial) on_pop();
}

/* ON (G 6.5.2.1): replaces the condition's ON-unit in the activation */
void pli_on(int cond, void *unit, void *link, int serial, int flags) {
    OnEnt e;
    int i;
    for (i = on_n - 1; i >= 0 && on_st[i].serial == serial; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) {
            on_st[i].unit = unit;
            on_st[i].link = link;
            on_st[i].flags = flags;
            return;
        }
    memset(&e, 0, sizeof(e));
    e.serial = serial;
    e.kind = K_ON;
    e.cond = cond;
    e.unit = unit;
    e.link = link;
    e.flags = flags;
    on_push(&e);
}

/* REVERT (G 6.5.2.2): the activation's ON-unit for it goes */
void pli_revert(int cond, int serial) {
    int i;
    for (i = on_n - 1; i >= 0 && on_st[i].serial == serial; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) {
            memmove(on_st + i, on_st + i + 1, (size_t)(on_n - i - 1) * sizeof(OnEnt));
            on_n = on_n - 1;
            return;
        }
}

/* an I/O condition is &f->cond[k] of a file f: which, or NULL */
static const char *io_names[] = { "ENDFILE", "ENDPAGE", "UNDEFINEDFILE", "TRANSMIT", "KEY", "RECORD", "BEGINPAGE", "NAME" };
static struct pli_file *io_file_of(int cond, int *k) {
    struct pli_file *f;
    for (f = pli_files; f; f = f->next)
        if ((char *)(size_t)cond >= f->cond && (char *)(size_t)cond < f->cond + 8) {
            *k = (int)((char *)(size_t)cond - f->cond);
            return f;
        }
    return NULL;
}


static const char *cond_names[] = {
    "?", "CONVERSION", "FIXEDOVERFLOW", "OVERFLOW", "SIZE", "UNDERFLOW",
    "ZERODIVIDE", "AREA", "ERROR", "FINISH", "STORAGE", "?",
    "SUBSCRIPTRANGE", "STRINGRANGE", "STRINGSIZE"
};

/* the end: every open file closed, a stream output's last line ended */
static void end_line(void) {
    struct pli_file *f;
    for (f = pli_files; f; f = f->next) file_close(f);
    fflush(stdout);
}

/* COMMENT (G 6.5.4.1): on stderr, on a line of its own; SYSPRINT is
 * the program's and is left as it is (its line not ended) */
static void comment(int cond, int oncode, int line, const char *name, const char *detail, const char *what) {
    fflush(stdout);
    if (pli_sysprint.col > 0) fputc('\n', stderr);
    {
        int k;
        struct pli_file *f;
        if (cond > C_LAST && (f = io_file_of(cond, &k)) != NULL) {
            fprintf(stderr, "pli: %s(%s) %s at line %d (ONCODE %d)", io_names[k], f->name, what, line, oncode);
            if (detail) fprintf(stderr, ": %s", detail);
            fputc('\n', stderr);
            return;
        }
    }
    if (cond > C_LAST || cond < 1 || cond == 11) fprintf(stderr, "pli: CONDITION(%s) %s at line %d (ONCODE %d)", name ? name : "?", what, line, oncode);
    else fprintf(stderr, "pli: %s %s at line %d (ONCODE %d)", cond_names[cond], what, line, oncode);
    if (detail) fprintf(stderr, ": %s", detail);
    fputc('\n', stderr);
}

/* the program ends: FINISH (once), SYSPRINT's line, the code.  The
 * FINISH of an ending by a condition has its ONCODE, as PL/I (F)'s
 * and Iron Spring's have; a normal end's is 4 */
static void terminate(int code, int line, int oncode) {
    if (!finishing) {
        finishing = 1;
        pli_raise(C_FINISH, oncode, line, NULL, NULL);
    }
    end_line();
    exit(code);
}

static int err_quiet;     /* ERROR raised by another's system action */

/* SYSTEM-ACTION (G 6.5.4) */
static void system_action(int cond, int oncode, int line, const char *name, const char *detail) {
    {
        /* the I/O conditions: ENDPAGE a new page (Case 3), BEGINPAGE
         * nothing (Case 1), the rest a comment and ERROR (Case 5) */
        int k;
        struct pli_file *f;
        if (cond > C_LAST && (f = io_file_of(cond, &k)) != NULL) {
            if (k == IO_ENDPAGE) { put_pagemark(f); return; }
            if (k == IO_BEGINPAGE) return;
            /* NAME: a comment, and the GET goes on (IBM's) */
            if (k == IO_NAME) { comment(cond, oncode, line, name, detail, "condition raised"); return; }
            comment(cond, oncode, line, name, detail, "condition raised");
            err_quiet = 1;
            pli_raise(C_ERROR, oncode, line, NULL, NULL);
            return;
        }
    }
    switch (cond) {
    case C_FINISH:
        return;
    case C_UNDERFLOW:
    case C_STRINGRANGE:     /* a comment, then the revised SUBSTR */
    case C_STRINGSIZE:      /* a comment, then the string cut */
        comment(cond, oncode, line, name, detail, "condition raised");
        return;
    case C_ERROR:
    case C_STORAGE:
        /* the implementation's (Case 4): a comment, FINISH, the end */
        if (!(cond == C_ERROR && err_quiet)) comment(cond, oncode, line, name, detail, "condition raised");
        err_quiet = 0;
        terminate(1, line, oncode);
        return;
    default:
        if (cond > C_LAST || cond < 1 || cond == 11) {
            comment(cond, oncode, line, name, detail, "condition raised");
            return;
        }
        comment(cond, oncode, line, name, detail, "condition raised");
        err_quiet = 1;
        pli_raise(C_ERROR, oncode, line, NULL, NULL);
        return;
    }
}

/* every call of an ON-unit, and only this: an internal procedure
 * whose one argument is its static link.  pli370's port replaces it
 * with a shim that gives the unit the PL/I stack's top and floor */
static void pli_call_unit(void *unit, void *link) {
    ((void (*)(void *))unit)(link);
}

/* INTERRUPT (G 6.5.3), its record left on the stack for the caller
 * (conv_retry reads ONSOURCE from it); returns the record's index */
static int interrupt(int cond, int oncode, int line, const char *name, const char *detail, const char *src, int srclen) {
    OnEnt e;
    int at;
    int i;
    memset(&e, 0, sizeof(e));
    e.serial = pli_blk_enter();
    e.kind = K_INT;
    e.cond = cond;
    e.oncode = oncode;
    {
        int k;
        struct pli_file *f;
        f = cond > C_LAST ? io_file_of(cond, &k) : NULL;
        if (f) e.onfile = f->name;
        else if (cond == C_CONVERSION && io_cur) e.onfile = io_cur->name;
        if (f && onkey_s) {
            e.onkey = malloc((size_t)onkey_n + 1);
            if (e.onkey) { memcpy(e.onkey, onkey_s, (size_t)onkey_n); e.onkeylen = onkey_n; }
        }
    }
    if (src) {
        e.src = malloc((size_t)(srclen > 0 ? srclen : 1));
        if (!e.src) { fprintf(stderr, "pli: no storage for ONSOURCE\n"); exit(1); }
        memcpy(e.src, src, (size_t)srclen);
        e.srclen = srclen;
        e.srcpos = conv_pos >= 0 && conv_pos < srclen ? conv_pos : 0;
    }
    conv_pos = -1;
    at = on_push(&e);
    for (i = at - 1; i >= 0; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) break;
    if (i >= 0 && (on_st[i].flags & F_SNAP)) comment(cond, oncode, line, name, detail, "SNAP");
    if (i >= 0 && !(on_st[i].flags & F_SYSTEM)) {
        if (cond != C_ERROR) err_quiet = 0;
        pli_call_unit(on_st[i].unit, on_st[i].link);
        /* a normal return (Step 4) */
        if (cond == C_ERROR || cond == C_FIXEDOVERFLOW || cond == C_OVERFLOW || cond == C_SIZE ||
            cond == C_ZERODIVIDE) {
            comment(cond, oncode, line, name, detail, "ON-unit returned normally (G 6.5.3 Step 4)");
            terminate(1, line, oncode);
        }
        /* SUBSCRIPTRANGE's normal return raises ERROR (IBM: the
         * reference is undefined) */
        if (cond == C_SUBSCRIPTRANGE) {
            comment(cond, oncode, line, name, detail, "ON-unit returned normally");
            err_quiet = 1;
            pli_raise(C_ERROR, oncode, line, NULL, NULL);
        }
    } else system_action(cond, oncode, line, name, detail);
    return at;
}

/* CHECK (PL/I (F)'s, GC28-8201-4 Section H): raised for a name, cond
 * its word (the compiler's), oncode 510 for a label or an entry, 511
 * for a variable.  An established ON-unit is called; 1 if there is
 * none (or SYSTEM), and the compiled code then takes the standard
 * action -- the name, and a variable's value data-directed, on
 * SYSPRINT (pli_check_name, pli_check_data) */
int pli_check(int cond, int oncode, int line) {
    OnEnt e;
    int at;
    int i;
    int std;
    memset(&e, 0, sizeof(e));
    e.serial = pli_blk_enter();
    e.kind = K_INT;
    e.cond = cond;
    e.oncode = oncode;
    at = on_push(&e);
    for (i = at - 1; i >= 0; i--)
        if (on_st[i].kind == K_ON && on_st[i].cond == cond) break;
    std = 1;
    if (i >= 0 && (on_st[i].flags & F_SNAP)) {
        fflush(stdout);
        if (pli_sysprint.col > 0) fputc('\n', stderr);
        fprintf(stderr, "pli: CHECK SNAP at line %d (ONCODE %d)\n", line, oncode);
    }
    if (i >= 0 && !(on_st[i].flags & F_SYSTEM)) {
        pli_call_unit(on_st[i].unit, on_st[i].link);
        std = 0;
    }
    while (on_n > at) on_pop();
    return std;
}

/* GET DATA's names read, in the order read, for CHECK after the
 * statement: the compiled code notes each (its number in the list) and
 * takes them all at the end, a count then the numbers, to free */
static int *chkq;
static int chkq_n;
static int chkq_cap;

void pli_chk_note(int k) {
    if (chkq_n == chkq_cap) {
        chkq_cap = chkq_cap ? chkq_cap * 2 : 16;
        chkq = realloc(chkq, (size_t)chkq_cap * sizeof(int));
        if (!chkq) { fprintf(stderr, "pli: no storage for CHECK\n"); exit(1); }
    }
    chkq[chkq_n++] = k;
}

int *pli_chk_take(void) {
    int *r;
    r = malloc((size_t)(chkq_n + 1) * sizeof(int));
    if (!r) { fprintf(stderr, "pli: no storage for CHECK\n"); exit(1); }
    r[0] = chkq_n;
    if (chkq_n) memcpy(r + 1, chkq, (size_t)chkq_n * sizeof(int));
    chkq_n = 0;
    return r;
}

/* the standard action's line: SYSPRINT's current line ended, a blank
 * line, then what is printed, on a line of its own, as PL/I (F) puts
 * it (the next PUT SKIP leaves a blank line after it) */
static void out_str(struct pli_file *f, const char *s, int n);

static void check_line(struct pli_file *f, int line) {
    pli_put_begin(f, line);
    if (f->col > 0) pli_put_skip(f, 1);
    pli_put_skip(f, 1);
}

void pli_check_name(const char *name, int line) {
    struct pli_file *f;
    f = &pli_sysprint;
    check_line(f, line);
    out_str(f, name, (int)strlen(name));
    pli_put_skip(f, 1);
    pli_io_end();
}

struct pli_file *pli_check_data(int line) {
    struct pli_file *f;
    f = &pli_sysprint;
    check_line(f, line);
    pli_put_data(f);
    return f;
}

void pli_check_data_end(struct pli_file *f) {
    pli_put_data_end(f);
    pli_put_skip(f, 1);
    pli_io_end();
}

/* RAISE-CONDITION (G 6.5.1.1): the one way a condition is raised --
 * by SIGNAL, by a check the compiler emits, by the run time, or (on
 * S/370) by a program interrupt */
void pli_raise(int cond, int oncode, int line, const char *name, const char *detail) {
    int at;
    at = interrupt(cond, oncode, line, name, detail, NULL, 0);
    while (on_n > at) on_pop();
}

/* SIGNAL (G 6.5.1.3): enablement is the compiler's to decide */
/* an I/O condition, of file f (8.4.1) */
static void evio_note(struct pli_file *f, int k, int oncode, int line, const char *detail);
static int evio_defers(struct pli_file *f, int k);

static void raise_io(struct pli_file *f, int k, int oncode, int line, const char *detail) {
    if (evio_defers(f, k)) { evio_note(f, k, oncode, line, detail); return; }
    pli_raise((int)(size_t)&f->cond[k], oncode, line, f->name, detail);
}

/* --- events (IBM's: GC28-8201-4 Chapters 10 and 15) ----------------
 * An event is a word, an MVS ECB: EV_DONE its completion value, the
 * low 16 bits its status (FIXED BINARY(15)); EV_ACTIVE marks one an
 * input/output statement's EVENT option has named and no WAIT has
 * completed yet -- the run time's own bit, which MVS's POST, writing
 * the whole word, clears.  0 is incomplete and normal.
 *
 * SLOW-32 does each input/output statement at once.  With EVENT, the
 * conditions it raises -- ENDFILE, KEY, RECORD, TRANSMIT -- are kept,
 * not raised: the WAIT for the event raises them (F: "no I/O
 * interrupt ... will take place until the WAIT statement is
 * executed"), the event complete with status 0 while their ON-units
 * run and 1 after, as PL/I (F) does on TK5. */
#define EV_DONE 0x40000000
#define EV_ACTIVE 0x20000000

struct pli_evcond {
    int k;
    int oncode;
    int line;
    char *detail;
    char *key;
    int klen;
};

struct pli_evio {
    int *e;                     /* its event */
    int mark;                   /* named by the WAIT running */
    struct pli_file *f;
    struct pli_evcond c[8];
    int n;
    struct pli_evio *next;
};

static struct pli_evio *evio_all;     /* those no WAIT has taken */
static struct pli_evio *evio_cur;     /* the statement running's */

static int evio_defers(struct pli_file *f, int k) {
    return evio_cur && evio_cur->f == f &&
           (k == IO_ENDFILE || k == IO_KEY || k == IO_RECORD || k == IO_TRANSMIT);
}

static char *evio_dup(const char *s, int n) {
    char *r;
    r = malloc((size_t)n + 1);
    if (!r) { fprintf(stderr, "pli: no storage for an EVENT\n"); exit(1); }
    memcpy(r, s, (size_t)n);
    r[n] = 0;
    return r;
}

static void evio_note(struct pli_file *f, int k, int oncode, int line, const char *detail) {
    struct pli_evcond *c;
    (void)f;
    if (evio_cur->n >= 8) return;
    c = &evio_cur->c[evio_cur->n++];
    c->k = k;
    c->oncode = oncode;
    c->line = line;
    c->detail = detail ? evio_dup(detail, (int)strlen(detail)) : NULL;
    c->key = onkey_s ? evio_dup(onkey_s, onkey_n) : NULL;
    c->klen = onkey_s ? onkey_n : 0;
}

/* READ, WRITE, REWRITE, DELETE ... EVENT(e), after the implicit
 * opening: an UNBUFFERED or DIRECT file's (else ERROR, ONCODE 1009, as
 * F has it); e not active (else ERROR, 1015) */
void pli_io_event(struct pli_file *f, int *e, int line) {
    struct pli_evio *v;
    evio_cur = NULL;
    if (!f->open || !(f->oattrs & (F_UNBUFFERED | F_DIRECT))) {
        pli_raise(C_ERROR, 1009, line, NULL, "EVENT on a file neither UNBUFFERED nor DIRECT");
        return;
    }
    if (*e & EV_ACTIVE) {
        pli_raise(C_ERROR, 1015, line, NULL, "the EVENT variable is already in use");
        return;
    }
    v = calloc(1, sizeof(*v));
    if (!v) { fprintf(stderr, "pli: no storage for an EVENT\n"); exit(1); }
    v->e = e;
    v->f = f;
    v->next = evio_all;
    evio_all = v;
    *e = EV_ACTIVE;
    evio_cur = v;
}

void pli_io_event_end(void) {
    evio_cur = NULL;
}

/* WAIT: the input/output events among those it names completed, the
 * conditions their statements raised raised now -- in the order the
 * statements ran, not the order the WAIT names them (F: "does not
 * depend on the order in which the event names appear").  The WAIT
 * marks each (pli_wait_mark), then takes them (pli_wait_io) */
void pli_wait_mark(int *e) {
    struct pli_evio *v;
    if (!(*e & EV_ACTIVE)) return;
    for (v = evio_all; v; v = v->next)
        if (v->e == e) v->mark = 1;
}

void pli_wait_io(void) {
    for (;;) {
        struct pli_evio **pp;
        struct pli_evio **old;
        struct pli_evio *v;
        int i;
        old = NULL;
        for (pp = &evio_all; *pp; pp = &(*pp)->next)      /* newest first: the last marked is the oldest */
            if ((*pp)->mark) old = pp;
        if (!old) return;
        v = *old;
        *old = v->next;
        *v->e = EV_DONE;
        for (i = 0; i < v->n; i++) {
            struct pli_evcond *c;
            c = &v->c[i];
            onkey_s = c->key;
            onkey_n = c->klen;
            pli_raise((int)(size_t)&v->f->cond[c->k], c->oncode, c->line, v->f->name, c->detail);
            onkey_s = NULL;
        }
        if (v->n) *v->e = (*v->e & ~0xFFFF) | 1;      /* abnormal, after the ON-units */
        for (i = 0; i < v->n; i++) { free(v->c[i].detail); free(v->c[i].key); }
        free(v);
    }
}

/* the file closes: its events with it (F's rule g), complete */
static void evio_close(struct pli_file *f) {
    struct pli_evio **pp;
    pp = &evio_all;
    while (*pp) {
        struct pli_evio *v;
        v = *pp;
        if (v->f == f) {
            int i;
            *pp = v->next;
            *v->e = EV_DONE | (v->n ? 1 : 0);
            for (i = 0; i < v->n; i++) { free(v->c[i].detail); free(v->c[i].key); }
            free(v);
        } else pp = &v->next;
    }
}

/* WAIT on SLOW-32, which runs one task: after the input/output events
 * have been taken, done of the n events are complete; fewer than need
 * (n when need < 0 or more than n), and nothing will complete the rest
 * -- F's ERROR, ONCODE 3900, an attempt to wait on an inactive and
 * incomplete event */
void pli_wait_check(int done, int need, int n, int line) {
    if (need < 0 || need > n) need = n;
    if (done < need)
        pli_raise(C_ERROR, 3900, line, NULL, "WAIT on an inactive and incomplete event: nothing will complete it");
}

int pli_ev_completion(int *e) { return (*e & EV_DONE) != 0; }
int pli_ev_status(int *e) { return (short)(*e & 0xFFFF); }

/* COMPLETION(e) = b: not of an active event (ERROR, 3904) */
void pli_ev_set_completion(int *e, int b, int line) {
    if (*e & EV_ACTIVE) { pli_raise(C_ERROR, 3904, line, NULL, "COMPLETION of an active EVENT"); return; }
    *e = (*e & ~EV_DONE) | (b ? EV_DONE : 0);
}

void pli_ev_set_status(int *e, int v) {
    *e = (*e & ~0xFFFF) | (v & 0xFFFF);
}

/* e = x: both values; not to an active event (ERROR, 3906) */
void pli_ev_assign(int *e, int *x, int line) {
    if (*e & EV_ACTIVE) { pli_raise(C_ERROR, 3906, line, NULL, "assignment to an active EVENT"); return; }
    *e = *x & (EV_DONE | 0xFFFF);
}

/* DISPLAY ... REPLY(c) EVENT(e): the reply read at once here, so the
 * event complete when the statement ends; e not active (1015) */
int pli_display_event(int *e, int line) {
    if (*e & EV_ACTIVE) { pli_raise(C_ERROR, 1015, line, NULL, "the EVENT variable is already in use"); return 0; }
    *e = 0;
    return 1;
}

void pli_display_event_end(int *e) {
    *e = EV_DONE;
}

/* the condition of ENDFILE(F) and the rest, for ON, SIGNAL, REVERT */
int pli_iocond(struct pli_file *f, int k) {
    return (int)(size_t)&f->cond[k];
}

int pli_onfile_len(void);
char *pli_onfile(int *len) {
    int i;
    for (i = on_n - 1; i >= 0; i--)
        if (on_st[i].kind == K_INT) {
            if (!on_st[i].onfile) break;
            *len = (int)strlen(on_st[i].onfile);
            return (char *)on_st[i].onfile;
        }
    *len = 0;
    return "";
}

/* characters to COMPLEX (GC28-8201-4 Section F): a real constant, an
 * imaginary one, or the two joined by a sign, blanks around it --
 * 1.5, 2I, -1.5E+2-2.0I.  The real and imaginary parts' strings into
 * part[0..3] (each an offset and a length: none for a missing part,
 * which is 0); their conversion raises CONVERSION if either is not a
 * number.  The split is at the last sign that neither begins the
 * string nor follows an exponent's E, the imaginary part's I gone. */
void pli_cx_split(const char *s, int n, int *part) {
    int a;
    int b;
    int i;
    int k;
    a = 0;
    b = n;
    while (a < b && s[a] == ' ') a++;
    while (b > a && s[b - 1] == ' ') b--;
    if (b > a && (s[b - 1] == 'I' || s[b - 1] == 'i')) {
        k = a;
        for (i = b - 2; i > a; i--)
            if ((s[i] == '+' || s[i] == '-') && s[i - 1] != 'E' && s[i - 1] != 'e') { k = i; break; }
        part[0] = a; part[1] = k - a;
        part[2] = k; part[3] = b - 1 - k;
        return;
    }
    part[0] = a; part[1] = b - a;
    part[2] = 0; part[3] = 0;
}

/* COMPLEX to characters (GC28-8201-4 Section F): the real part's
 * string as it is, the imaginary part's without its blanks and always
 * signed, and I, then the blanks taken from the imaginary part -- the
 * two parts' lengths and one, as F has it; the length */
int pli_cx_char(char *buf, const char *a, int na, const char *b, int nb) {
    int n;
    int full;
    full = na + nb + 1;
    memcpy(buf, a, (size_t)na);
    n = na;
    while (nb > 0 && *b == ' ') { b++; nb--; }
    if (nb > 0 && *b != '-' && *b != '+') buf[n++] = '+';
    memcpy(buf + n, b, (size_t)nb);
    n = n + nb;
    buf[n++] = 'I';
    while (n < full) buf[n++] = ' ';
    return n;
}

/* DISPLAY (GC28-8201-4 Section J): the message to the operator, F's
 * 72 characters at most; none is ERROR, ONCODE 1005.  The operator is
 * stderr here (on S/370 PLIRT's are WTO and WTOR). */
void pli_display(const char *s, int n, int line) {
    if (n <= 0) { pli_raise(C_ERROR, 1005, line, NULL, "DISPLAY's message is empty"); return; }
    if (n > 72) n = 72;
    fflush(stdout);
    fwrite(s, 1, (size_t)n, stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

/* DISPLAY ... REPLY: the answer is stdin's next line, at most F's 126
 * characters and rmax, into reply blank-padded to rmax; its length
 * the value (a VARYING target's) */
int pli_display_reply(const char *s, int n, char *reply, int rmax, int line) {
    int c;
    int k;
    int i;
    pli_display(s, n, line);
    k = 0;
    while ((c = getc(stdin)) != EOF && c != '\n')
        if (k < rmax && k < 126) reply[k++] = (char)c;
    if (k > 0 && reply[k - 1] == '\r') k = k - 1;
    for (i = k; i < rmax; i++) reply[i] = ' ';
    return k;
}

void pli_signal(int cond, int line, const char *name) {
    static const int codes[] = { 500, 600, 310, 300, 340, 330, 320, 362, 9, 4, 454, 500, 520, 350, 150 };
    static const int iocodes[] = { 70, 90, 80, 40, 50, 20, 91, 10 };
    {
        int k;
        if (cond > C_LAST && io_file_of(cond, &k)) { pli_raise(cond, iocodes[k], line, NULL, NULL); return; }
    }
    if (cond == C_CONVERSION) {
        int at;
        at = interrupt(cond, 600, line, name, NULL, "", 0);
        while (on_n > at) on_pop();
        return;
    }
    pli_raise(cond, cond >= 1 && cond <= C_LAST && cond != 11 ? codes[cond] : 500, line, name, NULL);
}

/* STRINGRANGE (beyond G): SUBSTR(s, i[, j]) of a string k long with
 * arguments outside it raises the condition; the start comes back,
 * the length in *np, forced within the limits as IBM gives them for a
 * normal return: m = MAX(i,1), n = MAX(0, MIN(j+MIN(i,1)-1, k-m+1)),
 * or k-m+1 without j (k the length before the ON-unit here) */
int pli_strg(int i, int j, int k, int hasj, int *np, int line) {
    int m;
    int n;
    if (i >= 1 && j >= 0 && i - 1 <= k - j) { *np = j; return i; }
    pli_raise(C_STRINGRANGE, 350, line, NULL, "SUBSTR outside its string");
    m = i > 1 ? i : 1;
    if (i > k) { *np = 0; return m; }
    if (hasj) {
        n = j + (i < 1 ? i : 1) - 1;
        if (n > k - m + 1) n = k - m + 1;
    } else n = k - m + 1;
    *np = n > 0 ? n : 0;
    return m;
}

/* CONVERSION with the string: on a normal return, *s and *n are the
 * ONSOURCE the ON-unit left, to try again (G 9.6.1.7 Case 3.1.2); left
 * as it was, it would fail forever: ERROR, PL/I (F)'s 3799 */
static int conv_retry(const char **s, int *n, int oncode, int line) {
    static char *buf;
    char *nb;
    int at;
    at = interrupt(C_CONVERSION, oncode, line, NULL, "a character string that is not a number", *s, *n);
    nb = malloc((size_t)(on_st[at].srclen > 0 ? on_st[at].srclen : 1));
    if (!nb) { fprintf(stderr, "pli: no storage for ONSOURCE\n"); exit(1); }
    memcpy(nb, on_st[at].src, (size_t)on_st[at].srclen);
    if (on_st[at].srclen == *n && memcmp(nb, *s, (size_t)*n) == 0) {
        free(nb);
        pli_raise(C_ERROR, 3799, line, NULL, "the ON-unit for CONVERSION returned with ONSOURCE as it was");
        while (on_n > at) on_pop();
        return 0;
    }
    *n = on_st[at].srclen;
    while (on_n > at) on_pop();
    free(buf);
    buf = nb;
    *s = buf;
    return 1;
}

/* a float result past the largest finite value (OVERFLOW) or below
 * the smallest normal one (UNDERFLOW, the value then 0): G 9.4.2
 * ARITHMETIC-RESULT, the compiler's test having found it so */
void pli_fltchk(void *p, int isd, int line) {
    double v;
    float f;
    if (isd) memcpy(&v, p, 8);
    else { memcpy(&f, p, 4); v = f; }
    if (v != v || v > (isd ? 1.7976931348623157e308 : 3.4028234663852886e38) ||
        v < -(isd ? 1.7976931348623157e308 : 3.4028234663852886e38)) {
        pli_raise(C_OVERFLOW, 300, line, NULL, NULL);
        return;
    }
    pli_raise(C_UNDERFLOW, 330, line, NULL, NULL);
    if (isd) { v = 0; memcpy(p, &v, 8); }
    else { f = 0; memcpy(p, &f, 4); }
}

/* SIZE (G 9.6.1.2 Step 4) where it is enabled: a value with more
 * integer digits than a FIXED DECIMAL(p,q) target holds, p-q */
static void size_check(Dec *x, int td, int line) {
    int p;
    int q;
    int ip;
    p = td & 255;
    q = DQ(td);
    ip = x->n - x->q;      /* x's integer digits, leading zeros trimmed */
    if (ip > p - q) pli_raise(C_SIZE, 340, line, NULL, NULL);
}

void pli_size_dec(const unsigned char *a, int ad, int td, int line) {
    Dec x;
    dec_unpack(&x, a, ad);
    size_check(&x, td, line);
}

void pli_size_int(int v, int td, int line) {
    Dec x;
    unsigned int u;
    memset(&x, 0, sizeof(x));
    u = v < 0 ? 0u - (unsigned int)v : (unsigned int)v;
    while (u) { x.d[x.n++] = (unsigned char)(u % 10); u = u / 10; }
    size_check(&x, td, line);
}

/* the condition built-ins (G 9.5.4.53-56): the interrupt in progress */
static OnEnt *on_current(void) {
    int i;
    for (i = on_n - 1; i >= 0; i--)
        if (on_st[i].kind == K_INT) return &on_st[i];
    return NULL;
}

int pli_oncode(void) {
    OnEnt *e;
    e = on_current();
    return e ? e->oncode : 0;
}

char *pli_onsource(int *len) {
    OnEnt *e;
    e = on_current();
    if (!e || !e->src) { *len = 0; return ""; }
    *len = e->srclen;
    return e->src;
}

/* PL/I (F)'s ONCHAR: the character the conversion failed at, a blank
 * outside a CONVERSION ON-unit (or of a null ONSOURCE) */
char *pli_onchar(int *len) {
    OnEnt *e;
    e = on_current();
    *len = 1;
    if (!e || !e->src || e->srclen <= 0) return " ";
    return e->src + e->srcpos;
}

/* ONCHAR as a pseudo-variable: that character replaced by the value's
 * first (a blank for a null string) */
void pli_onchar_set(const char *s, int n, int line) {
    OnEnt *e;
    e = on_current();
    if (!e || !e->src) {
        pli_raise(C_ERROR, 3798, line, NULL, "ONCHAR assigned outside an ON-unit for CONVERSION");
        return;
    }
    if (e->srclen > 0) e->src[e->srcpos] = n > 0 ? s[0] : ' ';
}

/* ONSOURCE as a pseudo-variable (G 7.6.4.2): to its length */
void pli_onsource_set(const char *s, int n, int line) {
    OnEnt *e;
    int k;
    e = on_current();
    if (!e || !e->src) {
        pli_raise(C_ERROR, 3798, line, NULL, "ONSOURCE assigned outside an ON-unit for CONVERSION");
        return;
    }
    for (k = 0; k < e->srclen; k++) e->src[k] = k < n ? s[k] : ' ';
}

/* --- the program --- */

void pli_start(void) {
    strcpy(pli_sysprint.name, "SYSPRINT");
    strcpy(pli_sysin.name, "SYSIN");
    file_link(&pli_sysin);
    file_link(&pli_sysprint);
}

/* A main procedure's parameter, IBM's PARM: the program's arguments,
 * argv[0] its name and not one of them, joined by single blanks, as a
 * CHARACTER VARYING of at most max characters (max < 0, a (*) parameter:
 * as many as there are), past 32,767 cut.  Its storage is the
 * parameter's, max characters of room. */
static int main_parm_len;
void *pli_main_parm(int argc, char **argv, int max) {
    int n;
    int i;
    int room;
    char *v;
    n = 0;
    for (i = 1; i < argc; i++) n = n + (i > 1) + (int)strlen(argv[i]);
    if (n > 32767) n = 32767;
    if (max >= 0 && n > max) n = max;
    room = max >= 0 ? max : n;
    v = calloc(1, (size_t)room + 2);
    if (!v) pli_raise(C_STORAGE, 454, 0, NULL, NULL);
    main_parm_len = 0;
    for (i = 1; i < argc && main_parm_len < n; i++) {
        int k;
        if (i > 1) v[2 + main_parm_len++] = ' ';
        for (k = 0; argv[i][k] && main_parm_len < n; k++) v[2 + main_parm_len++] = argv[i][k];
    }
    *(short *)v = (short)main_parm_len;
    return v;
}

/* a (*) parameter's maximum length: the arguments' */
int pli_main_parm_len(void) { return main_parm_len; }

/* the end of the program: SYSPRINT's last line ended */
void pli_finish(void) {
    end_line();
}

/* the main procedure's END or RETURN: FINISH, while it is active
 * (G 6.4.10 Step 1.1, 6.4.11 Step 1.1.2) */
void pli_end_main(int line) {
    if (!finishing) {
        finishing = 1;
        pli_raise(C_FINISH, 4, line, NULL, NULL);
    }
}

/* IBM's return code, beyond G: PLIRETC sets it, PLIRETV reads it, and
 * the program's END, RETURN or STOP makes it the exit status (an end
 * by a condition has its own) */
static int pli_rc;

void pli_retc(int n) { pli_rc = n; }

int pli_retv(void) { return pli_rc; }

/* --- dumps and checkpoints (PL/I (F)'s IHEDUMC/J/P/T, IHECKPS/T and
 * IHEREST/N, GC28-6594 Chapter 14; IBM's later PLIDUMP, PLICKPT,
 * PLIREST and PLICANC).  SLOW-32 has no storage dump that means
 * anything and no checkpoint or restart: a dump is what the run time
 * knows -- where it was taken, the ON-units established, the files
 * open -- on the PL1DUMP data set (PLIDUMP's on PLIDUMP); a checkpoint
 * is not taken, with the code PL/I (F) returns when its data set's DD
 * is missing; a restart ends the program as F's does when none can be
 * made (U4092) --------------------------------------------------- */

/* the program ends abnormally, as by an ABEND: no FINISH */
static void pli_abend(const char *what, int line) {
    fflush(stdout);
    if (pli_sysprint.col > 0) fputc('\n', stderr);
    fprintf(stderr, "pli: %s at line %d\n", what, line);
    end_line();
    exit(1);
}

static int dump_used[2];

/* kind: 1-4 IHEDUMC, J, P, T; 5 PLIDUMP, with its options and title;
 * n the IHEDUMx argument, -1 if none.  The data set is opened anew for
 * each dump and closed after it, so that a dump is all there however
 * the program ends (and a record system writes its last block) */
void pli_dump(int nkind, int n, const char *opt, int olen, const char *title, int tlen, int line) {
    static const char *names[] = { "", "IHEDUMC", "IHEDUMJ", "IHEDUMP", "IHEDUMT", "PLIDUMP" };
    int kind;
    FILE *fp;
    int trace;
    int files;
    int stop;
    int i;
    struct pli_file *f;
    const char *dd;
    if (nkind < 1 || nkind > 5) nkind = 1;
    kind = "?CJPTD"[nkind];
    trace = 1;
    files = 1;
    stop = kind == 'P' || kind == 'T';
    if (kind == 'D') {
        /* left to right, the rightmost of a contradiction taken; what
         * else is there ignored */
        for (i = 0; i < olen; i++) {
            int c;
            int no;
            c = toupper((unsigned char)opt[i]);
            no = 0;
            if (c == 'N' && i + 1 < olen) { no = 1; i++; c = toupper((unsigned char)opt[i]); }
            if (c == 'T') trace = !no;
            else if (c == 'F') files = !no;
            else if (!no && (c == 'S' || c == 'E')) stop = 1;
            else if (!no && c == 'C') stop = 0;
        }
    }
    dd = kind == 'D' ? "PLIDUMP" : "PL1DUMP";
    /* the run's first dump begins the data set, later ones add */
    fp = fopen(dataset_path(dd), dump_used[kind == 'D'] ? "a" : "w");
    if (!fp) {
        char m[80];
        sprintf(m, "%s: no %s data set; the program ends", names[nkind], dd);
        pli_abend(m, line);
    }
    dump_used[kind == 'D'] = 1;
    if (n < 0 || n > 127) n = n < 0 ? -1 : 127;      /* F: 0 through 127, else 127 */
    if (kind == 'D') {
        fprintf(fp, "PL/I DUMP, %s at line %d\n", names[nkind], line);
        if (tlen > 0) { fwrite(title, 1, (size_t)tlen, fp); fputc('\n', fp); }
    } else if (n >= 0) fprintf(fp, "PL/I DUMP %d, %s at line %d\n", n, names[nkind], line);
    else fprintf(fp, "PL/I DUMP, %s at line %d\n", names[nkind], line);
    if (trace) fprintf(fp, "  calling trace: none kept\n");
    fprintf(fp, "  ON-units established, the latest first:\n");
    for (i = on_n - 1; i >= 0; i--) {
        int k;
        if (on_st[i].kind != K_ON) continue;
        if (on_st[i].cond > C_LAST && (f = io_file_of(on_st[i].cond, &k)) != NULL) fprintf(fp, "    %s(%s)", io_names[k], f->name);
        else if (on_st[i].cond > C_LAST || on_st[i].cond < 1 || on_st[i].cond == 11) fprintf(fp, "    CONDITION");
        else fprintf(fp, "    %s", cond_names[on_st[i].cond]);
        fprintf(fp, "%s%s\n", on_st[i].flags & F_SYSTEM ? " SYSTEM" : "", on_st[i].flags & F_SNAP ? " SNAP" : "");
    }
    if (files) {
        fprintf(fp, "  files open:\n");
        for (f = pli_files; f; f = f->next) {
            int a;
            if (!f->open) continue;
            a = f->oattrs;
            fprintf(fp, "    %s %s %s", f->name, a & F_UNFORMATTED ? "TYPE(U)" : a & F_RECORD ? "RECORD" : "STREAM",
                    a & F_UPDATE ? "UPDATE" : a & F_OUTPUT ? "OUTPUT" : "INPUT");
            if (a & F_PRINT) fprintf(fp, " PRINT, line %d of page %d", f->line, f->page);
            if (a & F_RECORD) fprintf(fp, " %s%s, record %d", a & F_DIRECT ? "DIRECT" : "SEQUENTIAL", a & F_KEYED ? " KEYED" : "", f->rpos + 1);
            if (f->title && strcmp(f->title, f->name) != 0) fprintf(fp, ", TITLE('%s')", f->title);
            fputc('\n', fp);
        }
    }
    fputc('\n', fp);      /* a blank line after each */
    fclose(fp);
    if (stop) {
        char m[80];
        sprintf(m, "%s ends the program", names[nkind]);
        pli_abend(m, line);
    }
}

/* IHECKPS, PLICKPT: no checkpoint; the code is F's without the DD --
 * 12 for SYSCHK, the default (a null ddname), 8 for a ddname named */
int pli_ckpt(const char *dd, int ddlen) {
    (void)dd;
    return ddlen > 0 ? 8 : 12;
}

/* IHEREST, PLIREST: no restart can be made */
void pli_restart(int line) {
    pli_abend("IHEREST: no restart can be made; the program ends", line);
}

/* STOP (G 6.2.1.1) */
void pli_stop(int line) {
    terminate(pli_rc, line, 4);
}

/* errors the language makes ERROR conditions, with an ONCODE of the
 * implementation's (3, PL/I (F)'s "source program error") */
static void raise_error(const char *what, int line) {
    pli_raise(C_ERROR, 3, line, NULL, what);
}

/* ALLOCATE and FREE of BASED storage (G 7.3): no storage is the
 * STORAGE condition, whose standard action (P4) ends the program */
void *pli_alloc(int n, int line) {
    void *p;
    /* zeroed: a structure's padding is the same bytes each run */
    p = calloc(1, (size_t)(n > 0 ? n : 1));
    if (!p) pli_raise(C_STORAGE, 454, line, NULL, "no storage for ALLOCATE");
    return p;
}

void pli_free(void *p, int line) {
    if (!p) raise_error("FREE of the null pointer", line);
    free(p);
}

/* CONTROLLED (IBM's, beyond G): each generation a header -- the one
 * below it, then what the compiled code keeps there, its extents --
 * and the data after it; the variable's anchor word the current one */
void *pli_ctl_alloc(void **anchor, int hdr, int n, int line) {
    void **g;
    if (n < 0 || hdr + n < 0) raise_error("ALLOCATE: more storage than there can be", line);
    g = pli_alloc(hdr + n, line);
    g[0] = *anchor;
    *anchor = g;
    return g;
}

/* the current generation, for an extent ALLOCATE takes from it */
void *pli_ctl_cur(void **anchor, int line) {
    if (!*anchor) raise_error("ALLOCATE: an asterisk takes the current generation's extent, and there is none", line);
    return *anchor;
}

/* FREE: the generation below is current; none, no action (SC26-3114-01) */
void pli_ctl_free(void **anchor, int line) {
    void **g;
    (void)line;
    g = *anchor;
    if (!g) return;
    *anchor = g[0];
    free(g);
}

/* ALLOCATION: how many generations */
int pli_ctl_count(void **anchor) {
    void **g;
    int n;
    n = 0;
    for (g = *anchor; g; g = g[0]) n++;
    return n;
}

/* AREA (G 7.3, App. A.2 item 2): a word of size, a word of bytes in
 * use, then the bytes; ALLOCATE IN(area) takes from the bytes in turn
 * (word-aligned), raising AREA when they are gone, and FREE IN(area)
 * gives back only the last; EMPTY() is none in use */
void *pli_area_alloc(int *a, int n, int line) {
    int used;
    used = (a[1] + 3) & ~3;
    if (n < 1) n = 1;
    while (used + n > a[0]) {
        /* AREA (G 7.3.2): on the ON-unit's normal return, again */
        pli_raise(C_AREA, 360, line, NULL, "the area is full");
        used = (a[1] + 3) & ~3;
    }
    a[1] = used + n;
    return (char *)(a + 2) + used;
}

void pli_area_free(int *a, char *p, int n, int line) {
    int at;
    at = (int)(p - (char *)(a + 2));
    if (at < 0 || at >= a[0]) raise_error("FREE IN an area the generation is not in", line);
    if (at + n >= a[1]) a[1] = at;
}

/* AUTOMATIC INITIAL's run of one constant: element 0 at p, already
 * set, copied over elements 1 to count-1, the filled part doubling */
void pli_replicate(char *p, int size, int count) {
    long total;
    long done;
    long n;
    total = (long)size * count;
    done = size;
    while (done < total) {
        n = done < total - done ? done : total - done;
        memcpy(p + done, p, (size_t)n);
        done = done + n;
    }
}

void pli_area_init(int *a, int size) {
    a[0] = size;
    a[1] = 0;
}

/* area assignment: the source's generations at the same offsets */
void pli_area_copy(int *d, const int *s, int line) {
    while (s[1] > d[0]) pli_raise(C_AREA, 361, line, NULL, "the target area is too small");
    memmove(d + 2, s + 2, (size_t)s[1]);
    d[1] = s[1];
}

void pli_select_error(int line) { raise_error("no WHEN of the SELECT applies and it has no OTHERWISE", line); }
static int pli_sort_e15_end(void);

void pli_no_return(int line) {
    /* an E15 exit that has said there are no more records may end so,
     * as PL/I (F)'s own example does: what it returns is not used */
    if (pli_sort_e15_end()) return;
    raise_error("the END of a function procedure was reached", line);
}

/* --- EDIT-directed I/O (G 8.8.1.5, 8.8.2.5) ---
 *
 * The compiler finds each data item's format item and passes it as
 * fm[]: the kind, w (-1 absent), d (-1 absent), the expanded picture,
 * a B item's radix, and whether SIZE is enabled there.  The control
 * items come to pli_fmt_ctl. */

#define FK_F 1
#define FK_E 2
#define FK_P 3
#define FK_A 4
#define FK_B 5
#define FK_L 6
#define FC_X 11
#define FC_SKIP 12
#define FC_LINE 13
#define FC_PAGE 14
#define FC_TAB 15
#define FC_COLUMN 16

typedef struct {
    int kind;
    int w;
    int d;
    const char *pic;
    int m;
    int sizeok;
} Fmt;

static void out_str(struct pli_file *f, const char *s, int n) {
    out_run(f, s, n);
}

static void out_stars(struct pli_file *f, int w) {
    int i;
    for (i = 0; i < w; i++) out_symbol(f, '*');
}

static int is_input(struct pli_file *f) { return f->sio == 1 || (f->oattrs & F_INPUT); }


/* a double's 18 significant digits and the exponent of the first */
static void dbl_sig(double v, char *dig, int *ex) {
    char b[64];
    int i;
    int k;
    snprintf(b, sizeof(b), "%.17e", v < 0 ? -v : v);
    k = 0;
    for (i = 0; b[i] && b[i] != 'e'; i++)
        if (b[i] != '.') dig[k++] = b[i];
    dig[k] = 0;
    *ex = b[i] ? atoi(b + i + 1) : 0;
}

/* a decimal's value as a double, by its text (exact as strtod is) */
static double dec_to_dbl(const Dec *x) {
    char b[DEC_MAX + 16];
    int i;
    int k;
    k = 0;
    if (x->neg) b[k++] = '-';
    if (x->n == 0) b[k++] = '0';
    for (i = x->n - 1; i >= 0; i--) b[k++] = (char)('0' + x->d[i]);
    sprintf(b + k, "E%d", -x->q);
    return strtod(b, NULL);
}

/* a P format item whose picture is a character-string one */
static int fmt_cpic(const int *fm) {
    const char *p;
    if (fm[0] != FK_P) return 0;
    p = (const char *)(size_t)fm[3];
    return p && pic_ischar(p, (int)strlen(p));
}

static void dec_from_dbl(Dec *x, double v) {
    char dig[32];
    int ex;
    int i;
    int n;
    memset(x, 0, sizeof(*x));
    if (v == 0) return;
    dbl_sig(v, dig, &ex);
    n = (int)strlen(dig);
    x->neg = v < 0;
    /* value = 0.dig * 10^(ex+1); q fraction digits */
    x->q = n - 1 - ex;
    if (x->q < 0) {
        int z;
        z = -x->q;
        for (i = 0; i < z && x->n < DEC_MAX; i++) x->d[x->n++] = 0;
        x->q = 0;
    }
    if (x->q > DEC_MAX - 20) {
        /* tinier than any F item shows: 0 */
        memset(x, 0, sizeof(*x));
        return;
    }
    for (i = n - 1; i >= 0 && x->n < DEC_MAX; i--) x->d[x->n++] = (unsigned char)(dig[i] - '0');
    dec_trim(x);
}

/* round x's magnitude at d fraction digits, half up (8.8.2.5.3 Step
 * 3.1.3: x + 0.5*sign*10**-d, then truncated) */
static void dec_round(Dec *x, int d) {
    if (x->q > d) {
        int cut;
        int up;
        int i;
        cut = x->q - d;
        up = cut - 1 < x->n && x->d[cut - 1] >= 5;
        dec_rescale(x, d);
        if (up) {
            i = 0;
            while (i < DEC_MAX) {
                if (i >= x->n) { x->d[i] = 1; x->n = i + 1; break; }
                if (x->d[i] < 9) { x->d[i]++; break; }
                x->d[i] = 0;
                i++;
            }
        }
    } else dec_rescale(x, d);
    dec_trim(x);
}

/* the p digits of x at scale q, as characters, most significant first;
 * 0 if x has more (SIZE) */
static int dec_digits(Dec *x, int p, char *out) {
    int i;
    int fits;
    fits = x->n <= p;
    for (i = 0; i < p; i++) out[i] = (char)('0' + (p - 1 - i < x->n ? x->d[p - 1 - i] : 0));
    out[p] = 0;
    return fits;
}

static int dec_iszero(Dec *x) {
    int i;
    for (i = 0; i < x->n; i++)
        if (x->d[i]) return 0;
    return 1;
}

/* edit through an expanded picture; nc symbols into out */
static int edit_pic(const char *pic, Dec *x, int sizeok, char *out, int *nc, int line) {
    Pic pc;
    char dig[32];
    int ok;
    if (!pic_parse(&pc, pic, (int)strlen(pic))) return 0;
    dec_rescale(x, pc.q);      /* CONVERT to FIXED DECIMAL(p,q): truncated */
    dec_trim(x);
    ok = dec_digits(x, pc.p, dig);
    if (!ok && sizeok) pli_raise(C_SIZE, 341, line, NULL, NULL);
    if (!pic_edit(&pc, dig, x->neg && !dec_iszero(x) ? -1 : 1, out) && sizeok) pli_raise(C_SIZE, 341, line, NULL, NULL);
    *nc = pc.nc;
    return 1;
}

static void rep_char(char *p, int *k, char c, int n) {
    int i;
    for (i = 0; i < n; i++) p[(*k)++] = c;
}

/* F(w,d) (8.8.2.5.3 Case 3.1) */
static void edit_f(struct pli_file *f, Fmt *fm, Dec *x) {
    char pic[PIC_MAX];
    char out[PIC_MAX * 2];
    int w;
    int d;
    int n;
    int p;
    int i;
    int j;
    int k;
    int nc;
    int neg;
    w = fm->w;
    d = fm->d < 0 ? 0 : fm->d;
    neg = x->neg && !dec_iszero(x);
    dec_round(x, d);
    if (w < 1 || w + 2 >= PIC_MAX) { out_stars(f, w > 0 ? w : 0); return; }
    k = 0;
    if (d == 0 && !neg) { n = w; p = n < 15 ? n : 15; i = w - p; j = p - 1; rep_char(pic, &k, 'B', i); rep_char(pic, &k, 'Z', j); pic[k++] = '9'; }
    else if (d == 0) { n = w - 1; p = n < 15 ? n : 15; i = w - p - 1; j = p; if (n < 1) { out_stars(f, w); return; } rep_char(pic, &k, 'B', i); rep_char(pic, &k, '-', j); pic[k++] = '9'; }
    else if (!neg) {
        n = w - 1; p = n < 15 ? n : 15; i = w - p - 1; j = p - d - 1;
        if (w <= d + 1 || j < 0) { out_stars(f, w); return; }
        rep_char(pic, &k, 'B', i); rep_char(pic, &k, 'Z', j); pic[k++] = '9'; pic[k++] = 'V'; pic[k++] = '.'; rep_char(pic, &k, '9', d);
    } else {
        n = w - 2; p = n < 15 ? n : 15; i = w - p - 2; j = p - d - 1;
        if (w <= d + 2 || j < 0) { out_stars(f, w); return; }
        rep_char(pic, &k, 'B', i); rep_char(pic, &k, '-', j + 1); pic[k++] = '9'; pic[k++] = 'V'; pic[k++] = '.'; rep_char(pic, &k, '9', d);
    }
    pic[k] = 0;
    if (!edit_pic(pic, x, fm->sizeok, out, &nc, io_line)) { out_stars(f, w); return; }
    out_str(f, out, nc);
}

/* E(w,d) (8.8.2.5.3 Case 3.2): s significant digits, d after the point;
 * the exponent's field two digits, three when it needs them and the
 * field has a blank to give (G 1.5.2 item 23) */
static void edit_e(struct pli_file *f, Fmt *fm, const char *dig0, int ex, int neg, int sdef) {
    char dig[40];
    char pic[PIC_MAX];
    char out[PIC_MAX * 2];
    char edig[8];
    int s;
    int d;
    int w;
    int i;
    int j;
    int k;
    int m;
    int n;
    int nc;
    int zero;
    Pic pc;
    w = fm->w;
    if (fm->d >= 0) { d = fm->d; s = d + 1; }
    else { s = sdef < 1 ? 1 : sdef; d = s - 1; }
    if (s > 33) s = 33;
    /* s significant digits, rounded half up */
    zero = 1;
    for (i = 0; dig0[i]; i++)
        if (dig0[i] != '0') zero = 0;
    {
        /* the digits there are, then 0s: never past dig0's end */
        int nd;
        nd = (int)strlen(dig0);
        for (i = 0; i < s; i++) dig[i] = i < nd ? dig0[i] : '0';
    }
    if (!zero && (int)strlen(dig0) > s && dig0[s] >= '5') {
        for (i = s - 1; i >= 0; i--) {
            if (dig[i] < '9') { dig[i]++; break; }
            dig[i] = '0';
        }
        if (i < 0) { for (i = s - 1; i > 0; i--) dig[i] = dig[i - 1]; dig[0] = '1'; ex++; }
    }
    dig[s] = 0;
    if (zero) { ex = 0; neg = 0; }
    i = neg ? 1 : 0;
    j = s - d > 1 ? s - d : 1;
    k = d == 0 ? 0 : 1;
    n = 2;
    m = w - i - j - k - d - 2 - n;
    if (ex >= 100 || ex <= -100) {
        if (m >= 1 && ex < 1000 && ex > -1000) { n = 3; m = m - 1; }
        else m = -1;
    }
    if (m < 0) {
        if (fm->sizeok) pli_raise(C_SIZE, 342, io_line, NULL, NULL);
        out_stars(f, w > 0 ? w : 0);
        return;
    }
    k = 0;
    {
        int t;
        t = 0;
        rep_char(pic, &t, 'B', m);
        if (i) pic[t++] = '-';
        rep_char(pic, &t, '9', j);
        pic[t++] = 'V';
        if (d) { pic[t++] = '.'; rep_char(pic, &t, '9', d); }
        pic[t] = 0;
    }
    if (!pic_parse(&pc, pic, (int)strlen(pic))) { out_stars(f, w); return; }
    pic_edit(&pc, dig, neg ? -1 : 1, out);
    nc = pc.nc;
    out_str(f, out, nc);
    /* the exponent: '<E>S(n)9' */
    out_symbol(f, 'E');
    out_symbol(f, ex < 0 ? '-' : '+');
    {
        int a;
        a = ex < 0 ? -ex : ex;
        for (i = n - 1; i >= 0; i--) { edig[i] = (char)('0' + a % 10); a = a / 10; }
        out_str(f, edig, n);
    }
}

/* the significant digits of a Dec, and its exponent */
static void dec_sig(Dec *x, char *dig, int *ex) {
    int i;
    int k;
    Dec y;
    y = *x;
    dec_trim(&y);
    k = 0;
    if (y.n == 0) { strcpy(dig, "0"); *ex = 0; return; }
    for (i = y.n - 1; i >= 0 && k < 38; i--) dig[k++] = (char)('0' + y.d[i]);
    dig[k] = 0;
    *ex = y.n - 1 - y.q;
}

/* A(w) and A: the characters, cut or padded to w */
static void edit_a(struct pli_file *f, Fmt *fm, const char *s, int n) {
    int i;
    int w;
    w = fm->w < 0 ? n : fm->w;
    out_run(f, s, n < w ? n : w);
    for (i = n; i < w; i++) out_symbol(f, ' ');
}

/* B(w), B1-B4 (8.8.2.5.2 Case 1): bits in groups of m, then blanks */
static void edit_b(struct pli_file *f, Fmt *fm, const char *bits, int n) {
    static const char *digs = "0123456789ABCDEF";
    int m;
    int nn;
    int k;
    int w;
    int i;
    m = fm->m < 1 ? 1 : fm->m;
    nn = (n + m - 1) / m * m;
    k = nn / m;
    w = fm->w;
    if (w >= 0 && nn > w * m) k = w;
    if (w < 0) w = k;
    for (i = 0; i < k; i++) {
        int v;
        int t;
        v = 0;
        for (t = 0; t < m; t++) v = v * 2 + (i * m + t < n && bits[i * m + t] == '1');
        out_symbol(f, digs[v]);
    }
    for (; i < w; i++) out_symbol(f, ' ');
}

/* one data item's output by its format item; num the value as digits,
 * chr its CONVERT-TO-CHARACTER, bits its bits, isflt with its double */
static void eout(struct pli_file *f, int *fmv, Dec *num, const char *chr, int nchr, const char *bits, int nbits,
                 int isflt, double fv, int sdef) {
    Fmt fm;
    fm.kind = fmv[0];
    fm.w = fmv[1];
    fm.d = fmv[2];
    fm.pic = (const char *)(size_t)fmv[3];
    fm.m = fmv[4];
    fm.sizeok = fmv[5];
    switch (fm.kind) {
    case FK_F:
        edit_f(f, &fm, num);
        return;
    case FK_E: {
        char dig[40];
        int ex;
        if (isflt) dbl_sig(fv, dig, &ex);
        else dec_sig(num, dig, &ex);
        edit_e(f, &fm, dig, ex, isflt ? fv < 0 : num->neg && !dec_iszero(num), sdef);
        return;
    }
    case FK_P: {
        char out[PIC_MAX * 2];
        int nc;
        int pn;
        pn = (int)strlen(fm.pic);
        if (pic_ischar(fm.pic, pn)) {
            /* a character-string picture: the item's characters, as
             * many as it has positions, checked (GC28-8201-4 Section D) */
            const char *src;
            int sn;
            int i;
            src = chr;
            sn = nchr;
            for (;;) {
                for (i = 0; i < pn && i < (int)sizeof(out); i++) out[i] = i < sn ? src[i] : ' ';
                if (pic_cvalid(fm.pic, out, pn)) break;
                if (!conv_retry(&src, &sn, 618, io_line)) return;
            }
            out_str(f, out, pn);
            return;
        }
        if (pic_fdelim(fm.pic, pn) >= 0) {
            double v;
            if (!pic_fparse(&fpm, &fpe, fm.pic, pn)) { out_str(f, "?", 1); return; }
            v = isflt ? fv : dec_to_dbl(num);
            if (!pic_fedit(&fpm, &fpe, fm.pic[pic_fdelim(fm.pic, pn)], v, out) && fm.sizeok) {
                pli_raise(C_SIZE, 341, io_line, NULL, NULL);
                pic_fparse(&fpm, &fpe, fm.pic, pn);
                pic_fedit(&fpm, &fpe, fm.pic[pic_fdelim(fm.pic, pn)], v, out);
            }
            out_str(f, out, pic_fnc(&fpm, &fpe, fm.pic, pn));
            return;
        }
        if (!edit_pic(fm.pic, num, fm.sizeok, out, &nc, io_line)) { out_str(f, "?", 1); return; }
        out_str(f, out, nc);
        return;
    }
    case FK_A:
        edit_a(f, &fm, chr, nchr);
        return;
    case FK_B:
        edit_b(f, &fm, bits, nbits);
        return;
    case FK_L:
        if (f->sio) { pli_raise(C_ERROR, 3, io_line, NULL, "the L format is for a file"); return; }
        out_str(f, chr, nchr);
        pli_put_skip(f, 1);
        return;
    }
}

/* the bits of a numeric value (CONVERT-TO-BIT, G 9.6.1.4): |x|'s
 * integer part in nb bits */
static int num_bits(Dec *x, int nb, char *out) {
    unsigned long long v;
    int i;
    Dec y;
    y = *x;
    dec_rescale(&y, 0);
    v = 0;
    for (i = y.n - 1; i >= 0; i--) v = v * 10 + y.d[i];
    if (nb > 64) nb = 64;
    for (i = 0; i < nb; i++) out[i] = (v >> (nb - 1 - i)) & 1 ? '1' : '0';
    return nb;
}

/* the output entries, one for each kind of source: FIXED BINARY (v,
 * its decimal precision pd for CONVERT-TO-CHARACTER, nb its bits),
 * FIXED DECIMAL, FLOAT (pd its decimal precision), CHARACTER, BIT */
void pli_eout_int(struct pli_file *f, int *fm, int v, int pd, int nb) {
    f->count++;
    Dec x;
    char c[48];
    char b[64];
    int n;
    dec_from_ll(&x, v, 0);
    n = fix_chars(c, v, pd, 0);
    eout(f, fm, &x, c, n, b, num_bits(&x, nb, b), 0, 0, pd);
}

void pli_eout_dec(struct pli_file *f, int *fm, const unsigned char *a, int ad) {
    f->count++;
    Dec x;
    char c[48];
    char b[64];
    int n;
    int p;
    dec_unpack(&x, a, ad);
    n = pli_dec2char(c, a, ad);
    p = ad & 255;
    eout(f, fm, &x, c, n, b, num_bits(&x, (p * 332 + 99) / 100, b), 0, 0, p);
}

/* a pictured value: its FIXED DECIMAL value a for F, E, P and B, and
 * for A and L its characters pc (CONVERT-TO-CHARACTER Case 4) -- they
 * were the decimal value's, '      2' for PICTURE '9999' */
void pli_eout_pic(struct pli_file *f, int *fm, const unsigned char *a, int ad, const char *pc, int pn) {
    f->count++;
    Dec x;
    char b[64];
    int p;
    dec_unpack(&x, a, ad);
    p = ad & 255;
    eout(f, fm, &x, pc, pn, b, num_bits(&x, (p * 332 + 99) / 100, b), 0, 0, p);
}

void pli_eout_flt(struct pli_file *f, int *fm, double v, int pd) {
    f->count++;
    Dec x;
    char c[64];
    char b[64];
    int n;
    dec_from_dbl(&x, v);
    n = pli_flt2char(c, pd, v);
    eout(f, fm, &x, c, n, b, num_bits(&x, (pd * 332 + 99) / 100, b), 1, v, pd);
}

/* a floating-point picture's value v: for A and L its characters pc
 * (GC28-8201-4 Section D: its character-string value) */
void pli_eout_fltpic(struct pli_file *f, int *fm, double v, int pd, const char *pc, int pn) {
    f->count++;
    Dec x;
    char b[64];
    dec_from_dbl(&x, v);
    eout(f, fm, &x, pc, pn, b, num_bits(&x, (pd * 332 + 99) / 100, b), 1, v, pd);
}

void pli_eout_char(struct pli_file *f, int *fm, const char *s, int n, int line) {
    f->count++;
    Dec x;
    double fv;
    int isf;
    char *bits;
    int nb;
    int i;
    io_line = line;
    memset(&x, 0, sizeof(x));
    fv = 0;
    isf = 0;
    if (fm[0] == FK_F || fm[0] == FK_E || (fm[0] == FK_P && !fmt_cpic(fm))) {
        /* CONVERT-TO-ARITHMETIC (8.8.2.5.3 Step 1.2) */
        char_num(s, n, &x, &fv, &isf, line);
        if (isf) dec_from_dbl(&x, fv);
    }
    bits = malloc((size_t)(n > 0 ? n : 1));
    if (!bits) { fprintf(stderr, "pli: no storage\n"); exit(1); }
    nb = 0;
    if (fm[0] == FK_B) {
        /* characters to bits: 0s and 1s (G 9.6.1.4 Case 3), CONVERSION else */
        for (i = 0; i < n; i++) {
            if (s[i] != '0' && s[i] != '1') {
                free(bits);
                pli_raise(C_CONVERSION, 615, line, NULL, "a character not 0 or 1, to BIT");
                return;
            }
            bits[nb++] = s[i];
        }
    }
    eout(f, fm, &x, s, n, bits, nb, isf, fv, 15);
    free(bits);
}

void pli_eout_bits(struct pli_file *f, int *fm, const unsigned char *a, int n) {
    f->count++;
    Dec x;
    char *c;
    unsigned long long v;
    int i;
    c = malloc((size_t)(n > 0 ? n : 1));
    if (!c) { fprintf(stderr, "pli: no storage\n"); exit(1); }
    v = 0;
    for (i = 0; i < n; i++) {
        c[i] = bit_get(a, i) ? '1' : '0';
        v = v * 2 + (unsigned long long)bit_get(a, i);
    }
    dec_from_ll(&x, (long long)v, 0);
    eout(f, fm, &x, c, n, c, n, 0, 0, (n * 30 + 99) / 100);
    free(c);
}

/* the control format items (8.8.1.5.1, 8.8.2.5.1): -1 when the data
 * ended an input statement */
int pli_fmt_ctl(struct pli_file *f, int kind, int w, int line) {
    int i;
    int c;
    io_line = line;
    if (f->sio && kind != FC_X) {
        pli_raise(C_ERROR, 3, line, NULL, "a STRING's format has no control items but X (G 8.8.1.5.1 Case 2)");
        return 0;
    }
    if (is_input(f)) {
        switch (kind) {
        case FC_X:
            for (i = 0; i < w; i++) {
                c = in_next(f);
                if (c == LINEMARK) { i--; continue; }
                if (c == ENDDATA) {
                    if (i == 0) { end_of_data(f); return -1; }
                    pli_raise(C_ERROR, 1018, line, NULL, "the end of the data inside an X item");
                    return -1;
                }
            }
            return 0;
        case FC_SKIP:
            pli_get_skip(f, w < 0 ? 1 : w);
            return 0;
        case FC_COLUMN: {
            /* to column w of this line, or of the next */
            int cc;
            if (w <= 0) w = 1;
            if (in_peek(f) == ENDDATA) { end_of_data(f); return -1; }
            cc = f->ihave ? f->ipos : 0;
            if (cc > w - 1) { pli_get_skip(f, 1); cc = 0; }
            while (cc < w - 1) {
                c = in_peek(f);
                if (c == LINEMARK || c == ENDDATA) break;
                in_next(f);
                cc++;
            }
            return 0;
        }
        default:
            pli_raise(C_ERROR, 3, line, NULL, "PAGE, LINE and TAB are output's format items");
            return 0;
        }
    }
    switch (kind) {
    case FC_X:
        for (i = 0; i < w; i++) out_symbol(f, ' ');
        return 0;
    case FC_SKIP:
        pli_put_skip(f, w < 0 ? 1 : w);
        return 0;
    case FC_LINE:
        pli_put_line(f, w);
        return 0;
    case FC_PAGE:
        pli_put_page(f);
        return 0;
    case FC_TAB:
        tab(f, w < 0 ? 1 : w);
        return 0;
    case FC_COLUMN:
        if (w <= 0 || w > f->linesize) w = 1;
        if (f->col < w - 1) { while (f->col < w - 1) out_symbol(f, ' '); }
        else if (f->col > w - 1) { pli_put_skip(f, 1); while (f->col < w - 1) out_symbol(f, ' '); }
        return 0;
    }
    return 0;
}

/* --- EDIT input (8.8.1.5.2, 8.8.1.5.3) --- */

/* w symbols for a data item, linemarks passed over (8.8.1.9) */
static int in_field(struct pli_file *f, int w, int *k) {
    int i;
    int c;
    *k = 0;
    for (i = 0; i < w; i++) {
        c = in_next(f);
        if (c == LINEMARK) { i--; continue; }
        if (c == ENDDATA) {
            if (i == 0) { end_of_data(f); return -1; }
            pli_raise(C_ERROR, 1018, io_line, NULL, "the end of the data inside a data item");
            return -1;
        }
        tok_add(k, c);
    }
    tokb[*k] = 0;
    return 0;
}

/* F and E input (VALIDATE-INPUT-FORMAT Cases 4, 5): the value as the
 * text of a constant, d applied where there is no point; 0 if invalid */
static int val_num(const char *s, int n, int d, int ise, char *out) {
    int i;
    int k;
    int sign;
    int digs;
    int dot;
    int ndig_after;
    char mant[64];
    int mk;
    char expo[16];
    int ek;
    i = 0;
    while (i < n && s[i] == ' ') i++;
    if (i == n) { strcpy(out, "0"); return 1; }
    sign = 0;
    if (s[i] == '+' || s[i] == '-') { sign = s[i] == '-'; i++; }
    mk = 0;
    digs = 0;
    dot = 0;
    ndig_after = 0;
    while (i < n && (pic_isdigit((unsigned char)s[i]) || (s[i] == '.' && !dot))) {
        if (s[i] == '.') dot = 1;
        else { digs++; if (dot) ndig_after++; }
        if (mk < 60) mant[mk++] = s[i];
        i++;
    }
    mant[mk] = 0;
    if (!digs) return 0;
    ek = 0;
    if (ise && i < n && s[i] != ' ') {
        /* [E][+|-]integer, or E integer */
        int had;
        had = 0;
        if (s[i] == 'E' || s[i] == 'e') { i++; had = 1; }
        if (i < n && (s[i] == '+' || s[i] == '-')) { expo[ek++] = s[i]; i++; had = 1; }
        if (!had) return 0;
        while (i < n && pic_isdigit((unsigned char)s[i]) && ek < 12) expo[ek++] = s[i++];
        if (ek == 0 || !pic_isdigit((unsigned char)expo[ek - 1])) return 0;
    }
    expo[ek] = 0;
    while (i < n && s[i] == ' ') i++;
    if (i != n) return 0;
    k = 0;
    if (sign) out[k++] = '-';
    if (!dot && d > 0) {
        /* the point d digits from the right */
        int t;
        int lead;
        lead = mk - d;
        if (lead <= 0) { out[k++] = '.'; for (t = 0; t < -lead; t++) out[k++] = '0'; for (t = 0; t < mk; t++) out[k++] = mant[t]; }
        else { for (t = 0; t < mk; t++) { if (t == lead) out[k++] = '.'; out[k++] = mant[t]; } }
    } else {
        int t;
        for (t = 0; t < mk; t++) out[k++] = mant[t];
    }
    if (ek) { out[k++] = 'E'; strcpy(out + k, expo); k += ek; }
    out[k] = 0;
    (void)ndig_after;
    return 1;
}

/* one data item's input by its format item: as pli_get_item's kinds */
static int ein(struct pli_file *f, int *fmv, char **s, int *n);

/* pli_ein_cx's: ein returns -2 at a field it cannot convert, CONVERSION
 * not raised, its ONCODE in ein_code; each field's text in ein_raw */
static int ein_noretry;
static int ein_code;
static char *ein_raw;
static int ein_rawn;

static char *ein_keep(char *b, const char *s, int n) {
    b = realloc(b, (size_t)n + 1);
    if (!b) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
    memcpy(b, s, (size_t)n);
    b[n] = 0;
    return b;
}

/* a C format item's input (GC28-8201-4 Chapter 9): the real and the
 * imaginary part from adjacent fields, fmv and fmv + 7 their formats.
 * Either not a number is CONVERSION once, ONSOURCE the two fields
 * together, as F has it; on a normal return the new ONSOURCE is taken
 * as a complex constant.  The parts' texts into *s, *n and *s2, *n2;
 * 3, or -1 at the end of the data. */
int pli_ein_cx(struct pli_file *f, int *fmv, char **s, int *n, char **s2, int *n2) {
    static char *v1;
    static char *v2;
    static char *r1;
    static char *src;
    int k1;
    int k2;
    int c1;
    int n1;
    int m1;
    char *t;
    int tn;
    ein_noretry = 1;
    k1 = ein(f, fmv, &t, &tn);
    if (k1 == -1) { ein_noretry = 0; return -1; }
    c1 = ein_code;
    r1 = ein_keep(r1, ein_raw, ein_rawn);
    n1 = ein_rawn;
    m1 = 0;
    if (k1 > 0) { v1 = ein_keep(v1, t, tn); m1 = tn; }
    k2 = ein(f, fmv + 7, &t, &tn);
    ein_noretry = 0;
    if (k2 == -1) return -1;
    if (k1 > 0 && k2 > 0) {
        v2 = ein_keep(v2, t, tn);
        *s = v1; *n = m1;
        *s2 = v2; *n2 = tn;
        f->count++;
        return 3;
    }
    {
        const char *ns;
        int nn;
        int part[4];
        src = realloc(src, (size_t)(n1 + ein_rawn) + 1);
        if (!src) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
        memcpy(src, r1, (size_t)n1);
        memcpy(src + n1, ein_raw, (size_t)ein_rawn);
        ns = src;
        nn = n1 + ein_rawn;
        if (!conv_retry(&ns, &nn, k1 < 0 ? c1 : ein_code, io_line)) return -1;
        pli_cx_split(ns, nn, part);
        v1 = ein_keep(v1, ns + part[0], part[1]);
        v2 = ein_keep(v2, ns + part[2], part[3]);
        *s = v1; *n = part[1];
        *s2 = v2; *n2 = part[3];
        f->count++;
        return 3;
    }
}

int pli_ein(struct pli_file *f, int *fmv, char **s, int *n) {
    int k;
    k = ein(f, fmv, s, n);
    if (k >= 0) f->count++;
    return k;
}

static int ein(struct pli_file *f, int *fmv, char **s, int *n) {
    Fmt fm;
    int k;
    static char *vb;
    static int vcap;
    fm.kind = fmv[0];
    fm.w = fmv[1];
    fm.d = fmv[2];
    fm.pic = (const char *)(size_t)fmv[3];
    fm.m = fmv[4];
    fm.sizeok = fmv[5];
    if (fm.kind == FK_L) {
        /* the rest of the line */
        int c;
        if (f->sio) { pli_raise(C_ERROR, 3, io_line, NULL, "the L format is for a file"); return -1; }
        k = 0;
        if (in_peek(f) == ENDDATA) { end_of_data(f); return -1; }
        if (!f->gcap) {
            /* where it lies: get_line ended it with a null */
            *s = f->ibuf + f->ipos;
            *n = f->ilen - f->ipos;
            f->iany = 1;
            f->ihave = 0;
            return 1;
        }
        for (;;) {
            c = in_next(f);
            if (c == LINEMARK || c == ENDDATA) break;
            tok_add(&k, c);
        }
        tok_add(&k, 0);
        *s = tokb;
        *n = k - 1;
        return 1;
    }
    {
        int w;
        Pic pc;
        if (fm.kind == FK_P) {
            int pn;
            pn = (int)strlen(fm.pic);
            if (pic_ischar(fm.pic, pn)) w = pn;
            else if (pic_fdelim(fm.pic, pn) >= 0) {
                if (!pic_fparse(&fpm, &fpe, fm.pic, pn)) return -1;
                w = pic_fnc(&fpm, &fpe, fm.pic, pn);
            } else {
                if (!pic_parse(&pc, fm.pic, pn)) return -1;
                w = pc.nc;
            }
        } else w = fm.w;
        if (w < 0) { pli_raise(C_ERROR, 3, io_line, NULL, "an input format item needs its width"); return -1; }
        if (w == 0) { *s = ""; *n = 0; return fm.kind == FK_B ? 2 : fm.kind == FK_A ? 1 : 3; }
        if (in_field(f, w, &k) < 0) return -1;
        if (vcap < k * 4 + 80) {
            vcap = k * 4 + 80;
            vb = realloc(vb, (size_t)vcap);
            if (!vb) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
        }
        {
            const char *src;
            int srcn;
            char *keep;
            keep = malloc((size_t)k + 1);
            if (!keep) { fprintf(stderr, "pli: no storage for input\n"); exit(1); }
            memcpy(keep, tokb, (size_t)k + 1);
            src = keep;
            srcn = k;
            if (ein_noretry) { ein_raw = ein_keep(ein_raw, keep, k); ein_rawn = k; }
            for (;;) {
                int ok;
                ok = 0;
                switch (fm.kind) {
                case FK_A:
                    memcpy(vb, src, (size_t)srcn);
                    *n = srcn;
                    *s = vb;
                    free(keep);
                    return 1;
                case FK_F:
                case FK_E:
                    if (vcap < srcn * 2 + 300) { vcap = srcn * 2 + 300;   /* 300: an F(n) picture's zeros, 128 at most */ vb = realloc(vb, (size_t)vcap); }
                    ok = val_num(src, srcn, fm.d < 0 ? 0 : fm.d, fm.kind == FK_E, vb);
                    if (ok) { *s = vb; *n = (int)strlen(vb); free(keep); return 3; }
                    break;
                case FK_B: {
                    /* [blanks] digits of the radix [blanks] */
                    int i;
                    int t;
                    int bits;
                    i = 0;
                    while (i < srcn && src[i] == ' ') i++;
                    bits = 0;
                    ok = 1;
                    while (i < srcn && src[i] != ' ') {
                        int v;
                        v = hexval((unsigned char)src[i]);
                        if (v < 0 || v >= (1 << (fm.m < 1 ? 1 : fm.m))) { ok = 0; break; }
                        for (t = (fm.m < 1 ? 1 : fm.m) - 1; t >= 0; t--) vb[bits++] = (v >> t) & 1 ? '1' : '0';
                        i++;
                    }
                    while (ok && i < srcn && src[i] == ' ') i++;
                    if (ok && i == srcn) { *s = vb; *n = bits; free(keep); return 2; }
                    ok = 0;
                    break;
                }
                case FK_P: {
                    char dig[32];
                    int sgn;
                    int pn;
                    pn = (int)strlen(fm.pic);
                    if (pic_ischar(fm.pic, pn)) {
                        /* a character-string picture: the characters */
                        if (srcn == pn && pic_cvalid(fm.pic, src, srcn)) {
                            memcpy(vb, src, (size_t)srcn);
                            *s = vb;
                            *n = srcn;
                            free(keep);
                            return 1;
                        }
                        break;
                    }
                    if (pic_fdelim(fm.pic, pn) >= 0) {
                        /* a floating-point one: its value's text */
                        pic_fparse(&fpm, &fpe, fm.pic, pn);
                        if (pic_fvalid(&fpm, &fpe, fm.pic[pic_fdelim(fm.pic, pn)], src, srcn, vb)) {
                            *s = vb;
                            *n = (int)strlen(vb);
                            free(keep);
                            return 3;
                        }
                        break;
                    }
                    if (srcn == pc.nc && pic_valid(&pc, src, srcn, dig, &sgn)) {
                        int t;
                        int kk;
                        kk = 0;
                        if (sgn < 0) vb[kk++] = '-';
                        if (pc.q > pc.p) {
                            /* a scale past the digits: .000ddd */
                            vb[kk++] = '.';
                            for (t = pc.p; t < pc.q; t++) vb[kk++] = '0';
                        }
                        for (t = 0; t < pc.p; t++) {
                            if (t == pc.p - pc.q) vb[kk++] = '.';
                            vb[kk++] = dig[t];
                        }
                        for (t = pc.q; t < 0; t++) vb[kk++] = '0';   /* F(n): ddd000 */
                        vb[kk] = 0;
                        *s = vb;
                        *n = kk;
                        free(keep);
                        return 3;
                    }
                    break;
                }
                }
                /* CONVERSION, with the field as ONSOURCE; tried again on a
                 * normal return */
                {
                    const char *ns;
                    int nn;
                    int code;
                    ns = src;
                    nn = srcn;
                    code = fm.kind == FK_E ? 607 : fm.kind == FK_B ? 610 : fm.kind == FK_P ? (pic_ischar(fm.pic, (int)strlen(fm.pic)) ? 625 : 622) : 604;
                    if (ein_noretry) { ein_code = code; free(keep); return -2; }
                    if (!conv_retry(&ns, &nn, code, io_line)) {
                        free(keep);
                        return -1;
                    }
                    src = ns;
                    srcn = nn;
                }
            }
        }
    }
}

/* --- PICTURE variables, EDIT, VALID (G 9.6.2, 9.5.4.25, 9.5.4.82) --- */

/* a pictured value's FIXED DECIMAL(p,q) into r: the characters
 * validated; CONVERSION when they are not, ONSOURCE them, and tried
 * again on a normal return */
void pli_pic_value(unsigned char *r, int rd, const char *s, const char *pic, int line) {
    Pic pc;
    char dig[32];
    int sgn;
    Dec x;
    int i;
    const char *src;
    int n;
    if (!pic_parse(&pc, pic, (int)strlen(pic))) { pli_raise(C_ERROR, 3, line, NULL, "a picture the run time cannot take"); return; }
    src = s;
    n = pc.nc;
    while (!pic_valid(&pc, src, n, dig, &sgn))
        if (!conv_retry(&src, &n, 618, line)) return;
    memset(&x, 0, sizeof(x));
    for (i = pc.p - 1; i >= 0; i--) x.d[x.n++] = (unsigned char)(dig[i] - '0');
    x.q = pc.q;
    x.neg = sgn < 0;
    dec_trim(&x);
    dec_pack(r, rd, &x);
}

/* a value into a PICTURE variable: edited (SIZE where enabled) */
void pli_pic_store(char *dst, const char *pic, const unsigned char *a, int ad, int sizeok, int line) {
    Dec x;
    char out[PIC_MAX * 2];
    int nc;
    dec_unpack(&x, a, ad);
    if (!edit_pic(pic, &x, sizeok, out, &nc, line)) return;
    memcpy(dst, out, (size_t)nc);
}

int pli_pic_valid(const char *s, const char *pic) {
    Pic pc;
    char dig[32];
    int sgn;
    int n;
    n = (int)strlen(pic);
    if (pic_ischar(pic, n)) return pic_cvalid(pic, s, n);
    if (pic_fdelim(pic, n) >= 0) {
        char txt[64];
        if (!pic_fparse(&fpm, &fpe, pic, n)) return 0;
        return pic_fvalid(&fpm, &fpe, pic[pic_fdelim(pic, n)], s, pic_fnc(&fpm, &fpe, pic, n), txt);
    }
    if (!pic_parse(&pc, pic, n)) return 0;
    return pic_valid(&pc, s, pc.nc, dig, &sgn);
}

/* a floating-point picture's value, its characters validated as
 * pli_pic_value validates them, into *r (GC28-8201-4 Section D) */
void pli_fpic_value(double *r, const char *s, const char *pic, int line) {
    char txt[64];
    const char *src;
    int n;
    int nc;
    int pn;
    pn = (int)strlen(pic);
    *r = 0;
    if (!pic_fparse(&fpm, &fpe, pic, pn)) { pli_raise(C_ERROR, 3, line, NULL, "a picture the run time cannot take"); return; }
    nc = pic_fnc(&fpm, &fpe, pic, pn);
    src = s;
    n = nc;
    while (!pic_fvalid(&fpm, &fpe, pic[pic_fdelim(pic, pn)], src, n, txt)) {
        if (!conv_retry(&src, &n, 618, line)) return;
        pic_fparse(&fpm, &fpe, pic, pn);    /* an ON-unit's own pictures used the two */
    }
    *r = strtod(txt, NULL);
}

/* a value into a floating-point picture: edited (SIZE where enabled) */
void pli_fpic_store(char *dst, const char *pic, const double *v, int sizeok, int line) {
    char out[PIC_MAX * 2];
    int pn;
    pn = (int)strlen(pic);
    if (!pic_fparse(&fpm, &fpe, pic, pn)) { pli_raise(C_ERROR, 3, line, NULL, "a picture the run time cannot take"); return; }
    if (!pic_fedit(&fpm, &fpe, pic[pic_fdelim(pic, pn)], *v, out) && sizeok) {
        pli_raise(C_SIZE, 341, line, NULL, NULL);
        pic_fparse(&fpm, &fpe, pic, pn);
        pic_fedit(&fpm, &fpe, pic[pic_fdelim(pic, pn)], *v, out);
    }
    memcpy(dst, out, (size_t)pic_fnc(&fpm, &fpe, pic, pn));
}

/* a string into a character-string picture's n characters: padded or
 * cut as CHARACTER(n), then checked; CONVERSION (618) when a character
 * does not fit its position, ONSOURCE the string, tried again on a
 * normal return (GC28-8201-4 Section D) */
void pli_cpic_move(char *dst, int n, const char *src, int sn, const char *pic, int line) {
    char *b;
    int i;
    b = malloc((size_t)n + 1);
    if (!b) { fprintf(stderr, "pli: no storage\n"); exit(1); }
    for (;;) {
        for (i = 0; i < n; i++) b[i] = i < sn ? src[i] : ' ';
        if (pic_cvalid(pic, b, n)) break;
        if (!conv_retry(&src, &sn, 618, line)) { free(b); return; }
    }
    memcpy(dst, b, (size_t)n);
    free(b);
}

/* EDIT's picture, given at run time: expanded into eb, its length */
static char eb[PIC_MAX * 2];
int pli_pic_len(const char *ps, int n, int line) {
    Pic pc;
    int k;
    k = pic_expand(ps, n, eb, (int)sizeof(eb));
    if (k < 0 || !pic_parse(&pc, eb, k)) {
        pli_raise(C_ERROR, 3006, line, NULL, "EDIT's picture is not a numeric picture (G 4.6.6)");
        return 0;
    }
    return pc.nc;
}

static void edit_into(char *dst, const char *ps, int n, Dec *x, int line) {
    char out[PIC_MAX * 2];
    int nc;
    int k;
    k = pic_expand(ps, n, eb, (int)sizeof(eb));
    if (k < 0) return;
    if (!edit_pic(eb, x, 0, out, &nc, line)) return;
    memcpy(dst, out, (size_t)nc);
}

void pli_edit_dec(char *dst, const char *ps, int n, const unsigned char *a, int ad, int line) {
    Dec x;
    dec_unpack(&x, a, ad);
    edit_into(dst, ps, n, &x, line);
}

void pli_edit_dbl(char *dst, const char *ps, int n, double v, int line) {
    Dec x;
    dec_from_dbl(&x, v);
    edit_into(dst, ps, n, &x, line);
}

void pli_edit_char(char *dst, const char *ps, int n, const char *s, int sn, int line) {
    Dec x;
    double fv;
    int isf;
    char_num(s, sn, &x, &fv, &isf, line);
    if (isf) dec_from_dbl(&x, fv);
    edit_into(dst, ps, n, &x, line);
}

/* --- record I/O (G 8.7) ---
 *
 * A record dataset is held in memory while its file is open: read at
 * OPEN (INPUT, UPDATE), written at CLOSE (OUTPUT, UPDATE).  On the
 * host (G 1.5.2 items 38-40, the implementation's) a record is its
 * length in four bytes, most significant first, then its bytes; a
 * KEYED dataset's record has its key first, two bytes of length and
 * the key.  rec_load and rec_save are the only places the host file
 * is touched: pli370's port gives them its own access methods.  A
 * keyed dataset is kept in key order (item 47), so KEYED SEQUENTIAL
 * reads ascend. */

static int get_n(FILE *fp, int nb, int *v) {
    int i;
    int c;
    *v = 0;
    for (i = 0; i < nb; i++) {
        c = getc(fp);
        if (c == EOF) return 0;
        *v = *v * 256 + c;
    }
    return 1;
}

static void put_n(FILE *fp, int v, int nb) {
    int i;
    for (i = nb - 1; i >= 0; i--) putc((v >> (8 * i)) & 255, fp);
}

/* --- the sort interface (PL/I (F)'s IHESRTA-D, GC28-6594 Chapter 14;
 * IBM's later PLISRTA-D) -------------------------------------------
 *
 * The SORT and RECORD statements are read here, and the records sorted
 * here, as OS/360 Sort/Merge would sort them: SORTIN and SORTOUT are
 * data sets as a RECORD file's (dataset_path), E15 and E35 the PL/I
 * procedures the compiler calls around pli_sort_put and pli_sort_next.
 * The exits' return code is the program's own (PLIRETC, IHESARC), 0 as
 * each exit is called: E15's 12 inserts the record it returns and
 * anything else ends the input, E35's 8 stops the records it is
 * passed, as F has them; 16 from either ends the sort
 * with return code 16, as IBM's later compilers have it (F's
 * Sort/Merge passes over 16).  The order of records with equal keys is
 * the order they came in (EQUALS); CH compares the machine's character
 * codes, FI and FL the machine's integers and floats. */

#define SORT_FLD 64

struct pli_sort {
    int kind;                   /* 1-4: A, B, C, D */
    int bad;                    /* the sort failed: return code 16 */
    int stop;                   /* no more records: E15's end, E35's 8 */
    int nf;
    struct { int bit; int nbits; char fmt[3]; int desc; } f[SORT_FLD];
    int copy;                   /* FIELDS=COPY */
    long skip;                  /* SKIPREC */
    long size;                  /* SIZE or FILSZ, exact; -1 none */
    int vfmt;                   /* RECORD TYPE=V */
    int l1;                     /* LENGTH's first: the record's (F) or maximum (V) */
    char in[9];                 /* SORTIN and SORTOUT, as the prefix makes them */
    char out[9];
    char **rec;
    int *len;
    int n;
    int cap;
    int *ord;
    int at;
    int line;
};

static struct pli_sort *sort_e15;   /* the sort whose E15 is running */

static void sort_fail(struct pli_sort *h, const char *why) {
    if (!h->bad) {
        /* Sort/Merge's message on its SYSOUT; stderr here, on a line
         * of its own after what SYSPRINT has */
        fflush(stdout);
        if (pli_sysprint.col > 0) fputc('\n', stderr);
        fprintf(stderr, "pli: sort at line %d: %s\n", h->line, why);
        fflush(stderr);
    }
    h->bad = 1;
    h->stop = 1;
}

/* a number in a control statement; *s moved past it */
static long sort_num(const char **s, int *ok) {
    long v;
    v = 0;
    if (!pic_isdigit((unsigned char)**s)) { *ok = 0; return 0; }
    while (pic_isdigit((unsigned char)**s)) { v = v * 10 + (**s - '0'); (*s)++; }
    return v;
}

static int sort_kw(const char **s, const char *kw) {
    size_t n;
    n = strlen(kw);
    if (strncmp(*s, kw, n) != 0) return 0;
    *s = *s + n;
    return 1;
}

/* b[.x] or l[.y]: in bits */
static long sort_bits(const char **s, int *ok, int *dotted) {
    long v;
    v = sort_num(s, ok) * 8;
    *dotted = 0;
    if (**s == '.') {
        long x;
        (*s)++;
        x = sort_num(s, ok);
        if (x > 7) *ok = 0;
        v = v + x;
        *dotted = 1;
    }
    return v;
}

static const char *sort_fmts[] = { "CH", "BI", "FI", "PD", "ZD", "FL", NULL };

static int sort_fmt(const char **s, char *out) {
    int i;
    for (i = 0; sort_fmts[i]; i++)
        if (strncmp(*s, sort_fmts[i], 2) == 0) {
            out[0] = sort_fmts[i][0];
            out[1] = sort_fmts[i][1];
            out[2] = 0;
            *s = *s + 2;
            return 1;
        }
    return 0;
}

/* ' SORT FIELDS=(b,l,f,s,...)[,FORMAT=f][,SIZE=[E]m][,SKIPREC=z]...' */
static void sort_parse(struct pli_sort *h, const char *s) {
    char fmt[3];
    int ok;
    int i;
    fmt[0] = 0;
    ok = 1;
    while (*s == ' ') s++;
    if (!sort_kw(&s, "SORT ")) { sort_fail(h, "the SORT statement does not begin with SORT"); return; }
    while (*s == ' ') s++;
    if (!sort_kw(&s, "FIELDS=")) { sort_fail(h, "the SORT statement has no FIELDS"); return; }
    if (sort_kw(&s, "COPY")) h->copy = 1;
    else {
        if (*s++ != '(') { sort_fail(h, "FIELDS is not a list in parentheses"); return; }
        for (;;) {
            int db;
            int dl;
            if (h->nf == SORT_FLD) { sort_fail(h, "more than 64 control fields"); return; }
            h->f[h->nf].bit = (int)sort_bits(&s, &ok, &db) - 8;
            if (*s++ != ',') ok = 0;
            h->f[h->nf].nbits = (int)sort_bits(&s, &ok, &dl);
            if (*s++ != ',') ok = 0;
            h->f[h->nf].fmt[0] = 0;
            if (sort_fmt(&s, h->f[h->nf].fmt) && *s++ != ',') ok = 0;
            if (*s == 'A' || *s == 'D') h->f[h->nf].desc = *s++ == 'D';
            else if (ok && *s != ',' && *s != ')') { sort_fail(h, "a control field type that is not CH, BI, FI, PD, ZD or FL"); return; }
            else ok = 0;
            if (!ok || h->f[h->nf].bit < 0 || h->f[h->nf].nbits < 1) { sort_fail(h, "a control field is not b,l,f,s"); return; }
            if ((db || dl) && strcmp(h->f[h->nf].fmt, "BI") != 0 && h->f[h->nf].fmt[0]) {
                sort_fail(h, "a control field starts or ends within a byte, and is not BI");
                return;
            }
            h->nf = h->nf + 1;
            if (*s == ')') { s++; break; }
            if (*s++ != ',') { sort_fail(h, "FIELDS is not b,l,f,s, ..."); return; }
        }
    }
    while (*s == ',') {
        s++;
        if (sort_kw(&s, "FORMAT=")) {
            if (!sort_fmt(&s, fmt)) { sort_fail(h, "a control field type that is not CH, BI, FI, PD, ZD or FL"); return; }
        } else if (sort_kw(&s, "SIZE=") || sort_kw(&s, "FILSZ=")) {
            if (*s == 'E') { s++; sort_num(&s, &ok); }
            else h->size = sort_num(&s, &ok);
        } else if (sort_kw(&s, "SKIPREC=")) h->skip = sort_num(&s, &ok);
        else if (sort_kw(&s, "CKPT") || sort_kw(&s, "CHKPT") || sort_kw(&s, "NOEQUALS") || sort_kw(&s, "EQUALS")) ;
        else { sort_fail(h, "an option of the SORT statement this sort does not know"); return; }
        if (!ok) { sort_fail(h, "an option of the SORT statement without its number"); return; }
    }
    while (*s == ' ') s++;
    if (*s) { sort_fail(h, "the SORT statement goes on past its options"); return; }
    for (i = 0; i < h->nf; i++) {
        char *f;
        int nb;
        f = h->f[i].fmt;
        if (!f[0]) {
            if (!fmt[0]) { sort_fail(h, "a control field without a type, and no FORMAT"); return; }
            strcpy(f, fmt);
        } else if (fmt[0]) { sort_fail(h, "control field types and FORMAT both"); return; }
        nb = h->f[i].nbits / 8;
        if (strcmp(h->f[i].fmt, "BI") != 0 && h->f[i].nbits % 8) { sort_fail(h, "a control field's length is in bytes"); return; }
        if ((h->f[i].fmt[0] == 'F' && h->f[i].fmt[1] == 'I' && nb > 8) ||
            (h->f[i].fmt[0] == 'F' && h->f[i].fmt[1] == 'L' && nb != 4 && nb != 8) ||
            (h->f[i].fmt[0] == 'P' && nb > 16) || (h->f[i].fmt[0] == 'Z' && nb > 32) || nb > 256) {
            sort_fail(h, "a control field too long for its type");
            return;
        }
    }
}

/* ' RECORD TYPE=F|V,LENGTH=(l1[,...])' */
static void sort_record(struct pli_sort *h, const char *s) {
    int ok;
    ok = 1;
    while (*s == ' ') s++;
    if (!sort_kw(&s, "RECORD ")) { sort_fail(h, "the RECORD statement does not begin with RECORD"); return; }
    while (*s == ' ') s++;
    if (!sort_kw(&s, "TYPE=")) { sort_fail(h, "the RECORD statement has no TYPE"); return; }
    if (*s == 'F' || *s == 'V') h->vfmt = *s++ == 'V';
    else { sort_fail(h, "a record TYPE that is not F or V"); return; }
    if (*s == 'B') s++;
    while (*s == ',') {
        s++;
        if (sort_kw(&s, "LENGTH=(")) {
            if (*s != ',') h->l1 = (int)sort_num(&s, &ok);
            while (*s && *s != ')') s++;
            if (*s == ')') s++;
        } else { sort_fail(h, "an option of the RECORD statement this sort does not know"); return; }
        if (!ok) { sort_fail(h, "the RECORD statement's LENGTH is not a number"); return; }
    }
    while (*s == ' ') s++;
    if (*s) sort_fail(h, "the RECORD statement goes on past its options");
}

static char *sort_str(const char *s, int n) {
    char *b;
    b = malloc((size_t)n + 1);
    if (!b) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
    memcpy(b, s, (size_t)n);
    b[n] = 0;
    return b;
}

/* the data sets' names: SORTIN, SORTOUT, the prefix's 1-4 characters
 * in place of their first */
static void sort_names(struct pli_sort *h, const char *p, int pn) {
    int i;
    strcpy(h->in, "SORTIN");
    strcpy(h->out, "SORTOUT");
    for (i = 0; i < pn && i < 4; i++) { h->in[i] = p[i]; h->out[i] = p[i]; }
}

struct pli_sort *pli_sort_open(const char *s, int sn, const char *r, int rn, const char *p, int pn, int kind, int line) {
    struct pli_sort *h;
    char *t;
    h = calloc(1, sizeof(*h));
    if (!h) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
    h->kind = kind;
    h->size = -1;
    h->line = line;
    sort_names(h, p, pn);
    t = sort_str(s, sn);
    sort_parse(h, t);
    free(t);
    if (!h->bad) {
        t = sort_str(r, rn);
        sort_record(h, t);
        free(t);
    }
    return h;
}

/* a record in, as the RECORD statement makes it: F's padded or cut to
 * its length, V's cut to its maximum (less the four bytes of its
 * length, which a record here does not hold) */
static void sort_add(struct pli_sort *h, const char *b, int n) {
    int len;
    char *c;
    if (h->bad) return;
    if (h->skip > 0) { h->skip--; return; }
    len = n;
    if (!h->vfmt && h->l1 > 0) len = h->l1;
    if (h->vfmt && h->l1 > 4 && len > h->l1 - 4) len = h->l1 - 4;
    if (n > len) n = len;
    if (h->n == h->cap) {
        h->cap = h->cap ? h->cap * 2 : 64;
        h->rec = realloc(h->rec, sizeof(char *) * (size_t)h->cap);
        h->len = realloc(h->len, sizeof(int) * (size_t)h->cap);
        if (!h->rec || !h->len) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
    }
    c = malloc((size_t)len + 1);
    if (!c) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
    memcpy(c, b, (size_t)n);
    if (len > n) memset(c + n, ' ', (size_t)(len - n));
    h->rec[h->n] = c;
    h->len[h->n] = len;
    h->n = h->n + 1;
}

/* E15 is about to run: 1 while the sort takes records */
int pli_sort_more(struct pli_sort *h) {
    if (h->stop) return 0;
    sort_e15 = h;
    pli_rc = 0;             /* each exit's own, as F's interface has it */
    return 1;
}

/* E15 returned the record b: inserted on 12, the end on anything but
 * 12 and 16, the sort failed on 16 */
void pli_sort_put(struct pli_sort *h, const char *b, int n) {
    sort_e15 = NULL;
    if (pli_rc == 12) sort_add(h, b, n);
    else if (pli_rc == 16) sort_fail(h, "the E15 exit's return code is 16");
    else h->stop = 1;
}

/* E15 reached its END having said there are no more (F's example does) */
static int pli_sort_e15_end(void) {
    return sort_e15 && pli_rc != 12;
}

/* the byte at a record's offset k, 0 past its end */
static int sort_byte(struct pli_sort *h, int r, int k) {
    if (h->vfmt) k = k - 4;
    return k >= 0 && k < h->len[r] ? (unsigned char)h->rec[r][k] : 0;
}

static int sort_bit(struct pli_sort *h, int r, int b) {
    return (sort_byte(h, r, b / 8) >> (7 - b % 8)) & 1;
}

/* a field's bytes in the machine's order of significance: an integer */
static long long sort_fi(struct pli_sort *h, int r, int k, int n) {
    unsigned char b[8];
    unsigned long long u;
    union { int i; char c[4]; } e;
    int i;
    int little;
    e.i = 1;
    little = e.c[0] == 1;
    for (i = 0; i < n; i++) b[i] = (unsigned char)sort_byte(h, r, k + i);
    u = 0;
    for (i = 0; i < n; i++) u = (u << 8) | b[little ? n - 1 - i : i];
    if (n < 8 && (u >> (8 * n - 1)) & 1) u = u | (~0ull << (8 * n));
    return (long long)u;
}

static double sort_fl(struct pli_sort *h, int r, int k, int n) {
    unsigned char b[8];
    int i;
    for (i = 0; i < n; i++) b[i] = (unsigned char)sort_byte(h, r, k + i);
    if (n == 4) { float f; memcpy(&f, b, 4); return f; }
    { double d; memcpy(&d, b, 8); return d; }
}

/* a decimal field as its sign and 32 digits, compared as numbers */
static int sort_dec(struct pli_sort *h, int r, int k, int n, int packed, char *d) {
    int i;
    int nd;
    int neg;
    char t[40];
    nd = 0;
    neg = 0;
    if (packed) {
        for (i = 0; i < n; i++) {
            int c;
            c = sort_byte(h, r, k + i);
            t[nd++] = (char)((c >> 4) & 15);
            if (i < n - 1) t[nd++] = (char)(c & 15);
            else neg = (c & 15) == 0xD || (c & 15) == 0xB;
        }
    } else {
        for (i = 0; i < n; i++) {
            int c;
            c = sort_byte(h, r, k + i);
            if (c >= '0' && c <= '9') t[nd++] = (char)(c - '0');
            else if (c == '-') neg = 1;
            else if (i == n - 1 && (c >> 4) == 0xD && (c & 15) <= 9) { t[nd++] = (char)(c & 15); neg = 1; }
        }
    }
    for (i = 0; i < 32; i++) d[i] = 0;
    for (i = 0; i < nd && i < 32; i++) d[31 - i] = t[nd - 1 - i] > 9 ? 0 : t[nd - 1 - i];
    for (i = 0; i < 32; i++) if (d[i]) return neg ? -1 : 1;
    return 0;
}

static int sort_cmp1(struct pli_sort *h, int a, int b) {
    int i;
    for (i = 0; i < h->nf; i++) {
        int c;
        int k;
        int n;
        char *f;
        c = 0;
        f = h->f[i].fmt;
        k = h->f[i].bit / 8;
        n = h->f[i].nbits / 8;
        if (f[0] == 'C') {
            int j;
            for (j = 0; j < n && !c; j++) c = sort_byte(h, a, k + j) - sort_byte(h, b, k + j);
        } else if (f[0] == 'B') {
            int j;
            for (j = 0; j < h->f[i].nbits && !c; j++) c = sort_bit(h, a, h->f[i].bit + j) - sort_bit(h, b, h->f[i].bit + j);
        } else if (f[0] == 'F' && f[1] == 'I') {
            long long x;
            long long y;
            x = sort_fi(h, a, k, n);
            y = sort_fi(h, b, k, n);
            c = x < y ? -1 : x > y;
        } else if (f[0] == 'F') {
            double x;
            double y;
            x = sort_fl(h, a, k, n);
            y = sort_fl(h, b, k, n);
            c = x < y ? -1 : x > y;
        } else {
            char x[32];
            char y[32];
            int sx;
            int sy;
            int j;
            sx = sort_dec(h, a, k, n, f[0] == 'P', x);
            sy = sort_dec(h, b, k, n, f[0] == 'P', y);
            if (sx != sy) c = sx < sy ? -1 : 1;
            else {
                for (j = 0; j < 32 && !c; j++) c = x[j] - y[j];
                if (sx < 0) c = -c;
            }
        }
        if (c) return h->f[i].desc ? -c : c;
    }
    return 0;
}

/* a merge sort of the records' order: equal keys keep theirs */
static void sort_merge(struct pli_sort *h, int *o, int *t, int n) {
    int m;
    int i;
    int j;
    int k;
    if (n < 2) return;
    m = n / 2;
    sort_merge(h, o, t, m);
    sort_merge(h, o + m, t, n - m);
    i = 0; j = m; k = 0;
    while (i < m && j < n) t[k++] = sort_cmp1(h, o[j], o[i]) < 0 ? o[j++] : o[i++];
    while (i < m) t[k++] = o[i++];
    while (j < n) t[k++] = o[j++];
    memcpy(o, t, sizeof(int) * (size_t)n);
}

/* SORTIN read (A, C), the records sorted, SORTOUT written (A, B) */
void pli_sort_run(struct pli_sort *h) {
    int i;
    int *t;
    sort_e15 = NULL;
    if (!h->bad && (h->kind == 1 || h->kind == 3)) {
        FILE *fp;
        fp = fopen(dataset_path(h->in), "rb");
        if (!fp) { char m[64]; sprintf(m, "%s cannot be opened", h->in); sort_fail(h, m); }
        else {
            int len;
            while (!h->bad && get_n(fp, 4, &len)) {
                char *b;
                b = malloc((size_t)len + 1);
                if (!b) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
                if (fread(b, 1, (size_t)len, fp) != (size_t)len) { free(b); sort_fail(h, "a record of SORTIN is cut short"); break; }
                sort_add(h, b, len);
                free(b);
            }
            fclose(fp);
        }
    }
    if (h->bad) return;
    if (h->size >= 0 && h->n != h->size) { sort_fail(h, "not the number of records SIZE or FILSZ gives"); return; }
    h->ord = malloc(sizeof(int) * (size_t)(h->n + 1));
    t = malloc(sizeof(int) * (size_t)(h->n + 1));
    if (!h->ord || !t) { fprintf(stderr, "pli: no storage for the sort\n"); exit(1); }
    for (i = 0; i < h->n; i++) h->ord[i] = i;
    if (!h->copy) sort_merge(h, h->ord, t, h->n);
    free(t);
    h->stop = 0;
    if (h->kind == 1 || h->kind == 2) {
        FILE *fp;
        fp = fopen(dataset_path(h->out), "wb");
        if (!fp) { char m[64]; sprintf(m, "%s cannot be opened", h->out); sort_fail(h, m); return; }
        for (i = 0; i < h->n; i++) {
            put_n(fp, h->len[h->ord[i]], 4);
            fwrite(h->rec[h->ord[i]], 1, (size_t)h->len[h->ord[i]], fp);
        }
        fclose(fp);
    }
}

/* the next sorted record for E35: 1 if there is one */
int pli_sort_next(struct pli_sort *h) {
    if (h->bad || h->stop || !h->ord || h->at >= h->n) return 0;
    h->at = h->at + 1;
    pli_rc = 0;
    return 1;
}

char *pli_sort_rec(struct pli_sort *h) { return h->rec[h->ord[h->at - 1]]; }

int pli_sort_len(struct pli_sort *h) { return h->len[h->ord[h->at - 1]]; }

/* E35 returned: 8 stops the records, 16 fails the sort */
void pli_sort_got(struct pli_sort *h) {
    if (pli_rc == 8) h->stop = 1;
    else if (pli_rc == 16) sort_fail(h, "the E35 exit's return code is 16");
}

/* the end: the sort's return code, 0 or 16 */
int pli_sort_close(struct pli_sort *h) {
    int i;
    int rc;
    rc = h->bad ? 16 : 0;
    for (i = 0; i < h->n; i++) free(h->rec[i]);
    free(h->rec);
    free(h->len);
    free(h->ord);
    if (sort_e15 == h) sort_e15 = NULL;
    free(h);
    return rc;
}

static void rec_add(struct pli_recds *d, int at, const char *key, int klen, const char *data, int len) {
    struct pli_rec *r;
    if (d->n == d->cap) {
        d->cap = d->cap ? d->cap * 2 : 16;
        d->r = realloc(d->r, (size_t)d->cap * sizeof(struct pli_rec));
        if (!d->r) { fprintf(stderr, "pli: no storage for a dataset\n"); exit(1); }
    }
    memmove(d->r + at + 1, d->r + at, (size_t)(d->n - at) * sizeof(struct pli_rec));
    r = &d->r[at];
    r->klen = klen;
    r->key = NULL;
    if (key) {
        r->key = malloc((size_t)klen + 1);
        if (!r->key) { fprintf(stderr, "pli: no storage for a dataset\n"); exit(1); }
        memcpy(r->key, key, (size_t)klen);
    }
    r->len = len;
    r->data = malloc((size_t)len + 1);
    if (!r->data) { fprintf(stderr, "pli: no storage for a dataset\n"); exit(1); }
    memcpy(r->data, data, (size_t)len);
    d->n = d->n + 1;
}

static int rec_load(struct pli_file *f) {
    FILE *fp;
    int keyed;
    fp = (FILE *)f->fp;
    keyed = (f->oattrs & F_KEYED) != 0;
    for (;;) {
        int klen;
        int len;
        char *k;
        char *b;
        klen = 0;
        k = NULL;
        if (keyed) {
            if (!get_n(fp, 2, &klen)) break;
            k = malloc((size_t)klen + 1);
            if (!k || fread(k, 1, (size_t)klen, fp) != (size_t)klen) { free(k); return 0; }
            if (!get_n(fp, 4, &len)) { free(k); return 0; }
        } else if (!get_n(fp, 4, &len)) break;
        b = malloc((size_t)len + 1);
        if (!b || fread(b, 1, (size_t)len, fp) != (size_t)len) { free(k); free(b); return 0; }
        rec_add(f->rds, f->rds->n, k, klen, b, len);
        free(k);
        free(b);
    }
    return 1;
}

/* SYSIN as a RECORD file, from standard input: the card reader's
 * records, a card to each line -- 80 columns, the line's characters and
 * blanks after them (a longer line is a longer record); a carriage
 * return before the newline is not one of them.  rec_load would have
 * read the first four characters as a length. */
static int card_load(struct pli_file *f) {
    FILE *fp;
    char *b;
    int cap;
    int len;
    int c;
    fp = (FILE *)f->fp;
    cap = 128;
    b = malloc((size_t)cap);
    if (!b) return 0;
    for (;;) {
        len = 0;
        c = getc(fp);
        if (c == EOF) break;
        while (c != EOF && c != '\n') {
            if (len + 1 >= cap) {
                char *nb;
                nb = realloc(b, (size_t)cap * 2);
                if (!nb) { free(b); return 0; }
                b = nb;
                cap = cap * 2;
            }
            b[len++] = (char)c;
            c = getc(fp);
        }
        if (len > 0 && b[len - 1] == '\r') len = len - 1;
        while (len < 80) b[len++] = ' ';
        rec_add(f->rds, f->rds->n, NULL, 0, b, len);
        if (c == EOF) break;
    }
    free(b);
    return 1;
}

static void rec_save(struct pli_file *f) {
    FILE *fp;
    int i;
    struct pli_recds *d;
    d = f->rds;
    fp = (FILE *)f->fp;
    if (!fp || !d) return;
    if (f->oattrs & F_UPDATE) {
        /* rewritten whole: the dataset opened again, empty */
        fclose(fp);
        fp = fopen(dataset_path(f->title), "wb");
        f->fp = fp;
        if (!fp) { pli_raise(C_ERROR, 1011, io_line, NULL, "the dataset cannot be written back"); return; }
    }
    for (i = 0; i < d->n; i++) {
        if (f->oattrs & F_KEYED) {
            put_n(fp, d->r[i].klen, 2);
            fwrite(d->r[i].key, 1, (size_t)d->r[i].klen, fp);
        }
        put_n(fp, d->r[i].len, 4);
        fwrite(d->r[i].data, 1, (size_t)d->r[i].len, fp);
    }
}

static void rec_free(struct pli_file *f) {
    int i;
    if (!f->rds) return;
    for (i = 0; i < f->rds->n; i++) { free(f->rds->r[i].key); free(f->rds->r[i].data); }
    free(f->rds->r);
    free(f->rds);
    f->rds = NULL;
}

/* KEY, RECORD (and ONKEY) (8.4.1 Case 3.2) */
static void raise_io_key(struct pli_file *f, int k, int oncode, int line, const char *key, int klen, const char *detail) {
    onkey_s = key;
    onkey_n = klen;
    raise_io(f, k, oncode, line, detail);
    onkey_s = NULL;
}

/* keys compare as characters, the shorter padded with blanks */
static int key_cmp(const char *a, int na, const char *b, int nb) {
    int i;
    int n;
    n = na > nb ? na : nb;
    for (i = 0; i < n; i++) {
        unsigned char ca;
        unsigned char cb;
        ca = i < na ? (unsigned char)a[i] : ' ';
        cb = i < nb ? (unsigned char)b[i] : ' ';
        if (ca != cb) return ca < cb ? -1 : 1;
    }
    return 0;
}

/* the record with key k, or where it would go (*found 0) */
static int key_find(struct pli_recds *d, const char *k, int kn, int *found) {
    int lo;
    int hi;
    lo = 0;
    hi = d->n;
    while (lo < hi) {
        int mid;
        int c;
        mid = (lo + hi) / 2;
        c = key_cmp(d->r[mid].key, d->r[mid].klen, k, kn);
        if (c == 0) { *found = 1; return mid; }
        if (c < 0) lo = mid + 1; else hi = mid;
    }
    *found = 0;
    return lo;
}

/* the implicit opening of READ, WRITE, REWRITE, DELETE (8.7.1.1 Step 4
 * and the like): RECORD, and INPUT or OUTPUT unless the file is UPDATE */
void pli_rec_begin(struct pli_file *f, int which, int line) {
    int a;
    io_line = line;
    a = F_RECORD;
    if (!(f->attrs & (F_UPDATE | F_EXCLUSIVE))) a = a | (which == 0 ? F_INPUT : which == 1 ? F_OUTPUT : 0);
    if (which >= 2) a = a | F_UPDATE;
    if (which == 4) a = a | F_EXCLUSIVE;          /* UNLOCK's implicit opening */
    if (!f->open && !file_open(f, a, NULL, 0, -1, -1)) {
        raise_io(f, IO_UNDEFINEDFILE, 84, line, "the file cannot be opened");
        if (!f->open) pli_raise(C_ERROR, 84, line, NULL, "the file is not open after UNDEFINEDFILE");
    }
    if (!(f->oattrs & F_RECORD))
        pli_raise(C_ERROR, 1009, line, NULL, "a record statement on a file not open for RECORD");
    io_cur = f;
}

/* EXCLUSIVE files (IBM's, GC28-8201-4 Chapter 15): SLOW-32 runs one
 * task, so a record a READ locks is its own and no statement waits;
 * NOLOCK and UNLOCK change nothing.  Both want an EXCLUSIVE file, as
 * PL/I (F) has it: else ERROR, ONCODE 1009 */
void pli_nolock(struct pli_file *f, int line) {
    if (f->open && !(f->oattrs & F_EXCLUSIVE))
        pli_raise(C_ERROR, 1009, line, NULL, "READ NOLOCK on a file not EXCLUSIVE");
}

/* DELAY(n) (GC28-8201-4 Section J): n milliseconds, none for n <= 0
 * (on SLOW-32 the emulator's sleep service, by the C library's
 * nanosleep; on MVS pli370's STIMER) */
void pli_delay(int ms, int line) {
    struct timespec t;
    (void)line;
    if (ms <= 0) return;
    fflush(stdout);
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&t, NULL);
}

void pli_unlock(struct pli_file *f, int line) {
    if (f->open && !(f->oattrs & F_EXCLUSIVE))
        pli_raise(C_ERROR, 1009, line, NULL, "UNLOCK on a file not EXCLUSIVE");
}

/* READ (8.7.1.2): to the record, the next or the key's; -1 when ENDFILE
 * or KEY ended the statement, else the record's length */
int pli_read(struct pli_file *f, const char *k, int kn, int haskey, int line) {
    struct pli_recds *d;
    io_line = line;
    if (!(f->oattrs & (F_INPUT | F_UPDATE))) { pli_raise(C_ERROR, 1001, line, NULL, "READ from a file not open for INPUT or UPDATE"); return -1; }
    d = f->rds;
    if (f->rbuf) { free(f->rbuf); f->rbuf = NULL; }
    if (haskey) {
        int found;
        int at;
        if (!(f->oattrs & F_KEYED)) { pli_raise(C_ERROR, 1009, line, NULL, "READ KEY on a file not KEYED"); return -1; }
        at = key_find(d, k, kn, &found);
        if (!found) { raise_io_key(f, IO_KEY, 51, line, k, kn, "no record has the key"); return -1; }
        f->rpos = at;
    } else {
        if (!(f->oattrs & F_SEQUENTIAL)) { pli_raise(C_ERROR, 1009, line, NULL, "READ without KEY on a DIRECT file"); return -1; }
        if (f->rpos + 1 >= d->n) { f->rpos = d->n; raise_io(f, IO_ENDFILE, 70, line, NULL); return -1; }
        f->rpos = f->rpos + 1;
    }
    return d->r[f->rpos].len;
}

/* READ INTO: the record's bytes, or RECORD when the sizes differ
 * (8.7.1.2 Case 5.1.2.2) */
void pli_read_into(struct pli_file *f, void *dst, int n, int line) {
    struct pli_rec *r;
    r = &f->rds->r[f->rpos];
    if (r->len != n) {
        raise_io_key(f, IO_RECORD, r->len > n ? 21 : 22, line, r->key, r->klen,
                     r->len < n ? "the record is smaller than the variable" : "the record is larger than the variable");
        return;
    }
    memcpy(dst, r->data, (size_t)n);
}

/* READ INTO a CHARACTER VARYING: the record is its new value, and its
 * length the record's; one longer than the maximum length raises
 * RECORD 21 (the variable smaller), the variable left as it was */
void pli_read_into_var(struct pli_file *f, void *dst, int max, int line) {
    struct pli_rec *r;
    unsigned short n;
    r = &f->rds->r[f->rpos];
    if (r->len > max) {
        raise_io_key(f, IO_RECORD, 21, line, r->key, r->klen, "the record is longer than the VARYING string's maximum");
        return;
    }
    n = (unsigned short)r->len;
    memcpy(dst, &n, 2);
    memcpy((char *)dst + 2, r->data, (size_t)r->len);
}

/* READ SET: the record in an allocated buffer (Case 5.2) */
void *pli_read_set(struct pli_file *f) {
    struct pli_rec *r;
    r = &f->rds->r[f->rpos];
    f->rbuf = malloc((size_t)r->len + 1);
    if (!f->rbuf) { pli_raise(C_STORAGE, 454, io_line, NULL, "no storage for READ SET"); return NULL; }
    memcpy(f->rbuf, r->data, (size_t)r->len);
    return f->rbuf;
}

/* KEYTO: the record's key */
char *pli_read_keyto(struct pli_file *f, int *n) {
    struct pli_rec *r;
    r = &f->rds->r[f->rpos];
    *n = r->klen;
    return r->key ? r->key : "";
}

/* the record, to the dataset: appended, or by its key; KEY for a key
 * there already */
static void rec_put(struct pli_file *f, const void *src, int n, const char *k, int kn, int haskey, int line) {
    struct pli_recds *d;
    d = f->rds;
    if (haskey) {
        int found;
        int at;
        at = key_find(d, k, kn, &found);
        if (found) { raise_io_key(f, IO_KEY, 52, line, k, kn, "a record has the key already"); return; }
        rec_add(d, at, k, kn, (const char *)src, n);
        f->rpos = at;
    } else {
        rec_add(d, d->n, NULL, 0, (const char *)src, n);
        f->rpos = d->n - 1;
    }
    f->rdirty = 1;
}

/* LOCATE's record, if one waits, written: before the next LOCATE,
 * WRITE or CLOSE of the file (GC28-8201-4, LOCATE rule 2) */
static void loc_flush(struct pli_file *f) {
    char *b;
    char *k;
    b = f->lbuf;
    if (!b) return;
    k = f->lkey;
    f->lbuf = NULL;
    f->lkey = NULL;
    rec_put(f, b + f->lpad, f->llen, k, f->lklen, f->lhaskey, f->lline);
    free(b);
    free(k);
}

static int rec_out_check(struct pli_file *f, int haskey, int line, const char *what) {
    if (!(f->oattrs & (F_OUTPUT | F_UPDATE))) {
        pli_raise(C_ERROR, 1000, line, NULL, what[0] == 'W' ? "WRITE to a file not open for OUTPUT or UPDATE"
                                                             : "LOCATE on a file not open for OUTPUT");
        return 0;
    }
    if (!!haskey != !!(f->oattrs & F_KEYED)) {
        pli_raise(C_ERROR, 1009, line, NULL, haskey ? "KEYFROM on a file not KEYED"
                  : what[0] == 'W' ? "WRITE to a KEYED file needs KEYFROM" : "LOCATE on a KEYED file needs KEYFROM");
        return 0;
    }
    return 1;
}

/* WRITE (8.7.2.2) */
void pli_write(struct pli_file *f, const void *src, int n, const char *k, int kn, int haskey, int line) {
    io_line = line;
    if (f->rbuf) { free(f->rbuf); f->rbuf = NULL; }
    if (!rec_out_check(f, haskey, line, "WRITE")) return;
    loc_flush(f);
    io_line = line;
    rec_put(f, src, n, k, kn, haskey, line);
}

/* LOCATE (GC28-8201-4): the record before it written, then n bytes
 * for the next, zeroed, pad bytes before them (str_pad's), their
 * address returned -- NULL when the statement ended in an error */
void *pli_locate(struct pli_file *f, int n, int pad, const char *k, int kn, int haskey, int line) {
    char *b;
    io_line = line;
    if (!rec_out_check(f, haskey, line, "LOCATE")) return NULL;
    if ((f->oattrs & F_UPDATE) || !(f->oattrs & F_SEQUENTIAL)) {
        pli_raise(C_ERROR, 1009, line, NULL, "LOCATE is for a SEQUENTIAL OUTPUT file");
        return NULL;
    }
    loc_flush(f);
    io_line = line;
    if (n < 0) n = 0;
    b = calloc((size_t)n + (size_t)pad + 1, 1);
    if (!b) { pli_raise(C_STORAGE, 454, line, NULL, "no storage for LOCATE"); return NULL; }
    f->lkey = NULL;
    if (haskey) {
        f->lkey = malloc((size_t)kn + 1);
        if (!f->lkey) { free(b); pli_raise(C_STORAGE, 454, line, NULL, "no storage for LOCATE"); return NULL; }
        memcpy(f->lkey, k, (size_t)kn);
    }
    f->lbuf = b;
    f->lpad = pad;
    f->llen = n;
    f->lklen = kn;
    f->lhaskey = haskey;
    f->lline = line;
    return b + pad;
}

/* READ IGNORE(n) (GC28-8201-4): n records passed over; ENDFILE ends
 * the statement at the end of the dataset */
void pli_read_ignore(struct pli_file *f, int n, int line) {
    struct pli_recds *d;
    io_line = line;
    if (!(f->oattrs & (F_INPUT | F_UPDATE))) { pli_raise(C_ERROR, 1001, line, NULL, "READ from a file not open for INPUT or UPDATE"); return; }
    if (!(f->oattrs & F_SEQUENTIAL)) { pli_raise(C_ERROR, 1009, line, NULL, "READ IGNORE on a DIRECT file"); return; }
    if (f->rbuf) { free(f->rbuf); f->rbuf = NULL; }
    d = f->rds;
    for (; n > 0; n--) {
        if (f->rpos + 1 >= d->n) { f->rpos = d->n; raise_io(f, IO_ENDFILE, 70, line, NULL); return; }
        f->rpos = f->rpos + 1;
    }
}

/* REWRITE (8.7.3.2): the key's record, or the one last read */
void pli_rewrite(struct pli_file *f, const void *src, int n, int hasfrom, const char *k, int kn, int haskey, int line) {
    struct pli_rec *r;
    int at;
    io_line = line;
    if (!(f->oattrs & F_UPDATE)) { pli_raise(C_ERROR, 1007, line, NULL, "REWRITE to a file not open for UPDATE"); return; }
    if (haskey) {
        int found;
        at = key_find(f->rds, k, kn, &found);
        if (!found) { raise_io_key(f, IO_KEY, 51, line, k, kn, "no record has the key"); return; }
    } else {
        at = f->rpos;
        if (at < 0 || at >= f->rds->n) { pli_raise(C_ERROR, 1007, line, NULL, "REWRITE without a record read"); return; }
    }
    r = &f->rds->r[at];
    if (hasfrom) {
        free(r->data);
        r->data = malloc((size_t)n + 1);
        if (!r->data) { fprintf(stderr, "pli: no storage\n"); exit(1); }
        memcpy(r->data, src, (size_t)n);
        r->len = n;
    } else if (f->rbuf) {
        memcpy(r->data, f->rbuf, (size_t)r->len);
    }
    f->rdirty = 1;
}

/* DELETE (8.7.4.2): the key's record, or the one last read */
void pli_delete(struct pli_file *f, const char *k, int kn, int haskey, int line) {
    struct pli_recds *d;
    int at;
    io_line = line;
    d = f->rds;
    if (!(f->oattrs & F_UPDATE)) { pli_raise(C_ERROR, 1009, line, NULL, "DELETE on a file not open for UPDATE"); return; }
    if (haskey) {
        int found;
        at = key_find(d, k, kn, &found);
        if (!found) { raise_io_key(f, IO_KEY, 51, line, k, kn, "no record has the key"); return; }
    } else {
        at = f->rpos;
        if (at < 0 || at >= d->n) { pli_raise(C_ERROR, 1009, line, NULL, "DELETE without a record read"); return; }
    }
    free(d->r[at].key);
    free(d->r[at].data);
    memmove(d->r + at, d->r + at + 1, (size_t)(d->n - at - 1) * sizeof(struct pli_rec));
    d->n = d->n - 1;
    if (f->rpos >= at) f->rpos = f->rpos - 1;     /* the next READ, the record after */
    f->rdirty = 1;
}

char *pli_onkey(int *n) {
    int i;
    for (i = on_n - 1; i >= 0; i--)
        if (on_st[i].kind == K_INT) {
            if (!on_st[i].onkey) break;
            *n = on_st[i].onkeylen;
            return on_st[i].onkey;
        }
    *n = 0;
    return "";
}

