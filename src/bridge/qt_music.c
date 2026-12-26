#include <AudioToolbox/AudioToolbox.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "qt_movie.h"
#include "qt_music.h"
#include "qt_rest.h"
#include "window.h"

#pragma clang diagnostic ignored "-Wdeprecated-declarations"

enum {
    CHANNELS = 60,
    PER_SYNTH = 15,
    CHANNEL_MARK = 0x6e630000,
    BLOCK = 512,
    PARTS = 512,
    SOFT_SYNTHESIZER = QT_FOURCC('s', 's', ' ', ' '),
    illegalPart = -2075,
    NOTE_ON = 0,
    NOTE_OFF = 1,
    CONTROL = 2,
    kFirstDrumkit = 0x4000,
    kControllerVolume = 7,
    kControllerPan = 10,
    kControllerPitchBend = 32,
    kControllerPartTranspose = 40,
    kControllerPartVolume = 42,
    noteChannelNotAllocated = (int32_t)(0x80000000u | (0xffff & -2085)),
    badNoteChannel = (int32_t)(0x80000000u | (0xffff & -2084)),
    badInstrument = (int32_t)(0x80000000u | (0xffff & -2079)),
    badKnob = (int32_t)(0x80000000u | (0xffff & -2077)),
    badKnobValue = (int32_t)(0x80000000u | (0xffff & -2078)),
    TONE = QT_FOURCC('t', 'o', 'n', 'e'),
    TONE_SIZE = 76,
    noNoteChannels = -2085,
};

