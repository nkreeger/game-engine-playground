// The 3D world, in three passes:
//   1. shadow map: how far the sun can see
//   2. world:      everything, lit, in unlimited brightness
//   3. tone map:   squeezes that into the range of a screen

#include <metal_stdlib>
using namespace metal;

// ---- Shared by all world surfaces ----

struct Vertex {
  float3 position [[attribute(0)]];
  float3 normal [[attribute(1)]];
  float3 color [[attribute(2)]];
  float sway [[attribute(3)]];
  // These come from a second buffer and change per copy of the mesh, not per
  // corner. That is instancing: a forest in one draw call.
  float4 column0 [[attribute(4)]];
  float4 column1 [[attribute(5)]];
  float4 column2 [[attribute(6)]];
  float4 column3 [[attribute(7)]];
  float4 tint [[attribute(8)]];
};

struct ViewUniforms {
  float4x4 clip_from_world;
  float seconds;
};

struct Corner {
  float4 position [[position]];
  // "Centroid" samples these inside the triangle. A grass blade can cover part of
  // a pixel but miss its center, and values extrapolated to there go haywire.
  float3 world [[centroid_perspective]];
  float3 normal [[centroid_perspective]];
  float3 color [[centroid_perspective]];
  float opacity [[centroid_perspective]];
};

// Screen colors are stored with a curve that suits our eyes, but light only adds
// up correctly without it. So undo it on the way in, and redo it at the end.
float3 to_linear(float3 color) { return pow(color, 2.2); }

vertex Corner world_vertex(Vertex in [[stage_in]],
                           constant ViewUniforms& view [[buffer(0)]]) {
  const float4x4 world_from_model(in.column0, in.column1, in.column2,
                                  in.column3);
  float3 world = (world_from_model * float4(in.position, 1)).xyz;
  // Wind: two waves rolling across the land.
  const float wind = sin(view.seconds * 1.7 + world.x * 0.021 + world.z * 0.013) +
                     0.5 * sin(view.seconds * 4.1 + world.x * 0.09);
  world.x += wind * in.sway;

  Corner corner;
  corner.position = view.clip_from_world * float4(world, 1);
  corner.world = world;
  corner.normal = (world_from_model * float4(in.normal, 0)).xyz;
  corner.color = to_linear(in.color * in.tint.rgb);
  corner.opacity = in.sway;  // Only water uses it.
  return corner;
}

// ---- Pass 1 ----

// Only the depth buffer matters, so there is no color to compute.
fragment void shadow_fragment() {}

// ---- Pass 2 ----

struct Lamp {
  packed_float3 position;
  float radius;
  packed_float3 color;
  float unused;
};

// Matches FrameUniforms in scene3d.cc.
struct Frame {
  float4x4 shadow_from_world;
  packed_float3 eye;
  float seconds;
  packed_float3 sun;
  float haze;
  packed_float3 to_sun;
  int lamp_count;
  packed_float3 sky;
  float shadow_offset;
  packed_float3 bounce;
  float snow;
  packed_float3 horizon;
  float unused2;
  Lamp lamps[32];
};

// Matches MaterialUniforms in scene3d.cc.
struct Material {
  float grain;
  float grain_size;
  float shine;
  float glow;
  int two_sided;
  int catches_snow;
};

// Random but smooth: random values on a grid, blended in between.
float hash(float3 p) {
  p = fract(p * float3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yzx + 33.33);
  return fract((p.x + p.y) * p.z);
}
float noise(float3 p) {
  const float3 cell = floor(p);
  const float3 f = fract(p);
  const float3 t = f * f * (3 - 2 * f);
  const auto row = [&](float y, float z) {
    return mix(hash(cell + float3(0, y, z)), hash(cell + float3(1, y, z)), t.x);
  };
  return mix(mix(row(0, 0), row(1, 0), t.y), mix(row(0, 1), row(1, 1), t.y), t.z);
}

