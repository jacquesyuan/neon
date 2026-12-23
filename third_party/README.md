# Third-party dependencies

## Catch2 3.5.2

- Files: `catch2/catch_amalgamated.hpp`, `catch2/catch_amalgamated.cpp`.
- Source: Catch2 v3.5.2 release archive.
- License: Boost Software License 1.0; see `catch2/LICENSE.txt`.
- Use: unit and integration test harness only. It is not linked into the engine library or CLI.

## stb_image 2.34

- File: `stb/stb_image.h`, with implementation in `stb/stb_image.cpp`.
- Source: `nothings/stb` master archive, stb_image v2.34.
- License: public domain or MIT (the vendored `stb/LICENSE.txt` contains both
  choices); see the header and license for the full terms.
- Use: PNG, JPEG, and HDR image decoding for asset validation/metadata. It is
  isolated in the asset importer and is not a rendering backend.

The engine otherwise uses only the C++20 standard library and operating-system
thread/filesystem APIs. No proprietary engine code or assets are included.
