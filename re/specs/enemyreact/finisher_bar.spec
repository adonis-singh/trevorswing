# The move's identity for harness-side finisher checks (gta/harness/finisher_bar.py): the WAM move the picker made
# (fbdc20 = MakeMove, as picks.spec) with the picked WAMAnimVarietyPlug's hero class (+0x14) and react class (+0x24):
# the dump starts at variety+0x10 (0x20 bytes: hero class at +4, react class at +0x14).
hook wam_mkmove fbdc20
  pre  regs
  post move   @rcx 0x1c0
  post var    [@rcx+0x98]+0x10 0x20
hook wam_start fca200
  pre  regs
  pre  picker rcx 0x350
