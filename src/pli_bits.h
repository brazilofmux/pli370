/* pli_bits.h -- BIT strings in the attribute walk.
 *
 * A bit string's storage is its bits from the high-order bit of its
 * first byte, as on S/370 (UNSPEC shows the same order): BIT(n) takes
 * (n+7)/8 bytes, BIT(1) one byte, its value in the 0x80 bit.
 *
 * A bit value is one of two forms.  BIT(1) from a comparison, a test
 * or a logical operator on BIT(1)s is 0 or 1 in a register (mem 0);
 * any other is in memory (mem 1): v its address, len its length in
 * bits (a HIR value), t.len that length when it is known now (-1
 * when it is not: a SUBSTR's).  The run time (pli_bit*) does the
 * strings; BIT(1) in registers stays the machine's.
 */

static Val v_bitmem(int addr, int lenv, int slen) {
    Val r;
    memset(&r, 0, sizeof(r));
    r.v = addr;
    r.len = lenv;
    r.mem = 1;
    r.t = ty_bit(slen);
    return r;
}

/* a place for a bit string of slen bits (or lenv, known at run time) */
static int bit_place(int slen, int lenv) {
    if (slen >= 0 && slen <= 32768) return char_temp((slen + 7) / 8);
    return dyn_alloc(bin(HI_SRL, addi(lenv, 7), iconst(3)));
}

static Val bit_const(Ast *e) {
    unsigned char b[4096];
    int i;
    if (e->len == 1) return v_bit(iconst(e->s[0] == '1'));
    if (e->len > 32767) { w_error("a bit string past 32767 bits"); return v_bit(iconst(0)); }
    memset(b, 0, (size_t)(e->len + 7) / 8 + 1);
    for (i = 0; i < e->len; i++)
        if (e->s[i] == '1') b[i >> 3] = (unsigned char)(b[i >> 3] | (0x80 >> (i & 7)));
    return v_bitmem(hi_emit(HI_SADDR, TY_INT, -1, -1, intern_bin((char *)b, (e->len + 7) / 8), NULL),
                    iconst(e->len), e->len);
}

/* a BIT(1) value as 0 or 1 */
static int bit_reg(Val x) {
    int b;
    if (!x.mem) return x.v;
    b = hi_emit(HI_LOAD, TY_CHAR | TY_UNSIGNED, x.v, -1, 0, NULL);
    return bin(HI_SRL, b, iconst(7));
}

/* any bit value in memory */
static Val bit_mem(Val x) {
    int t;
    if (x.mem) return x;
    t = char_temp(1);
    hi_emit(HI_STORE, TY_CHAR, t, bin(HI_SLL, x.v, iconst(7)), 0, NULL);
    return v_bitmem(t, iconst(1), 1);
}

static int bits_reg_pair(Val x, Val y) {
    return !x.mem && !y.mem;
}

/* & | and exclusive or (G 9.4.2.2, .13, .17) */
static Val bit_logic(int op, Val x, Val y) {
    int n;
    int place;
    int args[6];
    if (bits_reg_pair(x, y))
        return v_bit(bin(op == T_AND ? HI_AND : op == T_OR ? HI_OR : HI_XOR, x.v, y.v));
    x = bit_mem(x);
    y = bit_mem(y);
    n = (x.t.len >= 0 && y.t.len >= 0) ? imax(x.t.len, y.t.len) : -1;
    place = bit_place(n, bin(HI_ADD, x.len, y.len));
    args[0] = iconst(op == T_AND ? 0 : op == T_OR ? 1 : 2);
    args[1] = place;
    args[2] = x.v; args[3] = x.len; args[4] = y.v; args[5] = y.len;
    return v_bitmem(place, call_n("pli_bitop", 6, args), n);
}

static Val bit_not(Val x) {
    int place;
    if (!x.mem) return v_bit(bin(HI_XOR, x.v, iconst(1)));
    place = bit_place(x.t.len, x.len);
    call3("pli_bitnot", place, x.v, x.len);
    return v_bitmem(place, x.len, x.t.len);
}

