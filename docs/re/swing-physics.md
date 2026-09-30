# Hero::HeroStateSwingLocal swing physics (static RE)

Binary: `Spider-Man2.exe` v1.131.0.0. All addresses are RVAs. `this` is the `Hero::HeroStateSwingLocal`
driver (size 0x730). Sources: Ghidra decompilation (`re/decomp.sh`, output in `data/re/decomp/`) and
disassembly (`re/disasm.py`; full Physics listing saved to `data/re/phys_1334640.asm`). Confidence:
**high** = read in disassembly and consistent with the decompiler; **medium** = decompiler only, consistent
with surrounding code; **low** = interpretation or guess.

Notation: `vec3` = 3 floats. `h` = sub-step = `dt * 0.25`. `P0` = `this+0x404` (hero position at frame
start). `M`, `Tr` = attach-object rotation rows `+0x490/+0x4a0/+0x4b0` (16-byte stride, 3 floats used) and
translation `+0x4c0`. `Inv` = 3x3 rows `+0x4d0/+0x4dc/+0x4e8` (12-byte stride). `World(l) = l.x*row0 +
l.y*row1 + l.z*row2 + Tr`; `Local(w) = (w-Tr).x*Inv0 + (w-Tr).y*Inv1 + (w-Tr).z*Inv2`.
`A = World(+0x4f8)` (attach point A), `B = World(+0x504)` (attach point B). Angles are degrees unless marked.

## 1. Common idioms and math helpers

These occur inline dozens of times. A port must use exactly these forms (no FMA anywhere, see section 8).

| Name | Definition | Where / confidence |
|---|---|---|
| `Len(v)` | `m = max(|v.x|,|v.y|,|v.z|)` (actual max order varies: usually `max(max(|z|,|y|),|x|)`); `s = 1/m`; `r = sqrt((s*v.x)^2 + ...) * m`; result `0 < m ? r : 0` (vcmpltss+vblendvps). Also as function `0x4c1700`. | high (0x4c1700) |
| `Len2(v)` | same on (x,z) only. | high |
| `Dist(a,b)` | `Len(a-b)`, function `0x42a120`. | high |
| `Norm(v)` | `m = max abs comp; if 0 < m: v' = v*(1/m); v' *= 1/sqrt(|v'|^2)` else `v` unchanged. Function `0x38a3d0`. Two true divisions (1/m, 1/sqrt). | high |
| `Norm2(x,z)` | same on (x,z), y forced to 0. | high |
| `SetLen(v, L)` | `q = |v|^2` (plain sum of squares, no scaling); `s = L / sqrt(q)`; result `q < 1e-15 ? (L, 0, 0) : v*s`. 1e-15 = `0x26901d7d`. | high |
| `Proj(v, d)` | `q = |d|^2; s = (|q| > 1e-15) ? dot(v,d)/q : 0; w = s*d`. Some sites multiply by a precomputed `1/q` instead of dividing (Physics loop, 0x1334f5e). | high |
| `Ramp(x,a,b)` `0x424bc0` | `if |b-a| > 1e-4: clamp((x-a)/(b-a),0,1); elif x < a: 0; elif a < x: 1; else 0.5`. Also inlined many times. Args: xmm0=x, xmm1=a, xmm2=b. | high |
| `Sat(x)` | `min(max(x, 0), 1)` (vmaxss then vminss). | high |
| `MoveTowards(a,b,r,dt)` `0x3113c10` | `d = b-a; return a + sign(d)*min(|d|, r*dt)` (sign via blend on `0 <= d`). | high |
| `MoveTowardsV(a,b,r,dt)` `0x3113f10` | `d = b-a; l = Len(d); k = (l != 0) ? min(r*dt, l)/l : 0; return a + d*k`. | medium |
| `ExpDecay(cur,tgt,c,dt)` `0x3113120` | `f = expf(c*dt); return (1-f)*tgt + f*cur`. | medium |
| `SpringStep(cur,tgt,*vel,c1,c2,maxRate,dt)` `0x3113210` | If `dt > 0` and (`cur != tgt` or `*vel != 0`): `d = tgt-cur; lim = (0 < maxRate) ? maxRate*dt : 1e30; e = pow(exp((double)c2*0.033333333), (double)dt)` (CRT `exp`, `pow`); `x = (float)((1-e)*(double)*vel) + *vel; x = x*0.5*dt; f = expf(c1*dt); step = x + (1-f)*d; step = clamp(step, -lim, lim); step = clamp(step, -|d|, |d|); *vel = step/dt; return cur + step`. Otherwise returns `cur`. | high (disasm 0x3113210..0x311337c) |
| `RotToward(from,to,*angVel,c1,c2,maxRate,dt)` `0x3113520` | `a = acos(from·to)`; if `a > 1e-4`: `ax = Norm(from × to)`, `a = a - floor(a/2π + 0.5)*2π`, `a' = SpringStep(0, a, angVel, c1, c2, maxRate, dt)`, wrap `a'` the same way, `out = Rotate(from, AxisAngle(ax, a'))`; if `dot(ax, out × to) < 0`: overshoot, `*angVel = a/dt`, `out = to`. Always returns `Norm(out)`. | medium |
| `AxisAngle(ax, ang)` `0x31235c0` | `(s,c) = sincos(ang*0.5)` via `0x3126ed0` (s written to first out, c to second); `l = Len(ax)`; `k = (0 < l) ? s/l : 0`; quat `(ax*k, c)`. | high |
| `Rotate(v, q)` `0x31297d0` | builds 3x3 `R = QuatToMat(q)` (`0x311e450`) and returns row-vector `v*R`: `out.x = v.x*R0 + v.y*R3 + v.z*R6`, etc. | high |
| `QuatToMat` `0x311e450` | `R0 = ((x²-y²)-z²)+w²; R1 = xy+xy+wz+wz; R2 = (xz-wy)+(xz-wy); R3 = (xy-wz)+(xy-wz); R4 = ((y²-x²)-z²)+w²; R5 = yz+yz+wx+wx; R6 = xz+xz+wy+wy; R7 = (yz-wx)+(yz-wx); R8 = (z²-(y²+x²))+w²`. | high |
| `Slerp(a,b,t)` `0x3129a20` | `la=Len(a), lb=Len(b)`; unit `â,b̂` (only if len ≥ 1e-4); `c = clamp(â·b̂,-1,1)`; `o = Norm(b̂ - â*c)`; `θ = acos(c)` (`0x3126590`); `r = (â*cos(θt) + o*sin(θt)) * ((lb-la)*t + la)`. | medium |
| `SlerpDir(a,b,t)` `0x3129880` | as Slerp without the length term, inputs assumed unit. | medium |
| `FromYawPitch(yaw,pitch,L)` `0x3128980` | `L*(sin(yaw)cos(pitch), sin(pitch), cos(yaw)cos(pitch))`. | high |
| `NegElev(v)` `0x4c15d0` | `-atan2(v.y, Len2(v))` (radians). Positive when v points down. | high |
| `atan2(y,x)` `0x3126910` | engine double-precision atan2 (not CRT). | medium |
| `AngleBetween(a,b)` `0x31272c0` | `acos(clamp((a.y*b.y + a.x*b.x) + a.z*b.z, -1, 1))`: leaf that tail-calls acos 0x3126590. | high |
| `acos(x)` `0x3126590` | double: `t=|x|`; `y = 1/sqrt(max(1-t,0))`, refined 3 times `y = y*1.5 - (y*y)*(y*((1-t)*0.5))`; `p(t) = A&S 4.4.46` evaluated in Estrin order (see codegen.md) with coefficients 1.570796305, -0.2145988016, 0.0889789874, -0.0501743046, 0.030891881, -0.0170881256, 0.0066700901, -0.0012624911 (data at 0xa019b50..0xa019b88); `acos = p*(1-t)*y` for `x ≥ 0`, `π - p*(1-t)*y` for `x < 0`; converted to float. | medium (constants high) |
| `sincos` `0x3126ed0`, `sin` `0x3127090`, `cos` `0x3126af0` | engine double-precision implementations with `vroundsd` range reduction. Not decompiled here; must be ported exactly. | low |
| CRT imports | `0x506fc9b` = `cosf`, `0x506fca1` = `expf`, `0x506fd61` = `exp`, `0x506fe09` = `pow` (api-ms-win-crt-math). | high |
| `TimeInState(this)` `0x3673d70` | `(float)(now_double - *(double*)(this+0xe0))`. | high |
| collider samples `0x1466c20(c,i)` | `*(float*)(c + 0xa8 + 4*i)`, `c = this+0x140` (SwingCollider). Indices -3..3 used. | high |
| `0x1466c30(c)` | `n = 0; for k=1..4: if s(0) < 2k break; n = k`; returns `min(n,3)`. | high |
| `0x1466c70(c,i,side)` | `*(float*)(c + 0x160 + 4*(i + (side^1)*4))`. | high |

`WrapPi(a) = a - floor(a*0.15915494 + 0.5)*6.2831855` (vroundss mode 1 = floor).

## 2. Frame order (UpdateMotion 0x133b2b0) — verified

Ported in `port/swing/motion.cpp`; `swing_motion` (port vs recording) and `swing_motion_oracle` pass with
0 mismatches. Where sections 2 and 3 differed from the asm, the text below is the corrected version.

1. Upright actor transform (0x133b374): `M = 0x311dad0 BasisFromDirPos(xf.pos, xf.row2, (0,1,0))` on a copy
   of the actor transform (`[[this+0x10]]`; the output aliases the inputs, the function reads them before
   writing), written back with `Transform::SetMatrix 0x2cf66b0`. Then `+0x3c8 =
   0x1007ee0(&position)` (volume object), `0x1468b90(actor, &+0x71c, &+0x720)`.
