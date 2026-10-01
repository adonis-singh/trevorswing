#!/usr/bin/env python3
"""Writes gta-re/hook/specs/audio.spec for tse_ambient_replay (engine/tests/ambient_replay.cpp): the ambient entity
update 0x1df37d0 (sampled) with the translation's global regions and the heap it reads before, and its results after,
plus one hook per function the translation leaves to the AmbientHost (engine/src/ambient/ambient_audio.cpp), limited
to the call sites in the translated functions. The call sites and their return addresses come from the per-instruction
comments of engine/src/ambient/lifted/1df37d0.inc; the region list from ambient_audio.cpp.

  python3 engine/tools/ambient/audio_spec.py [sample (30)]
"""
import collections
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
INC = REPO / "engine/src/ambient/lifted/1df37d0.inc"
SRC = REPO / "engine/src/ambient/ambient_audio.cpp"
HDR = REPO / "engine/include/tse/ambient_audio.h"
OUT = REPO / "gta-re/hook/specs/audio.spec"
ENTITY = 0x49deea0
ZONES, SHORES = 16, 8

# host function -> (hook name, rva, dumps); the sound vtables' vf 1 (SetVariable) is 0x1fac5c0
HOOKS = {
    "hostObject": ("amb_object", 0xa97770, ["pre regs", "post regs"]),
    "hostSceneObject": ("amb_object", 0xa97770, ["pre regs", "post regs"]),
    "hostVariable": ("amb_variable", 0xa9a080, ["pre regs", "post regs"]),
    "hostCategory": ("amb_category", 0xa821c0, ["pre regs", "post regs"]),
    "hostCreateSound": ("amb_create", 0x20e8370, ["pre regs", "pre init r9 0xb0", "post ref @r8 8"]),
    "hostCreateSoundRef": ("amb_create_ref", 0x20e8210, ["pre regs", "pre init r9 0xb0", "post ref @r8 8"]),
    "hostCreateSoundDeferred": ("amb_create_deferred", 0x20e84f0, ["pre regs", "pre init r8 0xb0", "post regs"]),
    "hostPrepare": ("amb_prepare", 0x1fab840, ["pre regs"]),
    "hostSoundParameter": ("amb_sound_param", 0x1fac280, ["pre regs", "post regs"]),
    "hostSoundVariable": ("amb_sound_var", 0x1faa530, ["pre regs", "post regs", "post out @r8 4"]),
    "hostSoundSetVariable": ("amb_set_var", 0x1fac5c0, ["pre regs"]),
    "hostSoundPrepare": ("amb_sound_prepare", 0x1fabea0, ["pre regs", "post regs"]),
    "hostSoundHasStream": ("amb_has_stream", 0xa99780, ["pre regs", "post flag @r8+8 1"]),
    "hostSlotsFree": ("amb_slots_free", 0x9958a0, ["post regs"]),
    "hostSlotAllocate": ("amb_slot_alloc", 0x975b20, ["pre regs", "post regs"]),
    "hostSlot": ("amb_slot", 0x975f00, ["pre regs", "post regs"]),
    "hostSlotReference": ("amb_slot_ref", 0x975ec0, ["pre regs"]),
    "hostSlotRelease": ("amb_slot_release", 0x975f20, ["pre regs"]),
    "hostSlotLoad": ("amb_slot_load", 0xa583d0, ["pre regs"]),
    "hostSlotLoadState": ("amb_slot_state", 0xa58340, ["pre regs", "post regs"]),
    "hostStreamSlotAllocate": ("amb_stream_slot", 0x980390, ["pre regs", "pre params rcx 0x20", "post regs"]),
    "hostBankLoaded": ("amb_bank_loaded", 0x98ff00, ["pre regs", "post regs"]),
    "hostBankRelease": ("amb_bank_release", 0x98eba0, ["pre regs"]),
    "hostBankRequest": ("amb_bank_request", 0x9ca790, ["pre regs", "post regs"]),
    "hostBankRequestLoaded": ("amb_bank_req_loaded", 0x9c9c10, ["pre regs", "post regs"]),
    "hostBankRequestRelease": ("amb_bank_req_release", 0x9caf00, ["pre regs"]),
    "hostBankLoadsBusy": ("amb_bank_busy", 0xa271f0, ["post regs"]),
    "hostBankLoad": ("amb_bank_load", 0xa27260, ["pre regs", "post regs"]),
    "hostEnvironmentGroup": ("amb_env_group", 0x1da2f30, ["post regs"]),
    "hostEnvironmentGroupInterior": ("amb_env_interior", 0x1dd1bc0, ["pre regs"]),
    "hostEnvironmentGroupUpdate": ("amb_env_update", 0x1e250a0, ["pre regs", "post group @rcx 0x130"]),
    "hostSceneStart": ("amb_scene_start", 0x1dcca20, ["pre regs", "post regs", "post out @r8 8"]),
    "hostSceneStop": ("amb_scene_stop", 0x1dc6140, ["pre regs"]),
    "hostSceneSetVariable": ("amb_scene_var", 0x1dc7380, ["pre regs"]),
    "hostZoneListAdd": ("amb_zone_add", 0xa20c10, ["pre regs", "pre pos rdx 0x10"]),
    "hostZoneListRemove": ("amb_zone_remove", 0xa20cb0, ["pre regs"]),
    "hostGroundHeight": ("amb_ground", 0xc86240, ["pre regs", "post regs"]),
    "hostWaterHeight": ("amb_water", 0xb0c0c0, ["pre regs", "pre pos rcx 0x10", "post regs", "post height @rdx 4"]),
    "hostSpeechVariations": ("amb_speech_vars", 0x1fad1c0, ["pre regs", "post out @r8 4"]),
    "hostSpeechRequest": ("amb_speech_request", 0x9a3f50, ["pre regs", "post regs"]),
    "hostSpeechStop": ("amb_speech_stop", 0x9a4050, ["pre regs"]),
    "hostAlloc": ("amb_alloc", 0x18b0, ["pre regs", "post regs"]),
    "hostFree": ("amb_free", 0x18d0, ["pre regs"]),
}
# hostAlloc's second target, 0x18a0 (size, 16)
EXTRA = {0x18a0: ("amb_alloc16", ["pre regs", "post regs"])}
# the call the translation drops that writes game memory: the environment group init
DROPPED = {0xa917e0: ("amb_env_init", ["pre regs", "post group @rcx 0x130"])}

