"""Writes the references for wwise_bank_test and wwise_player_test: the hero's soundbanks (from BKHD on); per HIRC
object, one line of its fields as wwiser (~/Games/tools/wwiser) parses them (prop values are the raw u32 at wwiser's
field offset); and wwiser's TXTPs of every event.
data/venv/bin/python tests/wwise/wwiser_refs.py  ->  data/audio/wwiser/<bank>.bnk, <bank>.txt, txtp/*.txtp"""
import struct
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "assets"))
from msm2lib.core import extract_by_name  # noqa: E402

# The banks of the hero events in dev/abilities_ground (and Peter's counterparts).
BANKS = ["chr_playable_traversal_shared", "chr_playable_traversal_spiderpete", "chr_playable_traversal_spidermiles",
         "chr_playable_foley_shared", "chr_playable_vanity_cloth_spih_tactical", "chr_playable_vanity_foot_spim_classic",
         "chr_playable_vanity_foot_spip_advanced", "chr_playable_vanity_foot_spih", "chr_playable_vanity_hand_default",
         "chr_playable_design_shared", "chr_playable_finishers_shared", "wpn_gdgt_webshooter",
         "nv_switch_master_heroes"]
# The bus hierarchy; object lines only, no TXTPs.
BUS_BANKS = ["init"]
WWISER = Path.home() / "Games/tools/wwiser/wwiser.py"
OUT = ROOT / "data/audio/wwiser"


def fields(el, name):
    return [f for f in el.iter("field") if f.get("name") == name]


def val(el, name):
    return int(fields(el, name)[0].get("value"))


def child(el, name):
    return next(c for c in el if c.get("name") == name)


def props(bundle, raw):
    """'id:raw u32 hex' per prop and 'id:min:max' per range of a NodeInitialParams/ActionInitialValues element."""
    b = [c for c in bundle if c.tag == "object" and c.get("name").startswith("AkPropBundle")]
    ids = [int(f.get("value")) for f in fields(b[0], "pID")]
    vals = [struct.unpack_from("<I", raw, int(f.get("offset")))[0] for f in fields(b[0], "pValue")]
    rids = [int(f.get("value")) for f in fields(b[1], "pID")]
    rmin = [struct.unpack_from("<I", raw, int(f.get("offset")))[0] for f in fields(b[1], "min")]
    rmax = [struct.unpack_from("<I", raw, int(f.get("offset")))[0] for f in fields(b[1], "max")]
    return ("props=" + ",".join(f"{i}:{v:x}" for i, v in zip(ids, vals)) +
            " ranges=" + ",".join(f"{i}:{a:x}:{b:x}" for i, a, b in zip(rids, rmin, rmax)))


def rtpcs(el):
    out = []
    for r in (c for c in el.iter("object") if c.get("name") == "RTPC"):
        out.append(f"{val(r, 'RTPCID'):x}/{val(r, 'ParamID')}/{val(r, 'ulSize')}")
    return "rtpcs=" + ",".join(out)


