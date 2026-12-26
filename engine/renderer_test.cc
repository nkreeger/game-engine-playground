#include "engine/renderer.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "gpu/lighting.h"
#include "gpu/offscreen.h"
#include "gpu/scene3d.h"
#include "gpu/sprite_batch.h"

namespace engine {
namespace {

// Draws on the real GPU, but into a texture whose pixels we can inspect.
class RendererTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
    batch_ = gpu::SpriteBatch::create(device_, gpu::kOffscreenFormat);
    lighting_ = gpu::Lighting::create(device_, gpu::kOffscreenFormat);
    scene_ = gpu::Scene3D::create(device_, gpu::kOffscreenFormat);
    ASSERT_TRUE(batch_ && lighting_ && scene_);
    renderer_ = std::make_unique<Renderer>(*batch_, *lighting_, *scene_,
                                           Vec2{kWidth, kHeight});
  }
  void TearDown() override {
    renderer_.reset();
    scene_.reset();
    lighting_.reset();
    batch_.reset();
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  // Draws everything asked for so far.
  void finish_frame() {
    pixels_ = gpu::render_offscreen(
        device_, kWidth, kHeight,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          EXPECT_TRUE(lighting_->flush(commands, *batch_, target,
                                       {kWidth, kHeight}, {kWidth, kHeight}));
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }
  gpu::Pixel pixel(Uint32 x, Uint32 y) const {
    return pixels_.at(y * kWidth + x);
  }

  // Writes a 2x1 image: left pixel red, right pixel blue.
  std::string write_image() {
    const std::string path = testing::TempDir() + "/red_blue.png";
    SDL_Surface* image = SDL_CreateSurface(2, 1, SDL_PIXELFORMAT_RGBA32);
    SDL_WriteSurfacePixel(image, 0, 0, 255, 0, 0, 255);
    SDL_WriteSurfacePixel(image, 1, 0, 0, 0, 255, 255);
    EXPECT_TRUE(SDL_SavePNG(image, path.c_str())) << SDL_GetError();
    SDL_DestroySurface(image);
    return path;
  }

  static constexpr Uint32 kWidth = 20;
  static constexpr Uint32 kHeight = 10;

  SDL_GPUDevice* device_ = nullptr;
  std::unique_ptr<gpu::SpriteBatch> batch_;
  std::unique_ptr<gpu::Lighting> lighting_;
  std::unique_ptr<gpu::Scene3D> scene_;
  std::unique_ptr<Renderer> renderer_;
  std::vector<gpu::Pixel> pixels_;
};

constexpr Rect kWholeImage{.x = 0, .y = 0, .w = 2, .h = 1};
constexpr Rect kWholeScreen{.x = 0, .y = 0, .w = 20, .h = 10};

TEST_F(RendererTest, DrawsAndFlipsSprites) {
  const TextureId image = renderer_->load_texture(write_image());
  renderer_->clear({});
  renderer_->draw_sprite(image, kWholeImage, kWholeScreen);
  finish_frame();
  EXPECT_EQ(pixel(5, 5).r, 255);
  EXPECT_EQ(pixel(15, 5).b, 255);

  renderer_->draw_sprite(image, kWholeImage, kWholeScreen, /*flip_x=*/true);
  finish_frame();
  EXPECT_EQ(pixel(5, 5).b, 255);
  EXPECT_EQ(pixel(15, 5).r, 255);
}

TEST_F(RendererTest, SamePathIsLoadedOnce) {
  const std::string path = write_image();
  const TextureId first = renderer_->load_texture(path);
  EXPECT_NE(first, TextureId{});
  EXPECT_EQ(renderer_->load_texture(path), first);
}

TEST_F(RendererTest, MissingFileDrawsThePlaceholder) {
  const TextureId missing = renderer_->load_texture("no/such/file.png");
  EXPECT_EQ(missing, TextureId{});
  renderer_->clear({});
  renderer_->draw_sprite(missing, {.x = 64, .y = 64, .w = 16, .h = 16},
                        kWholeScreen);
  finish_frame();
  EXPECT_EQ(pixel(5, 2).r, 255);  // Magenta.
  EXPECT_EQ(pixel(5, 2).b, 255);
}

TEST_F(RendererTest, FillsRectanglesAndDrawsText) {
  renderer_->clear({.r = 10, .g = 20, .b = 30});
  renderer_->fill_rect({.x = 0, .y = 0, .w = 5, .h = 10}, {.r = 200});
  renderer_->draw_text("H", {14, 1}, 1, {.g = 250});  // Covers x 10 to 18.
  finish_frame();
  EXPECT_EQ(pixel(2, 5).r, 200);
  EXPECT_EQ(pixel(7, 5).r, 10);
  EXPECT_EQ(pixel(7, 5).b, 30);
  int text_pixels = 0;
  for (Uint32 y = 0; y < kHeight; ++y) {
    for (Uint32 x = 10; x < 18; ++x) text_pixels += pixel(x, y).g == 250;
  }
  EXPECT_GT(text_pixels, 10);
  EXPECT_LT(text_pixels, 50);
}

TEST_F(RendererTest, LightsTheWorldButNotTheOverlay) {
  renderer_->clear({.r = 200, .g = 200, .b = 200});
  renderer_->set_ambient({.r = 51, .g = 51, .b = 102});
  renderer_->begin_overlay();
  renderer_->fill_rect({.x = 0, .y = 0, .w = 5, .h = 10}, {.r = 200});
  finish_frame();
  EXPECT_NEAR(pixel(15, 5).r, 40, 1);
  EXPECT_NEAR(pixel(15, 5).b, 80, 1);
  EXPECT_EQ(pixel(2, 5).r, 200);
}

}  // namespace
}  // namespace engine
