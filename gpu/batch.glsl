// batch.metal, translated for Android. Keep the two in step.
//
// GLSL allows one main() per compilation, so this file is compiled once for each
// function in the Metal version, with that function's name defined. SDL decides
// the "set" numbers: 1 holds vertex uniforms, 2 fragment textures, 3 fragment
// uniforms.
#version 450

#ifdef vertex_main
layout(location = 0) in vec2 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 tint;
layout(set = 1, binding = 0) uniform Uniforms { vec2 view_size; };
layout(location = 0) out vec2 out_uv;
layout(location = 1) out vec4 out_tint;

void main() {
  const vec2 fraction = position / view_size;
  gl_Position = vec4(fraction.x * 2 - 1, 1 - fraction.y * 2, 0, 1);
  out_uv = uv;
  out_tint = tint;
}
#endif

#ifdef fragment_main
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 tint;
layout(set = 2, binding = 0) uniform sampler2D image;
layout(location = 0) out vec4 out_color;

void main() { out_color = texture(image, uv) * tint; }
#endif
