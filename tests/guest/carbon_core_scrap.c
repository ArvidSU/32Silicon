// sdk: 10.6
// The Carbon Scrap Manager (Scrap.h). Expected results come from the MacOSX10.6.sdk
// Scrap.h comments and the Carbon Scrap Manager Reference: GetScrapByName with
// kScrapGetNamedScrap "is an exact match to" GetCurrentScrap and kScrapClearNamedScrap
// replaces ClearCurrentScrap + GetCurrentScrap; ClearScrap returns "the incremented
// ScrapRef value" and the old reference stops working (badScrapRefErr); "If the two scrap
// references are different, the scrap has changed"; GetScrapFlavorCount and
// GetScrapFlavorInfoList (the count comes back as the number supplied);
// GetScrapFlavorData returns in byteCount "the number of bytes of data that were
// actually available, even if this is more than you requested"; PutScrapFlavor's table
// (NULL data with a size or kScrapFlavorSizeUnknown is a promise, size 0 is a flavor with
// no data); putting the same flavor twice is duplicateScrapFlavorErr; the promise keeper
// is called during GetScrapFlavorData and GetScrapFlavorSize and an unkept promise gives
// scrapPromiseNotKeptErr; CallInScrapPromises keeps every promise; 'srft' is rejected;
// LoadScrap and UnloadScrap do nothing on Mac OS X. Runs headless, so the host
// pasteboard is not touched. See docs/specs/carbon-core.md, Phase 3 and Corrections.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static int keeper_calls;
static ScrapFlavorType kept_type;
static void *keeper_data;
static int keep_it = 1;

static OSStatus keeper(ScrapRef scrap, ScrapFlavorType type, void *data)
{
    ++keeper_calls;
    kept_type = type;
    keeper_data = data;
    if (keep_it) return PutScrapFlavor(scrap, type, kScrapFlavorMaskNone, 6, "kept!!");
    return noErr;
}

