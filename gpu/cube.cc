#include "gpu/cube.h"

#include <cstddef>
#include <cstring>

#include "engine/matrix.h"
#include "gpu/shader.h"

namespace gpu {
namespace {

using engine::Mat4;
using engine::perspective;
using engine::rotation_x;
using engine::rotation_y;
using engine::scaling;
using engine::translation;
using engine::Vec4;

constexpr const char* kShaderPath = "gpu/cube.metal";
constexpr auto kDepthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

struct Vec3 {
  float x, y, z;
};

struct Vertex {
  Vec3 position;
  Vec3 normal;
};

// Matches Uniforms in cube.metal.
struct CubeUniforms {
  Mat4 clip_from_model;
  Mat4 world_from_model;
  Vec4 color;
};

// A cube has 8 corners, but we need 24. A corner is shared by three faces that
// point in different directions, and each needs its own normal.
struct CubeMesh {
  std::array<Vertex, 24> vertices;
  std::array<Uint16, 36> indices;
};

CubeMesh make_cube() {
  struct Face {
    Vec3 normal, right, up;  // As seen by someone looking straight at it.
  };
  constexpr std::array<Face, 6> kFaces{{
      {{0, 0, -1}, {1, 0, 0}, {0, 1, 0}},   // Front.
      {{0, 0, 1}, {-1, 0, 0}, {0, 1, 0}},   // Back.
      {{-1, 0, 0}, {0, 0, -1}, {0, 1, 0}},  // Left.
      {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},    // Right.
      {{0, 1, 0}, {1, 0, 0}, {0, 0, 1}},    // Top.
      {{0, -1, 0}, {1, 0, 0}, {0, 0, -1}},  // Bottom.
  }};

  CubeMesh mesh{};
  std::size_t vertex = 0;
  std::size_t index = 0;
  for (const auto& [n, r, u] : kFaces) {
    const auto first = static_cast<Uint16>(vertex);
    const auto add_corner = [&](float x, float y) {
      mesh.vertices[vertex++] = {{n.x + r.x * x + u.x * y,
                                  n.y + r.y * x + u.y * y,
                                  n.z + r.z * x + u.z * y},
                                 n};
    };
    // Clockwise as seen from outside. That order is how the GPU tells the front
    // of a triangle from its back.
    add_corner(-1, 1);
    add_corner(1, 1);
    add_corner(1, -1);
    add_corner(-1, -1);
    for (const int corner : {0, 1, 2, 0, 2, 3}) {
      mesh.indices[index++] = static_cast<Uint16>(first + corner);
    }
  }
  return mesh;
}

struct PipelineOptions {
  SDL_GPUShader* fragment_shader = nullptr;
  bool depth_test = true;
  bool wireframe = false;
};

SDL_GPUGraphicsPipeline* create_pipeline(SDL_GPUDevice* device,
                                         SDL_GPUShader* vertex_shader,
                                         SDL_GPUTextureFormat target_format,
                                         const PipelineOptions& options) {
  SDL_GPUVertexBufferDescription buffer{};
  buffer.pitch = sizeof(Vertex);
  buffer.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  std::array<SDL_GPUVertexAttribute, 2> attributes{};
  attributes[0].location = 0;
  attributes[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
  attributes[0].offset = offsetof(Vertex, position);
  attributes[1].location = 1;
  attributes[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
  attributes[1].offset = offsetof(Vertex, normal);

  SDL_GPUColorTargetDescription target{};
  target.format = target_format;

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = vertex_shader;
  info.fragment_shader = options.fragment_shader;
  info.vertex_input_state.vertex_buffer_descriptions = &buffer;
  info.vertex_input_state.num_vertex_buffers = 1;
  info.vertex_input_state.vertex_attributes = attributes.data();
  info.vertex_input_state.num_vertex_attributes = attributes.size();
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.target_info.color_target_descriptions = &target;
  info.target_info.num_color_targets = 1;
  info.target_info.has_depth_stencil_target = true;
  info.target_info.depth_stencil_format = kDepthFormat;

  // The depth test, run for every pixel of every triangle: keep it only if it is
  // nearer than what is already there, and if so remember its distance.
  info.depth_stencil_state.enable_depth_test = options.depth_test;
  info.depth_stencil_state.enable_depth_write = options.depth_test;
  info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;

  // Culling skips triangles that face away from us. On a solid object they are
  // always hidden, so that saves about half the pixel work. The wireframe and
  // no-depth-test views leave it off, to show what is normally hidden.
  const bool cull = options.depth_test && !options.wireframe;
  info.rasterizer_state.cull_mode =
      cull ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE;
  info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
  info.rasterizer_state.fill_mode =
      options.wireframe ? SDL_GPU_FILLMODE_LINE : SDL_GPU_FILLMODE_FILL;
  info.rasterizer_state.enable_depth_clip = true;
  return SDL_CreateGPUGraphicsPipeline(device, &info);
}

}  // namespace

std::unique_ptr<CubeScene> CubeScene::create(
    SDL_GPUDevice* device, SDL_GPUTextureFormat target_format) {
  std::unique_ptr<CubeScene> scene(new CubeScene(device));
  if (!scene->create_pipelines(target_format) || !scene->upload()) {
    SDL_Log("Can't create the cube scene: %s", SDL_GetError());
    return nullptr;
  }
  return scene;
}

CubeScene::~CubeScene() {
  for (auto* pipeline : pipelines_) {
    if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
  }
  if (vertices_) SDL_ReleaseGPUBuffer(device_, vertices_);
  if (indices_) SDL_ReleaseGPUBuffer(device_, indices_);
  if (depth_) SDL_ReleaseGPUTexture(device_, depth_);
}

bool CubeScene::create_pipelines(SDL_GPUTextureFormat target_format) {
  const auto load_fragment = [&](const char* entrypoint) {
    return load_shader(device_, {.path = kShaderPath,
                                 .entrypoint = entrypoint,
                                 .stage = SDL_GPU_SHADERSTAGE_FRAGMENT});
  };
  SDL_GPUShader* vertex_shader =
      load_shader(device_, {.path = kShaderPath,
                            .entrypoint = "vertex_main",
                            .stage = SDL_GPU_SHADERSTAGE_VERTEX,
                            .uniform_buffers = 1});
  SDL_GPUShader* lit = load_fragment("fragment_lit");
  SDL_GPUShader* unlit = load_fragment("fragment_unlit");
  SDL_GPUShader* depth = load_fragment("fragment_depth");

  bool ok = vertex_shader && lit && unlit && depth;
  if (ok) {
    // In the order of CubeView.
    const std::array<PipelineOptions, kCubeViews> options{{
        {.fragment_shader = lit},
        {.fragment_shader = unlit},
        {.fragment_shader = lit, .depth_test = false},
        {.fragment_shader = depth},
        {.fragment_shader = unlit, .wireframe = true},
    }};
    for (std::size_t i = 0; ok && i < options.size(); ++i) {
      pipelines_[i] =
          create_pipeline(device_, vertex_shader, target_format, options[i]);
      ok = pipelines_[i] != nullptr;
    }
  }
  for (auto* shader : {vertex_shader, lit, unlit, depth}) {
    if (shader) SDL_ReleaseGPUShader(device_, shader);
  }
  return ok;
}

// Sends the cube to the GPU once. From then on only matrices change: moving a
// model never means moving its corners ourselves.
bool CubeScene::upload() {
  const CubeMesh mesh = make_cube();
  SDL_GPUBufferCreateInfo info{};
  info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  info.size = sizeof(mesh.vertices);
  vertices_ = SDL_CreateGPUBuffer(device_, &info);
  info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
  info.size = sizeof(mesh.indices);
  indices_ = SDL_CreateGPUBuffer(device_, &info);

  // One transfer buffer holds both: vertices first, then indices.
  SDL_GPUTransferBufferCreateInfo transfer_info{};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = sizeof(mesh.vertices) + sizeof(mesh.indices);
  SDL_GPUTransferBuffer* transfer =
      SDL_CreateGPUTransferBuffer(device_, &transfer_info);
  auto* memory = vertices_ && indices_ && transfer
                     ? static_cast<std::byte*>(SDL_MapGPUTransferBuffer(
                           device_, transfer, false))
                     : nullptr;
  bool ok = false;
  if (memory) {
    std::memcpy(memory, mesh.vertices.data(), sizeof(mesh.vertices));
    std::memcpy(memory + sizeof(mesh.vertices), mesh.indices.data(),
                sizeof(mesh.indices));
    SDL_UnmapGPUTransferBuffer(device_, transfer);

    if (SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_)) {
      SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
      SDL_GPUTransferBufferLocation from{};
      from.transfer_buffer = transfer;
      SDL_GPUBufferRegion to{};
      to.buffer = vertices_;
      to.size = sizeof(mesh.vertices);
      SDL_UploadToGPUBuffer(copy, &from, &to, false);
      from.offset = sizeof(mesh.vertices);
      to.buffer = indices_;
      to.size = sizeof(mesh.indices);
      SDL_UploadToGPUBuffer(copy, &from, &to, false);
      SDL_EndGPUCopyPass(copy);
      ok = SDL_SubmitGPUCommandBuffer(commands);
    }
  }
  if (transfer) SDL_ReleaseGPUTransferBuffer(device_, transfer);
  return ok;
}

// The depth buffer is an ordinary texture that holds a distance per pixel instead
// of a color, so it must match the target's size.
bool CubeScene::resize_depth(Uint32 width, Uint32 height) {
  if (depth_ && width == depth_width_ && height == depth_height_) return true;
  if (depth_) SDL_ReleaseGPUTexture(device_, depth_);
  SDL_GPUTextureCreateInfo info{};
  info.format = kDepthFormat;
  info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  depth_ = SDL_CreateGPUTexture(device_, &info);
  depth_width_ = width;
  depth_height_ = height;
  return depth_ != nullptr;
}

bool CubeScene::draw(SDL_GPUCommandBuffer* commands, SDL_GPUTexture* target,
                     Uint32 width, Uint32 height, float seconds,
                     const OrbitCamera& camera, CubeView view) {
  if (!resize_depth(width, height)) {
    SDL_Log("Can't create the depth buffer: %s", SDL_GetError());
    return false;
  }

  // The camera never moves. It sits at the origin looking along +z, and we move
  // the whole world the opposite way: turn it, then push it into the distance.
  const Mat4 view_from_world = translation(0, 0, camera.distance) *
                               rotation_x(-camera.tilt) *
                               rotation_y(-camera.turn);
  constexpr float kVerticalAngle = 0.8f;  // About 45 degrees.
  const float aspect = static_cast<float>(width) / static_cast<float>(height);
  const Mat4 clip_from_world =
      perspective(kVerticalAngle, aspect, 1, 20) * view_from_world;

  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {0.05f, 0.06f, 0.09f, 1};
  color.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPUDepthStencilTargetInfo depth{};
  depth.texture = depth_;
  depth.load_op = SDL_GPU_LOADOP_CLEAR;
  depth.clear_depth = 1;  // As far away as possible, so anything is nearer.
  depth.store_op = SDL_GPU_STOREOP_DONT_CARE;  // Not needed after this pass.
  depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  depth.cycle = true;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);

