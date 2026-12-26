// sdk: 10.6
// The disk behind a volume and back, volume operations that were never started, file attributes, file events of a device and the
// users and groups every Mac has

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <CoreServices/CoreServices.h>
#include <DiskArbitration/DiskArbitration.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void text(const char *what, CFStringRef s)
{
    char out[200] = "nothing";
    if (s && CFGetTypeID(s) == CFStringGetTypeID()) CFStringGetCString(s, out, sizeof(out), kCFStringEncodingUTF8);
    printf(" %s %s", what, out);
}

static CSIdentityRef who(const char *what, CSIdentityQueryRef query)
{
    CFErrorRef error = NULL;
    Boolean ok = query && CSIdentityQueryExecute(query, kCSIdentityQueryIncludeHiddenIdentities, &error);
    CFArrayRef found = ok ? CSIdentityQueryCopyResults(query) : NULL;
    printf("%s: made %d asked %d found %d", what, query != NULL, ok, found ? (int)CFArrayGetCount(found) : -1);
    if (!found || !CFArrayGetCount(found)) {
        printf("\n");
        return NULL;
    }
    CSIdentityRef one = (CSIdentityRef)CFArrayGetValueAtIndex(found, 0);
    printf(" class %d id %d", (int)CSIdentityGetClass(one), (int)CSIdentityGetPosixID(one));
    text("name", CSIdentityGetPosixName(one));
    text("full", CSIdentityGetFullName(one));
    printf(" hidden %d local %d uuid %d\n", CSIdentityIsHidden(one), CSIdentityGetAuthority(one) == CSGetLocalIdentityAuthority(), CSIdentityGetUUID(one) != NULL);
    return one;
}

static void changed(ConstFSEventStreamRef stream, void *info, size_t n, void *paths, const FSEventStreamEventFlags flags[], const FSEventStreamEventId ids[]) {}

