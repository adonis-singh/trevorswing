// Oracle test of msm2/web_line_events.h: WebLineEventManager 0x1032d90 / 0x1032e70 / 0x1032f50 / 0x1032180 /
// 0x10330e0 / 0x1031fd0 / 0x1032350 / 0x10320a0, WebShooterLine 0x1034080 / 0x1034e00 / 0x1033490 / 0x1034720 /
// 0x1033eb0 / 0x1033870 / 0x1034870 / 0x10347e0 / 0x1033340 and WebLineLocation 0x115fa80 / 0x115fdb0 / 0x1160100 /
// 0x11602a0 / 0x1160f90 / 0x1160f00 / 0x1161030 / 0x11610d0 / 0x115f630 / 0x1033900, the original against the port on
// random manager / line / event / location / world states. Every engine callee of the original is patched to a stub
// over one fake world (entity records and objects, components, joints, TargetData attach points, HitReactGame,
// tentacles, the rope manager and its ropes); the port's LineEngine answers from the same world. The ported callees
// (location functions, Attach, Update, Stop, Die, ...) and pure math (Mat4_Mul, BasisFromDirection, MatrixToQuat,
// 0x56db00, 0xab2790) run for real; 0x29ba730 (patched by Oracle::get) is re-stubbed with its body. Compares the manager and all line bytes, return values and the log of
// side-effecting calls (create, destroy, base reset, fire event, acquire, far point / entity / joint, release,
// tentacle spawn / shoot / retract / aim, random draws) bit for bit. Needs the game files.
// Usage: webline_events_oracle <recordings> <test set> [cases per function]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "msm2/web_line_events.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::webline;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t below(uint32_t n) { return uint32_t(next() % n); }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float wild(float a) {
    static const float k[] = {NAN, INFINITY, -INFINITY, 0.0f, -0.0f};
    return chance(3) ? k[next() % 5] : uni(-a, a);
  }
  Vec3 vec(float a) { return chance(8) ? Vec3{0, 0, 0} : Vec3{wild(a), wild(a), wild(a)}; }
  template <class T, size_t N> T pick(const T (&a)[N]) { return a[next() % N]; }
};

void need(bool ok, const char* what) {
  if (!ok) {
    std::fprintf(stderr, "webline_events_oracle: unexpected call: %s\n", what);
    std::abort();
  }
}

// ---- the fake world ----
constexpr int kRecords = 6;  // 0 the hero
constexpr int kLines = 4;  // existing lines; lines[kLines] is the one CreateLine returns
constexpr int kTentacles = 2;
constexpr int kRopes = 4;
constexpr int kAttachPoints = 18;
constexpr int kHitReact = 4;

const uint32_t kClasses[] = {kRopeManagerClass, kIronArmsClass,   kPlayableVenomClass,  kRageModeClass,
                             kWebYankClass,     kWebRushToMeleeClass, kPointerCacheClass, kHeroCharacterClass,
                             kTargetEntityClass, kTargetDataClass, kSyncedAnimClass,     kHitReactClass,
                             kBotWeaponClass,   kWeaponGameClass};
constexpr int kClassCount = sizeof kClasses / sizeof kClasses[0];
const uint32_t kJoints[] = {0, 0xaf7a521c, 0xf5e6fda9, 0x11111111, 0x7cdc4d72, 0x8e417006};
constexpr int kJointCount = 6;
const char* const kIronLocators[] = {"igLoc_ironArm_0", "igLoc_ironArm_1", "igLoc_ironArm_2"};

uint32_t RecordHandle(int i) { return uint32_t((0x10 + i) << 20 | (0x500 + i)); }
uint32_t LineHandle(int i) { return uint32_t((0x20 + i) << 20 | (0x600 + i)); }
const uint32_t kMgrHandle = 0x30u << 20 | 0x700;
uint32_t TentacleHandle(int k) { return uint32_t((0x40 + k) << 20 | (0x800 + k)); }

struct alignas(16) Record {
  uint8_t b[0xa0];  // +0 object, +8 u16, +0xc u32, +0x58 / +0x80 component lists, +0x88 u16
};
struct alignas(16) Object {
  uint8_t b[0x100];  // +0 matrix, +0x40 center, +0x5f kind, +0x78
};

struct World {
  Record rec[kRecords];
  Object obj[kRecords];
  bool has_obj[kRecords];
  bool slot_ok[kRecords];
  alignas(16) uint8_t comp[kRecords][kClassCount][0x60];
  bool comp_on[kRecords][kClassCount];
  uint32_t skel[kRecords], loc[kRecords];  // joint masks over kJoints
  Mat4 skelM[kRecords][kJointCount], locM[kRecords][kJointCount];
  // the rope manager and its ropes
  RopeManager mgr;
  Rope ropes[kRopes];
  bool mgr_reg;
  uint32_t acquire_result;
  // tentacles
  alignas(16) uint8_t tent[kTentacles][0x100];
  bool tent_reg[kTentacles];
  bool tent_target_ok[kTentacles];
  Vec3 tent_target[kTentacles];
  int spawn_tentacle;  // the tentacle 0x1460d70 returns, -1 none
  // TargetData attach points
  uint8_t ap_count;
  bool ap_on[kAttachPoints];
  alignas(16) uint8_t ap[kAttachPoints][0xc0];
  // HitReactGame
  alignas(16) uint8_t hr[kHitReact][0x20];  // +0x10 the grabbing entity's record
  uint32_t hr_n1, hr_n2;
  int hr_pick[kHitReact];
  // misc
  bool event_enabled, reattach, rage_active, bot_ready;
  uint32_t synced[4];
  Vec3 actor_pos;
  uint32_t clock;
  uint8_t ref_live;  // bit per record
  uint32_t ref_target[kRecords];
  uint64_t rand_seed;
  bool line_reg[kLines + 1];
  int iron_locator[6];  // index into kIronLocators, -1 null
};
World W;

struct Set {
  WebLineEventManager m;
  WebShooterLine lines[kLines + 1];
};
Set g_exe, g_port;
Set* S = nullptr;

// ---- the call log ----
struct Call {
  uint32_t op;
  uint64_t a[7];
  bool operator==(const Call& o) const { return op == o.op && std::memcmp(a, o.a, sizeof a) == 0; }
};
std::vector<Call> g_exe_log, g_port_log;
std::vector<Call>* L = nullptr;
enum : uint32_t {
  kCreate = 1, kDestroy, kReset, kFire, kAcquire, kFarPoint, kFarEntity, kFarJoint, kReleaseHandle, kRelease,
  kSpawnTentacle, kShoot, kRetract, kAimPoint, kAimEntity, kAimJoint, kAim, kRandom
};
uint64_t fbits(float f) { return std::bit_cast<uint32_t>(f); }
void Log(uint32_t op, std::initializer_list<uint64_t> args) {
  Call c{op, {}};
  int i = 0;
  for (uint64_t v : args) c.a[i++] = v;
  L->push_back(c);
}
uint64_t rand_state;
uint32_t NextRandom() {
  rand_state = rand_state * 6364136223846793005ull + 1442695040888963407ull;
  return uint32_t(rand_state >> 32);
}

int RecordIndex(const void* p) {
  for (int i = 0; i < kRecords; i++)
    if (p == &W.rec[i]) return i;
  return -1;
}
int ObjectIndex(const void* p) {
  for (int i = 0; i < kRecords; i++)
    if (p == &W.obj[i]) return i;
  return -1;
}
int ResolveRecord(uint32_t h) {
  for (int i = 0; i < kRecords; i++)
    if (W.slot_ok[i] && RecordHandle(i) == h) return i;
  return -1;
}
uint64_t LineIndex(const void* p) {
  for (int i = 0; i <= kLines; i++)
    if (p == &S->lines[i]) return uint64_t(i);
  return 99;
}
uint64_t HandleOwner(const uint32_t* h) {  // the line whose +0xb4 h is
  for (int i = 0; i <= kLines; i++)
    if (h == &S->lines[i].rope) return uint64_t(i);
  return 99;
}
int ClassIndex(uint32_t cls) {
  for (int c = 0; c < kClassCount; c++)
    if (kClasses[c] == cls) return c;
  return -1;
}
void* ComponentPtr(int r, int c) {
  if (r < 0 || c < 0 || !W.comp_on[r][c]) return nullptr;
  if (r == 0 && kClasses[c] == kRopeManagerClass) return &W.mgr;
  return W.comp[r][c];
}
int TentacleIndex(const void* p) {
  for (int k = 0; k < kTentacles; k++)
    if (p == W.tent[k]) return k;
  return -1;
}
void* HandleObject(uint32_t h) {  // 0x29bd7b0
  for (int i = 0; i <= kLines; i++)
    if (W.line_reg[i] && LineHandle(i) == h) return &S->lines[i];
  if (W.mgr_reg && h == kMgrHandle) return &W.mgr;
  for (int k = 0; k < kTentacles; k++)
    if (W.tent_reg[k] && TentacleHandle(k) == h) return W.tent[k];
  return nullptr;
}
uint64_t RefOf(uint32_t h) {
  const int r = ResolveRecord(h);
  return r < 0 ? 0 : (uint64_t(r + 1) << 32 | h);
}
int RefRecord(uint64_t ref) {
  const uint64_t r = (ref >> 32) - 1;
  return r < uint64_t(kRecords) && uint32_t(ref) == RecordHandle(int(r)) ? int(r) : -1;
}
bool RefLiveOf(uint64_t ref) {
  const int r = RefRecord(ref);
  return r >= 0 && ((W.ref_live >> r) & 1);
}
uint32_t RefHandleOf(uint64_t ref) {
  const int r = RefRecord(ref);
  return r < 0 ? 0 : W.ref_target[r];
}
const Vec3 kNoEntity{-1048576.0f, -1048576.0f, -1048576.0f};
const Vec3* RecordPos(int r) {
  return r >= 0 && W.has_obj[r] ? reinterpret_cast<const Vec3*>(W.obj[r].b + 0x30) : &kNoEntity;
}
int JointIndex(uint32_t j) {
  for (int i = 0; i < kJointCount; i++)
    if (kJoints[i] == j) return i;
  return -1;
}
int LocatorId(const char* s) {
  if (!s) return 0;
  if (!std::strcmp(s, "igLoc_webShooter_L")) return 1;
  if (!std::strcmp(s, "igLoc_webShooter_R")) return 2;
  for (int i = 0; i < 3; i++)
    if (s == kIronLocators[i]) return 3 + i;
  return 99;
}

