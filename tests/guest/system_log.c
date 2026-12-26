// sdk: 10.6
#include <asl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static const char *text(const char *s) { return s ? s : "(null)"; }

static int vlog(aslclient client, aslmsg msg, int level, const char *format, ...)
{
    va_list ap;
    va_start(ap, format);
    int r = asl_vlog(client, msg, level, format, ap);
    va_end(ap);
    return r;
}

static void keys(const char *title, aslmsg m)
{
    printf("%s:", title);
    for (uint32_t k = 0; asl_key(m, k); ++k) {
        const char *key = asl_key(m, k);
        printf(" %s=%s", key, strcmp(key, "PID") && strcmp(key, "Host") && strcmp(key, "Time") ? text(asl_get(m, key)) : "...");
    }
    printf("\n");
}

static void visible(char *line)
{
    for (; *line; ++line) {
        if (*line == '\t' || *line == '\n' || (*line >= 32 && *line != 127)) putchar(*line);
        else printf("<%02x>", (unsigned char)*line);
    }
}

static char program[256];

static void show(const char *title, int fd)
{
    char data[8192];
    long n = pread(fd, data, sizeof(data) - 1, 0);
    data[n > 0 ? n : 0] = 0;
    printf("%s:\n", title);
    char pid[32], host[256];
    snprintf(pid, sizeof(pid), "[%d]", getpid());
    gethostname(host, sizeof(host));
    for (char *line = data, *end; *line; line = end) {
        end = strchr(line, '\n');
        end = end ? end + 1 : line + strlen(line);
        char copy[1024];
        snprintf(copy, sizeof(copy), "%.*s", (int)(end - line), line);
        char *rest = copy, *p = strstr(copy, pid);
        int month = -1, day, h, m, s, year = 0, used = 0;
        char name[8];
        if (sscanf(copy, "%*3s %3s %d %d:%d:%d %d %n", name, &day, &h, &m, &s, &year, &used) >= 6 && used) month = 1, rest = copy + used;
        else if (used = 0, sscanf(copy, "%3s %d %d:%d:%d %n", name, &day, &h, &m, &s, &used) >= 5 && used) month = 0, rest = copy + used;
        int same = !strncmp(rest, host, strlen(host));
        if (same) rest += strlen(host) + 1;
        int own = p && !strncmp(rest, program, strlen(program)) && rest + strlen(program) == p;
        printf("  date %d host %d pid %d: %.*s", month, same, p != 0, own ? 7 : p ? (int)(p - rest) : 0, own ? "program" : rest);
        visible(p ? p + strlen(pid) : rest);
        if (!strchr(copy, '\n')) printf("(no newline)\n");
    }
    ftruncate(fd, 0);
    lseek(fd, 0, SEEK_SET);
}

