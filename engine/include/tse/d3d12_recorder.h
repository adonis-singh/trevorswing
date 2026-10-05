// Records every D3D12/DXGI call made through it, for oracles that compare the ported MSM2 graphics code's calls with
// Spider-Man2.exe's (docs/log/claude-d3d.md). The calls go on to a real implementation (normally tse::d3d12::Host()); the
// objects handed out are recording objects standing for the real ones. One line per call: the thread, the object and
// method (or export), every argument (structs field by field), then outputs, returned objects and the result. Objects are
// named "<interface>#<n>" in order of first appearance; event handles, windows and monitors "handle#n", "hwnd#n",
// "hmonitor#n"; descriptor handles "<heap>[index]"; GPU virtual addresses "<buffer>+offset"; mapped memory by resource,
// and Unmap writes the bytes written; byte blobs as hex up to 64 bytes, else size and FNV-1a 64. Two runs making the same
// calls produce the same lines. A method whose arguments are not described (raytracing, tiles, ...; the generator's
// recorder_report.txt) stops the process with its name when called.
#pragma once
#include "tse/d3d12.h"

#include <memory>
#include <string>
#include <vector>

namespace tse::d3d12 {

// The recording objects' vtables for one calling convention.
struct VtableSet {
  const void* const* const* tables;
};
const VtableSet& NativeVtables();
// Microsoft x64 calling convention (target tse_d3d12_msabi, x86-64 only): for Spider-Man2.exe's code run in an oracle.
const VtableSet& MsAbiVtables();

class Recorder {
 public:
  // One Recorder exists at a time; it must outlive every object created through it.
  Recorder(const Api& real, const VtableSet& vtables);
  ~Recorder();
  Recorder(const Recorder&) = delete;
  Recorder& operator=(const Recorder&) = delete;

  // Entry points that record (native calling convention).
  const Api& api() const;
  std::vector<std::string> lines() const;
};

// The recording entry point for an export of d3d12.dll or dxgi.dll by name ("D3D12CreateDevice", "CreateDXGIFactory2", ...),
// Microsoft x64 calling convention (tse_d3d12_msabi): what the oracle's GetProcAddress returns to the exe.
const void* MsAbiExport(const char* name);

}  // namespace tse::d3d12
