/*
 * bridge_gpu.c - primeiro acelerador opcional de efeitos na GPU.
 *
 * Usa OpenCL 1.2 carregado em tempo de execução (OpenCL.dll no Windows), sem
 * dependência de compilação. O CPU continua sendo o oráculo: o gancho só assume
 * desfoque gaussiano (sigma >= 2, três caixas) e desfoque de caixa acima do
 * limiar de pixels; qualquer falha devolve false e o núcleo refaz no CPU.
 *
 * Os kernels repetem a mesma ordem de somas de px_blur.c (uma linha/coluna por
 * item de trabalho, acumulador float) para que o resultado seja o mesmo bytes.
 */
#include "bridge/bridge_gpu.h"
#include "core/px_gpu.h"

#include <math.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

/* Limiar: abaixo disso o custo de upload/download domina o ganho. */
#define GPU_MIN_PIXELS 131072
/* Em regiões grandes a prévia inteira de uma vez usa melhor a GPU. */
#define GPU_WHOLE_PIXELS 4000000
/* Composição plana só compensa acima deste tamanho de região. */
#define GPU_COMPOSE_PIXELS 2000000

typedef int32_t cl_int;
typedef uint32_t cl_uint;
typedef uint64_t cl_ulong;
typedef void *cl_platform_id;
typedef void *cl_device_id;
typedef void *cl_context;
typedef void *cl_command_queue;
typedef void *cl_program;
typedef void *cl_kernel;
typedef void *cl_mem;
typedef void *cl_event;

typedef cl_int (*clGetPlatformIDs_fn)(cl_uint, cl_platform_id *, cl_uint *);
typedef cl_int (*clGetDeviceIDs_fn)(cl_platform_id, cl_ulong, cl_uint, cl_device_id *, cl_uint *);
typedef cl_int (*clGetDeviceInfo_fn)(cl_device_id, cl_uint, size_t, void *, size_t *);
typedef cl_context (*clCreateContext_fn)(const void *, cl_uint, const cl_device_id *,
                                         void (*)(const char *, const void *, size_t, void *), void *,
                                         cl_int *);
typedef cl_command_queue (*clCreateCommandQueue_fn)(cl_context, cl_device_id, cl_ulong, cl_int *);
typedef cl_program (*clCreateProgramWithSource_fn)(cl_context, cl_uint, const char **, const size_t *,
                                                   cl_int *);
typedef cl_int (*clBuildProgram_fn)(cl_program, cl_uint, const cl_device_id *, const char *,
                                    void (*)(cl_program, void *), void *);
typedef cl_int (*clGetProgramBuildInfo_fn)(cl_program, cl_device_id, cl_uint, size_t, void *, size_t *);
typedef cl_kernel (*clCreateKernel_fn)(cl_program, const char *, cl_int *);
typedef cl_mem (*clCreateBuffer_fn)(cl_context, cl_ulong, size_t, void *, cl_int *);
typedef cl_int (*clSetKernelArg_fn)(cl_kernel, cl_uint, size_t, const void *);
typedef cl_int (*clEnqueueNDRangeKernel_fn)(cl_command_queue, cl_kernel, cl_uint, const size_t *,
                                            const size_t *, const size_t *, cl_uint, const cl_event *,
                                            cl_event *);
typedef cl_int (*clEnqueueWriteBuffer_fn)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, const void *,
                                          cl_uint, const cl_event *, cl_event *);
typedef cl_int (*clEnqueueReadBuffer_fn)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, void *,
                                         cl_uint, const cl_event *, cl_event *);
typedef cl_int (*clReleaseMemObject_fn)(cl_mem);
typedef cl_int (*clReleaseKernel_fn)(cl_kernel);
typedef cl_int (*clReleaseProgram_fn)(cl_program);
typedef cl_int (*clReleaseCommandQueue_fn)(cl_command_queue);
typedef cl_int (*clReleaseContext_fn)(cl_context);

typedef struct ClApi {
    clGetPlatformIDs_fn clGetPlatformIDs;
    clGetDeviceIDs_fn clGetDeviceIDs;
    clGetDeviceInfo_fn clGetDeviceInfo;
    clCreateContext_fn clCreateContext;
    clCreateCommandQueue_fn clCreateCommandQueue;
    clCreateProgramWithSource_fn clCreateProgramWithSource;
    clBuildProgram_fn clBuildProgram;
    clGetProgramBuildInfo_fn clGetProgramBuildInfo;
    clCreateKernel_fn clCreateKernel;
    clCreateBuffer_fn clCreateBuffer;
    clSetKernelArg_fn clSetKernelArg;
    clEnqueueNDRangeKernel_fn clEnqueueNDRangeKernel;
    clEnqueueWriteBuffer_fn clEnqueueWriteBuffer;
    clEnqueueReadBuffer_fn clEnqueueReadBuffer;
    clReleaseMemObject_fn clReleaseMemObject;
    clReleaseKernel_fn clReleaseKernel;
    clReleaseProgram_fn clReleaseProgram;
    clReleaseCommandQueue_fn clReleaseCommandQueue;
    clReleaseContext_fn clReleaseContext;
} ClApi;

typedef struct GpuState {
    bool attempted;
    bool ready;
    HMODULE library;
    ClApi api;
    cl_context context;
    cl_command_queue queue;
    cl_program program;
    cl_kernel premultiply;
    cl_kernel unpremultiply;
    cl_kernel box_h;
    cl_kernel box_v;
    cl_kernel compose_clear;
    cl_kernel compose_layer;
    cl_kernel compose_store;
    /* Buffers reutilizados entre blocos da prévia (evita criar/liberar por bloco). */
    cl_mem mem_src, mem_dst, mem_a, mem_b;
    size_t cap_bytes, cap_float;
    /* Buffers da composição plana (reaproveitados entre quadros). */
    cl_mem comp_acc, comp_out, comp_layer, comp_mask;
    size_t comp_acc_cap, comp_out_cap, comp_layer_cap, comp_mask_cap;
    /* Orçamento de VRAM (3/4 do dispositivo, ou OPENPIXSTUDIO_GPU_VRAM_MB). */
    cl_ulong vram_bytes;
    size_t vram_budget;
} GpuState;

static GpuState g_gpu;
static SRWLOCK g_gpu_lock = SRWLOCK_INIT;

enum {
    CL_MEM_READ_WRITE = 1 << 0,
    CL_MEM_WRITE_ONLY = 1 << 1,
    CL_MEM_READ_ONLY = 1 << 2,
    CL_DEVICE_TYPE_GPU = 1 << 2,
    CL_DEVICE_GLOBAL_MEM_SIZE = 0x101F,
    CL_PROGRAM_BUILD_LOG = 0x1183,
    CL_TRUE = 1
};