COMMENT = re.compile(r"^\s*// ([0-9a-f]+): (.*)$")
HOST = re.compile(r"\b(host[A-Z]\w*)\(")
FUNC = re.compile(r"^static void f([0-9a-f]+)\(Cpu& c\) \{")


def parse():
    lines = INC.read_text().split("\n")
    func_of, func, comments = {}, None, []
    for i, l in enumerate(lines):
        m = FUNC.match(l)
        if m:
            func = int(m.group(1), 16)
        m = COMMENT.match(l)
        if m:
            comments.append((i, int(m.group(1), 16), m.group(2)))
            func_of[int(m.group(1), 16)] = func
    index = {i: k for k, (i, _, _) in enumerate(comments)}
    line_comment = []  # per line, the index of the last comment at or before it
    k = -1
    for i in range(len(lines)):
        if i in index:
            k = index[i]
        line_comment.append(k)
    return lines, comments, line_comment, func_of


def main():
    sample = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    lines, comments, line_comment, func_of = parse()

    def next_addr(k):
        return comments[k + 1][1]

    calls_to = collections.defaultdict(list)  # target rva -> return addresses of direct calls in the translation
    for k, (_, a, ins) in enumerate(comments):
        m = re.match(r"call 0x14([0-9a-f]{7})$", ins)
        if m:
            calls_to[int(m.group(1), 16)].append(next_addr(k))

    def returns_of(func):
        rets = calls_to.get(func)
        if not rets:
            sys.exit(f"audio_spec: no direct call to 0x{func:x} in the translation (tail jump to a cut from it)")
        return rets

    rets = collections.defaultdict(set)  # hook rva -> return addresses
    names = {}
    for i, l in enumerate(lines):
        if l.lstrip().startswith("//"):
            continue
        m = HOST.search(l)
        if not m:
            continue
        host = m.group(1)
        if host not in HOOKS:
            sys.exit(f"audio_spec: {host} has no hook")
        k = line_comment[i]
        _, a, ins = comments[k]
        name, rva, _ = HOOKS[host]
        if host == "hostAlloc" and ins.endswith("0x1400018a0"):
            name, rva = EXTRA[0x18a0][0], 0x18a0
        names[rva] = name
        if ins.startswith("call"):
            rets[rva].add(next_addr(k))
        elif ins.startswith("jmp"):
            rets[rva].update(returns_of(func_of[a]))
        else:
            sys.exit(f"audio_spec: {host} at {a:x} after '{ins}'")
    for rva, (name, _) in DROPPED.items():
        names[rva] = name
        rets[rva].update(calls_to[rva])

    src = SRC.read_text()
    regions = re.findall(r"\{0x([0-9a-f]+), offsetof\(AmbientGlobals, (\w+)\)", src)
    sizes = dict(re.findall(r"uint8_t (\w+)\[(0x[0-9a-f]+)\];", HDR.read_text()))

    out = ["# Generated by engine/tools/ambient/audio_spec.py from the translation of the ambient entity update",
           "# (engine/src/ambient/lifted/1df37d0.inc, owner engine-ambient, docs/re-gta/audio.md); replay",
           "# engine/tests/ambient_replay.cpp. Every hook but amb_update records only calls from the translated",
           "# functions' call sites; the replay takes those between a sampled amb_update's pre and post on its thread.",
           f"hook amb_update {0x1df37d0:x}",
           f"  sample {sample}",
           "  pre regs"]
    for rva, label in regions:
        out.append(f"  pre {label} img+0x{rva} {sizes[label]}")
    out += [f"  graph heap img+0x{ENTITY:x} 0x7760 2 600",
            "  graph player img+0x434a958 8 3 24",
            "  graph settings img+0x4f1c920 8 2 64",
            "  graph field img+0x3d73c30 8 2 64",
            "  post regs"]
    for rva, label in regions:
        out.append(f"  post {label} img+0x{rva} {sizes[label]}")
    for z in range(ZONES):
        out.append(f"  post zone{z} [[@rcx+0x4550]+0x{8 * z:x}] 0x1a0")
        out.append(f"  post zone{z}_slots [[[@rcx+0x4550]+0x{8 * z:x}]+0x160] 0x500")
    for s in range(SHORES):
        out.append(f"  post shore{s} [[@rcx+0x4570]+0x{8 * s:x}] 0x60")
    hooks = {rva: (names[rva], dumps) for _, (_, rva, dumps) in HOOKS.items() if rva in names}
    hooks.update({rva: (names[rva], d) for rva, (_, d) in EXTRA.items() if rva in names})
    hooks.update({rva: (names[rva], d) for rva, (_, d) in DROPPED.items()})
    for rva in sorted(hooks):
        name, dumps = hooks[rva]
        out.append(f"hook {name} {rva:x}")
        out += [f"  {d}" for d in dumps]
        r = sorted(rets[rva])
        for j in range(0, len(r), 8):
            out.append("  callers " + " ".join(f"{x:x}-{x + 1:x}" for x in r[j:j + 8]))
    OUT.write_text("\n".join(out) + "\n")
    print(f"{OUT.relative_to(REPO)}: {len(hooks) + 1} hooks, {sum(len(v) for v in rets.values())} call sites")


if __name__ == "__main__":
    main()
