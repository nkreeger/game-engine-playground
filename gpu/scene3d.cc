#include "gpu/scene3d.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "gpu/shader.h"

namespace gpu {
namespace {

using engine::Mat4;
using engine::MeshVertex;
using engine::Vec3;
using engine::Vec4;

constexpr const char* kShaderPath = "gpu/scene3d.metal";
constexpr auto kDepthFormat = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
// 16-bit floats instead of bytes, so that colors can be brighter than 1.
constexpr auto kWorldFormat = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;
// Each pixel checks four points for which triangle covers it, and averages their
// colors. That smooths jagged edges, and is known as MSAA.
constexpr auto kSamples = SDL_GPU_SAMPLECOUNT_4;

// Anything nearer or further than this is cut off, in multiples of the camera's
// distance from its target. The shadow map covers a square around the target,
// also in those multiples.
constexpr float kNear = 0.05f;
constexpr float kFar = 10;
constexpr float kShadowReach = 1.5f;
constexpr Uint32 kShadowSize = 2048;

// These match the structs in scene3d.metal.
struct ViewUniforms {
  Mat4 clip_from_world;
  float seconds;
  std::array<float, 3> unused;
};
struct LampUniforms {
  Vec3 position;
  float radius;
  Vec3 color;
  float unused;
};
struct FrameUniforms {
  Mat4 shadow_from_world;
  Vec3 eye;
  float seconds;
  Vec3 sun;
  float haze;
  Vec3 to_sun;
  int lamp_count;
  Vec3 sky;
  float shadow_offset;
  Vec3 bounce;
  float snow;
  Vec3 horizon;
  float unused2;
  std::array<LampUniforms, Scene3D::kMaxLamps> lamps;
};
struct MaterialUniforms {
  float grain;
  float grain_size;
  float shine;
  float glow;
  int two_sided;
  int catches_snow;
  std::array<int, 2> unused;
};

float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 normalized(Vec3 v) {
  const float length = std::sqrt(dot(v, v));
  return {v.x / length, v.y / length, v.z / length};
}

// The six sides of the space that a camera can see, as planes: x, y, z is a
// direction, and a point is inside if dot(direction, point) + w is at least 0.
// They can be read straight from the matrix, whether it has perspective or not.
std::array<Vec4, 6> sides_of_view(const Mat4& clip) {
  const auto& c = clip.columns;
  const Vec4 x{c[0].x, c[1].x, c[2].x, c[3].x};
  const Vec4 y{c[0].y, c[1].y, c[2].y, c[3].y};
  const Vec4 z{c[0].z, c[1].z, c[2].z, c[3].z};
  const Vec4 w{c[0].w, c[1].w, c[2].w, c[3].w};
  const auto plane = [](const Vec4& a, const Vec4& b, float sign) -> Vec4 {
    const Vec4 p{a.x + sign * b.x, a.y + sign * b.y, a.z + sign * b.z,
                 a.w + sign * b.w};
    const float length = std::hypot(p.x, p.y, p.z);
    return {p.x / length, p.y / length, p.z / length, p.w / length};
  };
  return {plane(w, x, 1), plane(w, x, -1), plane(w, y, 1),
          plane(w, y, -1), plane(z, z, 0),  plane(w, z, -1)};
}

bool can_see(const std::array<Vec4, 6>& sides, Vec3 center, float radius) {
  return std::ranges::all_of(sides, [&](const Vec4& side) {
    return side.x * center.x + side.y * center.y + side.z * center.z + side.w >=
           -radius;
  });
}

// Whether something outside the view can throw a shadow into it. Shadows fall away
// from the sun, so not if they fall further out, or alongside.
bool shadow_can_enter(const std::array<Vec4, 6>& sides, Vec3 center, float radius,
                      Vec3 to_sun) {
  return std::ranges::none_of(sides, [&](const Vec4& side) {
    const Vec3 inwards{side.x, side.y, side.z};
    return dot(inwards, center) + side.w < -radius && dot(inwards, to_sun) >= 0;
  });
}

enum class Pass { kShadow, kSolid, kWater };

SDL_GPUGraphicsPipeline* create_world_pipeline(SDL_GPUDevice* device,
                                               SDL_GPUShader* vertex_shader,
                                               SDL_GPUShader* fragment_shader,
                                               Pass pass, Uint32 vertex_size,
                                               Uint32 instance_size) {
  if (!vertex_shader || !fragment_shader) return nullptr;
  // Slot 0 moves on for every corner, slot 1 for every copy of the mesh.
  std::array<SDL_GPUVertexBufferDescription, 2> buffers{};
  buffers[0].slot = 0;
  buffers[0].pitch = vertex_size;
  buffers[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
  buffers[1].slot = 1;
  buffers[1].pitch = instance_size;
  buffers[1].input_rate = SDL_GPU_VERTEXINPUTRATE_INSTANCE;

  std::array<SDL_GPUVertexAttribute, 9> attributes{};
  constexpr auto kFloat3 = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
  attributes[0] = {0, 0, kFloat3, offsetof(MeshVertex, position)};
  attributes[1] = {1, 0, kFloat3, offsetof(MeshVertex, normal)};
  attributes[2] = {2, 0, kFloat3, offsetof(MeshVertex, color)};
  attributes[3] = {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT,
                   offsetof(MeshVertex, sway)};
  // The instance: four matrix columns, then the tint.
  for (Uint32 i = 0; i < 5; ++i) {
    attributes[4 + i] = {4 + i, 1, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
                         i * static_cast<Uint32>(sizeof(Vec4))};
  }

  SDL_GPUColorTargetDescription target{};
  target.format = kWorldFormat;
  if (pass == Pass::kWater) {
    SDL_GPUColorTargetBlendState& blend = target.blend_state;
    blend.enable_blend = true;
    blend.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    blend.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    blend.color_blend_op = SDL_GPU_BLENDOP_ADD;
    blend.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    blend.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
  }

  SDL_GPUGraphicsPipelineCreateInfo info{};
  info.vertex_shader = vertex_shader;
  info.fragment_shader = fragment_shader;
  info.vertex_input_state.vertex_buffer_descriptions = buffers.data();
  info.vertex_input_state.num_vertex_buffers = buffers.size();
  info.vertex_input_state.vertex_attributes = attributes.data();
  info.vertex_input_state.num_vertex_attributes = attributes.size();
  info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
  info.rasterizer_state.enable_depth_clip = true;
  info.depth_stencil_state.enable_depth_test = true;
  // You can see through water, so it mustn't hide what is drawn behind it.
  info.depth_stencil_state.enable_depth_write = pass != Pass::kWater;
  info.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
  info.target_info.has_depth_stencil_target = true;
  info.target_info.depth_stencil_format = kDepthFormat;
  if (pass != Pass::kShadow) {
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    info.multisample_state.sample_count = kSamples;
  }
  return SDL_CreateGPUGraphicsPipeline(device, &info);
}

SDL_GPUTexture* create_texture(SDL_GPUDevice* device,
                               SDL_GPUTextureFormat format,
                               SDL_GPUTextureUsageFlags usage, Uint32 width,
                               Uint32 height,
                               SDL_GPUSampleCount samples =
                                   SDL_GPU_SAMPLECOUNT_1) {
  SDL_GPUTextureCreateInfo info{};
  info.format = format;
  info.usage = usage;
  info.width = width;
  info.height = height;
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  info.sample_count = samples;
  return SDL_CreateGPUTexture(device, &info);
}

// Far away to start with, so that anything is nearer.
SDL_GPUDepthStencilTargetInfo depth_target(SDL_GPUTexture* texture,
                                           SDL_GPUStoreOp store) {
  SDL_GPUDepthStencilTargetInfo depth{};
  depth.texture = texture;
  depth.load_op = SDL_GPU_LOADOP_CLEAR;
  depth.clear_depth = 1;
  depth.store_op = store;
  depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
  depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
  depth.cycle = true;
  return depth;
}

}  // namespace

std::unique_ptr<Scene3D> Scene3D::create(SDL_GPUDevice* device,
                                         SDL_GPUTextureFormat target_format) {
  std::unique_ptr<Scene3D> scene(new Scene3D(device));
  if (!scene->create_pipelines(target_format) ||
      !scene->create_samplers_and_shadow_map()) {
    SDL_Log("Can't create the 3D scene: %s", SDL_GetError());
    return nullptr;
  }
  return scene;
}

Scene3D::~Scene3D() {
  release_targets();
  for (auto* pipeline : {shadow_pipeline_, solid_pipeline_, water_pipeline_,
                         tonemap_pipeline_}) {
    if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
  }
  if (shadow_sampler_) SDL_ReleaseGPUSampler(device_, shadow_sampler_);
  if (nearest_) SDL_ReleaseGPUSampler(device_, nearest_);
  if (linear_) SDL_ReleaseGPUSampler(device_, linear_);
  if (shadow_map_) SDL_ReleaseGPUTexture(device_, shadow_map_);
  for (const StoredMesh& mesh : meshes_) {
    SDL_ReleaseGPUBuffer(device_, mesh.vertices);
    SDL_ReleaseGPUBuffer(device_, mesh.indices);
  }
  if (instances_) SDL_ReleaseGPUBuffer(device_, instances_);
  if (instance_transfer_) {
    SDL_ReleaseGPUTransferBuffer(device_, instance_transfer_);
  }
}

bool Scene3D::create_pipelines(SDL_GPUTextureFormat target_format) {
  const auto load = [&](const char* entrypoint, SDL_GPUShaderStage stage,
                        Uint32 textures, Uint32 uniform_buffers) {
    return load_shader(device_, {.path = kShaderPath,
                                 .entrypoint = entrypoint,
                                 .stage = stage,
                                 .textures = textures,
                                 .uniform_buffers = uniform_buffers});
  };
  constexpr auto kVertex = SDL_GPU_SHADERSTAGE_VERTEX;
  constexpr auto kFragment = SDL_GPU_SHADERSTAGE_FRAGMENT;
  SDL_GPUShader* world = load("world_vertex", kVertex, 0, 1);
  SDL_GPUShader* shadow = load("shadow_fragment", kFragment, 0, 0);
  SDL_GPUShader* solid = load("solid_fragment", kFragment, 1, 2);
  SDL_GPUShader* water = load("water_fragment", kFragment, 1, 1);
  SDL_GPUShader* screen = load("tonemap_vertex", kVertex, 0, 0);
  SDL_GPUShader* tonemap = load("tonemap_fragment", kFragment, 1, 0);

  const auto create = [&](SDL_GPUShader* fragment, Pass pass) {
    return create_world_pipeline(device_, world, fragment, pass,
                                 sizeof(MeshVertex), sizeof(Instance));
  };
  shadow_pipeline_ = create(shadow, Pass::kShadow);
  solid_pipeline_ = create(solid, Pass::kSolid);
  water_pipeline_ = create(water, Pass::kWater);
  if (screen && tonemap) {
    SDL_GPUColorTargetDescription target{};
    target.format = target_format;
    SDL_GPUGraphicsPipelineCreateInfo info{};
    info.vertex_shader = screen;
    info.fragment_shader = tonemap;
    info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    // Everything here has depth 0, so this changes nothing. But the alternative is
    // an optional GPU feature.
    info.rasterizer_state.enable_depth_clip = true;
    info.target_info.color_target_descriptions = &target;
    info.target_info.num_color_targets = 1;
    tonemap_pipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
  }
  for (auto* shader : {world, shadow, solid, water, screen, tonemap}) {
    if (shader) SDL_ReleaseGPUShader(device_, shader);
  }
  return shadow_pipeline_ && solid_pipeline_ && water_pipeline_ &&
         tonemap_pipeline_;
}

bool Scene3D::create_samplers_and_shadow_map() {
  SDL_GPUSamplerCreateInfo info{};  // All zeros: nearest sampling.
  info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
  nearest_ = SDL_CreateGPUSampler(device_, &info);
  info.min_filter = SDL_GPU_FILTER_LINEAR;
  info.mag_filter = SDL_GPU_FILTER_LINEAR;
  linear_ = SDL_CreateGPUSampler(device_, &info);
  // Doesn't return the stored depth, but whether ours is less than it.
  info.enable_compare = true;
  info.compare_op = SDL_GPU_COMPAREOP_LESS;
  shadow_sampler_ = SDL_CreateGPUSampler(device_, &info);
  shadow_map_ = create_texture(
      device_, kDepthFormat,
      SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
      kShadowSize, kShadowSize);
  return nearest_ && linear_ && shadow_sampler_ && shadow_map_;
}

void Scene3D::release_targets() {
  for (auto** texture : {&samples_, &depth_, &world_}) {
    if (*texture) SDL_ReleaseGPUTexture(device_, *texture);
    *texture = nullptr;
  }
  width_ = 0;
  height_ = 0;
}

bool Scene3D::resize(Uint32 width, Uint32 height) {
  if (width == width_ && height == height_) return true;
  release_targets();
  samples_ = create_texture(device_, kWorldFormat,
                            SDL_GPU_TEXTUREUSAGE_COLOR_TARGET, width, height,
                            kSamples);
  depth_ = create_texture(device_, kDepthFormat,
                          SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, width,
                          height, kSamples);
  world_ = create_texture(
      device_, kWorldFormat,
      SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER, width,
      height);
  if (!samples_ || !depth_ || !world_) {
    release_targets();
    return false;
  }
  width_ = width;
  height_ = height;
  return true;
}

std::optional<int> Scene3D::add_mesh(const engine::Mesh& mesh,
                                     const engine::Material& material) {
  const auto vertex_bytes =
      static_cast<Uint32>(mesh.vertices.size() * sizeof(MeshVertex));
  const auto index_bytes =
      static_cast<Uint32>(mesh.indices.size() * sizeof(std::uint32_t));
  if (index_bytes == 0) {
    SDL_SetError("The mesh is empty");
    return std::nullopt;
  }

  StoredMesh stored;
  stored.index_count = static_cast<Uint32>(mesh.indices.size());
  stored.material = material;
  Vec3 low = mesh.vertices.front().position;
  Vec3 high = low;
  for (const MeshVertex& vertex : mesh.vertices) {
    // 1.5 is the strongest wind in scene3d.metal.
    stored.wind = std::max(stored.wind, vertex.sway * 1.5f);
    const Vec3& p = vertex.position;
    low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
    high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
  }
  stored.center = {(low.x + high.x) / 2, (low.y + high.y) / 2, (low.z + high.z) / 2};
  stored.radius = std::hypot(high.x - low.x, high.y - low.y, high.z - low.z) / 2;
  SDL_GPUBufferCreateInfo info{};
  info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
  info.size = vertex_bytes;
  stored.vertices = SDL_CreateGPUBuffer(device_, &info);
  info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
  info.size = index_bytes;
  stored.indices = SDL_CreateGPUBuffer(device_, &info);

  SDL_GPUTransferBufferCreateInfo transfer_info{};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = vertex_bytes + index_bytes;
  SDL_GPUTransferBuffer* transfer =
      SDL_CreateGPUTransferBuffer(device_, &transfer_info);
  auto* memory = stored.vertices && stored.indices && transfer
                     ? static_cast<std::byte*>(SDL_MapGPUTransferBuffer(
                           device_, transfer, false))
                     : nullptr;
  bool ok = false;
  if (memory) {
    std::memcpy(memory, mesh.vertices.data(), vertex_bytes);
    std::memcpy(memory + vertex_bytes, mesh.indices.data(), index_bytes);
    SDL_UnmapGPUTransferBuffer(device_, transfer);
    if (SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(device_)) {
      SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
      SDL_GPUTransferBufferLocation from{};
      from.transfer_buffer = transfer;
      SDL_GPUBufferRegion to{};
      to.buffer = stored.vertices;
      to.size = vertex_bytes;
      SDL_UploadToGPUBuffer(copy, &from, &to, false);
      from.offset = vertex_bytes;
      to.buffer = stored.indices;
      to.size = index_bytes;
      SDL_UploadToGPUBuffer(copy, &from, &to, false);
      SDL_EndGPUCopyPass(copy);
      ok = SDL_SubmitGPUCommandBuffer(commands);
    }
  }
  if (transfer) SDL_ReleaseGPUTransferBuffer(device_, transfer);
  if (!ok) {
    if (stored.vertices) SDL_ReleaseGPUBuffer(device_, stored.vertices);
    if (stored.indices) SDL_ReleaseGPUBuffer(device_, stored.indices);
    return std::nullopt;
  }
  meshes_.push_back(std::move(stored));
  return static_cast<int>(meshes_.size()) - 1;
}

void Scene3D::draw(int mesh, const Mat4& world_from_model, Vec3 tint) {
  meshes_[static_cast<std::size_t>(mesh)].instances.push_back(
      {world_from_model, {tint.x, tint.y, tint.z, 1}});
}

void Scene3D::add_lamp(Vec3 position, float radius, Vec3 color) {
  if (lamps_.size() < kMaxLamps) lamps_.push_back({position, radius, color});
}

void Scene3D::discard() {
  view_.reset();
  lamps_.clear();
  for (StoredMesh& mesh : meshes_) mesh.instances.clear();
}

// Works out which copies each pass needs, and lists those, one mesh after another.
// Skipping the rest doesn't change the picture. The GPU would find out by itself
// that they are out of view, but only after moving every one of their corners.
void Scene3D::select_visible(const Mat4& shadow_from_world,
                             const Mat4& clip_from_world) {
  const auto shadow_sides = sides_of_view(shadow_from_world);
  const auto view_sides = sides_of_view(clip_from_world);
  visible_.clear();
  triangles_ = 0;
  for (StoredMesh& mesh : meshes_) {
    const auto select = [&](const auto& is_needed) -> Range {
      const auto first = static_cast<Uint32>(visible_.size());
      for (const Instance& instance : mesh.instances) {
        const auto& c = instance.world_from_model.columns;
        const Vec3 m = mesh.center;
        const Vec3 center{c[0].x * m.x + c[1].x * m.y + c[2].x * m.z + c[3].x,
                          c[0].y * m.x + c[1].y * m.y + c[2].y * m.z + c[3].y,
                          c[0].z * m.x + c[1].z * m.y + c[2].z * m.z + c[3].z};
        const float scale = std::max({std::hypot(c[0].x, c[0].y, c[0].z),
                                      std::hypot(c[1].x, c[1].y, c[1].z),
                                      std::hypot(c[2].x, c[2].y, c[2].z)});
        if (is_needed(center, mesh.radius * scale + mesh.wind)) {
          visible_.push_back(instance);
        }
      }
      const auto count = static_cast<Uint32>(visible_.size()) - first;
      triangles_ += static_cast<int>(count * (mesh.index_count / 3));
      return {first, count};
    };
    mesh.in_shadow_map = {};
    if (mesh.material.casts_shadow) {
      mesh.in_shadow_map = select([&](Vec3 center, float radius) {
        return can_see(shadow_sides, center, radius) &&
               shadow_can_enter(view_sides, center, radius, view_->to_sun);
      });
    }
    mesh.in_view = select([&](Vec3 center, float radius) {
      return can_see(view_sides, center, radius);
    });
  }
}

bool Scene3D::upload_instances(SDL_GPUCommandBuffer* commands) {
  const auto count = static_cast<Uint32>(visible_.size());
  if (count == 0) return true;

  if (count > instance_capacity_) {
    if (instances_) SDL_ReleaseGPUBuffer(device_, instances_);
    if (instance_transfer_) {
      SDL_ReleaseGPUTransferBuffer(device_, instance_transfer_);
    }
    instance_capacity_ = std::max({count, instance_capacity_ * 2, Uint32{64}});
    SDL_GPUBufferCreateInfo info{};
    info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    info.size = instance_capacity_ * static_cast<Uint32>(sizeof(Instance));
    instances_ = SDL_CreateGPUBuffer(device_, &info);
    SDL_GPUTransferBufferCreateInfo transfer_info{};
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer_info.size = info.size;
    instance_transfer_ = SDL_CreateGPUTransferBuffer(device_, &transfer_info);
  }
  auto* memory = instances_ && instance_transfer_
                     ? static_cast<Instance*>(SDL_MapGPUTransferBuffer(
                           device_, instance_transfer_, /*cycle=*/true))
                     : nullptr;
  if (!memory) {
    instance_capacity_ = 0;
    return false;
  }
  std::ranges::copy(visible_, memory);
  SDL_UnmapGPUTransferBuffer(device_, instance_transfer_);

  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
  SDL_GPUTransferBufferLocation from{};
  from.transfer_buffer = instance_transfer_;
  SDL_GPUBufferRegion to{};
  to.buffer = instances_;
  to.size = count * static_cast<Uint32>(sizeof(Instance));
  SDL_UploadToGPUBuffer(copy, &from, &to, /*cycle=*/true);
  SDL_EndGPUCopyPass(copy);
  return true;
}

// A camera at the sun. Its rays are parallel, so there is no perspective: the box
// it sees is as wide far away as it is close by.
Mat4 Scene3D::shadow_from_world() const {
  const Vec3 to_sun = view_->to_sun;
  const Vec3 forward{-to_sun.x, -to_sun.y, -to_sun.z};
  const Vec3 up = std::abs(forward.y) > 0.99f ? Vec3{0, 0, 1} : Vec3{0, 1, 0};
  const Vec3 right = normalized(cross(up, forward));
  const Vec3 above = cross(forward, right);

  const float reach = view_->distance * kShadowReach;
  // Move in whole pixels of the shadow map, or shadow edges crawl as we walk.
  const float texel = 2 * reach / static_cast<float>(kShadowSize);
  const float x = std::round(dot(view_->target, right) / texel) * texel;
  const float y = std::round(dot(view_->target, above) / texel) * texel;
  const float z = dot(view_->target, forward);
  const float s = 1 / reach;
  const float d = 1 / (4 * reach);  // From 2 reaches before to 2 behind.
  return {{{{right.x * s, above.x * s, forward.x * d, 0},
            {right.y * s, above.y * s, forward.y * d, 0},
            {right.z * s, above.z * s, forward.z * d, 0},
            {-x * s, -y * s, 0.5f - z * d, 1}}}};
}

void Scene3D::draw_mesh(SDL_GPURenderPass* pass, const StoredMesh& mesh,
                        Range range) {
  std::array<SDL_GPUBufferBinding, 2> buffers{};
  buffers[0].buffer = mesh.vertices;
  buffers[1].buffer = instances_;
  buffers[1].offset =
      range.first * static_cast<Uint32>(sizeof(Instance));
  SDL_BindGPUVertexBuffers(pass, 0, buffers.data(), buffers.size());
  SDL_GPUBufferBinding indices{};
  indices.buffer = mesh.indices;
  SDL_BindGPUIndexBuffer(pass, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
  SDL_DrawGPUIndexedPrimitives(pass, mesh.index_count, range.count, 0, 0, 0);
}

void Scene3D::draw_shadows(SDL_GPUCommandBuffer* commands,
                           const Mat4& shadow_from_world) {
  const ViewUniforms view{shadow_from_world, view_->seconds, {}};
  SDL_PushGPUVertexUniformData(commands, 0, &view, sizeof(view));
  const SDL_GPUDepthStencilTargetInfo depth =
      depth_target(shadow_map_, SDL_GPU_STOREOP_STORE);
  SDL_GPURenderPass* pass =
      SDL_BeginGPURenderPass(commands, nullptr, 0, &depth);
  SDL_BindGPUGraphicsPipeline(pass, shadow_pipeline_);
  for (const StoredMesh& mesh : meshes_) {
    if (mesh.in_shadow_map.count > 0) draw_mesh(pass, mesh, mesh.in_shadow_map);
  }
  SDL_EndGPURenderPass(pass);
}

Mat4 Scene3D::clip_from_world(float aspect) const {
  // Right to left: put the target at the origin, tilt the world towards us, and
  // push it away. Then the lens.
  const Vec3 target = view_->target;
  return engine::perspective(view_->vertical_angle, aspect,
                             view_->distance * kNear, view_->distance * kFar) *
         engine::translation(0, 0, view_->distance) *
         engine::rotation_x(-view_->tilt) *
         engine::translation(-target.x, -target.y, -target.z);
}

void Scene3D::draw_world(SDL_GPUCommandBuffer* commands,
                         const Mat4& shadow_from_world,
                         const Mat4& clip_from_world) {
  const Vec3 target = view_->target;
  const ViewUniforms view{clip_from_world, view_->seconds, {}};
  SDL_PushGPUVertexUniformData(commands, 0, &view, sizeof(view));

  FrameUniforms frame{};
  frame.shadow_from_world = shadow_from_world;
  frame.eye = {target.x,
               target.y + view_->distance * std::sin(view_->tilt),
               target.z - view_->distance * std::cos(view_->tilt)};
  frame.seconds = view_->seconds;
  frame.sun = view_->sun;
  frame.haze = view_->haze;
  frame.snow = view_->snow;
  frame.to_sun = view_->to_sun;
  frame.sky = view_->sky;
  frame.bounce = view_->bounce;
  // One and a half pixels of the shadow map, in world units.
  frame.shadow_offset = 1.5f * 2 * kShadowReach * view_->distance /
                        static_cast<float>(kShadowSize);
  frame.horizon = view_->horizon;
  frame.lamp_count = static_cast<int>(lamps_.size());
  for (std::size_t i = 0; i < lamps_.size(); ++i) {
    frame.lamps[i] = {lamps_[i].position, lamps_[i].radius, lamps_[i].color, 0};
  }
  SDL_PushGPUFragmentUniformData(commands, 0, &frame, sizeof(frame));

  SDL_GPUColorTargetInfo color{};
  color.texture = samples_;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {view_->horizon.x, view_->horizon.y, view_->horizon.z, 1};
  // Average the four samples per pixel into world_, then forget them.
  color.store_op = SDL_GPU_STOREOP_RESOLVE;
  color.resolve_texture = world_;
  color.cycle = true;
  color.cycle_resolve_texture = true;
  const SDL_GPUDepthStencilTargetInfo depth =
      depth_target(depth_, SDL_GPU_STOREOP_DONT_CARE);
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, &depth);
  SDL_GPUTextureSamplerBinding shadow{};
  shadow.texture = shadow_map_;
  shadow.sampler = shadow_sampler_;

  // Water comes last: what shows through it must be there already.
  for (const engine::Surface surface :
       {engine::Surface::kSolid, engine::Surface::kWater}) {
    SDL_BindGPUGraphicsPipeline(pass, surface == engine::Surface::kWater
                                          ? water_pipeline_
                                          : solid_pipeline_);
    SDL_BindGPUFragmentSamplers(pass, 0, &shadow, 1);
    for (const StoredMesh& mesh : meshes_) {
      const engine::Material& m = mesh.material;
      if (mesh.in_view.count == 0 || m.surface != surface) continue;
      const MaterialUniforms material{m.grain, m.grain_size,  m.shine,
                                      m.glow,  m.two_sided, m.catches_snow, {}};
      SDL_PushGPUFragmentUniformData(commands, 1, &material, sizeof(material));
      draw_mesh(pass, mesh, mesh.in_view);
    }
  }
  SDL_EndGPURenderPass(pass);
}

bool Scene3D::flush(SDL_GPUCommandBuffer* commands, SpriteBatch& batch,
                    SDL_GPUTexture* target, engine::Vec2 target_size,
                    engine::Vec2 view) {
  const engine::Rect fitted = engine::fit_inside(view, target_size);
  const auto width = static_cast<Uint32>(std::max(SDL_roundf(fitted.w), 1.0f));
  const auto height = static_cast<Uint32>(std::max(SDL_roundf(fitted.h), 1.0f));
  const float pixels = fitted.w * fitted.h;
  const bool shrink = max_pixels_ > 0 && pixels > static_cast<float>(max_pixels_);
  const float scale =
      shrink ? std::sqrt(static_cast<float>(max_pixels_) / pixels) : 1;
  const auto shrunk = [scale](Uint32 size) {
    return std::max(static_cast<Uint32>(static_cast<float>(size) * scale), Uint32{1});
  };
  if (view_) select_visible(shadow_from_world(), clip_from_world(view.x / view.y));
  if (!view_ || !resize(shrunk(width), shrunk(height)) || !upload_instances(commands) ||
      !batch.upload(commands)) {
    SDL_Log("Can't draw the 3D scene: %s", SDL_GetError());
    discard();
    batch.discard();
    return false;
  }

  const Mat4 shadow = shadow_from_world();
  draw_shadows(commands, shadow);
  draw_world(commands, shadow, clip_from_world(view.x / view.y));

  SDL_GPUColorTargetInfo color{};
  color.texture = target;
  color.load_op = SDL_GPU_LOADOP_CLEAR;
  color.clear_color = {0, 0, 0, 1};
  color.store_op = SDL_GPU_STOREOP_STORE;
  SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
  SDL_GPUViewport viewport{};
  viewport.x = SDL_floorf(fitted.x);
  viewport.y = SDL_floorf(fitted.y);
  viewport.w = static_cast<float>(width);
  viewport.h = static_cast<float>(height);
  viewport.max_depth = 1;
  SDL_SetGPUViewport(pass, &viewport);
  SDL_BindGPUGraphicsPipeline(pass, tonemap_pipeline_);
  SDL_GPUTextureSamplerBinding input{};
  input.texture = world_;
  // At full size each pixel is simply copied. Enlarging needs smoothing.
  input.sampler = shrink ? linear_ : nearest_;
  SDL_BindGPUFragmentSamplers(pass, 0, &input, 1);
  SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
  // Text and such go on top, untouched by light or tone mapping.
  batch.draw(commands, pass, view, SpriteBatch::Layer::kWorld);
  batch.draw(commands, pass, view, SpriteBatch::Layer::kOverlay);
  SDL_EndGPURenderPass(pass);

  discard();
  batch.discard();
  return true;
}

}  // namespace gpu
