// Differential test of the translated metadata loader (tse::audio::loadMetadata, engine/src/ambient/lifted/a95510.inc)
// against GTA5_Enhanced's own 0xa95510, mapped from the runtime dump and called in-process (tests/math/pe.h). The four
// managers are initialised as GTA's audio init leaves them (metadataInit; their fields +0x40..+0x78 must equal the
// dump's) and loaded with every exported file of their dat version (metadataFiles) by the exe, then by the translation
// from the same empty arena: the managers, the arena (chunk records, paths, data, indexes, buckets, type 0x1a
// references) and the host's call log must be equal byte for byte.
//   tse_audio_metadata_oracle <GTA5_Enhanced.dump.exe> <export dir, data/engine/audio/rel>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ambient_fake_host.h"
#include "tse/ambient_audio.h"

using namespace tse::audio;
using namespace ambient_oracle;

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_audio_metadata_oracle <GTA5_Enhanced.dump.exe> <export dir>");
    Exe ex = mapExe(argv[1]);
    gAmbientHost = &g_fake;
    uint64_t mismatches = 0;

    for (const MetadataManager& m : kMetadataManagers) {
        std::vector<uint8_t> dump(0x78);
        std::memcpy(dump.data(), reinterpret_cast<const void*>(ex.at(m.rva)), 0x78);
        metadataInit(m);
        if (std::memcmp(dump.data() + 0x40, reinterpret_cast<const void*>(ex.at(m.rva + 0x40)), 0x38)) {
            std::printf("dat%u: init fields differ from the dump's\n", m.version);
            mismatches++;
        }
    }

    g_host = HostState{};
    g_phase = "exe load";
    for (const MetadataManager& m : kMetadataManagers) loadManager(ex, m, argv[2], true);
    const HostState exeHost = g_host;
    const std::vector<Call> exeTrace = g_trace;
    const std::vector<uint8_t> exeArena(g_arena, g_arena + g_host.used);
    std::vector<uint8_t> exeManagers;
    for (const MetadataManager& m : kMetadataManagers) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(ex.at(m.rva));
        exeManagers.insert(exeManagers.end(), p, p + 0x78);
    }

    std::memset(g_arena, 0, g_host.used);
    g_blockSize.clear();
    g_host = HostState{};
    g_trace.clear();
    g_phase = "translated load";
    loadMetadata(argv[2]);

    if (std::memcmp(&g_host, &exeHost, sizeof g_host)) {
        std::printf("host calls exe %llu port %llu, arena exe %llu port %llu bytes", (unsigned long long)exeHost.calls,
                    (unsigned long long)g_host.calls, (unsigned long long)exeHost.used,
                    (unsigned long long)g_host.used);
        for (size_t k = 0; k < std::min(exeTrace.size(), g_trace.size()); k++)
            if (std::memcmp(&exeTrace[k], &g_trace[k], sizeof(Call))) {
                const uint64_t *e = exeTrace[k].v, *t = g_trace[k].v;
                std::printf(", call %zu exe %llu(%llx %llx) port %llu(%llx %llx)", k, (unsigned long long)e[0],
                            (unsigned long long)e[1], (unsigned long long)e[2], (unsigned long long)t[0],
                            (unsigned long long)t[1], (unsigned long long)t[2]);
                break;
            }
        std::printf("\n");
        mismatches++;
    }
    for (size_t k = 0, shown = 0; k < std::min<size_t>(exeArena.size(), g_host.used); k++)
        if (exeArena[k] != g_arena[k] && shown++ < 4) {
            std::printf("arena +%#zx exe %02x port %02x\n", k, exeArena[k], g_arena[k]);
            mismatches++;
        }
    uint32_t chunks = 0, objects = 0;
    for (size_t i = 0; i < std::size(kMetadataManagers); i++) {
        const MetadataManager& m = kMetadataManagers[i];
        const uint8_t* p = reinterpret_cast<const uint8_t*>(ex.at(m.rva));
        for (size_t k = 0; k < 0x78; k++)
            if (exeManagers[i * 0x78 + k] != p[k]) {
                std::printf("dat%u manager +%#zx exe %02x port %02x\n", m.version, k, exeManagers[i * 0x78 + k], p[k]);
                mismatches++;
                break;
            }
        const uint16_t n = get<uint16_t>(ex.at(m.rva) + 8);
        chunks += n;
        for (uint16_t c = 0; c < n; c++) objects += get<uint32_t>(get<uint64_t>(ex.at(m.rva)) + 0x78 * c + 0x1c);
    }
    std::printf("audio metadata oracle: %zu managers, %u chunks, %u objects, arena %llu KB, %llu host calls: %s\n",
                std::size(kMetadataManagers), chunks, objects, (unsigned long long)(g_host.used >> 10),
                (unsigned long long)g_host.calls, mismatches ? "MISMATCH" : "translation == exe");
    return mismatches != 0;
}