static const char *k_kernel_source =
    "#pragma OPENCL FP_CONTRACT OFF\n"
    "__kernel void premultiply(__global const uchar4 *src, __global float4 *buf, int n) {\n"
    "  int i = get_global_id(0); if (i >= n) return;\n"
    "  const float inv = 1.0f / 255.0f;\n"
    "  uchar4 p = src[i];\n"
    "  float a = (float)p.w * inv;\n"
    "  float4 o;\n"
    "  o.x = (float)p.x * inv * a;\n"
    "  o.y = (float)p.y * inv * a;\n"
    "  o.z = (float)p.z * inv * a;\n"
    "  o.w = a;\n"
    "  buf[i] = o;\n"
    "}\n"
    "__kernel void unpremultiply(__global const float4 *buf, __global uchar4 *dst, int n) {\n"
    "  int i = get_global_id(0); if (i >= n) return;\n"
    "  float4 p = buf[i];\n"
    "  float a = p.w > 0.0f ? (p.w > 1.0f ? 1.0f : p.w) : 0.0f;\n"
    "  uchar4 o;\n"
    "  if (a > 1e-6f) {\n"
    "    float r = p.x / a, g = p.y / a, b = p.z / a;\n"
    "    o.x = (uchar)((r > 0.0f ? (r > 1.0f ? 1.0f : r) : 0.0f) * 255.0f + 0.5f);\n"
    "    o.y = (uchar)((g > 0.0f ? (g > 1.0f ? 1.0f : g) : 0.0f) * 255.0f + 0.5f);\n"
    "    o.z = (uchar)((b > 0.0f ? (b > 1.0f ? 1.0f : b) : 0.0f) * 255.0f + 0.5f);\n"
    "  } else { o.x = o.y = o.z = 0; }\n"
    "  o.w = (uchar)(a * 255.0f + 0.5f);\n"
    "  dst[i] = o;\n"
    "}\n"
    "__kernel void box_h(__global const float4 *in, __global float4 *out, int w, int h, int r) {\n"
    "  int y = get_global_id(0); if (y >= h) return;\n"
    "  int row = y * w;\n"
    "  float4 acc = (float4)(0.0f, 0.0f, 0.0f, 0.0f);\n"
    "  for (int i = -r; i <= r; ++i) {\n"
    "    int xi = i < 0 ? 0 : (i > w - 1 ? w - 1 : i);\n"
    "    acc += in[row + xi];\n"
    "  }\n"
    "  float inv = 1.0f / (float)(2 * r + 1);\n"
    "  for (int x = 0; x < w; ++x) {\n"
    "    out[row + x] = acc * inv;\n"
    "    int xa = x + r + 1; xa = xa > w - 1 ? w - 1 : xa;\n"
    "    int xs = x - r; xs = xs < 0 ? 0 : xs;\n"
    "    acc += in[row + xa] - in[row + xs];\n"
    "  }\n"
    "}\n"
    "__kernel void box_v(__global const float4 *in, __global float4 *out, int w, int h, int r) {\n"
    "  int x = get_global_id(0); if (x >= w) return;\n"
    "  float4 acc = (float4)(0.0f, 0.0f, 0.0f, 0.0f);\n"
    "  for (int i = -r; i <= r; ++i) {\n"
    "    int yi = i < 0 ? 0 : (i > h - 1 ? h - 1 : i);\n"
    "    acc += in[yi * w + x];\n"
    "  }\n"
    "  float inv = 1.0f / (float)(2 * r + 1);\n"
    "  for (int y = 0; y < h; ++y) {\n"
    "    out[y * w + x] = acc * inv;\n"
    "    int ya = y + r + 1; ya = ya > h - 1 ? h - 1 : ya;\n"
    "    int ys = y - r; ys = ys < 0 ? 0 : ys;\n"
    "    acc += in[ya * w + x] - in[ys * w + x];\n"
    "  }\n"
    "}\n";

/* Composição plana na GPU: todos os 27 modos de mesclagem, opacidade, máscara,
 * Dissolver e deslocamento (mesmas fórmulas de px_blend.c). */
