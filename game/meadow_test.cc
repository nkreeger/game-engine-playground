#include "game/meadow.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <deque>
#include <iostream>
#include <set>
#include <utility>
#include <vector>

namespace game {
namespace {

using engine::Input;
using engine::Key;
using engine::Vec2;

constexpr double kDt = 1.0 / 60;

auto count(const Meadow& meadow, Kind kind) {
  return std::ranges::count(meadow.entities(), kind, &Entity::kind);
}

Entity first(const Meadow& meadow, Kind kind) {
  return *std::ranges::find(meadow.entities(), kind, &Entity::kind);
}

float distance(Vec2 a, Vec2 b) { return std::hypot(a.x - b.x, a.y - b.y); }

TEST(MeadowTest, WalksOverOpenGround) {
  Meadow meadow;
  const float x = meadow.dog().position.x;
  Input input;
  input.on_key_down(Key::kRight);
  for (int i = 0; i < 30; ++i) meadow.update(input, kDt);
  EXPECT_NEAR(meadow.dog().position.x - x, 120, 0.1);  // 240 units/s for 0.5 s
}

TEST(MeadowTest, TreesBlockButYouSlideAlongThem) {
  // Next to the left border, holding left and down at once.
  Meadow meadow(0, Vec2{1 * kTile, 2 * kTile});
  Input input;
  input.on_key_down(Key::kLeft);
  input.on_key_down(Key::kDown);
  for (int i = 0; i < 60; ++i) meadow.update(input, kDt);
  EXPECT_GE(meadow.dog().position.x + 12, kTile);  // Feet not in the trees...
  EXPECT_GT(meadow.dog().position.y, 2 * kTile + 100);  // ...but still moving.
}

TEST(MeadowTest, CatchingARabbitLeavesAShortLivedSparkle) {
  Meadow meadow(0, first(Meadow(), Kind::kRabbit).position);
  const auto rabbits = count(meadow, Kind::kRabbit);
  meadow.update({}, kDt);
  EXPECT_EQ(meadow.caught(), 1);
  EXPECT_EQ(count(meadow, Kind::kRabbit), rabbits - 1);
  EXPECT_EQ(count(meadow, Kind::kSparkle), 1);

  for (int i = 0; i < 60; ++i) meadow.update({}, kDt);
  EXPECT_EQ(count(meadow, Kind::kSparkle), 0);
}

TEST(MeadowTest, NothingWandersIntoTreesOrWater) {
  Meadow meadow;
  const Vec2 start = first(meadow, Kind::kRabbit).position;
  const Vec2 bag = first(meadow, Kind::kBreadBag).position;
  float furthest = 0;
  for (int i = 0; i < 60 * 60; ++i) {
    meadow.update({}, kDt);
    for (const Entity& entity : meadow.entities()) {
      if (entity.kind == Kind::kSparkle) continue;
      ASSERT_FALSE(is_blocked(meadow.map(), entity.position));
    }
    furthest = std::max(
        furthest, distance(start, first(meadow, Kind::kRabbit).position));
  }
  EXPECT_GT(furthest, kTile);
  EXPECT_EQ(distance(bag, first(meadow, Kind::kBreadBag).position), 0);
}

TEST(MeadowTest, RabbitsRunFromTheDog) {
  const Vec2 rabbit = first(Meadow(), Kind::kRabbit).position;
  Meadow meadow(0, Vec2{rabbit.x + 60, rabbit.y});
  for (int i = 0; i < 30; ++i) meadow.update({}, kDt);
  EXPECT_GT(distance(first(meadow, Kind::kRabbit).position,
                     meadow.dog().position),
            90);
}

TEST(MeadowTest, ScaredSquirrelsClimbATreeAndComeDownOnceItIsSafe) {
  // Chase one towards the trees along the left edge of the map.
  const Vec2 squirrel = first(Meadow(), Kind::kSquirrel).position;
  Meadow meadow(0, Vec2{squirrel.x + 110, squirrel.y});
  Input chase;
  chase.on_key_down(Key::kLeft);
  bool climbed = false;
  for (int i = 0; i < 60 * 3 && !climbed; ++i) {
    meadow.update(chase, kDt);
    climbed = first(meadow, Kind::kSquirrel).up_tree_for > 0;
  }
  ASSERT_TRUE(climbed);

  // Walk far away, and it comes back down.
  Input input;
  input.on_key_down(Key::kRight);
  bool down = false;
  for (int i = 0; i < 60 * 20 && !down; ++i) {
    meadow.update(input, kDt);
    down = first(meadow, Kind::kSquirrel).up_tree_for <= 0;
  }
  EXPECT_TRUE(down);
}

bool is_litter(Kind kind) {
  return kind == Kind::kBreadBag || kind == Kind::kWrappingPaper;
}

TEST(MeadowTest, LitterWaitsForTheFirstMoveAndThenFindsTheDog) {
  Meadow meadow;
  for (int i = 0; i < 60 * 10; ++i) meadow.update({}, kDt);
  for (const Entity& entity : meadow.entities()) {
    if (is_litter(entity.kind)) {
      EXPECT_EQ(distance(entity.position, entity.home), 0);
    }
  }

  Input step;
  step.on_key_down(Key::kRight);
  meadow.update(step, kDt);
  int updates = 0;
  while (meadow.phase() == Meadow::Phase::kPlaying && updates < 60 * 90) {
    meadow.update({}, kDt);
    ++updates;
    for (const Entity& entity : meadow.entities()) {
      if (entity.kind == Kind::kSparkle) continue;
      ASSERT_FALSE(is_blocked(meadow.map(), entity.position));
    }
  }
  // A dog that just stands there is touched three times, with pauses in between.
  EXPECT_EQ(meadow.phase(), Meadow::Phase::kAtTheVet);
  EXPECT_GT(updates, 60 * 6);
}

TEST(MeadowTest, LitterHasDifferentSpeedsAllSlowerThanTheDog) {
  const Meadow meadow;
  std::set<float> speeds;
  float fastest_bag = 0;
  float slowest_paper = 1e9f;
  for (const Entity& entity : meadow.entities()) {
    if (!is_litter(entity.kind)) continue;
    speeds.insert(entity.chase_speed);
    EXPECT_LT(entity.chase_speed * 1.35f, 240);  // Even in a gust.
    if (entity.kind == Kind::kBreadBag) {
      fastest_bag = std::max(fastest_bag, entity.chase_speed);
    } else {
      slowest_paper = std::min(slowest_paper, entity.chase_speed);
    }
  }
  EXPECT_GE(speeds.size(), 5u);
  EXPECT_LT(fastest_bag, slowest_paper);
}

TEST(MeadowTest, ATouchSendsLitterHomeAndLeavesTheDogSafeForAWhile) {
  Meadow meadow(0, first(Meadow(), Kind::kBreadBag).position);
  meadow.update({}, kDt);
  EXPECT_EQ(meadow.tummy_aches(), 1);
  EXPECT_EQ(meadow.caught(), 0);
  // It is still right there, but can't touch again yet.
  for (int i = 0; i < 100; ++i) meadow.update({}, kDt);
  EXPECT_EQ(meadow.tummy_aches(), 1);
  for (int i = 0; i < 40; ++i) meadow.update({}, kDt);
  EXPECT_EQ(meadow.tummy_aches(), 2);
}

// Plays the game: walks to the nearest target, tile by tile around obstacles.
class Player {
 public:
  explicit Player(bool wants_litter, const Map& map = kTracks[0])
      : wants_litter_(wants_litter), columns_(map.columns()) {
    float nearest = 1e9f;
    const Vec2 center{map.size().x / 2, map.size().y / 2};
    for (int i = 0; i < columns_ * map.rows(); ++i) {
      solid_.push_back(is_blocked(map, corner(i)));
      if (!solid_.back() && distance(corner(i), center) < nearest) {
        nearest = distance(corner(i), center);
        middle_ = i;
      }
    }
  }

