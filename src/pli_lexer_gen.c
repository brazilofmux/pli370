
#line 1 "pli_lexer.rl"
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


#line 204 "pli_lexer.rl"



#line 145 "pli_lexer_gen.c"
static const int plilex_start = 10;
static const int plilex_first_final = 10;
static const int plilex_error = -1;

static const int plilex_en_main = 10;


#line 207 "pli_lexer.rl"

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
    
#line 170 "pli_lexer_gen.c"
	{
	cs = plilex_start;
	ts = 0;
	te = 0;
	act = 0;
	}

#line 223 "pli_lexer.rl"
    
#line 180 "pli_lexer_gen.c"
	{
	if ( p == pe )
		goto _test_eof;
	switch ( cs )
	{
tr0:
#line 181 "pli_lexer.rl"
	{{p = ((te))-1;}{ tk_add(T_OR, line, 0, 0); }}
	goto st10;
tr1:
#line 171 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_CAT, line, 0, 0); }}
	goto st10;
tr2:
#line 1 "NONE"
	{	switch( act ) {
	case 10:
	{{p = ((te))-1;} lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); }
	break;
	case 39:
	{{p = ((te))-1;} pl_lex_error(line, "a string is not closed");
                           p = pe - 1; }
	break;
	}
	}
	goto st10;
tr5:
#line 159 "pli_lexer.rl"
	{{p = ((te))-1;}{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr10:
#line 197 "pli_lexer.rl"
	{{p = ((te))-1;}{ pl_lex_error(line, "a comment is not closed");
                           p = pe - 1; }}
	goto st10;
tr13:
#line 156 "pli_lexer.rl"
	{te = p+1;{ line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st10;
tr16:
#line 201 "pli_lexer.rl"
	{te = p+1;{ pl_lex_error(line, "a character PL/I does not have");
                         }}
	goto st10;
tr18:
#line 155 "pli_lexer.rl"
	{te = p+1;{ line = line + 1; }}
	goto st10;
tr21:
#line 196 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_PCT, line, 0, 0); }}
	goto st10;
tr24:
#line 183 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_LP, line, 0, 0); }}
	goto st10;
tr25:
#line 184 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_RP, line, 0, 0); }}
	goto st10;
tr27:
#line 190 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_PLUS, line, 0, 0); }}
	goto st10;
tr28:
#line 185 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_COMMA, line, 0, 0); }}
	goto st10;
tr34:
#line 187 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_COLON, line, 0, 0); }}
	goto st10;
tr35:
#line 186 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_SEMI, line, 0, 0); }}
	goto st10;
tr37:
#line 189 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_EQ, line, 0, 0); }}
	goto st10;
tr41:
#line 154 "pli_lexer.rl"
	{te = p;p--;}
	goto st10;
tr42:
#line 181 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_OR, line, 0, 0); }}
	goto st10;
tr43:
#line 172 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ORELSE, line, 0, 0); }}
	goto st10;
tr45:
#line 157 "pli_lexer.rl"
	{te = p;p--;{ lx_ident(line, (char *)ts, (char *)te); }}
	goto st10;
tr46:
#line 182 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_AND, line, 0, 0); }}
	goto st10;
tr47:
#line 173 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ANDTHEN, line, 0, 0); }}
	goto st10;
tr48:
#line 199 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a string is not closed");
                           p = pe - 1; }}
	goto st10;
tr49:
#line 168 "pli_lexer.rl"
	{te = p;p--;{ lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st10;
tr50:
#line 166 "pli_lexer.rl"
	{te = p+1;{ lx_string(T_BSTR, line, (char *)ts, (char *)te - 1);
                           line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st10;
tr51:
#line 192 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_STAR, line, 0, 0); }}
	goto st10;
tr52:
#line 170 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_POWER, line, 0, 0); }}
	goto st10;
tr53:
#line 191 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_MINUS, line, 0, 0); }}
	goto st10;
tr54:
#line 174 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ARROW, line, 0, 0); }}
	goto st10;
tr55:
#line 188 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_DOT, line, 0, 0); }}
	goto st10;
tr58:
#line 159 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr61:
#line 159 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr63:
#line 163 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr64:
#line 163 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr65:
#line 193 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_SLASH, line, 0, 0); }}
	goto st10;
tr67:
#line 197 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a comment is not closed");
                           p = pe - 1; }}
	goto st10;
tr70:
#line 160 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr71:
#line 160 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr73:
#line 165 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr74:
#line 165 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st10;
tr75:
#line 194 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_LT, line, 0, 0); }}
	goto st10;
tr76:
#line 175 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_LE, line, 0, 0); }}
	goto st10;
tr77:
#line 195 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_GT, line, 0, 0); }}
	goto st10;
tr78:
#line 176 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_GE, line, 0, 0); }}
	goto st10;
tr79:
#line 180 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NOT, line, 0, 0); }}
	goto st10;
tr80:
#line 178 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NLT, line, 0, 0); }}
	goto st10;
tr81:
#line 177 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NE, line, 0, 0); }}
	goto st10;
tr82:
#line 179 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NGT, line, 0, 0); }}
	goto st10;
tr83:
#line 201 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a character PL/I does not have");
                         }}
	goto st10;
st10:
#line 1 "NONE"
	{ts = 0;}
	if ( ++p == pe )
		goto _test_eof10;
case 10:
#line 1 "NONE"
	{ts = p;}
#line 407 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 10u: goto tr18;
		case 32u: goto st11;
		case 33u: goto tr19;
		case 37u: goto tr21;
		case 38u: goto st14;
		case 39u: goto tr23;
		case 40u: goto tr24;
		case 41u: goto tr25;
		case 42u: goto st17;
		case 43u: goto tr27;
		case 44u: goto tr28;
		case 45u: goto st18;
		case 46u: goto st19;
		case 47u: goto st25;
		case 58u: goto tr34;
		case 59u: goto tr35;
		case 60u: goto st32;
		case 61u: goto tr37;
		case 62u: goto st33;
		case 94u: goto st34;
		case 124u: goto tr19;
		case 126u: goto st34;
		case 194u: goto st35;
	}
	if ( ( PLI_LEX_KEY(*p)) < 48u ) {
		if ( ( PLI_LEX_KEY(*p)) > 13u ) {
			if ( 35u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 36u )
				goto st13;
		} else if ( ( PLI_LEX_KEY(*p)) >= 9u )
			goto st11;
	} else if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( ( PLI_LEX_KEY(*p)) < 64u ) {
			if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
				goto tr33;
		} else if ( ( PLI_LEX_KEY(*p)) > 90u ) {
			if ( 97u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 122u )
				goto st13;
		} else
			goto st13;
	} else
		goto tr32;
	goto tr16;
st11:
	if ( ++p == pe )
		goto _test_eof11;
case 11:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 9u: goto st11;
		case 32u: goto st11;
	}
	if ( 11u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 13u )
		goto st11;
	goto tr41;
