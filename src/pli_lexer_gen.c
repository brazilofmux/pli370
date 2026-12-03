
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


#line 198 "pli_lexer.rl"



#line 145 "pli_lexer_gen.c"
static const int plilex_start = 6;
static const int plilex_first_final = 6;
static const int plilex_error = -1;

static const int plilex_en_main = 6;


#line 201 "pli_lexer.rl"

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

#line 217 "pli_lexer.rl"
    
#line 180 "pli_lexer_gen.c"
	{
	if ( p == pe )
		goto _test_eof;
	switch ( cs )
	{
tr0:
#line 175 "pli_lexer.rl"
	{{p = ((te))-1;}{ tk_add(T_OR, line, 0, 0); }}
	goto st6;
tr1:
#line 165 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_CAT, line, 0, 0); }}
	goto st6;
tr2:
#line 1 "NONE"
	{	switch( act ) {
	case 8:
	{{p = ((te))-1;} lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); }
	break;
	case 37:
	{{p = ((te))-1;} pl_lex_error(line, "a string is not closed");
                           p = pe - 1; }
	break;
	}
	}
	goto st6;
tr5:
#line 158 "pli_lexer.rl"
	{{p = ((te))-1;}{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st6;
tr8:
#line 191 "pli_lexer.rl"
	{{p = ((te))-1;}{ pl_lex_error(line, "a comment is not closed");
                           p = pe - 1; }}
	goto st6;
tr11:
#line 156 "pli_lexer.rl"
	{te = p+1;{ line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st6;
tr12:
#line 195 "pli_lexer.rl"
	{te = p+1;{ pl_lex_error(line, "a character PL/I does not have");
                         }}
	goto st6;
tr14:
#line 155 "pli_lexer.rl"
	{te = p+1;{ line = line + 1; }}
	goto st6;
tr17:
#line 190 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_PCT, line, 0, 0); }}
	goto st6;
tr20:
#line 177 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_LP, line, 0, 0); }}
	goto st6;
tr21:
#line 178 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_RP, line, 0, 0); }}
	goto st6;
tr23:
#line 184 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_PLUS, line, 0, 0); }}
	goto st6;
tr24:
#line 179 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_COMMA, line, 0, 0); }}
	goto st6;
tr30:
#line 181 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_COLON, line, 0, 0); }}
	goto st6;
tr31:
#line 180 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_SEMI, line, 0, 0); }}
	goto st6;
tr33:
#line 183 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_EQ, line, 0, 0); }}
	goto st6;
tr37:
#line 154 "pli_lexer.rl"
	{te = p;p--;}
	goto st6;
tr38:
#line 175 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_OR, line, 0, 0); }}
	goto st6;
tr39:
#line 166 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ORELSE, line, 0, 0); }}
	goto st6;
tr41:
#line 157 "pli_lexer.rl"
	{te = p;p--;{ lx_ident(line, (char *)ts, (char *)te); }}
	goto st6;
tr42:
#line 176 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_AND, line, 0, 0); }}
	goto st6;
tr43:
#line 167 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ANDTHEN, line, 0, 0); }}
	goto st6;
tr44:
#line 193 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a string is not closed");
                           p = pe - 1; }}
	goto st6;
tr45:
#line 162 "pli_lexer.rl"
	{te = p;p--;{ lx_string(T_STR, line, (char *)ts, (char *)te);
                           line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st6;
tr46:
#line 160 "pli_lexer.rl"
	{te = p+1;{ lx_string(T_BSTR, line, (char *)ts, (char *)te - 1);
                           line = line + lx_count_nl((char *)ts, (char *)te); }}
	goto st6;
tr47:
#line 186 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_STAR, line, 0, 0); }}
	goto st6;
tr48:
#line 164 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_POWER, line, 0, 0); }}
	goto st6;
tr49:
#line 185 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_MINUS, line, 0, 0); }}
	goto st6;
tr50:
#line 168 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_ARROW, line, 0, 0); }}
	goto st6;
tr51:
#line 182 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_DOT, line, 0, 0); }}
	goto st6;
tr53:
#line 158 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st6;
tr55:
#line 187 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_SLASH, line, 0, 0); }}
	goto st6;
tr57:
#line 191 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a comment is not closed");
                           p = pe - 1; }}
	goto st6;
tr58:
#line 159 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NUM, line, pl_save((char *)ts, (int)(te - ts)), (int)(te - ts)); }}
	goto st6;
tr59:
#line 188 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_LT, line, 0, 0); }}
	goto st6;
tr60:
#line 169 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_LE, line, 0, 0); }}
	goto st6;
tr61:
#line 189 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_GT, line, 0, 0); }}
	goto st6;
tr62:
#line 170 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_GE, line, 0, 0); }}
	goto st6;
tr63:
#line 174 "pli_lexer.rl"
	{te = p;p--;{ tk_add(T_NOT, line, 0, 0); }}
	goto st6;
tr64:
#line 172 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NLT, line, 0, 0); }}
	goto st6;
tr65:
#line 171 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NE, line, 0, 0); }}
	goto st6;
tr66:
#line 173 "pli_lexer.rl"
	{te = p+1;{ tk_add(T_NGT, line, 0, 0); }}
	goto st6;
tr67:
#line 195 "pli_lexer.rl"
	{te = p;p--;{ pl_lex_error(line, "a character PL/I does not have");
                         }}
	goto st6;
st6:
#line 1 "NONE"
	{ts = 0;}
	if ( ++p == pe )
		goto _test_eof6;
case 6:
#line 1 "NONE"
	{ts = p;}
#line 383 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 10u: goto tr14;
		case 32u: goto st7;
		case 33u: goto tr15;
		case 37u: goto tr17;
		case 38u: goto st10;
		case 39u: goto tr19;
		case 40u: goto tr20;
		case 41u: goto tr21;
		case 42u: goto st13;
		case 43u: goto tr23;
		case 44u: goto tr24;
		case 45u: goto st14;
		case 46u: goto st15;
		case 47u: goto st18;
		case 58u: goto tr30;
		case 59u: goto tr31;
		case 60u: goto st22;
		case 61u: goto tr33;
		case 62u: goto st23;
		case 94u: goto st24;
		case 124u: goto tr15;
		case 126u: goto st24;
		case 194u: goto st25;
	}
	if ( ( PLI_LEX_KEY(*p)) < 48u ) {
		if ( ( PLI_LEX_KEY(*p)) > 13u ) {
			if ( 35u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 36u )
				goto st9;
		} else if ( ( PLI_LEX_KEY(*p)) >= 9u )
			goto st7;
	} else if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( ( PLI_LEX_KEY(*p)) < 64u ) {
			if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
				goto tr29;
		} else if ( ( PLI_LEX_KEY(*p)) > 90u ) {
			if ( 97u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 122u )
				goto st9;
		} else
			goto st9;
	} else
		goto tr28;
	goto tr12;
st7:
	if ( ++p == pe )
		goto _test_eof7;
case 7:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 9u: goto st7;
		case 32u: goto st7;
	}
	if ( 11u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 13u )
		goto st7;
	goto tr37;
