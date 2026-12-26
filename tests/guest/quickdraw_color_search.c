// sdk: 10.6
// Colour tables: inverse tables, search and complement procedures, reserved and protected entries, palettes, masks from colours.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include "qd_check.h"

static int searches, complements;
static pascal Boolean search(RGBColor *rgb, long *position)
{
    ++searches;
    if (rgb->red == 0x1111) {
        *position = 77;
        return true;
    }
    return false;
}
static pascal Boolean complement(RGBColor *rgb)
{
    ++complements;
    rgb->red = 0x2222;
    rgb->green = 0x4444;
    rgb->blue = 0x6666;
    return true;
}

static void colour(const char *label, RGBColor c) { printf("%s %04x %04x %04x", label, c.red, c.green, c.blue); }

int main(void)
{
    GWorldPtr gw = qd_world(32, 32, 8);
    SetGWorld(gw, NULL);
    CTabHandle table = (*GetGWorldPixMap(gw))->pmTable;
    printf("entries %d flags %04x seed is the standard one %d\n", (*table)->ctSize, (unsigned short)(*table)->ctFlags, (*table)->ctSeed == 8);
    for (int k = 0; k < 256; k += 51) {
        RGBColor c;
        Index2Color(k, &c);
        printf("Index2Color %d", k);
        colour(" is", c);
        printf(" back %ld", Color2Index(&c));
        printf(" Entry2Index %ld\n", Entry2Index(k));
    }

    ColorSearchUPP searcher = NewColorSearchUPP(search);
    ColorComplementUPP complementer = NewColorComplementUPP(complement);
    RGBColor special = {0x1111, 0, 0}, plain = {0xFFFF, 0, 0};
    long before = Color2Index(&special);
    AddSearch(searcher);
    long during = Color2Index(&special), other = Color2Index(&plain);
    printf("search procedure: %ld, a colour it declines gives the usual one %d, was called %d\n", during, other == 35 || other == 5, searches > 0);
    DelSearch(searcher);
    int called = searches;
    printf("removed: as before %d not called %d\n", Color2Index(&special) == before, searches == called);
    RGBColor c = {0x8000, 0x4000, 0};
    InvertColor(&c);
    colour("InvertColor", c);
    AddComp(complementer);
    c = (RGBColor){0x8000, 0x4000, 0};
    InvertColor(&c);
    colour(" with a procedure", c);
    DelComp(complementer);
    c = (RGBColor){0x8000, 0x4000, 0};
    InvertColor(&c);
    colour(" removed", c);
    printf(" called %d\n", complements);
    SetClientID(3);
    printf("QDError %d\n", QDError());

    GDHandle device = GetGWorldDevice(gw);
    RGBColor black = {0, 0, 0}, white = {0xFFFF, 0xFFFF, 0xFFFF}, middle = {0, 0, 0};
    printf("GetGray %d", GetGray(device, &black, &(RGBColor){0xFFFF, 0xFFFF, 0xFFFF}));
    middle = white;
    printf(" %d", GetGray(device, &black, &middle));
    printf(" middle near half %d\n", middle.red > 0x6000 && middle.red < 0xA000);
    RGBColor near = {0x0100, 0x0100, 0x0100}, red = {0xFFFF, 0, 0}, pink = {0xFFFF, 0x2000, 0};
    printf("GetGray of black and nearly black %d", GetGray(device, &black, &near));
    colour("", near);
    printf(" red and black %d", GetGray(device, &black, &red));
    colour("", red);
    red = plain;
    printf(" red and pink %d", GetGray(device, &red, &pink));
    colour("", pink);
    printf("\n");
    middle = black;
    printf("GetGray of equal colours %d\n", GetGray(device, &black, &middle));

    ITabHandle inverse = (ITabHandle)NewHandleClear(2 + 4 + 4);
    MakeITable(table, inverse, 4);
    printf("MakeITable error %d resolution %d size %d", QDError(), (*inverse)->iTabRes, (int)GetHandleSize((Handle)inverse) >= 4096 + 6);
    printf(" white %d black %d red %d\n", (*inverse)->iTTable[0xFFF], (*inverse)->iTTable[0], (*inverse)->iTTable[0xF00]);
    MakeITable(table, inverse, 9);
    printf("MakeITable with 9 bits: error %d resolution %d\n", QDError(), (*inverse)->iTabRes);
    MakeITable(table, inverse, 1);
    printf("MakeITable with 1 bit: error %d resolution %d\n", QDError(), (*inverse)->iTabRes);
    DisposeHandle((Handle)inverse);

    ColorSpec specs[2] = {{10, {0x1000, 0x2000, 0x3000}}, {11, {0x4000, 0x5000, 0x6000}}};
    SetEntries(-1, 1, specs);
    printf("SetEntries error %d", QDError());
    Index2Color(10, &c);
    colour(" 10 is", c);
    SetEntries(20, 1, specs);
    Index2Color(21, &c);
    colour(" 21 is", c);
    printf("\n");
    printf("ProtectEntry");
    Boolean flags[] = {true, true, false, true, false, false};
    for (int k = 0; k < 6; ++k) {
        ProtectEntry(20, flags[k]);
        printf(" %d: %d value %04x", flags[k], QDError(), (unsigned short)(*table)->ctTable[20].value);
    }
    printf("\n");
    ProtectEntry(22, true);
    SetEntries(22, 0, specs);
    Index2Color(22, &c);
    printf("SetEntries of a protected entry: %d", QDError());
    colour(" 22 is", c);
    ProtectEntry(22, false);
    printf(" unprotected");
    SetEntries(22, 0, specs);
    Index2Color(22, &c);
    printf(" SetEntries %d", QDError());
    colour(" 22 is", c);
    printf("\nReserveEntry");
    for (int k = 0; k < 6; ++k) {
        ReserveEntry(21, flags[k]);
        printf(" %d: %d value %04x", flags[k], QDError(), (unsigned short)(*table)->ctTable[21].value);
    }
    ReserveEntry(300, true);
    printf(" 300: %d\n", QDError());
    ReserveEntry(24, true);
    Index2Color(24, &c);
    printf("reserved entry: Color2Index %ld for its own colour\n", Color2Index(&c));
    SetClientID(4);
    printf("as another client %ld", Color2Index(&c));
    SetEntries(24, 0, specs);
    printf(" SetEntries %d", QDError());
    ReserveEntry(24, false);
    printf(" ReserveEntry %d", QDError());
    SetClientID(3);
    ReserveEntry(24, false);
    printf(" as the first %d\n", QDError());

    ReqListRec *list = (ReqListRec *)NewPtrClear(sizeof(ReqListRec) + 8);
    CTabHandle saved = (CTabHandle)NewHandleClear(sizeof(ColorTable));
    list->reqLSize = 1;
    list->reqLData[0] = 30;
    list->reqLData[1] = 31;
    SaveEntries(table, saved, list);
    printf("SaveEntries error %d size %d", QDError(), (*saved)->ctSize);
    colour(" second", (*saved)->ctTable[1].rgb);
    (*saved)->ctTable[0].rgb = plain;
    list->reqLData[0] = 32;
    list->reqLData[1] = 33;
    RestoreEntries(saved, table, list);
    Index2Color(33, &c);
    printf(" RestoreEntries error %d", QDError());
    colour(" 33 is", c);
    printf("\n");

    printf("ColorBit");
    ColorBit(2);
    printf(" error %d\n", QDError());
    ColorBit(0);
    Ptr bits = GetMaskTable();
    printf("GetMaskTable %d", bits != NULL);
    if (bits) {
        short *words = (short *)bits;
        printf(" right");
        for (int k = 0; k < 17; k += 4) printf(" %04x", (unsigned short)words[k]);
        printf(" left");
        for (int k = 0; k < 16; k += 5) printf(" %04x", (unsigned short)words[17 + k]);
        printf(" one");
        for (int k = 0; k < 16; k += 5) printf(" %04x", (unsigned short)words[33 + k]);
    }
    printf("\n");
    DisposeGWorld(gw);

    gw = qd_world(16, 8, 32);
    SetGWorld(gw, NULL);
    qd_fill(gw, 0xFFFFFF);
    Rect box = {1, 2, 7, 12};
    FrameRect(&box);
    qd_set(gw, 5, 3, 0xFF0000);
    unsigned char mask[16];
    BitMap maskMap = {(Ptr)mask, 2, {0, 0, 8, 16}};
    Rect all = {0, 0, 8, 16};
    memset(mask, 0x55, sizeof(mask));
    SeedCFill(GetPortBitMapForCopyBits(gw), &maskMap, &all, &all, 4, 4, NULL, 0);
    printf("SeedCFill error %d", QDError());
    for (int y = 0; y < 8; ++y) printf(" %02x%02x", mask[2 * y], mask[2 * y + 1]);
    memset(mask, 0x55, sizeof(mask));
    CalcCMask(GetPortBitMapForCopyBits(gw), &maskMap, &all, &all, &white, NULL, 0);
    printf("\nCalcCMask error %d", QDError());
    for (int y = 0; y < 8; ++y) printf(" %02x%02x", mask[2 * y], mask[2 * y + 1]);
    printf("\n");
    printf("HasDepth 32 %d 16 %d 3 %d\n", HasDepth(GetMainDevice(), 32, 0, 0) != 0, HasDepth(GetMainDevice(), 16, 0, 0) != 0, HasDepth(GetMainDevice(), 3, 0, 0) != 0);
    DisposeGWorld(gw);
    return 0;
}
