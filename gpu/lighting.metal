// The two extra passes that light the scene. Neither uses a vertex buffer: the
// shapes are so simple that the vertex shader can work out its own corners.

#include <metal_stdlib>
using namespace metal;

// ---- The light map: one square per light, added together ----

// Matches LightUniforms in lighting.cc.
struct Light {
  float2 view_size;
  float2 center;
  packed_float3 color;
  float radius;
};

struct LightCorner {
  float4 position [[position]];
  float2 offset;  // From the light's center; 1 is `radius` away.
  float3 color;
};

vertex LightCorner light_vertex(uint id [[vertex_id]],
                                constant Light& light [[buffer(0)]]) {
  LightCorner corner;
  corner.offset = float2(id % 2, id / 2) * 2 - 1;
  corner.color = light.color;
  const float2 fraction =
      (light.center + corner.offset * light.radius) / light.view_size;
  corner.position = float4(fraction.x * 2 - 1, 1 - fraction.y * 2, 0, 1);
  return corner;
}

fragment float4 light_fragment(LightCorner pixel [[stage_in]]) {
  // Full strength at the center, fading smoothly to nothing at the radius. That
  // is what turns the square into a round glow.
  const float strength = 1 - smoothstep(0.0, 1.0, length(pixel.offset));
  return float4(pixel.color * strength, 1);
}

// ---- Combining: scene x light ----

struct ScreenCorner {
  float4 position [[position]];
  float2 uv;
};

// One triangle, twice the size of the screen, whose middle covers it exactly.
vertex ScreenCorner combine_vertex(uint id [[vertex_id]]) {
  ScreenCorner corner;
  corner.uv = float2((id << 1) & 2, id & 2);
  corner.position = float4(corner.uv.x * 2 - 1, 1 - corner.uv.y * 2, 0, 1);
  return corner;
}

fragment float4 combine_fragment(ScreenCorner pixel [[stage_in]],
                                 texture2d<float> scene [[texture(0)]],
                                 texture2d<float> lights [[texture(1)]],
                                 sampler scene_sampler [[sampler(0)]],
                                 sampler light_sampler [[sampler(1)]]) {
  const float3 color = scene.sample(scene_sampler, pixel.uv).rgb;
  const float3 light = lights.sample(light_sampler, pixel.uv).rgb;
  return float4(color * light, 1);
}
