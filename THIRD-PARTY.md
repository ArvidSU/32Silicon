# Other software

The [MIT License](LICENSE.md) covers everything in this repository except the two patches named below. The build downloads the projects in this table, which keep their own licences. A 32Silicon app that you build contains compiled code from them, so their terms apply too if you pass it on.

| Project | Version | Used for | Licence |
|---|---|---|---|
| [libstdcxx](https://github.com/apple-oss-distributions/libstdcxx) | 104.1 | C++ library for 32-bit programs | GPL 2 or later with the GCC runtime exception |
| [libcppabi](https://github.com/apple-oss-distributions/libcppabi) | 26 | C++ exceptions for 32-bit programs | GPL 2 or later with the GCC runtime exception; parts MIT and University of Illinois |
| [libunwind](https://github.com/apple-oss-distributions/libunwind) | 35.4 | Stack unwinding for 32-bit programs | Apple Public Source License 2.0 |
| [glslang](https://github.com/KhronosGroup/glslang) | vulkan-sdk-1.4.357.0 | Reading OpenGL shaders | BSD 3-Clause, BSD 2-Clause, MIT, Apache 2.0 and others, see its `LICENSE.txt` |
| [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross) | vulkan-sdk-1.4.357.0 | Writing Metal shaders | Apache 2.0 |
| [FFmpeg](https://github.com/FFmpeg/FFmpeg) | n9.1 | Sorenson Video and QDesign Music | LGPL 2.1 or later |

`src/oldcodecs/*.patch` change FFmpeg and are under FFmpeg's licence, LGPL 2.1 or later. FFmpeg's decoders are built into a library of their own, `liboldcodecs.dylib`, with FFmpeg's licence beside it, so that you can replace it with your own build.

The app on the releases page has these licences in `Contents/Resources/Licences`. The source code of FFmpeg, libstdcxx, libcppabi and libunwind that it was built from is attached to the same release.

32Silicon is not made or endorsed by Apple, Valve or the makers of any program it runs. Their names and trademarks belong to them.