ts::Oracle* O;
uint64_t Rva(uint64_t rva) { return O->exe.base + rva; }

// ---- exe stubs ----
MSABI void* s_entity(const uint32_t* h) {  // 0x28a8970
  const int r = ResolveRecord(*h);
  return r < 0 ? nullptr : &W.rec[r];
}
MSABI void* s_comp58(uint8_t* list, uint64_t cls) {  // 0x29bea20
  const int r = RecordIndex(list - 0x58);
  const int c = ClassIndex(uint32_t(cls - O->exe.base));
  need(r >= 0 && c >= 0 && *reinterpret_cast<uint16_t*>(W.rec[r].b + 0x88) == 0, "0x29bea20");
  return ComponentPtr(r, c);
}
MSABI void* s_comp80(uint8_t* list, uint64_t cls) {  // Actor_FindComponent 0x29bd860
  const int r = RecordIndex(list - 0x80);
  const int c = ClassIndex(uint32_t(cls - O->exe.base));
  need(r >= 0 && c >= 0 && *reinterpret_cast<uint16_t*>(W.rec[r].b + 0x88) != 0, "0x29bd860");
  return ComponentPtr(r, c);
}
// 0x29ba730 (Oracle::get patches it for the swing oracles): the owner record's handle.
MSABI uint32_t* s_owner(const uint8_t* comp, uint32_t* out) {
  const uint8_t* rec;
  std::memcpy(&rec, comp + 0x10, 8);
  uint16_t hi;
  uint32_t lo;
  std::memcpy(&hi, rec + 8, 2);
  std::memcpy(&lo, rec + 0xc, 4);
  *out = uint32_t(hi & 0x7ff) << 20 | (lo & 0xfffff);
  return out;
}
MSABI void* s_handle(const uint32_t* h) { return HandleObject(*h); }  // 0x29bd7b0
MSABI const Vec3* s_actorpos(void*) { return &W.actor_pos; }  // 0x29ba760
MSABI void* s_create(void* actor, uint64_t cls, uint64_t a3) {  // 0x28a42c0
  need(actor == &W.rec[0] && cls == Rva(0xb21ea90) && a3 == 0, "0x28a42c0 args");
  Log(kCreate, {});
  return &S->lines[kLines];
}
MSABI void s_destroy(WebShooterLine* l, char c) {  // 0x29ba570
  Log(kDestroy, {LineIndex(l), uint64_t(uint8_t(c))});
  l->flags = uint8_t((l->flags & 0xfe) | 2);
}
MSABI void s_reset(void* comp) {  // 0x29b9e30
  Log(kReset, {comp == &S->m ? 98 : LineIndex(comp)});
}
MSABI bool s_enabled(const uint8_t* ev) { return W.event_enabled; }  // 0x3258280
MSABI bool s_reattach() { return W.reattach; }  // 0x344f670
MSABI uint64_t* s_entityref(uint64_t* out, const uint32_t* h) {  // 0x34d2ae0
  *out = RefOf(*h);
  return out;
}
MSABI bool s_reflive(const uint64_t* loc) { return RefLiveOf(*loc); }  // 0x34d2c40
MSABI uint32_t* s_refhandle(const uint64_t* loc, uint32_t* out) {  // 0x34d2e50
  *out = RefHandleOf(*loc);
  return out;
}
MSABI uint32_t* s_synced(void* comp, uint32_t* out, int32_t index) {  // 0x36a0940
  need(comp && ClassIndex(kSyncedAnimClass) >= 0, "0x36a0940");
  *out = W.synced[index & 3];
  return out;
}
MSABI uint8_t s_apcount(void* td) { return W.ap_count; }  // 0x36a89e0
MSABI void* s_ap(void* td, uint8_t idx, char one) {  // 0x36a8730
  need(one == 1, "0x36a8730 flag");
  return idx < kAttachPoints && W.ap_on[idx] ? W.ap[idx] : nullptr;
}
uint16_t g_list_hdr[16];
MSABI void s_iter_begin(uint8_t* list, uint64_t* it, uint64_t cls) {  // 0x29be8a0
  need(list == W.rec[0].b + 0x58 && cls == Rva(0xb21ea90), "0x29be8a0 args");
  g_list_hdr[0x18 / 2] = kLines + 1;
  it[0] = reinterpret_cast<uint64_t>(g_list_hdr);
  it[2] = reinterpret_cast<uint64_t>(&S->lines[0]);
  *reinterpret_cast<uint16_t*>(it + 3) = 0;
}
MSABI void s_iter_next(uint64_t* it) {  // 0x29be600
  uint16_t& i = *reinterpret_cast<uint16_t*>(it + 3);
  i++;
  it[2] = i <= kLines ? reinterpret_cast<uint64_t>(&S->lines[i]) : 0;
}
MSABI uint32_t s_random() {  // Xorshift128 0x307ec20
  const uint32_t r = NextRandom();
  Log(kRandom, {r});
  return r;
}
struct Msg {
  alignas(16) uint8_t b[0x200];
  bool locate;
  const char* locator;
  size_t log;
};
Msg g_msgs[4];
int g_msg_n;
MSABI void* s_fire(uint64_t c, uint32_t id, uint32_t target, const uint32_t* ptarget, int32_t a5, char a6, uint64_t a7,
                   uint32_t a8, char a9, float a10, float a11, uint64_t a12, uint64_t a13) {  // 0x2a3eea0
  need(c == Rva(0xbb51c20) && id == 0x7507304a && *ptarget == target && a5 == 1 && a6 == 0 && a7 == 0 && a8 == 0 &&
           a9 == 1 && fbits(a10) == 0 && fbits(a11) == 0 && a12 == 0 && a13 == 0 && g_msg_n < 4,
       "0x2a3eea0 args");
  Msg& m = g_msgs[g_msg_n++];
  std::memset(m.b, 0, sizeof m.b);
  m.locate = false;
  m.locator = nullptr;
  m.log = L->size();
  Log(kFire, {target});
  return m.b;
}
MSABI void s_locator(uint8_t* msg, const char* s) {  // 0x23eb0b0
  for (int i = 0; i < g_msg_n; i++)
    if (msg == g_msgs[i].b) {
      g_msgs[i].locate = true;
      g_msgs[i].locator = s;
      return;
    }
  need(false, "0x23eb0b0 msg");
}
void FinishMessages() {
  for (int i = 0; i < g_msg_n; i++) {
    const Msg& m = g_msgs[i];
    uint64_t f8, f18;
    std::memcpy(&f8, m.b + 8, 8);
    std::memcpy(&f18, m.b + 0x18, 8);
    uint32_t fire;
    std::memcpy(&fire, m.b + 0x13c, 4);
    Call& c = (*L)[m.log];
    c.a[1] = fire;
    c.a[2] = m.b[0x138];
    c.a[3] = f8 == 0xa00 && f18 == 0xa00;
    c.a[4] = m.locate;
    c.a[5] = uint64_t(LocatorId(m.locator));
  }
  g_msg_n = 0;
}
MSABI const char* s_ironloc(uint8_t* comp, int32_t hand) {  // 0x10b4050
  need(comp == ComponentPtr(0, ClassIndex(kIronArmsClass)), "0x10b4050 comp");
  const int k = W.iron_locator[hand];
  return k < 0 ? nullptr : kIronLocators[k];
}
MSABI bool s_rage(void*) { return W.rage_active; }  // 0x10d19f0
MSABI bool s_botweapon(void*) { return W.bot_ready; }  // 0x760860
MSABI void* s_spawn_tentacle(void* cache, int32_t type, uint64_t a3, uint64_t a4) {  // 0x1460d70
  need(a3 == 0 && a4 == 0, "0x1460d70 args");
  Log(kSpawnTentacle, {uint64_t(type), cache != nullptr});
  return cache && W.spawn_tentacle >= 0 ? W.tent[W.spawn_tentacle] : nullptr;
}
MSABI bool s_acquire(void* m, uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) {
  need(m == &W.mgr, "0xaac7a0 manager");
  Log(kAcquire, {HandleOwner(h), *h, uint64_t(uint32_t(kind)), uint64_t(uint32_t(slot)), cfg, user, f984});
  if (*h == 0) *h = W.acquire_result;
  return true;
}
MSABI void s_farpoint(void* m, uint32_t h, const Vec3* p) {  // 0xab51d0
  need(m == &W.mgr, "0xab51d0 manager");
  Log(kFarPoint, {h, fbits(p->x), fbits(p->y), fbits(p->z)});
}
MSABI void s_farentity(void* m, uint32_t h, uint32_t ent, const Vec3* p, char local) {  // 0xab5290
  need(m == &W.mgr, "0xab5290 manager");
  Log(kFarEntity, {h, ent, fbits(p->x), fbits(p->y), fbits(p->z), uint64_t(uint8_t(local))});
}
MSABI void s_farjoint(void* m, uint32_t h, uint32_t ent, uint32_t joint) {  // 0xab5230
  need(m == &W.mgr, "0xab5230 manager");
  Log(kFarJoint, {h, ent, joint});
}
MSABI void s_releasehandle(void* m, uint32_t* h, char now, char keep) {  // 0xab25e0
  need(m == &W.mgr, "0xab25e0 manager");
  Log(kReleaseHandle, {HandleOwner(h), *h, uint64_t(uint8_t(now)), uint64_t(uint8_t(keep))});
  if (!keep) *h = 0;
}
MSABI void s_release(void* m, Rope* r, char now) {  // 0xaae910
  need(m == &W.mgr, "0xaae910 manager");
  Log(kRelease, {uint64_t(r - W.ropes), uint64_t(uint8_t(now))});
}
MSABI bool s_tent_target(uint8_t* target, Vec3* out) {  // 0x2afa310
  const int k = TentacleIndex(target - 0x58);
  need(k >= 0, "0x2afa310 target");
  if (!W.tent_target_ok[k]) return false;
  *out = W.tent_target[k];
  return true;
}
MSABI void s_shoot(uint8_t* t, int32_t a, float rate) {  // 0xf2b9d0
  Log(kShoot, {uint64_t(TentacleIndex(t)), uint64_t(uint32_t(a)), fbits(rate)});
}
MSABI void s_retract(uint8_t* t, int32_t a, float time) {  // 0xf2bab0
  Log(kRetract, {uint64_t(TentacleIndex(t)), uint64_t(uint32_t(a)), fbits(time)});
}
Quat g_identity_quat;
MSABI void s_aim_point(uint8_t* target, const Quat* q, const Vec3* p) {  // 0x2afb180
  Log(kAimPoint, {fbits(p->x), fbits(p->y), fbits(p->z), std::memcmp(q, &g_identity_quat, 16) == 0});
}
MSABI void s_aim_entity(uint8_t* target, const void* object, const Mat4* M, char one) {  // 0x2afae80
  bool ident = M->r[3].w == 1.0f && one == 1;
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 4; j++) ident = ident && (&M->r[i].x)[j] == (i == j ? 1.0f : 0.0f);
  Log(kAimEntity, {uint64_t(ObjectIndex(object)), fbits(M->r[3].x), fbits(M->r[3].y), fbits(M->r[3].z), ident});
}
MSABI void s_aim_joint(uint8_t* target, const void* object, uint32_t joint, uint64_t p4, uint64_t p5) {  // 0x2afa600
  Log(kAimJoint, {uint64_t(ObjectIndex(object)), joint, p4 == Rva(0x52fa863) && p5 == Rva(0x52fa863)});
}
MSABI void s_aim(uint8_t* t, const void* target) { Log(kAim, {uint64_t(TentacleIndex(t))}); }  // 0xf2bed0
MSABI bool s_hasjoint(const void* object, uint32_t joint) {  // 0x2b16f20
  const int r = ObjectIndex(object), j = JointIndex(joint);
  need(r >= 0 && W.obj[r].b[0x5f] == 0, "0x2b16f20 object");
  return j >= 0 && ((W.skel[r] >> j) & 1);
}
MSABI bool s_haslocator(const void* object, uint32_t joint) {  // 0x2b16f60
  const int r = ObjectIndex(object), j = JointIndex(joint);
  need(r >= 0 && W.obj[r].b[0x5f] == 0, "0x2b16f60 object");
  return j >= 0 && ((W.loc[r] >> j) & 1);
}
MSABI Mat4* s_jointm(const void* object, Mat4* out, uint32_t joint) {  // 0x2b15dc0
  const int r = ObjectIndex(object), j = JointIndex(joint);
  need(r >= 0 && j >= 0 && ((W.skel[r] >> j) & 1), "0x2b15dc0");
  *out = W.skelM[r][j];
  return out;
}
MSABI Mat4* s_locatorm(const void* object, Mat4* out, uint32_t joint) {  // 0x2b15fe0
  const int r = ObjectIndex(object), j = JointIndex(joint);
  need(r >= 0 && j >= 0 && ((W.loc[r] >> j) & 1), "0x2b15fe0");
  *out = W.locM[r][j];
  return out;
}
MSABI const Vec3* s_pos(const void* record) { return RecordPos(RecordIndex(record)); }  // 0x378800
MSABI uint32_t s_hr_first(uint8_t* comp, uint64_t* out, int32_t n) {  // 0x69a850
  need(n == 2, "0x69a850 n");
  if (std::getenv("WEBEV_DEBUG")) std::fprintf(stderr, "  [exe hr_first %u]\n", W.hr_n1);
  for (uint32_t i = 0; i < W.hr_n1; i++) out[i] = reinterpret_cast<uint64_t>(W.hr[W.hr_pick[i]]);
  return W.hr_n1;
}
MSABI uint32_t s_hr_more(uint8_t* comp, uint64_t* out, int32_t n, int32_t a4, int32_t a5, char a6) {  // 0x69a910
  need(n == int32_t(2 - W.hr_n1) && a4 == -1 && a5 == 0 && a6 == 0, "0x69a910 args");
  const uint32_t k = W.hr_n2 < uint32_t(n) ? W.hr_n2 : uint32_t(n);
  if (std::getenv("WEBEV_DEBUG")) std::fprintf(stderr, "  [exe hr_more %u]\n", k);
  for (uint32_t i = 0; i < k; i++) out[i] = reinterpret_cast<uint64_t>(W.hr[W.hr_pick[W.hr_n1 + i]]);
  return k;
}
bool g_unported;
MSABI void s_ray(const WebShooterLine* l) {  // 0x1033910
  if ((l->line_flags & 1) && l->rope) g_unported = true;
}
MSABI void s_strike(const WebShooterLine* l, void*, void*) { g_unported = true; }  // 0x1033c60

