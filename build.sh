#!/bin/sh
# build/universe.exe (msys2 ucrt64)
set -e
cd "$(dirname "$0")"
export PATH=/c/msys64/ucrt64/bin:$PATH
mkdir -p build/obj
rm -f build/obj/*.o
for f in amiga/*.cpp universe/*.cpp; do
  g++ -std=c++20 -O2 -Wall -Wextra -c -o build/obj/$(basename $f .cpp).o $f || touch build/obj/failed &
done
wait
[ ! -e build/obj/failed ] || { rm build/obj/failed; exit 1; }
g++ -static -o build/universe.exe build/obj/*.o $(sdl2-config --static-libs | sed 's/-lSDL2main//; s/-mwindows//; s/-Dmain=SDL_main//') -lcomdlg32
