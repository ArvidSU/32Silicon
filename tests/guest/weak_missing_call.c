#include <mach-o/getsect.h>
#include <mach-o/ldsyms.h>
#include <stdio.h>
#include <string.h>

extern int s32_function_nobody_provides(int value) __attribute__((weak_import));

int main(void)
{
    printf("missing weak function has no address %d\n", &s32_function_nobody_provides == NULL);
    printf("calling it anyway reports failure %d\n", s32_function_nobody_provides(7));

    unsigned long size = 0;
    char *text = getsectdata("__TEXT", "__text", &size);
    printf("text section found %d with a size %d\n", text != NULL, size > 0);
    const struct segment_command *segment = getsegbyname("__TEXT");
    printf("text segment %d named %s\n", segment && segment->cmd == LC_SEGMENT, segment ? segment->segname : "-");
    const struct section *section = getsectbyname("__TEXT", "__cstring");
    printf("cstring section %d\n", section && !strcmp(section->sectname, "__cstring"));
    uint32_t data_size = 0;
    char *data = getsectdatafromheader(&_mh_execute_header, "__TEXT", "__text", &data_size);
    printf("from the header %d same as getsectdata %d\n", data == text, data_size == size);
    size = 99;
    printf("missing section %d size %lu\n", getsectdata("__NOPE", "__nope", &size) == NULL, size);
    printf("missing segment %d\n", getsegbyname("__NOPE") == NULL);
    return 0;
}