tr19:
#line 1 "NONE"
	{te = p+1;}
	goto st12;
st12:
	if ( ++p == pe )
		goto _test_eof12;
case 12:
#line 470 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 33u: goto tr1;
		case 58u: goto tr43;
		case 124u: goto tr1;
		case 194u: goto st0;
	}
	goto tr42;
st0:
	if ( ++p == pe )
		goto _test_eof0;
case 0:
	if ( ( PLI_LEX_KEY(*p)) == 166u )
		goto tr1;
	goto tr0;
st13:
	if ( ++p == pe )
		goto _test_eof13;
case 13:
	if ( ( PLI_LEX_KEY(*p)) == 95u )
		goto st13;
	if ( ( PLI_LEX_KEY(*p)) < 48u ) {
		if ( 35u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 36u )
			goto st13;
	} else if ( ( PLI_LEX_KEY(*p)) > 57u ) {
		if ( ( PLI_LEX_KEY(*p)) > 90u ) {
			if ( 97u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 122u )
				goto st13;
		} else if ( ( PLI_LEX_KEY(*p)) >= 64u )
			goto st13;
	} else
		goto st13;
	goto tr45;
st14:
	if ( ++p == pe )
		goto _test_eof14;
case 14:
	if ( ( PLI_LEX_KEY(*p)) == 58u )
		goto tr47;
	goto tr46;
tr23:
#line 1 "NONE"
	{te = p+1;}
#line 199 "pli_lexer.rl"
	{act = 39;}
	goto st15;
st15:
	if ( ++p == pe )
		goto _test_eof15;
case 15:
#line 520 "pli_lexer_gen.c"
	if ( ( PLI_LEX_KEY(*p)) == 39u )
		goto tr4;
	goto st1;
st1:
	if ( ++p == pe )
		goto _test_eof1;
case 1:
	if ( ( PLI_LEX_KEY(*p)) == 39u )
		goto tr4;
	goto st1;
tr4:
#line 1 "NONE"
	{te = p+1;}
#line 168 "pli_lexer.rl"
	{act = 10;}
	goto st16;
st16:
	if ( ++p == pe )
		goto _test_eof16;
case 16:
#line 541 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 39u: goto st1;
		case 66u: goto tr50;
		case 98u: goto tr50;
	}
	goto tr49;
