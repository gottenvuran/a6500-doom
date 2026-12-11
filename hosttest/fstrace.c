#define FSTRACE_IMPL
#include "fstrace.h"
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

static int tfd = -1;
static unsigned long count = 0;

void tr_log(const char *fmt, ...)
{
    if (tfd < 0) tfd = open("/data/local/tmp/doom/trace.txt", O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
    char buf[600];
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    int n = snprintf(buf, sizeof buf, "%lu %ld.%03ld ", ++count, (long)ts.tv_sec, ts.tv_nsec / 1000000);
    va_list ap; va_start(ap, fmt);
    n += vsnprintf(buf + n, sizeof buf - n - 1, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof buf - 2) n = sizeof buf - 2;
    if (buf[n - 1] != '\n') buf[n++] = '\n';
    write(tfd, buf, n);
    fsync(tfd);
    write(1, buf, n);
}

int tr_vprintf(const char *fmt, va_list ap)
{
    char b[1024]; int n = vsnprintf(b, sizeof b, fmt, ap);
    while (n > 0 && (b[n-1] == '\n')) b[--n] = 0;
    if (n > 0) tr_log("OUT %s", b);
    return n;
}
int tr_printf(const char *fmt, ...) { va_list a; va_start(a, fmt); int n = tr_vprintf(fmt, a); va_end(a); return n; }
int tr_vfprintf(FILE *f, const char *fmt, va_list ap) { if (f == stdout || f == stderr) return tr_vprintf(fmt, ap); return vfprintf(f, fmt, ap); }
int tr_fprintf(FILE *f, const char *fmt, ...) { va_list a; va_start(a, fmt); int n = tr_vfprintf(f, fmt, a); va_end(a); return n; }
int tr_puts(const char *s) { tr_log("OUT %s", s); return 1; }
int tr_putchar(int c) { return c; }

FILE *tr_fopen(const char *p, const char *m, const char *w, int l)
{
    tr_log("fopen(%s, %s) @%s:%d", p, m, w, l);
    FILE *f = fopen(p, m);
    tr_log("  -> %p", (void *)f);
    return f;
}
int tr_fseek(FILE *f, long o, int wh, const char *w, int l)
{
    tr_log("fseek(%p, %ld, %d) @%s:%d", (void *)f, o, wh, w, l);
    int r = fseek(f, o, wh);
    tr_log("  -> %d", r);
    return r;
}
size_t tr_fread(void *b, size_t s, size_t n, FILE *f, const char *w, int l)
{
    static int reads = 0;
    int verbose = ++reads <= 400;
    if (verbose) tr_log("fread(%p, %zu x %zu) @%s:%d", (void *)f, s, n, w, l);
    size_t r = fread(b, s, n, f);
    if (verbose) tr_log("  -> %zu", r);
    return r;
}
int tr_fclose(FILE *f, const char *w, int l) { tr_log("fclose(%p) @%s:%d", (void *)f, w, l); return fclose(f); }
void *tr_malloc(size_t n, const char *w, int l)
{
    void *p = malloc(n);
    if (n >= 64 * 1024) tr_log("malloc(%zu) = %p @%s:%d", n, p, w, l);
    return p;
}
