"""Finds the shader compiler that comes with the Android NDK."""

def _impl(ctx):
    ndk = ctx.getenv("ANDROID_NDK_HOME")
    host = "darwin-x86_64" if ctx.os.name == "mac os x" else "linux-x86_64"
    glslc = ctx.path("{}/shader-tools/{}/glslc".format(ndk, host)) if ndk else None
    if glslc and glslc.exists:
        ctx.symlink(glslc, "glslc")
    else:
        # Builds for the Mac end up here too, and don't mind.
        ctx.file("glslc", "#!/bin/sh\necho 'Set ANDROID_NDK_HOME to the Android NDK.' >&2\nexit 1\n")
    ctx.file("BUILD.bazel", 'exports_files(["glslc"])\n')

_android_shader_tools_repository = repository_rule(implementation = _impl, local = True)

android_shader_tools = module_extension(
    implementation = lambda _ctx: _android_shader_tools_repository(name = "android_shader_tools"),
)
