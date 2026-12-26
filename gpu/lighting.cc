#include "gpu/lighting.h"

#include <algorithm>
#include <array>

#include "gpu/shader.h"

namespace gpu {
namespace {

constexpr const char* kShaderPath = "gpu/lighting.metal";

// Glows have no sharp edges, so the light map can be much smaller than the
// screen: a quarter of the width and height is 1/16 of the pixels to fill.
constexpr Uint32 kLightMapShrink = 4;

// Matches Light in lighting.metal.
struct LightUniforms {
  float view_width, view_height;
  float center_x, center_y;
  float r, g, b;
  float radius;
};

// Both pipelines work without vertex buffers and differ only in these.
SDL_GPUGraphicsPipeline* create_pipeline(
    SDL_GPUDevice* device, const ShaderSource& vertex_source,
    const ShaderSource& fragment_source, SDL_GPUPrimitiveType primitive,
    const SDL_GPUColorTargetDescription& target) {
  SDL_GPUShader* vertex_shader = load_shader(device, vertex_source);
  SDL_GPUShader* fragment_shader =
      vertex_shader ? load_shader(device, fragment_source) : nullptr;
  SDL_GPUGraphicsPipeline* pipeline = nullptr;
  if (fragment_shader) {
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = vertex_shader;
    info.fragment_shader = fragment_shader;
    info.primitive_type = primitive;
    // Everything here has depth 0, so this changes nothing. But the alternative is
    // an optional GPU feature.
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    pipeline = SDL_CreateGPUGraphicsPipeline(device, &info);
  }
  if (vertex_shader) SDL_ReleaseGPUShader(device, vertex_shader);
  if (fragment_shader) SDL_ReleaseGPUShader(device, fragment_shader);
  return pipeline;
}

// A texture that one pass draws into and a later pass reads from.
SDL_GPUTexture* create_target(SDL_GPUDevice* device,
                              SDL_GPUTextureFormat format, Uint32 width,
                              Uint32 height) {
  SDL_GPUTextureCreateInfo info{};
  info.format = format;
  info.usage =
      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  return SDL_CreateGPUTexture(device, &info);
}

SDL_GPURenderPass* begin_pass(SDL_GPUCommandBuffer* commands,
                              SDL_GPUTexture* target, LightColor clear,
                              bool cycle) {
  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {clear.r, clear.g, clear.b, 1};
  color.store_op = SDL_GPU_STOREOP_STORE;
  color.cycle = cycle;
  return SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
}

}  // namespace

std::unique_ptr<Lighting> Lighting::create(SDL_GPUDevice* device,
                                           SDL_GPUTextureFormat target_format) {
  std::unique_ptr<Lighting> lighting(new Lighting(device, target_format));
  lighting->light_pipeline_ = lighting->create_light_pipeline();
  if (lighting->light_pipeline_) {
    lighting->combine_pipeline_ = lighting->create_combine_pipeline();
  }
  if (lighting->combine_pipeline_) {
    SDL_GPUSamplerCreateInfo info{};  // All zeros: nearest sampling.
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    lighting->nearest_ = SDL_CreateGPUSampler(device, &info);
    info.min_filter = SDL_GPU_FILTER_LINEAR;
    info.mag_filter = SDL_GPU_FILTER_LINEAR;
    lighting->linear_ = SDL_CreateGPUSampler(device, &info);
  }
  if (!lighting->nearest_ || !lighting->linear_) {
    SDL_Log("Can't create the lighting: %s", SDL_GetError());
    return nullptr;
  }
  return lighting;
}

Lighting::~Lighting() {
  release_textures();
  if (light_pipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, light_pipeline_);
  if (combine_pipeline_) {
    SDL_ReleaseGPUGraphicsPipeline(device_, combine_pipeline_);
  }
  if (nearest_) SDL_ReleaseGPUSampler(device_, nearest_);
  if (linear_) SDL_ReleaseGPUSampler(device_, linear_);
}

SDL_GPUGraphicsPipeline* Lighting::create_light_pipeline() const {
  SDL_GPUColorTargetDescription target{};
  target.format = format_;
  // new + old, where sprites use a mix of the two. Light adds up: where glows
  // overlap it gets brighter, and the order they are drawn in doesn't matter.
  SDL_GPUColorTargetBlendState& blend = target.blend_state;
  blend.enable_blend = true;
  blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
  blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
  blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  return create_pipeline(device_,
                         {.path = kShaderPath,
                          .entrypoint = "light_vertex",
                          .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                          .uniform_buffers = 1},
                         {.path = kShaderPath,
                          .entrypoint = "light_fragment",
                          .stage = SDL_GPU_SHADERSTAGE_FRAGMENT},
                         SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP, target);
}

SDL_GPUGraphicsPipeline* Lighting::create_combine_pipeline() const {
  SDL_GPUColorTargetDescription target{};  // No blending: it covers everything.
  target.format = format_;
  return create_pipeline(device_,
                         {.path = kShaderPath,
                          .entrypoint = "combine_vertex",
                          .stage = SDL_GPU_SHADERSTAGE_VERTEX},
                         {.path = kShaderPath,
                          .entrypoint = "combine_fragment",
                          .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
                          .textures = 2},
                         SDL_GPU_PRIMITIVETYPE_TRIANGLELIST, target);
}

void Lighting::release_textures() {
  if (scene_) SDL_ReleaseGPUTexture(device_, scene_);
  if (light_map_) SDL_ReleaseGPUTexture(device_, light_map_);
  scene_ = nullptr;
  light_map_ = nullptr;
  width_ = 0;
  height_ = 0;
}

// Makes sure the textures fit the window, which the user can resize any time.
bool Lighting::resize(Uint32 width, Uint32 height) {
  if (width == width_ && height == height_) return true;
  release_textures();
  scene_ = create_target(device_, format_, width, height);
  light_map_ = create_target(device_, format_,
                             std::max(width / kLightMapShrink, Uint32{1}),
                             std::max(height / kLightMapShrink, Uint32{1}));
  if (!scene_ || !light_map_) {
    release_textures();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

void Lighting::draw_lights(SDL_GPUCommandBuffer* commands,
                           engine::Vec2 view) const {
  // The ambient color is simply what the light map is cleared to.
  SDL_GPURenderPass* pass = begin_pass(commands, light_map_, *ambient_, true);
  SDL_BindGPUGraphicsPipeline(pass, light_pipeline_);
  // One draw call per light. Fine for dozens; thousands would want batching.
  for (const Light& light : lights_) {
    const LightUniforms uniforms{
        view.x,        view.y,        light.center.x, light.center.y,
        light.color.r, light.color.g, light.color.b,  light.radius};
    SDL_PushGPUVertexUniformData(commands, 0, &uniforms, sizeof(uniforms));
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
  }
  SDL_EndGPURenderPass(pass);
}

void Lighting::discard() {
  ambient_.reset();
  lights_.clear();
}

bool Lighting::flush(SDL_GPUCommandBuffer* commands, SpriteBatch& batch,
                     SDL_GPUTexture* target, engine::Vec2 target_size,
                     engine::Vec2 view) {
  if (!ambient_) {
    discard();
    return batch.flush(commands, target, target_size, view);
  }

  // Leave the black bars out of the textures: they'd be wasted memory.
  const engine::Rect fitted = engine::fit_inside(view, target_size);
  const auto width = static_cast<Uint32>(std::max(SDL_roundf(fitted.w), 1.0f));
  const auto height = static_cast<Uint32>(std::max(SDL_roundf(fitted.h), 1.0f));
  if (!resize(width, height) || !batch.upload(commands)) {
    SDL_Log("Can't light the frame: %s", SDL_GetError());
    discard();
    batch.discard();
    return false;
  }

  SDL_GPURenderPass* pass = begin_pass(commands, scene_, {}, true);
  batch.draw(commands, pass, view, SpriteBatch::Layer::kWorld);
  SDL_EndGPURenderPass(pass);

  draw_lights(commands, view);

  pass = begin_pass(commands, target, {}, false);
  SDL_GPUViewport viewport{};
  viewport.x = SDL_floorf(fitted.x);
  viewport.y = SDL_floorf(fitted.y);
  viewport.w = static_cast<float>(width);
  viewport.h = static_cast<float>(height);
  viewport.max_depth = 1;
  SDL_SetGPUViewport(pass, &viewport);
  SDL_BindGPUGraphicsPipeline(pass, combine_pipeline_);
  // The scene has exactly one pixel per screen pixel, so nearest copies it
  // unchanged. The light map is smaller, so linear smooths it out.
  std::array<SDL_GPUTextureSamplerBinding, 2> inputs{};
  inputs[0].texture = scene_;
  inputs[0].sampler = nearest_;
  inputs[1].texture = light_map_;
  inputs[1].sampler = linear_;
  SDL_BindGPUFragmentSamplers(pass, 0, inputs.data(), inputs.size());
  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  // After the combining, so no darkness reaches the overlay.
  batch.draw(commands, pass, view, SpriteBatch::Layer::kOverlay);
  SDL_EndGPURenderPass(pass);

  discard();
  batch.discard();
  return true;
}

}  // namespace gpu