// 1 in sunlight, 0 in shadow. The shadow map stores how far the sun can see in
// each direction; anything further away than that is in the dark.
float sunlight(constant Frame& frame, float3 world, float3 normal,
               depth2d<float> shadow_map, sampler shadow_sampler) {
  // Start slightly off the surface, or rounding makes it shadow itself.
  const float4 p = frame.shadow_from_world * float4(world + normal * frame.shadow_offset, 1);
  const float2 uv = p.xy * float2(0.5, -0.5) + 0.5;
  if (any(uv < 0) || any(uv > 1)) return 1;
  // Average several nearby spots, which softens the edge.
  const float texel = 1.0 / shadow_map.get_width();
  float lit = 0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      lit += shadow_map.sample_compare(
          shadow_sampler, uv + float2(x, y) * texel * 1.3, p.z - 0.0008);
    }
  }
  return lit / 9;
}

float3 lamp_light(constant Frame& frame, float3 world, float3 normal) {
  float3 light = 0;
  for (int i = 0; i < frame.lamp_count; ++i) {
    constant Lamp& lamp = frame.lamps[i];
    const float3 to_lamp = float3(lamp.position) - world;
    const float distance = max(length(to_lamp), 0.001);
    const float fade = saturate(1 - distance / lamp.radius);
    const float facing = 0.4 + 0.6 * max(dot(normal, to_lamp / distance), 0.0);
    light += float3(lamp.color) * fade * fade * facing;
  }
  return light;
}

float3 add_haze(constant Frame& frame, float3 color, float distance) {
  return mix(float3(frame.horizon), color, exp(-distance * frame.haze));
}

fragment float4 solid_fragment(Corner pixel [[stage_in]],
                               constant Frame& frame [[buffer(0)]],
                               constant Material& material [[buffer(1)]],
                               depth2d<float> shadow_map [[texture(0)]],
                               sampler shadow_sampler [[sampler(0)]]) {
  const float3 to_eye = float3(frame.eye) - pixel.world;
  const float distance = length(to_eye);
  const float3 view = to_eye / distance;
  const float3 to_sun = frame.to_sun;
  float3 normal = normalize(pixel.normal);
  if (material.two_sided && dot(normal, view) < 0) normal = -normal;

  // Detail far smaller than the triangles.
  const float3 p = pixel.world / material.grain_size;
  const float speckle = noise(p) * 0.6 + noise(p * 3.1) * 0.4 - 0.5;
  float3 color = pixel.color * (1 + 2 * material.grain * speckle);

  // Snow settles on whatever faces up. On paths, the only ground that is more red than
  // green, it has been trodden down so that some dirt shows.
  if (material.catches_snow && frame.snow > 0) {
    const float trodden =
        smoothstep(0.1, 0.4, (pixel.color.r - pixel.color.g) / max(pixel.color.r, 0.001));
    const float patches = noise(pixel.world * 0.05);
    const float cover = smoothstep(0.25, 0.6, normal.y + 0.3 * speckle) *
                        (1 - trodden * (0.35 + 0.5 * patches));
    const float3 white = float3(0.47, 0.53, 0.64) * (0.85 + 0.3 * patches + 0.12 * speckle);
    color = mix(color, white, cover * frame.snow);
  }

  const float lit = sunlight(frame, pixel.world, normal, shadow_map,
                             shadow_sampler);
  const float3 sun = float3(frame.sun) * lit;
  float3 light = mix(float3(frame.bounce), float3(frame.sky),
                     normal.y * 0.5 + 0.5);
  light += sun * max(dot(normal, to_sun), 0.0);
  light += lamp_light(frame, pixel.world, normal);
  light += material.glow;

  // A mirror would show the sun where the halfway direction meets the normal.
  const float3 halfway = normalize(to_sun + view);
  const float3 shine =
      sun * material.shine * pow(max(dot(normal, halfway), 0.0), 40);
  return float4(add_haze(frame, color * light + shine, distance), 1);
}

