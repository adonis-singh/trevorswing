#include "wwise_engine.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <future>
#include <cstddef>
#include <cstring>
#include <new>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr int kAkSuccess = 1, kAkFail = 2;

// Wwise 2022.1 low-level IO types, as MSM2's IO hook (vtable 0x812e7d0) and resolver (0x812e7a0) use them.
struct AkFileDesc {
    int64_t iFileSize;
    uint32_t uSector;
    uint32_t uCustomParamSize;
    void* pCustomParam;
    uint64_t hFile;     // MSM2 stores its file index here and at +0x20 (0x2d3f69c)
    uint64_t hFile2;
    uint32_t deviceID;  // +0x28 (0x2d3f507)
};
static_assert(offsetof(AkFileDesc, deviceID) == 0x28);
struct AkAsyncIOTransferInfo {  // MSM2's Read 0x2d3f6f0 reads position +0, requested size +0xc, buffer +0x10
    uint64_t uFilePosition;
    uint32_t uBufferSize;
    uint32_t uRequestedSize;
    void* pBuffer;
    void (*pCallback)(AkAsyncIOTransferInfo*, int);
    void* pCookie;
    void* pUserData;  // MSM2 keeps its file index here (0x2d3f721)
};
static_assert(offsetof(AkAsyncIOTransferInfo, pBuffer) == 0x10 && offsetof(AkAsyncIOTransferInfo, pCallback) == 0x18);
struct BatchIoTransferItem {
    AkFileDesc* pFileDesc;
    uint64_t ioHeuristics;  // AkIoHeuristics {float fDeadline; AkPriority priority;}
    AkAsyncIOTransferInfo* pTransferInfo;
};
static_assert(sizeof(BatchIoTransferItem) == 0x18);

// MSM2's settings for Sound::Initialize 0x2d2c090, read from its sound settings at run time (c144d48.. on a live
// msm2b, 2026-10-07): device IO memory 16 MiB, granularity 128 KiB, automatic stream buffering 220 ms, 384 concurrent
// IOs, init settings +0xc 0x80000, streaming on (c144d54 = 1), c144f00 = 0.
constexpr uint32_t kIoMemory = 0x1000000, kGranularity = 0x20000, kMaxConcurrentIo = 384, kInitC = 0x80000;
constexpr float kStmBufferMs = 220.0f;
constexpr uint32_t kBankLoadIoFloat = 0x812c4bc;  // SetBankLoadIOSettings(this float, 0x32) at 0x2d2c431

// The exe's C++ dynamic initializers the sound engine needs, by index in its initializer table: MSM2's own audio
// plugin registrations (30155 the Wwise Motion sink 0x1fb, 30157 company 80 effect 2, 30158 / 30159 company 81 sources
// 3 / 4) and every initializer of the Wwise SDK and plugin libraries (43890 .. 44207: plugin registrations into
// g_pAKPluginList, the SDK's static locks and constant tables, the plugins' tables). The next library starts at 44208.
std::vector<uint32_t> wwiseInitializers() {
    std::vector<uint32_t> v{30155, 30157, 30158, 30159};
    for (uint32_t i = 43890; i <= 44207; ++i) v.push_back(i);
    return v;
}

template <class T> T& at(uint8_t* p, size_t off) { return *reinterpret_cast<T*>(p + off); }

void freeBank(uint8_t* p) { ::operator delete[](p, std::align_val_t(16)); }

FILE* g_monitorLog = nullptr;
// AK::Monitor::LocalOutputFunc(ErrorCode, const AkOSChar* message, ErrorLevel, AkPlayingID, AkGameObjectID).
void monitorOutput(int code, const wchar_t* message, int level, uint32_t playing, uint64_t obj) {
    std::fprintf(g_monitorLog, "wwise %s %d: %ls (playing %u, object %llu)\n", level == 2 ? "error" : "message", code,
                 message, playing, static_cast<unsigned long long>(obj));
}

}  // namespace

