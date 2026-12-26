// sdk: 10.6
// Movie Toolbox services: audio contexts and metering, preferences, access keys, restrictions, MIME
// types, UUIDs, full screen, file conversion, shortcut movies, user-proc movies, pasting handles and
// aliases (docs/specs/quicktime-rest.md, Phase 6b). Expected results come from documentation only:
// - Movies.h (10.6 SDK): QTAudioContextCreateForAudioDevice ("NULL means the default CoreAudio device";
//   "A QTAudioContext object cannot be associated with more than one movie"), the metering comments ("The
//   only possible mix to meter is currently kQTAudioMeter_DeviceMix"; levels "measured in decibels, where
//   ... -inf means silence"; SetMovieAudioFrequencyMeteringNumBands "will return the number of bands it is
//   actually going to meter"), kQTAudioMeter_StereoMix, the restriction classes and flags, the
//   kQTGetMIMETypeInfo selectors, the full-screen flags; kQTAudioPropertyID_DeviceChannelLayout and
//   kQTAudioPropertyID_SummaryASBD ("Gettable"), which the metering comments point to for the device mix.
// - What's New in QuickTime 5: QTGetMIMETypeInfo ('moov' "The current check is against "video/quicktime" and
//   "application/x-quicktimeplayer""; infoDataSize "on output, the size of the data being retrieved").
// - What's New in QuickTime 6 and the Movie Toolkit reference: QTGetMovieRestrictions ("If there are no
//   restrictions, this routine returns NIL"), QTCreateUUID, QTEqualUUIDs.
// - QuickTime 4 Reference, Access Keys: QTGetAccessKeys ("application keys ... appear before system keys";
//   an empty container when there are none), QTRegisterAccessKey (registering an existing key: "no error
//   is returned, and the request is simply ignored"), kAccessKeySystemFlag.
// - Movie Toolkit reference: Get/SetQuickTimePreference with ConnectionSpeedPrefsType 'cspd' and its
//   ConnectionSpeedPrefsRecord; the kDataRate constants of MoviesFormat.h.
// - QuickTime 4 Reference: BeginFullScreen (fullScreenPreflightSize "doesn't change any monitor settings, but
//   returns the actual height and width"; newWindow nil means no window; EndFullScreen disposes the window),
//   NewMovieFromUserProc (the GetMovieProc reads "into the movie resource"), ConvertFileToMovieFile (resID
//   may be nil; movieInDataForkResID), PasteHandleIntoMovie ("With an empty selection the data is added at
//   its natural duration"), QTNewAlias.
// - Decisions in docs/specs/quicktime-rest.md: the default connection speed, process-local preferences,
//   paramErr for a context that already has a movie, the version 4 UUIDs, featureUnsupported for audio
//   context inserts, shortcut movies as reference movies.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <QuickTime/QuickTime.h>
#include "qt_memory.h"

static Movie video_movie(int frames)
{
    Movie movie = NewMovie(newMovieActive);
    qt_keep_media_in_memory(movie);
    Track track = NewMovieTrack(movie, 4 << 16, 4 << 16, 0);
    Media media = NewTrackMedia(track, VideoMediaType, 1, NULL, 0);
    ImageDescriptionHandle d = (ImageDescriptionHandle)NewHandleClear(sizeof(ImageDescription));
    (*d)->idSize = sizeof(ImageDescription);
    (*d)->cType = 'raw ';
    (*d)->width = (*d)->height = 4;
    (*d)->depth = 32;
    (*d)->clutID = -1;
    BeginMediaEdits(media);
    for (int k = 0; k < frames; ++k) {
        Handle frame = NewHandleClear(64);
        AddMediaSample(media, frame, 0, 64, 1, (SampleDescriptionHandle)d, 1, 0, NULL);
        DisposeHandle(frame);
    }
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, frames, fixed1);
    DisposeHandle((Handle)d);
    return movie;
}

static Track sound_track(Movie movie)
{
    Track track = NewMovieTrack(movie, 0, 0, 0x100);
    Media media = NewTrackMedia(track, SoundMediaType, 8000, NULL, 0);
    SoundDescriptionHandle sd = (SoundDescriptionHandle)NewHandleClear(sizeof(SoundDescription));
    (*sd)->descSize = sizeof(SoundDescription);
    (*sd)->dataFormat = 'twos';
    (*sd)->numChannels = 1;
    (*sd)->sampleSize = 16;
    (*sd)->sampleRate = (UnsignedFixed)8000 << 16;
    Handle data = NewHandleClear(16000);
    BeginMediaEdits(media);
    AddMediaSample(media, data, 0, 16000, 1, (SampleDescriptionHandle)sd, 8000, 0, NULL);
    EndMediaEdits(media);
    InsertMediaIntoTrack(track, 0, 0, 8000, fixed1);
    DisposeHandle(data);
    return track;
}