struct note_channel {
    int used;
    uint32_t owner;
    uint8_t request[QT_REQUEST_SIZE];
    int32_t instrument, volume, balance;
    int32_t controllers[128];
    AudioUnit unit;
    int index;
    uint32_t offset;
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct note_channel channels[CHANNELS];
static AudioUnit synths[CHANNELS / PER_SYNTH];
static AUGraph graphs[CHANNELS / PER_SYNTH];

static const char *const instruments[128] = {
    "Acoustic Grand Piano", "Bright Acoustic Piano", "Electric Grand Piano", "Honkytonk Piano", "Electric Piano",
    "Chorused Piano", "Harpsichord", "Clavi", "Celesta", "Glockenspiel", "Music Box", "Vibraphone", "Marimba", "Xylophone",
    "Tubular bells", "Dulcimer", "Drawbar Organ", "Percussive Organ", "Rock Organ", "Church Organ", "Reed Organ", "Accordion",
    "Harmonica", "Tango Accordion", "Acoustic Nylon Guitar", "Acoustic Steel Guitar", "Electric Jazz Guitar",
    "Electric Clean Guitar", "Electric Guitar Muted", "Overdriven Guitar", "Distortion Guitar", "Guitar Harmonics",
    "Acoustic Fretless Bass", "Electric Bass Fingered", "Electric Bass Picked", "Fretless Bass", "Slap Bass 1", "Slap Bass 2",
    "Synth Bass 1", "Synth Bass 2", "Violin", "Viola", "Cello", "Contrabass", "Tremolo Strings", "Pizzicato Strings",
    "Orchestral Harp", "Timpani", "Acoustic String Ensemble", "Acoustic String Ensemble 2 ", "SynthStrings 1", "SynthStrings 2",
    "Aah Choir", "Ooh Choir", "SynthVox", "Orchestra Hit", "Trumpet", "Trombone", "Tuba", "Muted Trumpet", "French Horn",
    "Brass Section", "Synth Brass 1", "Synth Brass 2", "Soprano Sax", "Alto Sax", "Tenor Sax", "Baritone Sax", "Oboe",
    "English Horn", "Bassoon", "Clarinet", "Piccolo", "Flute", "Recorder", "Pan Flute", "Bottle Blow", "Shakuhachi", "Whistle",
    "Ocarina", "Square Wave", "Saw Wave", "Calliope", "Chiffer", "Charang", "Solo Vox", "5th Saw Wave", "Bass & Lead",
    "Fantasy", "Warm", "Polysynth", "Choir", "Bowed", "Metal", "Halo", "Sweep", "Ice Rain", "Sound Tracks", "Crystal",
    "Atmosphere", "Brightness", "Goblins", "Echoes", "Space", "Sitar", "Banjo", "Shamisen", "Koto", "Kalimba", "Bag Pipe",
    "Fiddle", "Shannai", "Tinkle Bell", "Agogo", "Steel Drums", "Woodblock", "Taiko Drum", "Melodic Tom", "Synth Drum",
    "Reverse Cymbal", "Guitar Fret Noise", "Breath Noise", "Seashore", "Bird Tweet", "Telephone Ring", "Helicopter", "Applause",
    "Gunshot",
};

static const char synthesizer_name[] = "QuickTime Music Synthesizer";

static const char *instrument_name(int32_t number)
{
    if (number >= 1 && number <= 128) return instruments[number - 1];
    switch (number - kFirstDrumkit) {
    case 1: return "Standard Kit";
    case 9: return "Room Kit";
    case 17: return "Power Kit";
    case 25: return "Electronic Kit";
    case 26: return "Analog Kit";
    case 33: return "Jazz Kit";
    case 41: return "Brush Kit";
    case 49: return "Orchestra Kit";
    case 57: return "SFX Kit";
    }
    return number > 0 ? "(GS Instrument)" : "";
}

static void put_name(uint8_t *out, const char *name)
{
    size_t n = strlen(name);
    if (n > 31) n = 31;
    memset(out, 0, 32);
    out[0] = (uint8_t)n;
    memcpy(out + 1, name, n);
}

static AudioUnit synth_for(int channel)
{
    int k = channel / PER_SYNTH;
    if (synths[k] || s32_muted()) return synths[k];
    const AudioComponentDescription synth = {kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple, 0, 0},
                                    end = {kAudioUnitType_Output, kAudioUnitSubType_DefaultOutput, kAudioUnitManufacturer_Apple, 0, 0};
    AUGraph graph = NULL;
    AUNode from, to;
    AudioUnit unit = NULL;
    if (NewAUGraph(&graph)) return NULL;
    if (AUGraphAddNode(graph, &synth, &from) || AUGraphAddNode(graph, &end, &to) || AUGraphOpen(graph) ||
        AUGraphConnectNodeInput(graph, from, 0, to, 0) || AUGraphNodeInfo(graph, from, NULL, &unit) || AUGraphInitialize(graph) ||
        AUGraphStart(graph)) {
        DisposeAUGraph(graph);
        return NULL;
    }
    graphs[k] = graph;
    synths[k] = unit;
    return unit;
}

static void send(struct note_channel *n, uint32_t status, uint32_t a, uint32_t b)
{
    int k = n->unit ? n->index : (int)(n - channels);
    AudioUnit unit = n->unit ? n->unit : synth_for(k);
    if (unit) MusicDeviceMIDIEvent(unit, status | (uint32_t)(k % PER_SYNTH + (k % PER_SYNTH >= 9)), a, b, n->offset);
}

static uint32_t seven_bits(int32_t value) { return value < 0 ? 0 : value > 127 ? 127 : (uint32_t)value; }

static void send_volume(struct note_channel *n)
{
    double level = n->volume / 65536.0 * n->controllers[kControllerVolume] / 32767.0 * n->controllers[kControllerPartVolume] / 32767.0;
    send(n, 0xb0, 7, seven_bits((int32_t)(level * 127 + 0.5)));
}

static void send_instrument(struct note_channel *n)
{
    int32_t number = n->instrument;
    int drums = number >= kFirstDrumkit;
    send(n, 0xb0, 0, drums ? 0x78 : 0x79);
    send(n, 0xb0, 32, 0);
    send(n, 0xc0, seven_bits(drums ? number - kFirstDrumkit - 1 : number - 1), 0);
}

static void send_bend(struct note_channel *n)
{
    double semitones = (n->controllers[kControllerPitchBend] + n->controllers[kControllerPartTranspose]) / 256.0;
    int32_t bend = 8192 + (int32_t)(semitones / 24 * 8192);
    bend = bend < 0 ? 0 : bend > 16383 ? 16383 : bend;
    send(n, 0xe0, (uint32_t)bend & 127, (uint32_t)bend >> 7);
}

static void reset_channel(struct note_channel *n)
{
    memset(n->controllers, 0, sizeof(n->controllers));
    n->controllers[kControllerVolume] = n->controllers[kControllerPartVolume] = 32767;
    send(n, 0xb0, 123, 0);
    send(n, 0xb0, 121, 0);
    send(n, 0xb0, 101, 0);
    send(n, 0xb0, 100, 0);
    send(n, 0xb0, 6, 24);
    send(n, 0xb0, 38, 0);
    send_instrument(n);
    send_volume(n);
}

static void set_controller(struct note_channel *n, int32_t number, int32_t value)
{
    n->controllers[number & 127] = value;
    switch (number) {
    case kControllerVolume:
    case kControllerPartVolume: send_volume(n); return;
    case kControllerPitchBend:
    case kControllerPartTranspose: send_bend(n); return;
    case kControllerPan: send(n, 0xb0, 10, value < 256 ? 64 : seven_bits((value - 256) / 2)); return;
    case 33: send(n, 0xd0, seven_bits(value >> 8), 0); return;
    case 64:
    case 65:
    case 66:
    case 67: send(n, 0xb0, (uint32_t)number, value > 0 ? 127 : 0); return;
    }
    if (number < 32 || (number >= 80 && number < 113)) send(n, 0xb0, (uint32_t)number, seven_bits(value >> 8));
}

int32_t qt_tone_instrument(const uint8_t *tone)
{
    int32_t number = (int32_t)qt_be32(tone + 68), gm = (int32_t)qt_be32(tone + 72);
    return number > 0 ? number : gm > 0 ? gm : 1;
}

static int channel_of(uint32_t handle)
{
    uint32_t k = handle - CHANNEL_MARK - 1;
    return k < CHANNELS && channels[k].used ? (int)k : -1;
}

static void drop_channel(int k)
{
    send(&channels[k], 0xb0, 120, 0);
    channels[k].used = 0;
}

static int new_channel(uint32_t owner, const uint8_t *request)
{
    for (int k = 0; k < CHANNELS; ++k) {
        if (channels[k].used) continue;
        struct note_channel *n = &channels[k];
        memset(n, 0, sizeof(*n));
        n->used = 1;
        n->owner = owner;
        memcpy(n->request, request, QT_REQUEST_SIZE);
        n->instrument = qt_tone_instrument(request + 8);
        n->volume = 65536;
        reset_channel(n);
        return k;
    }
    return -1;
}

static uint32_t atomic_instrument(const uint8_t *tone)
{
    uint32_t cell = gcalloc(1, 4), data = gmemdup(tone, TONE_SIZE), container = 0;
    if (!qt_toolbox("_QTNewAtomContainer", &cell, 1)) {
        container = gr32(cell);
        const uint32_t args[] = {container, 0, TONE, 1, 1, TONE_SIZE, data, 0};
        qt_toolbox("_QTInsertChild", args, 8);
    }
    gfree(data);
    gfree(cell);
    return container;
}

static int tone_of(uint32_t instrument, uint8_t *tone)
{
    uint32_t container = instrument ? qt_toolbox("_RecoverHandle", &instrument, 1) : 0;
    if (!container) return 0;
    uint32_t cell = gcalloc(1, 8);
    const uint32_t find[] = {container, 0, TONE, 1, 0};
    uint32_t atom = qt_toolbox("_QTFindChildByIndex", find, 5);
    const uint32_t get[] = {container, atom, cell, cell + 4};
    int ok = atom && !(int16_t)qt_toolbox("_QTGetAtomDataPtr", get, 4) && gr32(cell) >= TONE_SIZE && gr32(cell + 4);
    if (ok) memcpy(tone, g2h(gr32(cell + 4)), TONE_SIZE);
    gfree(cell);
    return ok;
}

static uint32_t handle_of(int k) { return k < 0 ? 0 : CHANNEL_MARK + (uint32_t)k + 1; }

static void play(struct note_channel *n, int32_t pitch, int32_t velocity)
{
    uint32_t v = seven_bits(velocity);
    send(n, v ? 0x90 : 0x80, seven_bits(pitch > 127 ? pitch >> 8 : pitch), v);
}

uint32_t qt_note_channel_new(uint32_t owner, const uint8_t *request)
{
    pthread_mutex_lock(&lock);
    uint32_t handle = handle_of(new_channel(owner, request));
    pthread_mutex_unlock(&lock);
    return handle;
}

#define WITH_CHANNEL(what)                                                                                                         \
    pthread_mutex_lock(&lock);                                                                                                     \
    int k = channel_of(channel);                                                                                                   \
    if (k >= 0) what;                                                                                                              \
    pthread_mutex_unlock(&lock)

void qt_note_channel_free(uint32_t channel) { WITH_CHANNEL(drop_channel(k)); }

void qt_note_channel_play(uint32_t channel, int32_t pitch, int32_t velocity) { WITH_CHANNEL(play(&channels[k], pitch, velocity)); }

void qt_note_channel_control(uint32_t channel, int32_t controller, int32_t value)
{
    WITH_CHANNEL(set_controller(&channels[k], controller, value));
}

void qt_note_channel_reset(uint32_t channel) { WITH_CHANNEL(reset_channel(&channels[k])); }

void qt_note_channel_volume(uint32_t channel, int32_t volume)
{
    WITH_CHANNEL({
        channels[k].volume = volume;
        send_volume(&channels[k]);
    });
}

static int32_t channel_call(int k, int16_t selector, const uint32_t *a)
{
    struct note_channel *n = &channels[k];
    switch (selector) {
    case 0x0005: drop_channel(k); return noErr;
    case 0x0006:
        if (a[1]) gw32(a[1], (uint32_t)k + 1);
        if (a[2]) gw32(a[2], (uint32_t)(k % PER_SYNTH) + 1);
        return noErr;
    case 0x0007:
    case 0x0008:
    case 0x002a:
    case 0x002c: return noErr;
    case 0x000b:
        n->volume = (int32_t)a[1];
        send_volume(n);
        return noErr;
    case 0x000c: reset_channel(n); return noErr;
    case 0x000d: play(n, (int32_t)a[1], (int32_t)a[2]); return noErr;
    case 0x000e:
        if (a[1] < 1 || a[1] > 127) return paramErr;
        set_controller(n, (int32_t)a[1], (int32_t)a[2]);
        return noErr;
    case 0x002d:
        if (a[1] < 1 || a[1] > 127 || !a[2]) return paramErr;
        gw32(a[2], (uint32_t)n->controllers[a[1]]);
        return noErr;
    case 0x000f:
    case 0x0028: return badKnob;
    case 0x0010:
        if (!a[1] || !a[2]) return paramErr;
        gw32(a[2], (uint32_t)qt_tone_instrument(g2h(a[1])));
        return noErr;
    case 0x0011:
    case 0x002b:
        n->instrument = (int32_t)a[1];
        send_instrument(n);
        return noErr;
    case 0x0022:
        if (!a[1]) return paramErr;
        memcpy(g2h(a[1]), n->request, QT_REQUEST_SIZE);
        return noErr;
    case 0x0023: {
        if (!a[1]) return paramErr;
        uint32_t length = gr16(a[1]);
        const uint8_t *data = g2h(a[1] + 6);
        if (length < 2 || data[0] < 0x80 || data[0] >= 0xf0) return noErr;
        if (data[0] >> 4 == 0xb && length > 2 && data[1] < 32)
            set_controller(n, data[1], data[1] == kControllerPan ? 256 + 2 * data[2] : data[2] << 8);
        else
            send(n, data[0] & 0xf0, data[1], length > 2 ? data[2] : 0);
        if (data[0] >> 4 == 0xc) n->instrument = data[1] + 1;
        return noErr;
    }
    }
    return badComponentSelector;
}

static int32_t registered_device(const uint32_t *a)
{
    if (a[0] > 1) return paramErr;
    if (a[0]) {
        if (a[1]) gw32(a[1], SOFT_SYNTHESIZER);
        if (a[2]) put_name(g2h(a[2]), synthesizer_name);
        if (a[3]) memset(g2h(a[3]), 0, 32);
        if (a[4]) gw32(a[4], qt_open_default(QT_FOURCC('m', 'u', 's', 'i'), SOFT_SYNTHESIZER));
    }
    return 1;
}

static int32_t allocator_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    uint32_t a[5] = {0}, owner = (uint32_t)(uintptr_t)self;
    for (unsigned k = 0; k < words && k < 5; ++k) a[k] = args[k];
    switch (selector) {
    case kComponentOpenSelect:
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00020000;
    case kComponentCanDoSelect:
        switch ((int16_t)a[0]) {
        case 0x0012:
        case 0x0013:
        case 0x0024: return 0;
        }
        return (int16_t)a[0] < 0 || ((int16_t)a[0] >= 0x0002 && (int16_t)a[0] <= 0x002d);
    case 0x0002: return registered_device(a);
    case 0x0021:
        for (int k = 0; k < 2; ++k)
            if (a[k]) gw32(a[k], s32_handle_new(98, 1));
        return noErr;
    case 0x0025: {
        uint8_t request[QT_REQUEST_SIZE] = {0};
        if (!a[2] || !tone_of(a[0], request + 8)) return paramErr;
        qt_put16(request + 2, 1);
        gw32(a[2], qt_note_channel_new(owner, request));
        return gr32(a[2]) ? noErr : noteChannelNotAllocated;
    }
    case 0x0026: {
        uint8_t tone[TONE_SIZE];
        if (!tone_of(a[1], tone)) return paramErr;
        const uint32_t set[] = {a[0], (uint32_t)qt_tone_instrument(tone)};
        return allocator_component(self, 0x0011, set, 2);
    }
    }
    int32_t err = noErr;
    pthread_mutex_lock(&lock);
    switch (selector) {
    case kComponentCloseSelect:
        for (int k = 0; k < CHANNELS; ++k)
            if (channels[k].used && channels[k].owner == owner) drop_channel(k);
        break;
    case 0x0003:
    case 0x0029: break;
    case 0x0004:
        if (!a[0] || !a[1]) {
            err = paramErr;
            break;
        }
        gw32(a[1], handle_of(new_channel(owner, g2h(a[0]))));
        err = gr32(a[1]) ? noErr : noteChannelNotAllocated;
        break;
    case 0x001b:
        if (!a[1]) {
            err = paramErr;
            break;
        }
        uint8_t *tone = g2h(a[1]);
        memset(tone, 0, 76);
        put_name(tone + 36, instrument_name((int32_t)a[0]));
        qt_put32(tone + 68, a[0]);
        qt_put32(tone + 72, a[0]);
        if ((int32_t)a[0] <= 0) err = badInstrument;
        break;
    case 0x001f: {
        uint32_t left = a[0], found = 0, count = 0;
        for (uint32_t k = 0; k < CHANNELS; ++k) {
            if (!channels[k].used) continue;
            ++count;
            if (left && !--left) found = handle_of((int)k);
        }
        if (a[1]) gw32(a[1], found);
        err = !count || (a[0] && !found) ? noNoteChannels : (int32_t)count;
        break;
    }
    default: {
        int k = channel_of(a[0]);
        int known = (selector >= 0x0005 && selector <= 0x0011) || (selector >= 0x0022 && selector <= 0x002d);
        err = !known ? badComponentSelector : k < 0 ? badNoteChannel : channel_call(k, selector, a);
    }
    }
    pthread_mutex_unlock(&lock);
    return err;
}