int main(void)
{
    printf("load %d unload %d\n", (int)LoadScrap(), (int)UnloadScrap());
    ScrapRef current = NULL, named = NULL;
    OSStatus err = GetCurrentScrap(&current);
    OSStatus err2 = GetScrapByName(kScrapClipboardScrap, kScrapGetNamedScrap, &named);
    printf("clipboard by name %d %d same %d\n", (int)err, (int)err2, current == named);
    ScrapRef cleared = current;
    err = ClearScrap(&cleared);
    printf("clear scrap %d new ref %d\n", (int)err, cleared != current && cleared != NULL);
    ScrapRef now = NULL;
    GetCurrentScrap(&now);
    printf("current is the new one %d\n", now == cleared);
    printf("old ref %d\n", (int)PutScrapFlavor(current, 'TEXT', 0, 3, "old"));
    UInt32 count = 99;
    err = GetScrapFlavorCount(now, &count);
    printf("empty count %d %u\n", (int)err, (unsigned)count);

    printf("put text %d\n", (int)PutScrapFlavor(now, 'TEXT', kScrapFlavorMaskNone, 5, "hello"));
    printf("put it again %d\n", (int)PutScrapFlavor(now, 'TEXT', kScrapFlavorMaskNone, 5, "again"));
    printf("put flags %d\n", (int)PutScrapFlavor(now, 'S32f', kScrapFlavorMaskSenderOnly, 2, "ok"));
    printf("put no data %d\n", (int)PutScrapFlavor(now, 'S32e', kScrapFlavorMaskNone, 0, NULL));
    printf("put reserved type %d\n", (int)PutScrapFlavor(now, 'srft', kScrapFlavorMaskNone, 1, "x"));
    ScrapFlavorFlags flags = 99;
    err = GetScrapFlavorFlags(now, 'S32f', &flags);
    printf("flags %d %u\n", (int)err, (unsigned)flags);
    char buffer[16];
    memset(buffer, 0, sizeof(buffer));
    Size size = 2;
    err = GetScrapFlavorData(now, 'TEXT', &size, buffer);
    printf("short read %d available %d copied %s\n", (int)err, (int)size, buffer);
    size = 0;
    err = GetScrapFlavorSize(now, 'S32e', &size);
    printf("no data flavor %d size %d\n", (int)err, (int)size);
    printf("missing flavor %d\n", (int)GetScrapFlavorSize(now, 'S32x', &size));
    count = 0;
    GetScrapFlavorCount(now, &count);
    printf("count %u\n", (unsigned)count);
    ScrapFlavorInfo info[8];
    memset(info, 0, sizeof(info));
    UInt32 asked = 2;
    err = GetScrapFlavorInfoList(now, &asked, info);
    printf("info list %d got %u: %.4s %u, %.4s %u\n", (int)err, (unsigned)asked, (char *)&(OSType){CFSwapInt32HostToBig(info[0].flavorType)},
           (unsigned)info[0].flavorFlags, (char *)&(OSType){CFSwapInt32HostToBig(info[1].flavorType)},
           (unsigned)info[1].flavorFlags);
    asked = 8;
    GetScrapFlavorInfoList(now, &asked, info);
    printf("all %u\n", (unsigned)asked);

    err = SetScrapPromiseKeeper(now, NewScrapPromiseKeeperUPP(keeper), (void *)0x31);
    printf("set keeper %d\n", (int)err);
    printf("promise %d\n", (int)PutScrapFlavor(now, 'S32p', kScrapFlavorMaskNone, kScrapFlavorSizeUnknown, NULL));
    size = 0;
    err = GetScrapFlavorSize(now, 'S32p', &size);
    printf("promised size %d %d, keeper calls %d type ok %d data %p\n", (int)err, (int)size, keeper_calls,
           kept_type == 'S32p', keeper_data);
    memset(buffer, 0, sizeof(buffer));
    size = sizeof(buffer);
    err = GetScrapFlavorData(now, 'S32p', &size, buffer);
    printf("promised data %d %d %s, keeper calls %d\n", (int)err, (int)size, buffer, keeper_calls);
    keep_it = 0;
    printf("sized promise %d\n", (int)PutScrapFlavor(now, 'S32q', kScrapFlavorMaskNone, 6, NULL));
    err = GetScrapFlavorSize(now, 'S32q', &size);
    printf("sized promise size without the keeper %d %d, keeper calls %d\n", (int)err, (int)size, keeper_calls);
    size = sizeof(buffer);
    err = GetScrapFlavorData(now, 'S32q', &size, buffer);
    printf("unkept promise %d, keeper calls %d\n", (int)err, keeper_calls);
    keep_it = 1;
    PutScrapFlavor(now, 'S32r', kScrapFlavorMaskNone, kScrapFlavorSizeUnknown, NULL);
    int before = keeper_calls;
    err = CallInScrapPromises();
    printf("call in promises %d, keeper calls %d\n", (int)err, keeper_calls - before);
    size = 0;
    err = GetScrapFlavorSize(now, 'S32r', &size);
    printf("kept by call in %d %d, no further calls %d\n", (int)err, (int)size, keeper_calls - before);
    SetScrapPromiseKeeper(now, NULL, NULL);
    printf("remove keeper ok\n");

    ScrapRef find = NULL, find2 = NULL;
    err = GetScrapByName(kScrapFindScrap, kScrapClearNamedScrap, &find);
    printf("find scrap %d different %d\n", (int)err, find != now && find != NULL);
    PutScrapFlavor(find, 'TEXT', 0, 4, "find");
    GetScrapByName(kScrapFindScrap, kScrapGetNamedScrap, &find2);
    size = 0;
    GetScrapFlavorSize(find2, 'TEXT', &size);
    printf("find scrap kept %d size %d, clipboard text size", find2 == find, (int)size);
    size = 0;
    GetScrapFlavorSize(now, 'TEXT', &size);
    printf(" %d\n", (int)size);
    ScrapRef other = NULL;
    err = GetScrapByName(CFSTR("org.example.private"), kScrapGetNamedScrap, &other);
    count = 99;
    GetScrapFlavorCount(other, &count);
    printf("private scrap %d empty %u\n", (int)err, (unsigned)count);

    err = ClearCurrentScrap();
    ScrapRef after = NULL;
    GetCurrentScrap(&after);
    printf("clear current %d changes the ref %d\n", (int)err, after != now);
    printf("old ref after ClearCurrentScrap %d\n", (int)GetScrapFlavorCount(now, &count));
    return 0;
}
