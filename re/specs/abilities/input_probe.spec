# Dev-only: action button queries, to map action hashes to input slot indices.
# 0x1056910(input, hash, pressedOnly): blocked list input+0x27ec (count +0x27fc), hash map input+0x48
# (keys [map], capacity +0x14, values [map+8] stride +0x1c, value -> u32 slot), flags input+0xa40+slot*0x78.
# Merge with harness/hook/specs/testset/abilities_slingshot.spec (sl_charge is the parent of the two queries).

hook in_down 1056910
  pre  regs
  post regs

# Timed queries (per-slot doubles at input+0xa18 down, +0xa20 up, +0xa28, +0xa30, float hold +0xa38,
# game time 0xc10e6f8): 0x1056720(input, hash, window, a4, a5), 0x1056430(input, hash, minHold, maxAge,
# a5, a6), 0x1056290(input, hash) hold time. Merge with abilities_dive.spec (dv_fall is the parent).
hook in_pressed 1056720
  pre  regs
  post regs
hook in_held 1056430
  pre  regs
  pre  stk    rsp+0x28 0x10
  post regs
hook in_holdtime 1056290
  pre  regs
  post regs
hook dv_trkblock f30fc0
  pre  regs
  post regs

# Perk modifier 0x1585840(base xmm0, data rdx): op data+0x20 (0 set, 1 add, 2 mul), value data+0x24.
hook perk_mod 1585840
  pre  regs
  pre  data   rdx 0x28
  post regs

hook sl_charge 13129f0
  pre  input  [[rcx+0x110]+0x60] 0x2840
  pre  keys   [[[rcx+0x110]+0x60]+0x48] 0x200