int main(void)
{
    strlcpy(program, getprogname(), sizeof(program));
    setprogname("other");
    aslmsg m = asl_new(ASL_TYPE_MSG);
    keys("new message", m);
    int first = asl_set(m, "Sender", "Game"), second = asl_set(m, "Level", "3"), third = asl_set(m, "Colour", "red");
    printf("set %d %d %d\n", first, second, third);
    keys("three", m);
    asl_set(m, "Colour", "blue");
    asl_set(m, "Empty", "");
    asl_set(m, "Nothing", 0);
    keys("changed", m);
    int removed = asl_unset(m, "Colour"), absent = asl_unset(m, "None");
    printf("unset %d %d %s\n", removed, absent, text(asl_get(m, "Colour")));
    printf("missing key %s\n", text(asl_key(m, 100)));
    printf("null %d %s %s\n", asl_set(0, "a", "b"), text(asl_get(0, "a")), text(asl_key(0, 0)));
    keys("left", m);

    aslmsg q = asl_new(ASL_TYPE_QUERY);
    keys("new query", q);
    printf("query %d", asl_set_query(q, ASL_KEY_SENDER, "Game", ASL_QUERY_OP_EQUAL));
    printf(" %d\n", asl_set_query(q, "Colour", "bl", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_PREFIX));
    keys("query", q);
    asl_free(q);

    char path[] = "/tmp/s32-asl-XXXXXX";
    int fd = mkstemp(path);
    unlink(path);
    aslclient client = asl_open("Tester", "com.example.s32", ASL_OPT_NO_REMOTE);
    printf("client %d add %d\n", client != 0, asl_add_log_file(client, fd));
    printf("filter %#x", asl_set_filter(client, ASL_FILTER_MASK_UPTO(ASL_LEVEL_DEBUG)));
    printf(" %#x\n", asl_set_filter(client, ASL_FILTER_MASK_UPTO(ASL_LEVEL_WARNING)));
    for (int level = 0; level < 8; ++level) asl_log(client, 0, level, "level %d of %s", level, "eight");
    show("filtered", fd);
    asl_set_filter(client, ASL_FILTER_MASK_UPTO(ASL_LEVEL_DEBUG));
    for (int level = 3; level < 10; ++level) asl_log(client, 0, level, "level %d", level);
    show("all", fd);
    int logged = asl_log(client, m, ASL_LEVEL_INFO, "from a message"), v = vlog(client, 0, ASL_LEVEL_ERR, "%s %.2f %d%%", "listed", 1.5, 20);
    printf("results %d %d\n", logged, v);
    show("message", fd);
    asl_set(m, ASL_KEY_MSG, "sent text");
    asl_set(m, ASL_KEY_LEVEL, "4");
    printf("send %d\n", asl_send(client, m));
    asl_unset(m, ASL_KEY_LEVEL);
    printf("send %d\n", asl_send(client, m));
    printf("send nothing %d\n", asl_send(client, 0));
    show("sent", fd);
    asl_log(client, 0, ASL_LEVEL_ERR, "two\nlines\ttab \\ \001 end\r \177 \303\251\n");
    asl_log(client, 0, ASL_LEVEL_ERR, "%s", "");
    asl_log(client, 0, ASL_LEVEL_ERR, "%s", "ends twice\n\n");
    asl_log(client, 0, ASL_LEVEL_ERR, "%s", "\nstarts");
    errno = ENOENT;
    asl_log(client, 0, ASL_LEVEL_ERR, "why: %m");
    show("characters", fd);
    printf("remove %d", asl_remove_log_file(client, fd));
    printf(" %d\n", asl_remove_log_file(client, fd));
    asl_log(client, 0, ASL_LEVEL_ERR, "after");
    show("removed", fd);

    int saved = dup(2);
    dup2(fd, 2);
    aslclient loud = asl_open(0, 0, ASL_OPT_STDERR | ASL_OPT_NO_REMOTE);
    asl_log(loud, 0, ASL_LEVEL_ERR, "to the terminal");
    asl_log(loud, 0, ASL_LEVEL_DEBUG, "quietly");
    asl_set(m, ASL_KEY_SENDER, "Someone");
    asl_set(m, ASL_KEY_LEVEL, "2");
    asl_log(loud, m, ASL_LEVEL_ERR, "for someone");
    asl_log(0, 0, ASL_LEVEL_ERR, "no client");
    dup2(saved, 2);
    show("terminal", fd);
    asl_close(loud);

    aslmsg sent = asl_new(ASL_TYPE_MSG);
    char mark[32];
    snprintf(mark, sizeof(mark), "s32-%d-%ld", getpid(), (long)time(0));
    asl_set(sent, "S32Mark", mark);
    asl_set(sent, ASL_KEY_SENDER, "Game");
    asl_log(client, sent, ASL_LEVEL_ERR, "find me %d", 1);
    asl_log(client, sent, ASL_LEVEL_CRIT, "find me %d", 2);
    asl_log(client, sent, ASL_LEVEL_WARNING, "lose me %d", 3);
    printf("after logging %s %s\n", text(asl_get(sent, ASL_KEY_MSG)), text(asl_get(sent, ASL_KEY_LEVEL)));
    usleep(1200000);
    static const struct { const char *title, *key, *value; uint32_t op; } queries[] = {
        {"mark", 0, 0, 0},
        {"prefix", "Message", "find", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_PREFIX},
        {"case", "Message", "FIND ME 2", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_CASEFOLD},
        {"part", "Message", "me", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_SUBSTRING},
        {"suffix", "Message", "3", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_SUFFIX},
        {"level", "Level", "3", ASL_QUERY_OP_LESS_EQUAL | ASL_QUERY_OP_NUMERIC},
        {"above", "Level", "3", ASL_QUERY_OP_GREATER | ASL_QUERY_OP_NUMERIC},
        {"not", "Message", "find me 1", ASL_QUERY_OP_NOT_EQUAL},
        {"expression", "Message", "^[fl].* me [13]$", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_REGEX},
        {"present", "Sender", "", ASL_QUERY_OP_TRUE},
        {"absent", "Nowhere", "x", ASL_QUERY_OP_EQUAL},
        {"absent and different", "Nowhere", "x", ASL_QUERY_OP_NOT_EQUAL},
        {"any case expression", "Message", "FIND", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_REGEX | ASL_QUERY_OP_CASEFOLD},
        {"group", "Message", "(find|lost) me", ASL_QUERY_OP_EQUAL | ASL_QUERY_OP_REGEX},
        {"not a number", "Message", "3", ASL_QUERY_OP_GREATER | ASL_QUERY_OP_NUMERIC},
        {"after in order", "Message", "find me 2", ASL_QUERY_OP_GREATER_EQUAL},
    };
    for (int k = 0; k < (int)(sizeof(queries) / sizeof(queries[0])); ++k) {
        q = asl_new(ASL_TYPE_QUERY);
        asl_set_query(q, "S32Mark", mark, ASL_QUERY_OP_EQUAL);
        if (queries[k].key) asl_set_query(q, queries[k].key, queries[k].value, queries[k].op);
        aslresponse r = asl_search(0, q);
        printf("%s:", queries[k].title);
        for (aslmsg found; (found = aslresponse_next(r)); ) {
            const char *pid = asl_get(found, ASL_KEY_PID), *when = asl_get(found, ASL_KEY_TIME), *uid = asl_get(found, ASL_KEY_UID);
            printf(" [%s %s %s %d %d %d]", text(asl_get(found, ASL_KEY_MSG)), text(asl_get(found, ASL_KEY_LEVEL)), text(asl_get(found, ASL_KEY_FACILITY)),
                   pid && atoi(pid) == getpid(), when && labs(atol(when) - time(0)) < 60, uid && (uid_t)atoi(uid) == getuid());
        }
        printf("\n");
        aslresponse_free(r);
        asl_free(q);
    }
    asl_free(sent);
    printf("response %d\n", aslresponse_next(0) != 0);
    aslresponse_free(0);
    asl_free(m);
    asl_close(client);
    asl_free(0);
    asl_close(0);
    printf("done\n");
    return 0;
}
