// sdk: 10.6
// The QTKit capture model of docs/specs/objc-32bit.md, Phase 3. No camera or microphone is
// opened: the run is headless, so no host device is listed, and the two synthetic devices
// come from S32_CAPTURE_TEST_DEVICES=1, which the test runner sets. Expected results come
// from the QTKit Application Programming Guide's QTKit Capture chapter and the QTKit
// class references (2007-2010): "If there are no available devices, the returned array
// will be empty"; defaultInputDeviceWithMediaType: returns nil when no device has the
// type; deviceWithUniqueID: returns nil for an identifier never seen; a device must be
// opened before a QTCaptureDeviceInput is made "or this method will throw an
// NSInvalidArgumentException"; open: and close nest; setAttribute:forKey: raises for a
// read-only or unsupported attribute; an output has no connections until it is in a
// session, and adding inputs or outputs makes one output connection per input connection
// of a media type the output reads; adding an input twice "does nothing and returns YES",
// adding it to a second session throws; sessions are not running by default; a new sample
// buffer has a use count of 1 and at 0 "bytesForAllSamples ... will throw an
// NSInternalInconsistencyException"; video buffers hold one sample; file outputs record
// nothing until given a URL, return nil from outputFileURL when not recording, and call
// willStart, didStart and didFinish; compressionOptionsForConnection: defaults to nil; a
// QTCaptureView "creates and maintains its own QTCaptureVideoPreviewOutput" and raises for
// a connection that is not among availableVideoPreviewConnections; QA1586 (an unavailable
// compression identifier gives nil). The synthetic devices' names, formats and rates are
// the specification's decisions. Files are written only in the scratch TMPDIR.
#import <Cocoa/Cocoa.h>
#import <QTKit/QTKit.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

@interface Sink : NSObject {
@public
    int frames, audio, offMain, width, height, samplesPerFrame, use, audioBuffers, silent, started, finished, wrote;
    double lastTime;
    BOOL increasing;
    QTSampleBuffer *kept;
    NSError *finishError;
    NSURL *finishedURL;
}
@end

@implementation Sink
- (void)captureOutput:(QTCaptureOutput *)output didOutputVideoFrame:(CVImageBufferRef)frame
     withSampleBuffer:(QTSampleBuffer *)buffer fromConnection:(QTCaptureConnection *)connection
{
    if (![NSThread isMainThread]) ++offMain;
    width = (int)CVPixelBufferGetWidth(frame);
    height = (int)CVPixelBufferGetHeight(frame);
    samplesPerFrame = (int)[buffer numberOfSamples];
    QTTime t = [buffer presentationTime];
    double now = t.timeScale ? (double)t.timeValue / t.timeScale : -1;
    if (frames == 0) increasing = YES;
    else if (now <= lastTime) increasing = NO;
    lastTime = now;
    if (frames == 1 && !kept) {
        [buffer incrementSampleUseCount];
        kept = [buffer retain];
        use = (int)[buffer sampleUseCount];
    }
    ++frames;
}

- (void)captureOutput:(QTCaptureOutput *)output didOutputAudioSampleBuffer:(QTSampleBuffer *)buffer
       fromConnection:(QTCaptureConnection *)connection
{
    AudioBufferList *list = [buffer audioBufferListWithOptions:0];
    audioBuffers = list ? (int)list->mNumberBuffers : -1;
    int zero = 1;
    if (list && list->mNumberBuffers) {
        const unsigned char *p = list->mBuffers[0].mData;
        for (UInt32 k = 0; k < list->mBuffers[0].mDataByteSize; ++k) zero &= p[k] == 0;
    }
    silent = zero;
    ++audio;
}

- (void)captureOutput:(QTCaptureFileOutput *)output willStartRecordingToOutputFileAtURL:(NSURL *)url forConnections:(NSArray *)c
{
    started |= 1;
}

- (void)captureOutput:(QTCaptureFileOutput *)output didStartRecordingToOutputFileAtURL:(NSURL *)url forConnections:(NSArray *)c
{
    started |= 2;
}

- (void)captureOutput:(QTCaptureFileOutput *)output didOutputSampleBuffer:(QTSampleBuffer *)buffer fromConnection:(QTCaptureConnection *)c
{
    ++wrote;
}

