/* pli_pic.h -- numeric pictures (G 4.6.6, 9.6.2), shared by the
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
    char k;          /* the element: 9 Z * $ S + - ( ) V B / . , > , C (CR), D (DB), < (an insertion string) */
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
    for (i = 0; i < 256; i++) seen[i] = 0;
    afterv = 0;
    i = 0;
    while (i < n) {
        PicEl *e;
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
            break;
        default:
            return 0;
        }
        e->k = (char)c;
        i++;
        if (c == 'V') { if (afterv) return 0; afterv = 1; continue; }
        pc->nc += 1;
        if (c == '9') pc->hasnine = 1;
        if (c == '*') pc->hasstar = 1;
        if (c == 'S' || c == '+' || c == '-' || c == '(') pc->signed_ = 1;
        /* digit positions: 9 Z *, a drifting character after its first,
         * and > (a drifting insertion string's) */
        if (c == '9' || c == 'Z' || c == '*' || c == '>' ||
            ((c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') && seen[c])) {
            pc->p++;
            if (afterv) pc->q++;
        }
        if (c == '$' || c == 'S' || c == '+' || c == '-' || c == '(') seen[c] = 1;
    }
    if (pc->p < 1 || pc->p > 15) return 0;       /* G 1.5.2 item 18: FIXED DECIMAL's 15 */
    /* <lparen> and <rparen> come as a pair, the ) last (the fields of
     * CREATE-NUMERIC-PICTURE): a ) is no sign of its own, so '999)'
     * would hold a negative value with no place for its sign */
    for (i = 0, c = 0; i < pc->n; i++) if (pc->el[i].k == ')') c++;
    if (c > 1 || seen['('] != (c == 1 && pc->el[pc->n - 1].k == ')')) return 0;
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
        if (c == '9') {
            if (supon) goto step7_9;
            out[k++] = d[j++];
            continue;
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
            /* Case 4.6 */
            if (supon) {
                int nz;
                int t;
                nz = 0;
                for (t = j; t < pc->p; t++)
                    if (d[t] != '0') nz = 1;
                if (nz) {
                    supon = 0;
                    if (stype == '$' || stype == 'S' || stype == '+' || stype == '-' || stype == '(') out[k - 1] = pic_sign(stype, sgn);
                    else if (stype == '<') {
                        int m;
                        PicEl *is;
                        is = &pc->el[stype_ins];
                        k = k - is->nins;
                        for (m = 0; m < is->nins; m++) out[k++] = is->ins[m];
                    }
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
        dp = c == '9' || c == 'Z' || c == '*' || c == '>' ||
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
