#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
app=build/mac/BeatVernier.app
mkdir -p "$app/Contents/"{MacOS,Resources}
cp macos/Info.plist "$app/Contents/"
cp LICENSE licenses/Apache-2.0.txt docs/Hangul-OFL.txt "$app/Contents/Resources/"
python3 packaging/icons.py build/mac
iconutil -c icns build/mac/bunny.iconset -o "$app/Contents/Resources/bunny.icns"
xcrun clang++ -std=c++20 -mmacosx-version-min=12.0 -arch arm64 -arch x86_64 -Os -fobjc-arc -I. \
  -DAPP_API -DBV_PIXEL macos/Main.mm -framework Cocoa -framework CoreAudio -framework AVFoundation \
  -Wl,-dead_strip -o "$app/Contents/MacOS/BeatVernier"
codesign --force --sign - "$app"
codesign --verify --strict "$app"
lipo "$app/Contents/MacOS/BeatVernier" -verify_arch arm64 x86_64
ditto -c -k --keepParent "$app" build/mac/BeatVernier-macOS.zip
if [[ -z "${CI:-}" ]]; then open -R "$app"; fi
