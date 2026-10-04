// SoundSourceComponent parameter cache and thread dispatch: 0x2d38870/0x2d38900/0x2d38590.
#pragma once
#include <cstdint>
#include <array>
#include <span>

namespace msm2::wwise { struct AudioCommandState; struct AudioCommandEnv; }
namespace msm2::audio {

uint32_t NameHash(const char* name);  // 0x307b760; native C-locale tolower then FNV1, null/empty=>0

struct SourceParameter {
  uint32_t hash;
  float value;
  uint32_t flags, reserved;
  const char* name;
};
static_assert(sizeof(SourceParameter) == 0x18);
struct SourceSwitch {
  uint32_t group, value;
  const char* name;
  std::array<uint8_t, 32> data;
};
static_assert(sizeof(SourceSwitch) == 0x30);
struct SoundSource {
  uint64_t owner;                         // component+0x10, overflow diagnostic owner
  uint32_t component;                     // component+0x1c, queued-command destination
  std::span<const uint32_t> sources;       // component+0x48, stride12, count+0x154
  std::span<SourceParameter> parameters;   // component+0x178, capacity+0x180
  uint32_t count;                         // component+0x184
  std::span<SourceSwitch> switches{};      // component+0x168, capacity+0x170
  uint32_t switchCount = 0;                // component+0x174
};
struct SourceSwitchEnv {
  virtual bool OnDirectThread() = 0;
  virtual void SetSwitchSource(uint32_t source, uint32_t group, uint32_t value,
                              const char* groupName, const char* valueName, const char* context) = 0; // 2d536a0
  virtual void QueueSwitch(uint32_t component, uint32_t group, uint32_t value,
                           const char* groupName, const char* valueName, const char* context) = 0; // 2d4c480
  virtual void SwitchCapacityExceeded(uint64_t owner, const char* name, uint32_t capacity) = 0;
};
struct SourceParameterEnv {
  // 0x30838d0 compares the current TLS thread id with global0xa018c98.
  virtual bool OnDirectThread() = 0;
  virtual void SetSource(uint32_t source, uint32_t hash, float value, const char* name,
                         const char* context, float time, uint32_t curve) = 0;  // 0x2d53300
  virtual void QueueSet(uint32_t component, uint32_t hash, float value, const char* name,
                        const char* context, float time, uint32_t curve) = 0;   // 0x2d4c400
  virtual void ResetSource(uint32_t source, uint32_t hash, const char* name,
                           const char* context, float time, uint32_t curve) = 0; // 0x2d52830
  virtual void QueueReset(uint32_t component, uint32_t hash, const char* name,
                          const char* context, float time, uint32_t curve) = 0; // 0x2d4c390
  virtual void CapacityExceeded(uint64_t owner, const char* name, uint32_t capacity) = 0;
};

void SetParameter(SoundSource&, uint32_t hash, float value, const char* name,
                  const char* context, float time, uint32_t curve, SourceParameterEnv&);
void ResetParameter(SoundSource&, uint32_t hash, const char* name,
                    const char* context, float time, uint32_t curve, SourceParameterEnv&);
void SetSwitch(SoundSource&, uint32_t group, uint32_t value, const char* groupName,
                const char* valueName, const char* context, SourceSwitchEnv&); // 2d38b30

struct SourceLocator { uint32_t source, locator, reserved; };  // component+48,stride12
static_assert(sizeof(SourceLocator) == 12);
struct SourceLocators {
  std::span<SourceLocator> entries;  // native fixed16 rows
  uint32_t count;                  // component+154
};
struct SourceLocatorEnv {
  virtual void CreateSource(uint32_t& source) = 0;  //2d37330, actual actor transform/source pools
  virtual void InitializeSwitches(uint32_t source) = 0;  //2d36320
  virtual void InitializeParameters(uint32_t source) = 0; //2d361f0
};
//2d360f0: first matching locator; new row count is visible before CreateSource. Capacity returns8001.
uint32_t AcquireLocator(SourceLocators&, uint32_t locator, SourceLocatorEnv&);
// Applies every cached row in native order, including parameter records whose active bit is clear.
void InitializeCachedSwitches(const SoundSource&, uint32_t source, const char* ownerName, SourceSwitchEnv&);
void InitializeCachedParameters(const SoundSource&, uint32_t source, const char* ownerName, SourceParameterEnv&);
void ClearCachedSwitches(const SoundSource&, uint32_t source, const char* ownerName, SourceSwitchEnv&); //2d38220

struct SourcePool;
struct SourceRtpcContext {
  uint8_t& flags; //actual9f6a5c0, bit20 suppresses backend work after name validation
  int32_t& logLevel; //actual9f6a5c4
  const std::byte*& metadata; //actual9f6aed8->metadata; native policy rows50/count3a
  std::span<const char* const> curveNames; //actual9f73fb8 diagnostic name table
  SourcePool& sources;
  wwise::AudioCommandState& commands;
};
enum class SourceRtpcDiagnosticKind { MissingName, InvalidSource, InvalidId, Set, Reset };
struct SourceRtpcDiagnostic {
  SourceRtpcDiagnosticKind kind;
  uint32_t source,id;float value,time;uint32_t curve;
  const char* name;const char* context;const char* sourceName=nullptr;const char* curveName=nullptr;
  bool reset=false;
};
struct SourceRtpcDiagnosticEnv {
  virtual void Diagnostic(const SourceRtpcDiagnostic&) = 0; //actual2d2d430/2d2f1a0 diagnostics
};
//Complete2d53300 plus2d32f90 policy query, checked source pool and4d63b20 writer; actual SourceRecord address is key.
bool SetSourceRtpc(uint32_t source,uint32_t id,float value,const char* name,const char* context,
                   float time,uint32_t curve,SourceRtpcContext&,SourceRtpcDiagnosticEnv&,wwise::AudioCommandEnv&);
bool ResetSourceRtpc(uint32_t source,uint32_t id,const char* name,const char* context,float time,uint32_t curve,
                     SourceRtpcContext&,SourceRtpcDiagnosticEnv&,wwise::AudioCommandEnv&); //complete2d52830
struct SourceGamesyncContext {
  uint8_t& flags; //actual9f6a5c0; state bypass40, switches have no bypass flag
  const std::byte*& metadata; //actual9f6aed8, native policy bits2/4/8
  SourcePool& sources;
  wwise::AudioCommandState& commands;
};
enum class SourceGamesyncDiagnosticKind { MissingGroupName,MissingValueName,InvalidSource,InvalidIds,SetState };
struct SourceGamesyncDiagnostic {
  SourceGamesyncDiagnosticKind kind;bool state;
  uint32_t source,group,value;
  const char* groupName;const char* valueName;const char* context;
};
struct SourceGamesyncDiagnosticEnv {
  virtual void Diagnostic(const SourceGamesyncDiagnostic&) = 0; //actual2d2d430/2d2f1a0
};
bool SetSourceSwitch(uint32_t source,uint32_t group,uint32_t value,const char* groupName,const char* valueName,
                     const char* context,SourceGamesyncContext&,SourceGamesyncDiagnosticEnv&,wwise::AudioCommandEnv&); //2d536a0
bool SetAudioState(uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context,
                   SourceGamesyncContext&,SourceGamesyncDiagnosticEnv&,wwise::AudioCommandEnv&); //2d53550
struct SourceTriggerContext {
  const std::byte*& metadata; //actual9f6aed8; InitBank state43 must be3, policy bit1
  SourcePool& sources;
  wwise::AudioCommandState& commands;
};
enum class SourceTriggerDiagnosticKind { MissingName,InitBankUnavailable,InvalidSource,InvalidId,Post };
struct SourceTriggerDiagnostic {
  SourceTriggerDiagnosticKind kind;uint32_t source,id;
  const char* name;const char* context;const char* sourceName=nullptr;
};
struct SourceTriggerDiagnosticEnv {
  virtual void Diagnostic(const SourceTriggerDiagnostic&) = 0; //actual2d2d430/2d2f1a0
};
bool PostSourceTrigger(uint32_t source,uint32_t id,const char* name,const char* context,
                       SourceTriggerContext&,SourceTriggerDiagnosticEnv&,wwise::AudioCommandEnv&); //complete2d53810

}  // namespace msm2::audio
