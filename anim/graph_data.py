#!/usr/bin/env python3
"""Extracts a hero's animation graph data from the player's MSM2 install for port/animgraph (msm2/animgraph.h).

usage: data/venv/bin/python anim/graph_data.py <peter|miles|hunter> [out]     default out: data/anim/graph/<hero>.tsag

The actor's graph (a hero, or the GTA peds' enemy) reads the ordered AnimControllerComponent.AnimSets of its installed body actor. A class or
clip lookup key comes from the first animset in that list that has it (native28f8cb0/28f9460).
The runtime's additional local animset is not an installed named asset; its dynamic overrides remain separate.

File (little-endian), format "TSAG0004":
  u32 class count, per class: u32 words[20] (the animset's class record, section 0x66CA6C6F), u32 blob size,
      blob bytes (node blob from section 0x73CEE17F)
  u32 clip count, per clip-lookup key referenced by a clip node: u32 key, u32 kind (0 clip, 1 group), then
      clip:  u32 flags, f32 fps, f32 duration, u32 segments (built header 0x9DF23F77 words 2, 3, 4, byte 0x14),
             u32 frames (built u16 +0x22, runtime clip +0x34), u32 motion frames (motion section 0xE08AA35F
             u16 +0x44, 0 without one), u32 sync count, sync count x i8 padded to 4 bytes (the scalar read extent
             of 0x28b9760 / 0x28b9c30, including their endpoint read into the installed DAT1; flags 0x100), then
             u32 event count, per event of a payload type in EVENT_TYPES (in clip order, sorted by time):
             u32 payload type, u32 group, u16 time (clip fraction x 65535), u16 kind, u32 field count,
             field count x {u32 name hash, u32 value} (f32 bits, integer, or the crc32 of a string; the fields
             of a nested object follow depth-first under their own name hashes)
      group: u32 default entry (0xffff none), u32 entry count, per entry u32 tag count, tag count x
             {u32 key, u32 value} (sorted by key, value 0xfe3ea8d6 matches any), u32 variant count, variant
             count x u32 clip lookup key, u32 flags (record +4: bit 0 uniform pick), u32 weight sum (record +6),
             variant count x u8 weight (after the keys in the entry data) padded to 4 bytes
Group members are written as clips too. A clip node's key resolves through the clip lookup alone (0x28dbef0 ->
0x28f87c0 -> 0x28f70b0: entry byte +4 zero a clip, else a group), also when a class has the same name (Fall_ToDive_Slow).
Every class's clip nodes (type 1, key at +0x2c) whose key the lookup lacks are written with no payload as kind 3 (the
engine gives such a clip node no clip and a 1/30 s duration, 0x28dc900). Kind 2 is not written.

Clip events: section 0xDBF17DE9 {u16 group count, u16 event count, u32 table offset}; section 0x6962F7DE holds
group count u32 hashes and, when there are any, a u32 -1 (G bytes), the payload objects, and at G + table offset the
events, 16 bytes
{u32 hash, u32 group, u16 kind, u16 time, u32 payload offset / 4 from the section start}. A payload object is
{u32 0, u32 type} followed, when the event has fields, by a serialized object (msm2lib.config layout).
"""
import os
import struct
import sys

import numpy as np

REPO = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
sys.path.insert(0, os.path.join(REPO, "assets"))
sys.path.insert(0, os.path.join(REPO, "anim"))
from animset_nodes import Blobs  # noqa: E402
from msm2lib import animclip  # noqa: E402
from msm2lib import config  # noqa: E402
from msm2lib.core import crc64_path, normalize_path, read_dat1_sections, toc  # noqa: E402


ACTORS = {
    "peter": "actors/HRM_BDY_firstHero/Hero_SpiderMan.actor",
    "miles": "actors/HRM_BDY_firstHero/Hero_MilesMorales.actor",
    # The GTA peds' MSM2 enemy (docs/log/claude-enemyreact.md): the unarmed Kraven hunter of the motorpool fights.
    "hunter": "characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor",
}