struct part {
    uint32_t channel;
    int32_t instrument, polyphony;
    int32_t controllers[128];
};

struct synthesizer {
    int32_t tune;
    struct part *parts[PARTS];
};

static struct part *part_at(struct synthesizer *s, uint32_t number)
{
    if (number < 1 || number > PARTS) return NULL;
    struct part **part = &s->parts[number - 1];
    if (!*part) {
        *part = calloc(1, sizeof(**part));
        (*part)->polyphony = 64;
        (*part)->controllers[kControllerVolume] = 32767;
    }
    return *part;
}

static uint32_t part_channel(struct synthesizer *s, struct part *part)
{
    if (part->channel) return part->channel;
    uint8_t request[QT_REQUEST_SIZE] = {0};
    qt_put32(request + 76, (uint32_t)part->instrument);
    part->channel = qt_note_channel_new((uint32_t)(uintptr_t)s, request);
    for (int k = 0; k < 128; ++k)
        if (part->controllers[k]) qt_note_channel_control(part->channel, k, part->controllers[k]);
    return part->channel;
}

static void set_part_instrument(struct part *part, uint32_t number)
{
    part->instrument = (int32_t)number;
    pthread_mutex_lock(&lock);
    int k = channel_of(part->channel);
    if (k >= 0) {
        channels[k].instrument = (int32_t)number;
        send_instrument(&channels[k]);
    }
    pthread_mutex_unlock(&lock);
}

