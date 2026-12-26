#include "gpu/sprite.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <vector>

#include "gpu/offscreen.h"

namespace gpu {
namespace {

constexpr Uint32 kScale = 10;  // Target pixels per view unit.
constexpr Uint32 kWidth = 32 * kScale;
constexpr Uint32 kHeight = 18 * kScale;

class SpriteTest : public testing::Test {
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

  void render(SpriteView view) {
    const auto scene = SpriteScene::create(device_, kOffscreenFormat);
    ASSERT_NE(scene, nullptr);
    pixels_ = render_offscreen(
        device_, kWidth, kHeight,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          scene->draw(commands, target, view);
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }

  // The color at a pixel of the hero's 16x16 art. The hero stands at (8, 1).
  Pixel hero(float column, float row) const {
    const auto x = static_cast<Uint32>((8 + column) * kScale);
    const auto y = static_cast<Uint32>((1 + row) * kScale);
    return pixels_.at(y * kWidth + x);
  }

  SDL_GPUDevice* device_ = nullptr;
  std::vector<Pixel> pixels_;
};

TEST_F(SpriteTest, DrawsTheImageTheRightWayUp) {
  render(SpriteView::kNormal);
  // The hero looks right: column 8 of row 4 is an eye, its mirror image isn't.
  EXPECT_LT(hero(8.5f, 4.5f).r, 60);
  EXPECT_GT(hero(7.5f, 4.5f).r, 200);
  const Pixel shirt = hero(7.5f, 8.5f);
  EXPECT_EQ(shirt.r, 214);
  EXPECT_EQ(shirt.g, 74);
  EXPECT_EQ(shirt.b, 64);
}

TEST_F(SpriteTest, BlendingLetsTheGrassShowThrough) {
  render(SpriteView::kNormal);
  EXPECT_GT(hero(0.5f, 0.5f).g, 100);
  render(SpriteView::kNoBlending);
  EXPECT_EQ(hero(0.5f, 0.5f).g, 0);
}

TEST_F(SpriteTest, LinearSamplingMixesNeighbors) {
  // Right on the line between the dark eye and the light skin.
  render(SpriteView::kSmooth);
  const Pixel edge = hero(9.0f, 4.5f);
  EXPECT_GT(edge.r, 90);
  EXPECT_LT(edge.r, 200);
}

TEST_F(SpriteTest, TextureCoordinatesSpanTheHerosCell) {
  render(SpriteView::kTextureCoordinates);
  const Pixel middle = hero(8, 8);  // Halfway through cell (0, 1) of 5x5.
  EXPECT_NEAR(middle.r, 255 * 0.5 / 5, 3);
  EXPECT_NEAR(middle.g, 255 * 1.5 / 7, 3);
}

}  // namespace
}  // namespace gpu
