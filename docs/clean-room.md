# Clean-room rules

32Silicon reproduces how 32-bit macOS behaved without using Apple's implementation of it. These rules say what may inform the code.

## Allowed

- **Public documentation**: Apple's developer documentation, technical notes and Q&As, and published books such as Inside Macintosh.
- **Interfaces**: SDK headers, and the symbol tables and version numbers of the SDK's stub libraries. These are read for names, types, signatures and constants. The generated tables in `src/bridge` hold names and signature codes, not header text.
- **Black-box behaviour**: what programs do when run. This covers apps running under 32Silicon (call and message traces at the bridge boundary, such as `S32_TRACE_CALLS` and `S32_OBJC_TRACE`) and small test programs run on real 32-bit macOS, with their results recorded.
- **Open-source code**, used under its license with its notices kept: the libraries in `vendor/`, zlib, and Apple's open-source releases.
- **FFmpeg's Sorenson Video and QDesign Music decoders**, as an exception. FFmpeg is open source, but these decoders were written by studying the original ones. They are used as FFmpeg ships them plus the patches in `src/oldcodecs`, in a library of their own (`tools/build_oldcodecs.py`), and nothing from them goes into 32Silicon's own code. The patches are FFmpeg's licence too; ours correct mistakes found by comparing the decoders' output with what QuickTime plays. FFmpeg may be used where its licence is open: its LGPL parts, not those that need `--enable-gpl` or `--enable-nonfree`.
- **Games, for diagnosis only.** A game's binary may be disassembled to find out why it fails. That includes DRM wrappers embedded in game executables, such as Valve's Steam DRM. What is learned may only lead to general fixes. No game-specific code, addresses or patches go into 32Silicon.

## Not allowed

- Disassembling, decompiling or class-dumping Apple's binaries (frameworks, apps and the system itself) or any other non-game software.
- Asking the Objective-C runtime of any macOS for the methods of Apple's classes. That is a class dump too. `src/bridge/method_types.h` was first made that way, and on 24 December 2026 it was made again from the SDK's headers alone (`tools/gen_method_types.py`).
- Reading Apple source that was not published as open source.
- Using code, notes or memory that came from either of those.

## Reimplementing 32-bit-only APIs

Some APIs no longer exist on the host, such as QuickTime, QuickDraw and the Sound Manager. Each one is reimplemented in two steps:

1. **Specification.** A description of the behaviour, written only from allowed sources, with tests. Expected results come from documentation or from recordings made on real 32-bit macOS.
2. **Implementation.** Done by a session that has only the specification, the tests, public documentation and this repository's current tree. It works without the material excluded above.

The commit that adds a reimplementation names its specification and its sources.
