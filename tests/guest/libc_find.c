#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <fts.h>
#include <libgen.h>
#include <regex.h>
#include <search.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/timeb.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include <vis.h>
#include <wordexp.h>
#include <copyfile.h>
#include <removefile.h>

static void regex(const char *pattern, int flags, const char *text)
{
    regex_t re;
    regmatch_t m[4];
    char message[100];
    memset(&re, 0, sizeof(re));
    int r = regcomp(&re, pattern, flags);
    if (r) {
        size_t n = regerror(r, &re, message, sizeof(message));
        printf("regcomp %s: %d %d %s\n", pattern, r, (int)n, message);
        return;
    }
    r = regexec(&re, text, 4, m, 0);
    printf("regexec %s on %s: %d sub %d", pattern, text, r, (int)re.re_nsub);
    for (int k = 0; !r && k <= (int)re.re_nsub && k < 4; ++k) printf(" %d-%d", (int)m[k].rm_so, (int)m[k].rm_eo);
    printf("\n");
    if (r) {
        regerror(r, &re, message, sizeof(message));
        printf("  %s\n", message);
    }
    regfree(&re);
}

static const char *tail(const char *path)
{
    const char *p = strstr(path, "s32find");
    return p ? strchr(p, '/') ? strchr(p, '/') : "" : path;
}

static int seen_files, seen_dirs, seen_bytes;
static int each(const char *path, const struct stat *st, int flag)
{
    if (flag == FTW_F) ++seen_files, seen_bytes += (int)st->st_size;
    if (flag == FTW_D) ++seen_dirs;
    return strstr(path, "stop") ? 5 : 0;
}
static int deepest, bases;
static int each_more(const char *path, const struct stat *st, int flag, struct FTW *f)
{
    (void)st;
    (void)flag;
    if (f->level > deepest) deepest = f->level;
    bases += f->level ? (int)strlen(path + f->base) : 0;
    return 0;
}

static int by_name(const FTSENT **a, const FTSENT **b) { return strcmp((*a)->fts_name, (*b)->fts_name); }
static int compare_int(const void *a, const void *b) { return *(const int *)a != *(const int *)b; }

