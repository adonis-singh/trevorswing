#!/usr/bin/env bash
# CLensFlare::Draw 0xb602b0; render-device operations become the geometry sink in core/lensflare.cpp.
set -euo pipefail
cd "$(dirname "$0")/../../.."
args=(
  --gs flareTeb
  --global '2e97518=&flareTlsIndex'
  --global '2e97274=&flareDt'
  --global '2e97268=&flareTime'
  --global '4152490=&flareDirections'
  --global '42dcbe0=&flareRects'
  --call '241a7bc=__builtin_trap();'
  --call '30ee00=hostStateSave(g[1]);'
  --call '303180=hostStateRestore(g[1]);'
  --call '334b10=hostStateRelease(g[1]);'
  --call '302e70=hostParams(g[1],g[2]);'
  --call '335400=hostTexture(g[8]);'
  --call '1c21b00=hostMatrix(g[1],g[2],0);'
  --call '1c22010=hostMatrix(g[1],g[2],1);'
  --call '1c22920=hostMatrix(g[1],g[2],2);'
  --call '1c22c90=hostMatrixFlush(g[1]);'
  --call '294560=hostShader(g[1]);'
  --call '4841f0=hostVertex(lane0(x[0]),lane0(x[1]),lane0(x[2]));'
  --call 'c039d0=hostIntensity(lane0(x[0]));'
  --call '1c104c0=hostBegin(g[1],g[2]);'
  --call '1c10790=hostEnd();'
  --call '1c1f300=hostQuad(c);'
)
if [ "${1:-}" = check ]; then
  python3 engine/tools/lift.py b602b0 flareDraw 'rcx:ptr,rdx:u32,r8:ptr,xmm3:f32,s28:ptr->void' "${args[@]}" --check >/dev/null
  python3 engine/tools/lift.py ccde50 flareDirectionsInit 'rcx:ptr,rdx:u32->void' --check >/dev/null
else
  python3 engine/tools/lift.py b602b0 flareDraw 'rcx:ptr,rdx:u32,r8:ptr,xmm3:f32,s28:ptr->void' "${args[@]}" > engine/src/core/lensflare/b602b0.inc
  python3 engine/tools/lift.py ccde50 flareDirectionsInit 'rcx:ptr,rdx:u32->void' > engine/src/core/lensflare/ccde50.inc
fi