static void audio(void)
{
    Movie movie = video_movie(1), other = video_movie(1);
    Track snd = sound_track(movie);
    QTAudioContextRef ctx = NULL;
    OSStatus err = QTAudioContextCreateForAudioDevice(NULL, NULL, NULL, &ctx);
    printf("audio context err %ld context %d retain same %d\n", (long)err, ctx != NULL, QTAudioContextRetain(ctx) == ctx);
    QTAudioContextRelease(ctx);
    OSStatus s1 = SetMovieAudioContext(movie, ctx);
    QTAudioContextRef got = NULL;
    OSStatus g = GetMovieAudioContext(movie, &got);
    OSStatus s2 = SetMovieAudioContext(other, ctx);
    printf("set %ld get %ld same %d second movie %ld\n", (long)s1, (long)g, got == ctx, (long)s2);
    QTAudioContextRef fresh = NULL;
    QTAudioContextCreateForAudioDevice(NULL, NULL, NULL, &fresh);
    QTAudioContextInsertRegistryInfo info;
    memset(&info, 0, sizeof(info));
    printf("register insert %ld\n", (long)QTAudioContextRegisterInsert(fresh, sizeof(info), &info));
    QTAudioContextRelease(fresh);
    QTAudioContextRelease(ctx);

    QTPropertyValueType ptype = 0;
    ByteCount psize = 0, used = 0;
    UInt32 pflags = 0;
    OSErr i1 = QTGetMoviePropertyInfo(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_DeviceChannelLayout, &ptype, &psize,
                                      &pflags);
    AudioStreamBasicDescription summary;
    memset(&summary, 0, sizeof(summary));
    OSErr i2 = QTGetMovieProperty(movie, kQTPropertyClass_Audio, kQTAudioPropertyID_SummaryASBD, sizeof(summary), &summary,
                                  &used);
    printf("device layout info %d size ok %d summary format %d rate %.0f channels %lu\n", i1, psize >= 12, i2,
           summary.mSampleRate, (unsigned long)summary.mChannelsPerFrame);
    Boolean on = 0;
    OSStatus m1 = SetMovieAudioVolumeMeteringEnabled(movie, kQTAudioMeter_DeviceMix, true);
    GetMovieAudioVolumeMeteringEnabled(movie, kQTAudioMeter_DeviceMix, &on);
    OSStatus m2 = SetMovieAudioVolumeMeteringEnabled(movie, kQTAudioMeter_StereoMix, true);
    printf("volume metering %ld on %d stereo mix %ld\n", (long)m1, on, (long)m2);
    struct {
        UInt32 n;
        Float32 level[2];
    } avg = {2, {1, 1}}, peak = {2, {1, 1}};
    err = GetMovieAudioVolumeLevels(movie, kQTAudioMeter_DeviceMix, (QTAudioVolumeLevels *)&avg,
                                    (QTAudioVolumeLevels *)&peak);
    printf("levels err %ld %.0f %.0f\n", (long)err, avg.level[0], peak.level[1]);
    UInt32 bands = 8, count = 0;
    OSStatus f1 = SetMovieAudioFrequencyMeteringNumBands(movie, kQTAudioMeter_StereoMix, &bands);
    GetMovieAudioFrequencyMeteringNumBands(movie, kQTAudioMeter_StereoMix, &count);
    Float32 freqs[8];
    memset(freqs, 0, sizeof(freqs));
    OSStatus f2 = GetMovieAudioFrequencyMeteringBandFrequencies(movie, kQTAudioMeter_StereoMix, bands, freqs);
    int rising = bands > 0;
    for (UInt32 k = 1; k < bands && k < 8; ++k) rising &= freqs[k] > freqs[k - 1];
    printf("frequency bands %ld in range %d count matches %d frequencies %ld rising %d\n", (long)f1,
           bands > 0 && bands <= 8, count == bands, (long)f2, rising && freqs[0] > 0);
    on = 0;
    SetTrackAudioVolumeMeteringEnabled(snd, true);
    GetTrackAudioVolumeMeteringEnabled(snd, &on);
    avg.level[0] = 1;
    err = GetTrackAudioVolumeLevels(snd, (QTAudioVolumeLevels *)&avg, NULL);
    printf("track metering on %d levels err %ld %.0f\n", on, (long)err, avg.level[0]);
    printf("without sound: metering %ld bands %ld\n",
           (long)SetMovieAudioVolumeMeteringEnabled(other, kQTAudioMeter_DeviceMix, true),
           (long)SetMovieAudioFrequencyMeteringNumBands(other, kQTAudioMeter_StereoMix, &bands));
    DisposeMovie(other);
    DisposeMovie(movie);
}