static uint32_t instrument_list(void)
{
    uint32_t h = s32_handle_new(12 + 128 * 16, 1), at = gr32(h);
    gw32(at, 128);
    for (uint32_t k = 0; k < 128; ++k) gw32(at + 12 + 16 * k, k + 1);
    return h;
}

static int32_t synthesizer_component(struct qt_instance *self, int16_t selector, const uint32_t *args, unsigned words)
{
    uint32_t a[4] = {0};
    for (unsigned k = 0; k < words && k < 4; ++k) a[k] = args[k];
    struct synthesizer *s = self->state;
    switch (selector) {
    case kComponentOpenSelect: self->state = calloc(1, sizeof(*s)); return noErr;
    case kComponentCloseSelect:
        for (int k = 0; s && k < PARTS; ++k) {
            if (s->parts[k] && s->parts[k]->channel) qt_note_channel_free(s->parts[k]->channel);
            free(s->parts[k]);
        }
        free(s);
        self->state = NULL;
        return noErr;
    case kComponentTargetSelect: return noErr;
    case kComponentVersionSelect: return 0x00020000;
    case kComponentCanDoSelect: return (int16_t)a[0] <= 0x0032 && (int16_t)a[0] != 0x001b && (int16_t)a[0] != 0x001c && (int16_t)a[0] != 0x0023 && (int16_t)a[0] != 0x0024 && (int16_t)a[0] != 0x0026 && (int16_t)a[0] != 0x0027 && (int16_t)a[0] != 0x002e;
    case 0x0001:
        if (!a[0]) return paramErr;
        memset(g2h(a[0]), 0, 132);
        gw32(a[0], SOFT_SYNTHESIZER);
        put_name(g2h(a[0] + 4), synthesizer_name);
        gw32(a[0] + 36, 0x5039);
        gw32(a[0] + 40, 46);
        gw32(a[0] + 44, PARTS);
        gw32(a[0] + 48, 128);
        gw32(a[0] + 60, PARTS);
        gw32(a[0] + 76, 2);
        for (uint32_t k = 0; k < 12; ++k) gw32(a[0] + 84 + 4 * k, 0xffffffff);
        return noErr;
    case 0x001d:
    case 0x001e: return -1;
    case 0x001f: return s->tune;
    case 0x0020: s->tune = (int32_t)a[0]; return noErr;
    case 0x0016: {
        if (!a[0]) return paramErr;
        int32_t number = qt_tone_instrument(g2h(a[0]));
        if (a[1]) gw32(a[1], (uint32_t)number);
        if (a[2]) gw32(a[2], number > 128 ? 9 : 8);
        return noErr;
    }
    case 0x002f:
        if (!a[1]) return paramErr;
        gw32(a[1], instrument_list());
        return noErr;
    case 0x002a:
    case 0x0031: return noErr;
    case 0x0012: return 0;
    case 0x0013: return badKnobValue;
    case 0x002b:
    case 0x002c:
    case 0x002d: return badKnob;
    }
    if (selector < 0x0002 || selector > 0x0032 || selector == 0x001b || selector == 0x001c || selector == 0x0023 || selector == 0x0024 ||
        selector == 0x0026 || selector == 0x0027 || selector == 0x002e)
        return badComponentSelector;
    struct part *part = part_at(s, a[0]);
    if (!part) return illegalPart;
    switch (selector) {
    case 0x0002:
        if (a[1]) gw32(a[1], 0);
        if (a[2]) gw32(a[2], (uint32_t)part->polyphony);
        return noErr;
    case 0x0003:
    case 0x0015: return noErr;
    case 0x0004:
    case 0x0032: set_part_instrument(part, a[1]); return noErr;
    case 0x0005: return part->instrument;
    case 0x0009: {
        uint8_t tone[TONE_SIZE] = {0};
        if (!a[1]) return paramErr;
        uint32_t number = part->instrument > 0 ? (uint32_t)part->instrument : 1;
        put_name(tone + 36, instrument_name((int32_t)number));
        qt_put32(tone + 68, number);
        qt_put32(tone + 72, number);
        gw32(a[1], atomic_instrument(tone));
        return gr32(a[1]) ? noErr : memFullErr;
    }
    case 0x000a: {
        uint8_t tone[TONE_SIZE];
        if (!tone_of(a[1], tone)) return badInstrument;
        set_part_instrument(part, (uint32_t)qt_tone_instrument(tone));
        return noErr;
    }
    case 0x0010:
    case 0x0011: return badKnob;
    case 0x0014:
        if (!a[1]) return paramErr;
        put_name(g2h(a[1]), instrument_name(part->instrument));
        return noErr;
    case 0x0017: qt_note_channel_play(part_channel(s, part), (int32_t)a[1], (int32_t)a[2]); return noErr;
    case 0x0018:
        memset(part->controllers, 0, sizeof(part->controllers));
        part->controllers[kControllerVolume] = 32767;
        qt_note_channel_reset(part->channel);
        return noErr;
    case 0x0019:
        part->controllers[a[1] & 127] = (int32_t)a[2];
        qt_note_channel_control(part_channel(s, part), (int32_t)a[1], (int32_t)a[2]);
        return noErr;
    case 0x001a: return part->controllers[a[1] & 127];
    }
    return badComponentSelector;
}

