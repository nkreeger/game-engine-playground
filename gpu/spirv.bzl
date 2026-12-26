"""Compiles our GLSL shaders for Vulkan, while building rather than at startup."""

def spirv(name, src, vertex, fragment, **kwargs):
    """Compiles each entry point of one .glsl file into its own .spv file.

    Args:
      name: name of the resulting group of files.
      src: the .glsl file.
      vertex: names of its vertex entry points.
      fragment: names of its fragment entry points.
      **kwargs: passed to genrule.
    """
    base = src.removesuffix(".glsl")
    stages = [(e, "vertex") for e in vertex] + [(e, "fragment") for e in fragment]
    native.genrule(
        name = name,
        srcs = [src],
        outs = ["{}.{}.spv".format(base, entry) for entry, _ in stages],
        cmd = " && ".join([
            "$(execpath @android_shader_tools//:glslc) --target-env=vulkan1.1 " +
            "-Werror -O -fshader-stage={stage} -D{entry} $< -o $(RULEDIR)/{base}.{entry}.spv".format(
                stage = stage,
                entry = entry,
                base = base,
            )
            for entry, stage in stages
        ]),
        tools = ["@android_shader_tools//:glslc"],
        target_compatible_with = ["@platforms//os:android"],
        **kwargs
    )
