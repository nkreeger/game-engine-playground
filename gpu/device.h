#pragma once

#include <SDL3/SDL.h>

namespace gpu {

// Opens the GPU: Metal on a Mac, Vulkan on Android. `debug` turns on extra
// checking of how we use it. Returns null on failure; SDL_GetError() says why.
SDL_GPUDevice* create_device(bool debug);

// Whether there is anything to draw on. Android takes the window's surface away
// while an app is in the background.
//
// Check this before asking for the next image to draw. SDL 3.4.22 can crash
// otherwise: it destroys the old Vulkan surface, fails to make another, then
// destroys the same one again on the next frame.
bool has_surface(SDL_Window* window);

// Asks the system to refresh the screen at a rate that suits `frames_per_second`.
// Android forgets this along with the surface, so ask again for each new one.
// Does nothing on a Mac.
void request_frame_rate(SDL_Window* window, int frames_per_second);

}  // namespace gpu