int main(void)
{
    regex("a(b*)c", REG_EXTENDED, "xxabbbcyy");
    regex("^([a-z]+)=([0-9]+)$", REG_EXTENDED, "width=640");
    regex("HELLO", REG_ICASE, "say hello");
    regex("nothere", 0, "text");
    regex("a[", REG_EXTENDED, "");
    regex("(", REG_EXTENDED, "");
    regex("[[:alpha:]]{2,3}", REG_EXTENDED, "1abcd");

    const char *paths[] = {"/usr/lib", "/usr/", "usr", "/", ".", "..", "", "a/b/c.txt", "//x//"};
    for (int k = 0; k < 9; ++k) {
        char copy[50];
        strcpy(copy, paths[k]);
        printf("basename '%s' '%s'", paths[k], basename(copy));
        strcpy(copy, paths[k]);
        printf(" dirname '%s'\n", dirname(copy));
    }
    printf("basename null '%s'", basename(NULL));
    printf(" dirname null '%s'\n", dirname(NULL));

    int list[10] = {5, 6, 7}, key = 6;
    size_t count = 3;
    int *hit = lfind(&key, list, &count, sizeof(int), compare_int);
    printf("lfind %d", hit ? (int)(hit - list) : -1);
    key = 9;
    hit = lfind(&key, list, &count, sizeof(int), compare_int);
    printf(" %d", hit ? (int)(hit - list) : -1);
    hit = lsearch(&key, list, &count, sizeof(int), compare_int);
    printf(" lsearch %d count %d %d\n", (int)(hit - list), (int)count, list[3]);
    ENTRY e = {strdup("one"), (void *)1}, *found;
    printf("hcreate %d", hcreate(10) != 0);
    found = hsearch(e, ENTER);
    printf(" enter %d", found && found->data == (void *)1);
    ENTRY look = {strdup("one"), NULL};
    found = hsearch(look, FIND);
    printf(" find %d", found && found->data == (void *)1);
    look.key = strdup("two");
    found = hsearch(look, FIND);
    printf(" missing %d\n", found == NULL);
    struct q { struct q *next, *before; int v; } a = {0, 0, 1}, b = {0, 0, 2}, c = {0, 0, 3};
    insque(&a, NULL);
    insque(&b, &a);
    insque(&c, &a);
    printf("insque %d %d", a.next->v, a.next->next->v);
    remque(&c);
    printf(" remque %d %d\n", a.next->v, b.before->v);

    char root[200];
    snprintf(root, sizeof(root), "%s/s32find%05d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", getpid());
    mkdir(root, 0755);
    char path[300];
    const char *dirs[] = {"/b", "/b/deep", "/a"};
    for (int k = 0; k < 3; ++k) {
        snprintf(path, sizeof(path), "%s%s", root, dirs[k]);
        mkdir(path, 0755);
    }
    const char *files[] = {"/one", "/b/two", "/b/deep/three", "/a/four"};
    for (int k = 0; k < 4; ++k) {
        snprintf(path, sizeof(path), "%s%s", root, files[k]);
        int fd = open(path, O_CREAT | O_WRONLY, 0644);
        write(fd, "0123456789", (size_t)k + 3);
        close(fd);
    }
    snprintf(path, sizeof(path), "%s/link", root);
    symlink("one", path);

    int r = ftw(root, each, 5);
    printf("ftw %d files %d dirs %d bytes %d\n", r, seen_files, seen_dirs, seen_bytes);
    r = nftw(root, each_more, 5, FTW_PHYS);
    printf("nftw %d deepest %d bases %d\n", r, deepest, bases);
    errno = 0;
    r = ftw("/no/such/place", each, 5);
    printf("ftw missing %d errno %d\n", r, errno);

    char *args[] = {root, NULL};
    FTS *tree = fts_open(args, FTS_PHYSICAL | FTS_NOCHDIR, by_name);
    FTSENT *entry;
    while ((entry = fts_read(tree))) {
        printf("fts %d level %d '%s' name %d '%s' access '%s' size %d parent %d\n", entry->fts_info, entry->fts_level,
               tail(entry->fts_path), entry->fts_namelen, entry->fts_level ? entry->fts_name : "-", tail(entry->fts_accpath),
               entry->fts_info == FTS_F ? (int)entry->fts_statp->st_size : -1, entry->fts_parent->fts_level);
        if (entry->fts_info == FTS_D && !strcmp(entry->fts_name, "a")) printf("fts_set %d\n", fts_set(tree, entry, FTS_SKIP));
        if (entry->fts_info == FTS_D && !strcmp(entry->fts_name, "b")) {
            for (FTSENT *child = fts_children(tree, 0); child; child = child->fts_link) printf("  child %s %d\n", child->fts_name, child->fts_info);
            printf("  number %ld pointer %d\n", entry->fts_number, entry->fts_pointer != NULL);
            entry->fts_number = 77;
            entry->fts_pointer = entry;
        }
        if (entry->fts_info == FTS_DP && !strcmp(entry->fts_name, "b"))
            printf("  kept %ld %d\n", entry->fts_number, entry->fts_pointer == entry);
    }
    printf("fts end errno %d", errno);
    printf(" close %d\n", fts_close(tree));

    snprintf(path, sizeof(path), "%s/one", root);
    struct utimbuf when = {1000000000, 1100000000};
    struct stat st;
    r = utime(path, &when);
    stat(path, &st);
    printf("utime %d %ld %ld\n", r, (long)st.st_atime, (long)st.st_mtime);
    r = utime("/no/such/file", &when);
    printf("utime missing %d %d\n", r, errno);
    struct timeb now;
    r = ftime(&now);
    printf("ftime %d %d %d\n", r, (long)now.time - (long)time(NULL) < 2, now.millitm < 1000);

    char other[300];
    snprintf(other, sizeof(other), "%s/copy", root);
    copyfile_state_t state = copyfile_state_alloc();
    r = copyfile(path, other, state, COPYFILE_DATA);
    printf("copyfile state %d %d free %d\n", state != NULL, r, copyfile_state_free(state));
    r = removefile(root, NULL, REMOVEFILE_RECURSIVE);
    printf("removefile %d gone %d\n", r, access(root, F_OK));

    char out[100], *end = vis(out, '\n', VIS_CSTYLE, 'a');
    printf("vis %s %d", out, (int)(end - out));
    end = vis(out, 0xe9, VIS_OCTAL, 'a');
    printf(" %s %d\n", out, (int)(end - out));
    r = strvis(out, "tab\there \x01 \\", VIS_CSTYLE | VIS_TAB);
    printf("strvis %d %s\n", r, out);
    r = strvisx(out, "a\0b", 3, VIS_CSTYLE);
    printf("strvisx %d %s\n", r, out);
    r = strunvis(out, "a\\tb\\012c");
    printf("strunvis %d %d %d\n", r, out[1], out[3]);

    wordexp_t w;
    memset(&w, 0, sizeof(w));
    setenv("S32WORD", "value", 1);
    r = wordexp("one $S32WORD 'two three'", &w, 0);
    printf("wordexp %d %d", r, (int)w.we_wordc);
    for (int k = 0; k < (int)w.we_wordc; ++k) printf(" [%s]", w.we_wordv[k]);
    printf(" last %d\n", w.we_wordv[w.we_wordc] == NULL);
    wordfree(&w);
    r = wordexp("bad | pipe", &w, 0);
    printf("wordexp bad %d\n", r);
    return 0;
}
