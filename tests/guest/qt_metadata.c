// sdk: 10.6
// The QuickTime metadata API over user data and QuickTime metadata (docs/specs/quicktime-rest.md,
// Phase 6b). Expected results come from documentation only:
// - Movies.h (10.6 SDK), "QUICKTIME METADATA API OVERVIEW" ("QTMetaDataRefs may be associated with the
//   Movie, Track and Media levels"; "To allow unified access across disparate containers, a wildcard
//   storage format can be specified"; "kQTMetaDataKeyFormatCommon indicates one of a set of common
//   keys"), the storage and key format constants, the common key to user data mapping table
//   (kQTMetaDataCommonKeyCopyright -> kUserDataTextCopyright, kQTMetaDataCommonKeyDisplayName ->
//   kUserDataTextFullName), kQTMetaDataPropertyID_OwnerType ("OSType (QT_MOVIE_TYPE, QT_TRACK_TYPE,
//   QT_MEDIA_TYPE), Read"), kQTMetaDataPropertyID_Owner, kQTMetaDataPropertyID_StorageFormats, the
//   kQTMetaDataItemPropertyID_* comments (Value Read, DataType Read/Write, StorageFormat Read, Key
//   Read/Write, KeyFormat Read/Write, Locale "C-string, Read/Write"), the well-known data types.
// - MoviesFormat.h: QT_MOVIE_TYPE 'moov', QT_TRACK_TYPE 'trak', QT_MEDIA_TYPE 'mdia'.
// - QuickTimeErrors.h: kQTMetaDataInvalidItemErr -2174, kQTMetaDataInvalidStorageFormatErr -2175,
//   kQTMetaDataInvalidKeyFormatErr -2176, kQTMetaDataNoMoreItemsErr -2177, kQTPropertyReadOnlyErr -2191.
// - Apple sample code QTMetaData (DumpMetaData.c, MetaDataUtils.c): iteration starts from
//   kQTMetaDataItemUninitialized and continues while QTMetaDataGetNextItem returns noErr; a NULL key
//   with size 0 counts every item of a storage and key format; four-character keys are returned
//   in native byte order.
// - QuickTime File Format Specification, "Metadata atoms and types" and "QuickTime metadata keys":
//   com.apple.quicktime.director is an 'mdta' key with a UTF-8 value (type 1); metadata is stored in
//   'meta' atoms in 'moov', 'trak' or 'mdia'.
// - Decisions in docs/specs/quicktime-rest.md: user data text items are Mac-encoded text (type 3);
//   kQTMetaDataCommonKeyDirector maps to com.apple.quicktime.director; QTMetaDataGetBytes is the
//   'meta' atom of the QuickTime-format items.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static const char *DIRECTOR = "com.apple.quicktime.director";

static ItemCount count(QTMetaDataRef md, OSType storage, OSType keyFormat, const void *key, ByteCount keySize)
{
    ItemCount n = 99;
    OSStatus err = QTMetaDataGetItemCountWithKey(md, storage, keyFormat, key, keySize, &n);
    return err ? (ItemCount)(1000 - err) : n;
}

static void value(const char *label, QTMetaDataRef md, QTMetaDataItem item)
{
    char buffer[64];
    memset(buffer, 0, sizeof(buffer));
    ByteCount actual = 0;
    OSStatus err = QTMetaDataGetItemValue(md, item, (UInt8 *)buffer, sizeof(buffer) - 1, &actual);
    printf("%s value err %ld size %lu \"%s\"\n", label, (long)err, (unsigned long)actual, err ? "" : buffer);
}

static UInt32 item_u32(QTMetaDataRef md, QTMetaDataItem item, QTPropertyID id)
{
    UInt32 v = 0;
    ByteCount used = 0;
    OSStatus err = QTMetaDataGetItemProperty(md, item, kPropertyClass_MetaDataItem, id, sizeof(v), &v, &used);
    return err ? (UInt32)err : v;
}

