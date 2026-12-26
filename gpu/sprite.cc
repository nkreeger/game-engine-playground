#include "gpu/sprite.h"

#include <array>
#include <cstddef>
#include <cstring>

#include "gpu/shader.h"

namespace gpu {
namespace {

constexpr const char* kShaderPath = "gpu/sprite.metal";
constexpr const char* kImagePath = "assets/sprites.png";
// Its images are 16x16 pixels each. If this changes, upload() will say so.
constexpr int kSheetColumns = 5;
constexpr int kSheetRows = 7;

// One corner of a triangle. The GPU just sees bytes; create_pipelines() below
// describes this layout to it.
struct Vertex {
  float x, y;  // Position in view units.
  float u, v;  // Position in the texture, 0 to 1.
};

using Quad = std::array<Vertex, 6>;

// GPUs draw triangles, so a rectangle is two of them sharing a diagonal:
//
//   a---b
//   | / |     a b c, then b d c
//   c---d
//
// `column` and `row` pick a 16x16 cell of the sheet, which is 5 by 5 cells.
Quad make_quad(float x, float y, int column, int row) {
  constexpr float kSize = 16;
  const float u0 = static_cast<float>(column) / kSheetColumns;
  const float v0 = static_cast<float>(row) / kSheetRows;
  const float u1 = static_cast<float>(column + 1) / kSheetColumns;
  const float v1 = static_cast<float>(row + 1) / kSheetRows;
  const Vertex a{x, y, u0, v0};
  const Vertex b{x + kSize, y, u1, v0};
  const Vertex c{x, y + kSize, u0, v1};
  const Vertex d{x + kSize, y + kSize, u1, v1};
  return {a, b, c, b, d, c};
}

// Drawn in this order, so the hero comes last and lands on top.
const std::array<Quad, 5> kQuads{
    make_quad(0, 0, 0, 0),    // Grass, four tiles of it.
    make_quad(16, 0, 0, 0),   //
    make_quad(0, 16, 0, 0),   //
    make_quad(16, 16, 0, 0),  //
    make_quad(8, 1, 0, 1),    // Hero.
};
constexpr Uint32 kVertexCount = 5 * 6;

SDL_GPUGraphicsPipeline* create_pipeline(SDL_GPUDevice* device,
                                         SDL_GPUShader* vertex_shader,
                                         SDL_GPUShader* fragment_shader,
                                         SDL_GPUTextureFormat target_format,
                                         bool blend) {
  if (!vertex_shader || !fragment_shader) return nullptr;

  // How to cut the vertex buffer into corners, and each corner into the inputs
  // of the vertex shader.
  SDL_GPUVertexBufferDescription buffer{};
  buffer.slot = 0;
  buffer.pitch = sizeof(Vertex);  // Bytes from one corner to the next.
  buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  std::array<SDL_GPUVertexAttribute, 2> attributes{};
  attributes[0].location = 0;
  attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
  attributes[0].offset = offsetof(Vertex, x);
  attributes[1].location = 1;
  attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
  attributes[1].offset = offsetof(Vertex, u);

  // Blending mixes the new color with what is already in the target:
  //   result = new * alpha + old * (1 - alpha)
  // Fully transparent pixels therefore leave the target as it was.
  SDL_GPUColorTargetDescription target{};
  target.format = target_format;
  target.blend_state.enable_blend = blend;
  target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
  target.blend_state.dst_color_blendfactor =
      SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
  target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  target.blend_state.dst_alpha_blendfactor =
      SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
  target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = vertex_shader;
  info.fragment_shader = fragment_shader;
  info.vertex_input_state.vertex_buffer_descriptions = &buffer;
  info.vertex_input_state.num_vertex_buffers = 1;
  info.vertex_input_state.vertex_attributes = attributes.data();
  info.vertex_input_state.num_vertex_attributes = attributes.size();
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.target_info.color_target_descriptions = &target;
  info.target_info.num_color_targets = 1;
  return SDL_CreateGPUGraphicsPipeline(device, &info);
}

SDL_GPUSampler* create_sampler(SDL_GPUDevice* device, SDL_GPUFilter filter) {
  SDL_GPUSamplerCreateInfo info{};
  info.min_filter = filter;
  info.mag_filter = filter;
  info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  return SDL_CreateGPUSampler(device, &info);
}

}  // namespace

std::unique_ptr<SpriteScene> SpriteScene::create(
    SDL_GPUDevice* device, SDL_GPUTextureFormat target_format) {
  std::unique_ptr<SpriteScene> scene(new SpriteScene(device));
  if (!scene->create_pipelines(target_format) || !scene->create_samplers() ||
      !scene->upload()) {
    SDL_Log("Can't create the sprite scene: %s", SDL_GetError());
    return nullptr;
  }
  return scene;
}

SpriteScene::~SpriteScene() {
  for (auto* pipeline : {blended_, unblended_, show_uv_}) {
    if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
  }
  for (auto* sampler : {nearest_, linear_}) {
    if (sampler) SDL_ReleaseGPUSampler(device_, sampler);
  }
  if (texture_) SDL_ReleaseGPUTexture(device_, texture_);
  if (vertices_) SDL_ReleaseGPUBuffer(device_, vertices_);
}

bool SpriteScene::create_pipelines(SDL_GPUTextureFormat target_format) {
  SDL_GPUShader* vertex_shader =
      load_shader(device_, {.path = kShaderPath,
                            .entrypoint = "vertex_main",
                            .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                            .uniform_buffers = 1});
  SDL_GPUShader* textured =
      load_shader(device_, {.path = kShaderPath,
                            .entrypoint = "fragment_main",
                            .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
                            .textures = 1});
  SDL_GPUShader* show_uv =
      load_shader(device_, {.path = kShaderPath,
                            .entrypoint = "fragment_show_uv",
                            .stage = SDL_GPU_SHADERSTAGE_FRAGMENT});

  blended_ =
      create_pipeline(device_, vertex_shader, textured, target_format, true);
  unblended_ =
      create_pipeline(device_, vertex_shader, textured, target_format, false);
  show_uv_ =
      create_pipeline(device_, vertex_shader, show_uv, target_format, false);

  for (auto* shader : {vertex_shader, textured, show_uv}) {
    if (shader) SDL_ReleaseGPUShader(device_, shader);
  }
  return blended_ && unblended_ && show_uv_;
}

bool SpriteScene::create_samplers() {
  // Nearest takes the closest texture pixel; linear averages the closest four.
  nearest_ = create_sampler(device_, SDL_GPU_FILTER_NEAREST);
  linear_ = create_sampler(device_, SDL_GPU_FILTER_LINEAR);
  return nearest_ && linear_;
}

// Copies the image and the corners into GPU memory. The CPU can't write there
// directly, so data goes through a transfer buffer that both can reach:
//
//   our memory --memcpy--> transfer buffer --copy pass--> GPU texture / buffer
bool SpriteScene::upload() {
  // PNGs come in several pixel layouts; convert to the one the texture uses.
  SDL_Surface* loaded = SDL_LoadPNG(kImagePath);
  if (!loaded) return false;
  SDL_Surface* image = SDL_ConvertSurface(loaded, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(loaded);
  if (!image) return false;
  if (image->w != kSheetColumns * 16 || image->h != kSheetRows * 16) {
    SDL_SetError("%s is %d x %d pixels, which isn't what sprite.cc expects",
                 kImagePath, image->w, image->h);
    SDL_DestroySurface(image);
    return false;
  }
  const auto width = static_cast<Uint32>(image->w);
  const auto height = static_cast<Uint32>(image->h);
  const auto image_bytes = static_cast<Uint32>(image->pitch) * height;

  SDL_GPUTextureCreateInfo texture_info{};
  texture_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  texture_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  texture_info.width = width;
  texture_info.height = height;
  texture_info.layer_count_or_depth = 1;
  texture_info.num_levels = 1;
  texture_ = SDL_CreateGPUTexture(device_, &texture_info);

  SDL_GPUBufferCreateInfo buffer_info{};
  buffer_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  buffer_info.size = sizeof(kQuads);
  vertices_ = SDL_CreateGPUBuffer(device_, &buffer_info);

  // One transfer buffer for both: the image first, then the corners.
  SDL_GPUTransferBufferCreateInfo transfer_info{};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = image_bytes + sizeof(kQuads);
  SDL_GPUTransferBuffer* transfer =
      SDL_CreateGPUTransferBuffer(device_, &transfer_info);

  bool ok = false;
  if (texture_ && vertices_ && transfer) {
    if (auto* memory = static_cast<std::byte*>(
            SDL_MapGPUTransferBuffer(device_, transfer, /*cycle=*/false))) {
      std::memcpy(memory, image->pixels, image_bytes);
      std::memcpy(memory + image_bytes, kQuads.data(), sizeof(kQuads));
      SDL_UnmapGPUTransferBuffer(device_, transfer);

      SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_);
      SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);

      SDL_GPUTextureTransferInfo image_from{};
      image_from.transfer_buffer = transfer;
      image_from.pixels_per_row = static_cast<Uint32>(image->pitch) / 4;
      SDL_GPUTextureRegion image_to{};
      image_to.texture = texture_;
      image_to.w = width;
      image_to.h = height;
      image_to.d = 1;
      SDL_UploadToGPUTexture(copy, &image_from, &image_to, false);

      SDL_GPUTransferBufferLocation vertices_from{};
      vertices_from.transfer_buffer = transfer;
      vertices_from.offset = image_bytes;
      SDL_GPUBufferRegion vertices_to{};
      vertices_to.buffer = vertices_;
      vertices_to.size = sizeof(kQuads);
      SDL_UploadToGPUBuffer(copy, &vertices_from, &vertices_to, false);

      SDL_EndGPUCopyPass(copy);
      ok = SDL_SubmitGPUCommandBuffer(commands);
    }
  }
  // Safe even though the GPU may not have copied yet: SDL delays the actual
  // release until the GPU is finished with it.
  if (transfer) SDL_ReleaseGPUTransferBuffer(device_, transfer);
  SDL_DestroySurface(image);
  return ok;
}