# Node byte size by type (table at 0x9efc4c0, read by AnimInstance_Init 0x28d8ef0).
NODE_SIZE = [0, 104, 56, 56, 0, 60, 80, 56, 76, 52, 44, 44, 68]


def node_types(blob, count):
    o = 0
    for _ in range(count):
        _, t = struct.unpack_from("<IB", blob, o)
        assert NODE_SIZE[t], f"node type {t} at {o:#x}"
        yield o, t
        o += NODE_SIZE[t]


class TocIndex:
    def __init__(self):
        self.t = toc()
        self.order = np.argsort(self.t.ids, kind="stable")
        self.sorted = self.t.ids[self.order]

    def extract(self, asset_id):
        j = int(np.searchsorted(self.sorted, np.uint64(asset_id)))
        assert j < len(self.sorted) and self.sorted[j] == asset_id, f"asset {asset_id:#x} not in toc"
        return self.t.extract(int(self.order[j]))


def animsets(hero, index=None):
    actor = (index or TocIndex()).extract(crc64_path(ACTORS[hero]))
    component = config.parse_actor_component(actor, "AnimControllerComponent", typed=False)
    return [normalize_path(path) for path in component["AnimSets"]]


# Payload types queried by native traversal processors and the hero transition window (0x1456490).
EVENT_TYPES = {
    0xAD5D536A,  # AllowHeroTransitionEvent, AllowedTransitions field 0x6B90827D
    0x74AFCC3F,  # LockHeroTransitionEvent
    0xCFA2C928,  # UnlockHeroTransitionEvent
    0x2D62526C,  # HandspringExitOnEvent, JumpDriverName 0x3F6B1C39 (JumpLand/RollLand subscriptions)
    0xB9C3ECE6,  # HandspringExitOffEvent, ResumeStandardJumps 0xB6DB6492
    0x1F2F2BEA,  # AllowRunTransitionEvent, native AnimMotion/RollLand run subscription (0x12c5b50)
    0xDAEC0B0D,  # AllowSpeedTransitionEvent, JumpLand's motion prologue range (+0x368, 0x12e6c60)
    0x36671470,  # AllowStopTurnEvent, JumpLand's motion prologue range and its subscription (0x12e6e50)
    0x737A70AB,  # AnimMeleeDamageEvent, HeroStateMeleeAirLocal vf39 0x1244e60 (the clip end)
    0x5C8C0EC0,  # SyncedAnimImpactEvent, vf39's clip end without a damage range
    0x34D4F71D,  # MeleeAirFallNoTargetEvent, vf39's fall time without a target
    # HeroStateMeleeSynced / HeroStateMeleeBase (port/state/melee_synced.cpp, HostMeleeSynced): vf26's ranges and the
    # clip's gravity events vf40 / vf41 take.
    0x949CD751,  # AnimDamageEvent (+0x430 without a SyncedAnimImpactEvent)
    0x581166E2,  # AnimMeleeSpeedMatchOffEvent (+0x438, the rate window's end)
    0x6552220D,  # EnableJumpToAirTargetEvent (+0x456 bit 0)
    0xD6C41CA8,  # HeroAnimParryImpactEvent (the clip start time with move bit 21)
    # The SyncedAnimManagerGame participant's ranges (0x369e430); SyncedAnimStartEvent with SyncedAnimImpactEvent is
    # the TweakSync root component's warp window on the recorded clips (Ported::GraphKickClip).
    0x89565FE0,  # SyncedAnimStartEvent
    0x0948FE0D,  # SyncedAnimStartTransEvent
    0xA469793B,  # SyncedAnimStartRotEvent
    0x3F0578AE,  # SyncedAnimConnectTransEvent
    0x6CBF87D9,  # SyncedAnimConnectRotEvent
    0xF31C709E,  # SyncedAnimReleaseEvent
    0xC5C71E93,  # SyncedAnimSetAnchorTypeEvent
    0x022988D2,  # HeroDisableGravityEvent, AllowSteppingOffLedges 0x37F6FBB5
    0x8795799C,  # HeroEnableGravityEvent
    0x3BFF28C9,  # AllowEarlyTransitionEvent
    0xA959982C,  # SwingAllowKickEvent
    0xBE47E933,  # SwingAllowFlopEvent
    0x54638A5F,  # FinalizeRotationEvent
    0x875E46A8,  # SwingTroughEvent
    0xA5E6644E,  # SwingAllowLoopEvent
    0xBEC67A6F,  # HeroSetSwingRopeHandEvent
    0x430D2232,  # StopWebLineEvent
    0xE6C77D1F,  # HeroRopeAttachEvent (RopeManager handler 0xaae010: a kind-7 rope; Dodge_Air)
    0x9FE82ED8,  # HeroRopeReleaseEvent (handler 0xaae380)
    0x4B4FC056,  # LandToFallEvent
    # Point launch (HostLaunch, 0x3257000 first-event search): ranges, then events.
    0xAFEA2DDE,
    0x4CA735F3,
    0x3425FD39,
    0xC2B52C3B,  # zip payload (+0x138, +0x164)
    0x9716C2CB,  # (+0x144)
    # The bot reaction states (the GTA peds' hunter graph, docs/re/enemy-react.md): the guest clips' gravity, motion,
    # breakout and ragdoll events.
    0x9DB015AF,  # BotDisableGravityEvent
    0xA1ECA1DA,  # BotEnableGravityEvent
    0x0FAAC5E2,  # AnimMotionStoppedEvent
    0x271FA183,  # ReactBreakoutAvailableEvent
    0x8B8BF08F,  # AnimRagdollEvent
    0x2C38E1A9,  # AirTrickTransitionOnEvent, the chainable range (port/abilities/air_tricks.cpp kTrickRangeKey)
    0x52CC806A,  # AirTrickTransitionOffEvent
    0xF5731F11,  # AirTrickSetToFallDriverEvent
    0xD7B720C7,  # HeroSetFallModeEvent (tracker::OnSetFallModeEvent)
    # Conduit triggers of the hero's audio (msm2host/hero_audio.h); SoundEvent / FootstepEvent / DialogEvent come with
    # their authored payloads from the installed clips (Clips::Events), not from here.
    0xD0D37C85,  # ConduitAnimEvent (Label: the Conduits' cloth and whoosh responses)
    0x41A52281,  # BodyContactEvent
    0x7507304A,  # HeroWebFireEvent
    0xEF6E3C2A,  # HeroRopeFiredEvent
    0xE944BDD7,  # HandplantEvent
    0x0D89B467,  # AirTrickRevolutionEvent
    0xC9305508,  # EnableSwingEvent (tracker::OnEnableSwingEvent; HostFall's entity range)
    # Wall crawl (HostWallCrawl).
    0x02AE5C33,
    0x372BBE14,
    0x4E54FA8F,
    0x07EFF416,
    0xA2DB0E32,
    # ScaledAnimToLedge (HostScaledLedge): the sync bone sample time, and the motion warp windows 0x32d1340 reads.
    0x2BB08463,
    0x7452C742,
    0x654CD1BC,
    # SprintMount (HostSprintMount): StartJumpEvent, the lead-in clip's end; HeroParkourTransitionEvent, the exit
    # clips (MoveOutroAnim / IdleOutroAnim / PerchOutroAnim) and IsJumpLand / WaitForGround.
    0xF7B9026F,
    0x91A6E23C,
    # Jump/Fall processor OnEnter 0x12db620 and driver vf39 0x12eac20 config events (port/state/fall_proc_enter.cpp,
    # fall_update.cpp), BlendInTime 0xF02C7CD5, HeroReswingEvent 0xF1342EAC, JumpToWingsuitEvent 0x793A8E68.
    0x30C3CDB8,
    0x6D366ECC,
    0x71677B99,
    0x85074850,
    0x9BAE7439,
    0xA47E6834,
    0xA47F1D9E,
    0xAE16FACE,
    0xBBDFD32D,
    0xBDCDBCE5,
    0xDE88296F,
    0xF02C7CD5,
    0xF1342EAC,
    0x793A8E68,
    # HeroStateWebYankAndThrow (the Web Whip, port/state/web_yank_*.cpp, msm2host/webwhip.cpp): the yank speed 0x96121a0b (+0x370, 0x3257000 on the yank clip), the throw's
    # release time 0xA166AA82 (+0x348), the base's speed event 0x89A49CB8 and the spin's turn time 0xCEF60B1A (0x34c).
    0x96121A0B,
    0xA166AA82,
    0x89A49CB8,
    0xCEF60B1A,
}
# Payload-less config markers (kind 0, the event table's hash is the identity, no payload object): b4549942 is in five clips, the perked Web Whip throw clips' among them,
# at 0.236861 s (dev/whip-4's +0x348, which the state reads as the clip's 0xA166AA82 event; the unperked throw clips carry that as a payload event).
MARKER_EVENTS = {0xB4549942}
S_EVENT_HEAD, S_EVENT_DATA = 0xDBF17DE9, 0x6962F7DE
# Float members of the payload objects: the deserializer converts integer values to the member type.
FLOAT_FIELDS = {
    0x6BB904B2,  # SwingTroughEvent MaxRiseAngle (+0x138)
    0xE57D12EA,  # SwingTroughEvent StartRiseTime (+0x13c)
    0x4BBD2AF8,  # HeroRopeAttachEvent AutoReleaseTime (+0x154; aggro_groupattack_grabfail_slam stores 2)
    0x5E33418D,  # StartWebLineEvent WebLineLocationOffset X (loc +0x50)
    0x2934711B,  # its Y (+0x54)
    0xB03D20A1,  # its Z (+0x58; three clips store the integer -1)
}
# Native HeroTransition flags: names at .data 0x9ac67d0, values at 0x9ac67b0. The asset stores a string array.
TRANSITION_FLAGS = {
    "kDefensive": 0x01, "kOffensive": 0x02, "kMove": 0x04, "kFall": 0x08,
    "kActiveFinisher": 0x10, "kSlottedAbilities": 0x20, "kParry": 0x40,
}