static void print_type(const char *label, UInt32 t)
{
    printf("%s %c%c%c%c", label, (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
}

static Movie video_movie(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 2 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 600, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = 2;
    (*d)->height = 2;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    Handle frame = NewHandleClear(16);
    BeginMediaEdits(media);
    AddMediaSample(media, frame, 0, 16, 600, (SampleDescriptionHandle)d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    return movie;
}

int main(void)
{
    EnterMovies();
    Movie movie = video_movie();
    UserData ud = GetMovieUserData(movie);
    Handle text = NewHandle(4);
    memcpy(*text, "Acme", 4);
    AddUserDataText(ud, text, kUserDataTextCopyright, 1, 0);

    QTMetaDataRef md = NULL;
    OSStatus err = QTCopyMovieMetaData(movie, &md);
    printf("copy movie metadata err %ld ref %d\n", (long)err, md != NULL);
    if (!md) {
        printf("done\n");
        return 0;
    }
    OSType cprt = kQTMetaDataCommonKeyCopyright, dtor = kQTMetaDataCommonKeyDirector;
    OSType udcpy = kUserDataTextCopyright, udnam = kUserDataTextFullName;
    printf("user data items %lu common copyright %lu any %lu\n",
           (unsigned long)count(md, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData, NULL, 0),
           (unsigned long)count(md, kQTMetaDataStorageFormatWildcard, kQTMetaDataKeyFormatCommon, &cprt, 4),
           (unsigned long)count(md, kQTMetaDataStorageFormatWildcard, kQTMetaDataKeyFormatWildcard, NULL, 0));

    QTMetaDataItem item = kQTMetaDataItemUninitialized;
    err = QTMetaDataGetNextItem(md, kQTMetaDataStorageFormatWildcard, kQTMetaDataItemUninitialized,
                                kQTMetaDataKeyFormatCommon, (const UInt8 *)&cprt, 4, &item);
    printf("find copyright err %ld\n", (long)err);
    value("copyright", md, item);
    print_type("storage", item_u32(md, item, kQTMetaDataItemPropertyID_StorageFormat));
    print_type(" key format", item_u32(md, item, kQTMetaDataItemPropertyID_KeyFormat));
    printf(" key %lx type %lu\n", (unsigned long)item_u32(md, item, kQTMetaDataItemPropertyID_Key),
           (unsigned long)item_u32(md, item, kQTMetaDataItemPropertyID_DataType));
    QTMetaDataItem next = 77;
    err = QTMetaDataGetNextItem(md, kQTMetaDataStorageFormatWildcard, item, kQTMetaDataKeyFormatCommon,
                                (const UInt8 *)&cprt, 4, &next);
    printf("after last err %ld\n", (long)err);

    QTMetaDataItem director = kQTMetaDataItemUninitialized;
    err = QTMetaDataAddItem(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatQuickTime,
                            (const UInt8 *)DIRECTOR, strlen(DIRECTOR), (const UInt8 *)"Jane", 4, kQTMetaDataTypeUTF8,
                            &director);
    printf("add director err %ld item %d\n", (long)err, director != kQTMetaDataItemUninitialized);
    printf("quicktime items %lu common director %lu any %lu\n",
           (unsigned long)count(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatQuickTime, NULL, 0),
           (unsigned long)count(md, kQTMetaDataStorageFormatWildcard, kQTMetaDataKeyFormatCommon, &dtor, 4),
           (unsigned long)count(md, kQTMetaDataStorageFormatWildcard, kQTMetaDataKeyFormatWildcard, NULL, 0));
    char key[64];
    memset(key, 0, sizeof(key));
    ByteCount used = 0;
    err = QTMetaDataGetItemProperty(md, director, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_Key,
                                    sizeof(key) - 1, key, &used);
    printf("director key err %ld size %lu \"%s\"", (long)err, (unsigned long)used, key);
    print_type(" storage", item_u32(md, director, kQTMetaDataItemPropertyID_StorageFormat));
    print_type(" key format", item_u32(md, director, kQTMetaDataItemPropertyID_KeyFormat));
    printf(" type %lu\n", (unsigned long)item_u32(md, director, kQTMetaDataItemPropertyID_DataType));
    err = QTMetaDataSetItem(md, director, (UInt8 *)"Joan", 4, kQTMetaDataTypeUTF8);
    printf("set item err %ld\n", (long)err);
    value("director", md, director);
    err = QTMetaDataSetItemProperty(md, director, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_Locale, 6,
                                    "en_US");
    char locale[16];
    memset(locale, 0, sizeof(locale));
    OSStatus g = QTMetaDataGetItemProperty(md, director, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_Locale,
                                           sizeof(locale) - 1, locale, &used);
    printf("locale set %ld get %ld \"%s\"\n", (long)err, (long)g, locale);
    QTPropertyValueType type = 0;
    ByteCount size = 0;
    UInt32 flags = 0;
    err = QTMetaDataGetItemPropertyInfo(md, director, kPropertyClass_MetaDataItem, kQTMetaDataItemPropertyID_Value,
                                        &type, &size, &flags);
    printf("value info err %ld size %lu can get %d can set %d\n", (long)err, (unsigned long)size,
           (flags & kComponentPropertyFlagCanGetNow) != 0, (flags & kComponentPropertyFlagCanSetNow) != 0);

    QTMetaDataItem name = kQTMetaDataItemUninitialized;
    err = QTMetaDataAddItem(md, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData, (const UInt8 *)&udnam,
                            4, (const UInt8 *)"Clip", 4, kQTMetaDataTypeMacEncodedText, &name);
    Handle back = NewHandle(0);
    OSErr ue = GetUserDataText(ud, back, kUserDataTextFullName, 1, 0);
    printf("add name err %ld user data text err %d size %ld \"%.*s\"\n", (long)err, ue, GetHandleSize(back),
           (int)GetHandleSize(back), *back);

    printf("bad storage %ld bad key format %ld\n",
           (long)QTMetaDataAddItem(md, 'zzzz', kQTMetaDataKeyFormatQuickTime, (const UInt8 *)DIRECTOR, strlen(DIRECTOR),
                                   (const UInt8 *)"x", 1, kQTMetaDataTypeUTF8, NULL),
           (long)QTMetaDataAddItem(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatUserData,
                                   (const UInt8 *)&udnam, 4, (const UInt8 *)"x", 1, kQTMetaDataTypeUTF8, NULL));

    OSType owner_type = 0;
    Movie owner = NULL;
    OSStatus o1 = QTMetaDataGetProperty(md, kPropertyClass_MetaData, kQTMetaDataPropertyID_OwnerType,
                                        sizeof(owner_type), &owner_type, &used);
    OSStatus o2 = QTMetaDataGetProperty(md, kPropertyClass_MetaData, kQTMetaDataPropertyID_Owner, sizeof(owner),
                                        &owner, &used);
    printf("owner err %ld %ld", (long)o1, (long)o2);
    print_type(" type", owner_type);
    printf(" is movie %d\n", owner == movie);
    printf("set owner type %ld\n", (long)QTMetaDataSetProperty(md, kPropertyClass_MetaData,
                                                               kQTMetaDataPropertyID_OwnerType, 4, &owner_type));
    err = QTMetaDataGetPropertyInfo(md, kPropertyClass_MetaData, kQTMetaDataPropertyID_StorageFormats, &type, &size,
                                    &flags);
    OSType formats[8];
    memset(formats, 0, sizeof(formats));
    int has_udta = 0, has_mdta = 0;
    if (!err && size <= sizeof(formats) &&
        !QTMetaDataGetProperty(md, kPropertyClass_MetaData, kQTMetaDataPropertyID_StorageFormats, size, formats, &used)) {
        for (unsigned k = 0; k < size / 4; ++k) {
            has_udta |= formats[k] == kQTMetaDataStorageFormatUserData;
            has_mdta |= formats[k] == kQTMetaDataStorageFormatQuickTime;
        }
    }
    printf("storage formats err %ld user data %d quicktime %d\n", (long)err, has_udta, has_mdta);

    ByteCount needed = 0;
    err = QTMetaDataGetBytes(md, 0, NULL, &needed);
    printf("bytes size err %ld nonzero %d\n", (long)err, needed > 0);
    if (!err && needed) {
        UInt8 *bytes = malloc(needed);
        ByteCount again = 0;
        err = QTMetaDataGetBytes(md, needed, bytes, &again);
        printf("bytes err %ld same size %d meta atom %d\n", (long)err, again == needed, needed >= 8 && !memcmp(bytes + 4, "meta", 4));
        QTMetaDataRef copy = NULL;
        err = QTMetaDataCreateFromBuffer(bytes, needed, &copy);
        printf("from buffer err %ld quicktime items %lu\n", (long)err,
               (unsigned long)count(copy, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatQuickTime, NULL, 0));
        if (copy) QTMetaDataRelease(copy);
        free(bytes);
    }

    Handle flat = NewHandle(0);
    err = PutMovieIntoHandle(movie, flat);
    Movie reopened = NULL;
    OSErr ne = NewMovieFromHandle(&reopened, flat, newMovieActive, NULL);
    QTMetaDataRef md2 = NULL;
    OSStatus ce = reopened ? QTCopyMovieMetaData(reopened, &md2) : -1;
    printf("saved err %ld reopened %d metadata %ld\n", (long)err, ne, (long)ce);
    if (md2) {
        printf("reopened quicktime items %lu user data items %lu\n",
               (unsigned long)count(md2, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatQuickTime, NULL, 0),
               (unsigned long)count(md2, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData, NULL, 0));
        QTMetaDataItem it = kQTMetaDataItemUninitialized;
        QTMetaDataGetNextItem(md2, kQTMetaDataStorageFormatQuickTime, kQTMetaDataItemUninitialized,
                              kQTMetaDataKeyFormatQuickTime, (const UInt8 *)DIRECTOR, strlen(DIRECTOR), &it);
        value("reopened director", md2, it);
        QTMetaDataRelease(md2);
    }

    err = QTMetaDataRemoveItem(md, director);
    printf("remove err %ld quicktime items %lu again %ld value after remove %ld\n", (long)err,
           (unsigned long)count(md, kQTMetaDataStorageFormatQuickTime, kQTMetaDataKeyFormatQuickTime, NULL, 0),
           (long)QTMetaDataRemoveItem(md, director),
           (long)QTMetaDataGetItemValue(md, director, (UInt8 *)key, sizeof(key), &used));
    err = QTMetaDataRemoveItemsWithKey(md, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData,
                                       (const UInt8 *)&udcpy, 4);
    printf("remove copyright err %ld user data items %lu user data copyright %ld\n", (long)err,
           (unsigned long)count(md, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData, NULL, 0),
           (long)CountUserDataType(ud, kUserDataTextCopyright));
    printf("retain same %d\n", QTMetaDataRetain(md) == md);
    QTMetaDataRelease(md);
    QTMetaDataRelease(md);

    Track track = GetMovieIndTrack(movie, 1);
    QTMetaDataRef tmd = NULL, mmd = NULL;
    OSStatus te = QTCopyTrackMetaData(track, &tmd);
    OSStatus me = QTCopyMediaMetaData(GetTrackMedia(track), &mmd);
    printf("track metadata err %ld media metadata err %ld\n", (long)te, (long)me);
    if (tmd) {
        err = QTMetaDataAddItem(tmd, kQTMetaDataStorageFormatUserData, kQTMetaDataKeyFormatUserData,
                                (const UInt8 *)&udnam, 4, (const UInt8 *)"Video", 5, kQTMetaDataTypeMacEncodedText, NULL);
        printf("track name err %ld track user data count %ld\n", (long)err,
               (long)CountUserDataType(GetTrackUserData(track), kUserDataTextFullName));
        owner_type = 0;
        QTMetaDataGetProperty(tmd, kPropertyClass_MetaData, kQTMetaDataPropertyID_OwnerType, 4, &owner_type, &used);
        print_type("track owner", owner_type);
        printf("\n");
        QTMetaDataRelease(tmd);
    }
    if (mmd) {
        owner_type = 0;
        QTMetaDataGetProperty(mmd, kPropertyClass_MetaData, kQTMetaDataPropertyID_OwnerType, 4, &owner_type, &used);
        print_type("media owner", owner_type);
        printf("\n");
        QTMetaDataRelease(mmd);
    }
    DisposeMovie(movie);
    printf("done\n");
    return 0;
}
