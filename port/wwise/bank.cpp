// Soundbank reader, version 145: the wwiser functions named in each comment, version 145 branches only.
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wwise_bank.h"

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what, uint32_t id) {
  std::fprintf(stderr, "msm2 wwise bank: %s (%08x)\n", what, id);
  std::abort();
}

struct Reader {
  std::span<const uint8_t> d;
  size_t p = 0;
  template <class T>
  T Get() {
    if (p + sizeof(T) > d.size()) Fail("read past the end of an object", uint32_t(p));
    T v;
    std::memcpy(&v, d.data() + p, sizeof v);
    p += sizeof v;
    return v;
  }
  uint8_t U8() { return Get<uint8_t>(); }
  uint16_t U16() { return Get<uint16_t>(); }
  uint32_t U32() { return Get<uint32_t>(); }
  int32_t S32() { return Get<int32_t>(); }
  float F32() { return Get<float>(); }
  // 7 bits per byte, most significant first, bit 7 set on all but the last
  uint32_t Var() {
    uint32_t v = 0;
    uint8_t b;
    do {
      b = U8();
      v = v << 7 | (b & 0x7f);
    } while (b & 0x80);
    return v;
  }
  std::vector<uint8_t> Bytes(size_t n) {
    if (p + n > d.size()) Fail("read past the end of an object", uint32_t(p));
    std::vector<uint8_t> v(d.begin() + p, d.begin() + p + n);
    p += n;
    return v;
  }
};

// parse_rtpc_graph
Curve ReadCurve(Reader& r, uint8_t scaling, uint32_t n) {
  Curve c{scaling, {}};
  for (uint32_t i = 0; i < n; i++) {
    const float from = r.F32(), to = r.F32();
    c.points.push_back({from, to, r.U32()});
  }
  return c;
}

// AkPropBundle_AkPropValue_unsigned_char___SetInitialParams
Props ReadPropValues(Reader& r) {
  Props p;
  const uint8_t n = r.U8();
  for (uint8_t i = 0; i < n; i++) p.values.push_back({r.U8(), 0});
  for (auto& v : p.values) v.second = r.U32();
  return p;
}

// ... then AkPropBundle_RANGED_MODIFIERS_..._SetInitialParams
Props ReadProps(Reader& r) {
  Props p = ReadPropValues(r);
  const uint8_t nr = r.U8();
  for (uint8_t i = 0; i < nr; i++) p.ranges.push_back({r.U8(), 0, 0});
  for (auto& v : p.ranges) {
    v.min = r.U32();
    v.max = r.U32();
  }
  return p;
}

// SetInitialRTPC_CAkParameterNodeBase_
std::vector<RtpcCurve> ReadRtpcs(Reader& r) {
  std::vector<RtpcCurve> v(r.U16());
  for (auto& c : v) {
    c.rtpc = r.U32();
    c.type = r.U8();
    c.accum = r.U8();
    c.param = r.Var();
    c.curveId = r.U32();
    const uint8_t scaling = r.U8();
    c.curve = ReadCurve(r, scaling, r.U16());
  }
  return v;
}

std::vector<uint32_t> ReadChildren(Reader& r) {
  std::vector<uint32_t> v(r.U32());
  for (auto& c : v) c = r.U32();
  return v;
}

std::vector<std::pair<uint32_t, uint8_t>> ReadExcept(Reader& r) {
  std::vector<std::pair<uint32_t, uint8_t>> v(r.Var());
  for (auto& e : v) {
    e.first = r.U32();
    e.second = r.U8();
  }
  return v;
}

// CAkParameterNodeBase__SetPositioningParams: 3D settings when overriding the parent and 3D; an automation path
// unless e3DPositionType (bits 5-6) is Emitter
void ReadPositioning(Reader& r, uint8_t& bits, uint8_t& bits3d) {
  bits = r.U8();
  if ((bits & 3) != 3) return;
  bits3d = r.U8();
  if (bits >> 5 & 3) {
    r.U8();
    r.S32();
    const uint32_t nvert = r.U32();
    for (uint32_t i = 0; i < nvert; i++) r.Bytes(16);
    const uint32_t nitems = r.U32();
    for (uint32_t i = 0; i < nitems; i++) r.Bytes(8);
    for (uint32_t i = 0; i < nitems; i++) r.Bytes(12);
  }
}

// CAkParameterNodeBase__SetAuxParams
void ReadAux(Reader& r, uint8_t& bits, std::array<uint32_t, 4>& aux, uint32_t& reflections) {
  bits = r.U8();
  if (bits >> 3 & 1)
    for (auto& a : aux) a = r.U32();
  reflections = r.U32();
}

