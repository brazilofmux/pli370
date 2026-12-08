/* pli_pic.h -- pictures (G 4.6.6, 9.6.2; PL/I (F)'s character-string
 * and floating-point ones, GC28-8201-4 Section D), shared by the
 * compiler (to check a picture and find its precision and length) and
 * the run time (to edit values into it and to validate strings
 * against it).  Plain C: no allocation, characters only by literal
 * (pli370 compiles the run time for EBCDIC, where letters are not
 * contiguous; digits are).
 *
 * A picture is held expanded: repetition factors written out, so
 * "(3)Z9V.(2)9" is "ZZZ9V.99".  Its elements are single characters,
 * the two-character CR and DB, and insertion strings <...> (in which
 * << is a <, <> a >).  The currency symbol, the implementation's, is
 * $.
 */

#define PIC_MAX 128

typedef struct {
    char k;          /* the element: 9 Z * $ S + - ( ) V B / . , > , C (CR), D (DB), < (an insertion string),
                      * PL/I (F)'s T I R (a digit, its sign overpunched) and Y (a digit, 0 as a blank) */
    char ins[PIC_MAX];  /* an insertion string's symbols */
    int nins;
} PicEl;

typedef struct {
    PicEl el[PIC_MAX];
    int n;
    int p;           /* digit positions: the precision */
    int q;           /* those after V: the scale */
    int nc;          /* the associated character-string length */
    int hasnine;
    int hasstar;
    int signed_;     /* an S + - ( CR or DB: it holds negative values */
    int sf;          /* PL/I (F)'s F(n), the scaling factor: the value is the
                      * character string's times 10**n (q is less by n) */
    int hassf;       /* it has one, F(0) too */
} Pic;

static int pic_upper(int c) {
    switch (c) {
    case 'z': return 'Z';
    case 's': return 'S';
    case 'v': return 'V';
    case 'b': return 'B';
    case 'c': return 'C';
    case 'r': return 'R';
    case 'd': return 'D';
    case 'e': return 'E';
    case 't': return 'T';
    case 'i': return 'I';
    case 'y': return 'Y';
    case 'f': return 'F';
    default: return c;
    }
}

static int pic_isdigit(int c) {
    return c == '0' || c == '1' || c == '2' || c == '3' || c == '4' || c == '5' || c == '6' || c == '7' ||
           c == '8' || c == '9';
}

/* expand repetition factors (G 4.6.6 Step 2) into out, at most cap-1
 * characters; -1 if the picture is malformed */
static int pic_expand(const char *s, int n, char *out, int cap) {
    int i;
    int k;
    k = 0;
    i = 0;
    while (i < n) {
        int rep;
        rep = 1;
        if (s[i] == '(' && i + 1 < n && pic_isdigit((unsigned char)s[i + 1])) {
            int j;
            int v;
            j = i + 1;
            v = 0;
            while (j < n && pic_isdigit((unsigned char)s[j])) { v = v * 10 + (s[j] - '0'); j++; }
            if (j < n && s[j] == ')') {
                if (v == 0) return -1;            /* Step 2: not zero */
                rep = v;
                i = j + 1;
                if (i >= n || s[i] == '<') return -1;  /* nor an insertion string */
            }
        }
        if (pic_upper((unsigned char)s[i]) == 'F' && i + 1 < n && s[i + 1] == '(') {
            /* the scaling factor F(n), as it is, but F in capitals */
            if (k + 1 >= cap) return -1;
            out[k++] = 'F';
            i++;
            while (i < n && s[i] != ')') {
                if (k + 1 >= cap) return -1;
                out[k++] = s[i++];
            }
            if (i >= n || k + 1 >= cap) return -1;
            out[k++] = s[i++];
            continue;
        }
        if (s[i] == '<') {
            /* an insertion string, as it is */
            int j;
            j = i + 1;
            while (j < n && !(s[j] == '>' && !(s[j - 1] == '<' && j - 1 > i && (j - 2 == i || s[j - 2] != '<')))) j++;
            if (j >= n) return -1;
            if (k + (j - i + 1) >= cap) return -1;
            while (i <= j) out[k++] = s[i++];
            continue;
        }
        {
            int w;
            int t;
            w = (pic_upper((unsigned char)s[i]) == 'C' || pic_upper((unsigned char)s[i]) == 'D') ? 2 : 1;
            if (i + w > n) return -1;
            for (t = 0; t < rep; t++) {
                int u;
                if (k + w >= cap) return -1;
                for (u = 0; u < w; u++) out[k++] = (char)pic_upper((unsigned char)s[i + u]);
            }
            i = i + w;
        }
    }
    out[k] = 0;
    return k;
}

