#!/bin/bash
# GANUPI: fgemu: Snapdragon frame generation's shaders (dm/gfx/vk_android/qfg) run on a computer over frames recorded with DM_FG_CHECK.
#   build.sh [shader folder] [binary name]   makes dm/tools/fgemu/out/<binary> (default: the tree's shaders, fgemu); needs clang++ with C++20
#   prep.sh <folder>                          the recording's PNGs as .rgb files (needs ffmpeg)
#   out/fgemu <folder> [dev=1 diag=1 out=<count>]   see main.cpp
# A copy of the shader folder with a change, built under another name, is measured against the tree's on the same frames in a few seconds
cd "$(dirname "$0")" || exit 1; src=${1:-../../gfx/vk_android/qfg}; bin=${2:-fgemu}; mkdir -p out/gen-$bin
python3 gen.py "$src" out/gen-$bin down search smooth still warp && clang++ -std=c++20 -O2 -I. -o out/$bin main.cpp out/gen-$bin/sh_*.cpp
