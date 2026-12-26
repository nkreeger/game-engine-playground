#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <span>
#include <string_view>
#include <vector>

#include "engine/geometry.h"

namespace game {

inline constexpr float kTile = 48;  // The size of one map square in the world.

// One track. Each tile is a letter:
// T tree, ~ water, : path, * flowers, . grass
// On grass: r a rabbit starts here, s a squirrel starts here,
//           b a bread bag lies here, w wrapping paper starts here
struct Map {
  std::string_view name;
  std::span<const std::string_view> tiles;
  int start_column = 0;  // Where the dog starts.
  int start_row = 0;
  // Compared to the first track. On the larger ones litter comes from more
  // directions, and it would be too hard if it were just as fast.
  float litter_speed = 1;

  constexpr int columns() const { return static_cast<int>(tiles[0].size()); }
  constexpr int rows() const { return static_cast<int>(tiles.size()); }
  constexpr engine::Vec2 size() const {
    return {static_cast<float>(columns()) * kTile, static_cast<float>(rows()) * kTile};
  }
  constexpr char at(int column, int row) const {
    return tiles[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
  }
};

namespace tracks {

inline constexpr std::array<std::string_view, 18> kMeadow{
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "T...w......T..............T..b.T",
    "T..*.....r....*.....~~~~~......T",
    "T....T...w.........~~~~~~~..*..T",
    "T..s......::::::::.~~~~~~~.....T",
    "T.*.......:......:.~~~~~~....T.T",
    "T..b......:..T...:...~~........T",
    "TT..T.....:......:........*....T",
    "T.....r...:...*..::::::::::....T",
    "T..::::::::...............:..s.T",
    "T..:..w......r...T........:..T.T",
    "T..:..*...T.........b.*...:....T",
    "T..:........r.......s.....:....T",
    "T..:...~~~.......T........:.w*.T",
    "T..:::::::::::....b.T.....:....T",
    "T...*..~~~...:....r.......:....T",
    "T............::::::::::::::..b.T",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
};

inline constexpr std::array<std::string_view, 24> kPonds{
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "T.............w..................b.....T",
    "T.....r........*..s......*..T.T........T",
    "T..b.T..T.T.......T................**..T",
    "T...::::::::::::::::::::::::::::::::...T",
    "T.T.:...T..........:T.w.T..rT.*....:.T.T",
    "T...:.T...~~~~.....:..T*..~~~~..T..:...T",
    "T...:...~~~~~~~~...:*...~~~~~~~~...:...T",
    "T...:..~~~~~~~~~~..:..T~~~~~~~~~~.T:...T",
    "T.s.:..T~~~~~~~~.T.:....~~~~~~~~...:...T",
    "T...:.....~~~~.....:....T.~~~~*....:...T",
    "T..w:T........T....:....*..T.....T.:...T",
    "T...::::::::::::::::::::::::::::::::...T",
    "T...:..............:..T...T........:...T",
    "T.T.:....~~~~~~T...:...*..~~~~~...*:.T.T",
    "T...:T.~~~~~~~~~~..:.*.T.~~~~~~~.*.:*..T",
    "T...:..~~~~~~~~~~..:.T...~~~~~~~.T.:...T",
    "T...:T..~~~~~~~~sT.:.....T~~~~~....:.T.T",
    "T...:..T...........:..Tw....T.*....:.r.T",
    "T...::::::::::::::::::::::::::::::::...T",
    "T......T....T.....**.*T..............T.T",
    "T....T......b....T.wT......T..........bT",
    "T..r....................s..............T",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
};

inline constexpr std::array<std::string_view, 30> kDeepWoods{
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
    "T...................w................r...w.....T",
    "T.T................T...T.T...b.*.T......T......T",
    "T...T.........T.T....T.....T.........T.........T",
    "T..s..T*...T...b..T....T....*T...*.T..*T.T..*..T",
    "T...T::::::::::::::::::........T...............T",
    "T....:....T..T.T.*....:T..*...:::::::::::..T.T.T",
    "T.T..:.......*.s.T...T:....T.T....T...T.:......T",
    "T....:..T..~~~~~~~....:.T.......T.~~~...:...T.bT",
    "T...T:...*~~~~~~~~~...:..*....*..~~~~~..:....*.T",
    "T....:..T.~~~~~~~~~T.T:*.T.T.T...~~~~~..:T.....T",
    "T.T........~~~~~~~.*.*:T....s..T.~~~~~..:...T..T",
    "T...T.T........*..T...:..T.T.....T~~~.T.:*.....T",
    "T.............T.T.....:......T..*w.T*...:......T",
    "T.T..*..:::::::::::::::::::::::::::::::::T..T..T",
    "T...T..T:T.......*.........T..:.........:......T",
    "T.T.....:....wT.T..T....*...*.:..T...T..:......T",
    "T..*....:T....~~~......T~T...w:....~~...:.T..T.T",
    "T..T.T..:...T~~~~~....~~~~~...:.T.~~~~T.:......T",
    "T......T:...~~~~~~~...~~~~~...:..~~~~~~.:......T",
    "T.*.....:...~~~~~~~...~~~~~...:..~~~~~~.:T*.T..T",
    "T.T.....:...~~~~~~~..T~~~~~.T.:..~~~~~~.:..*...T",
    "T....T*T:....~~~~~......~.....:*.T~~~~T.:...s..T",
    "T.r.....:.T...T.*...wT......T.:....~~...:T.T.T.T",
    "T.T.....:..........T.....T....:...T....*::::...T",
    "T....T..:::::::::::::::::::::::..........T...T.T",
    "T.........*T......TsT.........T....T.T....*T...T",
    "T...T..........T......T.T...T...*.b..*.......T.T",
    "Tw..........b...................r..............T",
    "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
};

}  // namespace tracks

// In the order they are played. To add one, draw it above and list it here.
inline constexpr std::array<Map, 3> kTracks{{
    {.name = "The Meadow", .tiles = tracks::kMeadow, .start_column = 10, .start_row = 8},
    {.name = "The Ponds",
     .tiles = tracks::kPonds,
     .start_column = 19,
     .start_row = 12,
     .litter_speed = 0.75f},
    {.name = "The Deep Woods",
     .tiles = tracks::kDeepWoods,
     .start_column = 22,
     .start_row = 14,
     .litter_speed = 0.75f},
}};

// Every row must be as long as the first, with trees all the way around: much of
// the game relies on nothing ever leaving the map.
static_assert(std::ranges::all_of(kTracks, [](const Map& map) {
  for (int row = 0; row < map.rows(); ++row) {
    if (static_cast<int>(map.tiles[static_cast<std::size_t>(row)].size()) !=
        map.columns()) {
      return false;
    }
    for (int column = 0; column < map.columns(); ++column) {
      const bool edge = row == 0 || column == 0 || row == map.rows() - 1 ||
                        column == map.columns() - 1;
      if (edge && map.at(column, row) != 'T') return false;
    }
  }
  return true;
}));

constexpr bool is_solid(char tile) { return tile == 'T' || tile == '~'; }

constexpr engine::Rect tile_rect(int column, int row) {
  return {.x = static_cast<float>(column) * kTile,
          .y = static_cast<float>(row) * kTile,
          .w = kTile,
          .h = kTile};
}

struct Spot {
  int column = 0;
  int row = 0;
  bool operator==(const Spot&) const = default;
};

// In winter, these trees are snowmen instead. Everything in the way stays in the way,
// so a track plays the same in both seasons. They are near the start, to be noticed.
inline std::vector<Spot> snowman_spots(const Map& map) {
  std::vector<Spot> trees;
  for (int row = 1; row < map.rows() - 1; ++row) {
    for (int column = 1; column < map.columns() - 1; ++column) {
      if (map.at(column, row) == 'T') trees.push_back({column, row});
    }
  }
  std::ranges::sort(trees, {}, [&](const Spot& spot) {
    return std::hypot(static_cast<float>(spot.column - map.start_column),
                      static_cast<float>(spot.row - map.start_row));
  });
  std::vector<Spot> spots;
  for (const Spot& tree : trees) {
    const bool crowded = std::ranges::any_of(spots, [&](const Spot& other) {
      return std::abs(tree.column - other.column) + std::abs(tree.row - other.row) < 6;
    });
    if (!crowded) spots.push_back(tree);
    if (spots.size() == 3) break;
  }
  return spots;
}

// Whether trees or water would stop a walker standing at `position`.
//
// Only the feet collide. In a top-down view the head is "above" the ground, so
// it may overlap a tree standing behind.
inline bool is_blocked(const Map& map, engine::Vec2 position) {
  const engine::Rect feet{
      .x = position.x + 12, .y = position.y + 30, .w = 24, .h = 16};
  // Only the few tiles under the feet matter.
  const auto tile = [](float at, int count) {
    return std::clamp(static_cast<int>(std::floor(at / kTile)), 0, count - 1);
  };
  const int last_row = tile(feet.y + feet.h, map.rows());
  const int last_column = tile(feet.x + feet.w, map.columns());
  for (int row = tile(feet.y, map.rows()); row <= last_row; ++row) {
    for (int column = tile(feet.x, map.columns()); column <= last_column; ++column) {
      if (is_solid(map.at(column, row)) && overlaps(feet, tile_rect(column, row))) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace game