// IAkFileLocationResolver and IAkIOHookDeferred with MSVC's vtable slot order (overloads in reverse declaration order;
// one slot for the deleting destructor). Open by file id serves streamed media: the asset 0xE000000000000000 | id
// (docs/re/wwise.md), its RIFF onwards. Reads complete on the host's IO thread, as MSM2's do on its own.
struct WwiseEngine::LowLevelIO {
    struct Resolver {
        LowLevelIO* io;
        virtual void* deletingDtor(unsigned) { return this; }
        virtual int open(uint32_t fileId, int, void*, bool& syncOpen, AkFileDesc& desc) { return io->open(fileId, syncOpen, desc); }
        virtual int openByName(const wchar_t*, int, void*, bool&, AkFileDesc&) { return kAkFail; }  // 0x2d3f4b0
        virtual int outputSearchedPathsW(void*, void*, void*, void*) { return 0; }
        virtual int outputSearchedPaths(void*, void*, void*, void*) { return 0; }
    };
    struct Hook {
        LowLevelIO* io;
        virtual void* deletingDtor(unsigned) { return this; }
        virtual int close(AkFileDesc& desc) { return io->close(desc); }
        virtual uint32_t blockSize(AkFileDesc&) { return 1; }  // 0x2d3f6c0
        virtual void deviceDesc(void*) {}
        virtual uint32_t deviceData() { return 0; }
        virtual int batchRead(uint32_t n, BatchIoTransferItem* items, void*, int* results) {
            for (uint32_t i = 0; i < n; ++i) results[i] = read(*items[i].pFileDesc, nullptr, *items[i].pTransferInfo);
            return kAkSuccess;
        }
        virtual int batchWrite(uint32_t n, BatchIoTransferItem*, void*, int* results) {
            for (uint32_t i = 0; i < n; ++i) results[i] = kAkFail;
            return kAkFail;
        }
        virtual void batchCancel(uint32_t, BatchIoTransferItem*, bool**) {}  // MSM2's Cancel 0x2d3f8d0 does nothing
        virtual int read(AkFileDesc& desc, void*, AkAsyncIOTransferInfo& info) { return io->queue(desc.hFile, info); }
        virtual int write(AkFileDesc&, void*, AkAsyncIOTransferInfo&) { return kAkFail; }
        virtual void cancel(AkFileDesc&, AkAsyncIOTransferInfo&, bool&) {}
    };

    LowLevelIO(const msm2::assets::Archives& a, FILE* log) : archives(a), log(log), archiveWork(*this), readWork(*this) {
        resolver.io = this;
        hook.io = this;
    }

    // Wwise calls open, close and read on its own threads, open while it holds the stream manager's locks, so the work
    // runs on two host threads: archive reads (opens, banks; they need more stack than Wwise's threads have, and the
    // archives are not thread-safe) and transfers, whose completion callbacks take those locks. A failure stops the
    // game with its message (nothing may unwind through the exe's frames).
    struct Worker {
        explicit Worker(LowLevelIO& io) : io(io), thread([this] { run(); }) {}
        ~Worker() {
            {
                std::lock_guard l(m);
                stop = true;
            }
            cv.notify_all();
            thread.join();
        }
        void submit(std::function<void()> job) {
            {
                std::lock_guard l(m);
                jobs.push_back(std::move(job));
            }
            cv.notify_one();
        }
        void run() {
            for (;;) {
                std::function<void()> job;
                {
                    std::unique_lock l(m);
                    cv.wait(l, [this] { return stop || !jobs.empty(); });
                    if (stop) return;
                    job = std::move(jobs.front());
                    jobs.pop_front();
                }
                try {
                    job();
                } catch (const std::exception& e) {
                    io.fatal(e.what());
                }
            }
        }
        LowLevelIO& io;
        std::mutex m;
        std::condition_variable cv;
        std::deque<std::function<void()>> jobs;
        bool stop = false;
        std::thread thread;
    };

