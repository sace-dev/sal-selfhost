#ifndef SAL_MOBILE_IOS_BRIDGE_H
#define SAL_MOBILE_IOS_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Exact 48-byte C ABI layout matching stdlib::gpu::GpuFrameInput and sal-web.
 * Touch/gesture events from MTKView are normalized into [0.0, 1.0].
 */
typedef struct SalGpuFrameInput {
  float time_seconds;
  float delta_seconds;
  int32_t width;
  int32_t height;
  float pointer_horizontal;
  float pointer_vertical;
  uint32_t pointer_down;
  int32_t key_code;
  float gamepad_horizontal;
  float gamepad_vertical;
  int32_t frame_index;
  uint32_t reserved_flags;
} SalGpuFrameInput;

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(SalGpuFrameInput) == 48, "SalGpuFrameInput must be 48 bytes");
#elif defined(__cplusplus) && __cplusplus >= 201103L
static_assert(sizeof(SalGpuFrameInput) == 48, "SalGpuFrameInput must be 48 bytes");
#endif

/*
 * Metal 3 (Milestone G3) handoff descriptor passed from SalMetalView.swift to
 * the SAL native static library (libsal_app.a).
 * All Metal object pointers are unretained Objective-C bridge pointers owned by
 * the host MTKView for the lifetime of the session.
 */
typedef struct SalMetalContext {
  void *mtl_device;
  void *mtl_command_queue;
  void *mtl_layer;
  uint32_t pixel_format;
  uint32_t preferred_frames_per_second;
  int32_t drawable_width;
  int32_t drawable_height;
  float scale_factor;
  const char *bundle_id;
  const char *shader_directory;
} SalMetalContext;

typedef struct SalAppState *SalAppHandle;

/*
 * G3 Metal 3 driver external-device hook: registers the MTKView MTLDevice and
 * MTLCommandQueue so stdlib::gpu::metal reuses the host presentation device.
 */
void sal_mtl_register_external_device(void *mtl_device, void *mtl_command_queue);

/*
 * SAL native mobile application lifecycle entrypoints exported by libsal_app.a.
 */
SalAppHandle sal_app_init(const SalMetalContext *context);

int32_t sal_app_frame(
    SalAppHandle app,
    const SalGpuFrameInput *input,
    void *current_drawable,
    void *render_pass_descriptor);

void sal_app_resize(SalAppHandle app, int32_t width, int32_t height, float scale_factor);

void sal_app_shutdown(SalAppHandle app);

#ifdef __cplusplus
}
#endif

#endif /* SAL_MOBILE_IOS_BRIDGE_H */
