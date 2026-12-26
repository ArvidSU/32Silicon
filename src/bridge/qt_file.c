#include "qt_movie.h"
#include "carbon_files.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

#include <CoreFoundation/CoreFoundation.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <pthread.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <unistd.h>
#include <zlib.h>

enum { EXPORT_SCALE = 600 };

enum {
    createMovieFileDeleteCurFile = (int32_t)(1u << 31),
    createMovieFileDontCreateMovie = 1 << 30,
    createMovieFileDontOpenFile = 1 << 29,
    createMovieFileDontCreateResFile = 1 << 28,
    newMovieActive = 1 << 0,
    newMovieDontAutoAlternates = 1 << 3,
    flattenAddMovieToDataFork = 1 << 0,
    flattenActiveTracksOnly = 1 << 2,
    flattenFSSpecPtrIsDataRefRecordPtr = 1 << 4,
    flattenCompressMovieResource = 1 << 5,
    flattenForceMovieResourceBeforeMovieData = 1 << 6,
    movieInDataForkResID = -1,
    MovieResourceType = QT_FOURCC('m', 'o', 'o', 'v'),
    fnOpnErr = -38,
    resNotFound = -192,
    addResFailed = -194,
    wfFileNotFound = -2021,
    movieProgressOpen = 0,
    movieProgressUpdatePercent = 1,
    movieProgressClose = 2,
    progressOpFlatten = 1,
    progressOpExportMovie = 12,
    userCanceledErr = -128,
    noExportProcAvailableErr = -2089,
    MovieFileType = QT_FOURCC('M', 'o', 'o', 'V'),
    VideoMediaType = QT_FOURCC('v', 'i', 'd', 'e'),
    SoundMediaType = QT_FOURCC('s', 'o', 'u', 'n'),
    kQTPropertyClass_DataLocation = QT_FOURCC('d', 'l', 'o', 'c'),
    kQTDataLocationPropertyID_DataReference = QT_FOURCC('d', 'r', 'e', 'f'),
    kQTDataLocationPropertyID_CFStringNativePath = QT_FOURCC('c', 'f', 'n', 'p'),
    kQTDataLocationPropertyID_CFStringPosixPath = QT_FOURCC('c', 'f', 'p', 'p'),
    kQTDataLocationPropertyID_CFStringHFSPath = QT_FOURCC('c', 'f', 'h', 'p'),
    kQTDataLocationPropertyID_CFStringWindowsPath = QT_FOURCC('c', 'f', 'w', 'p'),
    kQTDataLocationPropertyID_CFURL = QT_FOURCC('c', 'f', 'u', 'r'),
    kQTDataLocationPropertyID_QTDataHandler = QT_FOURCC('q', 't', 'd', 'h'),
    kQTPropertyClass_NewMovieProperty = QT_FOURCC('m', 'p', 'r', 'p'),
    kQTNewMoviePropertyID_DefaultDataRef = QT_FOURCC('d', 'd', 'r', 'f'),
    kQTNewMoviePropertyID_Active = QT_FOURCC('a', 'c', 't', 'v'),
    kQTNewMoviePropertyID_DontInteractWithUser = QT_FOURCC('i', 'n', 't', 'n'),
    kQTDataLocationPropertyID_Scrap = QT_FOURCC('s', 'c', 'r', 'p'),
    kQTDataLocationPropertyID_LegacyMovieResourceHandle = QT_FOURCC('r', 'e', 'z', 'h'),
    kQTDataLocationPropertyID_ResourceFork = QT_FOURCC('r', 'f', 'r', 'k'),
    kQTDataLocationPropertyID_DataFork = QT_FOURCC('d', 'f', 'r', 'k'),
    kQTPropertyClass_Context = QT_FOURCC('c', 't', 'x', 't'),
    kQTContextPropertyID_AudioContext = QT_FOURCC('a', 'u', 'd', 'i'),
    kQTContextPropertyID_VisualContext = QT_FOURCC('v', 'i', 's', 'u'),
    kQTPropertyClass_MovieResourceLocator = QT_FOURCC('r', 'l', 'o', 'c'),
    kQTMovieResourceLocatorPropertyID_LegacyResID = QT_FOURCC('r', 'e', 'z', 'i'),
    kQTMovieResourceLocatorPropertyID_FileOffset = QT_FOURCC('f', 'o', 'f', 'f'),
    kQTPropertyClass_MovieInstantiation = QT_FOURCC('m', 'i', 'n', 's'),
    kQTPropertyArrayElementUnprocessedErr = -9465,
    kDataHSetDataRefSelect = 0x000a,
    kDataHOpenForWriteSelect = 0x0005,
    kDataHOpenForReadSelect = 0x0008,
    kDataHCanWrite = 1 << 3,
    wrPermErr = -61,
    dskFulErr = -34,
    dataRefSelfReference = 1,
    fsWrPerm = 2,
    fsRdWrPerm = 3,
    fsRdWrShPerm = 4,
};

#define ATOM(a, b, c, d) QT_FOURCC(a, b, c, d)

static pthread_mutex_t lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER;

static void canonical(const char *path, char *out, size_t size)
{
    char resolved[PATH_MAX];
    if (realpath(path, resolved)) {
        strlcpy(out, resolved, size);
        return;
    }
    char copy[PATH_MAX], leaf[PATH_MAX];
    strlcpy(copy, path, sizeof(copy));
    strlcpy(leaf, path, sizeof(leaf));
    char *directory = dirname(copy), *name = basename(leaf);
    if (realpath(directory, resolved)) snprintf(out, size, "%s/%s", resolved, name);
    else strlcpy(out, path, size);
}

struct writer {
    char path[PATH_MAX];
    int fd;
    int64_t mdat;
    struct writer *next;
};

static struct writer *writers;

static struct writer *writer_for(const char *path, int create)
{
    char clean[PATH_MAX];
    canonical(path, clean, sizeof(clean));
    for (struct writer *w = writers; w; w = w->next) {
        if (!strcmp(w->path, clean)) return w;
    }
    if (!create) return NULL;
    int fd = open(clean, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return NULL;
    struct writer *w = calloc(1, sizeof(*w));
    strlcpy(w->path, clean, sizeof(w->path));
    w->fd = fd;
    w->mdat = -1;
    w->next = writers;
    writers = w;
    return w;
}

static int write_all(int fd, const void *bytes, size_t size, int64_t offset)
{
    const uint8_t *p = bytes;
    while (size) {
        ssize_t n = pwrite(fd, p, size, offset);
        if (n <= 0) return 0;
        p += n;
        size -= (size_t)n;
        offset += n;
    }
    return 1;
}

static void close_mdat(struct writer *w)
{
    if (w->mdat < 0) return;
    int64_t end = lseek(w->fd, 0, SEEK_END);
    int64_t size = end - w->mdat;
    uint8_t header[16];
    if (size <= 0xffffffffLL) {
        qt_put32(header, (uint32_t)size);
        write_all(w->fd, header, 4, w->mdat);
    } else {
        qt_put32(header, 1);
        qt_put32(header + 4, ATOM('m', 'd', 'a', 't'));
        qt_put64(header + 8, (uint64_t)(end - (w->mdat - 8)));
        write_all(w->fd, header, 16, w->mdat - 8);
    }
    w->mdat = -1;
}

int qt_file_append(const char *path, const void *bytes, uint32_t size, int64_t *offset)
{
    pthread_mutex_lock(&lock);
    struct writer *w = writer_for(path, 1);
    if (!w) {
        pthread_mutex_unlock(&lock);
        return 0;
    }
    int64_t end = lseek(w->fd, 0, SEEK_END);
    if (w->mdat < 0) {
        uint8_t header[16];
        qt_put32(header, 8);
        qt_put32(header + 4, ATOM('w', 'i', 'd', 'e'));
        qt_put32(header + 8, 8);
        qt_put32(header + 12, ATOM('m', 'd', 'a', 't'));
        if (!write_all(w->fd, header, 16, end)) {
            pthread_mutex_unlock(&lock);
            return 0;
        }
        w->mdat = end + 8;
        end += 16;
    }
    int ok = write_all(w->fd, bytes, size, end);
    *offset = end;
    if (ok && end + size - w->mdat <= 0xffffffffLL) {
        uint8_t length[4];
        qt_put32(length, (uint32_t)(end + size - w->mdat));
        write_all(w->fd, length, 4, w->mdat);
    }
    pthread_mutex_unlock(&lock);
    return ok;
}

void qt_file_close(const char *path)
{
    pthread_mutex_lock(&lock);
    for (struct writer **p = &writers; *p; p = &(*p)->next) {
        char clean[PATH_MAX];
        canonical(path, clean, sizeof(clean));
        if (!strcmp((*p)->path, clean)) {
            struct writer *w = *p;
            close_mdat(w);
            close(w->fd);
            *p = w->next;
            free(w);
            break;
        }
    }
    pthread_mutex_unlock(&lock);
}

void qt_file_forget(const char *path)
{
    pthread_mutex_lock(&lock);
    char clean[PATH_MAX];
    canonical(path, clean, sizeof(clean));
    for (struct writer **p = &writers; *p; p = &(*p)->next) {
        if (!strcmp((*p)->path, clean)) {
            struct writer *w = *p;
            close(w->fd);
            *p = w->next;
            free(w);
            break;
        }
    }
    pthread_mutex_unlock(&lock);
}

static void finish_data(const char *path)
{
    pthread_mutex_lock(&lock);
    struct writer *w = writer_for(path, 0);
    if (w) close_mdat(w);
    pthread_mutex_unlock(&lock);
}

int qt_file_read(const char *path, int64_t offset, void *bytes, uint32_t size)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    ssize_t n = pread(fd, bytes, size, offset);
    close(fd);
    return n == (ssize_t)size;
}

struct buf {
    uint8_t *p;
    size_t n, cap;
};

static void reserve(struct buf *b, size_t extra)
{
    if (b->n + extra <= b->cap) return;
    while (b->n + extra > b->cap) b->cap = b->cap ? b->cap * 2 : 4096;
    b->p = realloc(b->p, b->cap);
}

static void put8(struct buf *b, uint8_t v)
{
    reserve(b, 1);
    b->p[b->n++] = v;
}

static void put16(struct buf *b, uint16_t v)
{
    reserve(b, 2);
    qt_put16(b->p + b->n, v);
    b->n += 2;
}

static void put32(struct buf *b, uint32_t v)
{
    reserve(b, 4);
    qt_put32(b->p + b->n, v);
    b->n += 4;
}

static void put64(struct buf *b, uint64_t v)
{
    reserve(b, 8);
    qt_put64(b->p + b->n, v);
    b->n += 8;
}

static void put_bytes(struct buf *b, const void *bytes, size_t size)
{
    reserve(b, size);
    if (size) memcpy(b->p + b->n, bytes, size);
    b->n += size;
}

static size_t open_atom(struct buf *b, uint32_t type)
{
    size_t start = b->n;
    put32(b, 0);
    put32(b, type);
    return start;
}

static void close_atom(struct buf *b, size_t start) { qt_put32(b->p + start, (uint32_t)(b->n - start)); }

static void put_matrix(struct buf *b, const int32_t m[9])
{
    for (int k = 0; k < 9; ++k) put32(b, (uint32_t)m[k]);
}

static void swap_at(uint8_t *d, uint32_t size, uint32_t offset, int width)
{
    if (offset + (uint32_t)width > size) return;
    uint8_t t[8];
    memcpy(t, d + offset, (size_t)width);
    for (int k = 0; k < width; ++k) d[offset + (uint32_t)k] = t[width - 1 - k];
}

static void swap_fields(uint8_t *d, uint32_t size, const uint8_t (*fields)[2], size_t count)
{
    for (size_t k = 0; k < count; ++k) swap_at(d, size, fields[k][0], fields[k][1]);
}

static const uint8_t header_fields[][2] = {{0, 4}, {4, 4}, {8, 4}, {12, 2}, {14, 2}};
static const uint8_t image_fields[][2] = {{16, 2}, {18, 2}, {20, 4}, {24, 4}, {28, 4}, {32, 2}, {34, 2},
                                          {36, 4}, {40, 4}, {44, 4}, {48, 2}, {82, 2}, {84, 2}};
static const uint8_t text_fields[][2] = {{16, 4}, {20, 4}, {24, 2}, {26, 2}, {28, 2}, {30, 2}, {32, 2}, {34, 2}, {36, 2},
                                         {38, 4}, {42, 2}, {44, 2}, {46, 2}, {50, 2}, {52, 2}, {54, 2}, {56, 2}};
static const uint8_t timecode_fields[][2] = {{16, 4}, {20, 4}, {24, 4}, {28, 4}};
static const uint8_t sprite_fields[][2] = {{16, 4}, {20, 4}, {24, 4}};
static const uint8_t sound_fields[][2] = {{16, 2}, {18, 2}, {20, 4}, {24, 2}, {26, 2}, {28, 2}, {30, 2}, {32, 4}};
static const uint8_t sound_v1_fields[][2] = {{36, 4}, {40, 4}, {44, 4}, {48, 4}};
static const uint8_t sound_v2_fields[][2] = {{16, 2}, {18, 2}, {20, 4}, {24, 2}, {26, 2}, {28, 2}, {30, 2},
                                             {32, 4}, {36, 4}, {40, 8}, {48, 4}, {52, 4}, {56, 4}, {60, 4},
                                             {64, 4}, {68, 4}};

static void swap_description(uint32_t media_type, uint8_t *d, uint32_t size, int from_file)
{
    swap_fields(d, size, header_fields, sizeof(header_fields) / sizeof(header_fields[0]));
    if (media_type == VideoMediaType && size >= 86) {
        swap_fields(d, size, image_fields, sizeof(image_fields) / sizeof(image_fields[0]));
    } else if (media_type == QT_FOURCC('t', 'e', 'x', 't')) {
        swap_fields(d, size, text_fields, sizeof(text_fields) / sizeof(text_fields[0]));
    } else if (media_type == QT_FOURCC('t', 'm', 'c', 'd')) {
        swap_fields(d, size, timecode_fields, sizeof(timecode_fields) / sizeof(timecode_fields[0]));
    } else if (media_type == QT_FOURCC('s', 'p', 'r', 't')) {
        swap_fields(d, size, sprite_fields, sizeof(sprite_fields) / sizeof(sprite_fields[0]));
    } else if (media_type == SoundMediaType && size >= 36) {
        int16_t version;
        if (from_file) version = (int16_t)qt_be16(d + 16);
        else memcpy(&version, d + 16, 2);
        if (version == 2 && size >= 72) {
            swap_fields(d, size, sound_v2_fields, sizeof(sound_v2_fields) / sizeof(sound_v2_fields[0]));
        } else {
            swap_fields(d, size, sound_fields, sizeof(sound_fields) / sizeof(sound_fields[0]));
            if (version == 1 && size >= 52)
                swap_fields(d, size, sound_v1_fields, sizeof(sound_v1_fields) / sizeof(sound_v1_fields[0]));
        }
    }
}

void qt_swap_image_description(uint8_t *d, uint32_t size) { swap_description(VideoMediaType, d, size, 1); }

static int same_file(const char *a, const char *b)
{
    char x[PATH_MAX], y[PATH_MAX];
    canonical(a, x, sizeof(x));
    canonical(b, y, sizeof(y));
    return !strcmp(x, y);
}

struct entry {
    uint32_t desc, dref;
};

