// sdk: 10.6
// One line for each of the rarely used calls that are left: equalizer levels, exporters, standard compression, the XML parser's lists, and restrictions.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <stdio.h>
#include <string.h>
#include <Carbon/Carbon.h>
#include <QuickTime/QuickTime.h>

#define SAY(text, call) printf(text " %ld\n", (long)(call))

static Handle memory(void)
{
    Handle bytes = NewHandle(0), ref;
    PtrToHand(&bytes, &ref, sizeof bytes);
    return ref;
}

static void levels(void)
{
    Movie m = NewMovie(newMovieActive);
    Track t = NewMovieTrack(m, 0, 0, 0);
    Media media = NewTrackMedia(t, SoundMediaType, 22050, memory(), HandleDataHandlerSubType);
    SoundDescriptionHandle d = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (**d).descSize = sizeof(SoundDescription);
    (**d).dataFormat = 'twos';
    (**d).numChannels = 1;
    (**d).sampleSize = 16;
    (**d).sampleRate = 22050u << 16;
    Handle data = NewHandleClear(44100);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 44100, 1, (SampleDescriptionHandle)d, 22050, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(t, 0, 0, 22050, fixed1);
    MediaHandler mh = GetMediaHandler(media);
    MediaEQSpectrumBandsRecord bands = {0};
    UnsignedFixed frequency[4] = {200u << 16, 800u << 16, 3200u << 16, 9000u << 16};
    bands.count = 4;
    bands.frequency = frequency;
    SAY("set equalizer", MediaSetSoundEqualizerBands(mh, &bands));
    MediaEQSpectrumBandsRecord back = {0};
    printf("get equalizer %ld", (long)MediaGetSoundEqualizerBands(mh, &back));
    printf(" %d\n", back.count);
    UInt8 level[4] = {9, 9, 9, 9};
    printf("levels %ld", (long)MediaGetSoundEqualizerBandLevels(mh, level));
    printf(" %d %d %d %d\n", level[0], level[1], level[2], level[3]);
    SAY("frequency meter", SetMovieAudioFrequencyMeteringNumBands(m, kQTAudioMeter_StereoMix, (UInt32[]){4}));
    struct {
        UInt32 channels, bands;
        Float32 level[8];
    } out = {2, 4, {7, 7, 7, 7, 7, 7, 7, 7}};
    printf("frequency levels %ld", (long)GetMovieAudioFrequencyLevels(m, kQTAudioMeter_StereoMix, (QTAudioFrequencyLevels *)&out));
    printf(" %.1f %.1f\n", out.level[0], out.level[7]);
    DisposeMovie(m);
}

static GWorldPtr checks(void)
{
    Rect box = {0, 0, 16, 16};
    GWorldPtr w;
    QTNewGWorld(&w, k32ARGBPixelFormat, &box, NULL, NULL, 0);
    PixMapHandle pm = GetGWorldPixMap(w);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) ((UInt32 *)(void *)(GetPixBaseAddr(pm) + y * QTGetPixMapHandleRowBytes(pm)))[x] = EndianU32_NtoB((x ^ y) & 4 ? 0xff20c040 : 0xff4060e0);
    return w;
}

static void exporters(GWorldPtr world)
{
    GraphicsExportComponent ge = OpenDefaultComponent(GraphicsExporterComponentType, kQTFileTypePNG);
    Handle out = NewHandle(0);
    GraphicsExportSetInputGWorld(ge, world);
    GraphicsExportSetOutputHandle(ge, out);
    Boolean transcode = 9, compressor = 9;
    printf("can transcode %ld", (long)GraphicsExportCanTranscode(ge, &transcode));
    printf(" %d can compress %ld", transcode, (long)GraphicsExportCanUseCompressor(ge, &compressor, NULL));
    printf(" %d\n", compressor);
    SAY("transcode", GraphicsExportDoTranscode(ge));
    ImageDescriptionHandle made = NULL;
    printf("use compressor %ld", (long)GraphicsExportDoUseCompressor(ge, NULL, &made));
    printf(" %d\n", made != NULL);
    printf("standalone %ld", (long)GraphicsExportDoStandaloneExport(ge));
    printf(" %d\n", GetHandleSize(out) > 8);
    CloseComponent(ge);
    GraphicsImportComponent gi = OpenDefaultComponent(GraphicsImporterComponentType, kQTFileTypePNG);
    SAY("import quality", GraphicsImportSetQuality(gi, codecHighQuality));
    CodecQ quality = 0;
    printf("import quality back %ld", (long)GraphicsImportGetQuality(gi, &quality));
    printf(" %lx\n", quality);
    CloseComponent(gi);
}