tr15:
#line 1 "NONE"
	{te = p+1;}
	goto st8;
st8:
	if ( ++p == pe )
		goto _test_eof8;
case 8:
#line 446 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 33u: goto tr1;
		case 58u: goto tr39;
		case 124u: goto tr1;
		case 194u: goto st0;
	}
	goto tr38;
st0:
	if ( ++p == pe )
		goto _test_eof0;
case 0:
	if ( ( PLI_LEX_KEY(*p)) == 166u )
		goto tr1;
	goto tr0;
st9:
	if ( ++p == pe )
		goto _test_eof9;
case 9:
	if ( ( PLI_LEX_KEY(*p)) == 95u )
		goto st9;
	if ( ( PLI_LEX_KEY(*p)) < 48u ) {
		if ( 35u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 36u )
			goto st9;
	} else if ( ( PLI_LEX_KEY(*p)) > 57u ) {
		if ( ( PLI_LEX_KEY(*p)) > 90u ) {
			if ( 97u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 122u )
				goto st9;
		} else if ( ( PLI_LEX_KEY(*p)) >= 64u )
			goto st9;
	} else
		goto st9;
	goto tr41;
st10:
	if ( ++p == pe )
		goto _test_eof10;
case 10:
	if ( ( PLI_LEX_KEY(*p)) == 58u )
		goto tr43;
	goto tr42;
tr19:
#line 1 "NONE"
	{te = p+1;}
#line 193 "pli_lexer.rl"
	{act = 37;}
	goto st11;
st11:
	if ( ++p == pe )
		goto _test_eof11;
case 11:
#line 496 "pli_lexer_gen.c"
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
#line 162 "pli_lexer.rl"
	{act = 8;}
	goto st12;
st12:
	if ( ++p == pe )
		goto _test_eof12;
case 12:
#line 517 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 39u: goto st1;
		case 66u: goto tr46;
		case 98u: goto tr46;
	}
	goto tr45;
st13:
	if ( ++p == pe )
		goto _test_eof13;
case 13:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto tr48;
	goto tr47;
st14:
	if ( ++p == pe )
		goto _test_eof14;
case 14:
	if ( ( PLI_LEX_KEY(*p)) == 62u )
		goto tr50;
	goto tr49;
st15:
	if ( ++p == pe )
		goto _test_eof15;
case 15:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto tr52;
	goto tr51;
tr52:
#line 1 "NONE"
	{te = p+1;}
	goto st16;
st16:
	if ( ++p == pe )
		goto _test_eof16;
case 16:
#line 553 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 69u: goto st2;
		case 101u: goto st2;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto tr52;
	goto tr53;
st2:
	if ( ++p == pe )
		goto _test_eof2;
case 2:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 43u: goto st3;
		case 45u: goto st3;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st17;
	goto tr5;
st3:
	if ( ++p == pe )
		goto _test_eof3;
case 3:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st17;
	goto tr5;
st17:
	if ( ++p == pe )
		goto _test_eof17;
case 17:
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto st17;
	goto tr53;
st18:
	if ( ++p == pe )
		goto _test_eof18;
case 18:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto tr56;
	goto tr55;
