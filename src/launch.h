#ifndef S32_LAUNCH_H
#define S32_LAUNCH_H

struct launch {
    char *program;
    char *logical;
    char *bundle;
};

void launch_log_to_file(const char *title);
void launch_default_record(const char *title);
int launch_bare(struct launch *out);

#endif
