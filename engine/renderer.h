#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "engine/geometry.h"
#include "engine/matrix.h"
#include "engine/mesh.h"
#include "engine/view3d.h"

// Forward-declared so games never see how drawing works.
namespace gpu {
class Lighting;
class Scene3D;
class SpriteBatch;
}

namespace engine {

struct Color {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
};

// A ticket for an image that the engine owns. Games hold these rather than
// pointers: they are cheap to copy, and a game can neither leak a texture nor
// free one that is still in use. The default value names the placeholder image.
enum class TextureId : int {};

// The engine's drawing vocabulary, and all that games see of the GPU. Calls only
// add to a batch; App draws the whole batch at the end of the frame.
class Renderer {
 public:
  // `view` is the size of the visible area to start with. `batch` must be new, and all three
  // must outlive us.
  Renderer(gpu::SpriteBatch& batch, gpu::Lighting& lighting,
           gpu::Scene3D& scene, Vec2 view);

  // Loads a PNG into GPU memory. Loading the same path again returns the same
  // id. If the file can't be read, logs why and returns the placeholder, so a
  // missing image is obvious on screen but doesn't stop the game.
  TextureId load_texture(const std::string& path);

  // Copies a mesh to GPU memory. If that fails, logs why and returns a mesh that
  // draws nothing.
  MeshId load_mesh(const Mesh& mesh, const Material& material);

  // How much of the world is visible, in the units that everything is drawn in.
  // It can change from one frame to the next, as when a phone is unfolded.
  Vec2 view() const { return view_; }
  // The part of the view that no camera hole or rounded corner cuts into. Keep
  // text inside it.
  const Rect& safe_area() const { return safe_area_; }
  // Called by the engine, before each frame.
  void set_view(Vec2 view, const Rect& safe_area) {
    view_ = view;
    safe_area_ = safe_area;
  }

  void clear(Color color);
  void fill_rect(const Rect& rect, Color color);
  // `opacity` goes from 0, invisible, to 1.
  void fill_circle(Vec2 center, float radius, Color color, float opacity);

  // Draws the `source` part of a texture (in its pixels), stretched to `dest`.
  void draw_sprite(TextureId texture, const Rect& source, const Rect& dest,
                   bool flip_x = false);

  // Draws one line of ASCII text, centered horizontally on `top_center`. Uses a
  // built-in 8x8 pixel font, enlarged `scale` times.
  void draw_text(const std::string& text, Vec2 top_center, float scale,
                 Color color);

  // Lighting is off unless a frame calls set_ambient(). Then every color is
  // multiplied by the light falling on it: `ambient`, which is everywhere, plus
  // any lights nearby. White is full light, black is none.
  void set_ambient(Color ambient);
  // A round glow that fades to nothing at `radius`.
  void add_light(Vec2 center, float radius, Color color);
  // Whatever is drawn after this, until the end of the frame, isn't lit.
  void begin_overlay();

  // Makes this a 3D frame. The calls above then draw flat on top of the 3D world,
  // so skip clear(), and light the world with these instead of the ones above.
  void begin_3d(const View3D& view);
  // Order doesn't matter: whatever is nearest is what you see. The mesh's own
  // colors are multiplied by `tint`.
  void draw_mesh(MeshId mesh, const Mat4& world_from_model,
                 Vec3 tint = {1, 1, 1});
  // Unlike in a flat frame, lamps can be brighter than white.
  void add_lamp(Vec3 position, float radius, Vec3 color);

 private:
  gpu::SpriteBatch& batch_;
  gpu::Lighting& lighting_;
  gpu::Scene3D& scene_;
  Vec2 view_;
  Rect safe_area_;
  int white_ = 0;  // Texture numbers in the batch.
  int font_ = 0;
  int circle_ = 0;
  std::unordered_map<std::string, TextureId> ids_by_path_;
};

}  // namespace engine
