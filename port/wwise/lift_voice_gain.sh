#!/usr/bin/env bash
# Native4db9730 gain matrices and4d6ab60 accumulation query; reuse existing checked panners.
set -euo pipefail
cd "$(dirname "$0")/../.."
python re/lift_msm2.py 0x4db9730 voiceGain 'rcx:ptr,rdx:u32,r8:ptr,r9:ptr,s28:ptr,s30:u32,s38:u32,s40:ptr,s48:ptr->void' \
  --follow --stack 0x20000 \
  --call '0x50672d0=(void)0;' \
  --call '0x506fbf9=g[0]=reinterpret_cast<uint64_t>(std::memcpy(reinterpret_cast<void*>(g[1]),reinterpret_cast<const void*>(g[2]),g[8]));' \
  --call '0x506fc05=g[0]=reinterpret_cast<uint64_t>(std::memset(reinterpret_cast<void*>(g[1]),int(g[2]),g[8]));' \
  --call '0x4e21cf0=g[0]=reinterpret_cast<uint64_t>(active);' \
  --call '0x4dcdce0=g[0]=resolveDevice();' \
  --call '0x4dc50e0=pan2D(c);' \
  --call '0x4db8a30=panFrames(c);' \
  --call '0x4dc7f10=unsupportedAmbisonic();' \
  --site '0x4d6ab78=g[0]=overrideMaximum(g[1]);' > port/wwise/gain.inc