2. Attach points (0x133b3c8): `A0 = World(+0x4f8)` with the old local A. `Bw = World(+0x504)` computed with
   `x = (b.x*R0.x + b.y*R1.x) + (b.z*R2.x + T.x)` (y and z in the usual order). `+0x4f8 = proc+0x1ac`
   (0x132a8c0 RefreshAttach, `proc = 0x119f3f0(this)`). `+0x510 = Bw`; `+0x4f4 = dt >= 1e-4 ? Len(Bw - old
   +0x510) * (1/dt) : 0` (reciprocal multiply 0x133b5db; 0, not unchanged, for small dt).
3. Angle trackers: `ArcAngles(Bw, +0x404, +0x5c8, keepSign 0)` -> tilt, arc. `prevArc = (+0x650 == 1e30 or
   NaN) ? arc : +0x64c` (vucomiss). `+0x658 = (+0x658 == 1e30) ? tilt : +0x658`; `+0x654 = tilt`; `+0x650 =
   prevArc`; `rate = (WrapPi(arc*0.017453292 - prevArc*0.017453292) * 57.295776) * (1/dt)` (0x133b783,
   reciprocal); `+0x64c = arc`; `+0x640 = (+0x640 == 1e30 or NaN) ? rate : old +0x63c`; `+0x63c = rate`.
   `+0x644 = (57.295776 / Len(A0 - M.pos)) * Len(+0x5c8)` (A from the old +0x4f8, position of the upright M).
4. `0x14684c0(this+0x140, dt)` SwingCollider update (`msm2::attach::collider_update`, docs/re/attach-points.md).
   Inputs read through the owner: `+0x598` (swing velocity), `+0x404`/`+0x40c` (hero position), the hero's
   MoverStandard (Actor_FindComponent with ClassInfo 0xc22b320, the object HeroPointerCache+0xf8 caches)
   velocity `0x350f0e0(mover, out, 0)` = `(+0x2d4 - +0x3c4) * k` (flag 0: no offset term), TimeInState.
5. `0x1333910(this, dt)` (3.1), `flag = 0`, `0x1334640(this, &disp, dt)` (section 4), `0x1334140(this,
   &facing, dt, &flag)` (3.2).
6. Entry blend, if `1 > +0x5f8`: `mv = mover vf16 0x350f0e0(mover, out, 1) = ((+0x2d4 - +0x3c4) - +0x304) *
   (0 < +0x44c ? 1/+0x44c : 0)`; `b = +0x5f8`; `nb = MoveTowards(b, 1, 2, dt)`; `+0x5f8 = nb`; `k = Sat((nb -
   b)/(1 - b))`; `disp.x = (disp.x - dt*mv.x)*k + dt*mv.x`, `disp.z` likewise.
7. `0x133b020(this)` (3.3).
8. If `0 > +0x57c`: `+0x57c = Sat((V.y - -5) * 0.11111111)`.
9. Camera (no driver writes): component of handle `[cache+0x108]+0x1a8` (0x28a8970, then 0x29bd860 or
   0x29bea20 by word +0x88); if there is one: `(t0, t1) = 0x33339b0`, `(c0, c1) = 0x33339a0`, `k =
   TimeInState < 0.33 ? +0x57c : 0`, `0x3333e10(comp, MoveTowards(c0, t0 - (t0+50)*k, 100, dt),
   MoveTowards(c1, t1 - (t1+50)*k, 100, dt), 1)`.
10. `0x113a4e0([+0x110], on)` stores `on` at +0xa54: `on = byte 0xc279a63 == 0 && +0x698 == 1 &&
    NegElev(+0x5bc) * -57.295776 > 45`.
11. `0x133a500(this)` (3.4).
12. HeroStateSwingAction message (descriptor `+0xf8`, field slots by 0x3093b20, writes by 0x3505730, posted
    by 0x3678bf0): `0xcb86ef8f` = disp (12 B), `0xb37847ee` = facing, `0x44d96bd9` = `+0x598`,
    `0x25f068d0` = `+0x5bc`, `0x5becae87` = `+0x634` (4 B), `0x7a248ff0` = flag (1 B). `+0x614 = dt`.
13. `0x133c7e0(this)` (3.5).

## 3. Non-physics helpers called by UpdateMotion

### 3.1 0x1333910 UpdateInputAndConfig(this, float dt) — verified (`port/swing/input.cpp`)

- `+0x414 = camera matrix` (HeroCameraManager vf16 0x1059030), `+0x3d4 = actor matrix` (`+0x3f4` forward row,
  `+0x404` position). `+0x460 = 0`, then `+0x454 = 0x144e060(out, actor, &+0x460, &+0x464, ...)` (world stick
  direction, magnitude, angle in rad).
- If `+0x72c`: `n = Norm2(camera row 2)`; if `0.05 > +0x460` or `n·stick > 0.5`: `+0x72c = 0`; else `stick =
  0x1457950(stick, camxf, 0.7853982)` and `+0x464 = +0x684 = Atan2(l.x, l.z)` with `l` = stick in camera
  coordinates (`Inverse` 0x3b4cd0 of the 3x3 camera rows). The BasisFromDirection call at 0x1333b17 is dead.
- If `0.05 > +0x460`: `stick = Norm2(camera row 2)`, then 0xf30200: when tracker `+0x76e & 0x20`, `stick =
  trk+0x3a0 * BasisFromDirY((0,1,0), camera row 2)` (second camera matrix read).
- Loop-de-loop (`+0x674 && !+0x675`): `+0x668 = +0x65c`; `ang = AngleBetween(stick, +0x65c) * 57.295776`; if
  `ang > 0.5`: rotate `+0x65c` about +Y by `sign * min(max(ang,0),12) deg` (sign from `ref.z*s.x - s.z*ref.x
  >= 0`) into `+0x668` and the stick. `+0x460 = 1`.
- `0x29bd7b0(&+0x70c)` object -> `stick = 0x145d140(object, out, &stick)`; `if 0x145e9d0(actor, &stick):
  0x145f1f0(actor, &stick, 500, 1)`.
- `+0x46c`: `n = Norm(V.x,0,V.z)`, `c = (n.y*s.y + n.x*s.x) + n.z*s.z`. If `!(c >= -0.707)`: `+0x468 = +0x46c =
  -+0x460`. Else target = `Ramp(+0x460, Mid, Max)*(1-MidValue) + MidValue` above `S+0x144` (Mid), else
  `Ramp(+0x460, Min, Mid)*MidValue` (`S = 0x107dd00`, `+0x140..+0x14c`); a rising target sets `+0x468` and
  `+0x470 = 0.2`; a falling one waits for `+0x470` (decremented by dt) to drop below 1e-4, then `MoveTowards(+0x468,
  target, 2, dt)`; `+0x46c = (max(c,0)*0.25 + 0.75) * +0x468`.
- Config pointers into the tracker: `+0x398 = trk+0x4a8`, `+0x3a0 = trk+0x480`, `+0x3b0 = trk+0x4e8`,
  `+0x3b8 = trk+0x548`, `+0x3c0 = trk+0x570`, `+0x3a8 = trk+0x708`.
- `+0x474 = 0x3603c70(0x14b6c9270, &0x5b)`, `+0x478 = trk+0x400`. `+0x47c = 1 - Sat((+0x478-1)*0.5)*0.5` if
  `!(+0x474 >= 1e-4)`, else `1 - ((1 - Sat((+0x474-0.1)*2.5)) * Sat((+0x478-1)*0.5)) * 0.100000024`.
  `+0x3c0 = ((Sat(+0x474 + +0x474) + 1) * 0.5) * +0x3c0`.
- If `!(+0x474 >= 0.71)`: `k = 1 - Sat((+0x474-0.4)*2.5)`; `+0x480 = k*0.25`, `+0x484 = k*0.4`, `+0x488 = 0`.
  OnEnter (0x132f260) defaults: `+0x480 = -1`, `+0x484 = 0`, `+0x488 = 1`, `+0x474 = 1`, `+0x46c = -1`,
  `+0x720 = 1`, `+0x558 = 1`.

### 3.2 0x1334140 Facing(this, vec3* out, dt, bool* flag) — verified (`port/swing/facing.cpp`)

`out = Norm(V.x, 0, V.z)`, `*flag = 0`; switch on the state value `+0x6a4` (3.4):
- 1: `dir = out`, or `Norm2(A - P0)` when arc `+0x64c` < 0.5 or > 179.5; `*flag = 0x28c8f30(hchar, &out,
  &{dir, 100000, 0, 1e30, 0x100, 1})`; return (no spring).
- 2: rotate actor forward `+0x3f4` by the HeroCharacter quaternion at hchar+0x53c; `*flag = 1`; no spring.
- 3: actor forward, no spring. Other values except 0 and 4: `Norm(V.x,0,V.z)`, no spring.
- 0, 4: if `Len2(V) < 1`: `Norm2(forward)`; else flip `out` when the arc is at a limit and `out·fwd < -0.707`.
  Then `+0x5f4 = SpringStep(+0x5f4, +0x634*0.15, &+0x5f0, -1, -16, 12, dt)`, `out = Rotate(out,
  AxisAngle((0,1,0), +0x5f4 deg->rad))`.

### 3.3 0x133b020 yaw rate — verified

`r = (WrapPi(Atan2(V.x, V.z) - Atan2(Vprev.x, Vprev.z)) * 57.295776) / +0x614` (previous frame's dt,
division); `+0x634 = r`; if `!(Len2(+0x5a4) >= 0.01)`: `+0x634 = r = 0`. `h = Norm2(V)`; `w = +0x460`; if
`+0x460 > 0.1`: `w = 0` when `(h.z*s.x - h.x*s.z > 0) != (r > 0)`, else `w = Sat(AngleBetween(stick, h) *
1.9098593 - 0.6666667)`. `0x1060cd0(camMgr, +0x634 * Sat((|+0x634| - 14) * 0.04761905), w)`.

