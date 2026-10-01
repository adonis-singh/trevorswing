#!/usr/bin/env python3
"""Compact outline of a MoVE network dumped by mrftool (CodeWalker XML).

  mrf_summary.py <net.mrf.xml> [--from <node name or hash>] > outline.txt

Hashes are named from: clip names (data/gta-re/mrf/clipnames_*.txt), exe strings (data/gta-re/strings.tsv),
gta-re/mrf_names.txt (names confirmed by joaat), and otherwise the .data address of the exe's parameter id
(data/gta-re/mv_ids.txt, written from the initializer 0x19f5d90) as id@<rva>.
"""
import glob, os, sys
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(os.path.dirname(HERE), "data", "gta-re")


def joaat(s):
    h = 0
    for c in s.lower().encode("latin1", "replace"):
        h = (h + c) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


NAMES = {}
for p in glob.glob(os.path.join(DATA, "mrf", "clipnames_*.txt")):
    for l in open(p):
        NAMES.setdefault(joaat(l.strip()), l.strip())
for l in open(os.path.join(DATA, "strings.tsv"), encoding="latin1"):
    s = l.rstrip("\n").split("\t")[-1]
    if 0 < len(s) < 80:
        NAMES.setdefault(joaat(s), s)
for l in open(os.path.join(HERE, "mrf_names.txt")):
    l = l.split("#")[0].strip()
    if l:
        NAMES[joaat(l)] = l
IDS = {}
for l in open(os.path.join(DATA, "mv_ids.txt")):
    a, h = l.split()
    IDS.setdefault(int(h, 16), "id@" + a)


def nm(s):
    if not s:
        return "-"
    if s.startswith("hash_"):
        h = int(s[5:], 16)
        return NAMES.get(h) or IDS.get(h) or s[5:].lower()
    return s


def val(e, tag):
    c = e.find(tag)
    if c is None:
        return None
    if "value" in c.attrib:
        return c.attrib["value"]
    if "parameter" in c.attrib:
        return "$" + nm(c.attrib["parameter"])
    return nm(c.text) if c.text else None


COND = {"ParameterGreaterThan": ">", "ParameterGreaterOrEqual": ">=", "ParameterLessThan": "<",
        "ParameterLessOrEqual": "<="}


def cond(c):
    t = c.attrib["type"]
    if t in COND:
        return f"{nm(c.findtext('ParameterName'))} {COND[t]} {val(c, 'Value')}"
    if t in ("MoveNetworkFlag", "MoveNetworkTrigger"):
        inv = "!" if val(c, "Invert") == "True" else ""
        return f"{inv}{'flag' if t == 'MoveNetworkFlag' else 'trig'}{val(c, 'BitPosition')}"
    if t in ("TimeGreaterThan", "TimeLessThan"):
        return f"time {'>' if t == 'TimeGreaterThan' else '<'} {val(c, 'Value')}"
    if t in ("ParameterInsideRange", "ParameterOutsideRange"):
        return f"{nm(c.findtext('ParameterName'))} {'in' if 'Inside' in t else 'out'} [{val(c, 'Min')}, {val(c, 'Max')}]"
    rest = " ".join(f"{k.tag}={val(c, k.tag)}" for k in c)
    return f"{t}({rest})"