fragment float4 water_fragment(Corner pixel [[stage_in]],
                               constant Frame& frame [[buffer(0)]],
                               depth2d<float> shadow_map [[texture(0)]],
                               sampler shadow_sampler [[sampler(0)]]) {
  const float3 to_eye = float3(frame.eye) - pixel.world;
  const float distance = length(to_eye);
  const float3 view = to_eye / distance;
  const float3 to_sun = frame.to_sun;

  // The surface is flat; only its normals ripple. The slope of moving noise.
  const auto height = [&](float2 at) {
    return noise(float3(at * 0.06, frame.seconds * 0.7)) +
           0.5 * noise(float3(at * 0.15 + 7, frame.seconds * 1.1));
  };
  const float2 at = pixel.world.xz;
  const float here = height(at);
  const float2 slope = float2(height(at + float2(1.5, 0)) - here,
                              height(at + float2(0, 1.5)) - here) *
                       (1 - 0.95 * frame.snow);
  const float3 normal = normalize(float3(-slope.x, 1, -slope.y));

  // Fresnel: water mirrors more the flatter you look at it.
  const float mirror = 0.03 + 0.97 * pow(1 - max(dot(normal, view), 0.0), 5);
  const float3 reflected = reflect(-view, normal);
  const float3 sky = mix(float3(frame.horizon), float3(frame.sky),
                         saturate(reflected.y));

  const float lit = sunlight(frame, pixel.world, float3(0, 1, 0), shadow_map,
                             shadow_sampler);
  const float3 sun = float3(frame.sun) * lit;
  const float3 light = float3(frame.sky) + sun * max(to_sun.y, 0.0) +
                       lamp_light(frame, pixel.world, normal);
  const float glint = pow(max(dot(reflected, to_sun), 0.0), 180);
  // In winter ponds are ice: still, pale, and streaked with white cracks.
  const float bend = noise(float3(at * 0.03, 5)) * 0.35;
  const float crack =
      1 - smoothstep(0.004, 0.018, abs(noise(float3(at * 0.035 + bend, 9)) - 0.5));
  const float frost = noise(float3(at * 0.02, 3)) * noise(float3(at * 0.11, 4));
  const float3 ice = mix(float3(0.22, 0.36, 0.45), float3(0.58, 0.66, 0.75),
                         saturate(0.6 * crack + 1.3 * frost));
  const float3 surface = mix(pixel.color, ice, frame.snow);
  const float3 color = surface * light + sky * mirror * 1.6 + sun * glint * 2;
  const float opacity = saturate(pixel.opacity + mirror + glint + 0.5 * frame.snow);
  return float4(add_haze(frame, color, distance), opacity);
}

// ---- Pass 3 ----

struct ScreenCorner {
  float4 position [[position]];
  float2 uv;
};

vertex ScreenCorner tonemap_vertex(uint id [[vertex_id]]) {
  ScreenCorner corner;
  corner.uv = float2((id << 1) & 2, id & 2);
  corner.position = float4(corner.uv.x * 2 - 1, 1 - corner.uv.y * 2, 0, 1);
  return corner;
}

// An S-shaped curve, borrowed from film: highlights fade towards white rather
// than being cut off. (An approximation of ACES by Krzysztof Narkowicz.)
float3 tonemap(float3 light) {
  const float3 x = light * 0.7;
  const float3 squeezed =
      saturate(x * (2.51 * x + 0.03) / (x * (2.43 * x + 0.59) + 0.14));
  return pow(squeezed, 1 / 2.2);
}

fragment float4 tonemap_fragment(ScreenCorner pixel [[stage_in]],
                                 texture2d<float> world [[texture(0)]],
                                 sampler world_sampler [[sampler(0)]]) {
  const float2 step = 1 / float2(world.get_width(), world.get_height());
  const auto at = [&](float x, float y) {
    return tonemap(world.sample(world_sampler, pixel.uv + float2(x, y) * step).rgb);
  };
  // Sharpen: push each pixel away from the average of its neighbors. Do less where
  // the contrast is high already, or edges would get a bright outline. (The idea of
  // AMD's "contrast adaptive sharpening".)
  const float3 here = at(0, 0);
  const float3 up = at(0, -1), down = at(0, 1), left = at(-1, 0), right = at(1, 0);
  const float3 low = min(here, min(min(up, down), min(left, right)));
  const float3 high = max(here, max(max(up, down), max(left, right)));
  const float3 room = saturate(min(low, 1 - high) / max(high, 0.001));
  const float3 weight = -0.16 * sqrt(room);
  const float3 sharp = (here + weight * (up + down + left + right)) / (1 + 4 * weight);
  return float4(saturate(sharp), 1);
}
