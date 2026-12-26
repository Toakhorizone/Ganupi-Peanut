#!/bin/sh
# GANUPI: writes ../vka_present_smaa.h from the shaders and SMAA's two lookup textures in this folder: sh dm/gfx/vk_android/smaa/make.sh <the NDK's glslc>
set -e
cd "$(dirname "$0")"; G="$1"; O=../vka_present_smaa.h
spv() { echo "static const uint32_t $1[] = {"; shift; "$G" -O --target-env=vulkan1.1 -mfmt=num "$@" -o -; echo; echo "};"; }
tex() { echo "static const uint8_t $1[] = {"; od -An -v -tu1 "$2" | sed 's/^ *//; s/ *$//; s/  */,/g; s/$/,/' | sed '/^,$/d'; echo "};"; }
{
cat <<'H'
// GANUPI: SPIR-V of the present's SMAA 1x passes (vka_smaa.inc, DM_VK_SMAA) and SMAA's two lookup textures: 160x560 RG8 areas, 64x16 R8 search lengths. Made by smaa/make.sh.
// Copyright (C) 2013 Jorge Jimenez, Jose I. Echevarria, Belen Masia, Fernando Navarro, Diego Gutierrez. MIT License (smaa/smaa.glsl and android/NOTICE.md carry it)
#pragma once
#include <stdint.h>
H
spv vka_smaa_edge_frag smaa_edge.frag
spv vka_smaa_weights_medium_frag -DSMAA_PRESET_MEDIUM smaa_weights.frag
spv vka_smaa_weights_high_frag -DSMAA_PRESET_HIGH smaa_weights.frag
spv vka_smaa_weights_ultra_frag -DSMAA_PRESET_ULTRA smaa_weights.frag
spv vka_smaa_blend_frag smaa_blend.frag
tex vka_smaa_area area.rg8
tex vka_smaa_search search.r8
} > "$O"
