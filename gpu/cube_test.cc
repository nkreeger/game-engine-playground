#include "gpu/cube.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "gpu/offscreen.h"

namespace gpu {
namespace {

constexpr Uint32 kSize = 100;
constexpr OrbitCamera kLevel{.turn = 0, .tilt = 0, .distance = 7};

// When the small cube is exactly in front of the big one, or behind it.
constexpr float kInFront = 1.5707963f / 1.1f;
constexpr float kBehind = 4.7123890f / 1.1f;

class CubeTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
    scene_ = CubeScene::create(device_, kOffscreenFormat);
    ASSERT_NE(scene_, nullptr);
  }
  void TearDown() override {
    scene_.reset();
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  void render(float seconds, CubeView view, OrbitCamera camera = kLevel) {
    pixels_ = render_offscreen(
        device_, kSize, kSize,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          EXPECT_TRUE(scene_->draw(commands, target, kSize, kSize, seconds,
                                   camera, view));
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }
  Pixel at(Uint32 x, Uint32 y) const { return pixels_.at(y * kSize + x); }
  bool gold_in_middle() const { return at(50, 50).r > at(50, 50).b; }

  SDL_GPUDevice* device_ = nullptr;
  std::unique_ptr<CubeScene> scene_;
  std::vector<Pixel> pixels_;
};

TEST_F(CubeTest, DepthTestHidesWhatIsBehind) {
  render(kInFront, CubeView::kUnlit);
  EXPECT_TRUE(gold_in_middle());
  render(kBehind, CubeView::kUnlit);
  EXPECT_FALSE(gold_in_middle());

  // Without it, whatever is drawn last wins, however far away it is.
  render(kBehind, CubeView::kNoDepthTest);
  EXPECT_TRUE(gold_in_middle());
}

TEST_F(CubeTest, NearerThingsAreBrighterInTheDepthView) {
  render(kInFront, CubeView::kDepth);
  const int small_cube = at(50, 50).r;
  render(kBehind, CubeView::kDepth);
  EXPECT_GT(small_cube, at(50, 50).r + 20);
}

TEST_F(CubeTest, TopFacesTheLightMoreThanTheSides) {
  // Seen from above, the top is in the upper half and a side in the lower half.
  render(0, CubeView::kLit, {.turn = 0, .tilt = 0.7f, .distance = 7});
  const int top = at(50, 38).b;
  const int side = at(50, 66).b;
  EXPECT_GT(top, side + 10);
  EXPECT_GT(side, 60);
}

TEST_F(CubeTest, MovingAwayMakesTheCubeSmaller) {
  const auto covered = [&] {
    int count = 0;
    for (const Pixel& pixel : pixels_) count += pixel.b > 100;
    return count;
  };
  render(kBehind, CubeView::kUnlit);
  const int close = covered();
  render(kBehind, CubeView::kUnlit, {.turn = 0, .tilt = 0, .distance = 10});
  EXPECT_LT(covered(), close * 3 / 4);
  EXPECT_GT(covered(), 100);
}

}  // namespace
}  // namespace gpu