static void write_stbl(struct buf *b, const struct qt_media *md)
{
    size_t stbl = open_atom(b, ATOM('s', 't', 'b', 'l'));
    struct entry *entries = NULL;
    int nentries = 0;
    int *run_entry = calloc((size_t)md->nruns + 1, sizeof(int));
    for (int k = 0; k < md->nruns; ++k) {
        int found = 0;
        for (int e = 0; e < nentries && !found; ++e) {
            if (entries[e].desc == md->runs[k].desc && entries[e].dref == md->runs[k].dref) found = e + 1;
        }
        if (!found) {
            entries = realloc(entries, (size_t)(nentries + 1) * sizeof(*entries));
            entries[nentries].desc = md->runs[k].desc;
            entries[nentries].dref = md->runs[k].dref;
            found = ++nentries;
        }
        run_entry[k] = found;
    }
    for (int d = 1; d <= md->ndescs; ++d) {
        int used = 0;
        for (int e = 0; e < nentries; ++e) used |= entries[e].desc == (uint32_t)d;
        if (!used) {
            entries = realloc(entries, (size_t)(nentries + 1) * sizeof(*entries));
            int16_t dref = 1;
            if (md->descs[d - 1].size >= 16) memcpy(&dref, md->descs[d - 1].bytes + 14, 2);
            entries[nentries].desc = (uint32_t)d;
            entries[nentries].dref = (uint32_t)(dref > 0 ? dref : 1);
            ++nentries;
        }
    }
    size_t stsd = open_atom(b, ATOM('s', 't', 's', 'd'));
    put32(b, 0);
    put32(b, (uint32_t)nentries);
    for (int e = 0; e < nentries; ++e) {
        const struct qt_blob *desc = &md->descs[entries[e].desc - 1];
        uint32_t size = desc->size < 16 ? 16 : desc->size;
        uint8_t *copy = calloc(1, size);
        memcpy(copy, desc->bytes, desc->size);
        uint32_t length = size;
        memcpy(copy, &length, 4);
        int16_t dref = (int16_t)entries[e].dref;
        memcpy(copy + 14, &dref, 2);
        swap_description(md->type, copy, size, 0);
        put_bytes(b, copy, size);
        free(copy);
    }
    close_atom(b, stsd);

    size_t stts = open_atom(b, ATOM('s', 't', 't', 's'));
    put32(b, 0);
    size_t count_at = b->n;
    put32(b, 0);
    uint32_t n = 0;
    for (int k = 0; k < md->nruns;) {
        int32_t duration = md->runs[k].duration / (int32_t)qt_run_each(&md->runs[k]);
        uint64_t count = 0;
        for (; k < md->nruns && md->runs[k].duration / (int32_t)qt_run_each(&md->runs[k]) == duration; ++k)
            count += (uint64_t)md->runs[k].count * qt_run_each(&md->runs[k]);
        put32(b, (uint32_t)count);
        put32(b, (uint32_t)duration);
        ++n;
    }
    qt_put32(b->p + count_at, n);
    close_atom(b, stts);

    int offsets = 0, unsynced = 0;
    for (int k = 0; k < md->nruns; ++k) {
        offsets |= md->runs[k].display_offset != 0;
        unsynced |= (md->runs[k].flags & 1) != 0;
    }
    if (offsets) {
        size_t ctts = open_atom(b, ATOM('c', 't', 't', 's'));
        put32(b, 0);
        put32(b, (uint32_t)md->nruns);
        for (int k = 0; k < md->nruns; ++k) {
            put32(b, md->runs[k].count);
            put32(b, (uint32_t)md->runs[k].display_offset);
        }
        close_atom(b, ctts);
    }
    if (unsynced) {
        size_t stss = open_atom(b, ATOM('s', 't', 's', 's'));
        put32(b, 0);
        count_at = b->n;
        put32(b, 0);
        n = 0;
        for (int k = 0; k < md->nruns; ++k) {
            if (md->runs[k].flags & 1) continue;
            for (uint32_t i = 0; i < md->runs[k].count; ++i) {
                put32(b, (uint32_t)(md->runs[k].first + i + 1));
                ++n;
            }
        }
        qt_put32(b->p + count_at, n);
        close_atom(b, stss);
    }

    size_t stsc = open_atom(b, ATOM('s', 't', 's', 'c'));
    put32(b, 0);
    count_at = b->n;
    put32(b, 0);
    n = 0;
    uint32_t last_count = 0, last_entry = 0;
    for (int k = 0; k < md->nruns; ++k) {
        uint32_t in_chunk = md->runs[k].count * qt_run_each(&md->runs[k]);
        if (k && in_chunk == last_count && (uint32_t)run_entry[k] == last_entry) continue;
        put32(b, (uint32_t)k + 1);
        put32(b, in_chunk);
        put32(b, (uint32_t)run_entry[k]);
        last_count = in_chunk;
        last_entry = (uint32_t)run_entry[k];
        ++n;
    }
    qt_put32(b->p + count_at, n);
    close_atom(b, stsc);

    size_t stsz = open_atom(b, ATOM('s', 't', 's', 'z'));
    put32(b, 0);
    int constant = 1, packed = 0;
    for (int k = 0; k < md->nruns; ++k) {
        constant &= md->runs[k].size == md->runs[0].size;
        packed |= md->runs[k].each > 1;
    }
    constant |= packed;
    put32(b, packed ? 1 : constant && md->nruns ? md->runs[0].size : 0);
    put32(b, (uint32_t)qt_media_sample_count(md));
    if (!constant) {
        for (int k = 0; k < md->nruns; ++k) {
            for (uint32_t i = 0; i < md->runs[k].count; ++i) put32(b, md->runs[k].size);
        }
    }
    close_atom(b, stsz);

    int large = 0;
    for (int k = 0; k < md->nruns; ++k)
        large |= md->runs[k].offset + (int64_t)md->runs[k].size * md->runs[k].count > 0xffffffffLL;
    size_t stco = open_atom(b, large ? ATOM('c', 'o', '6', '4') : ATOM('s', 't', 'c', 'o'));
    put32(b, 0);
    put32(b, (uint32_t)md->nruns);
    for (int k = 0; k < md->nruns; ++k) {
        if (large) put64(b, (uint64_t)md->runs[k].offset);
        else put32(b, (uint32_t)md->runs[k].offset);
    }
    close_atom(b, stco);
    free(entries);
    free(run_entry);
    close_atom(b, stbl);
}

static void put_pascal(struct buf *b, const char *text)
{
    size_t n = strlen(text);
    put8(b, (uint8_t)n);
    put_bytes(b, text, n);
}

static void write_hdlr(struct buf *b, uint32_t type, uint32_t subtype, const char *name)
{
    size_t hdlr = open_atom(b, ATOM('h', 'd', 'l', 'r'));
    put32(b, 0);
    put32(b, type);
    put32(b, subtype);
    put32(b, ATOM('a', 'p', 'p', 'l'));
    put32(b, 0);
    put32(b, 0);
    put_pascal(b, name);
    close_atom(b, hdlr);
}

static void write_udta_owner(struct buf *b, uint32_t ud, uint32_t owner)
{
    uint32_t size, itunes_size = 0;
    uint8_t *bytes = qt_userdata_serialize(ud, &size);
    uint8_t *itunes = owner ? qt_metadata_atom(owner, QT_FOURCC('i', 't', 'm', 's'), &itunes_size) : NULL;
    if (size || itunes_size) {
        size_t udta = open_atom(b, ATOM('u', 'd', 't', 'a'));
        put_bytes(b, bytes, size);
        if (itunes_size) put_bytes(b, itunes, itunes_size);
        close_atom(b, udta);
    }
    free(bytes);
    free(itunes);
}

static void write_meta(struct buf *b, uint32_t owner)
{
    uint32_t size = 0;
    uint8_t *bytes = qt_metadata_atom(owner, QT_FOURCC('m', 'd', 't', 'a'), &size);
    if (size) put_bytes(b, bytes, size);
    free(bytes);
}

static uint32_t clamp32(int64_t v) { return v < 0 ? 0 : v > 0xffffffffLL ? 0xffffffffu : (uint32_t)v; }

static void write_media(struct buf *b, const struct qt_media *md, const char *target)
{
    size_t mdia = open_atom(b, ATOM('m', 'd', 'i', 'a'));
    size_t mdhd = open_atom(b, ATOM('m', 'd', 'h', 'd'));
    put32(b, 0);
    put32(b, md->created);
    put32(b, md->modified);
    put32(b, (uint32_t)md->scale);
    put32(b, clamp32(md->duration));
    put16(b, (uint16_t)md->language);
    put16(b, (uint16_t)md->quality);
    close_atom(b, mdhd);
    write_hdlr(b, ATOM('m', 'h', 'l', 'r'), md->type, qt_media_handler_name(md->type));
    size_t minf = open_atom(b, ATOM('m', 'i', 'n', 'f'));
    if (md->type == VideoMediaType) {
        size_t vmhd = open_atom(b, ATOM('v', 'm', 'h', 'd'));
        put32(b, 1);
        put16(b, (uint16_t)md->graphics_mode);
        for (int k = 0; k < 3; ++k) put16(b, md->op_color[k]);
        close_atom(b, vmhd);
    } else if (md->type == SoundMediaType) {
        size_t smhd = open_atom(b, ATOM('s', 'm', 'h', 'd'));
        put32(b, 0);
        put16(b, (uint16_t)md->balance);
        put16(b, 0);
        close_atom(b, smhd);
    } else {
        size_t gmhd = open_atom(b, ATOM('g', 'm', 'h', 'd'));
        size_t gmin = open_atom(b, ATOM('g', 'm', 'i', 'n'));
        put32(b, 0);
        put16(b, 0x40);
        put16(b, 0x8000);
        put16(b, 0x8000);
        put16(b, 0x8000);
        put16(b, 0);
        put16(b, 0);
        close_atom(b, gmin);
        close_atom(b, gmhd);
    }
    uint32_t first_type = md->ndrefs ? md->drefs[0].type : rAliasType;
    write_hdlr(b, ATOM('d', 'h', 'l', 'r'), first_type, "Apple Alias Data Handler");
    size_t dinf = open_atom(b, ATOM('d', 'i', 'n', 'f'));
    size_t dref = open_atom(b, ATOM('d', 'r', 'e', 'f'));
    put32(b, 0);
    put32(b, (uint32_t)(md->ndrefs ? md->ndrefs : 1));
    if (!md->ndrefs) {
        size_t entry = open_atom(b, rAliasType);
        put32(b, 1);
        close_atom(b, entry);
    }
    for (int k = 0; k < md->ndrefs; ++k) {
        const struct qt_dref *d = &md->drefs[k];
        size_t entry = open_atom(b, d->type);
        if (target && d->has_path && same_file(d->path, target)) {
            put32(b, 1);
        } else {
            put32(b, 0);
            put_bytes(b, d->bytes, d->size);
        }
        close_atom(b, entry);
    }
    close_atom(b, dref);
    close_atom(b, dinf);
    write_stbl(b, md);
    if (md->minf_extra.size) put_bytes(b, md->minf_extra.bytes, md->minf_extra.size);
    close_atom(b, minf);
    write_udta_owner(b, md->userdata, md->handle);
    write_meta(b, md->handle);
    if (md->extra.size) put_bytes(b, md->extra.bytes, md->extra.size);
    close_atom(b, mdia);
}

static void write_track(struct buf *b, const struct qt_track *t, const char *target)
{
    size_t trak = open_atom(b, ATOM('t', 'r', 'a', 'k'));
    size_t tkhd = open_atom(b, ATOM('t', 'k', 'h', 'd'));
    put32(b, (t->enabled ? 1u : 0u) | (t->usage ? t->usage & 0xEu : 0xEu));
    put32(b, t->created);
    put32(b, t->modified);
    put32(b, t->id);
    put32(b, 0);
    put32(b, clamp32(qt_track_duration(t)));
    put32(b, 0);
    put32(b, 0);
    put16(b, (uint16_t)t->layer);
    put16(b, (uint16_t)t->alternate);
    put16(b, (uint16_t)t->volume);
    put16(b, 0);
    put_matrix(b, t->matrix);
    put32(b, (uint32_t)t->width);
    put32(b, (uint32_t)t->height);
    close_atom(b, tkhd);
    if (t->nedits) {
        size_t edts = open_atom(b, ATOM('e', 'd', 't', 's'));
        size_t elst = open_atom(b, ATOM('e', 'l', 's', 't'));
        put32(b, 0);
        put32(b, (uint32_t)t->nedits);
        for (int k = 0; k < t->nedits; ++k) {
            put32(b, clamp32(t->edits[k].duration));
            put32(b, (uint32_t)t->edits[k].media_time);
            put32(b, (uint32_t)t->edits[k].rate);
        }
        close_atom(b, elst);
        close_atom(b, edts);
    }
    int refs = 0;
    for (int k = 0; k < t->ntrefs; ++k) refs |= t->trefs[k].count > 0;
    if (refs) {
        size_t tref = open_atom(b, ATOM('t', 'r', 'e', 'f'));
        for (int k = 0; k < t->ntrefs; ++k) {
            if (!t->trefs[k].count) continue;
            size_t entry = open_atom(b, t->trefs[k].type);
            for (int j = 0; j < t->trefs[k].count; ++j) put32(b, t->trefs[k].ids[j]);
            close_atom(b, entry);
        }
        close_atom(b, tref);
    }
    if (t->media) write_media(b, t->media, target);
    if (t->media && t->media->input_map && s32_handle_size(t->media->input_map) > 12) {
        size_t imap = open_atom(b, ATOM('i', 'm', 'a', 'p'));
        put_bytes(b, (uint8_t *)qt_handle_data(t->media->input_map) + 12, s32_handle_size(t->media->input_map) - 12);
        close_atom(b, imap);
    }
    write_udta_owner(b, t->userdata, t->handle);
    write_meta(b, t->handle);
    if (t->extra.size) put_bytes(b, t->extra.bytes, t->extra.size);
    close_atom(b, trak);
}

static void write_moov(struct buf *b, const struct qt_movie *m, const char *target, int flattened)
{
    size_t moov = open_atom(b, ATOM('m', 'o', 'o', 'v'));
    size_t mvhd = open_atom(b, ATOM('m', 'v', 'h', 'd'));
    put32(b, 0);
    put32(b, m->created);
    put32(b, m->modified);
    put32(b, (uint32_t)m->scale);
    put32(b, clamp32(qt_movie_duration(m)));
    put32(b, (uint32_t)m->preferred_rate);
    put16(b, (uint16_t)m->preferred_volume);
    for (int k = 0; k < 10; ++k) put8(b, 0);
    put_matrix(b, m->matrix);
    put32(b, (uint32_t)m->preview_time);
    put32(b, (uint32_t)m->preview_duration);
    put32(b, (uint32_t)m->poster);
    put32(b, (uint32_t)m->selection_time);
    put32(b, (uint32_t)m->selection_duration);
    put32(b, flattened ? 0 : (uint32_t)qt_timebase_value(m->timebase, m->scale));
    put32(b, m->next_track_id);
    close_atom(b, mvhd);
    for (int k = 0; k < m->ntracks; ++k) {
        write_track(b, m->tracks[k], target);
    }
    write_udta_owner(b, m->userdata, m->handle);
    write_meta(b, m->handle);
    if (m->extra.size) put_bytes(b, m->extra.bytes, m->extra.size);
    close_atom(b, moov);
}

static int compress_moov(struct buf *b)
{
    uLongf bound = compressBound((uLong)b->n);
    uint8_t *packed = malloc(bound);
    if (compress2(packed, &bound, b->p, (uLong)b->n, Z_BEST_COMPRESSION) != Z_OK) {
        free(packed);
        return 0;
    }
    struct buf out = {0};
    size_t moov = open_atom(&out, ATOM('m', 'o', 'o', 'v'));
    size_t cmov = open_atom(&out, ATOM('c', 'm', 'o', 'v'));
    size_t dcom = open_atom(&out, ATOM('d', 'c', 'o', 'm'));
    put32(&out, ATOM('z', 'l', 'i', 'b'));
    close_atom(&out, dcom);
    size_t cmvd = open_atom(&out, ATOM('c', 'm', 'v', 'd'));
    put32(&out, (uint32_t)b->n);
    put_bytes(&out, packed, bound);
    close_atom(&out, cmvd);
    close_atom(&out, cmov);
    close_atom(&out, moov);
    free(packed);
    free(b->p);
    *b = out;
    return 1;
}