// CAkStateAware__ReadStateChunk
void ReadStateChunk(Reader& r, std::vector<std::pair<uint32_t, uint8_t>>& props, std::vector<StateGroup>& groups) {
  const uint32_t nprops = r.Var();
  for (uint32_t i = 0; i < nprops; i++) {
    const uint32_t param = r.Var();
    props.push_back({param, r.U8()});
    r.U8();
  }
  groups.resize(r.Var());
  for (auto& g : groups) {
    g.group = r.U32();
    g.sync = r.U8();
    g.states.resize(r.Var());
    for (auto& s : g.states) {
      s.first = r.U32();
      s.second = r.U32();
    }
  }
}

// CAkParameterNodeBase__SetNodeBaseParams with the CAkParameterNode callbacks
NodeBase ReadNodeBase(Reader& r) {
  NodeBase b{};
  b.overrideFx = r.U8();
  const uint8_t nfx = r.U8();
  if (nfx) b.fxBypass = r.U8();
  for (uint8_t i = 0; i < nfx; i++) {
    r.U8();
    b.fx.push_back(r.U32());
    r.U8();
    r.U8();
  }
  b.overrideMetadata = r.U8();
  const uint8_t nmeta = r.U8();
  for (uint8_t i = 0; i < nmeta; i++) {
    r.U8();
    b.metadata.push_back(r.U32());
    r.U8();
  }
  b.overrideAttachment = r.U8();
  b.bus = r.U32();
  b.parent = r.U32();
  b.priorityBits = r.U8();
  b.props = ReadProps(r);
  ReadPositioning(r, b.positioning, b.positioning3d);
  ReadAux(r, b.auxBits, b.aux, b.reflectionsAux);

  // CAkParameterNode__SetAdvSettingsParams
  b.advBits = r.U8();
  b.virtualQueue = r.U8();
  b.maxInstances = r.U16();
  b.belowThreshold = r.U8();
  b.hdrBits = r.U8();
  ReadStateChunk(r, b.stateProps, b.stateGroups);
  b.rtpcs = ReadRtpcs(r);
  return b;
}

// CAkBankMgr__ReadBus: CAkBus__SetInitialValues with CAkBus__SetInitialParams, CAkBus__SetInitialFxParams (no FX
// count of its own since 136: CAkEffectSlots__SetInitialValues, then the mixer fxID_0) and
// CAkBus__SetInitialMetadataParams.
Bus ReadBus(Reader& r, Hirc type, uint32_t id) {
  Bus b{};
  b.type = type;
  b.id = id;
  b.parent = r.U32();
  if (!b.parent) b.device = r.U32();
  b.props = ReadPropValues(r);
  ReadPositioning(r, b.positioning, b.positioning3d);
  ReadAux(r, b.auxBits, b.aux, b.reflectionsAux);
  b.bits = r.U8();
  b.maxInstances = r.U16();
  b.channelConfig = r.U32();
  b.hdrBits = r.U8();
  b.recoveryTime = r.S32();
  b.maxDuckVolume = r.F32();
  b.ducks.resize(r.U32());
  for (auto& d : b.ducks) {
    d.bus = r.U32();
    d.volume = r.F32();
    d.fadeOut = r.S32();
    d.fadeIn = r.S32();
    d.curve = r.U8();
    d.prop = r.U8();
  }
  const uint8_t nfx = r.U8();
  if (nfx) r.U8();
  for (uint8_t i = 0; i < nfx; i++) {
    r.U8();
    b.fx.push_back(r.U32());
    r.U8();
    r.U8();
  }
  b.mixer = r.U32();
  r.U8();
  r.U8();  // bOverrideAttachmentParams
  const uint8_t nmeta = r.U8();
  for (uint8_t i = 0; i < nmeta; i++) {
    r.U8();
    b.metadata.push_back(r.U32());
    r.U8();
  }
  b.rtpcs = ReadRtpcs(r);
  ReadStateChunk(r, b.stateProps, b.stateGroups);
  return b;
}

// CAkBankMgr__LoadSource
Source ReadSource(Reader& r) {
  Source s;
  s.plugin = r.U32();
  s.stream = r.U8();
  s.media = r.U32();
  s.memSize = r.U32();
  s.bits = r.U8();
  if ((s.plugin & 0xf) == 2) s.params = r.Bytes(r.U32());
  return s;
}

void ReadRanSeq(Reader& r, Node& n) {
  auto& s = n.ranSeq;
  s.loop = r.U16();
  s.loopMin = r.U16();
  s.loopMax = r.U16();
  s.transition = r.F32();
  s.transitionMin = r.F32();
  s.transitionMax = r.F32();
  s.avoidRepeat = r.U16();
  s.transitionMode = r.U8();
  s.randomMode = r.U8();
  s.mode = r.U8();
  s.bits = r.U8();
  n.children = ReadChildren(r);
  s.playlist.resize(r.U16());
  for (auto& it : s.playlist) {
    it.first = r.U32();
    it.second = r.S32();
  }
}