def payload_fields(d, base, p):
    """([(name hash, u32 value)], end) of the serialized object at p (msm2lib.config layout: scalars, strings and
    nested objects, whose fields follow depth-first under their own name hashes)."""
    zero, marker, n, dlen = struct.unpack_from("<IIII", d, p)
    assert zero == 0 and marker == 0x03150044, f"payload at {p:#x}"
    heads = [struct.unpack_from("<IHBB", d, p + 16 + 8 * i) for i in range(n)]
    q = p + 16 + 12 * n
    if n:
        q += -(q - base) % 4
    out = []
    for h, flags, _, nt in heads:
        if flags & 1 and h == 0x6B90827D:
            mask, count = 0, flags >> 4
            assert not count or nt == config.T_STRING, "AllowedTransitions must contain enum names"
            if not count:
                q += 1
            for _ in range(count):
                ln, = struct.unpack_from("<I", d, q)
                name = d[q + 16:q + 16 + ln].decode("utf-8")
                mask |= TRANSITION_FLAGS[name]
                q += 16 + ln + 1
                q += -(ln + 1) % 4
            out.append((h, mask))
            continue
        assert not flags & 1, f"array field {h:#x}"
        if nt == config.T_STRING:
            ln, crc = struct.unpack_from("<II", d, q)
            out.append((h, crc))
            q += 16 + ln + 1
            q += -(ln + 1) % 4
        elif nt == config.T_OBJECT:
            inner, q = payload_fields(d, base, q)
            out += inner
        else:
            fmt = config.SCALARS[nt]
            assert struct.calcsize(fmt) <= 4, f"field {h:#x} type {nt:#x}"
            v = struct.unpack_from(fmt, d, q)[0]
            f = nt == config.T_FLOAT or h in FLOAT_FIELDS
            out.append((h, struct.unpack("<I", struct.pack("<f", float(v)))[0] if f else int(v) & 0xFFFFFFFF))
            q += struct.calcsize(fmt)
    assert q <= p + 16 + dlen, f"payload at {p:#x} overruns"
    return out, p + 16 + dlen


