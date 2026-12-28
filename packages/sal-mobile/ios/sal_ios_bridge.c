#include "SalBridge.h"
#include <stdlib.h>

/* Compiled SAL program entry point emitted by `sal3 emit llvm`. */
extern int64_t sal_fn_main(void);

struct SalAppState {
  void *mtl_device;
  void *mtl_command_queue;
  void *mtl_layer;
  int32_t width;
  int32_t height;
  float scale_factor;
  int32_t entry_status;
  int32_t frame_count;
};

static void *g_sal_mtl_device = NULL;
static void *g_sal_mtl_queue = NULL;

void sal_mtl_register_external_device(void *mtl_device, void *mtl_command_queue) {
  g_sal_mtl_device = mtl_device;
  g_sal_mtl_queue = mtl_command_queue;
}

SalAppHandle sal_app_init(const SalMetalContext *context) {
  struct SalAppState *state = (struct SalAppState *)calloc(1U, sizeof(struct SalAppState));
  if (!state) return NULL;
  if (context) {
    state->mtl_device = context->mtl_device ? context->mtl_device : g_sal_mtl_device;
    state->mtl_command_queue = context->mtl_command_queue ? context->mtl_command_queue : g_sal_mtl_queue;
    state->mtl_layer = context->mtl_layer;
    state->width = context->drawable_width > 0 ? context->drawable_width : 1;
    state->height = context->drawable_height > 0 ? context->drawable_height : 1;
    state->scale_factor = context->scale_factor > 0.0f ? context->scale_factor : 1.0f;
  } else {
    state->mtl_device = g_sal_mtl_device;
    state->mtl_command_queue = g_sal_mtl_queue;
    state->width = 1;
    state->height = 1;
    state->scale_factor = 1.0f;
  }
  state->entry_status = (int32_t)sal_fn_main();
  return state;
}

int32_t sal_app_frame(
    SalAppHandle app,
    const SalGpuFrameInput *input,
    void *current_drawable,
    void *render_pass_descriptor) {
  (void)current_drawable;
  (void)render_pass_descriptor;
  if (!app) return -1;
  if (input) {
    if (input->width > 0) app->width = input->width;
    if (input->height > 0) app->height = input->height;
  }
  app->frame_count += 1;
  return app->entry_status;
}

void sal_app_resize(SalAppHandle app, int32_t width, int32_t height, float scale_factor) {
  if (!app) return;
  if (width > 0) app->width = width;
  if (height > 0) app->height = height;
  if (scale_factor > 0.0f) app->scale_factor = scale_factor;
}

void sal_app_shutdown(SalAppHandle app) {
  free(app);
}
