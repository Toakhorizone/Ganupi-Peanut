// PEANUTS: whether a texture object's image outlives the object (vka_tex.c linger_keep, "a GPU-drawn image outlives its texture object for two frames")
// A finalized texture object's image lingers for two frames so a texture of the same storage and shape initialized again takes it over: on the Switch the storage keeps
// its bytes. Before, only an image the GPU had already drawn (gpu_owned) lingered. The game thread runs ahead of the replay: Cult of the Lamb (issue #1499) finalizes and
// initializes again its dynamic-resolution scene targets in the frame that draws them, before the replay has recorded those draws, so the image was not GPU-drawn yet, went
// with its object, and the texture made again got a new, empty image: the scene read black for that frame (a one-frame black flash, the HUD still there).
// fresh: an image whose content is the GPU's (made ST_ZERO: a render target or copy destination) that was used this frame or the last lingers too
// GANUPI: vkln_rest: a picture drawn once outlives its texture object for longer, until its storage is used again (vka_tex.c rest_*, "a picture drawn once ...")
#pragma once
#include <stdint.h>
static inline int vkln_keep(int on, int has_mem, int gpu_owned, int refs, int lingering, int fresh, int gpu_content, uint64_t cur_frame, uint64_t last_frame) {
    if (!on || !has_mem || refs != 1 || lingering) return 0;
    if (gpu_owned) return 1;
    return fresh && gpu_content && last_frame && cur_frame <= last_frame + 1;
}
// GANUPI: a texture object finalized more than VKLN_REST_AFTER frames after the GPU last wrote its image held a picture the game keeps (a ground tile's slope map, a lookup table), not a
// target of its frame: those are finalized in the frame that drew them or right after it, 45 a frame in Ocarina of Time. wr_run: written frames in a row (vka_texlimit.h vktl_gpu_wrote);
// VKLN_REST_RUN or more is a target drawn frame after frame, which the game draws again. levels: an image of one level is a target too, laid out anew at every area load (60 of them,
// 52 MiB, had pushed the maps out). held: lingering or resting already
enum { VKLN_REST_AFTER = 4, VKLN_REST_RUN = 3 };
static inline int vkln_rest(int on, int has_mem, int gpu_owned, int refs, int held, int levels, uint64_t cur_frame, uint64_t wr_last, uint32_t wr_run) {
    return on && has_mem && gpu_owned && refs == 1 && !held && levels > 1 && wr_last && wr_run < VKLN_REST_RUN && cur_frame > wr_last + VKLN_REST_AFTER;
}