### 3.4 0x133a500 facing mode and swing animation stage — verified

State values (`+0x6a4` facing mode, `+0x6b0` animation stage): byte value, previous value +1, time source
flags +2, time +4, handle +8. Set 0x3676910 stamps the time on every call (previous value only kept on a
change); age 0x3676890 = `max(now - time, 0)`; the time is g_now 0xc10e6e0 as float unless flags 2/4/8.

`Bw = World(+0x504)` (x order as in 2.2), `ArcAngles(Bw, P0, +0x5bc)` -> arc, `Aw = World(+0x4f8)` (same x
order), `B = World(+0x504)` (usual order). `hanging = !(hchar+0xa0 & 1) || (hchar+0xa8 & 1)`.
Request(hash, f) = `+0x6c0..+0x6ff = +0x3d4..` (actor matrix), `0x132c160(proc, hash, f)` (proc +0x258 =
hash, +0x2e5..+0x2e7 = bits of f). 0x132c260 / 0x132c230: proc +0x204 = 0xd82aaf8c / 0x9413ffd2, +0x208 = 0,
+0x2e5 = 1, +0x244 = 0x101.

- facing mode 1: if hanging: set 0, `+0x6bc = 0`, Request(0, 0). Return. Facing mode 2: if hanging: set 3, `+0x6bc =
  0x72d1384e`, Request(0x72d1384e, 1). Return. Other values except 0: return.
- facing mode 0 and swing mode `+0x698 != 0`:
  - if `0 > +0x5c0 && !(0 > +0x5d8)` (tangent turned downward this frame): `n = Norm(t.x,0,t.z)`; if `(n.y*f.y +
    n.x*f.x) + n.z*f.z >= 0.3` and `Len2(V) >= 1`: stage 0 -> 0x132c260, 1; stage 1 and `NegElev(Norm(P0 -
    B))*57.295776 > 70` -> 0x132c230, 2; set the stage (always). Otherwise: stage 0 -> 0x132c260, `+0x6bc =
    0xbd08b51b` if proc+0x2e2 else (proc+0x2e1 ? 0xfc3030fa : 0x19190e18), new stage 1; stage 1 above 70 deg
    -> 0x132c230, `+0x6bc = 0xa5f21c32`, 2; else `+0x6bc = stage 2 ? 0x5740ae03 : 0xf70f28b4`; set facing mode 1,
    set the stage, Request(+0x6bc, 7).
  - else if stage 0: `nd = Norm(P0 - Aw)`, `hz = Norm(nd.x,0,nd.z)`, `k = V.z*hz.z + V.x*hz.x`, `R = (V.x -
    k*hz.x, -(k*hz.y), V.z - k*hz.z)`; if `!(NegElev(nd)*57.295776 >= 50)`, `!(|NegElev(+0x5bc)*57.295776| >=
    20)` and `Len(R) > 4`: 0x132c260, set stage 1.
- Then (facing mode 0): if `!(|90 - arc| >= 5)`, `!(Len(V) >= 3)`, `!(hd >= 3)` with `hd` the (x,z) distance P0 - Aw
  (`m = max(|dz|, |dx|)`), and the facing mode's age > 0.5: set facing mode 2, `+0x6bc = 0x1289f384`,
  Request(0x1289f384, 1).

### 3.5 0x133c7e0 pitch category — verified

`el = NegElev(+0x5bc) * -57.295776`; with the swing config `S` (0x107dd00): category 0 if `!(el >= S+0x128)`,
1 if `!(el >= S+0x12c)`, else `el > S+0x130 ? 3 : 2`. When `+0x72f != 0xff` and it changes, message
0x2a3eea0(0xbb51c20, hash, actor id) with hash 0xb0a6aa82 / 0xf0651261 / 0x1dfd3d84 / 0x32177c49 for 0..3.
`+0x72f = category`.

## 4. Physics 0x1334640(this, vec3* outDisp, float dt) — 6461 bytes

Sections 4 and 5 are ported in `port/swing/physics.cpp`, `arc.cpp`, `contact.cpp`, `steer.cpp`, `floor.cpp`
(`swing_physics` end-to-end and `swing_shadow` at 0 mismatches). The function comments in `port/swing/*.h`
are the checked summaries. Corrections to the text below, found while porting:

- ContactDamp: with a contact the result is computed from `+0x598`, not from the `V` argument.
- ModeAndDamping: the pull-back test uses the heading of `+0x598`; the rest reads `V`.
- SteerToTangent: the `tilt` stack argument (`[rsp+0x30]`) is not read. Gravity: `h` is not read.
- SwingFloor reads `P` after writing `out` (no aliasing at the Physics call site).
- `Len2` is the scaled horizontal length (`m = max(|x|,|z|)`, `sqrt(z'^2 + x'^2) * m`), not a squared length;
  the Physics test `Len2(TV) > 20` (0x1334e4b) uses it.

### 4.1 Before the loop (high unless noted)

1. `+0x5a4 = +0x598` (previous velocity).
2. `A = World(+0x4f8)` (0x1339490), `B = World(+0x504)` (0x1339540).
3. `V = ContactDamp(V)` 0x13317e0, stored to `+0x598`.
4. `V = ModeAndDamping(V)` 0x1332c90(this, out, &V, &+0x5d4, &A, dt), stored.
5. Moving platform `plat = cache+0x2f8`: if non-null, `pv = 0x145d7f0(plat, &P0, &V)` (platform velocity
   at P0; picks the closest of up to 16 query hits, medium) and `V += dt*pv` (component-wise `dt*pv + V`).
6. Re-localise: `+0x4f8 = Local(A)`, `+0x504 = Local(B)` (round-trip through `M`/`Inv`; affects rounding
   only).
7. `+0x5d4 = +0x5bc` (keep previous tangent). `TV = TangentVel(V, P0, mode==0, &+0x5d4, pivot=NULL)`
   (0x13374e0); `+0x5bc = Norm(TV)`. `+0x5c8 = Proj(V, +0x5bc)`, negated if `dot(w, +0x5bc) < 0` (so
   `+0x5c8 = |V·t̂| t̂`).
8. Floor point: `0xf0baa0(&A, &hit, 1, actor)`; on hit `+0x56c = hit`, `+0x578 = 1`.
   `g = 0x145eda0(&A)` (ground height under A, -1e30 = none). If `g != -1e30`: if `+0x72a` or `P0.y + 8 <
   g`: `+0x72a = 1`. Else `+0x72a = 0` and if `!+0x578 || +0x570 < g`: `+0x56c = (P0.x, min(B.y - 12, g),
   P0.z)`, `+0x578 = 1`.
9. Locals: `P = P0`, `V = +0x598`, `T = +0x5c8`, `t = TimeInState`, `h = dt*0.25`.

### 4.2 Loop body (4 iterations, i = 0..3, counter r15d, 0x1334b80..0x1335c4f)

Each step below lists the function called. All argument mappings were read in disassembly (high).

**Step 1 — engage blend `+0x488`** (inline, high). `t += h` (float accumulate). `a = +0x480, b = +0x484`.
`+0x488 = Ramp(t, a, b)` (inlined form of 0x424bc0).

**Step 2 — lengthen allowance** (inline, high). `f240 = 0.72 - Sat(((TimeInState + (float)i*h) - 0.33) *
1.4925374) * 0.72`. (TimeInState is re-queried every iteration; same value within a frame.)

**Step 3 — arc angles** 0x132a410 ArcAngles(pivot=B, pos=P, vel=T, outAxis, &tilt, &arc, signed=0) — high.
- `d = Norm(B - P)` (hero -> pivot). `vt = T - d*dot(d,T)`. `ax = Norm(vt × d)` computed as
  `(vt.y*d.z - vt.z*d.y, vt.z*d.x - vt.x*d.z, vt.x*d.y - vt.y*d.x)`; stored to outAxis.
- `tilt = |NegElev(ax)*57.295776|` (0 = vertical swing plane).
- `hdir = Norm2(ax.z, 0, -ax.x)` (horizontal forward in the swing plane). `u = Norm(ax × hdir)`.
- `F = BuildFrame(hdir, u)` (0x311d2f0): rows `r2 = Norm(hdir)`; `r0` = unit vector ⟂ `hdir` in the
  direction of `u × hdir`, built from basis `b1 = Norm(e_k × hdir)`, `b2 = Norm(hdir × b1_unnormalised)`,
  `e_k` = axis of the smallest |component| of hdir (0x3128bc0), `(c,s) = Norm2(b1·(u×hdir), b2·(u×hdir))`
  (or (1,0) if zero), `r0 = b1*c + b2*s`; `r1 = r2 × r0`. For orthonormal inputs `r0 = u × hdir` (= −axis),
  `r1 = u`, `r2 = hdir`.
- `n = Norm(-d - r0*dot(-d, r0))`; `loc = (n·r0, n·r1, n·r2)` (dot with rows at F+0, F+0xc, F+0x18);
  `arc = acos(loc · (0,0,-1)) * 57.295776`; if `loc.y > 0`: `arc = (loc.z <= 0) ? -arc : 360 - arc`.
- Meaning: 0 = hero level with pivot behind it (start of downswing), 90 = bottom, 180 = level in front,
  > 180 above in front, < 0 above behind.