  void play(Meadow& meadow, int max_updates) {
    for (int i = 0; i < max_updates && meadow.phase() == Meadow::Phase::kPlaying;
         ++i) {
      Input input;
      steer(meadow, input);
      meadow.update(input, kDt);
    }
  }

 private:
  int tile_of(Vec2 position) const {
    return static_cast<int>((position.y + 38) / kTile) * columns_ +
           static_cast<int>((position.x + 24) / kTile);
  }

  void steer(const Meadow& meadow, Input& input) const {
    auto closed = solid_;
    // The step towards the dog's goal.
    std::vector<int> next(solid_.size(), -1);
    // Search outwards from all targets at once, until the dog is reached.
    std::deque<int> frontier;
    const int here = tile_of(meadow.dog().position);
    if (!wants_litter_) {
      // Something is about to touch us: forget the critters and get away from it.
      if (gap(meadow, meadow.dog().position) < 85) {
        int safest = here;
        for (const int step : {1, -1, columns_, -columns_}) {
          const int tile = here + step;
          if (!solid_[tile] &&
              gap(meadow, corner(tile)) > gap(meadow, corner(safest))) {
            safest = tile;
          }
        }
        return go(meadow.dog().position, corner(safest), input);
      }
      for (int tile = 0; tile < static_cast<int>(solid_.size()); ++tile) {
        if (tile != here && gap(meadow, corner(tile)) < 85) closed[tile] = true;
      }
    }
    for (const Entity& entity : meadow.entities()) {
      const bool litter = is_litter(entity.kind);
      const bool critter =
          entity.kind == Kind::kRabbit || entity.kind == Kind::kSquirrel;
      const int tile = tile_of(entity.position);
      if (entity.up_tree_for > 0 || !(wants_litter_ ? litter : critter) ||
          closed[tile]) {
        continue;
      }
      if (tile == here) return go(meadow.dog().position, entity.position, input);
      next[tile] = tile;
      frontier.push_back(tile);
    }
    // All up in trees? Back off to the middle, so that they dare to come down.
    if (frontier.empty()) {
      if (here == middle_) return;
      next[middle_] = middle_;
      frontier.push_back(middle_);
    }
    while (!frontier.empty() && next[here] < 0) {
      const int tile = frontier.front();
      frontier.pop_front();
      for (const int step : {1, -1, columns_, -columns_}) {
        const int neighbor = tile + step;
        if (closed[neighbor] || next[neighbor] >= 0) continue;
        next[neighbor] = tile;
        frontier.push_back(neighbor);
      }
    }
    if (next[here] >= 0) go(meadow.dog().position, corner(next[here]), input);
  }

