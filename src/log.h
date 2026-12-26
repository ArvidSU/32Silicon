#ifndef S32_LOG_H
#define S32_LOG_H

extern int s32_verbose;
extern char s32_last_error[512];

void s32_log_init(void);
void s32_debug(const char *format, ...) __attribute__((format(printf, 1, 2)));
void s32_warn(const char *format, ...) __attribute__((format(printf, 1, 2)));
void s32_error(const char *format, ...) __attribute__((format(printf, 1, 2)));
void s32_log_errno(const char *what);
__attribute__((noreturn)) void s32_fatal(const char *format, ...) __attribute__((format(printf, 1, 2)));

#endif
