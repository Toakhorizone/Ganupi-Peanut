// GANUPI: Snapdragon frame generation (vka_fg_qcom.h). One game frame:
//   1. Vulkan: the frame's luma at DM_LSFG_FLOW % of its size (R8) and a quarter size YCbCr picture (qfg_down.comp)
//   2. OpenGL ES: glTexEstimateMotionQCOM on the luma of the last two frames: one vector per 8x8 block, ~1 ms at 960x600 on the Adreno 840. No Vulkan driver exposes this engine
//      (Turnip none of it, Qualcomm's own only as VK_NV_optical_flow), the phone's OpenGL ES driver does beside whichever Vulkan driver the game runs on. Both sides use the
//      same AHardwareBuffers, no copy; the CPU waits order them (the present thread, vka_framegen.c)
//   3. Vulkan, for each generated frame: the vector of the blocks around each point whose two ends look most alike (qfg_search.comp), without its strays (qfg_smooth.comp),
//      then the frame itself (qfg_warp.comp)
// Qualcomm's ready-made call (GL_QCOM_frame_extrapolation) is not used: glExtrapolateTex2DQCOM of driver V@0842.31 returned noise for every format tried, without a GL error
#if defined(__ANDROID__) && defined(NX_LSFG)   // (vka_framegen.c's pacing is lsfg/lsfg_pacer.c)
#include "vka_fg_qcom.h"
#include "vka_fg_qcom_spv.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl31.h>
#include <GLES2/gl2ext.h>
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>

#ifndef GL_MOTION_ESTIMATION_SEARCH_BLOCK_X_QCOM
#define GL_MOTION_ESTIMATION_SEARCH_BLOCK_X_QCOM 0x8C90
#define GL_MOTION_ESTIMATION_SEARCH_BLOCK_Y_QCOM 0x8C91
#endif
enum { R8_AHB = 0x38 };   // AHARDWAREBUFFER_FORMAT_R8_UNORM (named from API 34 on)

typedef struct { VkImage img; VkDeviceMemory mem; VkImageView view; VkExtent2D ext; VkFormat fmt; VkDeviceSize size; AHardwareBuffer *ahb; EGLImageKHR egl; GLuint tex; } qimg;
typedef struct { VkDescriptorSetLayout dsl; VkPipelineLayout pl; VkPipeline pipe; int nsamp; } qpass;
struct qfg_chain {
    VkExtent2D ext;
    qimg frame[2], small[2], luma[2], mv, vec[2];   // luma and mv: shared with OpenGL ES
    qpass down, search, smooth, warp;
    VkDescriptorPool pool; VkSampler samp;
    VkDescriptorSet s_luma[2], s_small[2], s_search[2], s_smooth, s_warp[2][QFG_MAX];
    EGLContext ctx; int fresh; uint64_t nmotion, motion_ns, bytes;
};

static char g_why[200];
const char *qfg_why(void) { return g_why; }
#define FAIL(...) (snprintf(g_why, sizeof g_why, __VA_ARGS__), VRED("snapdragon frame generation: %s", g_why), 0)

int qfg_soc(void) {
    static _Atomic int st;
    int v = atomic_load(&st);
    if (!v) {
        char m[PROP_VALUE_MAX] = ""; __system_property_get("ro.soc.model", m);
        const char *any = getenv("DM_FG_QCOM_ANY");
        v = !strncmp(m, "SM8850", 6) || (any && atoi(any)) ? 1 : -1;
        atomic_store(&st, v);
    }
    return v > 0;
}

