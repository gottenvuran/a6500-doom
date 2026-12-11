// Force-included into every Doom source file: routes stdout/stderr output
// synchronously to logcat (a pipe + reader thread loses the last lines when
// the camera goes down).
#ifndef CAMLOG_H
#define CAMLOG_H
#include <stdio.h>
#include <stdarg.h>

int cam_printf(const char *fmt, ...);
int cam_vprintf(const char *fmt, va_list ap);
int cam_fprintf(FILE *f, const char *fmt, ...);
int cam_vfprintf(FILE *f, const char *fmt, va_list ap);
int cam_puts(const char *s);
int cam_putchar(int c);
int cam_fputs(const char *s, FILE *f);
void cam_trace(const char *fmt, ...);

// Frame profiler: CAM_PROF_BEGIN(x) ... CAM_PROF_END(x, slot) adds the elapsed ns to cam_prof[slot].
#include <stdint.h>
#include <time.h>
enum { PROF_TICS, PROF_DISPLAY, PROF_RENDER, PROF_CONVERT, PROF_DRAWFRAME, PROF_SLOTS };
extern uint64_t cam_prof[PROF_SLOTS];
static inline uint64_t cam_nanos(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t) ts.tv_sec * 1000000000u + ts.tv_nsec;
}
#define CAM_PROF_BEGIN(v) uint64_t v = cam_nanos()
#define CAM_PROF_END(v, slot) (cam_prof[slot] += cam_nanos() - (v))

#define printf   cam_printf
#define vprintf  cam_vprintf
#define fprintf  cam_fprintf
#define vfprintf cam_vfprintf
#define puts     cam_puts
#define putchar  cam_putchar
#define fputs    cam_fputs
#endif