static void migrate_memory(struct qt_movie *m, const char *path)
{
    uint8_t *alias = NULL;
    uint32_t alias_size = 0;
    for (int k = 0; k < m->ntracks; ++k) {
        struct qt_media *md = m->tracks[k]->media;
        for (int d = 0; md && d < md->ndrefs; ++d) {
            struct qt_dref *ref = &md->drefs[d];
            if (ref->type != HandleDataHandlerSubType || !ref->owned || ref->size < 4) continue;
            uint32_t h;
            memcpy(&h, ref->bytes, 4);
            int64_t base = 0;
            uint32_t size = s32_handle_size(h);
            uint8_t *copy = malloc(size ? size : 1);
            if (size) memcpy(copy, qt_handle_data(h), size);
            int ok = qt_file_append(path, copy, size, &base);
            free(copy);
            if (!ok) continue;
            for (int r = 0; r < md->nruns; ++r) {
                if (md->runs[r].dref == (uint32_t)d + 1) md->runs[r].offset += base;
            }
            s32_handle_dispose(h);
            if (!alias) alias = qt_alias_record(path, &alias_size);
            free(ref->bytes);
            ref->bytes = malloc(alias_size);
            memcpy(ref->bytes, alias, alias_size);
            ref->size = alias_size;
            ref->type = rAliasType;
            ref->owned = 0;
            ref->has_path = 1;
            strlcpy(ref->path, path, sizeof(ref->path));
        }
    }
    free(alias);
}

static int find_moov(const char *path, int64_t *offset, uint64_t *size)
{
    int fd = open(path, O_RDONLY), found = 0;
    struct stat st;
    if (fd < 0) return 0;
    int64_t end = fstat(fd, &st) ? 0 : st.st_size;
    uint8_t header[16];
    for (int64_t at = 0; !found && at + 8 <= end && pread(fd, header, 16, at) >= 8;) {
        uint64_t length = qt_be32(header);
        if (length == 1) length = qt_be64(header + 8);
        else if (!length) length = (uint64_t)(end - at);
        if (length < 8 || length > (uint64_t)(end - at)) break;
        found = qt_be32(header + 4) == ATOM('m', 'o', 'o', 'v');
        *offset = at;
        *size = length;
        at += (int64_t)length;
    }
    close(fd);
    return found;
}

static struct buf movie_atom(struct qt_movie *m, const char *path)
{
    migrate_memory(m, path);
    finish_data(path);
    struct buf b = {0};
    write_moov(&b, m, path, 0);
    return b;
}

static void saved_in(struct qt_movie *m, const char *path)
{
    if (!m->has_path || !same_file(m->path, path)) {
        uint32_t size;
        uint8_t *alias = qt_alias_record(path, &size);
        qt_movie_set_default_ref(m, rAliasType, alias, size, 1);
        free(alias);
    }
    m->writable = 1;
}

static int32_t save_movie(struct qt_movie *m, const char *path, int update)
{
    struct buf b = movie_atom(m, path);
    pthread_mutex_lock(&lock);
    struct writer *w = writer_for(path, 1);
    if (!w) {
        pthread_mutex_unlock(&lock);
        free(b.p);
        return ioErr;
    }
    int64_t at = lseek(w->fd, 0, SEEK_END);
    int64_t old = 0;
    uint64_t old_size = 0;
    if (update && find_moov(path, &old, &old_size)) {
        if (b.n == old_size || (b.n + 8 <= old_size && old_size <= UINT32_MAX)) {
            at = old;
            if (b.n < old_size) {
                uint8_t gap[8];
                qt_put32(gap, (uint32_t)(old_size - b.n));
                qt_put32(gap + 4, ATOM('f', 'r', 'e', 'e'));
                write_all(w->fd, gap, 8, old + (int64_t)b.n);
            }
        } else {
            uint8_t type[4];
            qt_put32(type, ATOM('f', 'r', 'e', 'e'));
            write_all(w->fd, type, 4, old + 4);
        }
    }
    int ok = write_all(w->fd, b.p, b.n, at);
    pthread_mutex_unlock(&lock);
    if (ok) {
        saved_in(m, path);
        m->moov_offset = at;
        m->moov_size = (uint32_t)b.n;
        if (update) qt_movie_mark_saved(m);
    }
    free(b.p);
    return ok ? noErr : ioErr;
}

struct reader {
    const uint8_t *p;
    uint32_t n;
};

static int child(const uint8_t *data, uint32_t size, uint32_t *at, uint32_t *type, const uint8_t **body,
                 uint32_t *body_size)
{
    if (*at + 8 > size) return 0;
    uint64_t length = qt_be32(data + *at);
    uint32_t header = 8;
    *type = qt_be32(data + *at + 4);
    if (length == 1) {
        if (*at + 16 > size) return 0;
        length = qt_be64(data + *at + 8);
        header = 16;
    } else if (length == 0) {
        length = size - *at;
    }
    if (length < header || *at + length > size) return 0;
    *body = data + *at + header;
    *body_size = (uint32_t)(length - header);
    *at += (uint32_t)length;
    return 1;
}

static const uint8_t *find_child(const uint8_t *data, uint32_t size, uint32_t want, uint32_t *body_size)
{
    uint32_t at = 0, type, length;
    const uint8_t *body;
    while (child(data, size, &at, &type, &body, &length)) {
        if (type == want) {
            *body_size = length;
            return body;
        }
    }
    return NULL;
}

static void read_matrix(const uint8_t *p, int32_t m[9])
{
    for (int k = 0; k < 9; ++k) m[k] = (int32_t)qt_be32(p + 4 * k);
}

struct table {
    const uint8_t *p;
    uint32_t count;
};

static struct table table_of(const uint8_t *body, uint32_t size, uint32_t entry)
{
    struct table t = {NULL, 0};
    if (!body || size < 8) return t;
    t.count = qt_be32(body + 4);
    if ((uint64_t)t.count * entry > size - 8) t.count = (size - 8) / entry;
    t.p = body + 8;
    return t;
}

static void read_stbl(struct qt_media *md, const uint8_t *stbl, uint32_t size)
{
    uint32_t n;
    const uint8_t *stsd = find_child(stbl, size, ATOM('s', 't', 's', 'd'), &n);
    if (stsd && n >= 8) {
        uint32_t count = qt_be32(stsd + 4), at = 8;
        for (uint32_t k = 0; k < count && at + 16 <= n; ++k) {
            uint32_t length = qt_be32(stsd + at);
            if (length < 16 || at + length > n) break;
            uint8_t *copy = malloc(length);
            memcpy(copy, stsd + at, length);
            swap_description(md->type, copy, length, 1);
            md->descs = realloc(md->descs, (size_t)(md->ndescs + 1) * sizeof(*md->descs));
            md->descs[md->ndescs].bytes = copy;
            md->descs[md->ndescs].size = length;
            ++md->ndescs;
            at += length;
        }
    }
    uint32_t sizes_n = 0, stco_n = 0, co64_n = 0, stsc_n = 0, stts_n = 0, stss_n = 0, ctts_n = 0, stz2_n = 0;
    const uint8_t *stsz = find_child(stbl, size, ATOM('s', 't', 's', 'z'), &sizes_n);
    const uint8_t *stz2 = find_child(stbl, size, ATOM('s', 't', 'z', '2'), &stz2_n);
    const uint8_t *stco = find_child(stbl, size, ATOM('s', 't', 'c', 'o'), &stco_n);
    const uint8_t *co64 = find_child(stbl, size, ATOM('c', 'o', '6', '4'), &co64_n);
    struct table stsc = table_of(find_child(stbl, size, ATOM('s', 't', 's', 'c'), &stsc_n), stsc_n, 12);
    struct table stts = table_of(find_child(stbl, size, ATOM('s', 't', 't', 's'), &stts_n), stts_n, 8);
    const uint8_t *stss_body = find_child(stbl, size, ATOM('s', 't', 's', 's'), &stss_n);
    struct table stss = table_of(stss_body, stss_n, 4);
    struct table ctts = table_of(find_child(stbl, size, ATOM('c', 't', 't', 's'), &ctts_n), ctts_n, 8);
    struct table chunks = co64 ? table_of(co64, co64_n, 8) : table_of(stco, stco_n, 4);
    uint32_t constant = 0, total = 0, field = 32;
    const uint8_t *table = NULL;
    if (stsz && sizes_n >= 12) {
        constant = qt_be32(stsz + 4);
        total = qt_be32(stsz + 8);
        table = stsz + 12;
        if (!constant && (uint64_t)total * 4 > sizes_n - 12) total = (sizes_n - 12) / 4;
    } else if (stz2 && stz2_n >= 12) {
        field = stz2[7];
        total = qt_be32(stz2 + 8);
        table = stz2 + 12;
        if (field != 4 && field != 8 && field != 16) field = 8;
        if ((uint64_t)total * field / 8 > stz2_n - 12) total = (uint32_t)((uint64_t)(stz2_n - 12) * 8 / field);
    }
    uint32_t stts_index = 0, stts_left = stts.count ? qt_be32(stts.p) : 0;
    uint32_t ctts_index = 0, ctts_left = ctts.count ? qt_be32(ctts.p) : 0;
    uint32_t stss_index = 0, sample = 0, stsc_index = 0;
    for (uint32_t chunk = 1; chunk <= chunks.count && sample < total; ++chunk) {
        while (stsc_index + 1 < stsc.count && qt_be32(stsc.p + 12 * (stsc_index + 1)) <= chunk) ++stsc_index;
        uint32_t per_chunk = stsc.count ? qt_be32(stsc.p + 12 * stsc_index + 4) : 1;
        uint32_t desc = stsc.count ? qt_be32(stsc.p + 12 * stsc_index + 8) : 1;
        int64_t offset = co64 ? (int64_t)qt_be64(chunks.p + 8 * (chunk - 1)) : qt_be32(chunks.p + 4 * (chunk - 1));
        uint32_t dref = 1;
        if (desc >= 1 && (int)desc <= md->ndescs && md->descs[desc - 1].size >= 16) {
            int16_t index;
            memcpy(&index, md->descs[desc - 1].bytes + 14, 2);
            dref = index > 0 ? (uint32_t)index : 1;
        }
        uint32_t each = 1, frame = 0;
        int fixed = constant && qt_media_unit(md, desc, &each, &frame);
        if (fixed && each > 1) {
            uint32_t left = per_chunk < total - sample ? per_chunk : total - sample;
            int32_t duration = stts.count ? (int32_t)qt_be32(stts.p + 4) : 1;
            struct qt_run run = {offset, frame, duration * (int32_t)each, left / each, desc, dref, 0, 0, 0, 0, each};
            qt_media_append_run(md, &run);
            run.offset += (int64_t)frame * run.count;
            run.count = left % each != 0;
            run.each = left % each;
            run.duration = duration * (int32_t)run.each;
            qt_media_append_run(md, &run);
            sample += left;
            continue;
        }
        if (constant != 1) frame = 0;
        for (uint32_t i = 0; i < per_chunk && sample < total; ++i, ++sample) {
            uint32_t bytes = constant;
            if (frame) bytes = frame;
            else if (!constant && table) {
                if (field == 32) bytes = qt_be32(table + 4 * sample);
                else if (field == 16) bytes = qt_be16(table + 2 * sample);
                else if (field == 8) bytes = table[sample];
                else bytes = (table[sample / 2] >> (sample & 1 ? 0 : 4)) & 15;
            }
            while (stts_left == 0 && stts_index + 1 < stts.count) stts_left = qt_be32(stts.p + 8 * ++stts_index);
            int32_t duration = stts.count ? (int32_t)qt_be32(stts.p + 8 * stts_index + 4) : 1;
            if (stts_left) --stts_left;
            int32_t display = 0;
            if (ctts.count) {
                while (ctts_left == 0 && ctts_index + 1 < ctts.count) ctts_left = qt_be32(ctts.p + 8 * ++ctts_index);
                display = (int32_t)qt_be32(ctts.p + 8 * ctts_index + 4);
                if (ctts_left) --ctts_left;
            }
            uint32_t flags = 0;
            if (stss_body) {
                while (stss_index < stss.count && qt_be32(stss.p + 4 * stss_index) < sample + 1) ++stss_index;
                if (stss_index >= stss.count || qt_be32(stss.p + 4 * stss_index) != sample + 1) flags = 1;
            }
            struct qt_run run = {offset, bytes, duration, 1, desc, dref, flags, display, 0, 0, 0};
            qt_media_append_run(md, &run);
            offset += bytes;
        }
    }
}

static void set_dref_self(struct qt_media *md, const uint8_t *body, uint32_t size, uint32_t type,
                          const struct qt_blob *self, uint32_t self_type)
{
    if (size >= 4 && (qt_be32(body) & 1)) {
        int index = self && self->size ? qt_media_add_dref_raw(md, self_type, self->bytes, self->size)
                                       : qt_media_add_dref_raw(md, type, NULL, 0);
        md->drefs[index - 1].attributes = dataRefSelfReference;
        return;
    }
    qt_media_add_dref_raw(md, type, size > 4 ? body + 4 : NULL, size > 4 ? size - 4 : 0);
}

static void read_media(struct qt_media *md, const uint8_t *mdia, uint32_t size, const struct qt_blob *self,
                       uint32_t self_type)
{
    uint32_t at = 0, type, n;
    const uint8_t *body;
    struct buf extra = {0};
    while (child(mdia, size, &at, &type, &body, &n)) {
        if (type == ATOM('m', 'd', 'h', 'd') && n >= 24) {
            int v1 = body[0] == 1 && n >= 36;
            md->created = v1 ? (uint32_t)qt_be64(body + 4) : qt_be32(body + 4);
            md->modified = v1 ? (uint32_t)qt_be64(body + 12) : qt_be32(body + 8);
            md->scale = (int32_t)qt_be32(body + (v1 ? 20 : 12));
            if (md->scale <= 0) md->scale = 600;
            md->language = (int16_t)qt_be16(body + (v1 ? 32 : 20));
            md->quality = (int16_t)qt_be16(body + (v1 ? 34 : 22));
        } else if (type == ATOM('h', 'd', 'l', 'r') && n >= 12) {
            if (qt_be32(body + 4) == ATOM('m', 'h', 'l', 'r') || !qt_be32(body + 4)) md->type = qt_be32(body + 8);
        } else if (type == ATOM('m', 'i', 'n', 'f')) {
            uint32_t mat = 0, mtype, mn;
            const uint8_t *mbody;
            struct buf minf_extra = {0};
            while (child(body, n, &mat, &mtype, &mbody, &mn)) {
                if (mtype == ATOM('d', 'i', 'n', 'f')) {
                    uint32_t dn;
                    const uint8_t *dref = find_child(mbody, mn, ATOM('d', 'r', 'e', 'f'), &dn);
                    if (dref && dn >= 8) {
                        uint32_t count = qt_be32(dref + 4), dat = 8;
                        for (uint32_t k = 0; k < count; ++k) {
                            uint32_t etype, en;
                            const uint8_t *ebody;
                            if (!child(dref, dn, &dat, &etype, &ebody, &en)) break;
                            set_dref_self(md, ebody, en, etype, self, self_type);
                        }
                    }
                } else if (mtype == ATOM('s', 't', 'b', 'l')) {
                    read_stbl(md, mbody, mn);
                } else if (mtype == ATOM('s', 'm', 'h', 'd') && mn >= 8) {
                    md->balance = (int16_t)qt_be16(mbody + 4);
                } else if (mtype == ATOM('v', 'm', 'h', 'd') && mn >= 12) {
                    md->graphics_mode = (int16_t)qt_be16(mbody + 4);
                    for (int k = 0; k < 3; ++k) md->op_color[k] = qt_be16(mbody + 6 + 2 * k);
                } else if (mtype != ATOM('v', 'm', 'h', 'd') && mtype != ATOM('s', 'm', 'h', 'd') &&
                           mtype != ATOM('g', 'm', 'h', 'd') && mtype != ATOM('h', 'd', 'l', 'r')) {
                    put_bytes(&minf_extra, mbody - 8, mn + 8);
                }
            }
            qt_blob_set(&md->minf_extra, minf_extra.p, (uint32_t)minf_extra.n);
            free(minf_extra.p);
        } else if (type == ATOM('u', 'd', 't', 'a')) {
            qt_userdata_parse(md->userdata, body, n);
            qt_metadata_take_itunes(md->handle, md->userdata);
        } else if (type == ATOM('m', 'e', 't', 'a')) {
            qt_metadata_load(md->handle, body, n);
        } else {
            put_bytes(&extra, body - 8, n + 8);
        }
    }
    qt_blob_set(&md->extra, extra.p, (uint32_t)extra.n);
    free(extra.p);
}

