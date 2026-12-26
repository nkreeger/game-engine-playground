#include "gpu/scene3d.h"

#include <SDL3/SDL.h>
#include <gtest/gtest.h>

#include <memory>
#include <vector>

#include "gpu/offscreen.h"
#include "gpu/sprite_batch.h"

namespace gpu {
namespace {

using engine::Mat4;
using engine::Vec3;

constexpr Uint32 kSize = 60;
constexpr Vec3 kRed{0.8f, 0.05f, 0.05f};
constexpr Vec3 kBlue{0.05f, 0.05f, 0.8f};

// Straight ahead, in even light from everywhere.
constexpr engine::View3D kFront{
    .distance = 10, .to_sun = {0, 1, 0}, .sky = {1, 1, 1}, .bounce = {1, 1, 1}};
// From above, with only the sun shining straight down.
constexpr engine::View3D kAbove{
    .distance = 10, .tilt = 1.5f, .sun = {2, 2, 2}, .to_sun = {0, 1, 0}};

// A flat white square around the origin, 2 units wide. Tint gives it a color.
engine::Mesh square(Vec3 right, Vec3 up, Vec3 normal) {
  engine::Mesh mesh;
  for (const auto [x, y] : {std::pair{-1, -1}, {1, -1}, {-1, 1}, {1, 1}}) {
    const auto fx = static_cast<float>(x);
    const auto fy = static_cast<float>(y);
    mesh.vertices.push_back(
        {{right.x * fx + up.x * fy, right.y * fx + up.y * fy,
          right.z * fx + up.z * fy},
         normal,
         {1, 1, 1}});
  }
  mesh.indices = {0, 1, 2, 1, 3, 2};
  return mesh;
}

class Scene3DTest : public testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(SDL_Init(SDL_INIT_VIDEO)) << SDL_GetError();
    device_ = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, true, nullptr);
    ASSERT_NE(device_, nullptr) << SDL_GetError();
    batch_ = SpriteBatch::create(device_, kOffscreenFormat);
    scene_ = Scene3D::create(device_, kOffscreenFormat);
    ASSERT_TRUE(batch_ && scene_);
    wall_ = add(square({1, 0, 0}, {0, 1, 0}, {0, 0, -1}), {});
    floor_ = add(square({1, 0, 0}, {0, 0, 1}, {0, 1, 0}), {});
  }
  void TearDown() override {
    scene_.reset();
    batch_.reset();
    if (device_) SDL_DestroyGPUDevice(device_);
    SDL_Quit();
  }

  int add(const engine::Mesh& mesh, const engine::Material& material) {
    const auto id = scene_->add_mesh(mesh, material);
    EXPECT_TRUE(id) << SDL_GetError();
    return id.value_or(0);
  }
  void draw() {
    pixels_ = render_offscreen(
        device_, kSize, kSize,
        [&](SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target) {
          EXPECT_TRUE(scene_->flush(commands, *batch_, target, {kSize, kSize},
                                    {kSize, kSize}));
        });
    ASSERT_FALSE(pixels_.empty()) << SDL_GetError();
  }
  Pixel at(Uint32 x, Uint32 y) const { return pixels_.at(y * kSize + x); }

  SDL_GPUDevice* device_ = nullptr;
  std::unique_ptr<SpriteBatch> batch_;
  std::unique_ptr<Scene3D> scene_;
  std::vector<Pixel> pixels_;
  int wall_ = 0;
  int floor_ = 0;
};

TEST_F(Scene3DTest, NearerCoversFurtherInAnyOrder) {
  for (const bool near_first : {true, false}) {
    scene_->begin(kFront);
    const Mat4 near = engine::scaling(1);
    const Mat4 far = engine::translation(0, 0, 3) * engine::scaling(4);
    if (near_first) scene_->draw(wall_, near, kRed);
    scene_->draw(wall_, far, kBlue);
    if (!near_first) scene_->draw(wall_, near, kRed);
    draw();
    EXPECT_GT(at(30, 30).r, 150);
    EXPECT_LT(at(30, 30).b, 60);
    EXPECT_GT(at(15, 30).b, 150);
  }
}

TEST_F(Scene3DTest, ThingsCastShadowsUnlessToldOtherwise) {
  const int ghost = add(square({1, 0, 0}, {0, 0, 1}, {0, 1, 0}),
                        {.casts_shadow = false});
  // The sun comes from the left, so the shadow falls to the right.
  engine::View3D view = kAbove;
  view.to_sun = {-0.6f, 0.8f, 0};
  int lit = 0;
  for (const int blocker : {ghost, floor_}) {
    scene_->begin(view);
    scene_->draw(floor_, engine::scaling(4), {1, 1, 1});
    scene_->draw(blocker, engine::translation(-1.5f, 2, 0), {1, 1, 1});
    draw();
    if (blocker == ghost) lit = at(30, 30).r;
  }
  EXPECT_GT(lit, 150);
  EXPECT_LT(at(30, 30).r, 20);   // In the shadow.
  EXPECT_GT(at(50, 30).r, 150);  // Next to it.
}

