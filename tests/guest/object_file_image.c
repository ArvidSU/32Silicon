#include <mach-o/dyld.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    char self[1024];
    uint32_t size = sizeof(self);
    _NSGetExecutablePath(self, &size);
    char library[1100];
    snprintf(library, sizeof(library), "%s", self);
    char *slash = strrchr(library, '/');
    snprintf(slash + 1, sizeof(library) - (size_t)(slash + 1 - library), "libdemo.dylib");

    NSObjectFileImage image = NULL;
    printf("dylib %d\n", (int)NSCreateObjectFileImageFromFile(library, &image));
    printf("executable %d\n", (int)NSCreateObjectFileImageFromFile(self, &image));
    printf("missing %d\n", (int)NSCreateObjectFileImageFromFile("/nonexistent/thing.bundle", &image));
    char text[1100];
    snprintf(text, sizeof(text), "%s/object_file_image.txt", getenv("TMPDIR"));
    FILE *f = fopen(text, "w");
    for (int k = 0; k < 2000; ++k) fputs("not a library\n", f);
    fclose(f);
    printf("not mach-o %d\n", (int)NSCreateObjectFileImageFromFile(text, &image));
    static unsigned junk[64] = {1, 2, 3};
    printf("memory: junk %d", (int)NSCreateObjectFileImageFromMemory(junk, sizeof(junk), &image));
    junk[0] = 0xfeedface, junk[1] = 18, junk[3] = 8;
    printf(" powerpc %d", (int)NSCreateObjectFileImageFromMemory(junk, sizeof(junk), &image));
    junk[1] = 7, junk[2] = 3, junk[3] = 6;
    printf(" library %d\n", (int)NSCreateObjectFileImageFromMemory(junk, sizeof(junk), &image));
    const struct mach_header *first = NSAddImage(library, NSADDIMAGE_OPTION_RETURN_ON_ERROR);
    const struct mach_header *again = NSAddImage(library, NSADDIMAGE_OPTION_RETURN_ON_ERROR);
    printf("add image %d same %d\n", first != NULL, first == again);
    NSLinkEditErrors kind = NSLinkEditOtherError;
    int number = -1;
    const char *file = NULL, *message = NULL;
    printf("missing image %d\n", NSAddImage("/nonexistent/libnothing.dylib", NSADDIMAGE_OPTION_RETURN_ON_ERROR) == NULL);
    NSLinkEditError(&kind, &number, &file, &message);
    printf("link edit error %d %d %s %d\n", (int)kind, number, file, message && *message);
    return 0;
}