// ---- the port's engine over the same world ----
struct Engine final : LineEngine {
  bool EventEnabled(const WebLineEvent&) override { return W.event_enabled; }
  uint32_t FrameClock() override { return W.clock; }
  WebShooterLine* CreateLine() override {
    Log(kCreate, {});
    return &S->lines[kLines];
  }
  void DestroyLine(WebShooterLine& l) override {
    Log(kDestroy, {LineIndex(&l), 0});
    l.flags = uint8_t((l.flags & 0xfe) | 2);
  }
  void ComponentReset(void* c) override { Log(kReset, {c == &S->m ? 98 : LineIndex(c)}); }
  WebShooterLine* Line(uint32_t h) override {
    void* p = HandleObject(h);
    return LineIndex(p) < 99 ? static_cast<WebShooterLine*>(p) : nullptr;
  }
  std::vector<WebShooterLine*> Lines() override {
    std::vector<WebShooterLine*> v;
    for (int i = 0; i <= kLines; i++) v.push_back(&S->lines[i]);
    return v;
  }
  uint64_t ActorId() override { return reinterpret_cast<uint64_t>(&W.rec[0]); }
  uint32_t ActorHandle() override { return Canonical(0); }
  Vec3 ActorPosition() override { return W.actor_pos; }
  bool ActorObject(Mat4* m, float* f78) override {
    if (!W.has_obj[0]) return false;
    std::memcpy(m, W.obj[0].b, sizeof *m);
    std::memcpy(f78, W.obj[0].b + 0x78, 4);
    return true;
  }
  static uint32_t Canonical(int r) {
    uint16_t hi;
    uint32_t lo;
    std::memcpy(&hi, W.rec[r].b + 8, 2);
    std::memcpy(&lo, W.rec[r].b + 0xc, 4);
    return uint32_t(hi & 0x7ff) << 20 | (lo & 0xfffff);
  }
  bool Entity(uint32_t h, LineEntity* e) override {
    const int r = ResolveRecord(h);
    if (r < 0) return false;
    e->id = reinterpret_cast<uint64_t>(&W.rec[r]);
    e->handle = Canonical(r);
    e->object = W.has_obj[r];
    e->kind = W.has_obj[r] ? W.obj[r].b[0x5f] : 0;
    if (W.has_obj[r]) {
      std::memcpy(&e->matrix, W.obj[r].b, sizeof e->matrix);
      std::memcpy(&e->center, W.obj[r].b + 0x40, sizeof e->center);
    }
    return true;
  }
  uint64_t Component(uint64_t entity, uint32_t cls) override {
    const int r = RecordIndex(reinterpret_cast<void*>(entity)), c = ClassIndex(cls);
    need(r >= 0 && c >= 0, "port Component");
    return reinterpret_cast<uint64_t>(ComponentPtr(r, c));
  }
  uint64_t EntityRef(uint32_t h) override { return RefOf(h); }
  bool RefLive(uint64_t ref) override { return RefLiveOf(ref); }
  uint32_t RefHandle(uint64_t ref) override { return RefHandleOf(ref); }
  bool Reattach() override { return W.reattach; }
  uint32_t SyncedEntity(uint64_t, int32_t index) override { return W.synced[index & 3]; }
  uint8_t AttachPointCount(uint64_t) override { return W.ap_count; }
  bool AttachPointAt(uint64_t, uint8_t idx, AttachPoint* p) override {
    if (!(idx < kAttachPoints && W.ap_on[idx])) return false;
    const uint8_t* b = W.ap[idx];
    uint64_t rp;
    std::memcpy(&rp, b, 8);
    const int r = RecordIndex(reinterpret_cast<void*>(rp));
    p->entity = rp != 0;
    p->object = r >= 0 && W.has_obj[r];
    if (p->object) std::memcpy(&p->matrix, W.obj[r].b, sizeof p->matrix);
    if (p->entity) p->entity_pos = *RecordPos(r);
    std::memcpy(&p->point, b + 0x3c, 12);
    std::memcpy(&p->local, b + 0x7c, 16);
    std::memcpy(&p->offset, b + 0x8c, 12);
    std::memcpy(&p->type, b + 0xa4, 4);
    std::memcpy(&p->joint, b + 0xa8, 4);
    p->local_on = b[0xb1];
    return true;
  }
  uint32_t HitReactEntities(uint64_t, uint32_t (&out)[2]) override {
    const uint32_t n2 = W.hr_n2 < 2 - W.hr_n1 ? W.hr_n2 : 2 - W.hr_n1;
    const uint32_t n = W.hr_n1 + n2;
    for (uint32_t i = 0; i < n; i++) {
      uint64_t rp;
      std::memcpy(&rp, W.hr[W.hr_pick[i]] + 0x10, 8);
      out[i] = Canonical(RecordIndex(reinterpret_cast<void*>(rp)));
    }
    return n;
  }
  bool BotWeaponReady(uint64_t) override { return W.bot_ready; }
  uint32_t Random() override {
    const uint32_t r = NextRandom();
    Log(kRandom, {r});
    return r;
  }
  int Obj(uint64_t entity) {
    const int r = RecordIndex(reinterpret_cast<void*>(entity));
    need(r >= 0 && W.has_obj[r] && W.obj[r].b[0x5f] == 0, "port joint object");
    return r;
  }
  bool HasJoint(uint64_t entity, uint32_t joint) override {
    const int r = Obj(entity), j = JointIndex(joint);
    return j >= 0 && ((W.skel[r] >> j) & 1);
  }
  bool HasLocator(uint64_t entity, uint32_t joint) override {
    const int r = Obj(entity), j = JointIndex(joint);
    return j >= 0 && ((W.loc[r] >> j) & 1);
  }
  Mat4 JointMatrix(uint64_t entity, uint32_t joint) override { return W.skelM[Obj(entity)][JointIndex(joint)]; }
  Mat4 LocatorMatrix(uint64_t entity, uint32_t joint) override { return W.locM[Obj(entity)][JointIndex(joint)]; }
  void FireEvent(uint32_t target, uint32_t fire, bool right, bool locate, const char* locator) override {
    Log(kFire, {target, fire, right, 1, locate, uint64_t(LocatorId(locator))});
  }
  uint32_t IronArmsEntity(uint64_t ia) override {
    uint32_t h;
    std::memcpy(&h, reinterpret_cast<uint8_t*>(ia) + 0x48, 4);
    return h;
  }
  const char* IronArmLocator(uint64_t ia, int32_t hand) override {
    need(ia == reinterpret_cast<uint64_t>(ComponentPtr(0, ClassIndex(kIronArmsClass))), "port IronArmLocator");
    const int k = W.iron_locator[hand];
    return k < 0 ? nullptr : kIronLocators[k];
  }
  bool RageActive(uint64_t) override { return W.rage_active; }
  uint64_t RopeManagerAt(uint32_t h) override {
    return HandleObject(h) == &W.mgr ? reinterpret_cast<uint64_t>(&W.mgr) : 0;
  }
  int32_t RopeManagerMode(uint64_t m) override {
    int32_t v;
    std::memcpy(&v, reinterpret_cast<uint8_t*>(m) + 0x500, 4);
    return v;
  }
  static void Mgr(uint64_t m) { need(m == reinterpret_cast<uint64_t>(&W.mgr), "port rope manager"); }
  bool Acquire(uint64_t m, uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
               uint32_t f984) override {
    Mgr(m);
    Log(kAcquire, {HandleOwner(h), *h, uint64_t(uint32_t(kind)), uint64_t(uint32_t(slot)), cfg, user, f984});
    if (*h == 0) *h = W.acquire_result;
    return true;
  }
  Rope* RopeAt(uint64_t m, uint32_t h) override {
    Mgr(m);
    return Lookup(W.mgr, h);
  }
  void FarPoint(uint64_t m, uint32_t h, const Vec3& p) override {
    Mgr(m);
    Log(kFarPoint, {h, fbits(p.x), fbits(p.y), fbits(p.z)});
  }
  void FarEntity(uint64_t m, uint32_t h, uint32_t ent, const Vec3& p, bool local) override {
    Mgr(m);
    Log(kFarEntity, {h, ent, fbits(p.x), fbits(p.y), fbits(p.z), local});
  }
  void FarJoint(uint64_t m, uint32_t h, uint32_t ent, uint32_t joint) override {
    Mgr(m);
    Log(kFarJoint, {h, ent, joint});
  }
  void ReleaseHandle(uint64_t m, uint32_t* h, bool now, bool keep) override {
    Mgr(m);
    Log(kReleaseHandle, {HandleOwner(h), *h, now, keep});
    if (!keep) *h = 0;
  }
  bool SpawnTentacle(uint64_t cache, int32_t type, uint32_t* h) override {
    Log(kSpawnTentacle, {uint64_t(type), cache != 0});
    if (!cache || W.spawn_tentacle < 0) return false;
    std::memcpy(h, W.tent[W.spawn_tentacle] + 0x1c, 4);
    return true;
  }
  uint64_t TentacleAt(uint32_t h) override {
    void* p = HandleObject(h);
    return TentacleIndex(p) >= 0 ? reinterpret_cast<uint64_t>(p) : 0;
  }
  static uint64_t Tent(uint64_t t) {
    const int k = TentacleIndex(reinterpret_cast<void*>(t));
    need(k >= 0, "port tentacle");
    return uint64_t(k);
  }
  bool TentacleTarget(uint64_t t, Vec3* p) override {
    const uint64_t k = Tent(t);
    if (!W.tent_target_ok[k]) return false;
    *p = W.tent_target[k];
    return true;
  }
  void TentacleShoot(uint64_t t, float rate) override { Log(kShoot, {Tent(t), 0, fbits(rate)}); }
  void TentacleRetract(uint64_t t, float time) override { Log(kRetract, {Tent(t), 0, fbits(time)}); }
  void TentacleAimPoint(uint64_t t, const Vec3& p) override {
    Log(kAimPoint, {fbits(p.x), fbits(p.y), fbits(p.z), 1});
    Log(kAim, {Tent(t)});
  }
  void TentacleAimEntity(uint64_t t, uint64_t entity, const Vec3& p) override {
    const int r = RecordIndex(reinterpret_cast<void*>(entity));
    Log(kAimEntity, {uint64_t(r >= 0 && W.has_obj[r] ? r : -1), fbits(p.x), fbits(p.y), fbits(p.z), 1});
    Log(kAim, {Tent(t)});
  }
  void TentacleAimJoint(uint64_t t, uint64_t entity, uint32_t joint) override {
    const int r = RecordIndex(reinterpret_cast<void*>(entity));
    Log(kAimJoint, {uint64_t(r >= 0 && W.has_obj[r] ? r : -1), joint, 1});
    Log(kAim, {Tent(t)});
  }
};

