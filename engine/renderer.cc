#include "engine/renderer.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "gpu/lighting.h"
#include "gpu/scene3d.h"
#include "gpu/sprite_batch.h"

namespace engine {
namespace {

constexpr int kGlyphSize = SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE;
constexpr int kFontColumns = 16;
constexpr int kFontDetail = 8;  // How many times larger we draw each letter.
constexpr int kCircleSize = 256;
constexpr char kFirstGlyph = ' ';
constexpr char kLastGlyph = '~';

// Uploads `image` and frees it. If that fails, says so and returns 0, which is
// the placeholder.
int add_and_free(gpu::SpriteBatch& batch, SDL_Surface* image, bool smooth = false) {
  const auto texture = image ? batch.add_texture(image, smooth) : std::nullopt;
  if (!texture) SDL_Log("Can't create a texture: %s", SDL_GetError());
  SDL_DestroySurface(image);
  return texture.value_or(0);
}

// A magenta and black checkerboard, ugly on purpose so that a missing image
// can't go unnoticed.
SDL_Surface* make_placeholder() {
  SDL_Surface* checker = SDL_CreateSurface(2, 2, SDL_PIXELFORMAT_RGBA32);
  if (!checker) return nullptr;
  for (int i = 0; i < 4; ++i) {
    const Uint8 level = (i == 0 || i == 3) ? 255 : 0;
    SDL_WriteSurfacePixel(checker, i % 2, i / 2, level, 0, level, 255);
  }
  return checker;
}

SDL_Surface* make_white() {
  SDL_Surface* white = SDL_CreateSurface(1, 1, SDL_PIXELFORMAT_RGBA32);
  if (white) SDL_WriteSurfacePixel(white, 0, 0, 255, 255, 255, 255);
  return white;
}

// White, with an edge that fades out over a pixel so that it looks round.
SDL_Surface* make_circle() {
  SDL_Surface* circle = SDL_CreateSurface(kCircleSize, kCircleSize,
                                          SDL_PIXELFORMAT_RGBA32);
  if (!circle) return nullptr;
  constexpr float kMiddle = kCircleSize / 2.0f;
  for (int y = 0; y < kCircleSize; ++y) {
    for (int x = 0; x < kCircleSize; ++x) {
      const float distance = std::hypot(static_cast<float>(x) + 0.5f - kMiddle,
                                        static_cast<float>(y) + 0.5f - kMiddle);
      const float cover = std::clamp(kMiddle - distance, 0.0f, 1.0f);
      SDL_WriteSurfacePixel(circle, x, y, 255, 255, 255,
                            static_cast<Uint8>(cover * 255));
    }
  }
  return circle;
}

// Turns the blocky letters into smooth, larger ones. Blur them, and then keep what
// is more than about half covered: that rounds off the steps in every diagonal.
SDL_Surface* smooth_letters(SDL_Surface* blocky) {
  SDL_Surface* sheet =
      SDL_CreateSurface(blocky->w * kFontDetail, blocky->h * kFontDetail,
                        SDL_PIXELFORMAT_RGBA32);
  if (!sheet) return nullptr;
  std::vector<float> filled(static_cast<std::size_t>(blocky->w * blocky->h));
  for (int y = 0; y < blocky->h; ++y) {
    for (int x = 0; x < blocky->w; ++x) {
      Uint8 r = 0, g = 0, b = 0, alpha = 0;
      SDL_ReadSurfacePixel(blocky, x, y, &r, &g, &b, &alpha);
      filled[static_cast<std::size_t>(y * blocky->w + x)] = alpha > 127 ? 1 : 0;
    }
  }
  for (int y = 0; y < sheet->h; ++y) {
    for (int x = 0; x < sheet->w; ++x) {
      const float at_x = (static_cast<float>(x) + 0.5f) / kFontDetail - 0.5f;
      const float at_y = (static_cast<float>(y) + 0.5f) / kFontDetail - 0.5f;
      const int column = x / kFontDetail;
      const int row = y / kFontDetail;
      float sum = 0;
      float total = 0;
      for (int j = row - 2; j <= row + 2; ++j) {
        for (int i = column - 2; i <= column + 2; ++i) {
          const float dx = static_cast<float>(i) - at_x;
          const float dy = static_cast<float>(j) - at_y;
          const float weight = std::exp(-(dx * dx + dy * dy) * 1.7f);
          total += weight;
          // Letters are neighbors on the sheet, but mustn't blur into each other.
          if (i < 0 || j < 0 || i / kGlyphSize != column / kGlyphSize ||
              j / kGlyphSize != row / kGlyphSize || j >= blocky->h) {
            continue;
          }
          sum += weight * filled[static_cast<std::size_t>(j * blocky->w + i)];
        }
      }
      const float cover = std::clamp((sum / total - 0.42f) * 5 + 0.5f, 0.0f, 1.0f);
      SDL_WriteSurfacePixel(sheet, x, y, 255, 255, 255,
                            static_cast<Uint8>(cover * 255));
    }
  }
  return sheet;
}

// A sheet with every printable ASCII character, white on transparent. SDL has a
// small font built in, so let its software renderer draw it into memory once.
SDL_Surface* make_font() {
  constexpr int kRows = (kLastGlyph - kFirstGlyph) / kFontColumns + 1;
  SDL_Surface* sheet =
      SDL_CreateSurface(kFontColumns * kGlyphSize, kRows * kGlyphSize,
                        SDL_PIXELFORMAT_RGBA32);
  SDL_Renderer* painter = sheet ? SDL_CreateSoftwareRenderer(sheet) : nullptr;
  if (!painter) {
    SDL_DestroySurface(sheet);
    return nullptr;
  }
  SDL_SetRenderDrawColor(painter, 255, 255, 255, 255);
  for (int i = 0; i <= kLastGlyph - kFirstGlyph; ++i) {
    const char text[] = {static_cast<char>(kFirstGlyph + i), '\0'};
    SDL_RenderDebugText(painter,
                        static_cast<float>(i % kFontColumns * kGlyphSize),
                        static_cast<float>(i / kFontColumns * kGlyphSize), text);
  }
  SDL_RenderPresent(painter);
  SDL_DestroyRenderer(painter);
  SDL_Surface* smooth = smooth_letters(sheet);
  SDL_DestroySurface(sheet);
  return smooth;
}

// The placeholder is tiny, so show all of it whatever part was asked for.
Rect visible_part(TextureId texture, const Rect& source) {
  constexpr Rect kWholePlaceholder{.x = 0, .y = 0, .w = 2, .h = 2};
  return texture == TextureId{} ? kWholePlaceholder : source;
}

gpu::LightColor to_light(Color color) {
  return {static_cast<float>(color.r) / 255, static_cast<float>(color.g) / 255,
          static_cast<float>(color.b) / 255};
}

}  // namespace

Renderer::Renderer(gpu::SpriteBatch& batch, gpu::Lighting& lighting,
                   gpu::Scene3D& scene, Vec2 view)
    : batch_(batch), lighting_(lighting), scene_(scene), view_(view),
      safe_area_{.x = 0, .y = 0, .w = view.x, .h = view.y} {
  add_and_free(batch_, make_placeholder());  // Comes first, so it is number 0.
  white_ = add_and_free(batch_, make_white());
  font_ = add_and_free(batch_, make_font(), /*smooth=*/true);
  circle_ = add_and_free(batch_, make_circle(), /*smooth=*/true);
}

TextureId Renderer::load_texture(const std::string& path) {
  if (const auto it = ids_by_path_.find(path); it != ids_by_path_.end()) {
    return it->second;
  }
  const auto texture = batch_.load_texture(path.c_str());
  if (!texture) {
    SDL_Log("Can't load texture %s: %s", path.c_str(), SDL_GetError());
  }
  const auto id = static_cast<TextureId>(texture.value_or(0));
  ids_by_path_[path] = id;
  return id;
}

void Renderer::clear(Color color) {
  fill_rect({.x = 0, .y = 0, .w = view_.x, .h = view_.y}, color);
}

void Renderer::fill_rect(const Rect& rect, Color color) {
  batch_.add(white_, {.x = 0, .y = 0, .w = 1, .h = 1}, rect, /*flip_x=*/false,
             {color.r, color.g, color.b, 255});
}

void Renderer::fill_circle(Vec2 center, float radius, Color color,
                           float opacity) {
  constexpr float kSize = kCircleSize;
  batch_.add(circle_, {.x = 0, .y = 0, .w = kSize, .h = kSize},
             {.x = center.x - radius,
              .y = center.y - radius,
              .w = radius * 2,
              .h = radius * 2},
             /*flip_x=*/false,
             {color.r, color.g, color.b, static_cast<Uint8>(opacity * 255)});
}

void Renderer::draw_sprite(TextureId texture, const Rect& source,
                           const Rect& dest, bool flip_x) {
  batch_.add(static_cast<int>(texture), visible_part(texture, source), dest,
             flip_x);
}

void Renderer::draw_text(const std::string& text, Vec2 top_center, float scale,
                         Color color) {
  constexpr int kCell = kGlyphSize * kFontDetail;
  // Text is just more sprites: one per letter, cut from the font sheet.
  const float size = static_cast<float>(kGlyphSize) * scale;
  float x = top_center.x - static_cast<float>(text.size()) * size / 2;
  for (const char letter : text) {
    const bool printable = letter >= kFirstGlyph && letter <= kLastGlyph;
    const int glyph = (printable ? letter : '?') - kFirstGlyph;
    // Stay half a pixel away from the edge, or smoothing mixes in the next letter.
    batch_.add(font_,
               {.x = static_cast<float>(glyph % kFontColumns * kCell) + 0.5f,
                .y = static_cast<float>(glyph / kFontColumns * kCell) + 0.5f,
                .w = static_cast<float>(kCell - 1),
                .h = static_cast<float>(kCell - 1)},
               {.x = x, .y = top_center.y, .w = size, .h = size},
               /*flip_x=*/false, {color.r, color.g, color.b, 255});
    x += size;
  }
}

void Renderer::set_ambient(Color ambient) {
  lighting_.set_ambient(to_light(ambient));
}

void Renderer::add_light(Vec2 center, float radius, Color color) {
  lighting_.add_light(center, radius, to_light(color));
}

void Renderer::begin_overlay() { batch_.begin_overlay(); }

void Renderer::begin_3d(const View3D& view) { scene_.begin(view); }

MeshId Renderer::load_mesh(const Mesh& mesh, const Material& material) {
  const auto number = scene_.add_mesh(mesh, material);
  if (!number) SDL_Log("Can't load a mesh: %s", SDL_GetError());
  return static_cast<MeshId>(number.value_or(-1));
}

void Renderer::draw_mesh(MeshId mesh, const Mat4& world_from_model, Vec3 tint) {
  if (static_cast<int>(mesh) < 0) return;
  scene_.draw(static_cast<int>(mesh), world_from_model, tint);
}

void Renderer::add_lamp(Vec3 position, float radius, Vec3 color) {
  scene_.add_lamp(position, radius, color);
}

}  // namespace engine
