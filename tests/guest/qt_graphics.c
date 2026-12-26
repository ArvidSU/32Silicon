#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "qt_decls.h"

static unsigned char *at(PixMapHandle pm, int row, int column)
{
    return (unsigned char *)GetPixBaseAddr(pm) + row * GetPixRowBytes(pm) + column * 4;
}

static void reference(const char *path, Handle *ref, OSType *type)
{
    CFStringRef text = CFStringCreateWithCString(NULL, path, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(text, kQTPOSIXPathStyle, 0, ref, type);
    CFRelease(text);
}

static int starts_with(const char *path, const unsigned char *bytes, size_t count)
{
    unsigned char head[8] = {0};
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(head, 1, count, f);
    fclose(f);
    return n == count && !memcmp(head, bytes, count);
}

int main(void)
{
    EnterMovies();
    const char *dir = getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp";
    char png[1024], jpg[1024];
    snprintf(png, sizeof(png), "%s/qt-export.png", dir);
    snprintf(jpg, sizeof(jpg), "%s/qt-export.jpg", dir);

    Rect r = {0, 0, 4, 8};
    GWorldPtr src = NULL;
    QTNewGWorld(&src, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    PixMapHandle spm = GetGWorldPixMap(src);
    LockPixels(spm);
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 8; ++x) {
            unsigned char *p = at(spm, y, x);
            p[0] = 0xFF;
            p[1] = (unsigned char)(x * 30);
            p[2] = (unsigned char)(y * 60);
            p[3] = 128;
        }
    }

    GraphicsExportComponent exporter = NULL;
    printf("png exporter %d\n", OpenADefaultComponent(GraphicsExporterComponentType, kQTFileTypePNG, &exporter));
    Handle png_ref = NULL, jpg_ref = NULL;
    OSType png_type = 0, jpg_type = 0;
    reference(png, &png_ref, &png_type);
    reference(jpg, &jpg_ref, &jpg_type);
    GraphicsExportSetInputGWorld(exporter, src);
    GraphicsExportSetOutputDataReference(exporter, png_ref, png_type);
    unsigned long written = 0;
    OSErr err = (OSErr)GraphicsExportDoExport(exporter, &written);
    printf("export %d wrote %d\n", err, written > 0);
    CloseComponent(exporter);
    static const unsigned char png_magic[] = {0x89, 'P', 'N', 'G'}, jpeg_magic[] = {0xFF, 0xD8, 0xFF};
    printf("png signature %d\n", starts_with(png, png_magic, 4));

    ComponentInstance importer = NULL;
    err = GetGraphicsImporterForDataRef(png_ref, png_type, &importer);
    Rect bounds;
    GraphicsImportGetNaturalBounds(importer, &bounds);
    printf("importer %d bounds %d %d %d %d\n", err, bounds.top, bounds.left, bounds.bottom, bounds.right);
    ImageDescriptionHandle desc = NULL;
    err = (OSErr)GraphicsImportGetImageDescription(importer, &desc);
    printf("description %d %d x %d\n", err, desc ? (*desc)->width : 0, desc ? (*desc)->height : 0);
    GWorldPtr dst = NULL;
    QTNewGWorld(&dst, k32ARGBPixelFormat, &r, NULL, NULL, 0);
    PixMapHandle dpm = GetGWorldPixMap(dst);
    LockPixels(dpm);
    GraphicsImportSetGWorld(importer, dst, NULL);
    err = (OSErr)GraphicsImportDraw(importer);
    int exact = 1;
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 8; ++x) exact &= !memcmp(at(spm, y, x) + 1, at(dpm, y, x) + 1, 3);
    }
    printf("draw %d exact %d\n", err, exact);
    CloseComponent(importer);

    GraphicsExportComponent jpeg = NULL;
    OpenADefaultComponent(GraphicsExporterComponentType, kQTFileTypeJPEG, &jpeg);
    GraphicsExportSetInputGWorld(jpeg, src);
    GraphicsExportSetCompressionQuality(jpeg, codecHighQuality);
    GraphicsExportSetOutputDataReference(jpeg, jpg_ref, jpg_type);
    err = (OSErr)GraphicsExportDoExport(jpeg, &written);
    printf("jpeg export %d signature %d\n", err, starts_with(jpg, jpeg_magic, 3));
    CloseComponent(jpeg);
    unlink(png);
    unlink(jpg);
    ExitMovies();
    return 0;
}
