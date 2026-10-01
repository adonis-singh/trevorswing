// Differential test of tse::audio::MetadataStore (engine/src/ambient/metadata.cpp) against GTA5_Enhanced's own chunk
// loader 0xa95510 and lookups 0xa96e60 / 0xa97770, mapped from the runtime dump and called in-process (tests/math/pe.h).
// Every exported .rel file of a store's type (audiotool export: dat151 for the game objects 0x3f3de80, dat15 for the
// mixer 0x3fa0028) is loaded in export order by both, into a fresh copy of the dump's manager; the exe reads the file
// through stubs of its file device. Then every chunk's data block (with the fixed-up object references), index and
// buckets must be equal, and so must the lookups of every indexed hash (with its own and another type byte) and of
// random hashes.
//   tse_audio_metadata_oracle <GTA5_Enhanced.dump.exe> <export dir, data/engine/audio/rel>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "../../tests/math/pe.h"
#include "tse/audio_metadata.h"

using namespace tse::audio;

namespace {

#define MS __attribute__((ms_abi))

[[noreturn]] void fatal(const std::string& m) {
    std::fprintf(stderr, "%s\n", m.c_str());
    std::exit(2);
}

const char* UCRT = "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll";

MS uint64_t stub_zero() { return 0; }
MS uint64_t stub_one() { return 1; }
MS void stub_void() {}
alignas(16) uint8_t t_thread_data[4096];
MS void* stub_tlsget(uint32_t) { return t_thread_data; }
MS void* ms_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MS void* ms_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }

MS void* exe_alloc(uint64_t size, uint64_t align) {
    return std::aligned_alloc(align < 16 ? 16 : align, (size + 15) & ~15ull);
}
MS void* exe_alloc16(uint64_t size) { return exe_alloc(size, 16); }
MS void exe_free(void* p) { std::free(p); }

// the file the exe's loader reads: open 0x1012c0 returns it, read 0x1037e0 copies from it
struct Stream {
    const std::vector<uint8_t>* bytes;
    size_t at;
} g_stream;
MS uint64_t exe_open() {
    g_stream.at = 0;
    return reinterpret_cast<uint64_t>(&g_stream);
}
MS int32_t exe_read(Stream* s, void* dst, int32_t n) {
    if (s->at + size_t(n) > s->bytes->size()) fatal("metadata oracle: exe reads past the file");
    std::memcpy(dst, s->bytes->data() + s->at, size_t(n));
    s->at += size_t(n);
    return n;
}

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

template <class T>
T get(uint64_t a) {
    T v;
    std::memcpy(&v, reinterpret_cast<const void*>(a), sizeof v);
    return v;
}

