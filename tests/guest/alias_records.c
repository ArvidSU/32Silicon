// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char base[1024];
static FSRef folder, one, two;

static const char *at(const char *name)
{
    static char all[4][1200];
    static int k;
    k = (k + 1) & 3;
    snprintf(all[k], sizeof(all[k]), "%s/%s", base, name);
    return all[k];
}

static void write_file(const char *name)
{
    FILE *f = fopen(at(name), "w");
    fputs(name, f);
    fclose(f);
}

static const char *which(const FSRef *r)
{
    static char path[1200];
    if (FSRefMakePath(r, (UInt8 *)path, sizeof(path)))
        return "nothing";
    char *slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

static void making(void)
{
    AliasHandle a = NULL;
    Boolean directory = 9;
    printf("from a path %d", (int)FSNewAliasFromPath(NULL, at("one"), 0, &a, &directory));
    printf(" made %d directory %d missing %d\n", a != NULL, directory, (int)FSNewAliasFromPath(NULL, at("none"), 0, &a, &directory));
    FSNewAliasFromPath(at("two"), at("one"), 0, &a, &directory);
    printf("size %d from the pointer %d handle %d\n", GetAliasSize(a) > 100, GetAliasSizeFromPtr(*a) == GetAliasSize(a), GetHandleSize((Handle)a) >= GetAliasSize(a));
    printf("user type %08x", (unsigned)GetAliasUserType(a));
    SetAliasUserType(a, 'game');
    printf(" %08x", (unsigned)GetAliasUserType(a));
    SetAliasUserTypeWithPtr(*a, 'save');
    printf(" %08x\n", (unsigned)GetAliasUserTypeFromPtr(*a));
    Str63 name = "";
    static const AliasInfoType items[] = {asiVolumeName, asiAliasName, asiParentName, asiZoneName, asiServerName};
    for (int k = 0; k < 5; ++k) {
        name[0] = 0;
        int err = GetAliasInfo(a, items[k], name);
        printf("item %d %d %.*s\n", (int)items[k], err, k ? name[0] : 0, (char *)name + 1);
    }
    HFSUniStr255 target, volume;
    CFStringRef path = NULL;
    FSAliasInfoBitmap known = 0;
    FSAliasInfo info;
    char text[1200] = "";
    printf("copy info %d", (int)FSCopyAliasInfo(a, &target, &volume, &path, &known, &info));
    if (path)
        CFStringGetCString(path, text, sizeof(text), kCFStringEncodingUTF8);
    FSCatalogInfo catalog;
    FSGetCatalogInfo(&one, kFSCatInfoNodeID | kFSCatInfoParentDirID, &catalog, NULL, NULL, NULL);
    printf(" name %d volume %d path %d known %x node %d parent %d folder %d\n", target.length, volume.length > 0, strstr(text, "/one") != NULL,
           (unsigned)known, info.nodeID == catalog.nodeID, info.parentDirID == catalog.parentDirID, info.isDirectory);
    UniChar wide[] = {'o', 'n', 'e'}, lost[] = {'l', 'o', 's', 't'};
    AliasHandle b = NULL;
    FSRef found;
    Boolean changed = 9;
    printf("minimal %d", FSNewAliasMinimalUnicode(&folder, 3, wide, &b, &directory));
    printf(" resolve %d", FSResolveAliasWithMountFlags(NULL, b, &found, &changed, kResolveAliasFileNoUI));
    printf(" %s %d\n", which(&found), changed);
    AliasHandle early[3] = {NULL, NULL, NULL};
    int errors[3];
    errors[0] = FSNewAliasUnicode(&two, &folder, 4, lost, &early[0], &directory);
    errors[1] = FSNewAliasMinimalUnicode(&folder, 4, lost, &early[1], &directory);
    errors[2] = FSNewAliasFromPath(NULL, at("lost"), 0, &early[2], &directory);
    for (int k = 0; k < 3; ++k) {
        printf("to a missing file %d made %d", errors[k], early[k] != NULL);
        if (early[k])
            printf(" resolve %d", FSResolveAliasWithMountFlags(NULL, early[k], &found, &changed, kResolveAliasFileNoUI));
        write_file("lost");
        if (early[k])
            printf(" once it is there %d %s", FSResolveAliasWithMountFlags(NULL, early[k], &found, &changed, kResolveAliasFileNoUI), which(&found));
        unlink(at("lost"));
        printf("\n");
    }
    printf("from a file %d", FSNewAliasUnicode(&two, &folder, 3, wide, &b, &directory));
    printf(" resolve %d", FSResolveAliasWithMountFlags(&two, b, &found, &changed, 0));
    printf(" %s\n", which(&found));
    CFURLRef url = CFURLCreateFromFSRef(NULL, &one);
    CFStringRef hfs = CFURLCopyFileSystemPath(url, kCFURLHFSPathStyle);
    char full[1200];
    CFStringGetCString(hfs, full, sizeof(full), kCFStringEncodingMacRoman);
    b = NULL;
    printf("from a full path %d", NewAliasMinimalFromFullPath(strlen(full), full, "", "", &b));
    printf(" resolve %d", FSResolveAliasWithMountFlags(NULL, b, &found, &changed, kResolveAliasFileNoUI));
    printf(" %s\n", which(&found));
}

static void following(void)
{
    AliasHandle a = NULL;
    FSRef found;
    FSSpec spec, target;
    Boolean changed = 9, directory = 9, was = 9;
    FSNewAlias(NULL, &one, &a);
    FSGetCatalogInfo(&one, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    printf("ResolveAlias %d", ResolveAlias(NULL, a, &target, &changed));
    printf(" same %d changed %d\n", target.parID == spec.parID && !memcmp(target.name, spec.name, spec.name[0] + 1), changed);
    printf("with flags %d changed %d\n", ResolveAliasWithMountFlags(NULL, a, &target, &changed, 0), changed);
    printf("update to the same %d", UpdateAlias(NULL, &spec, a, &changed));
    printf(" changed %d", changed);
    printf(" to another %d", FSUpdateAlias(NULL, &two, a, &changed));
    printf(" changed %d", changed);
    FSResolveAlias(NULL, a, &found, &changed);
    printf(" now %s\n", which(&found));
    rename(at("two"), at("moved"));
    printf("moved %d", FSResolveAlias(NULL, a, &found, &changed));
    printf(" %s changed %d\n", which(&found), changed);
    short count = 3;
    FSRef list[3];
    Boolean update = 9;
    printf("match %d", (int)FSMatchAliasBulk(NULL, kARMSearch | kARMNoUI, a, &count, list, &update, NULL, NULL));
    printf(" count %d %s\n", count, count > 0 ? which(&list[0]) : "");
    printf("follow %d", FSFollowFinderAlias(NULL, a, false, &found, &changed));
    printf(" %s\n", which(&found));
    unlink(at("moved"));
    printf("deleted %d", FSResolveAlias(NULL, a, &found, &changed));
    count = 3;
    printf(" match %d", (int)FSMatchAliasBulk(NULL, kARMSearch | kARMNoUI, a, &count, list, &update, NULL, NULL));
    printf(" count %d\n", count);
    symlink(at("one"), at("link"));
    FSRef link;
    FSPathMakeRefWithOptions((const UInt8 *)at("link"), kFSPathMakeRefDoNotFollowLeafSymlink, &link, NULL);
    FSGetCatalogInfo(&link, kFSCatInfoNone, NULL, NULL, &spec, NULL);
    printf("alias file %d", ResolveAliasFileWithMountFlags(&spec, true, &directory, &was, kResolveAliasFileNoUI));
    printf(" %.*s directory %d was %d\n", spec.name[0], (char *)spec.name + 1, directory, was);
}

static void moving(void)
{
    write_file("three");
    write_file("four");
    printf("replace %d", (int)FSPathReplaceObject(at("three"), at("four"), CFSTR("five"), CFSTR("backup"), base, 0));
    printf(" three %d four %d five %d backup %d\n", access(at("three"), F_OK) == 0, access(at("four"), F_OK) == 0, access(at("five"), F_OK) == 0, access(at("backup"), F_OK) == 0);
}

int main(void)
{
    snprintf(base, sizeof(base), "%s/aliases", getenv("TMPDIR"));
    mkdir(base, 0755);
    write_file("one");
    write_file("two");
    FSPathMakeRef((const UInt8 *)base, &folder, NULL);
    FSPathMakeRef((const UInt8 *)at("one"), &one, NULL);
    FSPathMakeRef((const UInt8 *)at("two"), &two, NULL);
    making();
    following();
    moving();
    return 0;
}
