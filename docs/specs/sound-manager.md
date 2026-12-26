# Sound Manager, sound input and the AudioToolbox gaps: specification

This specification covers the rest of the 32-bit Sound Manager (`Sound.h`), `SystemSound.h`, and the two AudioToolbox headers whose calls the host lost or never bridged: `AUMIDIController.h` and `MusicPlayer.h`. It extends the Sound Manager in `src/bridge/sound.c` and the output devices and Apple Mixer of [`sound-components.md`](sound-components.md).

The tier-2 list (`tier2/sound-color-print.txt`) marks each function of these headers as missing (32-bit only, not provided), host (the host exports it, but nothing bridges it) or bridged (provided today). Its 66 missing functions in these headers, and the 85 host functions that work on emulated state, are all classified here:

- **behaviour**: observable state, results and errors, specified in a phase;
- **documented failure**: an exact result for something that cannot happen here, in the [table](#documented-failures);
- **trivial**: UPPs, one line each in the [table](#trivial);
- **bridge to host**: the host's function, with the conversion the [table](#bridge-to-host) gives.

The host functions are included because they would bypass emulated state: `SystemSound.h`'s calls would play through the host's system sound server, past `S32_MUTE` and the audio capture, and take emulated `FSRef`s; `MusicPlayer.h`'s calls take emulated `FSRef`/`FSSpec`s, the AUGraph and AudioUnit records of `audio_unit.c`, and callbacks, and nothing bridges them today. `UnsignedFixedMulDiv` is pure arithmetic and is listed so the header is complete. The 44 bridged functions of `Sound.h` keep working; [Corrections](#corrections) says where their behaviour changes.

It follows the tier-2 process in [`docs/clean-room.md`](../clean-room.md). This document and the tests it names were written from allowed sources only.

## Rules for the implementation

- The rules of [`quickdraw.md`](quickdraw.md#rules-for-the-implementation) apply unchanged: this document, its tests, the SDK headers, the documentation under [Sources](#sources), the current tree and black-box runs of programs under 32Silicon; no disassembly, no other reimplementations.
- Each phase is implemented on its own, with its tests renamed from `.expected.pending` to `.expected` in the commit that lands it.
- Where this document is silent, follow the header comments and the documentation; where they are silent too, choose the simplest behaviour that keeps the documented invariants and add it to [Decisions](#decisions).
- No run may play sound unmuted, record from a microphone or change the host's volume or alert settings.

## What exists today

From the tree at `d6754f0`:

- **Channels** (`sound.c`): `SndNewChannel` (any synth number; `kUseOptionalOutputDevice` opens an output device as `sound-components.md` describes), `SndDisposeChannel`, `SndDoCommand`, `SndDoImmediate`. Commands: `bufferCmd`, `soundCmd` (stores the voice), `freqCmd`/`freqDurationCmd` (play the voice), `waitCmd`/`restCmd`, `quietCmd`, `flushCmd`, `pauseCmd`, `resumeCmd`, `callBackCmd`, `ampCmd`/`getAmpCmd`, `volumeCmd`/`getVolumeCmd`, `rateCmd`/`getRateCmd`, `rateMultiplierCmd`/`getRateMultiplierCmd`, `availableCmd` (1), `versionCmd` (0x00030000), `totalLoadCmd`/`loadCmd` (0); other commands are accepted and ignored. Each channel has its own host output (44.1 kHz float stereo) through `audio_output_open`, so `S32_MUTE` and `S32_AUDIO_CAPTURE` apply; rate conversion is linear; a channel's gain is amplitude × channel volume × the default output volume.
- **Sound headers**: `stdSH` 8-bit offset binary; `extSH` and `cmpSH` with `'NONE'` read as native little-endian when 16-bit; `cmpSH` with `'twos'`, `'sowt'`, `'raw '`, `'fl32'`, `'fl64'`, `'in24'`, `'in32'`; compression IDs other than 0 and −1 are refused (`badFormat`).
- **`SndPlay`** reads format 1 (skipping modifiers) and format 2 resources as big-endian, converts each header it finds behind a `dataOffsetFlag` command into a native copy, queues only those commands, and waits for a synchronous play (or a NULL channel, which gets a temporary one) for at most 60 seconds. A NULL or empty handle gives `paramErr`.
- **Status and version**: `SndChannelStatus` (current time from frames played, busy, disposed, paused), `SndManagerStatus` (100, channel count, 0), `SndSoundManagerVersion` 3.6.0 (0x03608000), `Get`/`SetDefaultOutputVolume` (one process-wide level), `GetCompressionInfo` (PCM formats, `'fl32'`, `'in32'`, `'fl64'`, `'in24'`, `'ima4'`, `'ulaw'`, `'alaw'`; `badFormat` for the rest, MACE included).
- **Sound input**: `SPBVersion` 1.0.0 (0x01008000); `SPBOpenDevice` and `SPBGetIndexedDevice` return `siNoSoundInHardware` (−220); the other `SPB*` calls return `siBadRefNum` (−229). Bejeweled 2 imports `SPBOpenDevice`, `SPBRecord` and friends and plays with these answers.
- **UPPs**: `New`/`Dispose` for `SndCallBack`, `SICompletion`, `SIInterrupt` and `FilePlayCompletion` are the identity and nothing.
- **Elsewhere**: `SysBeep` (`carbon_core.c`) does nothing; `NSBeep` beeps through the host only when neither headless nor muted. AUGraphs and AudioUnits are host objects wrapped in `audio_unit.c`'s records, whose device outputs get a tap (mute and capture). Nothing bridges `MusicPlayer.h`, `AUMIDIController.h`, `SystemSound.h` or CoreMIDI.
- Every other function of these headers is unimplemented and fails soft.

## Not part of Mac OS X

`SndStartFilePlay`, `SndPauseFilePlay`, `SndStopFilePlay`, `SndPlayDoubleBuffer`, `SndRecordToFile`, `SPBRecordToFile`, `SndControl`, `SndAddModifier`, the MACE calls (`MACEVersion`, `Comp3to1`, `Exp1to3`, `Comp6to1`, `Exp1to6`), the `Audio*` component calls and `SetSoundVol`/`GetSoundVol` are not specified. The 10.6 `Sound.h` marks each "Mac OS X: not available" (or lists it among the obsolete Sound Driver calls), Technical Note TN1198 lists them as not in Carbon, and the i386 stub of `CarbonSound.framework` in the 10.6 SDK does not export them, so no Mac OS X program can import them. The same holds for the commands `Sound.h` puts under `CALL_NOT_IN_CARBON`; `sound.c` keeps executing the ones it already knows (`freqCmd`, `ampCmd`, `rateCmd` and the rest), which is harmless.

## Model

### Sound resources and their byte order

- **'snd ' resources are native-endian in memory.** The Sound Manager 3.x notes say "Sound, 'snd ', resources defined to be native endian format. Calling GetResource(soundListRsrc, 1) ... will perform endian swapping of all values in the resource. The Sound Manager API assumes any 'snd ' used (for example, the SndPlay function) will be in the native endian format", and "the SetupSndHeader function will create a header in native endian format as well"; the Universal Binary Programming Guidelines say Mac OS X swaps "standard resources" for the application. So the Resource Manager gets a flipper for `'snd '` ([Amendments](#amendments-to-other-specifications), 1), and every Sound Manager call reads and writes `'snd '` data and sound headers in native order. Data on disk stays big-endian.
- **What the flipper swaps.** Format 1: `format`, `numModifiers`, each modifier's `modNumber` (2) and `modInit` (4), `numCommands`, each command's `cmd` (2), `param1` (2) and `param2` (4). Format 2: `format`, `refCount`, `numCommands` and the commands. Then, for each command with `dataOffsetFlag` whose `param2` is an offset inside the resource, the sound header there:
  - every header: `samplePtr`, `length`/`numChannels`, `sampleRate`, `loopStart`, `loopEnd` (4 bytes each); `encode` and `baseFrequency` are bytes;
  - `extSH` (0xFF): `numFrames`, `markerChunk`, `instrumentChunks`, `AESRecording` (4), `sampleSize`, `futureUse1` (2), `futureUse2`–`4` (4); `AIFFSampleRate` as five 16-bit words;
  - `cmpSH` (0xFE): `numFrames`, `markerChunk`, `format` (as a 32-bit integer, so it reads as the right `OSType`), `futureUse2`, `stateVars`, `leftOverSamples` (4), `compressionID`, `packetSize`, `snthID`, `sampleSize` (2); `AIFFSampleRate` as five words;
  - the samples: 16-bit samples of an `extSH`, and of a `cmpSH` whose format is `'NONE'` or 0 with `compressionID` 0 or −1 ("The uncompressed formats are assumed to be in native format of the platform"), are swapped; samples of every other format (`'twos'`, `'sowt'`, `'fl32'` and the rest name their own byte order; compressed data is bytes) and 8-bit samples are left alone.
  - Headers whose offset or sample data runs past the end of the resource, and resources with a format other than 1 or 2, are left as they are (a decision, as for carbon-ui's other flippers). Writing a resource swaps it back.
- **Locating the header.** A sound resource's header is the data of its first `soundCmd` or `bufferCmd` with `dataOffsetFlag` set (IM: Sound p. 2-56): the offset is `param2`. Format 1 counts 6 bytes per modifier and 8 per command; format 2 skips `refCount`.

### Sound headers

| Header | Kind | `SoundComponentData.format` it describes |
|---|---|---|
| `stdSH` (0x00) | 8-bit mono, offset binary | `'raw '` |
| `extSH` (0xFF) | 8-bit offset binary or 16-bit native | `'raw '` (8-bit), `'twos'` (every other size, although the samples are native) |
| `cmpSH` (0xFE), `compressionID` −1 (`fixedCompression`) or −2 | its `format`; `'NONE'` or 0 is `'raw '` for 8 bits and `'sowt'` otherwise | that format |
| `cmpSH`, `compressionID` 3 (`threeToOne`) or 4 (`sixToOne`) | MACE | `'MAC3'`, `'MAC6'` |
| `cmpSH`, `compressionID` 0 | uncompressed | `'twos'` and `'sowt'` keep their name, 16-bit `'raw '` is `'twos'`, anything else is `'NONE'` read as above |

Any other `compressionID`, and a format without an entry in the [compression table](#compression-information), gives `siInvalidCompression` (−223). A channel plays 16-bit `extSH` samples as `'sowt'`.

### Compression information

`GetCompressionInfo(compressionID, format, numChannels, sampleSize, &info)` fills a 20-byte `CompressionInfo` ("recordSize = 20"). `compressionID` 0, 3 and 4 name `'NONE'`, `'MAC3'` and `'MAC6'` whatever `format` says; with −1 and −2 the `format` decides. `'NONE'` is reported as `'raw '` for 8 bits and as `'sowt'` otherwise. `bytesPerFrame` is `bytesPerPacket × numChannels`. The values are Mac OS X 10.7.5's:

| Format | compressionID | samplesPerPacket | bytesPerPacket | bytesPerSample |
|---|---|---|---|---|
| `'raw '` | 0 | 1 | sampleSize / 8 | sampleSize / 8 |
| `'twos'`, `'sowt'`, 8-bit | 0 | 1 | 1 | 1 |
| `'twos'`, `'sowt'`, other sizes | −1 | 1 | 2 | 2 |
| `'fl32'`, `'in32'` | −1 | 1 | 4 | 2 |
| `'fl64'` | −1 | 1 | 8 | 2 |
| `'in24'` | −1 | 1 | 3 | 2 |
| `'MAC3'` | 3 | 6 | 2 | 1 |
| `'MAC6'` | 4 | 6 | 1 | 1 |
| `'ima4'` | −1 | 64 | 34 | 2 |
| `'ulaw'`, `'alaw'` | −1 | 1 | 1 | 2 |

The formats of the QuickTime decompressors Mac OS X registers (`'dvca'`, `'QDMC'`, `'QDM2'`, `'Qclp'`, `'.mp3'`, `'mp4a'`, `'dvi '` and the Microsoft ones) are in the table of `sound_headers.c`. Any other format returns `siInvalidCompression` (−223) with `format` stored in `info`; a NULL `info` returns `paramErr`.

`GetCompressionName(type, name)` stores a Pascal string (Mac Roman): `'MAC3'` "MACE 3:1", `'MAC6'` "MACE 6:1", `'ima4'` "IMA 4:1", `'ulaw'` "µLaw 2:1" (µ is 0xB5), `'alaw'` "ALaw 2:1", `'raw '` an empty string, `'twos'` "16-bit Big Endian", `'sowt'` "16-bit Little Endian", `'fl32'` "32-bit Floating Point", `'fl64'` "64-bit Floating Point", `'in24'` "24-bit Integer", `'in32'` "32-bit Integer". `'NONE'` and unknown types return `siInvalidCompression` and store nothing.

### Information selectors

`SndGetInfo`/`SndSetInfo` (a channel), `GetSoundOutputInfo`/`SetSoundOutputInfo` (an output device; NULL "causes the default output device to be used"), `SoundManagerGetInfo`/`SoundManagerSetInfo` and `SoundConverterGetInfo`/`SetInfo` share one rule for passing values (TN1048, IM: Sound p. 5-308): a get call stores the value at `infoPtr`; a set call takes a value of 4 bytes or less in `infoPtr` itself, and a pointer to anything larger. `SPBSetDeviceInfo` is the exception: it always takes a pointer to the value (Inside Macintosh: Sound chapter 3, Q&A SND12). An unknown selector returns `siUnknownInfoType` (−231) and changes nothing.

| Selector | Type | Channel (`SndGet`/`SetInfo`) | Default output (`Get`/`SetSoundOutputInfo`) |
|---|---|---|---|
| `siVolume` `'volu'` | long, right in the high word, 0x0100 = 1.0 | get, set: the channel volume, the same value `volumeCmd` sets and `getVolumeCmd` reads | get, set: the output volume below |
| `siHardwareVolume` `'hvol'`, `siSpeakerVolume` `'svol'`, `siHeadphoneVolume` `'pvol'` | long, as `siVolume` | as for the output | get, set: the output volume |
| `siHardwareMute` `'hmut'`, `siSpeakerMute`, `siHeadphoneMute` | short 0/1 | as for the output | get, set: mutes every Sound Manager channel of the process (not the host) |
| `siRateMultiplier` `'rmul'` | UnsignedFixed | get, set: as `rateMultiplierCmd` | — |
| `siSampleRate` `'srat'` | UnsignedFixed | get: 44100.0; set: the same value, others `siInvalidSampleRate` | the same |
| `siNumberChannels` `'chan'`, `siChannelAvailable` | short | get: 2; set: 2, others `notEnoughHardwareErr` | the same |
| `siSampleSize` `'ssiz'` | short | get: 16; set: 16, others `siInvalidSampleSize` | the same |
| `siSampleRateAvailable`, `siSampleSizeAvailable` | short count, then a new handle | get: 16000, 22050, 32000, 44100 and 48000 Hz; 16 bits | the same |
| `siHardwareFormat` `'hwfm'` | `SoundComponentData` (28 bytes) | get: flags 0, `'sowt'`, 2, 16, 44100.0, 512, NULL, 0 | get: the same |
| `siHardwareBusy` `'hwbs'` | short | — | get: 1 while any channel is playing or has queued sound |
| `siOutputDeviceName` `'onam'` | Str255 | — | get: the host default output device's name |
| `siOutputLatency` `'olte'` | UnsignedFixed seconds | — | get: the host output's latency |
| `siHardwareVolumeSteps` `'hstp'`, `siHeadphoneVolumeSteps` `'hdst'` | short | — | get: 256 |

"The output volume" is the process-wide level that `GetDefaultOutputVolume`/`SetDefaultOutputVolume` already keep; each side is at most 0x0100, it scales every Sound Manager channel and never reaches the host. A device that is not an output component gives −2004. `siPreMixerSoundComponent`, `siPostMixerSoundComponent` and the codec selectors (`siCompressionParams`, `siDecompressionParams`, `siOptionsDialog`) are unknown selectors on channels and outputs: no effect chain exists.

`SoundManagerGetInfo(siSupportedExtendedFlags, &flags)` stores 15, as Mac OS X 10.7.5 does; every other selector, and every `SoundManagerSetInfo` call ("Defined selectors: none"), returns `siUnknownInfoType`.

### The system beep and system sounds

- **The alert sound** is the file the host preference `com.apple.sound.beep.sound` (global domain, read once) names when it exists, otherwise `/System/Library/Sounds/Funk.aiff`. It is decoded with the host's `ExtAudioFile` and played through its own runtime output (`audio_output_open`, kind `"alert"`), so `S32_MUTE` and the capture apply, and the output is closed when the sound ends. The host's alert volume and the user's sound settings are never changed.
- **`SysBeep(duration)`** plays the alert sound (duration "ignored"), scaled by the beep volume, unless the beep state lacks `sysBeepEnable`. It returns at once. A beep while the previous one plays restarts it.
- **State.** `SndGetSysBeepState` stores the state, initially `sysBeepEnable` (1). `SndSetSysBeepState(state)` takes 0 as off and every other value as `sysBeepEnable`: Mac OS X does not keep `sysBeepSynchronous`. `GetSysBeepVolume`/`SetSysBeepVolume` read and set the beep level, `(right << 16) | left` with 0x0100 full, initially 0x01000100; values above 0x0100 are allowed and amplify. All of this is per process.
- **System sounds** (`SystemSound.h`). `SystemSoundGetActionID(fsref, &id)` decodes the file (any format `ExtAudioFile` opens) and returns a new nonzero action ID; it returns `kSystemSoundUnspecifiedError` (−1500) for a file that cannot be opened. `SystemSoundPlay(id)` plays it through a runtime output as above; `AlertSoundPlay()` plays the alert sound and `AlertSoundPlayCustomSound(id)` the action's sound "with the behavior of AlertSoundPlay()": "interrupting any previously playing alert sound", and silent while the beep state lacks `sysBeepEnable`. `SystemSoundSetCompletionRoutine(id, runLoop, mode, proc, userData)` registers `proc`, called as `proc(id, userData)` on `runLoop` (NULL: the main run loop) in `mode` (NULL: `kCFRunLoopDefaultMode`) when a play of that action ends, which is when its output has rendered its last frame (muted or not). `SystemSoundRemoveCompletionRoutine(id)` removes it. `SystemSoundRemoveActionID(id)` frees the action and returns `noErr`, or `kSystemSoundUnspecifiedError` for an unknown ID.

### Sound input

**Decision.** Recording works through a host input only when the user asks for it; otherwise there is no input hardware, as today. Reasons: the documentation defines the calls fully, and Core Audio can capture from the host's default input, but capture needs the user's microphone permission (and an `NSMicrophoneUsageDescription` the 32Silicon app does not have), a program that merely probes for input (as Bejeweled 2's imports suggest) would trigger the permission prompt, and tests may never record from a microphone. So the input device list comes from `S32_SOUND_INPUT`, read by `SPBGetIndexedDevice`, `SPBOpenDevice` and `SndRecord` each time they are called (so a test can `setenv` it first):

| `S32_SOUND_INPUT` | Devices |
|---|---|
| unset, empty or `none` | none: `SPBGetIndexedDevice` returns `siBadSoundInDevice` (−221) for every index, `SPBOpenDevice` returns `siNoSoundInHardware` (−220) |
| `default` | one device, the host's default input device, named by its Core Audio name; recording opens it through an input AudioUnit. In headless runs this is treated as `none`. Opening requests microphone access once; when it is denied, `SPBOpenDevice` returns `permErr` (−54). |
| a path to an audio file | one device, named by the file's name (Mac Roman), that delivers the file's audio as if it were heard, in real time from the start of the file when the device is opened, then silence |

The device's default format is: for a file, its sample rate, channel count (1 or 2) and 8 or 16 bits (`'NONE'`; 8-bit when the file has 8-bit samples, otherwise 16); for the host input, 44100 Hz, its channel count (at most 2), 16 bits. Recorded 8-bit samples are offset binary and 16-bit samples are native-endian two's complement, so the result can be given to `SetupSndHeader` with `'NONE'` and played. A program may change `siSampleRate`, `siSampleSize` (8 or 16) and `siNumberChannels` (1 or 2) while the device is not recording; the device then converts (linear interpolation, as the mixer does).

- **Devices.** `SPBGetIndexedDevice(n, name, &icon)`: devices are numbered from 1; for an existing one it stores the name and a new 256-byte `'ICN#'`-format handle (a blank icon and mask; "your application must dispose of it"); past the last it returns `siBadSoundInDevice`. `SPBSignInDevice` and `SPBSignOutDevice` are [documented failures](#documented-failures).
- **Opening.** `SPBOpenDevice(name, permission, &refnum)`: NULL or an empty name opens the default (first) device, otherwise the device of that name, or `siBadSoundInDevice` (−221). A device can be open any number of times, for writing too; a read-only refnum can query but not record or set (`permErr`). Refnums are nonzero and unique. `SPBCloseDevice` stops a recording on that refnum (as `SPBStopRecording`) and frees it; an unknown refnum gives `siBadRefNum` (−229), here and in every call taking one.
- **Device information** (`SPBGetDeviceInfo`; `SPBSetDeviceInfo` with a pointer). Get-only unless marked:

| Selector | Value |
|---|---|
| `siSampleRate` (set) | UnsignedFixed |
| `siSampleSize` (set) | short, 8 or 16 (`notEnoughHardwareErr` otherwise) |
| `siNumberChannels` (set) | short, 1 or 2 |
| `siCompressionType` (set) | `'NONE'`; setting anything else gives `siInvalidCompression` |
| `siCompressionFactor` | short 1 |
| `siTwosComplementOnOff` (set) | short: 1 for 16-bit; for 8-bit 0 (offset binary) unless set to 1 |
| `siAsync` | short 1 |
| `siContinuous` (set) | short, stored, 0 at first; no effect |
| `siDeviceConnected` | short `siDeviceIsConnected` (1) |
| `siDeviceName` | Str255 |
| `siDeviceIcon` | a new 256-byte handle |
| `siLevelMeterOnOff` (set) | set: a short; get: two shorts, the state and the current level 0–255 |
| `siInputSource` (set) | short 1; any other value `paramErr` |
| `siInputSourceNames` | a new `'STR#'`-format handle with the device name |
| `siRecordingQuality` (set) | `'best'` unless the format is 44.1 kHz stereo 16-bit (`'cd  '`); setting `'cd  '` sets that format, `'best'` 22254.54 Hz mono 8-bit, `'betr'`/`'good'` give `siInvalidCompression` (MACE recording is not offered) |
| `siSampleRateAvailable`, `siSampleSizeAvailable`, `siChannelAvailable`, `siCompressionAvailable` | short count + a new handle: rates count 0 with the range 8000–48000 Hz; sizes 2 (8, 16); channels 2; compressions 1 (`'NONE'`) |
| `siInputGain`, `siAGCOnOff`, `siPlayThruOnOff`, `siOptionsDialog`, `siVoxRecordInfo`, `siVoxStopInfo`, `siDeviceBufferInfo` and the rest | `siUnknownInfoType` |

- **Conversions.** `SPBMillisecondsToBytes(refnum, &value)` turns milliseconds into bytes of the current format, `floor(ms × rate / 1000) × bytes per frame`; `SPBBytesToMilliseconds` does the reverse, `floor(bytes / bytes per frame × 1000 / rate)`.
- **Recording.** `SPBRecord(&spb, async)` records from the device into `spb.bufferPtr`:
  - The amount is the larger of `count` (bytes) and `milliseconds` ("If this field indicates a longer recording time than the milliseconds field, then the milliseconds field is ignored"), truncated to whole frames and to `bufferLength`; both 0 means `bufferLength`. A NULL `bufferPtr` records "indefinitely until you call the SPBStopRecording function" without storing anything, and is `siNoBufferSpecified` (−222) when synchronous.
  - While recording `spb.error` is 1 ("a value greater than 0 while recording"); at the end `count` and `milliseconds` hold the amounts recorded ("On exit both fields hold the actual amounts") and `error` holds 0, or `abortErr` (−27) after `SPBStopRecording`.
  - Synchronous: returns when done, with `error`'s final value. Asynchronous: returns `noErr` at once; the completion routine (`spb.completionRoutine`, may be NULL) is called once with `&spb` when recording ends, on a runtime thread (the documented "interrupt time"), after the fields are final. The interrupt routine (`spb.interruptRoutine`), if set, is called with `(&spb, dataBuffer, peakAmplitude, sampleSize)` after each block of at most 512 frames is stored, before the next; `peakAmplitude` is 0–255 for that block, `sampleSize` the format's sample size.
  - Another `SPBRecord` on a refnum that is recording returns `siDeviceBusyErr` (−227); a read-only refnum gives `permErr`.
- **Control.** `SPBPauseRecording` stops storing (the device keeps running for a file device, so time passes in the file) and `SPBResumeRecording` continues; both do nothing to a synchronous or finished recording. `SPBStopRecording` ends the recording as described, calling the completion routine.
- **Status.** `SPBGetRecordingStatus(refnum, &status, &meter, &totalSamples, &samples, &totalMsecs, &msecs)`: `status` is 1 while recording and otherwise 0; `meter` 0–255 is the peak of the last block; the totals are the amount asked for and the amount recorded so far, in bytes ("samples", as Inside Macintosh's sample code uses them) and milliseconds, and 0 once the recording has ended.
- **`SndRecord`** and the sound input component calls are in [Documented failures](#documented-failures) and [Phase 4](#phase-4-sound-input).

### The Sound Converter

`SoundConverterOpen(&in, &out, &sc)` makes a converter from the input description (`format`, `numChannels`, `sampleSize`, `sampleRate`; the other fields "Set to 0") to the output one; "Output fields that are different from input fields will cause a conversion". Formats: every uncompressed format of [Sound headers](#sound-headers) and the [compression table](#compression-information) on input; compressed input formats are decoded with the host's `AudioConverter` (as `qt_sound.c` decodes QuickTime sound), and compressed output formats (`'ima4'`, `'ulaw'`, `'alaw'`, `'MAC3'`, `'MAC6'`) are encoded with it where the host has an encoder. An input format that cannot be decoded gives `badFormat`, an output format that cannot be made `siInvalidCompression`; a NULL argument `paramErr`.

- **Conversion rules.** The mixing is 16-bit: every source is read as 16-bit samples (24 and 32-bit integers keep the high 16 bits, floats are scaled by 32767 and truncated), except that 8-bit samples stay 8-bit while the output is 8-bit at the same rate. 8 to 16 bits repeats the byte in both halves. 16 to 8 bits rounds (adds 128, keeps the high byte, stops at 127); 24 and 32 to 8 bits keep the high byte. 16 to 24 and 32 bits repeats the sample's bytes in the low part, and 16 bits to float divides by 32768. Stereo to mono averages, mono to stereo duplicates. Rates are converted by linear interpolation: a ConvertBuffer call produces `round(frames × outRate / inRate)` frames and holds the last frame of the call. `'raw '` 8-bit is offset binary, everything else two's complement. `'twos'` 8-bit is refused as an output (`badFormat`), more than two channels and none give `paramErr`, an unknown format `siInvalidCompression`, and a known one without a codec here −2003.
- **`SoundConverterGetBufferSizes(sc, target, &inFrames, &inBytes, &outBytes)`**: `inFrames` is the largest number of input packets whose input and output both fit in `target` bytes, whole output packets only; `inBytes` is their input size and `outBytes` the output size for them plus two more output packets. When not one packet fits it returns `notEnoughBufferSpace` (−207) and stores nothing.
- **`BeginConversion`** resets the state ("All state information is reset to default values"); **`ConvertBuffer(sc, in, frames, out, &outFrames, &outBytes)`** "will consume all the data in the input buffer"; **`EndConversion(sc, out, &frames, &bytes)`** flushes what the encoder or decoder holds ("Any data remaining in the converters is flushed out and returned here"): 0 frames for PCM. **`SoundConverterClose`** frees it.
- **`SoundConverterFillBuffer(sc, proc, refCon, out, outSize, &bytes, &frames, &flags)`** writes at most `outSize` bytes, whole output frames only, calling `proc(&data, refCon)` whenever it needs input; `proc` returns true with `*data` pointing to a `SoundComponentData` (or `ExtendedSoundComponentData` when `flags` has `kExtendedSoundData`) whose `buffer` holds `sampleCount` frames in the input format, or false for no data. A buffer is consumed only "when either the SoundConverterFillBufferDataProc is called again or SoundConverterEndConversion is called". Flags: `kSoundConverterDidntFillBuffer` when the output is not full because `proc` returned false; `kSoundConverterHasLeftOverData` when frames of the current input buffer remain after a full output. After `proc` has returned false, every later call calls it again first ("may be called several times after returning no data").
- **`SoundConverterGetInfo`/`SetInfo`**: `siCompressionFactor` stores the output format's `CompressionInfo`; `siClientAcceptsVBR` is accepted and ignored; `siCompressionParams` and `siDecompressionParams` pass the atom list to the host encoder or decoder as its magic cookie when it has one; others `siUnknownInfoType`.

### Writing and reading headers

- **`SetupSndHeader(h, channels, rate, size, compression, baseNote, numBytes, &headerLen)`** writes, in native order, "a format 1 'snd ' resource for a sampled sound ... a sound resource header that links the sound to the sampled synthesizer, a single sound command (a bufferCmd command to play the accompanying data), and a sampled sound header": format 1, one modifier `sampledSynth` with `modInit` `initMono` (0x80) for one channel and `initStereo` (0xC0) for two, one command `bufferCmd | dataOffsetFlag` with `param1` 0 and `param2` 20, then the header at offset 20, kind by IM: Sound p. 3-170:

| compression | channels | size | Header | `headerLen` |
|---|---|---|---|---|
| `'NONE'` | 1 | 8 | `SoundHeader`: `length` = `numBytes` | 42 |
| `'NONE'` | 1 | 16, or 2 channels | `ExtSoundHeader`: `numFrames` = `numBytes` × 8 / (channels × size), `sampleSize` | 84 |
| anything else known to `GetCompressionInfo` | any | any | `CmpSoundHeader`: `format` = compression, `compressionID` −1, `numFrames` = `numBytes` / `bytesPerFrame` (packet frames), `sampleSize` 16 (`size` for `'raw '` and 8-bit PCM). `'MAC3'` and `'MAC6'` have `format` 0, `compressionID` 3 or 4, `packetSize` 16 or 8, `snthID` 11 or 13, and `initMACE3` or `initMACE6` in `modInit` | 84 |

  `samplePtr` is NULL (the samples follow), `sampleRate` is `rate`, loop points and the other fields 0, `baseFrequency` is `baseNote`, and `AIFFSampleRate` is the 80-bit form of `rate` as five native 16-bit words. "The handle is not resized"; it must hold `headerLen` bytes (else `memFullErr`, nothing written). An unknown compression gives `siInvalidCompression` and writes nothing.
- **`GetSoundHeaderOffset(h, &offset)`** stores the offset of the header ([Locating the header](#sound-resources-and-their-byte-order)) and returns `noErr`; with no such command, or a format other than 1 or 2, it stores 0 and returns `badFormat` ("returns an error and sets the offset variable parameter to 0"). The handle need not be locked.
- **`ParseSndHeader(h, &info, &numFrames, &dataOffset)`** describes the header: `info.flags` 0, `format` from the [header table](#sound-headers), `numChannels`, `sampleSize` (8 for `stdSH`), `sampleRate`, `sampleCount` the number of sample frames once decoded (`numFrames` × `samplesPerPacket` for compressed data), `buffer` NULL and `reserved` 0 ("Always returns 0"); `numFrames` is the header's frames (packet frames when compressed; `length` for `stdSH`) and `dataOffset` the offset of the first sample in the handle (header offset + 22 for `stdSH`, + 64 for the others). Errors are those of `GetSoundHeaderOffset`, and `badFormat` for a header it cannot read; on error everything is zeroed.
- **`SetupAIFFHeader(refNum, channels, rate, size, compression, numBytes, numFrames)`** writes big-endian, "starting at the current file position ... left at the end of the header": `FORM` with type `'AIFF'` for `'NONE'`, else `'AIFC'`; for `'AIFC'` an `FVER` chunk (timestamp 0xA2805140); a `COMM` chunk (`numChannels`, `numSampleFrames`, `sampleSize`, the 80-bit rate; for `'AIFC'` also `compressionType` and a `compressionName` padded to even length: "MACE 3-to-1", "MACE 6-to-1", one space for the PCM formats, "unknown" for everything else); an `SSND` chunk header (`ckDataSize` = 8 + `numBytes`, `offset` 0, `blockSize` 0) with no data. `FORM`'s size counts everything that follows it, including `numBytes` of data (and one pad byte when `numBytes` is odd, which the caller writes). `numSampleFrames` is computed from `numBytes` whenever the format's size is known, and is `numFrames` otherwise. An unknown compression is written, not refused; file errors are returned as the File Manager gives them.
- **`ParseAIFFHeader(refNum, &info, &numFrames, &dataOffset)`** reads a `FORM` that starts at the file's mark, walks all its chunks (skipping unknown ones and pad bytes), and fills `info` as `ParseSndHeader` does: `format` `'twos'` for AIFF and AIFF-C `'NONE'`, else the `compressionType`; `numChannels`, `sampleSize` in whole bytes, `sampleRate` (the 80-bit rate as UnsignedFixed), `sampleCount`; `numFrames` the `COMM` frame count; `dataOffset` the file offset of the first sample. It leaves the mark behind the last chunk. A file without `FORM`, `COMM` or `SSND` gives `badFileFormat` (−208), a `FORM` of another type or a short `COMM` `paramErr`, and an unknown compression `siInvalidCompression` with the outputs filled; after the other errors they are left alone.

### AUMIDIController

An `AUMIDIControllerRef` is a runtime record. `AUMIDIControllerCreate(name, &ctl)` makes one; with a non-NULL name it also creates a CoreMIDI virtual destination of that name (a host `MIDIClientRef` the runtime owns) whose packets go to `HandleMIDI` ("inVirtualDestinationName is null to create no virtual destination"). Mappings:

- `AUMIDIControllerMapChannelToAU(ctl, sourceChannel, unit, destChannel, defaults)` sends every channel message on `sourceChannel` (0–15, or −1 for all) to `unit` with its channel changed to `destChannel` (−1: unchanged), by the host's `MusicDeviceMIDIEvent` on the unit's host instance. With `defaults` true, control changes 7 (volume) and 10 (pan) of that channel also map to the unit's `kAUGroupParameterID_Volume`/`Pan` when it has them.
- `AUMIDIControllerMapEventToParameter(ctl, status, control, &param)` maps the event with that status byte (channel included) and data byte 1 = `control` (for control changes; for other statuses `control` is ignored) to `param`: the value byte `v` (0–127) sets the parameter to the fraction `v × 128 / 16383` of its `kAudioUnitProperty_ParameterInfo` range, taken logarithmically for a parameter that is displayed so, with `AudioUnitSetParameter` on the unit's host instance (measured on 10.7.5). Only control changes act; a status below 0xB0 is refused with `paramErr`. A later mapping of the same event replaces the earlier one.
- `AUMIDIControllerUnmapAudioUnit(ctl, unit)` "will remove any mapping held by this controller to the specified audio unit".
- `AUMIDIControllerHandleMIDI(ctl, &list)` applies each packet's messages in order, now (timestamps are ignored), and returns `noErr`.
- `AUMIDIControllerConnectSource`/`DisconnectSource(ctl, endpoint)` connect a CoreMIDI source to the controller's input port; the endpoint is the guest's `MIDIEndpointRef` as CoreMIDI's bridge gives it (a host `MIDIObjectRef`). An endpoint the host does not know gives `kMIDIObjectNotFound` (−10842).
- `AUMIDIControllerExportXMLNames(ctl, &url)` writes the mapping as a MIDI name document to `$TMPDIR/AUMIDIController-N.midnam` (N counting from 1) and returns its file URL; `AUMIDIControllerDispose` frees the controller and its destination.
- A NULL controller gives `paramErr` everywhere.

### MusicPlayer

`MusicSequence`, `MusicTrack`, `MusicPlayer` and `MusicEventIterator` are host objects behind guest handles (`handle_for_opaque`); disposing one frees its handle. The details are in [Bridge to host](#bridge-to-host). Two rules keep emulated state in charge:

- **Graphs are the guest's.** `MusicSequenceSetAUGraph` takes a graph record of `audio_unit.c` and gives the host sequence its host graph; `MusicSequenceGetAUGraph` returns the record. When a sequence has no graph and one is needed (`MusicSequenceGetAUGraph`, `MusicPlayerPreroll`, `MusicPlayerStart`), the runtime builds the documented default ("a DLSMusicDevice and a DynamicCompressor") as a guest-visible graph through the same path `NewAUGraph`, `AUGraphAddNode` and `AUGraphConnectNodeInput` take: DLS synth → dynamics processor → default output, opened and initialized, and sets it on the host sequence before the host can make its own. So its output unit has the tap, and `S32_MUTE` and the capture apply to sequences too.
- **Files.** `FSSpec`/`FSRef` arguments become file URLs through the File Manager emulation (`s32_spec_path`, `s32_fsref_path`).

## Phases

The phases go from what most programs call to what few do. Each lists its functions by class; together the lists name every missing and host function above once.

### Phase 1: sound resources and headers

**Behaviour** (6): `GetSoundHeaderOffset`, `ParseSndHeader`, `SetupSndHeader`, `ParseAIFFHeader`, `SetupAIFFHeader`, `GetCompressionName`.
**Trivial** (9): `NewSoundParamUPP`, `DisposeSoundParamUPP`, `InvokeSoundParamUPP`, `NewSoundConverterFillBufferDataUPP`, `DisposeSoundConverterFillBufferDataUPP`, `InvokeSoundConverterFillBufferDataUPP`, `InvokeSndCallBackUPP`, `InvokeSICompletionUPP`, `InvokeSIInterruptUPP` (see [Trivial](#trivial)).

- The model's [Sound resources](#sound-resources-and-their-byte-order), [Sound headers](#sound-headers), [Compression information](#compression-information) and [Writing and reading headers](#writing-and-reading-headers).
- The `'snd '` flipper in `carbon_resources.c` ([Amendments](#amendments-to-other-specifications), 1).
- **Existing calls.** `SndPlay` reads the handle in native order (Correction 1), takes `soundCmd` and `bufferCmd` with `dataOffsetFlag` as offsets into the handle and the other commands as they are (`param2` a pointer when the flag is clear, as IM says), queues every command in order (today only data commands are queued), and returns `resProblem` (−204) for a handle whose master pointer is NULL (Correction 2) and `badFormat` for a format other than 1 or 2. A format 1 resource with a modifier whose `modNumber` is not `sampledSynth` (5) is still played as sampled sound (square-wave and wave-table synthesis "are not supported by the Carbon Sound Manager", TN1198). A resource holding only a `soundCmd` installs the voice and plays nothing. It no longer copies headers: they are read in place, so the handle must stay locked while it plays asynchronously ("must be locked for as long as the sound is playing"). `GetCompressionInfo` follows the [table](#compression-information) (Correction 3). The channel reads `cmpSH` headers with `threeToOne`/`sixToOne` IDs as MACE and plays `'MAC3'`, `'MAC6'`, `'ima4'`, `'ulaw'` and `'alaw'` data by decoding it with the host `AudioConverter` (today they are `badFormat`).

### Phase 2: information, volumes, the beep and system sounds

**Behaviour** (19): `SndGetInfo`, `SndSetInfo`, `GetSoundOutputInfo`, `SetSoundOutputInfo`, `SoundManagerGetInfo`, `SoundManagerSetInfo`, `GetSoundPreference`, `SetSoundPreference`, `GetSysBeepVolume`, `SetSysBeepVolume`, `SndGetSysBeepState`, `SndSetSysBeepState`, `AlertSoundPlay`, `AlertSoundPlayCustomSound`, `SystemSoundGetActionID`, `SystemSoundPlay`, `SystemSoundRemoveActionID`, `SystemSoundSetCompletionRoutine`, `SystemSoundRemoveCompletionRoutine`.
**Trivial** (3): `NewSystemSoundCompletionUPP`, `DisposeSystemSoundCompletionUPP`, `InvokeSystemSoundCompletionUPP`.
**Bridge to host** (1): `UnsignedFixedMulDiv`.

- [Information selectors](#information-selectors) and [The system beep and system sounds](#the-system-beep-and-system-sounds).
- **Preferences.** `SetSoundPreference(type, name, h)` stores a copy of the handle's data "in a resource file ... in the Preferences folder": resource type `type`, named `name`, ID the first free one from 128, in the resource file `Sound Preferences` in the user's Preferences folder (`kPreferencesFolderType`, user domain: `~/Library/Preferences`), created when missing. `GetSoundPreference(type, name, h)` "resizes the handle (if necessary) and fills it"; a missing file or resource gives `resNotFound` (−192). Both open and close the file around the call, leaving the current resource file unchanged.
- **Existing calls.** `SysBeep` plays (Correction 4). `GetDefaultOutputVolume`/`SetDefaultOutputVolume` keep their meaning and are the same level as `siHardwareVolume`.

### Phase 3: the Sound Converter

**Behaviour** (9): `SoundConverterOpen`, `SoundConverterClose`, `SoundConverterGetBufferSizes`, `SoundConverterBeginConversion`, `SoundConverterConvertBuffer`, `SoundConverterEndConversion`, `SoundConverterFillBuffer`, `SoundConverterGetInfo`, `SoundConverterSetInfo`.

[The Sound Converter](#the-sound-converter). A converter is a runtime record behind its guest handle; a converter's calls are not reentrant (as for the original, a program uses one converter from one thread).

### Phase 4: sound input

**Behaviour** (12): `SPBGetRecordingStatus`, `SPBMillisecondsToBytes`, `SPBBytesToMilliseconds`, `SndInputReadAsync`, `SndInputReadSync`, `SndInputPauseRecording`, `SndInputResumeRecording`, `SndInputStopRecording`, `SndInputGetStatus`, `SndInputGetDeviceInfo`, `SndInputSetDeviceInfo`, `SndInputInitHardware`.
**Documented failure** (3): `SndRecord`, `SPBSignInDevice`, `SPBSignOutDevice` (see [Documented failures](#documented-failures)).

- [Sound input](#sound-input). The bridged `SPBOpenDevice`, `SPBCloseDevice`, `SPBGetIndexedDevice`, `SPBRecord`, `SPBPauseRecording`, `SPBResumeRecording`, `SPBStopRecording`, `SPBGetDeviceInfo` and `SPBSetDeviceInfo` get that behaviour; with no device configured their answers stay what they are today except `SPBGetIndexedDevice` (Correction 5). `SPBVersion` is 1.5.0 (0x01058000).
- **Sound input component calls.** The nine `SndInput*` calls are the component interface "if you are writing a sound input component" (`kSoundInputDeviceType` `'sinp'`): each goes through the Component Manager to the instance with its selector (`kSndInputReadAsyncSelect` 1 … `kSndInputInitHardwareSelect` 9) and parameters, `CallComponent` semantics, as `SoundComponent*` calls do (sound-components.md); NULL or an unknown instance gives `badComponentInstance` (0x80008001). The Sound Input Manager's own devices are not components, so it never makes these calls itself.

### Phase 5: AudioToolbox

**Behaviour** (9): `AUMIDIControllerCreate`, `AUMIDIControllerDispose`, `AUMIDIControllerMapChannelToAU`, `AUMIDIControllerMapEventToParameter`, `AUMIDIControllerUnmapAudioUnit`, `AUMIDIControllerHandleMIDI`, `AUMIDIControllerConnectSource`, `AUMIDIControllerDisconnectSource`, `AUMIDIControllerExportXMLNames`.
**Bridge to host** (80): `MusicSequenceLoadSMF`, `MusicSequenceLoadSMFData`, `MusicSequenceSaveSMF`, `NewMusicPlayer`, `DisposeMusicPlayer`, `MusicPlayerSetSequence`, `MusicPlayerGetSequence`, `MusicPlayerSetTime`, `MusicPlayerGetTime`, `MusicPlayerGetHostTimeForBeats`, `MusicPlayerGetBeatsForHostTime`, `MusicPlayerPreroll`, `MusicPlayerStart`, `MusicPlayerStop`, `MusicPlayerIsPlaying`, `MusicPlayerSetPlayRateScalar`, `MusicPlayerGetPlayRateScalar`, `NewMusicSequence`, `DisposeMusicSequence`, `MusicSequenceNewTrack`, `MusicSequenceDisposeTrack`, `MusicSequenceGetTrackCount`, `MusicSequenceGetIndTrack`, `MusicSequenceGetTrackIndex`, `MusicSequenceGetTempoTrack`, `MusicSequenceSetAUGraph`, `MusicSequenceGetAUGraph`, `MusicSequenceSetMIDIEndpoint`, `MusicSequenceSetSequenceType`, `MusicSequenceGetSequenceType`, `MusicSequenceFileLoad`, `MusicSequenceFileLoadData`, `MusicSequenceFileCreate`, `MusicSequenceFileCreateData`, `MusicSequenceReverse`, `MusicSequenceGetSecondsForBeats`, `MusicSequenceGetBeatsForSeconds`, `MusicSequenceSetUserCallback`, `MusicSequenceBeatsToBarBeatTime`, `MusicSequenceBarBeatTimeToBeats`, `MusicSequenceGetInfoDictionary`, `MusicTrackGetSequence`, `MusicTrackSetDestNode`, `MusicTrackSetDestMIDIEndpoint`, `MusicTrackGetDestNode`, `MusicTrackGetDestMIDIEndpoint`, `MusicTrackSetProperty`, `MusicTrackGetProperty`, `MusicTrackMoveEvents`, `MusicTrackClear`, `MusicTrackCut`, `MusicTrackCopyInsert`, `MusicTrackMerge`, `MusicTrackNewMIDINoteEvent`, `MusicTrackNewMIDIChannelEvent`, `MusicTrackNewMIDIRawDataEvent`, `MusicTrackNewExtendedNoteEvent`, `MusicTrackNewExtendedControlEvent`, `MusicTrackNewParameterEvent`, `MusicTrackNewExtendedTempoEvent`, `MusicTrackNewMetaEvent`, `MusicTrackNewUserEvent`, `MusicTrackNewAUPresetEvent`, `NewMusicEventIterator`, `DisposeMusicEventIterator`, `MusicEventIteratorSeek`, `MusicEventIteratorNextEvent`, `MusicEventIteratorPreviousEvent`, `MusicEventIteratorGetEventInfo`, `MusicEventIteratorSetEventInfo`, `MusicEventIteratorSetEventTime`, `MusicEventIteratorDeleteEvent`, `MusicEventIteratorHasPreviousEvent`, `MusicEventIteratorHasNextEvent`, `MusicEventIteratorHasCurrentEvent`, `MusicSequenceLoadSMFWithFlags`, `MusicSequenceLoadSMFDataWithFlags`, `MusicSequenceSaveMIDIFile`, `MusicSequenceSaveSMFData`, `NewMusicTrackFrom` (see [Bridge to host](#bridge-to-host)).

[AUMIDIController](#aumidicontroller) and [MusicPlayer](#musicplayer). A CoreMIDI bridge is not part of this phase; the `MIDIEndpointRef` calls work with whatever value it gives, and with none they pass the value through (the host returns an error for unknown objects).

## Documented failures

Each returns exactly what the table says and changes nothing else.

| Function | Phase | Result |
|---|---|---|
| `SndRecord(filter, corner, quality, &h)` | 4 | No recording dialog is offered. With no input device ([Sound input](#sound-input)) it returns `siNoSoundInHardware` (−220); otherwise `userCanceledErr` (−128), as if the user had clicked Cancel, and `*h` is unchanged. An unknown `quality` gives `siUnknownQuality` (−232) first. |
| `SPBSignInDevice(refNum, name)`, `SPBSignOutDevice(refNum)` | 4 | `unimpErr` (−4), as on Mac OS X 10.7.5: these register sound input device drivers by driver reference number, and Mac OS X has no such drivers. |

That is 3 functions, all missing.

## Trivial

One line each. Phase in brackets. In C the 10.6 headers define the UPP calls as macros for Mach-O; the exported functions exist for programs that call them directly. `New…` returns the routine, `Dispose…` does nothing, `Invoke…` calls the routine with the arguments before the UPP and returns its result.

| Function | Behaviour |
|---|---|
| `NewSoundParamUPP`, `DisposeSoundParamUPP`, `InvokeSoundParamUPP` [1] | UPP rule; `Invoke` returns the routine's Boolean. |
| `NewSoundConverterFillBufferDataUPP`, `DisposeSoundConverterFillBufferDataUPP`, `InvokeSoundConverterFillBufferDataUPP` [1] | UPP rule. |
| `InvokeSndCallBackUPP`, `InvokeSICompletionUPP`, `InvokeSIInterruptUPP` [1] | UPP rule (their `New`/`Dispose` are bridged). |
| `NewSystemSoundCompletionUPP`, `DisposeSystemSoundCompletionUPP`, `InvokeSystemSoundCompletionUPP` [2] | UPP rule; `Invoke` returns the routine's `OSStatus`. |

That is 12 functions, all missing.

## Bridge to host

| Function | Phase | Conversion |
|---|---|---|
| `UnsignedFixedMulDiv(value, multiplier, divisor)` | 2 | None: three 32-bit values in, one out. |
| `MusicSequenceLoadSMF(seq, spec)` | 5 | `MusicSequenceFileLoad(seq, url, kMusicSequenceFile_MIDIType, 0)` with the `FSSpec` as a file URL; NULL `spec` gives `paramErr`. |
| `MusicSequenceLoadSMFData(seq, data)` | 5 | `MusicSequenceFileLoadData(seq, data, kMusicSequenceFile_MIDIType, 0)` ("equivalent" per the header). |
| `MusicSequenceSaveSMF(seq, spec, resolution)` | 5 | `MusicSequenceFileCreate(seq, url, kMusicSequenceFile_MIDIType, kMusicSequenceFileFlags_EraseFile, resolution)`; 0 is the default 480 ("pass in zero to use default (480 PPQ, normally)"). |
| `MusicSequenceLoadSMFWithFlags(seq, ref, flags)`, `MusicSequenceSaveMIDIFile(seq, dirRef, name, resolution, flags)` | 5 | The `FSRef` as a URL (for `SaveMIDIFile` the directory URL plus the name), then the host's own call. |
| `MusicSequenceLoadSMFDataWithFlags`, `MusicSequenceSaveSMFData`, `MusicSequenceFileLoad`, `MusicSequenceFileLoadData`, `MusicSequenceFileCreate`, `MusicSequenceFileCreateData`, `MusicSequenceGetInfoDictionary` | 5 | CF objects through the CF mapping; created objects returned to the guest, the info dictionary borrowed (Get rule). |
| `NewMusicPlayer`, `NewMusicSequence`, `MusicSequenceNewTrack`, `NewMusicEventIterator`, `NewMusicTrackFrom`, `MusicPlayerGetSequence`, `MusicSequenceGetIndTrack`, `MusicSequenceGetTempoTrack`, `MusicTrackGetSequence` | 5 | The host object written through the pointer becomes a guest handle (the same handle each time for the same object). |
| `DisposeMusicPlayer`, `DisposeMusicSequence`, `MusicSequenceDisposeTrack`, `DisposeMusicEventIterator` | 5 | Handle to host object; the handle (and, for a sequence, its tracks' handles) is freed after the call. |
| `MusicSequenceSetAUGraph`, `MusicSequenceGetAUGraph` | 5 | `audio_unit.c` graph record ↔ host `AUGraph`, with the default graph rule of [MusicPlayer](#musicplayer). |
| `MusicPlayerPreroll`, `MusicPlayerStart` | 5 | Handle to host object, after giving a graph-less sequence the default graph. |
| `MusicTrackSetDestNode`, `MusicTrackGetDestNode` | 5 | `AUNode` values are the same on both sides. |
| `MusicSequenceSetMIDIEndpoint`, `MusicTrackSetDestMIDIEndpoint`, `MusicTrackGetDestMIDIEndpoint` | 5 | `MIDIEndpointRef` as a 32-bit `MIDIObjectRef`. |
| `MusicSequenceSetUserCallback(seq, cb, data)` | 5 | A host trampoline calls the guest's `cb(data, seq, track, eventTime, eventData, startSliceBeat, endSliceBeat)` with the sequence and track as their guest handles and the user event data copied into guest memory for the call. |
| `MusicTrackNewUserEvent`, `MusicTrackNewMIDIRawDataEvent`, `MusicTrackNewMetaEvent` | 5 | Variable-length structures copied with their length fields (`MusicEventUserData.length`, `MIDIRawData.length`, `MIDIMetaEvent.dataLength`); layouts are identical otherwise. |
| `MusicTrackNewExtendedNoteEvent`, `MusicTrackNewAUPresetEvent` | 5 | `ExtendedNoteOnEvent`'s and `AUPresetEvent`'s pointers and CF objects converted; `AUPresetEvent.preset` through the CF mapping. |
| `MusicEventIteratorGetEventInfo` | 5 | The event data is copied into a guest buffer owned by the iterator and valid until its next call (events with pointer fields converted as above); the time stamp is a `Float64` in both. |
| `MusicEventIteratorSetEventInfo`, `MusicTrackSetProperty`, `MusicTrackGetProperty` | 5 | Event data as for the `New…Event` calls; properties are plain values (`kSequenceTrackProperty_*`: `MusicTrackLoopInfo`, `Boolean`, `SInt16`, `MusicTimeStamp`, `UInt32`), identical layouts. |
| `MusicPlayerSetSequence`, `MusicPlayerSetTime`, `MusicPlayerGetTime`, `MusicPlayerGetHostTimeForBeats`, `MusicPlayerGetBeatsForHostTime`, `MusicPlayerStop`, `MusicPlayerIsPlaying`, `MusicPlayerSetPlayRateScalar`, `MusicPlayerGetPlayRateScalar`, `MusicSequenceGetTrackCount`, `MusicSequenceGetTrackIndex`, `MusicSequenceSetSequenceType`, `MusicSequenceGetSequenceType`, `MusicSequenceReverse`, `MusicSequenceGetSecondsForBeats`, `MusicSequenceGetBeatsForSeconds`, `MusicSequenceBeatsToBarBeatTime`, `MusicSequenceBarBeatTimeToBeats`, `MusicTrackMoveEvents`, `MusicTrackClear`, `MusicTrackCut`, `MusicTrackCopyInsert`, `MusicTrackMerge`, `MusicTrackNewMIDINoteEvent`, `MusicTrackNewMIDIChannelEvent`, `MusicTrackNewExtendedControlEvent`, `MusicTrackNewParameterEvent`, `MusicTrackNewExtendedTempoEvent`, `MusicEventIteratorSeek`, `MusicEventIteratorNextEvent`, `MusicEventIteratorPreviousEvent`, `MusicEventIteratorSetEventTime`, `MusicEventIteratorDeleteEvent`, `MusicEventIteratorHasPreviousEvent`, `MusicEventIteratorHasNextEvent`, `MusicEventIteratorHasCurrentEvent` | 5 | Handles to host objects; numbers, `Float64` time stamps, `CABarBeatTime` and the event structures `MIDINoteMessage`, `MIDIChannelMessage`, `ExtendedControlEvent`, `ParameterEvent` have identical layouts. |

That is 81 functions: 3 missing and 78 host-exported.

## Counts

From the tier-2 list and the phase lists above. A script (kept with the specification work, not in the tree) checked that every missing function of `Sound.h`, `SystemSound.h`, `AUMIDIController.h` and `MusicPlayer.h` and every host function listed above is in exactly one class and phase, that no bridged function is, and that the tables name exactly the classified functions.

| Header | Missing | Host | Behaviour | Documented failure | Trivial | Bridge to host |
|---|---:|---:|---:|---:|---:|---:|
| `Sound.h` | 51 | 1 | 39 | 3 | 9 | 1 |
| `SystemSound.h` | 3 | 7 | 7 | 0 | 3 | 0 |
| `AUMIDIController.h` | 9 | 0 | 9 | 0 | 0 | 0 |
| `MusicPlayer.h` | 3 | 77 | 0 | 0 | 0 | 80 |
| **Total** | **66** | **85** | **55** | **3** | **12** | **81** |

By phase:

| Phase | Behaviour | Documented failure | Trivial | Bridge to host | Total |
|---|---:|---:|---:|---:|---:|
| 1 Sound resources and headers | 6 | 0 | 9 | 0 | 15 |
| 2 Information, volumes, the beep and system sounds | 19 | 0 | 3 | 1 | 23 |
| 3 The Sound Converter | 9 | 0 | 0 | 0 | 9 |
| 4 Sound input | 12 | 3 | 0 | 0 | 15 |
| 5 AudioToolbox | 9 | 0 | 0 | 80 | 89 |
| | **55** | **3** | **12** | **81** | **151** |

Phases 1, 2 and 4 also change bridged functions: `SndPlay`, `GetCompressionInfo` and the channel's header reading (1), `SysBeep` (2), and the nine bridged `SPB*` calls (4).

## Corrections

Already provided functions whose current behaviour contradicts the documentation. Each has test lines that fail today.

1. **`SndPlay` reads `'snd '` data as big-endian.** The Sound Manager "assumes any 'snd ' used (for example, the SndPlay function) will be in the native endian format", and `GetResource` swaps the resource. With the flipper, `SndPlay` must read native order. Test: `app_sound_resources`, the four "in memory" lines (they need the flipper) and the play lines, which must keep passing once the reading changes.
2. **`SndPlay` of an unloaded handle returns `paramErr`.** "If the resource has not yet been loaded, the SndPlay function fails and returns the resProblem result code." Test: `app_sound_resources`, "play an unloaded handle: -204".
3. **`GetCompressionInfo` refuses MACE** and reports format 0 for `notCompressed` with format 0. The documented `'MAC3'` record is "recordSize = 20, format = MAC3, compressionID = threeToOne, samplesPerPacket = 6, bytesPerPacket = 2, bytesPerFrame = 2, bytesPerSample = 1", and with format 0 "The correct OSType will be returned in the format field". Test: `sound_manager_headers`, the "MACE 3:1", "MACE 3:1 by ID", "MACE 6:1 stereo", "uncompressed 16-bit stereo" and "uncompressed 8-bit" lines.
4. **`SysBeep` does nothing.** It plays "the system alert sound". Test: `sound_manager_info`, "after a beep: 1 output, rendered audible yes, device silent yes".
5. **`SPBGetIndexedDevice` returns `siNoSoundInHardware`** when there is no device. Programs "call this function with a count starting at 1 and incrementing it by 1 until the function returns siBadSoundInDevice", so −220 would never end such a loop. Test: `sound_input`, "no input configured: indexed device -221". `SPBOpenDevice` keeps −220, so `sound_manager.expected`'s "sound input: -220" is unchanged.

## Amendments to other specifications

1. **carbon-ui.md, Resources, Byte order.** Add `'snd '` to the flipper table, swapping the fields listed under [Sound resources](#sound-resources-and-their-byte-order). carbon-ui's Correction 9 keeps Toolbox resources big-endian until its flippers land; `'snd '` gets its flipper in this specification's Phase 1 (in `carbon_resources.c`'s `flip()`), independent of the others.
2. **README.** The switch table gains `S32_SOUND_INPUT` (see [Sound input](#sound-input)).
3. **sound-components.md.** The mixer's `SoundComponentGetInfo`/`SetInfo` already pass values as [Information selectors](#information-selectors) does; the mixer and output-device channels read MACE, IMA, µ-law and a-law `cmpSH` buffers once Phase 1 decodes them for ordinary channels.

## Tests

Every test is a C program in `tests/guest/` (or the app bundle `app_sound_resources/` with `main.c` and `resources.txt`) whose first line is `// sdk: 10.6`, so it compiles against the 10.6 SDK headers with their real declarations. The full expected output is `NAME.expected.pending`. Expected results come from the documentation (each file names its sources in its header comment), never from running anything; where the sources are silent, a decision of this document. Sound data is built in the test; the sound tests refuse to run unless `S32_MUTE` is set and read rendered sound from `S32_AUDIO_CAPTURE`'s statistics (`audio_check.h`).

"Today" is the number of expected lines that already appear at the same position in the output at `d6754f0` (`S32_MUTE=1 S32_HEADLESS=1`, arm64 interpreter, scratch `HOME` and `TMPDIR`). Every test builds without warnings and runs to completion in a few seconds, with no host fault: the missing calls fail soft.

| Test | Phase | Sources | Checks | Today |
|---|---|---|---|---|
| `sound_manager_headers.c` | 1 | IM: Sound pp. 2-74 to 2-76, 2-110, 3-170; Sound Manager 3.x notes (ParseSndHeader, native-endian SetupSndHeader, GetCompressionInfo); AIFF-C compression names; Sound.h | `SetupSndHeader` for the three header kinds and an unknown compression, the fields it writes, `GetSoundHeaderOffset` and `ParseSndHeader` on them, a resource with no sound command and one of format 3, `GetCompressionInfo` for MACE, IMA, µ-law and uncompressed formats, `GetCompressionName` | 3 of 34 |
| `app_sound_resources/` | 1 | IM: Sound pp. 2-60, 2-91, 2-110; Sound Manager 3.x notes (native-endian `'snd '`); Universal Binary Programming Guidelines | Four big-endian `'snd '` resources read natively after `GetResource` (format 1 and 2, `stdSH`, `extSH` 16-bit samples swapped, `cmpSH` `'twos'` samples not swapped), header offsets, `ParseSndHeader`, `SndPlay` on a channel, of a voice-only resource, without a channel, of an unloaded handle and of format 3, and the rendered 441 Hz tone | 14 of 26 |
| `sound_manager_aiff.c` | 1 | IM: Sound pp. 3-171, 2-60, 2-61; AIFF-C specification; Sound Manager 3.x notes (ParseAIFFHeader) | `SetupAIFFHeader` AIFF and AIFF-C bytes and file marks, `ParseAIFFHeader` on them and on hand-made `'sowt'` and `'fl32'` AIFF-C files with extra chunks and an SSND offset, a WAVE file | 1 of 11 |
| `sound_manager_info.c` | 2 | Sound Manager 3.x notes; TN1048; IM: Sound pp. 2-90, 2-108, 2-109, 2-112 to 2-115, 5-279, 5-294, 5-295; SystemSound.h | Channel and output selectors, passing by value, unknown selectors, the output volume, extended flags, `UnsignedFixedMulDiv`, sound preferences, beep state and volume, a rendered synchronous beep and a disabled one, a custom system sound with its completion routine on the main run loop | 1 of 29 |
| `sound_converter.c` | 3 | Sound Manager 3.x notes (Sound Converter); QuickTime 4.1 notes (FillBuffer); IM: Sound pp. 2-74 to 2-76; Sound.h | Buffer sizes, byte order, sample size, channels, rate doubling, the fill procedure and its flags, unknown formats | 0 of 24 |
| `sound_mace.c` | 3 | Mac OS X 10.7.5 | MACE 3:1 and 6:1 through the Sound Converter: pseudo-random packets, mono and stereo, whole and split, to 8 bits, to one or two channels, buffer sizes, the decoder's extremes, the fill procedure's count | none |
| `sound_input.c` | 4 | IM: Sound chapter 3 | No device configured; a file device: indexed devices, opening by name and permissions, device information, conversions, a synchronous recording of the file's samples, an asynchronous one stopped early, a synchronous one without a buffer, closing, `SndRecord`, `SPBSignInDevice`, a component call on NULL | 1 of 19 |
| `audiotoolbox_music.c` | 5 | MusicPlayer.h, AUMIDIController.h; the Standard MIDI File format | Loading a hand-made SMF, its track and note event and tempo, saving to an `FSSpec` and reloading, a NULL file, a controller mapping control 7 to a mixer's volume, other channels and controls, unmapping | 0 of 24 |

Calls not exercised by a test: the host input device, `siLevelMeterOnOff`, the interrupt routine, pause and resume, `AlertSoundPlay`'s sound, `MusicPlayerStart` and the default graph, `AUMIDIControllerMapChannelToAU`'s notes, the virtual destination and `ExportXMLNames`. Their behaviour is specified above.

## Sources

- SDK headers, `MacOSX10.6.sdk`: `Carbon.framework/Frameworks/CarbonSound.framework/Headers/Sound.h` (and `Sound.r`), `CoreServices.framework/Frameworks/OSServices.framework/Headers/SystemSound.h`, `CoreServices.framework/Frameworks/CarbonCore.framework/Headers/MacErrors.h`, `MacTypes.h`, `Endian.h`, `AudioToolbox.framework/Headers/MusicPlayer.h`, `AUMIDIController.h`, `AudioUnit.framework/Headers/AUComponent.h`, `CoreMIDI.framework/Headers/MIDIServices.h`; and the symbol table of the i386 stub `CarbonSound.framework/Versions/A/CarbonSound` (what Mac OS X exported). Latin-1 text.
- Apple, *Inside Macintosh: Sound* (1994): chapter 2 "Sound Manager" (https://developer.apple.com/library/archive/documentation/mac/Sound/Sound-44.html onward; pp. 2-24, 2-51, 2-52, 2-56, 2-60, 2-61, 2-66, 2-71, 2-72, 2-74 to 2-76, 2-90, 2-91, 2-108 to 2-115), chapter 3 "Sound Input Manager" (Sound-137.html onward; pp. 3-141 to 3-185), chapter 5 "Sound Components" (Sound-266.html onward; pp. 5-276, 5-279, 5-288, 5-294, 5-295, 5-307, 5-308).
- Apple, "New Sound Manager Features" (Sound Manager 3.1–3.3 notes, 1999): http://web.archive.org/web/2004/http://developer.apple.com/documentation/QuickTime/INMAC/SOUND/tp_snd33_snd33add.1f.htm and its sibling pages (.3, .7, .8, .b, .c, .d, .13, .17, .1a, .1d, .1e), page .17 at http://web.archive.org/web/20030503132342/http://developer.apple.com:80/techpubs/quicktime/qtdevdocs/INMAC/SOUND/tp_snd33_snd33add.17.htm.
- Apple, QuickTime 4.1 "What's New" (SoundConverterFillBuffer, SoundManagerGetInfo): http://web.archive.org/web/2008/http://developer.apple.com:80/documentation/QuickTime/REF/QT41_HTML/QT41WhatsNew-88.html (and -89, -90); QuickTime 6 "What's New", VBR audio: http://web.archive.org/web/20081006083623/http://developer.apple.com/documentation/QuickTime/QT6WhatsNew/Chap1/chapter_1_section_37.html.
- Apple, Carbon Specification, Sound Manager (2001): http://web.archive.org/web/20011128154731/http://developer.apple.com:80/techpubs/macosx/Carbon/CarbonSpecification/Sound_Manager.html.
- Apple Technical Notes TN1198 (Sound Manager in Carbon), TN1048 (passing info values), TN1081 (IMA): https://developer.apple.com/library/archive/technotes/tn/tn1198.html, …/tn1048.html, …/tn1081.html; Technical Bulletin TB570: https://developer.apple.com/library/archive/technotes/tb/tb_570.html; Q&As SND01, SND07, SND09, SND12, SND18: https://developer.apple.com/library/archive/qa/snd/snd01.html (and the others); QTW97: https://developer.apple.com/library/archive/qa/qtw/qtw97.html.
- Apple, Universal Binary Programming Guidelines, "Swapping Bytes": https://developer.apple.com/library/archive/documentation/MacOSX/Conceptual/universal_binary/universal_binary_byte_swap/universal_binary_swap.html.
- Apple, "Audio Interchange File Format AIFF-C" (draft, 1991), as reproduced at https://mmsp.ece.mcgill.ca/Documents/AudioFormats/AIFF/Docs/AIFF-C.9.26.91.pdf (the only copy reachable; an Apple document), and IM: Sound p. 2-61's AIFF description.
- The Standard MIDI File format (MThd/MTrk chunks), used only to write the test's file.
- This repository's tree at `d6754f0`: `src/bridge/sound.c`, `audio.c`, `audio.h`, `audio_unit.c`, `audio_toolbox.c`, `qt_sound.c`, `carbon_core.c` (`SysBeep`), `objc_foundation.m` (`NSBeep`), `tests/guest/sound_manager.c`, `audio_check.h`, `tests/run_tests.py`, and `docs/specs/sound-components.md`, `carbon-ui.md`.

Nothing Apple ships was disassembled, and no other implementation of these APIs was consulted.

## MACE decoding

Everything here was derived from Mac OS X 10.7.5 as a black box: chosen packets went through `SoundConverter`, and the tables and rules were fitted to its output. No other decoder's code or tables were used. Checked on pseudo-random packets, mono and stereo, whole and split over calls, with no sample different.

A 3:1 packet is 2 bytes per channel and a 6:1 packet 1 byte per channel, each giving 6 samples per channel; a stereo packet holds the left channel's bytes, then the right's. Each byte holds a 3-bit, a 2-bit and a 3-bit code. 3:1 reads them from the low bits up, 6:1 from the high bits down. A 3:1 code gives one sample, a 6:1 code two.

Each channel has its own state, all zero at the start.

- **Step.** The upper half of a code's values are negative: with *top* = 7 or 3, the magnitude is *code*, or *top* − *code* when *code* > *top* / 2. The step is `steps[magnitude][(gain >> 4) & 127]`, from the 3-bit or the 2-bit rows, and −step − 1 for a negative code. The rows grow by about 4.4% an entry and stop at 32767.
- **Gain.** After each code, `gain += move - (gain >> 5)`, not below 0; the moves are −13, 8, 76, 222 for the 3-bit magnitudes and −18, 140 for the 2-bit ones. The row wraps at 128 when the gain grows past the table.
- **3:1.** *x* = level + step, limited to ±32767. The sample is *x* >> 8 and the level becomes *x* − (*x* >> 3).
- **6:1.** *x* = level + step, limited to ±32767. A factor goes up by 506 when the step has the sign of the previous *x*, else down by 314, limited to ±32767; the level becomes (*x* × factor) >> 15. With *p* and *q* the last two *x* before this one, the two samples are ((*p* >> 1) + (*x* >> 3) + (3*q* >> 3)) >> 8 and ((*p* >> 1) + (3*x* >> 3) + (*q* >> 3)) >> 8.
- **Output.** The samples are 8-bit. As 16-bit output the byte is repeated in both halves.

The state lives as long as the decoder:

- A Sound Converter starts fresh at `BeginConversion`, however the packets are split over `ConvertBuffer` or `FillBuffer`.
- A sound channel carries it from one buffer to the next, also between mono and stereo. A buffer in another format, or `quietCmd`, starts it fresh; `flushCmd` and `volumeCmd` do not. The `stateVars` and `leftOverSamples` of a `CmpSoundHeader` are not used.
- A QuickTime sound track sounds the same after a seek as when played from its start; here the decoder runs over the 4096 packets before the new position.

## Decisions

Choices made where the sources are silent. Add to this list when you make one.

- **Byte order**: `'snd '` data and sound headers are native in memory, by a Resource Manager flipper; extended rates are five native words; 16-bit `extSH` and `'NONE'` samples are swapped by the flipper, explicit formats are not. Malformed resources are left unconverted.
- **`SndPlay`** reads headers in place, queues every command, treats any modifier as sampled sound and installs a voice for `soundCmd` without playing it.
- **`GetSoundHeaderOffset`** with no sound command returns `badFormat` and offset 0 (the prose of IM's example, not its code).
- **`ParseSndHeader`/`ParseAIFFHeader`**: `sampleCount` counts decoded frames; `numFrames` counts packet frames for compressed data; errors zero the outputs; AIFF reads as `'twos'`; `ParseAIFFHeader` reads from the start of the file and leaves the mark at the first sample; a non-AIFF file gives `badFileFormat`.
- **`SetupSndHeader`**: `initMono`/`initStereo` as `modInit`; compressed headers use `fixedCompression` with the format, packet frames and `packetSize` in bits.
- **`SetupAIFFHeader`**: `FVER` only for AIFF-C; AIFF-C `numSampleFrames` counts packets.
- **`GetCompressionInfo`/`GetCompressionName`**: the table and names above; an unknown name is `siInvalidCompression`.
- **Information**: the channel and default output report 44.1 kHz, stereo, 16-bit `'sowt'`; `siHardwareVolume` is the process-wide output volume; `siHardwareMute` mutes the process's channels; `siSupportedExtendedFlags` is 3; effect-chain and codec selectors are unknown.
- **The alert sound** comes from `com.apple.sound.beep.sound` or `Funk.aiff`, plays through its own tapped output, and is restarted by a new beep; the beep state and volume are per process.
- **System sounds**: action IDs count from 1; completion happens when the output has rendered the last frame; an unknown ID gives `kSystemSoundUnspecifiedError`.
- **Sound preferences** live in `~/Library/Preferences/Sound Preferences`; missing ones give `resNotFound`.
- **Sound input**: `S32_SOUND_INPUT` (unset/`none`, `default`, a file path), read at each call; file devices deliver the file in real time from the open, then silence; the formats, selectors, icon and source names above; `count`/`milliseconds` both 0 records `bufferLength`; interrupt routines get blocks of at most 512 frames; recording status counts bytes; MACE recording qualities are refused.
- **`SndRecord`** offers no dialog: `userCanceledErr` with a device.
- **The Sound Converter**: interpolation with the previous call's last frame and no look-ahead (Mac OS X ends a doubled buffer differently), the FillBuffer flags.
- **AUMIDIController**: `ExportXMLNames` writes to `$TMPDIR`; unknown endpoints give `kMIDIObjectNotFound`.
- **MusicPlayer**: a sequence without a graph gets a guest-visible default graph before it can play.

Made during the implementation:

- **The `'snd '` flipper's place** (Phase 1). It is `flip_snd` in `carbon_resources.c`, a function of its own called from `fill_handle` (big-endian to native, whenever a resource's data is loaded) and `write_map` (native to big-endian, on the copy written to disk). carbon-ui's flipper table was being written in another branch at the same time; `flip()` is left untouched so the two merge by calling `flip_snd` from the table's `'snd '` entry. A header is swapped once even when several commands point at it, and at most 16 headers per resource are converted. A header whose sample size is known (PCM by `sampleSize`, the compressed formats by the [compression table](#compression-information)) and whose samples run past the end is left as it is, like a malformed resource.
- **The Mac sample rates** (Phase 1). `rate22khz` (0x56EE8BA3) and `rate11khz` (0x2B7745D1) are not exact in `Fixed`; their extended forms are the ones IM: Sound p. 2-60 gives, $400DADDD1745D145826B for 22254.54545 Hz and the same mantissa with exponent $400C for 11127.27273 Hz. Every other rate converts exactly. Extended rates read back round to the nearest `Fixed`, so $400DADDD1745D145826B reads as 0x56EE8BA3.
- **MACE**. The host has no MACE codec, so `src/bridge/mace.c` decodes `'MAC3'` and `'MAC6'` itself; see [MACE decoding](#mace-decoding). Mac OS X 10.7.5 also encodes to MACE; that is not implemented, and opening a converter to MACE gives `cantFindHandler` (−2003).
- **Decoded sound** (Phase 1). IMA, µ-law and a-law samples are decoded with the host `AudioConverter` into a 16-bit native copy in guest memory when the command runs. The channel keeps the copy while its current sound, its voice or (on a device channel) its last device buffer uses it; a mixer buffer keeps its own copy until it has been played. A compressed `SoundParamBlock` given to the mixer counts `sampleCount` in decoded frames.
- **`'NONE'` samples** (Phase 1) are 8-bit offset binary, 16-bit native, and on a channel also 32-bit native float; the converter reads every size but 8 as 16-bit native.
- **`ParseAIFFHeader`** (Phase 1) starts at the file's mark, as Mac OS X does: a `FORM` header must be there, or the answer is `badFileFormat` (−208). The sample size is rounded up to whole bytes, AIFF is `'twos'` of any size, and AIFF-C `'NONE'` is read as AIFF.
- **Small cases** (Phase 1). `SndPlay` of a NULL handle stays `paramErr`, and one whose header offset runs past the handle gives `badFormat`; `soundCmd` and `bufferCmd` are queued without `dataOffsetFlag`, the other commands unchanged. `GetSoundHeaderOffset` and `ParseSndHeader` of a NULL handle give `nilHandleErr` (−109). `SetupSndHeader` and `SetupAIFFHeader` take compression 0 as `'NONE'`; `SetupAIFFHeader` and `ParseAIFFHeader` on a bad refnum give `fnOpnErr` (−38). A failed `ParseSndHeader` leaves its outputs alone, except that an unknown compression still describes the header.
- **Test fix** (Phase 1). `sound_manager_headers.c` printed the extended header's `AIFFSampleRate` from bytes 42–51 of the resource, which are the header's `numFrames` and the rate's first six bytes: `ExtSoundHeader` puts `AIFFSampleRate` at header offset 26, resource offset 46. The test now prints bytes 46–55. The expected line, the rate's ten bytes as native words, was right and is unchanged.
- **Outputs and mute** (Phase 2). `Get`/`SetSoundOutputInfo` answer for every device as for the default output; nothing is sent to a guest `'sdev'` component. `siHardwareMute` and the other mutes silence the ordinary channels, the ones that reach the hardware; output-device channels, whose sound only goes to the guest, keep playing. `siHardwareBusy` counts ordinary channels too. `siOutputLatency` is the default output device's latency, safety offset and buffer size, in seconds. `siVolume` on a device channel goes to the device as `volumeCmd` does.
- **Alerts and system sounds** (Phase 2). `SysBeep`, `AlertSoundPlay` and `AlertSoundPlayCustomSound` share one alert player and are scaled by the beep volume; `SystemSoundPlay` plays at unity, each play on an output of its own, so several can sound at once. All of them return at once. A custom alert that a later alert interrupts has ended, so its completion routine runs. A play whose output cannot be opened ends at once, so completion routines still run. `SystemSoundSetCompletionRoutine` with an unknown action ID returns `kSystemSoundUnspecifiedError`, and a run loop or mode that is not one gives `paramErr`. The alert sound file is read with the host's `CFPreferencesCopyAppValue` from the global domain; nothing is written there.
- **Sound preferences** (Phase 2) go through the guest-visible Resource Manager calls (`HCreateResFile`, `HOpenResFile`, `Get1NamedResource`, `AddResource`, `UpdateResFile`, `CloseResFile`), so the file is an ordinary resource file. A resource of the same type and name is replaced in place; a new one takes the first free ID from 128.
- **Converter units** (Phase 3). For a compressed side, "frames" in `ConvertBuffer`, `EndConversion`, `GetBufferSizes` and `FillBuffer` are its packets, as `numFrames` counts packet frames in a `cmpSH`. IMA, µ-law and a-law packets do not depend on each other, so each call decodes or encodes with a fresh host `AudioConverter`; the encoder keeps the frames short of a whole packet for the next call, and `EndConversion` pads them with silence to one packet. MACE packets do depend on each other: a converter keeps the decoder's state from `BeginConversion` on.
- **Converter formats** (Phase 3). `'NONE'` and `'raw '` are 8-bit offset binary or 16-bit native; `'sowt'` 8-bit is signed; `'23ni'` is little-endian 32-bit integer. A rate of 0 takes the other side's rate.
- **Converter arithmetic** (Phase 3). The rounding and widening above are Mac OS X 10.7.5's, measured sample by sample (`sound_converter`). Rate conversion keeps a phase across calls: a call of *n* frames produces round(*n* × out / in) frames at positions phase + *k* × in / out of its own frames, a position before the first frame interpolates from the previous call's last frame, one past the last frame holds it, and the difference between where the call stopped and its length carries to the next call (at most one frame either way).
- **`SoundConverterFillBuffer`** (Phase 3) converts each buffer the procedure gives as soon as it gets it, into the converter's own staging area, and hands out whole output frames from there; `kSoundConverterHasLeftOverData` means staged frames remain. `sampleCount` of a compressed buffer counts samples, not packets, and a part of a packet at its end is dropped (measured with MACE and IMA). Frames come from `bufferSize` when an `ExtendedSoundComponentData` says its sample count is not valid and its buffer size is. `EndConversion` returns only the encoder's partial packet, not staged frames.
- **Converter information** (Phase 3). `SetInfo` accepts `siClientAcceptsVBR`, `siCompressionParams` and `siDecompressionParams` (none of the host codecs used here takes a magic cookie); `GetInfo` knows only `siCompressionFactor`. A NULL or unknown converter gives `paramErr`.
- **The file device's clock** (Phase 4). The file plays from its start when the device is opened, and its time passes while a recording runs, paused or not, at the device's rate in real time; between recordings it stands still. A device that kept time from the open would lose the samples between `SPBOpenDevice` and the first `SPBRecord`, which `sound_input.c` expects to receive ("samples from the file yes").
- **Recording** (Phase 4). A synchronous recording runs on the calling thread, which also gets the interrupt routine's calls; an asynchronous one runs on a runtime thread. `SPBStopRecording` and `SPBCloseDevice` wait until the recording has ended and its completion routine has returned, except when called from that recording's own routines. Pause and resume affect only an asynchronous recording that is running. `SPBSetDeviceInfo` on a recording device gives `siDeviceBusyErr`. A file that `ExtAudioFile` cannot read opens as no hardware (`siNoSoundInHardware`).
- **Device information** (Phase 4). `siChannelAvailable` stores one short, 2: Inside Macintosh's selector list says its `infoData` "points to an integer, which is the number of available channels", so no handle follows it as it does for the sample rate, size and compression lists. `siSampleRate` accepts any nonzero rate; `siNumberChannels` other than 1 or 2 gives `notEnoughHardwareErr`, like `siSampleSize`; an unknown `siRecordingQuality` gives `siUnknownQuality`. The level meter is the peak of the last block of 512 frames or fewer.
- **The host input** (Phase 4) is an `AUHAL` input unit on the default input device, started for each recording and stopped after it, feeding a four-second ring at the device's own rate that recordings read like the file. Microphone access is asked once with `AVCaptureDevice`. Since no run may record from a microphone, this path is not exercised by any test.
- **Test fix** (Phase 4). `sound_input.c` wrote its AIFF file's `SSND` chunk size into bytes 44–47 of the header, which are the second half of `ckSize` and the first half of `offset`; the size belongs at bytes 42–45. With the size 0 and an offset of 0xAC4C0000 the host refused the file, so the device could not be opened. The test now writes bytes 42–45; no expected line changed.
- **MusicPlayer objects** (Phase 5). The bridge keeps a list of the sequences, tracks, players and iterators it has handed out, by kind; a handle that is not one of them, or of the wrong kind, gives `paramErr` instead of reaching the host. A load into a sequence that has tracks leaves their handles alone; disposing the sequence drops them.
- **Layouts that differ** (Phase 5). `MusicTrackLoopInfo` is 12 bytes on i386 (its `Float64` is 4-byte aligned) and 16 on the host, so `kSequenceTrackProperty_LoopInfo` is converted both ways and reported as 12 bytes; the other track properties are identical. `AUPresetEvent` is 12 bytes against 16, converted as the table says.
- **`MusicSequenceGetInfoDictionary`** (Phase 5) gives the guest the dictionary as its own reference: both the 10.6 and the current `MusicPlayer.h` say "The caller should release the returned dictionary", which the Bridge-to-host table's "borrowed (Get rule)" contradicts.
- **The default graph** (Phase 5) is built by `MusicSequenceGetAUGraph` whenever the sequence has none, and by `MusicPlayerPreroll` and `MusicPlayerStart` only when the sequence also has no MIDI endpoint, since a sequence sent to an endpoint needs no graph. It is made through the guest's own `NewAUGraph`, `AUGraphAddNode`, `AUGraphConnectNodeInput`, `AUGraphOpen` and `AUGraphInitialize` calls. The FSSpec and FSRef save calls erase an existing file.
- **AUMIDIController** (Phase 5). Messages are parsed with running status, and system exclusive data is skipped. A parameter's range is read with `kAudioUnitProperty_ParameterInfo` (the parameter ID as the element), and taken as 0–1 when the unit does not answer. The default mappings of `MapChannelToAU` set `kAUGroupParameterID_Volume` and `Pan` in the group scope, element the destination channel. A source channel outside −1…15 is `paramErr`. `ConnectSource` makes the controller's CoreMIDI client and input port on first use. The exported document is a MIDI name document listing the channel assignments and the mapped controls. The runtime now links CoreMIDI.

## Channels, as measured on Mac OS X 10.7.5

`sound_output_device.c` watches a channel through an output device of its own, which receives every call the Sound Manager makes, and prints the same on both systems. What it established, and `sound.c` does:

- **One sound at a time.** A `bufferCmd` holds the queue until its buffer has been used. The next command runs from the buffer's completion routine (`completionRtn` in the `SoundParamBlock`), which may hand over the next buffer in the same call, so buffers follow each other without a gap. Callbacks run there too, on the thread that pulls the sound. `queue head` is −1 while the queue is empty, and `cmdInProgress` keeps the last command that ran.
- **`quietCmd`** ends the buffer that plays, then runs the queue up to the next `bufferCmd`, which is lost; the commands behind that one wait until another command arrives. Sent while the queue is running on another thread it does the same to the buffer that is coming.
- **`flushCmd`** empties the queue and lets the sound end. **`pauseCmd`** stops the queue, not the sound: the buffer plays to its end and the next one waits for `resumeCmd`.
- **`soundCmd`** stops the source and installs the voice paused; `freqCmd` and `freqDurationCmd` play it from its base note, looping between its loop points, and `freqDurationCmd`, `restCmd` and `waitCmd` hold the queue for `param1` half milliseconds. A `bufferCmd` never loops. `scheduledSoundCmd` plays its header and calls back when asked to.
- **`ampCmd`** is 0–255 and multiplies the volume of `volumeCmd` into the source's `siVolume`. `rateMultiplierCmd` sets `siRateMultiplier`; `rateCmd` and `getRateCmd` are relative to 22254.5 Hz. Rate 0 stops the sound where it is.
- **`SndPlay`** queues every command of a format 1 resource and only the sound of a format 2 one, as a `bufferCmd`.
- **Errors.** A full queue of 128 commands gives `queueFull` (−203) for `SndDoCommand` with `noWait`. Commands nobody knows give `paramErr`, a header without a sound `badFormat`, an unknown compression `siInvalidCompression`, `timbreCmd` and `waveTableCmd` on another kind of channel `badChannel`.

The compression, header, AIFF, converter and information values above are also 10.7.5's. The answers kept different on purpose are in `tests/lion/reasons.txt`.

## Open questions and how they were decided

- **Does recording work?** The documentation specifies recording fully and the host can capture, but capture needs microphone permission the app does not request, a probing program would trigger the prompt, and tests must never record. Decided: no input unless `S32_SOUND_INPUT` asks for the host input (window sessions only) or a file. Bejeweled 2 keeps today's answers.
- **What does `GetSoundHeaderOffset` return without a sound command?** IM's sample code returns `noErr` and its prose an error. Decided: `badFormat` with offset 0, so a program cannot mistake the resource start for a header.
- **Are `'snd '` resources big-endian in memory on Intel?** Today's `SndPlay` assumes so. The Sound Manager 3.x notes say they are native and that `GetResource` swaps them, the UB guide says standard resources are swapped, and `sound.c` already reads `'NONE'` samples as native. Decided: native (Correction 1, Amendment 1).
- **How do values reach the SetInfo calls?** TN1048 says by value for 4 bytes or less; IM chapter 3 and SND12 pass pointers to `SPBSetDeviceInfo`. Decided: by value for the Sound Manager, component and converter calls, by pointer for `SPBSetDeviceInfo`.
- **Which word of the volume levels is left?** Documented only for `volumeCmd` and `siVolume` (high word right). Decided: the same for every level.

## History

- Checked against Mac OS X 10.7.5 in a virtual Mac with `tests/check_lion.py`; the sections above were corrected where it answered differently.
- Specification and tests: the commit that adds this file, written from the sources above and the tree at `d6754f0`.
- Implemented from this specification by a separate session that had only this document, the tests, the 10.6 and current SDK headers, *Inside Macintosh: Sound* on developer.apple.com and black-box runs of the host's public AudioToolbox, CoreAudio and CoreMIDI: Phase 1 `5d9efd7`, Phase 2 `fef0fa6`, Phase 3 `352f895`, Phase 4 `05dd279` and Phase 5 in the commit that adds this line. Two tests had byte offsets wrong in their own code (see Decisions); no expected line changed. Nothing Apple ships was disassembled.
