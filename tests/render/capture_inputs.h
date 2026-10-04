// Shared captured program resources. Strict draw fixtures reject undumped/zero placeholders.
#pragma once
#include "vk_programs.h"
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
namespace tse::vk::test {
[[noreturn]] inline void CaptureFail(const char* message) {throw std::runtime_error(message);}
template <typename T>
std::vector<T> ReadFile(const std::string& path) {
  const std::unique_ptr<FILE,decltype(&std::fclose)> owner(std::fopen(path.c_str(),"rb"),&std::fclose);
  FILE* f=owner.get();
  if (!f) CaptureFail(("open " + path).c_str());
  std::fseek(f, 0, SEEK_END);
  const long n = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if(n<0 || size_t(n)%sizeof(T))CaptureFail(("invalid byte size " + path).c_str());
  std::vector<T> v(size_t(n) / sizeof(T));
  if (std::fread(v.data(), sizeof(T), v.size(), f) != v.size()) CaptureFail(("read " + path).c_str());
  return v;
}

inline VkFormat FormatNamed(const std::string& n) {
  static const std::pair<const char*, VkFormat> kNames[] = {
      {"R32G32_UINT", VK_FORMAT_R32G32_UINT}, {"R32_UINT", VK_FORMAT_R32_UINT}, {"R8_UNORM", VK_FORMAT_R8_UNORM},
      {"R8G8_UNORM", VK_FORMAT_R8G8_UNORM}, {"B10G11R11_UFLOAT_PACK32", VK_FORMAT_B10G11R11_UFLOAT_PACK32},
      {"R32_SFLOAT", VK_FORMAT_R32_SFLOAT}, {"R16_SFLOAT", VK_FORMAT_R16_SFLOAT}, {"R16G16_SFLOAT", VK_FORMAT_R16G16_SFLOAT},
      {"R16G16B16A16_SFLOAT", VK_FORMAT_R16G16B16A16_SFLOAT}, {"D16_UNORM", VK_FORMAT_D16_UNORM},
      {"D32_SFLOAT", VK_FORMAT_D32_SFLOAT}, {"BC6H_UFLOAT_BLOCK", VK_FORMAT_BC6H_UFLOAT_BLOCK},
      {"R8G8B8A8_SRGB", VK_FORMAT_R8G8B8A8_SRGB}, {"R8G8B8A8_UNORM", VK_FORMAT_R8G8B8A8_UNORM},
      {"R32G32B32A32_UINT", VK_FORMAT_R32G32B32A32_UINT}};
  for (const auto& [name, f] : kNames)
    if (n == name) return f;
  CaptureFail(("format " + n).c_str());
}

inline VkImageViewType ViewNamed(const std::string& n) {
  if (n == "3D" || n == "texture3D") return VK_IMAGE_VIEW_TYPE_3D;
  if (n == "1D" || n == "texture1D") return VK_IMAGE_VIEW_TYPE_1D;
  if (n == "2D" || n == "texture2D" || n == "utexture2D") return VK_IMAGE_VIEW_TYPE_2D;
  if (n == "2D_ARRAY" || n == "texture2DArray" || n == "utexture2DArray") return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
  if (n == "CUBE" || n == "textureCube") return VK_IMAGE_VIEW_TYPE_CUBE;
  if (n == "CUBE_ARRAY" || n == "textureCubeArray") return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
  CaptureFail(("view " + n).c_str());
}

inline VkFilter FilterNamed(const std::string& n) {
  if (n == "NEAREST") return VK_FILTER_NEAREST;
  if (n == "LINEAR") return VK_FILTER_LINEAR;
  CaptureFail(("filter " + n).c_str());
}

inline VkSamplerAddressMode AddressNamed(const std::string& n) {
  if (n == "CLAMP_TO_EDGE") return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
  if (n == "REPEAT") return VK_SAMPLER_ADDRESS_MODE_REPEAT;
  if (n == "MIRRORED_REPEAT") return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
  if (n == "CLAMP_TO_BORDER") return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
  CaptureFail(("address mode " + n).c_str());
}

// One letter per channel, RenderDoc's order: R G B A 0 1.
inline VkComponentMapping SwizzleNamed(const std::string& n) {
  if (n.size() != 4) CaptureFail(("swizzle " + n).c_str());
  VkComponentSwizzle c[4];
  for (int i = 0; i < 4; ++i) {
    const char* letters = "RGBA01";
    const char* at = std::strchr(letters, n[size_t(i)]);
    if (!at) CaptureFail(("swizzle " + n).c_str());
    const VkComponentSwizzle kinds[] = {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B,
                                        VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE};
    c[i] = kinds[at - letters];
  }
  return {c[0], c[1], c[2], c[3]};
}

inline VkCompareOp CompareNamed(const std::string& n) {
  static const std::pair<const char*, VkCompareOp> kNames[] = {
      {"NEVER", VK_COMPARE_OP_NEVER}, {"LESS", VK_COMPARE_OP_LESS}, {"EQUAL", VK_COMPARE_OP_EQUAL},
      {"LESS_OR_EQUAL", VK_COMPARE_OP_LESS_OR_EQUAL}, {"GREATER", VK_COMPARE_OP_GREATER},
      {"NOT_EQUAL", VK_COMPARE_OP_NOT_EQUAL}, {"GREATER_OR_EQUAL", VK_COMPARE_OP_GREATER_OR_EQUAL},
      {"ALWAYS", VK_COMPARE_OP_ALWAYS}};
  for (const auto& [name, op] : kNames)
    if (n == name) return op;
  CaptureFail(("compare op " + n).c_str());
}

// One dispatch of an MSM2 frame capture (tests/render/capture: dump_dispatch.py, capture_bindings.py): its inputs as
// the game bound them, its read-write images as they were before it. The game's images after it are the expectation.
// `ours` binds them for the lifted program and MSM2's DXIL, `game` in vkd3d-proton's heap layout for the game's own
// compiled program.
struct Bindings {
  Programs::Resources resources;
  std::vector<uint32_t> module;
  std::vector<std::string> outputNames;
  std::vector<const std::vector<uint32_t>*> expected;
};
struct CaptureDispatch {
  std::string program;
  uint32_t groups = 0;
  std::deque<std::vector<uint32_t>> words;
  std::deque<std::vector<uint8_t>> bytes;
  Bindings ours, game;
};

inline void LoadBindings(const std::string& dir, const char* file, CaptureDispatch& c, Bindings& out, bool strict = false) {
  using K = Programs::BufferKind;
  const std::unique_ptr<FILE,decltype(&std::fclose)> owner(std::fopen((dir+"/"+file).c_str(),"r"),&std::fclose);
  FILE* f=owner.get();
  if (!f) CaptureFail(("open " + dir + "/" + file).c_str());
  char line[512];
  std::set<std::string> seen;
  while (std::fgets(line, sizeof line, f)) {
    // RenderDoc reports one heap view through several reflected aliases (14555 SSS heap65302).
    // Only byte-identical records collapse; conflicting resources still reach the backend's duplicate guard.
    if(!seen.insert(line).second)continue;
    char a[64] = {}, b[64] = {}, kind[32] = {}, s1[64] = {}, s2[160] = {}, s3[160] = {};
    uint32_t set, binding, element, w, h, d, layers, mips, gy, gz;
    float aniso, minLod;
    Programs::Resources& r = out.resources;
    if (std::sscanf(line, "program %63s", a) == 1) {
      c.program = a;
    } else if (std::sscanf(line, "groups %u %u %u", &c.groups, &gy, &gz) == 3) {
      if (gy != 1 || gz != 1) CaptureFail("capture groups are one-dimensional");
    } else if (std::sscanf(line, "module %159s", s2) == 1) {
      out.module = ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string());
    } else if (std::sscanf(line, "push %159s", s2) == 1) {
      r.pushConstants = ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string());
    } else if (std::sscanf(line, "%u %u %u %31s", &set, &binding, &element, kind) == 4) {
      const Programs::At at{set, binding, element};
      const std::string k = kind;
      if (k == "uniform" && std::sscanf(line, "%*u %*u %*u %*s %159s", s2) == 1) {
        r.buffers.push_back({at, K::Uniform, &c.words.emplace_back(ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string()))});
      } else if (k == "ssbo" && std::sscanf(line, "%*u %*u %*u %*s %159s", s2) == 1) {
        r.buffers.push_back({at, K::Storage, &c.words.emplace_back(ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string()))});
      } else if (k == "texel" && std::sscanf(line, "%*u %*u %*u %*s %63s %159s", s1, s2) == 2) {
        r.buffers.push_back({at, K::UniformTexel, &c.words.emplace_back(ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string())), FormatNamed(s1)});
      } else if (k == "image") {
        const int fields=std::sscanf(line, "%*u %*u %*u %*s %63s %63s %u %u %u %u %u %f %63s %159s", a, b, &w, &h, &d, &layers,
                                    &mips, &minLod, s1, s2);
        if(fields!=10) {
          // Frame14555 predates explicit view min-Lod/swizzle; those views had min-Lod0 and RGBA components.
          if(std::sscanf(line,"%*u %*u %*u %*s %63s %63s %u %u %u %u %u %159s",a,b,&w,&h,&d,&layers,&mips,s2)!=8)
            CaptureFail("invalid captured image binding");
          minLod=0;std::strcpy(s1,"RGBA");
        }
        r.images.push_back({at, FormatNamed(b), ViewNamed(a), w, h, d, layers, mips, &c.bytes.emplace_back(ReadFile<uint8_t>((std::filesystem::path(dir) / s2).string())),
                            minLod, SwizzleNamed(s1)});
      } else if (k == "storage" && std::sscanf(line, "%*u %*u %*u %*s %63s %u %u %159s %159s", a, &w, &h, s2, s3) == 5) {
        const std::vector<uint32_t>& before = c.words.emplace_back(ReadFile<uint32_t>((std::filesystem::path(dir) / s2).string()));
        out.expected.push_back(&c.words.emplace_back(ReadFile<uint32_t>((std::filesystem::path(dir) / s3).string())));
        r.storageImages.push_back({at, FormatNamed(a), w, h, nullptr, &before});
        out.outputNames.push_back(s2);
      } else if (k == "sampler" && std::sscanf(line, "%*u %*u %*u %*s %63s %63s %63s %159s %f", a, b, s1, s2, &aniso) == 5) {
        const VkSamplerMipmapMode mip = FilterNamed(b) == VK_FILTER_LINEAR ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
        r.samplers.push_back({at, FilterNamed(a), mip, AddressNamed(s1), CompareNamed(s2), aniso});
      } else if (k == "null_image") {
        r.nullSampledImages.push_back(at);
      } else if (k == "zero" && std::sscanf(line, "%*u %*u %*u %*s %63s", a) == 1) {
        if(strict)CaptureFail("missing capture resource cannot be replaced by zero");
        const std::string glsl = a;
        if (set == 0) {
          r.buffers.push_back({at, K::Uniform, &c.words.emplace_back(16384)});
        } else if (glsl == "usamplerBuffer") {
          r.buffers.push_back({at, K::UniformTexel, &c.words.emplace_back(4)});
        } else if (glsl == "image2D") {
          r.storageImages.push_back({at, VK_FORMAT_R32G32B32A32_SFLOAT, 1, 1, &c.words.emplace_back()});
        } else {
          const VkImageViewType v = ViewNamed(glsl);
          const uint32_t n = v == VK_IMAGE_VIEW_TYPE_CUBE || v == VK_IMAGE_VIEW_TYPE_CUBE_ARRAY ? 6 : 1;
          const VkFormat zf = glsl[0] == 'u' ? VK_FORMAT_R32_UINT : VK_FORMAT_R32_SFLOAT;
          r.images.push_back({at, zf, v, 1, 1, 1, n, 1, &c.bytes.emplace_back(4 * n)});
        }
      } else {
        CaptureFail(("bindings line: " + std::string(line)).c_str());
      }
    }
  }
}

} // namespace tse::vk::test