// ---------- OpenGL ES ----------
typedef void (GL_APIENTRYP p_estimate)(GLuint ref, GLuint target, GLuint output);
static struct {
    int state; EGLDisplay dpy; EGLConfig cfg;
    __typeof__(&eglGetDisplay) GetDisplay; __typeof__(&eglInitialize) Initialize; __typeof__(&eglChooseConfig) ChooseConfig; __typeof__(&eglCreateContext) CreateContext;
    __typeof__(&eglDestroyContext) DestroyContext; __typeof__(&eglMakeCurrent) MakeCurrent; __typeof__(&eglGetError) EglError; __typeof__(&eglGetProcAddress) Proc; __typeof__(&eglBindAPI) BindAPI;
    PFNEGLCREATEIMAGEKHRPROC CreateImage; PFNEGLDESTROYIMAGEKHRPROC DestroyImage; PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC ClientBuffer;
    __typeof__(&glGenTextures) GenTextures; __typeof__(&glDeleteTextures) DeleteTextures; __typeof__(&glBindTexture) BindTexture; __typeof__(&glGetError) GetError;
    __typeof__(&glFinish) Finish; __typeof__(&glGetString) GetString; __typeof__(&glGetIntegerv) GetIntegerv;
    PFNGLEGLIMAGETARGETTEXSTORAGEEXTPROC TexStorage; PFNGLEGLIMAGETARGETTEXTURE2DOESPROC Texture2D; p_estimate Estimate;
} G;
static int gl_open(void) {   // the system's libraries, once. eglTerminate is never called: the display is the app's own too
    if (G.state) return G.state > 0;
    G.state = -1;
    void *e = dlopen("libEGL.so", RTLD_NOW | RTLD_LOCAL), *g = dlopen("libGLESv2.so", RTLD_NOW | RTLD_LOCAL);
    if (!e || !g) return FAIL("the phone's OpenGL ES did not open");
#define E(m, n) if (!(G.m = (__typeof__(G.m))dlsym(e, n))) return FAIL("no %s", n)
#define L(m, n) if (!(G.m = (__typeof__(G.m))dlsym(g, n))) return FAIL("no %s", n)
#define X(m, n) if (!(G.m = (__typeof__(G.m))G.Proc(n))) return FAIL("no %s", n)
    E(GetDisplay, "eglGetDisplay"); E(Initialize, "eglInitialize"); E(ChooseConfig, "eglChooseConfig"); E(CreateContext, "eglCreateContext"); E(DestroyContext, "eglDestroyContext");
    E(MakeCurrent, "eglMakeCurrent"); E(EglError, "eglGetError"); E(Proc, "eglGetProcAddress"); E(BindAPI, "eglBindAPI");
    L(GenTextures, "glGenTextures"); L(DeleteTextures, "glDeleteTextures"); L(BindTexture, "glBindTexture"); L(GetError, "glGetError"); L(Finish, "glFinish"); L(GetString, "glGetString"); L(GetIntegerv, "glGetIntegerv");
    X(CreateImage, "eglCreateImageKHR"); X(DestroyImage, "eglDestroyImageKHR"); X(ClientBuffer, "eglGetNativeClientBufferANDROID");
    X(TexStorage, "glEGLImageTargetTexStorageEXT"); X(Texture2D, "glEGLImageTargetTexture2DOES"); X(Estimate, "glTexEstimateMotionQCOM");
#undef E
#undef L
#undef X
    G.dpy = G.GetDisplay(EGL_DEFAULT_DISPLAY);
    if (G.dpy == EGL_NO_DISPLAY || !G.Initialize(G.dpy, NULL, NULL)) return FAIL("eglInitialize %#x", G.EglError());
    G.BindAPI(EGL_OPENGL_ES_API);
    EGLint a[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_NONE}, n = 0;
    if (!G.ChooseConfig(G.dpy, a, &G.cfg, 1, &n) || !n) return FAIL("no EGL configuration (%#x)", G.EglError());
    G.state = 1;
    return 1;
}
static int gl_context(qfg_chain *c) {
    if (!gl_open()) return 0;
    // High priority: the engine's millisecond goes before the next game frame's GPU work, not after it
    EGLint a[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_CONTEXT_PRIORITY_LEVEL_IMG, EGL_CONTEXT_PRIORITY_HIGH_IMG, EGL_NONE};
    c->ctx = G.CreateContext(G.dpy, G.cfg, EGL_NO_CONTEXT, a);
    if (c->ctx == EGL_NO_CONTEXT) return FAIL("eglCreateContext %#x", G.EglError());
    if (!G.MakeCurrent(G.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, c->ctx)) return FAIL("eglMakeCurrent %#x", G.EglError());
    const char *x = (const char *)G.GetString(GL_EXTENSIONS);
    if (!x || !strstr(x, "GL_QCOM_motion_estimation")) return FAIL("the GPU's OpenGL ES driver has no GL_QCOM_motion_estimation");
    GLint bx = 0, by = 0; G.GetIntegerv(GL_MOTION_ESTIMATION_SEARCH_BLOCK_X_QCOM, &bx); G.GetIntegerv(GL_MOTION_ESTIMATION_SEARCH_BLOCK_Y_QCOM, &by);
    if (bx != 8 || by != 8) return FAIL("the motion engine's blocks are %dx%d, not 8x8", bx, by);
    static int told; if (!told++) VLOG("snapdragon frame generation: motion engine of %s, %s", G.GetString(GL_RENDERER), G.GetString(GL_VERSION));
    return 1;
}
static int gl_import(qimg *im, const char *what) {
    EGLint a[] = {EGL_IMAGE_PRESERVED_KHR, EGL_TRUE, EGL_NONE};
    im->egl = G.CreateImage(G.dpy, EGL_NO_CONTEXT, EGL_NATIVE_BUFFER_ANDROID, G.ClientBuffer(im->ahb), a);
    if (im->egl == EGL_NO_IMAGE_KHR) return FAIL("%s: eglCreateImage %#x", what, G.EglError());
    G.GenTextures(1, &im->tex); G.BindTexture(GL_TEXTURE_2D, im->tex);
    while (G.GetError()) {}
    G.TexStorage(GL_TEXTURE_2D, im->egl, NULL);
    GLenum e = G.GetError(); if (e) { G.Texture2D(GL_TEXTURE_2D, im->egl); e = G.GetError(); }
    return e ? FAIL("%s: the shared texture %#x", what, e) : 1;
}

