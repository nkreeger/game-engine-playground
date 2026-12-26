// scene3d.metal, translated for Android. Keep the two in step: that file explains
// what everything does. See batch.glsl for how this one is compiled.
#version 450

#ifdef world_vertex
layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec3 color;
layout(location = 3) in float sway;
layout(location = 4) in vec4 column0;  // From here on: once per copy of the mesh.
layout(location = 5) in vec4 column1;
layout(location = 6) in vec4 column2;
layout(location = 7) in vec4 column3;
layout(location = 8) in vec4 tint;
layout(set = 1, binding = 0) uniform View {
  mat4 clip_from_world;
  float seconds;
} view;
layout(location = 0) centroid out vec3 out_world;
layout(location = 1) centroid out vec3 out_normal;
layout(location = 2) centroid out vec3 out_color;
layout(location = 3) centroid out float out_opacity;

void main() {
  const mat4 world_from_model = mat4(column0, column1, column2, column3);
  vec3 world = (world_from_model * vec4(position, 1)).xyz;
  const float wind = sin(view.seconds * 1.7 + world.x * 0.021 + world.z * 0.013) +
                     0.5 * sin(view.seconds * 4.1 + world.x * 0.09);
  world.x += wind * sway;

  gl_Position = view.clip_from_world * vec4(world, 1);
  out_world = world;
  out_normal = (world_from_model * vec4(normal, 0)).xyz;
  out_color = pow(color * tint.rgb, vec3(2.2));
  out_opacity = sway;
}
#endif

#ifdef shadow_fragment
void main() {}
#endif

#if defined(solid_fragment) || defined(water_fragment)
layout(location = 0) centroid in vec3 in_world;
layout(location = 1) centroid in vec3 in_normal;
layout(location = 2) centroid in vec3 in_color;
layout(location = 3) centroid in float in_opacity;
layout(location = 0) out vec4 out_color;

struct Lamp {
  vec3 position;
  float radius;
  vec3 color;
  float unused;
};
// Matches FrameUniforms in scene3d.cc. In a uniform block, a vec3 starts at a
// multiple of 16 bytes and a float may use the 4 bytes left after it.
layout(set = 3, binding = 0) uniform Frame {
  mat4 shadow_from_world;
  vec3 eye;
  float seconds;
  vec3 sun;
  float haze;
  vec3 to_sun;
  int lamp_count;
  vec3 sky;
  float shadow_offset;
  vec3 bounce;
  float snow;
  vec3 horizon;
  float unused2;
  Lamp lamps[32];
} frame;
layout(set = 2, binding = 0) uniform sampler2DShadow shadow_map;

float saturate(float x) { return clamp(x, 0.0, 1.0); }

float hash(vec3 p) {
  p = fract(p * vec3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yzx + 33.33);
  return fract((p.x + p.y) * p.z);
}
float noise_row(vec3 cell, float tx, float y, float z) {
  return mix(hash(cell + vec3(0, y, z)), hash(cell + vec3(1, y, z)), tx);
}
float noise(vec3 p) {
  const vec3 cell = floor(p);
  const vec3 f = fract(p);
  const vec3 t = f * f * (3 - 2 * f);
  return mix(mix(noise_row(cell, t.x, 0, 0), noise_row(cell, t.x, 1, 0), t.y),
             mix(noise_row(cell, t.x, 0, 1), noise_row(cell, t.x, 1, 1), t.y),
             t.z);
}

float sunlight(vec3 world, vec3 normal) {
  const vec4 p =
      frame.shadow_from_world * vec4(world + normal * frame.shadow_offset, 1);
  const vec2 uv = p.xy * vec2(0.5, -0.5) + 0.5;
  if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) return 1;
  const float texel = 1.0 / textureSize(shadow_map, 0).x;
  float lit = 0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      // textureLod, because after the `if` above the GPU can't pick a level by
      // itself. There is only one.
      lit += textureLod(shadow_map,
                        vec3(uv + vec2(x, y) * texel * 1.3, p.z - 0.0008), 0);
    }
  }
  return lit / 9;
}

vec3 lamp_light(vec3 world, vec3 normal) {
  vec3 light = vec3(0);
  for (int i = 0; i < frame.lamp_count; ++i) {
    const vec3 to_lamp = frame.lamps[i].position - world;
    const float distance = max(length(to_lamp), 0.001);
    const float fade = saturate(1 - distance / frame.lamps[i].radius);
    const float facing = 0.4 + 0.6 * max(dot(normal, to_lamp / distance), 0.0);
    light += frame.lamps[i].color * fade * fade * facing;
  }
  return light;
}

vec3 add_haze(vec3 color, float distance) {
  return mix(frame.horizon, color, exp(-distance * frame.haze));
}
#endif

#ifdef solid_fragment
layout(set = 3, binding = 1) uniform Material {
  float grain;
  float grain_size;
  float shine;
  float glow;
  int two_sided;
  int catches_snow;
} material;