static void read_track(struct qt_movie *m, const uint8_t *trak, uint32_t size, const struct qt_blob *self,
                       uint32_t self_type)
{
    uint32_t n;
    const uint8_t *tkhd = find_child(trak, size, ATOM('t', 'k', 'h', 'd'), &n);
    uint32_t id = 0;
    if (tkhd && n >= 84 && tkhd[0] == 0) id = qt_be32(tkhd + 12);
    else if (tkhd && n >= 96 && tkhd[0] == 1) id = qt_be32(tkhd + 20);
    struct qt_track *t = qt_track_new(m, id);
    if (tkhd && n >= 84) {
        int v1 = tkhd[0] == 1 && n >= 96;
        const uint8_t *p = tkhd + (v1 ? 12 : 0);
        t->enabled = (qt_be32(tkhd) & 1) != 0;
        t->usage = qt_be32(tkhd) & 0xE;
        if (!t->usage) t->usage = 0xE;
        t->created = v1 ? (uint32_t)qt_be64(tkhd + 4) : qt_be32(tkhd + 4);
        t->modified = v1 ? (uint32_t)qt_be64(tkhd + 12) : qt_be32(tkhd + 8);
        t->layer = (int16_t)qt_be16(p + 32);
        t->alternate = (int16_t)qt_be16(p + 34);
        t->volume = (int16_t)qt_be16(p + 36);
        read_matrix(p + 40, t->matrix);
        t->width = (int32_t)qt_be32(p + 76);
        t->height = (int32_t)qt_be32(p + 80);
    }
    uint32_t at = 0, type;
    const uint8_t *body;
    struct buf extra = {0};
    int have_edits = 0;
    const uint8_t *imap = NULL;
    uint32_t imap_size = 0;
    while (child(trak, size, &at, &type, &body, &n)) {
        if (type == ATOM('e', 'd', 't', 's')) {
            uint32_t en;
            const uint8_t *elst = find_child(body, n, ATOM('e', 'l', 's', 't'), &en);
            if (elst && en >= 8) {
                int v1 = elst[0] == 1;
                uint32_t entry = v1 ? 20 : 12;
                struct table list = table_of(elst, en, entry);
                for (uint32_t k = 0; k < list.count; ++k) {
                    const uint8_t *e = list.p + entry * k;
                    struct qt_edit edit;
                    edit.duration = v1 ? (int64_t)qt_be64(e) : qt_be32(e);
                    edit.media_time = v1 ? (int32_t)(int64_t)qt_be64(e + 8) : (int32_t)qt_be32(e + 4);
                    edit.rate = (int32_t)qt_be32(e + (v1 ? 16 : 8));
                    t->edits = realloc(t->edits, (size_t)(t->nedits + 1) * sizeof(*t->edits));
                    t->edits[t->nedits++] = edit;
                }
                have_edits = 1;
            }
        } else if (type == ATOM('t', 'r', 'e', 'f')) {
            uint32_t rat = 0, rtype, rn;
            const uint8_t *rbody;
            while (child(body, n, &rat, &rtype, &rbody, &rn)) {
                t->trefs = realloc(t->trefs, (size_t)(t->ntrefs + 1) * sizeof(*t->trefs));
                struct qt_tref *r = &t->trefs[t->ntrefs++];
                r->type = rtype;
                r->count = (int)(rn / 4);
                r->ids = malloc((size_t)(r->count ? r->count : 1) * sizeof(uint32_t));
                for (int k = 0; k < r->count; ++k) r->ids[k] = qt_be32(rbody + 4 * k);
            }
        } else if (type == ATOM('m', 'd', 'i', 'a')) {
            struct qt_media *md = qt_media_new(t, 0, 600);
            read_media(md, body, n, self, self_type);
        } else if (type == ATOM('u', 'd', 't', 'a')) {
            qt_userdata_parse(t->userdata, body, n);
            qt_metadata_take_itunes(t->handle, t->userdata);
        } else if (type == ATOM('m', 'e', 't', 'a')) {
            qt_metadata_load(t->handle, body, n);
        } else if (type == ATOM('i', 'm', 'a', 'p')) {
            imap = body;
            imap_size = n;
        } else if (type != ATOM('t', 'k', 'h', 'd')) {
            put_bytes(&extra, body - 8, n + 8);
        }
    }
    if (imap && t->media) {
        uint8_t *container = calloc(1, 12 + imap_size);
        memcpy(container + 12, imap, imap_size);
        t->media->input_map = qt_handle_from(container, 12 + imap_size);
        free(container);
    } else if (imap) {
        put_bytes(&extra, imap - 8, imap_size + 8);
    }
    qt_blob_set(&t->extra, extra.p, (uint32_t)extra.n);
    free(extra.p);
    if (!have_edits && t->media && t->media->duration) {
        struct qt_edit edit = {qt_rescale(t->media->duration, t->media->scale, m->scale), 0, 0x10000};
        t->edits = malloc(sizeof(*t->edits));
        t->edits[0] = edit;
        t->nedits = 1;
    }
}

static int32_t parse_moov(struct qt_movie *m, const uint8_t *moov, uint32_t size, const struct qt_blob *self,
                          uint32_t self_type, int depth)
{
    uint32_t n;
    const uint8_t *cmov = find_child(moov, size, ATOM('c', 'm', 'o', 'v'), &n);
    if (cmov && depth < 2) {
        uint32_t dn, vn;
        const uint8_t *dcom = find_child(cmov, n, ATOM('d', 'c', 'o', 'm'), &dn);
        const uint8_t *cmvd = find_child(cmov, n, ATOM('c', 'm', 'v', 'd'), &vn);
        if (!dcom || dn < 4 || qt_be32(dcom) != ATOM('z', 'l', 'i', 'b') || !cmvd || vn < 4) return unknownFormatErr;
        uLongf expanded = qt_be32(cmvd);
        uint8_t *inner = malloc(expanded ? expanded : 1);
        if (uncompress(inner, &expanded, cmvd + 4, vn - 4) != Z_OK) {
            free(inner);
            return unknownFormatErr;
        }
        uint32_t at = 0, type, length;
        const uint8_t *body;
        int32_t err = invalidMovie;
        while (child(inner, (uint32_t)expanded, &at, &type, &body, &length)) {
            if (type == ATOM('m', 'o', 'o', 'v')) {
                err = parse_moov(m, body, length, self, self_type, depth + 1);
                break;
            }
        }
        free(inner);
        return err;
    }
    const uint8_t *mvhd = find_child(moov, size, ATOM('m', 'v', 'h', 'd'), &n);
    if (!mvhd || n < 100) return invalidMovie;
    int v1 = mvhd[0] == 1 && n >= 112;
    const uint8_t *p = mvhd + (v1 ? 12 : 0);
    m->created = v1 ? (uint32_t)qt_be64(mvhd + 4) : qt_be32(mvhd + 4);
    m->modified = v1 ? (uint32_t)qt_be64(mvhd + 12) : qt_be32(mvhd + 8);
    m->scale = (int32_t)qt_be32(mvhd + (v1 ? 20 : 12));
    if (m->scale <= 0) m->scale = 600;
    m->preferred_rate = (int32_t)qt_be32(p + 20);
    m->preferred_volume = (int16_t)qt_be16(p + 24);
    qt_movie_set_volume(m, m->preferred_volume);
    read_matrix(p + 36, m->matrix);
    m->preview_time = (int32_t)qt_be32(p + 72);
    m->preview_duration = (int32_t)qt_be32(p + 76);
    m->poster = (int32_t)qt_be32(p + 80);
    m->selection_time = (int32_t)qt_be32(p + 84);
    m->selection_duration = (int32_t)qt_be32(p + 88);
    uint32_t next = qt_be32(p + 96);
    uint32_t at = 0, type;
    const uint8_t *body;
    struct buf extra = {0};
    while (child(moov, size, &at, &type, &body, &n)) {
        if (type == ATOM('t', 'r', 'a', 'k')) read_track(m, body, n, self, self_type);
        else if (type == ATOM('u', 'd', 't', 'a')) {
            qt_userdata_parse(m->userdata, body, n);
            qt_metadata_take_itunes(m->handle, m->userdata);
        } else if (type == ATOM('m', 'e', 't', 'a')) qt_metadata_load(m->handle, body, n);
        else if (type != ATOM('m', 'v', 'h', 'd')) put_bytes(&extra, body - 8, n + 8);
    }
    qt_blob_set(&m->extra, extra.p, (uint32_t)extra.n);
    free(extra.p);
    if (next > m->next_track_id) m->next_track_id = next;
    qt_movie_set_bounds(m);
    qt_timebase_set_value(m->timebase, (int32_t)qt_be32(p + 92), m->scale);
    qt_movie_mark_saved(m);
    return noErr;
}

static int32_t reference_movie(const uint8_t *rmra, uint32_t size, int16_t flags, uint32_t *out)
{
    static _Thread_local int depth;
    uint32_t at = 0, type, n;
    const uint8_t *body;
    int32_t err = noMovieFound;
    if (depth > 4) return err;
    ++depth;
    while (err && child(rmra, size, &at, &type, &body, &n)) {
        if (type != ATOM('r', 'm', 'd', 'a')) continue;
        uint32_t dn;
        const uint8_t *rdrf = find_child(body, n, ATOM('r', 'd', 'r', 'f'), &dn);
        if (!rdrf || dn < 12) continue;
        uint32_t ref_type = qt_be32(rdrf + 4), ref_size = qt_be32(rdrf + 8);
        if (ref_size > dn - 12) continue;
        char path[PATH_MAX];
        if (!qt_dataref_bytes_path(ref_type, rdrf + 12, ref_size, path, sizeof(path))) continue;
        err = qt_movie_from_file(path, ref_type, rdrf + 12, ref_size, flags, out);
    }
    --depth;
    return err;
}

static int32_t movie_from_bytes(const uint8_t *bytes, uint32_t size, uint32_t self_type, const uint8_t *self_bytes,
                                uint32_t self_size, int16_t flags, int64_t base, uint32_t *out)
{
    uint32_t at = 0, type, n;
    const uint8_t *body;
    while (child(bytes, size, &at, &type, &body, &n)) {
        if (type != ATOM('m', 'o', 'o', 'v')) continue;
        uint32_t rn;
        const uint8_t *rmra = find_child(body, n, ATOM('r', 'm', 'r', 'a'), &rn);
        uint32_t mn;
        if (rmra && !find_child(body, n, ATOM('m', 'v', 'h', 'd'), &mn)) return reference_movie(rmra, rn, flags, out);
        struct qt_movie *m = qt_movie_new((flags & newMovieActive) != 0);
        struct qt_blob self = {(uint8_t *)self_bytes, self_size};
        int32_t err = parse_moov(m, body, n, self_size ? &self : NULL, self_type, 0);
        if (err) {
            qt_movie_dispose(m);
            return err;
        }
        if (self_size) qt_movie_set_default_ref(m, self_type, self_bytes, self_size, 0);
        if (!(flags & newMovieDontAutoAlternates)) qt_movie_select_alternates(m, 0);
        qt_movie_mark_saved(m);
        m->moov_offset = base + (body - 8 - bytes);
        m->moov_size = n + 8;
        *out = m->handle;
        return noErr;
    }
    return noMovieFound;
}

static int32_t read_moov_at(int fd, int64_t offset, int64_t end, uint8_t **moov, uint32_t *size, int64_t *moov_offset)
{
    while (offset + 8 <= end) {
        uint8_t header[16];
        if (pread(fd, header, 8, offset) != 8) break;
        uint64_t length = qt_be32(header);
        uint32_t type = qt_be32(header + 4), head = 8;
        if (length == 1) {
            if (pread(fd, header + 8, 8, offset + 8) != 8) break;
            length = qt_be64(header + 8);
            head = 16;
        } else if (length == 0) {
            length = (uint64_t)(end - offset);
        }
        if (length < head) break;
        if (type == ATOM('m', 'o', 'o', 'v') && length < (1u << 30)) {
            uint8_t *bytes = malloc((size_t)length);
            if (pread(fd, bytes, (size_t)length, offset) != (ssize_t)length) {
                free(bytes);
                break;
            }
            if (head == 16) {
                qt_put32(bytes + 8, (uint32_t)length - 8);
                qt_put32(bytes + 12, ATOM('m', 'o', 'o', 'v'));
                memmove(bytes, bytes + 8, (size_t)length - 8);
                length -= 8;
            }
            *moov = bytes;
            *size = (uint32_t)length;
            *moov_offset = offset;
            return noErr;
        }
        offset += (int64_t)length;
    }
    return noMovieFound;
}

static int32_t movie_from_path(const char *path, uint32_t dataref_type, const uint8_t *dataref, uint32_t dataref_size,
                               int16_t flags, int16_t *id, uint8_t name[256], uint32_t *movie)
{
    finish_data(path);
    int fd = open(path, O_RDONLY);
    if (fd < 0) return errno == ENOENT ? fnfErr : couldNotResolveDataRef;
    struct stat st;
    fstat(fd, &st);
    uint8_t *moov = NULL;
    uint32_t size = 0;
    int64_t offset = 0;
    int32_t err = noErr;
    int found = *id == movieInDataForkResID ? -1 : s32_resource_fork_read(path, MovieResourceType, id, name, &moov, &size);
    if (found == 0 && *id) {
        err = resNotFound;
    } else if (found <= 0) {
        *id = movieInDataForkResID;
        err = read_moov_at(fd, 0, st.st_size, &moov, &size, &offset);
    }
    close(fd);
    if (found <= 0 && (!err || err == noMovieFound) && qt_import_can(path)) *id = 0;
    if (err == noMovieFound && !*id) return qt_import_path(path, flags, movie);
    if (err) return err;
    uint8_t *alias = NULL;
    uint32_t alias_size = 0;
    if (!dataref || !dataref_size) {
        alias = qt_alias_record(path, &alias_size);
        dataref = alias;
        dataref_size = alias_size;
        dataref_type = rAliasType;
    }
    err = movie_from_bytes(moov, size, dataref_type, dataref, dataref_size, flags, offset, movie);
    free(moov);
    free(alias);
    return err;
}

int32_t qt_movie_from_file(const char *path, uint32_t dataref_type, const uint8_t *dataref, uint32_t dataref_size,
                           int16_t flags, uint32_t *movie)
{
    int16_t id = 0;
    uint8_t name[256];
    return movie_from_path(path, dataref_type, dataref, dataref_size, flags, &id, name, movie);
}

static void finish(struct gcall *c, int32_t err)
{
    qt_set_error(err);
    R32(c, (uint32_t)err);
}

static uint8_t *handle_copy(uint32_t h, uint32_t *size)
{
    *size = s32_handle_size(h);
    uint8_t *bytes = malloc(*size ? *size : 1);
    if (*size) memcpy(bytes, qt_handle_data(h), *size);
    return bytes;
}

static void set_file_type(const char *path, uint32_t creator)
{
    uint8_t info[32];
    s32_finder_info_read(path, info);
    qt_put32(info, MovieFileType);
    if (creator) qt_put32(info + 4, creator);
    s32_finder_info_write(path, info);
}

static int32_t create_file(const char *path, int32_t flags, uint32_t creator)
{
    qt_file_forget(path);
    int fd = open(path, O_RDWR | O_CREAT | ((flags & createMovieFileDeleteCurFile) ? O_TRUNC : 0), 0644);
    if (fd < 0) return errno == ENOENT ? fnfErr : errno == EACCES ? permErr : ioErr;
    close(fd);
    if (flags & createMovieFileDeleteCurFile) removexattr(path, XATTR_RESOURCEFORK_NAME, 0);
    if (!(flags & createMovieFileDontCreateResFile)) s32_resource_fork_create(path);
    set_file_type(path, creator);
    return noErr;
}