def clip_events(d, secs):
    if S_EVENT_HEAD not in secs:
        return []
    ng, ne, toff = struct.unpack_from("<HHI", d, secs[S_EVENT_HEAD][0])
    o, z = secs[S_EVENT_DATA]
    out = []
    for i in range(ne):
        # {u32 hash, u32 group, u16 kind, u16 time, u16 payload offset / 4, u16 x}: the exe reads the offset as a u16 (0x2938e10); x is 0x50 on the
        # TimeScale events. Reading +12 as a u32 put x in the high half and dropped every record with x != 0 as "outside the section".
        h, group, kind, time, pl, _x = struct.unpack_from("<IIHHHH", d, o + (4 * ng + 4 if ng else 0) + toff + 16 * i)
        p = o + pl * 4
        if p + 8 > o + z:
            if h in MARKER_EVENTS and kind == 0:  # a payload-less config marker (kind 0): its table hash is its identity
                out.append((h, group, time, kind, []))
            continue
        zero, typ = struct.unpack_from("<II", d, p)
        if typ not in EVENT_TYPES:
            continue
        assert zero == 0, f"payload at {p:#x}"
        body = p + 16 <= o + z and struct.unpack_from("<I", d, p + 12)[0] == 0x03150044
        out.append((typ, group, time, kind, payload_fields(d, o, p + 8)[0] if body else []))
    return out