static const char *k_compose_source =
    "#pragma OPENCL FP_CONTRACT OFF\n"
    "inline float c_min(float a, float b) { return a < b ? a : b; }\n"
    "inline float c_max(float a, float b) { return a > b ? a : b; }\n"
    "inline float c_clamp01(float v) { return v > 0.0f ? (v > 1.0f ? 1.0f : v) : 0.0f; }\n"
    "inline float c_unit(uchar v) { return (float)v * (1.0f / 255.0f); }\n"
    "float c_color_burn(float b, float s) {\n"
    "  if (b >= 1.0f) return 1.0f;\n"
    "  if (s <= 0.0f) return 0.0f;\n"
    "  return 1.0f - c_min(1.0f, (1.0f - b) / s);\n"
    "}\n"
    "float c_color_dodge(float b, float s) {\n"
    "  if (b <= 0.0f) return 0.0f;\n"
    "  if (s >= 1.0f) return 1.0f;\n"
    "  return c_min(1.0f, b / (1.0f - s));\n"
    "}\n"
    "float c_hard_light(float b, float s) {\n"
    "  return s <= 0.5f ? b * (2.0f * s) : (b + (2.0f * s - 1.0f) - b * (2.0f * s - 1.0f));\n"
    "}\n"
    "float c_soft_light(float b, float s) {\n"
    "  if (s <= 0.5f) return b - (1.0f - 2.0f * s) * b * (1.0f - b);\n"
    "  float d = b <= 0.25f ? ((16.0f * b - 12.0f) * b + 4.0f) * b : sqrt(b);\n"
    "  return b + (2.0f * s - 1.0f) * (d - b);\n"
    "}\n"
    "float c_blend_channel(int mode, float b, float s) {\n"
    "  if (mode == 2) return c_min(b, s);\n"
    "  if (mode == 3) return b * s;\n"
    "  if (mode == 4) return c_color_burn(b, s);\n"
    "  if (mode == 5) return c_max(0.0f, b + s - 1.0f);\n"
    "  if (mode == 7) return c_max(b, s);\n"
    "  if (mode == 8) return b + s - b * s;\n"
    "  if (mode == 9) return c_color_dodge(b, s);\n"
    "  if (mode == 10) return c_min(1.0f, b + s);\n"
    "  if (mode == 12) return c_hard_light(s, b);\n"
    "  if (mode == 13) return c_soft_light(b, s);\n"
    "  if (mode == 14) return c_hard_light(b, s);\n"
    "  if (mode == 15) return s <= 0.5f ? c_color_burn(b, 2.0f * s) : c_color_dodge(b, 2.0f * (s - 0.5f));\n"
    "  if (mode == 16) return c_clamp01(b + 2.0f * s - 1.0f);\n"
    "  if (mode == 17) return s <= 0.5f ? c_min(b, 2.0f * s) : c_max(b, 2.0f * s - 1.0f);\n"
    "  if (mode == 18) return (b + s >= 1.0f) ? 1.0f : 0.0f;\n"
    "  if (mode == 19) return fabs(b - s);\n"
    "  if (mode == 20) return b + s - 2.0f * b * s;\n"
    "  if (mode == 21) return c_max(0.0f, b - s);\n"
    "  if (mode == 22) {\n"
    "    if (s <= 0.0f) return b > 0.0f ? 1.0f : 0.0f;\n"
    "    return c_min(1.0f, b / s);\n"
    "  }\n"
    "  return s;\n"
    "}\n"
    "float c_lum(float3 c) { return 0.3f * c.x + 0.59f * c.y + 0.11f * c.z; }\n"
    "float3 c_clip_color(float3 c) {\n"
    "  float l = c_lum(c);\n"
    "  float n = c_min(c.x, c_min(c.y, c.z));\n"
    "  float x = c_max(c.x, c_max(c.y, c.z));\n"
    "  if (n < 0.0f && l - n > 1e-6f) {\n"
    "    float k = l / (l - n);\n"
    "    c = (float3)(l + (c.x - l) * k, l + (c.y - l) * k, l + (c.z - l) * k);\n"
    "  }\n"
    "  if (x > 1.0f && x - l > 1e-6f) {\n"
    "    float k = (1.0f - l) / (x - l);\n"
    "    c = (float3)(l + (c.x - l) * k, l + (c.y - l) * k, l + (c.z - l) * k);\n"
    "  }\n"
    "  return c;\n"
    "}\n"
    "float3 c_set_lum(float3 c, float l) {\n"
    "  float d = l - c_lum(c);\n"
    "  return c_clip_color(c + (float3)(d, d, d));\n"
    "}\n"
    "float c_sat(float3 c) { return c_max(c.x, c_max(c.y, c.z)) - c_min(c.x, c_min(c.y, c.z)); }\n"
    "float3 c_set_sat(float3 c, float s) {\n"
    "  float v[3]; v[0] = c.x; v[1] = c.y; v[2] = c.z;\n"
    "  int lo = 0, mid = 1, hi = 2, t;\n"
    "  if (v[lo] > v[mid]) { t = lo; lo = mid; mid = t; }\n"
    "  if (v[mid] > v[hi]) { t = mid; mid = hi; hi = t; }\n"
    "  if (v[lo] > v[mid]) { t = lo; lo = mid; mid = t; }\n"
    "  if (v[hi] > v[lo]) {\n"
    "    v[mid] = (v[mid] - v[lo]) * s / (v[hi] - v[lo]);\n"
    "    v[hi] = s;\n"
    "  } else {\n"
    "    v[mid] = 0.0f; v[hi] = 0.0f;\n"
    "  }\n"
    "  v[lo] = 0.0f;\n"
    "  return (float3)(v[0], v[1], v[2]);\n"
    "}\n"
    "float3 c_blend_rgb(int mode, float3 cb, float3 cs) {\n"
    "  if (mode == 6 || mode == 11) {\n"
    "    float sb = cb.x + cb.y + cb.z, ss = cs.x + cs.y + cs.z;\n"
    "    if (mode == 6) return ss < sb ? cs : cb;\n"
    "    return ss > sb ? cs : cb;\n"
    "  }\n"
    "  if (mode == 23) return c_set_lum(c_set_sat(cs, c_sat(cb)), c_lum(cb));\n"
    "  if (mode == 24) return c_set_lum(c_set_sat(cb, c_sat(cs)), c_lum(cb));\n"
    "  if (mode == 25) return c_set_lum(cs, c_lum(cb));\n"
    "  if (mode == 26) return c_set_lum(cb, c_lum(cs));\n"
    "  return (float3)(c_blend_channel(mode, cb.x, cs.x), c_blend_channel(mode, cb.y, cs.y),\n"
    "                  c_blend_channel(mode, cb.z, cs.z));\n"
    "}\n"
    "uint c_hash3(uint x, uint y, uint seed) {\n"
    "  uint h = x * 0x8da6b343u ^ y * 0xd8163841u ^ seed * 0xcb1ab31fu;\n"
    "  h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16;\n"
    "  return h;\n"
    "}\n"
    "inline float c_noise01(int x, int y, uint seed) {\n"
    "  return (float)(c_hash3((uint)x, (uint)y, seed) >> 8) * (1.0f / 16777216.0f);\n"
    "}\n"
    "__kernel void compose_clear(__global float4 *acc, int n) {\n"
    "  int i = (int)get_global_id(0); if (i >= n) return;\n"
    "  acc[i] = (float4)(0.0f, 0.0f, 0.0f, 0.0f);\n"
    "}\n"
    "__kernel void compose_layer(__global float4 *acc, __global const uchar4 *layer,\n"
    "                            __global const uchar *mask, int w, int h, int rx, int ry,\n"
    "                            int lx0, int ly0, int lw, int lh, float opacity,\n"
    "                            int mode, int has_mask) {\n"
    "  int id = (int)get_global_id(0);\n"
    "  if (id >= w * h) return;\n"
    "  int px = id % w, py = id / w;\n"
    "  int x = rx + px, y = ry + py;\n"
    "  int lx = x - lx0, ly = y - ly0;\n"
    "  if (lx < 0 || ly < 0 || lx >= lw || ly >= lh) return;\n"
    "  uchar4 p = layer[ly * lw + lx];\n"
    "  if (p.w == 0) return;\n"
    "  float a = c_unit(p.w) * opacity;\n"
    "  if (has_mask) a *= c_unit(mask[ly * lw + lx]);\n"
    "  if (a <= 0.0f) return;\n"
    "  int m = mode;\n"
    "  if (m == 1) {\n"
    "    if (c_noise01(x, y, 0x5eedu) < a) a = 1.0f; else return;\n"
    "    m = 0;\n"
    "  }\n"
    "  float3 src = (float3)(c_unit(p.x), c_unit(p.y), c_unit(p.z));\n"
    "  float4 dst = acc[id];\n"
    "  float ab = dst.w;\n"
    "  float3 mixed;\n"
    "  if (m == 0 || ab <= 0.0f) mixed = src;\n"
    "  else {\n"
    "    float3 b = c_blend_rgb(m, (float3)(dst.x, dst.y, dst.z), src);\n"
    "    mixed = (1.0f - ab) * src + ab * b;\n"
    "  }\n"
    "  float ao = a + ab * (1.0f - a);\n"
    "  if (ao <= 0.0f) { acc[id] = (float4)(0.0f, 0.0f, 0.0f, 0.0f); return; }\n"
    "  float kb = (1.0f - a) * ab;\n"
    "  float3 res = (a * mixed + kb * (float3)(dst.x, dst.y, dst.z)) / ao;\n"
    "  acc[id] = (float4)(res.x, res.y, res.z, ao);\n"
    "}\n"
    "__kernel void compose_store(__global const float4 *acc, __global uchar4 *out, int n) {\n"
    "  int i = (int)get_global_id(0); if (i >= n) return;\n"
    "  float4 v = acc[i];\n"
    "  uchar4 o;\n"
    "  o.x = (uchar)(c_clamp01(v.x) * 255.0f + 0.5f);\n"
    "  o.y = (uchar)(c_clamp01(v.y) * 255.0f + 0.5f);\n"
    "  o.z = (uchar)(c_clamp01(v.z) * 255.0f + 0.5f);\n"
    "  o.w = (uchar)(c_clamp01(v.w) * 255.0f + 0.5f);\n"
    "  out[i] = o;\n"
    "}\n";

