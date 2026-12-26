# Game engine playground

A small game engine, built step by step to learn how engines and GPU rendering work.
It's written in C++20 with [SDL3](https://libsdl.org) and Bazel, and runs on macOS
(Metal) and Android (Vulkan).

![Spec-Mac](docs/screenshot.png)

The main game is **Spec-Mac**. You're a German shorthaired pointer. Catch all the rabbits and squirrels, and stay
clear of the bread bags and wrapping paper that chase you: the third touch means a
trip to the vet. Catching all eight leads to the next of three tracks, each larger than
the last.

The menu switches between summer and winter:

![Winter, with snowmen](docs/winter.png)

## Run it on a Mac

You need Apple's Command Line Tools (`xcode-select --install`) and
[Bazelisk](https://github.com/bazelbuild/bazelisk).

```
bazel run -c opt //app            # Spec-Mac
bazel run -c opt //app -- --track 3    # start on a later track
bazel run -c opt //app -- pong    # Pong
bazel test //...
```

| Spec-Mac | |
|---|---|
| Arrows or WASD | Run |
| Tab | Switch between 2D and 3D |
| Space | Hold to speed up time, or play again |
| Menu button | Pause, switch day and night or summer and winter, quit |
| Esc | Quit |

## Run it on Android

You need Android Studio with an SDK platform, build tools and the NDK, and a 64-bit
ARM phone with Android 16 or newer and USB or wireless debugging turned on. So far
it has only been tried on a Galaxy S26 Ultra and the emulator.

```
android/run.sh          # build, install and start
android/run.sh --log    # also show the frame rate
```

Drag anywhere to run, and tap to play again.

## What's where

| | |
|---|---|
| `engine/` | Game loop, input, touch, and the renderer that games use |
| `gpu/` | The rendering pipeline on SDL's GPU API, its shaders, and the demos below |
| `game/` | Spec-Mac and Pong |
| `app/`, `android/` | Entry points for each platform |
| `assets/` | The sprite sheet, and the script that draws it |

Shaders exist twice: `.metal` for the Mac and `.glsl` for Android. Change both.

## Learn the pipeline

These demos build on each other. In the first, second and last, Space switches views.

1. `bazel run //gpu:triangle`: shaders and a pipeline
2. `bazel run //gpu:sprite`: vertex buffers, textures and blending
3. `bazel run -c opt //gpu:chickens`: batching
4. `bazel run //gpu:cube`: matrices, a depth buffer and lighting

Then read `gpu/lighting.cc` for drawing in several passes, and `gpu/scene3d.cc` for
shadows, HDR and water.
