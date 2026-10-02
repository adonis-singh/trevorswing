# Web-zip (Hero::HeroStateWebZip): targeting, motion, exit

Binary: `Spider-Man2.exe` v1.131.0.0, image base 0x140000000, all addresses RVAs. Split out of
`webzip-pointlaunch.md` (point launch: `pointlaunch.md`). Conventions as in `hooks-for-recorder.md`.
Confidence: **high** = read in disassembly and matched by a bit-exact difftest (`tests/zip`);
**medium** = disassembly or decompilation, not tested; **low** = guess.

Port: `port/zip/`, `port/include/msm2/zip.h`, `zip_target.h`. Hooks: `harness/hook/specs/testset/zip.spec`
(the collision query hooks `zip_cq_*` add ~300 MB per session).

| Object | Vtable | ClassInfo | Size |
|---|---|---|---|
| processor `HeroStateWebZip` | 0x5461d88 | 0xb2550a0 | 0x1c0 |
| local driver `HeroStateWebZipLocal` | 0x5461f78 | 0xb2551c0 | 0x318 |
| targeting `Hero::HeroTraversalTargeting` | | | ~0x15050 |

The processor owns the motion (it calls the mover), the driver owns the probes and the exit jump.
Both are constructed on every zip entry and destroyed on exit (high, port-zip-13: driver pointer constant,
processor pointer new each zip): driver ctor 0x13805e0 sets the probe handles `+0x140..+0x164` and
`+0x178..+0x1b8` to 0xffff and `+0x28c = 0` (port `DriverConstruct`), processor ctor 0x1392b30 only the vtable
and `+0x108/+0x110 = 0`, dtor vf5 0x13800d0. Fields neither the ctor nor OnEnter write (driver `+0x1bc..+0x287`
fan directions, `+0x28a`; processor `+0x184`, `+0x1be/+0x1bf`, the attach point of an unset side) hold old heap
memory. Host: `gta/plugin/src/msm2host/zip.{h,cpp}` (HostZip), test `zip_host`.

## 1. Transition in

**TM_TransitionWebZip 0x111b670 prelude** (high, port `ZipInputGate` + HostZip::start, test `zip_host`):
return 0 when HTM `+0x7d3` bit 0. Press window: 0.2 with edx bit 5, else 0xf3c840(r8d) (0.2 for the listed
jump types, 0 for 0x3d, -1 otherwise; negative -> 0.35). Input: zip action 0x8eed688b pressed within the
window (0x1056720) unless kAbilityMode 0x20198eae (LB held) is down (0x1056910), or edx bit 0; and kAimMode
0x514d1888 not down. Then the
other transitions in order: vf +0x450, +0x458, +0x3d8, (ZipTarget init) +0x430, +0x440, +0x3f8, +0x400,
+0x418, 0x1139300, +0x428, +0x410, +0x3e8; HTM `+0x7c0` bit 28 returns 0; then the web-zip branch below.
Callers (edx, r8d): air driver vf36 0x12eab40 `(type == 0x11 ? 0x10 : 0) | (HTM+0xae0 ? 0x8000 : 0)`, jump
type; HeroStateSwingLocal CheckTransitions 0x1330070 (0, 0) while time in state < 0.15; Idle 0x1363bf0 (2);
Run 0x1304320, Strafe 0x1320370, JumpLand 0x12e61d0, SprintMount 0x131b6a0, the wall states. Recorded edx in
port-zip-13: 0/0x10 (air), 0 (swing), 0x48, 0x2, 0x22, 0x102, 0x3; only the air calls started zips.

