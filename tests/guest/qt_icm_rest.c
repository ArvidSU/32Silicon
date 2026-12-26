// sdk: 10.6
// The rest of the Image Compression Manager (docs/specs/quicktime-rest.md, Phase 7). Expected results
// come from documentation only:
// - ImageCompression.h (10.6 SDK): the ICM session, options and frame options property IDs with their
//   types and Read/Read-Write markings and defaults (MaxFrameDelayCount "kICMUnlimitedFrameDelayCount",
//   Depth k24RGBPixelFormat, Quality codecNormalQuality, ExtraAspectRatioStretchFactor "Default fixed1",
//   MaxDataRateLimits "Currently 2", DisplayOrderRequired default true, Accuracy codecNormalQuality),
//   ICMCompressionSessionSupportsMultiPassEncoding ("*firstPassModeFlagsOut will be set to
//   kICMCompressionPassMode_OutputEncodedFrames"), the ICMMultiPassStorage functions ("set to -1 if no
//   time stamp is found", "If data is NULL, the data for that timestamp is deleted", "set to NULL if no
//   value is at that time stamp"), QTComponentPropertyListenerCollection* ("If the filter function
//   return false, the listener proc will not be called"), ICMPixelFormatInfo and the
//   kICMPixelFormat* flags, the field flags, kComponentPropertyFlag*.
// - Image Compression Manager / Compression and Decompression Reference (QuickTime API Reference):
//   UnsignedFixMulDiv ("multiplied by ... and divided by ..."), QTGetPixelFormatDepthForImageDescription
//   ("for any pixel format with an alpha channel, 32; for grayscale pixel formats of 8 or more bits per
//   pixel, 40; for color quantized to 5 or 6 bits per component, 16; for all other color pixel formats,
//   24"), ICMGetPixelFormatInfo ("Returns cDepthErr if the pixel format is not valid"),
//   ICMSetPixelFormatInfo ("Returns paramErr if the format is already defined"), NewImageGWorld ("a
//   32-bit-deep graphics world if the depth ... is 24"), GetCompressedPixMapInfo ("If you pass a normal,
//   non-encoded pixel map, GetCompressedPixMapInfo returns a paramErr"), GetSimilarity ("0 (completely
//   different) to 1.0 (identical)"), TrimImage ("adjusts the rectangle values so that they refer to
//   the same rectangle in the result image"), MakeThumbnailFromPicture ("creates an 80-by-80 pixel
//   thumbnail picture"), DataRateParams, CodecManagerVersion ("formatted in the same way as" Gestalt
//   'icmp'), QuadToQuadMatrix and Q&A QA1227 (point order, Fract third column), ImageFieldSequence-
//   ExtractCombine, ImageTranscodeSequenceBegin (cantFindHandler when no transcoder; "It is safe to
//   pass a value of 0" to ImageTranscodeSequenceEnd), GetDSequenceScreenBuffer ("If the decompressor
//   has not allocated a buffer, the function returns an error result code"), Get/SetDSequence-
//   NonScheduledDisplayTime and Direction.
// - QuickTimeErrors.h / MacErrors.h: kQTPropertyNotSupportedErr -2195, kQTPropertyReadOnlyErr -2191,
//   kQTPropertyBadValueSizeErr -2184, cDepthErr -157, paramErr -50, cantFindHandler -2003.
// - Decisions in docs/specs/quicktime-rest.md: the wide and fixed-point arithmetic (undocumented beyond
//   its signatures), the even field as rows 0, 2, ..., QTGetFileNameExtension, the error values chosen
//   for degenerate quadrilaterals and unknown sequence selectors.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>

static long long W(const wide *w) { return ((long long)w->hi << 32) | w->lo; }
static wide mk(long long v)
{
    wide w;
    w.hi = (SInt32)(v >> 32);
    w.lo = (UInt32)v;
    return w;
}

static void arithmetic(void)
{
    wide a = mk(0xFFFFFFFFLL), b = mk(1);
    CompAdd(&b, &a);
    printf("add %llx\n", W(&a));
    wide c = mk(10), d = mk(3);
    CompSub(&d, &c);
    printf("sub %lld\n", W(&c));
    CompNeg(&c);
    printf("neg %lld\n", W(&c));
    wide s = mk(3);
    CompShift(&s, 4);
    long long left = W(&s);
    CompShift(&s, -2);
    printf("shift left %lld right %lld\n", left, W(&s));
    wide m;
    CompMul(0x40000000, 4, &m);
    long long big = W(&m);
    CompMul(-3, 5, &m);
    printf("mul %llx %lld\n", big, W(&m));
    wide n = mk(0x100000000LL);
    long rem = 99;
    long q = CompDiv(&n, 16, &rem);
    wide n2 = mk(-7);
    long rem2 = 99;
    long q2 = CompDiv(&n2, 2, &rem2);
    printf("div %lx rem %ld; %ld rem %ld\n", q, rem, q2, rem2);
    wide f = mk(6), fo;
    CompFixMul(&f, 0x8000, &fo);
    printf("fixmul %lld\n", W(&fo));
    wide r1 = mk(11), r2 = mk(11);
    long trem = 99;
    CompMulDiv(&r1, 1, 4);
    CompMulDivTrunc(&r2, 1, 4, &trem);
    printf("muldiv %lld trunc %lld rem %ld\n", W(&r1), W(&r2), trem);
    wide five = mk(5), seven = mk(7), three = mk(3), minus5 = mk(-5);
    printf("compare %ld %ld %ld\n", CompCompare(&five, &minus5), CompCompare(&seven, &minus5),
           CompCompare(&three, &minus5));
    wide sq = mk(0x100000000LL), sq2 = mk(17);
    printf("sqrt %lx %lu\n", (unsigned long)CompSquareRoot(&sq), (unsigned long)CompSquareRoot(&sq2));
    printf("fixmuldiv %lx unsigned %lx\n", (unsigned long)FixMulDiv(0x30000, 0x20000, 0x40000),
           (unsigned long)UnsignedFixMulDiv((Fixed)0xC0000000, 0x10000, 0x20000));
    Fixed e1 = FixExp2(0x10000), e0 = FixExp2(0), l4 = FixLog2(0x40000), l1 = FixLog2(0x10000),
          p = FixPow(0x20000, 0x30000);
    printf("exp2 %d %d log2 %d %d pow %d\n", abs(e1 - 0x20000) <= 2, abs(e0 - 0x10000) <= 2, abs(l4 - 0x20000) <= 2,
           abs(l1) <= 2, abs(p - 0x80000) <= 8);
    Fract cosine = 99;
    Fract sine = FracSinCos(90 << 16, &cosine);
    printf("sincos 90: sine %d cosine %d\n", abs(sine - 0x40000000) <= 4, abs(cosine) <= 4);
}

