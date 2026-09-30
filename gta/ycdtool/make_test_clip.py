#!/usr/bin/env python3
"""Writes a from-scratch clip dictionary as CodeWalker YCD XML: clip `arm_sweep`, 1 s at 30 fps, rotating
SKEL_R_UpperArm (bone id 40269) through 0..150 degrees about its local Z axis, starting from the identity local
rotation. Track 1 = rotation; x, y, z as RawFloat channels, w rebuilt by CachedQuaternion1 (QuatIndex 3).
Usage: make_test_clip.py <out.ycd.xml>; then `ycdtool import <xml> <dict>.ycd`.
"""
import math
import sys

FRAMES = 31
BONE = 40269


def frames():
    out = []
    for i in range(FRAMES):
        a = math.radians(150.0) * i / (FRAMES - 1)
        out.append((0.0, 0.0, math.sin(a / 2), math.cos(a / 2)))
    return out


def raw(values):
    return ("        <Item>\n         <Type value=\"RawFloat\" />\n         <Values>\n          "
            + " ".join(f"{v:.7f}" for v in values) + "\n         </Values>\n        </Item>\n")


def main():
    qs = frames()
    channels = "".join(raw([q[k] for q in qs]) for k in range(3))
    channels += "        <Item>\n         <Type value=\"CachedQuaternion1\" />\n         <QuatIndex value=\"3\" />\n        </Item>\n"
    xml = f"""<?xml version="1.0" encoding="UTF-8"?>
<ClipDictionary>
 <Clips>
  <Item>
   <Hash>arm_sweep</Hash>
   <Name>pack:/arm_sweep.clip</Name>
   <Type value="Animation" />
   <Unknown30 value="0" />
   <Tags />
   <Properties />
   <AnimationHash>trevorswing_arm_sweep</AnimationHash>
   <StartTime value="0" />
   <EndTime value="{(FRAMES - 1) / 30:.7f}" />
   <Rate value="1" />
  </Item>
 </Clips>
 <Animations>
  <Item>
   <Hash>trevorswing_arm_sweep</Hash>
   <Unknown10 value="0" />
   <FrameCount value="{FRAMES}" />
   <SequenceFrameLimit value="{FRAMES}" />
   <Duration value="{(FRAMES - 1) / 30:.7f}" />
   <Unknown1C>hash_00000000</Unknown1C>
   <BoneIds>
    <Item>
     <BoneId value="{BONE}" />
     <Track value="1" />
     <Unk0 value="1" />
    </Item>
   </BoneIds>
   <Sequences>
    <Item>
     <Hash>hash_00000000</Hash>
     <FrameCount value="{FRAMES}" />
     <SequenceData>
      <Item>
       <Channels>
{channels}       </Channels>
      </Item>
     </SequenceData>
    </Item>
   </Sequences>
  </Item>
 </Animations>
</ClipDictionary>
"""
    open(sys.argv[1], "w").write(xml)


if __name__ == "__main__":
    main()
