#pragma once
// Replaces the SDK's nativeCaller.h: same invoke<R>(hash, args...) interface on top of shv.h.
#include <cstring>

#include "shv.h"

template <typename T>
inline void nativePush(T value) {
    static_assert(sizeof(T) <= sizeof(uint64_t));
    uint64_t v = 0;
    std::memcpy(&v, &value, sizeof(T));
    shv::nativePush64(v);
}

template <typename R, typename... Args>
inline R invoke(uint64_t hash, Args... args) {
    shv::nativeInit(hash);
    (nativePush(args), ...);
    return *reinterpret_cast<R*>(shv::nativeCall());
}
