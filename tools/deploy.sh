#!/bin/sh
# Build and copy GridCarMenu.dll to the game's mod folder.
set -e
cd "$(dirname "$0")/.."
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE=fh2-mod-platform/cmake/mingw-w64-x86_64.cmake >/dev/null
cmake --build build --target gridcarmenu
cp -v build/GridCarMenu.dll "D:/Games/FH2/azimuth-windows/fh2-mods/GridCarMenu.dll"
cmp -s build/GridCarMenu.dll "D:/Games/FH2/azimuth-windows/fh2-mods/GridCarMenu.dll" || { echo "NOT INSTALLED: the game still has the old GridCarMenu.dll (close the game and deploy again)"; exit 1; }
