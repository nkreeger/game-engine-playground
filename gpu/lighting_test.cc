#include "gpu/lighting.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "gpu/offscreen.h"
#include "gpu/sprite_batch.h"

namespace gpu {
namespace {

constexpr engine::Rect kOnePixel{.x = 0, .y = 0, .w = 1, .h = 1};
constexpr engine::Rect kEverywhere{.x = 0, .y = 0, .w = 80, .h = 80};

// Draws a plain white 80x80 world, so what we read back is the light itself.
class LightingTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
    batch_ = SpriteBatch::create(device_, kOffscreenFormat);
    lighting_ = Lighting::create(device_, kOffscreenFormat);
    ASSERT_TRUE(batch_ && lighting_);
    SDL_Surface* white = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
    SDL_WriteSurfacePixel(white, 0, 0, 255, 255, 255, 255);
    ASSERT_EQ(batch_->add_texture(white), 0);
    SDL_DestroySurface(white);
  }
  void TearDown() override {
    lighting_.reset();
    batch_.reset();
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  void draw(Uint32 width = 80, Uint32 height = 80) {
    width_ = width;
    pixels_ = render_offscreen(
        device_, width, height,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          EXPECT_TRUE(lighting_->flush(
              commands, *batch_, target,
              {static_cast<float>(width), static_cast<float>(height)},
              {80, 80}));
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }
  Pixel pixel(Uint32 x, Uint32 y) const { return pixels_.at(y * width_ + x); }

  SDL_GPUDevice* device_ = nullptr;
  std::unique_ptr<SpriteBatch> batch_;
  std::unique_ptr<Lighting> lighting_;
  std::vector<Pixel> pixels_;
  Uint32 width_ = 0;
};

TEST_F(LightingTest, WithoutAmbientNothingChanges) {
  batch_->add(0, kOnePixel, kEverywhere, false, {200, 100, 50, 255});
  lighting_->add_light({40, 40}, 20, {1, 0, 0});
  draw();
  EXPECT_EQ(pixel(40, 40).r, 200);
  EXPECT_EQ(pixel(40, 40).g, 100);
  EXPECT_EQ(pixel(40, 40).b, 50);
}

TEST_F(LightingTest, AmbientDarkensTheWorldButNotTheOverlay) {
  batch_->add(0, kOnePixel, kEverywhere);
  batch_->begin_overlay();
  batch_->add(0, kOnePixel, {.x = 0, .y = 0, .w = 80, .h = 10});
  lighting_->set_ambient({0.2f, 0.4f, 0.6f});
  draw();
  EXPECT_NEAR(pixel(40, 40).r, 51, 1);
  EXPECT_NEAR(pixel(40, 40).g, 102, 1);
  EXPECT_NEAR(pixel(40, 40).b, 153, 1);
  EXPECT_EQ(pixel(40, 5).r, 255);
}

TEST_F(LightingTest, LightsFadeOutTowardsTheirRadius) {
  batch_->add(0, kOnePixel, kEverywhere);
  lighting_->set_ambient({});
  lighting_->add_light({20, 60}, 20, {1, 1, 1});  // Off-center: y points down.
  draw();
  EXPECT_GT(pixel(20, 60).r, 230);
  EXPECT_NEAR(pixel(30, 60).r, 128, 15);  // Halfway out.
  EXPECT_EQ(pixel(20, 20).r, 0);
  EXPECT_EQ(pixel(60, 60).r, 0);
}

TEST_F(LightingTest, OverlappingLightsAddUp) {
  batch_->add(0, kOnePixel, kEverywhere);
  lighting_->set_ambient({});
  lighting_->add_light({40, 40}, 30, {0.4f, 0, 0});
  lighting_->add_light({40, 40}, 30, {0.4f, 0.4f, 0});
  draw();
  EXPECT_NEAR(pixel(40, 40).r, 204, 12);
  EXPECT_NEAR(pixel(40, 40).g, 102, 6);
}

TEST_F(LightingTest, EachFrameStartsAfreshAndFitsTheTarget) {
  batch_->add(0, kOnePixel, kEverywhere);
  lighting_->set_ambient({});
  lighting_->add_light({40, 40}, 30, {1, 1, 1});
  draw();

  // Wider than the view: 40 pixels of black bar on either side.
  batch_->add(0, kOnePixel, kEverywhere);
  lighting_->set_ambient({0.5f, 0.5f, 0.5f});
  draw(160, 80);
  EXPECT_EQ(pixel(39, 40).r, 0);
  EXPECT_NEAR(pixel(41, 40).r, 128, 1);
  EXPECT_NEAR(pixel(80, 40).r, 128, 1);  // The old light is gone.
  EXPECT_NEAR(pixel(118, 40).r, 128, 1);
  EXPECT_EQ(pixel(121, 40).r, 0);
}

}  // namespace
}  // namespace gpu
