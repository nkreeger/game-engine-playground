#include "gpu/triangle.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <vector>

#include "gpu/offscreen.h"

namespace gpu {
namespace {

constexpr Uint32 kSize = 64;

// Runs the real pipeline on the real GPU, then checks individual pixels.
class TriangleTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
  }
  void TearDown() override {
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  void render(Fill fill) {
    const auto triangle = Triangle::create(device_, kOffscreenFormat);
    ASSERT_NE(triangle, nullptr);
    pixels_ = render_offscreen(
        device_, kSize, kSize,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          triangle->draw(commands, target, fill);
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }

  Pixel at(Uint32 x, Uint32 y) const { return pixels_.at(y * kSize + x); }

  SDL_GPUDevice* device_ = nullptr;
  std::vector<Pixel> pixels_;
};

TEST_F(TriangleTest, BlendsCornerColorsAcrossTheTriangle) {
  render(Fill::kSolid);
  EXPECT_LT(at(2, 2).r, 40);  // Outside: background.

  const Pixel top = at(32, 14);
  EXPECT_GT(top.r, 180);
  const Pixel left = at(14, 52);
  EXPECT_GT(left.g, 180);
  const Pixel right = at(49, 52);
  EXPECT_GT(right.b, 180);

  // The middle is an even mix of all three corners.
  const Pixel middle = at(32, 39);
  EXPECT_NEAR(middle.r, 85, 8);
  EXPECT_NEAR(middle.g, 85, 8);
  EXPECT_NEAR(middle.b, 85, 8);
}

TEST_F(TriangleTest, WireframeLeavesTheInsideEmpty) {
  render(Fill::kWireframe);
  EXPECT_LT(at(32, 39).r, 40);
  bool found_line = false;
  for (const Pixel& pixel : pixels_) found_line |= pixel.g > 180;
  EXPECT_TRUE(found_line);
}

}  // namespace
}  // namespace gpu