**Step 4 — engage boost** 0x13327d0(this, V, T, h) — medium.
```
if (!+0x558 || +0x488 < 1e-4) return V;
lim = (+0x54c >= 0.1) ? (+0x548*1.5)/+0x54c : 0.5;
if (mode != 0 && TimeInState > lim) { +0x558 = 0; return V; }
s = Len(V); if (V.y > 0) s = Len2(V);
if ((+0x548 < s && V.y < 0) || +0x6a0 > 0.2) { +0x558 = 0; return V; }
+0x550 = MoveTowards(+0x550, +0x54c, +0x554, h);
add = min(max(+0x548 - s, 0), +0x550*h);
return V + SetLen(T, add);
```
`+0x548` target speed, `+0x54c` target accel, `+0x550` current accel, `+0x554` accel rate (set in OnEnter).

**Step 5 — steer velocity toward the arc tangent** 0x13332b0(this, V, T, A, tilt, h) — medium. `tilt` is
passed on the stack but not read by the decompiled body.
```
s  = Len(V);  k = Sat((s - 4)*0.25);
if (k < 1e-4 || +0x488 < 1e-4) { +0x5e4 = 0; return V; }
hs = Len2(V); kh = Sat((hs - 25)*0.04);
+0x5e4 += (kh*0.75 + 1)*h;                      // engage timer
kd = Sat((Dist(A, P0) - 24)*0.083333336);       // uses this+0x404, not loop P
f4 = (1 - kh)*kd;
Tn = Norm(T);
kp = Sat((|atan2(Tn.y, Len2(Tn))*-57.295776| - 35)*0.04);  f3 = 1 - kp;
f3 = (1 - f4*0.39999998) - (f3*0.19999999 - f3*f4*0.07999999);
fwd = (A.z - P0.z)*V.z + (A.x - P0.x)*V.x;
kv = Sat((V.y + 15)*0.033333335);  f2 = 1 - kv;
f8 = (fwd <= 0) ? -1.5 : (-3 - f2)*f3;
kt = Sat((+0x5e4 - 0.25)*3.3333333);
m  = min(min(kt, k), kv);
R  = RotToward(Norm(V), Tn, &+0x5e0,
               c1 = ((((f2+f2) - 10) - f8)*kt + f8)*k,
               c2 = m*8 - 15,
               maxRate = ((1 - f3)*kt + f3)*6.981317,      // rad/s, 400 deg/s
               dt = h*+0x488);
w  = Sat(acos(Tn·Norm(V))*1.4323944 - 0.125);
sp = (dot(Norm(R), V) - s)*w + s;
Vn = SetLen(R, sp);
if (mode == 0 && Vn.y > 0 && fwd > 0)            // no horizontal gain on an upward forward move
    Vn.xz = SetLen2(Vn.xz, min(Len2(Vn), hs));
return Vn;
```

**Step 6 — drag** 0x1332a60(this, V, h) — high for the formula, medium for field meaning.
```
if (mode == 2) return V;
C = +0x3a8;
(lo, hiFwd, hiBack) = (mode == 0) ? (C[0x10], C[0x0c], C[0x14]) : (C[0x1c], C[0x18], C[0x20]);
in = +0x46c;
k  = (in <= -1e-4) ? |in|*(hiBack - lo) : (hiFwd - lo)*((+0x675 == 0) ? in : 1.0);
s  = Len(V);
s' = max(s - (k + lo)*s*s*0.0005*h, 0);
return SetLen(V, s');
```

**Step 7 — steering (turn)** 0x1331c40(this, &V, &P, h), modifies V in place — medium.
```
da = WrapPi(+0x464 - +0x684)*57.295776;          // stick angle vs reference
if (da > 70 || +0x688 < 30) { +0x694 = 0; +0x68c = 1; }
else if (+0x68c < 1) {                             // re-enable ramp after a stick flick
    r1 = 1 - Ramp(+0x688, 30, 60);
    +0x690 = max(Ramp(da, 5, 30), +0x690);  r2 = +0x690;
    if (r2 >= 0.05) +0x694 = 0;
    else { +0x694 -= ((r1 + r2)*4 + r1*r2*16 + 1)*h; if (+0x694 >= 1e-4) goto skip; }
    +0x68c = min((r1*r2*34 + r2*8.5 + r1*6 + 1.5)*h + +0x68c, 1);
skip: ;
}
S  = SlerpDir(+0x678, +0x454, +0x68c);             // steering target direction
Vh = Norm2(V.x, V.z);
if (+0x674 && S.z*Vh.z + S.x*Vh.x < 0) S = -S;
right = 0 < S.x*Vh.z - S.z*Vh.x;
if (+0x68c > 0.99 && dot2(Vh, +0x454) < -0.707 && !+0x674) return;   // pulling back
if (mode == 3 && +0x460 < 0.02) return;
ang = acos(dot(Vh, S));  if (ang < 0.0005) return;
a  = Sat(ang*0.95492965);  fs = Sat((a - 0.33)*1.7543862);
Ct = +0x398;
if (+0x725) +0x5ec = a*fs*0.4;
+0x5ec = min(a*h*Ct[0x28] + +0x5ec, a);   tt = +0x5ec;
rA = lerp(Ct[0x08], Ct[0x0c], tt);  mA = lerp(Ct[0x10], Ct[0x14], tt);
rB = lerp(Ct[0x18], Ct[0x1c], tt);  mB = lerp(Ct[0x20], Ct[0x24], tt);
kc = Sat((|camMgr->vf_0xa0()| - 0.1)*1.6666667);
+0x638 = (kc > +0x638) ? kc : MoveTowards(+0x638, kc, 2, h);        // stored, not used below
g  = trk[0x390];
k68 = Sat(+0x68c*1.5151515);  f13 = (1 - k68)*0.22000003 + 1;
c1 = rB*(kc + 1)*f13;  c1 = c1 + (g*c1 - c1)*0.33;
c2 = ((1 - kc*0.5)*mB)/f13;  c2 = c2 + (c2/g - c2)*0.33;
tA = (kc*0.25 + 1)*f13*g*rA;   tB = (kc*0.25 + 1)*f13*g*mA;
ArcAngles(B, P, +0x5bc, ..., &tilt2, &arc2, 0);
arcU = max(arc2 - 90, 0);
r17 = Ramp(tilt2, Ct[0x2c], Ct[0x30]);  r18 = Ramp(arcU, Ct[0x38], Ct[0x3c]);
mx = max(s(-2..2), 0);  Lsum = Σ_{i=1..3} max(mx - s(-i), 0);  Rsum = Σ_{i=1..3} max(mx - s(i), 0);
n = 0x1466c30();  W = acc = 0;  for j < n: W += w[j]; acc += w[j]*Sat((s70(j, right) - 4)*0.125);
      // w = {3, 1, 0.5, 0.25}
f22 = (n > 0 && W >= 1e-4) ? acc/W : 0;
f13b = Sat((mx - 6)*0.1) * Sat((right ? Lsum : Rsum)*0.033333335 - 0.6) * 0.8;
tgt = f22*f13b + (1 - f13b);
+0x568 = MoveTowards(+0x568, tgt, (+0x568 < tgt) ? 8 : 9, h);       // wall proximity scale
turn = +0x568 * ((tB - tA)*(1 - r18) + tA) * ((1 - Ct[0x34])*(1 - r17) + Ct[0x34])
       * (0.25*+0x474 + 0.75) * +0x488;                               // deg/s
if (+0x460 > 0.01) {
    q = (+0x460 >= 0.7) ? Sat((+0x460 - 0.7)*4.545454)*0.33999997 + 0.66
                        : (Sat(+0x460*1.4285715) + 1)*0.33;
    turn *= (q - 1)*Sat((|+0x464*57.295776| - 25)*0.04) + 1;
}
sang = right ? ang : -ang;
if (+0x725) {                                       // first sub-step after entry
    rd = (sang/h)*57.295776;
    r  = Ramp(|rd|, turn*0.5, turn*1.25);
    v  = min(|(1 - r)*rd*(1 - fs)*0.017453292|, turn*0.017453292);
    +0x5e8 = (0 <= sang) ? v : -v;
}
na = SpringStep(sang, 0, &+0x5e8, c1, c2, turn*0.017453292, h);
V  = Rotate(V, AxisAngle((0,1,0), sang - na));
```
Collider sample indices -3..3 read `this+0x140+0xa8+4*i`; `s70(j,side)` = 0x1466c70. `trk` =
HeroTraversalTracker. `+0x725` is cleared at the end of every loop iteration.

**Step 8 — tangent velocity** `TV = 0x13374e0(this, V, P, mode==0, &T, &+0x51c)` (TangentVel, section 5).
If `TimeInState < 0.1` and `Len2(TV) > 20` the identical call is repeated (same inputs, same result; no
effect).

**Step 9 — split velocity** (inline, high, 0x1334edb..0x133500c).
```
Tn  = Norm(TV);  inv = 1/|Tn|^2;
s   = (| |Tn|^2 | > 1e-15) ? ((Tn.y*V.y + V.x*Tn.x) + V.z*Tn.z)*inv : 0;
W   = s*Tn;  sgn0 = dot(W, Tn);
U   = (sgn0 >= 0) ? W : -W;                         // |V·t̂| t̂
N   = Norm2(Norm(V).z, 0, -Norm(V).x);              // horizontal side vector ⟂ V (y = 0)
```

**Step 10 — pivot** `piv = 0x1335f80(this, A, P, U, N, h)` → `+0x51c/+0x520/+0x524` (PivotShift,
section 5).

**Step 11 — line** (inline, high). `L = piv - P`; `lineLen = Len(L)`; `Ln = Norm(L)`.

**Step 12 — gravity** `g = 0x1337cb0(this, U, arc, tilt, lineLen, h)` (Gravity, section 5).
`V.y = g*h + V.y`.

