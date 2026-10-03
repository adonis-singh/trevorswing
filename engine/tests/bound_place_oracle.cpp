// GTA's .ybn placement (src/physics/bounds, PlaceResource 0x9513d0 translated) against GTA's placed bounds: the
// pages of each collision.tsc resource that a memory dump holds (engine/tools/bound_pages.py: <dir>/<resource>.tsbp)
// are put at the addresses GTA had them at, placed by the translation, and compared word by word with the game's
// pages. Words that hold image addresses compare as RVAs. The game's refcount of a bound (u32 +0x3c, raised when the
// bound enters the level, after the placement) is counted apart.
//   tse_bound_place_oracle <collision.tsc> <pages dir> [--memory original_memory.bin]
// With a newer cache catalogue, original_memory supplies the recorded store's root/name hash;
// resource identity is never inferred from the expected placement bytes.
#include <sys/mman.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "gta_dump.h"
#include "tse/cache.h"
#include "../src/core/lifted/teb.h"
#include "tse/physics_bounds.h"
#include "bounds_fixture.h"

uint64_t G(uint64_t rva) { return gd::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - gd::g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "bad target %#lx at %#lx\n", (unsigned long)target, (unsigned long)site);
    std::abort();
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    std::fprintf(stderr, "unreached %#lx\n", (unsigned long)rva);
    std::abort();
}

namespace {

std::vector<uint8_t> readFile(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        std::fprintf(stderr, "no %s\n", path.c_str());
        std::exit(2);
    }
    std::vector<uint8_t> v;
    uint8_t buf[1 << 16];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, f)) > 0;) v.insert(v.end(), buf, buf + n);
    std::fclose(f);
    return v;
}

alignas(16) uint8_t g_stack[0x40000];
std::map<uint64_t,uint32_t> recordedResources;
bool resolveRecordedNames=false;
uint64_t recordedImageBase=0;

void readStoreResources(const tse::CacheFile& collision, const char* path) {
    gd::run::GameMemory memory;
    memory.open(path);
    recordedImageBase=memory.image_base;
    gd::g_live=memory.image_base;
    auto read=[&](uint64_t address,size_t size,void* output) {
        auto* bytes=static_cast<uint8_t*>(output);
        while(size) {
            const auto page=address&~0xfffull;
            if(!memory.has(page)) {
                std::fprintf(stderr,"recorded bounds store missing page %#llx\n",(unsigned long long)page);
                std::exit(2);
            }
            uint8_t data[0x1000];memory.read(page,data);
            const auto count=std::min(size,size_t(0x1000-(address&0xfff)));
            std::memcpy(bytes,data+(address&0xfff),count);
            address+=count;bytes+=count;size-=count;
        }
    };
    uint64_t pool,flags;uint32_t count,stride;
    const auto store=memory.image_base+0x3ed8d80;
    read(store+0x40,8,&pool);read(store+0x48,8,&flags);
    read(store+0x50,4,&count);read(store+0x54,4,&stride);
    std::map<uint32_t,uint32_t> byHash;
    const auto resources=collision.get<tse::fmt::YbnResource>("ybnresources");
    for(const auto& slot:collision.get<tse::fmt::BoundSlot>("boundslots"))
        if(slot.resource!=UINT32_MAX) {
            if(slot.resource>=resources.size() || (byHash.contains(slot.hash)&&byHash.at(slot.hash)!=slot.resource)) {
                std::fprintf(stderr,"ambiguous cache bounds resource hash\n");std::exit(2);
            }
            byHash[slot.hash]=slot.resource;
        }
    for(uint32_t i=0;i<count;++i) {
        uint8_t flag;read(flags+i,1,&flag);if(flag==0x81)continue;
        uint64_t root;uint32_t hash;read(pool+uint64_t(stride)*i,8,&root);read(pool+uint64_t(stride)*i+8,4,&hash);
        if(!root)continue;
        const auto entry=byHash.find(hash);if(entry==byHash.end())continue;
        if(recordedResources.contains(root)&&recordedResources.at(root)!=entry->second) {
            std::fprintf(stderr,"ambiguous recorded bounds root/name\n");std::exit(2);
        }
        recordedResources[root]=entry->second;
    }
    resolveRecordedNames=true;
    std::printf("recorded bounds store: %zu live roots resolved by actual name hash\n",recordedResources.size());
}