TEST_F(Scene3DTest, LampsReachOnlyTheirRadius) {
  engine::View3D view = kAbove;
  view.sun = {};
  scene_->begin(view);
  scene_->draw(floor_, engine::scaling(4), {1, 1, 1});
  scene_->add_lamp({0, 1, 0}, 3, {2, 2, 2});
  draw();
  EXPECT_GT(at(30, 30).r, 120);
  EXPECT_EQ(at(3, 30).r, 0);
}

TEST_F(Scene3DTest, WaterLetsTheBottomShowThrough) {
  engine::Mesh surface = square({1, 0, 0}, {0, 0, 1}, {0, 1, 0});
  for (engine::MeshVertex& vertex : surface.vertices) vertex.sway = 0.4f;
  const int water = add(surface, {.surface = engine::Surface::kWater});
  scene_->begin(kAbove);
  scene_->draw(floor_, engine::scaling(4), kRed);
  scene_->draw(water, engine::translation(0, 0.5f, 0), kBlue);
  draw();
  EXPECT_GT(at(30, 30).r, 60);
  EXPECT_GT(at(30, 30).b, 60);
  EXPECT_LT(at(5, 30).b, 80);  // No water here.
}

TEST_F(Scene3DTest, VeryBrightLightDoesNotOverflow) {
  engine::View3D view = kFront;
  view.sky = view.bounce = {50, 50, 50};
  scene_->begin(view);
  scene_->draw(wall_, engine::scaling(4), {1, 1, 1});
  draw();
  EXPECT_GT(at(30, 30).r, 250);
}

TEST_F(Scene3DTest, FewerPixelsStillFillTheScreen) {
  const auto draw_wall = [&] {
    scene_->begin(kFront);
    scene_->draw(wall_, engine::scaling(3), kRed);
    draw();
  };
  draw_wall();
  const std::vector<Pixel> full = pixels_;
  scene_->set_max_pixels(kSize * kSize / 4);
  draw_wall();
  // The same picture, except for softer edges. The wall covers 9 to 51 both ways.
  const auto near_edge = [](Uint32 i) {
    return (i >= 5 && i <= 12) || (i >= 47 && i <= 54);
  };
  for (Uint32 y = 0; y < kSize; ++y) {
    for (Uint32 x = 0; x < kSize; ++x) {
      if (near_edge(x) || near_edge(y)) continue;
      ASSERT_NEAR(full[y * kSize + x].r, at(x, y).r, 2) << x << ", " << y;
    }
  }
  EXPECT_NE(full[30 * kSize + 9].r, at(9, 30).r);
  EXPECT_GT(at(30, 30).r, 100);
}

TEST_F(Scene3DTest, SkipsWhatIsOutOfView) {
  const auto triangles_at = [&](float x, float y, float z) {
    scene_->begin(kFront);
    scene_->draw(wall_, engine::translation(x, y, z), kRed);
    draw();
    return scene_->triangles();
  };
  EXPECT_EQ(triangles_at(0, 0, 0), 4);  // Two triangles, in both passes.
  EXPECT_EQ(triangles_at(100, 0, 0), 0);
  EXPECT_EQ(triangles_at(0, -100, 0), 0);
  EXPECT_EQ(triangles_at(0, 0, 200), 0);  // Too far away.
  // Out of sight above, but its shadow falls into view. Not so from below.
  EXPECT_EQ(triangles_at(0, 9, 0), 2);
  EXPECT_EQ(triangles_at(0, -9, 0), 0);
}

TEST_F(Scene3DTest, SpritesGoOnTopUnchanged) {
  SDL_Surface* image = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
  SDL_WriteSurfacePixel(image, 0, 0, 0, 0, 200, 255);
  const auto texture = batch_->add_texture(image);
  SDL_DestroySurface(image);
  ASSERT_TRUE(texture);

  scene_->begin(kFront);
  scene_->draw(wall_, engine::scaling(4), kRed);
  batch_->add(*texture, {.x = 0, .y = 0, .w = 1, .h = 1},
              {.x = 0, .y = 0, .w = 60, .h = 10});
  draw();
  EXPECT_EQ(at(30, 5).b, 200);
  EXPECT_GT(at(30, 30).r, 150);
  EXPECT_FALSE(scene_->active());
}

}  // namespace
}  // namespace gpu
