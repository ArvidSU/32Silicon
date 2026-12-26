// sdk: 10.6
// ColorSync profiles: locations, headers, elements, updates, copies, flattening, the system
// and default profiles, the ColorSync folder, searches and identifiers, the preferred CMM.
// Expected results come from the ColorSync Manager Reference and its deprecation appendix
// (CMOpenProfile's private copy until CMUpdateProfile; CMNewProfile's header "set to 0 except
// the size and profileVersion fields"; CMGetProfileElement's size query; NCMGetProfileLocation's
// NULL size query; CMFlattenProfile's cmOpenWriteSpool, cmWriteSpool, cmCloseSpool and
// "preferredCMMnotfound is guaranteed to be false"; NCMUnflattenProfile's read spool;
// CMGetDefaultProfileBySpace's cmRGBData, cmCMYKData, cmLabData, cmXYZData and paramErr;
// CMSetDefaultProfileBySpace "The profile must be file-based"; CMGetColorSyncFolderSpec's
// domains; CMNewProfileSearch's one-based count and searchMask; CMSearchGetIndProfile's
// cmIndexRangeErr; CMGetPreferredCMM's 0 for Automatic), the ColorSync result codes in
// MacErrors.h, Technical Note TN2035 (profiles are recognised by 'acsp' and a description), and
// ICC.1:2001-04 for the test profile's layout. The rest is docs/specs/colorsync.md's decisions
// (Phase 1). Files are made only under $TMPDIR and the scratch $HOME.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma clang diagnostic ignored "-Wpointer-sign"
#include <Carbon/Carbon.h>
#include <ApplicationServices/ApplicationServices.h>
#include "colorsync_check.h"
#include <arpa/inet.h>
#include <sys/stat.h>
#include <unistd.h>

static void describe(const char *label, CMProfileRef prof)
{
    Str255 name;
    ScriptCode code = -1;
    memset(name, 0, sizeof(name));
    CMError e = prof ? CMGetScriptProfileDescription(prof, name, &code) : -1;
    printf("%s: %ld \"%.*s\" script %d\n", label, (long)e, name[0], (const char *)name + 1, code);
}

static void header(const char *label, CMProfileRef prof)
{
    CMAppleProfileHeader h;
    memset(&h, 0, sizeof(h));
    CMError e = prof ? CMGetProfileHeader(prof, &h) : -1;
    printf("%s: %ld size %lu version %08lx class %.4s space %.4s maker %.4s model %.4s\n", label, (long)e,
           (unsigned long)h.cm2.size, (unsigned long)h.cm2.profileVersion,
           (const char *)&(unsigned long){htonl(h.cm2.profileClass)}, (const char *)&(unsigned long){htonl(h.cm2.dataColorSpace)},
           (const char *)&(unsigned long){htonl(h.cm2.deviceManufacturer)}, (const char *)&(unsigned long){htonl(h.cm2.deviceModel)});
}

static unsigned char flat[8192];
static long flat_size;
static char spool_log[64];

static OSErr write_spool(long command, long *size, void *data, void *refCon)
{
    (void)refCon;
    char c = command == cmOpenWriteSpool ? 'o' : command == cmWriteSpool ? 'w' : command == cmCloseSpool ? 'c' : '?';
    size_t n = strlen(spool_log);
    if (n < sizeof(spool_log) - 1 && (n == 0 || spool_log[n - 1] != c)) spool_log[n] = c;
    if (command == cmWriteSpool && flat_size + *size <= (long)sizeof(flat)) {
        memcpy(flat + flat_size, data, (size_t)*size);
        flat_size += *size;
    }
    return noErr;
}

static long read_at;

static OSErr read_spool(long command, long *size, void *data, void *refCon)
{
    (void)refCon;
    char c = command == cmOpenReadSpool ? 'o' : command == cmReadSpool ? 'r' : command == cmCloseSpool ? 'c' : '?';
    size_t n = strlen(spool_log);
    if (n < sizeof(spool_log) - 1 && (n == 0 || spool_log[n - 1] != c)) spool_log[n] = c;
    if (command == cmReadSpool) {
        long left = flat_size - read_at;
        if (*size > left) *size = left;
        memcpy(data, flat + read_at, (size_t)*size);
        read_at += *size;
    }
    return noErr;
}

static int iterated;

static OSErr count_ours(CMProfileIterateData *data, void *refCon)
{
    (void)refCon;
    if (data->header.deviceManufacturer == 'S32s') ++iterated;
    return noErr;
}

