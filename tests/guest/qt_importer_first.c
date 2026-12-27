/* A graphics importer is the first thing the program asks QuickTime for: it doesn't call EnterMovies before. */
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>

extern char **NewHandle(long size);
extern short PtrToHand(const void *from, char ***to, long size);
extern int GetGraphicsImporterForDataRef(char **ref, unsigned type, void **importer);
extern int GraphicsImportGetNaturalBounds(void *importer, short *rect);
extern int CloseComponent(void *component);

static const unsigned char gif[] = {
    'G', 'I', 'F', '8', '9', 'a', 2, 0, 1, 0, 0x80, 0, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0x2c, 0, 0, 0, 0, 2, 0, 1, 0, 0,
    2, 2, 0x44, 0x0a, 0, 0x3b,
};

int main(void)
{
    char **data = NULL, **ref = NULL;
    void *importer = NULL;
    PtrToHand(gif, &data, sizeof(gif));
    PtrToHand(&data, &ref, sizeof(data));
    int err = GetGraphicsImporterForDataRef(ref, 'hndl', &importer);
    printf("importer %d %d\n", err, importer != NULL);
    if (!importer) return 0;
    short r[4] = {9, 9, 9, 9};
    err = GraphicsImportGetNaturalBounds(importer, r);
    printf("bounds %d {%d,%d,%d,%d}\n", err, r[0], r[1], r[2], r[3]);
    CloseComponent(importer);
    return 0;
}