    int open(uint32_t fileId, bool& syncOpen, AkFileDesc& desc) {
        std::promise<std::vector<uint8_t>> extracted;
        archiveWork.submit([&] {
            const std::vector<uint8_t> asset = archives.Extract(0xE000000000000000ull | fileId);
            const auto riff = std::search(asset.begin(), asset.end(), std::begin("RIFF"), std::end("RIFF") - 1);
            if (riff == asset.end()) fatal("streamed medium " + std::to_string(fileId) + " has no RIFF");
            extracted.set_value(std::vector<uint8_t>(riff, asset.end()));
        });
        std::vector<uint8_t> data = extracted.get_future().get();
        std::lock_guard l(filesMutex);
        const uint64_t h = ++lastHandle;
        desc.iFileSize = int64_t(data.size());
        desc.uSector = 0;
        desc.uCustomParamSize = 0;
        desc.pCustomParam = nullptr;
        desc.hFile = desc.hFile2 = h;
        desc.deviceID = device;
        std::fprintf(log, "open %u: %zu bytes\n", fileId, data.size());
        files[h] = std::move(data);
        syncOpen = true;
        return kAkSuccess;
    }
    int close(AkFileDesc& desc) {
        const uint64_t h = desc.hFile;
        readWork.submit([this, h] {
            std::lock_guard l(filesMutex);
            files.erase(h);
        });
        return kAkSuccess;
    }
    int queue(uint64_t h, AkAsyncIOTransferInfo& info) {
        readWork.submit([this, h, &info] {
            {
                std::lock_guard l(filesMutex);
                const auto f = files.find(h);
                if (f == files.end()) fatal("Wwise read a closed streamed medium");
                const std::vector<uint8_t>& data = f->second;
                if (info.uFilePosition > data.size()) fatal("Wwise read past a streamed medium");
                const size_t n = std::min<size_t>(info.uRequestedSize, data.size() - info.uFilePosition);
                std::memcpy(info.pBuffer, data.data() + info.uFilePosition, n);
            }
            info.pCallback(&info, kAkSuccess);
        });
        return kAkSuccess;
    }
    std::vector<uint8_t> extract(const std::string& path) {
        std::promise<std::vector<uint8_t>> extracted;
        archiveWork.submit([&] { extracted.set_value(archives.Extract(path)); });
        return extracted.get_future().get();
    }
    [[noreturn]] void fatal(const std::string& what) {
        std::fprintf(log, "fatal: %s\n", what.c_str());
        std::fflush(log);
        if (FILE* e = std::fopen("TrevorSwing.error.txt", "wb")) {
            std::fprintf(e, "MSM2 audio IO: %s\n", what.c_str());
            std::fclose(e);
        }
        std::abort();
    }

    Resolver resolver;
    Hook hook;
    uint32_t device = 0;
    const msm2::assets::Archives& archives;  // the archive thread's
    FILE* log;
    std::mutex filesMutex;
    std::unordered_map<uint64_t, std::vector<uint8_t>> files;
    uint64_t lastHandle = 0;
    Worker archiveWork, readWork;  // last: they stop before the members above go
};

