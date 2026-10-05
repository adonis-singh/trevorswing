// answer_words.h on hand-made blocks of two processes: which differing 8-byte words count as the same object.
#include <cstdio>
#include <cstring>
#include <vector>

#include "answer_words.h"

namespace aw = answer_words;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    failures++;
  }
}

std::vector<uint8_t> words(std::initializer_list<uint64_t> v) {
  std::vector<uint8_t> b(v.size() * 8);
  size_t i = 0;
  for (uint64_t x : v) std::memcpy(b.data() + 8 * i++, &x, 8);
  return b;
}

}  // namespace

int main() {
  constexpr uint64_t baseA = 0x6ffff0d40000, baseB = 0x6fffe2fa0000;
  // A heap object both processes dumped under one label, its first word an image pointer, at different addresses.
  const std::vector<uint8_t> objA = words({baseA + 0x5814aa0, 0x3f8000003e99999a});
  const std::vector<uint8_t> objB = words({baseB + 0x5814aa0, 0x3f8000003e99999a});
  const std::vector<uint8_t> objC = words({baseB + 0x5814aa0, 0x3f8000003e99999b});  // one float differs
  aw::Space a{baseA, {{"dk0a", {0x1a5f4680, objA}}, {"ms0", {0x1a5b9b40, objA}}}};
  aw::Space b{baseB, {{"dk0a", {0x1a6f4680, objB}}, {"ms0", {0x1a6b9b40, objC}}}};
  aw::Matcher m(a, b);
  check(m.word(7, 7, nullptr) == aw::Word::Same, "equal words");
  check(m.word(baseA + 0x5815388, baseB + 0x5815388, nullptr) == aw::Word::Image, "same image RVA");
  check(m.word(baseA + 0x5815388, baseB + 0x5815390, nullptr) == aw::Word::Differs, "different image RVA");
  check(m.word(baseA + aw::kImageSize, baseB + aw::kImageSize, nullptr) == aw::Word::Differs, "past the image");
  std::string name;
  check(m.word(0x1a5f4688, 0x1a6f4688, &name) == aw::Word::Named && name == "dk0a", "same dump offset");
  check(m.word(0x1a5f4688, 0x1a6f4680, nullptr) == aw::Word::Differs, "other dump offset");
  check(m.word(0x1a5b9b40, 0x1a6b9b40, nullptr) == aw::Word::Differs, "same label, contents differ");
  check(m.word(0x1a5a1d00, 0x1a6a1d00, nullptr) == aw::Word::Differs, "pointee not dumped");
  // Blocks: a word that is not a whole pointer pair stays a difference.
  const std::vector<uint8_t> ha = words({baseA + 0x5815388, 0x1a5f4680, 42, 0x1a5a1d00}),
                             hb = words({baseB + 0x5815388, 0x1a6f4680, 43, 0x1a6a1d00});
  const aw::Block r = m.block(ha, hb);
  check(r.image == 1 && r.named == 1 && r.differs == std::vector<uint32_t>{16, 24}, "block words");
  check(aw::Matcher(a, b).block(ha, ha).differs.empty(), "identical block");
  if (failures) return 1;
  std::printf("answer_words: PASS\n");
  return 0;
}
