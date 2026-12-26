// sdk: 10.6
// The rest of the Folder Manager (Folders.h), alias matching (Aliases.h) and orphan
// resource files (Resources.h). Expected results come from the MacOSX10.6.sdk header
// comments ("FindFolderExtended() is equivalent to FindFolder() on Mac OS X"; GetFolderName
// returns "the name of the folder in the folder descriptor ... For relative folders,
// however, the actual name is always returned"; the FolderDesc and FolderRouting records;
// the routing error codes in MacErrors.h; FSpDetermineIfSpecIsEnclosedByFolder), Inside
// Macintosh: Files chapter 4 "Alias Manager" (MatchAlias with kARMSearch fills aliasCount
// and the list, needsUpdate reports a moved target, "You must specify at least one of
// kARMSearch, kARMSearchMore, and kARMSearchRelFirst", the filter function discards a
// candidate by returning TRUE), Technical Note FL30 (FollowFinderAlias "does a single
// resolution"), and Inside Macintosh: More Macintosh Toolbox chapter 1 (an orphan
// resource file is not part of the resource chain). HOME and TMPDIR are scratch
// folders. See docs/specs/file-manager.md, Phase 2.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void show_name(const char *label, ConstStr255Param name)
{
    printf("%s %.*s\n", label, name[0], (const char *)name + 1);
}

static long node_of(const char *path)
{
    FSRef ref;
    FSCatalogInfo info;
    if (FSPathMakeRef((const UInt8 *)path, &ref, NULL)) return 0;
    if (FSGetCatalogInfo(&ref, kFSCatInfoNodeID, &info, NULL, NULL, NULL)) return 0;
    return (long)info.nodeID;
}

static int filter_calls;
static int filter_saw_name;

static Boolean reject_all(CInfoPBPtr pb, Boolean *quit, Ptr data)
{
    (void)quit;
    (void)data;
    if (!pb) return false;
    ++filter_calls;
    if (pb->hFileInfo.ioNamePtr && pb->hFileInfo.ioNamePtr[0] == 12 &&
        !memcmp(pb->hFileInfo.ioNamePtr + 1, "renamed.text", 12))
        filter_saw_name = 1;
    return true;
}

static int notifications;
static OSType last_message;
static void *last_arg, *last_refcon;

static OSStatus notified(OSType message, void *arg, void *refcon)
{
    ++notifications;
    last_message = message;
    last_arg = arg;
    last_refcon = refcon;
    return noErr;
}