static void lock_gpu(void) { AcquireSRWLockExclusive(&g_gpu_lock); }

static void unlock_gpu(void) { ReleaseSRWLockExclusive(&g_gpu_lock); }

static bool load_symbol(void *library, const char *name, void *out, size_t size) {
    FARPROC proc = GetProcAddress((HMODULE)library, name);
    if (!proc || size != sizeof proc) return false;
    memcpy(out, &proc, size);
    return true;
}

static bool load_api(ClApi *api) {
    memset(api, 0, sizeof *api);
#define LOAD(field, name) load_symbol(g_gpu.library, name, &api->field, sizeof api->field)
    return LOAD(clGetPlatformIDs, "clGetPlatformIDs") &&
           LOAD(clGetDeviceIDs, "clGetDeviceIDs") &&
           LOAD(clGetDeviceInfo, "clGetDeviceInfo") &&
           LOAD(clCreateContext, "clCreateContext") &&
           LOAD(clCreateCommandQueue, "clCreateCommandQueue") &&
           LOAD(clCreateProgramWithSource, "clCreateProgramWithSource") &&
           LOAD(clBuildProgram, "clBuildProgram") &&
           LOAD(clGetProgramBuildInfo, "clGetProgramBuildInfo") &&
           LOAD(clCreateKernel, "clCreateKernel") &&
           LOAD(clCreateBuffer, "clCreateBuffer") &&
           LOAD(clSetKernelArg, "clSetKernelArg") &&
           LOAD(clEnqueueNDRangeKernel, "clEnqueueNDRangeKernel") &&
           LOAD(clEnqueueWriteBuffer, "clEnqueueWriteBuffer") &&
           LOAD(clEnqueueReadBuffer, "clEnqueueReadBuffer") &&
           LOAD(clReleaseMemObject, "clReleaseMemObject") &&
           LOAD(clReleaseKernel, "clReleaseKernel") &&
           LOAD(clReleaseProgram, "clReleaseProgram") &&
           LOAD(clReleaseCommandQueue, "clReleaseCommandQueue") &&
           LOAD(clReleaseContext, "clReleaseContext");
#undef LOAD
}

static void release_context_locked(void) {
    ClApi *api = &g_gpu.api;
    if (g_gpu.mem_b) api->clReleaseMemObject(g_gpu.mem_b);
    if (g_gpu.mem_a) api->clReleaseMemObject(g_gpu.mem_a);
    if (g_gpu.mem_dst) api->clReleaseMemObject(g_gpu.mem_dst);
    if (g_gpu.mem_src) api->clReleaseMemObject(g_gpu.mem_src);
    if (g_gpu.comp_mask) api->clReleaseMemObject(g_gpu.comp_mask);
    if (g_gpu.comp_layer) api->clReleaseMemObject(g_gpu.comp_layer);
    if (g_gpu.comp_out) api->clReleaseMemObject(g_gpu.comp_out);
    if (g_gpu.comp_acc) api->clReleaseMemObject(g_gpu.comp_acc);
    g_gpu.mem_b = g_gpu.mem_a = g_gpu.mem_dst = g_gpu.mem_src = NULL;
    g_gpu.comp_mask = g_gpu.comp_layer = g_gpu.comp_out = g_gpu.comp_acc = NULL;
    g_gpu.cap_bytes = g_gpu.cap_float = 0;
    g_gpu.comp_acc_cap = g_gpu.comp_out_cap = g_gpu.comp_layer_cap = g_gpu.comp_mask_cap = 0;
    if (g_gpu.compose_store) api->clReleaseKernel(g_gpu.compose_store);
    if (g_gpu.compose_layer) api->clReleaseKernel(g_gpu.compose_layer);
    if (g_gpu.compose_clear) api->clReleaseKernel(g_gpu.compose_clear);
    if (g_gpu.box_v) api->clReleaseKernel(g_gpu.box_v);
    if (g_gpu.box_h) api->clReleaseKernel(g_gpu.box_h);
    if (g_gpu.unpremultiply) api->clReleaseKernel(g_gpu.unpremultiply);
    if (g_gpu.premultiply) api->clReleaseKernel(g_gpu.premultiply);
    if (g_gpu.program) api->clReleaseProgram(g_gpu.program);
    if (g_gpu.queue) api->clReleaseCommandQueue(g_gpu.queue);
    if (g_gpu.context) api->clReleaseContext(g_gpu.context);
    g_gpu.compose_store = g_gpu.compose_layer = g_gpu.compose_clear = NULL;
    g_gpu.box_v = g_gpu.box_h = g_gpu.unpremultiply = g_gpu.premultiply = NULL;
    g_gpu.program = NULL;
    g_gpu.queue = NULL;
    g_gpu.context = NULL;
    g_gpu.vram_bytes = 0;
    g_gpu.vram_budget = 0;
}

static bool disabled_by_env(void) {
    const char *v = getenv("OPENPIXSTUDIO_GPU_COMPUTE");
    if (!v) return false;
    return strcmp(v, "0") == 0 || strcmp(v, "off") == 0 || strcmp(v, "false") == 0 ||
           strcmp(v, "cpu") == 0 || strcmp(v, "software") == 0;
}

