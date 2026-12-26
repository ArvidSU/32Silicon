// sdk: 10.6
// QTKit's times and time ranges: scales, sums, comparisons, strings and records, and the strings of its attributes.
#import <Cocoa/Cocoa.h>
#import <QTKit/QTKit.h>
#include <stdio.h>

#define SHOW(name)                                                                       \
    {                                                                                    \
        extern NSString *const name __attribute__((weak_import));                        \
        printf("%s %s\n", #name, &name == NULL ? "is not there" : [name UTF8String]);     \
    }

static const char *text(QTTime t)
{
    static char out[4][80];
    static int n;
    char *p = out[n++ & 3];
    snprintf(p, 80, "%lld/%ld%s", t.timeValue, t.timeScale, t.flags & kQTTimeIsIndefinite ? "!" : "");
    return p;
}

static void range(const char *what, QTTimeRange r)
{
    printf("%s %s + %s\n", what, text(r.time), text(r.duration));
}

static void from(NSString *s)
{
    printf("\"%s\" %s\n", [s UTF8String], text(QTTimeFromString(s)));
}

static void to(QTTime t)
{
    NSTimeInterval seconds = -1;
    TimeRecord r = {{9, 9}, 9, NULL};
    BOOL a = QTGetTimeInterval(t, &seconds), b = QTGetTimeRecord(t, &r);
    QTTime back = QTMakeTimeWithTimeRecord(r);
    printf("%s \"%s\" interval %d %.4f record %d %d.%u/%ld back %s indefinite %d\n", text(t), [QTStringFromTime(t) UTF8String], a, seconds, b,
           (int)r.value.hi, (unsigned)r.value.lo, r.scale, text(back), QTTimeIsIndefinite(t));
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    QTTime a = QTMakeTime(900, 600), b = QTMakeTime(1001, 30000), c = QTMakeTime(-90, 600), big = QTMakeTime(600LL * 86400 * 3 + 7, 600);
    to(a);
    to(b);
    to(c);
    to(big);
    to(QTZeroTime);
    to(QTIndefiniteTime);
    printf("scaled %s %s %s %s\n", text(QTMakeTimeScaled(a, 1000)), text(QTMakeTimeScaled(b, 600)), text(QTMakeTimeScaled(c, 7)),
           text(QTMakeTimeScaled(big, 90000)));
    printf("interval %s %s %s\n", text(QTMakeTimeWithTimeInterval(1.5)), text(QTMakeTimeWithTimeInterval(1.0 / 3)),
           text(QTMakeTimeWithTimeInterval(-2.25)));
    printf("sum %s %s difference %s %s\n", text(QTTimeIncrement(a, b)), text(QTTimeIncrement(b, a)), text(QTTimeDecrement(a, b)),
           text(QTTimeDecrement(b, a)));
    printf("sum with indefinite %s %s\n", text(QTTimeIncrement(a, QTIndefiniteTime)), text(QTTimeDecrement(QTIndefiniteTime, a)));
    printf("compare %d %d %d\n", (int)QTTimeCompare(a, b), (int)QTTimeCompare(QTMakeTime(1, 2), QTMakeTime(300, 600)),
           (int)QTTimeCompare(a, QTIndefiniteTime));
    from(@"0:00:00:01.500/600");
    from(@"1:02:03:04.00/600");
    from(@"0:00:00:01.300/600");
    from(@"00:00:10.0/30");
    from(@"-0:00:00:01.300/600");
    from(@"12");
    from(@"nonsense");
    from(@"");
    QTTimeRange x = QTMakeTimeRange(QTMakeTime(0, 600), QTMakeTime(600, 600)), y = QTMakeTimeRange(QTMakeTime(500, 1000), QTMakeTime(2000, 1000)),
                z = QTMakeTimeRange(QTMakeTime(9000, 600), QTMakeTime(600, 600));
    range("union", QTUnionTimeRange(x, y));
    range("union apart", QTUnionTimeRange(x, z));
    range("intersection", QTIntersectionTimeRange(x, y));
    range("intersection apart", QTIntersectionTimeRange(x, z));
    range("intersection touching", QTIntersectionTimeRange(x, QTMakeTimeRange(QTMakeTime(600, 600), QTMakeTime(5, 600))));
    printf("end %s in %d %d %d equal %d %d\n", text(QTTimeRangeEnd(y)), QTTimeInTimeRange(QTMakeTime(0, 1), x), QTTimeInTimeRange(QTMakeTime(1, 1), x),
           QTTimeInTimeRange(QTMakeTime(1, 2), y), QTEqualTimeRanges(x, x), QTEqualTimeRanges(x, y));
    printf("same in another scale %d\n", QTEqualTimeRanges(x, QTMakeTimeRange(QTMakeTime(0, 1), QTMakeTime(1, 1))));
    printf("range \"%s\"\n", [QTStringFromTimeRange(y) UTF8String]);
    range("range from string", QTTimeRangeFromString(QTStringFromTimeRange(y)));
    range("range from nonsense", QTTimeRangeFromString(@"nonsense"));
    SMPTETime s = {0, 0, 0, kSMPTETimeType30, kSMPTETimeValid, 1, 2, 3, 4};
    printf("smpte \"%s\"\n", [QTStringFromSMPTETime(s) UTF8String]);
    s.mType = kSMPTETimeType30Drop;
    printf("smpte drop \"%s\"\n", [QTStringFromSMPTETime(s) UTF8String]);
    NSValue *v = [NSValue valueWithQTTime:a], *w = [NSValue valueWithQTTimeRange:y];
    printf("values %s", text([v QTTimeValue]));
    range("", [w QTTimeRangeValue]);
    SHOW(QTMovieBalanceDidChangeNotification)
    SHOW(QTMovieBassDidChangeNotification)
    SHOW(QTMovieControllerDidChangeNotification)
    SHOW(QTMovieErrorNotificationParameter)
    SHOW(QTMovieExportFlags)
    SHOW(QTMovieExportName)
    SHOW(QTMovieExportSettingsPresetName)
    SHOW(QTMovieExportSubType)
    SHOW(QTMovieFrameImageForceNoVisualContexts)
    SHOW(QTMoviePrerollCompleteNotification)
    SHOW(QTMovieTrebleDidChangeNotification)
    SHOW(QTMovieVisualBackgroundColorAttribute)
    SHOW(QTMovieVisualDrawsMovieBoxBackgroundColorAttribute)
    SHOW(QTMovieVisualMovieBoxBackgroundColorAttribute)
    SHOW(QTTrackBalanceAttribute)
    SHOW(QTTrackChapterlistAttribute)
    SHOW(QTTrackContentsAttribute)
    SHOW(QTTrackDeinterlaceVideoAttribute)
    SHOW(QTTrackHighQualityVideoAttribute)
    SHOW(QTTrackHrefAttribute)
    SHOW(QTTrackMaskAttribute)
    SHOW(QTTrackMatrixAttribute)
    SHOW(QTTrackNeverPurgeTrackAttribute)
    SHOW(QTTrackOperationColorAttribute)
    SHOW(QTTrackPreloadTrackAttribute)
    SHOW(QTTrackSingleFieldVideoAttribute)
    SHOW(QTTrackSourceDimensionsAttribute)
    SHOW(QTTrackSourcePositionAttribute)
    SHOW(QTTrackTransferModeAttribute)
    [pool release];
    return 0;
}
