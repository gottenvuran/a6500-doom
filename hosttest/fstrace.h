// Force-included: logs stdout lines and file/memory calls to an fsync'd trace file,
// so the last operation before a hard camera reset survives the reboot.
#ifndef FSTRACE_H
#define FSTRACE_H
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
void tr_log(const char *fmt, ...);
int tr_printf(const char *fmt, ...);
int tr_vprintf(const char *fmt, va_list ap);
int tr_fprintf(FILE *f, const char *fmt, ...);
int tr_vfprintf(FILE *f, const char *fmt, va_list ap);
int tr_puts(const char *s);
int tr_putchar(int c);
FILE *tr_fopen(const char *p, const char *m, const char *where, int line);
int tr_fseek(FILE *f, long off, int wh, const char *where, int line);
size_t tr_fread(void *b, size_t s, size_t n, FILE *f, const char *where, int line);
int tr_fclose(FILE *f, const char *where, int line);
void *tr_malloc(size_t n, const char *where, int line);
#ifndef FSTRACE_IMPL
#define printf(...)        tr_printf(__VA_ARGS__)
#define vprintf(f, a)      tr_vprintf(f, a)
#define fprintf(...)       tr_fprintf(__VA_ARGS__)
#define vfprintf(f, x, a)  tr_vfprintf(f, x, a)
#define puts(s)            tr_puts(s)
#define putchar(c)         tr_putchar(c)
#define fopen(p, m)        tr_fopen(p, m, __FILE__, __LINE__)
#define fseek(f, o, w)     tr_fseek(f, o, w, __FILE__, __LINE__)
#define fread(b, s, n, f)  tr_fread(b, s, n, f, __FILE__, __LINE__)
#define fclose(f)          tr_fclose(f, __FILE__, __LINE__)
#define malloc(n)          tr_malloc(n, __FILE__, __LINE__)
#endif
#endif
