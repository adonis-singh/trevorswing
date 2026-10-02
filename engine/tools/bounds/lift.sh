#!/usr/bin/env bash
# Regenerates engine/src/physics/bounds/lifted/9513d0.inc, translated by engine/tools/lift.py: fwStaticBoundsStore
# (.data 0x3ed8d80, vtable 0x2612820) vf 12 PlaceResource 0x9513d0(this, index, r8 datResourceMap) (datResource
# 0x127bf80, phBound placement 0x1ccae20 -> 0x1cbb130, page release 0x1276360) and vf 44 0x93a450(this, index, root)
# (the slot's box, then per composite child 0x93b0e0 the instance factory [this+0x1c0] vf1 0x1055050: archetype,
# phInst, simulator insert 0x107f1b0, game entity). 0x28de4e8/0x28de4f0 bracket the placement through
# [.data 0x44c3950] vf +0x350/+0x358 and do not touch the bound; 0x481fb40 is the placement of types > 15; 0x241a7bc
# initialises the TLS on demand (TLS +0x638 == 0), which the translations' TLS block already is. One thread: the
# locks are no-ops.
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 engine/tools/lift.py 9513d0 liftedPlaceResource 'rcx:u64,rdx:u64,r8:ptr->void' --follow --open-sites \
  --gs gTeb --rsp-arg --vtables-global --entry '93a450=liftedSetResource=rcx:u64,rdx:u64,r8:u64->void' \
  --global '27fbecb=G(0x27fbecb)' --global '27f18ee=G(0x27f18ee)' --global '27fa09f=G(0x27fa09f)' \
  --site 93b22e=@1055050 --site 188f=@13cba0 --site 13cbaf=@13a550 --site 10819ea=@1081b80 --call '241aa30=(void)0;' --icall '28de4e8=(void)0;' --icall '28de4f0=(void)0;' \
  --icall '481fb40=liftUnreached(0x1cbb1a2);' --call '241a7bc=liftUnreached(0x241a7bc);' \
  --call '1388f0=(void)0;' --call '138920=(void)0;' --call '138150=(void)0;' --call '1381b0=(void)0;' \
  --icall '5121374=(void)0;' --icall '51215ac=(void)0;' --icall '5121784=liftUnreached(0x13a671);' --icall '5121654=liftUnreached(0x13a7c4);' "$@" > engine/src/physics/bounds/lifted/9513d0.inc
wc -l engine/src/physics/bounds/lifted/9513d0.inc
