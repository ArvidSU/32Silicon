#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* the two layouts readdir has had, and the calls that open and read them, mixed as a program that looks them up by name can */
struct narrow { uint32_t ino; uint16_t reclen; uint8_t type, namlen; char name[256]; };
struct wide { uint32_t ino, ino_high, seek, seek_high; uint16_t reclen, namlen; uint8_t type; char name[1024]; };

void *opendir_old(const char *) __asm__("_opendir");
void *opendir_new(const char *) __asm__("_opendir$INODE64$UNIX2003");
struct narrow *readdir_old(void *) __asm__("_readdir");
struct wide *readdir_new(void *) __asm__("_readdir$INODE64");
int readdir_r_old(void *, struct narrow *, struct narrow **) __asm__("_readdir_r");
int readdir_r_new(void *, struct wide *, struct wide **) __asm__("_readdir_r$INODE64");
int closedir_old(void *) __asm__("_closedir");

static const char *const names[] = {"a", "a name of some length.txt"};

static void entry(const char *name, uint32_t ino, unsigned namlen, unsigned type, unsigned reclen)
{
    struct stat st;
    if (name[0] == '.') return;
    lstat(name, &st);
    printf(" [%s length %u type %u %s record %u]", name, namlen, type, ino == (uint32_t)st.st_ino ? "right file" : "wrong file", reclen);
}

static void list(const char *what, void *(*open)(const char *), int wide, int reentrant)
{
    enum { BLOCKS = 64, SIZE = 264 };
    unsigned char *around[BLOCKS];
    int hurt = 0, count = 0;
    void *dir = open(".");
    for (int k = 0; k < BLOCKS; ++k) memset(around[k] = malloc(SIZE), 0xa5, SIZE);
    printf("%s:", what);
    for (;;) {
        if (wide) {
            struct wide space, *e = &space;
            if (reentrant ? readdir_r_new(dir, &space, &e) || !e : !(e = readdir_new(dir))) break;
            entry(e->name, e->ino, e->namlen, e->type, e->reclen);
        } else {
            struct narrow space, *e = &space;
            if (reentrant ? readdir_r_old(dir, &space, &e) || !e : !(e = readdir_old(dir))) break;
            entry(e->name, e->ino, e->namlen, e->type, e->reclen);
        }
        ++count;
    }
    for (int k = 0; k < BLOCKS; ++k) {
        for (int b = 0; b < SIZE; ++b) hurt += around[k][b] != 0xa5;
        free(around[k]);
    }
    printf(" %d entries, close %d, %s\n", count, closedir_old(dir), hurt ? "other memory changed" : "other memory untouched");
}

int main(void)
{
    char folder[] = "/tmp/s32-mixed.XXXXXX";
    if (!mkdtemp(folder) || chdir(folder)) return 1;
    for (int k = 0; k < 2; ++k) close(open(names[k], O_CREAT | O_WRONLY, 0600));
    list("old open, old read", opendir_old, 0, 0);
    list("old open, new read", opendir_old, 1, 0);
    list("new open, old read", opendir_new, 0, 0);
    list("new open, new read", opendir_new, 1, 0);
    list("old open, old readdir_r", opendir_old, 0, 1);
    list("old open, new readdir_r", opendir_old, 1, 1);
    list("new open, old readdir_r", opendir_new, 0, 1);
    list("new open, new readdir_r", opendir_new, 1, 1);
    for (int k = 0; k < 2; ++k) unlink(names[k]);
    chdir("/");
    return rmdir(folder);
}
