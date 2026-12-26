#include "gpu/device.h"

#include <initializer_list>

#ifdef SDL_PLATFORM_ANDROID
#include <android/native_window.h>
#endif

namespace gpu {

SDL_GPUDevice* create_device(bool debug) {
#ifdef SDL_PLATFORM_ANDROID
  const SDL_PropertiesID options = SDL_CreateProperties();
  SDL_SetBooleanProperty(
      options, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
  SDL_SetBooleanProperty(options, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN,
                         debug);
  // SDL insists on these unless told otherwise. Some phones lack them, and we
  // don't use them.
  for (const char* feature :
       {SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN,
        SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN,
        SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN,
        SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN}) {
    SDL_SetBooleanProperty(options, feature, false);
  }
  SDL_GPUDevice* device = SDL_CreateGPUDeviceWithProperties(options);
  SDL_DestroyProperties(options);
  return device;
#else
  return SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, debug, nullptr);
#endif
}

bool has_surface([[maybe_unused]] SDL_Window* window) {
#ifdef SDL_PLATFORM_ANDROID
  return SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER,
                                nullptr) != nullptr;
#else
  return true;
#endif
}

void request_frame_rate([[maybe_unused]] SDL_Window* window,
                        [[maybe_unused]] int frames_per_second) {
#ifdef SDL_PLATFORM_ANDROID
  auto* surface = static_cast<ANativeWindow*>(SDL_GetPointerProperty(
      SDL_GetWindowProperties(window), SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER,
      nullptr));
  if (!surface) return;
  ANativeWindow_setFrameRate(surface, static_cast<float>(frames_per_second),
                             ANATIVEWINDOW_FRAME_RATE_COMPATIBILITY_DEFAULT);
#endif
}

}  // namespace gpu
