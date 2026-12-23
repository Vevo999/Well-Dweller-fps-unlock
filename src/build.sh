#!/bin/sh
# Needs mingw-w64: apt install g++-mingw-w64-x86-64
cd "$(dirname "$0")" && x86_64-w64-mingw32-g++ -O2 -Wall -Wno-attributes -shared -static -s -o "${1:-../version.dll}" wdfps.cpp version.def