**Step 13 — rotate the tangential part about the pivot** (inline, high, 0x1335212..0x1335583).
```
s2  = ((V.y*Tn.y + V.x*Tn.x) + V.z*Tn.z)*inv  (0 if |Tn|^2 ≤ 1e-15);
U2  = (sgn0 >= 0) ? s2*Tn : -(s2*Tn);                // sign from step 9, not recomputed
Ub  = U2 * +0x488;
R   = V - Ub;                                        // part not carried by the rotation
ul  = Len(Ub);
Q   = SetLen(Ub - Ln*dot(Ln, Ub), ul);               // tangential, ⟂ line, same speed
ax  = Norm(Norm(Q) × Ln);                            // (Q.y*Ln.z - Q.z*Ln.y, Q.z*Ln.x - Q.x*Ln.z, Q.x*Ln.y - Q.y*Ln.x)
q   = AxisAngle(ax, (h*ul)/lineLen);
Q   = Rotate(Q, q);  T = Rotate(T, q);
```

**Step 14 — reel-in** (inline, high). `k = 0`; if `+0x674 && (+0x675 || mode == 2)`: `k = (+0x675 == 0) ?
10 : 5`. `R = R - (Ln*k)*h` (per component `R.c - (Ln.c*k)*h`).

**Step 15 — integrate and constrain the line** (inline, high, 0x1335586..0x13358d3).
```
Prot = piv + Rotate(-L, q);                          // hero position rotated with the line
Pn   = Prot + R*h;                                   // (R.c*h + Prot.c)
D    = piv - Pn;  dl = Len(D);  Dn = Norm(D);
Q    = SetLen(Q - Dn*dot(Dn, Q), ul);                // keep Q ⟂ new line
newLen = min((dl - lineLen)*f240 + lineLen, dl);     // shortening free, lengthening by f240
```

**Step 16 — choose position/velocity**.
```
if (D.y >= 0 || mode != 0) {                         // pivot above, or not downswing
    Pc   = piv - SetLen(D, newLen);
    ih   = (|h| > 1e-10) ? 1/h : 0;
    Vc   = (Pc - Prot)*ih;
    lenS = newLen;
    if (D.y > 0) {                                   // 0x133c4c0 floor lift
        FloorLift(this, &Pc, arc, h);                // updates +0x594
        Pc.y = Pc.y - h*+0x594;
    }
} else {                                             // pivot below the hero while in mode 0
    Pc = Pn;  Vc = R;  lenS = dl;
}
```

**Step 17 — look-ahead nudge** `0x1331320(this, &Pc, h)` (LookAhead, section 5).

**Step 18 — velocity and speed limit** `V = Vc + Q`; `V = 0x1336440(this, V, T, lenS, h)` (SpeedLimit).

**Step 19 — swing floor** `P = 0x13366c0(this, V, P, Pc, piv, tilt, arc, h)` (SwingFloor). Argument order
from 0x1335a28..0x1335a7b: r8 = V, r9 = old P, [rsp+0x20] = Pc, [rsp+0x28] = piv, [rsp+0x30] = tilt,
[rsp+0x38] = arc, [rsp+0x40] = h.

**Step 20 — tangent for next iteration**. `TV = TangentVel(V, P, mode==0, &T, &+0x51c)`; `Tn = Norm(TV)`;
`w = Proj(V, Tn)`; `T = (dot(w,Tn) >= 0) ? w : -w`. `+0x725 = 0`.

### 4.3 After the loop (high)

`+0x598 = V`, `+0x5c8 = T`, `+0x5bc = Norm(T)`, `+0x528 = Local(piv)`. `outDisp = P - P0`; if a platform
is present `outDisp = 0x145e2e0(plat, &P0, &outDisp)` (platform-relative displacement, not decompiled).
If `TimeInState > 0.2`: a camera hint is written to HeroCameraManager `+0x14c..+0x154` with `+0x158 = 1`
(built from `V` (negated when `+0x674`, arc `+0x64c` < 0.5 or > 179.5 and `V·fwd < -0.707`) and
`Len(disp)/dt`, via 0x3126910 and 0x3128d00; skipped if the result has a non-finite component). Low
confidence on the meaning. Returns `outDisp`.

## 5. Loop subfunctions in detail

### 0x13317e0 ContactDamp(this, out, &V, dt) — medium
`ms = cache+0xf8` (MoverStandard). If `ms+0x1a8` (contact flag): `n = ms+0x16c`. `Vn = Proj(V, n)`, `Vt =
V - Vn`, `a = Len(Vn)`, `b = Len(Vt)`. `a' = max(a - a*6*dt, 0)`, `b' = max(b - a*1.5*dt, 0)`. `out =
SetLen(Vt, b') + SetLen(Vn, a')`. If `dot(n, Norm(V)) < -0.7` and `!+0x726`: send hash `0xb63ed3a3`
(impact event, payload `+0x138 = a`) and set `+0x726`. Otherwise `out = V`.

### 0x1332c90 ModeAndDamping(this, out, &V, &dir(+0x5d4), &A, dt) — medium
`ArcAngles(B, P0, dir)` → `arc`. Mode machine on `+0x698`:
- 0: if `arc > 90`: mode = 1, `+0x540 = 1`.
- 1: `late = arc > 190`; `falling = V.y < 0 && arc > 105`. If `+0x674 && !+0x675`: `sp = Len(V)`, `r =
  Dist(A, actorPos)`; if `sp < 0.1 || (sp < 33 && 2πr/sp > 8)`: `+0x674 = 0`, call 0x1329790 on the
  processor. If `arc > 179.5 && +0x674`: `+0x604 = +0x608 = min(max(+0x604 + 5, 70), max(+0x604, 80))`,
  mode = 2. Else if `TimeInState > 0.3 && (late || falling)`: mode = 3, clear bit 0x10 of `trk+0x76e`.
- 2: if `0 < arc < 90`: mode = 0, `+0x675 = 1`, call 0x132c190 on the processor.

Pull-back damping (only if `!+0x674 || +0x675`): `d = 0`; if `+0x460 > 0.01 && +0x68c > 0.99` and
`dot2(Norm2(V), +0x454) < -0.707`: `d = Sat(mode == 3 ? |90 - arc|*0.022222223 : (arc - 80)*0.025) *
+0x460`. `+0x6a0 = MoveTowards(+0x6a0, d, 5, dt)`. `base = (mode == 3) ? 0.02 : 0`; `k = (+0x6a0 ≥ 1e-4) ?
(0.15 - base)*+0x6a0 + base : 0`. If mode == 3: `+0x69c += dt; c = Sat(+0x69c*0.1); e = sqrt(c)*c*0.12`
else `e = 0`. `r = min(e + k, 1)`; if `r > 1e-4`: `V = SetLen(V, max(Len(V) - Len(V)*r*dt, 0))`.
Mode meanings (low): 0 downswing, 1 upswing, 2 loop over the top (loop-de-loop, `+0x674`), 3 past the apex / release
pending.

### 0x13374e0 TangentVel(this, out, &V, &P, bool clampDown, vec3* prevDir, vec3* pivot) — medium
```
tgt = pivot ? *pivot
    : (+0x674 && !+0x675 && TimeInState > 0.1) ? +0x534 : A;
draw = tgt - P;  d = Norm(draw);
vn = Norm(V);
p  = Norm2(d.z, 0, -d.x)    // (computed as Norm2(-d.x, d.z) then used as (x=d.z', z=-d.x'))
len = Len(V);
vt = V - d*dot(V, d);
pr = p*dot2(vt, p);  r = vt - pr (x,z), r.y = vt.y;
rl = sqrt(max(len^2 - Len2(pr)^2, 0));
res = SetLen(r, rl) + pr;
yawSrc = (V.x^2 + V.z^2 < 0.001) ? (+0x454.x, +0x454.z) : (V.x, V.z);
out = FromYawPitch(atan2(yawSrc.x, yawSrc.z), atan2(res.y, Len2(res)), len);
c = dot(vn, d);
if (c < -0.1) {                          // moving away from the pivot
    a = |c|;
    t = (a >= 0.3) ? Sat((a - 0.3)*1.6666667)*0.39999998 + 0.6
                   : 1 - Sat((a - 0.1)*4.9999995)*0.39999998;
    out = Slerp(vt, out, t);
}
if (clampDown) {
    if (draw.y >= 0) {                   // pivot above
        if (out.y > 0) {
            if (V.y <= 0) { if (!prevDir || dot(-out, *prevDir) > 0) out = -out; }
            else out = TangentVel(this, (V.x, -V.y, V.z), P, false, NULL, pivot);
        }
    } else out = (0, -|V.y|, 0);
}
```
Output keeps the heading of V, the speed |V|, and takes its pitch from the arc tangent.

