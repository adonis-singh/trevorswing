#!/usr/bin/env python3
"""MoVE network (CodeWalker XML from `mrftool dump`) -> line format read by gta::mv::Network (port-gta/src/mv_network.cpp).

  mrf_export.py <net.mrf.xml> <out.mvn>

Nodes are numbered in pre-order (gid); all `node` records come first. Hashes are 8 hex digits; names given as strings in the XML are joaat'ed.
Values: a float literal, `$<hash>` for a parameter, `-` for none. Assets (clip, filter, expression): `-`,
`<dict hash>:<name hash>` or `$<hash>`. Records (one per line):
  flag <bit> <hash>                    trigger <bit> <hash>                root <gid>
  node <gid> <type> <name> <nodeindex> <owner state gid or -1>
  child <gid> <slot> <child gid>       slot: c (Child/InitialNode), c0, c1, fb (FallbackNode)
  nchild <gid> <child gid> <weight> <filter>                              BlendN children in order
  state <sm gid> <state gid>           initial <sm gid> <state gid>
  entry|exit <state gid> <hash>
  trans <from gid> <to gid> <duration> <duration param|-> <modifier> <sync> <tagflags> <filter> <detach>
  cond <type> ...                      belongs to the last trans: flag|trigger <bit> <invert>,
                                       gt|ge|lt|le <param> <value>, inside|outside <param> <min> <max>,
                                       timegt|timelt <value>, event|boolexists|booleq <param> <0|1>
  pair <gid> <weight> <filter> <sync> <tagflags> <infl0> <infl1> <mergeblend> <immutable>   Blend/AddSubtract/Merge;
                                       immutable: bit i = child i is not moved by the synchronizer (flags >> 7 & 3)
  blendn <gid> <filter> <sync> <tagflags> <zerodest>
  filter <gid> <filter>
  clip <gid> <container type> <container> <clip> <phase> <rate> <delta> <looped> <flag10>
  expr <gid> <expression> <weight>     subnet <gid> <param hash>
  input <state gid> <param> <node gid> <param id> <extra>
  output <state gid> <param> <node gid> <param id> <extra>
  event <state gid> <node gid> <event id> <param>
  op <state gid> <node gid> <param id> <extra> <program>   program tokens: push <hash> | lit <v> | add | mul |
                                       remap <min> <max> <n> (<percent> <min> <length>)*n ; Finish is dropped
Frame (a pose parameter), Pose (the ped's current pose) and Identity (the bind pose) have their node record only;
Capture (writes its child's pose to a frame parameter) and Extrapolate (ragdoll pose damping) their child record.
"""
import sys
import xml.etree.ElementTree as ET

NODE_TAGS = ("InitialNode", "FallbackNode", "Child", "Child0", "Child1")
SLOT = {"InitialNode": "c", "Child": "c", "Child0": "c0", "Child1": "c1", "FallbackNode": "fb"}
COND = {"MoveNetworkFlag": "flag", "MoveNetworkTrigger": "trigger", "ParameterGreaterThan": "gt",
        "ParameterGreaterOrEqual": "ge", "ParameterLessThan": "lt", "ParameterLessOrEqual": "le",
        "ParameterInsideRange": "inside", "ParameterOutsideRange": "outside", "TimeGreaterThan": "timegt",
        "TimeLessThan": "timelt", "EventOccurred": "event", "BoolParameterExists": "boolexists",
        "BoolParameterEquals": "booleq"}
STATES = ("State", "StateMachine", "InlinedStateMachine")


def joaat(s):
    h = 0
    for c in s.lower().encode("latin1"):
        h = (h + c) & 0xffffffff
        h = (h + (h << 10)) & 0xffffffff
        h ^= h >> 6
    h = (h + (h << 3)) & 0xffffffff
    h ^= h >> 11
    return (h + (h << 15)) & 0xffffffff


def hsh(s):
    assert s, "empty name"
    return f"{int(s[5:], 16) if s.startswith('hash_') else joaat(s):08x}"


def name(e, tag="Name"):
    t = e.findtext(tag)
    return hsh(t) if t else "-"


def param(e, tag):
    """A parameter name; CodeWalker writes hash 0 as empty (onfootaiming.mrf state 166 inputs)."""
    t = e.findtext(tag)
    return hsh(t) if t else "00000000"


def ival(e, tag):
    return int(e.find(tag).attrib["value"])


def fval(e, tag):
    """Parameterized float or bool: literal, $param or - (absent)."""
    c = e.find(tag)
    if c is None or not c.attrib:
        return "-"
    if "parameter" in c.attrib:
        return "$" + (hsh(c.attrib["parameter"]) if c.attrib["parameter"] else "00000000")  # hash 0, as in param()
    v = c.attrib["value"]
    return {"True": "1", "False": "0"}[v] if v in ("True", "False") else repr(float(v))


def asset(e, tag):
    c = e.find(tag)
    if c is None or (not len(c) and not c.attrib):
        return "-"
    if "parameter" in c.attrib:
        return "$" + hsh(c.attrib["parameter"])
    return f"{hsh(c.findtext('DictionaryName') or c.findtext('ContainerName'))}:{hsh(c.findtext('Name'))}"


