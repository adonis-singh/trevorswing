#pragma once
#include "msm2/components.h"
#include <memory>
#include <span>
#include <string_view>

namespace msm2::assets {class InstalledImage;}
namespace msm2::components {
// Installed BODY class initializers supply names, sizes, flags and callback
// identities. Callback values are opaque installed addresses, never executable.
// Runtime consumers dispatch these identities to their checked C++ providers.
class InstalledComponentTypes {
public:
  struct Class {
    uint32_t initializerRva,recordRva,parentRva;
    std::string_view name;
    void* record;
  };
  explicit InstalledComponentTypes(assets::InstalledImage&);
  ~InstalledComponentTypes();
  InstalledComponentTypes(const InstalledComponentTypes&)=delete;
  InstalledComponentTypes& operator=(const InstalledComponentTypes&)=delete;
  std::span<const Class> classes() const;
  // Individual native static writers and their actual live UID state. The
  // registry's allocator, dependency gate and diagnostics remain caller-owned.
  void initialize(size_t index,TypeRegistrationState&,StaticTypeServices&);
  void initialize(TypeRegistrationState&,StaticTypeServices&);
  void* find(uint32_t nameHash) const;
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace msm2::components
