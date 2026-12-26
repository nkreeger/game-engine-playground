#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "engine/matrix.h"
#include "engine/renderer.h"
#include "game/map.h"

namespace game {

struct Entity;

// How the meadow looks in 3D. It only reads the state of the game.
class Meadow3D {
 public:
  void load(engine::Renderer& renderer);

  // `track` is an index in kTracks. `entities` starts with the dog. See Game::render for `alpha`, and
  // Meadow::time_of_day.
  void render(engine::Renderer& renderer, std::size_t track,
              const std::vector<Entity>& entities, float time_of_day,
              bool winter, float alpha) const;

 private:
  struct Plant {
    engine::MeshId mesh{};
    engine::Mat4 place;
    engine::Vec3 tint;
    bool in_summer = true;
    bool in_winter = true;
  };
  // Everything on a track that doesn't move.
  struct Landscape {
    std::vector<engine::MeshId> ground;  // In blocks, so that we can skip some.
    std::vector<engine::MeshId> grass;
    engine::MeshId water{};
    engine::MeshId flowers{};
    std::vector<Plant> plants;
  };
  struct PlantMeshes {
    std::array<engine::MeshId, 4> trees{};
    std::array<engine::MeshId, 4> far_trees{};
    std::array<engine::MeshId, 2> bushes{};
    std::array<engine::MeshId, 3> snowmen{};
  };

  static std::vector<Plant> grow_plants(const Map& map, const PlantMeshes& meshes);

  void draw_dog(engine::Renderer& renderer, const Entity& dog,
                const engine::Mat4& place) const;
  void draw_critter(engine::Renderer& renderer, const Entity& critter,
                    const engine::Mat4& place) const;

  std::vector<Landscape> landscapes_;  // One for each track.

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
