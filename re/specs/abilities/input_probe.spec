# Dev-only: action button queries, to map action hashes to input slot indices.
# 0x1056910(input, hash, pressedOnly): blocked list input+0x27ec (count +0x27fc), hash map input+0x48
# (keys [map], capacity +0x14, values [map+8] stride +0x1c, value -> u32 slot), flags input+0xa40+slot*0x78.
# Merge with harness/hook/specs/testset/abilities_slingshot.spec (sl_charge is the parent of the two queries).

hook in_down 1056910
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