WwiseEngine::WwiseEngine(const std::string& msm2Dir, const std::string& tlsDllPath, const std::string& logPath)
    : log_(std::fopen(logPath.c_str(), "w")),
      exe_(std::make_unique<ExeImage>(msm2Dir + "\\Spider-Man2.exe", tlsDllPath)),
      archives_(msm2Dir) {
    if (!log_) throw std::runtime_error("cannot write " + logPath);
    std::setvbuf(log_, nullptr, _IOLBF, 4096);
    g_monitorLog = log_;
    exe_->runInitializers(wwiseInitializers());
    io_ = std::make_unique<LowLevelIO>(archives_, log_);

    alignas(16) uint8_t mem[0x400] = {}, stm[0x400] = {}, dev[0x400] = {}, init[0x400] = {}, plat[0x400] = {},
                        music[0x400] = {};
    // Sound::Initialize's order: memory (0x2d422c0; MSM2 passes its own allocator hooks, the host Wwise's defaults),
    // stream manager and IO device (0x2d3fd70), sound engine, music engine (0x2d42530), bank IO settings.
    api<void (*)(uint8_t*)>("?GetDefaultSettings@MemoryMgr@AK@@YAXAEAUAkMemSettings@@@Z")(mem);
    if (api<int (*)(uint8_t*)>("?Init@MemoryMgr@AK@@YA?AW4AKRESULT@@PEAUAkMemSettings@@@Z")(mem) != kAkSuccess)
        throw std::runtime_error("AK::MemoryMgr::Init failed");
    api<void (*)(uint8_t*)>("?GetDefaultSettings@StreamMgr@AK@@YAXAEAUAkStreamMgrSettings@@@Z")(stm);
    if (!api<void* (*)(uint8_t*)>("?Create@StreamMgr@AK@@YAPEAVIAkStreamMgr@2@AEBUAkStreamMgrSettings@@@Z")(stm))
        throw std::runtime_error("AK::StreamMgr::Create failed");
    api<void (*)(uint8_t*)>("?GetDefaultDeviceSettings@StreamMgr@AK@@YAXAEAUAkDeviceSettings@@@Z")(dev);
    at<uint32_t>(dev, 0x08) = kIoMemory;       // 0x2d2c21b
    at<uint32_t>(dev, 0x0c) = 0x1000;
    at<uint32_t>(dev, 0x14) = kGranularity;
    at<uint32_t>(dev, 0x18) = 2;               // AK_SCHEDULER_DEFERRED_LINED_UP
    at<uint32_t>(dev, 0x1c) = 0xffffffff;
    at<uint32_t>(dev, 0x20) = 0;
    at<float>(dev, 0x28) = kStmBufferMs;
    at<uint32_t>(dev, 0x2c) = kMaxConcurrentIo;
    io_->device = api<uint32_t (*)(uint8_t*, void*)>(
        "?CreateDevice@StreamMgr@AK@@YAIAEBUAkDeviceSettings@@PEAVIAkLowLevelIOHook@12@@Z")(dev, &io_->hook);
    if (io_->device == 0xffffffff) throw std::runtime_error("AK::StreamMgr::CreateDevice failed");
    api<void (*)(void*)>("?SetFileLocationResolver@StreamMgr@AK@@YAXPEAVIAkFileLocationResolver@12@@Z")(&io_->resolver);

    api<void (*)(uint8_t*)>("?GetDefaultInitSettings@SoundEngine@AK@@YAXAEAUAkInitSettings@@@Z")(init);
    at<uint32_t>(init, 0x0c) = kInitC;  // 0x2d2c3cc; init +0x90 stays the default (c144f00 = 0)
    api<void (*)(uint8_t*)>("?GetDefaultPlatformInitSettings@SoundEngine@AK@@YAXAEAUAkPlatformInitSettings@@@Z")(plat);
    at<uint64_t>(plat, 0x08) = 0xf;  // 0x2d2c3db
    at<uint32_t>(plat, 0x14) = 2;
    at<uint32_t>(plat, 0x24) = 0;
    at<uint32_t>(init, 0x50) = 0x1000;
    at<uint32_t>(init, 0x4c) = 0x10;
    api<int (*)(uint32_t, void (*)(int, const wchar_t*, int, uint32_t, uint64_t))>(
        "?SetLocalOutput@Monitor@AK@@YA?AW4AKRESULT@@IP6AXW4ErrorCode@12@PEB_WW4ErrorLevel@12@I_K@Z@Z")(3, monitorOutput);
    if (api<int (*)(uint8_t*, uint8_t*)>(
            "?Init@SoundEngine@AK@@YA?AW4AKRESULT@@PEAUAkInitSettings@@PEAUAkPlatformInitSettings@@@Z")(init, plat) != kAkSuccess)
        throw std::runtime_error("AK::SoundEngine::Init failed");
    api<void (*)(uint8_t*)>("?GetDefaultInitSettings@MusicEngine@AK@@YAXAEAUAkMusicSettings@@@Z")(music);
    if (api<int (*)(uint8_t*)>("?Init@MusicEngine@AK@@YA?AW4AKRESULT@@PEAUAkMusicSettings@@@Z")(music) != kAkSuccess)
        throw std::runtime_error("AK::MusicEngine::Init failed");
    if (api<int (*)(float, char)>("?SetBankLoadIOSettings@SoundEngine@AK@@YA?AW4AKRESULT@@MC@Z")(
            *exe_->at<float>(kBankLoadIoFloat), 0x32) != kAkSuccess)
        throw std::runtime_error("AK::SoundEngine::SetBankLoadIOSettings failed");
    loadBank("init");
}

WwiseEngine::~WwiseEngine() {
    api<void (*)(uint64_t)>("?StopAll@SoundEngine@AK@@YAX_K@Z")(~0ull);
    api<int (*)()>("?UnregisterAllGameObj@SoundEngine@AK@@YA?AW4AKRESULT@@XZ")();
    api<int (*)()>("?ClearBanks@SoundEngine@AK@@YA?AW4AKRESULT@@XZ")();
    api<void (*)()>("?Term@MusicEngine@AK@@YAXXZ")();
    api<void (*)()>("?Term@SoundEngine@AK@@YAXXZ")();
    api<int (*)(uint32_t)>("?DestroyDevice@StreamMgr@AK@@YA?AW4AKRESULT@@I@Z")(io_->device);
    // IAkStreamMgr::Destroy, the first slot after the destructor of AK::IAkStreamMgr::m_pStreamMgr's vtable.
    void* stm = *api<void**>("?m_pStreamMgr@IAkStreamMgr@AK@@1PEAV12@EA");
    (*reinterpret_cast<void (***)(void*)>(stm))[1](stm);
    api<void (*)()>("?Term@MemoryMgr@AK@@YAXXZ")();
    io_.reset();
    banks_.clear();
    std::fclose(log_);
}

