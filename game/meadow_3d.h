#pragma once

#include <array>
#include <vector>

#include "engine/matrix.h"
#include "engine/renderer.h"

namespace game {

struct Entity;

// How the meadow looks in 3D. It only reads the state of the game.
class Meadow3D {
 public:
  void load(engine::Renderer& renderer);

  // `entities` starts with the dog. See Game::render for `alpha`, and
  // Meadow::time_of_day.
  void render(engine::Renderer& renderer, const std::vector<Entity>& entities,
              float time_of_day, float alpha) const;

 private:
  struct Plant {
    engine::MeshId mesh{};
    engine::Mat4 place;
    engine::Vec3 tint;
  };

  void draw_dog(engine::Renderer& renderer, const Entity& dog,
                const engine::Mat4& place) const;
  void draw_critter(engine::Renderer& renderer, const Entity& critter,
                    const engine::Mat4& place) const;

  std::vector<engine::MeshId> ground_;  // In blocks, so that we can skip some.
  engine::MeshId water_{};
  std::vector<engine::MeshId> grass_;
  engine::MeshId flowers_{};
  std::vector<Plant> plants_;

  engine::MeshId dog_{};
  engine::MeshId front_leg_{};
  engine::MeshId hind_leg_{};
  engine::MeshId rabbit_{};
  engine::MeshId rabbit_leg_{};
  engine::MeshId squirrel_{};
  engine::MeshId squirrel_leg_{};
  engine::MeshId bread_bag_{};
  engine::MeshId wrapping_paper_{};
  engine::MeshId sparkle_{};
};

}  // namespace game