st17:
	if ( ++p == pe )
		goto _test_eof17;
case 17:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto tr52;
	goto tr51;
st18:
	if ( ++p == pe )
		goto _test_eof18;
case 18:
	if ( ( PLI_LEX_KEY(*p)) == 62u )
		goto tr54;
	goto tr53;
st19:
	if ( ++p == pe )
		goto _test_eof19;
case 19:
	if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
			goto tr57;
	} else if ( ( PLI_LEX_KEY(*p)) >= 48u )
		goto tr56;
	goto tr55;
tr56:
#line 1 "NONE"
	{te = p+1;}
	goto st20;
st20:
	if ( ++p == pe )
		goto _test_eof20;
case 20:
#line 580 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 66u: goto st23;
		case 69u: goto st4;
		case 73u: goto tr61;
		case 98u: goto st23;
		case 101u: goto st4;
		case 105u: goto tr61;
	}
	if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
			goto tr57;
	} else if ( ( PLI_LEX_KEY(*p)) >= 48u )
		goto tr56;
	goto tr58;
tr57:
#line 1 "NONE"
	{te = p+1;}
	goto st21;
st21:
	if ( ++p == pe )
		goto _test_eof21;
case 21:
#line 603 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 69u: goto st2;
		case 73u: goto tr61;
		case 101u: goto st2;
		case 105u: goto tr61;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto tr57;
	goto tr58;
st2:
	if ( ++p == pe )
		goto _test_eof2;
case 2:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 43u: goto st3;
		case 45u: goto st3;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st22;
	goto tr5;
st3:
	if ( ++p == pe )
		goto _test_eof3;
case 3:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st22;
	goto tr5;
st22:
	if ( ++p == pe )
		goto _test_eof22;
case 22:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 73u: goto tr61;
		case 105u: goto tr61;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st22;
	goto tr58;
st23:
	if ( ++p == pe )
		goto _test_eof23;
case 23:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 73u: goto tr64;
		case 105u: goto tr64;
	}
	goto tr63;
st4:
	if ( ++p == pe )
		goto _test_eof4;
case 4:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 43u: goto st5;
		case 45u: goto st5;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st24;
	goto tr5;
st5:
	if ( ++p == pe )
		goto _test_eof5;
case 5:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st24;
	goto tr5;
st24:
	if ( ++p == pe )
		goto _test_eof24;
case 24:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 66u: goto st23;
		case 73u: goto tr61;
		case 98u: goto st23;
		case 105u: goto tr61;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st24;
	goto tr58;
st25:
	if ( ++p == pe )
		goto _test_eof25;
case 25:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto tr66;
	goto tr65;
tr66:
#line 1 "NONE"
	{te = p+1;}
	goto st26;
st26:
	if ( ++p == pe )
		goto _test_eof26;
case 26:
#line 697 "pli_lexer_gen.c"
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto st7;
	goto st6;
st6:
	if ( ++p == pe )
		goto _test_eof6;
case 6:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto st7;
	goto st6;
st7:
	if ( ++p == pe )
		goto _test_eof7;
case 7:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 42u: goto st7;
		case 47u: goto tr13;
	}
	goto st6;
tr32:
#line 1 "NONE"
	{te = p+1;}
	goto st27;
st27:
	if ( ++p == pe )
		goto _test_eof27;
case 27:
#line 725 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 46u: goto tr56;
		case 66u: goto st29;
		case 69u: goto st8;
		case 73u: goto tr61;
		case 98u: goto st29;
		case 101u: goto st8;
		case 105u: goto tr61;
	}
	if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
			goto tr33;
	} else if ( ( PLI_LEX_KEY(*p)) >= 48u )
		goto tr32;
	goto tr58;
tr33:
#line 1 "NONE"
	{te = p+1;}
	goto st28;
st28:
	if ( ++p == pe )
		goto _test_eof28;
case 28:
#line 749 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 46u: goto tr57;
		case 69u: goto st2;
		case 73u: goto tr61;
		case 101u: goto st2;
		case 105u: goto tr61;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto tr33;
	goto tr58;
st29:
	if ( ++p == pe )
		goto _test_eof29;
case 29:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 73u: goto tr71;
		case 105u: goto tr71;
	}
	goto tr70;
st8:
	if ( ++p == pe )
		goto _test_eof8;
case 8:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 43u: goto st9;
		case 45u: goto st9;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st30;
	goto tr5;
st9:
	if ( ++p == pe )
		goto _test_eof9;
case 9:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st30;
	goto tr5;
st30:
	if ( ++p == pe )
		goto _test_eof30;