// ---- random states ----
Mat4 RandomMat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {r.wild(2), r.wild(2), r.wild(2), r.chance(80) ? 0.0f : r.uni(-1, 1)};
  m.r[3] = {r.wild(300), r.wild(300), r.wild(300), r.chance(80) ? 1.0f : r.uni(-1, 2)};
  return m;
}
uint32_t RandomEntityHandle(Rng& r) {
  const uint32_t k = r.below(9);
  if (k < kRecords) return RecordHandle(int(k));
  return k == 6 ? 0 : k == 7 ? 0x12345678u : RecordHandle(int(r.below(kRecords))) ^ 0x100000u;
}
uint32_t RandomLineHandle(Rng& r) {  // ring entries hold line handles only (or stale / empty ones)
  const uint32_t k = r.below(8);
  if (k <= kLines) return LineHandle(int(k));
  return k == 5 ? 0 : 0xbad0badu;
}
uint32_t RandomRopeHandle(Rng& r) {  // live ropes have generation 1 (RandomWorld)
  if (r.chance(10)) return 0;
  return uint32_t((r.chance(60) ? 1 : r.below(4)) << 16 | r.below(kRopes + 2));
}
uint32_t RandomJoint(Rng& r) { return kJoints[r.below(kJointCount)]; }
uint64_t RandomRef(Rng& r) {
  const uint32_t k = r.below(10);
  if (k < kRecords) return RefOf(RecordHandle(int(k)));
  return k == 6 ? 0 : k == 7 ? 0xdead0000beefull : (uint64_t(r.below(kRecords) + 1) << 32 | 0x77);
}
void RandomLocation(LineLocation& loc, Rng& r) {
  SetRef(loc, RandomRef(r));
  loc.entity = RandomEntityHandle(r);
  for (auto& s : loc.side) {
    s.type = uint8_t(r.chance(5) ? 4 : r.below(4));
    s.pad_0d[0] = uint8_t(r.next());
    s.pad_0d[1] = uint8_t(r.next());
    s.pad_0d[2] = uint8_t(r.next());
    s.entity = RandomEntityHandle(r);
    s.joint = RandomJoint(r);
    s.point = r.vec(200);
  }
  loc.attach = uint8_t(r.chance(10) ? 0xff : r.below(20));
  loc.f3d = uint8_t(r.next());
  loc.pad_3e[0] = uint8_t(r.next());
  loc.pad_3e[1] = uint8_t(r.next());
}
void RandomBytes(void* p, size_t n, Rng& r) {
  auto* b = static_cast<uint8_t*>(p);
  for (size_t i = 0; i < n; i++) b[i] = uint8_t(r.next());
}
void RandomLine(WebShooterLine& l, int i, Rng& r) {
  RandomBytes(&l, sizeof l, r);
  l.actor = reinterpret_cast<uint64_t>(&W.rec[0]);
  l.time_scale = r.chance(80) ? 1.0f : r.uni(0, 2);
  l.handle = LineHandle(i);
  static const uint8_t kFlags[] = {1, 1, 1, 0, 2, 3};
  l.flags = r.pick(kFlags);
  l.rope_manager = r.chance(90) ? kMgrHandle : r.chance(50) ? 0 : 0xbad0badu;
  RandomLocation(l.location, r);
  l.config = r.chance(50) ? 0 : r.next();
  static const int32_t kKinds[] = {2, 5, 3};
  l.kind = r.pick(kKinds);
  l.rope = RandomRopeHandle(r);
  static const int32_t kStates[] = {0, 1, 1, 2, 2, 3};
  l.state = i == kLines && r.chance(90) ? 0 : r.pick(kStates);  // CreateLine's line is new
  l.timer = r.chance(5) ? NAN : r.uni(-0.1f, 0.2f);
  l.hand = int32_t(r.below(8)) - 1;
  l.side = uint8_t(r.chance(5) ? 2 : r.below(2));
  l.tentacle = r.chance(50) ? 0 : r.chance(50) ? TentacleHandle(int(r.below(kTentacles))) : 0x5555;
  l.tentacle_timer = r.chance(30) ? -1.0f : r.uni(-0.1f, 0.2f);
  l.tentacle_retract = r.chance(30) ? -1.0f : r.chance(20) ? 0.0f : r.uni(-0.5f, 1.0f);
  l.line_flags = uint8_t(r.next() & 0xfa);  // bits 0 and 2: the unported ray / impact paths
}
void RandomManager(WebLineEventManager& m, Rng& r) {
  RandomBytes(&m, sizeof m, r);
  m.actor = reinterpret_cast<uint64_t>(&W.rec[0]);
  m.entities[0] = RandomEntityHandle(r);
  m.entities[1] = RandomEntityHandle(r);
  m.entity_count = int32_t(r.below(4)) - 1;
  m.single = uint8_t(r.chance(30));
  m.keep = uint8_t(r.chance(30));
  m.attach_points = uint8_t(r.chance(30));
  m.synced = uint8_t(r.chance(20));
  RandomLocation(m.location, r);
  for (auto& side : m.ring)
    for (auto& h : side) h = RandomLineHandle(r);
  m.ring_index[0] = r.below(4);
  m.ring_index[1] = r.below(4);
  m.spawns = r.chance(50) ? 0 : int32_t(r.below(5));
  m.point_mask = r.chance(30) ? 0 : r.next() & 0x7ff;
  for (auto& p : m.points) p = r.vec(200);
  for (auto& h : m.ignore) h = RandomEntityHandle(r);
  m.ignore_count = int32_t(r.below(6)) - 1;
}
void RandomWorld(Rng& r) {
  for (int i = 0; i < kRecords; i++) {
    RandomBytes(W.rec[i].b, sizeof W.rec[i].b, r);
    W.has_obj[i] = r.chance(85);
    W.slot_ok[i] = i == 0 || r.chance(85);
    void* op = W.has_obj[i] ? &W.obj[i] : nullptr;
    std::memcpy(W.rec[i].b, &op, 8);
    const uint16_t hi = uint16_t(0x10 + i) | uint16_t(r.below(2) << 11);
    const uint32_t lo = uint32_t(0x500 + i) | (r.below(2) << 20);
    std::memcpy(W.rec[i].b + 8, &hi, 2);
    std::memcpy(W.rec[i].b + 0xc, &lo, 4);
    const uint16_t f88 = uint16_t(r.chance(50) ? 0 : 1 + r.below(3));
    std::memcpy(W.rec[i].b + 0x88, &f88, 2);
    RandomBytes(W.obj[i].b, sizeof W.obj[i].b, r);
    const Mat4 m = RandomMat(r);
    std::memcpy(W.obj[i].b, &m, sizeof m);
    const Vec3 c = r.vec(3);
    std::memcpy(W.obj[i].b + 0x40, &c, 12);
    W.obj[i].b[0x5f] = uint8_t(r.chance(80) ? 0 : 1);
    static const float kF78[] = {1.0f, 2.0f, 0.5f, 0.0f, -1.0f, NAN};
    const float f78 = r.pick(kF78);
    std::memcpy(W.obj[i].b + 0x78, &f78, 4);
    for (int c2 = 0; c2 < kClassCount; c2++) {
      W.comp_on[i][c2] = r.chance(i == 0 && kClasses[c2] == kRopeManagerClass ? 90 : 35);
      RandomBytes(W.comp[i][c2], sizeof W.comp[i][c2], r);
    }
    const uint32_t ia = r.chance(80) ? RecordHandle(int(r.below(kRecords))) : 0;
    std::memcpy(W.comp[i][ClassIndex(kIronArmsClass)] + 0x48, &ia, 4);
    W.skel[i] = uint32_t(r.next() & 0x3e);
    W.loc[i] = uint32_t(r.next() & 0x3e);
    for (int j = 0; j < kJointCount; j++) {
      W.skelM[i][j] = RandomMat(r);
      W.locM[i][j] = RandomMat(r);
    }
    W.ref_target[i] = RandomEntityHandle(r);
  }
  W.ref_live = uint8_t(r.next());
  // rope manager
  RandomBytes(&W.mgr, sizeof W.mgr, r);
  W.mgr.ropes = reinterpret_cast<uint64_t>(W.ropes);
  W.mgr.rope_count = kRopes;
  const int32_t mode = r.chance(20) ? 1 : int32_t(r.below(3));
  std::memcpy(reinterpret_cast<uint8_t*>(&W.mgr) + 0x500, &mode, 4);
  for (int k = 0; k < kRopes; k++) {
    Rope& rp = W.ropes[k];
    rp.flags = uint8_t(r.next() | (r.chance(70) ? 1 : 0));
    rp.gen = uint16_t(r.chance(70) ? 1 : r.below(4));
    rp.far_entity = r.chance(50) ? RandomEntityHandle(r) : uint32_t(r.next());
    rp.user = uint32_t(r.next() & 0xff);
    rp.f984 = r.below(3);
  }
  W.mgr_reg = r.chance(95);
  W.acquire_result = RandomRopeHandle(r);
  for (int k = 0; k < kTentacles; k++) {
    RandomBytes(W.tent[k], sizeof W.tent[k], r);
    const uint32_t th = r.chance(80) ? TentacleHandle(k) : 0x5555;
    std::memcpy(W.tent[k] + 0x1c, &th, 4);
    W.tent_reg[k] = r.chance(85);
    W.tent_target_ok[k] = r.chance(70);
    W.tent_target[k] = r.vec(50);
  }
  W.spawn_tentacle = int(r.below(kTentacles + 1)) - 1;
  W.ap_count = uint8_t(r.chance(10) ? 0 : r.below(kAttachPoints));
  for (int k = 0; k < kAttachPoints; k++) {
    W.ap_on[k] = r.chance(70);
    uint8_t* b = W.ap[k];
    RandomBytes(b, 0xc0, r);
    void* rp = r.chance(70) ? &W.rec[r.below(kRecords)] : nullptr;
    std::memcpy(b, &rp, 8);
    const Vec3 p = r.vec(100), off = r.vec(5);
    const Vec4 v = {r.wild(5), r.wild(5), r.wild(5), r.chance(70) ? 1.0f : r.wild(2)};
    std::memcpy(b + 0x3c, &p, 12);
    std::memcpy(b + 0x7c, &v, 16);
    std::memcpy(b + 0x8c, &off, 12);
    const int32_t type = int32_t(r.below(5));
    std::memcpy(b + 0xa4, &type, 4);
    const uint32_t j = RandomJoint(r);
    std::memcpy(b + 0xa8, &j, 4);
    b[0xb1] = uint8_t(r.chance(40));
  }
  for (int k = 0; k < kHitReact; k++) {
    RandomBytes(W.hr[k], sizeof W.hr[k], r);
    void* rp = &W.rec[r.below(kRecords)];
    std::memcpy(W.hr[k] + 0x10, &rp, 8);
  }
  W.hr_n1 = r.below(3);
  W.hr_n2 = r.below(3);
  for (int& p : W.hr_pick) p = int(r.below(kHitReact));
  W.event_enabled = r.chance(90);
  W.reattach = r.chance(30);
  W.rage_active = r.chance(50);
  W.bot_ready = r.chance(50);
  for (auto& s : W.synced) s = RandomEntityHandle(r);
  W.actor_pos = r.vec(200);
  W.clock = uint32_t(r.next());
  W.rand_seed = r.next();
  for (int i = 0; i <= kLines; i++) W.line_reg[i] = r.chance(85);
  for (int& k : W.iron_locator) k = int(r.below(4)) - 1;
}