static pascal OSStatus encoded(void *refcon, ICMCompressionSessionRef session, OSStatus err, ICMEncodedFrameRef frame,
                               void *reserved)
{
    return noErr;
}

static pascal void tracked(void *refcon, OSStatus result, ICMDecompressionTrackingFlags flags, CVPixelBufferRef pixels,
                           TimeValue64 time, TimeValue64 duration, ICMValidTimeFlags valid, void *reserved, void *source)
{
    printf("tracking result %ld flags %lx pixels %d valid %lx source %ld\n", (long)result, (unsigned long)flags,
           pixels != NULL, (unsigned long)valid, (long)source);
}

static OSStatus opt_u32(ICMCompressionSessionOptionsRef o, ComponentPropertyID id, UInt32 *v)
{
    ByteCount used = 0;
    return ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions, id, 4, v, &used);
}

static void properties(void)
{
    ICMCompressionSessionOptionsRef o = NULL;
    ICMCompressionSessionOptionsCreate(NULL, &o);
    UInt32 v = 0;
    SInt32 delay = 0;
    ByteCount used = 0;
    OSStatus e1 = opt_u32(o, kICMCompressionSessionOptionsPropertyID_Quality, &v);
    printf("default quality err %ld %lx\n", (long)e1, (unsigned long)v);
    ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                            kICMCompressionSessionOptionsPropertyID_MaxFrameDelayCount, 4, &delay, &used);
    UInt32 depth = 0, maxlimits = 0, count = 9;
    Fixed stretch = 0;
    opt_u32(o, kICMCompressionSessionOptionsPropertyID_Depth, &depth);
    opt_u32(o, kICMCompressionSessionOptionsPropertyID_MaxDataRateLimits, &maxlimits);
    opt_u32(o, kICMCompressionSessionOptionsPropertyID_DataRateLimitCount, &count);
    ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                            kICMCompressionSessionOptionsPropertyID_ExtraAspectRatioStretchFactor, 4,
                                            &stretch, &used);
    printf("defaults: delay %ld depth %lu max limits %lu limit count %lu stretch %lx\n", (long)delay,
           (unsigned long)depth, (unsigned long)maxlimits, (unsigned long)count, (unsigned long)stretch);
    UInt32 q = 0x300;
    OSStatus e2 = ICMCompressionSessionOptionsSetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                                          kICMCompressionSessionOptionsPropertyID_Quality, 4, &q);
    v = 0;
    opt_u32(o, kICMCompressionSessionOptionsPropertyID_Quality, &v);
    ICMCompressionSessionOptionsSetAllowTemporalCompression(o, true);
    Boolean temporal = 0;
    ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                            kICMCompressionSessionOptionsPropertyID_AllowTemporalCompression, 1,
                                            &temporal, &used);
    printf("set quality err %ld now %lx temporal %d used %lu\n", (long)e2, (unsigned long)v, temporal,
           (unsigned long)used);
    QTPropertyValueType type = 0;
    ByteCount size = 0;
    UInt32 flags = 0;
    OSStatus e3 = ICMCompressionSessionOptionsGetPropertyInfo(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                                              kICMCompressionSessionOptionsPropertyID_Quality, &type,
                                                              &size, &flags);
    printf("quality info err %ld size %lu get %d set %d\n", (long)e3, (unsigned long)size,
           (flags & kComponentPropertyFlagCanGetNow) != 0, (flags & kComponentPropertyFlagCanSetNow) != 0);
    UInt8 small = 0;
    printf("read-only %ld small %ld unknown %ld wrong class %ld\n",
           (long)ICMCompressionSessionOptionsSetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                                         kICMCompressionSessionOptionsPropertyID_MaxDataRateLimits, 4, &q),
           (long)ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSessionOptions,
                                                         kICMCompressionSessionOptionsPropertyID_Quality, 1, &small, &used),
           (long)opt_u32(o, 'zzzz', &v),
           (long)ICMCompressionSessionOptionsGetProperty(o, kQTPropertyClass_ICMCompressionSession,
                                                         kICMCompressionSessionOptionsPropertyID_Quality, 4, &v, &used));

    ICMCompressionSessionRef cs = NULL;
    ICMEncodedFrameOutputRecord output = {encoded, NULL, NULL};
    OSStatus e5 = ICMCompressionSessionCreate(NULL, 4, 4, kRawCodecType, 600, o, NULL, &output, &cs);
    TimeScale ts = 0;
    CVPixelBufferPoolRef pool = NULL;
    ICMCompressionSessionGetProperty(cs, kQTPropertyClass_ICMCompressionSession, kICMCompressionSessionPropertyID_TimeScale,
                                     sizeof(ts), &ts, &used);
    OSStatus e6 = ICMCompressionSessionGetProperty(cs, kQTPropertyClass_ICMCompressionSession,
                                                   kICMCompressionSessionPropertyID_PixelBufferPool, sizeof(pool), &pool,
                                                   &used);
    printf("session err %ld time scale %ld pool err %ld pool %d same %d\n", (long)e5, (long)ts, (long)e6, pool != NULL,
           pool == ICMCompressionSessionGetPixelBufferPool(cs));
    printf("session set read-only %ld\n",
           (long)ICMCompressionSessionSetProperty(cs, kQTPropertyClass_ICMCompressionSession,
                                                  kICMCompressionSessionPropertyID_TimeScale, sizeof(ts), &ts));
    ICMCompressionFrameOptionsRef fo = NULL;
    printf("frame options without a session %ld\n", (long)ICMCompressionFrameOptionsCreate(NULL, NULL, &fo));
    ICMCompressionFrameOptionsCreate(NULL, cs, &fo);
    Boolean yes = true, key = 0;
    OSStatus e4 = ICMCompressionFrameOptionsSetProperty(fo, kQTPropertyClass_ICMCompressionFrameOptions,
                                                        kICMCompressionFrameOptionsPropertyID_ForceKeyFrame, 1, &yes);
    ICMCompressionFrameOptionsGetProperty(fo, kQTPropertyClass_ICMCompressionFrameOptions,
                                          kICMCompressionFrameOptionsPropertyID_ForceKeyFrame, 1, &key, &used);
    ICMFrameType ft = kICMFrameType_P, ftback = 0;
    ICMCompressionFrameOptionsSetFrameType(fo, ft);
    ICMCompressionFrameOptionsGetProperty(fo, kQTPropertyClass_ICMCompressionFrameOptions,
                                          kICMCompressionFrameOptionsPropertyID_FrameType, sizeof(ftback), &ftback, &used);
    printf("frame options set %ld key %d getter %d type %c size %lu\n", (long)e4, key,
           ICMCompressionFrameOptionsGetForceKeyFrame(fo), (char)ftback, (unsigned long)used);
    ICMCompressionFrameOptionsRelease(fo);
    Boolean multi = 7;
    ICMCompressionPassModeFlags first = 0;
    multi = ICMCompressionSessionSupportsMultiPassEncoding(cs, 0, &first);
    printf("multipass %d first flags %lu\n", multi, (unsigned long)first);
    ICMCompressionSessionRelease(cs);
    ICMCompressionSessionOptionsRelease(o);

    ICMDecompressionSessionOptionsRef dopt = NULL;
    ICMDecompressionSessionOptionsCreate(NULL, &dopt);
    Boolean order = 0;
    CodecQ accuracy = 0;
    OSType aperture = 0;
    ICMDecompressionSessionOptionsGetProperty(dopt, kQTPropertyClass_ICMDecompressionSessionOptions,
                                              kICMDecompressionSessionOptionsPropertyID_DisplayOrderRequired, 1, &order, &used);
    ICMDecompressionSessionOptionsGetProperty(dopt, kQTPropertyClass_ICMDecompressionSessionOptions,
                                              kICMDecompressionSessionOptionsPropertyID_Accuracy, 4, &accuracy, &used);
    ICMDecompressionSessionOptionsGetProperty(dopt, kQTPropertyClass_ICMDecompressionSessionOptions,
                                              kICMDecompressionSessionOptionsPropertyID_ApertureMode, 4, &aperture, &used);
    printf("decompression defaults: order %d accuracy %lx aperture %c%c%c%c\n", order, (unsigned long)accuracy,
           (char)(aperture >> 24), (char)(aperture >> 16), (char)(aperture >> 8), (char)aperture);
    CodecQ high = codecHighQuality;
    ICMDecompressionSessionOptionsSetProperty(dopt, kQTPropertyClass_ICMDecompressionSessionOptions,
                                              kICMDecompressionSessionOptionsPropertyID_Accuracy, 4, &high);
    accuracy = 0;
    ICMDecompressionSessionOptionsGetProperty(dopt, kQTPropertyClass_ICMDecompressionSessionOptions,
                                              kICMDecompressionSessionOptionsPropertyID_Accuracy, 4, &accuracy, &used);
    printf("accuracy now %lx\n", (unsigned long)accuracy);

    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*desc)->idSize = sizeof(ImageDescription);
    (*desc)->cType = kRawCodecType;
    (*desc)->width = (*desc)->height = 4;
    (*desc)->hRes = (*desc)->vRes = 72 << 16;
    (*desc)->frameCount = 1;
    (*desc)->depth = 32;
    (*desc)->clutID = -1;
    ICMDecompressionTrackingCallbackRecord track = {tracked, NULL};
    ICMDecompressionSessionRef ds = NULL;
    OSStatus e7 = ICMDecompressionSessionCreate(NULL, desc, dopt, NULL, &track, &ds);
    Fixed dir = -fixed1, dirback = 0;
    OSStatus e8 = ICMDecompressionSessionSetProperty(ds, kQTPropertyClass_ICMDecompressionSession,
                                                     kICMDecompressionSessionPropertyID_NonScheduledDisplayDirection,
                                                     sizeof(dir), &dir);
    OSStatus e9 = ICMDecompressionSessionGetProperty(ds, kQTPropertyClass_ICMDecompressionSession,
                                                     kICMDecompressionSessionPropertyID_NonScheduledDisplayDirection,
                                                     sizeof(dirback), &dirback, &used);
    Boolean shared = 7;
    ICMDecompressionSessionGetProperty(ds, kQTPropertyClass_ICMDecompressionSession,
                                       kICMDecompressionSessionPropertyID_PixelBufferPoolIsShared, 1, &shared, &used);
    printf("decompression session err %ld direction set %ld get %ld %lx shared pool %d\n", (long)e7, (long)e8,
           (long)e9, (unsigned long)dirback, shared);
    ICMDecompressionSessionRelease(ds);
    ICMDecompressionSessionOptionsRelease(dopt);

    QTVisualContextRef vc = NULL;
    OSStatus e10 = QTPixelBufferContextCreate(NULL, NULL, &vc);
    ds = NULL;
    OSStatus e11 = ICMDecompressionSessionCreateForVisualContext(NULL, desc, NULL, vc, &track, &ds);
    UInt8 pixels[64];
    for (int k = 0; k < 16; ++k) {
        pixels[4 * k] = 0xFF;
        pixels[4 * k + 1] = 0x20;
        pixels[4 * k + 2] = 0x40;
        pixels[4 * k + 3] = 0x60;
    }
    OSStatus e12 = ds ? ICMDecompressionSessionDecodeFrame(ds, pixels, sizeof(pixels), NULL, NULL, (void *)5) : -1;
    if (vc) QTVisualContextTask(vc);
    CVImageBufferRef image = NULL;
    Boolean available = vc ? QTVisualContextIsNewImageAvailable(vc, NULL) : 0;
    OSStatus e13 = vc ? QTVisualContextCopyImageForTime(vc, NULL, NULL, &image) : -1;
    printf("visual context %ld session %ld decode %ld available %d copy %ld image %d", (long)e10, (long)e11, (long)e12,
           available, (long)e13, image != NULL);
    if (image) {
        printf(" size %ldx%ld", (long)CVPixelBufferGetWidth(image), (long)CVPixelBufferGetHeight(image));
        CVBufferRelease(image);
    }
    printf("\n");
    if (ds) ICMDecompressionSessionRelease(ds);
    if (vc) QTVisualContextRelease(vc);
    DisposeHandle((Handle)desc);
}