def ref(e, tag):
    return e.find(tag).attrib["ref"]


class Export:
    def __init__(self, root):
        self.out = []
        self.gid = {}
        self.order = []
        self.number(root.find("RootState"))
        for b, kind in (("MoveNetworkFlags", "flag"), ("MoveNetworkTriggers", "trigger")):
            for it in root.findall(b + "/Item"):
                self.out.append(f"{kind} {ival(it, 'BitPosition')} {name(it)}")
        self.out.append(f"root {self.gid[id(root.find('RootState'))]}")
        self.owner = {}
        self.ctx = {}
        self.state_ctx(root.find("RootState"))
        for e in self.order:
            own = self.owner.get(id(e))
            self.out.append(f"node {self.gid[id(e)]} {e.attrib['type']} {name(e)} {ival(e, 'NodeIndex')} "
                            f"{self.gid[id(own)] if own is not None else -1}")
        for e in self.order:
            self.emit(e)

    def subnodes(self, e):
        """Direct child nodes in pre-order: (slot, node) for slots, ('n', item) for BlendN children, states."""
        for k in e:
            if k.tag in NODE_TAGS and "type" in k.attrib:
                yield SLOT[k.tag], k
            elif k.tag == "Children":
                for it in k.findall("Item"):
                    yield "n", it
            elif k.tag == "States":
                for it in k.findall("Item"):
                    yield "s", it

    def number(self, e):
        self.gid[id(e)] = len(self.order)
        self.order.append(e)
        for slot, k in self.subnodes(e):
            self.number(k.find("Node") if slot == "n" else k)

    def assign_owners(self, state):
        """Nodes whose NodeIndex numbers belong to `state` (a State node): its InitialNode subtree, stopping at
        nested states, entering FallbackNodes. Tail nodes are not indexed."""
        idx = {}

        def walk(n):
            if n.attrib["type"] != "Tail":
                i = ival(n, "NodeIndex")
                assert i not in idx, (state.findtext("Name"), i)
                idx[i] = n
                self.owner[id(n)] = state
            if n.attrib["type"] in ("StateMachine", "InlinedStateMachine"):
                for slot, k in self.subnodes(n):
                    if slot == "fb":
                        walk(k)
                    elif slot == "s":
                        self.state_ctx(k)
                return
            for slot, k in self.subnodes(n):
                walk(k.find("Node") if slot == "n" else k)

        walk(state.find("InitialNode"))
        self.ctx[id(state)] = idx

    def state_ctx(self, s):
        if s.attrib["type"] == "State":
            self.assign_owners(s)
        else:  # a state machine used directly as a state of another state machine
            for slot, k in self.subnodes(s):
                if slot == "fb":
                    raise AssertionError("fallback in nested state machine")
                if slot == "s":
                    self.state_ctx(k)

    def node_in(self, state, i):
        return self.gid[id(self.ctx[id(state)][i])]

    def emit(self, e):
        g = self.gid[id(e)]
        t = e.attrib["type"]
        o = self.out
        for slot, k in self.subnodes(e):
            if slot == "n":
                o.append(f"nchild {g} {self.gid[id(k.find('Node'))]} {fval(k, 'Weight')} {asset(k, 'FrameFilter')}")
            elif slot != "s":
                o.append(f"child {g} {slot} {self.gid[id(k)]}")
        if t in STATES:
            for tag in ("EntryParameterName", "ExitParameterName"):
                if e.findtext(tag):
                    o.append(f"{tag[:-13].lower()} {g} {name(e, tag)}")
        if t in ("StateMachine", "InlinedStateMachine"):
            states = {it.findtext("Name"): it for it in e.findall("States/Item")}
            for it in e.findall("States/Item"):
                o.append(f"state {g} {self.gid[id(it)]}")
            o.append(f"initial {g} {self.gid[id(states[ref(e, 'InitialState')])]}")
            for it in e.findall("States/Item"):
                for tr in it.findall("Transitions/Item"):
                    sync = tr.findtext("SynchronizerType")
                    to = states.get(ref(tr, "TargetState"))
                    if to is None:  # onfoothuman 76d78558 -> 1836c818 targets a state of a sibling tree
                        to, = (x for x in self.order if x.attrib["type"] in STATES and x.findtext("Name") == ref(tr, "TargetState"))
                    o.append(f"trans {self.gid[id(it)]} {self.gid[id(to)]} "
                             f"{fval(tr, 'Duration')} {name(tr, 'DurationParameterName')} {tr.findtext('BlendModifier')} "
                             f"{sync} {self.tagflags(tr)} {asset(tr, 'FrameFilter')} "
                             f"{int(tr.find('UnkFlag2_DetachUpdateObservers').attrib['value'] == 'True')}")
                    assert tr.find("UnkFlag18").attrib["value"] == "True" and tr.find("UnkFlag19").attrib["value"] == "False"
                    assert not tr.findtext("ProgressParameterName")
                    for c in tr.findall("Conditions/Item"):
                        o.append("cond " + self.cond(c))
        if t == "State":
            self.state_records(e, g)
        if t in ("Blend", "AddSubtract", "Merge"):
            w = fval(e, "Weight") if t != "Merge" else "-"
            mb = e.find("MergeBlend")
            assert e.find("UnkFlag6").attrib["value"] == "False"
            o.append(f"pair {g} {w} {asset(e, 'FrameFilter')} {e.findtext('SynchronizerType')} {self.tagflags(e)} "
                     f"{e.findtext('Child0InfluenceOverride')} {e.findtext('Child1InfluenceOverride')} "
                     f"{int(mb is not None and mb.attrib['value'] == 'True')} {ival(e, 'UnkFlag7')}")
        elif t == "BlendN":
            o.append(f"blendn {g} {asset(e, 'FrameFilter')} {e.findtext('SynchronizerType')} {self.tagflags(e)} "
                     f"{int(e.find('ZeroDestination').attrib['value'] == 'True')}")
        elif t == "Filter":
            o.append(f"filter {g} {asset(e, 'FrameFilter')}")
        elif t == "Clip":
            c = e.find("Clip")
            o.append(f"clip {g} {c.findtext('ContainerType')} {asset(e, 'Clip')} {fval(e, 'Phase')} {fval(e, 'Rate')} "
                     f"{fval(e, 'Delta')} {fval(e, 'Looped')} {ival(e, 'UnkFlag10')}")
        elif t == "Expression":
            assert not len(e.find("Variables"))
            o.append(f"expr {g} {asset(e, 'Expression')} {fval(e, 'Weight')}")
        elif t == "SubNetwork":
            o.append(f"subnet {g} {name(e, 'SubNetworkParameterName')}")
        else:
            assert t in STATES + ("Tail", "Invalid", "Frame", "Pose", "Identity", "Capture", "Extrapolate"), t

    @staticmethod
    def tagflags(e):
        f = e.findtext("SynchronizerTagFlags") or ""
        return sum({"LeftFootHeel": 0x20, "RightFootHeel": 0x40}[x.strip()] for x in f.split(",") if x.strip())

    @staticmethod
    def cond(c):
        k = COND[c.attrib["type"]]
        if k in ("flag", "trigger"):
            return f"{k} {ival(c, 'BitPosition')} {int(c.find('Invert').attrib['value'] == 'True')}"
        if k in ("timegt", "timelt"):
            return f"{k} {fval(c, 'Value')}"
        if k in ("inside", "outside"):
            return f"{k} {name(c, 'ParameterName')} {fval(c, 'Min')} {fval(c, 'Max')}"
        return f"{k} {name(c, 'ParameterName')} {fval(c, 'Value')}"

    def state_records(self, s, g):
        o = self.out
        for it in s.findall("InputParameters/Item"):
            o.append(f"input {g} {param(it, 'SourceParameterName')} {self.node_in(s, ival(it, 'TargetNodeIndex'))} "
                     f"{ival(it, 'TargetNodeParameterId')} {ival(it, 'TargetNodeParameterExtraArg')}")
        for it in s.findall("OutputParameters/Item"):
            o.append(f"output {g} {name(it, 'TargetParameterName')} {self.node_in(s, ival(it, 'SourceNodeIndex'))} "
                     f"{ival(it, 'SourceNodeParameterId')} {ival(it, 'SourceNodeParameterExtraArg')}")
        for it in s.findall("Events/Item"):
            o.append(f"event {g} {self.node_in(s, ival(it, 'NodeIndex'))} {ival(it, 'NodeEventId')} {name(it, 'ParameterName')}")
        for it in s.findall("Operations/Item"):
            prog = []
            for op in it.findall("Operators/Item"):
                t = op.attrib["type"]
                if t == "PushParameter":
                    prog.append(f"push {name(op, 'ParameterName')}")
                elif t == "PushLiteral":
                    prog.append(f"lit {fval(op, 'Value')}")
                elif t in ("Add", "Multiply"):
                    prog.append({"Add": "add", "Multiply": "mul"}[t])
                elif t == "Remap":
                    rs = op.findall("Ranges/Item")
                    prog.append(f"remap {fval(op, 'Min')} {fval(op, 'Max')} {len(rs)} " +
                                " ".join(f"{fval(r, 'Percent')} {fval(r, 'Min')} {fval(r, 'Length')}" for r in rs))
                else:
                    assert t == "Finish", t
            o.append(f"op {g} {self.node_in(s, ival(it, 'NodeIndex'))} {ival(it, 'NodeParameterId')} "
                     f"{ival(it, 'NodeParameterExtraArg')} {' '.join(prog)}")


def main():
    ex = Export(ET.parse(sys.argv[1]).getroot())
    with open(sys.argv[2], "w") as f:
        f.write("mvn 1\n" + "\n".join(ex.out) + "\n")
    print(f"{sys.argv[2]}: {len(ex.order)} nodes, {len(ex.out)} records")


main()