int main(void)
{
    short vref = 0, vref2 = 0;
    long dir = 0, dir2 = 0;
    OSErr a = FindFolder(kUserDomain, kPreferencesFolderType, kCreateFolder, &vref, &dir);
    OSErr b = FindFolderExtended(kUserDomain, kPreferencesFolderType, kCreateFolder, 0, NULL, &vref2, &dir2);
    printf("find folder extended %d %d same %d %d\n", a, b, vref == vref2, dir == dir2);
    FSRef r1, r2;
    a = FSFindFolder(kUserDomain, kPreferencesFolderType, kCreateFolder, &r1);
    b = FSFindFolderExtended(kUserDomain, kPreferencesFolderType, kCreateFolder, 0, NULL, &r2);
    printf("fs find folder extended %d %d same %d\n", a, b, FSCompareFSRefs(&r1, &r2) == noErr);

    char prefs[1024], inside[1024];
    snprintf(prefs, sizeof(prefs), "%s/Library/Preferences", getenv("HOME"));
    snprintf(inside, sizeof(inside), "%s/cc-folders.plist", prefs);
    FILE *f = fopen(inside, "w");
    if (f) fclose(f);
    FSSpec in_prefs, outside;
    FSMakeFSSpec(-100, node_of(prefs), "\020cc-folders.plist", &in_prefs);
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", getenv("TMPDIR"));
    FSMakeFSSpec(-100, node_of(tmp), "\020cc-folders.plist", &outside);
    Boolean missing_inside = 9;
    a = FSpDetermineIfSpecIsEnclosedByFolder(kUserDomain, kPreferencesFolderType, &outside, &missing_inside);
    printf("missing file %d %d\n", a, missing_inside);
    FSpCreate(&outside, 'S32c', 'TEXT', smSystemScript);
    Boolean enclosed = 9;
    a = FSpDetermineIfSpecIsEnclosedByFolder(kUserDomain, kPreferencesFolderType, &in_prefs, &enclosed);
    printf("enclosed %d %d\n", a, enclosed);
    enclosed = 9;
    a = FSpDetermineIfSpecIsEnclosedByFolder(kUserDomain, kPreferencesFolderType, &outside, &enclosed);
    printf("not enclosed %d %d\n", a, enclosed);
    enclosed = 9;
    a = FSpDetermineIfSpecIsEnclosedByFolder(0, kPreferencesFolderType, &in_prefs, &enclosed);
    printf("any domain %d %d\n", a, enclosed);
    printf("NULL result allowed %d\n", FSpDetermineIfSpecIsEnclosedByFolder(kUserDomain, kPreferencesFolderType, &in_prefs, NULL));

    FolderDesc desc;
    memset(&desc, 0, sizeof(desc));
    a = GetFolderDescriptor(kPreferencesFolderType, sizeof(desc), &desc);
    printf("descriptor %d size ok %d type %d class relf %d location dlib %d ", a, desc.descSize == sizeof(desc),
           desc.foldType == kPreferencesFolderType, desc.foldClass == kRelativeFolder,
           desc.foldLocation == kDomainLibraryFolderType);
    show_name("name", desc.name);
    printf("unknown descriptor %d\n", GetFolderDescriptor('zzzz', sizeof(desc), &desc));
    Str255 name;
    short found = 0;
    a = GetFolderName(kUserDomain, kPreferencesFolderType, &found, name);
    printf("folder name %d vref %d ", a, found);
    show_name("name", name);
    printf("unknown folder name %d\n", GetFolderName(kUserDomain, 'zzzz', &found, name));

    a = AddFolderRouting('TEXT', kDocumentsFolderType, kDesktopFolderType, 0, false);
    FolderType to = 0;
    RoutingFlags flags = 99;
    b = FindFolderRouting('TEXT', kDocumentsFolderType, &to, &flags);
    printf("add routing %d, find %d to desk %d flags %d\n", a, b, to == kDesktopFolderType, (int)flags);
    printf("add again %d\n", AddFolderRouting('TEXT', kDocumentsFolderType, kTemporaryFolderType, 0, false));
    printf("replace %d", AddFolderRouting('TEXT', kDocumentsFolderType, kTemporaryFolderType, 0, true));
    FindFolderRouting('TEXT', kDocumentsFolderType, &to, &flags);
    printf(" now temp %d\n", to == kTemporaryFolderType);
    AddFolderRouting('PICT', kDocumentsFolderType, kPictureDocumentsFolderType, 0, false);
    UInt32 total = 0, others = 0;
    GetFolderRoutings(0, &others, sizeof(FolderRouting), NULL);
    others -= 2;
    FolderRouting list[4];
    memset(list, 0, sizeof(list));
    a = GetFolderRoutings(4, &total, sizeof(FolderRouting), list);
    printf("routings %d total %u first size ok %d\n", a, (unsigned)(total - others), list[0].descSize == sizeof(FolderRouting));
    total = 0;
    a = GetFolderRoutings(0, &total, sizeof(FolderRouting), NULL);
    printf("count only %d total %u\n", a, (unsigned)(total - others));
    printf("bad routing size %d\n", GetFolderRoutings(4, &total, 3, list));
    a = RemoveFolderRouting('TEXT', kDocumentsFolderType);
    b = RemoveFolderRouting('TEXT', kDocumentsFolderType);
    printf("remove %d again %d, find removed %d\n", a, b, FindFolderRouting('TEXT', kDocumentsFolderType, &to, &flags));
    RemoveFolderRouting('PICT', kDocumentsFolderType);
    vref2 = 0;
    dir2 = 0;
    FindFolder(kUserDomain, kDocumentsFolderType, kCreateFolder, &vref2, &dir2);
    printf("routing does not change FindFolder %d\n", dir2 == node_of(strcat(strcpy(prefs, getenv("HOME")), "/Documents")));

    FolderManagerNotificationUPP upp = (NewFolderManagerNotificationUPP)(notified);
    a = FolderManagerRegisterNotificationProc(upp, (void *)0x77, 0);
    OSStatus s = FolderManagerRegisterCallNotificationProcs('S32n', (void *)0x99, 0);
    printf("notification register %d call %d: calls %d message ok %d arg %p refcon %p\n", a, (int)s, notifications,
           last_message == 'S32n', last_arg, last_refcon);
    a = FolderManagerUnregisterNotificationProc(upp, (void *)0x77);
    b = FolderManagerUnregisterNotificationProc(upp, (void *)0x77);
    FolderManagerRegisterCallNotificationProcs('S32n', NULL, 0);
    printf("unregister %d again %d, calls after %d\n", a, b, notifications);

    FSSpec target, from;
    snprintf(inside, sizeof(inside), "%s/cc-alias", tmp);
    mkdir(inside, 0755);
    long alias_dir = node_of(inside);
    FSSpec stale;
    FSMakeFSSpec(-100, alias_dir, "\014renamed.text", &stale);
    FSpDelete(&stale);
    FSMakeFSSpec(-100, alias_dir, "\011note.text", &target);
    FSpDelete(&target);
    FSpCreate(&target, 'S32c', 'TEXT', smSystemScript);
    FSMakeFSSpec(-100, alias_dir, "\004from", &from);
    FSpCreate(&from, 'S32c', 'TEXT', smSystemScript);
    AliasHandle alias = NULL;
    a = NewAlias(&from, &target, &alias);
    printf("new alias %d\n", a);
    FSSpec matches[4];
    short count = 4;
    Boolean needs = 9;
    a = MatchAlias(&from, kARMSearch | kARMNoUI, alias, &count, matches, &needs, NULL, NULL);
    printf("match %d count %d same %d needs update %d ", a, count, matches[0].parID == target.parID, needs);
    show_name("name", matches[0].name);
    FSpRename(&target, "\014renamed.text");
    count = 4;
    needs = 9;
    a = MatchAliasNoUI(&from, kARMSearch | kARMNoUI, alias, &count, matches, &needs, NULL, NULL);
    printf("match after rename %d count %d needs update %d ", a, count, needs);
    show_name("name", matches[0].name);
    count = 4;
    a = MatchAlias(&from, kARMNoUI, alias, &count, matches, &needs, NULL, NULL);
    printf("no search rule %d\n", a);
    count = 4;
    AliasFilterUPP filter = (NewAliasFilterUPP)(reject_all);
    a = MatchAlias(&from, kARMSearch | kARMNoUI, alias, &count, matches, &needs, filter, NULL);
    printf("filtered %d count %d filter calls %d saw the candidate %d\n", a, count, filter_calls > 0, filter_saw_name);
    Boolean quit = false;
    printf("invoke filter %d\n", (InvokeAliasFilterUPP)(NULL, &quit, NULL, filter));
    (DisposeAliasFilterUPP)(filter);

    FSRef from_ref, list_refs[2];
    FSpMakeFSRef(&from, &from_ref);
    count = 2;
    needs = 9;
    a = FSMatchAlias(&from_ref, kARMSearch | kARMNoUI, alias, &count, list_refs, &needs, NULL, NULL);
    char path[1024] = "";
    FSRefMakePath(&list_refs[0], (UInt8 *)path, sizeof(path));
    printf("fs match %d count %d path ends renamed.text %d\n", a, count,
           strlen(path) > 12 && !strcmp(path + strlen(path) - 12, "renamed.text"));
    count = 2;
    a = FSMatchAliasNoUI(&from_ref, kARMSearch | kARMNoUI, alias, &count, list_refs, &needs, NULL, NULL);
    printf("fs match no ui %d count %d\n", a, count);

    FSSpec followed;
    Boolean changed = 9;
    a = FollowFinderAlias(&from, alias, false, &followed, &changed);
    printf("follow %d ", a);
    show_name("name", followed.name);

    FSSpec alias_file;
    FSMakeFSSpec(-100, alias_dir, "\012note alias", &alias_file);
    FSpDelete(&alias_file);
    FSpCreateResFile(&alias_file, 'MACS', 'TEXT', smSystemScript);
    short saved = CurResFile();
    short rf = FSpOpenResFile(&alias_file, fsRdWrPerm);
    Handle copy = (Handle)alias;
    HandToHand(&copy);
    AddResource(copy, rAliasType, 0, "\0");
    CloseResFile(rf);
    UseResFile(saved);
    FInfo fi;
    FSpGetFInfo(&alias_file, &fi);
    fi.fdFlags |= kIsAlias;
    FSpSetFInfo(&alias_file, &fi);
    Boolean is_alias = 9, is_folder = 9;
    a = IsAliasFile(&alias_file, &is_alias, &is_folder);
    printf("is alias file %d %d %d\n", a, is_alias, is_folder);
    FSSpec plain;
    FSMakeFSSpec(-100, alias_dir, "\014renamed.text", &plain);
    a = IsAliasFile(&plain, &is_alias, &is_folder);
    printf("plain file %d %d %d\n", a, is_alias, is_folder);
    FSSpec resolve = alias_file;
    Boolean was_aliased = 9;
    a = ResolveAliasFileWithMountFlagsNoUI(&resolve, true, &is_folder, &was_aliased, kResolveAliasFileNoUI);
    printf("resolve alias file %d folder %d aliased %d ", a, is_folder, was_aliased);
    show_name("name", resolve.name);
    FSSpec missing;
    FSMakeFSSpec(-100, alias_dir, "\007nowhere", &missing);
    printf("is alias file missing %d\n", IsAliasFile(&missing, &is_alias, &is_folder));

    FSSpec orphan;
    FSMakeFSSpec(-100, alias_dir, "\013orphan.rsrc", &orphan);
    FSpDelete(&orphan);
    FSpCreateResFile(&orphan, 'S32c', 'rsrc', smSystemScript);
    rf = FSpOpenResFile(&orphan, fsRdWrPerm);
    Handle data = NewHandle(4);
    memcpy(*data, "ORPH", 4);
    AddResource(data, 'S32o', 128, "\0");
    CloseResFile(rf);
    UseResFile(saved);
    short before = CurResFile();
    ResFileRefNum orphan_ref = 0;
    a = FSpOpenOrphanResFile(&orphan, fsRdPerm, &orphan_ref);
    printf("open orphan %d refnum %d current unchanged %d\n", a, orphan_ref > 0, CurResFile() == before);
    Handle got = GetResource('S32o', 128);
    printf("chain search misses it %s err %d\n", got ? "found" : "NULL", ResError());
    UseResFile(orphan_ref);
    got = Get1Resource('S32o', 128);
    printf("after UseResFile %s %.4s\n", got ? "found" : "NULL", got ? *got : "----");
    UseResFile(before);
    CloseResFile(orphan_ref);
    printf("close orphan %d\n", ResError());
    return 0;
}