struct event {
    int64_t frame;
    int32_t order, part, kind, a, b;
};

struct events {
    struct event *at;
    int count, capacity;
};

static void add_event(struct events *list, struct event e)
{
    if (list->count == list->capacity) {
        list->capacity = list->capacity ? 2 * list->capacity : 256;
        list->at = realloc(list->at, (size_t)list->capacity * sizeof(e));
    }
    e.order = list->count;
    list->at[list->count++] = e;
}

static int earlier(const void *x, const void *y)
{
    const struct event *a = x, *b = y;
    if (a->frame != b->frame) return a->frame < b->frame ? -1 : 1;
    if ((a->kind == NOTE_OFF) != (b->kind == NOTE_OFF)) return a->kind == NOTE_OFF ? -1 : 1;
    return a->order - b->order;
}

static void gather_events(struct events *list, struct qt_media *md, double per_unit)
{
    for (int64_t n = 0; n < md->samples; ++n) {
        struct qt_sample_place at;
        int32_t length = 0;
        int64_t when = 0;
        if (!qt_media_sample(md, n, &at, &length)) break;
        uint8_t *bytes = malloc(at.size + 4);
        uint32_t words = qt_media_read(md, at.dref, at.offset, bytes, at.size) ? 0 : at.size / 4;
        struct qt_tune_event e;
        for (uint32_t k = 0; when < length && k < words && qt_tune_event(bytes + 4 * k, words - k, &e); k += (uint32_t)e.words) {
            int64_t frame = llround((double)(at.start + when) * per_unit);
            if (e.type == kRestEvent) {
                when += e.duration;
            } else if (e.type == kNoteEvent || e.type == kXNoteEvent) {
                add_event(list, (struct event){frame, 0, e.part, NOTE_ON, e.a, e.b});
                add_event(list, (struct event){frame + llround(e.duration * per_unit), 0, e.part, NOTE_OFF, e.a, 0});
            } else if (e.type == kControlEvent || e.type == kXControlEvent) {
                add_event(list, (struct event){frame, 0, e.part, CONTROL, e.a, e.b});
            } else if (e.type == kMarkerEvent && e.a == kMarkerEnd && !e.b) {
                break;
            }
        }
        free(bytes);
    }
    qsort(list->at, (size_t)list->count, sizeof(*list->at), earlier);
}

