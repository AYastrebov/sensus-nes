/* SPDX-License-Identifier: GPL-2.0-only
 * The few functions of the C library that the emulator needs. OpenIHU's own memcpy and memset go byte by byte, which is slow for whole pictures. */
#include <ihu/ihu.h>

typedef unsigned __attribute__((may_alias)) word;
#define ALIGNED(a, b) (!(((size_t)(a) | (size_t)(b)) & 3))

void *memcpy(void *to, const void *from, size_t n)
{
  BYTE *d = to; const BYTE *s = from;
  if (!(((size_t)d ^ (size_t)s) & 3)) {
    for (; n && !ALIGNED(d, s); n--) *d++ = *s++;
    for (; n >= 16; n -= 16, d += 16, s += 16) {
      word *a = (word *)d; const word *b = (const word *)s;
      a[0] = b[0]; a[1] = b[1]; a[2] = b[2]; a[3] = b[3];
    }
  }
  while (n--) *d++ = *s++;
  return to;
}
void *memmove(void *to, const void *from, size_t n)
{
  BYTE *d = to; const BYTE *s = from;
  if (d <= s || d >= s + n) {
    if (d + 16 <= s || d >= s + n) return memcpy(to, from, n);
    while (n--) *d++ = *s++;
  } else while (n--) d[n] = s[n];
  return to;
}
void *memset(void *to, int c, size_t n)
{
  BYTE *d = to;
  unsigned w = (BYTE)c * 0x01010101u;
  for (; n && !ALIGNED(d, 0); n--) *d++ = (BYTE)c;
  for (; n >= 16; n -= 16, d += 16) { word *a = (word *)d; a[0] = a[1] = a[2] = a[3] = w; }
  while (n--) *d++ = (BYTE)c;
  return to;
}
int memcmp(const void *a, const void *b, size_t n)
{
  const BYTE *p = a, *q = b;
  for (; n; n--, p++, q++) if (*p != *q) return *p - *q;
  return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (BYTE)*a - (BYTE)*b; }
int abs(int n) { return n < 0 ? -n : n; }
long labs(long n) { return n < 0 ? -n : n; }

/* The size is kept in front, for realloc; 8 bytes, so that the rest stays aligned as LocalAlloc gave it */
void *malloc(size_t n)
{
  size_t *p = n < 0x7FFFFFF0u ? ihu_alloc(n + 8) : 0;
  if (!p) return 0;
  *p = n;
  return p + 2;
}
void free(void *p) { if (p) ihu_free((size_t *)p - 2); }
void *calloc(size_t a, size_t b) { return b && a > 0x7FFFFFF0u / b ? 0 : malloc(a * b); }     /* LocalAlloc clears it */
void *realloc(void *p, size_t n)
{
  void *q = malloc(n);
  if (p && q) { size_t had = ((size_t *)p)[-2]; memcpy(q, p, had < n ? had : n); free(p); }
  return q;
}