static void multipass(void)
{
    ICMMultiPassStorageRef mp = NULL;
    OSStatus err = ICMMultiPassStorageCreateWithTemporaryFile(NULL, NULL, NULL, 0, &mp);
    printf("storage err %ld storage %d type id %d\n", (long)err, mp != NULL, ICMMultiPassStorageGetTypeID() != 0);
    if (!mp) return;
    CFDataRef abc = CFDataCreate(NULL, (const UInt8 *)"abc", 3), de = CFDataCreate(NULL, (const UInt8 *)"de", 2);
    ICMMultiPassStorageSetDataAtTimeStamp(mp, 100, 0, abc);
    ICMMultiPassStorageSetDataAtTimeStamp(mp, 200, 0, de);
    TimeValue64 t1 = 0, t2 = 0, t3 = 0, t4 = 0, t5 = 0;
    ICMMultiPassStorageGetTimeStamp(mp, 0, kICMMultiPassStorage_GetFirstTimeStamp, &t1);
    ICMMultiPassStorageGetTimeStamp(mp, 100, kICMMultiPassStorage_GetNextTimeStamp, &t2);
    ICMMultiPassStorageGetTimeStamp(mp, 200, kICMMultiPassStorage_GetNextTimeStamp, &t3);
    ICMMultiPassStorageGetTimeStamp(mp, 0, kICMMultiPassStorage_GetLastTimeStamp, &t4);
    ICMMultiPassStorageGetTimeStamp(mp, 200, kICMMultiPassStorage_GetPreviousTimeStamp, &t5);
    printf("time stamps first %lld next %lld after last %lld last %lld previous %lld\n", t1, t2, t3, t4, t5);
    CFMutableDataRef got = NULL, none = (CFMutableDataRef)1;
    ICMMultiPassStorageCopyDataAtTimeStamp(mp, 100, 0, &got);
    ICMMultiPassStorageCopyDataAtTimeStamp(mp, 150, 0, &none);
    printf("copy at 100 \"%.*s\" at 150 %d\n", got ? (int)CFDataGetLength(got) : 0,
           got ? (const char *)CFDataGetBytePtr(got) : "", none == NULL);
    if (got) CFRelease(got);
    ICMMultiPassStorageSetDataAtTimeStamp(mp, 100, 0, NULL);
    ICMMultiPassStorageGetTimeStamp(mp, 0, kICMMultiPassStorage_GetFirstTimeStamp, &t1);
    printf("after delete first %lld retain same %d\n", t1, ICMMultiPassStorageRetain(mp) == mp);
    ICMMultiPassStorageRelease(mp);
    ICMMultiPassStorageRelease(mp);
    CFRelease(abc);
    CFRelease(de);
}

