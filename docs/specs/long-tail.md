# The 32-bit long tail: specification

32-bit apps call a long tail of system functions that the 64-bit host no longer has and that no other specification covers: obsolete managers (the HTML Rendering Library, the Network Services Location Manager, the Dictionary Manager, FontSync, Language Analysis, URL Access, Image Capture's C API, the CSSM key-recovery and SPI calls, AppleScript debugging, SCSI, IOSharedLock and IOKit's old connection calls), ATS and ATSUI leftovers, and odds and ends from Ink, Metadata, CFNetwork, the Keychain Manager, Secure Transport and mach. This specification covers the 350 such C functions of the tier-2 list (`tier2/long-tail.txt`); its companion [`objc-32bit.md`](objc-32bit.md) covers the 171 Objective-C methods of `tier2/objc.txt`. Today every one of these returns the generic failure value of its return type (`tools/gen_failure_values.py`). Each now ends up in exactly one class:

- **behaviour**: observable state, results and errors, where they are cheap and useful;
- **documented failure**: the exact result the function's reference documents for "not available", with the reason it is the honest answer;
- **trivial**: UPP routines, accessors and fixed answers, one line each;
- **bridge to host**: the host still has an equivalent, and the entry says what conversion is needed.

It follows the tier-2 process in [`docs/clean-room.md`](../clean-room.md): this document and the tests named below were written from allowed sources only (see [Sources](#sources)), and the implementation is written from them, the public documentation and the repository's current tree. It builds on [`carbon-core.md`](carbon-core.md) (handles, the File Manager model, the UPP rule), [`file-manager.md`](file-manager.md) (FSSpecs and FSRefs), [`text-drawing.md`](text-drawing.md) (the ATSUI model of `src/bridge/atsui.c`), [`quickdraw.md`](quickdraw.md) (regions and ports) and [`quicktime.md`](quicktime.md) (the QTKit stand-in).

## Rules for the implementation

- Allowed: this document and [`objc-32bit.md`](objc-32bit.md); the tests in `tests/guest/` named under [Tests](#tests); the headers of `MacOSX10.6.sdk` and of the current SDK; the public documentation listed under [Sources](#sources); Apple's open-source xnu releases for the mach calls; this repository's current tree; black-box runs of 32-bit apps under 32Silicon and of host test programs.
- Not allowed: disassembling, decompiling or class-dumping any Apple binary; Apple source that was not published as open source; other reimplementations of these APIs (GNUstep, Darling, Wine, Executor and the like).
- **No host side effects.** Nothing here may change the user's settings or reach outside the process: no global font activation, no keychain is created, no device is opened headless, no dictionary or download is written anywhere but the file the guest names, and nothing reaches the network outside the loopback interface while `S32_NO_NETWORK` is set ([Phase 1](#13-the-no-network-switch)).
- Where this document is silent, follow the header comments and the public documentation. Where they are silent too, pick the simplest behaviour that keeps the API's documented invariants and record it under [Decisions](#decisions).
- Each phase is implemented on its own, with its tests renamed from `.expected.pending` to `.expected` in the commit that lands it. A test that covers several phases is renamed with its last phase.
- Hand-written bridges win over generated ones. After adding names, check that `tools/gen_c_bridges.py` no longer emits them, and leave `failure_values.h` alone: a hand-written bridge takes precedence over it.

## Model

These rules hold in every phase.

- **UPPs.** As in [`carbon-core.md`](carbon-core.md#model): `New…UPP(proc)` returns `proc`, `Dispose…UPP` does nothing, `Invoke…UPP(args…, upp)` calls the guest routine at `upp` with the same arguments (`cpu_call`) and returns its result (nothing for `void` routines). The 10.6 headers turn these into macros or inline functions under `__MACH__`, so programs import the symbols only when built with older headers; the tests call them through parenthesized names. The host-exported UPP routines of these headers (`NewURLNotifyUPP` and the other five URL Access routines) follow the same rule and are written by hand in their phase.
- **Parameter blocks.** A parameter-block call with a `NULL` completion routine is synchronous: it stores the result in the block's result field (`ICAHeader.err`, `SCSIHdr.scsiResult`) and returns it. With a completion routine, Image Capture calls return `noErr`, store the result in the header and call the completion routine with the block once, on the calling thread, before returning ("it returns 0 if the call is accepted for asynchronous processing and returns an error code in the header passed to the callback function", ICADevice.h). The SCSI Manager differs; see [Phase 5](#56-scsi-manager).
- **References.** Every opaque reference these APIs hand out (`URLReference`, the Dictionary Manager's IDs, references and iterators) is a guest token made with `handle_for_opaque` and never reused for another object, so a disposed reference is recognised as stale and gets the API's "invalid reference" error instead of reaching another object.
- **Errors.** A call that the class lists mark as a documented failure returns exactly the code given, changes nothing, and leaves every output parameter as it was unless the entry says otherwise.
- **Host-exported calls written by hand.** Some functions of these headers are still exported by the host but cannot simply be forwarded, because they share state or types with the new ones: the URL Access UPP routines, `ev_try_lock` and `ev_unlock`, the four host-exported Image Capture calls, `__MDItemCopyAttributesEllipsis1` and the `MDItem` calls the Phase 1 test needs, and the Apple Event descriptor calls of [Phase 7](#71-the-apple-event-descriptor-model). They are written in the phase named and are not counted in the tables.

## Phases

The phases go from what the most programs need to what the fewest do. Phases 2 and 3 are the Objective-C phases of [`objc-32bit.md`](objc-32bit.md).

| Phase | Area | C functions | Objective-C methods | Behaviour | Documented failure | Trivial | Bridge to host |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 | URL Access and the C bridges | 25 | 0 | 16 | 2 | 1 | 6 |
| 2 | AppKit and Foundation one-offs, `NSMenuView` | 0 | 73 | 34 | 8 | 15 | 16 |
| 3 | QTKit capture and additions | 0 | 98 | 81 | 0 | 17 | 0 |
| 4 | ATS and ATSUI leftovers | 24 | 0 | 10 | 0 | 12 | 2 |
| 5 | Obsolete managers | 236 | 0 | 11 | 161 | 64 | 0 |
| 6 | IOKit, IOSharedLock and mach | 20 | 0 | 6 | 8 | 1 | 5 |
| 7 | The Dictionary Manager | 45 | 0 | 44 | 0 | 1 | 0 |
| | | **350** | **171** | **202** | **179** | **111** | **29** |

## Phase 1: URL Access and the C bridges

### 1.1 The URL Access Manager

From the URL Access Manager Reference (the 2004 edition, which documents every function, and the 2008 edition, whose constants and result codes match) and `SecurityHI.framework/Headers/URLAccess.h`. "In Mac OS X, URLAccessAvailable is always available" and URLAccess.h defines `URLAccessAvailable()` as `true` for Mach-O, so the manager is present and does real transfers through the host. It "allows you to use any of the following protocols during download operations: File Transfer Protocol (FTP), Hypertext Transfer Protocol (HTTP), secure Hypertext Transfer Protocol (HTTPS), or a URL representing a local file (begins with file://)"; "For upload operations, you must use an FTP URL."

**References and schemes.**

- `URLNewReference(url, &ref)` parses the C string with `CFURLCreateWithBytes` (UTF-8, falling back to Mac Roman). A string that does not parse, or that has no scheme, is `kURLInvalidURLError` (-30773). The schemes `file`, `http` and `https` (in any case) are supported; any other scheme, `ftp` included, is `kURLUnsupportedSchemeError` (-30774) ("the transfer protocol is not supported"), because 32Silicon has no FTP client. On an error `*ref` is unchanged. Otherwise `*ref` is a new reference in `kURLNullState` with no transfer.
- `URLDisposeReference(ref)` aborts any transfer, frees the reference's buffers and makes the reference stale. `NULL` or a stale or unknown reference is `kURLInvalidURLReferenceError` (-30770), as it is for every call that takes a reference.
- A reference carries one transfer. `URLOpen`, `URLDownload` and `URLUpload` on a reference that has already been used ("Once you call URLDownload, you cannot use the same reference if you call URLDownload again") are `kURLInvalidCallError` (-30781). A call that fails before its transfer starts (an argument or scheme error) leaves the reference unused.

**States and events.** A transfer moves through the states of URLAccess.h; each change posts the event of the same number to the reference's queue (`kURLInitiatedEvent` 1, `kURLResourceFoundEvent` 4, `kURLDownloadingEvent` 5, `kURLDataAvailableEvent` 0x15, `kURLTransactionCompleteEvent` 6, `kURLErrorOccurredEvent` 7, `kURLAbortInitiatedEvent` 8, `kURLCompletedEvent` 9).

- A download to memory buffers (`URLOpen` with a `NULL` file spec): `kURLInitiatedState` when `URLOpen` is called; `kURLResourceFoundState` when the file is opened or the HTTP response headers arrive (the event is posted once); then `kURLDownloadingState` (its event is posted once, when the first data arrive); the state is `kURLDataAvailableState` whenever buffers hold data and `kURLDownloadingState` when they are empty, and `kURLDataAvailableEvent` is posted each time the buffers go from empty to non-empty; when all data have been transferred and the last buffer has been released, the state passes through `kURLTransactionCompleteState` to `kURLCompletedState`, posting both events.
- A download to a file (`URLOpen` with a file spec, `URLSimpleDownload`, `URLDownload`): the same without data-available and transaction-complete events ("your callback function will not be notified of data available and transaction completed events"): initiated, resource found, downloading, completed.
- An error: the state becomes `kURLErrorOccurredState`, then `kURLAbortingState` ("The stream enters this state from the kURLErrorOccurredState state"), then `kURLCompletedState`, posting 7, 8 and 9. `URLGetError` reports the error.
- `URLAbort(ref)` on a transfer that has not completed moves it to `kURLAbortingState` and then `kURLCompletedState`, posting 8 and 9, discards unreleased buffers, and makes `URLGetError` report `userCanceledErr` (-128). On a completed transfer it returns `noErr` and changes nothing; on a reference never opened it is `kURLInvalidCallError`.
- `kURLPercentEvent` is posted once for each whole percent of a transfer of known size; `kURLPeriodicEvent` at most once every 250 ms while a transfer runs; `kURLPropertyChangedEvent` once for each of `kURLResourceSize`, `kURLMIMEType` and `kURLResourceName` when they become known at resource found, with `callbackInfo->property` naming it; `kURLSystemEvent` is never posted (there are no dialogs).

**Delivery.** The transfer itself runs on a host thread. Events are delivered to the notification routine given to `URLOpen` only for the bits set in its event mask (bit `event - 1`), in the order they were posted, on the guest thread that makes one of these calls: `URLIdle` (every reference that thread opened), and `URLGetCurrentState`, `URLGetDataAvailable`, `URLGetBuffer`, `URLReleaseBuffer`, `URLGetError`, `URLGetProperty`, `URLGetPropertySize`, `URLAbort` (that reference). `URLOpen` itself delivers `kURLInitiatedEvent` before returning. The routine is called as `proc(userContext, event, &info)` with a guest `URLCallbackInfo`: `version` 0, `urlRef` the reference, `property` the property name for property events and `NULL` otherwise, `currentSize` the bytes transferred so far, `systemEvent` `NULL`. A call made from inside the routine does not deliver events again; they wait for the next call. `URLIdle` returns `noErr`.

**Transfers.**

- `URLSimpleDownload(url, destination, handle, flags, eventProc, userContext)` is `URLNewReference`, `URLDownload` and `URLDisposeReference`. `URLDownload(ref, destination, handle, flags, eventProc, userContext)` "does not return until the download is complete" and returns the transfer's final error (`noErr` on success). Exactly one of `destination` and `handle` must be non-`NULL`, else `paramErr`. A handle grows by the downloaded data, appended to what it holds ("create a zero-sized handle"). No dialog is ever shown: `kURLDisplayProgressFlag` and `kURLDisplayAuthFlag` are accepted and ignored, and `eventProc` is never called.
- **Destinations** (from the `destination` parameter and `kURLReplaceExistingFlag`): an `FSSpec` naming an existing folder receives a file named after the URL (`kURLResourceName`); if that name exists and the flag is clear, "a number is appended to the name before any extension" (`file.txt`, then `file1.txt`, `file2.txt`, …); with the flag it is replaced. An `FSSpec` naming an existing file is replaced with the flag and is `kURLDestinationExistsError` (-30772) without it ("If this bit is not set and the name of the file is specified and does exist"). An `FSSpec` naming no file in an existing folder is created; a missing folder is `dirNFErr` (-120). Only the data fork is written ("the data fork is downloaded but the resource fork is not"). On an error or abort the partly written file is removed unless `kURLDoNotDeleteOnErrorFlag` is set.
- **file:// URLs** read the local file's data fork. A missing file is `fnfErr` (-43) and creates nothing. A folder is copied (data forks only, recursively) into a file destination; with `kURLDirectoryListingFlag` the result is its listing instead: the names in byte order, each followed by a line feed. A folder into a handle without the listing flag is `paramErr`.
- **http:// and https:// URLs** go through the host's URL loading with an ephemeral configuration: no cache, cookie or credential store on disk, the system proxies. Cleartext HTTP must work as it did, so the request must not be refused by App Transport Security. The request uses `kURLHTTPRequestMethod` (default `GET`), `kURLHTTPUserAgent` (default `URL Access 1.0 (Macintosh; PPC)`, the reference's default), the extra header lines of `kURLHTTPRequestHeader` and the body of `kURLHTTPRequestBody`, with a `Content-Length` added for a body. Redirections are followed unless `kURLNoAutoRedirectFlag` is set, in which case the redirection response's own body is the result. A status of 401 or 407 is retried once with `kURLUserName` and `kURLPassword` when they are set, and is `kURLAuthenticationError` (-30776) otherwise; 404 and 410 are `fnfErr`; any other status of 400 or more, and a host that cannot be reached or refuses the connection, are `kURLServerBusyError` (-30775) ("a failed data transfer operation").
- `URLOpen(ref, fileSpec, flags, notifyProc, mask, userContext)` "starts a download or upload operation and returns control to your application immediately". It returns `noErr` for a valid reference and arguments; errors of the transfer itself arrive as events and through `URLGetError`. With a file spec the data go to the file (the rules above); with `NULL` they go to buffers.
- **Buffers.** `URLGetBuffer(ref, &buffer, &size)` hands out the next buffer: a guest block of at most 32,768 bytes holding data in the order received, valid until `URLReleaseBuffer(ref, buffer)` frees it. With no data waiting it returns `noErr`, a `NULL` buffer and size 0. `URLGetDataAvailable(ref, &size)` stores the bytes waiting in buffers not yet handed out. All three are `kURLInvalidCallError` for a reference not opened with `URLOpen` and a `NULL` file spec ("You should only call this function if you passed an invalid destination file"); `URLReleaseBuffer` is also `kURLInvalidCallError` for a pointer `URLGetBuffer` did not return or that was already released.
- **Uploads.** `URLSimpleUpload`, `URLUpload` and `URLOpen` with `kURLUploadFlag` are `kURLUnsupportedSchemeError` (-30774) for every URL: uploads "must use an FTP URL", and 32Silicon has no FTP client, so a file or HTTP URL has the wrong protocol and an FTP URL an unsupported one. Nothing is read or sent.
- `URLGetCurrentState(ref, &state)` stores the state; `URLGetError(ref, &err)` stores the transfer's error (`noErr` until one happens).

**Properties.** Names are the C strings of URLAccess.h (`"URLString"`, `"URLResourceSize"`, …); a leading `;`, as the 2008 reference prints them, is ignored. Types follow the reference: C strings are stored with their terminating zero, Pascal strings with their length byte.

| Property | Type | Value |
|---|---|---|
| `kURLURL` | C string | the URL as given; known at once |
| `kURLResourceSize` | `Size` | the file's size or the `Content-Length`; known at resource found when the size is known |
| `kURLLastModifiedTime` | `UInt32` | local seconds since 1904 ([`carbon-core.md`](carbon-core.md#model)) of the file's modification date or the `Last-Modified` header |
| `kURLMIMEType` | Pascal string | the response's MIME type, or for files the host's preferred MIME type for the extension |
| `kURLFileType`, `kURLFileCreator` | `OSType` | what `URLGetFileInfo` gives for `kURLResourceName` |
| `kURLCharacterSet` | Pascal string | the `charset` of an HTTP `Content-Type`; not known for files |
| `kURLResourceName` | Pascal string | the last path component of the final URL, percent-decoded, or `untitled` when it is empty |
| `kURLHost` | Pascal string | the URL's host; empty for `file://` |
| `kURLAuthType` | `UInt32` | `kUserNameAndPasswordFlag` |
| `kURLUserName`, `kURLPassword` | Pascal string | settable; empty until set |
| `kURLStatusString` | Pascal string | `Initiating`, `Downloading`, `Completed`, `Error` or `Aborted`, following the state |
| `kURLIsSecure` | `Boolean` | true for `https` |
| `kURLTotalItems` | `UInt32` | 1, or the number of files of a copied folder |
| `kURLHTTPRequestMethod`, `kURLHTTPRequestHeader`, `kURLHTTPUserAgent` | C string | settable |
| `kURLHTTPRequestBody` | bytes | settable ("a buffer of data") |
| `kURLHTTPRespHeader` | C string | the status line and the response header fields, each line ending in CR LF, then an empty line; field order unspecified |
| `kURLHTTPRedirectedURL` | C string | the final URL after redirections |
| `kURLCertificate`, `kURLSSLCipherSuite`, `kURLConnectTimeout` | | never known |

`URLGetPropertySize(ref, name, &size)` stores the size; a property not known yet stores -1 and is `kURLPropertyNotYetKnownError` (-30777), an unknown name is `kURLUnknownPropertyError` (-30778). `URLGetProperty(ref, name, buffer, size)` copies the value; a buffer smaller than the value is `kURLPropertyBufferTooSmallError` (-30779) and copies nothing. `URLSetProperty(ref, name, buffer, size)` accepts only the six settable properties ("You can only set property values identified by the constants kURLPassword, kURLUserName, kURLHTTPRequestMethod, kURLHTTPRequestHeader, kURLHTTPRequestBody, and kURLHTTPUserAgent"); any other known name is `kURLUnsettablePropertyError` (-30780), an unknown one `kURLUnknownPropertyError`. Setting a property after the transfer started is `kURLInvalidCallError`.

**File information.** `URLGetFileInfo(name, &type, &creator)` maps a file name's extension: `.txt` and `.text` are `'TEXT'` and `'ttxt'` (the reference's example, "jane.txt"); other extensions take the host's `OSType` tag for the extension's type identifier (`UTTypeCopyPreferredTagWithClass` with `kUTTagClassOSType`) and creator `'????'`; a name without a known extension is `'????'` and `'????'`. It always returns `noErr`.

**Version.** `URLGetURLAccessVersion(&v)` stores `0x02038000`, version 2.0.3 final in `NumVersion` form, the last version the reference documents.

### 1.2 How this fits the existing code

No URL Access function is bridged today. The host's six UPP routines are written by hand with the UPP rule. The HTTP transfers share nothing with the CFNetwork bridges of `cf_stream.c`, but they obey the same no-network rule (1.3).

### 1.3 The no-network switch

`S32_NO_NETWORK=1` (set by `tests/run_tests.py`, `tests/games.py` and `tools/harness.py`) refuses every `AF_INET` and `AF_INET6` socket the guest asks for, so a test cannot serve itself on the loopback interface, and the host-side transfers bridges make (`CFReadStreamCreateForHTTPRequest`, `CFStreamCreatePairWithSocketToNetService` and the URL Access transfers of this phase) are not covered at all. This phase changes the switch to mean "nothing leaves the machine":

- the guest's `socket` succeeds; its `connect`, `sendto` and `sendmsg` to an address outside `127.0.0.0/8` and `::1`, and its `bind` to an address that is neither loopback nor the wildcard, fail with `EACCES`; a socket bound to the wildcard address is bound to the loopback address instead;
- every host-side transfer a bridge starts for the guest refuses a host that does not resolve to a loopback address before connecting: URL Access transfers fail with `kURLServerBusyError`, CFNetwork streams with a stream error in `kCFStreamErrorDomainPOSIX` with `EACCES`, without any packet leaving the machine.

The URL Access test serves HTTP itself on `127.0.0.1` and checks the refusal last.

### 1.4 The C bridges

- **`CFHTTPReadStreamSetRedirectsAutomatically(stream, flag)`** is `CFReadStreamSetProperty(stream, kCFStreamPropertyHTTPShouldAutoredirect, flag ? kCFBooleanTrue : kCFBooleanFalse)` on the host stream (CFHTTPStream.h: "Use the kCFStreamPropertyHTTPShouldAutoredirect property above instead"). A guest value that is not a stream does nothing.
- **`CFHTTPReadStreamSetProxy(stream, host, port)`** sets `kCFStreamPropertyHTTPProxy` to a dictionary of `kCFStreamPropertyHTTPProxyHost` (the host string) and `kCFStreamPropertyHTTPProxyPort` (a `CFNumber` of `port`, a `CFIndex` widened from 32 bits). A `NULL` host removes the property.
- **`CFSocketStreamPairSetSecurityProtocol(read, write, protocol)`** sets `kCFStreamPropertySocketSecurityLevel` on both streams to the level CFSocketStream.h names for the protocol: `kCFStreamSocketSecurityNone` → `kCFStreamSocketSecurityLevelNone`, `…SSLv2` → `…LevelSSLv2`, `…SSLv3` → `…LevelSSLv3`, `…SSLv23` → `…LevelNegotiatedSSL`, `…TLSv1` → `…LevelTLSv1`. It returns true only when both `CFReadStreamSetProperty` and `CFWriteStreamSetProperty` accepted the value ("Returns TRUE if the settings were placed on the stream"); any other protocol value, or a stream that is not a stream, returns false and sets nothing. Either stream may be `NULL`, in which case only the other is set and its result is returned.
- **`MDItemCopyAttributeList(item, name, …)`** reads `CFStringRef` names from the guest's variable arguments until a `NULL` and returns `MDItemCopyAttributes(item, names)` of the host item: a dictionary with no pair for a missing or unreadable attribute, `NULL` on failure or for a `NULL` item. `__MDItemCopyAttributesEllipsis1`, which the 10.6 header's macro calls with the `NULL` appended, is host-exported and written by hand the same way. So that items exist, this phase also bridges the host-exported `MDItemCreate`, `MDItemCreateWithURL`, `MDItemCopyAttribute`, `MDItemCopyAttributes` and `MDItemCopyAttributeNames` (CF objects in and out, not counted).
- **`KCMakeKCRefFromFSSpec(spec, &kc)`** converts the guest FSSpec to a path ([`file-manager.md`](file-manager.md), `s32_spec_path`) and returns `SecKeychainOpen(path, &kc)` with the keychain as a CF handle (`KCRef` is `SecKeychainRef`; "Use the SecKeychainOpen function in Keychain Services instead"). `SecKeychainOpen` makes a reference to a keychain that "might not currently exist", so nothing is created. A spec that does not convert is `errKCNoSuchKeychain` (-25294); `NULL` arguments are `paramErr`.
- **`SSLGetTrustedRoots(context, &roots)`** is `SSLCopyTrustedRoots` on the host context the guest's `SSLContextRef` handle stands for, followed by `CFRetain` of every certificate in the array, because the deprecated call's contract is "Caller must CFRelease the returned CFArray and each SecCertificateRef in the array". A context that is not a host Secure Transport context (none exist until the host-exported `SSLNewContext` is bridged) is `paramErr` (-50), with `*roots` unchanged.

### Phase 1 functions

**Behaviour** (16): `URLAbort`, `URLDisposeReference`, `URLDownload`, `URLGetBuffer`, `URLGetCurrentState`, `URLGetDataAvailable`, `URLGetError`, `URLGetFileInfo`, `URLGetProperty`, `URLGetPropertySize`, `URLIdle`, `URLNewReference`, `URLOpen`, `URLReleaseBuffer`, `URLSetProperty`, `URLSimpleDownload`.
**Documented failure** (2): `URLSimpleUpload`, `URLUpload`.
**Trivial** (1): `URLGetURLAccessVersion`.
**Bridge to host** (6): `MDItemCopyAttributeList`, `CFHTTPReadStreamSetProxy`, `CFHTTPReadStreamSetRedirectsAutomatically`, `CFSocketStreamPairSetSecurityProtocol`, `KCMakeKCRefFromFSSpec`, `SSLGetTrustedRoots`.

Host-exported, written by hand here: `NewURLNotifyUPP`, `NewURLSystemEventUPP`, `DisposeURLNotifyUPP`, `DisposeURLSystemEventUPP`, `InvokeURLNotifyUPP`, `InvokeURLSystemEventUPP`, `__MDItemCopyAttributesEllipsis1`, `MDItemCreate`, `MDItemCreateWithURL`, `MDItemCopyAttribute`, `MDItemCopyAttributes`, `MDItemCopyAttributeNames`.

### Phase 1 tests

`longtail_urlaccess.c` and `longtail_bridges.c`.

## Phases 2 and 3: Objective-C

Specified in [`objc-32bit.md`](objc-32bit.md): Phase 2 is `NSMenuView` and the AppKit, Foundation, WebKit, Image Capture Core and ImageKit one-offs; Phase 3 is QTKit's capture classes, `QTSampleBuffer`, `QTFormatDescription`, `QTCompressionOptions`, the SMPTE additions, `QTMovieLayer` and the remaining `QTMovieView` actions.

## Phase 4: ATS and ATSUI leftovers

From the 10.6 `ATSUnicodeObjects.h`, `ATSUnicodeDrawing.h`, `ATSUnicodeFonts.h`, `ATSUnicodeFlattening.h`, `ATSUnicodeGlyphs.h`, `ATSFont.h`, `ATSTypes.h`, `ATSLayoutTypes.h` and `SFNTLayoutTypes.h`, the ATSUI Reference (2009) and its deprecation appendix, the 2004 Legacy ATSUI Reference and the ATS for Fonts Reference. Everything here works on the ATSUI model of [`text-drawing.md`](text-drawing.md) (`src/bridge/atsui.c`: styles and layouts are handles, measurements and drawing come from CoreText); the host's own ATSUI exports do not work on macOS 27, so nothing here is forwarded to them.

### 4.1 Handle text

- **`ATSUCreateTextLayoutWithTextHandle(text, offset, length, total, runs, runLengths, styles, &layout)`** is `ATSUCreateTextLayoutWithTextPtr` with the text read from the handle's block each time the layout is measured or drawn, so a handle that moves or grows is followed. The checks and run rules are the pointer form's ("iTextOffset + iTextLength must be less than or equal to the value of the iTextTotalLength parameter"; `kATSUToTextEnd` for the last run). A `NULL` or empty handle is `paramErr`.
- **`ATSUSetTextHandleLocation(layout, text, offset, length, total)`** is `ATSUSetTextPointerLocation` for a handle: it "overrides the previously associated text, as well as clearing the object's layout caches", and keeps the style runs as the pointer form does.

### 4.2 Measuring and highlighting

- **`ATSUMeasureText(layout, start, length, &before, &after, &ascent, &descent)`** stores exactly what `ATSUGetUnjustifiedBounds` stores for the same range, ignoring every line and layout control ("ignores any previously set line attributes such as line rotation, flushness, justification, ascent, and descent"). Each output may be `NULL`. A range outside the text is `kATSUInvalidTextRangeErr`, an invalid layout `kATSUInvalidTextLayoutErr`.
- **`ATSUGetTextHighlight(layout, x, y, start, length, region)`** sets the QuickDraw region to "the screen region that ATSUI would normally highlight": for the range of one line, the rectangle from `x + before` to `x + after` horizontally and from `y - ascent` to `y + descent` vertically, with `before`, `after`, `ascent` and `descent` the `ATSUGetUnjustifiedBounds` values of the range, in the port's coordinates (y down) whatever context the layout draws into, rounded outward to whole pixels. `kATSUUseGrafPortPenLoc` for both coordinates takes the current port's pen. An empty range gives an empty region. The region handle must be valid (`paramErr` otherwise); `kATSUFromTextBeginning` and `kATSUToTextEnd` mean the whole text.

### 4.3 Baselines

**`ATSUCalculateBaselineDeltas(style, baselineClass, deltas)`** fills the 32 `Fixed` entries of a `BslnBaselineRecord` with each baseline's distance from the given one, "Positive values indicate baselines above the default baseline". With the style's font at the style's size, ascent `A`, descent `D` (positive) and x-height `X` from CoreText, the baselines' heights above the Roman baseline are: `kBSLNRomanBaseline` 0, `kBSLNIdeographicCenterBaseline` `(A - D) / 2`, `kBSLNIdeographicLowBaseline` `-D`, `kBSLNHangingBaseline` `A`, `kBSLNMathBaseline` `X / 2`; entries 5 to 31 are 0. Each entry is that height minus the height of `baselineClass`; `kBSLNNoBaselineOverride` (255) means the Roman baseline. Another class above 31 is `paramErr`; an invalid style `kATSUInvalidStyleErr`.

### 4.4 Tracking

**`ATSUCountFontTracking(font, orientation, &count)`** reads the font's `'trak'` table (`CTFontCopyTable`; its layout is the TrueType Reference Manual's: version, format, then the offsets of the horizontal and vertical track data, each a count of tracks, a count of sizes, a size table offset and per track a `Fixed` track value, a name index and an offset) and stores the number of tracks for `kATSUStronglyHorizontal` (0) or `kATSUStronglyVertical` (1); 0 when the font has no table or no data for that orientation. **`ATSUGetIndFontTracking(font, orientation, index, &value, &nameCode)`** stores the track's value and its name index (a `FontNameCode`); an index at or past the count is `paramErr`. An `ATSUFontID` that names no font is `kATSUInvalidFontErr` for both.

### 4.5 Style flattening into handles

**`ATSUCopyToHandle(style, handle)`** resizes the handle to a private record of the style's attributes: the four bytes `'s32a'`, a 32-bit count, then for each set attribute its tag, its size and its bytes (big-endian integers, values as stored). **`ATSUPasteFromHandle(style, handle)`** sets the attributes such a record holds on the style, as `ATSUSetAttributes` does; a handle that does not start with the record's signature or is truncated is `kATSUBadStreamErr` (-8902) and changes nothing. The reference calls both unsuitable for exchanging style data ("this function does not produce the correct data format"), so the record is only for the process's own round trips.

### 4.6 Drawing glyph information

**`ATSUDrawGlyphInfo(array, location)`** draws `array->numGlyphs` glyphs of `array->glyphs` into the layout `array->layout`'s destination (its `kATSUCGContextTag` context, otherwise the current QuickDraw port), each in its style's colour as `ATSUDrawText` would draw it: glyph `k` is the glyph `glyphID` of its `style`'s font at the style's size, with its origin at `location.x + idealX` and `location.y + deltaY` in the destination's coordinates (y up in a context, y down in a port). Zero glyphs draw nothing and return `noErr`; a `NULL` or invalid layout is `kATSUInvalidTextLayoutErr`. The `ATSUGlyphInfoArray` layout is ATSUnicodeTypes.h's (`layout`, `numGlyphs`, then 24-byte `ATSUGlyphInfo` entries).

### 4.7 Global fallbacks, idling and UPPs

- `ATSUSetFontFallbacks(count, fonts, method)` keeps one process-wide fallback list and method ("global to the process"); `kATSUDefaultFontFallbacks` (0) to `kATSUSequentialFallbacksExclusive` (3) are accepted, any other method is `paramErr`, a font that names none is `kATSUInvalidFontErr`, and nothing changes on an error. `ATSUGetFontFallbacks(max, fonts, &method, &actual)` copies at most `max` fonts and stores the full count in `*actual` ("This value may be greater than that passed"). At start the list is empty and the method `kATSUDefaultFontFallbacks`. Text drawing uses the list when transient font matching is on and the method is not the default: the listed fonts are tried in order before (`kATSUSequentialFallbacksPreferred`) or instead of (`…Exclusive`) CoreText's cascade; `kATSULastResortOnlyFallback` uses only the last-resort font.
- `ATSUIdle(layout)` returns `noErr` ("In Mac OS X, the function ATSUIdle does nothing").
- The Font Manager filter UPPs and the direct-layout override UPPs follow the UPP rule.

### 4.8 ATS font files

- **`ATSFontActivateFromFileSpecification(spec, context, format, reserved, options, &container)`** converts the FSSpec to a host `FSRef` and calls the host's `ATSFontActivateFromFileReference` with `kATSFontContextLocal` whatever context is asked for, so a guest can never activate a font for other applications. A spec that names no file is `fnfErr` and leaves `*container` unchanged. The container is a guest handle for the host `ATSFontContainerRef`.
- **`ATSFontGetFileSpecification(font, &spec)`** gets the host `FSRef` with `ATSFontGetFileReference`, converts its path to a guest FSSpec through the File Manager model and returns the host's result.

### Phase 4 functions

**Behaviour** (10): `ATSUCalculateBaselineDeltas`, `ATSUCreateTextLayoutWithTextHandle`, `ATSUSetTextHandleLocation`, `ATSUGetTextHighlight`, `ATSUMeasureText`, `ATSUCountFontTracking`, `ATSUGetIndFontTracking`, `ATSUCopyToHandle`, `ATSUPasteFromHandle`, `ATSUDrawGlyphInfo`.
**Trivial** (12): `DisposeFMFontCallbackFilterUPP`, `DisposeFMFontFamilyCallbackFilterUPP`, `InvokeFMFontCallbackFilterUPP`, `InvokeFMFontFamilyCallbackFilterUPP`, `NewFMFontCallbackFilterUPP`, `NewFMFontFamilyCallbackFilterUPP`, `ATSUGetFontFallbacks`, `ATSUIdle`, `ATSUSetFontFallbacks`, `DisposeATSUDirectLayoutOperationOverrideUPP`, `InvokeATSUDirectLayoutOperationOverrideUPP`, `NewATSUDirectLayoutOperationOverrideUPP`.
**Bridge to host** (2): `ATSFontActivateFromFileSpecification`, `ATSFontGetFileSpecification`.

The other ATSUI functions of these headers are host-exported but broken on the host; they are outside this list and stay as they are.

### Phase 4 tests

`longtail_atsui.c`.

## Phase 5: Obsolete managers

Each of these managers depended on something 32Silicon does not have and cannot honestly fake: an HTML engine with QuickDraw controls, network-service plug-ins, FontSync's font profiles, a Japanese morphological analysis engine, Image Capture device modules, CSSM key-recovery modules, AppleScript components, and a SCSI bus. Each section says which documented result tells the program so.

### 5.1 HTML Rendering Library

`hrHTMLRenderingLibNotInstalledErr` (-5360) is documented as "The HTML Rendering Library is not available", which is exactly the situation: the library was deprecated in 10.4 in favour of WebKit and 32Silicon has no HTML renderer for Carbon ports. Every call that needs the renderer or a reference returns it. Under Mach-O, HTMLRendering.h defines `HRHTMLRenderingLibAvailable()` as `true`, so programs only learn this from the first call; `HRGetHTMLRenderingLibVersion` returning the same error is the earliest place.

| Function | Result |
|---|---|
| `HRGetHTMLRenderingLibVersion`, `HRNewReference`, `HRNewReferenceInWindow`, `HRDisposeReference`, `HRSetGrafPtr`, `HRSetWindowRef`, `HRSetEmbeddingControl`, `HRActivate`, `HRDeactivate`, `HRDraw`, `HRDrawInPort`, `HRSetRenderingRect`, `HRGetRenderedImageSize`, `HRGetRenderedImageSize32`, `HRScrollToLocation`, `HRScrollToImageLocation32`, `HRForceQuickdraw`, `HRSetScrollbarState`, `HRSetDrawBorder`, `HRSetGrowboxCutout`, `HRGoToFile`, `HRGoToURL`, `HRGoToAnchor`, `HRGoToPtr`, `HRGoToFSRef`, `HRGoToCFURL`, `HRGoToAnchorCFString`, `HRGoToData`, `HRGetRootURL`, `HRGetBaseURL`, `HRGetHTMLURL`, `HRGetTitle`, `HRGetHTMLFile`, `HRGetRootURLAsCFString`, `HRGetBaseURLAsCFString`, `HRGetHTMLURLAsCFURL`, `HRGetTitleAsCFString`, `HRGetHTMLFileAsFSRef` | `hrHTMLRenderingLibNotInstalledErr` (-5360); outputs unchanged |
| `HRFreeMemory(n)` | 0: no cache memory to free ("how many bytes of cache memory the HTML Rendering Library makes available") |
| `HRIsHREvent(event)` | false ("Returns true if the HTML Rendering Library handles the specified event") |
| `HRScreenConfigurationChanged()` | nothing |

The six utilities do not need a renderer and work ("Converting URL and FSSpec Data"):

- `HRUtilCreateFullCFURL(root, link, &url)` returns a new absolute `CFURL`: `link` resolved against `root` (`CFURLCreateWithString(NULL, link, rootURL)` then `CFURLCopyAbsoluteURL`), "Fully qualified URL is returned after attaching a link string to the root". A root that does not parse is `paramErr`; `*url` is unchanged on an error.
- `HRUtilCreateFullURL(root, link, handle)` does the same with C strings and stores the absolute URL in the handle as a C string; "The HTML Rendering Library resizes the handle and terminates the C string with a NULL character". A `NULL` handle is `paramErr`.
- `HRUtilGetFSRefFromURL(root, link, &ref)` and `HRUtilGetFSSpecFromURL(root, link, &spec)` resolve the URL as above; it must be a `file://` URL (else `paramErr`), and its path gives the FSRef or FSSpec through the File Manager model. "If File does not exist, fnfErr is returned"; the FSSpec form fills the spec of a missing file in an existing folder, as `FSMakeFSSpec` does, and still returns `fnfErr`.
- `HRUtilGetURLFromFSRef(&ref, &url)` returns a new `file://` CFURL for the FSRef's path (a folder's ends in `/`); `HRUtilGetURLFromFSSpec(&spec, handle)` stores the same URL as a C string in the handle. An invalid FSRef or FSSpec is the File Manager's error (`fnfErr`, `nsvErr`, `paramErr`).

The 18 UPP routines follow the UPP rule; the 12 `HRRegister…UPP` and `HRUnregister…UPP` calls do nothing, since no reference exists to attach a callback to.

### 5.2 Network Services Location Manager and its dialog

NSL needed plug-ins for each discovery protocol; "The Network Services Location Manager has been deprecated as of Mac OS v10.4. You should use Bonjour instead", and 32Silicon has none. NSLCore.h's `kNSLInitializationFailed` (-4200) is commented "UNABLE TO INITIALIZE THE MANAGER!!!!! DO NOT CONTINUE!!!!", the honest answer to `NSLOpenNavigationAPI`; every call that needs an open client or request then gets `kNSLNotInitialized` (-4199), the code the reference lists first for nearly every call. `NSLError` results are returned as the two-word structure `{theErr, theContext}` in `eax:edx` with `theContext` 0.

| Function | Result |
|---|---|
| `NSLOpenNavigationAPI(&client)` | `kNSLInitializationFailed`; `*client` unchanged |
| `NSLCloseNavigationAPI(client)` | nothing |
| `NSLPrepareRequest`, `NSLStartNeighborhoodLookup`, `NSLStartServicesLookup`, `NSLCancelRequest`, `NSLDeleteRequest`, `NSLAddServiceToServicesList`, `NSLStandardRegisterURL`, `NSLStandardDeregisterURL` | `{kNSLNotInitialized, 0}` (an `NSLError`) |
| `NSLMakeServicesRequestPB`, `NSLParseServicesRequestPB`, `NSLParseServiceRegistrationPB`, `NSLNewThread`, `NSLDisposeThread` | `kNSLNotInitialized`; outputs unchanged |
| `NSLGetNameFromNeighborhood(n, &name, &length)` | nothing; outputs unchanged |
| `NSLMakeNewServicesList(list)` | `NULL` ("returns NULL if … the Network Services Location Manager is not initialized") |
| `NSLMakeNewNeighborhood(name, protocols)`, `NSLCopyNeighborhood(n)` | `NULL` ("NULL on failure") |
| `NSLDisposeServicesList(list)` | nothing |
| `NSLGetNeighborhoodLength(n)` | 0 |
| `NSLGetNextUrl`, `NSLGetNextNeighborhood` | false ("FALSE indicates that there are no more"); outputs unchanged |
| `NSLServiceIsInServiceList(list, type)` | false |
| `NSLStandardGetURL(options, eventProc, context, filter, types, &url)` | `kNSLUILibraryNotAvailable` (-4174, "The NSL UI Library needs to be in the Extensions Folder"); `*url` is set to `NULL`, as for a cancelled dialog; no dialog is shown |
| `NSLSaveURLAliasToFolder(folderType, url, name)` | `kNSLUILibraryNotAvailable`; no file is written |

Behaviour, documented in the reference and independent of the manager:

- `NSLHexEncodeText(raw, rawLength, out, &outLength, &changed)` copies `raw`, writing each byte from `0x01` to `0x1F`, `0x7F` to `0xFF`, each of `< > " # { } | \ ^ ~ [ ]` and each of `; / ? : @ = % &` and the space as `%` followed by two upper-case hexadecimal digits ("Kevs G3" contains "a character that is not allowed"). On input `*outLength` is the buffer's capacity; a result that does not fit is `kNSLBufferTooSmallForData` (-4187) and changes nothing. On success `*outLength` is the result's length and `*changed` whether anything was encoded.
- `NSLHexDecodeText(encoded, length, out, &outLength, &changed)` replaces each `%` and two hexadecimal digits (either case) by the byte; other bytes are copied, `*outLength` is the capacity on input and the length on output, `kNSLBufferTooSmallForData` as above.
- `NSLGetServiceFromURL(url, &service, &length)` stores a pointer into `url` at its start and the number of bytes before the first `:` ("if the URL is http://www.apple.com, the service portion of that URL is http"); a URL without `:` is `kNSLBadURLSyntax` (-4172).
- `NSLErrorToString(err, problem, solution)` writes into the two 256-byte buffers, for a result code from -4200 to -4170 (and `kNSLDuplicateSearchInProgress`, `kNSLUserCanceled`), the code's constant name as the problem and an empty solution, and returns `noErr`. "If the value of the theContext field … is zero and the theErr field contains a result code that is not within the range of Network Services Location Manager result codes, this function returns kNSLBadReferenceErr" (-4195); with a non-zero context such a code gets the decimal number as its problem string.
- `NSLGetErrorStringsFromResource(err, spec, resID, problem, solution)` "is obsolete in X. It will ignore the fileSpecPtr and errorResID parameters and return the standard error strings": it is `NSLErrorToString` for `{err, 0}`.

Trivial: `NSLLibraryVersion()` returns `0x00010000`; `NSLContinueLookup` returns `{noErr, 0}` ("This function is deprecated in Mac OS X and returns without performing any work"); `NSLFreeNeighborhood`, `NSLFreeTypedDataPtr` and `NSLFreeURL` free nothing (nothing of theirs can exist) and return `NULL`; `NSLGetDefaultDialogOptions(&options)` fills `version` 0, `dialogOptionFlags` `kNSLDefaultNSLDlogOptions` and four empty strings ("or null string for default") and returns `noErr`; the 12 UPP routines follow the UPP rule.

### 5.3 FontSync

FontSync built and matched font profiles from font data. `FNSEnabled` "If true, your application can perform FontSync operations"; 32Silicon cannot, so it returns false and every call fails without touching any font or file. `FNSMatchDefaultsGet()` returns `kFNSMatchAll` (`0xFFFFFFFF`), the documented answer "If there is no preferences file".

| Function | Result |
|---|---|
| `FNSEnabled()` | false |
| `FNSSysInfoGet(&info)` | when `iSysInfoVersion` is `kFNSCurSysInfoVersion` (1), stores 0 in `oFeatures`, the four version fields and `oFontSyncVersion` (no FontSync); otherwise changes nothing |
| `FNSReferenceCreate`, `FNSReferenceCreateFromFamily`, `FNSReferenceUnflatten`, `FNSProfileCreate`, `FNSProfileCreateWithFSRef`, `FNSProfileOpen`, `FNSProfileOpenWithFSRef` | `unimpErr` (-4); outputs unchanged |
| `FNSReferenceDispose`, `FNSReferenceGetVersion`, `FNSReferenceMatch`, `FNSReferenceMatchFamilies`, `FNSReferenceMatchFonts`, `FNSReferenceFlatten`, `FNSReferenceFlattenedSize`, `FNSReferenceGetFamilyInfo`, `FNSReferenceCountNames`, `FNSReferenceGetIndName`, `FNSReferenceFindName` | `kFNSInvalidReferenceErr` (-29580, "ref. was NULL or otherwise bad"): no reference can exist |
| `FNSProfileClose`, `FNSProfileGetVersion`, `FNSProfileCompact`, `FNSProfileClear`, `FNSProfileAddReference`, `FNSProfileRemoveReference`, `FNSProfileRemoveIndReference`, `FNSProfileCountReferences`, `FNSProfileGetIndReference`, `FNSProfileMatchReference` | `kFNSInvalidProfileErr` (-29582, "profile is NULL or otherwise bad"): no profile can exist |

### 5.4 Language Analysis Manager

"This version of the Language Analysis Manager works only with a Japanese analysis engine"; none is installed under 32Silicon, so there are no environments. `LALibraryVersion()` returns `0x01528000`, as Mac OS X 10.7.5 does.

| Function | Result |
|---|---|
| `LAGetEnvironmentList(max, &count, list)` | `noErr`, `*count` 0, nothing stored in `list` |
| `LAGetEnvironmentRef`, `LAGetEnvironmentName`, `LACreateCustomEnvironment`, `LADeleteCustomEnvironment`, `LAOpenAnalysisContext`, `LAOpenDictionary`, `LACloseDictionary`, `LAListAvailableDictionaries`, `LAAddNewWord` | `laEnvironmentNotFoundErr` (-6986, the environment "can't be found"); outputs unchanged |
| `LACloseAnalysisContext`, `LAGetMorphemes`, `LAShiftMorphemes`, `LAResetAnalysis`, `LAMorphemeAnalysis`, `LAContinuousMorphemeAnalysis`, `LATextToMorphemes` | `paramErr` (-50): no analysis context can exist |

### 5.5 Image Capture's C API

The 32-bit ICA calls talked to device modules through the Image Capture extension. 32Silicon has no device modules, so its device list is empty: the device list object exists and has no children, and every call that names any other object or session fails with the code ICAApplication.h gives for it.

- **`ICAGetDeviceList(&pb, completion)`** (host-exported, written here) stores a fixed non-zero `ICAObject` for the device list in `pb.object` and returns `noErr`. **`ICACopyObjectPropertyDictionary(&pb, completion)`** (host-exported, written here) stores, for that object, a new dictionary with `kICADevicesArrayKey` mapped to an empty array; for any other object it is `kICAInvalidObjectErr`. **`ICACopyObjectThumbnail`** and **`ICADownloadFile`** (host-exported, written here) are `kICAInvalidObjectErr` for every object.

| Function | Result |
|---|---|
| `ICAOpenSession`, `ICAScannerOpenSession`, `ICACopyObjectData`, `ICAObjectSendMessage`, `ICAUploadFile`, `ICAUnloadDeviceModule`, `ICASendNotification`, `ICASendNotificationAndWaitForReply`, `ICDNewObject`, `ICDDisposeObject` | `kICAInvalidObjectErr` (-9905): no object other than the device list exists; outputs unchanged |
| `ICACloseSession`, `ICAScannerCloseSession`, `ICAScannerInitialize`, `ICAScannerGetParameters`, `ICAScannerSetParameters`, `ICAScannerStatus`, `ICAScannerStart` | `kICAInvalidSessionErr` (-9921, "The specified session is not valid") |
| `ICAImportImage(&pb, completion)` | `kICADeviceNotFoundErr` (-9901, "The specified device is not found"); `*pb.importedImages` unchanged; no panel (the header's "a panel saying that there's no device connected" is not shown) |
| `ICALoadDeviceModule(&pb, completion)` | `kICADeviceNotFoundErr`: no device module can be loaded |

`ICARegisterForEventNotification` returns `noErr` and keeps nothing (no event can occur); `ICAShowDeviceBrowser(options)` returns `noErr` and shows nothing. Every result is also stored in `pb.header.err`, and the completion rule of the [Model](#model) applies.

### 5.6 SCSI Manager

"The SCSI Manager is deprecated in Mac OS X v10.2 and later. You should use I/O Kit", and 32Silicon exposes no SCSI bus. **`SCSIAction(pb)`** stores `scsiFunctionNotAvailable` (-7871, "The requ. func is not available") in `pb->scsiResult` and returns it, for every function code; the completion routine is never called, as the reference says of any error ("the request was not queued and the completion routine will not be called"). The three UPP routines follow the UPP rule.

### 5.7 CSSM key recovery and service-provider calls

Apple's CDSA documentation lists the services Mac OS X implements and key recovery is not among them; the SPI calls and `ModuleManagerAuthenticate` are what CSSM calls in its plug-in modules, and no CSSM module runs in a guest. All 20 return `CSSMERR_CSSM_FUNCTION_NOT_IMPLEMENTED` (`0x80010007`, `CSSM_CSSM_BASE_ERROR + CSSM_ERRCODE_FUNCTION_NOT_IMPLEMENTED` from cssmerr.h) and change nothing.

### 5.8 OSA and AppleScript debugging

The nine OSA UPP routines follow the UPP rule. The AppleScript debugging calls of ASDebugging.h (`ASGetHandler`, `ASSetHandler`, `ASGetProperty`, `ASSetProperty`, `ASGetAppTerminology`, `OSAGetAppTerminology`) take a scripting component instance; 32Silicon's Component Manager has no scripting components, so every instance is invalid and they return `badComponentInstance` (`0x80008001`), what Inside Macintosh gives "If you specify an invalid connection as a parameter to a component routine" and what OSA.h lists for "invalid scripting component instance". Outputs are unchanged. When a scripting component exists, the four handler and property calls become the OSA calls they are the old names of ("Use OSAGetHandler instead").

### 5.9 Ink

**`InkTextInsertAlternatesInMenu(text, menu, after)`** returns 0 and leaves the menu untouched ("Returns 0 if the operation is not successful"; "If there are no text alternates, the menu will be untouched"): no `InkTextRef` can reach a guest, since no handwriting is recognised for it.

### Phase 5 functions

**Behaviour** (6, HTMLRendering.h): `HRUtilCreateFullCFURL`, `HRUtilCreateFullURL`, `HRUtilGetFSRefFromURL`, `HRUtilGetFSSpecFromURL`, `HRUtilGetURLFromFSRef`, `HRUtilGetURLFromFSSpec`.
**Behaviour** (5, NSLCore.h): `NSLErrorToString`, `NSLGetErrorStringsFromResource`, `NSLGetServiceFromURL`, `NSLHexDecodeText`, `NSLHexEncodeText`.
**Documented failure** (41, HTMLRendering.h): `HRActivate`, `HRDeactivate`, `HRDisposeReference`, `HRDraw`, `HRDrawInPort`, `HRForceQuickdraw`, `HRFreeMemory`, `HRGetBaseURL`, `HRGetBaseURLAsCFString`, `HRGetHTMLFile`, `HRGetHTMLFileAsFSRef`, `HRGetHTMLRenderingLibVersion`, `HRGetHTMLURL`, `HRGetHTMLURLAsCFURL`, `HRGetRenderedImageSize`, `HRGetRenderedImageSize32`, `HRGetRootURL`, `HRGetRootURLAsCFString`, `HRGetTitle`, `HRGetTitleAsCFString`, `HRGoToAnchor`, `HRGoToAnchorCFString`, `HRGoToCFURL`, `HRGoToData`, `HRGoToFSRef`, `HRGoToFile`, `HRGoToPtr`, `HRGoToURL`, `HRIsHREvent`, `HRNewReference`, `HRNewReferenceInWindow`, `HRScreenConfigurationChanged`, `HRScrollToImageLocation32`, `HRScrollToLocation`, `HRSetDrawBorder`, `HRSetEmbeddingControl`, `HRSetGrafPtr`, `HRSetGrowboxCutout`, `HRSetRenderingRect`, `HRSetScrollbarState`, `HRSetWindowRef`.
**Documented failure** (24, NSLCore.h): `NSLAddServiceToServicesList`, `NSLCancelRequest`, `NSLCloseNavigationAPI`, `NSLCopyNeighborhood`, `NSLDeleteRequest`, `NSLDisposeServicesList`, `NSLDisposeThread`, `NSLGetNameFromNeighborhood`, `NSLGetNeighborhoodLength`, `NSLGetNextNeighborhood`, `NSLGetNextUrl`, `NSLMakeNewNeighborhood`, `NSLMakeNewServicesList`, `NSLMakeServicesRequestPB`, `NSLNewThread`, `NSLOpenNavigationAPI`, `NSLParseServiceRegistrationPB`, `NSLParseServicesRequestPB`, `NSLPrepareRequest`, `NSLServiceIsInServiceList`, `NSLStandardDeregisterURL`, `NSLStandardRegisterURL`, `NSLStartNeighborhoodLookup`, `NSLStartServicesLookup`.
**Documented failure** (2, NSL.h): `NSLSaveURLAliasToFolder`, `NSLStandardGetURL`.
**Documented failure** (30, FontSync.h): `FNSEnabled`, `FNSProfileAddReference`, `FNSProfileClear`, `FNSProfileClose`, `FNSProfileCompact`, `FNSProfileCountReferences`, `FNSProfileCreate`, `FNSProfileCreateWithFSRef`, `FNSProfileGetIndReference`, `FNSProfileGetVersion`, `FNSProfileMatchReference`, `FNSProfileOpen`, `FNSProfileOpenWithFSRef`, `FNSProfileRemoveIndReference`, `FNSProfileRemoveReference`, `FNSReferenceCountNames`, `FNSReferenceCreate`, `FNSReferenceCreateFromFamily`, `FNSReferenceDispose`, `FNSReferenceFindName`, `FNSReferenceFlatten`, `FNSReferenceFlattenedSize`, `FNSReferenceGetFamilyInfo`, `FNSReferenceGetIndName`, `FNSReferenceGetVersion`, `FNSReferenceMatch`, `FNSReferenceMatchFamilies`, `FNSReferenceMatchFonts`, `FNSReferenceUnflatten`, `FNSSysInfoGet`.
**Documented failure** (17, LanguageAnalysis.h): `LAAddNewWord`, `LACloseAnalysisContext`, `LACloseDictionary`, `LAContinuousMorphemeAnalysis`, `LACreateCustomEnvironment`, `LADeleteCustomEnvironment`, `LAGetEnvironmentList`, `LAGetEnvironmentName`, `LAGetEnvironmentRef`, `LAGetMorphemes`, `LAListAvailableDictionaries`, `LAMorphemeAnalysis`, `LAOpenAnalysisContext`, `LAOpenDictionary`, `LAResetAnalysis`, `LAShiftMorphemes`, `LATextToMorphemes`.
**Documented failure** (19, ICAApplication.h and ICADevice.h): `ICACloseSession`, `ICACopyObjectData`, `ICAImportImage`, `ICALoadDeviceModule`, `ICAObjectSendMessage`, `ICAOpenSession`, `ICAScannerCloseSession`, `ICAScannerGetParameters`, `ICAScannerInitialize`, `ICAScannerOpenSession`, `ICAScannerSetParameters`, `ICAScannerStart`, `ICAScannerStatus`, `ICASendNotification`, `ICASendNotificationAndWaitForReply`, `ICAUnloadDeviceModule`, `ICAUploadFile`, `ICDDisposeObject`, `ICDNewObject`.
**Documented failure** (20, cssmkrapi.h, cssmspi.h and emmspi.h): `CSSM_KR_CreateRecoveryEnablementContext`, `CSSM_KR_CreateRecoveryRegistrationContext`, `CSSM_KR_CreateRecoveryRequestContext`, `CSSM_KR_GenerateRecoveryFields`, `CSSM_KR_GetPolicyInfo`, `CSSM_KR_GetRecoveredObject`, `CSSM_KR_PassThrough`, `CSSM_KR_ProcessRecoveryFields`, `CSSM_KR_QueryPolicyInfo`, `CSSM_KR_RecoveryRequest`, `CSSM_KR_RecoveryRequestAbort`, `CSSM_KR_RecoveryRetrieve`, `CSSM_KR_RegistrationRequest`, `CSSM_KR_RegistrationRetrieve`, `CSSM_KR_SetEnterpriseRecoveryPolicy`, `CSSM_SPI_ModuleAttach`, `CSSM_SPI_ModuleDetach`, `CSSM_SPI_ModuleLoad`, `CSSM_SPI_ModuleUnload`, `ModuleManagerAuthenticate`.
**Documented failure** (6, ASDebugging.h): `ASGetAppTerminology`, `ASGetHandler`, `ASGetProperty`, `ASSetHandler`, `ASSetProperty`, `OSAGetAppTerminology`.
**Documented failure** (2, SCSI.h and Ink.h): `SCSIAction`, `InkTextInsertAlternatesInMenu`.
**Trivial** (30, HTMLRendering.h): `DisposeHRNewCFURLUPP`, `DisposeHRNewURLUPP`, `DisposeHRURLToFSRefUPP`, `DisposeHRURLToFSSpecUPP`, `DisposeHRWasCFURLVisitedUPP`, `DisposeHRWasURLVisitedUPP`, `HRRegisterNewCFURLUPP`, `HRRegisterNewURLUPP`, `HRRegisterURLToFSRefUPP`, `HRRegisterURLToFSSpecUPP`, `HRRegisterWasCFURLVisitedUPP`, `HRRegisterWasURLVisitedUPP`, `HRUnregisterNewCFURLUPP`, `HRUnregisterNewURLUPP`, `HRUnregisterURLToFSRefUPP`, `HRUnregisterURLToFSSpecUPP`, `HRUnregisterWasCFURLVisitedUPP`, `HRUnregisterWasURLVisitedUPP`, `InvokeHRNewCFURLUPP`, `InvokeHRNewURLUPP`, `InvokeHRURLToFSRefUPP`, `InvokeHRURLToFSSpecUPP`, `InvokeHRWasCFURLVisitedUPP`, `InvokeHRWasURLVisitedUPP`, `NewHRNewCFURLUPP`, `NewHRNewURLUPP`, `NewHRURLToFSRefUPP`, `NewHRURLToFSSpecUPP`, `NewHRWasCFURLVisitedUPP`, `NewHRWasURLVisitedUPP`.
**Trivial** (18, NSLCore.h and NSL.h): `DisposeNSLClientNotifyUPP`, `DisposeNSLMgrNotifyUPP`, `InvokeNSLClientNotifyUPP`, `InvokeNSLMgrNotifyUPP`, `NSLContinueLookup`, `NSLFreeNeighborhood`, `NSLFreeTypedDataPtr`, `NSLLibraryVersion`, `NewNSLClientNotifyUPP`, `NewNSLMgrNotifyUPP`, `DisposeNSLEventUPP`, `DisposeNSLURLFilterUPP`, `InvokeNSLEventUPP`, `InvokeNSLURLFilterUPP`, `NSLFreeURL`, `NSLGetDefaultDialogOptions`, `NewNSLEventUPP`, `NewNSLURLFilterUPP`.
**Trivial** (16, FontSync.h, LanguageAnalysis.h, ICAApplication.h, OSA.h and SCSI.h): `FNSMatchDefaultsGet`, `LALibraryVersion`, `ICARegisterForEventNotification`, `ICAShowDeviceBrowser`, `DisposeOSAActiveUPP`, `DisposeOSACreateAppleEventUPP`, `DisposeOSASendUPP`, `InvokeOSAActiveUPP`, `InvokeOSACreateAppleEventUPP`, `InvokeOSASendUPP`, `NewOSAActiveUPP`, `NewOSACreateAppleEventUPP`, `NewOSASendUPP`, `DisposeSCSICallbackUPP`, `InvokeSCSICallbackUPP`, `NewSCSICallbackUPP`.

Host-exported, written by hand here: `ICAGetDeviceList`, `ICACopyObjectPropertyDictionary`, `ICACopyObjectThumbnail`, `ICADownloadFile`.

### Phase 5 tests

`longtail_obsolete.c`.

## Phase 6: IOKit, IOSharedLock and mach

### 6.1 IOKit's old connection calls

IOKitLib.h marks the four `IOConnectMethod…` calls deprecated in 10.5; they are the 32-bit-only forms of `IOConnectCallScalarMethod`, `IOConnectCallStructMethod` and `IOConnectCallMethod`, which the host still has. `io_connect_t` values are mach port names and pass through unchanged, as in `iokit.c`. The conversion:

- `IOConnectMethodScalarIScalarO(connect, selector, inCount, outCount, …)`: the variable arguments are `inCount` 32-bit integers, then `outCount` pointers to 32-bit integers. Call `IOConnectCallScalarMethod` with the inputs widened to `uint64_t` (sign-extended, as `int` scalars), and on success store each output truncated to 32 bits.
- `IOConnectMethodScalarIStructureI(connect, selector, inCount, structSize, …)`: `inCount` integers, then a pointer to `structSize` bytes; `IOConnectCallMethod` with the scalars and the structure as input.
- `IOConnectMethodScalarIStructureO(connect, selector, inCount, &structSize, …)`: `inCount` integers, then a pointer to the output buffer; `IOConnectCallMethod` with the structure output and `*structSize` as its capacity, storing the size returned.
- `IOConnectMethodStructureIStructureO(connect, selector, inSize, &outSize, in, out)`: `IOConnectCallStructMethod`.
- `IOMapMemory(connect, type, task, &address, &size, options)`: `IOConnectMapMemory64` into the host task with `kIOMapAnywhere`, then `vm_remap` of that mapping to a range reserved in the guest window (`gmem_map`, as `vm_allocate` does), storing the guest address and the 32-bit size; with `kIOMapAnywhere` clear, the guest's `*address` is the fixed guest address asked for. A `task` other than `mach_task_self()` is `kIOReturnBadArgument`. A mapping that does not fit in the guest window is unmapped again and is `kIOReturnNoMemory`.
- A `MACH_PORT_NULL` connection returns `MACH_SEND_INVALID_DEST` (`0x10000003`), what a MIG request to a null port gives (message.h: "Bogus destination port"), without calling the host. On any error, outputs are unchanged. These connections only exist once the host-exported `IOServiceOpen` is bridged; until then a guest has none.

### 6.2 IOSharedLock

IOSharedLock.h describes spin locks on an `int` in memory, "exact same stuff & implementation" for the `ev_` names; `IOSpinLockInit` stores 0 and a zero word is unlocked. `IOTrySpinLock(l)` and the host-exported `ev_try_lock(l)` atomically change the word from 0 to 1 and return true, or return false when it is not 0; `IOSpinLock(l)` and `ev_lock(l)` repeat that, yielding the thread between attempts, until it succeeds; `IOSpinUnlock(l)` and the host-exported `ev_unlock(l)` store 0 with release ordering. The word is the guest's memory, so the atomic operations act on the host address of the guest word; guest threads are host threads, so the lock works across them.

### 6.3 mach

The guest's address space is the runtime's guest window, so the VM calls act on it as the bridged `vm_allocate` and `vm_region` do (`posix.c`). For a task port other than `mach_task_self()` they are `KERN_INVALID_ARGUMENT`; for `MACH_PORT_NULL`, `MACH_SEND_INVALID_DEST`.

- **`vm_region_recurse(task, &address, &size, &depth, info, &count)`** is the 32-bit form of `vm_region_recurse_64`: it finds the region containing or following `*address` as `vm_region` does, stores its start and size, stores depth 0 (the guest window has no submaps) and fills `struct vm_region_submap_info` (vm_region.h): `protection` the region's, `max_protection` `VM_PROT_ALL`, `inheritance` `VM_INHERIT_COPY`, `offset` 0, `user_tag` 0, `pages_resident` the region's page count, the other counts 0, `ref_count` 1, `shadow_depth` 0, `external_pager` 0, `share_mode` `SM_PRIVATE`, `is_submap` false, `behavior` `VM_BEHAVIOR_DEFAULT`, `object_id` 0, `user_wired_count` 0, and stores `VM_REGION_SUBMAP_INFO_COUNT`. A `*count` below that is `KERN_INVALID_ARGUMENT`; no region at or after the address is `KERN_INVALID_ADDRESS`.
- **`vm_map_64(task, &address, size, mask, flags, object, offset, copy, cur, max, inheritance)`** with `object` `MACH_PORT_NULL` allocates zero-filled memory in the guest window as `vm_allocate` does (anywhere, or at `*address` when `VM_FLAGS_ANYWHERE` is clear, aligned to `mask + 1`), with protection `cur`. With a memory object it is `KERN_INVALID_ARGUMENT`: no bridged call produces memory entries for the guest yet.
- Trivial: `task_wire(task, wire)` returns `KERN_SUCCESS` for `mach_task_self()` and changes nothing (xnu-1504 only records the flag for later allocations).
- Documented failures, as xnu-1504.15.3 releases answer (Apple open source):

| Function | Result | Source |
|---|---|---|
| `mach_vm_region_info`, `mach_vm_region_info_64`, `vm_mapped_pages_info` | `KERN_FAILURE` (5) | `vm_debug.c`: `#if !MACH_VM_DEBUG return KERN_FAILURE` |
| `host_ipc_hash_info` | `KERN_FAILURE` | `ipc/mach_debug.c`: `#if !MACH_IPC_DEBUG … return KERN_FAILURE` |
| `host_zone_info` | `KERN_NOT_SUPPORTED` (46) for `mach_host_self()`, `KERN_INVALID_HOST` (22) for another port | `zalloc.c`: a 32-bit caller on a 64-bit kernel is `KERN_NOT_SUPPORTED` |
| `get_dp_control_port`, `set_dp_control_port` | `KERN_INVALID_HOST` (22); the port is unchanged | `vm_user.c`: `HOST_PRIV_NULL` is `KERN_INVALID_HOST`; a guest never holds the privileged host port |
| `host_load_symbol_table` | `KERN_FAILURE` | `host_priv.defs`: "only supported in MACH_DEBUG and MACH_KDB kernels, otherwise KERN_FAILURE is returned" |

Output arrays are never allocated for these.

### Phase 6 functions

**Behaviour** (6): `IOSpinLock`, `IOSpinUnlock`, `IOTrySpinLock`, `ev_lock`, `vm_map_64`, `vm_region_recurse`.
**Documented failure** (8): `mach_vm_region_info`, `mach_vm_region_info_64`, `vm_mapped_pages_info`, `get_dp_control_port`, `host_load_symbol_table`, `set_dp_control_port`, `host_ipc_hash_info`, `host_zone_info`.
**Trivial** (1): `task_wire`.
**Bridge to host** (5): `IOConnectMethodScalarIScalarO`, `IOConnectMethodScalarIStructureI`, `IOConnectMethodScalarIStructureO`, `IOConnectMethodStructureIStructureO`, `IOMapMemory`.

Host-exported, written by hand here: `ev_try_lock`, `ev_unlock`.

### Phase 6 tests

`longtail_system.c`.

## Phase 7: The Dictionary Manager

From the Dictionary Manager Reference (the 2003 edition, which documents every function, data type and constant, and the 2008 deprecation appendix) and `LangAnalysis.framework/Headers/Dictionary.h`. "The Dictionary Manager facilitates the use of dictionary files by such programs as spelling checkers and input methods"; dictionaries are files reached through access methods, and "the internal structure of a dictionary to conform to a fixed format" is not required. 32Silicon provides one access method and its file format.

### 7.1 The Apple Event descriptor model

Field information and record data are Apple Event descriptors, records (`AERecord`) and lists (`AEDescList`). No guest could make one before this phase: the Apple Event Manager's data calls were not bridged, and `carbon_events.m` had stubs for six of them. The model is the guest-side one of [`carbon-text-browser.md`](carbon-text-browser.md#apple-event-descriptors), shared with the Apple events of [`carbon-windows.md`](carbon-windows.md) ([Decisions](#decisions)):

- A guest `AEDesc` is 8 bytes, `{descriptorType, dataHandle}`. A `typeNull` descriptor has a zero `dataHandle`. Any other descriptor's `dataHandle` is an opaque guest handle (`handle_for_opaque`) to a runtime record holding the type and the data bytes, copied verbatim in the guest's byte order, or, for a list, its items in order, or, for a record, its keyed items in order. An Apple event is a record with attributes and parameters, the same records the window family's handler table dispatches, so the keyed calls and the parameter calls work on events and records alike. `AEKeyDesc` is `{descKey, descContent}`.
- The calls: `AEInitializeDesc`, `AECreateDesc`, `AEDisposeDesc` (frees the record, drops the handle and stores `{typeNull, 0}`), `AEDuplicateDesc`, `AECoerceDesc`, `AECoercePtr`, `AECreateList`, `AECountItems`, `AEPutPtr`, `AEPutDesc`, `AEGetNthPtr`, `AEGetNthDesc`, `AESizeOfNthItem`, `AEDeleteItem`, `AEPutKeyPtr`, `AEPutKeyDesc`, `AEGetKeyPtr`, `AEGetKeyDesc`, `AESizeOfKeyDesc`, `AEDeleteKeyDesc`, `AEGetDescData`, `AEGetDescDataSize`, `AEReplaceDescData`, `AECheckIsRecord`, `AECreateAppleEvent`, `AEPutParamPtr`, `AEPutParamDesc`, `AEGetParamPtr`, `AEGetParamDesc`, `AESizeOfParam`, `AEDeleteParam`, `AEGetAttributePtr`, `AEGetAttributeDesc`, `AESizeOfAttribute`, `AEPutAttributePtr` and `AEPutAttributeDesc`. Pointers to data are guest pointers; sizes are 32-bit. They are host-exported and not counted here.
- **Coercions**: among `typeFSRef`, `typeFSS`, `typeAlias` and `typeFileURL` through the guest File Manager; a record (or an event) to any type but a list or an event, giving a record of that type, as object specifiers are made; one descriptor to `typeAEList`, giving a one-item list; other data through the host Apple Event Manager's `AECoercePtr` on the bytes. A coercion that cannot be made is `errAECoercionFail`.
- These replace the stubs of `carbon_events.m` ([Corrections](#corrections)). `AEGetParamPtr`, `AEGetParamDesc` and `AEGetAttributePtr` now read an event's real parameters and attributes; a reply whose handler returned an error still answers `keyErrorNumber` with it when the handler put no such parameter. `AESend` dispatches an event made by `AECreateAppleEvent` to the process's own handlers, as it does every event; sending Apple events to other processes stays out of scope.

### 7.2 Dictionaries, files and identifiers

- **Access methods.** There is one access method, named `32Silicon Records`, with the features `kDCMCanUseFileDictionaryMask`, `kDCMCanHaveMultipleIndexMask`, `kDCMCanModifyDictionaryMask`, `kDCMCanCreateDictionaryMask` and `kDCMCanAddDictionaryFieldMask`. `DCMCreateAccessMethodIterator(&it)` returns an object iterator over its one ID; `DCMGetAccessMethodIDFromName(name, &id)` returns that ID for its name and `dcmNoAccessMethodErr` (-7122) for any other.
- **Files.** A dictionary file starts with the documented 76-byte `DCMDictionaryHeader`, big-endian: `'dict'`, `kDCMDictionaryHeaderVersion` (2), the header size 76, and the access method's name as a `Str63`. The rest of the file is the access method's own format: a binary property list (a dictionary) holding the properties, the field descriptions, the records and the next unique ID. Every change is written to the file before the call returns (write a temporary file next to it and rename it over the dictionary). A file whose first four bytes are not `'dict'`, or that is shorter than the header, is `dcmNotDictionaryErr` (-7101); a dictionary header naming another access method is `dcmNoAccessMethodErr`; a body that does not parse is `dcmBadDictionaryErr` (-7102).
- **Registration and IDs.** A dictionary ID stands for one registered file for the life of the process ("not persistent across system restarts"). `DCMRegisterDictionaryFile(spec, &id)` registers the file (registering a file already registered returns its ID). `DCMGetDictionaryIDFromFile(spec, &id)` returns the ID of a registered file, `dcmBadDictionaryErr` for a dictionary file that is not registered ("If the dictionary is not yet registered") and `dcmNotDictionaryErr` for a file that is not a dictionary. `DCMGetFileFromDictionaryID(id, &spec)` stores the file's FSSpec. `DCMUnregisterDictionary(id)` forgets the registration; the ID becomes stale (`dcmParamErr` (-7100) from then on, as for any ID that names nothing). Unregistering or deleting a dictionary with an open reference is `dcmDictionaryBusyErr` (-7105).
- **Listing.** `DCMCreateDictionaryIterator(&it)` "scans the dictionary directories, registers the dictionaries found, and returns a list": it registers every valid dictionary file in `$HOME/Library/Dictionaries/` and `/Library/Dictionaries/` and their subfolders (reading only), then lists every registered dictionary that is not invisible, in registration order. Object iterators (`DCMCountObjectIterator`, `DCMIterateObject`, `DCMResetObjectIterator`, `DCMDisposeObjectIterator`) work on a snapshot made when the iterator was created; `DCMIterateObject` past the end is `dcmIterationCompleteErr` (-7126).
- **Creating.** `DCMNewDictionary(method, spec, script, fields, invisible, capacity, &id)` writes a new file at the FSSpec (an existing file is `dupFNErr` (-48), a missing folder `dirNFErr`) with the fields of the list (7.3), registers it and returns its ID. An invisible dictionary "is no longer seen by such functions as DCMCreateDictionaryIterator"; it is still registered and usable by ID. `script` and `capacity` are recorded and have no other effect. `DCMDeriveNewDictionary(source, spec, script, invisible, capacity, &id)` creates a dictionary "with the same field configuration and properties, but does not contain the data from the source", read-write "even if the source dictionary is read-only". `DCMDeleteDictionary(id)` deletes the file and unregisters it.
- **Maintenance.** `DCMCompactDictionary` and `DCMReorganizeDictionary` rewrite the file and return `noErr`; the progress routine "is not supported" and is never called. `DCMCountRecord(id, &count)` stores the number of records.

### 7.3 Fields

- **Field information records.** `DCMCreateFieldInfoRecord(tag, type, maxSize, attributes, default, methodCount, methods, &list)` makes an `AERecord` with `keyDCMFieldTag` and `keyDCMFieldType` (`typeEnumeration`), `keyDCMMaxRecordSize` (`typeMagnitude`), `keyDCMFieldAttributes` (`typeDCMFieldAttributes`), `keyDCMFieldDefaultData` (a copy of `default`, when it is non-`NULL` and not `typeNull`) and `keyDCMFieldFindMethods` (a list of `typeDCMFindMethod` items), and appends it to `list`. "When calling the function for the first time, you must set the descriptorType of the fieldInfoRecord to typeNull": a `typeNull` list becomes a new `AEDescList` first; a list of any other type than `typeAEList` is `dcmParamErr`.
- `DCMNewDictionary` takes such a list. A list item that is not a field information record, a tag that appears twice, or a dictionary without an indexed field is `dcmBadFieldInfoErr` (-7111).
- `DCMGetDictionaryFieldInfo(id, tag, &record)` returns a new copy of the field's record; `kDCMAnyFieldTag` (`'****'`) returns a list of all of them, in definition order, leaving out fields with `kDCMHiddenFieldMask`; an unknown tag is `dcmNoFieldErr` (-7113). `DCMGetFieldTagAndType`, `DCMGetFieldMaxRecordSize`, `DCMGetFieldAttributes`, `DCMGetFieldDefaultData(record, type, &data)` (`typeWildCard` or the stored type copy the default, another type coerces it with `AECoerceDesc`; no default is `dcmNoFieldErr`) and `DCMGetFieldFindMethods(record, max, methods, &count)` (copies at most `max` and stores the full count) read a record; a descriptor that is not a field information record is `dcmBadFieldInfoErr`.

### 7.4 Properties

A new dictionary has three properties, listed in this order: `pDCMAccessMethod` (`typeChar`, the access method's name, read-only), `pDCMPermission` (`typeUInt16`, `kDCMReadWriteDictionary`) and `pDCMListing` (`typeUInt16`, `kDCMAllowListing`). `DCMGetDictionaryPropertyList(id, max, &count, tags)` stores the number of properties and the first `max` tags in order. `DCMGetDictionaryProperty(id, tag, max, &size, value)` stores the value's size and copies at most `max` bytes (`max` 0 with a `NULL` value asks for the size); an unknown tag is `dcmBadPropertyErr` (-7119). `DCMSetDictionaryProperty(id, tag, size, value)` replaces or creates the property ("If the property does not exist, it is created"); `pDCMAccessMethod` and an existing `pDCMCopyright` are read-only and give `dcmPermissionErr` (-7103) ("if the property already exists and it is a read-only property"). New properties are added at the end. Values are stored as given; the standard ones keep their documented types.

- `pDCMPermission` `kDCMReadOnlyDictionary` makes `DCMGetDictionaryWriteAccess` fail with `dcmPermissionErr`.
- `pDCMListing` `kDCMProhibitListing`: "Functions that obtain data from a dictionary cannot be used on any dictionary whose pDCMListing property is set to kDCMProhibitListing": `DCMFindRecords`, `DCMIterateFoundRecord`, `DCMGetFieldData`, `DCMGetNextRecord`, `DCMGetPrevRecord` and `DCMGetNthRecord` return `dcmPermissionErr`.

### 7.5 Records

- **References and access.** `DCMOpenDictionary(id, keySize, key, &ref)` returns a new reference; "the dictionary opens with read-only access". `protectKey` is accepted and not checked (the access method has no protected dictionaries). `DCMCloseDictionary(ref)` closes it and releases its write access; a closed reference is `dcmDictionaryNotOpenErr` (-7104) for every call. `DCMGetDictionaryIDFromRef(ref)` returns the ID, or `kDCMInvalidObjectID` (0) for an invalid reference. `DCMGetDictionaryWriteAccess(ref, timeout)` grants write access when no other reference has it, else `dcmPermissionErr` ("if the dictionary is read-only dictionary or if another application has write access"); `DCMReleaseDictionaryWriteAccess(ref, commit)` releases it (changes are already written; `commit` "is currently not used"). Adding, deleting or changing a record without write access is `dcmPermissionErr`.
- **Records** are a key (the bytes of the key field) and the data of the other fields, with a unique ID "unique among records with the same key data". IDs are given out from 1 upward per dictionary and never reused. Records are ordered by key, compared byte by byte (a shorter key that is a prefix sorts first), then by unique ID; this order defines sequence numbers ("The first record in a dictionary has the value 1"), `DCMGetNthRecord`, `DCMGetNextRecord`, `DCMGetPrevRecord` and the order of search results.
- **Adding.** `DCMAddRecord(ref, keyTag, keySize, key, checkOnly, data, &uid)`: `keyTag` must be a field with `kDCMIndexedFieldMask` (else `dcmBadKeyErr`, -7115); a key longer than the field's maximum is `dcmBadDataSizeErr` (-7117). `data` is an `AERecord` keyed by field tags; an entry for the key field is ignored, an unknown tag is `dcmNoFieldErr`, data longer than its field's maximum `dcmBadDataSizeErr`, data that cannot be coerced to the field's type `dcmBadFieldTypeErr` (-7112), and a missing field with `kDCMRequiredFieldMask` (other than the key) `dcmNecessaryFieldErr` (-7110). A record is a duplicate of an existing one with the same key whose fields with `kDCMIdentifyFieldMask` all hold the same data (with no such fields, the same key is enough). With `checkOnly` "only a duplication check of records is carried out": `noErr` without a duplicate, `dcmDupRecordErr` (-7109) and the existing ID with one. Without `checkOnly`, a duplicate has "only the field data within that record … overwritten" and returns its ID and `dcmDupRecordErr`; otherwise the record is added, its ID returned and `noErr`. Any error leaves the dictionary unchanged.
- `DCMDeleteRecord(ref, keyTag, keySize, key, uid)` removes the record; a key and ID that name none are `dcmNoRecordErr` (-7108).
- `DCMGetFieldData(ref, keyTag, keySize, key, uid, count, tags, &data)` returns a new `AERecord` with each requested field's data, or its default when the record has none; a field with neither is left out. `DCMSetFieldData(ref, keyTag, keySize, key, uid, data)` replaces the given fields' data with the same checks as adding (the key field cannot be changed: `dcmBadKeyErr`).
- **Walking.** `DCMGetNthRecord(ref, keyTag, n, max, &size, key, &uid)` returns the `n`th record (from 1); `DCMGetRecordSequenceNumber(ref, keyTag, size, key, uid, &n)` the reverse. `DCMGetNextRecord` returns the record after the one named, or the first when `keySize` is 0 ("If you pass 0, the first record in the dictionary is returned"); `DCMGetPrevRecord` the one before, or the last for `keySize` 0. Past either end, and for a record that does not exist, they are `dcmNoRecordErr`. A key buffer smaller than the key is `dcmBufferOverflowErr` (-7127), with `*size` set to the size needed.
- **Searching.** `DCMFindRecords(ref, keyTag, keySize, key, method, fetchCount, fetch, skip, max, &it)` searches the key field (it must have `kDCMIndexedFieldMask`, else `dcmBadKeyErr`) with a method the field lists (else `dcmBadFindMethodErr`, -7118): `kDCMFindMethodExactMatch` (equal keys), `…BeginningMatch` (keys starting with the search key: "cat matches catch and catalog"), `…ContainsMatch` ("rat matches crater, decorate"), `…EndingMatch` ("bat matches combat and acrobat"), `kDCMFindMethodForwardTrie` (keys that are a prefix of the search key: "theme matches the, them, and theme") and `kDCMFindMethodBackwardTrie` (keys that are a suffix of it: "flash matches ash, lash, and flash"). Matches in record order, after skipping `skip` of them and keeping at most `max` (0 for all), make the iterator; none is `dcmNoRecordErr` with `*it` unchanged. `DCMCountRecordIterator(it)` gives the count; `DCMIterateFoundRecord(it, max, &size, key, &uid, &data)` returns the next match's key, ID and a new `AERecord` of the pre-fetched fields (as `DCMGetFieldData` would give them, at the time of the search), and `dcmIterationCompleteErr` after the last; `DCMDisposeRecordIterator(it)` frees it.

### Phase 7 functions

**Behaviour** (44): `DCMAddRecord`, `DCMCloseDictionary`, `DCMCompactDictionary`, `DCMCountObjectIterator`, `DCMCountRecord`, `DCMCountRecordIterator`, `DCMCreateAccessMethodIterator`, `DCMCreateDictionaryIterator`, `DCMCreateFieldInfoRecord`, `DCMDeleteDictionary`, `DCMDeleteRecord`, `DCMDeriveNewDictionary`, `DCMDisposeObjectIterator`, `DCMDisposeRecordIterator`, `DCMFindRecords`, `DCMGetAccessMethodIDFromName`, `DCMGetDictionaryFieldInfo`, `DCMGetDictionaryIDFromFile`, `DCMGetDictionaryIDFromRef`, `DCMGetDictionaryProperty`, `DCMGetDictionaryPropertyList`, `DCMGetDictionaryWriteAccess`, `DCMGetFieldAttributes`, `DCMGetFieldData`, `DCMGetFieldDefaultData`, `DCMGetFieldFindMethods`, `DCMGetFieldMaxRecordSize`, `DCMGetFieldTagAndType`, `DCMGetFileFromDictionaryID`, `DCMGetNextRecord`, `DCMGetNthRecord`, `DCMGetPrevRecord`, `DCMGetRecordSequenceNumber`, `DCMIterateFoundRecord`, `DCMIterateObject`, `DCMNewDictionary`, `DCMOpenDictionary`, `DCMRegisterDictionaryFile`, `DCMReleaseDictionaryWriteAccess`, `DCMReorganizeDictionary`, `DCMResetObjectIterator`, `DCMSetDictionaryProperty`, `DCMSetFieldData`, `DCMUnregisterDictionary`.
**Trivial** (1): `DCMLibraryVersion` (returns `0x01608000`, as Mac OS X 10.7.5).

Host-exported, written by hand here: the 36 Apple Event calls of 7.1.

### Phase 7 tests

`longtail_dictionary.c`.

## Counts

From the tier-2 list and the phase lists above. A script (kept with the specification's working files) read `tier2/long-tail.txt` and this document's `**Class** (N…):` lines and checked that each of the 350 missing functions appears in exactly one list, that each list's count is its length, that no bridged or host-exported function is in a list, and that the totals below match; it did the same for [`objc-32bit.md`](objc-32bit.md) and `tier2/objc.txt`.

| Header | Missing | Behaviour | Documented failure | Trivial | Bridge to host |
|---|---:|---:|---:|---:|---:|
| `HTMLRendering.h` | 77 | 6 | 41 | 30 | 0 |
| `NSLCore.h` | 39 | 5 | 24 | 10 | 0 |
| `NSL.h` | 10 | 0 | 2 | 8 | 0 |
| `Dictionary.h` | 45 | 44 | 0 | 1 | 0 |
| `FontSync.h` | 31 | 0 | 30 | 1 | 0 |
| `LanguageAnalysis.h` | 18 | 0 | 17 | 1 | 0 |
| `URLAccess.h` | 19 | 16 | 2 | 1 | 0 |
| `ICAApplication.h` | 19 | 0 | 17 | 2 | 0 |
| `ICADevice.h` | 2 | 0 | 2 | 0 | 0 |
| `cssmkrapi.h`, `cssmspi.h`, `emmspi.h` | 20 | 0 | 20 | 0 | 0 |
| `OSA.h` | 9 | 0 | 0 | 9 | 0 |
| `ASDebugging.h` | 6 | 0 | 6 | 0 | 0 |
| `IOKitLib.h` | 5 | 0 | 0 | 0 | 5 |
| `SCSI.h` | 4 | 0 | 1 | 3 | 0 |
| `IOSharedLock.h` | 4 | 4 | 0 | 0 | 0 |
| ATS and ATSUI (8 headers) | 24 | 10 | 0 | 12 | 2 |
| `Ink.h` | 1 | 0 | 1 | 0 | 0 |
| `MDItem.h`, `CFHTTPStream.h`, `CFSocketStream.h`, `KeychainCore.h`, `SecureTransport.h` | 6 | 0 | 0 | 0 | 6 |
| `vm_map.h`, `host_priv.h`, `mach_host.h` | 11 | 2 | 8 | 1 | 0 |
| **Total** | **350** | **87** | **171** | **79** | **13** |

By phase, C only: Phase 1, 25 (16 behaviour, 2 documented failures, 1 trivial, 6 bridged); Phase 4, 24 (10, 0, 12, 2); Phase 5, 236 (11, 161, 64, 0); Phase 6, 20 (6, 8, 1, 5); Phase 7, 45 (44, 0, 1, 0). With the Objective-C phases the totals are those of the [Phases](#phases) table. Also written by hand and not counted: 6 URL Access UPP routines, 6 `MDItem` calls, 4 Image Capture calls, `ev_try_lock`, `ev_unlock` and 36 Apple Event calls.

## Corrections

Already provided functions whose behaviour contradicts the documentation. Each is fixed in the phase named.

1. **The Apple Event descriptor stubs** (Phase 7). `AECountItems` always stores 0, `AEGetNthPtr` always returns `errAEDescNotFound` and `AEDisposeDesc` only clears the descriptor (`carbon_events.m`), whatever descriptor they are given; the Apple Event Manager Reference has `AECountItems` count a list's items and `AEGetNthPtr` copy the nth item. They become the descriptor model of 7.1. Test: `longtail_dictionary`, "ae record 0 items 1 get 0 xyz size 3 disposed 1".
2. **Host-side transfers ignore `S32_NO_NETWORK`** (Phase 1). `CFReadStreamCreateForHTTPRequest` and `CFStreamCreatePairWithSocketToNetService` open host streams to any address while the switch is set, though every runner that sets it means "no network". They follow 1.3. No guest test: a test of this would send a packet off the machine under today's runtime. The URL Access test's last line checks the same rule for URL Access.

[`objc-32bit.md`](objc-32bit.md#corrections) has one more, for `QTMovieView`.

## Tests

Each test is a program in `tests/guest/` whose first line is `// sdk: 10.6`, so it compiles against the 10.6 headers with no declarations of its own; its full expected output is `NAME.expected.pending`. Every program runs headless and muted with a scratch `HOME` and `TMPDIR`, makes files only there and finishes in a few seconds; the network lines use a server the test runs on `127.0.0.1`. Each file's header comment names its sources. All of them were built with `python3 tests/build_guest.py` and run to the end under the runtime of this branch's base (`d6754f0`, built with `make both`) with `S32_MUTE=1 S32_HEADLESS=1 S32_NO_NETWORK=1` and scratch `HOME` and `TMPDIR`; "Passing today" counts the lines that already match. Expected outputs come from the documents, never from those runs.

| Test | Phase | Sources | Lines | Passing today |
|---|---|---|---:|---|
| `longtail_urlaccess.c` | 1 | URL Access Manager Reference (2004, 2008); URLAccess.h; MacErrors.h | 55 | 1: "available 1" (`URLAccessAvailable` is a macro). Today the program prints 43 lines: the HTTP server cannot start while `S32_NO_NETWORK` refuses sockets, so it stops after "idle" |
| `longtail_bridges.c` | 1 | CFHTTPStream.h, CFSocketStream.h, MDItem.h, KeychainCore.h, SecKeychain.h, SecureTransport.h; the Keychain Manager, MDItem and Secure Transport references | 11 | 3: "security unknown 0", "md no item 1", "no keychain file made 1" |
| `longtail_atsui.c` | 4 | ATSUnicode*.h, ATSFont.h, ATSTypes.h, SFNTLayoutTypes.h; ATSUI Reference (2004 legacy, 2009); ATS for Fonts Reference; TrueType Reference Manual | 24 | 1: "style 0" |
| `longtail_obsolete.c` | 5 | HTML Rendering Library Reference; NSL Manager reference, NSLCore.h, NSL.h; FontSync Reference; Language Analysis Manager Reference; ICAApplication.h, ICADevice.h; cssmerr.h, the CDSA overview; OSA reference, Component Manager Reference, Inside Macintosh: More Macintosh Toolbox; SCSI Manager reference, SCSI.h; Ink Services reference, Ink.h; MacErrors.h | 46 | 4: "hr free memory 0 is event 0", "nsl services list null 1", "nsl free url 1", "ink alternates 0" (the generic failure values happen to be the documented ones) |
| `longtail_system.c` | 6 | IOSharedLock.h, IOKitLib.h, message.h, vm_region.h; xnu-1504.15.3 (`vm_debug.c`, `vm_user.c`, `ipc/mach_debug.c`, `zalloc.c`, `host_priv.defs`) | 14 | 1: "region info 5 5 mapped pages 5" (the generic failure value is `KERN_FAILURE`); "two threads under the lock 4000" passes in some runs, by chance |
| `longtail_dictionary.c` | 7 | Dictionary Manager Reference (2003, 2008); Dictionary.h; Apple Event Manager Reference | 59 | 0 |

Calls not exercised by a test: the URL Access percent, periodic and property-changed events, authentication, `kURLDirectoryListingFlag`, `kURLLastModifiedTime`; `ATSUGetIndFontTracking` of a font with a `'trak'` table (the test font may have none); `HRUtilGetFSSpecFromURL` and `HRUtilGetURLFromFSSpec`; `NSLGetErrorStringsFromResource`; the scanner calls beyond opening; `IOMapMemory` with a real connection (none can exist); `vm_map_64` with a memory object; the Dictionary Manager's `kDCMIdentifyFieldMask`, hidden fields, `DCMGetFieldDefaultData` coercion and `dcmBufferOverflowErr`.

## Sources

- SDK headers, MacOSX10.6.sdk: `HTMLRendering.h`; OSServices `NSLCore.h`, `SCSI.h`, `KeychainCore.h`; CommonPanels `NSL.h`; LangAnalysis `Dictionary.h`, `LanguageAnalysis.h`; QD `FontSync.h`, `ATSUnicodeObjects.h`, `ATSUnicodeDrawing.h`, `ATSUnicodeFonts.h`, `ATSUnicodeFlattening.h`, `ATSUnicodeGlyphs.h`, `ATSUnicodeTypes.h`; ATS `ATSFont.h`, `ATSTypes.h`, `ATSLayoutTypes.h`, `SFNTLayoutTypes.h`; SecurityHI `URLAccess.h`; ImageCapture `ICAApplication.h`, `ICADevice.h`; Security `cssmkrapi.h`, `cssmspi.h`, `emmspi.h`, `cssmerr.h`, `SecureTransport.h`, `SecKeychain.h`; OpenScripting `OSA.h`, `ASDebugging.h`; IOKit `IOKitLib.h`, `IOSharedLock.h`; Ink `Ink.h`; Metadata `MDItem.h`; CFNetwork `CFHTTPStream.h`, `CFSocketStream.h`; CarbonCore `MacErrors.h`, `Components.h`; AE `AEDataModel.h`; `usr/include/mach` `vm_map.h`, `host_priv.h`, `mach_host.h`, `vm_region.h`, `message.h`, `kern_return.h`.
- Apple, URL Access Manager Reference, 2004 PDF: https://web.archive.org/web/20040329002942id_/http://developer.apple.com:80/documentation/Carbon/Reference/URL_Access_Manager/URL_Access_Manager.pdf; 2008 reference: https://web.archive.org/web/20081211103823id_/http://developer.apple.com/documentation/Carbon/Reference/URL_Access_Manager/Reference/reference.html.
- Apple, Dictionary Manager Reference, 2003 PDF: https://web.archive.org/web/20031028073732id_/http://developer.apple.com:80/Documentation/Carbon/Reference/Dictionary_Manager/DictionaryManagerReference.pdf; deprecation appendix: https://web.archive.org/web/20081011114359id_/http://developer.apple.com/documentation/Carbon/Reference/Dictionary_Manager/DeprecationAppendix/AppendixADeprecatedAPI.html.
- Apple, HTML Rendering Library Reference and deprecation appendix: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/HTML_Rendering_Library/Reference/reference.html, …/DeprecationAppendix/AppendixADeprecatedAPI.html; 2005 chapter pages …/HTML_Rend_Lib/function_group_5.html, function_group_8.html, function_group_12.html, ResultCodes.html (https://web.archive.org/web/2005id_/http://developer.apple.com/documentation/Carbon/Reference/HTML_Rendering_Library/); Carbon Specification: https://web.archive.org/web/2005id_/http://developer.apple.com/documentation/Carbon/Reference/Carbon_Spec_Porting/HTML_Rendering_Library.html.
- Apple, Network Services Location Manager: https://developer.apple.com/library/archive/documentation/Networking/Conceptual/NSL/NSL1/NSL1.html, …/NSL3/NSL32.html, …/NSL3/NSL36.html; OS Services release notes: https://developer.apple.com/library/archive/releasenotes/Carbon/RN-OS_Services/index.html.
- Apple, FontSync Reference: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/FontSync/Reference/reference.html; result codes: https://web.archive.org/web/2005id_/http://developer.apple.com/documentation/Carbon/Reference/FontSync/fontsync_refchap/ResultCodes.html.
- Apple, Language Analysis Manager Reference and deprecation appendix: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/Language_Analysis_Manager/Reference/reference.html, …/DeprecationAppendix/AppendixADeprecatedAPI.html; 64-bit guide: https://developer.apple.com/library/archive/documentation/Carbon/Conceptual/Carbon64BitGuide/OtherAPIChanges/OtherAPIChanges.html.
- Apple, Image Capture Services, ICAApplication: https://web.archive.org/web/20081007145544id_/http://developer.apple.com/documentation/GraphicsImaging/Reference/ImageCaptureServicesRef/ICAApplication/CompositePage.html; Image Capture Services Programming Guide: https://web.archive.org/web/20080724055844id_/http://developer.apple.com/documentation/Carbon/Conceptual/ImageCaptureServicesProgrammingGuide/01Introduction/chapter_1_section_1.html.
- Apple, SCSI Manager Reference and deprecation appendix: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/SCSI_Manager/Reference/reference.html, …/DeprecationAppendix/AppendixADeprecatedAPI.html; Carbon Specification: https://web.archive.org/web/2005id_/http://developer.apple.com/documentation/Carbon/Reference/Carbon_Spec_Porting/SCSI_Manager.html.
- Apple, Ink Services Reference: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/ink_services_ref/Reference/reference.html.
- Apple, Cryptographic Services, CDSA: https://developer.apple.com/library/archive/documentation/Security/Conceptual/cryptoservices/CDSA/CDSA.html.
- Apple, Open Scripting Architecture Reference and deprecation appendix: https://web.archive.org/web/2011id_/http://developer.apple.com/legacy/mac/library/documentation/Carbon/Reference/Open_Scripti_Architecture/Reference/reference.html, https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/Open_Scripti_Architecture/DeprecationAppendix/AppendixADeprecatedAPI.html; Component Manager Reference: https://web.archive.org/web/2009id_/http://developer.apple.com/documentation/Carbon/Reference/Component_Manager/Reference/reference.html; Inside Macintosh: More Macintosh Toolbox: https://developer.apple.com/library/archive/documentation/mac/MoreToolbox/MoreToolbox-339.html.
- Apple, ATSUI Reference (2009) and deprecation appendix: https://web.archive.org/web/20090615073657id_/http://developer.apple.com/documentation/Carbon/Reference/ATSUI_Reference/Reference/reference.html, https://web.archive.org/web/20090620065857id_/http://developer.apple.com/documentation/Carbon/Reference/ATSUI_Reference/DeprecationAppendix/AppendixADeprecatedAPI.html; Legacy ATSUI Reference (2004): https://web.archive.org/web/20040907195404id_/http://developer.apple.com/documentation/Carbon/Reference/ATSUI_Legacy/atsu_legacy_Reference/FunctionGroupIndex.html; ATS for Fonts Reference: https://web.archive.org/web/20090523155915id_/http://developer.apple.com/documentation/Carbon/Reference/ATS/Reference/reference.html and the 2004 function groups 1 and 3 under …/ATS/atsfontsref_Reference/; Apple, TrueType Reference Manual, the `'trak'` table: https://developer.apple.com/fonts/TrueType-Reference-Manual/RM06/Chap6trak.html.
- Apple, MDItem Reference: https://web.archive.org/web/20090925200210id_/http://developer.apple.com/mac/library/documentation/Carbon/Reference/MDItemRef/Reference/reference.html.
- Apple, Keychain Manager Reference and deprecation appendix: https://web.archive.org/web/20090113202147id_/http://developer.apple.com/DOCUMENTATION/Carbon/Reference/Keychain_Manager/Reference/reference.html, https://web.archive.org/web/20080725065111id_/http://developer.apple.com/documentation/Carbon/Reference/Keychain_Manager/DeprecationAppendix/AppendixADeprecatedAPI.html.
- Apple, Secure Transport Reference and deprecation appendix: https://web.archive.org/web/20100703165214id_/http://developer.apple.com/mac/library/documentation/Security/Reference/secureTransportRef/Reference/reference.html, https://web.archive.org/web/20100705041838id_/http://developer.apple.com/mac/library/documentation/Security/Reference/secureTransportRef/DeprecationAppendix/AppendixADeprecatedAPI.html; current CFNetwork constant pages under https://developer.apple.com/documentation/cfnetwork/ (`kCFStreamPropertyHTTPShouldAutoredirect`, `kCFStreamPropertyHTTPProxy`) and https://developer.apple.com/documentation/corefoundation/ (`kCFStreamPropertySocketSecurityLevel` and the level constants).
- Apple open source, xnu-1504.15.3 (https://github.com/apple-oss-distributions/xnu/tree/xnu-1504.15.3): `osfmk/vm/vm_debug.c`, `osfmk/vm/vm_user.c`, `osfmk/ipc/mach_debug.c`, `osfmk/kern/zalloc.c`, `osfmk/mach/host_priv.defs`; xnu-10002.1.13 `osfmk/kern/zalloc.c` for the current zone-information calls.
- This repository's current tree: `src/bridge/cf_stream.c`, `atsui.c`, `fonts.c`, `iokit.c`, `posix.c` (`vm_allocate`, `vm_region`, the socket bridges), `system.c` (`dlopen`, `NSAddImage`), `carbon_events.m` (the Apple Event stubs), `carbon_files.h`, `corevideo.c`, the QTKit stand-in, and `tests/run_tests.py`.
- Black-box, only to check that the tests finish: the six tests run under `build/arm64/32silicon` of this branch's base. Expected outputs were not taken from these runs.

## Decisions

Choices made where the sources are silent. Add to this list when you make one.

- **URL Access is real** for `file`, `http` and `https`: the reference says the manager is always present on Mac OS X and these are documented protocols; a `file://` download is cheap and HTTP goes through the host's URL loading. FTP has no host client left, so it is refused at `URLNewReference` with `kURLUnsupportedSchemeError`, which also makes every upload fail (uploads need FTP).
- **URL Access events** are delivered during the program's own URL Access calls on its thread, never from a host thread, because programs written for cooperative threads expect callbacks at those points; `URLOpen` delivers `kURLInitiatedEvent` at once. `kURLDownloadingEvent` is posted once and `kURLDataAvailableEvent` each time the buffers stop being empty, so a transfer's event sequence is stable.
- **URL Access destinations**: an existing file named by the FSSpec without `kURLReplaceExistingFlag` is `kURLDestinationExistsError` (the flag's description), and a numbered name is used only when the FSSpec names a folder (the function descriptions' example). The two descriptions disagree; this reading keeps both.
- **URL Access errors without a documented code**: 404 and 410 are `fnfErr` (in the reference's list of other results), other HTTP errors and unreachable hosts `kURLServerBusyError`, an abort `userCanceledErr`, a used reference and buffer calls on file transfers `kURLInvalidCallError`.
- **URL Access values**: the version is 2.0.3 (`0x02038000`), the last the reference describes; buffers are at most 32 KB; a resource without a name is `untitled`; folder listings are names in byte order with line feeds; `kURLStatusString` uses five fixed English words.
- **`S32_NO_NETWORK` keeps loopback open**, so tests can serve themselves, and now also binds the host-side transfers of the bridges.
- **`MDItemCopyAttributeList` stops at a `NULL` name**, the convention of the header's own rewrite to `__MDItemCopyAttributesEllipsis1`; the documentation names no terminator.
- **`SSLGetTrustedRoots` retains each certificate**, as its header says callers must release them.
- **`KCMakeKCRefFromFSSpec` uses `SecKeychainOpen`**, which never creates a file.
- **HTMLRendering's utilities work** although the renderer is reported missing, since they only convert URLs and file references.
- **NSL**: `NSLOpenNavigationAPI` is `kNSLInitializationFailed` (the header's "DO NOT CONTINUE"), later calls `kNSLNotInitialized`, the dialog calls `kNSLUILibraryNotAvailable`; the hex coding uses upper-case digits and also encodes the space; the error strings are the constants' names; the library version is 1.0 (`0x00010000`), since the reference gives no value.
- **FontSync**: `FNSEnabled` is false, creation calls `unimpErr` (no FontSync code fits "FontSync is absent"), calls on references and profiles the invalid-reference and invalid-profile codes.
- **Language Analysis and the Dictionary Manager report** the versions Mac OS X 10.7.5 reports, `0x01528000` and `0x01608000`.
- **Image Capture**: there is a device list object with no devices, so programs that walk it see an empty list; the device-browser and notification calls return `noErr` and do nothing; `ICAImportImage` is `kICADeviceNotFoundErr` without a panel; asynchronous calls run at once and call their completion before returning.
- **SCSI**: `scsiFunctionNotAvailable` for every function code, stored in `scsiResult` in both modes, no completion.
- **CSSM**: the CSSM-level `CSSMERR_CSSM_FUNCTION_NOT_IMPLEMENTED` for all 20, since cssmerr.h defines no key-recovery codes.
- **AppleScript debugging**: `badComponentInstance`, because 32Silicon's Component Manager has no scripting component.
- **ATSUI**: the highlight is one rectangle per line in port coordinates, rounded outward; the baseline values come from ascent, descent and x-height as in 4.3; the handle flattening record is private; `ATSFontActivateFromFileSpecification` always activates locally; global fallbacks only affect transient font matching.
- **IOKit**: a null connection gives `MACH_SEND_INVALID_DEST` without calling the host; `IOMapMemory` remaps into the guest window.
- **IOSharedLock**: a locked word holds 1 and waiting yields the thread.
- **mach**: `vm_map_64` maps only anonymous memory; `task_wire` succeeds without effect; the debugging and privileged calls fail as release kernels do; a task other than the guest's own is `KERN_INVALID_ARGUMENT`.
- **The Apple Event descriptor model is guest-side** (this replaces the specification's first plan, a bridge to the host's Apple Event Manager, decided while implementing): a guest `AEDesc`'s `dataHandle` is an opaque handle to a runtime record holding the type and the bytes in the guest's byte order, or the items of a list or record, as [`carbon-text-browser.md`](carbon-text-browser.md#apple-event-descriptors) specifies for Navigation Services. It is built on the Apple event records the window family keeps in `carbon_events.m`, so events, records and lists are one model and the parameter and attribute calls read real data; host Apple event descriptors could not carry guest file types (an `FSRef` or `FSSpec` is the guest's, made by the guest File Manager) nor the events the window family dispatches. Only data coercions go to the host.
- **Dictionary files** use the documented header and a property-list body of 32Silicon's own; real Japanese dictionaries made by Apple's access methods are refused with `dcmNoAccessMethodErr`. The one access method is `32Silicon Records`. Records sort by key bytes then unique ID; trie searches are prefix and suffix matches of the search key; a search on a field without `kDCMIndexedFieldMask` is `dcmBadKeyErr`; `checkOnly` with a duplicate returns `dcmDupRecordErr` and its ID; an entry for the key field in a record's data is ignored; a new dictionary has the access-method, permission and listing properties, in that order; protect keys are not checked; every change is written at once.

### Decisions made while implementing

- **Phase 1.** URL Access is `src/bridge/url_access.c`; the 1.4 bridges are in `cf_stream.c` (streams) and `longtail.c` (Metadata, Keychain, Secure Transport).
  - **HTTP is the runtime's own HTTP/1.1 client** on a host socket, with the host's TLS on a `CFStream` pair over that socket for `https`, rather than `NSURLSession` or `CFReadStreamCreateForHTTPRequest`. The URL Loading System applies App Transport Security, which refuses cleartext HTTP to public names when the runtime runs inside an app bundle whose `Info.plist` has no exception, and ATS does not apply to sockets, so this is the way "cleartext HTTP must work as it did" holds whatever bundle the runtime is in. Nothing is cached and no cookie or credential store is used. Each request sends `Host`, `User-Agent`, the `kURLHTTPRequestHeader` lines, `Content-Length` for a body and `Connection: close`; bodies are read by `Content-Length`, chunked or to the end of the connection. Redirections are followed up to 12 times (303, and 301 or 302 of a method other than GET, become GET without the body). The 401 and 407 retry uses Basic authentication. The system's HTTP proxy (`CFNetworkCopySystemProxySettings`) is used for `http` URLs to hosts that are not loopback; `https` goes direct, since a `CONNECT` tunnel could not be tested here.
  - **What "resolves to a loopback address" means under `S32_NO_NETWORK`**: only `localhost` and literal loopback addresses (`127.0.0.0/8`, `::1`, also in brackets and IPv4-mapped) are accepted, and any other name is refused without being looked up, because a DNS query would itself leave the machine. The same test refuses the host-side streams: `CFReadStreamCreateForHTTPRequest`, `CFReadStreamCreateWithFTPURL` and `CFStreamCreatePairWithSocketToNetService` (the service's target host) still create the stream, marked with an associated object, and for a marked stream `CFReadStreamOpen`/`CFWriteStreamOpen` return false, the status is `kCFStreamStatusError`, the error `{kCFStreamErrorDomainPOSIX, EACCES}` (`CopyError` a POSIX-domain `CFError`), reads and writes -1, so nothing is sent. Guest `sendmsg` is not bridged, so the socket rule covers `connect`, `bind` and `sendto`; `gethostbyname` and `gethostbyaddr` stay refused, as before.
  - **References** are never freed: a disposed reference keeps its record, marked dead, so its token is never handed out again and stays an invalid reference. A transfer that runs when its reference is disposed is stopped (the socket is shut down) and finishes on its own thread.
  - **`URLDownload` runs its transfer on the calling thread** (it "does not return until the download is complete" and posts no events to anyone); `URLOpen` runs it on a new host thread. The state machine and the event queue only advance during the guest's own calls, so `kURLDataAvailableEvent` is posted when an update finds the buffers non-empty, and a transfer that has already ended by the first call still posts 1, 4, 5, 21, 6 and 9 in order.
  - **When properties are known**: the URL, host, security flag, authentication type, user name, password, status string, request method (`GET`) and user agent at once; the request header and body once set; the size, modification date, MIME type, name, file type and creator, character set, item count, response header and final URL at resource found. A property that fails a transfer before resource found stays unknown.
  - **Destinations**: the destination is opened at resource found, so a missing source creates nothing; an existing file without `kURLReplaceExistingFlag` is `kURLDestinationExistsError` at that point. A folder copied from a `file://` URL into an FSSpec destination becomes a folder there (data forks only, `kURLTotalItems` its file count); folders into memory buffers, like into a handle, are `paramErr`.
  - **Generated bridges.** Hand-writing calls of `MDItem.h` and `KeychainCore.h` makes `tools/gen_c_bridges.py` treat those headers as emulated and drop their other plain calls, so `MDItemGetTypeID`, `KCCountKeychains` and `KCIsInteractionAllowed` are written by hand too (they forward to the host). The Secure Transport and Keychain calls are looked up in `Security.framework` at run time, since the runtime does not link it.
- **Phase 4.** The calls are in `src/bridge/atsui.c`, on its styles and layouts.
  - **Handle text**: a layout made from a handle keeps the handle and reads its master pointer at each measurement and drawing; `ATSUSetTextPointerLocation` drops it again.
  - **`ATSUMeasureText`** builds its line without the layout's justification, the only control that changes a line's typographic bounds here (flush and rotation only move it).
  - **`ATSUGetTextHighlight`**: a region handle is valid when its master pointer is set; the rectangle is stored with the QuickDraw model's `qt_region_set_rect`.
  - **Fallbacks** reach drawing as a CoreText cascade list (`kCTFontCascadeListAttribute`) on the run's font when the layout has transient font matching on. CoreText's own cascade cannot be switched off, so `kATSUSequentialFallbacksExclusive` behaves as `…Preferred` (the listed fonts are tried first, then the system's); `kATSULastResortOnlyFallback` cascades to the LastResort font.
  - **Glyph drawing into a port** draws into a bitmap the size of the port and composites it, as text drawing does; glyphs use their style's colour, else the port's foreground colour.
  - **ATS font files**: the current SDK marks `ATSFontActivateFromFileReference` and `ATSFontGetFileReference` unavailable (`ATS_LEGACY_API`), so the font's file is CoreText's `kCTFontURLAttribute` and activation is `CTFontManagerRegisterFontsForURL` with `kCTFontManagerScopeProcess`, which, like `kATSFontContextLocal`, only reaches this process. The container is a runtime record behind a guest handle. `ATSFontGetFileReference` is written by hand the same way, since the test compares against it and it was fail-soft before.
  - **Tracking** of a font without a `'trak'` table (or without data for the orientation) counts 0, so every index is `paramErr`.
- **Phase 5.** The managers are `src/bridge/obsolete.c`; calls that only answer a code share one bridge per code.
  - **`kICADevicesArrayKey`** is a data symbol the runtime now exports, a string whose value is its own name (the headers give no value); the device list object is the fixed `ICAObject` `0x53333244`. `ICASendNotification` and `ICASendNotificationAndWaitForReply` have no completion routine, so they store and return `kICAInvalidObjectErr` at once. A parameter block's header is `ICAError err` then `refcon`, packed to 2 bytes, so objects start at offset 6.
  - **`InvokeOSASendUPP`** passes eight arguments, one more than the runtime's generic UPP invokers, and is written out.
  - **HTML utilities**: the absolute URL is `CFURLCreateWithString` of the link against the root, made absolute; a C-string result is that URL's string. An FSRef that names nothing is `fnfErr`; a `file://` URL whose folder is missing is `dirNFErr` for the FSSpec form.
  - **NSL**: the byte 0 is copied, not encoded; a code outside the NSL range with a non-zero context gets its decimal number as the problem string.
- **Phase 6.** The calls are `src/bridge/mach_rest.c`.
  - **Locks**: the `IO…` and `ev_…` names share one implementation, a compare-and-swap of the guest word from 0 to 1 (acquire) and a store of 0 (release); a NULL lock pointer does nothing.
  - **The old IOKit calls** pass at most 16 scalars each way, the limit of IOKit's scalar calls, and are `kIOReturnBadArgument` beyond it; outputs are stored only on success. `IOMapMemory` keeps the host's own mapping after remapping it into the guest window, since unmapping it could make the driver tear the memory down. Only the null-connection path can run here (no guest can open a connection yet).
  - **`vm_region_recurse`** sees the guest window as `vm_region` does: a region is a run of pages with one protection. **`vm_map_64`** takes `cur_protection` and ignores `max_protection`, `inheritance` and `copy`; an alignment larger than a page is found with `gmem_reserve` and then mapped there.
- **Phase 7.** The descriptor model is `src/bridge/ae_desc.c` (shared with `carbon_events.m` through `ae_desc.h`, which host code such as Navigation Services can use to build descriptors), the Dictionary Manager `src/bridge/dictionary.c`.
  - **Descriptors**: a list item's keyword is `typeWildCard`. `AEPutPtr` and `AEPutDesc` take index 0 or the count plus one to append and are `errAEIllegalIndex` beyond; they need a list (a record is `errAEWrongDataType`). `AEGetDescData` and `AEGetDescDataSize` of a list, record or event give no bytes. When a program changes an `AEDesc`'s `descriptorType` itself, the record takes the new type; a `typeNull` descriptor is always the null descriptor. Attributes the program did not put are answered for `keyEventClassAttr`, `keyEventIDAttr`, `keyReturnIDAttr`, `keyTransactionIDAttr`, `keyEventSourceAttr` (`kAESameProcess`), `keyAddressAttr` (the target given to `AECreateAppleEvent`, else the process ID) and `keyInteractLevelAttr` (the send mode's interaction bits).
  - **Dictionary files** are rewritten through a temporary file next to them (`NAME.s32-new`) and a rename. `DCMCreateDictionaryIterator` does not enter folders whose names have an extension (Dictionary Services bundles) or start with a dot, and reads only a file's first 76 bytes unless they are a dictionary header. Dictionaries, references and iterators are never freed, so their tokens stay stale after unregistering, closing or disposing; an unknown token is `dcmParamErr`, a closed reference `dcmDictionaryNotOpenErr`. `checkOnly` needs no write access. `DCMGetFieldData` of the key field gives the key bytes. `DCMIterateFoundRecord` checks `pDCMListing` again at each call. `DCMReorganizeDictionary` adds its extra capacity to the recorded capacity.
  - **Test fix**: `longtail_dictionary.c` passed `"\02032Silicon Records"` to `DCMGetAccessMethodIDFromName`, a Pascal string whose length byte (16) leaves out the last letter of the 17-character name the same test reads from the header; the escape is now `\021`. No expected line changed.

## Open questions and how they were decided

- **Should the HTML Rendering Library be built on WebKit?** It is "deprecated as of Mac OS X v10.4", draws through QuickDraw controls embedded in Carbon windows, and its callbacks expect HTML 3.2 behaviour. Building it would be a project of its own; reporting the documented "not available" code is honest and lets programs fall back. Decided: documented failure.
- **Real camera capture or none?** QTKit capture maps onto AVFoundation, but under 32Silicon's test and harness rules no run may open a camera. Decided in [`objc-32bit.md`](objc-32bit.md): headless runs and runs without permission have no devices, window sessions list the host's devices once access is granted, and a switch adds synthetic devices for tests.
- **NSL over Bonjour?** NSL's request and result formats are documented only loosely and nothing in the corpus needs them. Decided: documented failure, with the documented URL utilities working.
- **Which Apple Event calls belong here?** Only the descriptor model the Dictionary Manager needs (7.1). Sending and receiving Apple events stays with [`carbon-windows.md`](carbon-windows.md).
- **Where do synthetic capture devices come from in tests?** The runner cannot give one test its own environment, so `tests/run_tests.py` now sets `S32_CAPTURE_TEST_DEVICES=1` for every test; only the capture code reads it.

## Checked against Mac OS X 10.7.5

The tests' programs also run on real 32-bit Mac OS X 10.7.5 (`tools/lion/ask.py`, `tests/check_lion.py`).

- **Kept although 10.7 dropped it**: URL Access, the HTML Rendering Library, the Network Services Location Manager and the CSSM service-provider calls fail or stop the program on 10.7 (URL Access and HTML Rendering calls are `paramErr`); programs from 10.4 to 10.6 could rely on them, so they keep working.
- **The Dictionary Manager** on 10.7 has no access method that can make a dictionary, so its records cannot be compared there; its errors for bad IDs, files and references are 10.7's.
- **SCSI Manager** calls answer -4 (`unimpErr`) and never call the completion routine.
- **Image Capture**: an event registration without a routine is `paramErr`.
- **Proxy scripts** given as `file://` URLs are read and run.
- **Net services, proxies, HTTP messages and authentication** answer as on 10.7 (`network_services`, `http_messages`).
- **Not done**: FontSync. 10.7 still makes font and font-sync references and profiles; 32Silicon answers as if there were none.

## History

- Tests: `9efc716`, with two fixes in `dc33143`. Specification: the commit that adds this file.
- Phase 1 implemented from this specification by a separate session that had only this document, the tests, the 10.6 and current SDK headers and the public documentation: the commit that adds this line. No test or expected line changed. Nothing Apple ships was disassembled.
- Phase 2 implemented, as recorded in [`objc-32bit.md`](objc-32bit.md#history).
- Phase 3 implemented, as recorded in [`objc-32bit.md`](objc-32bit.md#history).
- Phase 4 implemented by the same session: the commit that adds this line. No test or expected line changed.
- Phase 5 implemented by the same session: the commit that adds this line. No test or expected line changed.
- Phase 6 implemented by the same session: the commit that adds this line. No test or expected line changed.
- Phase 7 implemented by the same session: the commit that adds this line, which also amends 7.1 (the descriptor model is guest-side, see Decisions) and fixes the length byte of one Pascal string in `longtail_dictionary.c`. The specification is now implemented.