static struct qt_movie *new_file_movie(const char *path, int active)
{
    struct qt_movie *m = qt_movie_new(active);
    uint32_t size;
    uint8_t *alias = qt_alias_record(path, &size);
    qt_movie_set_default_ref(m, rAliasType, alias, size, 1);
    free(alias);
    return m;
}

static int16_t open_movie_file(const char *path, int8_t permission)
{
    int16_t refnum = s32_resource_fork_open(path, permission, 1);
    int fd = -1;
    if (refnum || s32_open_fork_path(path, 0, permission, &fd)) return refnum;
    refnum = s32_fork_open(fd, s32_node_id(path), 0, permission);
    if (!refnum) close(fd);
    return refnum;
}

static const char *movie_file_path(int16_t refnum, int *resource)
{
    struct s32_fork f;
    if (!s32_fork_info(refnum, &f)) return NULL;
    if (resource) *resource = s32_is_resource_file(refnum);
    return s32_node_path(f.node);
}

static int movie_file_writable(int16_t refnum)
{
    struct s32_fork f;
    return s32_fork_info(refnum, &f) &&
           (f.permission == fsWrPerm || f.permission == fsRdWrPerm || f.permission == fsRdWrShPerm);
}

BRIDGE(b_CreateMovieFile)
{
    char path[PATH_MAX];
    int32_t flags = (int32_t)A(c, 3);
    if (A(c, 4)) gw16(A(c, 4), 0);
    if (A(c, 5)) gw32(A(c, 5), 0);
    if (!qt_fsspec_path(A(c, 0), path, sizeof(path))) {
        finish(c, fnfErr);
        return;
    }
    int32_t err = create_file(path, flags, A(c, 1));
    if (err) {
        finish(c, err);
        return;
    }
    if (!(flags & createMovieFileDontOpenFile) && A(c, 4)) gw16(A(c, 4), (uint16_t)open_movie_file(path, fsRdWrPerm));
    if (!(flags & createMovieFileDontCreateMovie) && A(c, 5)) gw32(A(c, 5), new_file_movie(path, 1)->handle);
    finish(c, noErr);
}

BRIDGE(b_OpenMovieFile)
{
    char path[PATH_MAX];
    if (A(c, 1)) gw16(A(c, 1), 0);
    if (!qt_fsspec_path(A(c, 0), path, sizeof(path)) || access(path, F_OK)) {
        finish(c, fnfErr);
        return;
    }
    if (A(c, 1)) gw16(A(c, 1), (uint16_t)open_movie_file(path, (int8_t)A(c, 2)));
    finish(c, noErr);
}

BRIDGE(b_CloseMovieFile)
{
    int16_t refnum = (int16_t)A(c, 0);
    int resource = 0;
    const char *path = movie_file_path(refnum, &resource);
    if (!path) {
        finish(c, wfFileNotFound);
        return;
    }
    if (resource) s32_resource_file_close(refnum);
    else s32_fork_close(refnum);
    qt_file_close(path);
    finish(c, noErr);
}

BRIDGE(b_DeleteMovieFile)
{
    char path[PATH_MAX];
    if (!qt_fsspec_path(A(c, 0), path, sizeof(path))) {
        finish(c, fnfErr);
        return;
    }
    qt_file_forget(path);
    finish(c, s32_delete_path(path, 1));
}

static int refers_to_itself(const struct qt_movie *m)
{
    for (int k = 0; m && k < m->ntracks; ++k) {
        const struct qt_media *md = m->tracks[k]->media;
        for (int d = 0; md && d < md->ndrefs; ++d) {
            if (m->has_path && md->drefs[d].has_path && same_file(md->drefs[d].path, m->path)) return 1;
        }
    }
    return 0;
}

BRIDGE(b_NewMovieFromFile)
{
    int resource = 0;
    const char *path = movie_file_path((int16_t)A(c, 1), &resource);
    if (A(c, 0)) gw32(A(c, 0), 0);
    if (!path) {
        finish(c, resFNotFound);
        return;
    }
    uint32_t movie = 0;
    int16_t id = !resource ? movieInDataForkResID : A(c, 2) ? (int16_t)gr16(A(c, 2)) : 0;
    uint8_t name[256] = {0};
    int32_t err = movie_from_path(path, 0, NULL, 0, (int16_t)A(c, 4), &id, name, &movie);
    struct qt_movie *m = qt_movie_of(movie);
    if (!err && m && movie_file_writable((int16_t)A(c, 1))) qt_movie_allow_writes(m);
    if (A(c, 0)) gw32(A(c, 0), movie);
    if (!err && A(c, 2)) gw16(A(c, 2), (uint16_t)id);
    if (!err && A(c, 3)) memcpy(g2h(A(c, 3)), name, (size_t)name[0] + 1);
    if (!err && A(c, 5)) gw8(A(c, 5), (uint8_t)refers_to_itself(m));
    finish(c, err);
}

static int32_t save_resource(struct qt_movie *m, const char *path, int16_t refnum, int16_t *id, uint32_t name, int update)
{
    struct buf b = movie_atom(m, path);
    int32_t err = s32_resource_file_put(refnum, MovieResourceType, id, name ? g2h(name) : NULL, b.p, (uint32_t)b.n, update);
    free(b.p);
    if (err) return err;
    saved_in(m, path);
    qt_movie_mark_saved(m);
    return noErr;
}

BRIDGE(b_AddMovieResource)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    int16_t refnum = (int16_t)A(c, 1);
    int resource = 0;
    const char *path = movie_file_path(refnum, &resource);
    if (!m || !path) {
        finish(c, m ? fnOpnErr : invalidMovie);
        return;
    }
    int16_t id = A(c, 2) ? (int16_t)gr16(A(c, 2)) : resource ? 0 : movieInDataForkResID;
    if (id == movieInDataForkResID) {
        finish(c, movie_file_writable(refnum) ? save_movie(m, path, 0) : wrPermErr);
        return;
    }
    int32_t err = resource ? save_resource(m, path, refnum, &id, A(c, 3), 0) : addResFailed;
    if (resource && A(c, 2)) gw16(A(c, 2), (uint16_t)id);
    finish(c, err);
}

BRIDGE(b_UpdateMovieResource)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    int16_t refnum = (int16_t)A(c, 1), id = (int16_t)A(c, 2);
    int resource = 0;
    const char *path = movie_file_path(refnum, &resource);
    if (!m || !path) {
        finish(c, m ? fnOpnErr : invalidMovie);
        return;
    }
    if (id == movieInDataForkResID) {
        finish(c, movie_file_writable(refnum) ? save_movie(m, path, 1) : wrPermErr);
        return;
    }
    int32_t err = resource ? save_resource(m, path, refnum, &id, A(c, 3), 1) : resFNotFound;
    finish(c, err == resNotFound ? memFullErr : err == wrPermErr ? permErr : err);
}

BRIDGE(b_RemoveMovieResource)
{
    finish(c, s32_resource_file_remove((int16_t)A(c, 0), MovieResourceType, (int16_t)A(c, 1)));
}

static uint32_t open_storage(uint32_t dataref, uint32_t type, int write)
{
    uint32_t component = qt_find_component(0, QT_DATA_HANDLER_TYPE, type, 0), dh = 0;
    if (!component || qt_open_component(component, &dh)) return 0;
    qt_component_call(dh, kDataHSetDataRefSelect, &dataref, 1);
    qt_component_call(dh, write ? kDataHOpenForWriteSelect : kDataHOpenForReadSelect, NULL, 0);
    return dh;
}

BRIDGE(b_CreateMovieStorage)
{
    char path[PATH_MAX];
    int32_t flags = (int32_t)A(c, 4);
    if (A(c, 5)) gw32(A(c, 5), 0);
    if (A(c, 6)) gw32(A(c, 6), 0);
    if (!qt_dataref_path(A(c, 0), A(c, 1), path, sizeof(path))) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    int32_t err = create_file(path, flags, A(c, 2));
    if (err) {
        finish(c, err);
        return;
    }
    if (!(flags & createMovieFileDontOpenFile) && A(c, 5)) gw32(A(c, 5), open_storage(A(c, 0), A(c, 1), 1));
    if (!(flags & createMovieFileDontCreateMovie) && A(c, 6)) {
        struct qt_movie *m = qt_movie_new(1);
        uint32_t size;
        uint8_t *bytes = handle_copy(A(c, 0), &size);
        qt_movie_set_default_ref(m, A(c, 1), bytes, size, 1);
        free(bytes);
        gw32(A(c, 6), m->handle);
    }
    finish(c, noErr);
}

BRIDGE(b_OpenMovieStorage)
{
    char path[PATH_MAX];
    if (A(c, 3)) gw32(A(c, 3), 0);
    if (!qt_dataref_path(A(c, 0), A(c, 1), path, sizeof(path)) || access(path, F_OK)) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    uint32_t dh = open_storage(A(c, 0), A(c, 1), (A(c, 2) & kDataHCanWrite) != 0);
    if (A(c, 3)) gw32(A(c, 3), dh);
    finish(c, dh ? noErr : noDataHandler);
}

BRIDGE(b_CloseMovieStorage)
{
    char path[PATH_MAX];
    if (qt_dh_path(A(c, 0), path, sizeof(path))) qt_file_close(path);
    finish(c, qt_close_component(A(c, 0)));
}

BRIDGE(b_DeleteMovieStorage)
{
    char path[PATH_MAX];
    if (!qt_dataref_path(A(c, 0), A(c, 1), path, sizeof(path))) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    qt_file_forget(path);
    finish(c, unlink(path) ? fnfErr : noErr);
}

static void storage_save(struct gcall *c, int update)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m || !qt_dh_path(A(c, 1), path, sizeof(path))) {
        finish(c, m ? invalidDataRef : invalidMovie);
        return;
    }
    finish(c, qt_dh_writable(A(c, 1)) ? save_movie(m, path, update) : wrPermErr);
}

BRIDGE(b_AddMovieToStorage) { storage_save(c, 0); }
BRIDGE(b_UpdateMovieInStorage) { storage_save(c, 1); }

static int32_t movie_from_memory(const uint8_t *data, uint32_t length, uint32_t type, const uint8_t *ref, uint32_t ref_size,
                                 uint32_t name_at, int16_t flags, int16_t *id, uint32_t *movie)
{
    if (qt_import_can_bytes(data, length)) *id = 0;
    int32_t err = movie_from_bytes(data, length, type, ref, ref_size, flags, 0, movie);
    if (err != noMovieFound || !data || !length) return err;
    char name[256] = "";
    if (ref_size > name_at && ref_size - name_at > ref[name_at]) {
        memcpy(name, ref + name_at + 1, ref[name_at]);
        name[ref[name_at]] = 0;
    }
    return qt_import_bytes(data, length, name, type, ref, ref_size, flags, movie);
}

static int32_t movie_from_dataref(uint32_t dataref, uint32_t type, int16_t flags, int16_t *id, uint32_t *movie)
{
    uint8_t name[256];
    char path[PATH_MAX];
    uint32_t size;
    uint8_t *bytes = handle_copy(dataref, &size);
    int32_t err;
    if (qt_dataref_bytes_path(type, bytes, size, path, sizeof(path))) {
        err = movie_from_path(path, type, bytes, size, flags, id, name, movie);
    } else if (type == HandleDataHandlerSubType && size >= 4) {
        uint32_t h;
        memcpy(&h, bytes, 4);
        uint32_t data_size;
        uint8_t *data = handle_copy(h, &data_size);
        err = movie_from_memory(data, data_size, type, bytes, size, 4, flags, id, movie);
        free(data);
    } else if (type == PointerDataHandlerSubType && size >= 8) {
        uint32_t base, length;
        memcpy(&base, bytes, 4);
        memcpy(&length, bytes + 4, 4);
        err = movie_from_memory(length ? g2h(base) : NULL, length, type, bytes, size, 8, flags, id, movie);
    } else {
        err = couldNotResolveDataRef;
    }
    free(bytes);
    return err;
}

BRIDGE(b_NewMovieFromDataRef)
{
    uint32_t movie = 0;
    int16_t id = A(c, 2) ? (int16_t)gr16(A(c, 2)) : 0;
    int32_t err = A(c, 3) ? movie_from_dataref(A(c, 3), A(c, 4), (int16_t)A(c, 1), &id, &movie) : paramErr;
    if (A(c, 0)) gw32(A(c, 0), movie);
    if (!err && A(c, 2)) gw16(A(c, 2), (uint16_t)id);
    finish(c, err);
}

static void from_handle(struct gcall *c, uint32_t h, int16_t flags, uint32_t changed, uint32_t dataref, uint32_t type)
{
    uint32_t size, ref_size = 0, movie = 0;
    uint8_t *bytes = handle_copy(h, &size), *ref = dataref ? handle_copy(dataref, &ref_size) : NULL;
    int32_t err = h ? movie_from_bytes(bytes, size, type, ref, ref_size, flags, 0, &movie) : paramErr;
    free(bytes);
    free(ref);
    struct qt_movie *m = qt_movie_of(movie);
    if (m && !ref_size) m->moov_size = 0;
    if (A(c, 0)) gw32(A(c, 0), movie);
    if (changed) gw8(changed, 0);
    finish(c, err);
}

BRIDGE(b_NewMovieFromHandle) { from_handle(c, A(c, 1), (int16_t)A(c, 2), A(c, 3), 0, 0); }
BRIDGE(b_NewMovieForDataRefFromHandle) { from_handle(c, A(c, 1), (int16_t)A(c, 2), A(c, 3), A(c, 4), A(c, 5)); }

static int32_t put_into_handle(struct qt_movie *m, uint32_t h, const char *target)
{
    struct buf b = {0};
    write_moov(&b, m, target, 0);
    int32_t err = qt_handle_set(h, b.p, (uint32_t)b.n);
    free(b.p);
    return err;
}

uint8_t *qt_movie_serialize(struct qt_movie *m, uint32_t *size)
{
    struct buf b = {0};
    write_moov(&b, m, NULL, 0);
    *size = (uint32_t)b.n;
    return b.p;
}

int32_t qt_movie_from_memory(const uint8_t *bytes, uint32_t size, uint32_t self_type, const uint8_t *self_bytes,
                             uint32_t self_size, int16_t flags, uint32_t *movie)
{
    return movie_from_bytes(bytes, size, self_type, self_bytes, self_size, flags, 0, movie);
}

BRIDGE(b_PutMovieIntoHandle)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    if (!m || !A(c, 1)) {
        finish(c, m ? nilHandleErr : invalidMovie);
        return;
    }
    finish(c, put_into_handle(m, A(c, 1), NULL));
}

BRIDGE(b_PutMovieForDataRefIntoHandle)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m || !A(c, 3)) {
        finish(c, m ? nilHandleErr : invalidMovie);
        return;
    }
    int has = qt_dataref_path(A(c, 1), A(c, 2), path, sizeof(path));
    finish(c, put_into_handle(m, A(c, 3), has ? path : NULL));
}

static int32_t fork_read(int16_t refnum, int64_t offset, void *out, uint32_t size)
{
    uint32_t read = bridge_lookup("_FSReadFork");
    if (!read) return paramErr;
    uint32_t buffer = gmalloc(size ? size : 1), actual = gcalloc(1, 4);
    uint32_t args[7] = {(uint32_t)(int32_t)refnum, 1, (uint32_t)offset, (uint32_t)(offset >> 32), size, buffer, actual};
    int16_t err = (int16_t)cpu_call(read, args, 7);
    if (!err && gr32(actual) == size) memcpy(out, g2h(buffer), size);
    else if (!err) err = eofErr;
    gfree(buffer);
    gfree(actual);
    return err;
}

