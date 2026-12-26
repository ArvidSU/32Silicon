// sdk: 10.6
// The Dictionary Manager over a file (LangAnalysis Dictionary.h), Phase 6 of
// docs/specs/long-tail.md, with the Apple Event descriptor calls it needs. Expected
// results come from the Dictionary Manager Reference (2003 PDF and the 2008 deprecation
// appendix): the 76-byte header with signature 'dict', version 2 and the access method's
// name; DCMCreateFieldInfoRecord adds to a list whose descriptorType starts as typeNull;
// dictionaries open read-only and need DCMGetDictionaryWriteAccess, which fails with
// dcmPermissionErr while another reference has it; DCMAddRecord with checkOnly only checks,
// and for an existing record overwrites its fields, returns its unique ID and
// dcmDupRecordErr; every required field must be given (dcmNecessaryFieldErr); the search
// methods (cat matches catch and catalog; rat matches crater; bat matches combat; theme
// matches the, them and theme; flash matches ash and lash), skipCount and maxRecordCount;
// DCMFindRecords returns dcmNoRecordErr without a match; DCMIterateFoundRecord ends with
// dcmIterationCompleteErr and returns the pre-fetched fields; sequence numbers start at 1;
// DCMGetNextRecord with keySize 0 returns the first record, DCMGetPrevRecord the last;
// pDCMListing set to kDCMProhibitListing makes reading functions return dcmPermissionErr;
// read-only properties refuse a second set; DCMGetDictionaryIDFromFile returns
// dcmNotDictionaryErr for a file that is not a dictionary and dcmBadDictionaryErr for one
// not registered; DCMUnregisterDictionary and DCMDeleteDictionary return
// dcmDictionaryBusyErr while the dictionary is open; DCMDeriveNewDictionary copies the
// fields but no data; invisible dictionaries are not listed; and the Apple Event Manager
// Reference for AECreateList, AEPutKeyPtr, AEGetKeyPtr, AECountItems and AEDisposeDesc.
// The file's body format, record order and the access method's name are the
// specification's decisions. Files are made only in the scratch HOME and TMPDIR.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char base[900];

static OSErr spec_in(const char *dir, const char *name, FSSpec *spec)
{
    FSRef ref;
    OSErr err = FSPathMakeRef((const UInt8 *)dir, &ref, NULL);
    if (err) return err;
    FSCatalogInfo info;
    err = FSGetCatalogInfo(&ref, kFSCatInfoNodeID | kFSCatInfoVolume, &info, NULL, NULL, NULL);
    if (err) return err;
    Str255 leaf;
    c2pstrcpy(leaf, name);
    err = FSMakeFSSpec(info.volume, (SInt32)info.nodeID, leaf, spec);
    return err == fnfErr ? noErr : err;
}

static void add_field(AEDescList *list, DescType tag, DescType type, ByteCount max, DCMFieldAttributes attributes,
                      AEDesc *fallback, ItemCount count, DCMFindMethod *methods)
{
    AEDesc none = {typeNull, NULL};
    OSStatus err = DCMCreateFieldInfoRecord(tag, type, max, attributes, fallback ? fallback : &none, count, methods, list);
    if (err) printf("field %.4s %d\n", (char *)&(UInt32){CFSwapInt32HostToBig(tag)}, (int)err);
}

static AERecord meaning(const char *text)
{
    AERecord record = {typeNull, NULL};
    AECreateList(NULL, 0, true, &record);
    if (text) AEPutKeyPtr(&record, 'mean', typeChar, text, (Size)strlen(text));
    return record;
}

static OSStatus add(DCMDictionaryRef ref, const char *word, const char *mean, Boolean check, DCMUniqueID *uid)
{
    AERecord record = meaning(mean);
    OSStatus err = DCMAddRecord(ref, 'word', strlen(word), word, check, &record, uid);
    AEDisposeDesc(&record);
    return err;
}