def line(obj, raw):
    t, oid = val(obj, "eHircType"), int(list(obj.iter("field"))[2].get("value"))
    head = f"{t} {oid:x}"
    if t in (2, 5, 6, 7, 9):
        nb = next(o for o in obj.iter("object") if o.get("name") == "NodeBaseParams")
        groups = [g for g in obj.iter("object") if g.get("name") == "AkStateGroupChunk"]
        states = ",".join(f"{val(g, 'ulStateGroupID'):x}:{val(g, 'ulNumStates')}" for g in groups)
        children = ",".join(f"{int(f.get('value')):x}" for f in fields(obj, "ulChildID"))
        s = (f"{head} parent={val(nb, 'DirectParentID'):x} bus={val(nb, 'OverrideBusId'):x} "
             f"{props(child(nb, 'NodeInitialParams'), raw)} {rtpcs(child(nb, 'InitialRTPC'))} "
             f"states={states} children={children}")
        if t == 2:
            s += (f" source={val(obj, 'ulPluginID'):x}/{val(obj, 'StreamType')}/{val(obj, 'sourceID'):x}/"
                  f"{val(obj, 'uInMemoryMediaSize')}")
        if t == 5:
            items = zip(fields(obj, "ulPlayID"), fields(obj, "weight"))
            s += (f" ranseq={val(obj, 'eMode')}/{val(obj, 'eRandomMode')}/{val(obj, 'sLoopCount')} playlist=" +
                  ",".join(f"{int(a.get('value')):x}:{int(b.get('value'))}" for a, b in items))
        if t == 6:
            pk = [p for p in obj.iter("object") if p.get("name") == "CAkSwitchPackage"]
            s += (f" switch={val(obj, 'eGroupType')}/{val(obj, 'ulGroupID'):x}/{val(obj, 'ulDefaultSwitch'):x} packages=" +
                  ";".join(f"{val(p, 'ulSwitchID'):x}:" + ",".join(f"{int(f.get('value')):x}" for f in fields(p, "NodeID"))
                           for p in pk))
        if t == 9:
            ly = [p for p in obj.iter("object") if p.get("name") == "CAkLayer"]
            s += " layers=" + ",".join(f"{val(p, 'ulLayerID'):x}:{val(p, 'rtpcID'):x}:{val(p, 'ulNumAssoc')}" for p in ly)
        return s
    if t == 3:
        av = next(o for o in obj.iter("object") if o.get("name") == "ActionInitialValues")
        s = f"{head} type={val(obj, 'ulActionType'):x} target={val(av, 'idExt'):x} {props(av, raw)}"
        for g, st in (("ulStateGroupID", "ulTargetStateID"), ("ulSwitchGroupID", "ulSwitchStateID")):
            if fields(obj, g):
                s += f" group={val(obj, g):x} state={val(obj, st):x}"
        return s
    if t == 4:
        return f"{head} actions=" + ",".join(f"{int(f.get('value')):x}" for f in fields(obj, "ulActionID"))
    if t == 1:
        ids = [int(f.get("value")) for f in fields(obj, "pID")]
        vals = [struct.unpack_from("<I", raw, int(f.get("offset")))[0] for f in fields(obj, "pValue")]
        return f"{head} props=" + ",".join(f"{i}:{v:x}" for i, v in zip(ids, vals))
    if t == 14:
        return f"{head} curves={val(obj, 'NumCurves')} {rtpcs(obj)}"
    if t in (19, 20, 22):
        mv = next(o for o in obj.iter("object") if o.get("name") == "ModulatorInitialValues")
        return f"{head} {props(mv, raw)} {rtpcs(mv)}"
    if t in (8, 18):
        bv = next(o for o in obj.iter("object") if o.get("name") == "BusInitialValues")
        ip = child(bv, "BusInitialParams")
        b = next(c for c in ip if c.tag == "object" and c.get("name").startswith("AkPropBundle"))
        ids = [int(f.get("value")) for f in fields(b, "pID")]
        vals = [struct.unpack_from("<I", raw, int(f.get("offset")))[0] for f in fields(b, "pValue")]
        groups = [g for g in obj.iter("object") if g.get("name") == "AkStateGroupChunk"]
        fx = child(bv, "BusInitialFxParams")
        return (f"{head} parent={val(bv, 'OverrideBusId'):x} props=" + ",".join(f"{i}:{v:x}" for i, v in zip(ids, vals)) +
                f" ranges= {rtpcs(obj)} states=" +
                ",".join(f"{val(g, 'ulStateGroupID'):x}:{val(g, 'ulNumStates')}" for g in groups) +
                f" ducks={val(bv, 'ulDucks')} fx={len(fields(fx, 'fxID'))} mixer={val(fx, 'fxID_0'):x}")
    return None


OUT.mkdir(parents=True, exist_ok=True)
for bank in BANKS + BUS_BANKS:
    raw = extract_by_name(f"sound\\banks\\{bank}.soundbank")
    raw = raw[raw.find(b"BKHD"):]
    bnk = OUT / f"{bank}.bnk"
    bnk.write_bytes(raw)
    subprocess.run([sys.executable, str(WWISER), "-d", "xml", "-dn", str(OUT / bank), str(bnk)], check=True,
                   capture_output=True)
    root = ET.parse(OUT / f"{bank}.xml").getroot()
    hirc = next(o for o in root.iter("object") if o.get("name") == "HircChunk")
    lines = [s for o in child(hirc, "listLoadedItem") if (s := line(o, raw))]
    for g in (o for o in root.iter("object") if o.get("name") == "RTPCRamping"):
        raw32 = [struct.unpack_from("<I", raw, int(fields(g, n)[0].get("offset")))[0] for n in ("fValue", "fRampUp", "fRampDown")]
        lines.append(f"gp {val(g, 'RTPC_ID'):x} value={raw32[0]:x} ramp={val(g, 'rampType')}/{raw32[1]:x}/{raw32[2]:x} "
                     f"bind={val(g, 'eBindToBuiltInParam')}")
    (OUT / f"{bank}.txt").write_text("\n".join(sorted(lines)) + "\n")
    (OUT / f"{bank}.xml").unlink()
    print(bank, len(lines))
# One TXTP per event and gamesync combination over all the banks loaded together (no master volume normalisation,
# the first node's delay kept).
subprocess.run([sys.executable, str(WWISER), "-g", "-gv=0dB", "-gwd", "-go", str(OUT / "txtp"),
                *(f"{b}.bnk" for b in BANKS)], check=True, capture_output=True, cwd=OUT)
print("txtp", len(list((OUT / "txtp").glob("*.txtp"))))