def clip_header(t, asset_id):
    asset = t.extract(asset_id)
    _, _, pairs, extra = struct.unpack_from("<IBBH", asset, 0)
    body = asset[8 + pairs * 8 + extra:]
    d = body[:struct.unpack_from("<I", body, 8)[0]]
    _, secs = read_dat1_sections(d)
    o, _ = secs[animclip.S_BUILT]
    flags, fps, dur = struct.unpack_from("<Iff", d, o + 8)
    frames, = struct.unpack_from("<H", d, o + 0x22)
    motion_frames, scalars = 0, b""
    if animclip.S_MOTION in secs:
        mo = secs[animclip.S_MOTION][0]
        packing, tflags, records = struct.unpack_from("<BBH", d, mo)
        motion_frames, = struct.unpack_from("<H", d, mo + 0x44)
        if flags & 0x100:
            assert tflags & 1, "sync flag without a scalar channel"
            stride, at = (32, 0x14) if packing else (16, 0xF)
            start = mo + 0x7C + struct.unpack_from("<i", d, mo + 0x3C)[0]
            # 28b9d7f starts at motionFrames when phase==1; 28b88a8 reads frame+1 on loop clips.
            # These reads can cross the declared motion section into real DAT1 padding/sections.
            count = max(records, motion_frames + 1, frames + bool(flags & 0x20))
            assert 0 <= start and start + (count - 1) * stride + at < len(d), "sync read outside installed DAT1"
            scalars = bytes(d[start + i * stride + at] for i in range(count))
    return flags, fps, dur, d[o + 0x14], frames, motion_frames, scalars, clip_events(d, secs)