tr56:
#line 1 "NONE"
	{te = p+1;}
	goto st19;
st19:
	if ( ++p == pe )
		goto _test_eof19;
case 19:
#line 601 "pli_lexer_gen.c"
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto st5;
	goto st4;
st4:
	if ( ++p == pe )
		goto _test_eof4;
case 4:
	if ( ( PLI_LEX_KEY(*p)) == 42u )
		goto st5;
	goto st4;
st5:
	if ( ++p == pe )
		goto _test_eof5;
case 5:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 42u: goto st5;
		case 47u: goto tr11;
	}
	goto st4;
tr28:
#line 1 "NONE"
	{te = p+1;}
	goto st20;
st20:
	if ( ++p == pe )
		goto _test_eof20;
case 20:
#line 629 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 46u: goto tr52;
		case 66u: goto tr58;
		case 69u: goto st2;
		case 98u: goto tr58;
		case 101u: goto st2;
	}
	if ( ( PLI_LEX_KEY(*p)) > 49u ) {
		if ( 50u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
			goto tr29;
	} else if ( ( PLI_LEX_KEY(*p)) >= 48u )
		goto tr28;
	goto tr53;
tr29:
#line 1 "NONE"
	{te = p+1;}
	goto st21;
st21:
	if ( ++p == pe )
		goto _test_eof21;
case 21:
#line 651 "pli_lexer_gen.c"
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 46u: goto tr52;
		case 69u: goto st2;
		case 101u: goto st2;
	}
	if ( 48u <= ( PLI_LEX_KEY(*p)) && ( PLI_LEX_KEY(*p)) <= 57u )
		goto tr29;
	goto tr53;
st22:
	if ( ++p == pe )
		goto _test_eof22;
case 22:
	if ( ( PLI_LEX_KEY(*p)) == 61u )
		goto tr60;
	goto tr59;
st23:
	if ( ++p == pe )
		goto _test_eof23;
case 23:
	if ( ( PLI_LEX_KEY(*p)) == 61u )
		goto tr62;
	goto tr61;
st24:
	if ( ++p == pe )
		goto _test_eof24;
case 24:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 60u: goto tr64;
		case 61u: goto tr65;
		case 62u: goto tr66;
	}
	goto tr63;
st25:
	if ( ++p == pe )
		goto _test_eof25;
case 25:
	switch( ( PLI_LEX_KEY(*p)) ) {
		case 166u: goto tr15;
		case 172u: goto st24;
	}
	goto tr67;
	}
	_test_eof6: cs = 6; goto _test_eof; 
	_test_eof7: cs = 7; goto _test_eof; 
	_test_eof8: cs = 8; goto _test_eof; 
	_test_eof0: cs = 0; goto _test_eof; 
	_test_eof9: cs = 9; goto _test_eof; 
	_test_eof10: cs = 10; goto _test_eof; 
	_test_eof11: cs = 11; goto _test_eof; 
	_test_eof1: cs = 1; goto _test_eof; 
	_test_eof12: cs = 12; goto _test_eof; 
	_test_eof13: cs = 13; goto _test_eof; 
	_test_eof14: cs = 14; goto _test_eof; 
	_test_eof15: cs = 15; goto _test_eof; 
	_test_eof16: cs = 16; goto _test_eof; 
	_test_eof2: cs = 2; goto _test_eof; 
	_test_eof3: cs = 3; goto _test_eof; 
	_test_eof17: cs = 17; goto _test_eof; 
	_test_eof18: cs = 18; goto _test_eof; 
	_test_eof19: cs = 19; goto _test_eof; 
	_test_eof4: cs = 4; goto _test_eof; 
	_test_eof5: cs = 5; goto _test_eof; 
	_test_eof20: cs = 20; goto _test_eof; 
	_test_eof21: cs = 21; goto _test_eof; 
	_test_eof22: cs = 22; goto _test_eof; 
	_test_eof23: cs = 23; goto _test_eof; 
	_test_eof24: cs = 24; goto _test_eof; 
	_test_eof25: cs = 25; goto _test_eof; 

	_test_eof: {}
	if ( p == eof )
	{
	switch ( cs ) {
	case 7: goto tr37;
	case 8: goto tr38;
	case 0: goto tr0;
	case 9: goto tr41;
	case 10: goto tr42;
	case 11: goto tr44;
	case 1: goto tr2;
	case 12: goto tr45;
	case 13: goto tr47;
	case 14: goto tr49;
	case 15: goto tr51;
	case 16: goto tr53;
	case 2: goto tr5;
	case 3: goto tr5;
	case 17: goto tr53;
	case 18: goto tr55;
	case 19: goto tr57;
	case 4: goto tr8;
	case 5: goto tr8;
	case 20: goto tr53;
	case 21: goto tr53;
	case 22: goto tr59;
	case 23: goto tr61;
	case 24: goto tr63;
	case 25: goto tr67;
	}
	}

	}

#line 218 "pli_lexer.rl"
    (void)act;
    (void)plilex_en_main;
    (void)plilex_error;
    (void)plilex_first_final;
    tk_add(T_EOF, line, 0, 0);
}
