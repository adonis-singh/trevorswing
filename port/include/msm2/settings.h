#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace msm2::settings {
// Native31514a0 reader and314ff30 token. Unwritten bytes belong to the retained parser.
struct alignas(8) Reader { uint8_t b[0xd98]{}; };
struct alignas(8) Token { uint8_t b[0x28]{}; };
struct Errors {
    virtual ~Errors() = default;
    [[noreturn]] virtual void Fatal(Reader&, const char* message) = 0;  // 3151b60
};

void DecodeEmbedded(std::span<uint8_t> text, std::array<uint8_t,32>& key);  // 322e077..322e0d0
uint32_t ProfileHash(const char* name, uint32_t length);  // 3154650 prefix
bool ProfileActive(const char* name, uint32_t length, std::span<const uint32_t> sortedProfiles);
bool NextToken(Reader&, void* token);  // 314ff30; token can alias reader+118
bool ReadNumber(Reader&, void* token);  // 31516f0
bool ReadString(Reader&, void* token, uint32_t mode);  // 31518f0
bool ReadUnit(Reader&, void* value);  // 314f7a0; optional value+10 uint64, aliasing allowed
bool ReadFilter(Reader&, std::span<const uint32_t> sortedProfiles, Errors&);  // 31521f0
}  // namespace msm2::settings