void main() {
  const vec3 to_eye = frame.eye - in_world;
  const float distance = length(to_eye);
  const vec3 view = to_eye / distance;
  vec3 normal = normalize(in_normal);
  if (material.two_sided != 0 && dot(normal, view) < 0) normal = -normal;

  const vec3 p = in_world / material.grain_size;
  const float speckle = noise(p) * 0.6 + noise(p * 3.1) * 0.4 - 0.5;
  vec3 color = in_color * (1 + 2 * material.grain * speckle);

  if (material.catches_snow != 0 && frame.snow > 0) {
    const float trodden =
        smoothstep(0.1, 0.4, (in_color.r - in_color.g) / max(in_color.r, 0.001));
    const float patches = noise(in_world * 0.05);
    const float cover = smoothstep(0.25, 0.6, normal.y + 0.3 * speckle) *
                        (1 - trodden * (0.35 + 0.5 * patches));
    const vec3 white = vec3(0.47, 0.53, 0.64) * (0.85 + 0.3 * patches + 0.12 * speckle);
    color = mix(color, white, cover * frame.snow);
  }

  const vec3 sun = frame.sun * sunlight(in_world, normal);
  vec3 light = mix(frame.bounce, frame.sky, normal.y * 0.5 + 0.5);
  light += sun * max(dot(normal, frame.to_sun), 0.0);
  light += lamp_light(in_world, normal);
  light += material.glow;

  const vec3 halfway = normalize(frame.to_sun + view);
  const vec3 shine =
      sun * material.shine * pow(max(dot(normal, halfway), 0.0), 40);
  out_color = vec4(add_haze(color * light + shine, distance), 1);
}
#endif

#ifdef water_fragment
float height(vec2 at) {
  return noise(vec3(at * 0.06, frame.seconds * 0.7)) +
         0.5 * noise(vec3(at * 0.15 + 7, frame.seconds * 1.1));
}

void main() {
  const vec3 to_eye = frame.eye - in_world;
  const float distance = length(to_eye);
  const vec3 view = to_eye / distance;

  const vec2 at = in_world.xz;
  const float here = height(at);
  const vec2 slope = vec2(height(at + vec2(1.5, 0)) - here,
                          height(at + vec2(0, 1.5)) - here) *
                     (1 - 0.95 * frame.snow);
  const vec3 normal = normalize(vec3(-slope.x, 1, -slope.y));

  // saturate: pow() of anything below 0 is undefined, and rounding can get there.
  const float mirror = 0.03 + 0.97 * pow(1 - saturate(dot(normal, view)), 5);
  const vec3 reflected = reflect(-view, normal);
  const vec3 sky = mix(frame.horizon, frame.sky, saturate(reflected.y));

  const vec3 sun = frame.sun * sunlight(in_world, vec3(0, 1, 0));
  const vec3 light = frame.sky + sun * max(frame.to_sun.y, 0.0) +
                     lamp_light(in_world, normal);
  const float glint = pow(max(dot(reflected, frame.to_sun), 0.0), 180);
  const float bend = noise(vec3(at * 0.03, 5)) * 0.35;
  // 1 minus, because smoothstep is undefined when its edges are the wrong way round.
  const float crack =
      1 - smoothstep(0.004, 0.018, abs(noise(vec3(at * 0.035 + bend, 9)) - 0.5));
  const float frost = noise(vec3(at * 0.02, 3)) * noise(vec3(at * 0.11, 4));
  const vec3 ice = mix(vec3(0.22, 0.36, 0.45), vec3(0.58, 0.66, 0.75),
                         saturate(0.6 * crack + 1.3 * frost));
  const vec3 surface = mix(in_color, ice, frame.snow);
  const vec3 color = surface * light + sky * mirror * 1.6 + sun * glint * 2;
  const float opacity = saturate(in_opacity + mirror + glint + 0.5 * frame.snow);
  out_color = vec4(add_haze(color, distance), opacity);
}
#endif

#ifdef tonemap_vertex
layout(location = 0) out vec2 out_uv;

void main() {
  out_uv = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
  gl_Position = vec4(out_uv.x * 2 - 1, 1 - out_uv.y * 2, 0, 1);
}
#endif

#ifdef tonemap_fragment
layout(location = 0) in vec2 uv;
layout(set = 2, binding = 0) uniform sampler2D world;
layout(location = 0) out vec4 out_color;

vec3 at(float x, float y) {
  const vec2 size = vec2(textureSize(world, 0));
  const vec3 light = texture(world, uv + vec2(x, y) / size).rgb * 0.7;
  const vec3 squeezed =
      clamp(light * (2.51 * light + 0.03) / (light * (2.43 * light + 0.59) + 0.14),
            0.0, 1.0);
  return pow(squeezed, vec3(1 / 2.2));
}

void main() {
  const vec3 here = at(0, 0);
  const vec3 up = at(0, -1), down = at(0, 1), left = at(-1, 0), right = at(1, 0);
  const vec3 low = min(here, min(min(up, down), min(left, right)));
  const vec3 high = max(here, max(max(up, down), max(left, right)));
  const vec3 room = clamp(min(low, 1 - high) / max(high, 0.001), 0.0, 1.0);
  const vec3 weight = -0.16 * sqrt(room);
  const vec3 sharp =
      (here + weight * (up + down + left + right)) / (1 + 4 * weight);
  out_color = vec4(clamp(sharp, 0.0, 1.0), 1);
}
#endif