static void report_build_error(cl_program program, cl_device_id device) {
    size_t size = 0;
    if (g_gpu.api.clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, NULL, &size) != 0 ||
        size < 2)
        return;
    char *log = (char *)malloc(size + 1);
    if (!log) return;
    if (g_gpu.api.clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, size, log, NULL) == 0) {
        log[size] = '\0';
        fprintf(stderr, "OpenPix Studio: OpenCL build failed: %s\n", log);
    }
    free(log);
}

static bool init_gpu_locked(void) {
    if (g_gpu.attempted) return g_gpu.ready;
    g_gpu.attempted = true;
    if (disabled_by_env()) return false;
    g_gpu.library = LoadLibraryA("OpenCL.dll");
    if (!g_gpu.library) return false;
    if (!load_api(&g_gpu.api)) return false;

    cl_uint platform_count = 0;
    if (g_gpu.api.clGetPlatformIDs(0, NULL, &platform_count) != 0 || platform_count == 0) return false;
    cl_platform_id *platforms = (cl_platform_id *)calloc(platform_count, sizeof *platforms);
    if (!platforms) return false;
    bool ok = false;
    if (g_gpu.api.clGetPlatformIDs(platform_count, platforms, NULL) == 0) {
        for (cl_uint p = 0; p < platform_count && !ok; ++p) {
            cl_uint device_count = 0;
            if (g_gpu.api.clGetDeviceIDs(platforms[p], CL_DEVICE_TYPE_GPU, 0, NULL, &device_count) != 0 ||
                device_count == 0)
                continue;
            cl_device_id *devices = (cl_device_id *)calloc(device_count, sizeof *devices);
            if (!devices) continue;
            if (g_gpu.api.clGetDeviceIDs(platforms[p], CL_DEVICE_TYPE_GPU, device_count, devices, NULL) == 0) {
                for (cl_uint d = 0; d < device_count && !ok; ++d) {
                    cl_int err = 0;
                    cl_context ctx = g_gpu.api.clCreateContext(NULL, 1, &devices[d], NULL, NULL, &err);
                    if (err != 0 || !ctx) continue;
                    cl_command_queue queue = g_gpu.api.clCreateCommandQueue(ctx, devices[d], 0, &err);
                    if (err != 0 || !queue) {
                        g_gpu.api.clReleaseContext(ctx);
                        continue;
                    }
                    const char *sources[2] = {k_kernel_source, k_compose_source};
                    size_t source_lens[2] = {strlen(k_kernel_source), strlen(k_compose_source)};
                    cl_program program =
                        g_gpu.api.clCreateProgramWithSource(ctx, 2, sources, source_lens, &err);
                    if (err != 0 || !program) {
                        g_gpu.api.clReleaseCommandQueue(queue);
                        g_gpu.api.clReleaseContext(ctx);
                        continue;
                    }
                    if (g_gpu.api.clBuildProgram(program, 1, &devices[d],
                                                 "-cl-fp32-correctly-rounded-divide-sqrt", NULL, NULL) != 0 &&
                        g_gpu.api.clBuildProgram(program, 1, &devices[d], "", NULL, NULL) != 0) {
                        report_build_error(program, devices[d]);
                        g_gpu.api.clReleaseProgram(program);
                        g_gpu.api.clReleaseCommandQueue(queue);
                        g_gpu.api.clReleaseContext(ctx);
                        continue;
                    }
                    cl_kernel pre = g_gpu.api.clCreateKernel(program, "premultiply", &err);
                    cl_kernel unpre = err == 0 ? g_gpu.api.clCreateKernel(program, "unpremultiply", &err) : NULL;
                    cl_kernel bh = err == 0 ? g_gpu.api.clCreateKernel(program, "box_h", &err) : NULL;
                    cl_kernel bv = err == 0 ? g_gpu.api.clCreateKernel(program, "box_v", &err) : NULL;
                    cl_kernel cc = err == 0 ? g_gpu.api.clCreateKernel(program, "compose_clear", &err) : NULL;
                    cl_kernel cl = err == 0 ? g_gpu.api.clCreateKernel(program, "compose_layer", &err) : NULL;
                    cl_kernel cs = err == 0 ? g_gpu.api.clCreateKernel(program, "compose_store", &err) : NULL;
                    if (err != 0 || !pre || !unpre || !bh || !bv || !cc || !cl || !cs) {
                        if (pre) g_gpu.api.clReleaseKernel(pre);
                        if (unpre) g_gpu.api.clReleaseKernel(unpre);
                        if (bh) g_gpu.api.clReleaseKernel(bh);
                        if (bv) g_gpu.api.clReleaseKernel(bv);
                        if (cc) g_gpu.api.clReleaseKernel(cc);
                        if (cl) g_gpu.api.clReleaseKernel(cl);
                        if (cs) g_gpu.api.clReleaseKernel(cs);
                        g_gpu.api.clReleaseProgram(program);
                        g_gpu.api.clReleaseCommandQueue(queue);
                        g_gpu.api.clReleaseContext(ctx);
                        continue;
                    }
                    g_gpu.context = ctx;
                    g_gpu.queue = queue;
                    g_gpu.program = program;
                    g_gpu.premultiply = pre;
                    g_gpu.unpremultiply = unpre;
                    g_gpu.box_h = bh;
                    g_gpu.box_v = bv;
                    g_gpu.compose_clear = cc;
                    g_gpu.compose_layer = cl;
                    g_gpu.compose_store = cs;
                    cl_ulong vram = 0;
                    if (g_gpu.api.clGetDeviceInfo(devices[d], CL_DEVICE_GLOBAL_MEM_SIZE,
                                                  sizeof vram, &vram, NULL) == 0)
                        g_gpu.vram_bytes = vram;
                    const char *mb = getenv("OPENPIXSTUDIO_GPU_VRAM_MB");
                    if (mb && *mb) {
                        char *end = NULL;
                        unsigned long long value = strtoull(mb, &end, 10);
                        if (end != mb && value > 0 && value <= (unsigned long long)(SIZE_MAX / (1024u * 1024u)))
                            g_gpu.vram_budget = (size_t)value * 1024u * 1024u;
                    } else if (g_gpu.vram_bytes > 0) {
                        g_gpu.vram_budget = (size_t)((g_gpu.vram_bytes / 4u) * 3u);
                    }
                    g_gpu.ready = true;
                    ok = true;
                }
            }
            free(devices);
        }
    }
    free(platforms);
    if (!ok) release_context_locked();
    return ok;
}

