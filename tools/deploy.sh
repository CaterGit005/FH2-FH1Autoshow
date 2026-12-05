#!/bin/sh
# Build and copy FH1Autoshow.dll to the game's mod folder.
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=fh2-mod-platform/cmake/mingw-w64-x86_64.cmake >/dev/null
cmake --build build --target gridcarmenu
cp -v build/FH1Autoshow.dll "D:/Games/FH2/azimuth-windows/fh2-mods/FH1Autoshow.dll"