void WwiseEngine::loadBank(const std::string& name) {
    const std::vector<uint8_t> asset = io_->extract("sound\\banks\\" + name + ".soundbank");
    const auto bkhd = std::search(asset.begin(), asset.end(), std::begin("BKHD"), std::end("BKHD") - 1);
    if (bkhd == asset.end()) throw std::runtime_error("soundbank without BKHD: " + name);
    const size_t size = size_t(asset.end() - bkhd);
    // LoadBankMemoryView keeps using the memory, 16-byte aligned (AK_BANK_PLATFORM_DATA_ALIGNMENT), until unloaded.
    auto* p = static_cast<uint8_t*>(::operator new[](size, std::align_val_t(16)));
    std::copy(bkhd, asset.end(), p);
    banks_.emplace_back(p, freeBank);
    uint32_t id = 0;
    const int r = api<int (*)(const void*, uint32_t, uint32_t&)>(
        "?LoadBankMemoryView@SoundEngine@AK@@YA?AW4AKRESULT@@PEBXIAEAI@Z")(p, uint32_t(size), id);
    if (r != kAkSuccess) throw std::runtime_error("LoadBankMemoryView " + name + ": AKRESULT " + std::to_string(r));
    std::fprintf(log_, "bank %s: %zu bytes, id %u\n", name.c_str(), size, id);
}

void WwiseEngine::registerObject(uint64_t obj, const char* name) {
    if (api<int (*)(uint64_t, const char*)>("?RegisterGameObj@SoundEngine@AK@@YA?AW4AKRESULT@@_KPEBD@Z")(obj, name) != kAkSuccess)
        throw std::runtime_error(std::string("RegisterGameObj failed: ") + name);
}

void WwiseEngine::setListener(uint64_t obj) {
    api<int (*)(const uint64_t*, uint32_t)>("?SetDefaultListeners@SoundEngine@AK@@YA?AW4AKRESULT@@PEB_KI@Z")(&obj, 1);
}

void WwiseEngine::setPosition(uint64_t obj, const AkVec3& pos, const AkVec3& front, const AkVec3& up) {
    struct {  // AkWorldTransform: float front, float top, double position
        AkVec3 front, top;
        double pos[3];
    } t{front, up, {pos.x, pos.y, pos.z}};
    static_assert(sizeof t == 0x30);
    api<int (*)(uint64_t, const void*, int)>(
        "?SetPosition@SoundEngine@AK@@YA?AW4AKRESULT@@_KAEBVAkWorldTransform@@W4AkSetPositionFlags@@@Z")(obj, &t, 3);
}

uint32_t WwiseEngine::post(uint32_t event, uint64_t obj) {
    return api<uint32_t (*)(uint32_t, uint64_t, uint32_t, void*, void*, uint32_t, void*, uint32_t)>(
        "?PostEvent@SoundEngine@AK@@YAII_KIP6AXW4AkCallbackType@@PEAUAkCallbackInfo@@@ZPEAXIPEAUAkExternalSourceInfo@@I@Z")(
        event, obj, 0, nullptr, nullptr, 0, nullptr, 0);
}

void WwiseEngine::rtpc(uint32_t param, float value, uint64_t obj) {
    api<int (*)(uint32_t, float, uint64_t, int, int, bool)>(
        "?SetRTPCValue@SoundEngine@AK@@YA?AW4AKRESULT@@IM_KHW4AkCurveInterpolation@@_N@Z")(param, value, obj, 0, 4, false);
}

void WwiseEngine::setSwitch(uint32_t group, uint32_t value, uint64_t obj) {
    api<int (*)(uint32_t, uint32_t, uint64_t)>("?SetSwitch@SoundEngine@AK@@YA?AW4AKRESULT@@II_K@Z")(group, value, obj);
}

void WwiseEngine::setState(uint32_t group, uint32_t value) {
    api<int (*)(uint32_t, uint32_t)>("?SetState@SoundEngine@AK@@YA?AW4AKRESULT@@II@Z")(group, value);
}

void WwiseEngine::outputVolume(float volume) {
    // The main output: GetOutputID(shareset 0 = the init settings' main output, device 0).
    const uint64_t main = api<uint64_t (*)(uint32_t, uint32_t)>("?GetOutputID@SoundEngine@AK@@YA_KII@Z")(0, 0);
    api<int (*)(uint64_t, float)>("?SetOutputVolume@SoundEngine@AK@@YA?AW4AKRESULT@@_KM@Z")(main, volume);
}

void WwiseEngine::render() {
    if (api<int (*)(bool)>("?RenderAudio@SoundEngine@AK@@YA?AW4AKRESULT@@_N@Z")(true) != kAkSuccess)
        throw std::runtime_error("AK::SoundEngine::RenderAudio failed");
}

}  // namespace msm2host
