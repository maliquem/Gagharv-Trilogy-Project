#!/bin/sh
# Compila a DLL de um jogo. Rodar pela fila: sh runtime/build.sh ed3
set -e
cd "$(dirname "$0")/$1"
B="C:/Users/Jael/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin"
PATH="$(cygpath "$B"):$PATH"
[ -f build/build.ninja ] || cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$B/i686-w64-mingw32-g++.exe"
cmake --build build -j 2
