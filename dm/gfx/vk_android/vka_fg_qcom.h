// GANUPI: Snapdragon frame generation: the motion engine of the Adreno GPU (GL_QCOM_motion_estimation, the phone's own OpenGL ES driver) finds how the picture moves between two
// game frames, and four small compute passes of ours (qfg/) make the frames between them. Needs no file of the user's, unlike LSFG. vka_framegen.c runs it in LSFG's place
// (DM_FG_ENGINE=1): the pacing, the present and the status are the same for both
#pragma once
#include "vka.h"
enum { QFG_MAX = 3 };   // generated frames for a game frame at most (LSFG_MAX_GENERATIONS)
typedef struct qfg_chain qfg_chain;
int qfg_soc(void);              // 1: a Snapdragon 8 Elite Gen 5 (SM8850), the processor it is offered on; DM_FG_QCOM_ANY=1 (restart) skips this check
const char *qfg_why(void);      // why qfg_new or qfg_motion failed last
qfg_chain *qfg_new(VkExtent2D ext, int flow_pct, const VkImageView outs[QFG_MAX]);   // on the thread that calls the rest (its OpenGL context is current there)
void qfg_free(qfg_chain *c);    // the GPU must be done with it
VkImage qfg_input(qfg_chain *c, uint64_t count);                       // the RGBA8 image game frame count is copied into (GENERAL)
void qfg_first(qfg_chain *c, VkCommandBuffer cb);                      // before the first copy (does nothing after it)
void qfg_shared(qfg_chain *c, VkCommandBuffer cb, uint64_t count);     // after the copy: the small pictures of frame count
int qfg_motion(qfg_chain *c, uint64_t count);                          // once that submission is done: the motion from frame count - 1 to count. 0 = failed. Waits for the GPU
void qfg_generate(qfg_chain *c, VkCommandBuffer cb, uint64_t count, size_t ngen, size_t gen);   // then: generated frame gen of ngen, into outs[gen]
typedef struct { VkImage img; VkExtent2D ext; VkFormat fmt; const char *name; } qfg_dbg_img;   // (DM_LSFG_DUMP; the fields of lsfg_dbg_img)
int qfg_debug_images(qfg_chain *c, qfg_dbg_img *out, int max);
