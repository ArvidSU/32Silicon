# ColorSync 1.x/2.x (the CM calls): specification

This specification covers the deprecated ColorSync Manager API of `ColorSyncDeprecated.h`: profiles and their locations, colour worlds and matching, colour-space conversions, profile searches, default and device profiles, and the image and CMM calls. The QuickDraw-era calls of `QuickdrawAPI.h` that use colour worlds (`CWMatchPixMap`, `CWCheckPixMap`, `NCMBeginMatching` and the rest) are specified in [`quickdraw.md`](quickdraw.md); this document amends two of them.

The tier-2 list (`tier2/sound-color-print.txt`) gives 53 missing functions in `ColorSyncDeprecated.h` and 127 host-exported ones in the ColorSync framework. Of the host ones, the 87 `CM`, `CW`, `NCM` and `NCW` calls work on profiles and colour worlds the guest holds, on emulated `FSSpec`s and handles, or on settings that must not reach the host, so they are classified here with the 53:

- **behaviour**: specified in a phase;
- **documented failure**: an exact result, in the [table](#documented-failures);
- **trivial**: none;
- **bridge to host**: the host's own function, with the conversion the [table](#bridge-to-host) gives.

The other 40 host functions (`ColorSyncProfile…`, `ColorSyncTransform…`, `ColorSyncCMM…`, `ColorSyncDevice…`, `ColorSyncIterate…`, `ColorSyncRegisterDevice`, `ColorSyncUnregisterDevice` of `ColorSyncProfile.h`, `ColorSyncTransform.h`, `ColorSyncCMM.h` and `ColorSyncDevice.h`) take and return only CF types and plain values; they belong to the C bridge generator (tier 1) and are not classified here.

It follows the tier-2 process in [`docs/clean-room.md`](../clean-room.md). This document and the tests it names were written from allowed sources only.

## Rules for the implementation

The rules of [`quickdraw.md`](quickdraw.md#rules-for-the-implementation) apply unchanged. Each phase is implemented on its own, with its tests renamed from `.expected.pending` to `.expected` in the commit that lands it. No call may change the host's ColorSync settings: default profiles, device registrations, display profiles and display gamma stay as the user set them.

## What exists today

From the tree at `d6754f0`: none of these functions is bridged, so every one fails soft (`CMError` is `long`, so the generated failure value is 0, and output arguments are left alone). In `qd_color.c` and `qd_picture.c`, `CWMatchPixMap` returns `noErr` without changing the pixels, `CWCheckPixMap` clears the result bitmap, `NCMBeginMatching` returns one shared opaque reference, `CMEndMatching` and `CMEnableMatchingComment` do nothing, `NCMUseProfileComment` returns `noErr` and `NCMDrawMatchedPicture` calls `DrawPicture` (quickdraw.md's documented failures). `CGColorSpaceCreateWithPlatformColorSpace` is not bridged.

## Host mapping

The host still has the legacy ColorSync Manager (`ColorSyncLegacy.framework` inside ApplicationServices, declared in the current SDK's `QD.framework/Headers/ColorSyncDeprecated.h`). Its `CMProfileRef` and `CMWorldRef` are CF types ("CMProfileRef and CMWorldRef are now a CFType", TN2035), and it serves every call except the 53 the 64-bit header dropped. So:

- **Profiles and colour worlds are host objects.** The guest's `CMProfileRef` and `CMWorldRef` are their CF handles (`s32_cf_to_guest`), so `CFRetain`, `CFRelease` and `CFGetTypeID` from the guest work on them as on any CF object. Each profile also has a runtime record, found from the host object: its guest location (the `CMProfileLocation` the guest gave, in guest layout), whether it was written since it was opened, and its reference count as `CMCloneProfileRef` and `CMCloseProfile` see it. The record goes when the count reaches 0.
- **Locations are converted.** The 64-bit host has only handle, path and buffer locations; the guest's are converted when a profile is opened, made or copied:

| Guest `locType` | Opened on the host as | Written back by `CMUpdateProfile` (and `CMCloseProfile` of a new profile) |
|---|---|---|
| `cmNoProfileBase` (0) or NULL | a temporary profile | nothing (`noErr`) |
| `cmFileBasedProfile` (1), an `FSSpec` | `cmPathBasedProfile` with the spec's path (`s32_spec_path`); a spec of a file that does not exist yet is created by `CMNewProfile`/`CMCopyProfile` | by the host, to the file |
| `cmHandleBasedProfile` (2), a guest handle | `cmBufferBasedProfile` over a runtime copy of the handle's bytes | the profile's bytes (`CMProfileCopyICCData`) into the guest handle, resized to fit |
| `cmPtrBasedProfile` (3) | a buffer location over a copy of the profile's bytes, read for the size in the header | refused: `cmInvalidProfileLocation` (−4205) ("You can specify this type of profile location with the CMOpenProfile function only") |
| `cmProcedureBasedProfile` (4) | the bytes read through the guest's access procedure ([Procedure access](#procedure-access)) into a buffer location | through the procedure |
| `cmPathBasedProfile` (5), a NUL-terminated POSIX path | the same | by the host |
| `cmBufferBasedProfile` (6) | a buffer location over a copy of `size` bytes | refused: `cmInvalidProfileLocation` |

Any other `locType` gives `cmInvalidProfileLocation`. `NCMGetProfileLocation` and `CMGetProfileLocation` return the guest's own location from the record, so a program gets back what it gave.

- **Settings stay in the process.** The system profile, the default profiles by space and use, the preferred CMM, device registrations, device profiles and states, the profiles and gamma of displays: each set call stores the setting in a per-process table, and each get call answers from that table first and from the host after. Nothing is written to the host's preferences ("store their preferences in the domain: Current Application / Current Host / Current User", TN2035, which is per-application in any case). The notifications the header names (`kCMPrefsChangedNotification`, `kCMDeviceProfilesNotification`) are posted to the guest's distributed notification centre bridge only, never to the host's.
- **Bitmaps are matched in place.** A guest `CMBitmap` (32 bytes, 32-bit fields) becomes a host `CMBitmap` whose `image` is the host address of the same guest memory (`g2h`), so matching writes straight into guest memory; `width`, `height`, `rowBytes` and `pixelSize` are widened; `space`, `user1` and `user2` are copied. `CMFloatBitmap` (`buffers[16]` pointers, `height`, `width`, `rowStride`, `colStride` as `size_t` and `ptrdiff_t`, `space`, `flags`) is converted the same way. Callbacks (`CMBitmapCallBackUPP`, `CMConcatCallBackUPP`, `CMFlattenUPP`, `CMProfileIterateUPP`, `CMMIterateUPP`, the device iterators) get host trampolines that call the guest routine with guest-layout arguments.

## Model

### Procedure access

A `cmProcedureBasedProfile` names `proc(command, offset, &size, data, refCon)`. Reading the profile at open: `cmBeginAccess`, `cmOpenReadAccess`, `cmReadAccess` for the 128-byte header, `cmReadAccess` for the rest in pieces of at most 32 KB (offset from the start, `*size` in/out), `cmCloseAccess`, `cmEndAccess` ("cmBeginAccess ... is always the first operation ... the cmEndAccess operation is guaranteed to be the last call"). Writing at update: `cmBeginAccess`, `cmOpenWriteAccess` with the total size in `*size`, `cmWriteAccess` pieces, `cmCloseAccess`, `cmEndAccess`; `cmAbortWriteAccess` replaces `cmCloseAccess` when a write fails. An error from the procedure ends the sequence (with `cmEndAccess` if `cmBeginAccess` succeeded) and is returned.

### Profiles

- **`CMOpenProfile(&prof, &loc)`** converts the location and opens the host profile. "Edits stay private until CMUpdateProfile"; "When you close your reference ... your changes are discarded (unless you called the CMUpdateProfile function)". A NULL `loc` or a temporary location gives `paramErr`; a file that does not exist gives `cmProfileNotFound` (−176); data that is not an ICC profile (`'acsp'` at byte 36) gives `cmProfileError` (−170).
- **`CMNewProfile(&prof, &loc)`** makes a profile with a header whose fields are all 0 "except the size and profileVersion fields" (size 132: the header and an empty element table; version `cmCurrentProfileMajorVersion` 0x02000000), at the location (NULL or `cmNoProfileBase`: temporary; not pointer- or buffer-based: `cmInvalidProfileLocation`). It is written to its location at `CMUpdateProfile`, and at `CMCloseProfile` if it was never updated ("the profile is saved to disk when you call the CMCloseProfile function unless you specified NULL as the profile location").
- **`CMCopyProfile(&target, &loc, src)`** copies the profile with its unsaved changes ("those changes are included in the duplicated profile") to the location, writes it there at once, and opens the copy (its modified flag false). `cmCantCopyModifiedV1Profile` cannot occur: version 1 profiles are refused at open (`cmProfileError`).
- **`CMUpdateProfile(prof)`** writes the profile to its location as the table says.
- **`CMCloseProfile(prof)`** decrements the count; at 0 it writes a never-updated new profile, frees the record and releases the host object. `CMCloneProfileRef` increments it; `CMGetProfileRefCount` reports it.
- **`NCMGetProfileLocation(prof, loc, &size)`**: with `loc` NULL it stores `cmCurrentProfileLocationSize` (258); otherwise it copies at most `*size` bytes of the guest location and stores the size copied; `*size` smaller than 2 gives `paramErr`. A temporary profile's location has `locType` `cmNoProfileBase`. **`CMGetProfileLocation(prof, loc)`** is `NCMGetProfileLocation` with `cmOriginalProfileLocationSize` (72) ("it will just call NCMGetProfileLocation ... passing ... cmOriginalProfileLocationSize"); a path-based location does not fit and gives `cmInvalidProfileLocation`.
- **`CMGetScriptProfileDescription(prof, name, &code)`** stores the `'desc'` tag's Mac script description when it has one (its script code and its first 255 bytes), otherwise the ASCII description converted to Mac Roman, with `smRoman` (0); a profile without a valid `'desc'` gives `cmProfileError` ("From 2.6, a non-compliant 'desc' returns cmProfileErr").
- **Flattening.** `CMFlattenProfile(prof, flags, proc, refCon, &notFound)` calls `proc(cmOpenWriteSpool, …)`, then `proc(cmWriteSpool, &size, data, refCon)` with the profile's bytes (`CMProfileCopyICCData`) in pieces of at most 32 KB, then `proc(cmCloseSpool, …)`; `flags` is ignored and `*notFound` is false ("On return, the value of preferredCMMnotfound is guaranteed to be false"). An error from `proc` ends the sequence (after `cmCloseSpool` if the open succeeded) and is returned. `NCMUnflattenProfile(&loc, proc, refCon, &notFound)` calls `proc(cmOpenReadSpool)`, then `proc(cmReadSpool, &size, buffer, refCon)` asking for 32 KB at a time until it returns fewer bytes than asked or an error, then `proc(cmCloseSpool)`, and stores the bytes at the location as `CMNewProfile` plus `CMUpdateProfile` would (file, handle, procedure or path; `cmNoProfileBase` writes a new file under `$TMPDIR` and stores its `FSSpec` in `loc`, as the old call "returned a temporary FSSpec"). Data that is not an ICC profile gives `cmProfileError` and writes nothing.

### The system and default profiles

- **`CMGetSystemProfile(&prof)`** opens the per-process system profile when one was set, else the host's (the main display's profile, "Display RGB … a wrapper around the primary display profile"). The caller closes it.
- **`NCMSetSystemProfile(&loc)`** (file, handle, pointer, path or buffer locations) and **`CMSetSystemProfile(&spec)`** set the per-process system profile; the profile must open and be a display profile (`'mntr'`; else `cmProfileError`, "You can configure only a display device profile as the system profile"). NULL source or destination profiles of `NCWNewColorWorld`, `NCMBeginMatching` and `NCMDrawMatchedPicture` mean this profile.
- **`CMGetDefaultProfileBySpace(space, &prof)`** and **`CMSetDefaultProfileBySpace(space, prof)`** accept `cmRGBData`, `cmCMYKData`, `cmLabData` and `cmXYZData` ("If you supply a value that is not supported, ... returns an error value of paramErr"); the profile set must be file-based (a file or path location; else `cmInvalidProfileLocation`). Get opens the per-process profile, else the host's default for that space.
- **`CMGetDefaultProfileByUse(use, &prof)`** and **`CMSetDefaultProfileByUse(use, prof)`** do the same for `cmInputUse`, `cmOutputUse`, `cmDisplayUse` and `cmProofUse` (others `paramErr`); any profile may be set; a set profile is retained (cloned) until replaced.
- **Preferred CMM.** `CMGetPreferredCMM(&type, &notFound)` stores 0 ("set to Automatic") until `CMSetPreferredCMM(type)` sets a per-process type, then that type; `*notFound` is true when the type is not `'appl'` or 0, since only the Apple CMM exists ("Quartz and printing use only the Apple CMM from 10.4"). The preferred type does not change matching.

### The ColorSync folder, searches and identifiers

- **`CMGetColorSyncFolderSpec(vRefNum, create, &foundVRef, &foundDir)`** maps `kSystemDomain`, `kLocalDomain`, `kNetworkDomain` and `kUserDomain` to `/System/Library/ColorSync/Profiles`, `/Library/ColorSync/Profiles`, `/Network/Library/ColorSync/Profiles` and `~/Library/ColorSync/Profiles` (carbon-core's folder emulation, `kColorSyncProfilesFolderType` `'prof'`), and `kOnSystemDisk` (−32768) to the system domain. It stores the volume and directory ID of the folder, creating it when `create` is true (only the user domain is ever created); a missing folder gives `fnfErr` (−43); another `vRefNum` gives `paramErr`.
- **The profiles searched** are the ICC profiles (version 2 or later, `'acsp'` and a description, "ColorSync no longer checks the type and creator") in those four folders, their first-level subfolders and aliases they hold, in domain order user, local, network, system and name order within a folder — the set `CMIterateColorSyncFolder` reports on the host. `CMIterateColorSyncFolder` itself is the host's, with each `CMProfileIterateData` converted to guest layout (`dataVersion` as the host gives it, the header, script code and name, the location as a guest path location, and the Unicode name, ASCII name, make-and-model and digest copied into guest memory valid for the call).
- **`CMNewProfileSearch(&rec, refCon, &count, &search)`** finds the profiles whose header fields match each field named by `rec.searchMask` (`cmMatchProfileCMMType` 0x01 … `cmMatchProfileFlags` 0x80; `cmMatchAnyProfile` matches all), then drops those for which `rec.filter(prof, refCon)` returns true ("return true for a given profile to exclude that profile"); it stores the one-based count and a search reference (a runtime record holding the matching files and the record). `CMUpdateProfileSearch(search, refCon, &count)` runs it again. `CMSearchGetIndProfile(search, index, &prof)` opens the profile at one-based `index`, and `CMSearchGetIndProfileFileSpec(search, index, &spec)` stores its `FSSpec`; an index of 0 or above the count gives `cmIndexRangeErr` (−4201). `CMDisposeProfileSearch` frees it. A reference that is not a search gives `cmInvalidSearch` (−4206).
- **Identifiers.** `CMCreateProfileIdentifier(prof, ident, &size)`: with `ident` NULL it stores the size, 144 + the ASCII description's length with its NUL; otherwise it fills `profileHeader` (the profile's header), `calibrationDate` (from the `'calt'` tag, else zero) and the ASCII description and its length (with the NUL), and stores the size. A profile identifier matches a profile when "all header fields are considered, except for primary platform, flags, and rendering intent", the description is equal, and `calibrationDate` is zero or equal to the profile's `'calt'`. `CMProfileIdentifierFolderSearch(ident, &count, &search)` searches the folders this way (a count of 0 is not an error); `CMProfileIdentifierListSearch(ident, list, n, &count, matched)` searches the given profiles: with `matched` NULL it stores the number of matches, otherwise it stores at most `*count` matching references (the caller's, not cloned) and their number.

### Colour worlds and matching

- **`NCWNewColorWorld(&cw, src, dst)`** resolves NULL profiles to the [system profile](#the-system-and-default-profiles) and calls the host. **`CMGetCWInfo(cw, &info)`** stores `cmmCount` 1 and `cmmInfo[0]` = {`CWGetCMMSignature(cw)` (`'appl'`), the ColorSync version from `CMGetColorSyncVersion`}; `cmmInfo[1]` is zeroed.
- **Matching** (`CWMatchColors`, `CWCheckColors`, `CWMatchBitmap`, `CWCheckBitmap`, `CMMatchFloatBitmap`, `CWConcatColorWorld`, `NCWConcatColorWorld`) is the host's, converted as [Host mapping](#host-mapping) says. A bitmap whose space does not match its profile's data colour space gives `cmInvalidColorSpace` (−4209).
- **Link profiles.** `CWNewLinkProfile(&prof, &loc, set)` and `NCWNewLinkProfile` make the link profile through the host at a temporary location and then write it to the guest location as `CMCopyProfile` does ("A device link profile cannot be a temporary profile": a NULL or `cmNoProfileBase` location gives `cmInvalidProfileLocation`).
- **QuickDraw.** `CWMatchPixMap(cw, pm, proc, refCon)` matches the pixel map as a bitmap through the host: 32-bit maps as `cmARGB32Space` (`k32ARGBPixelFormat`) or `cmARGB32Space | cmLittleEndianPacking` (`k32BGRAPixelFormat`), 16-bit maps as `cmRGB16Space` (big- or little-endian packing by format), indexed maps by matching their colour table's entries with `CWMatchColors` and leaving the indexes ("the source and destination profiles' data color spaces ... must be RGB"; others give `cmInvalidColorSpace`); the alpha byte is kept. `CWCheckPixMap(cw, pm, proc, refCon, result)` sets the result bitmap's bits from `CWCheckBitmap` (or `CWCheckColors` on the colour table) and returns `noErr`. A NULL colour world keeps today's behaviour (no change, `noErr`). This replaces quickdraw.md's documented failures for these two calls ([Amendments](#amendments-to-other-specifications)).

### Colour-space conversions

Each `CMConvert…(src, …, dst, count)` converts `count` colours; `src` and `dst` may be the same array ("you can pass the pointer to the same color list array as the src and dst parameters"); `count` 0 does nothing and returns `noErr`. Every value out of its range is clipped and the call returns `cmRangeOverFlow` (−4214) after converting all of them ("all input color values will be converted and the overflow will be clipped"). Results are rounded to the nearest integer. The encodings (the ColorSync Manager Reference and the header comments):

| Type | Encoding |
|---|---|
| `CMXYZColor` | each component unsigned 1.15 fixed: value = raw / 32768 ("1 bit of integer portion and 15 bits of fractional portion") |
| `CMFixedXYZColor` | `Fixed` (s15.16) |
| `CMLabColor`, `CMLuvColor` | L = raw × 100 / 65535; a, b (u, v) = raw / 256 − 128 |
| `CMYxyColor` | each = raw / 65535 |
| `CMRGBColor`, `CMGrayColor` | each = raw / 65535 |
| `CMHSVColor`, `CMHLSColor` | hue = raw / 65536 of a turn, red at 0; saturation, value, lightness = raw / 65535 |

- **Lab** (`CMConvertXYZToLab`, `CMConvertLabToXYZ`, with `white`): CIE 1976, L* = 116 f(Y/Yn) − 16, a* = 500 (f(X/Xn) − f(Y/Yn)), b* = 200 (f(Y/Yn) − f(Z/Zn)), f(t) = t^(1/3) for t > (6/29)³, else (841/108) t + 4/29 (ICC.1 Annex A), and its inverse. A NULL `white` means D50 (0.9642, 1.0, 0.8249), "the default white point for the L*a*b* interchange space".
- **Luv**: CIE 1976, L* as above, u′ = 4X/(X+15Y+3Z), v′ = 9Y/(X+15Y+3Z), u* = 13 L* (u′ − u′n), v* = 13 L* (v′ − v′n), and the inverse; black (X+15Y+3Z = 0) gives u* = v* = 0.
- **Yxy**: "Y = Y; x = X / (X+Y+Z); y = Y / (X+Y+Z)"; black gives x = y = 0; the inverse X = x Y / y, Z = (1 − x − y) Y / y, with y = 0 giving black.
- **HSV and HLS**: the hexcone models the Advanced Color Imaging book describes ("the primaries and secondaries ... occur at the vertices of the hexagons"; "The brightest, most intense color in HLS space occurs at a lightness value of exactly half the maximum"), as in Foley and van Dam: for HSV, V = max, S = (max − min)/max, H from the sector of the maximum; for HLS, L = (max + min)/2, S = (max − min)/(max + min) for L ≤ ½ and (max − min)/(2 − max − min) above. Greys have hue 0.
- **Gray**: gray = 0.299 R + 0.587 G + 0.114 B (the documents give no weights; a decision).
- **Fixed XYZ**: `CMConvertXYZToFixedXYZ` multiplies by 2 (1.15 to 16.16), exactly; `CMConvertFixedXYZToXYZ` divides by 2, rounding, and clips to 0…65535.
- **`CMConvertXYZToXYZ(src, srcWhite, dst, dstWhite, method, count)`**: `cmBradfordChromaticAdaptation` and `cmUseDefaultChromaticAdaptation` use the linear Bradford transform of ICC.1 Annex E (M_BFD = [[0.8951, 0.2664, −0.1614], [−0.7502, 1.7135, 0.0367], [0.0389, −0.0685, 1.0296]]); `cmVonKriesChromaticAdaptation` the same with the Hunt–Pointer–Estévez cone matrix [[0.40024, 0.70760, −0.08081], [−0.22630, 1.16532, 0.04570], [0, 0, 0.91822]]; `cmLinearChromaticAdaptation` scales X, Y and Z by the white points' ratios. Equal whites leave the colours unchanged; NULL whites are `paramErr`; another method is `paramErr`.

### Devices and displays

The device calls (`CMRegisterColorDevice` … `CMIterateDeviceProfiles`, the `ByAVID` calls and `CMGetDeviceProfiles`/`CMSetDeviceProfiles`) answer from a per-process device table laid over the host's devices: registering adds a device to the table ("`cmDeviceAlreadyRegistered`" −4228 when it is in either), unregistering removes one the process registered (`cmDeviceNotRegistered` −4229 otherwise; host devices cannot be unregistered), and the set calls store their values against the device, which get calls and iterators then report in place of the host's. `CMGetDeviceProfiles(class, id, &size, array)` uses the two-call pattern ("pass NULL for the array to get the size"); `CMSetDeviceProfiles` replaces profiles by ID, and NULL scope and array remove the process's custom profiles. `CMSetGammaByAVID` stores the gamma table for the display and `CMGetGammaByAVID` returns it (the display's real gamma is never changed); `CMSetProfileByAVID` sets the display's profile, which becomes the per-process system profile when the display is the main one. `CMDeviceProfileArray` and `CMDeviceProfileInfo` (274 bytes per entry under mac68k alignment) are converted between layouts; their `CFDictionaryRef` names go through the CF mapping.

## Phases

### Phase 1: profiles

**Behaviour** (33): `CMOpenProfile`, `CMNewProfile`, `CMCopyProfile`, `CMUpdateProfile`, `CMCloseProfile`, `CMGetProfileLocation`, `NCMGetProfileLocation`, `CMGetScriptProfileDescription`, `CMFlattenProfile`, `NCMUnflattenProfile`, `CMGetSystemProfile`, `CMSetSystemProfile`, `NCMSetSystemProfile`, `CMGetDefaultProfileBySpace`, `CMSetDefaultProfileBySpace`, `CMGetDefaultProfileByUse`, `CMSetDefaultProfileByUse`, `CMGetPreferredCMM`, `CMSetPreferredCMM`, `CMGetColorSyncFolderSpec`, `CMIterateColorSyncFolder`, `CMNewProfileSearch`, `CMUpdateProfileSearch`, `CMSearchGetIndProfile`, `CMSearchGetIndProfileFileSpec`, `CMDisposeProfileSearch`, `CMCreateProfileIdentifier`, `CMProfileIdentifierFolderSearch`, `CMProfileIdentifierListSearch`, `CMGetProfileByAVID`, `CMSetProfileByAVID`, `CMGetGammaByAVID`, `CMSetGammaByAVID`.
**Bridge to host** (29): `CMGetColorSyncVersion`, `CMCloneProfileRef`, `CMGetProfileRefCount`, `CMProfileModified`, `CMGetProfileHeader`, `CMSetProfileHeader`, `CMGetProfileMD5`, `CMProfileCopyICCData`, `CMCountProfileElements`, `CMProfileElementExists`, `CMGetProfileElement`, `CMSetProfileElement`, `CMSetProfileElementSize`, `CMSetProfileElementReference`, `CMGetPartialProfileElement`, `CMSetPartialProfileElement`, `CMGetIndProfileElementInfo`, `CMGetIndProfileElement`, `CMRemoveProfileElement`, `CMGetProfileDescriptions`, `CMSetProfileDescriptions`, `CMCopyProfileLocalizedStringDictionary`, `CMSetProfileLocalizedStringDictionary`, `CMCopyProfileLocalizedString`, `CMCopyProfileDescriptionString`, `CMValidateProfile`, `CMMakeProfile`, `CMIterateCMMInfo`, `CWGetCMMSignature` (see [Bridge to host](#bridge-to-host)).

[Host mapping](#host-mapping), [Procedure access](#procedure-access), [Profiles](#profiles), [The system and default profiles](#the-system-and-default-profiles), [The ColorSync folder, searches and identifiers](#the-colorsync-folder-searches-and-identifiers); the display calls of [Devices and displays](#devices-and-displays). `CGColorSpaceCreateWithPlatformColorSpace(ref)` ("For MacOS X, ref should be a CMProfileRef") takes a guest `CMProfileRef`: the runtime makes the colour space from the profile's ICC data with `CGColorSpaceCreateWithICCProfile` ([Amendments](#amendments-to-other-specifications), 2).

### Phase 2: colour worlds and matching

**Behaviour** (5): `NCWNewColorWorld`, `CMGetCWInfo`, `CWNewLinkProfile`, `NCWNewLinkProfile`, `CMGetDeviceProfiles`.
**Bridge to host** (14): `CWConcatColorWorld`, `NCWConcatColorWorld`, `CWDisposeColorWorld`, `CWMatchColors`, `CWCheckColors`, `CWMatchBitmap`, `CWCheckBitmap`, `CMMatchFloatBitmap`, `CMConvertXYZFloatBitmap`, `CMConvertRGBFloatBitmap`, `CMFloatBitmapMakeChunky`, `CWColorWorldGetProperty`, `CWColorWorldSetProperty`, `CWFillLookupTexture`.

[Colour worlds and matching](#colour-worlds-and-matching), with the QuickDraw amendment. `CMGetDeviceProfiles` is here because programs that build colour worlds for a device read its profiles; it answers from the device table of Phase 4, which before Phase 4 is just the host's.

### Phase 3: colour-space conversions

**Behaviour** (14): `CMConvertXYZToLab`, `CMConvertLabToXYZ`, `CMConvertXYZToLuv`, `CMConvertLuvToXYZ`, `CMConvertXYZToYxy`, `CMConvertYxyToXYZ`, `CMConvertRGBToHLS`, `CMConvertHLSToRGB`, `CMConvertRGBToHSV`, `CMConvertHSVToRGB`, `CMConvertRGBToGray`, `CMConvertXYZToFixedXYZ`, `CMConvertFixedXYZToXYZ`, `CMConvertXYZToXYZ`.

[Colour-space conversions](#colour-space-conversions). The host has none of these, so they are computed in the runtime, in double precision.

### Phase 4: devices, PostScript, named colours, images and CMMs

**Behaviour** (16): `CMRegisterColorDevice`, `CMUnregisterColorDevice`, `CMSetDefaultDevice`, `CMGetDefaultDevice`, `CMSetDeviceFactoryProfiles`, `CMGetDeviceFactoryProfiles`, `CMSetDeviceDefaultProfileID`, `CMGetDeviceDefaultProfileID`, `CMSetDeviceProfile`, `CMGetDeviceProfile`, `CMSetDeviceState`, `CMGetDeviceState`, `CMGetDeviceInfo`, `CMIterateColorDevices`, `CMIterateDeviceProfiles`, `CMSetDeviceProfiles`.
**Bridge to host** (9): `CMGetPS2ColorSpace`, `CMGetPS2ColorRenderingIntent`, `CMGetPS2ColorRendering`, `CMGetPS2ColorRenderingVMSize`, `CMGetNamedColorInfo`, `CMGetNamedColorValue`, `CMGetIndNamedColorValue`, `CMGetNamedColorIndex`, `CMGetNamedColorName`.
**Documented failure** (20): `CMValidImage`, `CMGetImageSpace`, `CMEmbedImage`, `CMUnembedImage`, `CMMatchImage`, `CMProofImage`, `CMLinkImage`, `CMCountImageProfiles`, `CMGetIndImageProfile`, `CMSetIndImageProfile`, `CMM_ConcatColorWorld`, `CMM_MatchColors`, `CMM_CheckColors`, `CMM_ValidateProfile`, `CMM_MatchBitmap`, `CMM_CheckBitmap`, `CMM_MatchFloatBitmap`, `CMM_CreateLinkProfile`, `CMM_GetProperty`, `CMLaunchControlPanel` (see [Documented failures](#documented-failures)).

[Devices and displays](#devices-and-displays). The PostScript calls pass the guest's flatten procedure through a trampoline; the named-colour calls convert `CMColor` (identical layout) and Pascal strings.

## Documented failures

Each returns exactly what the table says and changes nothing else.

| Function | Phase | Result |
|---|---|---|
| `CMValidImage(spec)`, `CMGetImageSpace(spec, &space)`, `CMEmbedImage(from, into, repl, prof)`, `CMUnembedImage(from, into, repl)`, `CMMatchImage(…)`, `CMProofImage(…)`, `CMLinkImage(…)`, `CMCountImageProfiles(spec, &count)`, `CMGetIndImageProfile(spec, index, &prof)`, `CMSetIndImageProfile(…)` | 4 | `cmspInvalidImageFile` (−4220), outputs unchanged: these are served by ColorSync scripting plug-ins ("ColorSync attempts to call each of the plug-ins in the list until one of them successfully executes"), and 32Silicon loads none, so no plug-in "recognizes the image's file format". |
| `CMM_ConcatColorWorld`, `CMM_MatchColors`, `CMM_CheckColors`, `CMM_ValidateProfile`, `CMM_MatchBitmap`, `CMM_CheckBitmap`, `CMM_MatchFloatBitmap`, `CMM_CreateLinkProfile` | 4 | `unimpErr` (−4). These are "the calling conventions for CMM entry-points on Mac OS X", implemented by a CMM bundle and called by ColorSync; 32Silicon loads no CMMs and no program calls them. |
| `CMM_GetProperty(cw, key)` | 4 | NULL. |
| `CMLaunchControlPanel(flags)` | 4 | `unimpErr` (−4): opening the host's ColorSync utility would act outside the process. |

That is 20 functions: 19 missing and 1 host-exported.

## Trivial

None.

## Bridge to host

Every function here calls the host function of the same name. Common conversions: `CMProfileRef`, `CMWorldRef` and CF arguments through the CF mapping (owned results returned to the guest by the Create/Copy rule, `CMProfileRef` outputs as new references); `CMAppleProfileHeader`, `CMColor`, `CMProfileMD5`, `CMNamedColor` data and element bytes have identical layouts; `size_t` counts are widened; callbacks get trampolines.

| Function | Phase | Conversion |
|---|---|---|
| `CMCloneProfileRef`, `CMGetProfileRefCount` | 1 | Also update the runtime record's count. |
| `CMProfileModified`, `CMGetProfileHeader`, `CMSetProfileHeader`, `CMGetProfileMD5`, `CMProfileCopyICCData`, `CMCountProfileElements`, `CMProfileElementExists`, `CMGetProfileElement`, `CMSetProfileElement`, `CMSetProfileElementSize`, `CMSetProfileElementReference`, `CMGetPartialProfileElement`, `CMSetPartialProfileElement`, `CMGetIndProfileElementInfo`, `CMGetIndProfileElement`, `CMRemoveProfileElement`, `CMValidateProfile` | 1 | Common conversions only; `UInt32 *` sizes are the same width. A missing tag is the host's `cmElementTagNotFound` (−4200). |
| `CMGetProfileDescriptions`, `CMSetProfileDescriptions` | 1 | Buffers and counts as given; `UniCharCount` is widened. |
| `CMCopyProfileLocalizedStringDictionary`, `CMSetProfileLocalizedStringDictionary`, `CMCopyProfileLocalizedString`, `CMCopyProfileDescriptionString`, `CMMakeProfile` | 1 | CF objects through the CF mapping. |
| `CMIterateCMMInfo` | 1 | The callback gets each `CMMInfo` (its CF strings and sizes) in guest layout. |
| `CWGetCMMSignature`, `CMGetColorSyncVersion` | 1 | None beyond the colour world; the version is a `UInt32`. |
| `CWConcatColorWorld`, `NCWConcatColorWorld` | 2 | `CMConcatProfileSet` (`keyIndex`, `count`, then `count` references) and `NCMConcatProfileSet` (with `NCMConcatProfileSpec` entries) rebuilt with host references; NULL references are `paramErr` ("You cannot specify NULL to indicate the system profile"); a count of 0 is `paramErr`. |
| `CWDisposeColorWorld`, `CWMatchColors`, `CWCheckColors` | 2 | `CMColor` arrays in place; `count` widened. |
| `CWMatchBitmap`, `CWCheckBitmap` | 2 | `CMBitmap` as in [Host mapping](#host-mapping); NULL `matchedBitmap` matches in place. |
| `CMMatchFloatBitmap`, `CMConvertXYZFloatBitmap`, `CMConvertRGBFloatBitmap` | 2 | `CMFloatBitmap` converted; the illuminant arrays are three floats. |
| `CMFloatBitmapMakeChunky` | 2 | Returns the structure through the guest's hidden result pointer, converted to guest layout. |
| `CWColorWorldGetProperty`, `CWColorWorldSetProperty` | 2 | CF objects; the result is borrowed. |
| `CWFillLookupTexture` | 2 | The data buffer is written in guest memory. |
| `CMGetPS2ColorSpace`, `CMGetPS2ColorRenderingIntent`, `CMGetPS2ColorRendering`, `CMGetPS2ColorRenderingVMSize` | 4 | The flatten procedure through a trampoline. |
| `CMGetNamedColorInfo`, `CMGetNamedColorValue`, `CMGetIndNamedColorValue`, `CMGetNamedColorIndex`, `CMGetNamedColorName` | 4 | Pascal strings and `CMColor`s as given. |

That is 52 functions, all host-exported.

## Counts

From the tier-2 list and the phase lists above. A script (kept with the specification work, not in the tree) checked that every missing function of `ColorSyncDeprecated.h` and every host `CM`/`CW`/`NCM`/`NCW` function is in exactly one class and phase and that the tables name exactly the classified functions.

| | Missing | Host | Behaviour | Documented failure | Trivial | Bridge to host |
|---|---:|---:|---:|---:|---:|---:|
| `ColorSyncDeprecated.h` | 53 | 87 | 68 | 20 | 0 | 52 |

By phase:

| Phase | Behaviour | Documented failure | Trivial | Bridge to host | Total |
|---|---:|---:|---:|---:|---:|
| 1 Profiles | 33 | 0 | 0 | 29 | 62 |
| 2 Colour worlds and matching | 5 | 0 | 0 | 14 | 19 |
| 3 Colour-space conversions | 14 | 0 | 0 | 0 | 14 |
| 4 Devices, PostScript, named colours, images and CMMs | 16 | 20 | 0 | 9 | 45 |
| | **68** | **20** | **0** | **52** | **140** |

Of the 68 behaviour functions, 34 are missing and 34 host-exported. Phase 2 also changes the bridged `CWMatchPixMap` and `CWCheckPixMap`.

## Corrections

1. **`CWMatchPixMap` never changes the pixels**, and `CWCheckPixMap` always reports every colour in gamut. `CWMatchPixMap` "matches the colors of a pixel image"; quickdraw.md made it an identity because no colour worlds existed. Test: `colorsync_matching`, "match pixmap: 0 grey ok alpha ff".

## Amendments to other specifications

1. **quickdraw.md, Documented failures.** `CWMatchPixMap` and `CWCheckPixMap` move to behaviour as [Colour worlds and matching](#colour-worlds-and-matching) says, for colour worlds made by this specification; a NULL colour world keeps the old answer. `NCMBeginMatching`, `CMEndMatching`, `CMEnableMatchingComment`, `NCMUseProfileComment` and `NCMDrawMatchedPicture` keep theirs: drawing is still not matched.
2. **The C bridge generator.** `CGColorSpaceCreateWithPlatformColorSpace` is hand-written (Phase 1), since its argument is a guest `CMProfileRef`.

## Tests

Every test is a C program in `tests/guest/` whose first line is `// sdk: 10.6`; `colorsync_check.h` builds version 2 matrix/TRC RGB display profiles in memory following ICC.1:2001-04. The full expected output is `NAME.expected.pending`. Expected results come from the documentation (each file names its sources), never from running anything; where the sources are silent, a decision of this document. Matched values are compared within a tolerance (±512 of 65535 for 16-bit components, ±3 of 255 for 8-bit ones) because the CMM's precision is not documented; the conversions' within ±1 to ±4 of the exact value.

"Today" counts the expected lines already at their position in the output at `d6754f0` (`S32_HEADLESS=1`, arm64 interpreter, scratch `HOME` and `TMPDIR`). Every test builds without warnings and finishes in about a second.

| Test | Phase | Sources | Checks | Today |
|---|---|---|---|---|
| `colorsync_profiles.c` | 1 | ColorSync Manager Reference and deprecation appendix; MacErrors.h; TN2035; ICC.1 | Opening from a pointer, a handle, a path; the header, elements, size queries, a missing tag, the description, validation, ICC data, the location and its size; a handle profile updated and reopened; a copy to an `FSSpec`; a new temporary profile's header; flattening and unflattening with their spool commands; the system profile; default profiles by space and use with their errors; a per-process system profile; the user ColorSync folder; a search by manufacturer with its index errors and file spec; iteration; identifiers with folder and list searches; the preferred CMM | 4 of 45 |
| `colorsync_matching.c` | 2 | ColorSync Manager Reference; TN2035; CGColorSpace.h; ICC.1 matrix/TRC model | A colour world between two profiles differing only in their curves (gamma 1 to gamma 2), its CMM, matched and checked colours, bitmaps in place and to ARGB, a bitmap in the wrong space, a gamut result bitmap, `CWMatchPixMap` on a GWorld, a concatenated world, an empty set, a system-to-system world, `CGColorSpaceCreateWithPlatformColorSpace` | 0 of 14 |
| `colorsync_convert.c` | 3 | ColorSyncDeprecated.h ranges; ColorSync Manager Reference; ICC.1 Annexes A and E; Advanced Color Imaging (HSV, HLS, Yxy) | Every `CMConvert…` call on documented points (whites, half white, primaries, greys, an azure), fixed XYZ both ways exactly, Bradford adaptation D65 to D50, a NULL white, an empty list | 2 of 25 ("XYZ to Lab without a white: 0" and "no colours: 0", because fail-soft returns 0) |

Calls not exercised by a test: procedure-based profiles, link profiles, float bitmaps, the device table and the display calls, PostScript, named colours, the image and CMM calls. Their behaviour is specified above.

## Sources

- SDK headers, `MacOSX10.6.sdk`: `ApplicationServices.framework/Frameworks/ColorSync.framework/Headers/ColorSyncDeprecated.h` (and `ColorSyncProfile.h`, `ColorSyncTransform.h`, `ColorSyncCMM.h`, `ColorSyncDevice.h` for what is left to the generator), `QD.framework/Headers/QuickdrawAPI.h`, `CoreGraphics.framework/Headers/CGColorSpace.h`, `CarbonCore.framework/Headers/MacErrors.h`, `Folders.h`. The current SDK's `QD.framework/Headers/ColorSyncDeprecated.h` and `ColorSyncLegacy.framework`'s `.tbd` for what the host exports and its 64-bit layouts.
- Apple, ColorSync Manager Reference, 2011: https://web.archive.org/web/20110127131812/http://developer.apple.com:80/library/mac/documentation/GraphicsImaging/Reference/ColorSync_Manager/Reference/reference.html; its deprecation appendix: https://web.archive.org/web/20110128095305/http://developer.apple.com:80/library/mac/documentation/GraphicsImaging/Reference/ColorSync_Manager/DeprecationAppendix/AppendixADeprecatedAPI.html; the 2014 snapshot: https://web.archive.org/web/20140812014851/https://developer.apple.com/library/mac/documentation/GraphicsImaging/Reference/ColorSync_Manager/Reference/reference.html; the 2003 reference: https://web.archive.org/web/20031022005829/http://developer.apple.com:80/documentation/GraphicsImaging/Reference/ColorSync_Manager/colorsync_mgr_ref/function_group_14.html (and the other groups).
- Apple, *Inside Macintosh: Advanced Color Imaging Reference* (ColorSync 2.1, 1996): https://developer.apple.com/library/archive/documentation/mac/ACIReference/ACIReference-2.html onward; *Advanced Color Imaging on the Mac OS*: https://developer.apple.com/library/archive/documentation/mac/ACI/ACI-2.html onward (p. 48: HSV, HLS, Yxy).
- Apple, *Managing Colors With ColorSync in Mac OS 9*: https://developer.apple.com/library/archive/documentation/GraphicsImaging/Conceptual/ManagingColorSync/IntroCSMngr/IntroCSMngr.html (and DevCSApps, DevCMMs, IntroCSpaces).
- Apple Technical Notes TN2035 "ColorSync on Mac OS X": https://developer.apple.com/library/archive/technotes/tn2035/_index.html; TN1160 "What's New With ColorSync 2.6": https://developer.apple.com/library/archive/technotes/tn/tn1160.html.
- International Color Consortium, ICC.1:2001-04 (profile format version 2.4) and ICC.1:2010 (v4.3, Annex A for CIELAB, Annex E for Bradford): https://www.color.org/specification/ICC1v43_2010-12.pdf.
- This repository's tree at `d6754f0`: `src/bridge/qd_color.c`, `qd_picture.c`, `handles.h`, `carbon_files.h`, `generated_c.h`, `tools/gen_c_bridges.py`, and `docs/specs/quickdraw.md`.

Nothing Apple ships was disassembled, and no other implementation of these APIs was consulted.

## Decisions

- **Host objects**: profiles and colour worlds are the host's legacy ColorSync objects behind CF handles, with a runtime record for the guest location and count.
- **Locations**: handles and procedures are read into buffers and written back at update; pointer and buffer locations cannot be updated; `CMGetProfileLocation` cannot return a path location.
- **New profiles**: size 132 and version 0x02000000; written at close when never updated.
- **Settings** are per process: system and default profiles, preferred CMM, devices, display profiles and gamma. The system profile must be a display profile.
- **Folders and searches**: the four domains, user first; one subfolder level and aliases; identifier sizes count the description's NUL.
- **Conversions**: rounding to nearest, clipping with `cmRangeOverFlow`, Rec. 601 grey weights, the Hunt–Pointer–Estévez matrix for von Kries, `cmUseDefaultChromaticAdaptation` meaning Bradford, a NULL Lab/Luv white meaning D50.
- **`CMGetCWInfo`**: one CMM, `'appl'`.
- **`CWMatchPixMap`**: the pixel formats above, colour tables matched for indexed maps, alpha kept.
- **Images and CMMs**: no plug-ins and no CMM bundles are loaded.

Made during the implementation:

- **The host's legacy ColorSync does nothing** (Phase 1). On this host (macOS 27.2, arm64) `ColorSyncLegacy.framework` still exports the `CM` and `CW` calls, but every one tried returns `resNotFound` (−192): `CMOpenProfile` of a buffer location holding a valid profile, of a path location naming `/System/Library/ColorSync/Profiles/sRGB Profile.icc` or `Generic Gray Profile.icc`, `CMNewProfile` with a temporary location and with NULL, `CMGetSystemProfile` (which leaves its result NULL) and `CMGetColorSyncVersion`, from a native arm64 test program. The current SDK's `ColorSyncDeprecated.h` declares only the types. So [Host mapping](#host-mapping)'s premise fails, and, as [Open questions](#open-questions-and-how-they-were-decided) foresaw, the calls are built on `ColorSyncProfile` and `ColorSyncTransform` instead. The runtime keeps each profile's ICC data itself (the header, and the tag table as a list of byte blocks with shared tags remembered), and makes a host `ColorSyncProfileRef` from those bytes only to verify a profile, to build colour worlds and to make link profiles. The functions the tables list as "Bridge to host" are therefore implemented in the runtime on that data, with the results the reference documents.
- **Profile references** (Phase 1). A guest `CMProfileRef` is the handle of an empty host `ColorSyncMutableProfileRef` that stands for the profile, so `CFRetain`, `CFRelease` and `CFGetTypeID` from the guest work on a ColorSync profile object; the data lives in the runtime record. `CMCloneProfileRef` and `CMCloseProfile` also retain and release it, so its CF count follows the CM count; the record goes at a CM count of 0.
- **Profile bytes** (Phase 1). A profile nobody has changed keeps the bytes it was read from, so `CMProfileCopyICCData`, `CMFlattenProfile`, `CMCopyProfile` and `CMUpdateProfile` hand out exactly those bytes. A changed one is written as its header (size updated), its tag table in tag order and each tag's data 4-byte aligned, shared tags staying shared; changing one of two shared tags gives it its own data. `CMSetProfileElementReference(prof, element, reference)` makes `reference` share `element`'s data. `CMSetPartialProfileElement` extends a tag that is too short. `CMGetProfileMD5` is the MD5 of the profile's bytes with the flags, rendering intent and profile ID fields zeroed (ICC.1:2010, 7.2.18). `CMValidateProfile` asks `ColorSyncProfileVerify` about the bytes.
- **Descriptions** (Phase 1) come from a `textDescriptionType` `'desc'` (ASCII, Unicode and Mac script parts) or a v4 `'mluc'` (its first record for the single-string calls, every record for the dictionary, keyed by language and country code such as `enUS`); `CMSetProfileDescriptions` writes a `textDescriptionType`, `CMSetProfileLocalizedStringDictionary` an `'mluc'`. A `textDescriptionType` read as a dictionary has the one key `enUS`.
- **Host defaults** (Phase 1). The host's system profile is the main display's (`ColorSyncProfileCreateWithDisplayID(CGMainDisplayID())`), or sRGB when there is none. The host's defaults by space are its generic RGB, CMYK, Lab and XYZ profiles; by use, display is the system profile, input generic RGB, output and proof generic CMYK. A host profile opens with a path location when ColorSync knows its file, else a temporary one. `CMGetDefaultProfileByUse` hands out the profile that was set, cloned.
- **The ColorSync version** (Phase 1) is 0x04600000, ColorSync 4.6, the version Mac OS X 10.6 shipped, in the profile-version layout; `CMGetCWInfo` and `CMIterateCMMInfo` report it with the CMM `'appl'` ("Apple CMM").
- **Folders** (Phase 1). `CMIterateColorSyncFolder` scans the four folders itself (the host's call is part of the stub layer, and it would read the real user's folder rather than `$HOME`'s); `dataVersion` is `cmProfileIterateDataVersion4` ("Only path based locations"), since every location it reports is a path; `makeAndModel` holds the header's manufacturer and model. The seed is a hash of the profiles' paths and modification times; a call given the current seed reports the count without calling the procedure. A search's filter procedure gets each candidate opened as a profile and closed after.
- **`CMMakeProfile`** (Phase 1) makes `"displayRGB"` profiles (a `phosphorSet` or the six phosphor coordinates, `targetWhite` as a CIE daylight white, `targetGamma` or the three channel gammas as `curv` tags, the colorants adapted to D50 with the Bradford transform) and `"displayID"` profiles (a copy of that display's profile). `"abstractLab"` is refused with `paramErr`: its `LabToLabProcPtr` would have to be called for every grid point.
- **Notifications** (Phase 1) such as `kCMPrefsChangedNotification` are posted to the process's local notification centre.
- **Test fix** (Phase 1). `colorsync_profiles.c` reset its spool log with `spool_log[0] = 0` before unflattening, which leaves the flatten's `"wc"` in the buffer, so the unflatten's log read `owcrc` whatever the implementation did. The test now clears the whole buffer; the expected `orc` is unchanged.
- **Colour worlds** (Phase 2) are `ColorSyncTransform`s; the guest's `CMWorldRef` is the transform's handle, with a runtime record of the source and destination data spaces. Each profile is a step: the first `DeviceToPCS`, the last `PCSToDevice`, an abstract profile `PCSToPCS`, a device link `DeviceToDevice`, and a device profile in the middle of a chain both `PCSToDevice` and `DeviceToPCS`; `NCWConcatColorWorld`'s `kUseAtoB`, `kUseBtoA` and `kUseBtoB` choose the step themselves. The rendering intent is the source profile's header intent (`CWConcatColorWorld`: the `keyIndex` profile's; `kUseProfileIntent`: each profile's own).
- **Matching** (Phase 2) converts through 32-bit floats. `CMColor` components are read by the data space: RGB, CMYK, grey and the other device spaces as 0–65535, Lab with the encoding of [Colour-space conversions](#colour-space-conversions), XYZ as 1.15 fixed. A colour is out of gamut when the unclamped float result for an RGB, CMYK or grey destination leaves 0–1 by more than 0.002 (the host's float conversion does not clamp); Lab and XYZ destinations are always in gamut. Gamut result bits are set or cleared, leftmost first.
- **Bitmap layouts** (Phase 2): 8-bit channels (the `cm8_8` to `cm64_8` packings and `cm32_8`), 16-bit channels (no packing, `cm32_16`, `cm48_16`, `cm64_16`), and 5-5-5 and 5-6-5 RGB. A 32-bit space without alpha has its pad byte first (`cmRGB32Space` is xRGB); `cmLittleEndianPacking` reverses the bytes of an 8-bit pixel or of each 16-bit value or word; `cmReverseChannelPacking` reverses the colour channels. The 10-bit packings give `cmInvalidColorSpace`. Alpha is copied, and kept when matching in place. The progress procedure is called at most 64 times with the rows left; `true` stops with `userCanceledErr`.
- **QuickDraw** (Phase 2). `CWMatchPixMap` and `CWCheckPixMap` read a 32-bit pixel map as ARGB, or BGRA when its `pixelFormat` is `'BGRA'`, and a 16-bit one as big-endian 5-5-5, or little-endian for `'L555'`. Both now live in the ColorSync module; quickdraw.md's two documented failures in `qd_color.c` are gone.
- **The rest of Phase 2.** `CWColorWorldGetProperty` keeps the value it copied alive until the world is disposed, so the guest can borrow it. `CWFillLookupTexture` writes RGBx entries with red varying fastest and x = 1. A float bitmap's strides count floats. `CMGetDeviceProfiles` reads the device table of Phase 4, which at first holds the active displays.
- **Conversions** (Phase 3) round halves up; a hue that rounds to 65536 wraps to 0. A Yxy colour with y = 0, and Luv with L* = 0 or v′ = 0, convert to black. `CMConvertXYZToXYZ` with equal white points copies the colours. The float bitmap conversions of Phase 2 use the same formulas.
- **The device table** (Phase 4). The host devices in it are the active displays: class `'mntr'`, ID the display's `CGDirectDisplayID` (ID 0 is the main display), with one profile, ID 1, the display's profile as a path location. ColorSync knows other host devices by UUID, which has no 32-bit `CMDeviceID`, so they are not listed. Profile arrays are kept as the guest gave them, 274 bytes an entry, name dictionaries included; `CMSetDeviceProfiles` replaces entries by profile ID in the device's current list; `CMGetDeviceFactoryProfiles` of a device that has no factory list reports its current one. `CMIterateDeviceProfiles` reports factory, custom or current profiles (custom ones in place of factory ones; `cmIterateAllDeviceProfiles` gives the same here). A class's default device is the one set, else the main display for displays, else its first registered device; with none, `cmDeviceNotRegistered`. `CMGetDeviceInfo` stores the device's name dictionary through the guest's `deviceName` pointer when it gives one.
- **Gamma by AVID** (Phase 4). `CMSetGammaByAVID` stores the table or formula as given; `CMGetGammaByAVID` returns it, or else the display's transfer table read with `CGGetDisplayTransferByTable`, as three channels of 256 two-byte entries.
- **PostScript** (Phase 4). The four `CMGetPS2…` calls return `cmMethodNotFound` (−175), with `preferredCMMnotfound` false: the host's legacy functions answer `resNotFound` like the rest of that layer, and `ColorSyncProfile` does not generate PostScript, so no CMM offers the method.
- **Named colours** (Phase 4) are read from the `'ncl2'` tag (ICC `namedColor2Type`): names are matched against the root names, without prefix and suffix; indexes count from 1; device coordinates past the four a `CMColor` holds are dropped. A profile without the tag gives `cmNamedColorNotFound`.

## Open questions and how they were decided

- **Bridge the host's legacy ColorSync or rebuild on `ColorSyncProfile`?** The legacy framework is still on the host with the same objects and CMM, and serves 87 of the 140 calls with only layout conversion; rebuilding would mean reimplementing element access, MD5, named colours and PostScript rendering. Decided: bridge it, and rebuild only the 53 calls the host lost. If a later host drops `ColorSyncLegacy`, Phase 1 and 2's bridged calls would have to move onto `ColorSyncProfile` and `ColorSyncTransform`.
- **Which grey weights?** The documents give none. Decided: Rec. 601 luma, the usual video weights.
- **What should settings do?** They are user preferences on the host. Decided: per process, so no program changes the user's colour setup.

## History

- Specification and tests: the commit that adds this file, written from the sources above and the tree at `d6754f0`.
- Implemented from this specification by a separate session that had only this document, the tests, the 10.6 and current SDK headers, Apple's ColorSync documentation and black-box runs of the host's public ColorSync, ColorSyncLegacy and CoreGraphics calls: Phase 1 `4ae67e3`, Phase 2 `f39fc6c`, Phase 3 `024e003` and Phase 4 in the commit that adds this line. The host's legacy layer turned out to answer every call with `resNotFound` (see Decisions), so the runtime keeps the ICC data and uses `ColorSyncProfile` and `ColorSyncTransform`. One test reset its log wrongly (see Decisions); no expected line changed. Nothing Apple ships was disassembled.