// ---------- Vulkan ----------
#define QFG_FNS(X) X(vkDestroyDescriptorPool)   // (the entry point the replay's table does not carry)
static struct { QFG_FNS(VKA_DECL) } qk;
static PFN_vkGetAndroidHardwareBufferPropertiesANDROID g_props;

// An image; ahb_format: in an AHardwareBuffer both drivers use, linear (CPU_READ_RARELY) as vka_gl.c's, so neither side needs the other's compression metadata
static int img_new(qfg_chain *c, qimg *im, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, int ahb_format, const char *what) {
    im->ext = (VkExtent2D){w, h}; im->fmt = fmt;
    VkExternalMemoryImageCreateInfo ei = {VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, NULL, VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID};
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .pNext = ahb_format ? &ei : NULL, .imageType = VK_IMAGE_TYPE_2D, .format = fmt, .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT};
    VkResult r; uint32_t mt = UINT32_MAX;
    if (ahb_format) {
        AHardwareBuffer_Desc d = {.width = w, .height = h, .layers = 1, .format = (uint32_t)ahb_format,
            .usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_FRAMEBUFFER | AHARDWAREBUFFER_USAGE_CPU_READ_RARELY |
                     (usage & VK_IMAGE_USAGE_STORAGE_BIT ? AHARDWAREBUFFER_USAGE_GPU_DATA_BUFFER : 0)};
        int e = AHardwareBuffer_allocate(&d, &im->ahb);
        if (e) return FAIL("%s: AHardwareBuffer %ux%u format %#x: %d", what, w, h, ahb_format, e);
        VkAndroidHardwareBufferPropertiesANDROID hp = {VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID};
        r = g_props(V.dev, im->ahb, &hp);
        if (!r) { mt = vka_mem_type(hp.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0); if (mt == UINT32_MAX) r = VK_ERROR_FORMAT_NOT_SUPPORTED; }
        if (!r) r = vk.vkCreateImage(V.dev, &ci, NULL, &im->img);
        VkImportAndroidHardwareBufferInfoANDROID ii = {VK_STRUCTURE_TYPE_IMPORT_ANDROID_HARDWARE_BUFFER_INFO_ANDROID, NULL, im->ahb};
        VkMemoryDedicatedAllocateInfo di = {VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, &ii, im->img, VK_NULL_HANDLE};
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &di, hp.allocationSize, mt};
        im->size = hp.allocationSize;
        if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &im->mem);
    } else {
        r = vk.vkCreateImage(V.dev, &ci, NULL, &im->img);
        VkMemoryRequirements mr = {0}; if (!r) vk.vkGetImageMemoryRequirements(V.dev, im->img, &mr);
        VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0)};
        im->size = mr.size;
        if (!r && ai.memoryTypeIndex == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
        if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &im->mem);
    }
    if (!r) r = vk.vkBindImageMemory(V.dev, im->img, im->mem, 0);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im->img, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = fmt, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (!r) r = vk.vkCreateImageView(V.dev, &vi, NULL, &im->view);
    if (r) return FAIL("%s: image %ux%u VkFormat %d%s: %d", what, w, h, fmt, ahb_format ? " in an AHardwareBuffer" : "", r);
    c->bytes += im->size;
    return !ahb_format || gl_import(im, what);
}
static void img_free(qimg *im) {
    if (im->tex) G.DeleteTextures(1, &im->tex);
    if (im->egl) G.DestroyImage(G.dpy, im->egl);
    if (im->view) vk.vkDestroyImageView(V.dev, im->view, NULL);
    if (im->img) vk.vkDestroyImage(V.dev, im->img, NULL);
    if (im->mem) vk.vkFreeMemory(V.dev, im->mem, NULL);
    if (im->ahb) AHardwareBuffer_release(im->ahb);
    memset(im, 0, sizeof *im);
}

