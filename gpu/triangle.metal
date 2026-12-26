// The two programmable stages of the pipeline, in Metal's shader language (C++
// with extras). These run on the GPU. The file is compiled when the program
// starts, so after editing it just run again.

#include <metal_stdlib>
using namespace metal;

// What the vertex shader hands on for each corner.
struct Corner {
  // Required: tells the rasterizer where the corner is on screen. In these "clip
  // space" coordinates the screen spans -1 to 1 both ways, with y pointing UP.
  float4 position [[position]];
  // Anything else is up to us. The rasterizer blends it between the corners.
  float3 color;
};

// Stage 1: runs once per corner, so 3 times for our triangle.
vertex Corner vertex_main(uint id [[vertex_id]]) {
  const float2 positions[] = {{0.0, 0.7}, {-0.7, -0.7}, {0.7, -0.7}};
  const float3 colors[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

  Corner corner;
  corner.position = float4(positions[id], 0, 1);
  corner.color = colors[id];
  return corner;
}

// Between the stages, fixed hardware called the rasterizer finds every pixel
// whose center is inside the triangle.

// Stage 2: runs once per covered pixel, thousands of times and massively in
// parallel. `pixel` holds the blended values for this pixel; the result is the
// color to write (red, green, blue, opacity).
fragment float4 fragment_main(Corner pixel [[stage_in]]) {
  return float4(pixel.color, 1);
}