### 0x1335f80 PivotShift(this, out, &A, &P, &U, &N, h) — medium
```
trk = cache+0x250;  S = 0x107dd00(cache+0x80);  b = max(+0x46c, 0);
a0 = (1 - trk[0x384])*S[0x150] + trk[0x384];  a0 = (trk[0x384] - a0)*b + a0;
a1 = (1 - trk[0x388])*S[0x154] + trk[0x388];  a1 = (trk[0x388] - a1)*b + a1;
a2 = (1 - trk[0x38c])*S[0x158] + trk[0x38c];  a2 = (trk[0x38c] - a2)*b + a2;
e  = NegElev(U)*57.295776;                 // ≤ 0 when U points up
sh = (e <= 0) ? (a2 - a1)*Sat((|e| - 20)*0.025) + a1
              : (1 - Sat((|e| - 5)*0.022222223))*(a1 - a0) + a0;
if (mode == 3) sh = 0;
cap = min(sh*+0x474, +0x5fc);
w   = max(cap - Sat((+0x600 - 0.4)*2.222222)*h*Sat((|+0x5e8*57.295776| - 45)*0.022222223)*0.6, 0);
+0x5fc = w;
c   = dot(A - P, N);  proj = ((A - P) - c*N) + P;   // A moved along N into the plane through P
if (!+0x674 || +0x675) {
    out = (proj - A)*w + A;  +0x600 += h;
    if (+0x674 && +0x675) out = lerp(+0x534, out, Sat((+0x600 - 0.05)*0.6896551));
} else {
    if (!+0x540 || +0x534 == (0,0,0)) +0x534 = proj;
    out = +0x534;  +0x5fc = 1.0f;  +0x600 = 0;   // single 8-byte store 0x3f800000
}
```
`w` is the fraction of the sideways (along N) attach offset removed from the simulation pivot. It decays
while turning fast (`+0x5e8` rad/s) after 0.4 s. `+0x5fc` starts at 1 (OnEnter) so `cap ≤ 1`.

### 0x1337cb0 Gravity(this, &U, arc, tilt, lineLen, h) → float — medium (config struct at `+0x3b0`)
```
G  = +0x3b0;  sp = Len(U);  el = NegElev(U)*-57.295776;          // + = moving up
r1 = Ramp(el, G[0x0c], G[0x10]);   r2 = Ramp(tilt, G[0x14], G[0x18]);
r3 = Ramp(sp, G[0x1c], G[0x20]);   r4 = Ramp(sp, G[0x24], G[0x28]);
b  = max(+0x46c, 0);
gA = lerp(G[0x3c], G[0x40], r3);  gA = (lerp(G[0x2c], G[0x30], r3) - gA)*b + gA;
gB = lerp(G[0x44], G[0x48], r4);  gB = (lerp(G[0x34], G[0x38], r4) - gB)*b + gB;
gB = (G[0x50] - gB)*r2 + gB;       gA = gA + (G[0x4c] - gA)*r2;
g  = (gB - gA)*r1 + gA;             // computed as ((fVar3 + gB) - gA)*r1 + gA
if (mode == 2) return (arc <= 0) ? Sat((arc + 85)*0.025)*-24 : 0;
if (U.y >= 0) {
    g = (lineLen >= 16) ? g*(Ramp(lineLen, G[0x58], G[0x5c])*(G[0x54] - 1) + 1)
                        : g - Ramp(lineLen, 8, 16)*(g + 35);
} else g = (+0x675 == 0) ? (*(+0x3a8))[0x24] : -24;
if (mode == 1) {
    tr = |+0x5e8*57.295776|;
    g = (tr >= 35) ? min(-8 - Ramp(tr, 35, 65)*16, g) : min(Ramp(tr, 20, 35)*-8, g);
    g *= +0x720;
} else if (mode == 3) g = G[0x08];
return g;
```
Note: the `r*` blend for `U.y >= 0` is computed for all modes but only used when `U.y >= 0`
(upswing gravity from speed, pitch, tilt and stick). `gA` = values for low pitch, `gB` = high pitch.

### 0x133c4c0 FloorLift(this, &Pc, arc, h) — medium
If mode == 3: `+0x594 = 0`. Else: `k = min(+0x590, 20) - Dist(Pc, A)`; `c = Sat(cosf(|90 - arc|*0.017453292))`;
`+0x594 = MoveTowards(+0x594, c*Sat((k - 1)*0.2)*Sat((TimeInState - 0.1)*2.5)*4, 12, h)`. The caller then
lowers `Pc.y` by `h*+0x594`. (Pushes the hero down near the bottom of the arc when closer to A than the
nominal line length.)

### 0x1331320 LookAhead(this, &Pc, h) — medium
```
s0 = s(0); L = max(s(-2), s(-1)); R = max(s(2), s(1));        // collider samples
kt = Sat((TimeInState - 0.25)*2.4390242);  sp = Len(V(+0x598));
gain = (Sat((+0x474 - 0.1)*1.1111112)*0.65 + 0.35) * ((Sat((sp - 4)*0.25) - 1)*kt + 1);
tgt = (0,0,0); rate = 3.5;
if (s0 <= 20) {
    lim = s0 + 12;  left = lim < L;  rightBlocked = R <= lim;
    if (left || !rightBlocked) {
        if (left && !rightBlocked)                            // both open: side of B relative to V
            left = 0 < cross2(Norm2(B - Pc), Norm2(V));
        k2 = Sat((sp - 20)*0.1);  f8 = k2*0.29999995 + 0.6;
        mag = (1 - Sat((s0 - 8)*0.083333336))*((k2*0.75 + 1) - f8) + f8;
        hv = Norm2(-V.x, V.z);
        tgt = (left ? 1 : -1) * (hv.z*mag, 0, hv.x*mag);      // (V̂.z, 0, -V̂.x) side vector
        rate = 16;
    }
}
+0x55c = MoveTowardsV(+0x55c, tgt, rate, h);
Pc += h*+0x55c*gain;
```
`V` here is `this+0x598` (start-of-frame velocity), not the loop V. The `cross2` uses `(B - Pc)` with y
zeroed.

### 0x1336440 SpeedLimit(this, V, &T, lenS, h) — medium
```
s   = Len(V);  pe = NegElev(T);
lim = (+0x608 - +0x604)*max(+0x46c, 0) + +0x604;
if (mode == 0) { if (pe <= 1.4922565) lim = min(+0x604 / max(cosf(pe), 0.001), lim); }
else if (mode == 3) lim = +0x604;
cap = min(Sat(lenS*0.071428575)*lim, (*(+0x3a0))[0x08]);
out = V;
if (cap < s) {
    k = Sat((TimeInState - 0.1)*1.6666667);
    out = V*(max(s - (k*30 + 20)*h, cap)/s);        // decelerate at 20..50 m/s² down to cap
}
hs = Len2(out);
if (+0x604 < hs) out.xz *= +0x604/hs;               // hard horizontal cap
return out;
```
`+0x604` = horizontal terminal speed, `+0x608` = with full stick. `lenS/14` scales the cap on short lines.

### 0x13366c0 SwingFloor(this, &V, &P, &Pc, &piv, tilt, arc, h) → new P — medium
```
len  = Dist(Pc, piv);
bot  = A.y - +0x590 - +0x3c0;                      // lowest nominal point
if (+0x580 == -1e30) +0x580 = bot;
wA   = 1 - Sat((arc - 150)*0.05);
if (+0x674) {
    w = (mode == 2) ? 0 : (mode == 0 && +0x675) ? min(Ramp(arc, 10, 30), wA) : wA;
    if (mode == 2 || w < 1e-4) { +0x580 = bot; +0x594 = 0; +0x588 = +0x58c = 0; }
} else w = wA;
w *= +0x47c;
tHit = 0.5;  tgt = bot;
if (+0x578) {                                      // floor point +0x56c
    e = min(Dist(+0x56c, piv) - max(+0x3c0 - 0.5, 0), len);
    if (e < len - 0.001 && +0x570 < B.y - 4) {
        tgt  = +0x570 + +0x3c0;
        tHit = Len2(+0x56c - P) / (Len2(V) + 5);
    }
}
if (tgt > +0x580) { +0x580 = tgt; +0x584 = 0; }   // rise immediately
else if (tgt < +0x580 - +0x3c0) {
    k = Sat(((+0x580 - tgt) - 4)*0.083333336);
    +0x584 = MoveTowards(+0x584, k*8 + 2, k*30 + 10, h);
    +0x580 = MoveTowards(+0x580, tgt, +0x584, h);  // sink with accelerating rate
}
F = +0x580;  out = Pc;
if (max(P.y, Pc.y) < F) {                          // below floor: push up
    a = Sat((tHit - 0.2)*5);
    b = (tHit <= 0.01) ? 0 : max((F - Pc.y)/tHit, 0);
    c = Sat(((F - Pc.y) - 1)*0.8);
    up = min(max(c*(1 - a)*4 + 1, b), 5);
    +0x58c = MoveTowards(+0x58c, up, 32, h);
    y = +0x58c*h + Pc.y;  gap = +0x580 - Pc.y;
    if (y - out.y < gap && h*V.y < 0) y += min(|h*V.y|, gap - (y - out.y));
    vy = (y - Pc.y)/h;
    if (vy <= +0x588) vy = MoveTowards(+0x588, vy, 30, h);
    +0x588 = vy;  out.y = vy*h*w + out.y;
} else {
    dy = Pc.y - P.y;
    if (dy < 0) {
        low = max(cosf(|atan2(ax.y, Len2(ax))|)*len, cosf(tilt*0.017453292)*len);
            // ax = Norm(Norm(piv - Pc) × Norm(V))
        f15 = 1 - Sat(((+0x580 - Pc.y)/V.y - 0.1)*2.5);
        if (+0x580 > piv.y - low) {                // floor inside the arc
            m1 = (1 - expf((f15*4.5 - 11)*h))*(P.y - +0x580);
            m2 = min(m1, expf((-25 - f15*25)*h)*|dy|);
            add = (|dy| - m2)*w;  out.y += add;  +0x588 = add/h;
            goto done58c;
        }
    }
    if (|+0x588| > 1e-4) {                         // decay stored lift
        k = Sat((+0x588 - 5)*0.04);
        q = Sat(NegElev(V?)*-2.291831 - 0.79999995);   // argument lost by decompiler, likely V
        base = -1.3 - k*5.95;
        +0x588 = ExpDecay(+0x588, 0, base - (base + 7.25)*q, h);
        out.y += |+0x588|*h*w;
    }
done58c:
    +0x58c = MoveTowards(+0x58c, 0, 32, h);
}
v0 = Len((Pc - P)*(1/h));  v1 = Len((out - P)*(1/h));
if (v1 < v0) out += Norm(V.x, 0, V.z)*((v0 - v1)*0.75*h);   // give back 75% of lost speed horizontally
return out;
```

