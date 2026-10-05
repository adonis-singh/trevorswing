// The graph's random choices and tag sets against the exe: the xorshift step 0x307ebd0, the ranged draw 0x28f80b0,
// the variant pick 0x28f7d90, the random select node's pick 0x28dd0a0, clip group resolution 0x28f70b0 (with the
// variant history byte its group records keep) on every group of both heroes' animsets, and the tag set writes
// 0x28f3b50 / reads 0x28f3ac0 / pins 0x28daca0. Native code runs unpatched on fake records laid out as the engine
// loads them (0x28f5880); random inputs, both float modes.
#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/animgraph.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
namespace {
using namespace msm2;
using namespace msm2::animgraph;
template <class T> void put(void* p, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof v); }
template <class T> T get(const void* p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
  return v;
}
uint64_t seed = 0x5e1ec7a11ull;
uint32_t draw() {
  seed ^= seed >> 12;
  seed ^= seed << 25;
  seed ^= seed >> 27;
  return uint32_t(seed * 2685821657736338717ull >> 32);
}
std::array<uint32_t, 4> state() { return {draw(), draw(), draw(), draw() | 1}; }
std::span<const uint8_t> bytes(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

using Step = MSABI uint32_t (*)(void*);
using Range = MSABI int32_t (*)(void*, int32_t, int32_t);
using Variant = MSABI uint32_t (*)(uint8_t, const void*, uint32_t, uint32_t, uint16_t, uint32_t, void*, uint8_t);
using Select = MSABI void (*)(void*, void*, const void*, uint8_t);
using Group = MSABI uint32_t (*)(void*, const void**, uint16_t*, uint32_t, uint16_t, const void*, void*, const void*,
                                 uint8_t, const void*);
using SetTagFn = MSABI uint8_t (*)(void*, uint32_t, uint32_t);
using GetTagFn = MSABI uint32_t (*)(const void*, uint32_t);
using PinFn = MSABI uint8_t (*)(void*, uint32_t, uint8_t);

void draws(ts::Oracle& o, ts::Checker& k) {
  const auto step = o.fn<Step>(0x307ebd0);
  const auto range = o.fn<Range>(0x28f80b0);
  for (uint64_t n = 0; n != 200000; ++n) {
    auto a = state(), b = a;
    k.eq_u32(RandomStep(a.data()), step(b.data()), "xorshift step", n);
    k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "xorshift state", n);
    const int32_t lo = n % 3 ? int32_t(draw() % 64) - 8 : int32_t(draw()), hi = n % 3 ? int32_t(draw() % 64) - 8 : int32_t(draw());
    k.eq_u32(uint32_t(RandomRange(a.data(), lo, hi)), uint32_t(range(b.data(), lo, hi)), "ranged draw", n);
    k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "ranged state", n);
  }
}

void variants(ts::Oracle& o, ts::Checker& k) {
  const auto pick = o.fn<Variant>(0x28f7d90);
  for (uint64_t n = 0; n != 400000; ++n) {
    const uint32_t count = 1 + draw() % 9, stride = n % 4 ? 1 : 16;
    std::vector<uint8_t> weights(size_t(count) * stride + 512);
    uint32_t sum = 0;
    for (uint32_t i = 0; i < count; ++i) sum += weights[size_t(i) * stride] = uint8_t(draw() % (n % 5 ? 64 : 256));
    for (size_t i = 0; i < weights.size(); ++i)
      if (i % stride || i >= size_t(count) * stride) weights[i] = uint8_t(1 + draw() % 32);  // the walk past the end
    const uint8_t flags = uint8_t(draw() & 3), noCommit = uint8_t(draw() & 1);
    const uint8_t last = draw() % 3 ? uint8_t(draw() % count) : 0xff;
    // Weighted records hold their weights' sum, and more than one variant needs a nonzero one (Data::Load).
    const uint16_t total = flags & 1 ? uint16_t(draw()) : uint16_t(sum);
    if (!(flags & 1) && count > 1 && (sum == 0 || (last != 0xff && sum == weights[size_t(stride) * last]))) continue;
    auto a = state(), b = a;
    const uint32_t got = PickVariant(flags, weights.data(), stride, count, total, last, a.data(), noCommit);
    const uint32_t want = pick(flags, weights.data(), stride, count, total, last, b.data(), noCommit);
    k.eq_u32(got, want, "variant pick", n);
    k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "variant pick state", n);
  }
}

