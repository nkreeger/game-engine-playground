#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <string_view>

#include "engine/geometry.h"

namespace game {

// T tree, ~ water, : path, * flowers, . grass
// On grass: r a rabbit starts here, s a squirrel starts here,
//           b a bread bag lies here, w wrapping paper starts here
inline constexpr int kColumns = 32;
inline constexpr int kRows = 18;
inline constexpr std::array<std::string_view, kRows> kMap{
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
static_assert(std::ranges::all_of(
    kMap, [](std::string_view row) { return row.size() == kColumns; }));

inline constexpr float kTile = 48;  // The size of one map square in the world.
inline constexpr engine::Vec2 kWorld{kColumns * kTile, kRows * kTile};

constexpr char tile_at(int column, int row) {
  return kMap[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
}

constexpr engine::Rect tile_rect(int column, int row) {
  return {.x = static_cast<float>(column) * kTile,
          .y = static_cast<float>(row) * kTile,
          .w = kTile,
          .h = kTile};
}

}  // namespace game