// The event in the original's memory and as the port's struct.
struct alignas(16) EventMem {
  uint8_t ev[0x160];
  uint8_t loc[0x60];
  uint8_t type[0x10];
};
EventMem g_ev;
WebLineEvent RandomEvent(Rng& r) {
  WebLineEvent e{};
  RandomBytes(&g_ev, sizeof g_ev, r);
  e.asset = uint32_t(r.next());
  static const uint32_t kHands[] = {0, 1, 1, 2, 3, 4, 5, 7, 0xffffffff};
  e.hand = r.pick(kHands);
  static const uint32_t kTypes[] = {0, kLocationWebEndJoints, kLocationDefault, kLocationLocator,
                                    kLocationOffset, kLocationOffset, 0x1234};
  e.location_type = r.pick(kTypes);
  e.rope_type = int32_t(r.below(4));
  e.index = int32_t(r.below(5)) - 1;
  e.joint = RandomJoint(r);
  e.attached = int32_t(r.below(3));
  e.offset = r.chance(30) ? Vec3{0, 0, 0} : r.vec(3);
  std::memcpy(g_ev.ev + 0x3c, &e.asset, 4);
  std::memcpy(g_ev.ev + 0x138, &e.hand, 4);
  void* lp = g_ev.loc;
  std::memcpy(g_ev.ev + 0x140, &lp, 8);
  void* tp = e.location_type ? g_ev.type : nullptr;
  std::memcpy(g_ev.ev + 0x148, &tp, 8);
  std::memcpy(g_ev.type + 8, &e.location_type, 4);
  std::memcpy(g_ev.ev + 0x150, &e.rope_type, 4);
  std::memcpy(g_ev.loc + 0x28, &e.index, 4);
  std::memcpy(g_ev.loc + 0x3c, &e.joint, 4);
  std::memcpy(g_ev.loc + 0x40, &e.attached, 4);
  std::memcpy(g_ev.loc + 0x50, &e.offset, 12);
  if (e.location_type == 0x1234) e.location_type = 0x1234;
  return e;
}