  SDL_BindGPUGraphicsPipeline(pass, pipelines_[static_cast<std::size_t>(view)]);
  SDL_GPUBufferBinding vertices{};
  vertices.buffer = vertices_;
  SDL_BindGPUVertexBuffers(pass, 0, &vertices, 1);
  SDL_GPUBufferBinding indices{};
  indices.buffer = indices_;
  SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_16BIT);

  // One mesh, drawn twice with different matrices.
  const auto draw_cube = [&](const Mat4& world_from_model, Vec4 cube_color) {
    const CubeUniforms uniforms{clip_from_world * world_from_model,
                                world_from_model, cube_color};
    SDL_PushGPUVertexUniformData(commands, 0, &uniforms, sizeof(uniforms));
    SDL_DrawGPUIndexedPrimitives(pass, 36, 1, 0, 0, 0);
  };
  draw_cube(rotation_y(seconds * 0.6f), {0.25f, 0.6f, 0.9f, 1});
  // Right to left: shrink, spin in place, move outwards, swing around.
  draw_cube(rotation_y(seconds * 1.1f) * translation(2.3f, 0, 0) *
                rotation_y(seconds * 2) * scaling(0.45f),
            {1, 0.7f, 0.2f, 1});
  SDL_EndGPURenderPass(pass);
  return true;
}

}  // namespace gpu