def group_record(bl, k, e):
    """(default entry, [(tags, variant keys, flags, weight sum, weights)]) of clip group key k from its animset.
    Entry records (16 bytes, loaded by 0x28f5880): u32 data offset, u8 flags, u8 tag count, u16 weight sum, u8
    variant count; the data: tag pairs, a {-1, -1} terminator, the variant keys, one weight byte per variant."""
    base = bl.secs[0x9FD19C20][0] + e[2]
    _, secs = read_dat1_sections(bl.d[base:])
    ro, rz = secs[0x5025990D]
    default, = struct.unpack_from("<H", bl.d, base + ro + 8)
    ents = []
    if 0x51A11F85 not in secs:
        assert rz == 16, f"group {k:#x}: records without an entry section"
        return default, ents
    eo, _ = secs[0x51A11F85]
    for r in range(ro + 16, ro + rz, 16):
        off, flags, n, wsum, nv = struct.unpack_from("<IBBHB", bl.d, base + r)
        words = struct.unpack_from(f"<{2 * n + 2 + nv}I", bl.d, base + eo + off)
        assert words[2 * n] == 0xffffffff and words[2 * n + 1] == 0xffffffff
        w = base + eo + off + 4 * len(words)
        ents.append(([(words[2 * i], words[2 * i + 1]) for i in range(n)], words[2 * n + 2:], flags, wsum,
                     bytes(bl.d[w:w + nv])))
    return default, ents


def main():
    hero = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "data/anim/graph", f"{hero}.tsag")
    t = TocIndex()
    stack = [Blobs(a) for a in animsets(hero, t)]
    classes = {}
    keys = set()
    for bl in stack:
        for name, (b, _) in bl.by_name.items():
            if b[0] in classes:
                continue
            _, blob = bl.blob(name)
            classes[b[0]] = (b, blob)
            for o, typ in node_types(blob, b[5]):
                if typ == 1:
                    keys.add(struct.unpack_from("<I", blob, o + 0x2c)[0])

    def lookup(k):
        for bl in stack:
            e = bl.set.lookup.get(k)
            if e is not None:
                return bl, e
        return None, None

    clips, groups, missing = {}, {}, set()
    for k in sorted(keys):
        bl, e = lookup(k)
        if e is None:
            missing.add(k)
        elif e[1] != 1:
            clips[k] = e[3]
        else:
            groups[k] = group_record(bl, k, e)
            for _, variants, _, _, _ in groups[k][1]:
                for ck in variants:
                    _, ce = lookup(ck)
                    assert ce[1] != 1, f"group {k:#x} member {ck:#x} is not a clip"
                    clips[ck] = ce[3]
    headers = {k: clip_header(t, aid) for k, aid in sorted(clips.items())}

    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSAG0004")
        f.write(struct.pack("<I", len(classes)))
        for b, blob in classes.values():
            f.write(struct.pack("<20I", *b))
            f.write(struct.pack("<I", len(blob)))
            f.write(blob)
        f.write(struct.pack("<I", len(headers) + len(groups) + len(missing)))
        for k, (flags, fps, dur, segs, frames, motion_frames, scalars, events) in headers.items():
            f.write(struct.pack("<IIIffIIII", k, 0, flags, fps, dur, segs, frames, motion_frames, len(scalars)))
            f.write(scalars + b"\0" * (-len(scalars) % 4))
            f.write(struct.pack("<I", len(events)))
            for typ, group, time, kind, fields in events:
                f.write(struct.pack("<IIHHI", typ, group, time, kind, len(fields)))
                for name, value in fields:
                    f.write(struct.pack("<II", name, value))
        for k, (default, ents) in groups.items():
            f.write(struct.pack("<IIII", k, 1, default, len(ents)))
            for tags, variants, flags, wsum, weights in ents:
                f.write(struct.pack("<I", len(tags)))
                for tk, tv in tags:
                    f.write(struct.pack("<II", tk, tv))
                f.write(struct.pack(f"<I{len(variants)}I", len(variants), *variants))
                f.write(struct.pack("<II", flags, wsum))
                f.write(weights + b"\0" * (-len(weights) % 4))
        for k in sorted(missing):
            f.write(struct.pack("<II", k, 3))
    print(f"{out}: {len(classes)} classes, {len(headers)} clips ({sum(len(h[7]) for h in headers.values())} events), {len(groups)} groups, {len(missing)} missing")


if __name__ == "__main__":
    main()
