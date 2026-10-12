// The graph's random choices and tag sets against the exe: the xorshift step 0x307ebd0, the ranged draw 0x28f80b0,
// the variant pick 0x28f7d90, the random select node's pick 0x28dd0a0, clip group resolution 0x28f70b0 (with the
// variant history byte its group records keep) on every group of both heroes' animsets, a clip node key's walk through
// the animset stack 0x28f87c0 on both heroes' stacks (cases per hero and float mode: argv[2], default 250000), and
// the tag set writes 0x28f3b50 / reads 0x28f3ac0 / pins 0x28daca0. Native code runs unpatched on fake records laid out as the engine
// loads them (0x28f5880); random inputs, both float modes.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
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

// The engine's records for one animset's clip lookup: a sorted 0x18-byte table {key, kind, id, pointer}, clip objects
// {byte 4, id at +8} and 0x28f5880 group records with their entry data. keyOf: the table key of a record (a group's
// variants are keys of the same table).
struct Lookup {
  struct Group {
    std::vector<uint8_t> record;
    std::vector<std::vector<uint32_t>> entryData;
  };
  std::vector<uint8_t> table;
  std::map<uint32_t, std::array<uint8_t, 16>> clips;
  std::map<uint32_t, Group> groups;  // by ClipDef::id
  std::vector<uint8_t> object;  // +8 id, +0x38 table, +0x40 count
  std::map<const void*, uint32_t> clipId;
  template <class KeyOf> Lookup(const Data& d, const std::vector<const ClipDef*>& records, KeyOf keyOf) {
    std::map<uint32_t, const ClipDef*> sorted;
    for (const ClipDef* c : records) sorted[keyOf(*c)] = c;
    for (const auto& [key, c] : sorted) {
      if (c->kind == ClipDef::Clip) {
        auto& o = clips[key];
        o.fill(0);
        o[0] = 4;
        put<uint64_t>(o.data(), 8, key);
        clipId[o.data()] = c->id;
        continue;
      }
      Group& g = groups[c->id];
      g.record.assign(0x10 + 0x10 * c->group.size(), 0);
      put<uint32_t>(g.record.data(), 4, uint32_t(c->group.size()));
      put<uint16_t>(g.record.data(), 0xa, uint16_t(c->defaultEntry));
      for (const GroupEntry& e : c->group) {
        auto& w = g.entryData.emplace_back();
        for (auto [tk, tv] : e.tags) w.insert(w.end(), {tk, tv});
        w.insert(w.end(), {0xffffffffu, 0xffffffffu});
        for (const uint32_t v : e.variants) w.push_back(keyOf(d.clips.at(v)));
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
                                                    : static_cast<const void*>(groups[c->id].record.data()));
      table.insert(table.end(), e.begin(), e.end());
    }
    object.assign(0x60, 0);
    put(object.data(), 0x38, table.data());
    put<uint32_t>(object.data(), 0x40, uint32_t(table.size() / 0x18));
  }
  uint8_t& History(uint32_t group, size_t entry) { return groups.at(group).record[0x10 + 0x10 * entry + 0xb]; }
};

// A tag set from a group's own entry tags (sometimes another value or another group's key), any mode or empty now
// and then.
TagSet randomTags(const ClipDef& c, const std::vector<uint32_t>& tagKeys, uint64_t n) {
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
  return tags;
}

std::vector<uint32_t> entryTagKeys(const Data& d) {
  std::vector<uint32_t> out;
  for (const auto& [id, c] : d.clips)
    for (const GroupEntry& e : c.group)
      for (auto [tk, tv] : e.tags)
        if (tk != kTagAny) out.push_back(tk);  // an entry tag keyed kTagAny (written, it is the any mode)
  return out;
}

