// sdk: 10.6
// QuickTime VR and QuickTime Streaming without a VR player or a streaming client
// (docs/specs/quicktime-rest.md, Phase 9). Expected results come from documentation only:
// - QuickTimeVR.h (10.6 SDK): kQTVRQTVRType 'qtvr', kQTVRUnknownType '????' ("Unknown node type"), the
//   callback types.
// - QuickTime VR Manager reference (Programming With QuickTime VR; QTRef_VirtualReality):
//   QTVRGetQTVRTrack ("If there is no such track, or the movie is not a QTVR movie, this function returns
//   the value NIL"); QTVRGetQTVRInstance ("If qtvrTrack does not specify a QTVR track, QTVRGetQTVRInstance
//   returns nil in the qtvr parameter and an error code"). Calls without an instance answer qtParamErr
//   and leave their outputs alone, as Mac OS X 10.7.5 does.
// - MacErrors.h: notAQTVRMovieErr -30540, qtParamErr -2202, qtsBadSelectorErr -5400,
//   qtsUnsupportedDataTypeErr -5403, qtsUnsupportedFeatureErr -5405, cantFindHandler -2003,
//   paramErr -50; Components.h badComponentInstance 0x80008001.
// - QuickTimeStreaming.h: QTSStreamBuffer ("next message block in a message", rptr "first byte with
//   real data", wptr "last+1 byte"), kQTSStreamBufferVersion1, kQTSDuplicateBufferFlag_CopyData and
//   _FlattenMessage, QTSDuplicateMessage ("never frees the old message"), the statistics atom types
//   ('strm', 'name' "chars only, no length or terminator", 'frmt', 'data', 'unit', 'unin'),
//   kQTSNetworkAppNameIsFullNameFlag, kQTSInvalidPresentation.
// - QuickTime Streaming reference: QTSNewPtr/QTSNewHandle "allocate normal pointers and handles";
//   QTSGetNetworkAppName returns a pointer the caller disposes, default like "QTS (qtver=...)".
// - The UPP routines are called through their exported functions (the names in parentheses), since
//   the 10.6 headers define them as macros for Mach-O C callers.
// - Decisions in docs/specs/quicktime-rest.md: presentations and calls on them fail with paramErr; the streaming
//   preferences fail with qtsUnsupportedFeatureErr; QTSInitializeMediaParams defaults; empty
//   packetizer and reassembler lists; the 'strm' atom ID.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static void print_type(const char *label, OSType t)
{
    printf("%s %c%c%c%c\n", label, (char)(t >> 24), (char)(t >> 16), (char)(t >> 8), (char)t);
}

static Track add_track(Movie movie, OSType media_type, OSType format)
{
    Track track = NewMovieTrack(movie, 2 << 16, 2 << 16, 0);
    Media media = NewTrackMedia(track, media_type, 600, NULL, 0);
    SampleDescriptionHandle d = (SampleDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->descSize = media_type == VideoMediaType ? sizeof(ImageDescription) : sizeof(SampleDescription);
    (*d)->dataFormat = format;
    if (media_type == VideoMediaType) {
        ImageDescriptionHandle id = (ImageDescriptionHandle)d;
        (*id)->width = (*id)->height = 2;
        (*id)->depth = 32;
        (*id)->clutID = -1;
    }
    Handle data = NewHandleClear(16);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 16, 600, d, 1, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 600, fixed1);
    return track;
}

static pascal OSErr entering(QTVRInstance qtvr, UInt32 node, SInt32 refcon)
{
    printf("entering proc node %lu refcon %ld\n", (unsigned long)node, (long)refcon);
    return 7;
}

static pascal ComponentResult notified(ComponentResult err, OSType type, void *params, void *refcon)
{
    printf("notification err %ld refcon %ld\n", (long)err, (long)refcon);
    return 3;
}

