// engine/include/tse/simd.h: the portable path against the x86 instructions, bit for bit. Every op runs on random
// and special inputs (NaN payloads, signalling NaNs, denormals, +-0, inf, results near the smallest normal,
// out-of-range integers) in the four MXCSR modes default 0x1f80, FTZ 0x9f80, DAZ 0x1fc0 and the game's FTZ|DAZ
// 0x9fc0; the unary float ops also run on every one of the 2^32 inputs. On x86 the arithmetic also runs with 16
// vectors live (live16), where the compiler and assembler would swap commutative operands if they could.
// Each op's outputs are hashed. On x86, --write FILE stores the native hashes (tests/simd/native_hashes.txt); built
// without the native path (another architecture, or -DTSE_SIMD_PORTABLE), the test checks the portable hashes against
// that file with --check FILE. The inputs come from a fixed-seed generator, the same on every platform.
#include "simd_test.h"

namespace simdtest {

[[gnu::noinline]] void batch(const std::vector<In>& ins, std::vector<Reg>& outs, Lane f) {
  for (size_t i = 0; i < ins.size(); ++i) outs[i] = f(ins[i]);
}

void compare(const std::string& name, const std::vector<In>& ins, int size, int nargs, Lane fn, Lane fp) {
  ++g_ops;
  std::vector<Reg> on(ins.size()), op(ins.size());
  long fails = 0;
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint32_t mode : kModes) {
    N::setcsr(mode);
    batch(ins, on, fn);
    for (const Reg& r : on) h = fnv(h, r.data(), size);
    N::setcsr(0x1f80);
    P::setcsr(mode);
    batch(ins, op, fp);
    P::setcsr(0x1f80);
    for (size_t i = 0; i < ins.size(); ++i) {
      ++g_checks;
      if (std::memcmp(on[i].data(), op[i].data(), size) == 0) continue;
      if (fails++ < 3) {
        std::printf("  %s mxcsr %04x:", name.c_str(), mode);
        for (int k = 0; k < nargs; ++k) std::printf(" %s", hex(ins[i].r[k], 16).c_str());
        std::printf(" -> native %s portable %s\n", hex(on[i], size < 4 ? 4 : size).c_str(),
                    hex(op[i], size < 4 ? 4 : size).c_str());
      }
    }
  }
  if (fails) std::printf("%s: %ld mismatches\n", name.c_str(), fails);
  g_fail += fails;
  g_hash[name] = h;
}

// ---- every float input for the unary ops ----
// The compiler may move SSE operations across an inlined setcsr, so each side runs in its own non-inlined call.
template <class T, class F>
[[gnu::noinline]] void chunk(uint64_t begin, Reg* outs, F f) {
  for (int k = 0; k < 4096; ++k) {
    const uint64_t x = begin + 4 * k;
    const uint32_t v[4] = {uint32_t(x), uint32_t(x + 1), uint32_t(x + 2), uint32_t(x + 3)};
    outs[k] = out(f(arg<T>(out(v))));
  }
}

template <class FN, class FP>
long sweep(uint32_t mode, uint64_t begin, uint64_t end, FN fn, FP fp, uint32_t* first, uint64_t* hash) {
  long fails = 0;
  std::vector<Reg> on(4096), op(4096);
  for (uint64_t x = begin; x < end; x += 4 * 4096) {
    N::setcsr(mode);
    chunk<N::f32x4>(x, on.data(), fn);
    for (const Reg& r : on) *hash = fnv(*hash, r.data(), 16);
    N::setcsr(0x1f80);
    P::setcsr(mode);
    chunk<P::f32x4>(x, op.data(), fp);
    P::setcsr(0x1f80);
    for (int k = 0; k < 4096; ++k)
      if (on[k] != op[k] && fails++ == 0) *first = uint32_t(x + 4 * k);
  }
  return fails;
}

