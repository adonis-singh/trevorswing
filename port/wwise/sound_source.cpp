#include "msm2/sound_source.h"
#include "msm2/source_pool.h"
#include "msm2/wwise_command.h"
#include "event_search.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include "tse/simd.h"

namespace msm2::audio {
uint32_t NameHash(const char* name) {
  if (!name || !*name) return 0;
  uint32_t hash = 0x811c9dc5u;
  for (const auto* p = reinterpret_cast<const unsigned char*>(name); *p; ++p) {
    const uint32_t c = *p >= 'A' && *p <= 'Z' ? *p + ('a' - 'A') : *p;
    hash = (hash * 0x1000193u) ^ c;
  }
  return hash;
}
namespace {
uint32_t Find(const SoundSource& s, uint32_t hash) {
  // 0x308e220 returns the first matching hash in native insertion order.
  for (uint32_t i = 0; i < s.count; ++i)
    if (s.parameters[i].hash == hash) return i;
  return s.count;
}
}
void SetParameter(SoundSource& s, uint32_t hash, float value, const char* name,
                  const char* context, float time, uint32_t curve, SourceParameterEnv& env) {
  if (!env.OnDirectThread()) {
    env.QueueSet(s.component, hash, value, name, context, time, curve);
    return;
  }
  const uint32_t index = Find(s, hash);
  if (index != s.count) {
    auto& p = s.parameters[index];
    // Native UCOMISS/JNE: unordered values suppress a write too, when already active.
    if (simd::comi_ss(simd::set_ss(value), simd::set_ss(p.value)).zf && (p.flags & 1)) return;
    p.flags |= 1;
    p.value = value;
    for (uint32_t i = 0; i < s.sources.size(); ++i)
      env.SetSource(s.sources[i], p.hash, value, p.name, context, time, curve);
    return;
  }
  if (s.count >= s.parameters.size()) {
    env.CapacityExceeded(s.owner, name, uint32_t(s.parameters.size()));
    return;
  }
  auto& p = s.parameters[s.count++];
  p.hash = hash;
  p.value = value;
  p.flags = 1;
  p.name = "Final-Build Game Parameter";  // native string0x812d3a8; reserved+0xc stays untouched
  for (uint32_t i = 0; i < s.sources.size(); ++i)
    env.SetSource(s.sources[i], hash, value, name, context, time, curve);
}
void ResetParameter(SoundSource& s, uint32_t hash, const char* name,
                    const char* context, float time, uint32_t curve, SourceParameterEnv& env) {
  if (!env.OnDirectThread()) {
    env.QueueReset(s.component, hash, name, context, time, curve);
    return;
  }
  const uint32_t index = Find(s, hash);
  if (index == s.count || !(s.parameters[index].flags & 1)) return;
  s.parameters[index].flags &= ~1u;
  for (uint32_t i = 0; i < s.sources.size(); ++i)
    env.ResetSource(s.sources[i], hash, name, context, time, curve);
}
void SetSwitch(SoundSource& s, uint32_t group, uint32_t value, const char* groupName,
                const char* valueName, const char* context, SourceSwitchEnv& env) {
  if (!env.OnDirectThread()) {
    env.QueueSwitch(s.component, group, value, groupName, valueName, context);
    return;
  }
  uint32_t index = 0;
  while (index < s.switchCount && s.switches[index].group != group) ++index;
  if (index < s.switchCount) {
    if (s.switches[index].value == value) return;
    s.switches[index].value = value;
  } else {
    if (s.switchCount >= s.switches.size()) {
      env.SwitchCapacityExceeded(s.owner, groupName, uint32_t(s.switches.size()));
      return;
    }
    auto& entry = s.switches[s.switchCount];
    entry.group = group;
    entry.value = value;
    entry.name = "Final-Build Switch Group";  // native string0x812d388
    entry.data[0] = 0;                       // remaining31 bytes untouched
    std::atomic_ref(s.switchCount).fetch_add(1);  // native LOCK INC publication after initialization
  }
  for (uint32_t i = 0; i < s.sources.size(); ++i)
    env.SetSwitchSource(s.sources[i], group, value, groupName, valueName, context);
}
namespace {
template<class T> T RtpcValue(const void* p,size_t offset) {
  T result;std::memcpy(&result,static_cast<const std::byte*>(p)+offset,sizeof result);return result;
}
bool KnownPolicy(const std::byte* metadata,uint32_t id,uint32_t mask) {
  if(!metadata)return false;
  const auto* rows=RtpcValue<const uint8_t*>(metadata,0x50);
  const auto index=FindEventKey(rows,RtpcValue<uint16_t>(metadata,0x3a),16,id);
  return index>=0&&(RtpcValue<uint16_t>(rows,size_t(index)*16+6)&mask);
}
}
bool SetSourceRtpc(uint32_t handle,uint32_t id,float value,const char* name,const char* context,
                   float time,uint32_t curve,SourceRtpcContext& runtime,
                   SourceRtpcDiagnosticEnv& diagnostics,wwise::AudioCommandEnv& commands) {
  SourceRtpcDiagnostic detail{SourceRtpcDiagnosticKind::MissingName,handle,id,value,time,curve,name,context};
  if(!name) {diagnostics.Diagnostic(detail);return false;}
  if(runtime.flags&0x20)return true;
  auto* source=FindPoolSource(runtime.sources,handle);
  if(!KnownPolicy(runtime.metadata,id,0x20)) {
    if(runtime.logLevel>=1) {detail.kind=SourceRtpcDiagnosticKind::InvalidId;diagnostics.Diagnostic(detail);}
    return false;
  }
  if(!source) {detail.kind=SourceRtpcDiagnosticKind::InvalidSource;diagnostics.Diagnostic(detail);return false;}
  const auto milliseconds=uint32_t(simd::cvttss_si32(simd::set_ss(std::round(simd::mul_ss(time,1000.0f)))));
  const uint32_t interpolation=curve==1?5:4;
  if(runtime.logLevel>=2) {
    if(curve>=runtime.curveNames.size())throw std::invalid_argument("native RTPC diagnostic curve name is unavailable");
    detail.kind=SourceRtpcDiagnosticKind::Set;
    detail.sourceName=RtpcValue<const char*>(source->bytes.data(),0x40);
    detail.curveName=runtime.curveNames[curve];
    diagnostics.Diagnostic(detail);
  }
  return wwise::QueueRtpcValue(runtime.commands,id,value,uint64_t(source),0,milliseconds,interpolation,0,commands)==1;
}
bool SetSourceSwitch(uint32_t handle,uint32_t group,uint32_t value,const char* groupName,const char* valueName,
                     const char* context,SourceGamesyncContext& runtime,SourceGamesyncDiagnosticEnv& diagnostics,
                     wwise::AudioCommandEnv& commands) {
  SourceGamesyncDiagnostic detail{SourceGamesyncDiagnosticKind::MissingGroupName,false,handle,group,value,groupName,valueName,context};
  if(!groupName) {if(!detail.valueName)detail.valueName="<Unknown>";diagnostics.Diagnostic(detail);return false;}
  if(!valueName) {detail.kind=SourceGamesyncDiagnosticKind::MissingValueName;diagnostics.Diagnostic(detail);return false;}
  auto* source=FindPoolSource(runtime.sources,handle);
  if(!KnownPolicy(runtime.metadata,group,8)) {detail.kind=SourceGamesyncDiagnosticKind::InvalidIds;diagnostics.Diagnostic(detail);return false;}
  if(!source) {detail.kind=SourceGamesyncDiagnosticKind::InvalidSource;diagnostics.Diagnostic(detail);return false;}
  return wwise::QueueAudioSwitch(runtime.commands,group,value,uint64_t(source),commands)==1;
}
bool ResetSourceRtpc(uint32_t handle,uint32_t id,const char* name,const char* context,float time,uint32_t curve,
                     SourceRtpcContext& runtime,SourceRtpcDiagnosticEnv& diagnostics,wwise::AudioCommandEnv& commands) {
  SourceRtpcDiagnostic detail{SourceRtpcDiagnosticKind::MissingName,handle,id,0,time,curve,name,context,nullptr,nullptr,true};
  if(!name) {diagnostics.Diagnostic(detail);return false;}
  if(runtime.flags&0x20)return true;
  auto* source=FindPoolSource(runtime.sources,handle);
  if(!KnownPolicy(runtime.metadata,id,0x20)) {
    detail.kind=SourceRtpcDiagnosticKind::InvalidId;
    detail.sourceName=source?RtpcValue<const char*>(source->bytes.data(),0x40):"<INVALID SOURCE>";
    diagnostics.Diagnostic(detail);return false;
  }
  if(!source) {detail.kind=SourceRtpcDiagnosticKind::InvalidSource;diagnostics.Diagnostic(detail);return false;}
  const auto milliseconds=uint32_t(simd::cvttss_si32(simd::set_ss(std::round(simd::mul_ss(time,1000.0f)))));
  const uint32_t interpolation=curve==1?5:4;
  detail.kind=SourceRtpcDiagnosticKind::Reset;detail.sourceName=RtpcValue<const char*>(source->bytes.data(),0x40);
  diagnostics.Diagnostic(detail);
  return wwise::QueueResetRtpc(runtime.commands,id,uint64_t(source),milliseconds,interpolation,0,commands)==1;
}
bool PostSourceTrigger(uint32_t handle,uint32_t id,const char* name,const char* context,
                       SourceTriggerContext& runtime,SourceTriggerDiagnosticEnv& diagnostics,wwise::AudioCommandEnv& commands) {
  SourceTriggerDiagnostic detail{SourceTriggerDiagnosticKind::MissingName,handle,id,name,context};
  if(!name) {diagnostics.Diagnostic(detail);return false;}
  if(!runtime.metadata||RtpcValue<uint8_t>(runtime.metadata,0x43)!=3) {
    detail.kind=SourceTriggerDiagnosticKind::InitBankUnavailable;diagnostics.Diagnostic(detail);return false;
  }
  auto* source=FindPoolSource(runtime.sources,handle);
  if(!KnownPolicy(runtime.metadata,id,1)) {detail.kind=SourceTriggerDiagnosticKind::InvalidId;diagnostics.Diagnostic(detail);return false;}
  if(!source) {detail.kind=SourceTriggerDiagnosticKind::InvalidSource;diagnostics.Diagnostic(detail);return false;}
  detail.kind=SourceTriggerDiagnosticKind::Post;detail.sourceName=RtpcValue<const char*>(source->bytes.data(),0x40);
  diagnostics.Diagnostic(detail);
  return wwise::QueueAudioTrigger(runtime.commands,id,uint64_t(source),commands)==1;
}
bool SetAudioState(uint32_t group,uint32_t value,const char* groupName,const char* valueName,const char* context,
                   SourceGamesyncContext& runtime,SourceGamesyncDiagnosticEnv& diagnostics,wwise::AudioCommandEnv& commands) {
  SourceGamesyncDiagnostic detail{SourceGamesyncDiagnosticKind::MissingGroupName,true,0,group,value,groupName,valueName,context};
  if(!groupName) {if(!detail.valueName)detail.valueName="<Unknown>";diagnostics.Diagnostic(detail);return false;}
  if(!valueName) {detail.kind=SourceGamesyncDiagnosticKind::MissingValueName;diagnostics.Diagnostic(detail);return false;}
  if(runtime.flags&0x40)return true;
  if(!KnownPolicy(runtime.metadata,group,2)||(value&&!KnownPolicy(runtime.metadata,value,4))) {
    detail.kind=SourceGamesyncDiagnosticKind::InvalidIds;diagnostics.Diagnostic(detail);return false;
  }
  detail.kind=SourceGamesyncDiagnosticKind::SetState;if(!value)detail.valueName="None";
  diagnostics.Diagnostic(detail);
  return wwise::QueueAudioState(runtime.commands,group,value,commands)==1;
}
}  // namespace msm2::audio