// ---- the functions under test ----
enum Fn {
  kStart, kStopEv, kSpawn, kStore, kStopSide, kSetPoint, kReset_, kLocEntityIdx, kAttach, kUpdate, kBatch,
  kStopLine, kReleaseRope, kDie, kRetract_, kSpawnTent, kOnDestroy, kLocPoint, kLocJoint, kLocSideEnt, kLocEnt,
  kLocSetPoint, kLocSetJoint, kLocSetAtt, kLocSetEnt, kLocPick, kLocCopy, kFnCount
};
const char* const kFnNames[] = {
    "0x1032d90 StartWebLine", "0x1032e70 StopWebLine", "0x1032350 Spawn", "0x1032180 StoreLine",
    "0x1032f50 StopSide", "0x10330e0 SetPoint", "0x1031fd0 Reset", "0x10320a0 LocationEntity",
    "0x1034080 Attach", "0x1034e00 Update", "0x1033490 batch", "0x1034720 Stop", "0x1033eb0 ReleaseRope",
    "0x1033870 Die", "0x1034870 RetractTentacle", "0x10347e0 SpawnTentacle", "0x1033340 OnDestroy",
    "0x115fa80 LocationPoint", "0x115fdb0 LocationJoint", "0x1160100 LocationSideEntity",
    "0x11602a0 LocationEntityOf", "0x1160f90 LocationSetPoint", "0x1160f00 LocationSetJoint",
    "0x1161030 LocationSetAttached", "0x11610d0 LocationSetEntity", "0x115f630 LocationPickAttached",
    "0x1033900 CopyLocation"};

struct Args {
  WebLineEvent ev;
  int32_t slot, hand;
  uint8_t side;
  uint32_t handle, joint;
  float dt;
  Vec3 p;
  int32_t index;
  int line;
  int n;
  WebShooterLine* batch[kLines + 1];
  int batch_pick[kLines + 1];
  LineLocation tmpl;
};

void Begin(Set* s, std::vector<Call>* log) {
  S = s;
  L = log;
  L->clear();
  rand_state = W.rand_seed;
  g_msg_n = 0;
  O->exe.ref<uint32_t>(0xc10e6f4) = W.clock;
}