## 6. Per-frame algorithm (port reference)

```
void SwingPhysics(Swing* s, vec3* outDisp, float dt)
{
    s->prevVel = s->vel;                                               // +0x5a4 = +0x598
    vec3 A = World(s->attachA_local), B = World(s->attachB_local);
    s->vel = ContactDamp(s, s->vel, dt);                               // 0x13317e0
    s->vel = ModeAndDamping(s, s->vel, s->prevTan, A, dt);             // 0x1332c90 (updates mode +0x698)
    if (plat) s->vel += dt * PlatformVel(plat, s->pos, s->vel);        // 0x145d7f0
    s->attachA_local = Local(A);  s->attachB_local = Local(B);
    s->prevTan = s->tanDir;                                            // +0x5d4 = +0x5bc
    s->tanDir  = Norm(TangentVel(s, s->vel, s->pos, s->mode==0, &s->prevTan, NULL));
    s->tanVel  = AbsProj(s->vel, s->tanDir);                           // +0x5c8
    UpdateFloorPoint(s, A, B);                                         // +0x56c..+0x578, +0x72a
    vec3 P = s->pos, V = s->vel, T = s->tanVel;
    float t = TimeInState(s), h = dt * 0.25f;
    for (int i = 0; i < 4; ++i) {
        t += h;  s->engage = Ramp(t, s->engT0, s->engT1);              // +0x488
        float f240 = 0.72f - Sat(((TimeInState(s) + (float)i*h) - 0.33f)*1.4925374f)*0.72f;
        float tilt, arc;  ArcAngles(B, P, T, &axis, &tilt, &arc);      // 0x132a410 (pivot = B)
        V = EngageBoost(s, V, T, h);                                   // 0x13327d0
        V = SteerToTangent(s, V, T, A, h);                             // 0x13332b0
        V = Drag(s, V, h);                                             // 0x1332a60
        Steering(s, &V, &P, h);                                        // 0x1331c40
        vec3 TV = TangentVel(s, V, P, s->mode==0, &T, &s->pivot);     // 0x13374e0
        vec3 Tn = Norm(TV);  float inv = 1.f/dot(Tn,Tn);
        float sgn0;  vec3 U = AbsProjSigned(V, Tn, inv, &sgn0);
        vec3 N = Norm2(Norm(V).z, 0, -Norm(V).x);
        vec3 piv = PivotShift(s, A, P, U, N, h);  s->pivot = piv;      // 0x1335f80
        vec3 L = piv - P;  float lineLen = Len(L);  vec3 Ln = Norm(L);
        V.y = Gravity(s, U, arc, tilt, lineLen, h)*h + V.y;            // 0x1337cb0
        vec3 Ub = SignedProj(V, Tn, inv, sgn0) * s->engage;
        vec3 R  = V - Ub;  float ul = Len(Ub);
        vec3 Q  = SetLen(Ub - Ln*dot(Ln,Ub), ul);
        quat q  = AxisAngle(Norm(Norm(Q) × Ln), (h*ul)/lineLen);
        Q = Rotate(Q, q);  T = Rotate(T, q);
        float reel = (s->f674 && (s->f675 || s->mode == 2)) ? (s->f675 ? 5.f : 10.f) : 0.f;
        R = R - (Ln*reel)*h;
        vec3 Prot = piv + Rotate(-L, q);
        vec3 Pn = Prot + R*h;
        vec3 D = piv - Pn;  float dl = Len(D);  vec3 Dn = Norm(D);
        Q = SetLen(Q - Dn*dot(Dn,Q), ul);
        float newLen = min((dl - lineLen)*f240 + lineLen, dl);
        vec3 Pc, Vc;  float lenS;
        if (D.y >= 0 || s->mode != 0) {
            Pc = piv - SetLen(D, newLen);
            Vc = (Pc - Prot) * ((fabsf(h) > 1e-10f) ? 1.f/h : 0.f);
            lenS = newLen;
            if (D.y > 0) { FloorLift(s, Pc, arc, h); Pc.y -= h*s->liftSpeed; }   // 0x133c4c0, +0x594
        } else { Pc = Pn; Vc = R; lenS = dl; }
        LookAhead(s, &Pc, h);                                          // 0x1331320
        V = SpeedLimit(s, Vc + Q, T, lenS, h);                         // 0x1336440
        P = SwingFloor(s, V, P, Pc, piv, tilt, arc, h);                // 0x13366c0
        TV = TangentVel(s, V, P, s->mode==0, &T, &s->pivot);
        T = AbsProj(V, Norm(TV));
        s->firstStep = 0;                                              // +0x725
    }
    s->vel = V;  s->tanVel = T;  s->tanDir = Norm(T);  s->pivotLocal = Local(s->pivot);
    *outDisp = P - s->pos;  if (plat) *outDisp = PlatformDisp(plat, s->pos, *outDisp);
    CameraHint(s, dt);                                                 // TimeInState > 0.2
}
```
Uncertain parts: the platform functions (0x145d7f0, 0x145e2e0), the SwingCollider sample semantics
(distances per probe direction, filled by 0x14684c0), the engine trig implementations, the lost argument
of the `NegElev` call in SwingFloor, and the camera hint.

## 7. HeroStateSwingLocal fields used by physics

R = read, W = written in the functions above. Confidence refers to the offset use, the meaning column is
interpretation.

| Off | Type | Use | Meaning | Where |
|---|---|---|---|---|
| +0x10 | ptr | R | component actor | 0x1333910, 0x1334640 |
| +0x128 | ptr | R | HeroPointerCache (+0xf8 MoverStandard, +0x108 camera mgr, +0x250 tracker, +0x2f8 platform, +0x80 player) | all |
| +0x140 | obj | R | SwingCollider (samples +0xa8+4i, i=-3..3; +0x160 table) | 0x1331c40, 0x1331320 |
| +0x398 | ptr | W/R | SwingMotionTurnParams (trk+0x4a8) | 0x1333910 / 0x1331c40 |
| +0x3a0 | ptr | W/R | SwingMotionSpeedParams (trk+0x480) | 0x1333910 / 0x1336440 |
| +0x3a8 | ptr | W/R | SwingDragItem (trk+0x708) | 0x1333910 / 0x1332a60, 0x1337cb0 |
| +0x3b0 | ptr | W/R | SwingMotionGravityParams (trk+0x4e8) | 0x1333910 / 0x1337cb0 |
| +0x3b8 | ptr | W | SwingAutoBreakParams (trk+0x548) | 0x1333910 |
| +0x3c0 | f32 | W/R | floor clearance (trk+0x570 scaled by +0x474) | 0x1333910 / 0x13366c0 |
| +0x3d4..+0x413 | mat4 | W/R | actor transform copy; +0x3f4 forward, +0x404 position P0 | 0x1333910 |
| +0x414..+0x453 | mat4 | W | camera transform copy | 0x1333910 |
| +0x454 | vec3 | W/R | world stick direction | 0x1333910, 0x1331c40, 0x13374e0 |
| +0x460 | f32 | W/R | stick magnitude | 0x1333910, 0x1332c90, 0x1331c40 |
| +0x464 | f32 | W/R | stick angle (rad) | 0x1333910, 0x1331c40 |
| +0x468, +0x470 | f32 | W | input strength filter, hold timer | 0x1333910 |
| +0x46c | f32 | W/R | signed input strength (<0 pull back) | 0x1333910, 0x1332a60, 0x1335f80, 0x1336440, 0x1337cb0 |
| +0x474 | f32 | W/R | game setting id 0x5b (assist scale) | 0x1333910, 0x1331c40, 0x1331320, 0x1335f80 |
| +0x478 | f32 | W | trk+0x400 | 0x1333910 |
| +0x47c | f32 | W/R | swing-floor weight | 0x1333910 / 0x13366c0 |
| +0x480, +0x484 | f32 | W/R | engage blend ramp start/end (s) | 0x1333910 / loop step 1 |
| +0x488 | f32 | W/R | engage blend 0..1 | loop step 1; 0x13327d0, 0x13332b0, 0x1331c40, step 13 |
| +0x490..+0x4cb | 3x4 | R | attach object rotation rows (+0x490,+0x4a0,+0x4b0) and translation +0x4c0 | all |
| +0x4d0..+0x4f3 | 3x3 | R | inverse rotation rows (+0x4d0,+0x4dc,+0x4e8) | 0x1334640 |
| +0x4f4 | f32 | W | attach B speed | 0x133b2b0 |
| +0x4f8 | vec3 | R/W | local attach A | UpdateMotion, Physics |
| +0x504 | vec3 | R/W | local attach B (swing pivot for angles) | Physics, 0x1332c90, 0x1331c40 |
| +0x510 | vec3 | W | world attach B (previous frame) | 0x133b2b0 |
| +0x51c | vec3 | W/R | simulation pivot (world) | loop step 10 |
| +0x528 | vec3 | W | simulation pivot (local) | after loop |
| +0x534 | vec3 | R/W | locked pivot during a loop-de-loop | 0x1335f80, 0x13374e0 |
| +0x540 | u8 | W/R | "upswing reached" flag | 0x1332c90, 0x1335f80 |
| +0x548, +0x54c, +0x550, +0x554, +0x558 | f32/u8 | R/W | engage boost target speed, target accel, current accel, accel rate, active | 0x13327d0 |
| +0x55c | vec3 | R/W | look-ahead nudge velocity | 0x1331320 |
| +0x568 | f32 | R/W | wall-proximity turn scale | 0x1331c40 |
| +0x56c, +0x578 | vec3, u8 | R/W | floor point, valid | Physics, 0x13366c0 |
| +0x580, +0x584 | f32 | R/W | swing floor height, sink rate | 0x13366c0 |
| +0x588, +0x58c | f32 | R/W | floor lift velocity, push-up speed | 0x13366c0 |
| +0x590 | f32 | R | nominal line length (writer not in 0x1320000..0x1340000) | 0x133c4c0, 0x13366c0 |
| +0x594 | f32 | R/W | floor-lift down speed | 0x133c4c0, 0x13366c0 |
| +0x598 | vec3 | R/W | velocity | Physics |
| +0x5a4 | vec3 | W | previous velocity | Physics |
| +0x5bc | vec3 | R/W | unit arc-tangent direction (not the line) | Physics, 0x1331c40 |
| +0x5c8 | vec3 | R/W | `|V·t̂| t̂` | Physics, UpdateMotion |
| +0x5d4 | vec3 | W/R | previous +0x5bc | Physics, 0x1332c90 |
| +0x5e0 | f32 | R/W | tangent-steer angular velocity | 0x13332b0 |
| +0x5e4 | f32 | R/W | tangent-steer timer | 0x13332b0 |
| +0x5e8 | f32 | R/W | turn angular velocity (rad/s) | 0x1331c40, 0x1335f80, 0x1337cb0 |
| +0x5ec | f32 | R/W | turn ramp | 0x1331c40 |
| +0x5f8 | f32 | R/W | entry blend of mover velocity | 0x133b2b0 |
| +0x5fc, +0x600 | f32 | R/W | pivot shift weight, pivot timer | 0x1335f80 |
| +0x604, +0x608 | f32 | R/W | horizontal speed cap, cap at full stick | 0x1336440, 0x1332c90 |
| +0x634 | f32 | R | facing offset input (sent in message) | 0x1334140 |
| +0x638 | f32 | W | camera turn factor (smoothed) | 0x1331c40 |
| +0x63c/+0x640/+0x644/+0x64c/+0x650/+0x654/+0x658 | f32 | W | arc rate, prev rate, angular speed, arc, prev arc, tilt, first tilt | 0x133b2b0 |
| +0x674, +0x675 | u8 | R/W | loop-de-loop active (TransitionData flag 0x200, SwingLoopPerk; `docs/re/abilities/loop-de-loop.md`), loop completed | many |
| +0x678, +0x684, +0x688, +0x68c, +0x690, +0x694 | | R/W | steering target base dir, stick reference angle, stick-change metric, steer enable ramp, flick amount, delay | 0x1331c40 |
| +0x698 | i32 | R/W | swing mode 0..3 | 0x1332c90 |
| +0x69c, +0x6a0 | f32 | R/W | mode-3 timer, pull-back damping | 0x1332c90 |
| +0x6a4 | u8 | R | facing mode | 0x1334140 |
| +0x720 | f32 | R | upswing gravity scale (from 0x1468b90) | 0x1337cb0 |
| +0x725 | u8 | R/W | first sub-step flag (cleared each iteration) | 0x1331c40, loop |
| +0x726 | u8 | R/W | impact event sent | 0x13317e0 |
| +0x72a | u8 | R/W | hero far below ground under A | Physics |