static void from_fork(struct gcall *c, int64_t offset)
{
    int16_t refnum = (int16_t)A(c, 1);
    uint8_t header[8];
    uint32_t movie = 0;
    int32_t err = fork_read(refnum, offset, header, 8);
    if (!err && qt_be32(header + 4) != ATOM('m', 'o', 'o', 'v')) err = noMovieFound;
    if (!err) {
        uint32_t size = qt_be32(header);
        uint8_t *bytes = malloc(size ? size : 1);
        err = size >= 8 ? fork_read(refnum, offset, bytes, size) : noMovieFound;
        const char *path = movie_file_path(refnum, NULL);
        uint32_t alias_size = 0;
        uint8_t *alias = path ? qt_alias_record(path, &alias_size) : NULL;
        if (!err) err = movie_from_bytes(bytes, size, rAliasType, alias, alias_size, (int16_t)A(c, 3), offset, &movie);
        free(alias);
        free(bytes);
    }
    if (A(c, 0)) gw32(A(c, 0), movie);
    if (A(c, 4)) gw8(A(c, 4), 0);
    finish(c, err);
}

BRIDGE(b_NewMovieFromDataFork) { from_fork(c, (int32_t)A(c, 2)); }
BRIDGE(b_NewMovieFromDataFork64) { from_fork(c, A(c, 2) ? (int64_t)gr64(A(c, 2)) : 0); }

static int32_t fork_write(int16_t refnum, int64_t offset, const void *bytes, uint32_t size)
{
    uint32_t write = bridge_lookup("_FSWriteFork");
    if (!write) return paramErr;
    uint32_t buffer = gmalloc(size ? size : 1), actual = gcalloc(1, 4);
    memcpy(g2h(buffer), bytes, size);
    uint32_t args[7] = {(uint32_t)(int32_t)refnum, 1, (uint32_t)offset, (uint32_t)(offset >> 32), size, buffer, actual};
    int16_t err = (int16_t)cpu_call(write, args, 7);
    gfree(buffer);
    gfree(actual);
    return err;
}

static void into_fork(struct gcall *c, int64_t offset, uint32_t max)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    struct buf b = {0};
    write_moov(&b, m, NULL, 0);
    int32_t err = max && b.n > max ? dskFulErr : fork_write((int16_t)A(c, 1), offset, b.p, (uint32_t)b.n);
    free(b.p);
    finish(c, err);
}

BRIDGE(b_PutMovieIntoDataFork) { into_fork(c, (int32_t)A(c, 2), A(c, 3)); }
BRIDGE(b_PutMovieIntoDataFork64) { into_fork(c, A(c, 2) ? (int64_t)gr64(A(c, 2)) : 0, A(c, 3)); }

BRIDGE(b_PutMovieIntoStorage)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m || !qt_dh_path(A(c, 1), path, sizeof(path))) {
        finish(c, m ? invalidDataRef : invalidMovie);
        return;
    }
    struct buf b = {0};
    write_moov(&b, m, path, 0);
    int64_t offset = A(c, 2) ? (int64_t)gr64(A(c, 2)) : 0;
    int32_t err = A(c, 3) && b.n > A(c, 3) ? dskFulErr : qt_dh_writable(A(c, 1)) ? noErr : wrPermErr;
    if (!err) {
        int fd = open(path, O_RDWR | O_CREAT, 0644);
        err = fd >= 0 && write_all(fd, b.p, b.n, offset) ? noErr : ioErr;
        if (fd >= 0) close(fd);
    }
    free(b.p);
    finish(c, err);
}

BRIDGE(b_NewMovieFromStorageOffset)
{
    char path[PATH_MAX];
    uint32_t movie = 0;
    int32_t err = couldNotResolveDataRef;
    if (qt_dh_path(A(c, 1), path, sizeof(path))) {
        int fd = open(path, O_RDONLY);
        if (fd >= 0) {
            struct stat st;
            fstat(fd, &st);
            uint8_t *moov = NULL;
            uint32_t size = 0;
            int64_t at = 0, offset = A(c, 2) ? (int64_t)gr64(A(c, 2)) : 0;
            err = read_moov_at(fd, offset, st.st_size, &moov, &size, &at);
            close(fd);
            if (!err) {
                uint32_t alias_size;
                uint8_t *alias = qt_alias_record(path, &alias_size);
                err = movie_from_bytes(moov, size, rAliasType, alias, alias_size, (int16_t)A(c, 3), at, &movie);
                if (!err && qt_dh_writable(A(c, 1))) qt_movie_allow_writes(qt_movie_of(movie));
                free(alias);
                free(moov);
            }
        }
    }
    if (A(c, 0)) gw32(A(c, 0), movie);
    if (A(c, 4)) gw8(A(c, 4), 0);
    finish(c, err);
}

struct piece {
    struct qt_media *from;
    int run;
    int64_t rel;
};

static void shift_runs(struct qt_movie *m, int64_t delta)
{
    for (int k = 0; k < m->ntracks; ++k) {
        struct qt_media *md = m->tracks[k]->media;
        for (int r = 0; md && r < md->nruns; ++r) md->runs[r].offset += delta;
    }
}

static void serialize(struct qt_movie *m, const char *path, int compress, int64_t base, struct buf *b)
{
    free(b->p);
    *b = (struct buf){0};
    shift_runs(m, base);
    write_moov(b, m, path, 1);
    shift_runs(m, -base);
    if (compress) compress_moov(b);
}

static void mdat_header(uint8_t header[16], int64_t data_size)
{
    if (data_size + 8 <= 0xffffffffLL) {
        qt_put32(header, 8);
        qt_put32(header + 4, ATOM('w', 'i', 'd', 'e'));
        qt_put32(header + 8, (uint32_t)(data_size + 8));
        qt_put32(header + 12, ATOM('m', 'd', 'a', 't'));
    } else {
        qt_put32(header, 1);
        qt_put32(header + 4, ATOM('m', 'd', 'a', 't'));
        qt_put64(header + 8, (uint64_t)(data_size + 16));
    }
}

static struct qt_movie *flat_copy(struct qt_movie *m, int32_t flags, const char *path, uint32_t only_track,
                                  struct piece **pieces, int *npieces, int64_t *data_size)
{
    struct qt_movie *copy = qt_movie_new(m->active);
    uint32_t alias_size;
    uint8_t *alias = qt_alias_record(path, &alias_size);
    qt_movie_set_default_ref(copy, rAliasType, alias, alias_size, 1);
    copy->scale = m->scale;
    copy->preferred_rate = m->preferred_rate;
    copy->preferred_volume = m->preferred_volume;
    memcpy(copy->matrix, m->matrix, sizeof(copy->matrix));
    copy->poster = m->poster;
    copy->preview_time = m->preview_time;
    copy->preview_duration = m->preview_duration;
    copy->selection_time = m->selection_time;
    copy->selection_duration = m->selection_duration;
    copy->created = m->created;
    qt_userdata_copy(m->userdata, copy->userdata, QT_FOURCC('r', 'p', 'l', 'c'));
    int64_t rel = 0;
    for (int k = 0; k < m->ntracks; ++k) {
        struct qt_track *t = m->tracks[k];
        if (only_track && t->handle != only_track) continue;
        if ((flags & flattenActiveTracksOnly) && !t->enabled) continue;
        struct qt_track *d = qt_track_new(copy, t->id);
        d->enabled = t->enabled;
        d->width = t->width;
        d->height = t->height;
        memcpy(d->matrix, t->matrix, sizeof(d->matrix));
        d->layer = t->layer;
        d->alternate = t->alternate;
        d->volume = t->volume;
        d->created = t->created;
        if (t->nedits) {
            d->edits = malloc((size_t)t->nedits * sizeof(*d->edits));
            memcpy(d->edits, t->edits, (size_t)t->nedits * sizeof(*d->edits));
            d->nedits = t->nedits;
        }
        for (int r = 0; r < t->ntrefs; ++r) {
            d->trefs = realloc(d->trefs, (size_t)(d->ntrefs + 1) * sizeof(*d->trefs));
            struct qt_tref *ref = &d->trefs[d->ntrefs++];
            ref->type = t->trefs[r].type;
            ref->count = t->trefs[r].count;
            ref->ids = malloc((size_t)(ref->count ? ref->count : 1) * sizeof(uint32_t));
            memcpy(ref->ids, t->trefs[r].ids, (size_t)ref->count * sizeof(uint32_t));
        }
        qt_userdata_copy(t->userdata, d->userdata, QT_FOURCC('r', 'p', 'l', 'c'));
        struct qt_media *from = t->media;
        if (!from) continue;
        struct qt_media *md = qt_media_new(d, from->type, from->scale);
        md->language = from->language;
        md->quality = from->quality;
        md->default_dref = qt_media_add_dref(md, rAliasType, alias, alias_size);
        qt_userdata_copy(from->userdata, md->userdata, QT_FOURCC('r', 'p', 'l', 'c'));
        if (from->input_map) {
            uint32_t size = s32_handle_size(from->input_map);
            uint8_t *bytes = malloc(size ? size : 1);
            memcpy(bytes, qt_handle_data(from->input_map), size);
            md->input_map = qt_handle_from(bytes, size);
            free(bytes);
        }
        for (int e = 0; e < from->ndescs; ++e) {
            const struct qt_blob *desc = &from->descs[e];
            uint8_t *bytes = malloc(desc->size);
            memcpy(bytes, desc->bytes, desc->size);
            int16_t one = 1;
            if (desc->size >= 16) memcpy(bytes + 14, &one, 2);
            qt_media_add_desc_raw(md, bytes, desc->size);
            free(bytes);
        }
        for (int r = 0; r < from->nruns; ++r) {
            struct qt_run run = from->runs[r];
            run.offset = rel;
            run.dref = 1;
            qt_media_append_run(md, &run);
            *pieces = realloc(*pieces, (size_t)(*npieces + 1) * sizeof(**pieces));
            (*pieces)[*npieces].from = from;
            (*pieces)[*npieces].run = r;
            (*pieces)[*npieces].rel = rel;
            ++*npieces;
            rel += (int64_t)run.size * run.count;
        }
    }
    copy->next_track_id = m->next_track_id > copy->next_track_id ? m->next_track_id : copy->next_track_id;
    free(alias);
    *data_size = rel;
    return copy;
}

static int32_t copy_pieces(struct qt_movie *m, int fd, const struct piece *pieces, int n, int64_t base, int64_t total)
{
    uint8_t *buffer = malloc(1 << 20);
    int64_t written = 0;
    for (int k = 0; k < n; ++k) {
        const struct qt_run *run = &pieces[k].from->runs[pieces[k].run];
        uint64_t bytes = (uint64_t)run->size * run->count;
        for (uint64_t done = 0; done < bytes;) {
            uint32_t chunk = bytes - done > (1 << 20) ? (1 << 20) : (uint32_t)(bytes - done);
            if (qt_media_read(pieces[k].from, run->dref, run->offset + (int64_t)done, buffer, chunk))
                memset(buffer, 0, chunk);
            if (!write_all(fd, buffer, chunk, base + pieces[k].rel + (int64_t)done)) {
                free(buffer);
                return ioErr;
            }
            done += chunk;
        }
        written += (int64_t)bytes;
        if (total > 0 &&
            qt_movie_progress(m, movieProgressUpdatePercent, progressOpFlatten, (int32_t)(written * 65536 / total))) {
            free(buffer);
            return progressProcAborted;
        }
    }
    free(buffer);
    return noErr;
}

static int32_t add_flat_resource(const char *path, const struct buf *b, int16_t *id, uint32_t name)
{
    s32_resource_fork_create(path);
    int16_t refnum = s32_resource_fork_open(path, fsRdWrPerm, 0);
    if (!refnum) return addResFailed;
    int32_t err = s32_resource_file_put(refnum, MovieResourceType, id, name ? g2h(name) : NULL, b->p, (uint32_t)b->n, 0);
    s32_resource_file_close(refnum);
    return err;
}

static int32_t flatten(struct qt_movie *m, int32_t flags, const char *path, uint32_t only_track, uint32_t creator,
                       int32_t create_flags, int16_t *id, uint32_t name, uint32_t *result)
{
    int in_data = (flags & flattenAddMovieToDataFork) || (id && *id == movieInDataForkResID);
    if (result) *result = 0;
    qt_file_forget(path);
    if (qt_movie_progress(m, movieProgressOpen, progressOpFlatten, 0)) return progressProcAborted;
    struct piece *pieces = NULL;
    int npieces = 0;
    int64_t data_size = 0;
    struct qt_movie *copy = flat_copy(m, flags, path, only_track, &pieces, &npieces, &data_size);
    int compress = (flags & flattenCompressMovieResource) != 0;
    int in_place = 0;
    for (int k = 0; k < m->ntracks && !in_place; ++k) {
        const struct qt_media *md = m->tracks[k]->media;
        for (int d = 0; md && d < md->ndrefs && !in_place; ++d)
            in_place = md->drefs[d].has_path && same_file(md->drefs[d].path, path);
    }
    char target[PATH_MAX];
    snprintf(target, sizeof(target), in_place ? "%s.flatten" : "%s", path);
    int fd = open(target, O_RDWR | O_CREAT | O_TRUNC, 0644);
    int32_t err = fd < 0 ? (errno == ENOENT ? fnfErr : ioErr) : noErr;
    struct buf b = {0};
    uint8_t header[16];
    mdat_header(header, data_size);
    if (!err && in_data && (flags & flattenForceMovieResourceBeforeMovieData)) {
        serialize(copy, path, compress, 0, &b);
        int64_t base = (int64_t)b.n + 16, gap = 0;
        for (int attempt = 0; attempt < 16; ++attempt) {
            serialize(copy, path, compress, base, &b);
            if ((int64_t)b.n + 16 == base) break;
            if ((int64_t)b.n + 24 <= base) {
                gap = base - 16 - (int64_t)b.n;
                break;
            }
            base = (int64_t)b.n + 24 + 8 * attempt;
        }
        int ok = write_all(fd, b.p, b.n, 0);
        if (ok && gap) {
            uint8_t free_atom[8];
            qt_put32(free_atom, (uint32_t)gap);
            qt_put32(free_atom + 4, ATOM('f', 'r', 'e', 'e'));
            ok = write_all(fd, free_atom, 8, (int64_t)b.n);
        }
        ok = ok && write_all(fd, header, 16, base - 16);
        err = ok ? copy_pieces(m, fd, pieces, npieces, base, data_size) : ioErr;
    } else if (!err) {
        err = write_all(fd, header, 16, 0) ? copy_pieces(m, fd, pieces, npieces, 16, data_size) : ioErr;
        if (!err) {
            serialize(copy, path, compress, 16, &b);
            err = !in_data || write_all(fd, b.p, b.n, 16 + data_size) ? noErr : ioErr;
        }
    }
    if (fd >= 0) close(fd);
    if (in_place && !err && rename(target, path)) err = ioErr;
    if (in_place && err) unlink(target);
    if (!err) {
        removexattr(path, XATTR_RESOURCEFORK_NAME, 0);
        if (!(create_flags & createMovieFileDontCreateResFile)) s32_resource_fork_create(path);
        if (id && *id != movieInDataForkResID) err = add_flat_resource(path, &b, id, name);
        set_file_type(path, creator);
    }
    if (!err && result) {
        uint32_t alias_size;
        uint8_t *alias = qt_alias_record(path, &alias_size);
        err = movie_from_bytes(b.p, (uint32_t)b.n, rAliasType, alias, alias_size, m->active ? newMovieActive : 0, 0, result);
        free(alias);
        struct qt_movie *flat = qt_movie_of(*result);
        if (!err && flat) {
            qt_movie_allow_writes(flat);
            flat->changed = 1;
        }
    }
    free(b.p);
    free(pieces);
    qt_movie_dispose(copy);
    qt_movie_progress(m, movieProgressClose, progressOpFlatten, 0x10000);
    return err;
}

static int spec_or_record_path(uint32_t spec, int32_t flags, char *path, size_t size)
{
    if (flags & flattenFSSpecPtrIsDataRefRecordPtr)
        return spec && qt_dataref_path(gr32(spec + 4), gr32(spec), path, size);
    return qt_fsspec_path(spec, path, size);
}

BRIDGE(b_FlattenMovie)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m || !spec_or_record_path(A(c, 2), (int32_t)A(c, 1), path, sizeof(path))) {
        qt_set_error(m ? fnfErr : invalidMovie);
        return;
    }
    int16_t id = A(c, 6) ? (int16_t)gr16(A(c, 6)) : 0;
    int32_t err = flatten(m, (int32_t)A(c, 1), path, 0, A(c, 3), (int32_t)A(c, 5), &id, A(c, 7), NULL);
    if (!err && A(c, 6)) gw16(A(c, 6), (uint16_t)id);
    qt_set_error(err);
}

