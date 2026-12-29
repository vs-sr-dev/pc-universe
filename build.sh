#!/bin/sh
# build/universe.exe (msys2 ucrt64); KIT=../cd32kit builds with a kit beside this folder
set -e
cd "$(dirname "$0")"
export PATH=/c/msys64/ucrt64/bin:$PATH
KIT=${KIT:-cd32kit}
rm -rf build/obj build/src
mkdir -p build/obj build/src
cp -r "$KIT" build/src/cd32kit
cp -r universe build/src/
for f in build/src/cd32kit/*.cpp build/src/universe/*.cpp; do
  case $f in */cd32kit/window.cpp|*/cd32kit/runner.cpp) continue ;; esac      # this game has its own
  g++ -std=c++20 -O2 -Wall -Wextra -c -o build/obj/$(basename $f .cpp).o $f || touch build/obj/failed &
done
wait
[ ! -e build/obj/failed ] || exit 1
g++ -static -o build/universe.exe build/obj/*.o $(sdl2-config --static-libs | sed 's/-lSDL2main//; s/-mwindows//; s/-Dmain=SDL_main//') -lcomdlg32