static GWorldPtr world(int width, int height, OSType format)
{
    Rect r = {0, 0, (short)height, (short)width};
    GWorldPtr gw = NULL;
    QTNewGWorld(&gw, format, &r, NULL, NULL, 0);
    LockPixels(GetGWorldPixMap(gw));
    return gw;
}

static void fill(GWorldPtr gw, int width, int height, const UInt8 argb[4])
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) memcpy(GetPixBaseAddr(pm) + y * GetPixRowBytes(pm) + 4 * x, argb, 4);
}

static int same_colour(GWorldPtr gw, int x, int y, const UInt8 argb[4])
{
    PixMapHandle pm = GetGWorldPixMap(gw);
    const UInt8 *p = (const UInt8 *)GetPixBaseAddr(pm) + y * GetPixRowBytes(pm) + 4 * x;
    return p[1] == argb[1] && p[2] == argb[2] && p[3] == argb[3];
}

static void sequences(void)
{
    static const UInt8 red[4] = {0xFF, 0xC0, 0x20, 0x20}, blue[4] = {0xFF, 0x20, 0x20, 0xC0};
    GWorldPtr src = world(4, 4, k32ARGBPixelFormat);
    fill(src, 4, 4, red);
    PixMapHandle pm = GetGWorldPixMap(src);
    Rect r = {0, 0, 4, 4};
    ImageSequence seq = 0;
    ImageDescriptionHandle desc = (ImageDescriptionHandle)NewHandle(0);
    OSErr err = CompressSequenceBegin(&seq, pm, NULL, &r, NULL, 32, kRawCodecType, anyCodec, codecNormalQuality,
                                      0, 0, NULL, 0, desc);
    long frame = -1;
    GetCSequenceFrameNumber(seq, &frame);
    long before = frame;
    Handle data = NewHandle(4096);
    long size = 0;
    UInt8 similarity = 0;
    HLock(data);
    CompressSequenceFrame(seq, pm, &r, 0, *data, &size, &similarity, NULL);
    CompressSequenceFrame(seq, pm, &r, 0, *data, &size, &similarity, NULL);
    GetCSequenceFrameNumber(seq, &frame);
    printf("compression sequence err %d frames %ld then %ld\n", err, before, frame);
    DataRateParams rate = {1000, 0, 33, 10, 0x100, 0x200}, back;
    memset(&back, 0, sizeof(back));
    OSErr e1 = SetCSequenceDataRateParams(seq, &rate);
    OSErr e2 = GetCSequenceDataRateParams(seq, &back);
    printf("data rate set %d get %d: %ld %ld %ld %lx %lx\n", e1, e2, back.dataRate, back.frameDuration,
           back.keyFrameRate, (unsigned long)back.minSpatialQuality, (unsigned long)back.minTemporalQuality);
    long seqmax = 0, max = 0;
    GetCSequenceMaxCompressionSize(seq, pm, &seqmax);
    GetMaxCompressionSize(pm, &r, 32, codecNormalQuality, kRawCodecType, anyCodec, &max);
    printf("max size matches %d\n", seqmax == max && max > 0);
    UInt32 weight = 7, wback = 0;
    OSType name = 'test', nback = 0;
    OSErr e3 = ICMSequenceSetInfo(seq, kICMSequenceTaskWeight, &weight, sizeof(weight));
    OSErr e4 = ICMSequenceGetInfo(seq, kICMSequenceTaskWeight, &wback);
    ICMSequenceSetInfo(seq, kICMSequenceTaskName, &name, sizeof(name));
    ICMSequenceGetInfo(seq, kICMSequenceTaskName, &nback);
    printf("sequence info set %d get %d weight %lu name %d unknown %d\n", e3, e4, (unsigned long)wback, nback == name,
           ICMSequenceGetInfo(seq, 'zzzz', &wback));
    ImageSequence parent = 999, child = 999;
    ICMSequenceGetChainMember(seq, &parent, kICMGetChainUltimateParent);
    ICMSequenceGetChainMember(seq, &child, kICMGetChainChild);
    printf("chain ultimate parent self %d child %ld\n", parent == seq, (long)child);
    CDSequenceEnd(seq);

    GWorldPtr dst = world(4, 4, k32ARGBPixelFormat);
    ImageSequence dseq = 0;
    err = DecompressSequenceBegin(&dseq, desc, dst, NULL, NULL, NULL, srcCopy, NULL, 0, codecNormalQuality, anyCodec);
    ImageDescriptionHandle same = desc, wider = desc;
    HandToHand((Handle *)&same);
    HandToHand((Handle *)&wider);
    (*wider)->width = 8;
    Boolean eq1 = 7, eq2 = 7;
    CDSequenceEquivalentImageDescription(dseq, same, &eq1);
    CDSequenceEquivalentImageDescription(dseq, wider, &eq2);
    OSErr e5 = ReplaceDSequenceImageDescription(dseq, wider);
    Boolean eq3 = 7;
    CDSequenceEquivalentImageDescription(dseq, wider, &eq3);
    printf("decompression sequence err %d equivalent same %d wider %d after replace %d (%d)\n", err, eq1, eq2, eq3, e5);
    ReplaceDSequenceImageDescription(dseq, desc);
    Ptr mem = NULL;
    OSErr e6 = CDSequenceNewMemory(dseq, &mem, 100, 1, NULL, NULL);
    printf("sequence memory err %d ptr %d dispose %d\n", e6, mem != NULL, mem ? CDSequenceDisposeMemory(dseq, mem) : -1);
    ImageSequenceDataSource ds = 0, found = 0;
    OSErr e7 = CDSequenceNewDataSource(dseq, &ds, 'imag', 1, (Handle)desc, NULL, NULL);
    CDSequenceGetDataSource(dseq, &found, 'imag', 1);
    OSErr e8 = CDSequenceSetSourceData(ds, *data, size);
    OSErr e9 = CDSequenceChangedSourceData(ds);
    printf("data source new %d found %d set %d changed %d dispose %d\n", e7, ds != 0 && found == ds, e8, e9,
           CDSequenceDisposeDataSource(ds));
    found = 5;
    printf("after dispose get %d source %ld\n", CDSequenceGetDataSource(dseq, &found, 'imag', 1), (long)found);
    Point inside = {1, 1}, outside = {10, 10};
    Boolean hit1 = 7, hit2 = 7;
    PtInDSequenceData(dseq, *data, size, inside, &hit1);
    PtInDSequenceData(dseq, *data, size, outside, &hit2);
    printf("hit inside %d outside %d\n", hit1, hit2);
    OSErr e10 = SetDSequenceNonScheduledDisplayTime(dseq, 300, 600, 0);
    TimeValue64 when = 0;
    TimeScale scale = 0;
    GetDSequenceNonScheduledDisplayTime(dseq, &when, &scale);
    SetDSequenceNonScheduledDisplayDirection(dseq, -fixed1);
    Fixed direction = 0;
    GetDSequenceNonScheduledDisplayDirection(dseq, &direction);
    printf("non-scheduled set %d time %lld/%ld direction %lx\n", e10, when, (long)scale, (unsigned long)direction);
    GWorldPtr screen = (GWorldPtr)1;
    printf("screen buffer %d %d\n", GetDSequenceScreenBuffer(dseq, &screen), screen == (GWorldPtr)1 || screen == NULL);
    CDSequenceEnd(dseq);
    DisposeHandle(data);
    DisposeHandle((Handle)same);
    DisposeHandle((Handle)wider);
    DisposeGWorld(dst);

    ImageFieldSequence ifs = 0;
    ImageDescriptionHandle out = (ImageDescriptionHandle)NewHandle(0);
    err = ImageFieldSequenceBegin(&ifs, desc, desc, out);
    UInt8 one[64], two[64], result[64];
    for (int k = 0; k < 16; ++k) {
        memcpy(one + 4 * k, red, 4);
        memcpy(two + 4 * k, blue, 4);
    }
    memset(result, 0, sizeof(result));
    long rsize = sizeof(result);
    OSErr e11 = ImageFieldSequenceExtractCombine(ifs, evenField1ToEvenFieldOut | oddField2ToOddFieldOut, one, 64, two, 64,
                                                 result, &rsize);
    printf("field sequence err %d combine %d size %ld rows %d %d %d %d end %d\n", err, e11, rsize,
           !memcmp(result, red, 4), !memcmp(result + 16, blue, 4), !memcmp(result + 32, red, 4), !memcmp(result + 48, blue, 4),
           ImageFieldSequenceEnd(ifs));
    ImageTranscodeSequence its = (ImageTranscodeSequence)1;
    ImageDescriptionHandle tdesc = NULL;
    err = ImageTranscodeSequenceBegin(&its, desc, 'jpeg', &tdesc, NULL, 0);
    printf("transcode err %d sequence %d end of none %d\n", err, its == 0, ImageTranscodeSequenceEnd(0));
    DisposeHandle((Handle)out);
    DisposeHandle((Handle)desc);
    DisposeGWorld(src);
}