uint64_t RunExe(Fn f, Args& a) {
  Set& s = g_exe;
  WebShooterLine& l = s.lines[a.line];
  uint64_t ret = 0;
  auto& o = *O;
  switch (f) {
    case kStart: o.fn<MSABI void (*)(void*, void*)>(0x1032d90)(&s.m, g_ev.ev); break;
    case kStopEv: o.fn<MSABI void (*)(void*, void*)>(0x1032e70)(&s.m, g_ev.ev); break;
    case kSpawn: {
      uint32_t out = 0xcccccccc;
      o.fn<MSABI uint32_t* (*)(void*, uint32_t*, int32_t, void*)>(0x1032350)(&s.m, &out, a.slot, g_ev.ev);
      ret = out;
      break;
    }
    case kStore: o.fn<MSABI void (*)(void*, uint8_t, uint32_t)>(0x1032180)(&s.m, a.side, a.handle); break;
    case kStopSide: o.fn<MSABI void (*)(void*, uint8_t)>(0x1032f50)(&s.m, a.side); break;
    case kSetPoint: o.fn<MSABI void (*)(void*, const Vec3*, int32_t)>(0x10330e0)(&s.m, &a.p, a.slot); break;
    case kReset_: o.fn<MSABI void (*)(void*)>(0x1031fd0)(&s.m); break;
    case kLocEntityIdx: {
      void* mp = &s.m;
      uint32_t out = 0xcccccccc;
      o.fn<MSABI uint32_t* (*)(void**, uint32_t*, int32_t)>(0x10320a0)(&mp, &out, a.index);
      ret = out;
      break;
    }
    case kAttach: o.fn<MSABI void (*)(void*, int32_t)>(0x1034080)(&l, a.hand); break;
    case kUpdate: o.fn<MSABI void (*)(void*, float)>(0x1034e00)(&l, a.dt); break;
    case kBatch: {
      for (int i = 0; i < a.n; i++) a.batch[i] = a.batch_pick[i] < 0 ? nullptr : &s.lines[a.batch_pick[i]];
      o.fn<MSABI void (*)(WebShooterLine**, int32_t, float)>(0x1033490)(a.batch, a.n, a.dt);
      break;
    }
    case kStopLine: o.fn<MSABI void (*)(void*)>(0x1034720)(&l); break;
    case kReleaseRope: o.fn<MSABI void (*)(void*)>(0x1033eb0)(&l); break;
    case kDie: o.fn<MSABI void (*)(void*)>(0x1033870)(&l); break;
    case kRetract_: o.fn<MSABI void (*)(void*)>(0x1034870)(&l); break;
    case kSpawnTent: ret = o.fn<MSABI bool (*)(void*)>(0x10347e0)(&l); break;
    case kOnDestroy: o.fn<MSABI void (*)(void*)>(0x1033340)(&l); break;
    case kLocPoint: {
      Vec3 out;
      o.fn<MSABI Vec3* (*)(void*, Vec3*, uint8_t)>(0x115fa80)(&l.location, &out, a.side);
      std::memcpy(&ret, &out, 8);
      ret ^= uint64_t(std::bit_cast<uint32_t>(out.z)) * 0x9e3779b97f4a7c15ull;
      break;
    }
    case kLocJoint: ret = o.fn<MSABI uint32_t (*)(void*, uint8_t)>(0x115fdb0)(&l.location, a.side); break;
    case kLocSideEnt: {
      uint32_t out = 0xcccccccc;
      o.fn<MSABI uint32_t* (*)(void*, uint32_t*, uint8_t)>(0x1160100)(&l.location, &out, a.side);
      ret = out;
      break;
    }
    case kLocEnt: {
      uint32_t out = 0xcccccccc;
      o.fn<MSABI uint32_t* (*)(void*, uint32_t*)>(0x11602a0)(&l.location, &out);
      ret = out;
      break;
    }
    case kLocSetPoint:
      o.fn<MSABI void (*)(void*, const Vec3*, uint8_t)>(0x1160f90)(&l.location, &a.p, a.side);
      break;
    case kLocSetJoint: o.fn<MSABI void (*)(void*, uint32_t, uint8_t)>(0x1160f00)(&l.location, a.joint, a.side); break;
    case kLocSetAtt: o.fn<MSABI void (*)(void*, uint32_t, uint8_t)>(0x1161030)(&l.location, a.joint, a.side); break;
    case kLocSetEnt: o.fn<MSABI void (*)(void*, uint32_t)>(0x11610d0)(&l.location, a.handle); break;
    case kLocPick: o.fn<MSABI void (*)(void*, uint8_t)>(0x115f630)(&l.location, a.side); break;
    case kLocCopy: o.fn<MSABI void (*)(void*, const void*)>(0x1033900)(&l, &a.tmpl); break;
    case kFnCount: break;
  }
  FinishMessages();
  return ret;
}

uint64_t RunPort(Fn f, Args& a, Engine& e) {
  Set& s = g_port;
  WebShooterLine& l = s.lines[a.line];
  switch (f) {
    case kStart: StartWebLine(s.m, a.ev, e); return 0;
    case kStopEv: StopWebLine(s.m, a.ev, e); return 0;
    case kSpawn: return Spawn(s.m, a.slot, a.ev, e);
    case kStore: StoreLine(s.m, a.side, a.handle, e); return 0;
    case kStopSide: StopSide(s.m, a.side, e); return 0;
    case kSetPoint: SetPoint(s.m, a.p, a.slot); return 0;
    case kReset_: Reset(s.m, e); return 0;
    case kLocEntityIdx: return LocationEntity(s.m, a.index, e);
    case kAttach: Attach(l, a.hand, e); return 0;
    case kUpdate: Update(l, a.dt, e); return 0;
    case kBatch: {
      for (int i = 0; i < a.n; i++) a.batch[i] = a.batch_pick[i] < 0 ? nullptr : &s.lines[a.batch_pick[i]];
      UpdateBatch(a.batch, a.n, a.dt, e);
      return 0;
    }
    case kStopLine: Stop(l, e); return 0;
    case kReleaseRope: ReleaseRope(l, e); return 0;
    case kDie: Die(l, e); return 0;
    case kRetract_: RetractTentacle(l, e); return 0;
    case kSpawnTent: return SpawnTentacle(l, e);
    case kOnDestroy: OnDestroy(l, e); return 0;
    case kLocPoint: {
      const Vec3 out = LocationPoint(l.location, a.side, e);
      uint64_t ret;
      std::memcpy(&ret, &out, 8);
      return ret ^ uint64_t(std::bit_cast<uint32_t>(out.z)) * 0x9e3779b97f4a7c15ull;
    }
    case kLocJoint: return LocationJoint(l.location, a.side, e);
    case kLocSideEnt: return LocationSideEntity(l.location, a.side, e);
    case kLocEnt: return LocationEntityOf(l.location, e);
    case kLocSetPoint: LocationSetPoint(l.location, a.p, a.side); return 0;
    case kLocSetJoint: LocationSetJoint(l.location, a.joint, a.side); return 0;
    case kLocSetAtt: LocationSetAttached(l.location, a.joint, a.side, e); return 0;
    case kLocSetEnt: LocationSetEntity(l.location, a.handle, e); return 0;
    case kLocPick: LocationPickAttached(l.location, a.side, e); return 0;
    case kLocCopy: CopyLocation(l.location, a.tmpl, e); return 0;
    case kFnCount: break;
  }
  return 0;
}

// Per-function argument draws; returns false when the state would make the original fault (a null rope manager at
// 0xab2790) and the case is redrawn.
void DrawArgs(Fn f, Args& a, Rng& r) {
  a.ev = RandomEvent(r);
  a.slot = f == kSetPoint ? int32_t(r.below(14)) - 1 : (r.chance(80) ? int32_t(r.below(2)) : int32_t(r.below(14)) - 2);
  a.hand = int32_t(r.below(8)) - 1;
  // Manager sides index the rings (0, 1 only); location sides past 1 take the functions' other branches.
  const bool loc_fn = f >= kLocPoint;
  a.side = uint8_t(loc_fn && r.chance(10) ? 2 + r.below(2) : r.below(2));
  a.handle = f == kStore ? RandomLineHandle(r) : RandomEntityHandle(r);
  a.joint = RandomJoint(r);
  static const float kDt[] = {0.0f, 0.016f, 0.033f, 0.1f, 0.5f, 2.5f, -0.01f, NAN};
  a.dt = r.chance(70) ? r.pick(kDt) : r.uni(0, 3);
  a.p = r.vec(200);
  a.index = int32_t(r.below(5)) - 1;
  a.line = int(r.below(kLines + 1));
  a.n = int(r.below(kLines + 2));
  for (int i = 0; i <= kLines; i++) a.batch_pick[i] = r.chance(10) ? -1 : int(r.below(kLines + 1));
  if (f == kAttach && r.chance(85)) a.line = kLines;  // a new line (state 0 mostly)
  RandomLocation(a.tmpl, r);
}

