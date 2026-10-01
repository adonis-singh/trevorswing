#!/usr/bin/env bash
# Regenerates engine/src/traffic/lifted/*.inc: GTA traffic AI functions and their call trees, translated by
# engine/tools/lift.py. The names in the statements are defined in engine/src/traffic/lifted.cpp.
set -euo pipefail
cd "$(dirname "$0")/../../.."
D() { echo "--global $1=(gd$2+$3)"; }
mkdir -p engine/src/traffic/lifted
common=(
  # CPathFind (regions +0x1640, empty link +0x4f64), junctions (0x80 x 0x890), road records [0x43dfe90]/0x43dfe98
  $(D 4426e10 4426e10 0) $(D 442bd74 4426e10 0x4f64)
  $(D 43e18e0 43e18e0 0) $(D 43e20bc 43e18e0 0x7dc)
  $(D 43dfe90 43dfe90 0) $(D 43dfe98 43dfe90 8)
  $(D 43e10b0 43e10b0 0) $(D 2a7dd30 2a7dd30 0)
  $(D 481dc74 481dc00 0x74) $(D 481dd30 481dc00 0x130) $(D 481dd80 481dc00 0x180) $(D 481dd84 481dc00 0x184)
  --icall '512265c=x[0]=_mm_set_ss(crtCosf(lane0(x[0])));'
  --icall '51226e4=x[0]=_mm_set_ss(crtSinf(lane0(x[0])));'
  --icall '5122644=x[0]=_mm_set_ss(crtAtan2f(lane0(x[0]),lane0(x[1])));'
  --icall '51226fc=x[0]=_mm_set_ss(crtSqrtf(lane0(x[0])));'
)
# task vf 0x240 (node list) and vf 0x250 (follow-route helper) on the vehicle's task tree
tasks=(
  $(for s in f47fc6 f66fb6; do echo "--site $s=g[0]=taskNodeList(g[1]);"; done)
  $(for s in f47cc6 f47cde f47cf4; do echo "--site $s=g[0]=taskFollowRoute(g[1]);"; done)
)
python3 engine/tools/lift.py 1621d30 liftedFollowRouteBuild 'rcx:ptr,rdx:ptr,r8:ptr,r9:u32,s28:ptr,s30:ptr->void' \
  --follow "${common[@]}" "${tasks[@]}" > engine/src/traffic/lifted/1621d30.inc