static void compression(GWorldPtr world)
{
    ComponentInstance ci = OpenDefaultComponent(StandardCompressionType, StandardCompressionSubType);
    Rect r = {0, 0, 100, 200};
    Point where = {-1, -1};
    SAY("position rect", SCPositionRect(ci, &r, &where));
    SAY("idle", SCAsyncIdle(ci));
    SCSpatialSettings space = {kPNGCodecType, NULL, 32, codecNormalQuality};
    SCSetInfo(ci, scSpatialSettingsType, &space);
    PixMapHandle pm = GetGWorldPixMap(world);
    Rect box = {0, 0, 16, 16};
    SAY("test pixmap", SCSetTestImagePixMap(ci, pm, NULL, scPreferScaling));
    OpenCPicParams params = {{0, 0, 16, 16}, 72 << 16, 72 << 16, -2, 0, 0};
    CGrafPtr port;
    GDHandle device;
    GetGWorld(&port, &device);
    SetGWorld(world, NULL);
    PicHandle pic = OpenCPicture(&params);
    PaintRect(&box);
    ClosePicture();
    SetGWorld(port, device);
    SAY("test picture", SCSetTestImagePictHandle(ci, pic, NULL, scPreferScaling));
    SAY("test nothing", SCSetTestImagePictHandle(ci, NULL, NULL, 0));
    CloseComponent(ci);
}

static void parser(void)
{
    ComponentInstance ci = OpenDefaultComponent(xmlParseComponentType, xmlParseComponentSubType);
    UInt32 element = 0, ids[4] = {0}, kinds[] = {attributeValueKindInteger, attributeValueKindCharString};
    void *infos[2] = {NULL, NULL};
    SAY("element", XMLParseAddElement(ci, "box", nameSpaceIDNone, &element, 0));
    printf("attributes %ld", (long)XMLParseAddMultipleAttributes(ci, element, NULL, "left\0top\0", ids));
    printf(" different %d\n", ids[0] && ids[1] && ids[0] != ids[1]);
    printf("attributes and kinds %ld", (long)XMLParseAddMultipleAttributesAndValues(ci, element, NULL, "wide\0title\0", ids + 2, kinds, infos));
    printf(" different %d\n", ids[2] && ids[3] && ids[2] != ids[3]);
    static const char text[] = "<?xml version=\"1.0\"?><box left=\"1\" wide=\"25\" title=\"hello\"/>";
    Handle h, ref;
    PtrToHand(text, &h, sizeof text - 1);
    PtrToHand(&h, &ref, sizeof h);
    XMLDoc doc = NULL;
    printf("parse %ld", (long)XMLParseDataRef(ci, ref, HandleDataHandlerSubType, 0, &doc));
    printf(" %d\n", doc != NULL);
    if (doc && doc->rootElement.attributes)
        for (XMLAttributePtr a = doc->rootElement.attributes; a->identifier != xmlIdentifierInvalid; ++a) {
            int which = -1;
            for (int k = 0; k < 4; ++k)
                if (a->identifier == ids[k]) which = k;
            printf("  %d kind %lx", which, a->valueKind);
            if (a->valueKind == attributeValueKindInteger) printf(" %ld", a->value.number);
            printf("\n");
        }
    CloseComponent(ci);
}

int main(void)
{
    setbuf(stdout, NULL);
    EnterMovies();
    levels();
    GWorldPtr world = checks();
    exporters(world);
    compression(world);
    parser();
    UInt32 flags = 99;
    printf("restrictions %d", QTRestrictionsGetItem(NULL, 'grcl', &flags));
    printf("\n");
    return 0;
}