## 8. Config fields read

`trk` = HeroTraversalTracker (`cache+0x250`). Its swing config block is filled by 0xf2ef00 through
vtable-only constructors (high): `+0x370 HeroMomentumStage`, `+0x418 SwingPointParameters`, `+0x478
SwingMotionParameters` (sub-structs Speed +0x480, Turn +0x4a8, Gravity +0x4e8, AutoBreak +0x548, FloorOffset
+0x570), `+0x578 SwingReleaseParameters`, `+0x6f8 SwingAnimParameters`, `+0x708 SwingDragItem`. Every
struct starts with an 8-byte vtable, so offsets below are relative to the sub-struct start. Names come from
the reflection descriptors (`python3 re/reflect.py <type> -f`; full map in `config.md`). Each name was
checked against the use in the code (high).

| Pointer | Offset | Field | Read in | Use |
|---|---|---|---|---|
| +0x3a0 SwingMotionSpeedParams | +0x08 | TerminalVelocityPureMax | 0x1336440 | absolute speed cap |
| +0x398 SwingMotionTurnParams | +0x08/+0x0c | TurnSpeedMinMin/MinMax | 0x1331c40 | min-set turn rate lerp (tA) |
| | +0x10/+0x14 | TurnSpeedMaxMin/MaxMax | | max-set turn rate lerp (tB) |
| | +0x18/+0x1c | TurnGainMin/Max | | spring coefficient c1 |
| | +0x20/+0x24 | TurnDampMin/Max | | spring coefficient c2 |
| | +0x28 | TurnRampSpeed | | turn ramp rate |
| | +0x2c/+0x30 | TurnSpeedTiltAngleMin/Max | | tilt ramp range |
| | +0x34 | TurnSpeedTiltScale | | turn scale at full tilt |
| | +0x38/+0x3c | TurnSpeedPitchMin/Max | | arc-past-trough ramp range |
| +0x3b0 SwingMotionGravityParams | +0x08 | GravityFallHold | 0x1337cb0 | gravity in mode 3 |
| | +0x0c/+0x10 | RisePitchAngleMin/Max | | pitch ramp |
| | +0x14/+0x18 | RiseTiltAngleMin/Max | | tilt ramp |
| | +0x1c/+0x20, +0x24/+0x28 | RiseLowSpeedMin/Max, RiseHighSpeedMin/Max | | speed ramps (low/high pitch) |
| | +0x2c/+0x30, +0x34/+0x38 | RiseGravityLowMin/Max, RiseGravityHighMin/Max | | gravity at full input |
| | +0x3c/+0x40, +0x44/+0x48 | RiseGravity{Low,High}{Min,Max}Zero | | gravity at zero input |
| | +0x4c, +0x50 | RiseGravityLowTilt, RiseGravityHighTilt | | gravity at full tilt |
| | +0x54, +0x58/+0x5c | RiseLineLengthScale, RiseLineLengthMin/Max | | long-line gravity scale |
| +0x3a8 SwingDragItem (trk+0x708) | +0x0c/+0x10/+0x14 | CoefFull/CoefZero/CoefBack | 0x1332a60 | downswing drag: forward stick, base, pull back |
| | +0x18/+0x1c/+0x20 | UpCoefFull/UpCoefZero/UpCoefBack | | other modes |
| | +0x24 | FallGravity | 0x1337cb0 | gravity while moving down |
| trk HeroMomentumStage | +0x384/+0x388/+0x38c | TruePivotFactorStart/Trough/Final | 0x1335f80 | pivot shift (1 = clean swing, 0 = true pivot) |
| | +0x390 | TurnSpeedScale | 0x1331c40 | turn scale |
| trk | +0x570 | SwingMotionParameters.FloorOffset | 0x1333910 | `+0x3c0` |
| trk | +0x400 | not a reflected field (between HeroMomentumStage and SwingPointParameters) | 0x1333910 | `+0x478` |
| HeroSwingConfig `0x107dd00(cache+0x80)` | +0x140..+0x14c | SpeedInputMin/Mid/Max/MidValue | 0x1333910 | input remap |
| | +0x150..+0x158 | ZeroInputPivotScaleStart/Trough/Final | 0x1335f80 | pivot shift at zero input |

## 9. Instruction notes

- No `vfmadd*/vfmsub*/vfnmadd*`, `rsqrtss`, `rcpss` or `dpps` in 0x1329000..0x133d000 or in the helpers
  (0x3113000..0x3114000, 0x311d000..0x3130000, 0x424b00, 0x4c1500..0x4c1800, 0x38a300, 0x42a100,
  0x1466c00, 0x145d700..0x145f000) (`re/insnstats.py -f`). All products and sums are separately rounded
  float32 ops; square roots are `vsqrtss`; reciprocals are true `vdivss`.
- `vroundss ..., 1` (floor) at 0x1331ccc (WrapPi in 0x1331c40), 0x133b76c (UpdateMotion arc rate),
  0x133b097, 0x311366d/0x31136c9 (RotToward). `vroundsd` in engine sin/cos/sincos (0x3126b0c, 0x3126f51,
  0x31270ac).
- Double precision: `acos` 0x3126590 (via AngleBetween 0x31272c0), `atan2` 0x3126910, `sincos` 0x3126ed0, `SpringStep` uses CRT
  `exp`/`pow` in double and `expf` in float. `cosf`/`expf` are CRT imports (bit patterns depend on the MSVC
  UCRT implementation).
- Loop sub-step `h = dt*0.25` (vmulss by 0.25). `t` for `+0x488` is accumulated by repeated `+h`.

## 10. Unresolved

- Writer of `+0x590` (nominal line length) and of `+0x604/+0x608` initial values (OnEnter 0x132f260 not
  read in full).
- SwingCollider (0x14684c0) probe layout: what samples -3..3 at +0xa8 and the +0x160 table measure.
- `0x13332b0` receives `tilt` but the decompiled body does not read it; not checked instruction by
  instruction.
- The `NegElev` argument in the SwingFloor decay branch (decompiler shows no argument; likely V).
- Moving-platform helpers 0x145d7f0 / 0x145e2e0 and the post-loop camera hint.
- Exact addition order is fixed only where quoted from disassembly (world transforms, step 9/13 dots). For
  other expressions the decompiler order is a strong hint but should be checked per site when a
  differential test fails.
