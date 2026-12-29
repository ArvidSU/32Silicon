# Icon Utilities and Icon Services: specification

This specification covers icons: the Icon Utilities and Icon Services of `Icons.h` (HIServices), `IconsCore.h` (LaunchServices) and the data formats of `IconStorage.h` (OSServices). It covers icon resources (`'ICON'`, `'cicn'`, `'SICN'` and the icon families `'ICN#'`, `'icl8'`, `'ics#'` and the rest), icon suites and icon caches, icon families (`'icns'` data and files), drawing icons into QuickDraw ports and Core Graphics contexts with alignment and transforms, icon regions and hit testing, and `IconRef`s with their registry, reference counts, overrides, composites and variants.

The census of the 10.6 SDK found 50 functions of these headers that are 32-bit only and not provided. They cannot work without the `IconRef`s and icon families the host-exported functions make and take, so this document classifies 37 more:

- the 26 `Icons.h` and `IconsCore.h` functions that the host still exports and that nothing bridges (`AcquireIconRef`, `GetIconRef`, `PlotIconRefInContext` and the rest);
- the 6 icon UPP functions (`NewIconActionUPP`, `NewIconGetterUPP` and their `Dispose…` and `Invoke…` routines), macros in the header and exported by the stub and the host;
- 5 host-exported functions of the same headers that the census list omits but that work on the same data: `GetIconFamilyData`, `SetIconFamilyData`, `ReadIconFromFSRef`, `GetCustomIconsEnabled`, `SetCustomIconsEnabled`.