static long connection_speed(void)
{
    QTAtomContainer prefs = NULL;
    OSErr err = GetQuickTimePreference(ConnectionSpeedPrefsType, &prefs);
    long speed = -1;
    if (!err && prefs) {
        QTAtom atom = QTFindChildByID(prefs, kParentAtomIsContainer, ConnectionSpeedPrefsType, 1, NULL);
        long size = 0;
        Ptr p = NULL;
        QTLockContainer(prefs);
        QTGetAtomDataPtr(prefs, atom, &size, &p);
        if (p && size == sizeof(ConnectionSpeedPrefsRecord)) speed = ((ConnectionSpeedPrefsRecord *)p)->connectionSpeed;
        QTDisposeAtomContainer(prefs);
    }
    return err ? err : speed;
}

static void settings(void)
{
    printf("default connection speed %ld\n", connection_speed());
    QTAtomContainer prefs = NULL;
    QTNewAtomContainer(&prefs);
    ConnectionSpeedPrefsRecord rec = {kDataRate256kbpsRate};
    QTInsertChild(prefs, kParentAtomIsContainer, ConnectionSpeedPrefsType, 1, 0, sizeof(rec), &rec, NULL);
    OSErr err = SetQuickTimePreference(ConnectionSpeedPrefsType, prefs);
    long speed = 0;
    OSErr q = QTGetConnectionSpeedFromPrefs(&speed);
    printf("set preference %d now %ld from prefs %d %ld\n", err, connection_speed(), q, speed);
    QTDisposeAtomContainer(prefs);

    static const unsigned char type[] = {6, 'm', 'y', 't', 'y', 'p', 'e'};
    Handle k1 = NewHandle(3), k2 = NewHandle(3);
    memcpy(*k1, "abc", 3);
    memcpy(*k2, "def", 3);
    OSErr r1 = QTRegisterAccessKey((unsigned char *)type, 0, k1);
    OSErr r2 = QTRegisterAccessKey((unsigned char *)type, 0, k1);
    OSErr r3 = QTRegisterAccessKey((unsigned char *)type, kAccessKeySystemFlag, k2);
    QTAtomContainer keys = NULL;
    OSErr g = QTGetAccessKeys((unsigned char *)type, 0, &keys);
    long size = 0;
    Ptr p = NULL;
    short n = keys ? QTCountChildrenOfType(keys, kParentAtomIsContainer, kAccessKeyAtomType) : -1;
    if (keys) {
        QTLockContainer(keys);
        QTGetAtomDataPtr(keys, QTFindChildByIndex(keys, kParentAtomIsContainer, kAccessKeyAtomType, 1, NULL), &size, &p);
    }
    printf("access keys register %d %d %d get %d count %d first \"%.*s\"\n", r1, r2, r3, g, n, p ? (int)size : 0,
           p ? p : "");
    if (keys) QTDisposeAtomContainer(keys);
    OSErr u = QTUnregisterAccessKey((unsigned char *)type, 0, k1);
    keys = NULL;
    QTGetAccessKeys((unsigned char *)type, 0, &keys);
    printf("unregister %d count %d\n", u, keys ? QTCountChildrenOfType(keys, kParentAtomIsContainer, kAccessKeyAtomType) : -1);
    if (keys) QTDisposeAtomContainer(keys);
    static const unsigned char none[] = {4, 'n', 'o', 'n', 'e'};
    keys = NULL;
    g = QTGetAccessKeys((unsigned char *)none, 0, &keys);
    printf("no keys %d container %d count %d\n", g, keys != NULL,
           keys ? QTCountChildrenOfType(keys, kParentAtomIsContainer, kAccessKeyAtomType) : -1);

    Movie movie = video_movie(1);
    QTRestrictionSet set = (QTRestrictionSet)1;
    UInt32 seed = 7, ids = 7;
    OSErr rr = QTGetMovieRestrictions(movie, &set, &seed);
    OSErr rs = QTGetSupportedRestrictions(kQTRestrictionClassSave, &ids);
    long classes = 7, seed2 = 7;
    printf("restrictions %d set %d supported %d %lu info on none %d\n", rr, set == NULL, rs, (unsigned long)ids,
           QTRestrictionsGetInfo(NULL, &classes, &seed2));
    DisposeMovie(movie);

    Boolean is = 7;
    long isize = sizeof(is);
    OSErr m1 = QTGetMIMETypeInfo("video/quicktime", 15, kQTGetMIMETypeInfoIsQuickTimeMovieType, &is, &isize);
    printf("mime quicktime %d %d size %ld", m1, is, isize);
    is = 7;
    QTGetMIMETypeInfo("application/x-quicktimeplayer", 29, kQTGetMIMETypeInfoIsQuickTimeMovieType, &is, &isize);
    printf(" player %d", is);
    is = 7;
    QTGetMIMETypeInfo("audio/mpeg", 10, kQTGetMIMETypeInfoIsQuickTimeMovieType, &is, &isize);
    printf(" mpeg %d unknown selector %d\n", is, QTGetMIMETypeInfo("audio/mpeg", 10, 'zzzz', &is, &isize));

    QTUUID a, b;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    OSErr c1 = QTCreateUUID(&a, 0), c2 = QTCreateUUID(&b, 0);
    printf("uuid err %d %d equal self %d equal other %d variant %d\n", c1, c2, QTEqualUUIDs(&a, &a),
           QTEqualUUIDs(&a, &b), (a.data4[0] & 0xC0) == 0x80);

    void *bw = NULL;
    printf("bandwidth request %d reference %d release %d\n",
           QTBandwidthRequest(0, NULL, NULL, (QTBandwidthReference *)&bw, 0), bw != NULL,
           QTBandwidthRelease((QTBandwidthReference)bw, 0));
    CheckQuickTimeRegistration(NULL, 0);
}