// 28dd0a0(node, instance, sync source, sync flag): a type 7 node at blob 0 whose children are type 0 nodes
// (28da200 returns for them). Only the pick (+0x30) and the generator are compared.
void selects(ts::Oracle& o, ts::Checker& k) {
  const auto select = o.fn<Select>(0x28dd0a0);
  for (uint64_t n = 0; n != 200000; ++n) {
    const uint32_t count = 1 + draw() % 7;
    std::vector<uint8_t> blob(0x400);
    blob[4] = 7;
    put<uint8_t>(blob.data(), 0x28, uint8_t(draw() & 1));
    put<uint16_t>(blob.data(), 0x2a, uint16_t(count));
    put<uint16_t>(blob.data(), 0x2c, uint16_t(0x40 / 4));
    const bool weighted = draw() & 1;
    put<uint16_t>(blob.data(), 0x2e, weighted ? uint16_t(0x80 / 4) : uint16_t(0xffff));
    put<uint16_t>(blob.data(), 0x30, uint16_t(0xffff));
    for (uint32_t i = 0; i < count; ++i) {
      put<uint16_t>(blob.data(), 0x40 + 2 * i, uint16_t((0x100 + 0x40 * i) / 4));
      put<uint16_t>(blob.data(), 0x80 + 2 * i, uint16_t(draw() % (n % 3 ? 20000 : 70000)));
    }
    auto a = state(), b = a;
    const uint16_t got = PickRandomChild(blob, 0, a.data());
    alignas(16) std::array<uint8_t, 0x470> instance{};
    put(instance.data(), 0x20, blob.data());
    put(instance.data(), 0x3b8, b.data());
    put<uint32_t>(instance.data(), 4, draw() & 0x200);
    select(blob.data(), instance.data(), nullptr, 0);
    k.eq_u32(got, get<uint16_t>(blob.data(), 0x30), "random select child", n);
    k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "random select state", n);
  }
}

// The engine's records for one hero's clip lookup: a sorted 0x18-byte table {key, kind, id, pointer}, clip objects
// {byte 4, id at +8} and 0x28f5880 group records with their entry data.
struct Lookup {
  struct Group {
    std::vector<uint8_t> record;
    std::vector<std::vector<uint32_t>> entryData;
  };
  std::vector<uint8_t> table;
  std::map<uint32_t, std::array<uint8_t, 16>> clips;
  std::map<uint32_t, Group> groups;
  std::vector<uint8_t> object;  // +0x38 table, +0x40 count
  std::map<const void*, uint32_t> clipKey;
  explicit Lookup(const Data& d) {
    std::map<uint32_t, const ClipDef*> sorted;
    for (const auto& [key, c] : d.clips)
      if (c.kind == ClipDef::Clip || c.kind == ClipDef::Group) sorted[key] = &c;
    for (const auto& [key, c] : sorted) {
      if (c->kind == ClipDef::Clip) {
        auto& o = clips[key];
        o.fill(0);
        o[0] = 4;
        put<uint64_t>(o.data(), 8, key);
        clipKey[o.data()] = key;
        continue;
      }
      Group& g = groups[key];
      g.record.assign(0x10 + 0x10 * c->group.size(), 0);
      put<uint32_t>(g.record.data(), 4, uint32_t(c->group.size()));
      put<uint16_t>(g.record.data(), 0xa, uint16_t(c->defaultEntry));
      for (const GroupEntry& e : c->group) {
        auto& w = g.entryData.emplace_back();
        for (auto [tk, tv] : e.tags) w.insert(w.end(), {tk, tv});
        w.insert(w.end(), {0xffffffffu, 0xffffffffu});
        w.insert(w.end(), e.variants.begin(), e.variants.end());
        std::vector<uint8_t> wb(e.weights);
        wb.resize((wb.size() + 3) & ~size_t(3));
        for (size_t i = 0; i < wb.size(); i += 4) w.push_back(get<uint32_t>(wb.data(), i));
      }
      for (size_t i = 0; i < c->group.size(); ++i) {
        uint8_t* r = g.record.data() + 0x10 + 0x10 * i;
        const GroupEntry& e = c->group[i];
        put(r, 0, g.entryData[i].data());
        r[8] = e.flags;
        r[9] = uint8_t(e.tags.size());
        r[0xa] = uint8_t(e.variants.size());
        r[0xb] = 0xff;
        put<uint16_t>(r, 0xe, e.weightSum);
      }
    }
    for (auto& [key, c] : sorted) {
      std::array<uint8_t, 0x18> e{};
      put(e.data(), 0, key);
      e[4] = c->kind == ClipDef::Clip ? 0 : 1;
      put<uint64_t>(e.data(), 8, key);
      put(e.data(), 0x10, c->kind == ClipDef::Clip ? static_cast<const void*>(clips[key].data())
                                                    : static_cast<const void*>(groups[key].record.data()));
      table.insert(table.end(), e.begin(), e.end());
    }
    object.assign(0x60, 0);
    put(object.data(), 0x38, table.data());
    put<uint32_t>(object.data(), 0x40, uint32_t(table.size() / 0x18));
  }
};

