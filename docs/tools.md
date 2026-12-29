# Building, testing and the tools

## Building and testing

You need the Xcode Command Line Tools.

```
make              # build/arm64/32silicon and libs32host.dylib, which belongs beside it
make test         # build the i386 test programs and run them
make check        # the same, and one variant of each program on the x86_64 build: before every push
make test-all     # every variant on every backend: before a release
make unit         # check the x87 and SSE/MMX units against the recorded hardware results
make fuzz         # check the interpreter against 900,000 recorded random instruction cases
make games        # boot the game bundles in build/games headless and muted
```

About 1,300 of the test runs need the Mac OS X 10.6 SDK, which comes with Xcode 4.3.3. Put the path of `MacOSX10.6.sdk` in `S32_SDK_10_6`; without it they are skipped.

On an Intel Mac, `make both`, `make test-all`, `make unit-live` and `make fuzz-live` also build and check the x86_64 build against the processor itself, and `make reference` re-records `tests/reference`.

Current Xcode can compile i386 code but can no longer link it. The test programs are therefore linked with `tools/i386ld.py`, a small linker for exactly this purpose.

## Generators and surveys

`tools/gen_c_bridges.py` regenerates `src/bridge/generated_c.h`. It reads the headers of CoreFoundation, CoreGraphics, CoreText, ImageIO, OpenAL, CommonCrypto, CoreServices, ApplicationServices, Security, CFNetwork, SystemConfiguration, DiskArbitration, IOSurface, CoreMIDI, IOKit, the audio frameworks and the C library from `MacOSX13.3.sdk` (Command Line Tools) twice: once for i386, and once for the host's architecture. Every function whose arguments and result convert mechanically gets a signature: about 2,900 of them, called through libffi, with guest callbacks behind libffi closures. `docs/bridges/generator.md` describes the conversions.

Some functions are deliberately left to hand-written bridges:
- functions that use a type a hand-written bridge already uses, since the runtime may emulate it (as it does FSRef and Memory Manager handles);
- in the Carbon-era frameworks, functions from a header the runtime partly emulates, unless they deal in CF objects;
- functions that take reference numbers, address-carrying integers or a `va_list`;
- C library calls that manage the process, memory, threads or signals;
- display-mode, display-configuration and gamma changes, which the runtime emulates;
- audio output that would bypass the audio tap, device access, privileged or machine-wide changes, network lookups and host dialogs.

In headless runs, generated event posting, event taps, screen capture and URL launching fail instead of reaching the user's session; in muted runs, system sounds, speech and MIDI output do nothing.

C library calls keep the guest's `errno`, and functions the 32-bit headers rename to `$INODE64` are registered under that name. A hand-written bridge of the same name takes precedence. `--report` lists what was skipped and why. See [docs/compatibility.md](compatibility.md) for where this fits.

`tools/api_map.py` maps every C function the i386 SDK declares and says whether 32Silicon bridges it, the host still exports it, or it only existed in 32-bit macOS. With `--exports --i386-sdk MacOSX10.6.sdk` it reads the SDK's i386 stub libraries instead, covering every exported function, data symbol and Objective-C class, including undeclared ones. `MacOSX10.6.sdk` comes from Xcode 4.3.3.

`tools/gen_failure_values.py` takes `--i386-sdk` more than once. Passing `MacOSX13.3.sdk` and then `MacOSX10.6.sdk` adds failure values for QuickTime and QuickDraw, whose headers later SDKs dropped.

`tools/harness.py APP_OR_LIST...` smoke-tests a corpus. It runs each app headless and muted with a scratch `HOME`, inside a `sandbox-exec` profile that blocks the network and any write outside the run's folder. An explorer input script clicks around and presses keys. Results go to `build/harness/` (or `--out`): each run's record and last frame, and a summary that ranks failure buckets (crashes, exits, unimplemented functions, alerts) by how many apps they affect.

`tools/import_census.py` scans apps and reports how much of what they import from macOS is bridged, has a 64-bit equivalent, or only ever existed in 32-bit macOS. It then ranks the missing imports by how many apps need them, and fingerprints each app's engines and runtimes (SDL, Mono/Unity, Cider, Qt, OpenAL, OpenSSL and others).