static void full_screen(void)
{
    Ptr state = NULL;
    short w = 0, h = 0;
    OSErr err = BeginFullScreen(&state, NULL, &w, &h, NULL, NULL, fullScreenPreflightSize);
    Rect main = (*GetMainDevice())->gdRect;
    printf("preflight err %d size matches %d\n", err, w == main.right - main.left && h == main.bottom - main.top);
    WindowRef win = NULL;
    w = h = 0;
    state = NULL;
    err = BeginFullScreen(&state, NULL, &w, &h, &win, NULL, fullScreenDontChangeMenuBar);
    Rect bounds = {0, 0, 0, 0};
    if (win) GetWindowBounds(win, kWindowContentRgn, &bounds);
    printf("full screen err %d state %d window %d covers %d\n", err, state != NULL, win != NULL,
           bounds.right - bounds.left == main.right - main.left && bounds.bottom - bounds.top == main.bottom - main.top);
    printf("end full screen %d\n", state ? EndFullScreen(state, 0) : -1);
}

static Handle movie_bytes;
static pascal OSErr get_movie(long offset, long size, void *data, void *refcon)
{
    Handle h = (Handle)refcon;
    if (offset < 0 || offset + size > GetHandleSize(h)) return eofErr;
    memcpy(data, *h + offset, size);
    return noErr;
}

static int spec_for(const char *path, FSSpec *spec)
{
    char dir[1024];
    strncpy(dir, path, sizeof(dir));
    char *slash = strrchr(dir, '/');
    *slash = 0;
    FSRef ref;
    if (FSPathMakeRef((const UInt8 *)dir, &ref, NULL)) return -1;
    FSCatalogInfo info;
    FSSpec dirspec;
    FSGetCatalogInfo(&ref, kFSCatInfoNodeID, &info, NULL, &dirspec, NULL);
    Str255 name;
    name[0] = (unsigned char)strlen(slash + 1);
    memcpy(name + 1, slash + 1, name[0]);
    OSErr err = FSMakeFSSpec(dirspec.vRefNum, info.nodeID, name, spec);
    return err == fnfErr ? 0 : err;
}

static void write_wave(const char *path)
{
    FILE *f = fopen(path, "wb");
    unsigned char header[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                0x40, 0x1F, 0, 0, 0x80, 0x3E, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 0, 0, 0, 0};
    unsigned data = 16000;
    header[40] = (unsigned char)data;
    header[41] = (unsigned char)(data >> 8);
    unsigned riff = 36 + data;
    header[4] = (unsigned char)riff;
    header[5] = (unsigned char)(riff >> 8);
    fwrite(header, 1, 44, f);
    for (unsigned k = 0; k < data; ++k) fputc(0, f);
    fclose(f);
}

