// sdk: 10.6
// Standard image compression settings turned into the options of a compression session.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

static void copy(ComponentInstance ci, const char *what)
{
    ICMCompressionSessionOptionsRef options = NULL;
    long err = SCCopyCompressionSessionOptions(ci, &options);
    printf("%s: %ld %d", what, err, options != NULL);
    if (options) {
        SInt32 rate = -1;
        CodecQ quality = 0;
        long e1 = ICMCompressionSessionOptionsGetProperty(options, kQTPropertyClass_ICMCompressionSessionOptions, kICMCompressionSessionOptionsPropertyID_Quality, sizeof quality, &quality, NULL);
        long e2 = ICMCompressionSessionOptionsGetProperty(options, kQTPropertyClass_ICMCompressionSessionOptions, kICMCompressionSessionOptionsPropertyID_AverageDataRate, sizeof rate, &rate, NULL);
        printf(" temporal %d reorder %d key %ld", ICMCompressionSessionOptionsGetAllowTemporalCompression(options),
               ICMCompressionSessionOptionsGetAllowFrameReordering(options), (long)ICMCompressionSessionOptionsGetMaxKeyFrameInterval(options));
        printf(" quality %ld %lx rate %ld %ld durations %d", e1, quality, e2, (long)rate, ICMCompressionSessionOptionsGetDurationsNeeded(options));
        ICMCompressionSessionOptionsRelease(options);
    }
    printf("\n");
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    ComponentInstance ci = NULL;
    OpenADefaultComponent(StandardCompressionType, StandardCompressionSubType, &ci);
    copy(ci, "at first");
    SCSpatialSettings first = {1, NULL, 1, 1};
    SCTemporalSettings early = {1, 1, 1};
    printf("spatial at first %ld", (long)SCGetInfo(ci, scSpatialSettingsType, &first));
    printf(" quality %lx", first.spatialQuality);
    printf(" temporal %ld", (long)SCGetInfo(ci, scTemporalSettingsType, &early));
    printf(" quality %lx rate %lx key %ld\n", early.temporalQuality, early.frameRate, early.keyFrameRate);
    static const OSType codecs[] = {kJPEGCodecType, kH264CodecType, kMPEG4VisualCodecType, kAnimationCodecType};
    SInt32 prefs = 0;
    SCGetInfo(ci, scPreferenceFlagsType, &prefs);
    prefs |= scAllowEncodingWithCompressionSession;
    printf("allow sessions %ld\n", (long)SCSetInfo(ci, scPreferenceFlagsType, &prefs));
    copy(ci, "allowed");
    for (int k = 0; k < 4; ++k) {
        SCSpatialSettings s = {codecs[k], NULL, 24, codecHighQuality};
        SCTemporalSettings t = {codecHighQuality, 15 << 16, 10};
        SCDataRateSettings d = {50000, 0, 0, 0};
        printf("%d: spatial %ld", k, (long)SCSetInfo(ci, scSpatialSettingsType, &s));
        printf(" temporal %ld", (long)SCSetInfo(ci, scTemporalSettingsType, &t));
        printf(" data rate %ld\n", (long)SCSetInfo(ci, scDataRateSettingsType, &d));
        copy(ci, "options");
    }
    Boolean reorder = false;
    printf("reorder %ld", (long)SCSetInfo(ci, scVideoAllowFrameReorderingType, &reorder));
    reorder = true;
    printf(" %ld", (long)SCGetInfo(ci, scVideoAllowFrameReorderingType, &reorder));
    printf(" %d\n", reorder);
    copy(ci, "no reordering");
    CloseComponent(ci);
    return 0;
}
