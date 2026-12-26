// sdk: 10.6
// The Ink Manager on a Mac with no handwriting recognition (Ink is off): the user's writing
// mode is kInkWriteNowhere, no user phrase is ever in progress (Ink.h: the
// application-originated stream from InkAddStrokeToCurrentPhrase "is completely independent
// of the user-originated data stream"), data that is not a flattened InkText gives NULL
// ("If NULL, the operation was unsuccessful"), and the InkText and InkStroke accessors on
// NULL return zero ("If zero, the operation was unsuccessful or iTextRef was NULL or
// empty") and the caller's buffer. Expected output is from Ink.h; the host SDK has no Ink.h,
// so this test cannot run natively. See docs/bridges/apple-events-ats-carbon.md.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <Carbon/Carbon.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    CFTypeID text = InkTextGetTypeID(), stroke = InkStrokeGetTypeID();
    printf("type ids %d %d\n", text != 0 && stroke != 0, text != stroke);
    printf("user writing mode %u\n", (unsigned)InkUserWritingMode());
    InkSetApplicationWritingMode(kInkWriteInInkAwareAppsOnly);
    InkSetApplicationRecognitionMode(kInkRecognitionText);
    InkSetDrawingMode(kInkDrawInkOnly);
    InkSetPhraseTerminationMode(kInkSourceApplication, kInkTerminationAll);
    InkPoint points[3];
    memset(points, 0, sizeof(points));
    for (int k = 0; k < 3; ++k) {
        points[k].point.x = 10 * k;
        points[k].point.y = 5;
    }
    InkAddStrokeToCurrentPhrase(3, points);
    printf("phrase in progress %d\n", InkIsPhraseInProgress());
    InkTerminateCurrentPhrase(kInkSourceApplication);
    printf("after terminate %d\n", InkIsPhraseInProgress());
    CFDataRef junk = CFDataCreate(NULL, (const UInt8 *)"not ink text at all", 19);
    printf("from junk %d\n", InkTextCreateFromCFData(junk, 0) == NULL);
    CFMutableDataRef out = CFDataCreateMutable(NULL, 0);
    printf("flatten null %d length %d\n", (int)InkTextFlatten(NULL, out, 0), (int)CFDataGetLength(out));
    HIRect r = InkTextBounds(NULL);
    printf("bounds %g %g %g %g\n", (double)r.origin.x, (double)r.origin.y, (double)r.size.width, (double)r.size.height);
    printf("null text %d %d %d %d %d\n", InkTextCopy(NULL) == NULL, (int)InkTextAlternatesCount(NULL),
           InkTextCreateCFString(NULL, 0) == NULL, (int)InkTextGetStrokeCount(NULL), InkTextGetStroke(NULL, 0) == NULL);
    printf("modifiers %u stroke points %d buffer %d\n", (unsigned)InkTextKeyModifiers(NULL), (int)InkStrokeGetPointCount(NULL),
           InkStrokeGetPoints(NULL, points) == points);
    InkTextDraw(NULL, NULL, NULL, kInkTextDrawDefault);
    printf("draw null ok\n");
    return 0;
}