static void files(void)
{
    Movie movie = video_movie(3);
    movie_bytes = NewHandle(0);
    PutMovieIntoHandle(movie, movie_bytes);
    Movie m2 = NULL;
    Boolean changed = 7;
    OSErr err = NewMovieFromUserProc(&m2, newMovieActive, &changed, NewGetMovieUPP(get_movie), movie_bytes, NULL, 0);
    printf("user proc movie err %d movie %d duration %ld tracks %ld\n", err, m2 != NULL, m2 ? (long)GetMovieDuration(m2) : -1,
           m2 ? GetMovieTrackCount(m2) : -1);
    if (m2) DisposeMovie(m2);

    SetMovieSelection(movie, 0, 0);
    err = PasteHandleIntoMovie(movie_bytes, 'moov', movie, 0, NULL);
    printf("paste handle err %d duration %ld\n", err, (long)GetMovieDuration(movie));
    printf("scrap movie %d\n", IsScrapMovie(GetMovieIndTrack(movie, 1)) == NULL);
    DisposeMovie(movie);

    const char *tmp = getenv("TMPDIR");
    char wav[1024], mov[1024], shortcut[1024];
    snprintf(wav, sizeof(wav), "%sservices.wav", tmp);
    snprintf(mov, sizeof(mov), "%sservices.mov", tmp);
    snprintf(shortcut, sizeof(shortcut), "%sshortcut.mov", tmp);
    unlink(mov);
    unlink(shortcut);
    write_wave(wav);
    FSSpec in, out, sc;
    int e1 = spec_for(wav, &in), e2 = spec_for(mov, &out), e3 = spec_for(shortcut, &sc);
    short resID = 99;
    err = ConvertFileToMovieFile(&in, &out, 'TVOD', smSystemScript, &resID, createMovieFileDeleteCurFile, 0, NULL, 0);
    printf("specs %d %d %d convert err %d res id %d exists %d\n", e1, e2, e3, err, resID, access(mov, F_OK) == 0);
    short ref = 0;
    Movie converted = NULL;
    short id = 0;
    if (!OpenMovieFile(&out, &ref, fsRdPerm)) {
        NewMovieFromFile(&converted, ref, &id, NULL, newMovieActive, NULL);
        CloseMovieFile(ref);
    }
    printf("converted movie %d duration %ld ms tracks %ld sound %d\n", converted != NULL,
           converted ? (long)(GetMovieDuration(converted) * 1000LL / GetMovieTimeScale(converted)) : -1, converted ? GetMovieTrackCount(converted) : -1,
           converted ? GetMovieIndTrackType(converted, 1, SoundMediaType, movieTrackMediaType) != NULL : 0);
    if (converted) DisposeMovie(converted);

    Handle target = NULL;
    OSType ttype = 0;
    CFStringRef p = CFStringCreateWithCString(NULL, mov, kCFStringEncodingUTF8);
    QTNewDataReferenceFromFullPathCFString(p, kQTPOSIXPathStyle, 0, &target, &ttype);
    CFRelease(p);
    err = CreateShortcutMovieFile(&sc, 'TVOD', smSystemScript, createMovieFileDeleteCurFile, target, ttype);
    Movie via = NULL;
    if (!err && !OpenMovieFile(&sc, &ref, fsRdPerm)) {
        NewMovieFromFile(&via, ref, &id, NULL, newMovieActive, NULL);
        CloseMovieFile(ref);
    }
    printf("shortcut err %d opens %d duration %ld ms\n", err, via != NULL,
           via ? (long)(GetMovieDuration(via) * 1000LL / GetMovieTimeScale(via)) : -1);
    if (via) DisposeMovie(via);

    AliasHandle alias = NULL;
    err = QTNewAlias(&out, &alias, false);
    FSRef resolved;
    Boolean was = 0;
    char path[1024] = "";
    OSErr r = alias ? FSResolveAlias(NULL, alias, &resolved, &was) : -1;
    if (!r) FSRefMakePath(&resolved, (UInt8 *)path, sizeof(path));
    printf("alias err %d resolve %d same %d\n", err, r, strstr(path, "services.mov") != NULL);
}

int main(void)
{
    EnterMovies();
    audio();
    settings();
    full_screen();
    files();
    printf("done\n");
    return 0;
}
