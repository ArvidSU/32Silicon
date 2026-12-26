// sdk: 10.6
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>
#include <stdio.h>

int main(void)
{
    FSRef ref;
    char path[1024] = "";
    OSErr err = FSFindFolder(kOnAppropriateDisk, kFrameworksFolderType, kCreateFolder, &ref);
    if (!err) FSRefMakePath(&ref, (UInt8 *)path, sizeof(path));
    printf("frameworks folder %d %s\n", err, path);
    CFURLRef folder = err ? NULL : CFURLCreateFromFSRef(NULL, &ref);
    CFURLRef system = folder ? CFURLCreateCopyAppendingPathComponent(NULL, folder, CFSTR("System.framework"), true) : NULL;
    CFBundleRef bundle = system ? CFBundleCreate(NULL, system) : NULL;
    int loaded = bundle && CFBundleLoadExecutable(bundle);
    void *mkdir_fn = bundle ? CFBundleGetFunctionPointerForName(bundle, CFSTR("mkdir")) : NULL;
    printf("system framework loaded %d, mkdir %d\n", loaded, mkdir_fn != NULL);
    SInt32 mhz = 0, cpu = 0, ram = 0;
    OSErr e1 = Gestalt(gestaltProcClkSpeedMHz, &mhz), e2 = Gestalt(gestaltNativeCPUtype, &cpu);
    OSErr e3 = Gestalt('ramm', &ram);
    printf("gestalt mclk %d >= 500 %d, cput %d intel %d, ramm %d > 0 %d\n", e1, mhz >= 500, e2, (cpu >> 24) == 'i', e3,
           ram > 0);
    ComponentDescription mp3 = {kSoundDecompressor, kFullMPEGLay3Format, 0, 0, 0};
    ComponentDescription jpeg = {GraphicsImporterComponentType, kQTFileTypeJPEG, 0, 0, 0};
    printf("mp3 decompressor %d, jpeg importer %d\n", FindNextComponent(NULL, &mp3) != NULL,
           FindNextComponent(NULL, &jpeg) != NULL);
    return 0;
}