void ReadSwitch(Reader& r, Node& n) {
  auto& s = n.sw;
  s.groupType = r.U8();
  s.group = r.U32();
  s.defaultSwitch = r.U32();
  s.continuous = r.U8();
  n.children = ReadChildren(r);
  s.packages.resize(r.U32());
  for (auto& p : s.packages) {
    p.switchId = r.U32();
    p.nodes = ReadChildren(r);
  }
  s.params.resize(r.U32());
  for (auto& p : s.params) {
    p.node = r.U32();
    p.bits = r.U8();
    p.onSwitch = r.U8();
    p.fadeOut = r.S32();
    p.fadeIn = r.S32();
  }
}

void ReadLayers(Reader& r, Node& n) {
  n.children = ReadChildren(r);
  n.layers.resize(r.U32());
  for (auto& l : n.layers) {
    l.id = r.U32();
    l.rtpcs = ReadRtpcs(r);
    l.rtpc = r.U32();
    l.rtpcType = r.U8();
    l.assoc.resize(r.U32());
    for (auto& a : l.assoc) {
      a.first = r.U32();
      a.second = ReadCurve(r, 0, r.U32());
    }
  }
  n.layerContinuous = r.U8();
}

// CAkBankMgr__ReadAction with CAkAction__Create's dispatch for version 145
Action ReadAction(Reader& r, uint32_t id) {
  Action a{};
  a.id = id;
  a.type = r.U16();
  a.target = r.U32();
  a.targetBits = r.U8();
  a.props = ReadProps(r);
  const uint8_t kind = a.type >> 8;
  switch (kind) {
    case 0x01:  // stop
    case 0x02:  // pause
    case 0x03:  // resume
      a.fade = r.U8();
      a.specific = r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x22:  // reset playlist
      a.fade = r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x04:  // play
      a.fade = r.U8();
      a.bank = r.U32();
      a.bankType = r.U32();
      break;
    case 0x06:  // mute, unmute
    case 0x07:
      a.fade = r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x08:  // set and reset pitch, volume, bus volume, LPF, HPF
    case 0x09:
    case 0x0a:
    case 0x0b:
    case 0x0c:
    case 0x0d:
    case 0x0e:
    case 0x0f:
    case 0x20:
    case 0x30:
      a.fade = r.U8();
      a.valueMeaning = r.U8();
      a.base = r.F32();
      a.min = r.F32();
      a.max = r.F32();
      a.except = ReadExcept(r);
      break;
    case 0x13:  // set and reset game parameter
    case 0x14:
      a.fade = r.U8();
      a.bypassTransition = r.U8();
      a.valueMeaning = r.U8();
      a.base = r.F32();
      a.min = r.F32();
      a.max = r.F32();
      a.except = ReadExcept(r);
      break;
    case 0x12:  // set state
    case 0x19:  // set switch
      a.group = r.U32();
      a.state = r.U32();
      break;
    case 0x1a:  // bypass FX
    case 0x1b:
    case 0x33:
    case 0x34:
    case 0x35:
    case 0x36:
    case 0x37:
      a.specific = r.U8();
      r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x31:  // set and reset FX: audio device element, slot, FX id, share set
    case 0x32:
      r.U8();
      a.specific = r.U8();
      a.group = r.U32();
      r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x1e:  // seek
      a.specific = r.U8();
      a.base = r.F32();
      a.min = r.F32();
      a.max = r.F32();
      r.U8();
      a.except = ReadExcept(r);
      break;
    case 0x10:  // use state, unuse state, event actions, break, trigger, release, play event
    case 0x11:
    case 0x15:
    case 0x16:
    case 0x17:
    case 0x1c:
    case 0x1d:
    case 0x1f:
    case 0x21:
      break;
    default:
      Fail("unknown action type", a.type);
  }
  return a;
}

Attenuation ReadAttenuation(Reader& r, uint32_t id) {
  Attenuation a{};
  a.id = id;
  a.heightSpread = r.U8();
  a.cone = r.U8();
  if (a.cone & 1)
    for (auto& f : a.coneParams) f = r.F32();
  for (auto& c : a.curveToUse) c = int8_t(r.U8());
  a.curves.resize(r.U8());
  for (auto& c : a.curves) {
    const uint8_t scaling = r.U8();
    c = ReadCurve(r, scaling, r.U16());
  }
  a.rtpcs = ReadRtpcs(r);
  return a;
}

