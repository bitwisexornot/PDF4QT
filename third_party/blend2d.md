<!-- blend2d.md | third_party/blend2d.md | rev 1.10.0 -->
# Bundled rasterizer

| Library | Version | Source | License |
| --- | --- | --- | --- |
| Blend2D | 0.22.0 | [6ef1b878e7d64ccb334322857491fff6fbe4e869](https://github.com/blend2d/blend2d/tree/6ef1b878e7d64ccb334322857491fff6fbe4e869) | [Zlib](blend2d/LICENSE.md) |
| AsmJit | 1.26.0 | [278dfe979a2facad7de271ff152af5868dd4d395](https://github.com/asmjit/asmjit/tree/278dfe979a2facad7de271ff152af5868dd4d395) | [Zlib](asmjit/LICENSE.md) |

PDF4QT builds Blend2D as a private static dependency of Pdf4QtLibCore.
On x86, x86-64 and AArch64, Blend2D compiles its raster pipelines at runtime
using embedded AsmJit. Set `BLEND2D_NO_JIT=ON` in CMake to use portable
pipelines. No additional downloads or runtime libraries are required.

To refresh these snapshots, copy each upstream `CMakeLists.txt`, `LICENSE.md`
and the C++ sources and headers under the corresponding `blend2d/` or
`asmjit/` directory. Omit `*_test.cpp`, standalone test and demo directories,
tools and debugger files. Keep the internal headers explicitly listed in
the upstream CMake targets, including their test support headers. Verify
both build configurations and update the installed license copies in
`3rdparty_licenses` when the license texts change.
