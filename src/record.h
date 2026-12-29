#ifndef S32_RECORD_H
#define S32_RECORD_H

extern int s32_record_in_log; /* the log gets a line as the program starts and one as it ends */
void s32_record_start(const char *program, const char *bundle);
void s32_record_missing(const char *name);
void s32_record_frame(void);
void s32_record_window(void);
void s32_record_alert(const char *message, const char *detail);
void s32_record_crash(const char *what, const char *where);
void s32_record_fatal(const char *message);
void s32_record_exit(const char *how, int status);
void s32_record_write(void);
int s32_record_owns_signal(int number);

#endif