- (void)captureOutput:(QTCaptureFileOutput *)output didFinishRecordingToOutputFileAtURL:(NSURL *)url
       forConnections:(NSArray *)c
           dueToError:(NSError *)error
{
    finishError = [error retain];
    finishedURL = [url retain];
    finished = 1;
}
@end

static void spin(double seconds, BOOL (^done)(void))
{
    NSDate *limit = [NSDate dateWithTimeIntervalSinceNow:seconds];
    while (!done() && [limit timeIntervalSinceNow] > 0)
        [[NSRunLoop currentRunLoop] runMode:NSDefaultRunLoopMode beforeDate:[NSDate dateWithTimeIntervalSinceNow:0.02]];
}

static const char *raised(void (^block)(void))
{
    @try {
        block();
    } @catch (NSException *e) {
        static char name[128];
        snprintf(name, sizeof(name), "%s", [[e name] UTF8String]);
        return name;
    }
    return "none";
}

static const char *fourcc(UInt32 v, char *out)
{
    for (int k = 0; k < 4; ++k) out[k] = (char)(v >> (24 - 8 * k));
    out[4] = 0;
    return out;
}

int main(void)
{
    NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
    [NSApplication sharedApplication];
    if (!NSClassFromString(@"QTCaptureSession") || !NSClassFromString(@"QTCaptureDevice")) {
        printf("no capture classes\n");
        [pool release];
        return 0;
    }
    BOOL test_devices = getenv("S32_CAPTURE_TEST_DEVICES") != NULL;
    NSArray *all = [QTCaptureDevice inputDevices];
    printf("devices %u video %u sound %u muxed %u\n", (unsigned)[all count],
           (unsigned)[[QTCaptureDevice inputDevicesWithMediaType:QTMediaTypeVideo] count],
           (unsigned)[[QTCaptureDevice inputDevicesWithMediaType:QTMediaTypeSound] count],
           (unsigned)[[QTCaptureDevice inputDevicesWithMediaType:QTMediaTypeMuxed] count]);
    printf("default muxed %d unknown id %d\n", [QTCaptureDevice defaultInputDeviceWithMediaType:QTMediaTypeMuxed] != nil,
           [QTCaptureDevice deviceWithUniqueID:@"no-such-device"] != nil);

    QTCaptureSession *session = [[QTCaptureSession alloc] init];
    QTCaptureDecompressedVideoOutput *video = [[QTCaptureDecompressedVideoOutput alloc] init];
    Sink *sink = [[Sink alloc] init];
    [video setDelegate:sink];
    printf("video output: attributes %d interval %.1f drops %d connections %u\n", [video pixelBufferAttributes] != nil,
           [video minimumVideoFrameInterval], [video automaticallyDropsLateVideoFrames], (unsigned)[[video connections] count]);
    NSError *error = nil;
    printf("session: running %d add output %d error %d connections %u outputs %u\n", [session isRunning],
           [session addOutput:video error:&error], error != nil, (unsigned)[[video connections] count],
           (unsigned)[[session outputs] count]);
    [session startRunning];
    printf("empty session runs %d\n", [session isRunning]);
    [session stopRunning];
    printf("stopped %d\n", [session isRunning]);
    NSArray *ids = [QTCompressionOptions compressionOptionsIdentifiersForMediaType:QTMediaTypeVideo];
    QTCompressionOptions *h264 = [QTCompressionOptions compressionOptionsWithIdentifier:@"QTCompressionOptions240SizeH264Video"];
    printf("compression: has 240 h264 %d object %d media %d named %d equal %d unknown %d text %u\n",
           [ids containsObject:@"QTCompressionOptions240SizeH264Video"], h264 != nil, [[h264 mediaType] isEqualToString:QTMediaTypeVideo],
           [[h264 localizedDisplayName] length] > 0,
           [[QTCompressionOptions compressionOptionsWithIdentifier:@"QTCompressionOptionsHighQualityAACAudio"]
               isEqual:[QTCompressionOptions compressionOptionsWithIdentifier:@"QTCompressionOptionsHighQualityAACAudio"]],
           [QTCompressionOptions compressionOptionsWithIdentifier:@"S32NoSuchOptions"] != nil,
           (unsigned)[[QTCompressionOptions compressionOptionsIdentifiersForMediaType:QTMediaTypeText] count]);
    QTCaptureMovieFileOutput *idle = [[QTCaptureMovieFileOutput alloc] init];
    printf("idle file output: url %d paused %d max size %llu duration limit %d\n", [idle outputFileURL] != nil,
           [idle isRecordingPaused], [idle maximumRecordedFileSize],
           QTTimeCompare([idle maximumRecordedDuration], QTZeroTime) != NSOrderedSame);
    QTCaptureView *empty = [[QTCaptureView alloc] initWithFrame:NSMakeRect(0, 0, 400, 200)];
    printf("idle view: session %d aspect %d connection %d previews %u fill %d\n", [empty captureSession] != nil,
           [empty preservesAspectRatio], [empty videoPreviewConnection] != nil,
           (unsigned)[[empty availableVideoPreviewConnections] count], [empty fillColor] != nil);
    printf("idle layer: session %d\n", [[QTCaptureLayer layerWithSession:session] session] == session);
    QTCaptureAudioPreviewOutput *preview_output = [[QTCaptureAudioPreviewOutput alloc] init];
    printf("audio preview: volume %.1f device %d\n", [preview_output volume], [preview_output outputDeviceUniqueID] != nil);
    printf("twice: %d outputs %u\n", [session addOutput:video error:&error], (unsigned)[[session outputs] count]);
    [session removeOutput:video];
    printf("removed: outputs %u\n", (unsigned)[[session outputs] count]);
    [session addOutput:video error:&error];
    if (!test_devices) {
        printf("test devices not enabled\n");
        [pool release];
        return 0;
    }

    QTCaptureDevice *camera = [QTCaptureDevice defaultInputDeviceWithMediaType:QTMediaTypeVideo];
    QTCaptureDevice *microphone = [QTCaptureDevice defaultInputDeviceWithMediaType:QTMediaTypeSound];
    printf("camera %s id %s model %s video %d sound %d same by id %d\n", [[camera localizedDisplayName] UTF8String],
           [[camera uniqueID] UTF8String], [[camera modelUniqueID] UTF8String], [camera hasMediaType:QTMediaTypeVideo],
           [camera hasMediaType:QTMediaTypeSound], [QTCaptureDevice deviceWithUniqueID:@"S32TestCamera"] == camera);
    printf("microphone %s id %s sound %d\n", [[microphone localizedDisplayName] UTF8String], [[microphone uniqueID] UTF8String],
           [microphone hasMediaType:QTMediaTypeSound]);
    printf("camera state: connected %d open %d in use %d\n", [camera isConnected], [camera isOpen],
           [camera isInUseByAnotherApplication]);
    NSArray *formats = [camera formatDescriptions];
    QTFormatDescription *format = [formats count] ? [formats objectAtIndex:0] : nil;
    char code[5];
    NSSize pixels = [[format attributeForKey:QTFormatDescriptionVideoEncodedPixelsSizeAttribute] sizeValue];
    printf("camera format: count %u media %d type '%s' pixels %.0fx%.0f summary %d equal %d\n", (unsigned)[formats count],
           [[format mediaType] isEqualToString:QTMediaTypeVideo], fourcc([format formatType], code), pixels.width,
           pixels.height, [[format localizedFormatSummary] length] > 0, [format isEqualToFormatDescription:format]);
    QTFormatDescription *sound = [[microphone formatDescriptions] lastObject];
    AudioStreamBasicDescription asbd;
    memset(&asbd, 0, sizeof(asbd));
    [[sound attributeForKey:QTFormatDescriptionAudioStreamBasicDescriptionAttribute] getValue:&asbd];
    printf("microphone format: type '%s' rate %.0f channels %u\n", fourcc([sound formatType], code), asbd.mSampleRate,
           (unsigned)asbd.mChannelsPerFrame);
    printf("suspended %d read-only %d set unsupported %s\n",
           [[[camera deviceAttributes] objectForKey:QTCaptureDeviceSuspendedAttribute] boolValue],
           [camera attributeIsReadOnly:QTCaptureDeviceSuspendedAttribute],
           raised(^{ [camera setAttribute:@"x" forKey:@"S32NoSuchAttribute"]; }));

    printf("input before open: %s\n", raised(^{ [QTCaptureDeviceInput deviceInputWithDevice:camera]; }));
    printf("open %d %d open %d\n", [camera open:&error], [camera open:&error], [camera isOpen]);
    [camera close];
    printf("nested close keeps it open %d\n", [camera isOpen]);
    [microphone open:&error];
    QTCaptureDeviceInput *cameraInput = [QTCaptureDeviceInput deviceInputWithDevice:camera];
    QTCaptureDeviceInput *microphoneInput = [[QTCaptureDeviceInput alloc] initWithDevice:microphone];
    QTCaptureConnection *cc = [[cameraInput connections] lastObject];
    printf("camera input: device %d connections %u owner %d media %d enabled %d format %d attributes %u\n",
           [cameraInput device] == camera, (unsigned)[[cameraInput connections] count], [cc owner] == cameraInput,
           [[cc mediaType] isEqualToString:QTMediaTypeVideo], [cc isEnabled], [[cc formatDescription] isEqualToFormatDescription:format],
           (unsigned)[[cc connectionAttributes] count]);
    QTCaptureConnection *mc = [[microphoneInput connections] lastObject];
    printf("microphone input: media %d volume %.1f levels read-only %d volume writable %d\n",
           [[mc mediaType] isEqualToString:QTMediaTypeSound],
           [[mc attributeForKey:QTCaptureConnectionAudioMasterVolumeAttribute] floatValue],
           [mc attributeIsReadOnly:QTCaptureConnectionAudioAveragePowerLevelsAttribute],
           ![mc attributeIsReadOnly:QTCaptureConnectionAudioMasterVolumeAttribute]);
    [mc setAttribute:[NSNumber numberWithFloat:0.5f] forKey:QTCaptureConnectionAudioMasterVolumeAttribute];
    printf("volume set %.1f\n", [[mc attributeForKey:QTCaptureConnectionAudioMasterVolumeAttribute] floatValue]);

    error = nil;
    printf("add camera %d error %d video connections %u\n", [session addInput:cameraInput error:&error], error != nil,
           (unsigned)[[video connections] count]);
    printf("add camera again %d inputs %u\n", [session addInput:cameraInput error:&error], (unsigned)[[session inputs] count]);
    QTCaptureSession *other = [[QTCaptureSession alloc] init];
    printf("add camera elsewhere %s\n", raised(^{ [other addInput:cameraInput error:NULL]; }));
    [session addInput:microphoneInput error:&error];
    QTCaptureDecompressedAudioOutput *audio = [[QTCaptureDecompressedAudioOutput alloc] init];
    [audio setDelegate:sink];
    [session addOutput:audio error:&error];
    QTCaptureMovieFileOutput *file = [[QTCaptureMovieFileOutput alloc] init];
    [file setDelegate:sink];
    [session addOutput:file error:&error];
    QTCaptureConnection *vc = [[video connections] lastObject];
    QTCaptureConnection *fc = nil;
    for (QTCaptureConnection *c in [file connections])
        if ([[c mediaType] isEqualToString:QTMediaTypeVideo]) fc = c;
    printf("connections: video %u audio %u file %u owner %d media %d\n", (unsigned)[[video connections] count],
           (unsigned)[[audio connections] count], (unsigned)[[file connections] count], [vc owner] == video,
           [[vc mediaType] isEqualToString:QTMediaTypeVideo]);
    printf("file output: url %d paused %d compression %d max size %.0f duration limit %d\n", [file outputFileURL] != nil,
           [file isRecordingPaused], [file compressionOptionsForConnection:fc] != nil, [file maximumVideoSize].width,
           QTTimeCompare([file maximumRecordedDuration], QTZeroTime) == NSOrderedSame);

    [session startRunning];
    spin(3, ^{ return (BOOL)(sink->frames >= 4 && sink->audio >= 2); });
    printf("running %d frames %d audio %d off the main thread %d size %dx%d samples %d increasing %d\n", [session isRunning],
           sink->frames >= 4, sink->audio >= 2, sink->offMain == sink->frames, sink->width, sink->height, sink->samplesPerFrame,
           sink->increasing);
    printf("audio buffers %d silent %d\n", sink->audioBuffers > 0, sink->silent);
    printf("kept buffer: use %d now %d bytes %d\n", sink->use, (int)[sink->kept sampleUseCount],
           [sink->kept bytesForAllSamples] != NULL);
    [sink->kept decrementSampleUseCount];
    printf("released buffer: use %d bytes %s\n", (int)[sink->kept sampleUseCount],
           raised(^{ [sink->kept bytesForAllSamples]; }));

    [video setPixelBufferAttributes:[NSDictionary dictionaryWithObjectsAndKeys:[NSNumber numberWithInt:160],
                                                                                (id)kCVPixelBufferWidthKey,
                                                                                [NSNumber numberWithInt:120],
                                                                                (id)kCVPixelBufferHeightKey, nil]];
    int seen = sink->frames;
    spin(2, ^{ return (BOOL)(sink->frames >= seen + 3); });
    printf("scaled frames %dx%d\n", sink->width, sink->height);

    NSString *path = [NSString stringWithFormat:@"%scapture.mov", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp/"];
    [[NSFileManager defaultManager] removeItemAtPath:path error:NULL];
    NSURL *url = [NSURL fileURLWithPath:path];
    printf("record to a web url: %s\n", raised(^{ [file recordToOutputFileURL:[NSURL URLWithString:@"http://127.0.0.1/x.mov"]]; }));
    [file recordToOutputFileURL:url];
    spin(3, ^{ return (BOOL)(sink->wrote >= 6); });
    printf("recording: started %d url %d wrote %d duration %d size %d\n", sink->started, [[file outputFileURL] isEqual:url],
           sink->wrote >= 6, QTTimeCompare([file recordedDuration], QTZeroTime) == NSOrderedDescending,
           [file recordedFileSize] > 0);
    [file recordToOutputFileURL:nil];
    spin(3, ^{ return (BOOL)(sink->finished != 0); });
    printf("finished %d same url %d error %d url now %d\n", sink->finished, [sink->finishedURL isEqual:url],
           sink->finishError != nil && ![[[sink->finishError userInfo] objectForKey:QTErrorRecordingSuccesfullyFinishedKey] boolValue],
           [file outputFileURL] != nil);
    [session stopRunning];
    printf("stopped %d\n", [session isRunning]);
    QTMovie *movie = [QTMovie movieWithURL:url error:&error];
    printf("movie %d duration %d video tracks %u sound tracks %u\n", movie != nil,
           movie && QTTimeCompare([movie duration], QTZeroTime) == NSOrderedDescending,
           (unsigned)[[movie tracksOfMediaType:QTMediaTypeVideo] count], (unsigned)[[movie tracksOfMediaType:QTMediaTypeSound] count]);

    [file setCompressionOptions:h264 forConnection:fc];
    printf("compression set %d\n", fc && [file compressionOptionsForConnection:fc] == h264);

    QTCaptureView *view = [[QTCaptureView alloc] initWithFrame:NSMakeRect(0, 0, 400, 200)];
    NSUInteger before = [[session outputs] count];
    [view setCaptureSession:session];
    NSArray *previews = [view availableVideoPreviewConnections];
    NSRect preview = [view previewBounds];
    printf("view: session %d outputs +%u previews %u chosen %d aspect %d inside %d\n", [view captureSession] == session,
           (unsigned)([[session outputs] count] - before), (unsigned)[previews count],
           [view videoPreviewConnection] == [previews lastObject] && [previews count] > 0, [view preservesAspectRatio],
           NSContainsRect([view bounds], preview) && fabs(preview.size.width / preview.size.height - 4.0 / 3.0) < 0.02);
    printf("view: foreign connection %s\n", raised(^{ [view setVideoPreviewConnection:vc]; }));
    QTCaptureLayer *layer = [QTCaptureLayer layerWithSession:session];
    printf("layer session %d\n", [layer session] == session);

    [session removeInput:cameraInput];
    printf("removed camera: inputs %u video connections %u\n", (unsigned)[[session inputs] count], (unsigned)[[video connections] count]);
    [camera close];
    [microphone close];
    printf("closed %d %d\n", [camera isOpen], [microphone isOpen]);
    [pool release];
    return 0;
}
