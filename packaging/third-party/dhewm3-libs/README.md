# License texts for the DLLs taken from dhewm3-libs

The MSVC testbuilds (`win_msvc.yml`) and the win32 MinGW testbuild's `curl.dll` (`win32.yml`) bundle DLLs from
[dhewm3-libs](https://github.com/dhewm/dhewm3-libs), which ships no license texts. The CI copies this folder
into those packages as `misc/docs/third-party/`. (The MinGW jobs' other DLLs take their texts from the archives
they are downloaded with.)

Identified from the DLLs on dhewm3-libs `master` on 2026-12-01; texts taken from those projects' release tags.
If dhewm3-libs updates a library, check that its license has not changed.

| DLL | Project and version | License | Text |
|---|---|---|---|
| `SDL2.dll` | SDL 2.32.6 | zlib | `SDL2/LICENSE.txt` |
| `OpenAL32.dll` | OpenAL Soft 1.23.1 | LGPL-2.0-or-later — source: https://github.com/kcat/openal-soft/releases/tag/1.23.1 | `OpenAL-Soft/COPYING` |
| `libcurl-4.dll` (shipped as `curl.dll`) | curl 8.9.1 (Schannel TLS), statically linked with nghttp2 1.62.1, libssh2 1.11.0, brotli, libpsl, zlib 1.3.1 | curl; MIT; BSD-3-Clause; MIT; MIT; zlib | `curl/` |
