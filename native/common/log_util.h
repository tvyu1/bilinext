#ifndef COMMON_LOG_UTIL_H
#define COMMON_LOG_UTIL_H

#include <stdarg.h>

/* 统一诊断日志落盘工具（C-40）：全局互斥锁保护写入，超 256 KB 自动轮转至 debug.log.1 */
void bili_log_line(const char *line);
void bili_log_vfmt(const char *fmt, va_list ap);
void bili_log_fmt(const char *fmt, ...);

#endif /* COMMON_LOG_UTIL_H */