static void vr(void)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track video = add_track(movie, VideoMediaType, 'raw ');
    Track vr_track = add_track(movie, kQTVRQTVRType, kQTVRQTVRType);
    Movie plain = NewMovie(newMovieActive);
    qt_keep_media_in_memory(plain);
    add_track(plain, VideoMediaType, 'raw ');
    printf("tracks %ld vr track found %d second %d plain %d null %d\n", GetMovieTrackCount(movie),
           QTVRGetQTVRTrack(movie, 1) == vr_track, QTVRGetQTVRTrack(movie, 2) == NULL,
           QTVRGetQTVRTrack(plain, 1) == NULL, QTVRGetQTVRTrack(NULL, 1) == NULL);
    Rect box = {0, 0, 2, 2};
    MovieController mc = NewMovieController(movie, &box, mcTopLeftMovie | mcNotVisible);
    QTVRInstance qtvr = (QTVRInstance)0x1234;
    OSErr err = QTVRGetQTVRInstance(&qtvr, video, mc);
    printf("instance for video track err %d instance %d\n", err, qtvr == NULL);
    qtvr = (QTVRInstance)0x1234;
    err = QTVRGetQTVRInstance(&qtvr, vr_track, mc);
    printf("instance for vr track err %d instance %d\n", err, qtvr == NULL);

    printf("pan %.1f tilt %.1f fov %.1f frame rate %.1f column to pan %.1f\n", QTVRGetPanAngle(NULL),
           QTVRGetTiltAngle(NULL), QTVRGetFieldOfView(NULL), QTVRGetFrameRate(NULL), QTVRColumnToPan(NULL, 1));
    printf("set pan %d set fov %d go to node %d update %d nudge %d\n", QTVRSetPanAngle(NULL, 10),
           QTVRSetFieldOfView(NULL, 30), QTVRGoToNodeID(NULL, 1), QTVRUpdate(NULL, kQTVRCurrentMode),
           QTVRNudge(NULL, kQTVRUp));
    print_type("node type", QTVRGetNodeType(NULL, kQTVRCurrentNode));
    printf("node %lu visible %d frame animation %d mouse over tracking %d units %d states %d column %d status %lu\n",
           (unsigned long)QTVRGetCurrentNodeID(NULL), QTVRGetVisible(NULL), QTVRGetFrameAnimation(NULL),
           QTVRGetMouseOverTracking(NULL), (int)QTVRGetAngularUnits(NULL), QTVRGetViewStateCount(NULL),
           QTVRPanToColumn(NULL, 1.0f), (unsigned long)QTVRGetConstraintStatus(NULL));
    QTAtomContainer world = (QTAtomContainer)0x1234;
    err = QTVRGetVRWorld(NULL, &world);
    printf("vr world err %d untouched %d\n", err, world == (QTAtomContainer)0x1234);
    UInt32 hot = 99;
    Point pt = {1, 1};
    err = QTVRPtToHotSpotID(NULL, pt, &hot);
    printf("hot spot err %d id %lu\n", err, (unsigned long)hot);
    float pan = 5, tilt = 5;
    err = QTVRPtToAngles(NULL, pt, &pan, &tilt);
    printf("angles err %d pan %.1f tilt %.1f\n", err, pan, tilt);
    Handle spots = NewHandle(0);
    printf("visible hot spots %lu\n", (unsigned long)QTVRGetVisibleHotSpots(NULL, spots));

    QTVREnteringNodeUPP upp = (NewQTVREnteringNodeUPP)(entering);
    printf("upp is routine %d\n", upp == (QTVREnteringNodeUPP)entering);
    printf("invoke result %d\n", (InvokeQTVREnteringNodeUPP)(NULL, 7, 99, upp));
    (DisposeQTVREnteringNodeUPP)(upp);
    DisposeMovieController(mc);
    DisposeMovie(plain);
    DisposeMovie(movie);
}

static void buffers(void)
{
    QTSStreamBuffer *a = NULL, *b = NULL;
    OSErr e1 = QTSNewStreamBuffer(100, 0, &a);
    OSErr e2 = QTSNewStreamBuffer(20, 0, &b);
    printf("new buffers err %d %d\n", e1, e2);
    if (!a || !b) return;
    unsigned char *start = NULL;
    UInt32 max = 0;
    QTSStreamBufferDataInfo(a, &start, &max);
    printf("buffer empty %d version %ld next %d start is rptr %d room %d\n", a->rptr == a->wptr, (long)a->version,
           a->next == NULL, start == a->rptr, max >= 100);
    memcpy(a->wptr, "0123456789", 10);
    a->wptr += 10;
    memcpy(b->wptr, "abcde", 5);
    b->wptr += 5;
    a->next = b;
    printf("message length %lu\n", (unsigned long)QTSMessageLength(a));
    QTSStreamBuffer *shared = NULL, *flat = NULL;
    OSErr d1 = QTSDuplicateMessage(a, 0, &shared);
    OSErr d2 = QTSDuplicateMessage(a, kQTSDuplicateBufferFlag_CopyData | kQTSDuplicateBufferFlag_FlattenMessage, &flat);
    printf("duplicate err %d %d shared length %lu new blocks %d shares data %d\n", d1, d2,
           (unsigned long)QTSMessageLength(shared), shared && shared != a, shared && shared->rptr == a->rptr);
    if (flat)
        printf("flattened copy length %lu one block %d bytes \"%.*s\" own data %d\n",
               (unsigned long)QTSMessageLength(flat), flat->next == NULL, (int)(flat->wptr - flat->rptr), flat->rptr,
               flat->rptr != a->rptr);
    QTSStreamBuffer *copy = QTSCopyMessage(a);
    QTSStreamBuffer *dup = QTSDupMessage(a);
    QTSStreamBuffer *flattened = QTSFlattenMessage(a);
    if (copy) copy->rptr[0] = 'X';
    printf("copy length %lu dup length %lu flatten length %lu original unchanged %d\n",
           (unsigned long)QTSMessageLength(copy), (unsigned long)QTSMessageLength(dup),
           (unsigned long)QTSMessageLength(flattened), a->rptr[0] == '0');
    QTSStreamBuffer *small = QTSAllocBuffer(64);
    if (small) {
        QTSStreamBufferDataInfo(small, &start, &max);
        printf("alloc buffer length %lu room %d\n", (unsigned long)QTSMessageLength(small), max >= 64);
        QTSFreeMessage(small);
    }
    QTSFreeMessage(copy);
    QTSFreeMessage(dup);
    QTSFreeMessage(flattened);
    QTSFreeMessage(flat);
    QTSFreeMessage(shared);
    QTSFreeMessage(a);
}

