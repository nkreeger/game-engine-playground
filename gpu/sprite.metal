// Draws images. Compare with triangle.metal: the corners now come from the CPU,
// and each pixel's color comes from a texture.

#include <metal_stdlib>
using namespace metal;

// One corner as laid out in our vertex buffer. The attribute numbers match the
// `location`s in sprite.cc.
struct Vertex {
  float2 position [[attribute(0)]];  // In view units, y down, like the engine.
  float2 uv [[attribute(1)]];        // Where in the texture: 0 to 1 each way.
};

// A uniform is a small value that is the same for every corner in a draw call.
struct Uniforms {
  float2 view_size;
};

struct Corner {
  float4 position [[position]];
  float2 uv;
};

vertex Corner vertex_main(Vertex in [[stage_in]],
                          constant Uniforms& uniforms [[buffer(0)]]) {
  // From view units (0 to size, y down) to clip space (-1 to 1, y up).
  const float2 fraction = in.position / uniforms.view_size;

  Corner corner;
  corner.position = float4(fraction.x * 2 - 1, 1 - fraction.y * 2, 0, 1);
  corner.uv = in.uv;
  return corner;
}

// The rasterizer blended uv between the corners, exactly as it blended colors in
// the triangle. So each pixel knows which spot of the image it shows. The
// sampler decides how to read a spot that falls between texture pixels.
fragment float4 fragment_main(Corner pixel [[stage_in]],
                              texture2d<float> image [[texture(0)]],
                              sampler image_sampler [[sampler(0)]]) {
  return image.sample(image_sampler, pixel.uv);
}

// Ignores the image and shows the coordinates: red is u, green is v.
fragment float4 fragment_show_uv(Corner pixel [[stage_in]]) {
  return float4(pixel.uv, 0, 1);
}
