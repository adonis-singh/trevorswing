// Buffer descriptors consumed by ModelManager's CreateResource2cdb260.
#pragma once
#include <cstdint>

namespace msm2::gpu {
// Raw output extents are24/56/20 bytes. Unwritten output and padding are retained.
uint32_t BufferBindFlags(const void* resourceDescription);  //2c52950
void* BufferDescription(void* output,const void* resourceDescription);  //2c52af0
void* BufferResourceDescription(void* output,const void* bufferDescription);  //2cb0410
void* HeapProperties(void* output,const uint32_t* actualHeapType);  //2cb01c0
uint32_t BufferHeapType(uint32_t actualUsage);  //2cb09c0
} //namespace msm2::gpu