static AudioUnit offline_synth(void)
{
    const AudioComponentDescription synth = {kAudioUnitType_MusicDevice, kAudioUnitSubType_DLSSynth, kAudioUnitManufacturer_Apple, 0, 0};
    AudioComponent component = AudioComponentFindNext(NULL, &synth);
    AudioUnit unit = NULL;
    if (!component || AudioComponentInstanceNew(component, &unit)) return NULL;
    const UInt32 offline = 1, block = BLOCK;
    const AudioStreamBasicDescription format = {QT_MUSIC_RATE, kAudioFormatLinearPCM, kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved, 4, 1, 4, 2, 32, 0};
    AudioUnitSetProperty(unit, kAudioUnitProperty_OfflineRender, kAudioUnitScope_Global, 0, &offline, sizeof(offline));
    AudioUnitSetProperty(unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &block, sizeof(block));
    if (!AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &format, sizeof(format)) && !AudioUnitInitialize(unit))
        return unit;
    AudioComponentInstanceDispose(unit);
    return NULL;
}

/* The media's tunes as interleaved stereo at QT_MUSIC_RATE. */
float *qt_music_render(struct qt_media *md, uint32_t *frames)
{
    double seconds = md->scale > 0 ? (double)md->duration / md->scale : 0;
    if (!md->ndescs || md->descs[0].size < 24 || seconds <= 0 || seconds > 3600) return NULL;
    const uint8_t *header = md->descs[0].bytes + 20, *request;
    uint32_t words = (md->descs[0].size - 20) / 4, number = 0;
    struct note_channel *parts = calloc(CHANNELS, sizeof(*parts));
    AudioUnit units[CHANNELS / PER_SYNTH] = {NULL};
    int numbers[CHANNELS], count = 0;
    *frames = (uint32_t)llround(seconds * QT_MUSIC_RATE);
    float *out = calloc((size_t)*frames + 1, 2 * sizeof(float));
    while (count < CHANNELS && (request = qt_tune_requests(header, words, count, &number))) {
        AudioUnit *unit = &units[count / PER_SYNTH];
        if (!*unit && !(*unit = offline_synth())) break;
        struct note_channel *n = &parts[count];
        n->unit = *unit;
        n->index = count;
        n->instrument = qt_tone_instrument(request + 8);
        n->volume = 65536;
        numbers[count++] = (int)number;
        reset_channel(n);
    }
    struct events list = {0};
    gather_events(&list, md, (double)QT_MUSIC_RATE / md->scale);
    int next = 0;
    for (uint32_t done = 0; count && done < *frames; done += BLOCK) {
        for (; next < list.count && list.at[next].frame < done + BLOCK; ++next) {
            const struct event *e = &list.at[next];
            struct note_channel *n = NULL;
            for (int k = 0; k < count && !n; ++k)
                if (numbers[k] == e->part) n = &parts[k];
            if (!n) continue;
            n->offset = e->frame > done ? (uint32_t)(e->frame - done) : 0;
            if (e->kind == CONTROL) set_controller(n, e->a, e->b);
            else play(n, e->a, e->b);
        }
        for (int u = 0; u < CHANNELS / PER_SYNTH && units[u]; ++u) {
            float left[BLOCK], right[BLOCK];
            struct {
                AudioBufferList list;
                AudioBuffer second;
            } buffers = {{2, {{1, sizeof(left), left}}}, {1, sizeof(right), right}};
            AudioUnitRenderActionFlags flags = 0;
            const AudioTimeStamp when = {.mFlags = kAudioTimeStampSampleTimeValid, .mSampleTime = done};
            if (AudioUnitRender(units[u], &flags, &when, 0, BLOCK, &buffers.list)) continue;
            const float *l = buffers.list.mBuffers[0].mData, *r = buffers.second.mData;
            for (uint32_t k = 0; k < BLOCK && done + k < *frames; ++k) {
                out[2 * (done + k)] += l[k];
                out[2 * (done + k) + 1] += r[k];
            }
        }
    }
    for (int u = 0; u < CHANNELS / PER_SYNTH; ++u)
        if (units[u]) AudioComponentInstanceDispose(units[u]);
    free(list.at);
    free(parts);
    return out;
}

void qt_music_init(void)
{
    qt_register_builtin(QT_FOURCC('n', 'o', 't', 'a'), 0, QT_FOURCC('a', 'p', 'p', 'l'), 0, "Note Allocator", "Plays notes", allocator_component);
    qt_register_builtin(QT_FOURCC('m', 'u', 's', 'i'), SOFT_SYNTHESIZER, QT_FOURCC('a', 'p', 'p', 'l'), 0, synthesizer_name, "Plays notes", synthesizer_component);
}
