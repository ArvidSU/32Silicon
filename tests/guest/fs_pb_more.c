// sdk: 10.6
// The parameter-block forms whose FS calls fs_more.c provides
// (FSResolveNodeID, FSFlushVolume, FSCreateFileAndOpenForkUnicode, FSGetForkCBInfo, FSLockRange,
// FSUnlockRange, FSCatalogSearch); fs_pb_more.requires skips it where those are not bridged.
// Each block is unpacked into the FS call, ioResult is stored and the Async form calls its
// completion routine once. Expected values follow docs/specs/file-manager.md and Files.h; no
// catalog search of a whole volume is made.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <CoreServices/CoreServices.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static volatile int completions;
static void completion(ParmBlkPtr pb) { ++completions; }

static void wait_for(int count)
{
    for (int k = 0; completions < count && k < 5000; ++k) usleep(1000);
}

int main(void)
{
    char base[512], file[600];
    const char *tmp = getenv("TMPDIR");
    snprintf(base, sizeof(base), "%s/pbm-%d", tmp && *tmp ? tmp : "/tmp", (int)getpid());
    mkdir(base, 0755);
    FSRef dir, made;
    FSPathMakeRef((const UInt8 *)base, &dir, NULL);
    UniChar name[] = {'p', 'b', 'm', '.', 't', 'x', 't'};
    FSRefForkIOParam create;
    memset(&create, 0, sizeof(create));
    create.parentRef = &dir;
    create.nameLength = 7;
    create.name = name;
    create.permissions = fsRdWrPerm;
    create.newRef = &made;
    OSErr e = PBCreateFileAndOpenForkUnicodeSync(&create);
    printf("create and open %d %d fork %d\n", e, create.ioResult, create.forkRefNum > 0);
    FSIORefNum fork = create.forkRefNum;
    ByteCount wrote = 0;
    FSWriteFork(fork, fsFromStart, 0, 5, "hello", &wrote);
    FSForkInfo info;
    memset(&info, 0, sizeof(info));
    FSRef owner;
    FSForkCBInfoParam cb;
    memset(&cb, 0, sizeof(cb));
    cb.desiredRefNum = fork;
    cb.forkInfo = &info;
    cb.ref = &owner;
    e = PBGetForkCBInfoSync(&cb);
    printf("fork info %d same %d eof %lld owner %d\n", e, cb.actualRefNum == fork, (long long)info.logicalEOF,
           FSCompareFSRefs(&owner, &made) == noErr);
    FSRangeLockParam lock;
    memset(&lock, 0, sizeof(lock));
    lock.forkRefNum = fork;
    lock.requestCount = 2;
    lock.positionMode = fsFromStart;
    lock.positionOffset = 1;
    e = PBXLockRangeSync(&lock);
    printf("lock %d start %llu\n", e, (unsigned long long)lock.rangeStart);
    e = PBXUnlockRangeSync(&lock);
    printf("unlock %d\n", e);
    lock.ioCompletion = NewIOCompletionUPP(completion);
    PBXLockRangeAsync(&lock);
    PBXUnlockRangeAsync(&lock);
    usleep(20000);
    printf("async lock %d completions %d\n", lock.ioResult, completions);
    FSCloseFork(fork);
    FSCatalogInfo ci;
    FSGetCatalogInfo(&made, kFSCatInfoNodeID | kFSCatInfoVolume, &ci, NULL, NULL, NULL);
    FSRef resolved;
    FSRefParam rp;
    memset(&rp, 0, sizeof(rp));
    rp.ioVRefNum = ci.volume;
    rp.ioDirID = ci.nodeID;
    rp.newRef = &resolved;
    e = PBFSResolveNodeIDSync(&rp);
    printf("resolve %d same %d\n", e, FSCompareFSRefs(&resolved, &made) == noErr);
    rp.ioCompletion = NewIOCompletionUPP(completion);
    completions = 0;
    PBFSResolveNodeIDAsync(&rp);
    wait_for(1);
    for (int k = 0; k < 200 && rp.ioResult > 0; ++k) usleep(5000);
    printf("resolve async %d completions %d\n", rp.ioResult, completions);
    FSRefParam flush;
    memset(&flush, 0, sizeof(flush));
    flush.ioVRefNum = ci.volume;
    printf("flush %d\n", (int)PBFlushVolumeSync(&flush));
    flush.ioCompletion = NewIOCompletionUPP(completion);
    PBFlushVolumeAsync(&flush);
    wait_for(2);
    for (int k = 0; k < 200 && flush.ioResult > 0; ++k) usleep(5000);
    printf("flush async %d completions %d\n", flush.ioResult, completions);
    FSCatalogBulkParam search;
    memset(&search, 0, sizeof(search));
    printf("search bad iterator %d\n", PBCatalogSearchSync(&search));
    snprintf(file, sizeof(file), "%s/pbm.txt", base);
    unlink(file);
    rmdir(base);
    return 0;
}
