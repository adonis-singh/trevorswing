// Native byte blocks from two MSM2 processes, compared word by word (tests/host/answer_diff.cpp). A host answer's
// HeroSwingConfig, swing setups and tracker carry the pointer words of the MSM2 process its tuning snapshot came
// from (gta/plugin/tools/tuning_source.py); the recording carries its own. An aligned 8-byte word that differs is the
// same object when both are image addresses with one RVA, or both lie at one offset of a dump with the same label
// whose contents are equal up to such image words. Anything else stays a difference.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace answer_words {

constexpr uint64_t kImageSize = 0xce54000;  // Spider-Man2.exe v1.131 SizeOfImage (PE optional header)

struct Dump {
  uint64_t addr;
  std::span<const uint8_t> bytes;
};

// One process: its image base and the dumps that name its heap objects, by spec label.
struct Space {
  uint64_t imageBase = 0;
  std::map<std::string, Dump> dumps;
};

inline uint64_t qword(std::span<const uint8_t> b, size_t off) {
  uint64_t v;
  std::memcpy(&v, b.data() + off, 8);
  return v;
}

inline bool imageWord(uint64_t a, uint64_t b, const Space& A, const Space& B) {
  return a - A.imageBase < kImageSize && b - B.imageBase < kImageSize && a - A.imageBase == b - B.imageBase;
}

// Equal bytes, or 8-byte words that are the same image address.
inline bool equalUpToImage(std::span<const uint8_t> a, std::span<const uint8_t> b, const Space& A, const Space& B) {
  if (a.size() != b.size()) return false;
  for (size_t o = 0; o < a.size(); o += 8) {
    const size_t n = std::min<size_t>(8, a.size() - o);
    if (std::memcmp(a.data() + o, b.data() + o, n) == 0) continue;
    if (n != 8 || !imageWord(qword(a, o), qword(b, o), A, B)) return false;
  }
  return true;
}

enum class Word { Same, Image, Named, Differs };

struct Block {
  uint32_t image = 0, named = 0;
  std::vector<uint32_t> differs;  // offsets of differing 8-byte words
  std::vector<std::string> names;  // dump label per named word
};

class Matcher {
 public:
  Matcher(const Space& a, const Space& b) : a_(a), b_(b) {}

  Word word(uint64_t a, uint64_t b, std::string* name) {
    if (a == b) return Word::Same;
    if (imageWord(a, b, a_, b_)) return Word::Image;
    for (const auto& [label, da] : a_.dumps) {
      auto it = b_.dumps.find(label);
      if (it == b_.dumps.end()) continue;
      const Dump& db = it->second;
      if (a - da.addr >= da.bytes.size() || b - db.addr >= db.bytes.size() || a - da.addr != b - db.addr) continue;
      if (!sameContents(label, da, db)) continue;
      if (name) *name = label;
      return Word::Named;
    }
    return Word::Differs;
  }

  // Aligned 8-byte words of two equally long blocks (the tail shorter than 8 compares raw).
  Block block(std::span<const uint8_t> a, std::span<const uint8_t> b) {
    Block r;
    for (size_t o = 0; o < a.size(); o += 8) {
      const size_t n = std::min<size_t>(8, a.size() - o);
      if (std::memcmp(a.data() + o, b.data() + o, n) == 0) continue;
      std::string name;
      const Word w = n == 8 ? word(qword(a, o), qword(b, o), &name) : Word::Differs;
      if (w == Word::Image) r.image++;
      else if (w == Word::Named) r.named++, r.names.push_back(name);
      else r.differs.push_back(uint32_t(o));
    }
    return r;
  }

 private:
  bool sameContents(const std::string& label, const Dump& da, const Dump& db) {
    auto it = contents_.find(label);
    if (it == contents_.end()) it = contents_.emplace(label, equalUpToImage(da.bytes, db.bytes, a_, b_)).first;
    return it->second;
  }
  const Space& a_;
  const Space& b_;
  std::map<std::string, bool> contents_;
};

}  // namespace answer_words
