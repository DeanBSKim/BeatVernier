#!/usr/bin/env bash
# Package a MinGW-w64 build on Debian with NSIS 3.11.
set -euo pipefail
cd "$(dirname "$0")/.."
build=build/win64
out=$build/out
sdk=$(sed -n 's/^BV_VST3_SDK:PATH=//p' "$build/CMakeCache.txt")
doc=${MINGW_DOC:-/usr/share/doc}
mkdir -p "$out/licenses"
cp licenses/Apache-2.0.txt "$out/licenses/"
cp LICENSE "$out/licenses/BeatVernier.txt"
cp docs/Hangul-OFL.txt "$out/licenses/"
cp "$sdk/pluginterfaces/LICENSE.txt" "$out/licenses/VST3-interfaces.txt"
cp "$doc/gcc-mingw-w64-x86-64-posix/copyright" "$out/licenses/GCC.txt"
cp "$doc/mingw-w64-common/copyright" "$out/licenses/MinGW-w64.txt"
makensis -V2 windows/Setup.nsi
