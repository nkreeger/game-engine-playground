#include "gpu/sprite_batch.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "gpu/offscreen.h"

namespace gpu {
namespace {

using engine::Rect;

constexpr Uint32 kSize = 160;
constexpr Rect kGrass{.x = 0, .y = 0, .w = 16, .h = 16};
constexpr Rect kHero{.x = 0, .y = 16, .w = 16, .h = 16};
constexpr Rect kEverywhere{.x = 0, .y = 0, .w = kSize, .h = kSize};

class SpriteBatchTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
    batch_ = SpriteBatch::create(device_, kOffscreenFormat);
    ASSERT_NE(batch_, nullptr);
    const auto sheet = batch_->load_texture("assets/sprites.png");
    ASSERT_TRUE(sheet.has_value()) << SDL_GetError();
    sheet_ = *sheet;
  }
  void TearDown() override {
    batch_.reset();
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  std::vector<Pixel> flush(DrawMode mode = DrawMode::kBatched) {
    bool ok = false;
    auto pixels = render_offscreen(
        device_, kSize, kSize,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          ok = batch_->flush(commands, target, {kSize, kSize}, view_, mode);
        });
    EXPECT_TRUE(ok);
    EXPECT_EQ(pixels.size(), kSize * kSize);
    pixels.resize(kSize * kSize);
    return pixels;
  }

  // The hero art's pixel at (column, row) when it is drawn over everything.
  static Pixel art(const std::vector<Pixel>& pixels, Uint32 column,
                   Uint32 row) {
    return pixels[(row * 10 + 5) * kSize + column * 10 + 5];
  }

  SDL_GPUDevice* device_ = nullptr;
  std::unique_ptr<SpriteBatch> batch_;
  int sheet_ = 0;
  engine::Vec2 view_{kSize, kSize};
};

TEST_F(SpriteBatchTest, FlipMirrorsTheSprite) {
  batch_->add(sheet_, kHero, kEverywhere);
  const auto normal = flush();
  batch_->add(sheet_, kHero, kEverywhere, /*flip_x=*/true);
  const auto flipped = flush();
  // Column 8 of row 4 is an eye. Mirrored, that lands on column 7.
  EXPECT_LT(art(normal, 8, 4).r, 60);
  EXPECT_GT(art(normal, 7, 4).r, 200);
  EXPECT_LT(art(flipped, 7, 4).r, 60);
  EXPECT_GT(art(flipped, 8, 4).r, 200);
}

TEST_F(SpriteBatchTest, BothModesDrawTheSamePicture) {
  std::vector<std::vector<Pixel>> pictures;
  for (const DrawMode mode : {DrawMode::kBatched, DrawMode::kOneByOne}) {
    batch_->add(sheet_, kGrass, kEverywhere);
    for (int i = 0; i < 50; ++i) {
      const auto offset = static_cast<float>(i);
      batch_->add(sheet_, kHero, {.x = offset * 2, .y = offset, .w = 48, .h = 48},
                  i % 2 == 0);
    }
    pictures.push_back(flush(mode));
  }
  EXPECT_TRUE(std::ranges::equal(
      pictures[0], pictures[1], [](const Pixel& a, const Pixel& b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
      }));
}

TEST_F(SpriteBatchTest, GrowsAndStartsEmptyEachFrame) {
  batch_->add(sheet_, kHero, kEverywhere);
  flush();
  // Far more than the initial room, with the hero last and so on top.
  for (int i = 0; i < 1000; ++i) batch_->add(sheet_, kGrass, kEverywhere);
  batch_->add(sheet_, kHero, kEverywhere);
  EXPECT_EQ(art(flush(), 7, 8).r, 214);  // The red shirt.

  EXPECT_EQ(art(flush(), 7, 8).r, 0);  // Nothing queued: just cleared.
}

TEST_F(SpriteBatchTest, NewDrawCallOnlyWhenTheTextureChanges) {
  const auto other = batch_->load_texture("assets/sprites.png");
  ASSERT_TRUE(other.has_value());
  for (const int texture : {sheet_, sheet_, *other, *other, *other, sheet_}) {
    batch_->add(texture, kGrass, kEverywhere);
  }
  flush();
  EXPECT_EQ(batch_->draw_calls(), 3);
}

TEST_F(SpriteBatchTest, TintMultipliesTheImage) {
  batch_->add(sheet_, kHero, kEverywhere, false, {0, 255, 255, 255});
  const Pixel shirt = art(flush(), 7, 8);
  EXPECT_EQ(shirt.r, 0);
  EXPECT_EQ(shirt.g, 74);
}

TEST_F(SpriteBatchTest, WideViewIsLetterboxed) {
  view_ = {kSize, kSize / 2};  // Twice as wide as high, on a square target.
  batch_->add(sheet_, kGrass, kEverywhere);  // Too tall for the view.
  const auto pixels = flush();
  EXPECT_EQ(pixels[10 * kSize + 80].g, 0);    // Bar above.
  EXPECT_GT(pixels[80 * kSize + 80].g, 100);  // Picture.
  EXPECT_EQ(pixels[150 * kSize + 80].g, 0);   // Bar below: nothing spills over.
}

}  // namespace
}  // namespace gpu
