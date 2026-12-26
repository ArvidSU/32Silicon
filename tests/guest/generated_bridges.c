#include <ApplicationServices/ApplicationServices.h>
#include <CommonCrypto/CommonDigest.h>
#include <CoreText/CoreText.h>
#include <stdio.h>

static void hex(const char *label, const unsigned char *bytes, unsigned length)
{
    printf("%s ", label);
    for (unsigned k = 0; k < length; ++k) printf("%02x", bytes[k]);
    printf("\n");
}

int main(void)
{
    CFStringRef text = CFSTR("hello generated");
    CFAttributedStringRef attributed = CFAttributedStringCreate(NULL, text, NULL);
    printf("attributed length %ld, same text %d\n", (long)CFAttributedStringGetLength(attributed),
           CFStringCompare(CFAttributedStringGetString(attributed), text, 0) == kCFCompareEqualTo);
    CFRelease(attributed);

    CGMutablePathRef path = CGPathCreateMutable();
    printf("empty %d\n", CGPathIsEmpty(path));
    CGPathAddRect(path, NULL, CGRectMake(10, 20, 30, 40));
    CGAffineTransform shift = CGAffineTransformMakeTranslation(100, 0);
    CGPathMoveToPoint(path, &shift, 1.5, 2.5);
    CGPathAddLineToPoint(path, NULL, 5, 6);
    CGPoint current = CGPathGetCurrentPoint(path);
    CGRect box = CGPathGetBoundingBox(path);
    printf("empty %d, current %.1f %.1f\n", CGPathIsEmpty(path), current.x, current.y);
    printf("box %.1f %.1f %.1f %.1f\n", box.origin.x, box.origin.y, box.size.width, box.size.height);
    printf("contains %d %d\n", CGPathContainsPoint(path, NULL, CGPointMake(15, 25), false),
           CGPathContainsPoint(path, NULL, CGPointMake(500, 500), false));
    CGPathRelease(path);

    CTFontRef font = CTFontCreateWithName(CFSTR("Helvetica"), 24, NULL);
    CGFloat height = CTFontGetXHeight(font);
    printf("x-height positive %d, below size %d\n", height > 0, height < 24);
    CFRelease(font);

    unsigned char md5[CC_MD5_DIGEST_LENGTH];
    printf("md5 returns its output %d\n", CC_MD5("abc", 3, md5) == md5);
    hex("md5", md5, sizeof(md5));
    CC_SHA256_CTX sha;
    unsigned char sha256[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256_Init(&sha);
    CC_SHA256_Update(&sha, "a", 1);
    CC_SHA256_Update(&sha, "bc", 2);
    CC_SHA256_Final(sha256, &sha);
    hex("sha256", sha256, sizeof(sha256));
    return 0;
}
