// sdk: 10.6
#import <Cocoa/Cocoa.h>
#import <CoreData/CoreData.h>
#import <CoreLocation/CoreLocation.h>
#import <CoreMIDI/CoreMIDI.h>
#import <JavaScriptCore/JavaScriptCore.h>
#import <QTKit/QTKit.h>
#import <QuartzCore/QuartzCore.h>
#include <signal.h>

static void texts(const char *name, id *list, int count)
{
    printf("%s", name);
    for (int k = 0; k < count; ++k) printf(" %s", [list[k] UTF8String]);
    printf("\n");
}

int main(void)
{
    NSAutoreleasePool *pool = [NSAutoreleasePool new];
    printf("grays %g %g %g %g\n", NSWhite, NSLightGray, NSDarkGray, NSBlack);
    printf("identity %g %g %g %g %g\n", CATransform3DIdentity.m11, CATransform3DIdentity.m12, CATransform3DIdentity.m22, CATransform3DIdentity.m33, CATransform3DIdentity.m44);
    printf("underline %u %u\n", (unsigned)NSUnderlineByWordMask, (unsigned)NSUnderlineStrikethroughMask);
    printf("markers %d %d %d\n", NSIsControllerMarker(NSMultipleValuesMarker), NSIsControllerMarker(NSNoSelectionMarker), NSIsControllerMarker(NSNotApplicableMarker));
    printf("policies %s %d\n", [[[NSErrorMergePolicy class] description] UTF8String], NSErrorMergePolicy != NSOverwriteMergePolicy);
    printf("times %.0f %.0f %g %g\n", kCFAbsoluteTimeIntervalSince1970, kCFAbsoluteTimeIntervalSince1904, NSAppleEventTimeOutDefault, NSAppleEventTimeOutNone);
    printf("location %g %g %d\n", kCLLocationAccuracyBest, kCLLocationAccuracyKilometer, kCLDistanceFilterNone < -1e300);
    printf("video %d %d\n", (int)kCVIndefiniteTime.flags, (int)kCVZeroTime.timeScale);
    printf("script %d %d\n", kJSClassDefinitionEmpty.version, kJSClassDefinitionEmpty.className == NULL);
    printf("errors %s, %s signals %s, %s\n", sys_errlist[2], sys_errlist[35], sys_siglist[11], sys_signame[15]);
    id afm[] = {NSAFMFamilyName, NSAFMFontName, NSAFMAscender, NSAFMCapHeight};
    texts("afm", afm, 4);
    id media[] = {QTMediaTypeVideo, QTMediaTypeSound, QTMediaTypeText, QTMediaTypeMPEG, QTMediaCharacteristicVisual, QTMediaCharacteristicAudio, QTDataReferenceTypeFile, QTDataReferenceTypeURL};
    texts("media", media, 8);
    id image[] = {QTMovieFrameImageTypeNSImage, QTMovieFrameImageTypeCGImageRef, QTMovieFrameImageTypeCVPixelBufferRef, QTMovieApertureModeClassic, QTMovieViewMovieBinding, QTSampleBufferHostTimeAttribute};
    texts("image", image, 6);
    id streams[] = {(id)kCFStreamPropertySocketSecurityLevel, (id)kCFStreamSSLLevel, (id)kCFStreamSSLPeerName, (id)kCFStreamPropertySSLPeerCertificates};
    texts("streams", streams, 4);
    MIDIGetNumberOfDevices();
    id midi[] = {(id)kMIDIPropertyName, (id)kMIDIPropertyManufacturer, (id)kMIDIPropertyUniqueID, (id)kMIDIPropertyOffline};
    texts("midi", midi, 4);
    [pool drain];
    return 0;
}
