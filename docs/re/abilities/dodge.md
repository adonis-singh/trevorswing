# Dodges from the jump and dodge buttons: TransitionJump 0x1105420

HeroTransitionManager vf28 (+0xe0) `TM_TransitionJump` 0x1105420 is the air jump and dodge entry. Airborne states
call it from their transition checks (HeroStateSwingLocal CheckTransitions 0x1330070, the jump states around
0x12df310..0x12e8950). It asks HeroDodgeManager (`[HeroPointerCache+0x168]`) for a dodge type, then requests
one of three states by the class of the type's entry:

| entry class (vf1) | state requested | ClassInfo | request ctor (type id global) |
|---|---|---|---|
| 0xc5043bf2 HeroDodgeJump | HeroStateJumpDodge | 0xb2464b0 | 0x12e10f0 (0xb24652c) |
| 0xd92af381 HeroDodgeAir | HeroStateAirDodge, after the traversal dodge vf33 0x1106930 declines | 0xb2429f0 | 0x12beaa0 (0xb242a6c) |
| anything else, or the tracker holds a target | HeroStateSplineDodge through TM vf29 0x1105fe0 (+0xe8) | 0xb249ee0 | 0x1317c20 (0xb22e03c) |

Both requests are the jump base (JumpData_Ctor 0x12dec80, +0x00..+0x9b) followed by 8 bytes at +0x9c and a flag
byte at +0xa4, size 0xa5. The traversal dodge is in [traversal-dodge.md](traversal-dodge.md).

Arguments: `(tm, window, dir, kind, flags, data, entity, minTime, type)`. `type` -1 lets the manager choose
(0x1087060). `data` is a SwingJumpData (its +0x0c), `entity` an entity reference (u16 +8, u32 +0xc).

## Steps

1. Refused when TM +0x7c0 bit 10, 5 or 14 is set. Otherwise TM +0xb64 = the frame value 0xc10e708.
2. The press: flag bit 5 selects the jump button 0xd69724b0, else the dodge button 0x5f911068. With the dodge
   button and manager +0x1d96 bit 6 clear (0x1087f60), it counts as pressed on a tap (0x10569d0, the window and
   0.35), or when the button is held (0x1056430, 0.1 s) with action 0xcd07a28 up and either global 0x99e7a04 == 0
   or TM +0x802 bit 3 clear. Otherwise HeroButtonCache_Pressed with the window. Without a press and without bit 5,
   a queued input (0x11382a0) counts. Flag bit 0 forces the dodge without a press.
3. Type and entry: 0x10862e0(mgr, type). Entry +0x08 zero refuses.
4. Direction: the facing (TM +0x700), negated when entry +0x18 is set; the `dir` argument replaces it, else the
   manager's hint 0x1087220 when not all zero (NaN counts as zero). The stick (TM +0x760) replaces it when
   TM +0x7d4 >= global 0x99c181c and flag bit 1 is clear. Flag bit 12 needs that stick and a direction more than
   0.75 against the facing.
5. Volume target, for type 0x24 unless flag bit 4 or TM +0x7c4 bit 23 is set or the tracker holds a target
   (0xf310a0): 0xfae210 gives a handle; with bit 33 set and 0x28a8970 resolving it, the direction becomes the flat
   direction from the target to the hero (0x4c1790, -facing when zero) unless the stick set it, and
   0x10863e0(mgr, target, &dir) kind 0xb makes the type 0x26, kind 0xa 0x25.
6. The direction goes through 0x1085810. SwingJumpData for the type (0xf3ba60 with height 0); entry +0x98 >= 0
   caps its jump gravity at |+0x98|. The mover velocity is ((+0x2d4 - +0x3c4) - +0x304) / +0x44c (0 when
   +0x44c <= 0).
7. HeroDodgeJump: refused with flag bit 9, or with TM +0x7c4 bit 14 clear and tracker +0x2fc above 0.0001. The
   request: direction (the ledge path's negated tangent when the tracker's path +0x5f is 4), +0x5c =
   max(entry +0xb8, minTime) / (entry +0xb4 if > 0, else max(+0x48, 0) + max(+0x44, 0)), 0 with flag bit 2; +0xa0
   the entity's id bits; +0xa4 = 1 | (flag bit 0 ? 5 : 3), | 0x18 with +0x9c = its +0x174 when the state machine's
   top is HeroStateJumpOffTarget, | 0x20 for types 0x2e and 0x30. With `data` (+0x0c != 0x3e): +0x40 the mover
   velocity, +0x92 its +0x0c.
8. Not HeroDodgeJump: the tracker target or a class other than HeroDodgeAir hands over to vf29
   TransitionSplineDodge. It asks 0x1087060 again (bit 10 clear) and needs type 0x2b, flag bit 9 clear, a tracker
   with a target (0xf310a0) and tracker mode (0xf30360) other than 2. The request (0x38 bytes, the same as
   TransitionGroundJump's tracker jump): +0x24 = TM +0x76c, +0x30 the type 0x2b SwingJumpData anim, +0x34 its +0x08.
   The result is vf29's.
9. HeroDodgeAir without a volume target or `entity`: refused when 0x10882a0 holds (manager +0x1cf4 > 0, +0x1d96 bit
   7 clear) or when the mover is falling (vf+0x80 y < 0) with mover +0x6e0 < 0.5. TM vf244 0x11319b0 true ends with
   true. Flag bit 9 needs the volume target; without bit 9 and bit 11 the traversal dodge vf33 goes first. The
   request: +0x5c = entry +0xc4, +0x40 the mover velocity, +0x9c the handle of the volume target (+0xa4 bit 2) or of
   `entity` (bit 1), bit 3 from flag bit 7, bit 0 always.
10. Both requests: +0x58, +0x60, +0x64, +0x2c from the SwingJumpData; +0x74 = 1; +0x94 bit 6 when 0x1138d30. A
    granted request consumes the dodge button unless the state machine's +0xe38 is set.

## Port

`TransitionJump` and `TransitionSplineDodge` in port/state/transition_jump.cpp (msm2/state_transition_jump.h). The
manager predicates and the mover, tracker and global fields are read through `TransitionJumpWorld`; the calls go
through `TransitionJumpEnv`. `NormOr` (math.h) is 0x4c1790; `SetJumpType` and `TrackerJumpBase`
(state_ground_jump.h) are 0x12df2d0 and 0x1317c20.

state_transition_jump_oracle runs the originals with logging stubs on random TM fields, flags, types, directions,
entries, mover and tracker fields and answers; vf29 runs real inside 0x1105420 and alone (also without a tracker):
1M cases each, 5M checks (result, call log with the request bytes, the TM after), 0 mismatches. Mutations: 0x1105420
49 of 50, vf29 5 of 6. Both survivors are equivalent: +0x92 is written also when `data` +0x0c is 0x3e, the
request's default; and the type 0x2b anim is never 0. Not hosted: the GTA plugin's air states do not call it yet,
and HeroStateJumpDodge, HeroStateAirDodge and HeroStateSplineDodge are not ported.
