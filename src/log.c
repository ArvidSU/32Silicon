#include "log.h"
#include "record.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int s32_verbose;
char s32_last_error[512];

void s32_log_init(void)
{
    const char *text = getenv("S32_VERBOSE");
    s32_verbose = text && text[0] ? atoi(text) : 0;
    if (text && text[0] && !s32_verbose) s32_verbose = 1;
}

static void emit(const char *prefix, const char *format, va_list arguments)
{
    char line[2048];
    vsnprintf(line, sizeof(line), format, arguments);
    fprintf(stderr, "32silicon: %s%s\n", prefix, line);
}

void s32_debug(const char *format, ...)
{
    if (!s32_verbose) return;
    va_list arguments;
    va_start(arguments, format);
    emit("", format, arguments);
    va_end(arguments);
}

void s32_warn(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    emit("warning: ", format, arguments);
    va_end(arguments);
}

void s32_error(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    emit("error: ", format, arguments);
    va_end(arguments);
    va_start(arguments, format);
    vsnprintf(s32_last_error, sizeof(s32_last_error), format, arguments);
    va_end(arguments);
}

void s32_log_errno(const char *what)
{
    s32_error("%s: %s", what, strerror(errno));
}

void s32_fatal(const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    emit("fatal: ", format, arguments);
    va_end(arguments);
    char message[512];
    va_start(arguments, format);
    vsnprintf(message, sizeof(message), format, arguments);
    va_end(arguments);
    s32_record_fatal(message);
    fflush(stdout);
    _Exit(70);
}