case 30:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 66u: goto st31;
		case 73u: goto tr61;
		case 98u: goto st31;
		case 105u: goto tr61;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st30;
	goto tr58;
st31:
	if ( ++p == pe )
		goto _test_eof31;
case 31:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 73u: goto tr74;
		case 105u: goto tr74;
	}
	goto tr73;
st32:
	if ( ++p == pe )
		goto _test_eof32;
case 32:
	if ( ( PLI_LEX_KEY(*p)) == 61u )
		goto tr76;
	goto tr75;
st33:
	if ( ++p == pe )
		goto _test_eof33;
case 33:
	if ( ( PLI_LEX_KEY(*p)) == 61u )
		goto tr78;
	goto tr77;
st34:
	if ( ++p == pe )
		goto _test_eof34;
case 34:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 60u: goto tr80;
		case 61u: goto tr81;
		case 62u: goto tr82;
	}
	goto tr79;
st35:
	if ( ++p == pe )
		goto _test_eof35;
case 35:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 166u: goto tr19;
		case 172u: goto st34;
	}
	goto tr83;
	}
	_test_eof10: cs = 10; goto _test_eof; 
	_test_eof11: cs = 11; goto _test_eof; 
	_test_eof12: cs = 12; goto _test_eof; 
	_test_eof0: cs = 0; goto _test_eof; 
	_test_eof13: cs = 13; goto _test_eof; 
	_test_eof14: cs = 14; goto _test_eof; 
	_test_eof15: cs = 15; goto _test_eof; 
	_test_eof1: cs = 1; goto _test_eof; 
	_test_eof16: cs = 16; goto _test_eof; 
	_test_eof17: cs = 17; goto _test_eof; 
	_test_eof18: cs = 18; goto _test_eof; 
	_test_eof19: cs = 19; goto _test_eof; 
	_test_eof20: cs = 20; goto _test_eof; 
	_test_eof21: cs = 21; goto _test_eof; 
	_test_eof2: cs = 2; goto _test_eof; 
	_test_eof3: cs = 3; goto _test_eof; 
	_test_eof22: cs = 22; goto _test_eof; 
	_test_eof23: cs = 23; goto _test_eof; 
	_test_eof4: cs = 4; goto _test_eof; 
	_test_eof5: cs = 5; goto _test_eof; 
	_test_eof24: cs = 24; goto _test_eof; 
	_test_eof25: cs = 25; goto _test_eof; 
	_test_eof26: cs = 26; goto _test_eof; 
	_test_eof6: cs = 6; goto _test_eof; 
	_test_eof7: cs = 7; goto _test_eof; 
	_test_eof27: cs = 27; goto _test_eof; 
	_test_eof28: cs = 28; goto _test_eof; 
	_test_eof29: cs = 29; goto _test_eof; 
	_test_eof8: cs = 8; goto _test_eof; 
	_test_eof9: cs = 9; goto _test_eof; 
	_test_eof30: cs = 30; goto _test_eof; 
	_test_eof31: cs = 31; goto _test_eof; 
	_test_eof32: cs = 32; goto _test_eof; 
	_test_eof33: cs = 33; goto _test_eof; 
	_test_eof34: cs = 34; goto _test_eof; 
	_test_eof35: cs = 35; goto _test_eof; 

	_test_eof: {}
	if ( p == eof )
	{
	switch ( cs ) {
	case 11: goto tr41;
	case 12: goto tr42;
	case 0: goto tr0;
	case 13: goto tr45;
	case 14: goto tr46;
	case 15: goto tr48;
	case 1: goto tr2;
	case 16: goto tr49;
	case 17: goto tr51;
	case 18: goto tr53;
	case 19: goto tr55;
	case 20: goto tr58;
	case 21: goto tr58;
	case 2: goto tr5;
	case 3: goto tr5;
	case 22: goto tr58;
	case 23: goto tr63;
	case 4: goto tr5;
	case 5: goto tr5;
	case 24: goto tr58;
	case 25: goto tr65;
	case 26: goto tr67;
	case 6: goto tr10;
	case 7: goto tr10;
	case 27: goto tr58;
	case 28: goto tr58;
	case 29: goto tr70;
	case 8: goto tr5;
	case 9: goto tr5;
	case 30: goto tr58;
	case 31: goto tr73;
	case 32: goto tr75;
	case 33: goto tr77;
	case 34: goto tr79;
	case 35: goto tr83;
	}
	}

	}

#line 224 "pli_lexer.rl"
    (void)act;
    (void)plilex_en_main;
    (void)plilex_error;
    (void)plilex_first_final;
    tk_add(T_EOF, line, 0, 0);
}
