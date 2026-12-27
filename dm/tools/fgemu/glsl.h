// GANUPI: just enough of GLSL in C++ to run the frame generation's compute shaders (dm/gfx/vk_android/qfg/*.comp) on the Mac, pixel by pixel, on recorded frames
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <coroutine>
#include <vector>
#include <type_traits>
#include <atomic>
namespace glsl {
typedef unsigned uint;
template <class T> concept Num = std::is_arithmetic_v<T>;
struct ivec2;
struct vec2 { float x = 0, y = 0; vec2() {} template <Num A> explicit vec2(A a) : x((float)a), y((float)a) {} template <Num A, Num B> vec2(A a, B b) : x((float)a), y((float)b) {} explicit vec2(const ivec2 &v); };
struct ivec2 { int x = 0, y = 0; ivec2() {} explicit ivec2(int a) : x(a), y(a) {} ivec2(int a, int b) : x(a), y(b) {} explicit ivec2(const vec2 &v) : x((int)v.x), y((int)v.y) {} };
inline vec2::vec2(const ivec2 &v) : x((float)v.x), y((float)v.y) {}
struct bvec2 { bool x, y; };
struct vec3 { union { float x; float r; }; union { float y; float g; }; union { float z; float b; };
    vec3() : x(0), y(0), z(0) {} template <Num A> explicit vec3(A a) : x((float)a), y((float)a), z((float)a) {} template <Num A, Num B, Num C> vec3(A a, B b_, C c) : x((float)a), y((float)b_), z((float)c) {}
    template <Num C> vec3(const vec2 &v, C c) : x(v.x), y(v.y), z((float)c) {}
    vec2 xy() const { return vec2(x, y); } };
struct vec4 { union { float x; float r; }; union { float y; float g; }; union { float z; float b; }; union { float w; float a; };
    vec4() : x(0), y(0), z(0), w(0) {} template <Num A> explicit vec4(A v) : x((float)v), y((float)v), z((float)v), w((float)v) {}
    template <Num A, Num B, Num C, Num D> vec4(A a_, B b_, C c, D d) : x((float)a_), y((float)b_), z((float)c), w((float)d) {}
    template <Num C, Num D> vec4(const vec2 &v, C c, D d) : x(v.x), y(v.y), z((float)c), w((float)d) {}
    vec4(const vec2 &v, const vec2 &u) : x(v.x), y(v.y), z(u.x), w(u.y) {}
    template <Num D> vec4(const vec3 &v, D d) : x(v.x), y(v.y), z(v.z), w((float)d) {}
    vec2 xy() const { return vec2(x, y); } vec2 zw() const { return vec2(z, w); } vec3 rgb() const { return vec3(x, y, z); } vec3 xyz() const { return vec3(x, y, z); } };
struct ivec4 { int x, y, z, w; ivec4(int a, int b, int c, int d) : x(a), y(b), z(c), w(d) {} int operator[](int i) const { return i == 0 ? x : i == 1 ? y : i == 2 ? z : w; } };
struct uvec3 { uint x = 0, y = 0, z = 0; ivec2 xy() const { return ivec2((int)x, (int)y); } };
#define OPV(T, EXPR_VV, EXPR_VS, EXPR_SV) \
    inline T operator+(const T &a, const T &b) { return EXPR_VV(+); } inline T operator-(const T &a, const T &b) { return EXPR_VV(-); } \
    inline T operator*(const T &a, const T &b) { return EXPR_VV(*); } inline T operator/(const T &a, const T &b) { return EXPR_VV(/); } \
    template <Num S> inline T operator+(const T &a, S s) { return EXPR_VS(+); } template <Num S> inline T operator-(const T &a, S s) { return EXPR_VS(-); } \
    template <Num S> inline T operator*(const T &a, S s) { return EXPR_VS(*); } template <Num S> inline T operator/(const T &a, S s) { return EXPR_VS(/); } \
    template <Num S> inline T operator+(S s, const T &a) { return EXPR_SV(+); } template <Num S> inline T operator-(S s, const T &a) { return EXPR_SV(-); } \
    template <Num S> inline T operator*(S s, const T &a) { return EXPR_SV(*); } template <Num S> inline T operator/(S s, const T &a) { return EXPR_SV(/); } \
    inline T &operator+=(T &a, const T &b) { a = a + b; return a; } template <Num S> inline T &operator/=(T &a, S s) { a = a / s; return a; } template <Num S> inline T &operator*=(T &a, S s) { a = a * s; return a; }
#define V2VV(o) vec2(a.x o b.x, a.y o b.y)
#define V2VS(o) vec2(a.x o (float)s, a.y o (float)s)
#define V2SV(o) vec2((float)s o a.x, (float)s o a.y)
OPV(vec2, V2VV, V2VS, V2SV)
#define V3VV(o) vec3(a.x o b.x, a.y o b.y, a.z o b.z)
#define V3VS(o) vec3(a.x o (float)s, a.y o (float)s, a.z o (float)s)
#define V3SV(o) vec3((float)s o a.x, (float)s o a.y, (float)s o a.z)
OPV(vec3, V3VV, V3VS, V3SV)
#define V4VV(o) vec4(a.x o b.x, a.y o b.y, a.z o b.z, a.w o b.w)
#define V4VS(o) vec4(a.x o (float)s, a.y o (float)s, a.z o (float)s, a.w o (float)s)
#define V4SV(o) vec4((float)s o a.x, (float)s o a.y, (float)s o a.z, (float)s o a.w)
OPV(vec4, V4VV, V4VS, V4SV)
#define I2VV(o) ivec2(a.x o b.x, a.y o b.y)
#define I2VS(o) ivec2(a.x o (int)s, a.y o (int)s)
#define I2SV(o) ivec2((int)s o a.x, (int)s o a.y)
OPV(ivec2, I2VV, I2VS, I2SV)
inline vec2 operator-(const vec2 &a) { return vec2(-a.x, -a.y); }
inline bool operator==(const vec2 &a, const vec2 &b) { return a.x == b.x && a.y == b.y; }
inline ivec2 operator>>(const ivec2 &a, int s) { return ivec2(a.x >> s, a.y >> s); }
inline ivec4 operator+(int s, const ivec4 &a) { return ivec4(s + a.x, s + a.y, s + a.z, s + a.w); }
inline float abs(double v) { return (float)std::fabs(v); } inline vec2 abs(const vec2 &v) { return vec2(std::fabs(v.x), std::fabs(v.y)); } inline vec3 abs(const vec3 &v) { return vec3(std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)); }
inline float min(double a, double b) { return (float)(a < b ? a : b); } inline float max(double a, double b) { return (float)(a > b ? a : b); }
inline vec3 min(const vec3 &a, const vec3 &b) { return vec3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z); } inline vec3 max(const vec3 &a, const vec3 &b) { return vec3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z); }
inline float clamp(double v, double a, double b) { return (float)(v < a ? a : v > b ? b : v); }
inline ivec2 clamp(const ivec2 &v, const ivec2 &a, const ivec2 &b) { return ivec2(v.x < a.x ? a.x : v.x > b.x ? b.x : v.x, v.y < a.y ? a.y : v.y > b.y ? b.y : v.y); }
inline float mix(double a, double b, double t) { return (float)(a * (1 - t) + b * t); }
inline vec3 mix(const vec3 &a, const vec3 &b, double t) { return a * (1 - t) + b * t; }
inline float dot(const vec3 &a, const vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float floor(double v) { return (float)std::floor(v); } inline vec2 floor(const vec2 &v) { return vec2(std::floor(v.x), std::floor(v.y)); }
inline vec2 fract(const vec2 &v) { return vec2(v.x - std::floor(v.x), v.y - std::floor(v.y)); }
inline float smoothstep(double a, double b, double x) { double t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return (float)(t * t * (3 - 2 * t)); }
inline bvec2 lessThan(const vec2 &a, const vec2 &b) { return {a.x < b.x, a.y < b.y}; } inline bvec2 greaterThan(const vec2 &a, const vec2 &b) { return {a.x > b.x, a.y > b.y}; }
inline bvec2 lessThan(const ivec2 &a, const ivec2 &b) { return {a.x < b.x, a.y < b.y}; } inline bvec2 greaterThanEqual(const ivec2 &a, const ivec2 &b) { return {a.x >= b.x, a.y >= b.y}; }
inline bool any(bvec2 v) { return v.x || v.y; } inline bool all(bvec2 v) { return v.x && v.y; }
inline uint packUnorm4x8(const vec4 &v) { auto q = [](float f) { return (uint)std::lround(clamp(f, 0, 1) * 255.0); }; return q(v.x) | q(v.y) << 8 | q(v.z) << 16 | q(v.w) << 24; }
inline vec4 unpackUnorm4x8(uint p) { return vec4((p & 255) / 255.0, (p >> 8 & 255) / 255.0, (p >> 16 & 255) / 255.0, (p >> 24) / 255.0); }
inline void atomicMax(uint &m, uint v) { if (v > m) m = v; }
// A picture: four floats a pixel. unorm: what is stored is rounded to 1/255, as an 8 bit image holds it
struct Tex { int w = 0, h = 0; bool unorm = false; std::vector<float> d; void make(int w_, int h_, bool u) { w = w_; h = h_; unorm = u; d.assign((size_t)w * h * 4, 0); }
    vec4 at(int x, int y) const { const float *p = &d[((size_t)y * w + x) * 4]; return vec4(p[0], p[1], p[2], p[3]); } };
struct Sampler { const Tex *t = nullptr; }; struct Image { Tex *t = nullptr; };
inline vec4 texelFetch(const Sampler &s, const ivec2 &p, int) { int x = p.x < 0 ? 0 : p.x >= s.t->w ? s.t->w - 1 : p.x, y = p.y < 0 ? 0 : p.y >= s.t->h ? s.t->h - 1 : p.y; return s.t->at(x, y); }
inline vec4 textureLod(const Sampler &s, const vec2 &u, double) {   // linear, clamp to edge
    const Tex &t = *s.t; float x = u.x * t.w - 0.5f, y = u.y * t.h - 0.5f; x = x < 0 ? 0 : x > t.w - 1 ? t.w - 1 : x; y = y < 0 ? 0 : y > t.h - 1 ? t.h - 1 : y;
    int x0 = (int)x, y0 = (int)y, x1 = x0 + 1 < t.w ? x0 + 1 : x0, y1 = y0 + 1 < t.h ? y0 + 1 : y0; float fx = x - x0, fy = y - y0;
    const float *a = &t.d[((size_t)y0 * t.w + x0) * 4], *b = &t.d[((size_t)y0 * t.w + x1) * 4], *c = &t.d[((size_t)y1 * t.w + x0) * 4], *e = &t.d[((size_t)y1 * t.w + x1) * 4]; vec4 o;
    float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
    o.x = a[0] * w00 + b[0] * w10 + c[0] * w01 + e[0] * w11; o.y = a[1] * w00 + b[1] * w10 + c[1] * w01 + e[1] * w11; o.z = a[2] * w00 + b[2] * w10 + c[2] * w01 + e[2] * w11; o.w = a[3] * w00 + b[3] * w10 + c[3] * w01 + e[3] * w11;
    return o; }
inline ivec2 textureSize(const Sampler &s, int) { return ivec2(s.t->w, s.t->h); } inline ivec2 imageSize(const Image &i) { return ivec2(i.t->w, i.t->h); }
inline void imageStore(const Image &i, const ivec2 &p, const vec4 &v) { if (p.x < 0 || p.y < 0 || p.x >= i.t->w || p.y >= i.t->h) return; float *o = &i.t->d[((size_t)p.y * i.t->w + p.x) * 4]; float f[4] = {v.x, v.y, v.z, v.w};
    for (int k = 0; k < 4; k++) o[k] = i.t->unorm ? (float)std::lround(clamp(f[k], 0, 1) * 255.0) / 255.0f : f[k]; }
extern thread_local uvec3 gl_GlobalInvocationID, gl_LocalInvocationID, gl_WorkGroupID; extern thread_local uint gl_LocalInvocationIndex;
extern std::atomic<long> g_stat[64]; inline void stat(int i) { g_stat[i & 63]++; }
// barrier(): an invocation that reaches one waits until every other of its group has (the shaders with one are coroutines)
struct Task { struct promise_type { Task get_return_object() { return Task{std::coroutine_handle<promise_type>::from_promise(*this)}; } std::suspend_always initial_suspend() { return {}; }
    std::suspend_always final_suspend() noexcept { return {}; } void return_void() {} void unhandled_exception() {} }; std::coroutine_handle<promise_type> h; };
struct Bar { bool await_ready() { return false; } void await_suspend(std::coroutine_handle<>) {} void await_resume() {} };
}
