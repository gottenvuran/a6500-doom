#include "camlog.h"
// camlog.h is force-included before this file, so undo its redirections here.
#undef printf
#undef vprintf
#undef fprintf
#undef vfprintf
#undef puts
#undef putchar
#undef fputs
#include <android/log.h>
#include <dlfcn.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include <sys/ucontext.h>

static pthread_mutex_t s_lock = PTHREAD_MUTEX_INITIALIZER;
static char s_line[1024];
static size_t s_len = 0;

static void flushLine(void)
{
    s_line[s_len] = 0;
    __android_log_write(ANDROID_LOG_INFO, "CamDoom-stdout", s_line);
    s_len = 0;
}

static void emit(const char *s, size_t n)
{
    pthread_mutex_lock(&s_lock);
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n') { flushLine(); continue; }
        if (s_len >= sizeof s_line - 1) flushLine();
        s_line[s_len++] = s[i];
    }
    pthread_mutex_unlock(&s_lock);
}

int cam_vprintf(const char *fmt, va_list ap)
{
    char buf[2048];
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n > 0) emit(buf, n < (int)sizeof buf ? (size_t)n : sizeof buf - 1);
    return n;
}
int cam_printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); int n = cam_vprintf(fmt, ap); va_end(ap); return n; }
int cam_vfprintf(FILE *f, const char *fmt, va_list ap)
{
    if (f == stdout || f == stderr) return cam_vprintf(fmt, ap);
    return vfprintf(f, fmt, ap);
}
int cam_fprintf(FILE *f, const char *fmt, ...) { va_list ap; va_start(ap, fmt); int n = cam_vfprintf(f, fmt, ap); va_end(ap); return n; }
int cam_puts(const char *s) { emit(s, strlen(s)); emit("\n", 1); return 1; }
int cam_putchar(int c) { char ch = (char)c; emit(&ch, 1); return c; }
int cam_fputs(const char *s, FILE *f)
{
    if (f == stdout || f == stderr) { emit(s, strlen(s)); return 1; }
    return fputs(s, f);
}

void cam_trace(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    __android_log_vprint(ANDROID_LOG_INFO, "CamDoom-trace", fmt, ap);
    va_end(ap);
}

// ---- crash handler: log where it happened, then exit quietly -------------
static void describe(const char *what, void *addr)
{
    Dl_info di;
    if (addr && dladdr(addr, &di) && di.dli_fname) {
        __android_log_print(ANDROID_LOG_FATAL, "CamDoom-crash", "  %s %p = %s+0x%lx (%s+0x%lx)",
            what, addr, di.dli_fname, (unsigned long)((char *)addr - (char *)di.dli_fbase),
            di.dli_sname ? di.dli_sname : "?", di.dli_saddr ? (unsigned long)((char *)addr - (char *)di.dli_saddr) : 0ul);
    } else {
        __android_log_print(ANDROID_LOG_FATAL, "CamDoom-crash", "  %s %p", what, addr);
    }
}

static void onCrash(int sig, siginfo_t *si, void *ctx)
{
    ucontext_t *uc = (ucontext_t *)ctx;
    __android_log_print(ANDROID_LOG_FATAL, "CamDoom-crash", "signal %d code %d fault addr %p",
                        sig, si->si_code, si->si_addr);
    describe("pc", (void *)uc->uc_mcontext.arm_pc);
    describe("lr", (void *)uc->uc_mcontext.arm_lr);
    __android_log_print(ANDROID_LOG_FATAL, "CamDoom-crash", "  sp %p", (void *)uc->uc_mcontext.arm_sp);
    _exit(70);   // leave without going through the system crash path
}

void cam_installCrashHandler(void)
{
    static char altstack[64 * 1024];
    stack_t ss = { .ss_sp = altstack, .ss_size = sizeof altstack, .ss_flags = 0 };
    sigaltstack(&ss, NULL);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = onCrash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
    for (unsigned i = 0; i < sizeof sigs / sizeof sigs[0]; i++) sigaction(sigs[i], &sa, NULL);
    cam_trace("crash handler installed");
}