// 0x28f70b0 on every group record of both heroes, all of them in one table keyed by their ids.
void groups(ts::Oracle& o, ts::Checker& k, const char* dir) {
  const auto resolve = o.fn<Group>(0x28f70b0);
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    std::vector<const ClipDef*> records;
    for (const auto& [id, c] : data->clips)
      if (c.kind == ClipDef::Clip || c.kind == ClipDef::Group) records.push_back(&c);
    Lookup lookup(*data, records, [](const ClipDef& c) { return c.id; });
    VariantHistory history;
    std::vector<uint32_t> keys;
    for (const auto& [id, g] : lookup.groups) keys.push_back(id);
    const std::vector<uint32_t> tagKeys = entryTagKeys(*data);
    uint64_t resolved = 0, kept = 0, failed = 0, randomEntries = 0;
    for (uint64_t n = 0; n != 300000; ++n) {
      const uint32_t key = keys[draw() % keys.size()];
      const ClipDef& c = data->clips.at(key);
      const TagSet tags = randomTags(c, tagKeys, n);
      const uint16_t prev = draw() % 3 ? uint16_t(draw() % (c.group.size() + 1)) : uint16_t(0xffff);
      const bool noCommit = draw() % 4 == 0;
      auto a = state(), b = a;
      // Equal history bytes on both sides before the call.
      for (size_t i = 0; i < c.group.size(); ++i) lookup.History(key, i) = history.At(key, uint32_t(i));
      const ResolvedClip got = ResolveEntry(*data, history, c, tags, prev, a.data(), noCommit);
      const void* clip = nullptr;
      uint16_t entry = 0x5a5a;
      std::array<uint8_t, 0x14> sync{};
      const uint32_t status = resolve(lookup.object.data(), &clip, &entry, key, prev, tags.bytes.data(), b.data(),
                                      sync.data(), noCommit, nullptr);
      k.eq_u32(got.status, status, "group status", n);
      if (status == 0) {
        k.eq_u32(got.clip ? got.clip->id : 0, lookup.clipId.count(clip) ? lookup.clipId.at(clip) : 1, "group clip", n);
        k.eq_u32(got.entry, entry, "group entry", n);
      }
      k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "group state", n);
      for (size_t i = 0; i < c.group.size(); ++i)
        k.eq_u32(history.At(key, uint32_t(i)), lookup.History(key, i), "variant history", n);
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

// 0x28f87c0 on both heroes' animset stacks: per animset the records the graph data has of it (and its groups'
// variants) in a table keyed by their lookup keys; stack {u8 count, u8 count, u32 enabled mask, u32 generation,
// +0x18 entries, +0x50 no variant callback}, entries 0x30 bytes {+8 animset, +0x10 its id (animset +8), +0x20 the
// generation it was added at}. Every animset is enabled, by its mask bit or by a generation not after the node's.
void stacks(ts::Oracle& o, ts::Checker& k, const char* dir, uint64_t cases) {
  using Stack = MSABI uint32_t (*)(void*, const void**, uint16_t*, const void**, uint32_t*, uint32_t, uint16_t,
                                   const void*, void*, const void*, uint8_t, uint32_t);
  const auto resolve = o.fn<Stack>(0x28f87c0);
  for (const char* hero : {"peter", "miles"}) {
    const auto data = Data::Load(std::string(dir) + "/" + hero + ".tsag");
    std::map<uint32_t, std::vector<const ClipDef*>> byAnimset;
    for (const auto& [id, c] : data->clips) {
      if (c.kind != ClipDef::Clip && c.kind != ClipDef::Group) continue;
      byAnimset[c.animset].push_back(&c);
      for (const GroupEntry& e : c.group)
        for (const uint32_t v : e.variants) byAnimset[c.animset].push_back(&data->clips.at(v));
    }
    const uint32_t count = byAnimset.rbegin()->first + 1;
    std::vector<std::unique_ptr<Lookup>> lookups;
    for (uint32_t a = 0; a < count; ++a) {
      lookups.push_back(std::make_unique<Lookup>(*data, byAnimset[a], [](const ClipDef& c) { return c.key; }));
      put<uint64_t>(lookups.back()->object.data(), 8, 0x1000 + a);
    }
    std::vector<uint32_t> keys, chained;  // the node keys: a key's first animset's record has the key as its id
    for (const auto& [id, c] : data->clips) {
      if (c.kind == ClipDef::Missing || c.id != c.key) continue;
      keys.push_back(id);
      if (c.next != 0) chained.push_back(id);
    }
    const std::vector<uint32_t> tagKeys = entryTagKeys(*data);
    VariantHistory history;
    uint64_t resolved = 0, kept = 0, failed = 0, later = 0;
    for (uint64_t n = 0; n != cases; ++n) {
      const uint32_t key = n % 4 ? chained[draw() % chained.size()] : keys[draw() % keys.size()];
      std::vector<const ClipDef*> chain{&data->clips.at(key)};
      while (chain.back()->next != 0) chain.push_back(&data->clips.at(chain.back()->next));
      const ClipDef& model = *chain[draw() % chain.size()];
      TagSet tags = model.kind == ClipDef::Group ? randomTags(model, tagKeys, n) : randomTags(*chain[0], tagKeys, n);
      // A group without entries in the chain: no any mode and no empty set (as groups()).
      if (std::any_of(chain.begin(), chain.end(), [](const ClipDef* c) { return c->kind == ClipDef::Group && c->group.empty(); })) {
        SetNativeTag(tags.bytes.data(), kTagAny, 0);
        if (!tags.Count()) SetNativeTag(tags.bytes.data(), tagKeys[draw() % tagKeys.size()], draw() | 1);
        FingerprintTags(tags.bytes.data());
      }
      const uint16_t prev = draw() % 3 ? uint16_t(draw() % (model.group.size() + 1)) : uint16_t(0xffff);
      const bool noCommit = draw() % 4 == 0;
      const uint32_t generation = draw() % 8;
      std::vector<uint8_t> entries(0x30 * count), stack(0x60);
      uint32_t mask = 0;
      for (uint32_t a = 0; a < count; ++a) {
        uint8_t* e = entries.data() + 0x30 * a;
        put(e, 8, lookups[a]->object.data());
        put<uint64_t>(e, 0x10, 0x1000 + a);
        const bool byMask = draw() & 1;
        if (byMask) mask |= 1u << a;
        put<uint32_t>(e, 0x20, byMask ? draw() % 16 : draw() % (generation + 1));
      }
      stack[0] = stack[1] = uint8_t(count);
      put(stack.data(), 4, mask);
      put(stack.data(), 8, generation);
      put(stack.data(), 0x18, entries.data());
      auto a = state(), b = a;
      for (const ClipDef* c : chain)
        for (size_t i = 0; i < c->group.size(); ++i) lookups[c->animset]->History(c->id, i) = history.At(c->id, uint32_t(i));
      const ResolvedClip got = ResolveClip(*data, history, key, tags, prev, a.data(), noCommit);
      const void* clip = nullptr;
      const void* animset = nullptr;
      uint16_t entry = 0x5a5a;
      std::array<uint8_t, 0x14> sync{};
      const uint32_t status = resolve(stack.data(), &clip, &entry, &animset, nullptr, key, prev, tags.bytes.data(),
                                      b.data(), sync.data(), noCommit, generation);
      k.eq_u32(got.status, status, "stack status", n);
      if (status == 0) {
        uint32_t from = count;
        for (uint32_t i = 0; i < count; ++i)
          if (animset == lookups[i]->object.data()) from = i;
        k.eq_u32(from < count && lookups[from]->clipId.count(clip) ? lookups[from]->clipId.at(clip) : 1,
                 got.clip ? got.clip->id : 0, "stack clip", n);
        k.eq_u32(got.entry, entry, "stack entry", n);
        later += from != chain[0]->animset;
      }
      k.eq_bytes(bytes(a.data(), 16), bytes(b.data(), 16), "stack state", n);
      for (const ClipDef* c : chain)
        for (size_t i = 0; i < c->group.size(); ++i)
          k.eq_u32(history.At(c->id, uint32_t(i)), lookups[c->animset]->History(c->id, i), "stack variant history", n);
      resolved += status == 0;
      kept += status == 2;
      failed += status == 1;
    }
    std::printf("%s: %u animsets, %zu node keys (%zu in more than one animset), %llu cases: %llu resolved (%llu by a later animset), "
                "%llu kept, %llu failed\n", hero, count, keys.size(), chained.size(), (unsigned long long)cases,
                (unsigned long long)resolved, (unsigned long long)later, (unsigned long long)kept, (unsigned long long)failed);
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
    if (argc > 1) stacks(o, k, argv[1], argc > 2 ? std::strtoull(argv[2], nullptr, 10) : 250000);
  }
  return k.report();
}