// A pass: nsamp sampled images at bindings 0.., the storage image after them, push bytes of constants
static int pass_new(qpass *p, const uint32_t *code, size_t bytes, int nsamp, uint32_t push, const char *what) {
    VkDescriptorSetLayoutBinding b[4];
    for (int i = 0; i <= nsamp; i++) b[i] = (VkDescriptorSetLayoutBinding){(uint32_t)i, i < nsamp ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
    p->nsamp = nsamp;
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = (uint32_t)nsamp + 1, .pBindings = b};
    VkResult r = vk.vkCreateDescriptorSetLayout(V.dev, &dl, NULL, &p->dsl);
    VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, push};
    VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &p->dsl, .pushConstantRangeCount = push ? 1 : 0, .pPushConstantRanges = &pr};
    if (!r) r = vk.vkCreatePipelineLayout(V.dev, &li, NULL, &p->pl);
    VkShaderModule sm = VK_NULL_HANDLE; VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = bytes, .pCode = code};
    if (!r) r = vk.vkCreateShaderModule(V.dev, &mi, NULL, &sm);
    VkComputePipelineCreateInfo pi = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
        .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = sm, .pName = "main"}, .layout = p->pl};
    if (!r) r = vk.vkCreateComputePipelines(V.dev, VK_NULL_HANDLE, 1, &pi, NULL, &p->pipe);
    if (sm) vk.vkDestroyShaderModule(V.dev, sm, NULL);
    return r ? FAIL("shader %s: %d", what, r) : 1;
}
static void pass_free(qpass *p) {
    if (p->pipe) vk.vkDestroyPipeline(V.dev, p->pipe, NULL);
    if (p->pl) vk.vkDestroyPipelineLayout(V.dev, p->pl, NULL);
    if (p->dsl) vk.vkDestroyDescriptorSetLayout(V.dev, p->dsl, NULL);
}
static int set_new(qfg_chain *c, const qpass *p, VkDescriptorSet *s, VkImageView a, VkImageView b, VkImageView d, VkImageView out) {
    VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = c->pool, .descriptorSetCount = 1, .pSetLayouts = &p->dsl};
    VkResult r = vk.vkAllocateDescriptorSets(V.dev, &ai, s);
    if (r) return FAIL("descriptor set: %d", r);
    VkImageView in[3] = {a, b, d}; VkDescriptorImageInfo ii[4]; VkWriteDescriptorSet w[4];
    for (int i = 0; i <= p->nsamp; i++) {
        ii[i] = (VkDescriptorImageInfo){i < p->nsamp ? c->samp : VK_NULL_HANDLE, i < p->nsamp ? in[i] : out, VK_IMAGE_LAYOUT_GENERAL};
        w[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = *s, .dstBinding = (uint32_t)i, .descriptorCount = 1,
            .descriptorType = i < p->nsamp ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, .pImageInfo = &ii[i]};
    }
    vk.vkUpdateDescriptorSets(V.dev, (uint32_t)p->nsamp + 1, w, 0, NULL);
    return 1;
}
static int device_ok(void) {
    if (!V.fg_ahb) return FAIL("the Vulkan driver cannot share images with OpenGL ES (VK_ANDROID_external_memory_android_hardware_buffer)");
    VkPhysicalDeviceFeatures f; vk.vkGetPhysicalDeviceFeatures(V.pd, &f);
    if (!f.shaderStorageImageWriteWithoutFormat) return FAIL("the GPU lacks shaderStorageImageWriteWithoutFormat");
    static const VkFormat fm[3] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT};
    for (int i = 0; i < 3; i++) {
        VkFormatProperties p; vk.vkGetPhysicalDeviceFormatProperties(V.pd, fm[i], &p);
        if (~p.optimalTilingFeatures & (VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) return FAIL("the GPU lacks storage images of VkFormat %d", fm[i]);
    }
    if (!g_props) g_props = (PFN_vkGetAndroidHardwareBufferPropertiesANDROID)vk.vkGetDeviceProcAddr(V.dev, "vkGetAndroidHardwareBufferPropertiesANDROID");
#define QK_LOAD(f) if (!qk.f) qk.f = (PFN_##f)vk.vkGetDeviceProcAddr(V.dev, #f);
    QFG_FNS(QK_LOAD)
#undef QK_LOAD
    return g_props && qk.vkDestroyDescriptorPool ? 1 : FAIL("the Vulkan driver lacks an entry point");
}