static void images(void)
{
    static const UInt8 red[4] = {0xFF, 0xC0, 0x20, 0x20}, green[4] = {0xFF, 0x20, 0xC0, 0x20};
    GWorldPtr src = world(4, 4, k32ARGBPixelFormat);
    fill(src, 4, 4, red);
    PixMapHandle pm = GetGWorldPixMap(src);
    ImageDescriptionHandle idh = NULL;
    OSErr err = MakeImageDescriptionForPixMap(pm, &idh);
    if (idh)
        printf("description err %d type %c%c%c%c %dx%d depth %d\n", err, (char)((*idh)->cType >> 24),
               (char)((*idh)->cType >> 16), (char)((*idh)->cType >> 8), (char)(*idh)->cType, (*idh)->width,
               (*idh)->height, (*idh)->depth);
    else
        printf("description err %d none\n", err);
    ImageDescriptionHandle d24 = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d24)->idSize = sizeof(ImageDescription);
    (*d24)->cType = kRawCodecType;
    (*d24)->width = 6;
    (*d24)->height = 3;
    (*d24)->depth = 24;
    (*d24)->clutID = -1;
    GWorldPtr gw = NULL;
    err = NewImageGWorld(&gw, d24, 0);
    if (gw) {
        Rect b;
        GetPortBounds(gw, &b);
        printf("image gworld err %d %dx%d depth %d\n", err, b.right - b.left, b.bottom - b.top,
               (*GetGWorldPixMap(gw))->pixelSize);
        DisposeGWorld(gw);
    } else {
        printf("image gworld err %d none\n", err);
    }
    printf("depths: argb %d bgra %d gray8 %d be555 %d rgb24 %d 2vuy %d\n",
           QTGetPixelFormatDepthForImageDescription(k32ARGBPixelFormat),
           QTGetPixelFormatDepthForImageDescription(k32BGRAPixelFormat),
           QTGetPixelFormatDepthForImageDescription(k8IndexedGrayPixelFormat),
           QTGetPixelFormatDepthForImageDescription(k16BE555PixelFormat),
           QTGetPixelFormatDepthForImageDescription(k24RGBPixelFormat),
           QTGetPixelFormatDepthForImageDescription(k2vuyPixelFormat));
    ICMPixelFormatInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    err = ICMGetPixelFormatInfo(k32ARGBPixelFormat, &info);
    printf("argb info err %d size %d bits %d alpha %d indexed %d planes %lu\n", err, info.size == sizeof(info),
           info.bitsPerPixel[0], (info.formatFlags & kICMPixelFormatHasAlphaChannel) != 0,
           (info.formatFlags & kICMPixelFormatIsIndexed) != 0, (unsigned long)(info.formatFlags & kICMPixelFormatIsPlanarMask));
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    ICMGetPixelFormatInfo(k8IndexedPixelFormat, &info);
    printf("indexed info bits %d indexed %d\n", info.bitsPerPixel[0], (info.formatFlags & kICMPixelFormatIsIndexed) != 0);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    printf("unknown format %d\n", ICMGetPixelFormatInfo('zzzz', &info));
    ICMPixelFormatInfo custom;
    memset(&custom, 0, sizeof(custom));
    custom.size = sizeof(custom);
    custom.bitsPerPixel[0] = 12;
    OSErr s1 = ICMSetPixelFormatInfo('tst1', &custom);
    OSErr s2 = ICMSetPixelFormatInfo('tst1', &custom);
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    ICMGetPixelFormatInfo('tst1', &info);
    printf("custom format set %d again %d bits %d\n", s1, s2, info.bitsPerPixel[0]);

    Fixed srcq[8] = {0, 0, 1 << 16, 0, 1 << 16, 1 << 16, 0, 1 << 16};
    Fixed dstq[8] = {10 << 16, 20 << 16, 12 << 16, 20 << 16, 12 << 16, 22 << 16, 10 << 16, 22 << 16};
    MatrixRecord mx;
    memset(&mx, 0, sizeof(mx));
    err = QuadToQuadMatrix(srcq, dstq, &mx);
    printf("quad err %d scale %d %d offset %d %d zero %d %d w %d\n", err, abs(mx.matrix[0][0] - (2 << 16)) <= 1,
           abs(mx.matrix[1][1] - (2 << 16)) <= 1, abs(mx.matrix[2][0] - (10 << 16)) <= 1,
           abs(mx.matrix[2][1] - (20 << 16)) <= 1, abs(mx.matrix[0][1]) <= 1 && abs(mx.matrix[1][0]) <= 1,
           abs(mx.matrix[0][2]) <= 1 && abs(mx.matrix[1][2]) <= 1, abs(mx.matrix[2][2] - 0x40000000) <= 4);
    Fixed flat[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    printf("degenerate quad %d\n", QuadToQuadMatrix(flat, flat, &mx));
    Fixed line[8] = {0, 0, 1 << 16, 0, 2 << 16, 0, 0x8000, 0};
    err = QuadToQuadMatrix(srcq, line, &mx);
    printf("quad to a line %d: %ld %ld %ld %ld\n", err, mx.matrix[0][0], mx.matrix[0][1], mx.matrix[1][0], mx.matrix[1][1]);

    long rb = QTGetPixMapPtrRowBytes(*pm);
    printf("row bytes %d gamma set %d get %lx requested set %d get %lx\n", rb == GetPixRowBytes(pm),
           QTSetPixMapPtrGammaLevel(*pm, 0x20000), (unsigned long)QTGetPixMapPtrGammaLevel(*pm),
           QTSetPixMapPtrRequestedGammaLevel(*pm, kQTCCIR601VideoGammaLevel),
           (unsigned long)QTGetPixMapPtrRequestedGammaLevel(*pm));
    long version = 0, icmp = 0;
    err = CodecManagerVersion(&version);
    Gestalt(gestaltCompressionMgr, &icmp);
    printf("codec manager err %d version %lx gestalt %lx\n", err, version, icmp);
    Rect bigger = {0, 0, 8, 8};
    GWorldFlags uf = QTUpdateGWorld(&src, k32ARGBPixelFormat, &bigger, NULL, NULL, 0);
    Rect nb;
    GetPortBounds(src, &nb);
    printf("update gworld realloc %d bounds %dx%d\n", (uf & reallocPix) != 0, nb.right - nb.left, nb.bottom - nb.top);
    DisposeGWorld(src);

    src = world(4, 4, k32ARGBPixelFormat);
    fill(src, 4, 4, red);
    pm = GetGWorldPixMap(src);
    Rect r = {0, 0, 4, 4};
    ImageDescriptionHandle cd = (ImageDescriptionHandle)NewHandle(0);
    long max = 0;
    GetMaxCompressionSize(pm, &r, 32, codecNormalQuality, kRawCodecType, anyCodec, &max);
    Handle data = NewHandle(max);
    HLock(data);
    CompressImage(pm, &r, codecNormalQuality, kRawCodecType, cd, *data);
    Fixed sim = -1;
    err = GetSimilarity(pm, &r, cd, *data, &sim);
    GWorldPtr other = world(4, 4, k32ARGBPixelFormat);
    fill(other, 4, 4, green);
    Fixed sim2 = -1;
    GetSimilarity(GetGWorldPixMap(other), &r, cd, *data, &sim2);
    printf("similarity err %d identical above 0.9 %d different below %d\n", err, sim > 0xE666 && sim <= 0x10000,
           sim2 >= 0 && sim2 < sim);

    Rect trim = {1, 1, 3, 3};
    Handle trimmed = NewHandle(max);
    HLock(trimmed);
    ImageDescriptionHandle td = cd;
    HandToHand((Handle *)&td);
    err = TrimImage(td, *data, (*cd)->dataSize, NULL, *trimmed, max, NULL, &trim, NULL);
    printf("trim err %d size %dx%d data %ld rect %d %d %d %d\n", err, (*td)->width, (*td)->height, (long)(*td)->dataSize,
           trim.top, trim.left, trim.bottom, trim.right);
    DisposeHandle((Handle)td);
    DisposeHandle(trimmed);

    ImageDescriptionHandle png = (ImageDescriptionHandle)NewHandle(0);
    long pmax = 0;
    GetMaxCompressionSize(pm, &r, 32, codecLosslessQuality, kPNGCodecType, anyCodec, &pmax);
    Handle pdata = NewHandle(pmax);
    HLock(pdata);
    err = ConvertImage(cd, *data, 32, NULL, codecNormalQuality, codecLosslessQuality, kPNGCodecType, anyCodec, png, *pdata);
    GWorldPtr out = world(4, 4, k32ARGBPixelFormat);
    CGrafPtr saved = NULL;
    GDHandle savedgd = NULL;
    GetGWorld(&saved, &savedgd);
    SetGWorld(out, NULL);
    OSErr d = (*png)->cType == kPNGCodecType ? DecompressImage(*pdata, png, GetGWorldPixMap(out), &r, &r, srcCopy, NULL)
                                             : -1;
    printf("convert err %d type png %d decompress %d same %d\n", err, (*png)->cType == kPNGCodecType, d,
           same_colour(out, 0, 0, red) && same_colour(out, 3, 3, red));

    PixMap cpm;
    memset(&cpm, 0, sizeof(cpm));
    err = SetCompressedPixMapInfo(&cpm, cd, *data, (*cd)->dataSize, NULL, NULL);
    ImageDescriptionHandle gd = NULL;
    Ptr gdata = NULL;
    long bsize = 0;
    OSErr g = GetCompressedPixMapInfo(&cpm, &gd, &gdata, &bsize, NULL, NULL);
    printf("compressed pixmap set %d get %d same %d %d %d normal pixmap %d\n", err, g, gd == cd, gdata == *data,
           bsize == (*cd)->dataSize, GetCompressedPixMapInfo(*pm, &gd, &gdata, &bsize, NULL, NULL));
    printf("compressed pixmap data %d rows %x size %dx%d depth %d packing %d\n", cpm.baseAddr == *data,
           (UInt16)cpm.rowBytes, cpm.bounds.right, cpm.bounds.bottom, cpm.pixelSize, cpm.packType);
    GWorldPtr dest = world(4, 4, k32ARGBPixelFormat);
    fill(dest, 4, 4, green);
    SetGWorld(dest, NULL);
    StdPix(&cpm, &r, NULL, srcCopy, NULL, NULL, NULL, 0);
    SetGWorld(saved, savedgd);
    printf("stdpix drew %d\n", same_colour(dest, 2, 2, red));

    static const unsigned char *const names[] = {(const unsigned char *)"\010clip.mov", (const unsigned char *)"\004clip",
                                                 (const unsigned char *)"\011movie.mov", (const unsigned char *)"\010a.b.jpeg",
                                                 (const unsigned char *)"\011x.toolong"};
    printf("extensions");
    for (int k = 0; k < 5; ++k) {
        OSType ext = 'none';
        err = QTGetFileNameExtension(names[k], k == 2 ? kQTFileTypeMovie : 0, &ext);
        ext = CFSwapInt32HostToBig(ext);
        printf(" %d '%.4s'", err, (char *)&ext);
    }
    printf("\n");
    ImageDescriptionHandle effect = NULL;
    err = MakeImageDescriptionForEffect('blur', &effect);
    if (effect)
        printf("effect description %d type %d size %ld depth %d frames %d tail %02x %.8s\n", err, (*effect)->cType == 'blur',
               GetHandleSize((Handle)effect), (*effect)->depth, (*effect)->frameCount, ((UInt8 *)*effect)[89],
               (char *)*effect + 90);
    DisposeGWorld(dest);
    DisposeGWorld(out);
    DisposeGWorld(other);
    DisposeGWorld(src);
}

