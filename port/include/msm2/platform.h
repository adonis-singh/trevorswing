// MSM2's PC platform answers that precede asset startup: the Nixxes settings store wrappers (nx::NxSettingsImpl
// vf4/vf5/vf10), the Steam game language (372340) and GameModeControl's language selection (vf25 374140,
// vf26 3742b0, vf32 3507b20) that sets AssetManager Audio/Text (c1431b8/c1431bc).
#pragma once
#include <cstdint>

namespace msm2::platform {
// The store's own get/set (vf11 31fad20 / vf17 31fc480): a registry-backed key map in the shipped game.
struct SettingsStore {
    virtual ~SettingsStore()=default;
    virtual bool TryGetInt(const char* key,int32_t section,int32_t& value)=0;
    virtual bool SetInt(const char* key,int32_t section,int32_t value)=0;
};
bool TryGetBool(SettingsStore&,const char* key,int32_t section,uint8_t& value);  //vf5 31fb560
// vf4 31fb5a0 / vf10 31fafe0: a missing key takes the default, which is written back; the result is SetInt's.
bool GetBoolOrDefault(SettingsStore&,const char* key,int32_t section,uint8_t& value,const uint8_t& fallback);
bool GetIntOrDefault(SettingsStore&,const char* key,int32_t section,int32_t& value,const int32_t& fallback);
uint32_t SteamLanguage(const char* steamLanguage);  //372340; null when SteamApps is unavailable
uint32_t TextLanguage(int32_t region,uint32_t language);  //374140
struct LanguageServices {
    virtual ~LanguageServices()=default;
    virtual bool AudioAvailable(uint32_t language)=0;  //2a41c80 -> ArchiveFileSystem vf17 2a43c80
};
uint32_t AudioLanguage(int32_t region,uint32_t language,LanguageServices&);  //3742b0
struct LanguageState {
    int32_t& systemLanguage;          // a0160e0, cached by 3074b00 (-1 until read)
    const uint8_t& useOverride;       // c1de857
    const int32_t& overrideLanguage;  // a028284
    const int32_t& region;            // a0160dc (3074be0)
    int32_t& audio;                   // c1431b8 AssetManager AudioLanguage
    int32_t& text;                    // c1431bc AssetManager TextLanguage
};
struct SelectionServices : LanguageServices {
    virtual const char* SteamGameLanguage()=0;  // null when SteamApps is unavailable
    virtual bool PlatformPresent()=0;           // 3176070 (c1c4998) nonnull
    virtual bool PlatformAvailable()=0;         // its vf5: NxSteamImpl+0x114
    virtual SettingsStore& Settings()=0;        // 3176060 (c1c4940)
};
void SelectLanguages(LanguageState&,SelectionServices&);  //3507b20
// Cryptography::BCryptor (vtable 5d30f58, 0x328 bytes): AES provider+8, RNG provider+0x10, key+0x18, key
// object+0x20 (0x300), object length+0x320. .data bae9030 holds two, bae9690/bae9698 point at them (29e6c40).
struct alignas(16) Cryptors { uint8_t b[0x670]{}; };
constexpr uint32_t kCryptorsRva=0xbae9030;
struct CryptoServices {
    virtual ~CryptoServices()=default;
    // BCrypt calls; results are NTSTATUS (negative fails). Handles are the platform's own.
    virtual int32_t OpenAlgorithm(void** handle,const char16_t* algorithm)=0;  //BCryptOpenAlgorithmProvider(h,alg,0,0)
    virtual int32_t ObjectLength(void* algorithm,uint32_t* length)=0;  //BCryptGetProperty(ObjectLength, 4 bytes)
    virtual int32_t SetChainingMode(void* algorithm,const char16_t* mode,uint32_t bytes)=0;  //BCryptSetProperty
    virtual int32_t GenerateKey(void* algorithm,void** key,void* object,uint32_t objectBytes,const void* secret,uint32_t bytes)=0;
};
void ConstructCryptors(Cryptors&,uint64_t imageBase);  //static initializer 25e230: 29e5dd0 for both
bool InitializeCryptor(uint8_t* cryptor,CryptoServices&);  //vf1 29e63e0
uint32_t CryptorObjectLength(uint8_t* cryptor,CryptoServices&);  //vf8 29e62d0
bool SetCryptorKey(uint8_t* cryptor,const void* secret,uint32_t bytes,CryptoServices&);  //vf10 29e6160
bool InitializeCryptors(Cryptors&,CryptoServices&);  //29e6c40 with its 16-byte key
}  // namespace msm2::platform