static Val bit_cat(Val x, Val y) {
    int n;
    int place;
    int args[5];
    x = bit_mem(x);
    y = bit_mem(y);
    n = (x.t.len >= 0 && y.t.len >= 0) ? x.t.len + y.t.len : -1;
    place = bit_place(n, bin(HI_ADD, x.len, y.len));
    args[0] = place; args[1] = x.v; args[2] = x.len; args[3] = y.v; args[4] = y.len;
    return v_bitmem(place, call_n("pli_bitcat", 5, args), n);
}

static int bit_compare(int op, Val x, Val y) {
    int c;
    if (bits_reg_pair(x, y)) return bin(cmp_op(op), x.v, y.v);
    x = bit_mem(x);
    y = bit_mem(y);
    c = call4("pli_bitcmp", x.v, x.len, y.v, y.len);
    return bin(cmp_op(op), c, iconst(0));
}

/* CONVERT-TO-CHARACTER of bits: '0' and '1' (G 9.6.1.5 Case 3) */
static Val bit_to_char(Val x) {
    Val r;
    x = bit_mem(x);
    memset(&r, 0, sizeof(r));
    r.v = x.t.len >= 0 ? char_temp(x.t.len) : dyn_alloc(x.len);
    call3("pli_bit2char", r.v, x.v, x.len);
    r.len = x.len;
    r.t = ty_char(x.t.len, x.t.len < 0);
    return r;
}

/* CONVERT-TO-ARITHMETIC of bits (G 9.6.1.7 Case 2): FIXED BINARY(n),
 * unsigned */
static Val bit_to_fix(Val x) {
    int n;
    n = x.t.len < 0 ? N_FIXBIN : imin(imax(x.t.len, 1), N_FIXBIN);
    if (!x.mem) return v_arith(x.v, ty_fixbin(1));
    return v_arith(call2("pli_bit2int", x.v, x.len), ty_fixbin(n));
}

/* CONVERT-TO-BIT (G 9.6.1.4): of arithmetic, |x|'s integer part in a
 * length by its type (Step 1.2); of characters, their 0s and 1s */
static Val to_bits(Val x) {
    if (x.t.k == TK_BIT) return x;
    if (x.t.k == TK_CHAR) {
        int place;
        place = x.t.len >= 0 ? bit_place(x.t.len, x.len) : bit_place(-1, x.len);
        call4("pli_char2bit", place, x.v, x.len, iconst(pl_rtline(wl_line)));
        return v_bitmem(place, x.len, x.t.len);
    }
    if (ty_arith(x.t)) {
        int p;
        int place;
        switch (x.t.k) {
        case TK_FIXBIN: p = x.t.p - x.t.q; break;
        case TK_FIXDEC: p = dig_dec2bin(imax(x.t.p - x.t.q, 0)); break;
        case TK_FLTBIN: p = x.t.p; break;
        default: p = dig_dec2bin(x.t.p); break;
        }
        if (p > N_FIXBIN) p = N_FIXBIN;
        if (p < 1) return v_bitmem(char_temp(1), iconst(0), 0);
        place = bit_place(p, iconst(p));
        call3("pli_int2bit", place, to_int(x), iconst(p));
        return v_bitmem(place, iconst(p), p);
    }
    w_error("this value has no BIT conversion");
    return v_bit(iconst(0));
}

/* assignment to BIT(n): cut, or padded with zeros on the right */
static void bit_store(int addr, PTy t, Val x) {
    if (x.t.k != TK_BIT) x = to_bits(x);
    if (t.len == 1 && !x.mem) {
        hi_emit(HI_STORE, TY_CHAR, addr, bin(HI_SLL, x.v, iconst(7)), 0, NULL);
        return;
    }
    x = bit_mem(x);
    call4("pli_bitmove", addr, iconst(t.len), x.v, x.len);
}

static void put_bits(int f, Val x) {
    if (!x.mem) { call2("pli_put_bit1", f, x.v); return; }
    call3("pli_put_bits", f, x.v, x.len);
}