// CAkBankMgr::ProcessGlobalSettingsChunk up to the game parameters (the state and switch groups are skipped).
void ReadGlobalSettings(Reader r, Bank& b) {
  r.U16();
  r.F32();
  r.U16();
  r.U16();
  for (uint32_t i = 0, n = r.U32(); i < n; i++) {
    r.U32();
    r.U32();
    for (uint32_t k = 0, t = r.U32(); k < t; k++) r.U32(), r.U32(), r.U32();
  }
  for (uint32_t i = 0, n = r.U32(); i < n; i++) {
    r.U32();
    r.U32();
    r.U8();
    for (uint32_t k = 0, t = r.U32(); k < t; k++) r.F32(), r.U32(), r.U32();
  }
  for (uint32_t i = 0, n = r.U32(); i < n; i++) {
    const uint32_t id = r.U32();
    GameParameter& g = b.gameParameters[id];
    g.value = r.F32();
    g.rampType = r.U32();
    g.rampUp = r.F32();
    g.rampDown = r.F32();
    g.builtIn = r.U8();
  }
}

}  // namespace

Bank ReadBank(std::span<const uint8_t> bnk) {
  Bank b{};
  std::span<const uint8_t> didx, data, hirc;
  for (size_t at = 0; at + 8 <= bnk.size();) {
    uint32_t size;
    std::memcpy(&size, &bnk[at + 4], 4);
    if (size > bnk.size() - at - 8) Fail("chunk past the end of the bank", uint32_t(at));
    const auto body = bnk.subspan(at + 8, size);
    if (!std::memcmp(&bnk[at], "BKHD", 4)) {
      Reader r{body};
      if (r.U32() != 145) Fail("bank version is not 145", 0);
      b.id = r.U32();
    }
    if (!std::memcmp(&bnk[at], "DIDX", 4)) didx = body;
    if (!std::memcmp(&bnk[at], "DATA", 4)) data = body;
    if (!std::memcmp(&bnk[at], "HIRC", 4)) hirc = body;
    if (!std::memcmp(&bnk[at], "STMG", 4)) ReadGlobalSettings(Reader{body}, b);
    at += 8 + size;
  }
  for (Reader r{didx}; r.p < didx.size();) {
    const uint32_t id = r.U32(), off = r.U32(), size = r.U32();
    if (uint64_t(off) + size > data.size()) Fail("media past the end of DATA", id);
    b.media[id] = data.subspan(off, size);
  }
  if (hirc.empty()) return b;
  Reader h{hirc};
  for (uint32_t i = 0, n = h.U32(); i < n; i++) {
    const uint8_t type = h.U8();
    const uint32_t size = h.U32();
    if (h.p + size > hirc.size()) Fail("HIRC object past the end of the chunk", uint32_t(h.p));
    Reader r{hirc.subspan(h.p, size)};
    h.p += size;
    const uint32_t id = r.U32();
    switch (Hirc(type)) {
      case Hirc::State: {
        State s{id, {}};
        s.props.resize(r.U16());
        for (auto& p : s.props) p.first = r.U16();
        for (auto& p : s.props) p.second = r.F32();
        b.states[id] = std::move(s);
        break;
      }
      case Hirc::Sound:
      case Hirc::RanSeq:
      case Hirc::Switch:
      case Hirc::ActorMixer:
      case Hirc::Layer: {
        Node n{};
        n.type = Hirc(type);
        n.id = id;
        if (n.type == Hirc::Sound) n.source = ReadSource(r);
        n.base = ReadNodeBase(r);
        if (n.type == Hirc::RanSeq) ReadRanSeq(r, n);
        if (n.type == Hirc::Switch) ReadSwitch(r, n);
        if (n.type == Hirc::ActorMixer) n.children = ReadChildren(r);
        if (n.type == Hirc::Layer) ReadLayers(r, n);
        b.nodes[id] = std::move(n);
        break;
      }
      case Hirc::Action:
        b.actions[id] = ReadAction(r, id);
        break;
      case Hirc::Event: {
        Event e{id, {}};
        e.actions.resize(r.Var());
        for (auto& a : e.actions) a = r.U32();
        b.events[id] = std::move(e);
        break;
      }
      case Hirc::Attenuation:
        b.attenuations[id] = ReadAttenuation(r, id);
        break;
      case Hirc::Bus:
      case Hirc::AuxBus:
        b.buses[id] = ReadBus(r, Hirc(type), id);
        break;
      case Hirc::Lfo:
      case Hirc::Envelope:
      case Hirc::TimeMod: {
        Modulator m{Hirc(type), id, ReadProps(r), ReadRtpcs(r)};
        b.modulators[id] = std::move(m);
        break;
      }
      default:
        b.skipped[type]++;
        continue;
    }
    if (r.p != size) Fail("HIRC object does not end at its size", id);
  }
  return b;
}

}  // namespace msm2::wwise