std::vector<uint8_t> readFile(const std::filesystem::path& p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) fatal("metadata oracle: cannot read " + p.string());
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) fatal("usage: tse_audio_metadata_oracle <GTA5_Enhanced.dump.exe> <export dir>");
    std::string home = getenv("HOME");
    pe::Image ucrt = pe::map(home + UCRT);
    pe::bind_imports(ucrt, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
            return (uint64_t)&stub_zero;
        if (n == "SetLastError") return (uint64_t)&stub_void;
        if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
        return 0;
    });
    for (uint8_t* q = (uint8_t*)ucrt.base; q + 8 < (uint8_t*)(ucrt.base + ucrt.size); ++q)
        if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
    pe::Image exe = pe::map(argv[1]);
    pe::bind_imports(exe, [&](const std::string& dll, const std::string& n) -> uint64_t {
        if (n == "memset") return (uint64_t)&ms_memset;
        if (n == "memcpy") return (uint64_t)&ms_memcpy;
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = ucrt.exports.find(n);
            return it == ucrt.exports.end() ? 0 : it->second;
        }
        return 0;
    });
    auto at = [&](uint64_t rva) { return exe.va(rva); };
    // __chkstk 0x241aa30 reads the stack limit at gs:0x10; 0 means no probing
    alignas(16) static uint8_t teb[0x100];
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, teb) != 0) fatal("arch_prctl");
    const struct {
        uint32_t rva;
        const void* fn;
    } patches[] = {
        {0x6ebdb0, (const void*)&stub_void},  {0x101e00, (const void*)&stub_one},  {0x1012c0, (const void*)&exe_open},
        {0x1037e0, (const void*)&exe_read},   {0x1014c0, (const void*)&stub_void}, {0x18b0, (const void*)&exe_alloc},
        {0x18a0, (const void*)&exe_alloc16},  {0x18d0, (const void*)&exe_free},    {0x1388f0, (const void*)&stub_void},
        {0x138920, (const void*)&stub_void},
    };
    for (auto& p : patches) patchJump(at(p.rva), p.fn);
    auto load = reinterpret_cast<uint64_t(MS*)(uint64_t, const char*, const char*, uint64_t, uint32_t)>(at(0xa95510));
    auto find = reinterpret_cast<bool(MS*)(uint64_t, uint32_t, uint32_t*, uint32_t*)>(at(0xa96e60));
    auto object = reinterpret_cast<uint64_t(MS*)(uint64_t, uint32_t, uint32_t)>(at(0xa97770));

    std::filesystem::path dir = argv[2];
    std::vector<std::filesystem::path> files;
    for (size_t n = 0; std::filesystem::exists(dir / (std::to_string(n) + ".rel")); n++)
        files.push_back(dir / (std::to_string(n) + ".rel"));
    if (files.empty()) fatal("metadata oracle: no .rel files in " + dir.string());

    std::mt19937_64 rng(7);
    uint64_t mismatches = 0, lookups = 0, found = 0;
    const struct {
        const char* name;
        uint64_t rva;
        uint32_t type;
    } stores[] = {{"game", 0x3f3de80, 151}, {"mixer", 0x3fa0028, 15}};
    for (const auto& st : stores) {
        alignas(16) static uint8_t manager[0x80];
        std::memcpy(manager, reinterpret_cast<const void*>(at(st.rva)), sizeof manager);
        std::memset(manager, 0, 0x40);
        uint64_t mgr = reinterpret_cast<uint64_t>(manager);
        MetadataStore store;
        std::vector<std::vector<uint8_t>> rels;
        for (const auto& f : files) {
            std::vector<uint8_t> rel = readFile(f);
            if (get<uint32_t>(uint64_t(rel.data())) != st.type) continue;
            g_stream.bytes = &rel;
            std::string name = f.filename().string();
            if (!load(mgr, name.c_str(), name.c_str(), 0, 0)) fatal("metadata oracle: exe did not load " + name);
            store.load(rel, name);
            rels.push_back(std::move(rel));
        }
        if (get<uint16_t>(mgr + 8) != store.chunks.size()) fatal("metadata oracle: chunk counts differ");

        std::vector<uint32_t> hashes;
        for (size_t c = 0; c < store.chunks.size(); c++) {
            const MetadataChunk& mine = store.chunks[c];
            uint64_t rec = get<uint64_t>(mgr) + c * 0x78;
            auto same = [&](const char* what, uint64_t exeAt, uint64_t exeSize, const void* p, size_t size) {
                if (exeSize == size && std::memcmp(reinterpret_cast<const void*>(exeAt), p, size) == 0) return;
                std::printf("%s chunk %zu (%s): %s differ (exe %llu bytes, port %zu)\n", st.name, c, mine.path.c_str(),
                            what, (unsigned long long)exeSize, size);
                mismatches++;
            };
            same("data", get<uint64_t>(rec + 0x10), get<uint32_t>(rec + 0x18), mine.data.data(), mine.data.size());
            same("index", get<uint64_t>(rec + 0x20), get<uint32_t>(rec + 0x1c) * 8ull, mine.index.data(),
                 mine.index.size() * 4);
            same("buckets", get<uint64_t>(rec + 0x28), 0x800, mine.buckets, sizeof mine.buckets);
            for (size_t i = 1; i < mine.index.size(); i += 2) hashes.push_back(mine.index[i]);
        }
        size_t indexed = hashes.size();
        for (int i = 0; i < 20000; i++) hashes.push_back(uint32_t(rng()));
        hashes.push_back(0);
        for (size_t i = 0; i < hashes.size(); i++) {
            uint32_t h = hashes[i], ec, eo, mc, mo;
            bool ef = find(mgr, h, &ec, &eo), mf = store.find(h, &mc, &mo);
            uint8_t type = mf ? store.chunks[mc].data[mo] : uint8_t(rng());
            for (uint8_t t : {type, uint8_t(type + 1)}) {
                uint64_t eobj = object(mgr, h, t);
                const uint8_t* mobj = store.object(h, t);
                bool same = ef == mf && ec == mc && eo == mo && (eobj == 0) == (mobj == nullptr) &&
                            (!mobj || eobj == get<uint64_t>(get<uint64_t>(mgr) + mc * 0x78 + 0x10) + mo);
                if (!same) {
                    if (mismatches < 20)
                        std::printf("%s lookup %08x type %u: exe %d chunk %u offset %#x object %d, port %d chunk %u "
                                    "offset %#x object %d\n",
                                    st.name, h, t, ef, ec, eo, eobj != 0, mf, mc, mo, mobj != nullptr);
                    mismatches++;
                }
                lookups++;
            }
            found += mf;
        }
        std::printf("%s store: %zu chunks, %zu objects, %zu data bytes\n", st.name, store.chunks.size(), indexed,
                    [&] {
                        size_t n = 0;
                        for (const auto& c : store.chunks) n += c.data.size();
                        return n;
                    }());
    }
    std::printf("audio metadata oracle: %llu lookups (%llu hashes found); %llu mismatches\n",
                (unsigned long long)lookups, (unsigned long long)found, (unsigned long long)mismatches);
    return mismatches == 0 ? 0 : 1;
}