void SpriteScene::draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
                       SpriteView view) const {
  SDL_GPUGraphicsPipeline* pipeline = blended_;
  if (view == SpriteView::kNoBlending) pipeline = unblended_;
  if (view == SpriteView::kTextureCoordinates) pipeline = show_uv_;

  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {0, 0, 0, 1};
  color.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);

  // Plug in each input the pipeline expects, then draw everything at once.
  SDL_BindGPUGraphicsPipeline(pass, pipeline);

  SDL_GPUBufferBinding vertex_binding{};
  vertex_binding.buffer = vertices_;
  SDL_BindGPUVertexBuffers(pass, 0, &vertex_binding, 1);

  const std::array<float, 2> view_size{kViewWidth, kViewHeight};
  SDL_PushGPUVertexUniformData(commands, 0, view_size.data(),
                               sizeof(view_size));

  if (pipeline != show_uv_) {
    SDL_GPUTextureSamplerBinding texture_binding{};
    texture_binding.texture = texture_;
    texture_binding.sampler = view == SpriteView::kSmooth ? linear_ : nearest_;
    SDL_BindGPUFragmentSamplers(pass, 0, &texture_binding, 1);
  }

  SDL_DrawGPUPrimitives(pass, kVertexCount, 1, 0, 0);
  SDL_EndGPURenderPass(pass);
}

}  // namespace gpu