BRIDGE(b_FlattenMovieData)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    uint32_t result = 0;
    int32_t err = !m ? invalidMovie
                     : !spec_or_record_path(A(c, 2), (int32_t)A(c, 1), path, sizeof(path))
                           ? fnfErr
                           : flatten(m, (int32_t)A(c, 1), path, 0, A(c, 3), (int32_t)A(c, 5), NULL, 0, &result);
    qt_set_error(err);
    R32(c, result);
}

BRIDGE(b_FlattenMovieDataToDataRef)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    uint32_t result = 0;
    int32_t err = !m ? invalidMovie
                     : !qt_dataref_path(A(c, 2), A(c, 3), path, sizeof(path))
                           ? couldNotResolveDataRef
                           : flatten(m, (int32_t)A(c, 1), path, 0, A(c, 4), (int32_t)A(c, 6), NULL, 0, &result);
    qt_set_error(err);
    R32(c, result);
}

struct kept_times {
    int32_t scale, poster, selection_time, selection_duration, preview_time, preview_duration;
    int64_t *lengths;
};

static struct kept_times to_export_scale(struct qt_movie *m)
{
    struct kept_times k = {m->scale, m->poster, m->selection_time, m->selection_duration, m->preview_time, m->preview_duration, NULL};
    int count = 0, n = 0;
    for (int t = 0; t < m->ntracks; ++t) count += m->tracks[t]->nedits;
    k.lengths = calloc((size_t)count + 1, sizeof(*k.lengths));
    for (int t = 0; t < m->ntracks; ++t)
        for (int e = 0; e < m->tracks[t]->nedits; ++e) {
            int64_t *length = &m->tracks[t]->edits[e].duration;
            k.lengths[n++] = *length;
            *length = qt_rescale(*length, m->scale, EXPORT_SCALE);
        }
    m->scale = EXPORT_SCALE;
    m->poster = m->selection_time = m->selection_duration = 0;
    m->preview_time = (int32_t)qt_rescale(k.preview_time, k.scale, EXPORT_SCALE);
    m->preview_duration = (int32_t)qt_rescale(k.preview_duration, k.scale, EXPORT_SCALE);
    return k;
}

static void back_to_scale(struct qt_movie *m, struct kept_times *k)
{
    int n = 0;
    for (int t = 0; t < m->ntracks; ++t)
        for (int e = 0; e < m->tracks[t]->nedits; ++e) m->tracks[t]->edits[e].duration = k->lengths[n++];
    free(k->lengths);
    m->scale = k->scale;
    m->poster = k->poster;
    m->selection_time = k->selection_time;
    m->selection_duration = k->selection_duration;
    m->preview_time = k->preview_time;
    m->preview_duration = k->preview_duration;
}

static int32_t convert_flatten(struct qt_movie *m, const char *path, uint32_t track, uint32_t creator, int32_t create_flags)
{
    if (qt_movie_progress(m, movieProgressOpen, progressOpExportMovie, 0)) {
        qt_movie_progress(m, movieProgressClose, progressOpExportMovie, 0);
        return userCanceledErr;
    }
    uint32_t proc = m->progress_proc;
    m->progress_proc = 0;
    struct kept_times kept = to_export_scale(m);
    int32_t err = flatten(m, flattenAddMovieToDataFork, path, track, creator, create_flags, NULL, 0, NULL);
    back_to_scale(m, &kept);
    m->progress_proc = proc;
    if (!err && qt_movie_progress(m, movieProgressUpdatePercent, progressOpExportMovie, 0x10000)) err = userCanceledErr;
    qt_movie_progress(m, movieProgressClose, progressOpExportMovie, err ? 0 : 0x10000);
    return err;
}

static int32_t export_other(struct qt_movie *m, uint32_t track, uint32_t type, uint32_t component, const char *path)
{
    uint32_t exporter = component, slot = gcalloc(1, 4);
    if (!exporter) {
        const uint32_t open[] = {QT_FOURCC('s', 'p', 'i', 't'), type, slot};
        if (qt_toolbox("_OpenADefaultComponent", open, 3)) {
            gfree(slot);
            return noExportProcAvailableErr;
        }
        exporter = gr32(slot);
    }
    gfree(slot);
    uint32_t ref = qt_dataref_for_path(path);
    const uint32_t args[] = {exporter, ref, rAliasType, m->handle, track, 0, (uint32_t)qt_movie_duration(m)};
    int32_t err = (int32_t)qt_toolbox("_MovieExportToDataRef", args, 7);
    s32_handle_dispose(ref);
    if (!component) qt_toolbox("_CloseComponent", &exporter, 1);
    return err;
}

BRIDGE(b_ConvertMovieToFile)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    if (!qt_fsspec_path(A(c, 2), path, sizeof(path))) {
        finish(c, fnfErr);
        return;
    }
    int32_t err = A(c, 3) == MovieFileType && A(c, 8) ? qt_convert_movie(A(c, 8), m, qt_track_of(A(c, 1)), path) : 1;
    if (err == 1 && (A(c, 3) != MovieFileType || A(c, 8))) err = export_other(m, A(c, 1), A(c, 3), A(c, 8), path);
    if (err == 1) err = convert_flatten(m, path, A(c, 1), A(c, 4), A(c, 6) ? 0 : createMovieFileDontCreateResFile);
    finish(c, err);
}

BRIDGE(b_ConvertMovieToDataRef)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    char path[PATH_MAX];
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    if (!qt_dataref_path(A(c, 2), A(c, 3), path, sizeof(path))) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    int32_t err = A(c, 4) == MovieFileType && A(c, 7) ? qt_convert_movie(A(c, 7), m, qt_track_of(A(c, 1)), path) : 1;
    if (err == 1 && (A(c, 4) != MovieFileType || A(c, 7))) err = export_other(m, A(c, 1), A(c, 4), A(c, 7), path);
    if (err == 1) err = convert_flatten(m, path, A(c, 1), A(c, 5), createMovieFileDontCreateResFile);
    finish(c, err);
}

static uint32_t scrap(void)
{
    uint32_t get = bridge_lookup("_GetCurrentScrap");
    if (!get) return 0;
    uint32_t slot = gcalloc(1, 4);
    uint32_t args[1] = {slot};
    int32_t err = (int32_t)cpu_call(get, args, 1);
    uint32_t value = err ? 0 : gr32(slot);
    gfree(slot);
    return value;
}

BRIDGE(b_PutMovieOnScrap)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    uint32_t clear = bridge_lookup("_ClearCurrentScrap"), put = bridge_lookup("_PutScrapFlavor");
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    if (!clear || !put) {
        finish(c, noScrapErr);
        return;
    }
    if (!(A(c, 1) & 1)) cpu_call(clear, NULL, 0);
    uint32_t s = scrap();
    if (!s) {
        finish(c, noScrapErr);
        return;
    }
    struct buf b = {0};
    write_moov(&b, m, NULL, 0);
    uint32_t data = gmalloc(b.n);
    memcpy(g2h(data), b.p, b.n);
    uint32_t args[5] = {s, ATOM('m', 'o', 'o', 'v'), 0, (uint32_t)b.n, data};
    int32_t err = (int32_t)cpu_call(put, args, 5);
    gfree(data);
    free(b.p);
    finish(c, err);
}

BRIDGE(b_NewMovieFromScrap)
{
    uint32_t size_fn = bridge_lookup("_GetScrapFlavorSize"), data_fn = bridge_lookup("_GetScrapFlavorData");
    uint32_t s = size_fn && data_fn ? scrap() : 0;
    if (!s) {
        qt_set_error(noScrapErr);
        R32(c, 0);
        return;
    }
    uint32_t size_slot = gcalloc(1, 4);
    uint32_t args[4] = {s, ATOM('m', 'o', 'o', 'v'), size_slot, 0};
    int32_t err = (int32_t)cpu_call(size_fn, args, 3);
    uint32_t size = gr32(size_slot), movie = 0;
    if (!err && size) {
        uint32_t data = gmalloc(size);
        args[3] = data;
        err = (int32_t)cpu_call(data_fn, args, 4);
        if (!err) err = movie_from_bytes(g2h(data), size, 0, NULL, 0, (int16_t)A(c, 0), 0, &movie);
        gfree(data);
    } else if (!err) {
        err = noTypeErr;
    }
    gfree(size_slot);
    qt_set_error(err);
    R32(c, movie);
}

static int32_t movie_at_location(uint32_t id, uint32_t value, int64_t offset, int has_offset, int16_t flags, int16_t *res, uint32_t *movie)
{
    uint32_t out = gcalloc(1, 24);
    char path[PATH_MAX];
    int32_t err = paramErr;
    if (has_offset) gw64(out + 8, (uint64_t)offset);
    gw16(out + 16, (uint16_t)*res);
    if (id == kQTDataLocationPropertyID_DataReference) {
        if (gr32(value + 4)) err = movie_from_dataref(gr32(value + 4), gr32(value), flags, res, movie);
    } else if (id == kQTDataLocationPropertyID_QTDataHandler) {
        if (has_offset) {
            const uint32_t args[] = {out, gr32(value), out + 8, (uint32_t)flags, 0};
            err = (int16_t)qt_toolbox("_NewMovieFromStorageOffset", args, 5);
            *movie = gr32(out);
        } else if (qt_dh_path(gr32(value), path, sizeof(path))) {
            err = qt_movie_from_file(path, 0, NULL, 0, flags, movie);
        }
    } else if (id == kQTDataLocationPropertyID_Scrap) {
        const uint32_t args[] = {(uint32_t)flags};
        *movie = qt_toolbox("_NewMovieFromScrap", args, 1);
        err = *movie ? noErr : noTypeErr;
    } else if (id == kQTDataLocationPropertyID_LegacyMovieResourceHandle) {
        const uint32_t args[] = {out, gr32(value), (uint32_t)flags, 0};
        err = (int16_t)qt_toolbox("_NewMovieFromHandle", args, 4);
        *movie = gr32(out);
    } else if (id == kQTDataLocationPropertyID_ResourceFork) {
        const uint32_t args[] = {out, (uint32_t)(int32_t)(int16_t)gr16(value), out + 16, 0, (uint32_t)flags, 0};
        err = (int16_t)qt_toolbox("_NewMovieFromFile", args, 6);
        *movie = gr32(out);
        *res = (int16_t)gr16(out + 16);
    } else if (id == kQTDataLocationPropertyID_DataFork) {
        const uint32_t args[] = {out, (uint32_t)(int32_t)(int16_t)gr16(value), out + 8, (uint32_t)flags, 0};
        err = (int16_t)qt_toolbox("_NewMovieFromDataFork64", args, 5);
        *movie = gr32(out);
    } else {
        CFTypeRef object = s32_cf_from_guest(gr32(value));
        int have = 0;
        if (object && CFGetTypeID(object) == CFURLGetTypeID()) {
            have = CFURLGetFileSystemRepresentation(object, true, (UInt8 *)path, sizeof(path));
        } else if (object && CFGetTypeID(object) == CFStringGetTypeID()) {
            CFURLPathStyle style = id == kQTDataLocationPropertyID_CFStringHFSPath       ? kCFURLHFSPathStyle
                                   : id == kQTDataLocationPropertyID_CFStringWindowsPath ? kCFURLWindowsPathStyle
                                                                                         : kCFURLPOSIXPathStyle;
            CFURLRef url = CFURLCreateWithFileSystemPath(NULL, object, style, false);
            if (url) {
                have = CFURLGetFileSystemRepresentation(url, true, (UInt8 *)path, sizeof(path));
                CFRelease(url);
            }
        }
        if (have) err = qt_movie_from_file(path, 0, NULL, 0, flags, movie);
    }
    gfree(out);
    return err;
}

static int property_size(uint32_t cls, uint32_t id)
{
    static const struct {
        uint32_t cls, id;
        int size;
    } known[] = {
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_DataReference, 8},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_CFStringNativePath, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_CFStringPosixPath, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_CFStringHFSPath, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_CFStringWindowsPath, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_CFURL, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_QTDataHandler, 4},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_Scrap, -1},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_LegacyMovieResourceHandle, -1},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_ResourceFork, -1},
        {kQTPropertyClass_DataLocation, kQTDataLocationPropertyID_DataFork, -1},
        {kQTPropertyClass_Context, kQTContextPropertyID_AudioContext, 4},
        {kQTPropertyClass_Context, kQTContextPropertyID_VisualContext, 4},
        {kQTPropertyClass_MovieResourceLocator, kQTMovieResourceLocatorPropertyID_LegacyResID, 2},
        {kQTPropertyClass_MovieResourceLocator, kQTMovieResourceLocatorPropertyID_FileOffset, 8},
        {kQTPropertyClass_NewMovieProperty, kQTNewMoviePropertyID_DefaultDataRef, 8},
        {kQTPropertyClass_NewMovieProperty, kQTNewMoviePropertyID_Active, 1},
        {kQTPropertyClass_NewMovieProperty, kQTNewMoviePropertyID_DontInteractWithUser, 1},
    };
    for (size_t k = 0; k < sizeof(known) / sizeof(known[0]); ++k)
        if (known[k].cls == cls && known[k].id == id) return known[k].size;
    return 0;
}

static int instantiation_flag(uint32_t id)
{
    switch (id) {
    case QT_FOURCC('r', 'd', 'r', 'n'): return 1 << 1;
    case QT_FOURCC('a', 'u', 'r', 'n'): return 1 << 2;
    case QT_FOURCC('a', 'a', 'l', 'n'): return 1 << 3;
    case QT_FOURCC('f', 'b', 'p', 'n'): return 1 << 4;
    case QT_FOURCC('a', 's', 'o', 'k'): return 1 << 8;
    case QT_FOURCC('i', 'm', 'o', 'k'): return 1 << 10;
    case QT_FOURCC('a', 'u', 'c', 'l'): return 1 << 11;
    case QT_FOURCC('a', 'm', 'o', 'p'): return 0;
    default: return -1;
    }
}

BRIDGE(b_NewMovieFromProperties)
{
    uint32_t count = A(c, 0), props = A(c, 1), outs = A(c, 2), results = A(c, 3), movie = 0;
    uint32_t default_ref = 0, default_type = 0, where = 0, where_id = 0, visual = 0, audio = 0;
    int active = 0, has_visual = 0, has_audio = 0, has_offset = 0;
    int16_t flags = 0, res = 0;
    int64_t offset = 0;
    int32_t err = props || !count ? noErr : paramErr;
    for (uint32_t k = 0; !err && k < count; ++k) gw32(props + 20 * k + 16, (uint32_t)kQTPropertyArrayElementUnprocessedErr);
    for (uint32_t k = 0; results && k < outs; ++k) gw32(results + 20 * k + 16, (uint32_t)kQTPropertyNotSupportedErr);
    for (uint32_t k = 0; !err && k < count; ++k) {
        uint32_t p = props + 20 * k, cls = gr32(p), id = gr32(p + 4), size = gr32(p + 8), value = gr32(p + 12);
        if (cls == kQTPropertyClass_MovieInstantiation) {
            int flag = instantiation_flag(id);
            if (flag >= 0 && size == 1 && value) {
                if (gr8(value)) flags |= (int16_t)flag;
                gw32(p + 16, noErr);
                continue;
            }
        }
        int expected = property_size(cls, id);
        if (!expected && (cls == kQTPropertyClass_Context || cls == kQTPropertyClass_DataLocation || cls == kQTPropertyClass_MovieInstantiation ||
                          cls == kQTPropertyClass_NewMovieProperty || cls == kQTPropertyClass_MovieResourceLocator))
            gw32(p + 16, (uint32_t)kQTPropertyNotSupportedErr);
        if (!expected || (expected > 0 && ((uint32_t)expected != size || !value))) {
            err = paramErr;
            break;
        }
        gw32(p + 16, noErr);
        if (cls == kQTPropertyClass_DataLocation) {
            where = value;
            where_id = id;
        } else if (cls == kQTPropertyClass_Context) {
            if (id == kQTContextPropertyID_VisualContext) {
                visual = gr32(value);
                has_visual = 1;
            } else {
                audio = gr32(value);
                has_audio = 1;
            }
        } else if (cls == kQTPropertyClass_MovieResourceLocator) {
            if (id == kQTMovieResourceLocatorPropertyID_LegacyResID) {
                res = (int16_t)gr16(value);
            } else {
                offset = (int64_t)gr64(value);
                has_offset = 1;
            }
        } else if (id == kQTNewMoviePropertyID_Active) {
            active = gr8(value) != 0;
        } else if (id == kQTNewMoviePropertyID_DefaultDataRef) {
            default_type = gr32(value);
            default_ref = gr32(value + 4);
        }
    }
    if (!err && where_id) err = movie_at_location(where_id, where, offset, has_offset, flags, &res, &movie);
    else if (!err) movie = qt_movie_new(active)->handle;
    struct qt_movie *m = err ? NULL : qt_movie_of(movie);
    if (m) {
        m->active = active;
        if (default_ref) {
            uint32_t size;
            uint8_t *bytes = handle_copy(default_ref, &size);
            qt_movie_set_default_ref(m, default_type, bytes, size, 1);
            free(bytes);
        }
        if (has_visual) qt_toolbox("_SetMovieVisualContext", (const uint32_t[]){movie, visual}, 2);
        if (has_audio) qt_toolbox("_SetMovieAudioContext", (const uint32_t[]){movie, audio}, 2);
    }
    if (A(c, 4)) gw32(A(c, 4), m ? movie : 0);
    finish(c, m ? noErr : err ? err : invalidMovie);
}

