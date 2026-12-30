#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 || ! -f "$1/configure" ]]; then
    printf 'Usage: %s <extracted FFmpeg source directory>\n' "$0" >&2
    exit 2
fi

export PATH="/usr/bin:$PATH"
cd "$1"
sh configure \
    --target-os=mingw32 --arch=x86 --enable-cross-compile \
    --cc=i686-w64-mingw32-clang --cxx=i686-w64-mingw32-clang++ \
    --ar=llvm-ar --nm=llvm-nm --ranlib=llvm-ranlib --strip=llvm-strip \
    --enable-shared --disable-static --disable-programs --disable-doc \
    --disable-debug --disable-x86asm --disable-everything --disable-autodetect \
    --disable-network --disable-avdevice --disable-avfilter \
    --disable-swscale --disable-swresample --enable-dxva2 \
    --enable-demuxer=mov --enable-protocol=file --enable-parser=hevc \
    --enable-decoder=hevc --enable-hwaccel=hevc_dxva2
mingw32-make -j3 SHELL=/usr/bin/sh WINDRES=i686-w64-mingw32-windres