static int make(qfg_chain *c, int flow_pct, const VkImageView outs[QFG_MAX]) {
    if (!device_ok() || !gl_context(c)) return 0;
    uint32_t w = c->ext.width, h = c->ext.height, sw = (w + 3) / 4, sh = (h + 3) / 4;
    float s = flow_pct <= 0 ? 1.0f : flow_pct / 100.0f;
    uint32_t mw = (uint32_t)(w * s + 7) & ~7u, mh = (uint32_t)(h * s + 7) & ~7u;   // whole 8x8 blocks, as the engine requires
    const VkImageUsageFlags sto = VK_IMAGE_USAGE_STORAGE_BIT;
    for (int i = 0; i < 2; i++) {
        if (!img_new(c, &c->frame[i], w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT, 0, "game frame")) return 0;
        if (!img_new(c, &c->small[i], sw, sh, VK_FORMAT_R8G8B8A8_UNORM, sto, 0, "small picture")) return 0;
        if (!img_new(c, &c->vec[i], sw, sh, VK_FORMAT_R16G16B16A16_SFLOAT, sto, 0, "vectors")) return 0;
        if (!img_new(c, &c->luma[i], mw, mh, VK_FORMAT_R8_UNORM, sto, R8_AHB, "luma")) return 0;
    }
    if (!img_new(c, &c->mv, mw / 8, mh / 8, VK_FORMAT_R16G16B16A16_SFLOAT, 0, AHARDWAREBUFFER_FORMAT_R16G16B16A16_FLOAT, "motion")) return 0;
    if (!pass_new(&c->down, qfg_down_spv, sizeof qfg_down_spv, 1, 12, "down") || !pass_new(&c->search, qfg_search_spv, sizeof qfg_search_spv, 3, 20, "search") ||
        !pass_new(&c->smooth, qfg_smooth_spv, sizeof qfg_smooth_spv, 1, 0, "smooth") || !pass_new(&c->warp, qfg_warp_spv, sizeof qfg_warp_spv, 3, 24, "warp")) return 0;
    VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR, .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
        .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 48}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 16}};
    VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = 16, .poolSizeCount = 2, .pPoolSizes = ps};
    if (vk.vkCreateSampler(V.dev, &si, NULL, &c->samp) || vk.vkCreateDescriptorPool(V.dev, &pi, NULL, &c->pool)) return FAIL("sampler or descriptor pool");
    VkImageView none = VK_NULL_HANDLE;
    if (!set_new(c, &c->smooth, &c->s_smooth, c->vec[0].view, none, none, c->vec[1].view)) return 0;
    for (int i = 0; i < 2; i++) {   // i: the newest frame's index, 1 - i the one before
        if (!set_new(c, &c->down, &c->s_luma[i], c->frame[i].view, none, none, c->luma[i].view) || !set_new(c, &c->down, &c->s_small[i], c->frame[i].view, none, none, c->small[i].view) ||
            !set_new(c, &c->search, &c->s_search[i], c->small[1 - i].view, c->small[i].view, c->mv.view, c->vec[0].view)) return 0;
        for (int g = 0; g < QFG_MAX; g++) if (!set_new(c, &c->warp, &c->s_warp[i][g], c->frame[1 - i].view, c->frame[i].view, c->vec[1].view, outs[g])) return 0;
    }
    c->fresh = 1;
    return 1;
}
qfg_chain *qfg_new(VkExtent2D ext, int flow_pct, const VkImageView outs[QFG_MAX]) {
    qfg_chain *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->ext = ext; c->ctx = EGL_NO_CONTEXT;
    if (!make(c, flow_pct, outs)) { qfg_free(c); return NULL; }
    VLOG("snapdragon frame generation: %ux%u, motion engine at %ux%u, %.1f MB of images", ext.width, ext.height, c->luma[0].ext.width, c->luma[0].ext.height, c->bytes / 1048576.0);
    return c;
}
void qfg_free(qfg_chain *c) {
    if (!c) return;
    pass_free(&c->down); pass_free(&c->search); pass_free(&c->smooth); pass_free(&c->warp);
    if (c->pool) qk.vkDestroyDescriptorPool(V.dev, c->pool, NULL);
    if (c->samp) vk.vkDestroySampler(V.dev, c->samp, NULL);
    for (int i = 0; i < 2; i++) { img_free(&c->frame[i]); img_free(&c->small[i]); img_free(&c->luma[i]); img_free(&c->vec[i]); }
    img_free(&c->mv);
    if (c->ctx != EGL_NO_CONTEXT) { G.MakeCurrent(G.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); G.DestroyContext(G.dpy, c->ctx); }
    free(c);
}
VkImage qfg_input(qfg_chain *c, uint64_t count) { return c->frame[count & 1].img; }

