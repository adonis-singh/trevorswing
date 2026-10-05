// The Windows processor answers MSM2 receives on this machine: GetLogicalProcessorInformationEx records and the
// processor count, built from the host's sysfs exactly as Proton's ntdll does (GE-Proton 11-3, wine
// dlls/ntdll/unix/system.c create_logical_proc_info / init_cpu_info, Linux path) for the user's launch, which sets
// no WINE_CPU_TOPOLOGY (umu GAMEID umu-2651280 is not in Proton's default_cpu_limit, no PROTON_CPU_TOPOLOGY).
#pragma once
#include <cstdint>
#include <vector>

namespace tse {
// RelationAll (0xffff): every SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX record in ntdll's order.
const std::vector<uint8_t>& HostProcessorRecords();
// GetLogicalProcessorInformationEx(relation, buffer, &length) over those records (ntdll's
// SystemLogicalProcessorInformationEx filter): false with the required length when `length` is short.
bool HostProcessorInformation(uint32_t relation,void* buffer,uint32_t& length);
// peb->NumberOfProcessors: sysconf(_SC_NPROCESSORS_ONLN), at least 1. GetSystemInfo().dwNumberOfProcessors and
// Proton's builtin msvcp140 _Thrd_hardware_concurrency (cached on first use) answer it.
uint32_t HostProcessorCount();
}  // namespace tse