struct Counts {
    uint64_t equal = 0, image = 0, refcount = 0, differ = 0;
};

Counts placeAndCompare(const tse::CacheFile& collision, const std::string& pagesPath) {
    const auto want = readFile(pagesPath);
    if (want.size() < 32 || std::memcmp(want.data(), "TSBP0001", 8)) {
        std::fprintf(stderr, "%s: not a bound_pages.py file\n", pagesPath.c_str());
        std::exit(2);
    }
    uint64_t liveBase, index, count;
    std::memcpy(&liveBase, want.data() + 8, 8);
    std::memcpy(&index, want.data() + 16, 8);
    std::memcpy(&count, want.data() + 24, 8);
    const auto capturedIndex=index;
    if(resolveRecordedNames) {
        uint64_t root;
        if(want.size()<56)std::exit(2);
        if(liveBase!=recordedImageBase) {
            std::fprintf(stderr,"%s: memory belongs to a different recorded process\n",pagesPath.c_str());std::exit(2);
        }
        std::memcpy(&root,want.data()+48,8);
        const auto entry=recordedResources.find(root);
        if(entry==recordedResources.end()) {
            std::fprintf(stderr,"%s: recorded root has no authored cache resource\n",pagesPath.c_str());std::exit(2);
        }
        index=entry->second;
        std::printf("captured resource %llu -> cache resource %llu by recorded name hash\n",
                    (unsigned long long)capturedIndex,(unsigned long long)index);
    }
    const auto& res = collision.get<tse::fmt::YbnResource>("ybnresources")[index];
    const auto ybn = collision.bytes("ybndata").subspan(res.offset, res.size);
    const std::string ybnPath = collision.str(collision.get<tse::fmt::Bound>("bounds")[res.bound].name);
    auto pages = tse::bounds::resourcePages(res.systemFlags, res.graphicsFlags);
    if (pages.size() != count) {
        std::fprintf(stderr, "%s: %zu pages from the flags, %lu in %s\n", ybnPath.c_str(), pages.size(),
                     (unsigned long)count, pagesPath.c_str());
        std::exit(2);
    }
    std::vector<const uint8_t*> gameBytes;
    size_t o = 32;
    for (auto& p : pages) {
        uint64_t rec[3];
        std::memcpy(rec, want.data() + o, sizeof rec);
        if (rec[0] != p.file || rec[1] != p.size || p.file - 0x50000000 + p.size > ybn.size()) {
            std::fprintf(stderr, "%s: page %#lx does not match %s\n", ybnPath.c_str(), (unsigned long)p.file,
                         pagesPath.c_str());
            std::exit(2);
        }
        p.memory = rec[2];
        gameBytes.push_back(want.data() + o + sizeof rec);
        o += sizeof rec + p.size;
    }
    // GTA's heap blocks: a page need not start on an OS page, and two may share one
    std::vector<std::pair<uint64_t, uint64_t>> spans;
    for (const auto& p : pages) spans.push_back({p.memory & ~0xfffull, (p.memory + p.size + 0xfff) & ~0xfffull});
    std::sort(spans.begin(), spans.end());
    std::vector<std::pair<uint64_t, uint64_t>> mapped;
    for (auto [lo, hi] : spans)
        if (!mapped.empty() && lo <= mapped.back().second) mapped.back().second = std::max(mapped.back().second, hi);
        else mapped.push_back({lo, hi});
    for (auto [lo, hi] : mapped)
        if (mmap(reinterpret_cast<void*>(lo), hi - lo, PROT_READ | PROT_WRITE,
                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != reinterpret_cast<void*>(lo)) {
            std::fprintf(stderr, "cannot map %#lx\n", (unsigned long)lo);
            std::exit(2);
        }
    for (const auto& p : pages)
        std::memcpy(reinterpret_cast<void*>(p.memory), ybn.data() + (p.file - 0x50000000), p.size);
    alignas(16) static uint8_t map[tse::bounds::kResourceMapSize];
    tse::bounds::buildResourceMap(map, pages);
    std::memset(g_stack, 0, sizeof g_stack);
    LiftCpu cpu{};
    cpu.g[4]=reinterpret_cast<uint64_t>(g_stack)+sizeof g_stack-0x1000-8;
    cpu.g[8]=reinterpret_cast<uint64_t>(map);
    tse::bounds::runBounds(cpu,G(0x9513d0),reinterpret_cast<uint64_t>(gTeb));
    Counts c;
    int shown = 0;
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto* got = reinterpret_cast<const uint8_t*>(pages[i].memory);
        for (uint64_t w = 0; w < pages[i].size; w += 8) {
            uint64_t a, b;
            std::memcpy(&a, got + w, 8);
            std::memcpy(&b, gameBytes[i] + w, 8);
            const bool imageWord = b - liveBase < gd::g_exe.size && a - gd::g_exe.base == b - liveBase;
            uint64_t vt = 0;
            if (w >= 0x38) std::memcpy(&vt, got + w - 0x38, 8);
            const bool refWord = (uint32_t)a == (uint32_t)b && vt - gd::g_exe.base < gd::g_exe.size;
            if (a == b) c.equal++;
            else if (imageWord) c.image++;
            else if (refWord) c.refcount++;
            else {
                c.differ++;
                if (shown++ < 40)
                    std::printf("  %s file %#lx: translation %#018lx game %#018lx\n", ybnPath.c_str(),
                                (unsigned long)(pages[i].file + w), (unsigned long)a, (unsigned long)b);
            }
        }
    }
    for (auto [lo, hi] : mapped) munmap(reinterpret_cast<void*>(lo), hi - lo);
    std::printf("%s: %zu pages, words equal %lu, image addresses %lu, bound refcounts %lu, differ %lu\n",
                ybnPath.c_str(), pages.size(), (unsigned long)c.equal, (unsigned long)c.image,
                (unsigned long)c.refcount, (unsigned long)c.differ);
    return c;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 3 && !(argc==5&&std::strcmp(argv[3],"--memory")==0)) {
        std::fprintf(stderr, "usage: %s <collision.tsc> <pages dir> [--memory original_memory.bin]\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    gd::load_images(TSE_GTA_DUMP);
    gTlsBlock[0x638] = 1;
    useTls(reinterpret_cast<uint64_t>(gTlsBlock));
    BoundsFixture fixture;
    tse::traffic::TrafficServiceScope services(fixture);
    const tse::CacheFile collision(argv[1]);
    if(argc==5)readStoreResources(collision,argv[4]);
    std::vector<std::string> files;
    for (const auto& e : std::filesystem::directory_iterator(argv[2]))
        if (e.path().extension() == ".tsbp") files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    uint64_t differ = 0, words = 0, clean = 0;
    for (const std::string& f : files) {
        const Counts c = placeAndCompare(collision, f);
        differ += c.differ;
        clean += !c.differ;
        words += c.equal + c.image + c.refcount + c.differ;
    }
    std::printf("bound_place: %zu resources (%lu equal in every word), %lu words, %lu differ -> %s\n", files.size(),
                (unsigned long)clean, (unsigned long)words, (unsigned long)differ,
                differ || files.empty() ? "FAIL" : "PASS");
    return differ || files.empty() ? 1 : 0;
}
