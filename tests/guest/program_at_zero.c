// link: -image_base 0
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const struct mach_header _mh_execute_header;

static char big[70000];
static volatile int later = 5;

__attribute__((visibility("default"))) int find_me(int x) { return x * 3; }

static int compare(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

int main(void)
{
    const struct mach_header *header = &_mh_execute_header;
    volatile const unsigned *zero = 0;
    printf("header at %p, first word %x\n", (void *)header, *zero);
    printf("main below 0x4000: %d\n", (unsigned long)main < 0x4000);
    printf("image 0: header %d, slide %ld\n", _dyld_get_image_header(0) == header, _dyld_get_image_vmaddr_slide(0));

    memset(big, 7, sizeof(big));
    char *heap = malloc(100000);
    memset(heap, 9, 100000);
    printf("big %d, heap %d, data %d\n", big[sizeof(big) - 1], heap[99999], later);
    free(heap);

    int values[] = {5, 2, 9, 1};
    qsort(values, 4, sizeof(int), compare);
    printf("sorted %d %d %d %d\n", values[0], values[1], values[2], values[3]);

    void *self = dlopen(NULL, RTLD_NOW);
    int (*found)(int) = self ? (int (*)(int))dlsym(self, "find_me") : NULL;
    printf("dlopen %d, dlsym %d, dlclose %d\n", self != NULL, found ? found(14) : -1, self ? dlclose(self) : -1);
    Dl_info info;
    memset(&info, 1, sizeof(info));
    printf("dladdr %d, base %p, name %s\n", dladdr((void *)find_me, &info) != 0, info.dli_fbase, info.dli_sname);

    unsigned long size = 0;
    char *text = getsectdata("__TEXT", "__text", &size);
    printf("__text: %d, holds main: %d\n", text != NULL && size > 0, (char *)main >= text && (char *)main < text + size);
    printf("__data: %d, __DATA: %d\n", getsectbyname("__DATA", "__data") != NULL, getsegbyname("__DATA") != NULL);
    return 0;
}
