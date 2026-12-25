// Raw global memory loads through one loaded pointer: the pool looked up once a pointer instead of once a load (vka_gmem_root.c). Plain C, no Vulkan
#pragma once
#include <stddef.h>
#include <stdint.h>
// w (nw words) with the calls of its raw load helpers replaced where the address is one loaded 64-bit pointer plus an offset, when there are at least min_calls of them.
// set / binding: the pool table's (DMSH_VK_KIND_GMEM_MAP). A malloc'd copy (*out_nw words; *calls the loads replaced, *roots the lookups left for them); NULL with err empty
// when there is nothing to do, NULL with the reason in err when the module cannot be rewritten (it is then used as it is)
uint32_t *vka_spv_gmem_root(const uint32_t *w, size_t nw, uint32_t set, uint32_t binding, int min_calls, size_t *out_nw, int *calls, int *roots, char *err, size_t errn);