/* Mesma regra de gaussian_boxes (px_blur.c) para sigma >= 2: até três raios de caixa. */
static int gaussian_radii(float sigma, int radii[3]) {
    sigma = px_clampf(sigma, 0.0f, 250.0f);
    if (!(sigma >= 2.0f)) return 0;
    const int n = 3;
    float ideal = sqrtf(12.0f * sigma * sigma / n + 1.0f);
    int wl = (int)floorf(ideal);
    if (wl % 2 == 0) wl--;
    int wu = wl + 2;
    float m_ideal = (12.0f * sigma * sigma - n * wl * wl - 4.0f * n * wl - 3.0f * n) /
                    (-4.0f * wl - 4.0f);
    int m = (int)lroundf(m_ideal);
    int count = 0;
    for (int i = 0; i < n; ++i) {
        int r = ((i < m ? wl : wu) - 1) / 2;
        if (r > 0) radii[count++] = r;
    }
    return count;
}

bool bridge_gpu_available(void) {
    lock_gpu();
    bool ok = init_gpu_locked();
    unlock_gpu();
    return ok;
}

void bridge_gpu_release_cache(void) {
    lock_gpu();
    if (g_gpu.api.clReleaseMemObject) {
        if (g_gpu.mem_b) g_gpu.api.clReleaseMemObject(g_gpu.mem_b);
        if (g_gpu.mem_a) g_gpu.api.clReleaseMemObject(g_gpu.mem_a);
        if (g_gpu.mem_dst) g_gpu.api.clReleaseMemObject(g_gpu.mem_dst);
        if (g_gpu.mem_src) g_gpu.api.clReleaseMemObject(g_gpu.mem_src);
        if (g_gpu.comp_mask) g_gpu.api.clReleaseMemObject(g_gpu.comp_mask);
        if (g_gpu.comp_layer) g_gpu.api.clReleaseMemObject(g_gpu.comp_layer);
        if (g_gpu.comp_out) g_gpu.api.clReleaseMemObject(g_gpu.comp_out);
        if (g_gpu.comp_acc) g_gpu.api.clReleaseMemObject(g_gpu.comp_acc);
        g_gpu.mem_b = g_gpu.mem_a = g_gpu.mem_dst = g_gpu.mem_src = NULL;
        g_gpu.comp_mask = g_gpu.comp_layer = g_gpu.comp_out = g_gpu.comp_acc = NULL;
        g_gpu.cap_bytes = g_gpu.cap_float = 0;
        g_gpu.comp_acc_cap = g_gpu.comp_out_cap = g_gpu.comp_layer_cap = g_gpu.comp_mask_cap = 0;
    }
    unlock_gpu();
}

bool bridge_gpu_apply(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    if (!e || !src || !dst || src->width < 1 || src->height < 1) return false;
    if (dst->width != src->width || dst->height != src->height) return false;
    int radii[3];
    int passes = 0;
    if (e->kind == PX_FX_GAUSSIAN_BLUR) {
        if (!isfinite(e->v[0])) return false;
        passes = gaussian_radii(e->v[0], radii);
    } else if (e->kind == PX_FX_BOX_BLUR) {
        int r = px_clampi((int)lroundf(e->v[0]), 0, 500);
        if (r > 0) radii[passes++] = r;
    } else {
        return false;
    }
    if (passes <= 0) return false;
    size_t n = (size_t)src->width * (size_t)src->height;
    if (n == 0 || n > (size_t)INT32_MAX) return false;

    lock_gpu();
    bool ok = false;
    if (!init_gpu_locked()) {
        unlock_gpu();
        return false;
    }
    ClApi *api = &g_gpu.api;
    cl_int err = 0;
    int ni = (int)n, w = src->width, h = src->height;
    size_t bytes_src = n * 4u, bytes_float = n * 16u;
    size_t g_n = (n + 63u) / 64u * 64u;

    /* Orçamento de VRAM: a soma dos dois buffers de entrada/saída e dos dois
     * buffers float (com o cache já reservado) não passa do limite. */
    size_t need_src = bytes_src > g_gpu.cap_bytes ? bytes_src : g_gpu.cap_bytes;
    size_t need_float = bytes_float > g_gpu.cap_float ? bytes_float : g_gpu.cap_float;
    if (need_src > SIZE_MAX / 2u || need_float > SIZE_MAX / 2u) goto done;
    size_t need_total = need_src * 2u + need_float * 2u;
    if (g_gpu.vram_budget && need_total > g_gpu.vram_budget) goto done;

    if (g_gpu.cap_bytes < bytes_src) {
        if (g_gpu.mem_src) api->clReleaseMemObject(g_gpu.mem_src);
        if (g_gpu.mem_dst) api->clReleaseMemObject(g_gpu.mem_dst);
        g_gpu.mem_src = g_gpu.mem_dst = NULL;
        g_gpu.cap_bytes = 0;
        g_gpu.mem_src = api->clCreateBuffer(g_gpu.context, CL_MEM_READ_ONLY, bytes_src, NULL, &err);
        if (err != 0 || !g_gpu.mem_src) goto done;
        g_gpu.mem_dst = api->clCreateBuffer(g_gpu.context, CL_MEM_WRITE_ONLY, bytes_src, NULL, &err);
        if (err != 0 || !g_gpu.mem_dst) goto done;
        g_gpu.cap_bytes = bytes_src;
    }
    if (g_gpu.cap_float < bytes_float) {
        if (g_gpu.mem_a) api->clReleaseMemObject(g_gpu.mem_a);
        if (g_gpu.mem_b) api->clReleaseMemObject(g_gpu.mem_b);
        g_gpu.mem_a = g_gpu.mem_b = NULL;
        g_gpu.cap_float = 0;
        g_gpu.mem_a = api->clCreateBuffer(g_gpu.context, CL_MEM_READ_WRITE, bytes_float, NULL, &err);
        if (err != 0 || !g_gpu.mem_a) goto done;
        g_gpu.mem_b = api->clCreateBuffer(g_gpu.context, CL_MEM_READ_WRITE, bytes_float, NULL, &err);
        if (err != 0 || !g_gpu.mem_b) goto done;
        g_gpu.cap_float = bytes_float;
    }
    cl_mem mem_src = g_gpu.mem_src, mem_dst = g_gpu.mem_dst, mem_a = g_gpu.mem_a, mem_b = g_gpu.mem_b;

    if (api->clEnqueueWriteBuffer(g_gpu.queue, mem_src, CL_TRUE, 0, bytes_src, src->data, 0, NULL, NULL) != 0)
        goto done;

    if (api->clSetKernelArg(g_gpu.premultiply, 0, sizeof mem_src, &mem_src) != 0 ||
        api->clSetKernelArg(g_gpu.premultiply, 1, sizeof mem_a, &mem_a) != 0 ||
        api->clSetKernelArg(g_gpu.premultiply, 2, sizeof ni, &ni) != 0 ||
        api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.premultiply, 1, NULL, &g_n, NULL, 0, NULL, NULL) != 0)
        goto done;

    for (int k = 0; k < passes; ++k) {
        int r = radii[k];
        if (api->clSetKernelArg(g_gpu.box_h, 0, sizeof mem_a, &mem_a) != 0 ||
            api->clSetKernelArg(g_gpu.box_h, 1, sizeof mem_b, &mem_b) != 0 ||
            api->clSetKernelArg(g_gpu.box_h, 2, sizeof w, &w) != 0 ||
            api->clSetKernelArg(g_gpu.box_h, 3, sizeof h, &h) != 0 ||
            api->clSetKernelArg(g_gpu.box_h, 4, sizeof r, &r) != 0)
            goto done;
        size_t gh = (size_t)h;
        if (api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.box_h, 1, NULL, &gh, NULL, 0, NULL, NULL) != 0)
            goto done;
        if (api->clSetKernelArg(g_gpu.box_v, 0, sizeof mem_b, &mem_b) != 0 ||
            api->clSetKernelArg(g_gpu.box_v, 1, sizeof mem_a, &mem_a) != 0 ||
            api->clSetKernelArg(g_gpu.box_v, 2, sizeof w, &w) != 0 ||
            api->clSetKernelArg(g_gpu.box_v, 3, sizeof h, &h) != 0 ||
            api->clSetKernelArg(g_gpu.box_v, 4, sizeof r, &r) != 0)
            goto done;
        size_t gw = (size_t)w;
        if (api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.box_v, 1, NULL, &gw, NULL, 0, NULL, NULL) != 0)
            goto done;
    }

    if (api->clSetKernelArg(g_gpu.unpremultiply, 0, sizeof mem_a, &mem_a) != 0 ||
        api->clSetKernelArg(g_gpu.unpremultiply, 1, sizeof mem_dst, &mem_dst) != 0 ||
        api->clSetKernelArg(g_gpu.unpremultiply, 2, sizeof ni, &ni) != 0 ||
        api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.unpremultiply, 1, NULL, &g_n, NULL, 0, NULL, NULL) != 0)
        goto done;
    if (api->clEnqueueReadBuffer(g_gpu.queue, mem_dst, CL_TRUE, 0, bytes_src, dst->data, 0, NULL, NULL) != 0)
        goto done;
    ok = true;

