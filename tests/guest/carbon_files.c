#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct { uint8_t hidden[80]; } FSRef;
typedef int16_t OSErr;
typedef int32_t OSStatus;
typedef uint16_t UniChar;

extern OSErr FSFindFolder(int16_t domain, uint32_t type, uint8_t create, FSRef *ref);
extern OSStatus FSRefMakePath(const FSRef *ref, uint8_t *path, uint32_t max);
extern OSErr FSCreateFileUnicode(const FSRef *parent, unsigned long length, const UniChar *name, uint32_t which,
                                 const void *info, FSRef *ref, void *spec);
extern OSErr FSMakeFSRefUnicode(const FSRef *parent, unsigned long length, const UniChar *name, uint32_t hint, FSRef *ref);
extern OSErr FSOpenFork(const FSRef *ref, unsigned long length, const UniChar *name, int8_t permissions, int16_t *refnum);
extern OSErr FSWriteFork(int16_t refnum, uint16_t mode, int64_t offset, unsigned long count, const void *buffer,
                         unsigned long *actual);
extern OSErr FSReadFork(int16_t refnum, uint16_t mode, int64_t offset, unsigned long count, void *buffer,
                        unsigned long *actual);
extern OSErr FSGetForkSize(int16_t refnum, int64_t *size);
extern OSErr FSCloseFork(int16_t refnum);
extern OSErr FSDeleteObject(const FSRef *ref);
extern OSErr FSCompareFSRefs(const FSRef *a, const FSRef *b);

static UniChar name[] = {'s', '3', '2', '-', 'f', 'i', 'l', 'e', 's', '.', 't', 'x', 't'};

int main(void)
{
    FSRef folder, file, again;
    printf("find temporary folder: %d\n", FSFindFolder(-32763, 'temp', 1, &folder));
    uint8_t path[1024];
    printf("make path: %d (absolute: %d)\n", (int)FSRefMakePath(&folder, path, sizeof(path)), path[0] == '/');
    FSMakeFSRefUnicode(&folder, 13, name, 0, &file);
    FSDeleteObject(&file);
    printf("lookup before create: %d\n", FSMakeFSRefUnicode(&folder, 13, name, 0, &file));
    printf("create: %d\n", FSCreateFileUnicode(&folder, 13, name, 0, NULL, &file, NULL));
    printf("create again: %d\n", FSCreateFileUnicode(&folder, 13, name, 0, NULL, &again, NULL));
    printf("lookup after create: %d, same ref: %d\n", FSMakeFSRefUnicode(&folder, 13, name, 0, &again),
           FSCompareFSRefs(&file, &again));
    int16_t fork = 0;
    printf("open for writing: %d\n", FSOpenFork(&file, 0, NULL, 3, &fork));
    unsigned long count = 0;
    const char *text = "Carbon File Manager through 32Silicon";
    printf("write: %d (%lu bytes)\n", FSWriteFork(fork, 1, 0, strlen(text), text, &count), count);
    int64_t size = 0;
    printf("size: %d (%lld)\n", FSGetForkSize(fork, &size), (long long)size);
    char buffer[64] = {0};
    printf("read from 7: %d (%lu) \"%s\"\n", FSReadFork(fork, 1, 7, 12, buffer, &count), count, buffer);
    memset(buffer, 0, sizeof(buffer));
    printf("read past end: %d (%lu)\n", FSReadFork(fork, 1, 30, 20, buffer, &count), count);
    printf("close: %d\n", FSCloseFork(fork));
    printf("delete: %d, lookup after delete: %d\n", FSDeleteObject(&file), FSMakeFSRefUnicode(&folder, 13, name, 0, &again));
    const struct {
        uint32_t type;
        const char *suffix;
    } media[] = {{'mdoc', "/Movies"}, {0xB5646F63, "/Music"}, {'pdoc', "/Pictures"}, {'down', "/Downloads"}};
    for (int i = 0; i < 4; ++i) {
        OSErr err = FSFindFolder(-32763, media[i].type, 0, &folder);
        FSRefMakePath(&folder, path, sizeof(path));
        size_t n = strlen((char *)path), m = strlen(media[i].suffix);
        printf("user %s folder: %d (%d)\n", media[i].suffix + 1, err, n >= m && !strcmp((char *)path + n - m, media[i].suffix));
    }
    return 0;
}
