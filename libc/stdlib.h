/* SPDX-License-Identifier: GPL-2.0-only
 * What QuickNES wants of the C library: host/libc.c */
#pragma once
#include <stddef.h>
void *malloc(size_t n);
void *calloc(size_t a, size_t b);
void *realloc(void *p, size_t n);
void free(void *p);
int abs(int n);
long labs(long n);
/* its header takes clang for this target for Microsoft's compiler */
#define _byteswap_ushort __builtin_bswap16
#define _byteswap_ulong __builtin_bswap32
#define _byteswap_uint64 __builtin_bswap64