done:
    unlock_gpu();
    return ok;
}

static bool grow_buffer(cl_mem *mem, size_t *cap, size_t need, cl_ulong flags) {
    if (*cap >= need) return true;
    ClApi *api = &g_gpu.api;
    if (*mem) api->clReleaseMemObject(*mem);
    *mem = NULL;
    *cap = 0;
    cl_int err = 0;
    cl_mem created = api->clCreateBuffer(g_gpu.context, flags, need, NULL, &err);
    if (err != 0 || !created) return false;
    *mem = created;
    *cap = need;
    return true;
}

/* Composição plana (sem grupos, ajustes ou estilos ativos) na GPU. Cobre todos os
 * 27 modos, opacidade, máscara de camada, Dissolver e deslocamento. */
static bool bridge_gpu_composite(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride) {
    if (!d || !out || region.w < 1 || region.h < 1) return false;
    if (px_doc_has_structure(d)) return false;
    size_t n = (size_t)region.w * (size_t)region.h;
    if (n < GPU_COMPOSE_PIXELS || n > (size_t)INT32_MAX) return false;
    int visible = 0;
    size_t max_layer_bytes = 0, max_mask_bytes = 0;
    for (int i = 0; i < d->layer_count; ++i) {
        const PxLayer *l = &d->layers[i];
        if (!l->visible || l->opacity <= 0.0f) continue;
        if (l->kind != PX_LAYER_RASTER && l->kind != PX_LAYER_FILL) return false;
        if (!l->pixels || l->pixels->width < 1 || l->pixels->height < 1) return false;
        if ((unsigned)l->blend >= PX_BLEND_COUNT) return false;
        if (l->mask && l->mask_enabled &&
            (l->mask->width != l->pixels->width || l->mask->height != l->pixels->height))
            return false;
        size_t lb = px_raster_bytes(l->pixels);
        if (lb > max_layer_bytes) max_layer_bytes = lb;
        if (l->mask && l->mask_enabled) {
            size_t mb = (size_t)l->mask->width * (size_t)l->mask->height;
            if (mb > max_mask_bytes) max_mask_bytes = mb;
        }
        visible++;
    }
    if (visible == 0) return false;
    if (n > SIZE_MAX / 16u) return false;
    size_t acc_bytes = n * 16u, out_bytes = n * 4u;

    lock_gpu();
    bool ok = false;
    if (!init_gpu_locked()) {
        unlock_gpu();
        return false;
    }
    ClApi *api = &g_gpu.api;
    size_t blur_total = g_gpu.cap_bytes * 2u + g_gpu.cap_float * 2u;
    size_t proj_acc = g_gpu.comp_acc_cap > acc_bytes ? g_gpu.comp_acc_cap : acc_bytes;
    size_t proj_out = g_gpu.comp_out_cap > out_bytes ? g_gpu.comp_out_cap : out_bytes;
    size_t proj_layer = g_gpu.comp_layer_cap > max_layer_bytes ? g_gpu.comp_layer_cap : max_layer_bytes;
    size_t proj_mask = g_gpu.comp_mask_cap > max_mask_bytes ? g_gpu.comp_mask_cap : max_mask_bytes;
    if (blur_total > SIZE_MAX - proj_acc || blur_total + proj_acc > SIZE_MAX - proj_out ||
        blur_total + proj_acc + proj_out > SIZE_MAX - proj_layer ||
        blur_total + proj_acc + proj_out + proj_layer > SIZE_MAX - proj_mask)
        goto done;
    size_t total = blur_total + proj_acc + proj_out + proj_layer + proj_mask;
    if (g_gpu.vram_budget && total > g_gpu.vram_budget) goto done;

    if (!grow_buffer(&g_gpu.comp_acc, &g_gpu.comp_acc_cap, acc_bytes, CL_MEM_READ_WRITE)) goto done;
    if (!grow_buffer(&g_gpu.comp_out, &g_gpu.comp_out_cap, out_bytes, CL_MEM_WRITE_ONLY)) goto done;
    if (!grow_buffer(&g_gpu.comp_layer, &g_gpu.comp_layer_cap, max_layer_bytes, CL_MEM_READ_ONLY)) goto done;
    if (max_mask_bytes &&
        !grow_buffer(&g_gpu.comp_mask, &g_gpu.comp_mask_cap, max_mask_bytes, CL_MEM_READ_ONLY))
        goto done;

    int ni = (int)n, w = region.w, h = region.h;
    size_t g_n = (n + 63u) / 64u * 64u;
    if (api->clSetKernelArg(g_gpu.compose_clear, 0, sizeof g_gpu.comp_acc, &g_gpu.comp_acc) != 0 ||
        api->clSetKernelArg(g_gpu.compose_clear, 1, sizeof ni, &ni) != 0 ||
        api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.compose_clear, 1, NULL, &g_n, NULL, 0, NULL, NULL) != 0)
        goto done;

    for (int li = 0; li < d->layer_count; ++li) {
        const PxLayer *l = &d->layers[li];
        if (!l->visible || l->opacity <= 0.0f) continue;
        if (px_rect_is_empty(px_rect_intersect(px_layer_rect(l), region))) continue;
        size_t layer_bytes = px_raster_bytes(l->pixels);
        if (api->clEnqueueWriteBuffer(g_gpu.queue, g_gpu.comp_layer, CL_TRUE, 0, layer_bytes, l->pixels->data,
                                      0, NULL, NULL) != 0)
            goto done;
        int has_mask = (l->mask && l->mask_enabled) ? 1 : 0;
        if (has_mask) {
            size_t mask_bytes = (size_t)l->mask->width * (size_t)l->mask->height;
            if (api->clEnqueueWriteBuffer(g_gpu.queue, g_gpu.comp_mask, CL_TRUE, 0, mask_bytes, l->mask->data, 0,
                                          NULL, NULL) != 0)
                goto done;
        }
        cl_mem mask_arg = has_mask ? g_gpu.comp_mask : g_gpu.comp_layer;
        int lw = l->pixels->width, lh = l->pixels->height, mode = (int)l->blend;
        int rx = region.x, ry = region.y, lx0 = l->x, ly0 = l->y;
        float opacity = l->opacity;
        if (api->clSetKernelArg(g_gpu.compose_layer, 0, sizeof g_gpu.comp_acc, &g_gpu.comp_acc) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 1, sizeof g_gpu.comp_layer, &g_gpu.comp_layer) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 2, sizeof mask_arg, &mask_arg) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 3, sizeof w, &w) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 4, sizeof h, &h) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 5, sizeof rx, &rx) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 6, sizeof ry, &ry) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 7, sizeof lx0, &lx0) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 8, sizeof ly0, &ly0) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 9, sizeof lw, &lw) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 10, sizeof lh, &lh) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 11, sizeof opacity, &opacity) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 12, sizeof mode, &mode) != 0 ||
            api->clSetKernelArg(g_gpu.compose_layer, 13, sizeof has_mask, &has_mask) != 0 ||
            api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.compose_layer, 1, NULL, &g_n, NULL, 0, NULL, NULL) != 0)
            goto done;
    }

    if (api->clSetKernelArg(g_gpu.compose_store, 0, sizeof g_gpu.comp_acc, &g_gpu.comp_acc) != 0 ||
        api->clSetKernelArg(g_gpu.compose_store, 1, sizeof g_gpu.comp_out, &g_gpu.comp_out) != 0 ||
        api->clSetKernelArg(g_gpu.compose_store, 2, sizeof ni, &ni) != 0 ||
        api->clEnqueueNDRangeKernel(g_gpu.queue, g_gpu.compose_store, 1, NULL, &g_n, NULL, 0, NULL, NULL) != 0)
        goto done;
    if (out_stride == (size_t)region.w * 4u) {
        if (api->clEnqueueReadBuffer(g_gpu.queue, g_gpu.comp_out, CL_TRUE, 0, out_bytes, out, 0, NULL, NULL) != 0)
            goto done;
    } else {
        uint8_t *tmp = (uint8_t *)malloc(out_bytes);
        if (!tmp) goto done;
        bool read_ok =
            api->clEnqueueReadBuffer(g_gpu.queue, g_gpu.comp_out, CL_TRUE, 0, out_bytes, tmp, 0, NULL, NULL) == 0;
        if (read_ok)
            for (int row = 0; row < region.h; ++row)
                memcpy(out + (size_t)row * out_stride, tmp + (size_t)row * (size_t)region.w * 4u,
                       (size_t)region.w * 4u);
        free(tmp);
        if (!read_ok) goto done;
    }
    ok = true;