template <class FN, class FP>
void exhaustive(const char* name, FN fn, FP fp) {
  const unsigned nt = 16;
  uint64_t h = 0xcbf29ce484222325ull;
  for (uint32_t mode : kModes) {
    std::vector<long> fails(nt);
    std::vector<uint32_t> first(nt);
    std::vector<uint64_t> hash(nt, 0xcbf29ce484222325ull);
    std::vector<std::thread> th;
    for (unsigned t = 0; t < nt; ++t)
      th.emplace_back([&, t] {
        const uint64_t span = (1ull << 32) / nt;
        fails[t] = sweep(mode, t * span, (t + 1) * span, fn, fp, &first[t], &hash[t]);
      });
    for (auto& t : th) t.join();
    long total = 0;
    for (unsigned t = 0; t < nt; ++t) {
      h = fnv(h, reinterpret_cast<const uint8_t*>(&hash[t]), 8);
      if (fails[t] && !total) std::printf("  %s mxcsr %04x: first mismatch at %08x\n", name, mode, first[t]);
      total += fails[t];
    }
    g_checks += 1ll << 30;
    if (total) std::printf("%s (all inputs) mxcsr %04x: %ld mismatching groups of 4\n", name, mode, total);
    g_fail += total;
  }
  ++g_ops;
  g_hash[std::string(name) + " (all inputs)"] = h;
}

}  // namespace simdtest

using namespace simdtest;


int main(int argc, char** argv) {
  const bool sampled = argc > 1 && std::string(argv[1]) == "--sample";
  if (sampled) { --argc; ++argv; }
  const std::string flag = argc == 3 ? argv[1] : "", file = argc == 3 ? argv[2] : "";
  if (!(argc == 1 || (argc == 3 && (flag == "--write" || flag == "--check")))) {
    std::fprintf(stderr, "usage: simd_test [--sample] [--write FILE | --check FILE]\n");
    return 2;
  }
  if (!TSE_SIMD_NATIVE && flag != "--check") {
    std::fprintf(stderr, "simd_test: without the native path only --check FILE tests anything\n");
    return 2;
  }
  Gen gen;
  std::vector<In> ins(1 << 16), few(1 << 10);
  for (In& in : ins) in = gen.make();
  for (In& in : few) in = gen.make();
  ops_load_arith(ins, few);
  ops_cmp_cvt_logic(ins, few);
  ops_shuffle_ps(ins, few);
  ops_shuffle_epi(ins, few);
  ops_blend_insert(ins, few);
  ops_int(ins, few);
  ops_scalar(ins, few);
  if (TSE_SIMD_NATIVE) high_registers(ins);
  plain_float(ins);

#define ALL(name)                                                                     \
  exhaustive(#name, [](N::f32x4 a) { return N::name(a); }, [](P::f32x4 a) { return P::name(a); })
#define ALLI(name, imm)                                                                \
  exhaustive(#name "<" #imm ">", [](N::f32x4 a) { return N::name<imm>(a); }, [](P::f32x4 a) { return P::name<imm>(a); })
  if (!sampled) {
    ALL(rcp_ps);
    ALL(rsqrt_ps);
    ALL(sqrt_ps);
    ALL(cvttps_epi32);
    ALL(cvtps_epi32);
    ALLI(round_ps, 0);
    ALLI(round_ps, 1);
    ALLI(round_ps, 2);
    ALLI(round_ps, 3);
    exhaustive(
        "cvtepi32_ps", [](N::f32x4 a) { return N::cvtepi32_ps(N::castps_si128(a)); },
        [](P::f32x4 a) { return P::cvtepi32_ps(P::castps_si128(a)); });
    exhaustive(
        "cvtss_sd", [](N::f32x4 a) { return N::cvtss_sd(N::setzero_pd(), a); },
        [](P::f32x4 a) { return P::cvtss_sd(P::setzero_pd(), a); });
    exhaustive(
        "cvtss_si32", [](N::f32x4 a) { return N::set1_epi32(N::cvtss_si32(a)); },
        [](P::f32x4 a) { return P::set1_epi32(P::cvtss_si32(a)); });
  }

  if (flag == "--write") {
    std::ofstream f(file);
    for (const auto& [name, h] : g_hash) f << std::hex << h << ' ' << name << '\n';
  }
  if (flag == "--check") {
    std::ifstream f(file);
    std::map<std::string, uint64_t> want;
    uint64_t h;
    std::string name;
    while (f >> std::hex >> h && std::getline(f >> std::ws, name)) want[name] = h;
    if (!sampled && want.size() != g_hash.size()) {
      std::printf("%s has %zu ops, the test %zu\n", file.c_str(), want.size(), g_hash.size());
      ++g_fail;
    }
    for (const auto& [op, hash] : g_hash)
      if (want.count(op) == 0 || want[op] != hash) {
        std::printf("%s: outputs differ from %s\n", op.c_str(), file.c_str());
        ++g_fail;
      }
  }
  std::printf("simd: %d ops, %ld checks, %ld mismatches -> %s\n", g_ops, g_checks, g_fail, g_fail ? "FAIL" : "PASS");
  return g_fail ? 1 : 0;
}