void groups(ts::Oracle& o, ts::Checker& k, const char* dir) {
  const auto resolve = o.fn<Group>(0x28f70b0);
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    Lookup lookup(*data);
    VariantHistory history;
    std::vector<uint32_t> keys;
    std::vector<uint32_t> tagKeys;
    for (const auto& [key, g] : lookup.groups) {
      keys.push_back(key);
      for (const GroupEntry& e : data->clips.at(key).group)
        for (auto [tk, tv] : e.tags)
          if (tk != kTagAny) tagKeys.push_back(tk);  // an entry tag keyed kTagAny (written, it is the any mode)
    }
    uint64_t resolved = 0, kept = 0, failed = 0, randomEntries = 0;
    for (uint64_t n = 0; n != 300000; ++n) {
      const uint32_t key = keys[draw() % keys.size()];
      const ClipDef& c = data->clips.at(key);
      // A tag set from the group's own entry tags (sometimes another value or another group's key), any mode or
      // empty now and then.
      TagSet tags;
      static const GroupEntry none;
      const GroupEntry& model = c.group.empty() ? none : c.group[draw() % c.group.size()];
      for (auto [tk, tv] : model.tags)
        if (draw() % 5 && (tk != kTagAny || !c.group.empty())) SetNativeTag(tags.bytes.data(), tk, draw() % 4 ? (tv == kTagAny ? draw() | 1 : tv) : draw() | 1);
      for (uint32_t i = draw() % 3; i; --i) SetNativeTag(tags.bytes.data(), tagKeys[draw() % tagKeys.size()], draw() | 1);
      // A group without entries reads its header as an entry in any mode or with an empty set (native).
      if (c.group.empty() && !tags.Count()) SetNativeTag(tags.bytes.data(), tagKeys[draw() % tagKeys.size()], draw() | 1);
      if (n % 23 == 0 && !c.group.empty()) SetNativeTag(tags.bytes.data(), kTagAny, 1);
      FingerprintTags(tags.bytes.data());
      const uint16_t prev = draw() % 3 ? uint16_t(draw() % (c.group.size() + 1)) : uint16_t(0xffff);
      const bool noCommit = draw() % 4 == 0;
      auto a = state(), b = a;
      // Equal history bytes on both sides before the call.
      auto& g = lookup.groups.at(key);
      for (size_t i = 0; i < c.group.size(); ++i) g.record[0x10 + 0x10 * i + 0xb] = history.At(key, uint32_t(i));
      const ResolvedClip got = ResolveClip(*data, history, key, tags, prev, a.data(), noCommit);
      const void* clip = nullptr;
      uint16_t entry = 0x5a5a;
      std::array<uint8_t, 0x14> sync{};
      const uint32_t status = resolve(lookup.object.data(), &clip, &entry, key, prev, tags.bytes.data(), b.data(),
                                      sync.data(), noCommit, nullptr);
      k.eq_u32(got.status, status, "group status", n);
      if (status == 0) {
        k.eq_u32(got.clip ? got.clip->key : 0, lookup.clipKey.count(clip) ? lookup.clipKey.at(clip) : 1, "group clip", n);
        k.eq_u32(got.entry, entry, "group entry", n);
      }
      k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "group state", n);
      for (size_t i = 0; i < c.group.size(); ++i)
        k.eq_u32(history.At(key, uint32_t(i)), g.record[0x10 + 0x10 * i + 0xb], "variant history", n);
      resolved += status == 0;
      kept += status == 2;
      failed += status == 1;
      randomEntries += status == 0 && entry == 0xffff;
    }
    std::printf("%s: %zu groups, %llu resolved (%llu random entries), %llu kept, %llu failed\n", hero, keys.size(),
                (unsigned long long)resolved, (unsigned long long)randomEntries, (unsigned long long)kept,
                (unsigned long long)failed);
  }
}