Each of the 87 is in one class: **behaviour** (in a phase), **documented failure** ([table](#documented-failures)), **trivial** ([table](#trivial)) or **bridge to host** (none: every function here takes runtime objects, guest handles or guest structures, so none can be passed to the host as it is).

The host-exported functions are reimplemented because the host's work on host `IconRef`s and host handles, and because the host's answers contradict the documentation in several places ([Conflicts with the host](#conflicts-with-the-host)). The runtime still uses the host for what it is good at: system, file and folder icons, and packing 32-bit icon data.

It follows the tier-2 process in [`docs/clean-room.md`](../clean-room.md). This document and the tests it names were written from allowed sources only, listed under [Sources](#sources).

## Rules for the implementation

- The rules of [`quickdraw.md`](quickdraw.md#rules-for-the-implementation) apply unchanged. Each phase is implemented on its own, with its tests renamed from `.expected.pending` to `.expected` in the commit that lands it; a test that covers several phases is renamed with its last phase.
- The phases build on the implemented specifications: ports, pixel maps, regions, `CopyBits`/`CopyDeepMask`, colour tables and the Color Manager of [`quickdraw.md`](quickdraw.md); handles, the Resource Manager and the UPP rule of [`carbon-core.md`](carbon-core.md), with the resource byte order of [`carbon-ui.md`](carbon-ui.md#resources); FSSpecs, FSRefs, Finder information and the desktop database of [`file-manager.md`](file-manager.md); components of [`quicktime.md`](quicktime.md) and [`carbon-core.md`](carbon-core.md#43-components); `HIShapeRef`s of [`carbon-controls.md`](carbon-controls.md).
- **No host state changes.** Nothing here registers icons with the host's Icon Services, changes custom-icon settings of real volumes, or writes Finder labels: registrations, overrides and settings are the process's own.

## What exists today

From the tree at `8b4a49c`:

- **No function of these headers is provided.** All 87 fail soft: `OSErr`/`OSStatus` results are `unimpErr` (-4), `Boolean` results false, pointers and handles NULL, `GetSuiteLabel` 0, and outputs are left untouched.
- **Callers inside the tree.**
  - The icon view of carbon-controls (`icon_draw` in `src/bridge/carbon_control_views.m`) draws `IconRef` content by calling the guest-visible `_PlotIconRefInContext` through `bridge_lookup`, and resource icon content (`kControlContentIconSuiteRes`, `…CIconRes`, `…ICONRes`) through `_PlotIconID` with `ctl_guest_call`, in non-compositing windows only. Bevel buttons, icon push buttons, image wells and round buttons draw only `CGImageRef` content (`draw_content`).
  - `ctl_content_retain`/`ctl_content_release` (`carbon_control_events.m`) retain and release `IconRef` content through `_AcquireIconRef` and `_ReleaseIconRef`.
  - Toolbar items and proxy icons (`carbon_drag_toolbar.m`) keep `IconRef`s with `retain_ref`/`release_ref`, which treat a value that is not an HIObject as a CF object ([amendment 2](#amendments-to-other-specifications)).
  - `GetComponentIconSuite` (`qt_components.c`) stores NULL for every valid component; component records keep the `'ICON'` handle of `RegisterComponent` but not a `'thng'` icon family ID.
  - The desktop database (`PBDTAddIcon`, `PBDTGetIcon`, `PBDTGetIconInfo` in `carbon_fsspec.c`) keeps per-process icons by creator, type and icon type ([`file-manager.md`](file-manager.md)).
- **Resources.** Icon resource handles stay big-endian ([`carbon-ui.md`](carbon-ui.md#resources)); `'icns'` too.

## Model

### Icon data

An icon member is one element of icon data: a type code, a size class, a depth and a fixed layout. Every icon type this document knows is in this table, in **slot order**, the order suites hold, families are written and `ForEachIconDo` visits.

| Slot | Type | Size class | Content | Bytes | Selector bit |
|---:|---|---|---|---:|---|
| 0 | `'ICN#'` | large, 32 × 32 | 1-bit image, then 1-bit mask | 256 | `kSelectorLarge1Bit` 0x1 |
| 1 | `'icl4'` | large | 4-bit indices | 512 | `kSelectorLarge4Bit` 0x2 |
| 2 | `'icl8'` | large | 8-bit indices | 1024 | `kSelectorLarge8Bit` 0x4 |
| 3 | `'il32'` | large | 32-bit RGB | 4096 | `kSelectorLarge32Bit` 0x8 |
| 4 | `'l8mk'` | large | 8-bit deep mask | 1024 | `kSelectorLarge8BitMask` 0x10 |
| 5 | `'ics#'` | small, 16 × 16 | 1-bit image, 1-bit mask | 64 | `kSelectorSmall1Bit` 0x100 |
| 6 | `'ics4'` | small | 4-bit | 128 | 0x200 |
| 7 | `'ics8'` | small | 8-bit | 256 | 0x400 |
| 8 | `'is32'` | small | 32-bit | 1024 | 0x800 |
| 9 | `'s8mk'` | small | deep mask | 256 | 0x1000 |
| 10 | `'icm#'` | mini, 16 wide × 12 high | 1-bit image, 1-bit mask | 48 | `kSelectorMini1Bit` 0x10000 |
| 11 | `'icm4'` | mini | 4-bit | 96 | 0x20000 |
| 12 | `'icm8'` | mini | 8-bit | 192 | 0x40000 |
| 13 | `'ich#'` | huge, 48 × 48 | 1-bit image, 1-bit mask | 576 | `kSelectorHuge1Bit` 0x1000000 |
| 14 | `'ich4'` | huge | 4-bit | 1152 | 0x2000000 |
| 15 | `'ich8'` | huge | 8-bit | 2304 | 0x4000000 |
| 16 | `'ih32'` | huge | 32-bit | 9216 | 0x8000000 |
| 17 | `'h8mk'` | huge | deep mask | 2304 | 0x10000000 |
| — | `'it32'`, `'t8mk'` | thumbnail, 128 × 128 | 32-bit, deep mask | 65536, 16384 | none |
| — | `'ic08'`, `'ic09'` | 256 × 256, 512 × 512 | ARGB image | see below | none |

- **Layouts** (Icons.r, IconStorage.h, Inside Macintosh: More Macintosh Toolbox ch. 5): rows top to bottom; 1-bit rows are width / 8 bytes with the leftmost pixel in the high bit, 1 meaning black in an image and "in the mask" in a mask; 4-bit pixels two to a byte, high nibble first, indices into the standard 4-bit table (`GetCTable(4)` of the QuickDraw emulation); 8-bit pixels one byte, indices into the standard 8-bit table (`GetCTable(8)`); 32-bit pixels four bytes A R G B with A unused; deep masks one byte per pixel, 0 transparent to 255 opaque ("256 different levels of transparency").
- **Other types.** `'ICON'` is a 128-byte 32 × 32 1-bit image without a mask ("Because it is always displayed on a white background … it doesn't need a mask"); `'SICN'` a list of 32-byte 16 × 16 1-bit images, the second one, when present, the first one's mask; `'cicn'` is described under [Colour icons](#colour-icons).
- **The ARGB types** `'ic04'`, `'ic05'`, `'ic06'` and `'ic07'` are virtual (IconStorage.h): non-premultiplied ARGB of 16, 32, 48 and 128 pixels square, "split into separate 24 bit RGB data and 8 bit mask for storage" as `'is32'`+`'s8mk'`, `'il32'`+`'l8mk'`, `'ih32'`+`'h8mk'` and `'it32'`+`'t8mk'`. `'ic08'` and `'ic09'` exist only as family elements: their data is decoded with ImageIO when it is an image file ImageIO reads (PNG, JPEG 2000), else read as raw non-premultiplied ARGB (262144 and 1048576 bytes), a decision.
- **Variants** (`'tile'`, `'over'`, `'drop'`, `'open'`, `'odrp'`) are family elements whose data is a whole `'icns'` family ([Variants](#overrides-composites-and-variants)).

### Icon families

An icon family (`IconFamilyHandle`) is a guest Memory Manager handle holding `'icns'` data, "always big-endian" (IconStorage.h): `resourceType` `'icns'` at 0, `resourceSize` (the total size) at 4, then elements, each `elementType` (4), `elementSize` (4, including these 8 bytes) and the data. The runtime reads and writes this layout itself.

- **Reading.** Elements are read from offset 8 while a whole element fits inside both `resourceSize` and the handle; an element smaller than 8 bytes ends the list. A family whose first four bytes are not `'icns'`, or whose `resourceSize` is below 8 or above the handle's size, is malformed: calls that read it return `paramErr` (a decision).
- **32-bit elements** (`'il32'`, `'is32'`, `'ih32'`, `'it32'`) may be packed in families ("The data will be compressed if needed"); the packing is not described by the sources. The runtime packs and unpacks them through the host: it builds a host family with the host's `NewHandle` holding the one element and calls the host's `SetIconFamilyData` (to pack raw data) or `GetIconFamilyData` (to unpack), then copies the bytes. Unpacked data is raw 4-byte pixels; the unused A byte is returned as 0xFF, a decision matching the host. An element whose data is already the raw size is taken as raw.
- **Writing.** `SetIconFamilyData` replaces an element of the same type in place (later elements move) or appends one at the end, and updates `resourceSize` and the handle size. A handle without a family in it, such as an empty one, begins a new family, as on macOS 27: Qt 4 begins its icons with `NewHandle(0)`. A call that fails leaves the handle as it was.

### Icon suites and caches

"IconSuiteRef and IconCacheRef should be an abstract types, but too much source code already relies on them being of type Handle" (Icons.h), so a suite is a guest handle; its layout is this runtime's, a decision (88 bytes, native byte order):

| Offset | Field |
|---:|---|
| 0 | signature: `'ISUT'` for a suite, `'ICCH'` for a cache |
| 4 | default label, 0 to 7 (`SInt16`) |
| 6 | cache alignment (`IconAlignmentType`, `kAlignNone` until `LoadIconCache`) |
| 8 | cache getter (`IconGetterUPP`, 0 in suites) |
| 12 | cache data pointer |
| 16 | the 18 slots of the [table](#icon-data) in slot order, each a `Handle` or NULL |

- A **valid suite** is a handle of at least 88 bytes with one of the signatures. Calls given another handle return `paramErr` (or false, or 0 for `GetSuiteLabel`). Every suite call accepts a cache ("you can pass a handle to an icon cache to any of the Icon Utilities routines that accept a handle to an icon suite").
- **Slots hold handles the suite does not own.** `AddIconToSuite` stores the handle it is given; `GetIconSuite` stores resource handles; `IconFamilyToIconSuite` stores new handles holding unpacked data. 32-bit and deep-mask slots hold raw data of the table's size.
- **Caches** call their getter for a slot that is empty when a call needs it ([Choosing a member](#choosing-a-member)), with the cache's data pointer, and keep a non-NULL result in the slot ("LoadIconCache adds the returned handle to the entry for that icon"). A NULL result is not remembered: the getter is asked again next time, a decision.

### Choosing a member

Every drawing, region and hit-testing call picks the member to use from the destination rectangle and, for drawing, the depth.

- **Size class.** With *w* and *h* the rectangle's width and height and *m* their maximum: *m* ≥ 512 gives 512, *m* ≥ 256 gives 256, *m* ≥ 128 the thumbnail, *m* ≥ 48 huge, *m* ≥ 32 large; otherwise *w* > 16 or *h* > 12 gives small ("greater than 16 pixels wide or 12 pixels high"), else mini. The classic rule (32 and above large, then small, then mini) is Inside Macintosh's; its example (100,100,116,116) is small. The classes above large are a decision for data only families have: suites, caches and the Method calls know only the four classes of the slot table (mini, small, large, huge), so their size order and their getters never involve the thumbnail, 256 or 512 classes; `IconRef`s made from families use all seven.
- **Size order.** The preferred class, then the larger classes from the nearest up, then the smaller ones from the nearest down (so a suite without small members draws its large icon shrunk, as Listing 5-3 does: "regardless of the size of the destination rectangle"), a decision.
- **Depth order within a class**, by the depth *d* of the current port's pixel map (32 when there is no current port): *d* ≥ 16: 32-bit, 8-bit, 4-bit, 1-bit; *d* = 8: 8-bit, 32-bit, 4-bit, 1-bit ("If you provide 32-bit icon data, you should also provide an 8-bit version"); *d* = 4: 4-bit, 1-bit ("If you don't provide 4-bit icon data, Icon Services will use black-and-white icon data instead"); *d* ≤ 2: 1-bit. The 256 and 512 classes have only ARGB data, which counts as 32-bit.
- **Masks.** A 32-bit member uses its class's deep mask, else its 1-bit mask; 1-, 4- and 8-bit members use the class's 1-bit mask (a 1-bit member is its own). A member without a mask is skipped ("an icon suite should always include a black-and-white icon and icon mask").
- **The search** tries each data type in this order, size by size; the first one with data and a mask is the member. Absent slots of a cache are asked of its getter in this order, the data type first and then, when it has data, its mask type; the Method calls ask their getter the same way but keep nothing. No usable member gives `noMaskFoundErr` (-1000) and draws nothing.
- **Regions and hit tests** use only masks and ignore depth: the 1-bit mask of the class (Icon Services "uses the icon's black-and-white mask … even if you provide a deep mask"), else its deep mask taken as in the mask where it is 128 or more, with the same size order.

### Drawing

The icon renderer turns the member into an image of the destination rectangle and composites it.

1. **Source.** The member's pixels become RGB colours: 1-bit black and white, 4- and 8-bit through their standard tables, 32-bit as stored. The mask gives each pixel an opacity: 1-bit 0 or 1, deep *a*/255.
2. **Stretching.** Image and mask are scaled to the rectangle's size ("expands or shrinks the icon to fit"), independently in each direction, as `CopyBits` scales ([`quickdraw.md`](quickdraw.md#phase-2-regions-bit-copying-scrolling-ports-and-clipping)): enlarging takes the source pixel under each destination pixel's centre, reducing averages (a 1-bit mask keeps a pixel when at least half of its source pixels are in the mask).
3. **Alignment.** "After stretching or shrinking the icon, the PlotIconID function aligns the icon …, moving the icon so that the edges of its mask align with the specified side or direction": with the stretched mask's bounding box *B* inside the rectangle *R*, `kAlignLeft` (8) moves the image so *B*'s left is *R*'s left, `kAlignRight` (0x0C) so *B*'s right is *R*'s right, `kAlignHorizontalCenter` (4) to *B*.left = *R*.left + ⌊(*R* width − *B* width) / 2⌋; `kAlignTop` (2), `kAlignBottom` (3) and `kAlignVerticalCenter` (1) do the same vertically; the combinations combine; `kAlignNone` (0) moves nothing. An empty mask moves nothing.
4. **Transforms** (`IconTransformType`) change the colours in this order, with components as 16-bit values *c* (decisions for "in a manner analogous to certain Finder states"; they agree with the host's own rendering of selected and disabled icons):
   - **label** 1–7 (`kTransformLabel1` … `7`, bits 8–11), else the suite's default label: with *L* the label's colour (`GetLabel`), a 1-bit member's black pixels become *L* and its white ones stay white; a 4-, 8- or 32-bit member's components become *c* × *L* / 65535 ("color the icon using the Finder label colors");
   - **open** (3): every pixel inside the mask becomes black where (*h* + *v*) is even and white where it is odd, *h* and *v* the destination pixel's local coordinates (QuickDraw's gray pattern);
   - **disabled** (1) and **offline** (2): *c* becomes (*c* + 65535) / 2, halfway to white;
   - **selected** (0x4000, with any of the above): *c* becomes *c* / 2.
5. **Compositing into the current port.** Each pixel *p* of the rectangle with opacity α (0 to 255) and colour *s* changes the destination *d* to (*s*·α + *d*·(255 − α) + 127) / 255 per 8-bit component on 32-bit pixel maps, the same on the stored precision of 16-bit ones, and for indexed pixel maps blends in RGB and stores `Color2Index` of the result; α 255 stores *s*, α 0 leaves *d*. Drawing is clipped as `CopyDeepMask` into the current port is (the pixel map's bounds ∩ clipRgn ∩ visRgn), goes through no bottleneck and is not recorded in pictures ("calls to PlotCIcon are not recorded as pictures" is documented for `PlotCIcon`; the rest is a decision). The port's foreground and background colours are not used, except by `PlotIcon` and `PlotCIcon`. The results draw into window ports' guest-memory back buffers like any QuickDraw drawing.
6. **Into a Core Graphics context** (`PlotIconRefInContext` and the controls' icon content, [amendment 3](#amendments-to-other-specifications)): steps 1–4 make an ARGB image of the rectangle's size rounded to whole points, drawn with `CGContextDrawImage` into the rectangle so the icon is upright on the device: its top row at the rectangle's minimum *y* when the context's transform flips *y* (HIView drawing contexts), at its maximum *y* otherwise. `kPlotIconRefNoImage` draws the mask in black with the mask's opacity; `kPlotIconRefNoMask` draws the image's colours opaque over the whole stretched image.

### Regions and hit testing

The chosen mask, stretched and aligned as when drawing, is a set of pixels of the rectangle.

- **Regions** (`IconSuiteToRgn`, `IconIDToRgn`, `IconMethodToRgn`, `IconRefToRgn`) set the region to those pixels (as `BitMapToRegion` would), in the coordinates of the rectangle. Without a mask the region is set empty and the result is `noMaskFoundErr` (`resNotFound` for an ID with no member), a decision.
- **Points** (`PtIn…`): a QuickDraw point (*v*, *h*) names the pixel below and to its right ([`quickdraw.md`](quickdraw.md#coordinates-and-the-pen)); the result is whether that pixel is in the mask. **Rectangles** (`RectIn…`) intersect when any pixel of the test rectangle is in the mask.
- **Core Graphics** (`IconRefContainsCGPoint`, `IconRefIntersectsCGRect`, `IconRefToHIShape`): the rectangle's origin is its minimum corner. `IconRefContainsCGPoint` puts the icon's top row at the rectangle's maximum *y* (Quartz coordinates, as the host does), and `IconRefIntersectsCGRect` and `IconRefToHIShape` put it at the minimum *y* (HIView coordinates, as the host does; confirmed for the rectangle test while implementing), a decision ([Open questions](#open-questions-and-how-they-were-decided)). A point lies in the pixel column ⌊*x* − origin.*x*⌋ and row *h* − 1 − ⌊*y* − origin.*y*⌋ for the point test (rows from ⌊*y* − origin.*y*⌋ for the rectangle test and the shape), where *h* is the stretched height; a rectangle meets the pixels it overlaps; the mask is stretched to the rectangle's size rounded to whole points. `IconRefToHIShape` returns a new host `HIShapeRef` (through the CF mapping) of the mask's pixels, NULL without a mask.

### Colour icons

`GetCIcon(id)` reads `'cicn'` resource `id` from the current resource chain (big-endian, IM: Imaging With QuickDraw, "The Color Icon Resource", and the Icons.r template): a `PixMap` (50 bytes), the mask `BitMap` (14), the 1-bit `BitMap` (14), a 4-byte handle placeholder, the mask data (mask rowBytes × height), the bitmap data (bitmap rowBytes × height; none when that rowBytes is 0), a colour table (`ctSeed`, `ctFlags`, `ctSize`, then `ctSize` + 1 `ColorSpec`s) and the pixel data (pixel map rowBytes & 0x3FFF × height), *height* being the pixel map's bounds height. It returns a new handle to a native-order `CIcon` of `sizeof(CIcon)` − 2 + the mask and bitmap data bytes, a decision from the record's layout ("iconMaskData: An array containing the icon's mask data followed by the icon's bitmap data"):

- `iconPMap` from the resource, with `pmTable` a new native `CTabHandle` of the resource's table, `baseAddr` NULL and the [`quickdraw.md`](quickdraw.md#guest-visible-structures) pixel format for its depth;
- `iconMask` and `iconBMap` from the resource, their `baseAddr`s pointing into `iconMaskData` (valid while the handle does not move; the drawing calls set them again first);
- `iconData` a new handle holding the pixel data;
- a missing or truncated resource gives NULL (`ResError` `resNotFound` for a missing one).

`DisposeCIcon(h)` disposes of `iconData`, `pmTable` and `h` ("disposes of any structure allocated by GetCIcon"). NULL does nothing.

### IconRefs

**Records.** A guest `IconRef` is an opaque handle (`handle_for_opaque`, the 0xF0000000 range) to a runtime record, like the other opaque references of [`carbon-ui.md`](carbon-ui.md#objects-and-references); it is not a CF object and not a host `IconRef` ("IconRefs are 32-bit values identifying cached icon data. IconRef 0 is invalid"). A record has:

- an owner count ([Counts](#counts-and-validity));
- an **image**: icon family data (a copy, in the record), or a host `IconRef` held with one host reference (host-backed records: system, file, folder and type icons);
- optionally a registration key (creator, type), an override (another record, referenced), the two parts of a composite (referenced), and variant records it owns.

**Identity.** The same source gives the same `IconRef` while it lives ("Two or more files that have the same file type and creator and do not provide custom icons will use the same IconRef"): one record per registered (creator, type) pair, per desktop-database (creator, type) pair and per host `IconRef` value. `GetIconRefFromIconFamilyPtr`, `CompositeIconRef` and `RegisterIconRefFromIconFile(kSystemIconsCreator, 0, …)` always make new records.

#### Counts and validity

- A new record's count is 1; every call that returns an `IconRef` to the caller adds 1 to an existing one ("This routine increments the reference count of the returned IconRef. Call ReleaseIconRef() when you're done with it"); `AcquireIconRef` adds 1, `ReleaseIconRef` subtracts 1, `GetIconRefOwners` reports the count.
- **The registry holds one reference** to each registered record, so a registered icon outlives its callers and keeps "at least one owner" ("Other clients will be able to access it using the (creator, iconType) pair"); `RegisterIconRefFromIconFamily` on a new pair therefore leaves the count at 2, a decision. Composites hold one on each part, overrides one on the override.
- At count 0 the record is destroyed: its host reference, override, composite parts and variants are released, and its handle stops naming anything. "Any subsequent attempt to use the IconRef returns a result code of -2580 (invalidIconRefErr)": calls given NULL, a destroyed `IconRef` or any other value return `invalidIconRefErr` (-2580), false or NULL. `IsValidIconRef` is true only for live records.
- The getters `GetIconRefVariant` and `IsIconRefComposite` return `IconRef`s without adding a reference, a decision (the header does not ask callers to release them).

#### Sources

- **`GetIconRef(vRefNum, creator, type, &ref)`** ("an icon in the desktop database or … a registered icon"): the registered record of (creator, type); else the desktop-database record of (creator, type) when the process's desktop database ([`file-manager.md`](file-manager.md)) holds icons for that pair, made from its `'ICN#'`, `'icl4'`, `'icl8'`, `'ics#'`, `'ics4'` and `'ics8'` entries; else the host-backed record of the host's `GetIconRef(kOnSystemDisk, creator, type)` (the system icons of `kSystemIconsCreator`, application and document icons Launch Services knows, the generic document icon for the rest). `vRefNum` is a hint and is ignored.
- **`GetIconRefFromTypeInfo(creator, type, extension, mime, flags, &ref)`**: with neither extension nor MIME type, `GetIconRef(kOnSystemDisk, creator, type)` when both codes are non-zero ("equivalent to GetIconRef"), and the generic document icon `GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericDocumentIcon)` when all are 0 ("Returns generic document icon in case if all parameters are zeroes"); otherwise the host's `GetIconRefFromTypeInfo` with the strings mapped, host-backed.
- **Files.** `GetIconRefFromFile(spec, &ref, &label)` and `GetIconRefFromFileInfo(fsref, …, &ref, &label)` find the item through the File Manager emulation (`fnfErr` when it does not exist; the name and catalog information arguments are ignored and read again). A file without a custom icon (`kHasCustomIcon` clear in its Finder flags, or custom icons disabled on the volume) whose creator and type have a registered or desktop-database record gets that record; every other file, folder or volume gets the host-backed record of the host's `GetIconRefFromFileInfo` on the item's host `FSRef`. `label` (when not NULL) is the Finder label, bits 1–3 of the Finder flags (`kColor` 0x000E).
- **`GetIconRefFromFolder(vRefNum, parentID, folderID, attributes, access, &ref)`**: the folder named by `folderID` on the emulated volume (`dirNFErr` when there is none; `parentID` is not needed and is ignored), then the host's `GetIconRefFromFolder` with the host volume and node IDs of the same folder and the given attributes and access privileges, host-backed.
- **`GetIconRefFromIconFamilyPtr(ptr, size, &ref)`**: a new unregistered record with a copy of the family; `size` below 8, a header that is not `'icns'` or a `resourceSize` above `size` give `paramErr`.
- **`GetIconRefFromComponent(component, &ref)`**: for a guest-registered component whose extended `'thng'` resource has a non-zero `componentIconFamily` (Components.h `ExtComponentResource`, at offset 52), the family of that resource ID read from the component's resource file as `RegisterIconRefFromResource` reads one; for other valid components (built-in and host audio components, and `'thng'` resources without a family) the generic component icon `GetIconRef(kOnSystemDisk, kSystemIconsCreator, kGenericComponentIcon)`; an invalid component `invalidComponentID` (-3000), decisions.

#### The registry

- **`RegisterIconRefFromIconFamily(creator, type, family, &ref)`**: a pair already registered returns its record ("the previously registered IconRef is returned", IconsCore.h for `RegisterIconRefFromIconFile`, applied to every registration call, a decision); the new data is ignored. Otherwise a new record with a copy of the family ("The iconFamily data is copied"), held by the registry and returned with count 2. A NULL or malformed family is `paramErr`. Lower-case creators are accepted ("reserved for the system" is advice).
- **`RegisterIconRefFromResource(creator, type, spec, resID, &ref)`**: `resID` 0 is `paramErr` ("This value must be non-zero"). The file's resource fork is used through the Resource Manager emulation, opened read-only for the call when it is not already open (a file the process has open stays open); the `'icns'` resource `resID` is the family ("Icon Services searches 'icns' resources before searching other icon resources"), else a family made of the classic resources of that ID (`'ICN#'`, `'icl4'`, `'icl8'`, `'ics#'`, `'ics4'`, `'ics8'`, `'icm#'`, `'icm4'`, `'icm8'`); neither is `noSuchIconErr` (-2581), a missing file `fnfErr`. Then as `RegisterIconRefFromIconFamily`.
- **`RegisterIconRefFromIconFile(creator, type, spec, &ref)`** and **`RegisterIconRefFromFSRef`**: the file read as `ReadIconFile` does, then registered. With `kSystemIconsCreator` and type 0 "a new IconRef is always returned", unregistered, count 1.
- **`UnregisterIconRef(creator, type)`** removes the pair from the registry at once and drops the registry's reference, so the record goes with its last user ("If some clients are using this iconRef, then the IconRef will be removed when the last user calls ReleaseIconRef"); an unknown pair is `noErr`, a decision matching the host.
- **`UpdateIconRef(ref)`**: a desktop-database record reads the desktop database again; a host-backed record drops its derived data so the host is asked again; registered and data records are unchanged ("This routine does nothing if the IconRef is a registered icon"); `noErr`.

#### Overrides, composites and variants

- **`OverrideIconRef(old, new)`** makes `old` show `new`'s image (as `new` shows it then, its override and composite included) and references `new`; a later override replaces the earlier one; `RemoveIconRefOverride(old)` restores the original and releases the override (`noErr` without one). **`OverrideIconRefFromResource(ref, spec, resID)`** overrides with an unregistered record made from the resource as `RegisterIconRefFromResource` reads it.
- **`CompositeIconRef(background, foreground, &composite)`** makes a new record (count 1) referencing both: its image is the background with the foreground composited over it by opacity, its mask the union of theirs ("Superimposes an IconRef on top of another one"). **`IsIconRefComposite(ref, &background, &foreground)`** returns the parts of a composite, and for any other valid `IconRef` stores 0 in both and returns `noErr` ("If it isn't a composite, backgroundIconRef and foreGroundIconRef will be 0").
- <a id="variants"></a>**`GetIconRefVariant(ref, variant, &transform)`**: when the record's family has an element of type `variant` holding a family, the result is the variant's record (made once per record and variant, owned by the record) and the transform `kTransformNone`; otherwise `ref` itself with the transform: `'open'` `kTransformOpen`, `'odrp'` `kTransformSelectedOpen`, `'drop'` `kTransformSelected`, `'over'` and `'tile'` `kTransformNone`, decisions ("returns an icon ref (which may be the same as the input icon ref) and a transformation which should be used with PlotIconRef()"). Host-backed records ask the host's `GetIconRefVariant`; a different host result becomes a variant record. An invalid `ref` gives NULL with the transform untouched.

#### Data, drawing and hit testing of IconRefs

- **Data records** behave as the suite made from their family (as `IconFamilyToIconSuite` with `kSelectorAllAvailableData` makes it): `PlotIconRef` is `PlotIconSuite` ("This function is similar to the Icon Utilities function PlotIconSuite"), `PtInIconRef`, `RectInIconRef` and `IconRefToRgn` are the suite calls, and `PlotIconRefInContext` and the Core Graphics calls use the same member and mask. Overrides and composites are resolved first. `IconServicesUsageFlags` are reserved and ignored.
- **Host-backed records** are drawn by the host: `PlotIconRefInContext` calls the host's `PlotIconRefInContext` with the record's host `IconRef` and the context (mapped), rectangle, alignment, transform, label colour and flags; `PlotIconRef` has the host draw into a 32-bit offscreen of the rectangle's size, upright, and composites it by its alpha as above. Their black-and-white mask is that rendering's alpha at 128 or more (drawn with `kPlotIconRefNoImage`), at the rectangle's size.
- **Labels in `PlotIconRefInContext`**: `inLabelColor`, when not NULL, is the colour of the transform's label; NULL uses `GetLabel`'s.
- **`IsDataAvailableInIconRef(kind, ref)`**: data records, whether the family has an element of that type (an ARGB type when both its parts are present); host-backed records, the host's answer. **`GetIconSizesFromIconRef(input, &output, flags, ref)`**: `input` ∩ the selector bits of the elements present (host-backed: of the derivable types below), `noErr`.
- **`IconRefToIconFamily(ref, which, &family)`**: a new family of the elements whose selector bits are in `which`, in slot order (thumbnail elements only with `kSelectorAllAvailableData`). Host-backed records derive classic elements from host renderings at 16, 32 and 48 points: 32-bit data the rendering's unpremultiplied colours (packed as above), deep masks its alpha, 1-bit masks alpha ≥ 128, 1-bit images the masked pixels whose luminance (0.30 R + 0.59 G + 0.11 B) is below one half, 8- and 4-bit data `Color2Index` of the masked pixels in the standard tables (index 0, white, elsewhere); mini types are not derived, decisions. Nothing selected gives `noErr` and NULL ("Icon Services returns NULL if no appropriate icon data is found").
- **`IsIconRefMaskEmpty(ref)`**: true when no class of the record has a mask with a pixel in it (host-backed: the 32-point rendering has no alpha ≥ 128).

### Labels

`GetLabel(n, &colour, name)` answers for *n* 1 to 7 ("An integer from 1 to 7"; others `paramErr`) with the host's Finder labels: entry *n* of `NSWorkspace`'s `fileLabels` and `fileLabelColors`, whose indices are the label numbers. The colour's device RGB components become 16-bit (× 65535, rounded); the name is converted to Mac Roman (characters that do not convert become `?`, at most 255 bytes). The host's labels are read on each call and never changed.

### Errors

- NULL output pointers and NULL handles where a handle is needed are `paramErr` (-50).
- `noMaskFoundErr` (-1000) when no member can be used; `resNotFound` (-192) when a resource ID names no member at all; `invalidIconRefErr` (-2580) for invalid `IconRef`s; `noSuchIconErr` (-2581) for a resource that holds no icon; `noIconDataAvailableErr` (-2582) for a file that is not an icon family; `memFullErr` when memory runs out.
- Failing calls leave their outputs untouched except where a call's entry says otherwise.

## Phases

### Phase 1: icon resources, suites and the renderer

**Behaviour** (23): `GetIcon`, `PlotIcon`, `GetCIcon`, `PlotCIcon`, `DisposeCIcon`, `PlotIconHandle`, `PlotCIconHandle`, `PlotSICNHandle`, `NewIconSuite`, `AddIconToSuite`, `GetIconFromSuite`, `ForEachIconDo`, `GetIconSuite`, `DisposeIconSuite`, `PlotIconSuite`, `PlotIconID`, `GetLabel`, `IconSuiteToRgn`, `IconIDToRgn`, `PtInIconSuite`, `PtInIconID`, `RectInIconSuite`, `RectInIconID`.
**Trivial** (8): `GetSuiteLabel`, `SetSuiteLabel`, `NewIconActionUPP`, `NewIconGetterUPP`, `DisposeIconActionUPP`, `DisposeIconGetterUPP`, `InvokeIconActionUPP`, `InvokeIconGetterUPP` (see [Trivial](#trivial)).

[Icon data](#icon-data), [Icon suites and caches](#icon-suites-and-caches) without caches, [Choosing a member](#choosing-a-member), [Drawing](#drawing) into ports, [Regions and hit testing](#regions-and-hit-testing), [Colour icons](#colour-icons) and [Labels](#labels).

- **`GetIcon(id)`** returns `GetResource('ICON', id)` from the current resource chain, NULL when missing ("If GetIcon can't find the resource, it returns NIL"). The caller releases it with `ReleaseResource`.
- **`PlotIcon(rect, h)`** is `CopyBits` from a `BitMap` over the 128 bytes (rowBytes 4, bounds (0, 0, 32, 32)) to the current port's `GetPortBitMapForCopyBits`, `srcCopy`, no mask ("uses the QuickDraw procedure CopyBits with the srcCopy transfer mode"): it colorizes with the port's colours, goes through the `bitsProc` and is recorded in pictures. NULL, or a handle under 128 bytes, does nothing.
- **`PlotIconHandle(rect, align, transform, h)`** ("an icon of resource type 'ICON' or 'ICN#'") draws a 32 × 32 1-bit member with the renderer: a handle of 256 bytes or more is an `'ICN#'` (image and mask); one of 128 to 255 bytes an `'ICON'` whose mask is the whole square, a decision; a shorter one is `noMaskFoundErr`; NULL is `paramErr`.
- **`PlotSICNHandle(rect, align, transform, h)`**: a 16 × 16 member, the first image with the second as its mask when the handle holds 64 bytes or more ("with two members, the second of which is a mask for the first"), else with a full mask; under 32 bytes `noMaskFoundErr`; NULL `paramErr`.
- **`PlotCIcon(rect, h)`**: the source is `iconPMap` over `*iconData` (`iconBMap` instead when the current port's depth is 1 or 2 and its rowBytes is not 0, "unless the rowBytes field of IconBMap contains 0"), the source rectangle its bounds ("uses the bounds field of iconPMap as the source rectangle"), stretched to `rect`, masked by `iconMask` ("Only pixels with 1s in corresponding positions in the iconMask field are drawn"), colorized with the port's colours as `srcCopy` does (*d* = *f*·(1 − *s*) + *b*·*s*, Imaging With QuickDraw Table 4-1, since `PlotCIconHandle` is the one that "doesn't honor the current foreground and background colors"), remapped to the port's depth, clipped like `CopyDeepMask` and not recorded. NULL does nothing.
- **`PlotCIconHandle(rect, align, transform, h)`**: the renderer with the same source and mask as a member of the icon's own size and depth, with alignment and transforms, without colorizing; NULL `paramErr`.
- **Suites.**
  - `NewIconSuite(&suite)` makes an empty suite, label 0 ("sets the default label for the suite to none"); NULL output `paramErr`.
  - `AddIconToSuite(data, suite, type)` stores `data` in `type`'s slot, replacing "the handle to the old data without disposing of it"; NULL `data` empties the slot ("pass a NIL handle to the AddIconToSuite function to delete the corresponding entry"); a type outside the table is `paramErr` ("No such type in icon family").
  - `GetIconFromSuite(&data, suite, type)` returns the slot's handle; an empty slot or unknown type gives NULL and `paramErr` ("Requested type not present in suite"). Caches do not call their getter here.
  - `GetIconSuite(&suite, id, selector)` makes a suite holding `GetResource(type, id)` for each type whose selector bit is set and whose resource exists (unloaded handles while `SetResLoad(false)` is in effect: "the suite is filled with unloaded resource handles"; the drawing calls load them first); an ID with no resources gives an empty suite and `noErr`. `kSelectorAllAvailableData` asks for all 18 types.
  - `ForEachIconDo(suite, selector, action, data)` calls `action(type, &slot, data)` for each non-empty slot whose selector bit is set, in slot order; `&slot` is the slot inside the suite handle, so the action may replace the handle (`VAR theIcon: Handle`). It returns the first non-zero result at once ("ForEachIconDo immediately returns"), else `noErr`.
  - `DisposeIconSuite(suite, disposeData)` disposes of the suite handle and, when `disposeData` is true, of every slot handle that is not a resource handle (the resource bit of `HGetState`): resource handles are never disposed ("does not release the memory of any icons explicitly associated with an open resource fork"). It works on caches too; NULL or a handle that is not a suite is `paramErr`.
- **`PlotIconSuite(rect, align, transform, suite)`** draws the [chosen member](#choosing-a-member); a cache uses its stored alignment when `align` is `kAlignNone` ([Phase 2](#phase-2-icon-families-caches-methods-and-files)).
- **`PlotIconID(rect, align, transform, id)`** is `PlotIconSuite` of a suite of the family's resources (`GetIconSuite` with all types, disposed afterwards); `resNotFound` when no member exists ("resNotFound -192 Resource not found"), `noMaskFoundErr` when none is usable. `IconIDToRgn`, `PtInIconID` and `RectInIconID` read the family the same way (`resNotFound`, region empty, or false).
- **`IconSuiteToRgn(rgn, rect, align, suite)`**, **`PtInIconSuite(pt, rect, align, suite)`** and **`RectInIconSuite(test, rect, align, suite)`** follow [Regions and hit testing](#regions-and-hit-testing). A NULL region is `paramErr`.
- **How this fits the existing code.** The icon view's `_PlotIconID` path draws once these exist; [amendment 3](#amendments-to-other-specifications) extends it to compositing windows.

### Phase 2: icon families, caches, methods and files

**Behaviour** (13): `SetIconFamilyData`, `GetIconFamilyData`, `IconFamilyToIconSuite`, `IconSuiteToIconFamily`, `ReadIconFile`, `WriteIconFile`, `ReadIconFromFSRef`, `MakeIconCache`, `LoadIconCache`, `PlotIconMethod`, `IconMethodToRgn`, `PtInIconMethod`, `RectInIconMethod`.
**Trivial** (4): `GetIconCacheData`, `SetIconCacheData`, `GetIconCacheProc`, `SetIconCacheProc` (see [Trivial](#trivial)).

[Icon families](#icon-families), caches and the Method calls.

- **`SetIconFamilyData(family, type, h)`** copies `h`'s data into the element of `type` ("The data is copied"): a type of the [table](#icon-data), a variant type, `'ic08'`, `'ic09'` or `'PICT'` (stored as an element, "The type can be one of the icon type, or 'PICT'"); 32-bit data is packed; an ARGB type (`'ic04'`–`'ic07'`) of the right size stores its two parts, the RGB part packed and the alpha as the deep mask. A size that does not match a fixed-size type is `paramErr`; NULL arguments `paramErr`.
- **`GetIconFamilyData(family, type, h)`** resizes `h` to the element's data and copies it, 32-bit data unpacked ("The data will be returned uncompressed"), an ARGB type assembled from its two parts (A from the deep mask, an absent mask giving 0xFF); without such data `h` becomes 0 bytes and the result is `noErr` ("If no data of the requested type is present, the handle size will be set to 0").
- **`IconFamilyToIconSuite(family, which, &suite)`** makes a new suite with a new handle per selected element present (raw data); none present gives `noErr` and NULL. **`IconSuiteToIconFamily(suite, which, &family)`** makes a new family of the selected non-empty slots (32-bit packed), in slot order; a cache's getter is not called; none gives `noErr` and NULL.
- **Files.** `ReadIconFile(spec, &family)` and `ReadIconFromFSRef(ref, &family)` read the file's data fork into a new handle stored in `*family` (the previous value is not used, a decision); the data must begin with `'icns'` and a `resourceSize` from 8 to the file's length, else `noIconDataAvailableErr` (-2582); only `resourceSize` bytes are kept. A missing file is `fnfErr`. `WriteIconFile(family, spec)` writes the family's `resourceSize` bytes as the file's data fork, creating the file (type `'icns'`, creator `'????'`, a decision) or truncating it.
- **`MakeIconCache(&cache, getter, data)`** makes an empty cache ("associates the icon getter function and the value specified … with the new icon cache"). **`LoadIconCache(rect, align, transform, cache)`** runs the [search](#choosing-a-member) for `rect` and the current port's depth, asking the getter for absent slots, stores `align` in the cache, and returns `noErr` or `noMaskFoundErr` ("uses the same criteria as PlotIconSuite to select the icon to load"); a later `PlotIconSuite` with `kAlignNone` uses that alignment ("PlotIconSuite draws the icon using the alignment that you originally specified to LoadIconCache").
- **The Method calls.** `PlotIconMethod(rect, align, transform, getter, data)` draws the member the search finds by asking `getter(type, data)`; the handles it gets are the caller's and are not kept. `IconMethodToRgn`, `PtInIconMethod` and `RectInIconMethod` ask only for the 1-bit types of the size order ("an icon of icon type 'ICN#' or 'ics#'"); a returned handle of exactly half that type's size (an `'ICON'`, `'ics'` or `'icm'` image without its mask) gets a mask generated with `CalcMask` of its image ("attempts to generate a mask from the returned data"), other sizes are skipped.

### Phase 3: IconRefs

**Behaviour** (37): `AcquireIconRef`, `ReleaseIconRef`, `GetIconRefOwners`, `IsValidIconRef`, `GetIconRef`, `GetIconRefFromFile`, `GetIconRefFromFileInfo`, `GetIconRefFromFolder`, `GetIconRefFromTypeInfo`, `GetIconRefFromIconFamilyPtr`, `GetIconRefFromComponent`, `RegisterIconRefFromIconFamily`, `RegisterIconRefFromResource`, `RegisterIconRefFromIconFile`, `RegisterIconRefFromFSRef`, `UnregisterIconRef`, `UpdateIconRef`, `OverrideIconRef`, `OverrideIconRefFromResource`, `RemoveIconRefOverride`, `CompositeIconRef`, `IsIconRefComposite`, `GetIconRefVariant`, `IsDataAvailableInIconRef`, `GetIconSizesFromIconRef`, `IconRefToIconFamily`, `IsIconRefMaskEmpty`, `PlotIconRef`, `PlotIconRefInContext`, `PtInIconRef`, `RectInIconRef`, `IconRefToRgn`, `IconRefContainsCGPoint`, `IconRefIntersectsCGRect`, `IconRefToHIShape`, `SetCustomIconsEnabled`, `GetCustomIconsEnabled`.
**Documented failure** (2): `FlushIconRefs`, `FlushIconRefsByVolume` (see [Documented failures](#documented-failures)).

[IconRefs](#iconrefs). Prerequisites: the File Manager emulation's FSSpec and FSRef mapping and Finder information, the desktop database, the Resource Manager's `FSpOpenResFile`, the component records (with the `componentIconFamily` addition of [amendment 4](#amendments-to-other-specifications)) and the CF mapping for contexts and shapes.

- **`GetIconRefOwners(ref, &owners)`** stores the count (`paramErr` for a NULL `owners`).
- **Custom icons.** `GetCustomIconsEnabled(vRefNum, &enabled)` and `SetCustomIconsEnabled(vRefNum, enable)` keep a per-process flag for the emulated volume (−100, and `kOnSystemDisk`), true at first; "the setting remains in effect only as long as the specified volume remains mounted during the current session", so it is never stored. Other volume numbers are `nsvErr` (-35). While it is false the file calls ignore custom icons.
- **How this fits the existing code.** `ctl_content_retain`/`ctl_content_release` keep working, since they call these functions through the guest; toolbar and proxy icons need [amendment 2](#amendments-to-other-specifications).

## Documented failures

Each returns exactly what the table says and changes nothing else.

| Function | Phase | Result |
|---|---|---|
| `FlushIconRefs(creator, type)` | 3 | `noErr`: "This function does nothing in Mac OS X." |
| `FlushIconRefsByVolume(vRefNum)` | 3 | `noErr`: "This function does nothing in Mac OS X." |

That is 2 functions, both 32-bit only.

## Trivial

One line each. Phase in brackets. UPPs follow the UPP rule of [`carbon-core.md`](carbon-core.md#model): `New…` returns the routine, `Dispose…` does nothing, `Invoke…` calls the routine with the arguments before the UPP and returns its result.

| Function | Behaviour |
|---|---|
| `NewIconActionUPP`, `NewIconGetterUPP`, `DisposeIconActionUPP`, `DisposeIconGetterUPP`, `InvokeIconActionUPP`, `InvokeIconGetterUPP` [1] | UPP rule. |
| `GetSuiteLabel(suite)` [1] | The suite's default label, 0 to 7; 0 for a handle that is not a suite ("GetSuiteLabel returns 0 if the suite doesn't have a label"). |
| `SetSuiteLabel(suite, n)` [1] | Stores *n* from 0 to 7; other values `paramErr` ("The theLabel parameter is greater than 7"); `paramErr` for a handle that is not a suite. |
| `GetIconCacheData(cache, &data)`, `SetIconCacheData(cache, data)` [2] | Read and write the cache's data pointer; `paramErr` for a handle that is not a cache ("The parameter theCache must be a handle to an icon cache"). |
| `GetIconCacheProc(cache, &proc)`, `SetIconCacheProc(cache, proc)` [2] | Read and write the cache's getter; `paramErr` for a handle that is not a cache. |

That is 12 functions: 6 of the census list and the 6 UPP functions.

## Bridge to host

None. The host functions the runtime calls (`GetIconRef`, `GetIconRefFromFileInfo`, `GetIconRefFromFolder`, `GetIconRefFromTypeInfo`, `GetIconRefVariant`, `IsDataAvailableInIconRef` and `PlotIconRefInContext` on host-backed records, and `SetIconFamilyData`/`GetIconFamilyData` on host handles for packing) are used inside behaviour that the runtime defines; no guest call is passed through as it is.

## Counts

From the census list, the 37 functions named above and the phase lists. A script (kept with the specification work, not in the tree) checked that every one is in exactly one class and phase, that each list's count is its length, and that the tables name exactly the classified functions.

| Set | Functions | Behaviour | Documented failure | Trivial | Bridge to host |
|---|---:|---:|---:|---:|---:|
| 32-bit only, census list | 50 | 42 | 2 | 6 | 0 |
| host-exported, census list | 26 | 26 | 0 | 0 | 0 |
| icon UPP functions | 6 | 0 | 0 | 6 | 0 |
| host-exported, not in the list | 5 | 5 | 0 | 0 | 0 |
| **Total** | **87** | **73** | **2** | **12** | **0** |

By phase:

| Phase | Behaviour | Documented failure | Trivial | Bridge to host | Total |
|---|---:|---:|---:|---:|---:|
| 1 Icon resources, suites and the renderer | 23 | 0 | 8 | 0 | 31 |
| 2 Icon families, caches, methods and files | 13 | 0 | 4 | 0 | 17 |
| 3 IconRefs | 37 | 2 | 0 | 0 | 39 |
| | **73** | **2** | **12** | **0** | **87** |

By header: `Icons.h` 57 (35 32-bit-only Icon Utilities calls, 7 32-bit-only Icon Services calls, 9 host-exported calls, 6 UPP functions), `IconsCore.h` 30 (8 32-bit only, 22 host-exported). `IconStorage.h` declares no functions.

## Corrections

None: no function of these headers is provided today.

## Conflicts with the host

Native probes on the host (macOS 27.2, 64-bit, calling only public Icon Services functions) were run to learn how the host-exported functions behave. Where the host contradicts the documentation, this specification follows the documentation:

1. **Registrations are not found.** The host's `GetIconRef` for a pair registered with `RegisterIconRefFromIconFamily` in the same process returns a different `IconRef` holding the generic document icon; the header says `GetIconRef` returns "a registered icon".
2. **Non-composites.** The host's `IsIconRefComposite` on an `IconRef` that is not a composite returns `paramErr` and leaves both outputs untouched; the header says they "will be 0".
3. **Counts.** The host's owner counts grow by one with each `IconRefToIconFamily`, `GetIconRefVariant`, `IsIconRefComposite` and some drawing calls, so they do not follow the callers' acquires and releases; registering a new pair reports one owner. `AcquireIconRef(NULL)` is `paramErr`, `ReleaseIconRef(NULL)` and `GetIconRefOwners(NULL, &n)` `noErr`, and `GetIconRefOwners` with a NULL output crashes; the reference gives `invalidIconRefErr` for invalid `IconRef`s.
4. **Unimplemented calls.** The host's `UpdateIconRef` and `GetCustomIconsEnabled` return `unimpErr`.
5. **Icon family data.** The host's `GetIconFamilyData` leaves the handle's size unchanged for a type the family does not hold (the header: "the handle size will be set to 0"), returns 4096 bytes for `'ICN#'`, `'icl4'` and `'icm#'` and 65536 for `'ich#'` from families made by its own `IconRefToIconFamily`, and crashed for `'PICT'`. Its `IconRefToIconFamily` returns only the newer `'ic04'`–`'ic14'` elements, whatever classic types `whichIcons` selects. On families holding classic elements, its packing and unpacking of `'il32'` round-trips the colours exactly, which is the only use this specification makes of it.
6. **Orientation.** The host's `IconRefContainsCGPoint` puts the icon's top row at the rectangle's maximum *y*, while its `IconRefToHIShape` returns a shape with the top row at the minimum *y*. This specification follows the host for each call ([Open questions](#open-questions-and-how-they-were-decided)). The implementer's probe found the host's `IconRefIntersectsCGRect` y down, like the shape and unlike the point test, and the runtime follows it.
7. **Labels.** The host's `PlotIconRefInContext` ignores label transforms and label colours. Host-backed records keep the host's drawing; data records are coloured as [Drawing](#drawing) says.
8. **Unpacking** (found while implementing). The host's `GetIconFamilyData` drops the end of a packed 32-bit element, so its packing does not round-trip as item 5 says: `'il32'` data whose last plane ends in a long run comes back with that run as 0. The runtime keeps the host's packer and unpacks with its own decoder of the format the packer was observed to write (Decisions made while implementing, Phase 2).
9. **Folders** (found while implementing). The host's `GetIconRefFromFolder` returns `paramErr` for every folder tried; its `FSGetCatalogInfo` reports volume −100 and node IDs such as 3 and 4 for any folder. The runtime falls back to the host's `GetIconRefFromFileInfo` on the folder.
10. **Alignment in the Core Graphics calls** (found while implementing). The host's `IconRefContainsCGPoint`, `IconRefIntersectsCGRect` and `IconRefToHIShape` answer the same for `kAlignRight`, `kAlignBottom`, `kAlignTop` and `kAlignAbsoluteCenter` as for `kAlignNone`; `Icons.h` gives each an alignment argument, so the runtime aligns the mask as the other calls do.

The probes also showed what this specification adopts from the host: an icon stretched to a non-square rectangle fills it ("expands or shrinks the icon to fit"); a selected icon's components are halved and a disabled icon's go halfway to white; the standard 8-bit table maps index 0xD8 to 0xDD0000; lower-case creators can be registered.

## Amendments to other specifications

1. **carbon-ui.md, "Objects and references".** `IconRef` joins the list of other opaque references: an opaque handle to a runtime record, not a CF object.
2. **carbon-windows.md, Phase 5 and Decisions.** `HIToolbarItemSetIconRef`, `HIToolbarItemCopyIconRef`, `SetWindowProxyIcon` and `GetWindowProxyIcon` retain and release `IconRef`s with `AcquireIconRef`/`ReleaseIconRef`, not as HIObjects or CF objects (`retain_ref`/`release_ref` in `carbon_drag_toolbar.m` would treat the record's handle as a CF object). The decision "Proxy icons for files: Icon Services is not bridged" is replaced: `GetWindowProxyIcon` for a window whose proxy is a file returns `GetIconRefFromFileInfo` of the file (the caller releases it, as for an icon given with `SetWindowProxyIcon`), and a toolbar item's `IconRef` becomes its image through `PlotIconRefInContext` at the toolbar's icon size.
3. **carbon-controls.md, Standard kinds and Decisions.** Icon content (`kControlContentIconSuiteRes`, `…CIconRes`, `…ICONRes`, `…IconSuiteHandle`, `…CIconHandle`, `…ICONHandle` and `…IconRef`) is drawn by this specification's renderer into the view's context in every window, compositing or not, for icon views, bevel buttons, icon push buttons, image wells and round buttons: `IconRef`s with `PlotIconRefInContext`, resource and handle content as the matching suite, `'cicn'` or `'ICON'` member drawn into a context ([Drawing](#drawing), step 6). This replaces the decision "Pictures and resource icons are drawn with QuickDraw (`DrawPicture`, `PlotIconID`) in non-compositing windows only" for icons; pictures are unchanged.
4. **carbon-core.md, 4.3 Components and Decisions.** Component records keep the `componentIconFamily` of an extended `'thng'` resource and its resource file. `GetComponentIconSuite(component, &suite)` returns a new suite of that family (`GetIconSuite` with all types, read from the component's resource file; the caller disposes of it with `DisposeIconSuite`), or NULL when the component has no family; invalid components stay `invalidComponentID`.
5. **carbon-menus.md and carbon-dialogs.md.** Menu item and title icons, and icon items in dialogs and alerts, draw through Phase 1's calls (`PlotCIcon`, `PlotIcon`, `PlotIconSuite`, `PlotSICNHandle`, `PlotIconRef`), and menus retain `IconRef`s with `AcquireIconRef`. Nothing else changes.
6. **quickdraw.md.** No change: the renderer uses the emulation's scaling, colour tables, `Color2Index`, `CalcMask`, `BitMapToRegion` and clipping as specified there.

## Tests

Every test is a C program in `tests/guest/` (or an `app_NAME/` directory with `main.c` and `resources.txt`) whose first line is `// sdk: 10.6`, so it compiles against the 10.6 SDK headers with their real declarations; they use `qd_check.h` to read GWorld pixels. The full expected output is `NAME.expected.pending`. Expected results come from the documentation (each file names its sources in its header comment), never from running anything; where the sources are silent, a decision of this document is named. Pixels are read back from GWorlds and bitmap contexts; host-dependent results (system icons, label names and colours) are printed as relations. Files are made under `$TMPDIR`.

"Today" counts the expected lines already at their position in the output of the tree at `8b4a49c` (`S32_MUTE=1 S32_HEADLESS=1`, `build/arm64/32silicon --cpu=interp`, scratch `HOME` and `TMPDIR`). Every test builds without warnings and runs to completion in a few seconds today: the missing calls fail soft, and the tests guard every result they use.

| Test | Phase | Sources | Checks | Today |
|---|---|---|---|---|
| `icons_suites.c` | 1 | IM: More Macintosh Toolbox ch. 5; Icon Services and Utilities Reference; Obtaining and Using Icons With Icon Services; IM: Imaging With QuickDraw | Suites, labels and their errors, `AddIconToSuite`/`GetIconFromSuite` errors and clearing, `ForEachIconDo` order, data, early return and replacement; `PlotIconSuite` with each alignment, stretching (square and wide), clipping, shrinking, small and mini members, the member for 32-, 8-, 4- and 1-bit ports, deep masks, every transform, suite and transform labels on 1-bit and colour data, the failures; `IconSuiteToRgn`, `PtInIconSuite`, `RectInIconSuite` (with IM's example); `GetLabel`; `DisposeIconSuite` | 7 of 63 |
| `icons_families.c` | 2 | IconStorage.h; Icons.h; Icon Services and Utilities Reference and deprecation appendix; IM: More Macintosh Toolbox ch. 5; IM: Imaging With QuickDraw ch. 3 (CalcMask) | Building a family, element layout and sizes, absent data, replacing, `'il32'` packed round trips, `'ic05'` split and joined, family ↔ suite conversions with selectors, `WriteIconFile`/`ReadIconFile` and their errors, caches (data, proc, the getter's call order, `LoadIconCache` and its alignment, conversion), the Method calls (call order, regions, generated masks), the UPP functions | 1 of 49 |
| `icons_iconref.c` | 3 | IconsCore.h; Icons.h; Icon Services and Utilities Reference and deprecation appendix; Obtaining and Using Icons With Icon Services | Registration and counts, `GetIconRef` of a registered pair, drawing equal to the suite's, transforms, hit tests and regions, the Core Graphics calls, `PlotIconRefInContext` in flipped and unflipped contexts with its flags and a label colour, family pointers, composites, overrides, variants, data queries, conversion to a family, files of a registered type and plain files, folders, custom-icon settings, flushing, a system icon and its derived family, type information, components, icon files and FSRefs, unregistering and invalid references | 6 of 75 |
| `app_icons_resources/` | 1–3 | IM: More Macintosh Toolbox ch. 5; IM: Imaging With QuickDraw ch. 4 ('cicn'); Icon Services deprecation appendix | `GetIcon`, `PlotIcon` colorized, `PlotIconHandle`, `GetCIcon` fields, `PlotCIcon` with and without colours, `PlotCIconHandle` stretched, `DisposeCIcon`, `PlotSICNHandle`, `GetIconSuite` with selectors and resource handles, `DisposeIconSuite` keeping resources, `PlotIconID` by size and depth and its failures, `IconIDToRgn`, `PtInIconID`, `RectInIconID`, `RegisterIconRefFromResource` preferring `'icns'` and its errors, `OverrideIconRefFromResource` | 5 of 54 |

The lines that pass today besides each test's "done" do so by accident: rows and pixels where nothing should be drawn, the zero label of a suite that was never made, a NULL variant equal to itself, `IsIconRefMaskEmpty`'s false, and the app test's FSSpec of its own resource file.

Calls not exercised by a test: `ForEachIconDo` with caches, `GetIconSuite` with `SetResLoad(false)`, 16-bit and indexed destinations beyond one pixel each, the thumbnail and larger classes, `'ic08'`/`'ic09'` decoding, `GetIconRefFromComponent` with a guest component's family, `UpdateIconRef` after `PBDTAddIcon`, host-backed variants. Their behaviour is specified above.

## Sources

- SDK headers, `MacOSX10.6.sdk`: `ApplicationServices.framework/Frameworks/HIServices.framework/Headers/Icons.h` and `Icons.r` (the `'cicn'`, `'ICON'`, `'ICN#'`, `'SICN'`, `'ics#'`, `'icm#'`, `'icl4'`, `'icl8'`, `'ics4'`, `'ics8'`, `'icm4'`, `'icm8'` and `'icns'` templates), `HIShape.h`; `CoreServices.framework/Frameworks/LaunchServices.framework/Headers/IconsCore.h`; `CoreServices.framework/Frameworks/OSServices.framework/Headers/IconStorage.h` and `IconStorage.r`; `CarbonCore.framework/Headers/Components.h` (`ExtComponentResource`), `Finder.h` (`kColor`, `kHasCustomIcon`), `MacErrors.h`. Read as Latin-1 text. Which functions the host exports was checked with `dlsym` in a native helper; which the runtime provides, with `build/arm64/32silicon --list-bridges`.
- Apple, *Inside Macintosh: More Macintosh Toolbox* (1993), chapter 5, "Icon Utilities": https://developer.apple.com/library/archive/documentation/mac/MoreToolbox/MoreToolbox-269.html to `MoreToolbox-332.html` (introduction, icon families, suites and caches, drawing from resources and suites, PlotIconID and its rectangle rules, PlotIconMethod, PlotIcon, PlotIconHandle, PlotCIcon, PlotCIconHandle, PlotSICNHandle, GetIcon, GetCIcon, DisposeCIcon, GetIconSuite, NewIconSuite, AddIconToSuite, GetIconFromSuite, PlotIconSuite, ForEachIconDo, GetSuiteLabel, SetSuiteLabel, GetLabel, DisposeIconSuite, the region and hit-testing calls, the icon cache calls, icon action and getter functions, the summary and result codes).
- Apple, *Inside Macintosh: Imaging With QuickDraw* (1994), chapter 4, "The Color Icon Resource": https://developer.apple.com/library/archive/documentation/mac/QuickDraw/QuickDraw-268.html; Table 4-1 and the standard colour tables as used by [`quickdraw.md`](quickdraw.md).
- Apple, Icon Services and Utilities Reference (2007), archived: https://web.archive.org/web/2008/http://developer.apple.com/documentation/Carbon/Reference/IconServices/Reference/reference.html, and its deprecation appendix, https://web.archive.org/web/2008/http://developer.apple.com/documentation/Carbon/Reference/IconServices/DeprecationAppendix/AppendixADeprecatedAPI.html (every deprecated function, the "does nothing in Mac OS X" notes, the black-and-white-mask rule, the result codes).
- Apple, *Obtaining and Using Icons With Icon Services* (2003): https://developer.apple.com/library/archive/documentation/Carbon/Conceptual/Icon_Service_nd_Utilities/02concepts/concepts.html and `…/03tasks/tasks.html` (IconRefs, sharing, deep masks, registering, overriding, flushing, design guidelines).
- Native probes on the host (macOS 27.2): small programs calling the public Icon Services functions (`GetIconRef`, `GetIconRefOwners`, `RegisterIconRefFromIconFamily`, `UnregisterIconRef`, `SetIconFamilyData`, `GetIconFamilyData`, `IconRefToIconFamily`, `IsDataAvailableInIconRef`, `PlotIconRefInContext` with each transform and flag, `IconRefContainsCGPoint`, `IconRefIntersectsCGRect`, `IconRefToHIShape`, `CompositeIconRef`, `IsIconRefComposite`, `GetIconRefVariant`, `OverrideIconRef`, `UpdateIconRef`, `GetCustomIconsEnabled`, `GetIconRefFromComponent`) and AppKit's `NSWorkspace` `fileLabels` and `fileLabelColors`. Results are under [Conflicts with the host](#conflicts-with-the-host).
- This repository's tree at `8b4a49c`: `src/bridge/carbon_control_views.m`, `carbon_control_events.m`, `carbon_drag_toolbar.m`, `qt_components.c`, `carbon_fsspec.c`, `failure_values.h`, `handles.h`, and `docs/specs/quickdraw.md`, `carbon-core.md`, `carbon-ui.md`, `carbon-controls.md`, `carbon-windows.md`, `carbon-menus.md`, `carbon-dialogs.md`, `file-manager.md`.

Nothing Apple ships was disassembled, and no other implementation of these APIs was consulted.

## Decisions

Choices made where the sources are silent. Add to this list when you make one.

- **Objects.** `IconRef`s are runtime records behind opaque handles, holding family data or one host `IconRef`; suites and caches are 88-byte guest handles with a signature and 18 slots in slot order.
- **Icon data.** Slot order as the table; 4- and 8-bit data through `GetCTable(4)` and `GetCTable(8)`; 32-bit data packed and unpacked by the host's own Icon Services calls on host handles; unpacked A bytes 0xFF; `'ic08'`/`'ic09'` decoded with ImageIO or read raw; malformed families `paramErr`.
- **Choosing a member.** Size classes from the larger side, with huge, thumbnail, 256 and 512 above the classic three (suites, caches and the Method calls only up to huge); preferred size, larger sizes, smaller sizes; depth order 32/8/4/1 on direct ports, 8/32/4/1 on 8-bit ports, 4/1 on 4-bit ports, 1 below; the port's depth (32 without a port); members without masks skipped; deep masks before 1-bit masks for 32-bit data; regions and hit tests from 1-bit masks, else deep masks at 128.
- **Caches** keep the getter's non-NULL results and ask again for NULL ones; the Method calls keep nothing; a half-size answer gets a `CalcMask` mask.
- **Drawing.** Stretching as `CopyBits` scales; alignment by the mask's bounding box with centring rounded down; the transform formulas (labels replace black in 1-bit data and multiply colour data, open fills the mask with the gray pattern, disabled and offline go halfway to white, selected halves); opacity compositing with rounding (*s*α + *d*(255 − α) + 127) / 255; clipping as `CopyDeepMask`; no bottlenecks, no picture recording and no port colours, except `PlotIcon` (`CopyBits` `srcCopy`) and `PlotCIcon` (colorized); icons drawn upright in Core Graphics contexts; `kPlotIconRefNoImage` draws the mask in black and `kPlotIconRefNoMask` the image opaque.
- **Handles.** `PlotIconHandle` takes 128–255 bytes as an `'ICON'` with a full mask; `PlotSICNHandle` uses a second member as the mask when present; `GetCIcon`'s handle is `sizeof(CIcon)` − 2 plus the mask and bitmap data.
- **Errors.** `paramErr` for NULL handles, NULL outputs, non-suites and non-caches; `resNotFound` for IDs without members; regions emptied on failure; `invalidIconRefErr` for every invalid `IconRef`, NULL included; `noErr` with NULL for conversions that find nothing; `noIconDataAvailableErr` for files that are not families; `invalidComponentID` for invalid components; `nsvErr` for other volumes; `dirNFErr` for unknown folders.
- **Counts and registry.** The registry holds a reference (a new registration reports 2 owners); registering a registered pair returns it and ignores the new data; unregistering an unknown pair is `noErr`; variants and composite parts are returned without a reference; variants are owned by their record.
- **Sources of IconRefs.** `GetIconRef` looks in the registry, then the desktop database, then the host; type information with nothing given is the generic document icon; files without custom icons of a registered or desktop-database type get that icon; `GetIconRefFromFolder` ignores the parent ID; components without a family get the generic component icon.
- **Variants without data** give `kTransformOpen` for `'open'`, `kTransformSelectedOpen` for `'odrp'`, `kTransformSelected` for `'drop'`, `kTransformNone` for `'over'` and `'tile'`.
- **Host-backed icons** are drawn by the host; their masks are the rendering's alpha at 128; their derived families follow the derivation rules (no mini types).
- **Core Graphics coordinates** follow the host: `IconRefContainsCGPoint` puts the icon's top row at the rectangle's maximum *y*, `IconRefIntersectsCGRect` and `IconRefToHIShape` at its minimum *y*.
- **Labels** are the host's `NSWorkspace` labels, read on each call.
- **Files.** `ReadIconFile` and `ReadIconFromFSRef` always store a new handle; `WriteIconFile` creates files of type `'icns'` and creator `'????'`; resource files are opened read-only for a call and closed unless they were already open.
- **Custom icons** are enabled per process for the emulated volume, never stored.

### Decisions made while implementing

- **Phase 1.** The Icon Utilities are `src/bridge/icons.m`; `icon_internal.h` gives the renderer (member choice, stretching, alignment, transforms, compositing into ports and contexts, masks) to the controls and to the later phases.
  - **Suites.** A suite is recognised by `IsHandleValid`, a size of at least 88 bytes and its signature. `GetIconSuite` uses `GetResource`, so `SetResLoad(false)` gives unloaded handles; every call that reads a slot loads an unloaded resource handle with `LoadResource` first and works on a copy of its bytes. `DisposeIconSuite` reads the resource bit with `HGetState`.
  - **Empty rectangles.** A drawing call with an empty rectangle draws nothing and returns `noErr` when the suite has a usable member; a region call sets the region empty, with `noErr` when the suite has a mask. Hit tests on an empty rectangle are false.
  - **Stretching** takes `CopyBits`' rule for which source pixels a destination pixel covers (the pixel under its centre when enlarging; every pixel it overlaps, partly covered ones included, when reducing) and always averages when reducing, whatever the destination's depth. A deep mask used for regions and hit tests is cut at 128 before it is stretched, so it then stretches as a 1-bit mask.
  - **Labels on reduced 1-bit data**: the rule "black becomes *L*, white stays white" is applied as *c* = *L*·(1 − *v*) + 65535·*v* with *v* the averaged grey, which is the same rule on pure black and white.
  - **16-bit destinations** blend on the stored 5-bit components; the opacity rounding is the 8-bit one.
  - **`PlotIcon`** builds a temporary guest `BitMap` over the handle's bytes and calls the guest-visible `CopyBits` with `GetPortBitMapForCopyBits` of the current port, so the bottleneck and picture recording see it as they see any `CopyBits`.
  - **`'cicn'`.** `GetCIcon` reads the resource even while `SetResLoad(false)` is in effect. `pmTable`'s `ctSeed` is the resource's (a new seed when it is 0) and its flags, size and entries are copied; `pixelFormat` (offset 38) is the format of the pixel size (`k1MonochromePixelFormat`, `k8IndexedPixelFormat`, `k16BE555PixelFormat`, `k32ARGBPixelFormat`, …); `iconData` holds the pixel bytes as stored. `PlotCIcon`'s colorizing is done on the 16-bit components (*f*·(65535 − *s*) + *b*·*s*) / 65535. A `CIcon` whose pixel or mask data is shorter than its bounds need draws nothing (`noMaskFoundErr` from `PlotCIconHandle`).
  - **Labels**: `GetLabel`'s name is converted with `CFStringGetBytes` to Mac Roman with `?` as the loss byte.
  - **Amendment 3 (controls)** is implemented with this phase: `icon_content_draw` draws every icon content type into the view's context in every window. Resource suites are read with all types and disposed of after drawing; `'cicn'` content is read with `GetCIcon` and disposed of; `'ICON'` content (resource or handle) is a 32 × 32 member with a full mask, `'ICN#'` data its own mask; `IconRef` content goes to the guest-visible `PlotIconRefInContext`. Content that a kind does not scale (image wells, bevel buttons without scaling) is drawn into a square of the largest of 128, 48, 32 and 16 points that fits, centred. Icon push buttons draw their icon in a square of up to 16 points, 4 points from the left or right edge (`kControlPushButtonIconOnRight` or `kControlBevelButtonAlignRight` put it at the right), with `kTransformDisabled` while the button is inactive or disabled. Bevel buttons and image wells pass their transform tag; the icon view passes its alignment and transform.
- **Phase 2.** Families, caches, files and the Method calls are in `src/bridge/icons.m` too.
  - **Unpacking 32-bit elements is the runtime's own** (this departs from [Icon families](#icon-families), which has the host unpack them). The host's `GetIconFamilyData` loses the end of a packed element: a native probe packing the test's 32 × 32 `'il32'` (red and green ramps, blue all 0x55) with the host's `SetIconFamilyData` and unpacking it with the host's `GetIconFamilyData` got the last 114 blue values back as 0, and other images lost their last value ([Conflicts with the host](#conflicts-with-the-host), 8). The host's packer is still used, and its output was observed in the same probes (black-box, [`clean-room.md`](../clean-room.md)): the red, green and blue planes follow one another, each as runs; a byte below 0x80 is followed by that byte plus one values, a byte of 0x80 or more by one value repeated (byte − 125) times; `'it32'` data begins with four zero bytes. The runtime decodes that format. The decoder was checked against the host's packer on 200 generated images of the four 32-bit types, runs and literal stretches mixed: all decoded exactly. An element that does not decode to the type's raw size counts as absent; one of exactly the raw size is raw. When the host's packer fails, the raw data is stored.
  - **Writing** copies the family out of the guest handle, rebuilds it with the element replaced in place or appended, and resizes the handle to the new `resourceSize` (bytes past the old `resourceSize` are dropped). `'PICT'` and the variant types are stored without a size check; the ARGB types `'ic04'`–`'ic07'` need exactly side² × 4 bytes; `'ic08'` and `'ic09'` take any size.
  - **`'ic08'` and `'ic09'`** decoded by ImageIO are resampled to 256 or 512 pixels with the renderer's stretching when the image has another size.
  - **`IconSuiteToIconFamily`** packs a 32-bit slot only when it holds the raw size; other sizes are stored as they are.
  - **Files.** `WriteIconFile` writes the family to the FSSpec's path and gives the file type `'icns'` and creator `'????'` only when it creates it; a truncated file keeps its Finder information. `ReadIconFile` returns the File Manager's error for a spec whose folder or volume does not exist.
  - **Caches and the Method calls.** A getter's handle that is an unloaded resource handle is loaded before it is read. `LoadIconCache` with a NULL rectangle is `paramErr`. The cache accessors with a NULL output are `paramErr`.
- **Phase 3.** `IconRef`s are `src/bridge/icon_refs.m`.
  - **Records.** Live records are kept in a table keyed by their guest handle, which is how every call tells an `IconRef` from any other value. A record that reaches count 0 frees its data and leaves the table, but its memory stays allocated and its handle is never dropped, so a stale `IconRef` can never come to name a later record. One recursive lock guards the registry and the records. Host-backed records are found again by their host `IconRef` value; when the host returns a value a record already holds, the extra host reference is released at once.
  - **Overrides and composites.** `OverrideIconRef(r, r)` is `paramErr`. Override chains are followed for at most 32 links and nested composites for 16 levels. A composite's image is the foreground over the background by opacity (*a* = *a*f + *a*b(255 − *a*f)/255, colours weighted the same way), and the 1-bit label rule applies to it only when both parts are 1-bit data. `GetIconRefVariant` of a composite is the composite with the table's transform. The data queries (`IsDataAvailableInIconRef`, `GetIconSizesFromIconRef`, `IconRefToIconFamily`, `IsIconRefMaskEmpty`) look at the image a record shows, its override first, and at both parts of a composite; `GetIconRefVariant` looks at the record's own family.
  - **Host-backed records** are drawn by the host into a premultiplied RGBA bitmap context of the rectangle's size and unpremultiplied with rounding before compositing. Their derived family (`IconRefToIconFamily`) is made once and kept until `UpdateIconRef`: renderings at 16, 32 and 48 points give the small, large and huge classic types, 4- and 8-bit data by `Color2Index` of the standard tables, the luminance cut at half of 65535 on 16-bit components; composites with a host-backed part derive their family the same way from the runtime's own rendering.
  - **Files and folders.** The item's Finder information is its `com.apple.FinderInfo`; a folder never takes a registered or desktop-database icon. The host's `GetIconRefFromFolder` answers `paramErr` for every folder on this host ([Conflicts with the host](#conflicts-with-the-host), 9), so when it fails the folder's icon is the host's `GetIconRefFromFileInfo` of the folder's host `FSRef`; the attributes and access privileges reach only the first call. `GetIconRefFromFolder` accepts the folder ID of any directory the File Manager emulation knows.
  - **Resource files** (`RegisterIconRefFromResource`, `OverrideIconRefFromResource`): `FSpResourceFileAlreadyOpen` finds a file the program has open; another file is opened with `FSpOpenResFile` (`fsRdPerm`) and closed with `CloseResFile` after the read, and the current resource file is restored. The resources are read with `Get1Resource` from that file. A file that exists but has no resource fork is `noSuchIconErr`. For components registered from a handle (`RegisterComponentResource`, no file), the family is read from the current resource chain with `GetResource`.
  - **Custom icons**: one per-process flag answers for −100, `kOnSystemDisk` and 0.
  - **Core Graphics hit tests.** The review asked for `IconRefIntersectsCGRect` to be checked against the host: a native probe (an `'ICN#'` family whose mask is the top-left 16 × 16 quadrant, made with `GetIconRefFromIconFamilyPtr`) found the host's rectangle test puts the icon's top row at the rectangle's minimum *y*, unlike its point test, at any origin. The runtime follows the host for each call: `IconRefContainsCGPoint` y up, `IconRefIntersectsCGRect` and `IconRefToHIShape` y down ([Conflicts with the host](#conflicts-with-the-host), 6). A test rectangle covers the pixels from ⌊*x*⌋ and ⌊*y*⌋ up to ⌈*x* + *w*⌉ and ⌈*y* + *h*⌉ relative to the icon rectangle's origin, at least one pixel. The same probe showed that the host ignores the alignment argument of all three calls; the runtime applies it, as `Icons.h` documents it ([Conflicts with the host](#conflicts-with-the-host), 10).
  - **Test fix.** `icons_iconref.c` placed its intersecting rectangle at (10, 18, 4, 4), which hits only with y up; the host's `IconRefIntersectsCGRect` is y down, so the rectangle is now (10, 2, 4, 4), which hits only with y down, and the header comment says which way each call goes. The expected line "cg rect 1 0" is unchanged.
  - **Amendment 1 (carbon-ui)** is recorded there: `IconRef` is one of the other opaque references.
  - **Amendment 2 (carbon-windows)**: toolbar items and proxy icons keep their `IconRef`s with the runtime's acquire and release (`icon_ref_retain`/`icon_ref_release`); a value that is not a live `IconRef` is stored as NULL; a toolbar item releases its icon when it is destroyed. A toolbar item with an `IconRef` and no `CGImage` shows the icon rendered at 32 points (24 for `kHIToolbarDisplaySizeSmall`). `GetWindowProxyIcon` returns the given icon, else for a file proxy a new `GetIconRefFromFileInfo` of the file, else for `SetWindowProxyCreatorAndType` a new `GetIconRef(kOnSystemDisk, creator, type)` (a decision extending the amendment), each for the caller to release.
  - **Amendment 4 (carbon-core)**: component records keep the `componentIconFamily` of `'thng'` resources of at least 54 bytes and the resource file they came from; built-in and host audio components have none. `GetComponentIconSuite` returns `GetIconSuite` of the family with all types read with the component's resource file current, or NULL.
  - **Amendment 5 (menus)**: menus already retained `IconRef` icons through the guest-visible `AcquireIconRef`, which now works. The AppKit mirror shows item and title icons drawn by the icon renderer: `kMenuIconType` 32 × 32, `kMenuShrinkIconType`, `kMenuSmallIconType` (`'SICN'`), `kMenuIconSuiteType`, `kMenuIconRefType` and `kMenuSystemIconSelectorType` at 16 points, `kMenuColorIconType` at the `'cicn'`'s own size, and an item's resource icon number *n* as `'cicn'` 256 + *n*, else `'ICON'` 256 + *n* (16 points with the special value 0x1D), or `'SICN'` 256 + *n* with 0x1E. `kMenuIconResourceType` (a resource file name in the application's bundle) is still not shown. The dialogs side is not touched.
  - **Amendment 5 (dialogs)**, implemented after the specification by the dialogs follow-up: the List Manager's standard icon LDEF plots a cell's `IconRef` with `PlotIconRef`, an icon suite with `PlotIconSuite` and any other handle as a `'cicn'` with `PlotCIcon` (a handle is an `IconRef` when `IsValidIconRef` says so, a suite when it is one by the Phase 1 rule above), 32 × 32 centred 2 pixels below the cell's top (16 × 16 when the cell is too small for that and the name), with `kTransformSelected` for a selected cell of an active list. Alerts plot the stop, note and caution icons with `PlotIconRef` of `GetIconRef(kOnSystemDisk, kSystemIconsCreator, kAlertStopIcon …)` (released after drawing) instead of asking `NSWorkspace`, and a version-2 standard alert's `IconRef` with `PlotIconRef`, holding it with `icon_ref_retain` until the alert is destroyed. Dialog icon items (and an `Alert`'s icon from the application's `'ICON'` or `'cicn'`) stay icon controls, whose content amendment 3 already draws with this renderer, the one `PlotIcon` and `PlotCIcon` use; `app_carbon_dialog_resources` checks that they match those calls pixel for pixel. Where an icon is transparent the control shows its own background, which in a dialog without a theme background is not the port's (black-box, seen while writing that check; a full-mask `'cicn'` is used there).

## Open questions and how they were decided

- **Is a guest IconRef the host's IconRef?** Passing host `IconRef`s through a handle would make most host-exported calls simple bridges, but the host ignores the process's registrations in `GetIconRef`, miscounts owners, returns only newer element types from `IconRefToIconFamily` and does not answer `UpdateIconRef` ([Conflicts with the host](#conflicts-with-the-host)), so 32-bit programs would see behaviour the documentation rules out. Decided: the runtime's own records, with host `IconRef`s inside for the icons only the host has.
- **Which way is up in `IconRefContainsCGPoint` and `IconRefIntersectsCGRect`?** The documentation says only "the coordinate system of the rectangle"; the host disagrees with itself (y up for points, y down for `IconRefToHIShape`). This document first chose y down for all three. Changed on review: the host's functions are Apple's own implementations of these same calls, which shipped in 10.5 for 32-bit and 64-bit alike, so the host is the best evidence of what 10.6 did. Decided: each call follows the host, the two tests y up and `IconRefToHIShape` y down. `icons_iconref.c` places its intersecting rectangle so that it hits only with y up. Confirmed while implementing: the host's `IconRefIntersectsCGRect` is y down, unlike its point test, so it is y down here too and the test's rectangle was moved to hit only with y down (Decisions made while implementing, Phase 3).
- **What do transforms look like?** The sources describe them only as Finder states. Decided: the formulas above, matching the host for selected and disabled; open, offline and labels are this document's.
- **How are 32-bit elements packed?** No allowed source describes the packing. Decided: the host's Icon Services pack and unpack them; if a future host stops doing so, an own packer would need an allowed description of the format.
- **Do the Icon Utilities record into pictures?** Only `PlotCIcon` is documented ("not recorded as pictures") and `PlotIcon` uses `CopyBits`. Decided: only `PlotIcon` records.
- **Does the registry count as an owner?** Not documented; "A valid IconRef always has at least one owner" and registered icons outliving their callers suggest it does. Decided: yes.

## History

- Specification and tests: the commit that adds this file, written from the sources above and the tree at `8b4a49c`.
- Phase 1 (icon resources, suites, the renderer, labels) and amendment 3: implemented in the commit that adds this line. `icons_suites` passes unchanged, and so do the Phase 1 lines of `app_icons_resources`, which is renamed with Phase 3.
- Phase 2 (icon families, caches, files and the Method calls): implemented in the commit that adds this line, with its own unpacking of 32-bit elements (Decisions made while implementing). `icons_families` passes unchanged.
- Phase 3 (`IconRef`s) and amendments 1, 2, 4 and the menus part of 5: implemented in the commit that adds this line; `icons_iconref` passes with one test rectangle moved (Decisions made while implementing), `app_icons_resources` passes unchanged. The specification is implemented; the dialogs part of amendment 5 is left to the dialogs work.
- The dialogs part of amendment 5 (the icon LDEF, the alert icons and version-2 alert icons through `PlotIconRef`, `PlotIconSuite` and `PlotCIcon`): implemented in the commit that adds this line, recorded in Decisions made while implementing and in [`carbon-dialogs.md`](carbon-dialogs.md). `icons_suites`, `icons_families`, `icons_iconref` and `app_icons_resources` pass unchanged.
