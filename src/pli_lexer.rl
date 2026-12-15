/* pli_lexer.rl -- Ragel -G2 token scanner for PL/I.
 *
 * Build:  bash gen_lexer.sh   ->  pli_lexer_gen.c
 *
 * PL/I is free form and has no reserved words, so the scanner is
 * ordinary: it turns the whole source into a token array once, and the
 * parser classifies statements by looking ahead in it (an identifier
 * followed by `=` begins an assignment, whatever its spelling).
 *
 * Identifiers are folded to upper case: whether case matters in
 * declared names is the implementation's (G 1.5.2 item 2), and every
 * PL/I has made it not matter.  Strings keep their case.
 *
 * NOT is ^ (G's), and also ~ and the EBCDIC/Latin-1 sign that PL/I
 * texts print (UTF-8 C2 AC); OR is | and ! and the broken bar (C2 A6),
 * the spellings found in sources converted from EBCDIC.
 */

/* === Token kinds === */

#define T_EOF      0
#define T_ID       1   /* identifier, upper case     -> tk_s */
#define T_NUM      2   /* arithmetic constant, text  -> tk_s */
#define T_STR      3   /* character string constant  -> tk_s, tk_len */
#define T_BSTR     4   /* bit string constant, the 0s and 1s -> tk_s */
#define T_LP       5
#define T_RP       6
#define T_COMMA    7
#define T_SEMI     8
#define T_COLON    9
#define T_DOT     10
#define T_EQ      11
#define T_PLUS    12
#define T_MINUS   13
#define T_STAR    14
#define T_SLASH   15
#define T_POWER   16   /* ** */
#define T_CAT     17   /* || */
#define T_OR      18   /* |  */
#define T_AND     19   /* &  */
#define T_NOT     20   /* ^  */
#define T_LT      21
#define T_GT      22
#define T_LE      23
#define T_GE      24
#define T_NE      25   /* ^= */
#define T_NLT     26   /* ^< */
#define T_NGT     27   /* ^> */
#define T_ARROW   28   /* -> */
#define T_ANDTHEN 29   /* &: */
#define T_ORELSE  30   /* |: */
#define T_PCT     31   /* %  */

/* the character class decisions are ASCII's; a host whose source is
 * in another code maps it here (pli370's pli_s370.h, for EBCDIC) */
#ifndef PLI_LEX_KEY
#define PLI_LEX_KEY(c) (c)
#endif

/* === The token array === */

static int   *tk_kind;
static int   *tk_line;
static char **tk_s;
static int   *tk_len;
static int    tk_n;
static int    tk_cap;

/* Names and strings outlive the source buffer: an arena of its own. */
static char *pl_save(const char *s, int n) {
    char *p;
    p = malloc((size_t)n + 1);
    if (!p) { fdputs("pli: out of memory\n", 2); exit(1); }
    memcpy(p, s, (size_t)n);
    p[n] = 0;
    return p;
}

static void tk_add(int k, int line, char *s, int len) {
    if (tk_n + 2 > tk_cap) {
        tk_cap = tk_cap ? tk_cap * 2 : 4096;
        tk_kind = realloc(tk_kind, (size_t)tk_cap * sizeof(int));
        tk_line = realloc(tk_line, (size_t)tk_cap * sizeof(int));
        tk_s = realloc(tk_s, (size_t)tk_cap * sizeof(char *));
        tk_len = realloc(tk_len, (size_t)tk_cap * sizeof(int));
        if (!tk_kind || !tk_line || !tk_s || !tk_len) { fdputs("pli: out of memory\n", 2); exit(1); }
    }
    tk_kind[tk_n] = k;
    tk_line[tk_n] = line;
    tk_s[tk_n] = s;
    tk_len[tk_n] = len;
    tk_n = tk_n + 1;
}

static void pl_lex_error(int line, char *msg);

/* A string constant's body, the quotes off and '' made one. */
static void lx_string(int kind, int line, char *ts, char *te) {
    char *buf;
    int n;
    char *p;
    buf = malloc((size_t)(te - ts) + 1);
    if (!buf) { fdputs("pli: out of memory\n", 2); exit(1); }
    n = 0;
    p = ts + 1;
    while (p < te && !(*p == '\'' && (p + 1 >= te || p[1] != '\''))) {
        buf[n] = *p;
        n = n + 1;
        if (*p == '\'') p = p + 1;
        p = p + 1;
    }
    buf[n] = 0;
    if (kind == T_BSTR) {
        int i;
        for (i = 0; i < n; i++)
            if (buf[i] != '0' && buf[i] != '1') { pl_lex_error(line, "a bit string constant holds only 0 and 1"); break; }
    }
    tk_add(kind, line, buf, n);
}

static void lx_ident(int line, char *ts, char *te) {
    char *s;
    int i;
    s = pl_save(ts, (int)(te - ts));
    for (i = 0; s[i]; i++)
        if (islower((unsigned char)s[i])) s[i] = (char)toupper((unsigned char)s[i]);
    tk_add(T_ID, line, s, (int)(te - ts));
}