int main(void)
{
    DADiskRef disk = NULL;
    FSVolumeRefNum volume = 0;
    printf("disk %d", (int)FSCopyDADiskForVolume(-100, &disk));
    printf(" made %d", disk != NULL);
    printf(" volume %d", disk ? (int)FSGetVolumeForDADisk(disk, &volume) : -1);
    printf(" %d", volume);
    disk = NULL;
    printf(" no volume %d none %d\n", (int)FSCopyDADiskForVolume(-7, &disk), disk == NULL);

    FSVolumeOperation op = NULL;
    printf("operation %d", (int)FSCreateVolumeOperation(&op));
    FSMountStatus mount = 9;
    FSUnmountStatus unmount = 9;
    FSEjectStatus eject = 9;
    OSStatus result = 9;
    void *info = NULL;
    pid_t who_said_no = 9;
    volume = 9;
    printf(" mount %d", (int)FSGetAsyncMountStatus(op, &mount, &result, &volume, &info));
    printf(" %d %d", (int)mount, (int)result);
    result = 9;
    printf(" unmount %d", (int)FSGetAsyncUnmountStatus(op, &unmount, &result, &volume, &who_said_no, &info));
    printf(" %d %d", (int)unmount, (int)result);
    result = 9;
    printf(" eject %d", (int)FSGetAsyncEjectStatus(op, &eject, &result, &volume, &who_said_no, &info));
    printf(" %d %d", (int)eject, (int)result);
    printf(" cancel %d dispose %d\n", (int)FSCancelVolumeOperation(op), (int)FSDisposeVolumeOperation(op));
    FSCreateVolumeOperation(&op);
    printf("no such volume: unmount %d", (int)FSUnmountVolumeAsync(-7, 0, op, NULL, NULL, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    printf(" eject %d\n", (int)FSEjectVolumeAsync(-7, 0, op, NULL, NULL, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode));
    char bytes[200];
    ByteCount size = 9;
    printf("mount information %d %d", (int)FSGetVolumeMountInfoSize(-100, &size), (int)size);
    printf(" %d", (int)FSGetVolumeMountInfo(-100, (BytePtr)bytes, sizeof(bytes), &size));
    printf(" no volume %d\n", (int)FSGetVolumeMountInfo(-7, (BytePtr)bytes, sizeof(bytes), &size));

    char path[600];
    snprintf(path, sizeof(path), "%s/attribute-%d.txt", getenv("TMPDIR"), (int)getpid());
    fclose(fopen(path, "w"));
    FSRef ref;
    FSPathMakeRef((UInt8 *)path, &ref, NULL);
    CFTypeRef value = NULL;
    printf("hide the extension %d", (int)LSSetItemAttribute(&ref, kLSRolesAll, kLSItemExtensionIsHidden, kCFBooleanTrue));
    LSCopyItemAttribute(&ref, kLSRolesAll, kLSItemExtensionIsHidden, &value);
    printf(" now %d", value == kCFBooleanTrue);
    printf(" show %d", (int)LSSetItemAttribute(&ref, kLSRolesAll, kLSItemExtensionIsHidden, kCFBooleanFalse));
    LSCopyItemAttribute(&ref, kLSRolesAll, kLSItemExtensionIsHidden, &value);
    printf(" now %d", value == kCFBooleanTrue);
    printf(" the type %d", (int)LSSetItemAttribute(&ref, kLSRolesAll, kLSItemContentType, CFSTR("public.png")));
    printf(" unknown %d\n", (int)LSSetItemAttribute(&ref, kLSRolesAll, CFSTR("what"), CFSTR("value")));
    struct stat st;
    stat(path, &st);
    unlink(path);
    printf("register nothing %d %d", (int)LSRegisterFSRef(&ref, false), (int)LSRegisterURL(CFURLCreateWithFileSystemPath(NULL, CFSTR("/no/such.app"), kCFURLPOSIXPathStyle, true), false));
    printf(" no url %d\n", (int)LSRegisterURL(CFURLCreateWithString(NULL, CFSTR("http://localhost/"), NULL), false));

    CFStringRef watched[] = {CFSTR("private/tmp")};
    FSEventStreamRef stream = FSEventStreamCreateRelativeToDevice(NULL, changed, NULL, st.st_dev, CFArrayCreate(NULL, (const void **)watched, 1, &kCFTypeArrayCallBacks), kFSEventStreamEventIdSinceNow, 0.1, 0);
    printf("stream %d", stream != NULL);
    if (stream) {
        printf(" device %d", FSEventStreamGetDeviceBeingWatched(stream) == st.st_dev);
        FSEventStreamRelease(stream);
    }
    FSEventStreamEventId old = FSEventsGetLastEventIdForDeviceBeforeTime(st.st_dev, CFAbsoluteTimeGetCurrent());
    printf(" an event before now %d\n", old != 0);

    CSIdentityAuthorityRef all = CSGetDefaultIdentityAuthority(), local = CSGetLocalIdentityAuthority();
    printf("authorities %d %d %d", all != NULL, local != NULL, CSGetManagedIdentityAuthority() != NULL);
    CFStringRef place = CSIdentityAuthorityCopyLocalizedName(local);
    printf(" the local one has a name %d", place && CFStringGetLength(place) > 0);
    printf(" types %d %d %d\n", CSIdentityGetTypeID() != 0, CSIdentityQueryGetTypeID() != 0, CSIdentityAuthorityGetTypeID() == CFGetTypeID(local));
    CSIdentityRef root = who("root", CSIdentityQueryCreateForName(NULL, CFSTR("root"), kCSIdentityQueryStringEquals, kCSIdentityClassUser, all));
    CSIdentityRef admin = who("admin", CSIdentityQueryCreateForName(NULL, CFSTR("admin"), kCSIdentityQueryStringEquals, kCSIdentityClassGroup, all));
    who("user 0", CSIdentityQueryCreateForPosixID(NULL, 0, kCSIdentityClassUser, all));
    who("group 20", CSIdentityQueryCreateForPosixID(NULL, 20, kCSIdentityClassGroup, all));
    who("nobody", CSIdentityQueryCreateForName(NULL, CFSTR("no such user"), kCSIdentityQueryStringEquals, kCSIdentityClassUser, all));
    CSIdentityQueryRef current = CSIdentityQueryCreateForCurrentUser(NULL);
    CSIdentityQueryExecute(current, 0, NULL);
    CFArrayRef mine = CSIdentityQueryCopyResults(current);
    CSIdentityRef me = mine && CFArrayGetCount(mine) ? (CSIdentityRef)CFArrayGetValueAtIndex(mine, 0) : NULL;
    printf("current user %d is me %d\n", me != NULL, me && CSIdentityGetPosixID(me) == getuid());
    if (root && admin) {
        printf("root in admin %d admin in root %d", CSIdentityIsMemberOfGroup(root, admin), CSIdentityIsMemberOfGroup(admin, root));
        printf(" enabled %d committing %d", CSIdentityIsEnabled(admin), CSIdentityIsCommitting(root));
        CFArrayRef aliases = CSIdentityGetAliases(root);
        printf(" aliases %d", aliases != NULL);
        printf(" mail %d picture %d certificate %d", CSIdentityGetEmailAddress(root) != NULL, CSIdentityGetImageURL(root) != NULL, CSIdentityGetCertificate(root) != NULL);
        CSIdentityRef copy = CSIdentityCreateCopy(NULL, root);
        printf(" copy equal %d\n", copy && CFEqual(copy, root));
        CFDataRef reference = CSIdentityCreatePersistentReference(NULL, root);
        printf("reference %d ", reference != NULL);
        who("back", CSIdentityQueryCreateForPersistentReference(NULL, reference));
        who("by uuid", CSIdentityQueryCreateForUUID(NULL, CSIdentityGetUUID(root), all));
    }
    CSIdentityRef made = CSIdentityCreate(NULL, kCSIdentityClassUser, CFSTR("Full Name"), CFSTR("shortname"), kCSIdentityFlagHidden, local);
    printf("new %d", made != NULL);
    if (made) {
        text("name", CSIdentityGetPosixName(made));
        CSIdentitySetFullName(made, CFSTR("Other Name"));
        CSIdentitySetEmailAddress(made, CFSTR("a@example.com"));
        CSIdentitySetIsEnabled(made, false);
        CSIdentityAddAlias(made, CFSTR("alias"));
        text("full", CSIdentityGetFullName(made));
        text("mail", CSIdentityGetEmailAddress(made));
        CFArrayRef aliases = CSIdentityGetAliases(made);
        printf(" aliases %d", aliases ? (int)CFArrayGetCount(aliases) : -1);
        CSIdentityRemoveAlias(made, CFSTR("alias"));
        aliases = CSIdentityGetAliases(made);
        printf(" %d enabled %d hidden %d", aliases ? (int)CFArrayGetCount(aliases) : -1, CSIdentityIsEnabled(made), CSIdentityIsHidden(made));
        CFRelease(made);
    }
    printf("\n");
    return 0;
}