int main(void)
{
    unsigned long size = 0;
    unsigned char *data = cs_profile("SCP Test RGB", 'S32t', 'mod1', 2.2, &size);
    CMProfileLocation loc;
    CMProfileRef prof = NULL;
    memset(&loc, 0, sizeof(loc));
    loc.locType = cmPtrBasedProfile;
    loc.u.ptrLoc.p = (Ptr)data;
    CMError e = CMOpenProfile(&prof, &loc);
    printf("open from a pointer: %ld %s\n", (long)e, prof ? "opened" : "none");
    header("header", prof);
    printf("test profile built: %lu bytes\n", size);
    UInt32 count = 0;
    Boolean found = false, missing = true;
    if (prof) {
        CMCountProfileElements(prof, &count);
        CMProfileElementExists(prof, 'desc', &found);
        CMProfileElementExists(prof, 'zzzz', &missing);
    }
    printf("elements: %u, desc %d, zzzz %d\n", (unsigned)count, found, missing);
    UInt32 esize = 0;
    unsigned char wtpt[32];
    e = prof ? CMGetProfileElement(prof, 'wtpt', &esize, NULL) : -1;
    printf("white point size: %ld %u\n", (long)e, (unsigned)esize);
    memset(wtpt, 0, sizeof(wtpt));
    esize = sizeof(wtpt);
    if (prof) CMGetProfileElement(prof, 'wtpt', &esize, wtpt);
    printf("white point: %.4s %08lx %08lx %08lx\n", (const char *)wtpt, cs_get32(wtpt + 8), cs_get32(wtpt + 12),
           cs_get32(wtpt + 16));
    esize = 0;
    e = prof ? CMGetProfileElement(prof, 'zzzz', &esize, NULL) : -1;
    printf("missing element: %ld\n", (long)e);
    describe("description", prof);
    Boolean valid = false, notfound = true;
    e = prof ? CMValidateProfile(prof, &valid, &notfound) : -1;
    printf("validate: %ld valid %d\n", (long)e, valid);
    CFDataRef icc = prof ? CMProfileCopyICCData(NULL, prof) : NULL;
    printf("ICC data: %s\n", icc && (unsigned long)CFDataGetLength(icc) == size && !memcmp(CFDataGetBytePtr(icc), data, size)
                                 ? "the same bytes"
                                 : "different");
    if (icc) CFRelease(icc);
    UInt32 lsize = 0;
    CMProfileLocation got;
    memset(&got, 0, sizeof(got));
    e = prof ? NCMGetProfileLocation(prof, NULL, &lsize) : -1;
    printf("location size: %ld %u\n", (long)e, (unsigned)lsize);
    lsize = sizeof(got);
    e = prof ? NCMGetProfileLocation(prof, &got, &lsize) : -1;
    printf("location: %ld type %d same pointer %s\n", (long)e, got.locType, got.u.ptrLoc.p == (Ptr)data ? "yes" : "no");

    Handle h = NewHandle((Size)size);
    memcpy(*h, data, size);
    CMProfileRef hp = NULL;
    loc.locType = cmHandleBasedProfile;
    loc.u.handleLoc.h = h;
    e = CMOpenProfile(&hp, &loc);
    static const unsigned char extra[8] = {'S', 'C', 'P', '!', 1, 2, 3, 4};
    if (hp) CMSetProfileElement(hp, 'S32x', sizeof(extra), extra);
    printf("handle profile: %ld, size before update %s\n", (long)e, (unsigned long)GetHandleSize(h) == size ? "unchanged" : "changed");
    e = hp ? CMUpdateProfile(hp) : -1;
    printf("update: %ld, handle grew %s\n", (long)e, (unsigned long)GetHandleSize(h) > size ? "yes" : "no");
    if (hp) CMCloseProfile(hp);
    hp = NULL;
    CMOpenProfile(&hp, &loc);
    unsigned char back[8] = {0};
    esize = sizeof(back);
    e = hp ? CMGetProfileElement(hp, 'S32x', &esize, back) : -1;
    printf("reopened: %ld %u bytes %s\n", (long)e, (unsigned)esize, !memcmp(back, extra, 8) ? "same" : "different");
    if (hp) CMCloseProfile(hp);

    const char *tmp = getenv("TMPDIR");
    char path[1024];
    snprintf(path, sizeof(path), "%s%sscp.icc", tmp ? tmp : "/tmp/", tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/");
    FILE *f = fopen(path, "wb");
    if (f) {
        fwrite(data, 1, size, f);
        fclose(f);
    }
    CMProfileLocation ploc;
    memset(&ploc, 0, sizeof(ploc));
    ploc.locType = cmPathBasedProfile;
    strcpy(ploc.u.pathLoc.path, path);
    CMProfileRef pp = NULL;
    e = CMOpenProfile(&pp, &ploc);
    printf("open from a path: %ld\n", (long)e);
    describe("path profile", pp);

    char cpath[1024];
    snprintf(cpath, sizeof(cpath), "%s%sscp-copy.icc", tmp ? tmp : "/tmp/", tmp && tmp[strlen(tmp) - 1] == '/' ? "" : "/");
    f = fopen(cpath, "wb");
    if (f) fclose(f);
    FSRef ref;
    CMProfileLocation floc;
    memset(&floc, 0, sizeof(floc));
    floc.locType = cmFileBasedProfile;
    if (FSPathMakeRef((const UInt8 *)cpath, &ref, NULL) == noErr)
        FSGetCatalogInfo(&ref, kFSCatInfoNone, NULL, NULL, &floc.u.fileLoc.spec, NULL);
    CMProfileRef copy = NULL;
    e = prof ? CMCopyProfile(&copy, &floc, prof) : -1;
    printf("copy over a file: %ld %s\n", (long)e, copy ? "made" : "none");
    unlink(cpath);
    e = prof ? CMCopyProfile(&copy, &floc, prof) : -1;
    struct stat st;
    memset(&st, 0, sizeof(st));
    stat(cpath, &st);
    printf("copy to a file: %ld, file size matches %s\n", (long)e, (unsigned long)st.st_size == size ? "yes" : "no");
    header("copy header", copy);
    if (copy) CMCloseProfile(copy);

    CMProfileRef fresh = NULL;
    e = CMNewProfile(&fresh, NULL);
    header("new temporary profile", fresh);
    if (fresh) CMCloseProfile(fresh);

    Boolean nf = true;
    e = prof ? CMFlattenProfile(prof, 0, write_spool, NULL, &nf) : -1;
    printf("flatten: %ld calls %s, %ld bytes %s, preferred CMM not found %d\n", (long)e, spool_log, flat_size,
           flat_size == (long)size && !memcmp(flat, data, size) ? "the same" : "different", nf);
    Handle target = NewHandle(0);
    CMProfileLocation uloc;
    memset(&uloc, 0, sizeof(uloc));
    uloc.locType = cmHandleBasedProfile;
    uloc.u.handleLoc.h = target;
    memset(spool_log, 0, sizeof(spool_log));
    nf = true;
    flat_size = 1024;
    cs_put32(flat, 1024);
    e = NCMUnflattenProfile(&uloc, read_spool, NULL, &nf);
    printf("unflatten: %ld calls %s, handle %s\n", (long)e, spool_log,
           GetHandleSize(target) == flat_size && !memcmp(*target, flat, (size_t)flat_size) ? "holds the profile" : "differs");

    CMProfileRef sys = NULL;
    e = CMGetSystemProfile(&sys);
    printf("system profile: %ld %s\n", (long)e, sys ? "found" : "none");
    CMProfileLocation first;
    memset(&first, 0, sizeof(first));
    UInt32 first_size = sizeof(first);
    if (sys) NCMGetProfileLocation(sys, &first, &first_size);
    CMProfileRef first_rgb = NULL, first_display = NULL;
    CMGetDefaultProfileBySpace(cmRGBData, &first_rgb);
    CMGetDefaultProfileByUse(cmDisplayUse, &first_display);
    if (sys) CMCloseProfile(sys);
    e = pp ? CMSetDefaultProfileBySpace(cmRGBData, pp) : -1;
    CMProfileRef def = NULL;
    CMError e2 = CMGetDefaultProfileBySpace(cmRGBData, &def);
    printf("default RGB profile: set %ld get %ld\n", (long)e, (long)e2);
    describe("default RGB profile", def);
    if (def) CMCloseProfile(def);
    e = prof ? CMSetDefaultProfileBySpace(cmRGBData, prof) : -1;
    printf("default from a pointer profile: %ld\n", (long)e);
    def = NULL;
    e = CMGetDefaultProfileBySpace('zzzz', &def);
    printf("default for an unknown space: %ld\n", (long)e);
    e = NCMSetSystemProfile(&ploc);
    sys = NULL;
    CMGetSystemProfile(&sys);
    printf("set system profile: %ld\n", (long)e);
    describe("system profile now", sys);
    if (sys) CMCloseProfile(sys);
    e = pp ? CMSetDefaultProfileByUse(cmDisplayUse, pp) : -1;
    def = NULL;
    e2 = CMGetDefaultProfileByUse(cmDisplayUse, &def);
    printf("display profile: set %ld get %ld\n", (long)e, (long)e2);
    describe("display profile", def);
    if (first_rgb) CMSetDefaultProfileBySpace(cmRGBData, first_rgb);
    if (first_display) CMSetDefaultProfileByUse(cmDisplayUse, first_display);
    NCMSetSystemProfile(&first);
    if (def) CMCloseProfile(def);

    short vref = 0;
    long dir = 0;
    e = CMGetColorSyncFolderSpec(kUserDomain, kCreateFolder, &vref, &dir);
    FSSpec spec;
    memset(&spec, 0, sizeof(spec));
    OSErr fe = FSMakeFSSpec(vref, dir, "\016scp-search.icc", &spec);
    unsigned long ssize = 0;
    unsigned char *sdata = cs_profile("SCP Search RGB", 'S32s', 'mod2', 1.8, &ssize);
    short frefnum = 0;
    if (fe == fnfErr && FSpCreate(&spec, 'sync', 'prof', smSystemScript) == noErr && FSpOpenDF(&spec, fsRdWrPerm, &frefnum) == noErr) {
        long n = (long)ssize;
        FSWrite(frefnum, &n, sdata);
        FSClose(frefnum);
    }
    char home[1024];
    snprintf(home, sizeof(home), "%s/Library/ColorSync/Profiles/scp-search.icc", getenv("HOME") ? getenv("HOME") : "");
    printf("ColorSync folder: %ld, profile written in ~/Library/ColorSync/Profiles %s\n", (long)e,
           access(home, R_OK) == 0 ? "yes" : "no");
    CMSearchRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.deviceManufacturer = 'S32s';
    rec.searchMask = cmMatchManufacturer;
    UInt32 matches = 0;
    CMProfileSearchRef search = NULL;
    e = CMNewProfileSearch(&rec, NULL, &matches, &search);
    printf("search: %ld %u match\n", (long)e, (unsigned)matches);
    CMProfileRef sp = NULL;
    e = search ? CMSearchGetIndProfile(search, 1, &sp) : -1;
    printf("first match: %ld\n", (long)e);
    describe("first match", sp);
    CMProfileRef none = NULL;
    e = search ? CMSearchGetIndProfile(search, 2, &none) : -1;
    printf("second match: %ld\n", (long)e);
    FSSpec mspec;
    memset(&mspec, 0, sizeof(mspec));
    e = search ? CMSearchGetIndProfileFileSpec(search, 1, &mspec) : -1;
    printf("first match file: %ld \"%.*s\"\n", (long)e, mspec.name[0], (const char *)mspec.name + 1);
    if (search) CMDisposeProfileSearch(search);
    UInt32 seed = 0, total = 0;
    e = CMIterateColorSyncFolder(count_ours, &seed, &total, NULL);
    printf("iterate: %ld, ours %d\n", (long)e, iterated);

    UInt32 isize = 0;
    e = sp ? CMCreateProfileIdentifier(sp, NULL, &isize) : -1;
    printf("identifier size: %ld %u\n", (long)e, (unsigned)isize);
    CMProfileIdentifierPtr ident = isize ? malloc(isize) : NULL;
    if (ident) e = CMCreateProfileIdentifier(sp, ident, &isize);
    printf("identifier: %ld description \"%s\"\n", (long)e, ident ? ident->ASCIIProfileDescription : "");
    matches = 0;
    search = NULL;
    e = ident ? CMProfileIdentifierFolderSearch(ident, &matches, &search) : -1;
    printf("identifier folder search: %ld %u match\n", (long)e, (unsigned)matches);
    if (search) CMDisposeProfileSearch(search);
    CMProfileRef list[2] = {prof, sp};
    matches = 0;
    e = ident ? CMProfileIdentifierListSearch(ident, list, 2, &matches, NULL) : -1;
    printf("identifier list search: %ld %u match\n", (long)e, (unsigned)matches);

    OSType cmm = 1;
    nf = true;
    e = CMGetPreferredCMM(&cmm, &nf);
    printf("preferred CMM: %ld %08lx not found %d\n", (long)e, (unsigned long)cmm, nf);
    e = CMSetPreferredCMM('appl');
    CMGetPreferredCMM(&cmm, &nf);
    printf("set preferred CMM: %ld now %.4s\n", (long)e, (const char *)&(unsigned long){htonl(cmm)});

    if (sp) CMCloseProfile(sp);
    if (pp) CMCloseProfile(pp);
    e = prof ? CMCloseProfile(prof) : -1;
    printf("close: %ld\n", (long)e);
    unlink(home);
    return 0;
}
