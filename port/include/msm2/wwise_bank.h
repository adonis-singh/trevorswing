// A Wwise 2022.1 soundbank (BKHD version 145): its media and the HIRC objects that make up the hero's sounds.
// Layouts as wwiser reads them (bnnm's wwiser/parser/wparser.py, the version 145 branches); see docs/re/wwise.md.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

namespace msm2::wwise {

enum class Hirc : uint8_t {
  State = 1,
  Sound = 2,
  Action = 3,
  Event = 4,
  RanSeq = 5,
  Switch = 6,
  ActorMixer = 7,
  Bus = 8,
  Layer = 9,
  Attenuation = 14,
  AuxBus = 18,
  Lfo = 19,
  Envelope = 20,
  TimeMod = 22,
};

struct GraphPoint {
  float from, to;
  uint32_t interp;  // AkCurveInterpolation
};

struct Curve {
  uint8_t scaling;  // AkCurveScaling
  std::vector<GraphPoint> points;
};

// AkPropBundle: AkPropID -> value (a float or an id, by property), and the randomizer ranges.
struct Props {
  struct Range {
    uint8_t id;
    uint32_t min, max;
  };
  std::vector<std::pair<uint8_t, uint32_t>> values;
  std::vector<Range> ranges;
};

struct RtpcCurve {
  uint32_t rtpc;
  uint8_t type, accum;  // AkRtpcType, AkRtpcAccum
  uint32_t param;       // AkRTPC_ParameterID
  uint32_t curveId;
  Curve curve;
};

struct StateGroup {
  uint32_t group;
  uint8_t sync;                                      // AkSyncType
  std::vector<std::pair<uint32_t, uint32_t>> states;  // state id, CAkState object id
};

// CAkParameterNodeBase::SetNodeBaseParams.
struct NodeBase {
  uint8_t overrideFx, fxBypass;
  std::vector<uint32_t> fx;
  uint8_t overrideMetadata;
  std::vector<uint32_t> metadata;
  uint8_t overrideAttachment;
  uint32_t bus, parent;
  uint8_t priorityBits;
  Props props;
  uint8_t positioning, positioning3d;  // uBitsPositioning, uBits3d (0 unless bits 0 and 1 are set)
  uint8_t auxBits;
  std::array<uint32_t, 4> aux;
  uint32_t reflectionsAux;
  uint8_t advBits, virtualQueue;
  uint16_t maxInstances;
  uint8_t belowThreshold, hdrBits;
  std::vector<std::pair<uint32_t, uint8_t>> stateProps;  // AkRTPC_ParameterID, accum type
  std::vector<StateGroup> stateGroups;
  std::vector<RtpcCurve> rtpcs;
};

struct Source {
  uint32_t plugin;  // 0x00040001 Vorbis, 0x00050001 Wwise Opus (WEM)
  uint8_t stream;   // 0 in the bank, 1 streamed, 2 prefetched
  uint32_t media, memSize;
  uint8_t bits;
  std::vector<uint8_t> params;
};

// Sound, random/sequence, switch, actor-mixer and layer containers.
struct Node {
  Hirc type;
  uint32_t id;
  NodeBase base;
  std::vector<uint32_t> children;
  Source source;
  struct {
    uint16_t loop, loopMin, loopMax;
    float transition, transitionMin, transitionMax;
    uint16_t avoidRepeat;
    uint8_t transitionMode, randomMode, mode, bits;  // AkTransitionMode, AkRandomMode, AkContainerMode
    std::vector<std::pair<uint32_t, int32_t>> playlist;  // child, weight
  } ranSeq;
  struct Package {
    uint32_t switchId;
    std::vector<uint32_t> nodes;
  };
  struct SwitchParams {
    uint32_t node;
    uint8_t bits, onSwitch;
    int32_t fadeOut, fadeIn;
  };
  struct {
    uint8_t groupType;  // 0 switch, 1 state
    uint32_t group, defaultSwitch;
    uint8_t continuous;
    std::vector<Package> packages;
    std::vector<SwitchParams> params;
  } sw;
  struct Layer {
    uint32_t id;
    std::vector<RtpcCurve> rtpcs;
    uint32_t rtpc;
    uint8_t rtpcType;
    std::vector<std::pair<uint32_t, Curve>> assoc;  // child, crossfade curve
  };
  std::vector<Layer> layers;
  uint8_t layerContinuous;
};

struct Action {
  uint32_t id;
  uint16_t type;  // AkActionType (0x0403 play, 0x0102/0x0103 stop, 0x1204 set state, 0x1901 set switch, ...)
  uint32_t target;
  uint8_t targetBits;  // bit 0: the target is a bus
  Props props;         // AkPropID 0x0f delay (ms), 0x10 transition time (ms), 0x11 probability (%)
  uint8_t fade;        // AkCurveInterpolation
  uint32_t bank, bankType;                      // play
  uint8_t specific;                             // stop, pause, resume flags
  uint8_t valueMeaning, bypassTransition;       // set prop, set game parameter
  float base, min, max;                         // set prop, set game parameter, seek
  uint32_t group, state;                        // set state, set switch
  std::vector<std::pair<uint32_t, uint8_t>> except;  // id, is bus
};

struct Event {
  uint32_t id;
  std::vector<uint32_t> actions;
};

struct State {
  uint32_t id;
  std::vector<std::pair<uint16_t, float>> props;  // AkRTPC_ParameterID, value
};

struct Attenuation {
  uint32_t id;
  uint8_t heightSpread, cone;
  std::array<float, 5> coneParams;  // inside, outside degrees, outside volume, low pass, high pass
  std::array<int8_t, 19> curveToUse;
  std::vector<Curve> curves;
  std::vector<RtpcCurve> rtpcs;
};

struct Modulator {
  Hirc type;
  uint32_t id;
  Props props;
  std::vector<RtpcCurve> rtpcs;
};

// Bus and aux bus (CAkBus::SetInitialValues).
struct Bus {
  struct Duck {
    uint32_t bus;
    float volume;
    int32_t fadeOut, fadeIn;  // ms
    uint8_t curve, prop;      // AkCurveInterpolation, AkPropID
  };
  Hirc type;
  uint32_t id;
  uint32_t parent, device;  // the parent bus; an audio device shareset for a top-level bus
  Props props;              // values only
  uint8_t positioning, positioning3d, auxBits;
  std::array<uint32_t, 4> aux;
  uint32_t reflectionsAux;
  uint8_t bits;  // 0 kill newest, 1 use virtual behavior, 2 max instances ignore parent, 3 background music
  uint16_t maxInstances;
  uint32_t channelConfig;  // bits 0-7 channels, 8-11 AkChannelConfigType, 12-31 mask
  uint8_t hdrBits;         // 0 HDR bus, 1 exponential release
  int32_t recoveryTime;
  float maxDuckVolume;
  std::vector<Duck> ducks;
  std::vector<uint32_t> fx, metadata;
  uint32_t mixer;  // fxID_0, the mixer plugin
  std::vector<std::pair<uint32_t, uint8_t>> stateProps;
  std::vector<StateGroup> stateGroups;
  std::vector<RtpcCurve> rtpcs;
};

// A game parameter's global settings (STMG's RTPCRamping, in init): its default value and how changes ramp.
struct GameParameter {
  float value;
  uint32_t rampType;  // AkTransitionRampingType: 0 none, 1 slew rate, 2 filtering over time
  float rampUp, rampDown;
  uint8_t builtIn;  // AkBuiltInParam
};

struct Bank {
  uint32_t id;
  std::unordered_map<uint32_t, GameParameter> gameParameters;
  std::unordered_map<uint32_t, std::span<const uint8_t>> media;  // DIDX: id -> bytes in DATA (of the caller's buffer)
  std::unordered_map<uint32_t, Node> nodes;
  std::unordered_map<uint32_t, Action> actions;
  std::unordered_map<uint32_t, Event> events;
  std::unordered_map<uint32_t, State> states;
  std::unordered_map<uint32_t, Attenuation> attenuations;
  std::unordered_map<uint32_t, Modulator> modulators;
  std::unordered_map<uint32_t, Bus> buses;
  std::unordered_map<uint8_t, uint32_t> skipped;  // HIRC type -> objects not read (effects, music, devices)
};

// Reads a bank from its BKHD chunk on; fatal on another version or an object that does not end at its size.
Bank ReadBank(std::span<const uint8_t> bnk);

}  // namespace msm2::wwise