static void found(const char *label, DCMDictionaryRef ref, const char *key, DCMFindMethod method, ItemCount skip, ItemCount max)
{
    DCMFoundRecordIterator it = NULL;
    DCMFieldTag fetch[1] = {'mean'};
    OSStatus err = DCMFindRecords(ref, 'word', strlen(key), key, method, 1, fetch, skip, max, &it);
    printf("%s %d", label, (int)err);
    if (err == noErr && it) {
        printf(" count %u:", (unsigned)DCMCountRecordIterator(it));
        for (int k = 0; k < 10; ++k) {
            char word[64];
            ByteCount length = 0;
            DCMUniqueID uid = 0;
            AERecord data = {typeNull, NULL};
            err = DCMIterateFoundRecord(it, sizeof(word) - 1, &length, word, &uid, &data);
            if (err) break;
            word[length < sizeof(word) ? length : sizeof(word) - 1] = 0;
            char mean[64] = "";
            Size got = 0;
            DescType type = 0;
            if (AEGetKeyPtr(&data, 'mean', typeChar, &type, mean, sizeof(mean) - 1, &got) == noErr) mean[got] = 0;
            printf(" %s(%s)", word, mean);
            AEDisposeDesc(&data);
        }
        printf(" end %d", (int)err);
        DCMDisposeRecordIterator(it);
    }
    printf("\n");
}

