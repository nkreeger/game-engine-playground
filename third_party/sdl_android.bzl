"""Fetches SDL's official Android build.

The @sdl3 module only knows desktop systems. This is the same version, already
compiled for Android, with the Java code that starts it. Keep the two in step.
"""

_VERSION = "3.4.22"

def _sdl_android_impl(ctx):
    ctx.download_and_extract(
        url = "https://github.com/libsdl-org/SDL/releases/download/release-{v}/SDL3-devel-{v}-android.zip".format(v = _VERSION),
        sha256 = "803fe14168ce74c638b16a1188d845e893cc52f934795af4cd934861907c3907",
    )

    # An .aar is a zip as well.
    ctx.extract("SDL3-{}.aar".format(_VERSION), output = "aar", type = "zip")
    ctx.file("BUILD.bazel", """
load("@rules_cc//cc:defs.bzl", "cc_import")

package(default_visibility = ["//visibility:public"])

cc_import(
    name = "sdl",
    hdrs = glob(["aar/prefab/modules/SDL3-Headers/include/**/*.h"]),
    includes = ["aar/prefab/modules/SDL3-Headers/include"],
    shared_library = "aar/prefab/modules/SDL3-shared/libs/android.arm64-v8a/libSDL3.so",
    target_compatible_with = [
        "@platforms//os:android",
        "@platforms//cpu:arm64",
    ],
)

filegroup(
    name = "java",
    srcs = ["aar/classes.jar"],
)

filegroup(
    name = "native",
    srcs = ["aar/prefab/modules/SDL3-shared/libs/android.arm64-v8a/libSDL3.so"],
)
""")

_sdl_android_repository = repository_rule(implementation = _sdl_android_impl)

sdl_android = module_extension(
    implementation = lambda _ctx: _sdl_android_repository(name = "sdl_android"),
)