static int lx_count_nl(char *ts, char *te) {
    int n;
    n = 0;
    while (ts < te) { if (*ts == '\n') n = n + 1; ts = ts + 1; }
    return n;
}

%%{
    machine plilex;
    alphtype unsigned char;
    # the class of each character, ASCII's: PLI_LEX_KEY maps the source's
    # code to it (pli370: EBCDIC), the text itself left as it is
    getkey PLI_LEX_KEY(*p);

    letter = [A-Za-z$@#];
    ident  = letter (letter | digit | '_')*;
    expo   = [eE] [+\-]? digit+;
    num    = (digit+ ('.' digit*)? | '.' digit+) expo?;
    str    = "'" ( [^'] | "''" )* "'";
    not    = '^' | '~' | 0xC2 0xAC;
    or     = '|' | '!' | 0xC2 0xA6;
    cmt    = '/*' ( any* - ( any* '*/' any* ) ) '*/';

    main := |*
        [ \t\r\f\v]+;
        '\n'          => { line = line + 1; };
        cmt           => { line = line + lx_count_nl((char *)ts, (char *)te); };
        ident         => { lx_ident(line, (char *)ts, (char *)te); };
        # an I after any of them: IBM's imaginary constant (27I, 1.1BI)
        num [iI]?     => { tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); };
        [01]+ [bB] [iI]? => { tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); };
        # PL/I (F)'s binary constants with a point or an exponent
        ( [01]+ '.' [01]* | '.' [01]+ ) ( [eE] [+\-]? digit+ )? [bB] [iI]?
                      => { tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); };
        [01]+ [eE] [+\-]? digit+ [bB] [iI]?
                      => { tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); };
        # IBM's later compilers' strings in hexadecimal ('C1'X, '00C1'GX)
        # and bit strings in radix 4, 8 or 16 ('3'B2, '7'B3, 'F'B4, 'F'BX):
        # refused by name, not taken
        str ( [xX] | [gG] [xX] | [bB] [234xX] )
                      => { pl_lex_error(line, "a string in hexadecimal or another radix ('C1'X, "
                                        "'F'B4) is IBM's later compilers', not taken");
                           lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); };
        str [bB]      => { lx_string(T_BSTR, line, (char *)ts, (char *)te - 1);
                           line = line + lx_count_nl((char *)ts, (char *)te); };
        str           => { lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); };
        '**'          => { tk_add(T_POWER, line, 0, 0); };
        or or         => { tk_add(T_CAT, line, 0, 0); };
        or ':'        => { tk_add(T_ORELSE, line, 0, 0); };
        '&:'          => { tk_add(T_ANDTHEN, line, 0, 0); };
        '->'          => { tk_add(T_ARROW, line, 0, 0); };
        '<='          => { tk_add(T_LE, line, 0, 0); };
        '>='          => { tk_add(T_GE, line, 0, 0); };
        not '='       => { tk_add(T_NE, line, 0, 0); };
        not '<'       => { tk_add(T_NLT, line, 0, 0); };
        not '>'       => { tk_add(T_NGT, line, 0, 0); };
        not           => { tk_add(T_NOT, line, 0, 0); };
        or            => { tk_add(T_OR, line, 0, 0); };
        '&'           => { tk_add(T_AND, line, 0, 0); };
        '('           => { tk_add(T_LP, line, 0, 0); };
        ')'           => { tk_add(T_RP, line, 0, 0); };
        ','           => { tk_add(T_COMMA, line, 0, 0); };
        ';'           => { tk_add(T_SEMI, line, 0, 0); };
        ':'           => { tk_add(T_COLON, line, 0, 0); };
        '.'           => { tk_add(T_DOT, line, 0, 0); };
        '='           => { tk_add(T_EQ, line, 0, 0); };
        '+'           => { tk_add(T_PLUS, line, 0, 0); };
        '-'           => { tk_add(T_MINUS, line, 0, 0); };
        '*'           => { tk_add(T_STAR, line, 0, 0); };
        '/'           => { tk_add(T_SLASH, line, 0, 0); };
        '<'           => { tk_add(T_LT, line, 0, 0); };
        '>'           => { tk_add(T_GT, line, 0, 0); };
        '%'           => { tk_add(T_PCT, line, 0, 0); };
        '/*'          => { pl_lex_error(line, "a comment is not closed");
                           p = pe - 1; };
        "'"           => { pl_lex_error(line, "a string is not closed");
                           p = pe - 1; };
        any           => { pl_lex_error(line, "a character PL/I does not have");
                         };
    *|;
}%%

%% write data;

/* Scan src[0..n) into the token array; T_EOF at its end. */
static void pl_lex(char *src, int n) {
    unsigned char *p;
    unsigned char *pe;
    unsigned char *eof;
    unsigned char *ts;
    unsigned char *te;
    int cs;
    int act;
    int line;
    line = 1;
    p = (unsigned char *)src;
    pe = p + n;
    eof = pe;
    %% write init;
    %% write exec;
    (void)act;
    (void)plilex_en_main;
    (void)plilex_error;
    (void)plilex_first_final;
    tk_add(T_EOF, line, 0, 0);
}
