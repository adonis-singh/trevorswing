// The web shell's material as the install has it (docs/log/claude-weblines.md round thirteen): the shell model enm_male_webwrap_anim.model (the hunter's FullShell, webblanket.cpp)
// and each mesh's material: its graph, its constant buffer, its texture slots with the textures' sizes and formats. With a directory the slots' textures are dumped there
// (NAME.raw: the blocks of every mip, NAME.txt: width height mips dxgiFormat) for gta/plugin/tools/web_fx.py, which builds the plugin's own texture dictionary from them.
//   webshell_material_host <MSM2 install> [dump dir]
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <string>

#include "msm2/assets.h"

namespace as = msm2::assets;

namespace {
int g_fail = 0, g_checks = 0;
void check(bool ok, const std::string& what) {
    ++g_checks;
    if (!ok) std::printf("FAIL %s\n", what.c_str()), ++g_fail;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const as::Archives archives(argv[1]);
    const as::Model model = as::LoadModel(archives, "characters/enemy/enm_webrap/enm_male/enm_male_webwrap_anim.model");
    std::printf("shell model: %zu meshes, %zu joints, %zu materials\n", model.meshes.size(), model.joints.size(), model.materials.size());
    check(model.joints.size() == 107 && !model.meshes.empty(), "the shell has 107 joints and meshes");
    std::map<std::string, as::Texture> textures;
    for (size_t m = 0; m < model.materials.size(); ++m) {
        const as::Material mat = as::LoadMaterial(archives, model.materials[m]);
        std::printf("material %zu %s (%s): graph %s, %zu constants, %zu slots\n", m, model.materials[m].c_str(), m < model.materialNames.size() ? model.materialNames[m].c_str() : "-", mat.graph.c_str(),
                    mat.constants.size(), mat.slots.size());
        for (size_t i = 0; i < mat.constants.size(); ++i) std::printf("  constant[%zu] = %g\n", i, double(mat.constants[i]));
        for (const as::Material::Slot& s : mat.slots) {
            if (s.texture.find("cubemap") != std::string::npos) {  // the loader aborts on a cube map's layers; not a texture the shell's look needs
                std::printf("  slot %08x unit %u: %s (cube map, not loaded)\n", s.nameHash, s.unit, s.texture.c_str());
                continue;
            }
            const as::Texture t = as::LoadTexture(archives, s.texture);
            std::printf("  slot %08x unit %u: %s (%ux%u, %u mips, dxgi %u, %zu bytes)\n", s.nameHash, s.unit, s.texture.c_str(), t.width, t.height, t.mips, t.dxgiFormat, t.data.size());
            textures.emplace(s.texture, t);
        }
        check(!mat.slots.empty(), "material " + model.materials[m] + " has texture slots");
    }
    if (argc > 2) {
        for (const auto& [path, t] : textures) {
            std::string name = path.substr(path.rfind('/') + 1);
            name = name.substr(0, name.rfind('.'));
            std::ofstream(std::string(argv[2]) + "/" + name + ".raw", std::ios::binary).write(reinterpret_cast<const char*>(t.data.data()), std::streamsize(t.data.size()));
            std::ofstream(std::string(argv[2]) + "/" + name + ".txt") << t.width << " " << t.height << " " << t.mips << " " << t.dxgiFormat << " " << t.layers << "\n";
        }
    }
    std::printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail != 0;
}
