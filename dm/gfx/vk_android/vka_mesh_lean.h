// A translated mesh shader made cheaper for its compute form (vka_mesh_lean.c): its outputs written without the copy in workgroup memory, and the light of a blade of
// grass read from one probe of the eight around it. Plain C, no Vulkan
#pragma once
#include <stddef.h>
#include <stdint.h>
// w (nw words) rewritten with the forms asked for (1: direct outputs, 2: one probe, 3: both): a malloc'd copy (*out_nw words), *did: the ones it got. NULL when it has neither form (*did 0): it is then used as it is
uint32_t *vka_spv_mesh_lean(const uint32_t *w, size_t nw, int forms, size_t *out_nw, int *did, char *err, size_t errn);
