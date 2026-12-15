/* s370_rtnames.h -- the runtime's entry points by their C names and the
 * eight-character external names the S/370 code calls them by.  The
 * runtime (runtime/s370/f77rt.h) gives each C function the same
 * external name with an asm label; tests/host/rtnames.sh checks the
 * two agree.  cc370 would otherwise mangle f77_wr_begin and
 * f77_wr_begin_int both to F77@WR@B.
 *
 * "I#" names are the specific intrinsics a program passes as actual
 * arguments (F77 15.9.3): the runtime's by-reference copies. */
static char *s370_rt_map[] = {
    "f77_wr_begin",     "F77WRBEG",
    "f77_wr_begin_int", "F77WRBI",
    "f77_wr_i",         "F77WRI",
    "f77_wr_d",         "F77WRD",
    "f77_wr_r",         "F77WRR",
    "f77_wr_c",         "F77WRC",
    "f77_wr_z",         "F77WRZ",
    "f77_wr_a",         "F77WRA",
    "f77_wr_l",         "F77WRL",
    "f77_wr_end",       "F77WREND",
    "f77_wu_begin",     "F77WUBEG",
    "f77_wu",           "F77WU",
    "f77_wu_end",       "F77WUEND",
    "f77_rd_begin",     "F77RDBEG",
    "f77_rd_begin_int", "F77RDBI",
    "f77_rd_i",         "F77RDI",
    "f77_rd_in",        "F77RDIN",
    "f77_fmt_lim",      "F77FMTLM",
    "f77_wr_in",        "F77WRIN",
    "f77_rd_d",         "F77RDD",
    "f77_rd_r",         "F77RDR",
    "f77_rd_s",         "F77RDS",
    "f77_rd_c",         "F77RDC",
    "f77_rd_z",         "F77RDZ",
    "f77_rd_end",       "F77RDEND",
    "f77_nml_begin",    "F77NMLBG",
    "f77_nml_dim",      "F77NMLDM",
    "f77_nml_item",     "F77NMLIT",
    "f77_nml_end",      "F77NMLEN",
    "f77_ru_begin",     "F77RUBEG",
    "f77_ru",           "F77RU",
    "f77_ru_end",       "F77RUEND",
    "f77_set_rec",      "F77SETRC",
    "f77_dfile",        "F77DFILE",
    "f77_darec",        "F77DAREC",
    "f77_dadone",       "F77DADON",
    "f77_open",         "F77OPEN",
    "f77_close",        "F77CLOSE",
    "f77_inquire",      "F77INQR",
    "f77_inq",          "F77INQ",
    "f77_rewind",       "F77REWND",
    "f77_backspace",    "F77BKSP",
    "f77_endfile",      "F77ENDF",
    "f77_pause",        "F77PAUSE",
    "f77_ipow",         "F77IPOW",
    "f77_dpow_i",       "F77DPOWI",
    "f77_rpow_i",       "F77RPOWI",
    "f77_cabs",         "F77CABS",
    "f77_cdiv",         "F77CDIV",
    "f77_zabs",         "F77ZABS",
    "f77_zdiv",         "F77ZDIV",
    "f77_zpow_i",       "F77ZPOWI",
    "f77_zpow_c",       "F77ZPOWC",
    "f77_zlog",         "F77ZLOG",
    "f77_zexp",         "F77ZEXP",
    "f77_zsqrt",        "F77ZSQRT",
    "f77_zsin",         "F77ZSIN",
    "f77_zcos",         "F77ZCOS",
    "f77_cpow_i",       "F77CPOWI",
    "f77_cpow_c",       "F77CPOWC",
    "f77_clog",         "F77CLOG",
    "f77_cexp",         "F77CEXP",
    "f77_csqrt",        "F77CSQRT",
    "f77_csin",         "F77CSIN",
    "f77_ccos",         "F77CCOS",
    "f77_strcpy",       "F77STRCP",
    "f77_strcmp",       "F77STRCM",
    "f77_lstrcmp",      "F77LSTRC",
    "f77_cat",          "F77CAT",
    "f77_index",        "F77INDEX",
    /* the libm names the front end emits, to the runtime's entries
     * (runtime/s370/f77m.h): FORTLIB's checks of the argument and its
     * messages are REAL's or DOUBLE PRECISION's, so the two have their
     * own names, FORTLIB's mostly; a REAL argument is widened to DOUBLE
     * PRECISION for these */
    "sqrt", "DSQRT", "sin", "DSIN", "cos", "DCOS", "tan", "DTAN",
    "asin", "DASIN", "acos", "DACOS", "atan", "DATAN", "atan2", "DATAN2",
    "exp", "DEXP", "log", "DLOG", "log10", "DLOG10", "sinh", "DSINH", "cosh", "DCOSH",
    "tanh", "DTANH", "pow", "DPOW",
    "sqrtf", "SQRT", "sinf", "SIN", "cosf", "COS", "tanf", "TAN",
    "asinf", "ASIN", "acosf", "ACOS", "atanf", "ATAN", "atan2f", "ATAN2",
    "expf", "EXP", "logf", "LOG", "log10f", "LOG10", "sinhf", "SINH", "coshf", "COSH",
    "tanhf", "TANH", "powf", "POW",
    /* the runtime's own: C89 has no trunc or round */
    "trunc", "F77DINT", "round", "F77DNINT", "truncf", "F77DINT", "roundf", "F77DNINT",
    "exit", "EXIT",
    /* pli370: pli's C entry, `main', is C's own, which libc370's
     * startup calls; fort370's is its main program's, F77MAIN */
    "main", "MAIN",
    /* pli370: the PL/I run time (runtime/plirt.c, which runtime/port.py
     * labels from this table) */
    "pli_start",         "PLISTART",
    "pli_finish",        "PLIFINSH",
    "pli_stop",          "PLISTOP",
    "pli_sysprint",      "PLISYSPR",
    "pli_sysin",         "PLISYSIN",
    "pli_select_error",  "PLISELER",
    "pli_no_return",     "PLINORET",
    "pli_put_skip",      "PLIPSKIP",
    "pli_put_page",      "PLIPPAGE",
    "pli_put_line",      "PLIPLINE",
    "pli_put_list",      "PLIPLIST",
    "pli_put_char",      "PLIPCHAR",
    "pli_put_bit1",      "PLIPBIT1",
    "pli_put_fixed",     "PLIPFIX",
    "pli_put_dec",       "PLIPDEC",
    "pli_put_flt",       "PLIPFLT",
    "pli_put_bits",      "PLIPBITS",
    "pli_fix2char",      "PLIF2C",
    "pli_dec",           "PLIDEC",
    "pli_dec_cmp",       "PLIDECMP",
    "pli_dec2int",       "PLID2I",
    "pli_int2dec",       "PLII2D",
    "pli_bin2dec",       "PLIB2D",      /* pli's P10: FIXED BINARY(p,q) */
    "pli_dec2bin",       "PLID2B",
    "pli_dec2char",      "PLID2C",
    "pli_dec2dbl",       "PLID2F",
    "pli_dbl2dec",       "PLIF2D",
    "pli_flt2char",      "PLIFL2C",
    "pli_math",          "PLIMATH",
    "pli_char2dec",      "PLIC2D",
    "pli_char2int",      "PLIC2I",
    "pli_char2dbl",      "PLIC2F",
    "pli_bitop",         "PLIBOP",
    "pli_bitnot",        "PLIBNOT",
    "pli_bitcat",        "PLIBCAT",
    "pli_bitcmp",        "PLIBCMP",
    "pli_bitmove",       "PLIBMOVE",
    "pli_bitsub",        "PLIBSUB",
    "pli_bitput",        "PLIBPUT",
    "pli_retc",          "PLIRETC",
    "pli_retv",          "PLIRETV",
    "pli_bit2int",       "PLIB2I",
    "pli_int2bit",       "PLII2B",
    "pli_bit2char",      "PLIB2C",
    "pli_char2bit",      "PLIC2B",
    "pli_bitindex",      "PLIBINDX",
    "pli_bitrep",        "PLIBREP",     /* pli's P10: REPEAT of a bit string */
    "pli_every",         "PLIEVERY",
    "pli_bool",          "PLIBOOL",
    "pli_cmove",         "PLICMOVE",
    "pli_vmove",         "PLIVMOVE",
    "pli_cat",           "PLICAT",
    "pli_ccmp",          "PLICCMP",
    "pli_index",         "PLIINDEX",
    "pli_index_from",    "PLIINDXF",
    "pli_verify",        "PLIVERFY",
    "pli_tally",         "PLITALLY",
    "pli_translate",     "PLITRANS",
    "pli_copy",          "PLICOPY",
    "pli_reverse",       "PLIREVRS",
    "pli_trim",          "PLITRIM",
    "pli_fill",          "PLIFILL",
    "pli_collate",       "PLICOLL",
    "pli_datetime",      "PLIDATIM",
    "pli_alloc",         "PLIALLOC",
    "pli_free",          "PLIFREE",
    /* pli's P10: CONTROLLED */
    "pli_ctl_alloc",     "PLICTLA",
    "pli_ctl_cur",       "PLICTLC",
    "pli_ctl_free",      "PLICTLF",
    "pli_ctl_count",     "PLICTLN",
    "pli_wait",          "PLIWAIT",     /* pli's P10: WAIT, runtime/pliwait.asm */
    "pli_area_alloc",    "PLIAALLO",
    "pli_area_free",     "PLIAFREE",
    "pli_area_init",     "PLIAINIT",
    "pli_replicate",     "PLIREPL",     /* pli370: AUTOMATIC INITIAL's runs (pli 64e02e7b) */
    "pli_area_copy",     "PLIACOPY",
    /* the conditions (pli's P4) */
    "pli_blk_enter",     "PLIBENTR",
    "pli_blk_exit",      "PLIBEXIT",
    "pli_blk_resume",    "PLIBRES",
    "pli_on",            "PLION",
    "pli_revert",        "PLIREVRT",
    "pli_raise",         "PLIRAISE",
    "pli_signal",        "PLISIGNL",
    "pli_fltchk",        "PLIFLTCK",
    "pli_size_dec",      "PLISIZED",
    "pli_size_int",      "PLISIZEI",
    "pli_oncode",        "PLIONCOD",
    "pli_onsource",      "PLIONSRC",
    "pli_onsource_set",  "PLIONSST",
    "pli_onchar",        "PLIONCHR",
    "pli_onchar_set",    "PLIONCST",
    "pli_end_main",      "PLIENDM",
    "pli_sqrt",          "PLISQRT",     /* runtime/plisqrt.asm */
    /* stream I/O (pli's P5) */
    "pli_file_ref",      "PLIFREF",
    "pli_file_std",      "PLIFSTD",
    "pli_open",          "PLIOPEN",
    "pli_close",         "PLICLOSE",
    "pli_fileopen",      "PLIFOPEN",
    "pli_put_begin",     "PLIPBEG",
    "pli_get_begin",     "PLIGBEG",
    "pli_put_list_end",  "PLIPLEND",
    "pli_get_item",      "PLIGITEM",
    "pli_get_skip",      "PLIGSKIP",
    "pli_io_end",        "PLIIOEND",
    "pli_iocond",        "PLIIOCND",
    "pli_onfile",        "PLIONFIL",
    "pli_pageno",        "PLIPAGEN",
    "pli_set_pageno",    "PLISPAGE",
    "pli_lineno",        "PLILINEN",
    "pli_count",         "PLICOUNT",    /* pli's P10: COUNT(file) */
    "pli_sfile_in",      "PLISFIN",
    "pli_sfile_out",     "PLISFOUT",
    "pli_sfile_len",     "PLISFLEN",
    /* EDIT (pli's P5b) */
    "pli_eout_int",      "PLIEOINT",
    "pli_eout_dec",      "PLIEODEC",
    "pli_eout_flt",      "PLIEOFLT",
    "pli_eout_char",     "PLIEOCHR",
    "pli_eout_bits",     "PLIEOBIT",
    "pli_eout_pic",      "PLIEOPIC",
    "pli_fmt_ctl",       "PLIFMTC",
    "pli_ein",           "PLIEIN",
    /* PICTURE variables (pli's P5c) */
    "pli_pic_value",     "PLIPICV",
    "pli_pic_store",     "PLIPICS",
    "pli_pic_valid",     "PLIPICOK",
    "pli_pic_len",       "PLIPICL",
    "pli_edit_dec",      "PLIEDDEC",
    "pli_edit_dbl",      "PLIEDDBL",
    "pli_edit_char",     "PLIEDCHR",
    /* record I/O (pli's P6) */
    "pli_rec_begin",     "PLIRBEG",
    "pli_read",          "PLIREAD",
    "pli_read_into",     "PLIRINTO",
    "pli_read_into_var", "PLIRINTV",    /* pli370: a VARYING record (pli 6c282594) */
    "pli_read_set",      "PLIRSET",
    "pli_read_keyto",    "PLIRKEYT",
    "pli_write",         "PLIWRITE",
    "pli_rewrite",       "PLIREWRT",
    "pli_delete",        "PLIDELET",
    "pli_onkey",         "PLIONKEY",
    /* pli 43eb8b71 and da70967d: DISPLAY, LOCATE, READ IGNORE */
    "pli_display",       "PLIDISP",
    "pli_display_reply", "PLIDISPR",
    "pli_locate",        "PLILOCAT",
    "pli_read_ignore",   "PLIRIGN",
    /* pli 49b3d073: F's character and floating-point pictures */
    "pli_eout_fltpic",   "PLIEOFPC",
    "pli_fpic_value",    "PLIFPVAL",
    "pli_fpic_store",    "PLIFPSTO",
    "pli_cpic_move",     "PLICPMOV",
    /* pli ade0ff9f: the sort interface, IHESRTA-D and PLISRTA-D */
    "pli_sort_open",     "PLISOOPN",
    "pli_sort_more",     "PLISOMOR",
    "pli_sort_put",      "PLISOPUT",
    "pli_sort_run",      "PLISORUN",
    "pli_sort_next",     "PLISONXT",
    "pli_sort_rec",      "PLISOREC",
    "pli_sort_len",      "PLISOLEN",
    "pli_sort_got",      "PLISOGOT",
    "pli_sort_close",    "PLISOCLS",
    /* pli b733409f: dumps and checkpoints */
    "pli_dump",          "PLIRDUMP",
    "pli_ckpt",          "PLIRCKPT",
    "pli_restart",       "PLIRREST",
    /* pli 20e6b37d: CHECK */
    "pli_check",         "PLICHECK",
    "pli_chk_note",      "PLICHKNO",
    "pli_chk_take",      "PLICHKTK",
    "pli_check_name",    "PLICHKNM",
    "pli_check_data",    "PLICHKDA",
    "pli_check_data_end", "PLICHKDE",
    /* pli e03a9092-cfba7bb2: EVENT, EXCLUSIVE, COMPLEX */
    "pli_put_text",      "PLIPTEXT",
    "pli_cmath",         "PLICMATH",
    "pli_io_event",      "PLIIOEV",
    "pli_io_event_end",  "PLIIOEVE",
    "pli_wait_mark",     "PLIWMARK",
    "pli_wait_io",       "PLIWIO",
    "pli_wait_check",    "PLIWCHK",
    "pli_ev_completion", "PLIEVCMP",
    "pli_ev_status",     "PLIEVSTA",
    "pli_ev_set_completion","PLIEVSCP",
    "pli_ev_set_status", "PLIEVSST",
    "pli_ev_assign",     "PLIEVASG",
    "pli_display_event", "PLIDEVT",
    "pli_display_event_end","PLIDEVTE",
    "pli_cx_split",      "PLICXSPL",
    "pli_cx_char",       "PLICXCHR",
    "pli_ein_cx",        "PLIEINCX",
    "pli_nolock",        "PLINOLCK",
    "pli_unlock",        "PLIUNLCK",
    "pli_delay",         "PLIDELAY",
    /* pli 14158562: FILEREAD and FILEWRITE, which PLI370 refuses */
    "pli_fileread",      "PLIFREAD",
    "pli_filewrite",     "PLIFWRIT",
    /* pli d9756126: a main procedure's PARM from argv, SLOW-32's alone */
    "pli_main_parm",     "PLIMPARM",
    "pli_main_parm_len", "PLIMPLEN",
    /* pli's P10: STRINGRANGE; PUT DATA and GET DATA */
    "pli_strg",          "PLISTRG",
    "pli_put_data",      "PLIPDATA",
    "pli_put_data_name", "PLIPDNAM",
    "pli_put_data_pic",  "PLIPDPIC",
    "pli_put_data_end",  "PLIPDEND",
    "pli_get_data_name", "PLIGDNAM",
    "pli_gd_is",         "PLIGDIS",
    "pli_gd_sub",        "PLIGDSUB",
    "pli_gd_noname",     "PLIGDNON",
    "pli_datafield",     "PLIDATAF",
    /* pli370: non-local GO TO (pli's P3g): libc370's, whose setjmp is
     * the macro for __setj */
    "setjmp",            "@@SETJ",
    "longjmp",           "LONGJMP",
    0 };

