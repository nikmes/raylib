/*
 * psp_raymath_abi.c - keep scalar raymath external symbols in libraylib.a when
 * PSP_RAYMATH_CORE=1 compiled rcore.c/rmodels.c against psp_raymath.h (P11-S14).
 * Apps that include upstream raymath.h (inline semantics) may reference these.
 */
#if defined(PLATFORM_PSP) && defined(PSP_RAYMATH_CORE) && (PSP_RAYMATH_CORE == 1)
#define RAYMATH_IMPLEMENTATION
#include "raymath.h"
#else
typedef int psp_raymath_abi_dummy;
#endif
