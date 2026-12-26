// sdk: 10.6
// fts(3) as real Mac OS X walks a tree: names come in the order of an HFS+ disk, ignoring case,
// in both structure layouts.
#include <fts.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>

static void walk(const char *l, char **p, int opt, int (*cmp)(const FTSENT **, const FTSENT **))
{
    printf("%s:", l);
    errno = 0;
    FTS *f = fts_open(p, opt, cmp);
    if (!f) {
        printf(" NULL %d\n", errno);
        return;
    }
    FTSENT *e;
    int n = 0;
    while ((e = fts_read(f)) && n++ < 60) {
        char b[200];
        getcwd(b, 200);
        printf(" %s[%d.%d n%d p%d s%d]%s", e->fts_name, e->fts_info, e->fts_level, e->fts_namelen, e->fts_pathlen,
               !(opt & FTS_NOSTAT) && e->fts_info != FTS_NSOK && e->fts_info != FTS_NS &&
                       !S_ISDIR(e->fts_statp->st_mode)
                   ? (int)e->fts_statp->st_size
                   : -1,
               strcmp(e->fts_accpath, e->fts_name) ? e->fts_accpath : "");
        if (!strcmp(e->fts_name, "skip") && e->fts_info == FTS_D)
            fts_set(f, e, FTS_SKIP);
        if (!strcmp(e->fts_name, "link") && e->fts_info == FTS_SL)
            fts_set(f, e, FTS_FOLLOW);
        if (e->fts_info == FTS_D)
            e->fts_number = e->fts_level + 7;
        if (e->fts_info == FTS_DP && e->fts_number != e->fts_level + 7)
            printf("number lost %ld", e->fts_number);
        if (e->fts_level > 0 && e->fts_parent->fts_level != e->fts_level - 1)
            printf("bad parent");
    }
    printf(" errno %d close %d\n", errno, fts_close(f));
}

static int rev(const FTSENT **a, const FTSENT **b)
{
    return -strcmp((*a)->fts_name, (*b)->fts_name);
}

int main(void)
{
    char t[] = "/tmp/ftXXXXXX";
    mkdtemp(t);
    chdir(t);
    mkdir("d", 0755);
    mkdir("d/B", 0755);
    mkdir("d/a", 0755);
    mkdir("skip", 0755);
    const char *n[] = {"d/a/two", "d/a/One", "d/file", "skip/inside", "zed", "Alone", 0};
    for (int i = 0; n[i]; i++) {
        int f = open(n[i], O_CREAT | O_WRONLY, 0644);
        write(f, "abcdefg", i + 1);
        close(f);
    }
    symlink("d", "link");
    symlink("nowhere", "dead");
    char *dot[] = {".", 0}, *two[] = {"zed", "d", 0}, *missing[] = {"nothere", 0}, *empty[] = {"", 0};
    walk("physical", dot, FTS_PHYSICAL | FTS_NOCHDIR, 0);
    walk("chdir", dot, FTS_PHYSICAL, 0);
    walk("logical", dot, FTS_LOGICAL, 0);
    walk("two", two, FTS_PHYSICAL | FTS_NOCHDIR, 0);
    walk("reverse", two, FTS_PHYSICAL | FTS_NOCHDIR, rev);
    walk("nostat", dot, FTS_PHYSICAL | FTS_NOCHDIR | FTS_NOSTAT, 0);
    walk("seedot", two, FTS_PHYSICAL | FTS_NOCHDIR | FTS_SEEDOT, 0);
    walk("missing", missing, FTS_PHYSICAL, 0);
    walk("empty", empty, FTS_PHYSICAL, 0);
    walk("bad options", dot, 0x1000, 0);
    FTS *f = fts_open(dot, FTS_PHYSICAL | FTS_NOCHDIR, 0);
    FTSENT *e = fts_children(f, 0);
    printf("children before read %s", e ? e->fts_name : "none");
    fts_read(f);
    for (e = fts_children(f, 0); e; e = e->fts_link)
        printf(" %s/%d", e->fts_name, e->fts_info);
    printf(" names");
    for (e = fts_children(f, FTS_NAMEONLY); e; e = e->fts_link)
        printf(" %s", e->fts_name);
    e = fts_read(f);
    printf(" next %s\n", e->fts_name);
    fts_close(f);
    return 0;
}