/* Is this libm name one whose REAL argument widens to double? */
static int s370_rt_libm(char *name) {
    static char *libm[] = { "sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
        "exp", "log", "log10", "sinh", "cosh", "tanh", "pow",
        "sqrtf", "sinf", "cosf", "tanf", "asinf", "acosf", "atanf", "atan2f",
        "expf", "logf", "log10f", "sinhf", "coshf", "tanhf", "powf",
        "trunc", "round", "truncf", "roundf", 0 };
    int i;
    i = 0;
    while (libm[i]) { if (strcmp(libm[i], name) == 0) return 1; i = i + 1; }
    return 0;
}

/* Does the runtime's C convention apply to a call of this name?  The
 * runtime's own entries, the libm names and exit; everything else is
 * a Fortran unit, called by reference. */
static int s370_rt_is_c(char *name) {
    if (name == 0) return 0;
    if (strncmp(name, "f77_", 4) == 0 || strncmp(name, "f77i_", 5) == 0) return 1;
    if (strncmp(name, "pli_", 4) == 0) return 1;     /* pli370 */
    if (strcmp(name, "memmove") == 0) return 1;      /* pli370: a structure's assignment */
    if (strcmp(name, "setjmp") == 0 || strcmp(name, "longjmp") == 0) return 1;   /* pli370 */
    if (strcmp(name, "exit") == 0) return 1;
    return s370_rt_libm(name);
}

/* The external name of a runtime entry, or 0 when the name is not one. */
static char *s370_rt_extname(char *name) {
    int i;
    static char ibuf[12];
    i = 0;
    while (s370_rt_map[i]) {
        if (strcmp(s370_rt_map[i], name) == 0) return s370_rt_map[i + 1];
        i = i + 2;
    }
    if (strncmp(name, "f77i_", 5) == 0) {
        /* f77i_dsqrt -> I#DSQRT */
        int n;
        ibuf[0] = 'I'; ibuf[1] = '#';
        n = 2;
        i = 5;
        while (name[i] && n < 8) {
            ibuf[n] = (char)toupper((unsigned char)name[i]);
            n = n + 1; i = i + 1;
        }
        ibuf[n] = 0;
        return ibuf;
    }
    return 0;
}
