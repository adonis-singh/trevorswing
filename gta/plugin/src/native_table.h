#pragma once
#include <cstdint>
#include <string>

// NativeDB name -> hash (generated build/native_table.cpp). Throws std::runtime_error on unknown names.
uint64_t nativeHashByName(const std::string& name);
