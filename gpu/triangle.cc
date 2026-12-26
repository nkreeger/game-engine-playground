#include "gpu/triangle.h"

#include <utility>

#include "gpu/shader.h"

namespace gpu {
namespace {

constexpr const char* kShaderPath = "gpu/triangle.metal";

// A pipeline bundles everything about HOW to draw: both shaders plus the
// settings of the fixed stages. The driver compiles it all up front into one
// object, so switching between pipelines while drawing is cheap.
SDL_GPUGraphicsPipeline* create_pipeline(SDL_GPUDevice* device,
                                         SDL_GPUShader* vertex_shader,
                                         SDL_GPUShader* fragment_shader,
                                         SDL_GPUTextureFormat target_format,
                                         SDL_GPUFillMode fill_mode) {
  SDL_GPUColorTargetDescription target{};
  target.format = target_format;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = vertex_shader;
  info.fragment_shader = fragment_shader;
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;  // 3 corners each.
  info.rasterizer_state.fill_mode = fill_mode;
  info.target_info.color_target_descriptions = &target;
  info.target_info.num_color_targets = 1;
  return SDL_CreateGPUGraphicsPipeline(device, &info);
}

}  // namespace

std::unique_ptr<Triangle> Triangle::create(SDL_GPUDevice* device,
                                           SDL_GPUTextureFormat target_format) {
  std::unique_ptr<Triangle> triangle(new Triangle(device));
  SDL_GPUShader* vertex_shader =
      load_shader(device, {.path = kShaderPath,
                           .entrypoint = "vertex_main",
                           .stage = SDL_GPU_SHADERSTAGE_VERTEX});
  SDL_GPUShader* fragment_shader =
      load_shader(device, {.path = kShaderPath,
                           .entrypoint = "fragment_main",
                           .stage = SDL_GPU_SHADERSTAGE_FRAGMENT});
  if (vertex_shader && fragment_shader) {
    triangle->solid_ = create_pipeline(device, vertex_shader, fragment_shader,
                                       target_format, SDL_GPU_FILLMODE_FILL);
    triangle->wireframe_ =
        create_pipeline(device, vertex_shader, fragment_shader, target_format,
                        SDL_GPU_FILLMODE_LINE);
  }
  const bool ok = triangle->solid_ && triangle->wireframe_;
  if (!ok) SDL_Log("Can't create the triangle pipeline: %s", SDL_GetError());

  // The pipelines keep what they need from the shaders.
  if (vertex_shader) SDL_ReleaseGPUShader(device, vertex_shader);
  if (fragment_shader) SDL_ReleaseGPUShader(device, fragment_shader);
  return ok ? std::move(triangle) : nullptr;
}

Triangle::~Triangle() {
  if (solid_) SDL_ReleaseGPUGraphicsPipeline(device_, solid_);
  if (wireframe_) SDL_ReleaseGPUGraphicsPipeline(device_, wireframe_);
}

void Triangle::draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
                    Fill fill) const {
  // A render pass is a stretch of drawing into one target. We say up front what
  // to do with the old contents (clear them) and the result (keep it).
  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {0.09f, 0.10f, 0.15f, 1.0f};
  color.store_op = SDL_GPU_STOREOP_STORE;

  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
  SDL_BindGPUGraphicsPipeline(pass, fill == Fill::kSolid ? solid_ : wireframe_);
  // 3 vertices, 1 copy. We pass no positions: the vertex shader has its own.
  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  SDL_EndGPURenderPass(pass);
}

}  // namespace gpu
