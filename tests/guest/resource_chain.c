// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static SInt32 directory;
static FSRef folder;

static UniCharCount spell(UniChar *to, const char *s)
{
    for (unsigned k = 0; k < strlen(s); ++k)
        to[k] = s[k];
    return strlen(s);
}

int main(void)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/chain", getenv("TMPDIR"));
    mkdir(path, 0755);
    FSPathMakeRef((const UInt8 *)path, &folder, NULL);
    FSCatalogInfo info;
    FSGetCatalogInfo(&folder, kFSCatInfoNodeID, &info, NULL, NULL, NULL);
    directory = info.nodeID;

    HCreateResFile(-100, directory, "\5first");
    printf("HCreateResFile %d", ResError());
    HCreateResFile(-100, directory, "\5first");
    printf(" again %d\n", ResError());
    ResFileRefNum first = HOpenResFile(-100, directory, "\5first", fsRdWrPerm);
    printf("HOpenResFile %d %d missing %d", first > 0, ResError(), HOpenResFile(-100, directory, "\4none", fsRdPerm));
    printf(" %d\n", ResError());
    Handle h = NewHandle(4);
    memcpy(*h, "abcd", 4);
    AddResource(h, 'Test', 128, "\4name");
    printf("add %d current %d\n", ResError(), CurResFile() == first);
    UniChar name[16];
    UniCharCount length = spell(name, "second");
    FSRef made;
    FSCreateResFile(&folder, length, name, 0, NULL, &made, NULL);
    printf("FSCreateResFile %d", ResError());
    ResFileRefNum second = FSOpenResFile(&made, fsRdWrPerm);
    printf(" open %d\n", second > 0);
    Handle g = NewHandle(4);
    memcpy(*g, "wxyz", 4);
    AddResource(g, 'Test', 128, "\5other");

    Boolean chained = 9;
    ResFileRefNum ref = 0;
    printf("already open %d", FSResourceFileAlreadyOpen(&made, &chained, &ref));
    printf(" chained %d same %d", chained, ref == second);
    FSSpec spec;
    FSMakeFSSpec(-100, directory, "\5first", &spec);
    printf(" spec %d", FSpResourceFileAlreadyOpen(&spec, &chained, &ref));
    printf(" chained %d same %d\n", chained, ref == first);

    printf("top %.4s", *GetResource('Test', 128));
    printf(" detach %d", DetachResourceFile(second));
    printf(" top %.4s", *GetResource('Test', 128));
    printf(" chained %d", FSResourceFileAlreadyOpen(&made, &chained, &ref));
    printf(" %d detach again %d", chained, DetachResourceFile(second));
    UseResFile(second);
    printf(" use %d current %d\n", ResError(), CurResFile() == first);
    printf("insert %d", InsertResourceFile(second, kRsrcChainAboveAllMaps));
    printf(" top %.4s bad file %d\n", *GetResource('Test', 128), InsertResourceFile(30000, kRsrcChainAboveAllMaps));

    ResFileRefNum orphan = 0;
    CloseResFile(second);
    printf("orphan %d", FSOpenOrphanResFile(&made, fsRdPerm, &orphan));
    printf(" chained %d", FSResourceFileAlreadyOpen(&made, &chained, &ref));
    printf(" %d", chained);
    UseResFile(first);
    printf(" top %.4s count %d\n", *GetResource('Test', 128), CountResources('Test'));
    CloseResFile(orphan);
    HFSUniStr255 fork;
    FSGetResourceForkName(&fork);
    length = spell(name, "third");
    FSRef plain;
    FSCreateFileUnicode(&folder, length, name, 0, NULL, &plain, NULL);
    printf("make a fork %d again %d\n", FSCreateResourceFork(&plain, fork.length, fork.unicode, 0), FSCreateResourceFork(&plain, fork.length, fork.unicode, 0));

    LMSetResErr(-7);
    printf("result %d %d", ResError(), LMGetResErr());
    LMSetResErr(0);
    printf(" %d load %d", ResError(), LMGetResLoad());
    LMSetResLoad(false);
    printf(" %d", LMGetResLoad());
    LMSetResLoad(true);
    LMSetTmpResLoad(true);
    printf(" temporary %d", LMGetTmpResLoad());
    LMSetTmpResLoad(false);
    printf(" %d\n", LMGetTmpResLoad());
    ResType type = 0;
    printf("types %d", CountTypes() > 0);
    GetIndType(&type, 1);
    printf(" first %d %d", type != 0, ResError());
    GetIndType(&type, 30000);
    printf(" beyond %08x %d\n", (unsigned)type, ResError());
    SetResPurge(true);
    printf("purge %d\n", ResError());
    SetResPurge(false);

    FolderType types[4] = {0};
    UInt32 total = 0;
    printf("folder types %d", GetFolderTypes(4, &total, types));
    printf(" many %d first %d\n", total > 50, types[0] != 0);
    printf("add folder %d", AddFolderDescriptor('gmXX', 0, kRelativeFolder, kPreferencesFolderType, 0, 0, "\5Games", false));
    printf(" again %d", AddFolderDescriptor('gmXX', 0, kRelativeFolder, kPreferencesFolderType, 0, 0, "\5Games", false));
    FSVolumeRefNum volume = 0;
    HFSUniStr255 title;
    title.length = 0;
    printf(" name %d", (int)GetFolderNameUnicode(kUserDomain, 'gmXX', &volume, &title));
    printf(" %d", title.length);
    printf(" remove %d again %d\n", RemoveFolderDescriptor('gmXX'), RemoveFolderDescriptor('gmXX'));
    title.length = 0;
    printf("preferences %d", (int)GetFolderNameUnicode(kUserDomain, kPreferencesFolderType, &volume, &title));
    printf(" %d\n", title.length);
    FolderType kind = 0;
    printf("identify %d", IdentifyFolder(-100, directory, &kind));
    FSRef preferences;
    FSFindFolder(kUserDomain, kPreferencesFolderType, true, &preferences);
    FSGetCatalogInfo(&preferences, kFSCatInfoNodeID, &info, NULL, NULL, NULL);
    printf(" preferences %d", IdentifyFolder(-100, info.nodeID, &kind));
    printf(" %d\n", kind == kPreferencesFolderType);
    printf("speed %d %d %d level %u\n", GetCPUSpeed() > 100, MaximumProcessorSpeed() > 100, MinimumProcessorSpeed() > 100, (unsigned)TaskLevel());
    printf("comment %s\n", GetMacOSStatusCommentString(-43));
    return 0;
}
