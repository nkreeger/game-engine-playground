#include "gpu/sprite_batch.h"

#include <array>
#include <cstddef>
#include <utility>

#include "gpu/shader.h"

namespace gpu {
namespace {

constexpr const char* kShaderPath = "gpu/batch.metal";

constexpr Uint32 kVerticesPerSprite = QuadBuffer::kVertices;
constexpr Uint32 kIndicesPerSprite = QuadBuffer::kIndices;

}  // namespace

std::unique_ptr<SpriteBatch> SpriteBatch::create(
    SDL_GPUDevice* device, SDL_GPUTextureFormat target_format) {
  std::unique_ptr<SpriteBatch> batch(new SpriteBatch(device));

  SDL_GPUShader* vertex_shader =
      load_shader(device, {.path = kShaderPath,
                           .entrypoint = "vertex_main",
                           .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                           .uniform_buffers = 1});
  SDL_GPUShader* fragment_shader =
      load_shader(device, {.path = kShaderPath,
                           .entrypoint = "fragment_main",
                           .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
                           .textures = 1});
  if (vertex_shader && fragment_shader) {
    SDL_GPUVertexBufferDescription buffer{};
    buffer.pitch = sizeof(Vertex);
    buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    std::array<SDL_GPUVertexAttribute, 3> attributes{};
    attributes[0].location = 0;
    attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[0].offset = offsetof(Vertex, x);
    attributes[1].location = 1;
    attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attributes[1].offset = offsetof(Vertex, u);
    // "Norm" turns each byte, 0 to 255, into a float from 0 to 1.
    attributes[2].location = 2;
    attributes[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
    attributes[2].offset = offsetof(Vertex, tint);

    SDL_GPUColorTargetDescription target{};
    target.format = target_format;
    SDL_GPUColorTargetBlendState& blend = target.blend_state;
    blend.enable_blend = true;
    blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
    blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.vertex_input_state.vertex_buffer_descriptions = &buffer;
    info.vertex_input_state.num_vertex_buffers = 1;
    info.vertex_input_state.vertex_attributes = attributes.data();
    info.vertex_input_state.num_vertex_attributes = attributes.size();
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    // Everything here has depth 0, so this changes nothing. But the alternative is
    // an optional GPU feature.
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    batch->pipeline_ = SDL_CreateGPUGraphicsPipeline(device, &info);
  }
  for (auto* shader : {vertex_shader, fragment_shader}) {
    if (shader) SDL_ReleaseGPUShader(device, shader);
  }

  SDL_GPUSamplerCreateInfo sampler_info{};  // All zeros: nearest sampling.
  sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  if (batch->pipeline_) {
    batch->sampler_ = SDL_CreateGPUSampler(device, &sampler_info);
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    batch->smooth_sampler_ = SDL_CreateGPUSampler(device, &sampler_info);
  }
  if (!batch->sampler_ || !batch->smooth_sampler_) {
    SDL_Log("Can't create the sprite batch: %s", SDL_GetError());
    return nullptr;
  }
  return batch;
}

SpriteBatch::~SpriteBatch() {
  if (pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline_);
  if (sampler_) SDL_ReleaseGPUSampler(device_, sampler_);
  if (smooth_sampler_) SDL_ReleaseGPUSampler(device_, smooth_sampler_);
  for (const Texture& texture : textures_) {
    SDL_ReleaseGPUTexture(device_, texture.handle);
  }
}

std::optional<int> SpriteBatch::add_texture(SDL_Surface* image, bool smooth) {
  Texture texture = upload_texture(device_, image);
  if (!texture.handle) return std::nullopt;
  texture.smooth = smooth;
  textures_.push_back(texture);
  return static_cast<int>(textures_.size()) - 1;
}

std::optional<int> SpriteBatch::load_texture(const char* png_path) {
  SDL_Surface* image = SDL_LoadPNG(png_path);
  if (!image) return std::nullopt;
  const std::optional<int> texture = add_texture(image);
  SDL_DestroySurface(image);
  return texture;
}

void SpriteBatch::add(int texture, const engine::Rect& source,
                      const engine::Rect& dest, bool flip_x, Tint tint) {
  // Extend the current run if we can; a different texture needs a new one, and
  // so does the start of the overlay.
  if (runs_.empty() || runs_.back().texture != texture ||
      runs_.size() == overlay_start_) {
    const auto first = static_cast<Uint32>(queued_.size() / kVerticesPerSprite);
    runs_.push_back({.texture = texture, .first_sprite = first, .sprites = 0});
  }
  ++runs_.back().sprites;

  const Texture& image = textures_[static_cast<std::size_t>(texture)];
  float u0 = source.x / image.width;
  float u1 = (source.x + source.w) / image.width;
  const float v0 = source.y / image.height;
  const float v1 = (source.y + source.h) / image.height;
  // Mirroring needs no special support: just read the image right to left.
  if (flip_x) std::swap(u0, u1);

  // The order matters; QuadBuffer relies on it.
  queued_.push_back({dest.x, dest.y, u0, v0, tint});
  queued_.push_back({dest.x + dest.w, dest.y, u1, v0, tint});
  queued_.push_back({dest.x, dest.y + dest.h, u0, v1, tint});
  queued_.push_back({dest.x + dest.w, dest.y + dest.h, u1, v1, tint});
}

void SpriteBatch::bind_texture(SDL_GPURenderPass* pass, int texture) const {
  SDL_GPUTextureSamplerBinding binding{};
  const Texture& image = textures_[static_cast<std::size_t>(texture)];
  binding.texture = image.handle;
  binding.sampler = image.smooth ? smooth_sampler_ : sampler_;
  SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
}

void SpriteBatch::discard() {
  queued_.clear();
  runs_.clear();
  overlay_start_.reset();
}

bool SpriteBatch::upload(SDL_GPUCommandBuffer* commands) {
  draw_calls_ = 0;
  const auto sprites =
      static_cast<Uint32>(queued_.size() / kVerticesPerSprite);
  return buffer_.upload(commands, queued_.data(), sprites);
}

void SpriteBatch::draw(SDL_GPUCommandBuffer* commands, SDL_GPURenderPass* pass,
                       engine::Vec2 view, Layer layer, DrawMode mode) {
  const std::size_t split = overlay_start_.value_or(runs_.size());
  const std::size_t first = layer == Layer::kWorld ? 0 : split;
  const std::size_t last = layer == Layer::kWorld ? split : runs_.size();
  if (first == last) return;

  const std::array<float, 2> view_size{view.x, view.y};
  SDL_PushGPUVertexUniformData(commands, 0, view_size.data(),
                               sizeof(view_size));
  SDL_BindGPUGraphicsPipeline(pass, pipeline_);
  buffer_.bind(pass);
  for (std::size_t r = first; r < last; ++r) {
    const Run& run = runs_[r];
    if (mode == DrawMode::kBatched) {
      bind_texture(pass, run.texture);
      SDL_DrawGPUIndexedPrimitives(pass, run.sprites * kIndicesPerSprite, 1,
                                   run.first_sprite * kIndicesPerSprite, 0, 0);
      ++draw_calls_;
      continue;
    }
    // What a simple renderer does: set everything up again for each sprite.
    for (Uint32 i = 0; i < run.sprites; ++i) {
      SDL_BindGPUGraphicsPipeline(pass, pipeline_);
      buffer_.bind(pass);
      bind_texture(pass, run.texture);
      SDL_DrawGPUIndexedPrimitives(
          pass, kIndicesPerSprite, 1,
          (run.first_sprite + i) * kIndicesPerSprite, 0, 0);
      ++draw_calls_;
    }
  }
}

bool SpriteBatch::flush(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
                        engine::Vec2 target_size, engine::Vec2 view,
                        DrawMode mode) {
  // Copying isn't allowed during a render pass, so all of it comes first.
  if (!upload(commands)) {
    SDL_Log("Can't upload sprites: %s", SDL_GetError());
    discard();
    return false;
  }

  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {0, 0, 0, 1};
  color.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);

  // The viewport is the part of the target that clip space (-1 to 1) maps onto.
  // Anything outside it is cut off, so nothing spills into the black bars.
  const engine::Rect fitted = engine::fit_inside(view, target_size);
  SDL_GPUViewport viewport{};
  viewport.x = SDL_floorf(fitted.x);
  viewport.y = SDL_floorf(fitted.y);
  viewport.w = fitted.w;
  viewport.h = fitted.h;
  viewport.max_depth = 1;
  SDL_SetGPUViewport(pass, &viewport);

  draw(commands, pass, view, Layer::kWorld, mode);
  draw(commands, pass, view, Layer::kOverlay, mode);
  SDL_EndGPURenderPass(pass);
  discard();
  return true;
}

}  // namespace gpu
