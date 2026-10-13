#!/usr/bin/env python3
"""Extracts a hero's animation graph data from the player's MSM2 install for port/animgraph (msm2/animgraph.h).

usage: data/venv/bin/python anim/graph_data.py <peter|miles|hunter> [out]     default out: data/anim/graph/<hero>.tsag

The actor's graph (a hero, or the GTA peds' enemy) reads the ordered AnimControllerComponent.AnimSets of its installed body actor. A class
comes from the first animset in that list that has it (native28f8cb0/28f9460). A clip node's key goes through the list in order too
(0x28f87c0): each animset that has the key in its clip lookup answers it by itself (0x28f70b0), and the first that does not fail wins. A
plain clip always answers; a clip group fails when no entry matches the tags and it has no default entry, and the key then goes on to the
next animset that has it. A group's variants are keys of the group's own animset's lookup (0x28f70b0 searches the same table), which is not
always the asset the first animset of the list gives that key (fastfall_roll_tocrouch_spiderman: two assets of that name).
The runtime's additional local animset is not an installed named asset; its dynamic overrides remain separate.

File (little-endian), format "TSAG0006":
  u32 class count, per class: u32 words[20] (the animset's class record, section 0x66CA6C6F), u32 blob size,
      blob bytes (node blob from section 0x73CEE17F)
  u32 clip count, per record: u32 id, u32 kind (0 clip, 1 group, 3 no animset has the key). The id is the clip lookup key for the first
      animset of the list that is written with that key, an alias (alias_id) for a later animset's clip or group of the same key.
      clip:  u32 key, u32 animset (index in the actor's AnimSets of the first one giving the key this asset), u64 asset id, then
             u32 flags, f32 fps, f32 duration, u32 segments (built header 0x9DF23F77 words 2, 3, 4, byte 0x14),
             u32 frames (built u16 +0x22, runtime clip +0x34), u32 motion frames (motion section 0xE08AA35F
             u16 +0x44, 0 without one), u32 sync count, sync count x i8 padded to 4 bytes (the scalar read extent
             of 0x28b9760 / 0x28b9c30, including their endpoint read into the installed DAT1; flags 0x100), then
             u32 event count, per event of a payload type in EVENT_TYPES (in clip order, sorted by time):
             u32 payload type, u32 group, u16 time (clip fraction x 65535), u16 kind, u32 field count,
             field count x {u32 name hash, u32 value} (f32 bits, integer, or the crc32 of a string; the fields
             of a nested object follow depth-first under their own name hashes)
      group: u32 key, u32 animset, u32 next (the id of the key's record in the next animset of the list that has it, 0 none),
             u32 default entry (0xffff none), u32 entry count, per entry u32 tag count, tag count x
             {u32 key, u32 value} (sorted by key, value 0xfe3ea8d6 matches any), u32 variant count, variant
             count x u32 clip id, u32 flags (record +4: bit 0 uniform pick), u32 weight sum (record +6),
             variant count x u8 weight (after the keys in the entry data) padded to 4 bytes
A clip node's key resolves through the clip lookup alone (0x28dbef0 -> 0x28f87c0 -> 0x28f70b0: entry byte +4 zero a clip, else a group),
also when a class has the same name (Fall_ToDive_Slow). Written are the records a class's clip node (type 1, key at +0x2c) can reach: per
key the animsets that have it up to the first plain clip, and the groups' variants. A key no animset of the list has is written with no
payload as kind 3 (the engine gives such a clip node no clip and a 1/30 s duration, 0x28dc900): the installed classes keep clip nodes
whose clip was removed, most of them nodes the class's root no longer reaches (docs/log/claude-animdata.md). Kind 2 is not written.
  After the clip records: u32 carried count, carried count x u32 (the payload types of EVENT_TYPES and MARKER_EVENTS, sorted), then
      u32 dropped count, dropped count x {u32 payload type, u32 known}: every other payload type on the written clips. known 1: the type
      is read from the install at run time (RUN_TIME_EVENT_TYPES) or is in ASKED_NOT_CARRIED; the graph answers a query for it with no
      event. A query for a dropped type that is not known stops the host (Data::CarriesEvent): the data has such events and a reader
      would silently not get them. A type on no written clip has no events; a query for it answers none.

Clip events: section 0xDBF17DE9 {u16 group count, u16 event count, u32 table offset}; section 0x6962F7DE holds
group count u32 hashes and, when there are any, a u32 -1 (G bytes), the payload objects, and at G + table offset the
events, 16 bytes
{u32 hash, u32 group, u16 kind, u16 time, u32 payload offset / 4 from the section start}. A payload object is
{u32 0, u32 type} followed, when the event has fields, by a serialized object (msm2lib.config layout).
"""
import os
import struct
import sys
import zlib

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
    # MeleeCameraTrackJointEvent (UseNamedEntry 0x032d7e07, Name 0x6eb3beb6, ImpactLevel 0xb2dda91f): the camera hit effects' start 0x9d36c0 takes it
    # before the impact event (HostWam::hitFxStart). dev/hitfx-2: found on 7 of 98 starts (Air_To_Ground_Attack's at 0.433 s); Combo_Ender_Railing_v1 has
    # one at 0 s without a payload (docs/re/hit-effects.md section 10).
    0x9EA2EC8C,
    # AnimChestFacingOverrideEvent (ChestFacing 0xfa3f5f36: a tag value's name) and its clear: the bot hit react's kChestFacing (0x69cb80, wallstuck.h). Six of the
    # hunter's clips have the first, none the second.
    0x11506F5E,
    0x94FB37C0,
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
    0xC0E8036D,  # BotStateWallFlop's config times (+0x1d4: the time the bot comes off the wall, 0xc0e8036d, docs/re/enemy-react.md "Round twenty-nine")
    0x28053412,  # and +0x1dc (the time the contact is taken up)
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
    # The WAM picker's lock-on window (port/wam/picker.cpp LockOnEntry 0xfca200: from / to) and its attack timing request (LockOnRequest:
    # the anticipation's end).
    0xA94D2CC3,  # ComboWindowStartEvent
    0x162BE276,  # ComboWindowEndEvent
    0x841294E0,  # MeleeAnticipationEndEvent
    0xA1D4A502,  # HeroDodgeTimeScaleStartEvent (HeroDodgeManager_Start's counter recovery, 0x3256ed0(actor, type, 0))
    0xF65B1F45,  # CameraStartBlendOutEvent (the anim camera's blend out, anim_camera.h)
    0x39F3330F,  # AllowWallRunSteeringEvent (the wall run's clip range 2, wallrun.h AnimClipInfo::range)
    0x305E5717,  # HeroSetBeamModeEvent (the beam move processor 0x120bec0: kinds 0 / 1 / 2 into landTime / turnFrom / turnTo)
    # FinalizeMotionEvent: until this clip time the move goes by the clip's root motion. The wall run's clip range 1 (facing 0x1424d10 reads the graph's frame
    # motion 0x425ee0), Run's start (+0x1fc startRootEnd, the graph's root record +0x5b0), the beam move's +0x1ec and the web wings' climb.
    0x3889FB34,
    # AllowFiringEvent: Run's +0x20c (phase B 0x13053c0): the graph time from which the clip lets TM +0x688 (the RB web shot from the ground) through
    # (driver vf37 0x13054f0) and from which a start clip ends for combat.
    0x12E34FA1,
}
# Payload-less config markers (kind 0, the event table's hash is the identity, no payload object): b4549942 is in five clips, the perked Web Whip throw clips' among them,
# at 0.236861 s (dev/whip-4's +0x348, which the state reads as the clip's 0xA166AA82 event; the unperked throw clips carry that as a payload event).
MARKER_EVENTS = {0xB4549942}
# Payload types the hosts read from the installed clips at run time with their authored payloads (port/assets ClipEvents; Clips::Events adds the
# three audio types to a bound graph's events).
RUN_TIME_EVENT_TYPES = {
    0x3609711F,  # SoundEvent
    0xF786C9B6,  # FootstepEvent
    0xB3BADB74,  # DialogEvent
    0x659A8191,  # TimeScaleStartEvent
    0xDC029525,  # AnimCameraTimeScaleStartEvent
    0x298310EC,  # TimeScaleCancelEvent
    0xE2EE0DF5,  # AnimSpawnActorEvent
}
# Payload types on the heroes' or the hunter's clips that port/ or gta/plugin/src names and the file does not carry: a reader that asks the
# graph for one gets no event, as it did for every type outside EVENT_TYPES before TSAG0006. Each is a known gap, not a decision: to close
# one, check its reader against a take and move the type into EVENT_TYPES (docs/log/claude-animdata.md, round two). A type on the clips that
# is in neither set stops the host when a reader asks for it.
ASKED_NOT_CARRIED = {
    0x4A199123,  # AirTrickTransitionOverrideOneTransitionEvent (abilities_air_tricks.h kOverrideOneKey)
    0x669C4718,  # AllowWallRunTransitionEvent (launch_wall.h LeaveT)
    0xAF644BE4,  # AnimEnableGroundEvent (vault_dismount.cpp)
    0x7DCDC7DB,  # AnimLandEvent (wallcrawl/corner.cpp groundTime)
    0xAEB43C1F,  # AnimReReactEvent (hit_react_state.cpp immuneEnd)
    0x4A2D2047,  # AnimScaleDriverRateOffEvent (web_wings.cpp)
    0x7ADFBB7E,  # AnimScaleDriverRateOnEvent (web_wings.cpp)
    0x8197B7F2,  # BotImpactedEvent (botstate/wall_stuck.cpp)
    0x4584B172,  # BotThrowWeaponEvent (web_yank_generic_virtuals.cpp)
    0x557A3CA9,  # HeroAirAssistTimeScaleStartEvent (dodge_batch.cpp)
    0x85847721,  # HeroAnimSetLocalTimeScaleEvent (finisher_feel.h: not hosted)
    0xFA7A879D,  # HeroAnimWebFXFireEvent (roll.cpp fx)
    0x6845DC9D,  # HeroMeleeVibrationEvent (hit_effects.h)
    0xAE47A594,  # HeroRopeImpactEvent (webropes.cpp)
    0x2E4AFD95,  # HeroSprintJumpStartEvent (ground_jump.cpp)
    0x8CFD8F70,  # HeroTriggerIronArmsDeployEvent (fall_proc_enter.cpp)
    0x538E3489,  # HitPauseUpdateEvent (hit_pause.h)
    0x88004466,  # JumpCycleEndEvent (fall_proc.cpp)
    0x199F7629,  # SpiderSenseWarningStopEvent (spider_sense.cpp)
    0x57180D87,  # StopJumpEvent (synced_throw_run.cpp)
    0x5DD4E5A5,  # SyncedAnimPreserveMotionEvent (syncanim/participant.cpp)
    0x1B1BC0AB,  # TimeScaleDeactivatedEvent (timescale.h)
    0x4EBE743D,  # WAMPoseTagEvent (idle.cpp f128)
    0x72636819,  # WebBlanketDeactivateEvent (botstate/wall_stuck.cpp)
    0x1D48F03D,  # WebLineAttachedEvent (state_web_line_fire.h)
    0xC34CC0CC,  # WebLineFireIdleMarkerEvent (web_line_fire.cpp attachTime)
    0x91B1DF61,  # WingsuitEnableAnimVarsEvent (abilities_web_wings.h)
}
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
# Enum members of the payload objects, stored as the value's name: written as the value (data/re/enums.tsv), as the deserializer converts them.
ENUM_FIELDS = {
    # HeroSetBeamModeEvent BeamAction (enum 0x41287693): the beam move processor's kinds 0 / 1 / 2 (0x120bec0).
    0xFCD883EE: {"kFlipMirrorImmediate": 0, "kFlipMirrorNextAnimOn": 1, "kFlipMirrorNextAnimOff": 2},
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
            out.append((h, ENUM_FIELDS[h][d[q + 16:q + 16 + ln].decode("utf-8")] if h in ENUM_FIELDS else crc))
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
    """(the clip's events of the payload types in EVENT_TYPES and its markers, the payload types it has besides)."""
    if S_EVENT_HEAD not in secs:
        return [], set()
    ng, ne, toff = struct.unpack_from("<HHI", d, secs[S_EVENT_HEAD][0])
    o, z = secs[S_EVENT_DATA]
    out, dropped = [], set()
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
            dropped.add(typ)
            continue
        assert zero == 0, f"payload at {p:#x}"
        body = p + 16 <= o + z and struct.unpack_from("<I", d, p + 12)[0] == 0x03150044
        out.append((typ, group, time, kind, payload_fields(d, o, p + 8)[0] if body else []))
    return out, dropped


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
    return flags, fps, dur, d[o + 0x14], frames, motion_frames, scalars, *clip_events(d, secs)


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


def alias_id(key, animset, taken):
    """The id of a key's record in a later animset of the list: no clip lookup key of the list, no other alias."""
    a = zlib.crc32(struct.pack("<II", key, animset))
    while a == 0 or a in taken:
        a = (a + 1) & 0xFFFFFFFF
    taken.add(a)
    return a


def main():
    hero = sys.argv[1]
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(REPO, "data/anim/graph", f"{hero}.tsag")
    t = TocIndex()
    stack = [Blobs(a) for a in animsets(hero, t)]
    lookups = [bl.set.lookup for bl in stack]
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

    # 0x28f87c0: a node key's animsets in list order, up to the first plain clip (a group can fail, 0x28f70b0).
    taken = set().union(*lookups)
    clips, groups, missing = {}, {}, set()  # id -> (key, animset, asset) / (key, animset, next id, default, entries)
    clip_ids = {}  # (key, asset) -> id
    for k in sorted(keys):
        chain = []
        for si, lookup in enumerate(lookups):
            e = lookup.get(k)
            if e is not None:
                chain.append((si, e))
                if not e[1] & 0xff:
                    break
        if not chain:
            missing.add(k)
        ids = [k if i == 0 else alias_id(k, si, taken) for i, (si, _) in enumerate(chain)]
        for i, (si, e) in enumerate(chain):
            if e[1] & 0xff:
                groups[ids[i]] = (k, si, ids[i + 1] if i + 1 < len(chain) else 0, *group_record(stack[si], k, e))
            else:
                clips[ids[i]] = (k, si, e[3])
                clip_ids[k, e[3]] = ids[i]
    # A group's variants are clips of its own animset (0x28f70b0 looks the variant key up in the table it found the
    # group in). Per key the asset of the earliest animset written keeps the key as its id.
    variants = set()
    for k, si, _, _, ents in groups.values():
        for _, members, _, _, _ in ents:
            for ck in members:
                ce = lookups[si].get(ck)
                assert ce is not None and not ce[1] & 0xff, f"group {k:#x} member {ck:#x} is not a clip of its animset"
                first = next(i for i, l in enumerate(lookups) if ck in l and not l[ck][1] & 0xff and l[ck][3] == ce[3])
                variants.add((ck, first, ce[3]))
    for ck, first, asset in sorted(variants):
        if (ck, asset) not in clip_ids:
            cid = ck if ck not in clips and ck not in groups else alias_id(ck, first, taken)
            clips[cid] = (ck, first, asset)
            clip_ids[ck, asset] = cid
    headers = {cid: clip_header(t, asset) for cid, (_, _, asset) in sorted(clips.items())}

    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "wb") as f:
        f.write(b"TSAG0006")
        f.write(struct.pack("<I", len(classes)))
        for b, blob in classes.values():
            f.write(struct.pack("<20I", *b))
            f.write(struct.pack("<I", len(blob)))
            f.write(blob)
        f.write(struct.pack("<I", len(headers) + len(groups) + len(missing)))
        for cid, (flags, fps, dur, segs, frames, motion_frames, scalars, events, _) in headers.items():
            f.write(struct.pack("<IIIIQIffIIII", cid, 0, *clips[cid], flags, fps, dur, segs, frames, motion_frames, len(scalars)))
            f.write(scalars + b"\0" * (-len(scalars) % 4))
            f.write(struct.pack("<I", len(events)))
            for typ, group, time, kind, fields in events:
                f.write(struct.pack("<IIHHI", typ, group, time, kind, len(fields)))
                for name, value in fields:
                    f.write(struct.pack("<II", name, value))
        for gid, (k, si, nxt, default, ents) in groups.items():
            f.write(struct.pack("<IIIIIII", gid, 1, k, si, nxt, default, len(ents)))
            for tags, members, flags, wsum, weights in ents:
                f.write(struct.pack("<I", len(tags)))
                for tk, tv in tags:
                    f.write(struct.pack("<II", tk, tv))
                f.write(struct.pack(f"<I{len(members)}I", len(members), *(clip_ids[ck, lookups[si][ck][3]] for ck in members)))
                f.write(struct.pack("<II", flags, wsum))
                f.write(weights + b"\0" * (-len(weights) % 4))
        for k in sorted(missing):
            f.write(struct.pack("<II", k, 3))
        carried = sorted(EVENT_TYPES | MARKER_EVENTS)
        dropped = sorted(set().union(*(h[8] for h in headers.values())))
        f.write(struct.pack(f"<I{len(carried)}I", len(carried), *carried))
        f.write(struct.pack("<I", len(dropped)))
        for typ in dropped:
            f.write(struct.pack("<II", typ, typ in ASKED_NOT_CARRIED or typ in RUN_TIME_EVENT_TYPES))
    print(f"{out}: {len(classes)} classes, {len(headers)} clips ({sum(len(h[7]) for h in headers.values())} events), {len(groups)} groups "
          f"({sum(1 for g in groups.values() if g[2])} with a next animset), {len(missing)} missing, "
          f"{sum(1 for i, c in clips.items() if i != c[0]) + sum(1 for i, g in groups.items() if i != g[0])} aliases, "
          f"{len(carried)} event types carried, {len(dropped)} on the clips and not carried "
          f"({sum(1 for typ in dropped if typ in ASKED_NOT_CARRIED)} of them asked for by ported code)")


if __name__ == "__main__":
    main()