// Lines whose Update the case reaches must have a rope manager (the original dereferences it).
void NeedRopeManager(Fn f, Set& s) {
  if (f == kUpdate || f == kBatch || f == kStart || f == kSpawn || f == kAttach)
    for (auto& l : s.lines) l.rope_manager = kMgrHandle;
  if (f == kUpdate || f == kBatch || f == kStart || f == kSpawn || f == kAttach) W.mgr_reg = true;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  // A Windows TEB: the original's thread-safe statics read gs:[0x58] (TLS epoch at +0x160, above every guard).
  alignas(16) static uint8_t teb[0x2000], tls[0x200];
  static void* tlsvec[4];
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  *reinterpret_cast<int32_t*>(tls + 0x160) = 0x7fffffff;
  for (auto& v : tlsvec) v = tls;
  void* tv = tlsvec;
  std::memcpy(teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();

  ts::Oracle& o = ts::Oracle::get();
  O = &o;
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  // Statics the image's dynamic initializers would set.
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  for (int k = 0; k < 3; k++) o.exe.ref<float>(0xac3cc60 + 4 * k) = -1048576.0f;
  o.exe.ref<int32_t>(0xac3cc6c) = 1;
  o.exe.ref<uint32_t>(0xb224500) = 0x7cdc4d72;  // crc 'igLoc_casingEject'
  o.exe.ref<int32_t>(0xb224504) = 1;
  o.exe.ref<uint32_t>(0xb224508) = 0x8e417006;  // crc 'igLoc_bulletEmit'
  o.exe.ref<int32_t>(0xb22450c) = 1;
  {
    const Vec3 r0{1, 0, 0}, r1{0, 1, 0}, r2{0, 0, 1};
    g_identity_quat = MatToQuat(r0, r1, r2);
  }
  struct Patch {
    uint64_t rva;
    const void* fn;
  };
  const Patch patches[] = {
      {0x28a8970, (const void*)&s_entity},       {0x29bea20, (const void*)&s_comp58},
      {0x29bd860, (const void*)&s_comp80},       {0x29bd7b0, (const void*)&s_handle},
      {0x29ba730, (const void*)&s_owner},
      {0x29ba760, (const void*)&s_actorpos},     {0x28a42c0, (const void*)&s_create},
      {0x29ba570, (const void*)&s_destroy},      {0x29b9e30, (const void*)&s_reset},
      {0x3258280, (const void*)&s_enabled},      {0x344f670, (const void*)&s_reattach},
      {0x34d2ae0, (const void*)&s_entityref},    {0x34d2c40, (const void*)&s_reflive},
      {0x34d2e50, (const void*)&s_refhandle},    {0x36a0940, (const void*)&s_synced},
      {0x36a89e0, (const void*)&s_apcount},      {0x36a8730, (const void*)&s_ap},
      {0x29be8a0, (const void*)&s_iter_begin},   {0x29be600, (const void*)&s_iter_next},
      {0x307ec20, (const void*)&s_random},       {0x2a3eea0, (const void*)&s_fire},
      {0x23eb0b0, (const void*)&s_locator},      {0x10b4050, (const void*)&s_ironloc},
      {0x10d19f0, (const void*)&s_rage},         {0x760860, (const void*)&s_botweapon},
      {0x1460d70, (const void*)&s_spawn_tentacle}, {0xaac7a0, (const void*)&s_acquire},
      {0xab51d0, (const void*)&s_farpoint},      {0xab5290, (const void*)&s_farentity},
      {0xab5230, (const void*)&s_farjoint},      {0xab25e0, (const void*)&s_releasehandle},
      {0xaae910, (const void*)&s_release},       {0x2afa310, (const void*)&s_tent_target},
      {0xf2b9d0, (const void*)&s_shoot},         {0xf2bab0, (const void*)&s_retract},
      {0x2afb180, (const void*)&s_aim_point},    {0x2afae80, (const void*)&s_aim_entity},
      {0x2afa600, (const void*)&s_aim_joint},    {0xf2bed0, (const void*)&s_aim},
      {0x2b16f20, (const void*)&s_hasjoint},     {0x2b16f60, (const void*)&s_haslocator},
      {0x2b15dc0, (const void*)&s_jointm},       {0x2b15fe0, (const void*)&s_locatorm},
      {0x378800, (const void*)&s_pos},           {0x69a850, (const void*)&s_hr_first},
      {0x69a910, (const void*)&s_hr_more},       {0x1033910, (const void*)&s_ray},
      {0x1033c60, (const void*)&s_strike},
  };
  for (const Patch& p : patches) o.exe.patch_jump(p.rva, p.fn);

  ts::Checker k{"webline_events_oracle"};
  Engine engine;
  Rng r(1);
  Set pre;
  Args a{};
  uint64_t hits[kFnCount][4] = {};
  uint64_t ops[kFnCount][20] = {};
  const int only = argc > 4 ? std::atoi(argv[4]) : -1;  // one function's index (kFnNames), for debugging
  for (int fi = 0; fi < kFnCount; fi++) {
    if (only >= 0 && fi != only) continue;
    const Fn f = Fn(fi);
    uint64_t fails = k.failed;
    for (int i = 0; i < n; i++) {
      RandomWorld(r);
      RandomManager(pre.m, r);
      for (int li = 0; li <= kLines; li++) RandomLine(pre.lines[li], li, r);
      DrawArgs(f, a, r);
      NeedRopeManager(f, pre);
      g_exe = pre;
      g_port = pre;
      g_unported = false;
      Begin(&g_exe, &g_exe_log);
      const uint64_t want = RunExe(f, a);
      need(!g_unported, "an unported path (0x1033910 / 0x1033c60) in the original");
      Begin(&g_port, &g_port_log);
      uint64_t got;
      try {
        got = RunPort(f, a, engine);
      } catch (const std::logic_error& ex) {
        std::fprintf(stderr, "%s case %d: port threw: %s\n", kFnNames[fi], i, ex.what());
        k.failed++;
        continue;
      }
      const std::string what = kFnNames[fi];
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&g_port), sizeof(Set)},
                 {reinterpret_cast<const uint8_t*>(&g_exe), sizeof(Set)}, (what + " state").c_str(), uint64_t(i));
      k.eq_u32(uint32_t(got), uint32_t(want), (what + " result").c_str(), uint64_t(i));
      k.eq_u32(uint32_t(got >> 32), uint32_t(want >> 32), (what + " result hi").c_str(), uint64_t(i));
      if (std::getenv("WEBEV_DEBUG") && std::memcmp(&g_port, &g_exe, sizeof(Set)) != 0) {
        auto dump = [](const char* name, const LineLocation& l) {
          std::fprintf(stderr, "  %s ref %llx ent %x", name, (unsigned long long)Ref(l), l.entity);
          for (auto& sd : l.side)
            std::fprintf(stderr, " | t%u e%x j%x p(%g %g %g)", sd.type, sd.entity, sd.joint, sd.point.x, sd.point.y,
                         sd.point.z);
          std::fprintf(stderr, " | a%u\n", l.attach);
        };
        std::fprintf(stderr, "case %d line %d side %u: hr n1 %u n2 %u picks %d %d %d %d\n", i, a.line, a.side,
                     W.hr_n1, W.hr_n2, W.hr_pick[0], W.hr_pick[1], W.hr_pick[2], W.hr_pick[3]);
        for (int q = 0; q < kHitReact; q++) {
          uint64_t rp;
          std::memcpy(&rp, W.hr[q] + 0x10, 8);
          std::fprintf(stderr, "  hr%d -> rec %d h %x\n", q, RecordIndex((void*)rp), Engine::Canonical(RecordIndex((void*)rp)));
        }
        for (int q = 0; q < kRecords; q++)
          std::fprintf(stderr, "  rec%d h %x canon %x slot %d obj %d hr %d\n", q, RecordHandle(q), Engine::Canonical(q),
                       W.slot_ok[q], W.has_obj[q], W.comp_on[q][ClassIndex(kHitReactClass)]);
        for (int q = 0; q < kHitReact; q++) {
          uint32_t x = 0;
          O->fn<MSABI uint32_t* (*)(void*, uint32_t*)>(0x29ba730)(W.hr[q], &x);
          uint64_t rp;
          std::memcpy(&rp, W.hr[q] + 0x10, 8);
          std::fprintf(stderr, "  exe 0x29ba730(hr%d) = %x rp %llx rec8 %x code %02x %02x %02x %02x\n", q, x,
                       (unsigned long long)rp, *(uint32_t*)((uint8_t*)rp + 8), O->exe.at(0x29ba730)[0],
                       O->exe.at(0x29ba730)[1], O->exe.at(0x29ba730)[2], O->exe.at(0x29ba730)[3]);
        }
        dump("pre ", pre.lines[a.line].location);
        dump("exe ", g_exe.lines[a.line].location);
        dump("port", g_port.lines[a.line].location);
      }
      const bool same_log = g_port_log == g_exe_log;
      k.eq_u32(same_log, 1, (what + " calls").c_str(), uint64_t(i));
      if (!same_log && k.failed < 8) {
        std::fprintf(stderr, "  exe calls:");
        for (const Call& c : g_exe_log) std::fprintf(stderr, " %u(%llx,%llx,%llx)", c.op, (unsigned long long)c.a[0],
                                                     (unsigned long long)c.a[1], (unsigned long long)c.a[2]);
        std::fprintf(stderr, "\n  port calls:");
        for (const Call& c : g_port_log) std::fprintf(stderr, " %u(%llx,%llx,%llx)", c.op,
                                                      (unsigned long long)c.a[0], (unsigned long long)c.a[1],
                                                      (unsigned long long)c.a[2]);
        std::fprintf(stderr, "\n");
      }
      // Coverage: calls made, acquires, far-end calls, destroys.
      hits[fi][0] += !g_exe_log.empty() || want != 0 || std::memcmp(&g_exe, &pre, sizeof(Set)) != 0;
      for (const Call& c : g_exe_log) {
        ops[fi][c.op < 20 ? c.op : 0]++;
        hits[fi][1] += c.op == kAcquire;
        hits[fi][2] += c.op == kFarPoint || c.op == kFarEntity || c.op == kFarJoint;
        hits[fi][3] += c.op == kDestroy;
      }
    }
    std::fprintf(stderr, "%-34s %d cases, %llu mismatches; with an effect %llu, acquires %llu, far ends %llu, destroys %llu\n",
                 kFnNames[fi], n, (unsigned long long)(k.failed - fails), (unsigned long long)hits[fi][0],
                 (unsigned long long)hits[fi][1], (unsigned long long)hits[fi][2], (unsigned long long)hits[fi][3]);
    static const char* const kOps[] = {"", "create", "destroy", "reset", "fire", "acquire", "farpoint", "farentity",
                                       "farjoint", "releasehandle", "release", "spawntentacle", "shoot", "retract",
                                       "aimpoint", "aimentity", "aimjoint", "aim", "random", ""};
    std::fprintf(stderr, "   ");
    for (int q = 1; q < 19; q++)
      if (ops[fi][q]) std::fprintf(stderr, " %s %llu", kOps[q], (unsigned long long)ops[fi][q]);
    std::fprintf(stderr, "\n");
  }
  return k.report();
}
