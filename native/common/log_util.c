#include "common/log_util.h"

#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>

#define BILI_LOG_DIR       "/userdisk/bilipen"
#define BILI_LOG_FILE      "/userdisk/bilipen/debug.log"
#define BILI_LOG_FILE_OLD  "/userdisk/bilipen/debug.log.1"
#define BILI_LOG_MAX_BYTES (256 * 1024)

static pthread_mutex_t g_log_mu = PTHREAD_MUTEX_INITIALIZER;
static unsigned g_log_writes = 0;

void bili_log_line(const char *line)
{
    if (!line || !line[0]) return;
#ifdef HOST_TEST
    (void)g_log_mu;
    (void)g_log_writes;
    return;
#else
    pthread_mutex_lock(&g_log_mu);
    mkdir(BILI_LOG_DIR, 0755);
    if ((g_log_writes & 63u) == 0u) {
        struct stat st;
        if (stat(BILI_LOG_FILE, &st) == 0 && st.st_size >= (off_t)BILI_LOG_MAX_BYTES) {
            rename(BILI_LOG_FILE, BILI_LOG_FILE_OLD);
        }
    }
    g_log_writes++;
    FILE *f = fopen(BILI_LOG_FILE, "ab");
    if (f) {
        fputs(line, f);
        fputc('\n', f);
        fclose(f);
    }
    pthread_mutex_unlock(&g_log_mu);
#endif
}

void bili_log_vfmt(const char *fmt, va_list ap)
{
    if (!fmt) return;
    char buf[512];
    int n = vsnprintf(buf, sizeof buf, fmt, ap);
    if (n <= 0) return;
    bili_log_line(buf);
}

void bili_log_fmt(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    bili_log_vfmt(fmt, ap);
    va_end(ap);
}
