#include <metal_stdlib>
using namespace metal;

// Matches Vertex in cube.cc.
struct Vertex {
  float3 position [[attribute(0)]];
  float3 normal [[attribute(1)]];  // Which way this face points.
};

// Matches CubeUniforms in cube.cc. Pushed once per cube.
struct Uniforms {
  float4x4 clip_from_model;   // All the way to the screen.
  float4x4 world_from_model;  // Only the cube's own movement.
  float4 color;
};

struct Corner {
  float4 position [[position]];
  float3 normal;
  float3 color;
};

vertex Corner vertex_main(Vertex in [[stage_in]],
                          constant Uniforms& uniforms [[buffer(0)]]) {
  Corner corner;
  // The GPU divides this by its w afterwards. That is the perspective.
  corner.position = uniforms.clip_from_model * float4(in.position, 1);
  // Normals turn along with the cube. w = 0: they're directions, not places.
  corner.normal = (uniforms.world_from_model * float4(in.normal, 0)).xyz;
  corner.color = uniforms.color.rgb;
  return corner;
}

fragment float4 fragment_lit(Corner pixel [[stage_in]]) {
  // Points at the light: above, to the right, and behind the viewer.
  const float3 to_light = normalize(float3(0.5, 0.8, -0.7));
  // 1 for a surface facing the light, 0 at a right angle, negative facing away.
  const float facing = dot(normalize(pixel.normal), to_light);
  const float ambient = 0.15;  // So the dark side isn't pitch black.
  return float4(pixel.color * (ambient + (1 - ambient) * max(facing, 0.0)), 1);
}

fragment float4 fragment_unlit(Corner pixel [[stage_in]]) {
  return float4(pixel.color, 1);
}

// The number the depth buffer compares: 0 is nearest, 1 is furthest. Most values
// crowd close to 1, so stretch the interesting range. Brighter is nearer.
fragment float4 fragment_depth(Corner pixel [[stage_in]]) {
  return float4(float3(saturate((0.95 - pixel.position.z) * 5)), 1);
}
