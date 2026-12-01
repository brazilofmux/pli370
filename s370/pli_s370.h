/* pli_s370.h -- pli's front end on fort370's S/370 back end: the part
 * before the HIR.  pli.c includes this in place of SLOW-32's f77_shim.h
 * and f77_contract.h when built with -DPLI_TARGET_S370; pli_s370_hir.h
 * follows hir.h, and pli_s370_main.h follows the code generator.
 *
 * The back end (backend/, copied from fort370) marks its S/370
 * differences with F77_TARGET_S370 and takes doubles as one value
 * (F77_NATIVE_F64), as fort370's driver sets them.  Its tables are
 * sized by F77_ROOM: 1 on MVS, where the compiler and its tables share
 * a region, 4 on a host -- fort370's choice, kept until pli370 has
 * measured its own (S3).
 */
#ifndef PLI_S370_H
#define PLI_S370_H

#include <ctype.h>

#define F77_TARGET_S370 1
#define F77_NATIVE_F64 1
/* pli's own: a long FLOAT one value, and FLOAT constants as their
 * text (pli_float.h, which sets them too, but after pli_lower.h has
 * been read) */
#define PLI_NATIVE_F64 1
#define PLI_FCONST_TEXT 1

#ifndef F77_ROOM
#ifdef __MVS__
#define F77_ROOM 1
#else
#define F77_ROOM 4
#endif
#endif

#ifndef O_BINARY
#define O_BINARY 0
#endif

#include "f77_shim.h"
#include "f77_contract.h"

#endif
