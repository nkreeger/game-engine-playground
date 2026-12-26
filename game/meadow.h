#pragma once

#include <cstddef>
#include <optional>
#include <random>
#include <vector>

#include "engine/app.h"
#include "engine/geometry.h"
#include "game/map.h"
#include "game/meadow_3d.h"

namespace game {

enum class Kind {
  kDog,
  kRabbit,
  kSquirrel,
  kBreadBag,
  kWrappingPaper,
  kSparkle
};

// Anything in the world that isn't part of the map. One struct serves every
// kind, so they can all live in one list. The price: every entity carries every
// field, even the ones its kind never uses.
struct Entity {
  Kind kind{};
  engine::Vec2 position;  // World position of the sprite's top-left corner.
  engine::Vec2 previous;  // One update ago, for blending in render().
  float age = 0;          // Seconds since it appeared.
  bool alive = true;      // Cleared to have it removed after this update.

  // Everything that moves by itself.
  engine::Vec2 direction;
  float speed = 0;
  float walked = 0;  // Distance since last standing still; drives the legs.
  bool facing_left = false;
  float heading = 0;  // The same in 3D: 0 is right, a quarter turn is down the map.

  // Rabbits and squirrels: seconds until it picks a new direction. Litter: seconds
  // until it starts chasing.
  float decide_in = 0;

  // Litter only.
  engine::Vec2 home;      // Where it goes back to after touching the dog.
  float chase_speed = 0;  // Each piece has its own.

  // Squirrels only.
  float up_tree_for = 0;  // Seconds until it comes down; 0 when on the ground.
  int climbs_left = 2;    // Then it is too tired. Without this, one that lives
                          // near trees could never be caught.
};

// A dog chases rabbits and squirrels around a little world, larger than the
// screen, while bread bags and wrapping paper chase the dog. Catching them all leads
// to the next track, which is larger. It can be drawn from straight above or in 3D.
// The rules don't know or care which.
class Meadow : public engine::Game {
 public:
  static constexpr float kViewWidth = 960;
  static constexpr float kViewHeight = 540;
  // On screens with other proportions, up to this much is visible.
  static constexpr float kMaxViewWidth = 1344;
  static constexpr float kMaxViewHeight = 972;
  static constexpr float kTileSize = 48;  // 16-pixel art drawn at 3x.
  static constexpr float kDayLength = 60;  // Seconds from one noon to the next.
  static constexpr int kMaxTummyAches = 3;  // This many touches end the game.

  // kTrackDone leads to the next track, and kWon, after the last one, to the first.
  // kAtTheVet leads to another try at the same track.
  enum class Phase { kPlaying, kTrackDone, kWon, kAtTheVet };

  // `track` is an index in kTracks. Without `dog_start`, the map decides.
  explicit Meadow(std::size_t track = 0, std::optional<engine::Vec2> dog_start = {});

  void load(engine::Renderer& renderer) override;
  void update(const engine::Input& input, double dt) override;
  void render(engine::Renderer& renderer, double alpha) override;
  bool wants_to_quit() const override { return wants_to_quit_; }

  Phase phase() const { return phase_; }
  const std::vector<Entity>& entities() const { return entities_; }
  const Entity& dog() const { return entities_.front(); }
  std::size_t track() const { return track_; }
  const Map& map() const { return kTracks[track_]; }
  int caught() const { return caught_; }
  int tummy_aches() const { return tummy_aches_; }
  bool is_3d() const { return is_3d_; }

  // Where the menu's buttons are, for a given view and safe area.
  struct MenuLayout {
    engine::Rect open;  // Always on screen. The rest only while the menu is open.
    engine::Rect panel;
    engine::Rect resume;
    engine::Rect day_or_night;
    engine::Rect season;
    engine::Rect quit;
  };
  static MenuLayout menu_layout(engine::Vec2 view, const engine::Rect& safe);
  bool is_winter() const { return is_winter_; }
  bool is_menu_open() const { return is_menu_open_; }
  // How far into the day we are: 0 is noon, 0.5 is midnight, 1 is noon again.
  float time_of_day() const { return time_of_day_; }
  // The color of the light everywhere outdoors at that time.
  static engine::Color daylight(float time_of_day);

 private:
  void start_track(std::size_t track);
  void update_menu(engine::Vec2 tapped_at);
  void render_menu(engine::Renderer& renderer) const;
  bool is_night() const { return time_of_day_ > 0.32f && time_of_day_ < 0.74f; }
  void render_flat(engine::Renderer& renderer, float alpha) const;
  void render_snowfall(engine::Renderer& renderer) const;
  void render_status(engine::Renderer& renderer) const;
  void update_dog(Entity& dog, const engine::Input& input, float dt);
  void update_critter(Entity& critter, float dt);
  void update_litter(Entity& litter, float dt);
  void find_paths_to_dog();
  engine::Vec2 way_to_dog(const Entity& litter) const;
  void send_litter_home();
  void update_sparkle(Entity& sparkle, float dt);
  void wander(Entity& walker, float speed);

  std::size_t track_ = 0;
  std::optional<engine::Vec2> dog_start_;  // Only for the track we began with.
  Phase phase_ = Phase::kPlaying;
  // The dog is always first: it is added first and never removed.
  std::vector<Entity> entities_;
  // Entities created during an update, waiting to join the list. See update().
  std::vector<Entity> spawned_;

  int critters_ = 0;
  int caught_ = 0;
  int tummy_aches_ = 0;
  float safe_for_ = 0;  // Seconds until litter can touch the dog again.
  Kind touched_by_{};
  // For each map tile, the neighboring tile that is one step closer to the dog, or
  // -1. Shared by everything that chases it.
  std::vector<int> toward_dog_;
  int paths_lead_to_ = -1;  // The dog's tile when those were worked out.

  bool is_touch_ = false;  // Decides what the instructions say.
  bool has_run_ = false;   // Then they are no longer needed, and the chase is on.
  bool is_3d_ = true;  // Tab switches.
  float time_of_day_ = 0;
  bool is_time_fixed_ = false;  // Once the player has picked day or night.
  bool is_winter_ = false;      // Only changes how things look.
  bool is_menu_open_ = false;   // Everything stands still meanwhile.
  bool wants_to_quit_ = false;
  // Taps are checked against the buttons as last drawn.
  MenuLayout menu_ = menu_layout({kViewWidth, kViewHeight},
                                 {.x = 0, .y = 0, .w = kViewWidth, .h = kViewHeight});
  std::mt19937 rng_{42};  // Fixed seed: every run plays out the same way.
  engine::TextureId sprites_{};
  Meadow3D look_3d_;
};

}  // namespace game