enum { pasteInParallel = 1, kDataHCanRead = 1 };

static int32_t import_movie(const char *path, uint32_t user, uint32_t spec, uint32_t *movie)
{
    *movie = 0;
    if (!user) return qt_movie_from_file(path, 0, NULL, 0, newMovieActive, movie);
    uint32_t instance = user, cell = gcalloc(1, 16);
    int opened = 0;
    if (!qt_instance_of(user)) {
        if (qt_open_component(user, &instance)) {
            gfree(cell);
            return cantFindHandler;
        }
        opened = 1;
    }
    struct qt_movie *m = qt_movie_new(1);
    const uint32_t args[] = {instance, spec, m->handle, 0, cell, 0, cell + 4, 0, cell + 8};
    int32_t err = (int32_t)qt_toolbox("_MovieImportFile", args, 9);
    if (opened) qt_close_component(instance);
    gfree(cell);
    if (err) {
        qt_movie_dispose(m);
        return err;
    }
    *movie = m->handle;
    return noErr;
}

static int32_t convert_to_file(const char *in, const char *out, uint32_t spec, uint32_t creator, int32_t flags,
                               uint32_t user, uint32_t proc, uint32_t refcon)
{
    uint32_t movie = 0;
    int32_t err = import_movie(in, user, spec, &movie);
    struct qt_movie *m = qt_movie_of(movie);
    if (err || !m) return err ? err : invalidMovie;
    if (flags & createMovieFileDeleteCurFile) {
        qt_file_forget(out);
        unlink(out);
    }
    if (proc && proc != 0xFFFFFFFFu) {
        m->progress_proc = proc;
        m->progress_refcon = refcon;
    }
    err = convert_flatten(m, out, 0, creator ? creator : QT_FOURCC('T', 'V', 'O', 'D'),
                          createMovieFileDontCreateResFile);
    qt_movie_dispose(m);
    return err;
}

BRIDGE(b_ConvertFileToMovieFile)
{
    char in[PATH_MAX], out[PATH_MAX];
    if (!qt_fsspec_path(A(c, 0), in, sizeof(in)) || !qt_fsspec_path(A(c, 1), out, sizeof(out))) {
        finish(c, fnfErr);
        return;
    }
    int32_t err = convert_to_file(in, out, A(c, 0), A(c, 2), (int32_t)A(c, 5), A(c, 6), A(c, 7), A(c, 8));
    if (!err && A(c, 4)) gw16(A(c, 4), (uint16_t)movieInDataForkResID);
    finish(c, err);
}

BRIDGE(b_ConvertDataRefToMovieDataRef)
{
    char in[PATH_MAX], out[PATH_MAX];
    if (!qt_dataref_path(A(c, 0), A(c, 1), in, sizeof(in)) || !qt_dataref_path(A(c, 2), A(c, 3), out, sizeof(out))) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    finish(c, convert_to_file(in, out, 0, A(c, 4), (int32_t)A(c, 5), A(c, 6), A(c, 7), A(c, 8)));
}

BRIDGE(b_CreateShortcutMovieFile)
{
    char path[PATH_MAX];
    uint32_t target = A(c, 4), type = A(c, 5);
    if (!target || !qt_handle_data(target)) {
        finish(c, paramErr);
        return;
    }
    if (!qt_fsspec_path(A(c, 0), path, sizeof(path))) {
        finish(c, fnfErr);
        return;
    }
    struct buf b = {0};
    size_t moov = open_atom(&b, ATOM('m', 'o', 'o', 'v'));
    size_t rmra = open_atom(&b, ATOM('r', 'm', 'r', 'a'));
    size_t rmda = open_atom(&b, ATOM('r', 'm', 'd', 'a'));
    size_t rdrf = open_atom(&b, ATOM('r', 'd', 'r', 'f'));
    put32(&b, 0);
    put32(&b, type);
    put32(&b, s32_handle_size(target));
    put_bytes(&b, qt_handle_data(target), s32_handle_size(target));
    close_atom(&b, rdrf);
    close_atom(&b, rmda);
    close_atom(&b, rmra);
    close_atom(&b, moov);
    qt_file_forget(path);
    int fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    int32_t err = fd < 0 ? (errno == ENOENT ? fnfErr : ioErr) : write_all(fd, b.p, b.n, 0) ? noErr : ioErr;
    if (fd >= 0) close(fd);
    if (!err) set_file_type(path, A(c, 1));
    free(b.p);
    finish(c, err);
}

BRIDGE(b_NewMovieFromUserProc)
{
    uint32_t out = A(c, 0), proc = A(c, 3), refcon = A(c, 4), dataref = A(c, 5), type = A(c, 6);
    int16_t flags = (int16_t)A(c, 1);
    if (out) gw32(out, 0);
    if (A(c, 2)) gw8(A(c, 2), 0);
    if (!proc) {
        finish(c, paramErr);
        return;
    }
    uint32_t header = gcalloc(1, 8);
    uint32_t args[4] = {0, 8, header, refcon};
    int32_t err = (int16_t)cpu_call(proc, args, 4);
    uint32_t size = err ? 0 : qt_be32(g2h(header));
    gfree(header);
    if (!err && (size < 8 || size > (1u << 30))) err = invalidMovie;
    uint32_t data = err ? 0 : gmalloc(size);
    if (!err) {
        uint32_t more[4] = {0, size, data, refcon};
        err = (int16_t)cpu_call(proc, more, 4);
    }
    uint32_t movie = 0, ref_size = 0;
    uint8_t *ref = dataref ? handle_copy(dataref, &ref_size) : NULL;
    if (!err) err = movie_from_bytes(g2h(data), size, type, ref, ref_size, flags, 0, &movie);
    free(ref);
    if (data) gfree(data);
    struct qt_movie *m = qt_movie_of(movie);
    if (m && !ref_size) m->moov_size = 0;
    if (out) gw32(out, err ? 0 : movie);
    finish(c, err);
}

BRIDGE(b_PutMovieIntoTypedHandle)
{
    struct qt_movie *m = qt_movie_of(A(c, 0));
    uint32_t track = A(c, 1), type = A(c, 2), h = A(c, 3), user = A(c, 7);
    int32_t start = (int32_t)A(c, 4), duration = (int32_t)A(c, 5);
    if (!m || !h) {
        finish(c, m ? nilHandleErr : invalidMovie);
        return;
    }
    if (type == MovieFileType) {
        int32_t saved_time = m->selection_time, saved_duration = m->selection_duration;
        m->selection_time = start;
        m->selection_duration = duration;
        uint32_t copy = qt_toolbox("_CopyMovieSelection", &m->handle, 1);
        m->selection_time = saved_time;
        m->selection_duration = saved_duration;
        struct qt_movie *cm = qt_movie_of(copy);
        if (!cm) {
            finish(c, qt_last_error() ? qt_last_error() : invalidMovie);
            return;
        }
        struct qt_track *only = qt_track_of(track);
        for (int k = cm->ntracks - 1; only && k >= 0; --k)
            if (cm->tracks[k]->id != only->id) qt_toolbox("_DisposeMovieTrack", &cm->tracks[k]->handle, 1);
        int32_t err = put_into_handle(cm, h, NULL);
        qt_movie_dispose(cm);
        finish(c, err);
        return;
    }
    uint32_t exporter = user, cell = gcalloc(1, 4);
    if (!exporter) {
        const uint32_t open[] = {QT_FOURCC('s', 'p', 'i', 't'), type, cell};
        if (qt_toolbox("_OpenADefaultComponent", open, 3)) {
            gfree(cell);
            finish(c, cantFindHandler);
            return;
        }
        exporter = gr32(cell);
    }
    gfree(cell);
    const uint32_t args[] = {exporter, h, m->handle, track, (uint32_t)start, (uint32_t)duration};
    int32_t err = (int32_t)qt_toolbox("_MovieExportToHandle", args, 6);
    if (!user) qt_toolbox("_CloseComponent", &exporter, 1);
    finish(c, err);
}

BRIDGE(b_PasteHandleIntoMovie)
{
    uint32_t h = A(c, 0), type = A(c, 1), movie = A(c, 2), flags = A(c, 3);
    struct qt_movie *m = qt_movie_of(movie);
    if (!m) {
        finish(c, invalidMovie);
        return;
    }
    if (type && type != ATOM('m', 'o', 'o', 'v')) {
        finish(c, cantFindHandler);
        return;
    }
    uint32_t source = 0;
    int32_t err;
    if (h) {
        uint32_t size;
        uint8_t *bytes = handle_copy(h, &size);
        err = movie_from_bytes(bytes, size, 0, NULL, 0, newMovieActive, 0, &source);
        free(bytes);
    } else {
        uint32_t args[1] = {newMovieActive};
        source = qt_toolbox("_NewMovieFromScrap", args, 1);
        err = source ? noErr : qt_last_error() ? qt_last_error() : noScrapErr;
    }
    if (!err) {
        const uint32_t args[2] = {movie, source};
        qt_toolbox((flags & pasteInParallel) ? "_AddMovieSelection" : "_PasteMovieSelection", args, 2);
        err = qt_last_error();
    }
    struct qt_movie *sm = qt_movie_of(source);
    if (sm) qt_movie_dispose(sm);
    finish(c, err);
}

BRIDGE(b_QTNewAlias)
{
    uint32_t spec = A(c, 0), out = A(c, 1);
    if (out) gw32(out, 0);
    if (!spec || !out) {
        finish(c, paramErr);
        return;
    }
    int32_t err;
    if ((uint8_t)A(c, 2)) {
        const uint32_t args[2] = {spec, out};
        err = (int16_t)qt_toolbox("_NewAliasMinimal", args, 2);
    } else {
        const uint32_t args[3] = {0, spec, out};
        err = (int16_t)qt_toolbox("_NewAlias", args, 3);
    }
    if (err) gw32(out, 0);
    finish(c, err);
}

BRIDGE(b_OpenADataHandler)
{
    uint32_t ref = A(c, 0), subtype = A(c, 1), tb = A(c, 4), flags = A(c, 5), out = A(c, 6);
    if (out) gw32(out, 0);
    if (!ref || !out) {
        finish(c, paramErr);
        return;
    }
    uint32_t component = qt_find_component(0, QT_DATA_HANDLER_TYPE, subtype, 0), dh = 0;
    if (!component || qt_open_component(component, &dh)) {
        finish(c, couldNotResolveDataRef);
        return;
    }
    int32_t err = qt_component_call(dh, kDataHSetDataRefSelect, &ref, 1);
    if (err && (flags & kDataHCanWrite)) err = noErr;
    if (!err && (flags & kDataHCanRead)) {
        err = qt_component_call(dh, kDataHOpenForReadSelect, NULL, 0);
        if (err && (flags & kDataHCanWrite)) err = noErr;
    }
    if (!err && (flags & kDataHCanWrite)) qt_component_call(dh, kDataHOpenForWriteSelect, NULL, 0);
    if (err) {
        qt_close_component(dh);
        finish(c, couldNotResolveDataRef);
        return;
    }
    if (tb) qt_component_call(dh, 0x002c, &tb, 1);
    gw32(out, dh);
    finish(c, noErr);
}

static const struct bridge_def defs[] = {
    BFN("_ConvertFileToMovieFile", b_ConvertFileToMovieFile),
    BFN("_ConvertDataRefToMovieDataRef", b_ConvertDataRefToMovieDataRef),
    BFN("_CreateShortcutMovieFile", b_CreateShortcutMovieFile),
    BFN("_NewMovieFromUserProc", b_NewMovieFromUserProc),
    BFN("_PutMovieIntoTypedHandle", b_PutMovieIntoTypedHandle),
    BFN("_PasteHandleIntoMovie", b_PasteHandleIntoMovie),
    BFN("_QTNewAlias", b_QTNewAlias),
    BFN("_OpenADataHandler", b_OpenADataHandler),
    BFN("_CreateMovieFile", b_CreateMovieFile),
    BFN("_OpenMovieFile", b_OpenMovieFile),
    BFN("_CloseMovieFile", b_CloseMovieFile),
    BFN("_DeleteMovieFile", b_DeleteMovieFile),
    BFN("_NewMovieFromFile", b_NewMovieFromFile),
    BFN("_AddMovieResource", b_AddMovieResource),
    BFN("_UpdateMovieResource", b_UpdateMovieResource),
    BFN("_RemoveMovieResource", b_RemoveMovieResource),
    BFN("_CreateMovieStorage", b_CreateMovieStorage),
    BFN("_OpenMovieStorage", b_OpenMovieStorage),
    BFN("_CloseMovieStorage", b_CloseMovieStorage),
    BFN("_DeleteMovieStorage", b_DeleteMovieStorage),
    BFN("_AddMovieToStorage", b_AddMovieToStorage),
    BFN("_UpdateMovieInStorage", b_UpdateMovieInStorage),
    BFN("_NewMovieFromDataRef", b_NewMovieFromDataRef),
    BFN("_NewMovieFromHandle", b_NewMovieFromHandle),
    BFN("_NewMovieForDataRefFromHandle", b_NewMovieForDataRefFromHandle),
    BFN("_PutMovieIntoHandle", b_PutMovieIntoHandle),
    BFN("_PutMovieForDataRefIntoHandle", b_PutMovieForDataRefIntoHandle),
    BFN("_NewMovieFromDataFork", b_NewMovieFromDataFork),
    BFN("_NewMovieFromDataFork64", b_NewMovieFromDataFork64),
    BFN("_PutMovieIntoDataFork", b_PutMovieIntoDataFork),
    BFN("_PutMovieIntoDataFork64", b_PutMovieIntoDataFork64),
    BFN("_PutMovieIntoStorage", b_PutMovieIntoStorage),
    BFN("_NewMovieFromStorageOffset", b_NewMovieFromStorageOffset),
    BFN("_FlattenMovie", b_FlattenMovie),
    BFN("_FlattenMovieData", b_FlattenMovieData),
    BFN("_FlattenMovieDataToDataRef", b_FlattenMovieDataToDataRef),
    BFN("_ConvertMovieToFile", b_ConvertMovieToFile),
    BFN("_ConvertMovieToDataRef", b_ConvertMovieToDataRef),
    BFN("_PutMovieOnScrap", b_PutMovieOnScrap),
    BFN("_NewMovieFromScrap", b_NewMovieFromScrap),
    BFN("_NewMovieFromProperties", b_NewMovieFromProperties),
};

void qt_file_register(void)
{
    bridge_register(defs, sizeof(defs) / sizeof(defs[0]));
}
