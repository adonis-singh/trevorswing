// Dumps an actor component of the installed game: shot_webbed_config <actor path under the install> <component name>. Needs the game files.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "msm2/assets.h"

using msm2::assets::ConfigNode;

static void dump(const ConfigNode& n, const std::string& name, int depth) {
  std::printf("%*s%s", depth * 2, "", name.c_str());
  switch (n.kind) {
    case ConfigNode::Kind::Number: std::printf(" = %.9g\n", n.number); break;
    case ConfigNode::Kind::String: std::printf(" = \"%s\"\n", n.text.c_str()); break;
    case ConfigNode::Kind::Null: std::printf(" = null\n"); break;
    case ConfigNode::Kind::Array:
      std::printf(" [%zu]\n", n.items.size());
      for (size_t i = 0; i < n.items.size() && i < 24; i++) dump(n.items[i], "[" + std::to_string(i) + "]", depth + 1);
      break;
    case ConfigNode::Kind::Object:
      std::printf(" {\n");
      for (size_t i = 0; i < n.items.size(); i++) dump(n.items[i], i < n.names.size() ? n.names[i] : "?", depth + 1);
      break;
  }
}

int main(int argc, char** argv) {
  const char* dir = std::getenv("MSM2_DIR");
  const msm2::assets::Archives archives(dir ? std::string(dir) : std::string(std::getenv("HOME")) + "/Games/MSM2");
  if (argc == 3 && std::string(argv[2]) == "--deps") {  // the paths the asset depends on
    for (const auto& d : msm2::assets::Dag(dir ? std::string(dir) : std::string(std::getenv("HOME")) + "/Games/MSM2").Dependencies(argv[1])) std::printf("%s\n", d.c_str());
    return 0;
  }
  if (argc < 2) return std::fprintf(stderr, "usage: shot_webbed_config <actor> [component | --deps]\n"), 2;
  if (argc == 2) {  // the actor's component names (section 135832c8: 32-byte records, name at +8)
    const auto bytes = archives.Extract(argv[1]);
    const msm2::assets::Dat1 d(bytes);
    const auto components = d.Section(0x135832C8);
    for (size_t i = 0; i + 32 <= components.size(); i += 32) {
      uint32_t name;
      std::memcpy(&name, components.data() + i + 8, 4);
      std::printf("%s\n", d.String(name));
    }
    return 0;
  }
  dump(msm2::assets::ActorComponent(archives, argv[1], argv[2]), argv[2], 0);
  return 0;
}