// ---------- One frame ----------
static void mbar(VkCommandBuffer cb, VkPipelineStageFlags ss, VkAccessFlags sa, VkPipelineStageFlags ds, VkAccessFlags da) {
    VkMemoryBarrier b = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = sa, .dstAccessMask = da};
    vk.vkCmdPipelineBarrier(cb, ss, ds, 0, 1, &b, 0, NULL, 0, NULL);
}
#define CS VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
static void cbar(VkCommandBuffer cb) { mbar(cb, CS, VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, CS, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT); }
static void run(VkCommandBuffer cb, const qpass *p, VkDescriptorSet s, const void *push, uint32_t bytes, VkExtent2D e) {
    vk.vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p->pipe);
    vk.vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, p->pl, 0, 1, &s, 0, NULL);
    if (bytes) vk.vkCmdPushConstants(cb, p->pl, VK_SHADER_STAGE_COMPUTE_BIT, 0, bytes, push);
    vk.vkCmdDispatch(cb, (e.width + 7) / 8, (e.height + 7) / 8, 1);
}
void qfg_first(qfg_chain *c, VkCommandBuffer cb) {   // every image into GENERAL, before the first copy into the chain
    if (!c->fresh) return;
    c->fresh = 0;
    qimg *all[9] = {&c->frame[0], &c->frame[1], &c->small[0], &c->small[1], &c->vec[0], &c->vec[1], &c->luma[0], &c->luma[1], &c->mv};
    VkImageMemoryBarrier b[9];
    for (int i = 0; i < 9; i++) b[i] = (VkImageMemoryBarrier){VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .newLayout = VK_IMAGE_LAYOUT_GENERAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = all[i]->img, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    vk.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 9, b);
}
void qfg_shared(qfg_chain *c, VkCommandBuffer cb, uint64_t count) {
    int i = (int)(count & 1);
    mbar(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, CS, VK_ACCESS_SHADER_READ_BIT);
    struct { float inv[2]; int mode; } p = {{1.0f / c->luma[i].ext.width, 1.0f / c->luma[i].ext.height}, 0}, q = {{1.0f / c->small[i].ext.width, 1.0f / c->small[i].ext.height}, 1};
    run(cb, &c->down, c->s_luma[i], &p, sizeof p, c->luma[i].ext);
    run(cb, &c->down, c->s_small[i], &q, sizeof q, c->small[i].ext);
    mbar(cb, CS, VK_ACCESS_SHADER_WRITE_BIT, CS | VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_HOST_READ_BIT);   // (HOST_READ: out of Vulkan's caches, for OpenGL ES)
}
int qfg_motion(qfg_chain *c, uint64_t count) {
    int i = (int)(count & 1); uint64_t t0 = now_ns();
    G.BindTexture(GL_TEXTURE_2D, c->luma[1 - i].tex); G.BindTexture(GL_TEXTURE_2D, c->luma[i].tex);   // (a shared image's new content is seen from the next bind on)
    G.Estimate(c->luma[1 - i].tex, c->luma[i].tex, c->mv.tex);
    GLenum e = G.GetError();
    G.Finish();
    if (e) return FAIL("glTexEstimateMotionQCOM %#x", e);
    c->motion_ns += now_ns() - t0; c->nmotion++;
    if (c->nmotion >= 60 && !(c->nmotion & (c->nmotion - 1))) VLOG("snapdragon frame generation: the motion engine takes %.2f ms a frame (%llu frames)", c->motion_ns / 1e6 / c->nmotion, (unsigned long long)c->nmotion);
    return 1;
}
void qfg_generate(qfg_chain *c, VkCommandBuffer cb, uint64_t count, size_t ngen, size_t gen) {
    int i = (int)(count & 1);
    float t = (float)(gen + 1) / (float)(ngen + 1), sw = c->small[0].ext.width, sh = c->small[0].ext.height;
    mbar(cb, VK_PIPELINE_STAGE_HOST_BIT | CS, VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, CS, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    struct { float inv[2], scale[2], t; } s = {{1 / sw, 1 / sh}, {sw / c->luma[0].ext.width, sh / c->luma[0].ext.height}, t};
    run(cb, &c->search, c->s_search[i], &s, sizeof s, c->small[0].ext); cbar(cb);
    run(cb, &c->smooth, c->s_smooth, NULL, 0, c->small[0].ext); cbar(cb);
    struct { float inv[2], scale[2], t, cut; } w = {{1.0f / c->ext.width, 1.0f / c->ext.height}, {1 / sw, 1 / sh}, t, (float)VKA_ENV("DM_FG_QCOM_CUT", 64)};
    run(cb, &c->warp, c->s_warp[i][gen], &w, sizeof w, c->ext); cbar(cb);
}
int qfg_debug_images(qfg_chain *c, qfg_dbg_img *out, int max) {
    qimg *im[8] = {&c->frame[0], &c->frame[1], &c->luma[0], &c->luma[1], &c->small[0], &c->mv, &c->vec[0], &c->vec[1]};
    static const char *n[8] = {"in0", "in1", "luma0", "luma1", "small0", "motion", "found", "smooth"};
    int k = 0; for (; k < 8 && k < max; k++) out[k] = (qfg_dbg_img){im[k]->img, im[k]->ext, im[k]->fmt, n[k]};
    return k;
}
#endif