static void statistics(void)
{
    QTAtomContainer c = NULL;
    QTNewAtomContainer(&c);
    QTAtom parent = 0, again = 0;
    OSErr err = QTSGetOrMakeStatAtomForStream(c, (QTSStream)5, &parent);
    QTSGetOrMakeStatAtomForStream(c, (QTSStream)5, &again);
    QTAtomType type = 0;
    QTAtomID id = 0;
    QTGetAtomTypeAndID(c, parent, &type, &id);
    printf("stream atom err %d same %d id %ld", err, parent && parent == again, (long)id);
    print_type(" type", (OSType)type);
    UInt32 value = 42;
    OSErr s1 = QTSInsertStatistic(c, parent, 'bitr', &value, 4, kQTSStatisticsUInt32DataFormat, 0);
    OSErr s2 = QTSInsertStatisticName(c, parent, 'bitr', "Bit rate", 8);
    OSErr s3 = QTSInsertStatisticUnits(c, parent, 'bitr', 'bps ', "bits/s", 6);
    printf("insert err %d %d %d\n", s1, s2, s3);
    QTAtom stat = QTFindChildByIndex(c, parent, 'bitr', 1, NULL);
    long size = 0;
    Ptr p = NULL;
    QTLockContainer(c);
    QTAtom data = QTFindChildByIndex(c, stat, kQTSStatisticsDataAtomType, 1, NULL);
    QTGetAtomDataPtr(c, data, &size, &p);
    UInt32 back = 0;
    if (p && size == 4) memcpy(&back, p, 4);
    printf("data size %ld value %lu\n", size, (unsigned long)back);
    QTAtom name = QTFindChildByIndex(c, stat, kQTSStatisticsNameAtomType, 1, NULL);
    p = NULL;
    QTGetAtomDataPtr(c, name, &size, &p);
    printf("name \"%.*s\"\n", p ? (int)size : 0, p ? p : "");
    QTAtom units = QTFindChildByIndex(c, stat, kQTSStatisticsUnitsNameAtomType, 1, NULL);
    p = NULL;
    QTGetAtomDataPtr(c, units, &size, &p);
    printf("units \"%.*s\"\n", p ? (int)size : 0, p ? p : "");
    QTAtom format = QTFindChildByIndex(c, stat, kQTSStatisticsDataFormatAtomType, 1, NULL);
    p = NULL;
    QTGetAtomDataPtr(c, format, &size, &p);
    OSType format_type = 0;
    if (p && size == 4) memcpy(&format_type, p, 4);
    print_type("format", format_type);
    QTUnlockContainer(c);
    QTDisposeAtomContainer(c);
}

static void presentations(void)
{
    QTSPresentation pres = (QTSPresentation)0x1234;
    const char *sdp = "v=0\r\n";
    SInt64 length = strlen(sdp);
    QTSPresParams how;
    memset(&how, 0, sizeof(how));
    how.version = kQTSPresParamsVersion1;
    OSErr err = QTSNewPresentationFromData(kQTSSDPDataType, sdp, &length, &how, &pres);
    printf("from sdp err %d presentation %d\n", err, pres == kQTSInvalidPresentation);
    QTSNewPresentationParams params;
    memset(&params, 0, sizeof(params));
    params.dataType = kQTSRTSPDataType;
    params.data = "rtsp://example.invalid/a";
    params.dataLength = 24;
    pres = (QTSPresentation)0x1234;
    err = QTSNewPresentation(&params, &pres);
    printf("new rtsp err %d presentation %d\n", err, pres == kQTSInvalidPresentation);
    TimeScale scale = 7;
    printf("streams %lu start %d stop %d dispose %d time scale %d (%ld) stream %d owner %d\n",
           (unsigned long)QTSPresGetNumStreams(kQTSInvalidPresentation),
           QTSPresStart(kQTSInvalidPresentation, kQTSAllStreams, 0),
           QTSPresStop(kQTSInvalidPresentation, kQTSAllStreams, 0),
           QTSDisposePresentation(kQTSInvalidPresentation, 0),
           QTSPresGetTimeScale(kQTSInvalidPresentation, &scale), (long)scale,
           QTSPresGetIndStream(kQTSInvalidPresentation, 1) == kQTSInvalidStream,
           QTSGetStreamPresentation(kQTSInvalidStream) == kQTSInvalidPresentation);
    QTSTransportPref transport;
    memset(&transport, 0, sizeof(transport));
    printf("active connection %d\n", QTSPrefsGetActiveConnection('rtsp', &transport));
}