static void pictures(void)
{
    static const UInt8 red[4] = {0xFF, 0xC0, 0x20, 0x20}, white[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    GWorldPtr src = world(8, 8, k32ARGBPixelFormat);
    fill(src, 8, 8, red);
    Rect r = {0, 0, 8, 8};
    CGrafPtr saved = NULL;
    GDHandle savedgd = NULL;
    GetGWorld(&saved, &savedgd);
    GWorldPtr canvas = world(8, 8, k32ARGBPixelFormat);
    SetGWorld(canvas, NULL);
    OpenCPicParams params = {r, 72 << 16, 72 << 16, -2, 0, 0};
    PicHandle pic = OpenCPicture(&params);
    CopyBits(GetPortBitMapForCopyBits(src), GetPortBitMapForCopyBits(canvas), &r, &r, srcCopy, NULL);
    ClosePicture();
    PicHandle compressed = (PicHandle)NewHandle(0);
    OSErr err = CompressPicture(pic, compressed, codecLosslessQuality, kPNGCodecType);
    GWorldPtr out = world(8, 8, k32ARGBPixelFormat);
    fill(out, 8, 8, white);
    SetGWorld(out, NULL);
    DrawPicture(compressed, &r);
    printf("compress picture err %d grew %d drawn %d %d\n", err, GetHandleSize((Handle)compressed) > 10,
           same_colour(out, 0, 0, red), same_colour(out, 7, 7, red));
    fill(out, 8, 8, white);
    RgnHandle mask = NewRgn();
    Rect half = {0, 0, 8, 4};
    RectRgn(mask, &half);
    err = DrawTrimmedPicture(compressed, &r, mask, 0, NULL);
    printf("trimmed draw err %d left %d right %d\n", err, same_colour(out, 1, 4, red), same_colour(out, 6, 4, white));
    SetGWorld(saved, savedgd);
    PicHandle thumb = (PicHandle)NewHandle(0);
    err = MakeThumbnailFromPicture(pic, 32, thumb, NULL);
    Rect frame = {0, 0, 0, 0};
    if (!err && GetHandleSize((Handle)thumb) >= 10) QDGetPictureBounds(thumb, &frame);
    printf("thumbnail err %d frame %dx%d\n", err, frame.right - frame.left, frame.bottom - frame.top);
    PicHandle thumb2 = (PicHandle)NewHandle(0);
    err = MakeThumbnailFromPixMap(GetGWorldPixMap(src), &r, 32, thumb2, NULL);
    frame.left = frame.right = frame.top = frame.bottom = 0;
    if (!err && GetHandleSize((Handle)thumb2) >= 10) QDGetPictureBounds(thumb2, &frame);
    printf("pixmap thumbnail err %d frame %dx%d\n", err, frame.right - frame.left, frame.bottom - frame.top);
    static const Rect sizes[] = {{0, 0, 240, 320}, {0, 0, 100, 33}, {0, 0, 90, 79}, {0, 0, 80, 80}, {0, 0, 1, 1000}};
    printf("thumbnail sizes");
    for (int k = 0; k < 5; ++k) {
        GWorldPtr big = world(sizes[k].right, sizes[k].bottom, k32ARGBPixelFormat);
        err = MakeThumbnailFromPixMap(GetGWorldPixMap(big), &sizes[k], 32, thumb2, NULL);
        frame.left = frame.right = frame.top = frame.bottom = 0;
        if (!err) QDGetPictureBounds(thumb2, &frame);
        printf(" %d %dx%d", err, frame.right - frame.left, frame.bottom - frame.top);
        DisposeGWorld(big);
    }
    printf("\n");
    KillPicture(thumb);
    KillPicture(thumb2);
    KillPicture(compressed);
    KillPicture(pic);
    DisposeRgn(mask);
    DisposeGWorld(out);
    DisposeGWorld(canvas);
    DisposeGWorld(src);
}

static pascal void listener(ComponentInstance ci, ComponentPropertyClass cls, ComponentPropertyID id, void *data)
{
    printf("listener %c%c%c%c refcon %ld\n", (char)(id >> 24), (char)(id >> 16), (char)(id >> 8), (char)id, (long)data);
}

static pascal Boolean filter(QTComponentPropertyListenersRef coll, const QTComponentPropertyListenerCollectionContext *ctx,
                             ComponentInstance ci, ComponentPropertyClass cls, ComponentPropertyID id,
                             QTComponentPropertyListenerUPP proc, const void *refcon, const void *filterRefcon)
{
    printf("filter refcon %ld data %ld\n", (long)filterRefcon, (long)ctx->filterProcData);
    return false;
}

static void listeners(void)
{
    ComponentInstance clock = OpenDefaultComponent(clockComponentType, systemMicrosecondClock);
    QTComponentPropertyListenersRef coll = NULL;
    OSStatus err = QTComponentPropertyListenerCollectionCreate(NULL, NULL, &coll);
    printf("collection err %ld empty %d\n", (long)err, coll ? QTComponentPropertyListenerCollectionIsEmpty(coll) : -1);
    if (!coll) return;
    QTComponentPropertyListenerUPP upp = NewQTComponentPropertyListenerUPP(listener);
    QTComponentPropertyListenerCollectionAddListener(coll, 'clas', 'prop', upp, (void *)5);
    printf("after add empty %d has prop %d has other %d\n", QTComponentPropertyListenerCollectionIsEmpty(coll),
           QTComponentPropertyListenerCollectionHasListenersForProperty(coll, 'clas', 'prop'),
           QTComponentPropertyListenerCollectionHasListenersForProperty(coll, 'clas', 'othr'));
    printf("notify for no component %ld\n",
           (long)QTComponentPropertyListenerCollectionNotifyListeners(coll, NULL, 'clas', 'prop', NULL, 0));
    QTComponentPropertyListenerCollectionNotifyListeners(coll, clock, 'clas', 'prop', NULL, 0);
    QTComponentPropertyListenerCollectionNotifyListeners(coll, clock, 'clas', 'othr', NULL, 0);
    QTComponentPropertyListenerCollectionRemoveListener(coll, 'clas', 'prop', upp, (void *)5);
    printf("after remove empty %d\n", QTComponentPropertyListenerCollectionIsEmpty(coll));
    CFRelease(coll);

    QTComponentPropertyListenerCollectionContext ctx = {kQTComponentPropertyListenerCollectionContextVersion,
                                                        NewQTComponentPropertyListenerFilterUPP(filter), (void *)8};
    coll = NULL;
    QTComponentPropertyListenerCollectionCreate(NULL, &ctx, &coll);
    if (!coll) return;
    QTComponentPropertyListenerCollectionAddListener(coll, 'clas', 'prop', upp, (void *)6);
    QTComponentPropertyListenerCollectionNotifyListeners(coll, clock, 'clas', 'prop', (void *)9, 0);
    CFRelease(coll);
    CloseComponent(clock);
}

static void devices(void)
{
    GDHandle gd = NULL;
    Rect best = {0, 0, 0, 0};
    OSErr err = GetBestDeviceRect(&gd, &best);
    Rect whole = (*GetMainDevice())->gdRect;
    printf("best device err %d main %d below menu bar %d same bottom %d\n", err, gd == GetMainDevice(),
           best.top == whole.top + GetMBarHeight(), best.bottom == whole.bottom && best.right == whole.right);
    Fixed scale = 0;
    short flags = 7;
    OSErr h = GDHasScale(GetMainDevice(), 32, &scale);
    Fixed current = 0;
    OSErr g = GDGetScale(GetMainDevice(), &current, &flags);
    printf("scale has %d %lx get %d %lx flags %d set normal %d\n", h, (unsigned long)scale, g, (unsigned long)current,
           flags, GDSetScale(GetMainDevice(), 0x10000, 0));
    Rect align = {3, 5, 41, 67};
    AlignScreenRect(&align, NULL);
    printf("aligned rect %d %d %d %d\n", align.top, align.left, align.bottom, align.right);
}

int main(void)
{
    EnterMovies();
    SetGWorld(world(8, 8, k32ARGBPixelFormat), NULL);
    arithmetic();
    properties();
    multipass();
    sequences();
    images();
    pictures();
    listeners();
    devices();
    printf("done\n");
    return 0;
}
