#include "exe_image.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>

namespace msm2host {

namespace {

// Spider-Man2.exe 1.131.0.0: the C++ dynamic initializer table _initterm(__xc_a, __xc_z) runs (lea rcx / rdx at
// 0x5067e4c / 0x5067e45 in __scrt_common_main_seh) and the module's onexit table __scrt_onexit_table (_onexit 0x506785c).
constexpr uint32_t kXcA = 0x529c218, kXcZ = 0x52f3260, kOnexitTable = 0xc349cc0;

// The DLLs installed next to Spider-Man2.exe (Coherent UI, HBAO+, AMD AGS, Sony's crash reporter, the Steam API): not
// loaded into GTA.
const char* const kNotLoaded[] = {"gfsdk_ssao_d3d11.win64.dll", "amd_ags_x64.dll", "crs-client.dll", "steam_api64.dll",
                                  "cohtml.windowsdesktop.dll", "cohtml_icuuc.dll"};

[[noreturn]] void trapped(const char* import) {
    if (FILE* e = std::fopen("TrevorSwing.error.txt", "wb")) {
        std::fprintf(e, "Spider-Man2.exe called the import %s, which is not hosted\n", import);
        std::fclose(e);
    }
    std::abort();
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return s;
}

template <class T> T& field(uint8_t* p, size_t off) { return *reinterpret_cast<T*>(p + off); }

}  // namespace

ExeImage::ExeImage(const std::string& exePath, const std::string& tlsDllPath) {
    std::ifstream in(exePath, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + exePath);
    const std::vector<uint8_t> file{std::istreambuf_iterator<char>(in), {}};
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(file.data());
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(file.data() + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
        throw std::runtime_error(exePath + " is not a PE32+ image");
    const IMAGE_OPTIONAL_HEADER64& opt = nt->OptionalHeader;

    base_ = static_cast<uint8_t*>(VirtualAlloc(nullptr, opt.SizeOfImage, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!base_) throw std::runtime_error("cannot reserve the Spider-Man2.exe image");
    std::memcpy(base_, file.data(), opt.SizeOfHeaders);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        std::memcpy(base_ + sec[i].VirtualAddress, file.data() + sec[i].PointerToRawData,
                    std::min(sec[i].SizeOfRawData, sec[i].Misc.VirtualSize));

    // Base relocations: only IMAGE_REL_BASED_DIR64 (and padding) in this image.
    const uint64_t delta = reinterpret_cast<uint64_t>(base_) - opt.ImageBase;
    const IMAGE_DATA_DIRECTORY& rel = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    for (uint32_t off = 0; off < rel.Size;) {
        const auto* block = at<IMAGE_BASE_RELOCATION>(rel.VirtualAddress + off);
        const auto* entry = reinterpret_cast<const uint16_t*>(block + 1);
        for (uint32_t n = (block->SizeOfBlock - sizeof *block) / 2, i = 0; i < n; ++i) {
            const uint16_t type = entry[i] >> 12;
            if (type == IMAGE_REL_BASED_DIR64)
                field<uint64_t>(base_, block->VirtualAddress + (entry[i] & 0xfff)) += delta;
            else if (type != IMAGE_REL_BASED_ABSOLUTE)
                throw std::runtime_error("Spider-Man2.exe: base relocation type " + std::to_string(type));
        }
        off += block->SizeOfBlock;
    }

    // Imports. A trap is `mov rcx, <import name>; mov rax, trapped; jmp rax`.
    struct Trap {
        uint8_t code[32];
        char name[96];
    };
    const IMAGE_DATA_DIRECTORY& imp = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    size_t trapCount = 0;
    for (auto* d = at<IMAGE_IMPORT_DESCRIPTOR>(imp.VirtualAddress); d->Name; ++d)
        for (auto* t = at<IMAGE_THUNK_DATA64>(d->OriginalFirstThunk); t->u1.AddressOfData; ++t) ++trapCount;
    auto* traps = static_cast<Trap*>(VirtualAlloc(nullptr, trapCount * sizeof(Trap), MEM_RESERVE | MEM_COMMIT,
                                                  PAGE_EXECUTE_READWRITE));
    traps_ = traps;
    size_t trapAt = 0;
    for (auto* d = at<IMAGE_IMPORT_DESCRIPTOR>(imp.VirtualAddress); d->Name; ++d) {
        const std::string dll = at<char>(d->Name);
        bool load = true;
        for (const char* n : kNotLoaded) load &= lower(dll) != n;
        const HMODULE m = load ? LoadLibraryA(dll.c_str()) : nullptr;
        auto* iat = at<IMAGE_THUNK_DATA64>(d->FirstThunk);
        for (auto* t = at<IMAGE_THUNK_DATA64>(d->OriginalFirstThunk); t->u1.AddressOfData; ++t, ++iat) {
            const bool ordinal = IMAGE_SNAP_BY_ORDINAL64(t->u1.Ordinal);
            const char* fn = ordinal ? nullptr : at<IMAGE_IMPORT_BY_NAME>(uint32_t(t->u1.AddressOfData))->Name;
            FARPROC p = m ? GetProcAddress(m, ordinal ? MAKEINTRESOURCEA(IMAGE_ORDINAL64(t->u1.Ordinal)) : fn) : nullptr;
            if (!p) {
                Trap& tr = traps[trapAt++];
                if (ordinal) std::snprintf(tr.name, sizeof tr.name, "%s!#%u", dll.c_str(), unsigned(IMAGE_ORDINAL64(t->u1.Ordinal)));
                else std::snprintf(tr.name, sizeof tr.name, "%s!%s", dll.c_str(), fn);
                const uint64_t name = reinterpret_cast<uint64_t>(tr.name), target = reinterpret_cast<uint64_t>(&trapped);
                const uint8_t code[22] = {0x48, 0xb9, 0, 0, 0, 0, 0, 0, 0, 0, 0x48, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xe0};
                std::memcpy(tr.code, code, sizeof code);
                std::memcpy(tr.code + 2, &name, 8);
                std::memcpy(tr.code + 12, &target, 8);
                p = reinterpret_cast<FARPROC>(tr.code);
            }
            iat->u1.Function = reinterpret_cast<uint64_t>(p);
        }
    }
    FlushInstructionCache(GetCurrentProcess(), traps, trapCount * sizeof(Trap));

    const IMAGE_DATA_DIRECTORY& exc = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    pdata_ = base_ + exc.VirtualAddress;
    if (!RtlAddFunctionTable(static_cast<PRUNTIME_FUNCTION>(pdata_), exc.Size / sizeof(RUNTIME_FUNCTION),
                             reinterpret_cast<DWORD64>(base_)))
        throw std::runtime_error("Spider-Man2.exe: RtlAddFunctionTable failed");

    // Implicit TLS: the slot of TrevorSwingExeTls.dll gets the exe's template, for new threads (the loader copies it)
    // and for this one (its block exists already).
    const IMAGE_DATA_DIRECTORY& tlsDir = opt.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    const auto* tls = at<IMAGE_TLS_DIRECTORY64>(tlsDir.VirtualAddress);
    const size_t raw = tls->EndAddressOfRawData - tls->StartAddressOfRawData, block = raw + tls->SizeOfZeroFill;
    const HMODULE tlsDll = LoadLibraryA(tlsDllPath.c_str());
    if (!tlsDll) throw std::runtime_error("cannot load " + tlsDllPath);
    auto* tmpl = reinterpret_cast<uint8_t*>(GetProcAddress(tlsDll, "ExeTlsTemplate"));
    const auto* index = reinterpret_cast<const ULONG*>(GetProcAddress(tlsDll, "ExeTlsIndex"));
    constexpr size_t kTemplateBytes = 0x400;  // exetls.c
    if (!tmpl || !index || block > kTemplateBytes) throw std::runtime_error("TrevorSwingExeTls.dll does not fit the exe's TLS");
    std::memset(tmpl, 0, kTemplateBytes);
    std::memcpy(tmpl, reinterpret_cast<const void*>(tls->StartAddressOfRawData), raw);
    *reinterpret_cast<ULONG*>(tls->AddressOfIndex) = *index;
    void** slots = reinterpret_cast<void**>(__readgsqword(0x58));
    std::memcpy(slots[*index], tmpl, kTemplateBytes);
}

ExeImage::~ExeImage() {
    if (onexitReady_) {
        using Execute = int(__cdecl*)(void*);
        reinterpret_cast<Execute>(GetProcAddress(GetModuleHandleA("ucrtbase.dll"), "_execute_onexit_table"))(
            at<void>(kOnexitTable));
    }
    RtlDeleteFunctionTable(static_cast<PRUNTIME_FUNCTION>(pdata_));
    VirtualFree(traps_, 0, MEM_RELEASE);
    VirtualFree(base_, 0, MEM_RELEASE);
}

void* ExeImage::exported(const char* name) const {
    const auto* nt = at<IMAGE_NT_HEADERS64>(at<IMAGE_DOS_HEADER>(0)->e_lfanew);
    const auto* ex = at<IMAGE_EXPORT_DIRECTORY>(nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    const auto* names = at<uint32_t>(ex->AddressOfNames);
    const auto* ordinals = at<uint16_t>(ex->AddressOfNameOrdinals);
    const auto* functions = at<uint32_t>(ex->AddressOfFunctions);
    for (uint32_t i = 0; i < ex->NumberOfNames; ++i)
        if (!std::strcmp(at<char>(names[i]), name)) return base_ + functions[ordinals[i]];
    throw std::runtime_error(std::string("Spider-Man2.exe does not export ") + name);
}

void ExeImage::runInitializers(const std::vector<uint32_t>& indices) {
    if (!onexitReady_) {
        using Initialize = int(__cdecl*)(void*);
        const auto init = reinterpret_cast<Initialize>(GetProcAddress(GetModuleHandleA("ucrtbase.dll"), "_initialize_onexit_table"));
        if (!init || init(at<void>(kOnexitTable)) != 0) throw std::runtime_error("_initialize_onexit_table failed");
        onexitReady_ = true;
    }
    const auto* table = at<uint64_t>(kXcA);
    const uint32_t count = (kXcZ - kXcA) / 8;
    for (uint32_t i : indices) {
        if (i >= count || !table[i]) throw std::runtime_error("Spider-Man2.exe: no initializer " + std::to_string(i));
        reinterpret_cast<void (*)()>(table[i])();
    }
}

}  // namespace msm2host
