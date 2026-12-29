// sdk: 10.6
#include <Carbon/Carbon.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Installers look here whether the user may write to a folder. */
static void tell(const char *what, const char *path)
{
    FSRef ref;
    FSCatalogInfo info;
    memset(&info, 0, sizeof(info));
    OSStatus err = FSPathMakeRef((const UInt8 *)path, &ref, NULL);
    if (!err) err = FSGetCatalogInfo(&ref, kFSCatInfoUserPrivs | kFSCatInfoUserAccess, &info, NULL, NULL, NULL);
    printf("%s: err %d, privileges %02x, access %x\n", what, (int)err, info.userPrivileges,
           ((FSPermissionInfo *)&info.permissions)->userAccess);
}

int main(void)
{
    char folder[] = "/tmp/s32access.XXXXXX", file[64], name[32];
    if (!mkdtemp(folder)) return 1;
    snprintf(file, sizeof(file), "%s/file", folder);
    close(open(file, O_CREAT | O_RDWR, 0600));
    const mode_t modes[] = {0700, 0500, 0600, 0400, 0200, 0000};
    for (int k = 0; k < 6; ++k) {
        chmod(file, modes[k]);
        snprintf(name, sizeof(name), "file %03o", modes[k]);
        tell(name, file);
    }
    chmod(folder, 0500);
    tell("folder 500", folder);
    chmod(folder, 0700);
    tell("folder 700", folder);
    tell("system folder", "/System/Library");
    tell("shared folder", "/Users/Shared");

    FSRef ref;
    FSCatalogInfo info;
    struct stat st;
    FSPathMakeRef((const UInt8 *)file, &ref, NULL);
    FSGetCatalogInfo(&ref, kFSCatInfoPermissions, &info, NULL, NULL, NULL);
    ((FSPermissionInfo *)&info.permissions)->mode = 0640;
    OSErr err = FSSetCatalogInfo(&ref, kFSCatInfoPermissions, &info);
    stat(file, &st);
    printf("set permissions: err %d, mode %o\n", err, st.st_mode);
    unlink(file);
    rmdir(folder);
    return 0;
}
