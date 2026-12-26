#pragma once

namespace engine {

// x points right, y up, and z away from the viewer.
struct Vec3 {
  float x = 0;
  float y = 0;
  float z = 0;
};

// How to look at a 3D world, and the light that falls on all of it.
//
// Light colors aren't limited to 1: the sun is many times brighter than the sky.
// The renderer squeezes the result into what a screen can show at the very end.
struct View3D {
  Vec3 target;         // The camera looks at this point...
  float distance = 0;  // ...from this far away...
  float tilt = 0;      // ...and this far above level, in radians.
  float vertical_angle = 0.8f;  // How much it sees from top to bottom.

  Vec3 sun;      // Light from one direction. It casts shadows.
  Vec3 to_sun;   // That direction. Its length must be 1.
  Vec3 sky;      // Soft light from above.
  Vec3 bounce;   // Soft light from below, reflected by the ground.
  Vec3 horizon;  // What distant things fade into.
  float haze = 0;     // How fast they do, per unit of distance.
  float snow = 0;     // From 0 to 1. Where it settles is up to each Material.
  float seconds = 0;  // Drives wind and waves.
};

}  // namespace engine