void tagSets(ts::Oracle& o, ts::Checker& k) {
  const auto set = o.fn<SetTagFn>(0x28f3b50);
  const auto value = o.fn<GetTagFn>(0x28f3ac0);
  const auto pin = o.fn<PinFn>(0x28daca0);
  for (uint64_t n = 0; n != 20000; ++n) {
    TagSet port, native;
    alignas(16) std::array<uint8_t, 0x470> instance{};
    uint8_t count = 0;
    std::array<uint8_t, 0x48> pins{};
    std::memset(pins.data(), 0xff, 8);
    std::memset(instance.data() + 0x370, 0xff, 8);
    put(instance.data(), 0x50, native.bytes.data());
    for (uint32_t i = 0; i != 140; ++i) {
      const uint32_t key = draw() % 9 == 0 ? kTagAny : draw() % 120, v = draw() % 3 ? draw() : 0;
      if (draw() % 4 == 0) {
        const bool on = draw() & 1;
        const uint32_t pinKey = draw() % 120;
        k.eq_u32(PinNativeTag(count, pins, port.bytes.data(), instance.data() + 0x58, pinKey, on),
                 pin(instance.data(), pinKey, on), "pin result", n);
        k.eq_u32(count, instance[0x36c], "pin count", n);
        k.eq_bytes(bytes(pins.data(), 0x48), bytes(instance.data() + 0x370, 0x48), "pins", n);
        continue;
      }
      k.eq_u32(SetNativeTag(port.bytes.data(), key, v), set(native.bytes.data(), key, v), "tag write result", n);
      k.eq_bytes(port.bytes, native.bytes, "tag set", n);
      const uint32_t probe = draw() % 120;
      k.eq_u32(NativeTagValue(port.bytes.data(), probe), value(native.bytes.data(), probe), "tag value", n);
      if (draw() % 8 == 0) {
        FingerprintTags(port.bytes.data());
        FingerprintTags(native.bytes.data());
      }
    }
  }
}
}  // namespace

int main(int argc, char** argv) {
  auto& o = ts::Oracle::get();
  // 28f3b50 / 28daca0 move entries with the installed UCRT memmove (bound like graph_binding_oracle's).
  for (const char* name : {"memmove", "memcpy", "memset"})
    if (o.exe.iat.contains(std::string("vcruntime140.dll!") + name))
      o.exe.set_import(std::string("vcruntime140.dll!") + name, reinterpret_cast<const void*>(o.ucrt.export_va(name)));
  ts::Checker k{"graph_select_oracle"};
  for (uint32_t mode : {0x1f80u, 0x9fc0u}) {
    tse::simd::setcsr(mode);
    draws(o, k);
    variants(o, k);
    selects(o, k);
    tagSets(o, k);
    if (argc > 1) groups(o, k, argv[1]);
  }
  return k.report();
}