**TM_TransitionWebZip 0x111b670** (medium): after the other traversal transitions decline, and when
the tracker (`cache+0x260`) allows it, takes the first targeting entry `0x1148ac0(targeting, 0)` and builds
the transition data (td; the builders take td' = td+0x23):
- entry `+0x58` is a zip point (0xfa9d50): `0x1393920(td', actor, entry+0x8c, entry+0x94, flag)`: td'+0 point
  handle, td'+0x5c = the float, flags `|= 2`, bit 18 from the flag, td'+0x38 = zip point position in world
  space (point local position through its entity matrix, 0x310f440).
- otherwise `0x1393a40(td', actor, entry+0xc4, entry+0xdc)` (high): td'+0x38 target point, td'+0x44 normal,
  flags `&= ~6`. Attach points: left `0x1393380(td', 0x28a8970(entry+0xbc), entry+0xf4)`, right
  `0x13934e0(td', 0x28a8970(entry+0xc0), entry+0x100)`, chosen by `entry+0x120/+0x121` and the tracker byte
  `+0x60`; with both sides and tracker byte 0, one side at random (`0x307ec20` bit 15). Each builder stores
  the point in the hit entity's local space (rows of 0x3967b0, `R^T (p - t)`) when the handle resolves, else
  the world point; flags `|= 0x1000` (left) / `0x2000` (right).
- Requests ClassInfo 0xb2550a0.

Processor and driver OnEnter read this td (section 2).

### 1.1 Transition data build (high; port `BuildWebZipTD`, `port/zip/webzip_td.cpp`, test `zip_td`)

Arguments: rcx HTM, edx flags, r8d, r9 anim id pair (nullable). Before the web-zip branch, 0x111b85e..0x111b999
builds td' (ZipTarget, 0x64 bytes, 0x13932f0: handle 0, +0x0c -1, +0x4c 1.0, rest 0) that the other
transitions (vf +0x430/+0x440/+0x3e8) also receive. td' flags (+0x60): bit3 edx bit1, bit5/7/4/6/8/9/10 HTM
+0x7d0 bits 14/16/19/2/18/20/11, bit11 `HTM+0x801 & 4`; with bit6, td'+0x50 = `[[HTM+0x658]+0xf0]+0xd24`.
The web-zip branch (0x111bac8) needs edx bits 1 and 3 clear, re-zip tracker `[cache+0x260]+0x54 < 1e-4`
(0x1161f70) and an entry; after the builders above, `|= 0x800000` when `!(tracker+0x76f & 0x20)`,
`1 > HTM+0xa8c` and `LenXZ_MaxXZ(HTM+0x7b4, +0x7bc) < 12` (not `>=`, NaN sets it). 0x1056b90(input, 0xd69724b0)
when `sm+0xe38 == 0` (input side effect, not ported).
td (0x1392790 init, 0x1393610 copies td' to +0x23): `+0` type id `.data 0xb25511c`, `+4` 0xac, `+0x2f` -1,
`+0x87/+0x8b` anim ids from r9, `+0x93` kind (`HTM+0xa7c`; 4 with edx bit15; 5 with `+0x7d0` bit8), `+0x9b`
re-zip count 0x1161fe0 (`s = c50+c4c+c48; s < 2 ? s : max(c48, 2)`), rest 0. With `cache+0x1c0`: kind 0, anim
0x78a6128 / 0xe51aa00c. Request: SyncStateMachine_RequestState 0x3676d30 from 0x111bd30.
Stack garbage in the request (not written): `+0x1d..+0x20`, and a side's attach point when its builder did not
run (td +0x3b..+0x46 left, +0x4f..+0x5a right); the test masks them.
Attach builders: `0x34d2ea0(td'+off, slot)` handle, `0x34d2c40` valid ? local `((dy*r0.y + dx*r0.x) + dz*r0.z, ...)`
with rows of 0x3967b0 (`abilities::WorldMatrix`) : world point and handle 0. Zip point (0x1393920): world =
`((py*m10 + px*m00) + (pz*m20 + m30), (px*m01 + py*m11) + (pz*m21 + m31), ...)` with the object's raw matrix and
the local point 0x310f440 (curve on obj+0x80, parameter Sat'd; not ported, behind the interface).

### 1.2 HTM vf129 0x111d9d0: ledge crest, point launch or AutoLaunchSling (high; port `CrestTransition`, `port/zip/webzip_crest.cpp`, host `HostZip::crest`, test `zip_host`)

HTM +0x408, called by the swing CheckTransitions (order 3 with dl = early release, 19a with dl = 0). Returns false
on `HTM+0x7ff & 4`, `+0x7c0` bit 28, `+0x7c4` bit 3 or 2, `+0x7d0` bit 8, on `!held && now > HTM+0xa90` (held =
0x1056430([HTM+0x60], swing 0xcd07a28, 0.2, -1, 0, 0); now = game time .data 0xc10e6e0; +0xa90 = swing exit time +
0.25), and without a perch record (0x1148210([[HTM+0x658]+0x258]), the perch target). With record `r`: `d = r+0xc4 -
HTM+0x710`, `dxz = LenXZ_MaxZX(dx, dz)`, `above = dy > Ramp(dxz, 1, 10)*3 + 2`, `f318 = Ramp(LenXZ_MaxXZ(HTM+0x7a8,
+0x7b0), 14, 26)*10 + 12`.
- `+0x7d0` bit 12 and !dl: `dy > 2` requests HeroStateLedgeCrest (ClassInfo 0xb2383e0, return 0x111dcc0) with a
  0x54 td (type 0x813f2053, `+0x24` = r+0x8c (8 bytes), `+0x2c` r+0x94, `+0x30` r[0x98], `+0x34` anim 0x603156fd,
  `+0x38` Norm(dx, 0, dz), `+0x44` 6, `+0x48` 0.44, `+0x4c` f318, `+0x50` 2); else (dy <= 2 or NaN) the tail.
- otherwise `dxz >= 6 || dy >= 1.5` (ordered) requests HeroStateAutoLaunchSling (ClassInfo 0xb2539a0, return
  0x111ddc1; its ClassInfo parent is HeroStateWebZip) with a 0xb4 td: 0x1392790 base, 0x1380040 (type 0x07cc7d15,
  size 0xb4, `+0xac` 20, `+0xb0` 0); zip target (0x13932f0, SetZipPoint 0x1393920 with r+0x8c, r+0x94, r[0x98],
  then 0x13934b0: zt+0x2c = r+0x5c, zt+0x24 = 0, flags |= 0x2000) copied to `+0x23`; `+0x93` HTM+0xa7c, `+0x97` 4,
  `+0x9b` 0, `+0xac` f318, `+0xb0` above. Unwritten: `+0x1d..+0x20`, `+0x3b..+0x46`, `+0xb1..+0xb3`.
- tail: `dxz >= 4` false, else HTM +0x400 TransitionPointLaunch 0x111cb10(0x601, 0).

The sling then runs on the web-zip driver and processor. Its processor vf10 0x137fee0 calls the web-zip vf10
0x13904e0 (clears `+0x1b6`, `+0x1b7`, `+0x1be`, `+0x184`) and sets `+0x1b6` = 1, so SetupMotion caps the zip
distance by the hero position (port `ProcInit`); duration 0.2 (0x137ff10). Entry effects read HeroCameraManager
`+0xd4` (the mode 0x1061090 last applied): 3 at all 87 recorded web-zip entries, 1 at 4 of the 5 slings.
Recorded (19-session test set): 26,401 vf129 calls, 5 sling requests, 1 direct ledge crest, 3 ledge crests from the
sling CheckTransitions.

### 1.3 HeroStateLedgeCrest (high; port `port/zip/ledge_crest.cpp`, `msm2/zip_ledge_crest.h`, tests `zip_oracle`, `zip_lcrest`)

ClassInfo 0xb2383e0. Processor vt 0x5445eb0 (0x198): OnEnter vf11 0x12161a0, OnExit vf13 0x1216580 (web
lines), batch motion 0x1216670 (registered by lea in 0x13ba80; for each processor with `+0x25 & 1` and not
`+0x25 & 2` it calls 0x12171e0(p, dt * p+0x18)). Driver HeroStateLedgeCrestLocal vt 0x5446020 (0x188): OnEnter vf11
0x1217830, CheckTransitions vf12 0x12178f0, OnExit vf13 0x1217a50. 0x12169b0 repeats the OnEnter solve (no caller found).
- Ledge reference 0xfa5300(out, handle, t, flag, 0): point `+4`, direction `+0x10` (LedgePath, 0xfa9d80 for entity
  type 4). 0x1216d30(p, out, 1) = BasisFromDirPos(point + 0.8 dir + (0, `+0x194`, 0), `+0x17c`, up); callers read
  its translation only.
- Processor OnEnter: copies td `+0x24` handle → `+0x108`, `+0x2c` → `+0x110`, `+0x30` → `+0x114`, anim `+0x34` →
  `+0x160`, dir `+0x38` → `+0x17c`, H `+0x44` → `+0x188`, T `+0x48` → `+0x18c`, speed `+0x4c` → `+0x190`, yoff
  `+0x50` → `+0x194`; actor matrix → `+0x118` (identity .data 0xa019980 without one); `+0x168` 0.5, `+0x164` 0.25,
  `+0x170` -1 (8 bytes), `+0x178` 0xffff. With the clip entity (0x28ce180 + EntityRegistry_Lookup): `+0x168` =
  EntityConfig_Range 0x3257000(clip event 0x4ca735f3), else clip `+0x400` * 0.5; `+0x164` = range(0xafea2dde),
  else `+0x168` * 0.5. Then 0xf3ba10(T, H, end.y - `+0x14c`) → g `+0x158`, v `+0x15c`; `+0x18c` = v/g; rate
  `+0x16c` = `+0x164` / TimeToEnd, set on the graph by 0x28ce590.
- 0xf3ba10(T, H, dy, &g, &v): `x = H > 0 ? (dy/H)*(T*0.66) : 0; k = 1/(x + T); v = 2(H + dy)k; g = v*k`.
- TimeToEnd 0x1216e50 (inline in OnEnter and 0x12169b0): 0 when `end.y - hero.y` < 0 or v < -1 (or NaN), else the
  smaller root of `-0.5g t² + v t - (dy + yoff) = 0` in the cancellation-free form (q = -0.5(v ± s), roots q/a and
  c/q); FLT_MAX without a root; linear case `(-1/v)*c`.
- Motion 0x12171e0: `v1 = v - dt*g`, rise `((v + v1)*0.5)*dt`. With B = basis at the ledge point, sh/st = hero/end
  distance along B's forward row: below the end and behind it, push `min(max(st - sh, 0)*f, 12dt)` along forward,
  f = Sat(rise / (ledge.y - (mover `+0x78` + `+0x74` + hero.y))) (1 under 1e-4); past `st + 0.01`, push
  `min(max(sh - st, 0)*f*0.98, 20dt)` along the horizontal hero→end direction, f = Sat(rise / (end.y - hero.y)).
  MoverStandard_Move(disp, facing `+0x17c`). Once falling, the clip rate goes back to 1.
- Driver OnEnter: `+0x174` dir, `+0x180` speed, `+0x140` anim, `+0x184` 1, `+0x170` 0; camera `[cache+0x108]`
  `+0x80` 1, `+0x84` 2, 0xf74520(cam+0xc98, speed*dir). CheckTransitions: false while 1e-4 < TimeToEnd < 1000;
  else `+0x184` = 2v/g and HeroStateJump 0xb245e90 with JumpData (0x12dec80) dir `+0x34` = SetDirection(dir, up),
  type 0x2c, anim `+0x2c`, v `+0x58`, speed `+0x5c`, g `+0x60`, 22 `+0x64`, 1 `+0x74`, 0.2 `+0x78`. OnExit:
  HTT_SetReleaseBlend(0.7 * `+0x184`, `+0x184`), camera 0xf73920.
- Web lines (port `LedgeCrestLines` / `LedgeCrestLineEvent` / `LedgeCrestExitLines`, test `webline_oracle` on the exe
  batch and OnExit). Clip callback 0x1216fc0: StartWebLineEvent 0xc2b52c3b's HandType (event `+0x138`) → `+0x178`,
  StopWebLineEvent 0x430d2232's → `+0x179`. Batch 0x1216670 after the motion: while `+0x170` is -1 it takes the
  manager's delayed pair (0x10ebfb0: delayed[0..1] → `+0x170`/`+0x174`, cleared, timer -1); `+0x179` != 0xff
  releases both; `+0x178` != 0xff acquires kind 3 (HandType 2: slot 0 into `+0x174`, else slot 1 into `+0x170`) with
  the far point at the ledge point (0x1216c80, BasisFromDirPos translation). It also reads joints 0xa8a6e397 /
  0xbb15a07f (0x2b15fe0) without using them. Processor OnExit 0x1216580 (after JumpBase_Deactivate 0x12dfb20): next
  state IsA HeroStateJump 0xb245e90 → 0x10ebbc0(`+0x170`, `+0x174`, 0.5), else releases both.
- Not ported: the clip request, hand IK, the camera calls.

## 2. Motion and exit

### 2.1 Processor (high)

**OnEnter 0x1390520 + AttachPoints 0x13928e0** (`ProcEnter`): target `+0x144 = td+0x5b`,
`+0x150 = Norm(dx, 0, dz)`, `+0x15c` mover velocity, `+0x138` mover up (`mover+0x600`), flag bytes from
`td+0x83` (bit0 -> +0x1b0, bit3 -> +0x1b1, bits 4/5 -> +0x1b2, bit15 -> +0x1b3, bit4 -> +0x1b4), `+0x1b5 = td+0xa7`,
`+0x1bb = !+0x1b5`, re-zip count `td+0x9b`, sling kind `td+0x97`. Attach points (`+0x168/+0x174` with flags
bits 12/13): when neither is set and `td+0x2b == 0` and `(td+0x83 & 0x18) == 0`, the side comes from the sign of
`dot(target - hero, hero right)`; bit 7 sets both to the target.

**vf22 0x1391640**: `T = Duration (+0x68)`, `T = min(T, 0.1)` when `+0x1b5` (the old doc said minimum).

**vf23 0x1391670** motion setup and **vf25 0x1391b30** per frame: formulas in `webzip-pointlaunch.md` 2.1
hold; the exact operation order is in `port/zip/webzip_motion.cpp`.

Root motion (`+0x1bd`, read by vf25 at 0x1391c9e): the only store is OnEnter's `word [+0x1bc] = 0`
(0x13905e3); no instruction in 0x1000000..0x1500000 writes `+0x1bd` (`re/fieldrefs.py 1bd ... -w`, also
0x1b8..0x1bc checked). The root-motion branch of Motion is ported but not reached by this code.

### 2.2 Driver (high unless noted)

**OnEnter 0x1394260** (`DriverEnter`): flag word f = td'+0x60. `+0x2ff` bit1, `+0x300` bit2, `+0x2fc` bit0,
`+0x2fd` bit25, `+0x2fe` bit21, `+0x30b` bit18, `+0x30f` bit23, `+0x301` bit3, `+0x304` bit5, `+0x305` bit6,
`+0x306` bit10, `+0x307` td'[0x63]&1, `+0x308` bit11, `+0x316` bit13, `+0x315` bit12, `+0x302 = (f & 0x30) != 0`,
`+0x309 = bit15 && td'+8 != 0`, `+0x30a = mover+0x744`, `+0x30d = td+0xa8 bit2`. Target `+0x2a4 = td'+0x38`,
`+0x2bc = +0x2c8 = Norm(target - hero)` (y zeroed unless `+0x30d`), `+0x2d4` mover velocity (no platform),
probes 1e30, handles 0xffff, `+0x2f4 = 1`. `+0x28c, +0x2e0, +0x313, +0x314` are written by vf19 0x1394c10,
read only by the visual timers 0x13959f0, 0x1397370, 0x1397b90.

**vf19 0x1394c10** (entry effects on HeroCameraManager `cache+0x108`; port `EntryEffects`, test in `zip_driver`):
f7df50(cam+0x3a8, cam+0x788, 1); with `+0x304` 105f970(cam, 0, 1, 0). Once per zip (`!+0x313`): read cam+0xd4,
then 0x105cfe0(cam, 0) (always called); if either is 3: cam+0x80 = 3, +0x84 = 2, 0x1061090(cam, 0, hero pos, 0),
`+0x314 = 1`; `+0x313 = 1`. If `+0x305` and `+0x2e0 == -1e30` (ucomiss: unordered is equal): `+0x2e0 = 0.15`,
return. Else `+0x2e0 = -1`; `+0x28c` = camera modifier handle: 0x1060330 with `+0x309`, else when 0x105e270(cam,
0) and `!+0x30d` the re-aim (`camera::WebZip_CameraReaim`, port/camera/override.cpp) from `+0x2bc` and the camera
matrix vf16: `+0x310 = |wrap(yaw(dir) - yaw(cam row 2))| > 135` degrees (0x139508d), and when it adds a modifier
0x105fce0 into override slot 0 gives `+0x28c` (then f745e0(cam+0xc98), 105f7f0(cam)). All 94 vf19 calls of the
13:06 set take the re-aim path.

**OnExit vf13 0x1394af0** (`DriverExit`, test `zip_oracle_exit`): base OnExit 0x119f330(driver, next); vf21
0x1395370(driver, next, 0) (zip camera exit); with `[cache+0x88]` and `+0x311` 0x34717c0(c, 0, 0), `+0x311 = 0`;
with `[cache+0x1b0]` and `+0x30c` 0xf2a4f0(c), `+0x30c = 0` (OnEnter turns them on: td+0xa8 bit 0 -> 0x34717c0(c,
1, 0), `+0x311 = 1`; bit 1 -> 0xf2a600, `+0x30c = 1`; both start 0). Only when `+0x30e` (the exit jump ran): event
0x2a3eea0(.data 0xbb51c20, 0x568f249b, id from 0x29ba730(driver), 0, ...), then with `+0x310` 0x145f1f0(actor
`[driver+0x10]`, &`+0x2bc`, 1.0, 0), the stick lock (2.3): after a zip that turned the camera more than 135
degrees the stick is held to the zip direction. AutoLaunchSling OnExit 0x1380400 (`SlingExit`): 0x1394af0, then with
`[cache+0x108]` 0xf73920(cam+0xc98) (SwingCam).

**vf21 0x1395370(driver, next, full)** (`ZipCameraExit`, test `zip_oracle_exit`; OnExit passes full 0): with cm =
`[cache+0x108]`: cm+0x80 = 1, +0x84 = 2, 0xf7bfc0(cm+0x3a8, 1) (clears forced-mode slot 1, set to 8 during zips);
with `+0x309` 0x105c380(cm, 0, 0); then, when 0x105e270(cm, 0) and not 0x11389b0(HTM) (HTM +0x7ff bit 2), and
`full` or (`+0x312` and none of `+0x2fc, +0x2fd, +0x301, +0x309, +0x30a` and cm+0x788 == 8): SwingCam Z override
0xf745f0(cm+0xc98, {1.6, 1.33, -1, -20, 1.5, -8, -25, 8}), and with `[cache+0x80]` the camera shake cm vf 0xc0(&tmp,
0x107dad0(c)+0x26c, "Web Zip Exit", 0, 1). 0x107dad0 is SharedHeroConfig.CameraConfig (+0xe28), so the asset is
ShakeWebZipTrigger (+0x260, id at ref+0xc) = camerashake_webzip_trigger.config, 0x8B5C2011E9ED6036; the handle
goes to a local and is never stopped. This is the zip's only shake: "Web Zip Exit" has one reference, and the
other vf+0xc0 calls in 0x1380000..0x13a0000 are the web tunnel yank (ShakeWebRushFlight) or the states' own vtables.

**CheckTransitions 0x1394750**:
1. if none of `+0x307, +0x306, +0x308`: `[+0x110] vf+0x700(0x7855324c)` true -> return true.
2. `T` = processor `+0x1a0` (0x119f3f0 -> 0x3674340); `TimeInState < T` (jb) -> false.
3. `+0x2fc` -> vf+0xb0 0x13954d0; `+0x2fd` -> vf+0xb8 0x1395940.
4. exit velocity: 0x1396590 when `+0x30d` (not read), else WebZipExitVelocity 0x1395cd0.
5. `+0x2f4 = (rise/fall) * (vy/rise) + vy/rise` (`ExitAirTime`), `+0x30e = 1`; jump vf+0xc0 0x1395990 with
   flags 0x2008 when `+0x301 && !+0x2fc`, else 0x2000; request: anim id (`+0x2e8` if set, else 0x84afbe9 with
   `+0x301`, else 0x1392d20(`+0x2f0`, tracker 0xf2fcd0, `+0x315`, `+0x315 && +0x316`)), rise g, fall g, and with
   `+0x30d` ttp and `LinearStep(NegElev(dir), -pi/2, pi/2)`. Before it: 0xf329f0(tracker) unless `+0x2f0 == 4`,
   momentum reward 0xf37ca0(tracker, vin, &vel) (the air time uses the rewarded vy), zip lockout
   0x1162150(cache+0x260, lockout, 1) and 0x1162120 when `+0x2f0 == 4`. On success `0xf33110(tracker, +0x2f4 *
   0.5)` twice (vf+0xc0 and CheckTransitions). Port: `CheckTransitions` in `port/zip/webzip_driver.cpp`.
6. Step 1's vf+0x700 is HTM TransitionSwim 0x112ede0. vf+0xb0 0x13954d0 dispatches on the target entity's
   components (VehicleAttach / Vehicle -> HeroStateZipToTarget, SyncedAnim* -> HeroStateZipToSyncedAnim /
   ZipToFalconChaseTakedown, ...); vf+0xb8 0x1395940 requests HeroStateForceReturnWebDodge with target
   `+0x2a4` / `+0x2b0`. Neither flag (`+0x2fc` td bit 0, `+0x2fd` td bit 25) is set in any free-roam recording.

**WebZipExitVelocity 0x1395cd0**: as in `webzip-pointlaunch.md` 2.2 with two corrections:
- `vel.y = (2H) * (1/TTP) + speed * dir.y`, `rise = (1/TTP) * vel.y`.
- the re-zip drop (`R` present and entry vy < 0) reads `R+0x8` (ZipLockoutTime), not DropSpeedKept `+0x20`:
  `vel.y = vin.y * R[+0x8] + vel.y`; if > 0: `TTP *= new/old`, `rise = new / TTP`.

**Probes** (high; port `UpdateProbes`, `port/zip/webzip_probes.cpp`, test `zip_probes`); none with `+0x2fc`
or `+0x2fd`:
- 0x1396a30: two 0.25 m sweeps from hero y+1 and y+1.75, 30 m along `+0x2bc`; `+0x168/+0x16c` = distance along
  the direction of each hit, else 1e30.
- 0x1397510: `lim = min(+0x16c, +0x168) - 2`; hits of the 8 vertical sweeps (0.25 m, from `2i*dir + (px, 1+py,
  pz)` up to y `(11+py) + 2i*dy`) count when `!(2i + 4*TimeInState > lim)`: `+0x170 = min(+0x170, hit.y)`,
  with mover `+0x2a8` also `min(+0x170, mover+0x288)`; `+0x174 = +0x170 - 2.5` (1e30 if `+0x170` is 1e30),
  then `min` with the height of the volume containing the hero (0x1007ee0 / 0x1007ff0).
- 0x1396d00 fan (reached with `zip_fan.pad`: zip direction ~90 degrees from the camera): once per zip, `+0x289 = !(camXZ . dir0 >= 0.5)` (camera row 2, robust XZ normalize with
  `vmaxss(|x|, vmaxss(|z|, 0))`); when on: 17 distances of last frame's 0.6 m sweeps; if 4 < centre < 20,
  outward pairs `8 +- k` pick the farther one while `best + 4 < d` (steering `+0x2bc` to that direction); then
  17 new sweeps rotated from AxisAngle(Y, 0.349) by AxisAngle(Y, -0.0388) steps.

**Launch solver 0x1396590** (exit with `+0x30d`, also slingshot; high; port `LaunchVelocity`, test
`zip_launchvel`): HeroSlingshotConfig 0x107dc30, zero/full SlingshotData by the charge weight w (standard
+0x40/+0x68, super +0x108/+0x130 with the TraversalChargeBoostPerk component): lerps `(b-a)*w + a` (ttp up lerps
toward full ttp_level); `pitch = Atan2(y, LenXZ_MaxZX) * -57.2958`, for 0 < pitch < 10 the direction is
flattened and pitch recomputed (pitch is positive for a downward direction); `k = sinf(|pitch * 0.0174533|)`
(Wine CRT); T and speed lerp by k from the Level field to the Down field when pitch > 0, else to the Up field; `vel = (speed*x, y*speed + h, z*speed)`,
`h = (((w+w)*dh + jh) + jh) * (1/T)`; rise = `(1/T) * (down ? h : vel.y)`, fall 22, lockout 1, ttp T.
The web-zip exit never set `+0x30d` in recordings; the three recorded calls are slingshot launches.

**AutoLaunchSling 0x1380170** (driver subclass 0x320 bytes, `+0x318` td+0xac, `+0x31c` td+0xb0; port
`SlingCheckTransitions`, test `zip_check`): the same CheckTransitions with SlingExitVelocity (`k = Sat((hd-1) *
0.142857)`, `S = max(max(min(20 - along, 2), 0) + along, 14)`, `H = (ty - py) + 5`, `T = min(((5 - 5k) + hd + 3) / S,
0.75)`, `vy = 2H/T`, rise vy/T, fall 24, ttp `(1-k)*0.2 + 0.1`), anim 0xc3e028a unless both `+0x315/+0x316`,
0xf329f0 always, blend `+0x24` = ttp, flags 0, one air-time call, no lockout. With `+0x31c` (after the gate) it
requests HeroStateLedgeCrest (ClassInfo 0xb2383e0) through 0x119fac0 with a 0x54-byte td (0x12168c0 on the
0x3674cd0 base: type id .data 0xb23845c, size 0x54, defaults `+0x40..+0x50` = 1, 4, 0.5, 8, 1), then `+0x24` = handle
of the zip target entity (0x34d2d20 on `+0x290` -> entity, 0x34d2ea0 -> handle), `+0x2c` = `+0x2a0`, `+0x30` =
`+0x30b`, `+0x34` = anim 0xbbf6fd08, `+0x38..+0x43` = `+0x2bc`, `+0x44` 4, `+0x48` 0.45, `+0x4c` = `+0x318`, `+0x50`
1.5; bytes `+0x1d..+0x20`, `+0x23`, `+0x31..+0x33` are left unwritten (port `LedgeCrestTD`). Air zips with the stick
sideways (`zip_fan.pad`) enter AutoLaunchSling with `+0x31c` (port-zip-9, frame 3261).

### 2.3 Stick lock HeroInputWorldLockToAngle (high; port `msm2/zip_stick_lock.h`, test `zip_oracle_stick_lock`)

Component class 0xb2620d0 (registration 0x16efc0: size 0x60, parent Component 0xbae4830, ctor 0x145daa0, batch
update A 0x145c210); not MoveInputLock 0xb1f41a0, so StickWorldDirection 0x144e060 does not see it. Fields `+0x48`
dir, `+0x54` stick angle at the set, `+0x58` weight. Setters: the zip's OnExit (`+0x310`, weight 1, remove 0) and
the swing's input 0x1333910 (`if 0x145e9d0(actor, &stick): 0x145f1f0(actor, &stick, 500, 1)`, so it only renews a
lock that exists). Readers 0x145e9d0: swing 0x1333910, air motion 0x12eb300, attach input 0xf41830.
- Set 0x145f1f0(actor, &dir, weight, remove): find (0x29bd860 / 0x29bea20 by actor +0x88) or create 0x28a42c0(actor,
  class, 0); StickWorldDirection(actor, &mag, &angle, 1, 0.02, 0, null, kMoveX, kMoveY, 0, 1, 0) with mag and angle
  0 beforehand; `+0x58 = 0.01 < mag ? weight : 0`, `+0x48 = dir`, `+0x54 = angle`; with `remove` 0x29b9ef0(c,
  {0x145f1a0 = 0x29ba570(c, 0), delay 0, flags 0x10101}).
- Read 0x145e9d0(actor, &dir): the component and `!(0 >= +0x58)` -> dir = `+0x48`, true.
- Batch update 0x145c210(list, n, dt), instances with `+0x25` bit 0 set and bit 1 clear: `+0x58 -= dt * +0x18`;
  0x144db50(actor, &mag, &angle, kMoveX, kMoveY) (0x348a6b0 on the input component 0xb1e7120's device, 0 without);
  removal 0x29ba570(c, 0) when `0 >= +0x58`, `!(mag > 0.01)` or `|WrapPi(angle - +0x54) * 57.2957764| > 10`.
So the zip's lock holds the stick to the zip direction for 1 s while the stick stays within 10 degrees of where it
was at the exit. None of the 17:27 set's 107 zip exits has `+0x310`.

Timing (dev/zip_back, dev/zip_back2; zip.spec `stk_*`, state.spec `state_enter`). Per frame: the hero state's reads
and sets, then the batch update, then the attach input's read; a lock set at the zip's exit is updated in the same
frame. The swing renews the lock every frame (weight 500) from its first one, inside its OnEnter between the
driver's and the processor's enters. The removal the renewal schedules does not run at the frame's end: the lock
lives until the batch update removes it (angle or stick released) or the hero's first state change after the
renewal's frame (4 times in dev/zip_back2: the swing's exit to SwingJump, the lock gone before SwingJump's enter).
The host (`HostStickLock`, `gta/plugin/src/msm2host/zip.h`) arms the removal at the renewal frame's update and runs
it at the next state change; `zip_stick_lock` replays it over both sessions (17,620 checks, 0 mismatches; arming
it at the set instead gives 18).

## 3. Target selection (HeroTraversalTargeting)

Update 0x1151b60 -> 0x11414b0 (context snapshot `+0x40..+0x264`, aim via 0x1148b20) -> 0x114df80 (gather;
calls the fallback builder 0x114e8b0) -> 0x11512e0 (issues queries, including the fan 0x114c900). Query
0x1148ac0 returns the zip point list `+0x13410` (count `+0x14380`, 0x130-byte entries from 0x1457670 /
0x14582a0) or the fallback entry `+0x14a30` when `+0x14b53`.

Entry (0x130): `+0x0` type (0x12 perch zip point), `+0x9c`, `+0xbc/+0xc0` hit entity ids, `+0xc4` target,
`+0xdc` normal, `+0xf4/+0x100` left/right attach points, `+0x120/+0x121` have left/right, `+0x123` valid.

**Aim 0x1148b20** (high, `Aim`): camera forward = row 2 of HeroCameraManager vf16 0x1059030 (current
matrix: 0x2985240 on the camera system .data 0x9efee10, base list, then the override handles +0x1ac/+0x1a8;
the context copy `+0x94` comes from vf17 0x1059220 with flag 1, which takes the system's final camera, list +0x78,
with shake and roll, when set). Basis B = BasisFromDirY(up,
fwd).
- `+0x246`: `e = Sat(NegElev(fwd) * -0.955)`, pitch `-0.1047 - e * 0.9425`, yaw `Atan2(fwd.x, fwd.z) *
  0.99999994`, `FromYawNegPitch(yaw, pitch, 1)`.
- stick magnitude < 0.05, `+0x243` or `+0x246`: robust XZ normalize of fwd.
- else stick world direction (0x144e060: dir, magnitude, angle); when `+0x235` and the direction points into
  the wall plane `+0x214`, it is projected onto the plane and the angle becomes 0 or pi by the hero forward.
  `+0x1503f` path calls 0x1457950 (not ported). Angle mapping in degrees: < 6 -> 0; < 90 ->
  `powf(Ramp(6, 90), 1.05) * pi/2`; < 120 -> pi/2; else `(powf(Ramp(120, 170), 0.8) + 1) * pi/2`, signed;
  result `sin(a) B.r0 + cos(a) B.r2`.

**Fan 0x114c900** (high, `Fan`) `(targeting, origin, filter)`: clears entry `+0x120/+0x121/+0x123/+0`.
- Early out when `(+0x23c || +0x23b || +0x23a) && !+0x246` or any of `+0x237, +0x235, +0x238, +0x23e`:
  `+0x15041 = +0x23c && perch entity has component 0xb2188d0`.
- Length L = 128, 150 with `+0x246`. Ray origin -> origin + L*aim, handle
  `+0x2f4`. 0x146c570 (closest registered zip object within 35 deg, list at .data 0xb262fa0) -> 0.5 m sweep,
  handle `+0x2f8`.
- `+0x246`: `+0x15020 = 0`; perch zip point (`[[actor+0x48]+0x2f8]` component 0xb2188d0, points via
  0x28a8970/0x378800) fills the entry directly (type 0x12, target = pos + 100 * matrix row 2, `+0x15041 = 1`)
  and returns. Otherwise pitch rows [0, -11, 11, 5-e, 15-e, 25-e] (e = aim elevation in degrees), radius 0.25
  for rows 3..5, yaw ±0.16290 rad. Without `+0x246`: `+0x15041` = 0x114f680, `+0x15020 = 0`, rows [0, 11, 22],
  radius 0, yaw ±0.20362 rad.
- Row r: `v = Rotate(aim, AxisAngle(Norm(aim.z, 0, -aim.x), pitch[r] * pi/180))`; three pairs with a/b
  rotated cumulatively by +yaw / -yaw about Y; targets `L*a + origin`, `L*b + origin`; sweep when radius >=
  1e-4 else ray; handles `+0x264 + r*0x18 + c*4`. Then `+0x15033 = +0x246`, `+0x15032 = 1`.

**Fallback builder 0x114e8b0** (high, `FallbackTarget`), runs when `+0x15032`: clears the entry flags, reads
the probes through **0x114d3c0** (`+0x2f4`, then `+0x2f8`: a hit with flags != 0 and not bit 8 becomes one
side, right with `+0x246`, else random bit 15 of 0x307ec20). Step = 11.667 deg (9.333 when `+0x15033`); rows
0..5, pairs at yaw step, 2 step, 3 step read `+0x264` handles (A = left, B = right):
- without `+0x246` (stops at the first decision): yaw >= 25: take both, or complete the side that is
  missing; yaw < 25: any hit decides; both hit -> above 15 deg random both-or-one, else one at random.
- with `+0x246` (all rows): rows >= 4 only fill missing sides; both hit -> done; one side hit replaces the
  current one when it is closer in yaw to the other side (or equal within 1e-4 and closer in row).
- then all 36 handles are released; with `+0x246` missing sides become `pos + 60 aim_xz ± 20 side, y - 16`;
  `+0x247` merges to one right point. Valid when any side: `+0x14b53 = 1`, target `pos + 100 aim`,
  normal `-aim`.

**0x307ec20** (high, `Rand`): global xorshift, state .data 0xc149df8: `t = x ^ (x << 11)`,
`r = (((w >> 11) ^ t) >> 8) ^ w ^ t`, state shifts (x, y, z, w) <- (y, z, w, r).

Collision API: 0x2c00900 sweep / 0x2c006d0 ray `(mgr, u32* out handle, params, from*, to* [rsp+0x28],
radius [rsp+0x30])`; 0x2beea10(handle*) -> result (consumes the handle); hit i at `[res] + i*0x40`: `+0x4`
flags (0x2bf1880), `+0x8` entity (24 bits + table tag), `+0x18` position (0x2bf1a40); 0x2bf17e0 -> entity id.
Bit 8 of the flags is water: on the 19:57 test set every bit-8 hit is 0x120 with no entity (corners_turns:
2,779 at y = -3.0; web_wings: 4 at y 104.674), and no hit has flags 0. Only the probes 0x114d3c0 skip
water; the fallback grid takes any hit. The host's `RayHit::water` carries the bit.

**Platform callbacks** (per frame, before CheckTransitions; port `ProcPlatformMoved` / `DriverPlatformMoved`):
processor HeroStateWebZip_BatchB 0x1392610 and driver HeroStateWebZipLocal_BatchB 0x1395ad0 (states* rcx,
count edx) skip a state unless `+0x25 & 3 == 1`. The platform is `0x35139d0(mover)`; q = 0x3534300 (yaw),
`target = Platform_TransformPoint 0x3533c10(target)`, the vectors `RotateVector 0x31297d0(v, q)`: processor
target `+0x144`, rotated `+0x150 / +0x15c / +0x188`; driver target `+0x2a4`, rotated `+0x2b0 / +0x2bc / +0x2c8
/ +0x2d4`. The driver batch first calls 0x29ba030(drv, 0xb2551c0, 3, dt * drv+0x18) and 0x119fae0(drv) (base
state); 0x13973d0 and 0x13977e0 are the same transform as functions. 0x3534250 (processor batch, result unused)
is a getter. Recorded on the 19:57 web_wings: the target rises with the platform for the last 3 frames of the
zip at 6474.

Aim with `+0x1503f` (= 0xf310d0(tracker, 0): `tracker+0x770 & 0x18`, or `1e-4 < tracker+0x314`): 0x1457950
(port `StickCone`, oracle-tested on 4M inputs): forward = NormXZ_MaxZ0X(camera row 2); `a =
AngleBetween(forward, Norm(stick dir))` (0 if either is the zero vector, NaN compares equal); fold `a > pi/2 ? pi
- a : a`; `r = Sat(fold * 2/pi) * lim`, lim 10 deg when `(+0x234 && +0x245) || (+0x241 && +0x244)`, else 45
deg; result `Rotate(forward, AxisAngle(BasisFromDir(forward, up).r1, side <= 0 ? -r : r))`, side = row 0 . dir.
Not set in any recording.

Not resolved: how 0x11512e0/0x114df80 rank the zip point list against HeroWebZipTargetSelection. In every
recorded query (dev sessions 3-5, test set) the returned entry is the fallback `+0x14a30` or null, never the
list `+0x13410`.

### 3.1 Context inputs (0x11414b0, high, port `ContextFlagsPreAim/PostAim`, `ContextMotion`, tests `zip_ctx`, `zip_ctxnum`, `zip_host`)

- `+0x23c = MoverStandard +0x716 == 0`. +0x716 is the low byte of MoverStandard vf18 0x350ec00, stored by
  0x350ff60: 0 standing, 1 touching ground that is not standable (surface flags, normal below the limit;
  3-frame runs before landings), 2 airborne (air states and the zip).
- Macro bits: HeroMacroState `+0x4c` & mask (vf +0x60). Values per state (port-zip-13): air states 0x20,
  Swing 0x1000, WebZip 0x2000, SwingJump after a zip 0x2020, Idle/Run/SprintMount 0, JumpLandIdle 0x40,
  WallRunMove 0x4, WallGrasp 0x20000, WallCrawlMove 0x4000. The context reads 0x101d4104.
- `+0x243 = [cache+0x128] && [cache+0x128]+0x68 != 0`: set for 24 frames per ground slingshot aim
  (abilities_ground); the same word gates TransitionSwing.
- `+0x214` plane: the tracker wall plane (+0x235), the mover plane MoverStandard vf+0x88 (+0x237, wall crawl)
  or hero row 2 (+0x238); not cleared when the state ends.
- Tracker state 0xf2fcd0 = tracker `+0x130` (0..4), read with component 0xb247140.
- Component values after the aim: with the SwingDriver (0xb24b850) `+0x1dc` = Swing_WorldAttachA 0x1339490,
  `+0x1f4` = its `+0x580` floor height, `+0x1e8` = its `+0x5bc` arc tangent; without it 0, -1e30 (0xf149f2ca),
  (0, 0, 1). With the jump driver (0xb247140) `+0x1f8` / `+0x1fc` = its `+0x24c` / `+0x250` gravity; without
  it 1, 1.

**Velocity and stick section** (port `ContextMotion`, tests `zip_ctxnum`, `zip_host`), after the camera head:
`+0x148` = MoverStandard vf+0x80 (r8 0); `+0x178` speed (Len, max(max(|z|,|y|),|x|)); `+0x17c` XZ speed
(max(|z|,|x|)); `+0x154` = Normalize 0x38a3d0 of it when speed >= 0.001, else hero row 2 `+0x74`; `+0x160` its
XZ normalize when x^2 + z^2 >= 0.01, else hero row 2; `+0x16c` = (z, 0, -x) of `+0x160` normalized; `+0x180` =
NegElevation 0x4c15d0(`+0x154`) * 57.29578. StickWorldDirection 0x144e060 (actor, &`+0x1d8`, args 1, 0.02, 0,
0, 0x4453c00, 0x73420c96, 0, 1, 0; the aim's call passes 0.16 for the third) writes `+0x184` and is copied to
`+0x190` and `+0x19c`. Below magnitude 0.05: `+0x184` = XZ velocity direction when its length is above 0.05,
else row 2 of the hero transform `[[targeting+0x10]]`; `+0x190` = flat camera forward (`+0xb4`, `+0xbc`);
`+0x19c` = flat hero forward (`+0x74`, `+0x7c`). Sides (z, 0, -x) normalized: `+0x1b4` of `+0x184`; `+0x1c0`
and `+0x1cc` both of `+0x190` (0x1141fa4 reloads `+0x198`, so `+0x19c` has no side of its own), with the
max taken as max(|z|, max(|-x|, 0)).

**Skipped entity** `+0x25c` (packed handle `(h+8 & 0x7ff) << 20 | (h+0xc & 0xfffff)`) and `+0x260` (seconds,
-1 when none; 0x1140280 sets -1): the entity perch gather 0x11429c0 skips it. Only 0x114f520 sets it
(`+0x260 = max(time, 0.0001)`, a leaf without .pdata), called only by 0x1204a40, the exit request of
BeamIdle / BeamMove / DynamicSplineMove (vf12 0x120a530, 0x120d250, 0x1212dd0): after a granted transition it
skips the perched entity (`[state+0x140]+0x34`) for 1.25 s. The context counts it down (`ContextTail`). Port
`SkipTarget`, `HostZip::skipTarget`; the GTA host has no beam states, so nothing calls it there. Seen once
in testset.new (peter_zip_wings frame 5358, BeamIdle to Run); `zip_host` applies such game writes through
`skipTarget` and fails on any other outside write.

The fan clears the entry (`+0x123`) every frame; the next frame's first fallback (inside the TD query or the
targeting update) sets it again. Engine RNG (.data 0xc149df8, xorshift 0x307ec20) is shared with every
system, so the side choice (bit 15) depends on draws elsewhere in the frame.

### 3.2 HeroWebZipManager (high, port `port/zip/webzip_manager.cpp`, test `zip_mgr`)

ctor 0x1161d80; update 0x1161e50 (per manager of the update list, `dt * scale`); state change 0x1162000
(from HTM 0x11396f0 on every state change, ClassInfo IsA 0x29ba530); lockout/re-zip count 0x1162150; 0x1162120
(`+0x5c` 3 or 4); gate 0x1161f70 (`+0x54 < 1e-4`); re-zip count 0x1161fe0. Field layout in `zip_manager.h`.

### 3.3 Perch candidates (high, port `port/zip/webzip_perch.cpp`, `msm2/zip_perch.h`, tests `zip_perch_oracle`, `zip_perch_issue_oracle`, `zip_perch`)

What HTM vf129 0x111d9d0 reads through 0x1148210: ledge points from LedgePathHunter list 2, built every
frame inside the issue 0x11512e0. Pool at `+0x9b10` (0x80 records of 0x130, count `+0x13310`), type-2 list
`+0x13328` (4 pointers, count `+0x13348`), type-1 list `+0x13378` (2, count `+0x13388`), both ranked by
`+0x118` Score through 0x1141450 (swaps pointers while the new score is greater).

**Gather 0x1142750.** aligned = `(stick.y cf.y + stick.x cf.x) + stick.z cf.z > 0.7` (cf = `+0x138`).
Standing entity: 0xf2f5b0 -> u64 `+0x34` -> 0x34d2d20. Hunter list 2 from 0xfa1840(`[cache+0x270]`, 2, &n).
Per entry: stop at 0x80 records; entity 0x34d2d20(handle), LedgePath component (ClassInfo 0xb1f8b70) by
`entity+0x88` (0x29bd860 on `+0x80`, else 0x29bea20 on `+0x58`); skip without entity or component or when it
is the standing entity. Builder 1 when (kind < 4 or kind 9) and `!+0x250`; builder 2 when `!+0x250`, aligned
and `+0x242` (or the .data debug byte 0xb223daa). Each success takes the record (`count++`).

**Builder 1 0x1150be0** (type 1): 0xfa1470(rec+0x58, src, hero pos, stick, mode 1); d = point - hero;
`a = side . d`, dist = stick . d, facing = stick . XZnorm(d), n = Norm(d - a side). Accept when dist < 20,
a < 0.5, -1 < dy < 3, facing > 0.998 (0x3f7f7cee), stick . n > 0.93 (0x3f6e147b). Target/Adjusted = point,
Normal = side, Dist = dist, Score = facing, Type 1, into the type-1 list (cap 2).

**Builder 2 0x114f6c0** (type 2): kind in mask 0x24e (1, 2, 3, 6, 9); speed >= 6 or `+0x23e`; bounds
0x39c130 (world sphere of `[entity]`): rejected when both |C - eye| and |C - hero| exceed r + 28.
0xfa1470(eye, velDir, mode 9: the side is kept, paths facing away skipped). Tests on d = point - hero:
dy in [-4, 12], horizontal <= 16, |d . velSide| < 0.45 and |d . side2| < 0.45, the second replaced by
`XZnorm(d) . stick2 > 0.5` when horizontal < 3 and |dy| < 3. side . d > 0 flips the reference flag (0xfaa060)
and the side; then side . velDir must be <= -0.5. `+0x23e`: SwingReach 0x1152e20. `+0x23f`: ballistic test
(speedXZ >= 6, elevation in [-45, 45], |d| <= 12, horizontal <= 10, dy in [-2, 6]; T = (h + 0.5)/speedXZ,
rise with `+0x1f8` until vy/g, then `+0x1fc`; the height at T must be in [p.y - 7, p.y + 1]). Record: Id =
`(entity+8 & 0x7ff) << 20 | (entity+0xc & 0xfffff)`, Dist/Facing from camera row 2, Type 2, Kind, PathFlags
= component `+0x78/+0x7c`, Score = 0x1456b40 (flag bit 20); into the type-2 list (cap 4).

**Issue 0x1149db0**: `+0x15030 = 1`, `+0x14394 = 0`; per type-2 record: SweepCount 0, P = Target + 1.25 up;
0x28a8970(&Id); with a CustomPointLaunch component (0xb1f88f0) the object 0xf981d0 is ignored for the sweeps,
else the direct test 0x1457130 (radius 0.55). From origin o: h = |P - o|xz, ang = -atan2(P.y - o.y, h)
degrees; arc point Q from w = min(1.5 - Sat((ang - 20) 0.04), max(h, 0.5)) and the ramps
`Sat((h - 4)/6)`, `Sat((ang - 5) 0.1)`, `Sat((|ang| - 10) 0.05)`; sweeps o -> Q (stepped) and Q -> P, radius
0.4; three required sweeps along +-3 m of the ledge at T.y - 1, -2, -3; then the ignore is released. The
sibling issues 0x114b750 / 0x114b8f0 / 0x11520c0 (other threads) own `+0x15038` / `+0x15039`.

**Selection 0x1148210**: when `+0x15030`, CollectSwept 0x14582a0 over the type-2 list into `+0x13ec0`
(at most one, count `+0x14394`; 0x14582a0 zeroes the count and the output Type first), clears the flag;
returns the record when the count is non-zero.

### 3.4 Near-ledge gather 0x11429c0 (ported, exe oracle)

Called by the issue 0x11512e0 (0x1151664) right after its first sweep, before 0x114a550, the slot and type-3
sweeps and the perch gather 0x1142750. Clears the slot flags `+0x14693` / `+0x148f3`; returns when `+0x252`
(lock 0x21). Walks LedgePathHunter list 5 (0xfa1840(`[T+0x48]+0x270`, 5, &n); 4 m around the hero, dy -4..4) and
per entry, while `+0x13310 < 0x80`: entity 0x34d2d20(entry `+0x34`) with its LedgePath component; skips the
standing entity (0xf2f5b0 `+0x34`), the skipped entity `+0x25c`, component flag bit 16 (`+0x78`), components
without flag 6 (0xf9b220) and kinds 0 and 5. P = hero position, plus 0.5 * hero up (`+0x64`) when 0x144eba0(up,
(0,1,0)) (`|d| <` .data 0x99c185c 0.75 for d >= 0, 0x99c1864 0.85 below: the hero is tilted); the entry copy gets
t = 0x29e7250(path, P, 4) and the refresh 0xfaa060. Then:
- 0x1150860 (all kinds): type 3, closest point to the hero (kind 4: t = 0.5, curve point 0x310f440 through the
  path matrix); kept when dxz < `((3(1-a)+1) - ((1-a)+1)/2) b + ((1-a)+1)/2` with a = Sat((|v|xz - 1)/7), b =
  Sat((|dy| - 1)/7), and -5 < dy < 0.5; SetRef 0xfaa0a0, score 0x1147f70 (w 1), InsertPerch into `+0x13390`
  (4, count `+0x133b0`).
- kinds 2, 3: 0x11504f0, type 0xc: closest point to P measured in the hero frame: |up - (tilted ? 0.5 : 0)|
  <= 0.25 and lateral <= 2; Id packed, score 0x1147f70, best one in `+0x133b8` (count `+0x133c0`).
- kind 2: 0x114ff00 into the slot `+0x14570` (flag 0); kinds 1-3: into `+0x147d0` (flag 1). Point within 0.35
  in height, forward dot with `+0x19c` in [-0.2, 1], side `|.+0x1b4|` <= (LinearStep(fwd, -0.2, 1) + 1) 0.3;
  near an open path's end (< 0.2 m from point 0 or n-1, 0x795640) along-tangent <= 0.5, across <= 0.66 -
  0.46 LinearStep(along, 0.3, 0.5) and stick-facing >= 0.5 + 0.3 LinearStep(along, 0, 0.5); elsewhere along <=
  (flag ? 0.25 : 0.15), across <= (flag ? 1 : 0.25). Keeps the horizontally closest (`+0x10c`), sets the slot's
  `+0x123`, type 0xc, Id.

Score 0x1147f70: `+0x10c` = 3D distance, `+0x114` = facing (XZ direction . stick `+0x184`, 1 when the stick
magnitude `+0x1d8` < 0.05), `+0x118` = ((1 - Sat(dist 0.2)) 0.5 + Sat((facing - 0.7) 3.333)) 0.6667 w.

Consumers. Slots: sweeps 0x1457670 + 0x14578a0 in the issue (debug bytes .data 0xb223da4/5), selection
0x114d7a0 (0x14582a0 into `+0x146a0` / `+0x14900`, flags `+0x147c3` / `+0x14a23`), read through 0x11481e0 /
0x11486a0 by HTM vf213-215 (0x112d700/740/910), which the ground states call (Run, Idle, JumpLand, SlopeSlide,
AimMode, ...). Type 0xc: 0x114a550 sweeps, HTM vf216 0x112db90 (wall crawl Fire/Move/Perch). Type 3: sweeps in
the issue, HTM vf217/218 0x112e020/0x112e110 via 0x11486e0; vf218 is the air states' "beam / perch enter"
(JumpLocal_CheckTransitions order 10, `Tm6d0` in port/state/air_exit.cpp). The GTA host runs the gather, the type-3
sweeps and the selection in HostZip::target / nearPerchTarget, and the air's Tm6d0 enters HostBeam on the record.

Type-3 sweeps and selection: the issue sets `+0x14388` = 0 and, when `+0x133b0` > 0, `+0x15034` = 1 and per
record SweepCount = 0, IssueOverTest 0x1457670(rec, FanOrigin(-1) 0x1457040, 1, flags 0) and IssueSandTest
0x14578a0 on the target. 0x1457670: A = (h + T.y) above the target, min(|T - o|xz / 2, 2) short of it toward o
(straight back along x when the squared XZ distance is below 1e-15); sweeps StepToward(o, A, flags) -> A and A ->
the point above the target, radius 0.4 (.data 0x99e83a4). The selection 0x11486e0 runs CollectSwept 0x14582a0
over the type-3 list into `+0x13b30` (at most one, count `+0x14388`) when `+0x15034`, clears it, and returns the
record when the count is non-zero.

Port: `port/zip/near_ledge.cpp` (`msm2/zip_near_ledge.h`: GatherNearLedges, BuildPerch, BuildCrawlPerch,
FillSlot, IssueNearPerchSweeps, SelectNearPerch), IssueOverTest in `port/launch/issue.cpp`. Exe oracle
`zip_near_ledge_oracle` (gather with all three builders, IssueOverTest, selection): 1,000,000 random cases each,
0 mismatches (842,536 type-3 and 179,033 type-0xc records, 224,990 slot fills, 127,745 tilted heroes); 22
mutations caught.

## 4. Config

WebZipSetupConfig, WebZipReZipData, HeroSlingData: `webzip-pointlaunch.md` section 4. Only 0x107d430
(outdoor, `holder+0x1098` else `+0x1018`) has run in the recorded sessions.

## 5. Unresolved

- Ranking of the zip point list (0x11512e0, 0x114df80, 0x1457670, 0x14582a0); not used in free roam.
- Zip point curve 0x310f440 and the fan's perch-entity lookup (0x1433dda50, 0x28a8970, 0x378800): behind
  interfaces, 0 recorded occurrences.
- vf+0xb0 0x13954d0 entity dispatch as a decision function (`+0x2fc` never set).
- Config getters 0x107d340 (TargetData targets, HeroConfigManager +0x58 clear) and 0x107d3e0 (0x14543b0): never
  called in free roam. 0x107d430 (air zips) and 0x107d390 (td bit 23, zips just after a street jump) are recorded.
- Force return (`+0x2fd`) is ported and replayed against hero_request_transition, but never set in recordings.