def ops(state, ind, out):
    for it in state.findall("InputParameters/Item"):
        out.append(f"{ind}  in  ${nm(it.findtext('SourceParameterName'))} -> node{val(it, 'TargetNodeIndex')}"
                   f".p{val(it, 'TargetNodeParameterId')}[{val(it, 'TargetNodeParameterExtraArg')}]")
    for it in state.findall("Operations/Item"):
        prog = []
        for o in it.findall("Operators/Item"):
            t = o.attrib["type"]
            if t == "PushParameter":
                prog.append("$" + nm(o.findtext("ParameterName")))
            elif t == "Remap":
                rs = ", ".join(f"<={val(r, 'Percent')}: {val(r, 'Min')}{float(val(r, 'Length')):+g}t"
                               for r in o.findall("Ranges/Item"))
                prog.append(f"remap[{val(o, 'Min')},{val(o, 'Max')}]{{{rs}}}")
            elif t == "Finish":
                pass
            else:
                prog.append(t + "(" + " ".join(f"{k.tag}={val(o, k.tag)}" for k in o) + ")")
        out.append(f"{ind}  op  node{val(it, 'NodeIndex')}.p{val(it, 'NodeParameterId')}[{val(it, 'NodeParameterExtraArg')}]"
                   f" = {' '.join(prog)}")
    for it in state.findall("OutputParameters/Item"):
        out.append(f"{ind}  out " + " ".join(f"{k.tag}={val(it, k.tag)}" for k in it))
    for it in state.findall("Events/Item"):
        out.append(f"{ind}  ev  node{val(it, 'NodeIndex')}.e{val(it, 'NodeEventId')} -> ${nm(it.findtext('ParameterName'))}")


SKIP = {"Name", "NodeIndex", "Children", "States", "Transitions", "InputParameters", "OutputParameters", "Events",
        "Operations", "InitialState", "StateUnk3", "Clip", "FrameFilter", "UnkFlag10", "Weight"}


def node(e, ind, out, label=""):
    t = e.attrib.get("type", e.tag)
    head = f"{ind}{label}{t} {nm(e.findtext('Name'))} #{val(e, 'NodeIndex')}"
    if t == "Clip":
        c = e.find("Clip")
        head += f" clip={c.findtext('ContainerType')}:{nm(c.findtext('ContainerName'))}/{nm(c.findtext('Name'))}"
    attrs = []
    for k in e:
        if k.tag in SKIP or k.tag.startswith("Child") or k.tag in ("InitialNode", "FallbackNode", "Node"):
            continue
        v = val(e, k.tag)
        if v not in (None, "", "-", "0", "False", "None"):
            attrs.append(f"{k.tag}={v}")
    w = val(e, "Weight")
    if w is not None:
        attrs.append(f"Weight={w}")
    out.append(head + (" " + " ".join(attrs) if attrs else ""))
    if t in ("StateMachine", "InlinedStateMachine", "State"):
        if t != "State":
            out.append(f"{ind}  initial={nm(e.find('InitialState').attrib.get('ref'))}")
        for s in e.findall("States/Item"):
            node(s, ind + "  ", out, "STATE ")
        if t == "State":
            ops(e, ind, out)
        for tr in e.findall("Transitions/Item"):
            cs = " & ".join(cond(c) for c in tr.findall("Conditions/Item")) or "always"
            out.append(f"{ind}  -> {nm(tr.find('TargetState').attrib.get('ref'))} dur={val(tr, 'Duration') or ''}"
                       f"{val(tr, 'DurationParameterName') or ''} {val(tr, 'BlendModifier')} sync={val(tr, 'SynchronizerType')}"
                       f" if {cs}")
    for k in e:
        if k.tag in ("InitialNode", "FallbackNode", "Node") or (k.tag.startswith("Child") and k.tag != "Children"):
            node(k, ind + "  ", out, (k.tag + ": ") if k.tag not in ("Node",) else "")
    for i, it in enumerate(e.findall("Children/Item")):
        w = val(it, "Weight")
        ff = val(it, "FrameFilter")
        sub = it.find("Node")
        if sub is not None:
            node(sub, ind + "  ", out, f"[{i}{' w=' + w if w else ''}{' filter=' + ff if ff and ff != '-' else ''}] ")
    return out


def main():
    root = ET.parse(sys.argv[1]).getroot()
    start = root.find("RootState")
    if "--from" in sys.argv:
        want = sys.argv[sys.argv.index("--from") + 1]
        start = next(e for e in root.iter() if e.findtext("Name") and nm(e.findtext("Name")) == want)
    for b in ("MoveNetworkFlags", "MoveNetworkTriggers"):
        print(b + ": " + ", ".join(f"{val(i, 'BitPosition')}={nm(i.findtext('Name'))}" for i in root.findall(b + "/Item")))
    print("\n".join(node(start, "", [])))


if __name__ == "__main__":
    main()
