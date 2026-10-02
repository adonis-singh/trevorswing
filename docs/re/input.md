# Pad -> Input_Axis

How a gamepad stick reaches the values `Input_Axis` 0x348aad0 returns to gameplay code (for example the
two reads StickWorldDirection 0x144e060 makes, docs/re/stick.md). Port: `msm2::input`
(port/include/msm2/input.h, port/input/pad.cpp). Tests: `input_stick_oracle` (exe vs port on random
inputs), `input_pad` (recordings with harness/hook/specs/testset/input.spec).

## 1. Device: GamepadXInput 0x3221eb0 -> 0x3221970

`nx::Input::GamepadXInput` vtable 0x839c0a8, slot 5 = poll 0x3221eb0. It calls `XInputGetState` through the
pointer at 0x14c1dd680 (loaded with GetProcAddress, 0x3221db0). When the packet number changed it updates
the buttons (0x32144e0, ids 400..0x19d into +0x80) and calls 0x3221970(dev, idx, a, b) for idx 0/1
(triggers) and 2/3 (left / right stick, raw shorts).

Stick conversion, left stick (right stick: flags +0xdb/+0xdf, radius +0xe8, K = 4.153169e-05, output
+0xc8/+0xcc):

- flag +0xda == 0: x = raw_x * 3.0518509e-05, y likewise.
- else len2 = y*y + x*x as a 32-bit int (wraps for (-32768, -32768), which then counts as inside);
  len2 <= r*r (r = +0xe4, XInput's 7849) -> (0, 0).
- flag +0xde == 0: plain scaling as above.
- else inv = 1/sqrt((float)(uint32)len2); v' = clamp((v - (inv*v)*r) * 4.0131632e-05, -1, 1) per axis
  (K = 1/(32767-7849)). This is a radial dead zone with a per-axis rescale: the result can exceed the unit
  circle (pad (32767, 16383) -> (1, 0.51661)).
- Writes +0xc0/+0xc4; returns |x| > 1e-5 || |y| > 1e-5.

Triggers (idx 0/1, raw 0..255, flags +0xd8/+0xdc and +0xd9/+0xdd, threshold +0xe0 = 30): flag off ->
raw/127; raw <= 30 -> 0; rescale off -> raw/127; else clamp((raw - 30) * (1/97), 0, 1), so full at raw
127. Written to +0xb8/+0xbc; returns |v| > 1e-5. GetButtonState 0x31bebe0 for ids 600/601 with rescale on
reports pressed for the same test, i.e. raw > 30.

`NxInputImpl` (vtable 0x8391320) slot 28 0x31bc170 = axis getter: id 600..605 -> pad +0xb8 + (id-600)*4
(lt, rt, lx, ly, rx, ry).

## 2. Game input table: 0x2a28e90

Per player, for a gamepad (device vf 0xb8 true): x = -GetAxis(602), y = GetAxis(603) (left), same with
604/605 (right). The x axis is negated here. Each pair goes to the shaper 0x2a263f0(player, side, ix, x, iy,
y, ilen) for sides 0 and 2 (left stick, axis table indices 0x11/0x12/0x13 and 0x27/0x28/0x29) and 1 and 3
(right, 0x14.. and 0x2a..).

Settings: 0x2a27cc0(player) = [0x14bb50cf0] + 0x10 + player*0x398. The axis table is +0xb0 + index*4.
Side block +0x2f0 + side*0x28: +0x8 mode word, +0x1c/+0x20 copies of x, y, +0x24 setting flags.

## 3. Shaper 0x2a263f0

Stores x, y into the table, then by mode word: bit 2 -> 0x2a25780 (radial), bit 4 -> 0x2a25b30 (axial),
bit 8 -> callback +0x2f0, none -> unchanged. Recorded: sides 0/2 (move stick) mode 2; sides 1/3 (camera
stick) mode 8 with callback 0x33611c0 = DeadZone 0x348ad30(x, y, inner 0.24, outer 0.88, dead zone 0.16),
whose radial branch depends on the switch byte 0x14bb50cf9 (1 in every recording). Then table[ilen] = sqrt(max(y*y + x*x, 0)), and for mode bit 1
the +-0.8 direction bits.

0x2a25780 reads inner/outer/axial through 0x2a28360/0x2a28370/0x2a28350, which return the constants
0, 1, 0 (the flag byte only chooses between a getter and the same constant), so with this build:

1. Square clamp: |x| >= 0.99 -> x = sign(x)*sqrt(max(1 - y*y, 0)); else |y| >= 0.99 -> y likewise. Pad
   (32767, 32767) gives (0, 1): the x axis goes to zero when both are saturated.
2. len = min(sqrt(max(y*y + x*x, 0)), 1); len < 1e-4 (or NaN) -> (0, 0).
3. X, Y = x, y clamped to [-1, 1] (sign by 0 <= v); m = max(max(|Y|, 0), |X|);
   r = m > 0 ? sqrt((Y/m)^2 + (X/m)^2)*m : 0 (the multiplications use 1/m); L = LinearStep(r, 0, 1).
4. (X, Y) * (L / sqrt(Y*Y + X*X)), or (L, 0) when Y*Y + X*X < 1e-15. Moves results by 1-2 ulp, so the
   port has to follow it.

## 4. Input_Axis 0x348aad0(ctx, hash, window)

Looks up the binding (0x29e1050), gathers up to 16 bound sources (ctx vf 0) and keeps the value with the
largest magnitude (a later source replaces only on strictly larger |v|), starting from 0.

Per source: window < 1e-4 -> source +0x10 (the history's current value). Otherwise the history walk
0x29dbdf0 / 0x29e02e0 over the source history at +8:

- history: +8 current value, +0xc previous value (used when there is no ring), +0x10 ring: capacity,
  count, head, then (value, state) pairs; entry i = ring[(head - min(i, count)) mod capacity].
- frame dt ring in ctx: +0x2e0 size, +0x2e8 head, +0x2f0 floats; entry i = [(head + 2*size - i) % size].
- weights: current value * (float)f64 [0x14c10e700], then ring entry i (i = 0, 1, ...) * dt ring entry i,
  while the summed dts before entry i are below the window and i < count.
- result = sum * (wsum > 1e-4 ? 1/wsum : 1).

## 5. History contents and the host model

dev/harness-input2 (929 consecutive frame pairs, move stick X source): each frame the value ring's head
advances by one and holds the previous frame's value (+0xc holds it too); the dt ring's head advances by
one and holds this frame's f64 dt as float. So ring entry 0 is last frame's value, weighted by this
frame's dt. Device settings on every recording: all dead zone/rescale flags on, radii 30 / 7849 / 8689.
Every averaged move-stick read had exactly one source, whose current value is the shaped table value of
the same frame (sides 0 and 2 are equal).

Host use (raw pad shorts in, the game's Input_Axis values out):

```cpp
msm2::input::Track tx, ty;              // one per axis, kept across frames
float x, y;
msm2::input::MoveStick(lx, ly, &x, &y); // raw XInput shorts of this frame
tx.frame(x, dt);                        // dt = this frame's dt (f64), once per frame
ty.frame(y, dt);
float ax = tx.read(window);             // what Input_Axis(move x hash, window) returns
```

The game's rings are full (60 values); a fresh Track matches once the window is covered (the test
compares after 60 frames).

## Verification

- `input_stick_oracle`: XInputStick 0x3221970 and ShapeStick 0x2a25780 vs the exe, 2,000,000 random
  inputs each (dead zone circle, saturated and wrapped shorts, random flags and radii, 0.99 edges), 0
  mismatches. Mutations (operand order in the rescale, in the final scale) are caught.
- `input_pad` on dev/harness-input3 (data/scratch/harness/input3.pad: dead zone edges, diagonals, partial
  deflections, 1-5 frame alternations on the left stick, dead zone edges on the right stick; 907 frames):
  254 stick + 254 trigger conversions, 1,814 shaper calls (move stick) + 1,814 camera stick callbacks,
  12,698 averaged Input_Axis calls, 15,246 host-model reads (MoveStick + Track from the raw shorts and the
  frame dt), 51,490 checks, 0 mismatches. Mutations caught (on dev/harness-input2): ring index + 1 (2,135),
  no ring (2,170).
- `input_stick_oracle` XInputTrigger 2,000,000 inputs (random flags and thresholds), 0 mismatches.
- Host helpers: MoveStick (move stick), CameraStick (camera stick, radial switch as argument), Trigger
  (pressed = raw > 30), Track (history).
- Not ported: shaper mode 4 0x2a25b30 (never seen).

## History state words

Bit 0 of a source's state word (history +0, and each ring entry's second half) marks a source another input map
has masked: the maps' per-frame update (PadMap vf6 0x29e4140, PadMotionMap vf6 0x29e5020, TouchPadMap vf6
0x29e5af0) clears it on every source, then sets it when a bound input fails the availability check 0x29e3fa0 (or the
source's bit is in the mask argument); vf7 (PadMap 0x29e40d0) sets it on all sources for a pad device event
(id class 0x3). PressedIn / ReleasedIn skip such entries. In play it stays 0: testset abilities_ground, air_dodge,
air_tricks, 155,022 Input_Axis walks (in_hist), no ring entry or header with a state bit set.