/* T I R: a digit position whose sign is overpunched -- T always, I
 * when the value is >= 0, R when it is < 0.  The overpunched digits
 * are the card code's 12- and 11-zone ones, which as characters are
 * { A-I and } J-R (EBCDIC C0-C9 and D0-D9; ASCII has the same
 * graphics) */
static int pic_isover(char k) {
    return k == 'T' || k == 'I' || k == 'R';
}

static char pic_over(char k, char d, int sgn) {
    if (k == 'T' || (k == 'I' && sgn >= 0) || (k == 'R' && sgn < 0))
        return sgn >= 0 ? "{ABCDEFGHI"[d - '0'] : "}JKLMNOPQR"[d - '0'];
    return d;
}

/* the digit an overpunched character holds ('0'-'9', the character
 * itself if a digit), 0 if none */
static char pic_unover(int c) {
    int i;
    if (pic_isdigit(c)) return (char)c;
    for (i = 0; i < 10; i++)
        if (c == "{ABCDEFGHI"[i] || c == "}JKLMNOPQR"[i]) return (char)('0' + i);
    return 0;
}

/* the elements of an expanded picture, and what they make (G 9.6.2):
 * 0 if it is not a numeric picture this implementation takes */
static int pic_parse(Pic *pc, const char *s, int n) {
    int i;
    int afterv;
    int seen[256];
    int c;
    pc->n = 0;
    pc->p = 0;
    pc->q = 0;
    pc->nc = 0;
    pc->hasnine = 0;
    pc->hasstar = 0;
    pc->signed_ = 0;
    pc->sf = 0;
    pc->hassf = 0;
    for (i = 0; i < 256; i++) seen[i] = 0;
    afterv = 0;
    i = 0;
    while (i < n) {
        PicEl *e;
        if (pic_upper((unsigned char)s[i]) == 'F') {
            /* F(n), signed, last of all (GC28-8201-4 Section D) */
            int neg;
            int v;
            int nd;
            i++;
            if (i >= n || s[i] != '(') return 0;
            i++;
            neg = 0;
            if (i < n && (s[i] == '+' || s[i] == '-')) { neg = s[i] == '-'; i++; }
            v = 0;
            nd = 0;
            while (i < n && pic_isdigit((unsigned char)s[i])) {
                v = v * 10 + (s[i] - '0');
                if (v > 999) return 0;
                i++;
                nd++;
            }
            if (!nd || i >= n || s[i] != ')' || i + 1 != n) return 0;
            i++;
            pc->sf = neg ? -v : v;
            pc->hassf = 1;
            continue;
        }
        if (pc->n >= PIC_MAX) return 0;
        e = &pc->el[pc->n++];
        e->nins = 0;
        c = pic_upper((unsigned char)s[i]);
        if (c == '<') {
            i++;
            e->k = '<';
            while (i < n) {
                if (s[i] == '<' && i + 1 < n && s[i + 1] == '<') { e->ins[e->nins++] = '<'; i += 2; continue; }
                if (s[i] == '<' && i + 1 < n && s[i + 1] == '>') { e->ins[e->nins++] = '>'; i += 2; continue; }
                if (s[i] == '>') { i++; break; }
                if (e->nins >= PIC_MAX - 1) return 0;
                e->ins[e->nins++] = s[i++];
            }
            pc->nc += e->nins;
            continue;
        }
        if (c == 'C' || c == 'D') {
            if (i + 1 >= n || pic_upper((unsigned char)s[i + 1]) != (c == 'C' ? 'R' : 'B')) return 0;
            e->k = (char)c;
            pc->nc += 2;
            pc->signed_ = 1;
            i += 2;
            continue;
        }
        switch (c) {
        case '9': case 'Z': case '*': case '$': case 'S': case '+': case '-': case '(': case ')':
        case 'V': case 'B': case '/': case '.': case ',': case '>':
        case 'T': case 'I': case 'R': case 'Y':
            break;
        default:
            return 0;
        }
        e->k = (char)c;
        i++;
        if (c == 'V') { if (afterv) return 0; afterv = 1; continue; }
        pc->nc += 1;
        if (c == '9' || c == 'T' || c == 'I' || c == 'R') pc->hasnine = 1;
        if (c == 'T' || c == 'I' || c == 'R') pc->signed_ = 1;
        if (c == '*') pc->hasstar = 1;
        if (c == 'S' || c == '+' || c == '-' || c == '(') pc->signed_ = 1;
        /* digit positions: 9 Z *, a drifting character after its first,
         * and > (a drifting insertion string's) */
        if (c == '9' || c == 'Z' || c == '*' || c == '>' || c == 'T' || c == 'I' || c == 'R' || c == 'Y' ||
            ((c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') && seen[c])) {
            pc->p++;
            if (afterv) pc->q++;
        }
        if (c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') seen[c] = 1;
    }
    if (pc->p < 1 || pc->p > 15) return 0;       /* G 1.5.2 item 18: FIXED DECIMAL's 15 */
    pc->q = pc->q - pc->sf;
    if (pc->q < -128 || pc->q > 127) return 0;    /* the scales this implementation holds */
    /* <lparen> and <rparen> come as a pair, the ) last (the fields of
     * CREATE-NUMERIC-PICTURE): a ) is no sign of its own, so '999)'
     * would hold a negative value with no place for its sign */
    for (i = 0, c = 0; i < pc->n; i++) if (pc->el[i].k == ')') c++;
    if (c > 1 || seen['('] != (c == 1 && pc->el[pc->n - 1].k == ')')) return 0;
    /* one overpunched sign, and no other sign beside it (GC28-8201-4
     * Section D) */
    for (i = 0, c = 0; i < pc->n; i++) if (pic_isover(pc->el[i].k)) c++;
    if (c > 1) return 0;
    if (c == 1)
        for (i = 0; i < pc->n; i++) {
            char k;
            k = pc->el[i].k;
            if (k == 'S' || k == '+' || k == '-' || k == '(' || k == 'C' || k == 'D') return 0;
        }
    return 1;
}

/* is element i a drifting character (G 9.6.2.2 Cases 4.3-4.5): one of
 * $ S + - ( appearing more than once */
static int pic_count(Pic *pc, char k) {
    int i;
    int n;
    n = 0;
    for (i = 0; i < pc->n; i++)
        if (pc->el[i].k == k) n++;
    return n;
}

static int pic_first(Pic *pc, int i) {
    int j;
    for (j = 0; j < i; j++)
        if (pc->el[j].k == pc->el[i].k) return 0;
    return 1;
}

/* Figure 26: a sign or currency character's symbol */
static char pic_sign(char k, int sgn) {
    switch (k) {
    case 'S': return sgn < 0 ? '-' : '+';
    case '+': return sgn < 0 ? ' ' : '+';
    case '-': return sgn < 0 ? '-' : ' ';
    case '(': return sgn < 0 ? '(' : ' ';
    default: return '$';
    }
}

/* EDIT-NUMERIC-PICTURE-FIELD (G 9.6.2.2): digits d[0..p-1] (characters
 * '0'-'9') and sign sgn into out[0..nc-1].  Returns 0 where Step 1
 * raises SIZE: a negative value with no place for its sign */
static int pic_edit(Pic *pc, const char *d, int sgn, char *out) {
    int i;
    int j;
    int k;
    int supon;
    char stype;        /* the suppression-type: 0 none yet, 1 a typeless one (after V) */
    int stype_ins;     /* ... an insertion string's: its element */
    int ok;
    ok = 1;
    if (sgn < 0 && !pc->signed_) ok = 0;
    /* Step 2 */
    if (!pc->hasnine) {
        int all0;
        all0 = 1;
        for (j = 0; j < pc->p; j++)
            if (d[j] != '0') all0 = 0;
        if (all0) {
            for (k = 0; k < pc->nc; k++) out[k] = pc->hasstar ? '*' : ' ';
            return ok;
        }
    }
    supon = 0;
    stype = 0;
    stype_ins = -1;
    j = 0;
    k = 0;
    for (i = 0; i < pc->n; i++) {
        PicEl *e;
        char c;
        e = &pc->el[i];
        c = e->k;
        if (c == '9' || c == 'T' || c == 'I' || c == 'R' || c == 'Y') {
            if (supon) goto step7_9;
            out[k++] = d[j++];
            goto digit9;
step7_9:
            /* Step 7, then 4.1.2 */
            supon = 0;
            if (stype == '$' || stype == 'S' || stype == '+' || stype == '-' || stype == '(') out[k - 1] = pic_sign(stype, sgn);
            else if (stype == '<') {
                int m;
                int t;
                PicEl *is;
                is = &pc->el[stype_ins];
                k = k - is->nins;
                for (t = 0; t < is->nins; t++) out[k + t] = ' ';
                for (m = 0; m < is->nins; m++) out[k++] = is->ins[m];
            }
            out[k++] = d[j++];
digit9:
            if (pic_isover(c)) out[k - 1] = pic_over(c, out[k - 1], sgn);
            else if (c == 'Y' && out[k - 1] == '0') out[k - 1] = ' ';
            continue;
        }
        if (c == 'Z' || c == '*') {
            if (!stype) { supon = 1; stype = c; }
            if (supon && d[j] == '0') out[k] = c == 'Z' ? ' ' : '*';
            else { out[k] = d[j]; supon = 0; }
            j++;
            k++;
            continue;
        }
        if ((c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') && pic_count(pc, c) == 1) {
            out[k++] = pic_sign(c, sgn);           /* Case 4.3 */
            continue;
        }
        if ((c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') && pic_first(pc, i)) {
            supon = 1;                             /* Case 4.4 */
            stype = c;
            out[k++] = ' ';
            continue;
        }
        if (c == '<') {
            int later;
            int t;
            later = 0;
            for (t = i + 1; t < pc->n; t++)
                if (pc->el[t].k == '>') later = 1;
            if (later) {
                /* Case 4.4: a drifting insertion string: blanks for now */
                supon = 1;
                stype = '<';
                stype_ins = i;
                for (t = 0; t < e->nins; t++) out[k++] = ' ';
                continue;
            }
            /* Case 4.8: Step 8 */
            for (t = 0; t < e->nins; t++) out[k++] = supon ? ' ' : e->ins[t];
            continue;
        }
        if (c == '$' || c == 'S' || c == '+' || c == '-' || c == '(' || c == '>') {
            /* Case 4.5: a drifting character after its first */
            if (supon && d[j] == '0') out[k] = ' ';
            else if (supon) {
                /* Step 7: the drifting symbol into the position before */
                supon = 0;
                if (stype == '$' || stype == 'S' || stype == '+' || stype == '-' || stype == '(') out[k - 1] = pic_sign(stype, sgn);
                else if (stype == '<') {
                    int m;
                    int t;
                    PicEl *is;
                    is = &pc->el[stype_ins];
                    k = k - is->nins;
                    for (t = 0; t < is->nins; t++) out[k + t] = ' ';
                    for (m = 0; m < is->nins; m++) out[k++] = is->ins[m];
                }
                out[k] = d[j];
            } else out[k] = d[j];
            j++;
            k++;
            continue;
        }
        if (c == 'V') {
            /* Case 4.6: Step 4.1.1 -- suppression ends here, whatever
             * the digits after (ZZZV.99 holding 0 is '   .00', as
             * PL/I (F) prints it too; Step 2 has blanked a picture of
             * no 9 holding 0) */
            if (supon) {
                supon = 0;
                if (stype == '$' || stype == 'S' || stype == '+' || stype == '-' || stype == '(') out[k - 1] = pic_sign(stype, sgn);
                else if (stype == '<') {
                    int m;
                    int t;
                    PicEl *is;
                    is = &pc->el[stype_ins];
                    k = k - is->nins;
                    for (t = 0; t < is->nins; t++) out[k + t] = ' ';
                    for (m = 0; m < is->nins; m++) out[k++] = is->ins[m];
                }
            }
            if (!stype) stype = 1;
            continue;
        }
        if (c == 'B' || c == '/' || c == '.' || c == ',') {
            /* Case 4.7 */
            if (!supon) out[k++] = c == 'B' ? ' ' : c;
            else out[k++] = stype == '*' ? '*' : ' ';
            continue;
        }
        if (c == 'C' || c == 'D') {
            /* Case 4.9 */
            if (sgn > 0) { out[k] = ' '; out[k + 1] = ' '; }
            else if (c == 'C') { out[k] = 'C'; out[k + 1] = 'R'; }
            else { out[k] = 'D'; out[k + 1] = 'B'; }
            k += 2;
            continue;
        }
        if (c == ')') {
            out[k++] = sgn < 0 ? ')' : ' ';         /* Case 4.10 */
            continue;
        }
    }
    return ok;
}

/* VALIDATE-NUMERIC-PICTURED-VALUE (G 9.6.2.3, 9.6.2.4): the digits and
 * sign that edit to v (letters compared in either case), into d and
 * *sgn; 0 if none do */
static int pic_valid(Pic *pc, const char *v, int n, char *d, int *sgn) {
    char out[PIC_MAX * 2];
    int i;
    int j;
    int k;
    int s;
    if (n != pc->nc || pc->nc >= (int)sizeof(out)) return 0;
    /* each digit position's character: a digit, or (suppressed) a 0 */
    j = 0;
    k = 0;
    for (i = 0; i < pc->n; i++) {
        PicEl *e;
        char c;
        int dp;
        e = &pc->el[i];
        c = e->k;
        if (c == 'V') continue;
        if (c == '<') { k += e->nins; continue; }
        if (c == 'C' || c == 'D') { k += 2; continue; }
        if (pic_isover(c)) {
            d[j] = pic_unover(pic_upper((unsigned char)v[k]));
            if (!d[j]) return 0;
            j++;
            k++;
            continue;
        }
        dp = c == '9' || c == 'Z' || c == '*' || c == '>' || c == 'Y' ||
             ((c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') && !pic_first(pc, i));
        if (dp) {
            d[j++] = pic_isdigit((unsigned char)v[k]) ? v[k] : '0';
        }
        k++;
    }
    /* the sign that, edited, gives v back */
    for (s = 1; s >= -1; s -= 2) {
        int t;
        int same;
        pic_edit(pc, d, s, out);
        same = 1;
        for (t = 0; t < n; t++)
            if (pic_upper((unsigned char)out[t]) != pic_upper((unsigned char)v[t])) { same = 0; break; }
        if (same) { *sgn = s; return 1; }
    }
    return 0;
}

/* --- PL/I (F)'s pictures beyond G's (GC28-8201-4 Section D) ---------
 * A character-string picture is X A and 9 alone, an A or X among them:
 * a string of that many characters, X any, A a letter (A to Z) or a
 * blank, 9 a digit or a blank.  A floating-point picture is two
 * numeric fields, the mantissa and the exponent, E (a character E in
 * the value) or K (none) between them; the exponent field has no V.
 * Neither has insertion strings, and a floating-point one no CR, DB,
 * ( ) or >. */

static int pic_isletter(int c) {
    const char *u;
    for (u = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"; *u; u++)
        if (*u == c) return 1;
    return 0;
}

/* 1 if s[0..n-1] is a character-string picture */
static int pic_ischar(const char *s, int n) {
    int i;
    int ax;
    ax = 0;
    if (n < 1) return 0;
    for (i = 0; i < n; i++) {
        if (s[i] == 'X' || s[i] == 'x' || s[i] == 'A' || s[i] == 'a') ax = 1;
        else if (s[i] != '9') return 0;
    }
    return ax;
}

/* does v[0..n-1] fit the character-string picture pic, as long */
static int pic_cvalid(const char *pic, const char *v, int n) {
    int i;
    for (i = 0; i < n && pic[i]; i++) {
        char c;
        c = pic[i];
        if (c == 'X' || c == 'x') continue;
        if (v[i] == ' ') continue;
        if ((c == 'A' || c == 'a') && !pic_isletter((unsigned char)v[i])) return 0;
        if (c == '9' && !pic_isdigit((unsigned char)v[i])) return 0;
    }
    return i == n && !pic[i];
}

/* a floating-point picture's E or K: its index in s, -1 if s has none
 * (or an insertion string, which no floating-point picture has) */
static int pic_fdelim(const char *s, int n) {
    int i;
    int at;
    at = -1;
    for (i = 0; i < n; i++) {
        int c;
        c = pic_upper((unsigned char)s[i]);
        if (c == '<') return -1;
        if (c == 'E' || c == 'K' || s[i] == 'k') { if (at >= 0) return -1; at = i; }
    }
    return at;
}

/* the two fields of the floating-point picture s, n long: 0 if it is
 * not one this implementation takes */
static int pic_fparse(Pic *m, Pic *e, const char *s, int n) {
    int d;
    int i;
    d = pic_fdelim(s, n);
    if (d < 1 || d == n - 1) return 0;
    if (!pic_parse(m, s, d) || !pic_parse(e, s + d + 1, n - d - 1)) return 0;
    if (m->hassf || e->hassf) return 0;   /* F(n) is a fixed-point picture's */
    for (i = 0; i < m->n; i++) {
        char k;
        k = m->el[i].k;
        if (k == 'C' || k == 'D' || k == '(' || k == ')' || k == '>') return 0;
    }
    for (i = 0; i < e->n; i++) {
        char k;
        k = e->el[i].k;
        if (k != '9' && k != 'Z' && k != 'S' && k != '+' && k != '-' && k != 'B' && k != 'Y' && !pic_isover(k)) return 0;
    }
    if (e->p > 3) return 0;         /* the exponent: three digits at most */
    return 1;
}

/* the character-string length of a floating-point picture */
static int pic_fnc(Pic *m, Pic *e, const char *s, int n) {
    int d;
    d = pic_fdelim(s, n);
    return m->nc + (pic_upper((unsigned char)s[d]) == 'E') + e->nc;
}

/* the value v (its mantissa digits, its exponent, and their signs:
 * dig[0..m->p-1], *ex, *sgn) as the floating-point picture holds it:
 * the first significant digit in the mantissa's first digit position,
 * the rest truncated, as PL/I (F) has it; the exponent such that
 * v = sgn * mantissa * 10 ** ex, the mantissa's point at its V (or
 * after its last digit) */
static void pic_fdigits(Pic *m, double v, char *dig, int *ex, int *sgn) {
    char b[64];
    int i;
    int j;
    int x;
    *sgn = v < 0 ? -1 : 1;
    if (v < 0) v = -v;
    if (v == 0) {
        for (i = 0; i < m->p; i++) dig[i] = '0';
        *ex = 0;
        return;
    }
    /* fifteen significant digits, a double's decimal ones (0.3 is
     * 3.00, not 2.99), then cut: d.ddd...e+xx */
    sprintf(b, "%.14e", v);
    j = 0;
    for (i = 0; b[i] && b[i] != 'e' && j < m->p; i++)
        if (pic_isdigit((unsigned char)b[i])) dig[j++] = b[i];
    while (j < m->p) dig[j++] = '0';
    for (i = 0; b[i] && b[i] != 'e'; i++) ;
    x = b[i] ? atoi(b + i + 1) : 0;
    *ex = x - (m->p - 1) + m->q;
}

/* EDIT for a floating-point picture: v into out; 0 where SIZE would be
 * raised (a negative value, mantissa or exponent, with no sign, or an
 * exponent too long for its field) */
static int pic_fedit(Pic *m, Pic *e, char delim, double v, char *out) {
    char dig[32];
    char ed[8];
    int ex;
    int sgn;
    int ok;
    int k;
    int t;
    int a;
    pic_fdigits(m, v, dig, &ex, &sgn);
    ok = pic_edit(m, dig, sgn, out);
    k = m->nc;
    if (pic_upper((unsigned char)delim) == 'E') out[k++] = 'E';
    a = ex < 0 ? -ex : ex;
    for (t = e->p - 1; t >= 0; t--) { ed[t] = (char)('0' + a % 10); a = a / 10; }
    if (a) ok = 0;
    if (!pic_edit(e, ed, ex < 0 ? -1 : 1, out + k)) ok = 0;
    return ok;
}

/* VALID for a floating-point picture: v[0..n-1] edited from some value,
 * that value's text in txt ("-12300E-7"); 0 if none */
static int pic_fvalid(Pic *m, Pic *e, char delim, const char *v, int n, char *txt) {
    char dm[32];
    char de[8];
    int sm;
    int se;
    int k;
    int i;
    int x;
    int nd;
    k = m->nc + (pic_upper((unsigned char)delim) == 'E') + e->nc;
    if (n != k) return 0;
    if (!pic_valid(m, v, m->nc, dm, &sm)) return 0;
    k = m->nc;
    if (pic_upper((unsigned char)delim) == 'E') {
        if (pic_upper((unsigned char)v[k]) != 'E') return 0;
        k++;
    }
    if (!pic_valid(e, v + k, e->nc, de, &se)) return 0;
    x = 0;
    for (i = 0; i < e->p; i++) x = x * 10 + (de[i] - '0');
    x = se * x - m->q;
    nd = 0;
    if (sm < 0) txt[nd++] = '-';
    for (i = 0; i < m->p; i++) txt[nd++] = dm[i];
    sprintf(txt + nd, "E%d", x);
    return 1;
}