int main(void)
{
    const char *tmp = getenv("TMPDIR"), *home = getenv("HOME");
    snprintf(base, sizeof(base), "%sdictionary", tmp ? tmp : "/tmp/");
    char command[2100];
    snprintf(command, sizeof(command), "rm -rf '%s' '%s/Library/Dictionaries'; mkdir -p '%s' '%s/Library/Dictionaries'", base,
             home ? home : "/nonexistent", base, home ? home : "/nonexistent");
    system(command);

    AEDescList probe = {typeNull, NULL};
    OSErr ae = AECreateList(NULL, 0, true, &probe);
    AEPutKeyPtr(&probe, 'abcd', typeChar, "xyz", 3);
    long items = -1;
    AECountItems(&probe, &items);
    char got3[4] = "";
    Size size3 = 0;
    DescType type3 = 0;
    OSErr ae2 = AEGetKeyPtr(&probe, 'abcd', typeChar, &type3, got3, 3, &size3);
    AEDisposeDesc(&probe);
    printf("ae record %d items %ld get %d %.3s size %ld disposed %d\n", (int)ae, items, (int)ae2, got3, (long)size3,
           probe.descriptorType == typeNull && probe.dataHandle == NULL);

    printf("version 0x%08x\n", (unsigned)DCMLibraryVersion());
    DCMAccessMethodIterator methods = NULL;
    OSStatus err = DCMCreateAccessMethodIterator(&methods);
    DCMObjectID method = NULL;
    OSStatus first = methods ? DCMIterateObject(methods, &method) : -1;
    DCMObjectID next = NULL;
    OSStatus second = methods ? DCMIterateObject(methods, &next) : -1;
    printf("access methods %d count %u first %d second %d\n", (int)err, methods ? (unsigned)DCMCountObjectIterator(methods) : 0,
           (int)first, (int)second);
    if (methods) DCMDisposeObjectIterator(methods);
    DCMAccessMethodID by_name = NULL;
    err = DCMGetAccessMethodIDFromName((ConstStr63Param) "\02132Silicon Records", &by_name);
    printf("access method by name %d same %d unknown %d\n", (int)err, by_name != NULL && by_name == method,
           (int)DCMGetAccessMethodIDFromName((ConstStr63Param) "\007Unknown", &next));

    AEDescList fields = {typeNull, NULL};
    DCMFindMethod all[6] = {kDCMFindMethodExactMatch, kDCMFindMethodBeginningMatch, kDCMFindMethodContainsMatch,
                            kDCMFindMethodEndingMatch, kDCMFindMethodForwardTrie, kDCMFindMethodBackwardTrie};
    add_field(&fields, 'word', typeChar, 32, kDCMIndexedFieldMask | kDCMRequiredFieldMask, NULL, 6, all);
    add_field(&fields, 'mean', typeChar, 64, kDCMRequiredFieldMask, NULL, 0, NULL);
    SInt16 zero = 0;
    AEDesc fallback = {typeNull, NULL};
    AECreateDesc(typeSInt16, &zero, sizeof(zero), &fallback);
    add_field(&fields, 'cnt ', typeSInt16, 2, kDCMFixedSizeFieldMask, &fallback, 0, NULL);
    long field_count = -1;
    AECountItems(&fields, &field_count);
    printf("field list type %d count %ld\n", fields.descriptorType == typeAEList, field_count);

    FSSpec spec;
    spec_in(base, "words.dict", &spec);
    DCMDictionaryID dict = NULL;
    err = DCMNewDictionary(method, &spec, smRoman, &fields, false, 100, &dict);
    printf("new dictionary %d id %d\n", (int)err, dict != NULL);
    char path[1100];
    snprintf(path, sizeof(path), "%s/words.dict", base);
    unsigned char header[80];
    memset(header, 0, sizeof(header));
    FILE *f = fopen(path, "rb");
    size_t header_bytes = f ? fread(header, 1, sizeof(header), f) : 0;
    if (f) fclose(f);
    printf("header %d '%.4s' version %u size %u method %.*s\n", (int)header_bytes, header,
           (unsigned)(header[4] << 24 | header[5] << 16 | header[6] << 8 | header[7]),
           (unsigned)(header[8] << 24 | header[9] << 16 | header[10] << 8 | header[11]), header[12] < 64 ? header[12] : 0,
           header + 13);
    DCMDictionaryID again = NULL;
    err = DCMGetDictionaryIDFromFile(&spec, &again);
    FSSpec back;
    memset(&back, 0, sizeof(back));
    OSStatus err2 = DCMGetFileFromDictionaryID(dict, &back);
    printf("id from file %d same %d file from id %d name %.*s\n", (int)err, again && again == dict, (int)err2, back.name[0], back.name + 1);
    ItemCount records = 99;
    printf("count %d %u\n", (int)DCMCountRecord(dict, &records), (unsigned)records);

    ItemCount properties = 0;
    DCMFieldTag tags[8];
    err = DCMGetDictionaryPropertyList(dict, 8, &properties, tags);
    printf("properties %d count %u", (int)err, (unsigned)properties);
    for (ItemCount k = 0; k < properties && k < 8; ++k) printf(" %.4s", (char *)&(UInt32){CFSwapInt32HostToBig(tags[k])});
    printf("\n");
    ByteCount actual = 0;
    char value[64] = "";
    err = DCMGetDictionaryProperty(dict, pDCMAccessMethod, 0, &actual, NULL);
    err2 = DCMGetDictionaryProperty(dict, pDCMAccessMethod, sizeof(value) - 1, &actual, value);
    if (err2 == noErr && actual < sizeof(value)) value[actual] = 0;
    printf("access method property %d %d %s\n", (int)err, (int)err2, value);
    UInt16 permission = 9;
    err = DCMGetDictionaryProperty(dict, pDCMPermission, sizeof(permission), &actual, &permission);
    printf("permission %d %u size %u\n", (int)err, permission, (unsigned)actual);
    printf("set access method %d\n", (int)DCMSetDictionaryProperty(dict, pDCMAccessMethod, 3, "abc"));
    printf("set copyright %d again %d\n", (int)DCMSetDictionaryProperty(dict, pDCMCopyright, 4, "(c)1"),
           (int)DCMSetDictionaryProperty(dict, pDCMCopyright, 4, "(c)2"));
    printf("set custom %d", (int)DCMSetDictionaryProperty(dict, 'S32p', 5, "hello"));
    value[0] = 0;
    err = DCMGetDictionaryProperty(dict, 'S32p', sizeof(value) - 1, &actual, value);
    if (err == noErr && actual < sizeof(value)) value[actual] = 0;
    printf(" get %d %s missing %d\n", (int)err, value, (int)DCMGetDictionaryProperty(dict, 'none', 0, &actual, NULL));

    DCMDictionaryRef ref = NULL, other = NULL;
    err = DCMOpenDictionary(dict, 0, NULL, &ref);
    printf("open %d id from ref %d\n", (int)err, ref && DCMGetDictionaryIDFromRef(ref) == dict);
    DCMUniqueID uid = 0, cat = 0, dup = 0;
    printf("add read-only %d\n", (int)add(ref, "cat", "feline", false, &uid));
    printf("write access %d\n", (int)DCMGetDictionaryWriteAccess(ref, 0));
    DCMOpenDictionary(dict, 0, NULL, &other);
    printf("second writer %d\n", (int)DCMGetDictionaryWriteAccess(other, 0));
    printf("add cat %d\n", (int)add(ref, "cat", "feline", false, &cat));
    printf("add catalog %d bobcat %d dog %d\n", (int)add(ref, "catalog", "list", false, &uid), (int)add(ref, "bobcat", "lynx", false, &uid),
           (int)add(ref, "dog", "canine", false, &uid));
    printf("check new %d\n", (int)add(ref, "emu", "bird", true, &uid));
    printf("check existing %d same %d\n", (int)add(ref, "cat", "x", true, &dup), cat && dup == cat);
    dup = 0;
    printf("add existing %d same %d\n", (int)add(ref, "cat", "kitty", false, &dup), cat && dup == cat);
    printf("missing required %d\n", (int)add(ref, "owl", NULL, false, &uid));
    printf("key too long %d\n", (int)add(ref, "abcdefghijklmnopqrstuvwxyz0123456789", "long", false, &uid));
    AERecord stray = meaning("x");
    AEPutKeyPtr(&stray, 'zzzz', typeChar, "?", 1);
    printf("unknown field %d\n", (int)DCMAddRecord(ref, 'word', 3, "yak", false, &stray, &uid));
    AEDisposeDesc(&stray);
    DCMCountRecord(dict, &records);
    printf("count %u\n", (unsigned)records);

    found("exact cat", ref, "cat", kDCMFindMethodExactMatch, 0, 0);
    found("begins cat", ref, "cat", kDCMFindMethodBeginningMatch, 0, 0);
    found("contains cat", ref, "cat", kDCMFindMethodContainsMatch, 0, 0);
    found("ends cat", ref, "cat", kDCMFindMethodEndingMatch, 0, 0);
    found("contains skip 1 max 1", ref, "cat", kDCMFindMethodContainsMatch, 1, 1);
    found("forward trie catalogue", ref, "catalogue", kDCMFindMethodForwardTrie, 0, 0);
    found("backward trie wildcat", ref, "wildcat", kDCMFindMethodBackwardTrie, 0, 0);
    found("exact owl", ref, "owl", kDCMFindMethodExactMatch, 0, 0);
    DCMFoundRecordIterator it = NULL;
    printf("search by an unindexed field %d\n",
           (int)DCMFindRecords(ref, 'mean', 4, "lynx", kDCMFindMethodExactMatch, 0, NULL, 0, 0, &it));

    char key[64];
    ByteCount key_size = 0;
    DCMUniqueID nth = 0;
    err = DCMGetNthRecord(ref, 'word', 2, sizeof(key) - 1, &key_size, key, &nth);
    key[err == noErr ? key_size : 0] = 0;
    printf("second record %d %s same %d\n", (int)err, key, cat && nth == cat);
    ItemCount sequence = 0;
    printf("sequence of cat %d %u\n", (int)DCMGetRecordSequenceNumber(ref, 'word', 3, "cat", cat, &sequence), (unsigned)sequence);
    err = DCMGetNextRecord(ref, 'word', 0, NULL, 0, sizeof(key) - 1, &key_size, key, &nth);
    key[err == noErr ? key_size : 0] = 0;
    printf("first %d %s", (int)err, key);
    err = DCMGetNextRecord(ref, 'word', 3, "cat", cat, sizeof(key) - 1, &key_size, key, &nth);
    key[err == noErr ? key_size : 0] = 0;
    printf(" after cat %d %s", (int)err, key);
    err = DCMGetPrevRecord(ref, 'word', 0, NULL, 0, sizeof(key) - 1, &key_size, key, &nth);
    key[err == noErr ? key_size : 0] = 0;
    DCMUniqueID dog = nth;
    printf(" last %d %s", (int)err, key);
    printf(" after the last %d\n", (int)DCMGetNextRecord(ref, 'word', 3, "dog", dog, sizeof(key) - 1, &key_size, key, &nth));

    DCMFieldTag want[2] = {'mean', 'cnt '};
    AERecord data = {typeNull, NULL};
    err = DCMGetFieldData(ref, 'word', 3, "cat", cat, 2, want, &data);
    char mean[64] = "";
    Size got = 0;
    DescType type = 0;
    if (AEGetKeyPtr(&data, 'mean', typeChar, &type, mean, sizeof(mean) - 1, &got) == noErr) mean[got] = 0;
    SInt16 cnt = -1;
    AEGetKeyPtr(&data, 'cnt ', typeSInt16, &type, &cnt, sizeof(cnt), &got);
    printf("field data %d mean %s count %d\n", (int)err, mean, cnt);
    AEDisposeDesc(&data);
    AERecord change = {typeNull, NULL};
    AECreateList(NULL, 0, true, &change);
    SInt16 five = 5;
    AEPutKeyPtr(&change, 'cnt ', typeSInt16, &five, sizeof(five));
    err = DCMSetFieldData(ref, 'word', 3, "cat", cat, &change);
    AEDisposeDesc(&change);
    DCMGetFieldData(ref, 'word', 3, "cat", cat, 1, want + 1, &data);
    cnt = -1;
    AEGetKeyPtr(&data, 'cnt ', typeSInt16, &type, &cnt, sizeof(cnt), &got);
    AEDisposeDesc(&data);
    printf("set field %d count %d\n", (int)err, cnt);
    printf("delete dog %d again %d\n", (int)DCMDeleteRecord(ref, 'word', 3, "dog", dog), (int)DCMDeleteRecord(ref, 'word', 3, "dog", dog));

    UInt16 prohibit = kDCMProhibitListing, allow = kDCMAllowListing;
    DCMSetDictionaryProperty(dict, pDCMListing, sizeof(prohibit), &prohibit);
    printf("listing prohibited %d\n", (int)DCMFindRecords(ref, 'word', 3, "cat", kDCMFindMethodExactMatch, 0, NULL, 0, 0, &it));
    DCMSetDictionaryProperty(dict, pDCMListing, sizeof(allow), &allow);
    printf("compact %d reorganize %d\n", (int)DCMCompactDictionary(dict, NULL, 0), (int)DCMReorganizeDictionary(dict, 10, NULL, 0));
    printf("release %d other writer %d\n", (int)DCMReleaseDictionaryWriteAccess(ref, true), (int)DCMGetDictionaryWriteAccess(other, 0));
    DCMReleaseDictionaryWriteAccess(other, true);
    printf("unregister while open %d delete while open %d\n", (int)DCMUnregisterDictionary(dict), (int)DCMDeleteDictionary(dict));
    printf("close %d %d closed ref %d\n", (int)DCMCloseDictionary(ref), (int)DCMCloseDictionary(other),
           (int)DCMFindRecords(ref, 'word', 3, "cat", kDCMFindMethodExactMatch, 0, NULL, 0, 0, &it));

    printf("unregister %d", (int)DCMUnregisterDictionary(dict));
    printf(" not registered %d", (int)DCMGetDictionaryIDFromFile(&spec, &again));
    DCMDictionaryID reopened = NULL;
    err = DCMRegisterDictionaryFile(&spec, &reopened);
    printf(" register %d\n", (int)err);
    DCMOpenDictionary(reopened, 0, NULL, &ref);
    DCMCountRecord(reopened, &records);
    printf("kept %u records\n", (unsigned)records);
    found("kept cat", ref, "cat", kDCMFindMethodExactMatch, 0, 0);
    DCMCloseDictionary(ref);

    snprintf(path, sizeof(path), "%s/plain.txt", base);
    f = fopen(path, "w");
    fputs("not a dictionary at all, but long enough to have a header's worth of bytes in it............", f);
    fclose(f);
    FSSpec plain;
    spec_in(base, "plain.txt", &plain);
    printf("not a dictionary %d\n", (int)DCMGetDictionaryIDFromFile(&plain, &again));

    FSSpec derived_spec;
    spec_in(base, "derived.dict", &derived_spec);
    DCMDictionaryID derived = NULL;
    err = DCMDeriveNewDictionary(reopened, &derived_spec, smRoman, false, 10, &derived);
    records = 99;
    DCMCountRecord(derived, &records);
    printf("derived %d records %u\n", (int)err, (unsigned)records);
    AEDesc info = {typeNull, NULL};
    err = DCMGetDictionaryFieldInfo(derived, 'word', &info);
    DCMFieldTag ftag = 0;
    DCMFieldType ftype = 0;
    ByteCount max = 0;
    DCMFieldAttributes attributes = 0;
    DCMFindMethod fm[8];
    ItemCount fm_count = 0;
    err2 = DCMGetFieldTagAndType(&info, &ftag, &ftype);
    DCMGetFieldMaxRecordSize(&info, &max);
    DCMGetFieldAttributes(&info, &attributes);
    DCMGetFieldFindMethods(&info, 8, fm, &fm_count);
    printf("field info %d %d '%.4s' '%.4s' max %u attributes 0x%x methods %u\n", (int)err, (int)err2,
           (char *)&(UInt32){CFSwapInt32HostToBig(ftag)}, (char *)&(UInt32){CFSwapInt32HostToBig(ftype)}, (unsigned)max,
           (unsigned)attributes, (unsigned)fm_count);
    AEDisposeDesc(&info);
    err = DCMGetDictionaryFieldInfo(derived, 'cnt ', &info);
    AEDesc dflt = {typeNull, NULL};
    err2 = DCMGetFieldDefaultData(&info, typeSInt16, &dflt);
    printf("default data %d %d type '%.4s' size %ld\n", (int)err, (int)err2,
           (char *)&(UInt32){CFSwapInt32HostToBig(dflt.descriptorType)}, (long)AEGetDescDataSize(&dflt));
    AEDisposeDesc(&dflt);
    AEDisposeDesc(&info);
    err = DCMGetDictionaryFieldInfo(derived, kDCMAnyFieldTag, &info);
    long all_fields = -1;
    AECountItems(&info, &all_fields);
    printf("all field info %d count %ld\n", (int)err, all_fields);
    AEDisposeDesc(&info);
    err = DCMDeleteDictionary(derived);
    snprintf(path, sizeof(path), "%s/derived.dict", base);
    printf("delete derived %d file gone %d\n", (int)err, access(path, F_OK) != 0);

    char user[1100];
    snprintf(user, sizeof(user), "%s/Library/Dictionaries", home ? home : "/nonexistent");
    FSSpec listed_spec, hidden_spec;
    spec_in(user, "listed.dict", &listed_spec);
    spec_in(user, "hidden.dict", &hidden_spec);
    DCMDictionaryID listed = NULL, hidden = NULL;
    OSStatus l1 = DCMNewDictionary(method, &listed_spec, smRoman, &fields, false, 1, &listed);
    OSStatus l2 = DCMNewDictionary(method, &hidden_spec, smRoman, &fields, true, 1, &hidden);
    DCMDictionaryIterator dicts = NULL;
    err = DCMCreateDictionaryIterator(&dicts);
    int saw_listed = 0, saw_hidden = 0;
    DCMObjectID one = NULL;
    while (dicts && DCMIterateObject(dicts, &one) == noErr) {
        saw_listed |= one == listed;
        saw_hidden |= one == hidden;
    }
    printf("iterator %d %d %d listed %d hidden %d\n", (int)l1, (int)l2, (int)err, saw_listed, saw_hidden);
    printf("reset %d", dicts ? (int)DCMResetObjectIterator(dicts) : -1);
    printf(" again %d\n", dicts ? (int)DCMIterateObject(dicts, &one) : -1);
    if (dicts) DCMDisposeObjectIterator(dicts);
    AEDisposeDesc(&fields);
    AEDisposeDesc(&fallback);
    return 0;
}
