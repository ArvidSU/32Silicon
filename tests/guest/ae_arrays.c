// sdk: 10.6
// AEPutArray, AEGetArray and AEGetDescDataRange. The 64-bit host no longer implements the
// array calls (AEGetArray answers paramErr, packed and handle arrays are lost), so the
// expected values come from Inside Macintosh: Interapplication Communication, "AEPutArray"
// and "AEGetArray" (handle arrays hold one handle per item, descriptor and keyword-descriptor
// arrays hold AEDesc and
// AEKeyDesc records, items are added to the end of the list), from Mac OS X 10.7 (the items of
// a data array follow each other without padding) and from the AEDataModel.h
// comment for AEGetDescDataRange ("If the offset plus length is greater than the data of
// the desc, errAEBufferTooSmall is returned"). See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

static void show(const char *label, const AEDesc *d)
{
    Handle h = NULL;
    OSStatus err = AEPrintDescToHandle(d, &h);
    printf("%s %d ", label, (int)err);
    if (!err && h) {
        printf("%.*s", (int)GetHandleSize(h), *h);
        DisposeHandle(h);
    }
    printf("\n");
}

static void code(const char *label, OSType t)
{
    printf("%s '%c%c%c%c'", label, (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
}

int main(void)
{
    SInt16 shorts[3] = {1, 2, 3};
    AEDesc list = {typeNull, NULL}, text = {typeNull, NULL};
    AECreateDesc(typeChar, "text", 4, &text);
    AECreateList(NULL, 0, false, &list);
    AEPutPtr(&list, 0, typeChar, "old", 3);
    printf("put data array %d", (int)AEPutArray(&list, kAEDataArray, (const AEArrayData *)shorts, typeSInt16, 2, 3));
    show("", &list);
    char odd[8] = "abc_def_";
    printf("put odd data array %d", (int)AEPutArray(&list, kAEDataArray, (const AEArrayData *)odd, typeChar, 3, 2));
    show("", &list);
    char packed[7] = "abcdefg";
    printf("put packed array %d", (int)AEPutArray(&list, kAEPackedArray, (const AEArrayData *)packed, typeChar, 3, 2));
    show("", &list);
    AEDisposeDesc(&list);

    AEDesc numbers = {typeNull, NULL};
    AECreateList(NULL, 0, false, &numbers);
    AEPutArray(&numbers, kAEDataArray, (const AEArrayData *)shorts, typeSInt16, 2, 3);
    SInt16 out[8] = {0};
    long count = 0;
    DescType item_type = 0;
    Size item_size = 0;
    printf("get data array %d", (int)AEGetArray(&numbers, kAEDataArray, (AEArrayDataPointer)out, sizeof(out), &item_type,
                                                &item_size, &count));
    code(" type", item_type);
    printf(" size %d count %ld values %d %d %d\n", (int)item_size, count, out[0], out[1], out[2]);
    memset(out, 0, sizeof(out));
    printf("get small %d", (int)AEGetArray(&numbers, kAEDataArray, (AEArrayDataPointer)out, 4, &item_type, &item_size,
                                           &count));
    printf(" count %ld values %d %d %d\n", count, out[0], out[1], out[2]);
    AEPutPtr(&numbers, 0, typeChar, "x", 1);
    printf("get mixed %d\n", (int)AEGetArray(&numbers, kAEDataArray, (AEArrayDataPointer)out, sizeof(out), &item_type,
                                             &item_size, &count));
    AEDisposeDesc(&numbers);

    AEDesc chars = {typeNull, NULL};
    AECreateList(NULL, 0, false, &chars);
    AEPutArray(&chars, kAEPackedArray, (const AEArrayData *)packed, typeChar, 3, 2);
    char pback[8] = {0};
    printf("get packed %d", (int)AEGetArray(&chars, kAEPackedArray, (AEArrayDataPointer)pback, sizeof(pback), &item_type,
                                            &item_size, &count));
    printf(" size %d count %ld %.6s\n", (int)item_size, count, pback);
    char dback[8] = {0};
    printf("get as data %d", (int)AEGetArray(&chars, kAEDataArray, (AEArrayDataPointer)dback, sizeof(dback), &item_type,
                                             &item_size, &count));
    printf(" count %ld %.3s %.3s\n", count, dback, dback + 3);
    AEDisposeDesc(&chars);

    AEDesc descs[2];
    AECreateDesc(typeChar, "one", 3, &descs[0]);
    AECreateDesc(typeSInt32, &(SInt32){77}, 4, &descs[1]);
    AEDesc dlist = {typeNull, NULL};
    AECreateList(NULL, 0, false, &dlist);
    printf("put desc array %d", (int)AEPutArray(&dlist, kAEDescArray, (const AEArrayData *)descs, 0, 0, 2));
    show("", &dlist);
    AEDesc back[4];
    memset(back, 0, sizeof(back));
    printf("get desc array %d", (int)AEGetArray(&dlist, kAEDescArray, (AEArrayDataPointer)back, sizeof(back), &item_type,
                                                &item_size, &count));
    printf(" count %ld", count);
    code(" first", back[0].descriptorType);
    code(" second", back[1].descriptorType);
    show(" copy", &back[1]);
    AEDisposeDesc(&back[0]);
    AEDisposeDesc(&back[1]);
    printf("get desc small %d", (int)AEGetArray(&dlist, kAEDescArray, (AEArrayDataPointer)back, 8, &item_type,
                                                &item_size, &count));
    printf(" count %ld\n", count);
    AEDisposeDesc(&back[0]);

    AEKeyDesc keyed[2] = {{'key1', descs[0]}, {'key2', descs[1]}};
    AEDesc record = {typeNull, NULL};
    AECreateList(NULL, 0, true, &record);
    printf("put key array %d", (int)AEPutArray(&record, kAEKeyDescArray, (const AEArrayData *)keyed, 0, 0, 2));
    show("", &record);
    printf("put key array on list %d\n", (int)AEPutArray(&dlist, kAEKeyDescArray, (const AEArrayData *)keyed, 0, 0, 2));
    AEKeyDesc kback[2];
    memset(kback, 0, sizeof(kback));
    printf("get key array %d", (int)AEGetArray(&record, kAEKeyDescArray, (AEArrayDataPointer)kback, sizeof(kback),
                                               &item_type, &item_size, &count));
    printf(" count %ld", count);
    code(" key", kback[1].descKey);
    code(" type", kback[1].descContent.descriptorType);
    printf("\n");
    AEDisposeDesc(&kback[0].descContent);
    AEDisposeDesc(&kback[1].descContent);
    printf("get key array from list %d\n", (int)AEGetArray(&dlist, kAEKeyDescArray, (AEArrayDataPointer)kback,
                                                           sizeof(kback), &item_type, &item_size, &count));

    Handle handles[2] = {NewHandle(2), NewHandle(3)};
    memcpy(*handles[0], "hi", 2);
    memcpy(*handles[1], "you", 3);
    AEDesc hlist = {typeNull, NULL};
    AECreateList(NULL, 0, false, &hlist);
    printf("put handle array %d", (int)AEPutArray(&hlist, kAEHandleArray, (const AEArrayData *)handles, typeChar, 0, 2));
    show("", &hlist);
    Handle hback[2] = {NULL, NULL};
    printf("get handle array %d count", (int)AEGetArray(&hlist, kAEHandleArray, (AEArrayDataPointer)hback, sizeof(hback),
                                                       &item_type, &item_size, &count));
    printf(" %ld", count);
    code(" type", item_type);
    if (hback[0] && hback[1])
        printf(" %d %.*s %d %.*s", (int)GetHandleSize(hback[0]), (int)GetHandleSize(hback[0]), *hback[0],
               (int)GetHandleSize(hback[1]), (int)GetHandleSize(hback[1]), *hback[1]);
    printf("\n");
    printf("get on data %d\n", (int)AEGetArray(&text, kAEDataArray, (AEArrayDataPointer)out, sizeof(out), &item_type,
                                               &item_size, &count));
    printf("put on data %d\n", (int)AEPutArray(&text, kAEDataArray, (const AEArrayData *)shorts, typeSInt16, 2, 3));
    AEDesc empty = {typeNull, NULL};
    AECreateList(NULL, 0, false, &empty);
    count = 9;
    printf("get empty %d count %ld\n", (int)AEGetArray(&empty, kAEDescArray, (AEArrayDataPointer)back, sizeof(back),
                                                       &item_type, &item_size, &count), count);

    char range[8] = {0};
    AEDesc letters = {typeNull, NULL};
    AECreateDesc('TEXT', "abcdefgh", 8, &letters);
    printf("range %d %.3s\n", (int)AEGetDescDataRange(&letters, range, 2, 3), range);
    printf("range end %d %.2s\n", (int)AEGetDescDataRange(&letters, range, 6, 2), range);
    printf("range past %d\n", (int)AEGetDescDataRange(&letters, range, 6, 3));
    printf("range negative %d\n", (int)AEGetDescDataRange(&letters, range, -1, 2));
    printf("range list %d\n", (int)AEGetDescDataRange(&dlist, range, 0, 1));
    printf("range empty %d\n", (int)AEGetDescDataRange(&letters, range, 8, 0));
    return 0;
}