done:
    unlock_gpu();
    return ok;
}

static bool bridge_gpu_composite_hook(const PxDocument *d, PxRect region, uint8_t *out, size_t out_stride) {
    return bridge_gpu_composite(d, region, out, out_stride);
}

static bool bridge_gpu_hook(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    if (!e || !src || !dst) return false;
    if (e->kind != PX_FX_GAUSSIAN_BLUR && e->kind != PX_FX_BOX_BLUR) return false;
    if (src->width < 1 || src->height < 1 || dst->width != src->width || dst->height != src->height) return false;
    if ((int64_t)src->width * (int64_t)src->height < GPU_MIN_PIXELS) return false;
    return bridge_gpu_apply(e, src, dst);
}

static bool bridge_gpu_probe(const PxEffect *e, int width, int height) {
    if (!e) return false;
    if (e->kind == PX_FX_GAUSSIAN_BLUR) {
        if (!(e->v[0] >= 2.0f)) return false;
    } else if (e->kind == PX_FX_BOX_BLUR) {
        if ((int)lroundf(e->v[0]) <= 0) return false;
    } else {
        return false;
    }
    if ((int64_t)width * (int64_t)height < GPU_WHOLE_PIXELS) return false;
    if (!bridge_gpu_available()) return false;
    if (g_gpu.vram_budget) {
        size_t n = (size_t)width * (size_t)height;
        if (n > SIZE_MAX / 40u || n * 40u > g_gpu.vram_budget) return false;
    }
    return true;
}

void bridge_gpu_install(void) {
    px_gpu_set_effect_hook(bridge_gpu_hook);
    px_gpu_set_probe_hook(bridge_gpu_probe);
    px_gpu_set_composite_hook(bridge_gpu_composite_hook);
}

#else

void bridge_gpu_install(void) {}
void bridge_gpu_release_cache(void) {}
bool bridge_gpu_available(void) { return false; }
bool bridge_gpu_apply(const PxEffect *e, const PxRaster *src, PxRaster *dst) {
    (void)e;
    (void)src;
    (void)dst;
    return false;
}

#endif