static void components(void)
{
    QTAtomContainer list = NULL, list2 = NULL;
    RTPPayloadSortRequest sort;
    memset(&sort, 0, sizeof(sort));
    OSErr e1 = QTSFindMediaPacketizerForPayloadName("H263-1998", &sort, &list);
    OSErr e2 = QTSFindReassemblerForPayloadID(kRTPPayload_JPEG, &sort, &list2);
    printf("packetizers err %d list %d entries %d reassemblers err %d list %d entries %d\n", e1, list != NULL,
           list ? QTCountChildrenOfType(list, kParentAtomIsContainer, 0) : -1, e2, list2 != NULL,
           list2 ? QTCountChildrenOfType(list2, kParentAtomIsContainer, 0) : -1);
    if (list) QTDisposeAtomContainer(list);
    if (list2) QTDisposeAtomContainer(list2);
    QTSSourcerInitParams init;
    memset(&init, 0, sizeof(init));
    init.dataType = 'zzzz';
    ComponentInstance sourcer = (ComponentInstance)0x1234;
    OSErr err = QTSNewSourcer(NULL, &init, 0, &sourcer);
    printf("sourcer err %d instance %d\n", err, sourcer == NULL);
    printf("clear cached packets %lx\n", (unsigned long)RTPRssmClearCachedPackets(NULL, 0));
}

int main(void)
{
    EnterMovies();
    vr();
    printf("initialize %d\n", InitializeQTS());
    Ptr p = NULL;
    SInt32 flags = 7;
    p = QTSNewPtr(16, 0, &flags);
    printf("new ptr %d size %ld\n", p != NULL, p ? GetPtrSize(p) : -1);
    if (p) DisposePtr(p);
    Handle h = QTSNewHandle(16, 0, &flags);
    printf("new handle %d size %ld\n", h != NULL, h ? GetHandleSize(h) : -1);
    if (h) DisposeHandle(h);
    QTSMemPtr m = QTSAllocMemPtr(32, 0);
    printf("mem ptr %d\n", m != NULL);
    if (m) QTSReleaseMemPtr(m, 0);
    buffers();
    char *name = NULL;
    OSErr err = QTSGetNetworkAppName(0, &name);
    printf("network name err %d default prefix %d\n", err, name && !strncmp(name, "QuickTime/7.", 12) && strstr(name, "(qtver=7."));
    if (name) DisposePtr(name);
    err = QTSSetNetworkAppName("MyPlayer/1.0", kQTSNetworkAppNameIsFullNameFlag);
    name = NULL;
    QTSGetNetworkAppName(0, &name);
    printf("set name err %d now \"%s\"\n", err, name ? name : "");
    if (name) DisposePtr(name);
    char text[64] = "";
    Boolean known = QTSGetErrorString(qtsBadSelectorErr, sizeof(text), text, 0);
    Boolean unknown = QTSGetErrorString(12345, sizeof(text), text, 0);
    printf("error string known %d text %d unknown %d\n", known, known && text[0] != 0, unknown);
    statistics();
    QTSMediaParams mp;
    memset(&mp, 0x55, sizeof(mp));
    err = QTSInitializeMediaParams(&mp);
    printf("media params err %d identity %d mode %x volumes %d %d metering %d gworld %d\n", err,
           GetMatrixType(&mp.v.matrix) == identityMatrixType, mp.v.graphicsMode, mp.a.leftVolume, mp.a.rightVolume,
           mp.a.levelMeteringEnabled, mp.v.gWorld == NULL);
    presentations();
    components();
    QTSNotificationUPP upp = (NewQTSNotificationUPP)(notified);
    printf("qts upp is routine %d invoke %ld\n", upp == (QTSNotificationUPP)notified,
           (long)(InvokeQTSNotificationUPP)(5, kQTSNullNotification, NULL, (void *)9, upp));
    (DisposeQTSNotificationUPP)(upp);
    printf("terminate %d\n", TerminateQTS());
    printf("done\n");
    return 0;
}
