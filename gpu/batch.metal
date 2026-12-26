// The engine's 2D shaders. Same idea as sprite.metal, plus a tint per corner.
//
// The tint is what lets one pipeline draw everything: a solid rectangle is a
// plain white texture tinted to the right color, and text is white letters.

#include <metal_stdlib>
using namespace metal;

// Matches SpriteBatch::Vertex.
struct Vertex {
  float2 position [[attribute(0)]];
  float2 uv [[attribute(1)]];
  float4 tint [[attribute(2)]];
};

struct Uniforms {
  float2 view_size;
};

struct Corner {
  float4 position [[position]];
  float2 uv;
  float4 tint;
};

vertex Corner vertex_main(Vertex in [[stage_in]],
                          constant Uniforms& uniforms [[buffer(0)]]) {
  // From view units (0 to size, y down) to clip space (-1 to 1, y up).
  const float2 fraction = in.position / uniforms.view_size;

  Corner corner;
  corner.position = float4(fraction.x * 2 - 1, 1 - fraction.y * 2, 0, 1);
  corner.uv = in.uv;
  corner.tint = in.tint;
  return corner;
}

fragment float4 fragment_main(Corner pixel [[stage_in]],
                              texture2d<float> image [[texture(0)]],
                              sampler image_sampler [[sampler(0)]]) {
  return image.sample(image_sampler, pixel.uv) * pixel.tint;
}
