// lighting.metal, translated for Android. Keep the two in step. See batch.glsl
// for how this file is compiled.
#version 450

#ifdef light_vertex
layout(set = 1, binding = 0) uniform Light {
  vec2 view_size;
  vec2 center;
  vec3 color;
  float radius;
} light;
layout(location = 0) out vec2 out_offset;
layout(location = 1) out vec3 out_color;

void main() {
  const int id = gl_VertexIndex;
  out_offset = vec2(id % 2, id / 2) * 2 - 1;
  out_color = light.color;
  const vec2 fraction =
      (light.center + out_offset * light.radius) / light.view_size;
  gl_Position = vec4(fraction.x * 2 - 1, 1 - fraction.y * 2, 0, 1);
}
#endif

#ifdef light_fragment
layout(location = 0) in vec2 offset;
layout(location = 1) in vec3 color;
layout(location = 0) out vec4 out_color;

void main() {
  const float strength = 1 - smoothstep(0.0, 1.0, length(offset));
  out_color = vec4(color * strength, 1);
}
#endif

#ifdef combine_vertex
layout(location = 0) out vec2 out_uv;

void main() {
  out_uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
  gl_Position = vec4(out_uv.x * 2 - 1, 1 - out_uv.y * 2, 0, 1);
}
#endif

#ifdef combine_fragment
layout(location = 0) in vec2 uv;
layout(set = 2, binding = 0) uniform sampler2D scene;
layout(set = 2, binding = 1) uniform sampler2D lights;
layout(location = 0) out vec4 out_color;

void main() {
  out_color = vec4(texture(scene, uv).rgb * texture(lights, uv).rgb, 1);
}
#endif
