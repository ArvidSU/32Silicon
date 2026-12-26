// sdk: 10.6
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#define NO_BLOCKMOVE_INLINE 1
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>
#undef Endian64_Swap
#undef S64Absolute

extern UInt64 Endian64_Swap(UInt64 value);
extern SInt64 S64Absolute(SInt64 value);
extern OSErr PBGetVInfoSync(ParmBlkPtr block);
extern OSErr Eject(ConstStr63Param name, short volume);

int main(void)
{
    char text[] = "0123456789";
    BlockMoveUncached(text, text + 2, 5);
    printf("%s", text);
    BlockMoveDataUncached(text + 2, text, 5);
    printf(" %s", text);
    BlockMoveUncached("xy", text, 0);
    BlockMoveUncached("xy", text, -1);
    BlockZeroUncached(text + 4, 1);
    BlockZeroUncached(text, -1);
    printf(" %s %s\n", text, text + 5);
    printf("swapped %llx\n", Endian64_Swap(0x0102030405060708ull));
    printf("absolute %lld %lld %llx\n", S64Absolute(-5), S64Absolute(7), S64Absolute(-0x7fffffffffffffffll - 1));

    struct {
        ParamBlockRec block;
        UInt32 after;
    } flat;
    HParamBlockRec whole;
    Str255 name = {0}, other = {0};
    memset(&flat, 0, sizeof(flat));
    memset(&whole, 0, sizeof(whole));
    flat.after = 0x12345678;
    flat.block.volumeParam.ioNamePtr = name;
    flat.block.volumeParam.ioVolIndex = 1;
    whole.volumeParam.ioNamePtr = other;
    whole.volumeParam.ioVolIndex = 1;
    printf("volume %d %d", PBGetVInfoSync(&flat.block), PBHGetVInfoSync(&whole));
    printf(" name %d reference %d blocks %d size %d after %x\n", !memcmp(name, other, name[0] + 1), flat.block.volumeParam.ioVRefNum == whole.volumeParam.ioVRefNum,
           flat.block.volumeParam.ioVNmAlBlks == whole.volumeParam.ioVNmAlBlks, flat.block.volumeParam.ioVAlBlkSiz == whole.volumeParam.ioVAlBlkSiz, (unsigned)flat.after);
    flat.block.volumeParam.ioVolIndex = 500;
    printf("no such volume %d %d\n", PBGetVInfoSync(&flat.block), Eject((ConstStr63Param) "\010no such:", 0));
    return 0;
}