  // How far the nearest litter is from a position.
  static float gap(const Meadow& meadow, Vec2 position) {
    float nearest = 1e9f;
    for (const Entity& entity : meadow.entities()) {
      if (is_litter(entity.kind)) {
        nearest = std::min(nearest, distance(entity.position, position));
      }
    }
    return nearest;
  }

  Vec2 corner(int tile) const {
    return {static_cast<float>(tile % columns_) * kTile,
            static_cast<float>(tile / columns_) * kTile};
  }
  static void go(Vec2 from, Vec2 to, Input& input) {
    if (to.x > from.x + 3) input.on_key_down(Key::kRight);
    if (to.x < from.x - 3) input.on_key_down(Key::kLeft);
    if (to.y > from.y + 3) input.on_key_down(Key::kDown);
    if (to.y < from.y - 3) input.on_key_down(Key::kUp);
  }

  bool wants_litter_;
  int columns_;
  int middle_ = 0;
  std::vector<bool> solid_;
};

// This player only thinks one step ahead, so it shouldn't always win. But if it
// rarely did, the game would be too hard.
class TrackTest : public testing::TestWithParam<std::size_t> {};

TEST_P(TrackTest, ACarefulDogOftenWins) {
  const Map& map = kTracks[GetParam()];
  int games = 0;
  int won = 0;
  int stuck = 0;
  // About 40 starting points on each track, however large it is.
  const int across = map.columns() / 8;
  const int down = map.rows() / 5;
  for (int row = 1; row < map.rows() - 1; row += down) {
    for (int column = 1; column < map.columns() - 1; column += across) {
      const Vec2 start{static_cast<float>(column) * kTile,
                       static_cast<float>(row) * kTile};
      if (is_blocked(map, start)) continue;
      Meadow meadow(GetParam(), start);
      Player(/*wants_litter=*/false, map).play(meadow, 60 * 60 * 5);
      ++games;
      if (meadow.phase() == Meadow::Phase::kPlaying) ++stuck;
      if (meadow.phase() == Meadow::Phase::kWon ||
          meadow.phase() == Meadow::Phase::kTrackDone) {
        ++won;
      }
    }
  }
  std::cout << map.name << ": won " << won << " of " << games << ", " << stuck
            << " unfinished\n";
  // Later tracks may be harder, but not hopeless.
  EXPECT_GT(won * (GetParam() == 0 ? 2 : 4), games);
  EXPECT_LT(won, games) << "too easy";
}

TEST_P(TrackTest, HasEightCrittersThatCanAllBeReached) {
  const Map& map = kTracks[GetParam()];
  const Meadow meadow(GetParam());
  EXPECT_EQ(count(meadow, Kind::kRabbit) + count(meadow, Kind::kSquirrel), 8);
  ASSERT_FALSE(is_blocked(map, meadow.dog().position));

  std::set<std::pair<int, int>> reached{{map.start_column, map.start_row}};
  std::deque<std::pair<int, int>> frontier(reached.begin(), reached.end());
  while (!frontier.empty()) {
    const auto [column, row] = frontier.front();
    frontier.pop_front();
    for (const auto& next : {std::pair{column + 1, row}, std::pair{column - 1, row},
                             std::pair{column, row + 1}, std::pair{column, row - 1}}) {
      if (is_solid(map.at(next.first, next.second))) continue;
      if (reached.insert(next).second) frontier.push_back(next);
    }
  }
  for (const Entity& entity : meadow.entities()) {
    EXPECT_TRUE(reached.contains({static_cast<int>(entity.position.x / kTile),
                                  static_cast<int>(entity.position.y / kTile)}));
  }
}

INSTANTIATE_TEST_SUITE_P(All, TrackTest, testing::Range<std::size_t>(0, kTracks.size()));

TEST(MeadowTest, EachTrackIsLargerWithMoreInTheWay) {
  const auto obstacles = [](std::size_t track) {
    int solid = 0;
    const Map& map = kTracks[track];
    for (int row = 1; row < map.rows() - 1; ++row) {
      for (int column = 1; column < map.columns() - 1; ++column) {
        if (is_solid(map.at(column, row))) ++solid;
      }
    }
    return solid;
  };
  for (std::size_t i = 1; i < kTracks.size(); ++i) {
    EXPECT_GT(kTracks[i].columns(), kTracks[i - 1].columns());
    EXPECT_GT(kTracks[i].rows(), kTracks[i - 1].rows());
    EXPECT_GT(obstacles(i), obstacles(i - 1));
    EXPECT_GE(Meadow(i).entities().size(), Meadow(i - 1).entities().size());
  }
}

// Plays a track until it is won, trying again after each trip to the vet.
void win(Meadow& meadow) {
  const std::size_t track = meadow.track();
  Input tap;
  tap.on_tap();
  for (int tries = 0; tries < 30; ++tries) {
    Player(/*wants_litter=*/false, meadow.map()).play(meadow, 60 * 60 * 5);
    if (meadow.phase() != Meadow::Phase::kAtTheVet) return;
    meadow.update(tap, kDt);
    ASSERT_EQ(meadow.track(), track) << "the vet doesn't cost you the track";
  }
}

TEST(MeadowTest, WinningLeadsThroughAllTracksAndBackToTheFirst) {
  Meadow meadow;
  Input tap;
  tap.on_tap();
  for (std::size_t track = 0; track < kTracks.size(); ++track) {
    ASSERT_EQ(meadow.track(), track);
    win(meadow);
    ASSERT_EQ(meadow.phase(), track + 1 < kTracks.size() ? Meadow::Phase::kTrackDone
                                                         : Meadow::Phase::kWon);
    EXPECT_EQ(meadow.caught(), 8);
    meadow.update(tap, kDt);
    EXPECT_EQ(meadow.phase(), Meadow::Phase::kPlaying);
    EXPECT_EQ(meadow.caught(), 0);
    EXPECT_EQ(meadow.tummy_aches(), 0);
  }
  EXPECT_EQ(meadow.track(), 0u);
}

TEST(MeadowTest, AGreedyDogEndsUpAtTheVetAndSpaceRestarts) {
  Meadow meadow;
  const auto entities = meadow.entities().size();
  Player(/*wants_litter=*/true).play(meadow, 60 * 60);
  ASSERT_EQ(meadow.phase(), Meadow::Phase::kAtTheVet);
  EXPECT_EQ(meadow.tummy_aches(), Meadow::kMaxTummyAches);

  Input input;
  input.on_key_down(Key::kRight);
  const Vec2 before = meadow.dog().position;
  meadow.update(input, kDt);
  EXPECT_EQ(distance(before, meadow.dog().position), 0);  // The game is over.

  input.on_key_down(Key::kSpace);
  meadow.update(input, kDt);
  EXPECT_EQ(meadow.phase(), Meadow::Phase::kPlaying);
  EXPECT_EQ(meadow.tummy_aches(), 0);
  EXPECT_EQ(meadow.caught(), 0);
  EXPECT_EQ(meadow.entities().size(), entities);
}

TEST(MeadowTest, TabSwitchesTheViewButNotTheWorld) {
  Meadow meadow;
  EXPECT_TRUE(meadow.is_3d());
  const auto entities = meadow.entities().size();
  Input input;
  input.on_key_down(Key::kTab);
  meadow.update(input, kDt);
  input.end_update();
  EXPECT_FALSE(meadow.is_3d());
  meadow.update(input, kDt);  // Still held, which mustn't switch it back.
  EXPECT_FALSE(meadow.is_3d());
  EXPECT_EQ(meadow.entities().size(), entities);
}

TEST(MeadowTest, DaysPassAndSpaceSpeedsThemUp) {
  Meadow meadow;
  EXPECT_EQ(meadow.time_of_day(), 0);
  Input input;
  for (int i = 0; i < 60; ++i) meadow.update(input, kDt);
  const float normal = meadow.time_of_day();
  EXPECT_NEAR(normal, 1 / Meadow::kDayLength, 1e-4);

  input.on_key_down(Key::kSpace);
  for (int i = 0; i < 60; ++i) meadow.update(input, kDt);
  EXPECT_NEAR(meadow.time_of_day() - normal, 10 / Meadow::kDayLength, 1e-3);
  for (int i = 0; i < 60 * 60; ++i) {
    meadow.update(input, kDt);
    ASSERT_GE(meadow.time_of_day(), 0);
    ASSERT_LT(meadow.time_of_day(), 1);  // Wraps around at noon.
  }
}

TEST(MeadowTest, DaylightChangesSmoothlyFromFullToDark) {
  EXPECT_EQ(Meadow::daylight(0).r, 255);
  EXPECT_EQ(Meadow::daylight(0).b, 255);
  EXPECT_LT(Meadow::daylight(0.5f).r, 60);
  constexpr int kSteps = 1000;
  for (int i = 0; i < kSteps; ++i) {
    const auto now = Meadow::daylight(static_cast<float>(i) / kSteps);
    const auto next =
        Meadow::daylight(static_cast<float>((i + 1) % kSteps) / kSteps);
    ASSERT_LE(std::abs(now.r - next.r), 4) << i;
    ASSERT_LE(std::abs(now.g - next.g), 4) << i;
    ASSERT_LE(std::abs(now.b - next.b), 4) << i;
  }
}

TEST(MeadowTest, TouchStickSetsDirectionAndPace) {
  Meadow run_there;
  Meadow stroll;
  Input full;
  full.set_stick({1, 0});
  Input half;
  half.set_stick({0.5f, 0});
  const float start = run_there.dog().position.x;
  for (int i = 0; i < 10; ++i) {
    run_there.update(full, 1.0 / 60);
    stroll.update(half, 1.0 / 60);
  }
  EXPECT_NEAR(run_there.dog().position.x - start, 40, 0.1f);
  EXPECT_NEAR(stroll.dog().position.x - start, 20, 0.1f);
}

TEST(MeadowTest, TapStartsAgainOnlyOnceTheGameIsOver) {
  Meadow meadow;
  Input tap;
  tap.on_tap();
  Player(/*wants_litter=*/true).play(meadow, 60);
  const Vec2 before = meadow.dog().position;
  meadow.update(tap, kDt);
  EXPECT_EQ(distance(before, meadow.dog().position), 0);  // Still where it was.

  Player(/*wants_litter=*/true).play(meadow, 60 * 60);
  ASSERT_EQ(meadow.phase(), Meadow::Phase::kAtTheVet);
  meadow.update(tap, kDt);
  EXPECT_EQ(meadow.phase(), Meadow::Phase::kPlaying);
}

Input tap_on(const engine::Rect& button) {
  Input input;
  input.on_tap({button.x + button.w / 2, button.y + button.h / 2});
  return input;
}

TEST(MeadowTest, MenuPausesAndSwitchesDayAndNight) {
  const auto menu = Meadow::menu_layout({960, 540}, {.w = 960, .h = 540});
  Meadow meadow;
  Input right;
  right.on_key_down(Key::kRight);
  meadow.update(right, kDt);
  meadow.update(tap_on(menu.open), kDt);
  ASSERT_TRUE(meadow.is_menu_open());

  const Vec2 before = meadow.dog().position;
  const float time = meadow.time_of_day();
  for (int i = 0; i < 60; ++i) meadow.update(right, kDt);
  EXPECT_EQ(distance(before, meadow.dog().position), 0);
  EXPECT_EQ(meadow.time_of_day(), time);

  meadow.update(tap_on(menu.day_or_night), kDt);
  EXPECT_FLOAT_EQ(meadow.time_of_day(), 0.5f);
  EXPECT_TRUE(meadow.is_menu_open());
  meadow.update(tap_on(menu.resume), kDt);
  EXPECT_FALSE(meadow.is_menu_open());
  for (int i = 0; i < 60; ++i) meadow.update(right, kDt);
  EXPECT_GT(distance(before, meadow.dog().position), 0);
  EXPECT_FLOAT_EQ(meadow.time_of_day(), 0.5f) << "night stays";

  meadow.update(tap_on(menu.open), kDt);
  meadow.update(tap_on(menu.day_or_night), kDt);
  EXPECT_FLOAT_EQ(meadow.time_of_day(), 0);
}

TEST(MeadowTest, WinterChangesTheLooksButNotTheGame) {
  const auto menu = Meadow::menu_layout({960, 540}, {.w = 960, .h = 540});
  Meadow summer;
  Meadow winter;
  EXPECT_FALSE(winter.is_winter());
  winter.update(tap_on(menu.open), kDt);
  winter.update(tap_on(menu.season), kDt);
  EXPECT_TRUE(winter.is_winter());
  EXPECT_TRUE(winter.is_menu_open());
  winter.update(tap_on(menu.resume), kDt);

  Player(/*wants_litter=*/false).play(summer, 60 * 20);
  Player(/*wants_litter=*/false).play(winter, 60 * 20);
  ASSERT_EQ(summer.entities().size(), winter.entities().size());
  for (std::size_t i = 0; i < summer.entities().size(); ++i) {
    EXPECT_EQ(distance(summer.entities()[i].position, winter.entities()[i].position), 0);
  }

  winter.update(tap_on(menu.open), kDt);
  winter.update(tap_on(menu.season), kDt);
  EXPECT_FALSE(winter.is_winter());
}

TEST_P(TrackTest, SnowmenStandWhereTreesAre) {
  const Map& map = kTracks[GetParam()];
  const auto spots = snowman_spots(map);
  EXPECT_EQ(spots.size(), 3u);
  for (const Spot& spot : spots) EXPECT_EQ(map.at(spot.column, spot.row), 'T');
}

TEST(MeadowTest, OnlyTheQuitButtonQuits) {
  const auto menu = Meadow::menu_layout({960, 540}, {.w = 960, .h = 540});
  Meadow meadow;
  meadow.update(tap_on(menu.quit), kDt);
  EXPECT_FALSE(meadow.wants_to_quit()) << "the menu isn't open";
  meadow.update(tap_on(menu.open), kDt);
  meadow.update(tap_on(menu.quit), kDt);
  EXPECT_TRUE(meadow.wants_to_quit());
}

}  // namespace
}  // namespace game
