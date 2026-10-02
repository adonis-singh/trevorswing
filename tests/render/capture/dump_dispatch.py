"""Dump compute dispatches of an MSM2 frame capture for the shader tests.

Usage: dump_dispatch.py CAPTURE OUT_DIR EID:PROGRAM...

For each dispatch, OUT_DIR/<eid>/ gets every descriptor the dispatch used (RenderDoc's dynamic-use list): buffers and
constant buffers as their bound range, textures as the view's subresources in D3D order (each layer's mips), and
read-write resources both before and after the dispatch. manifest.json names the program, the group counts and, per
descriptor, its vkd3d-proton heap index, view and file.
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path.home() / "Games/tools/renderdoc/build/lib"))
import renderdoc as rd  # noqa: E402

CS = rd.ShaderStage.Compute


def texture_bytes(ctl, desc, d):
    first_slice, slices = d.firstSlice, d.numSlices
    if desc.depth > 1:
        first_slice, slices = 0, 1
    out = bytearray()
    for s in range(first_slice, first_slice + slices):
        for m in range(d.firstMip, d.firstMip + d.numMips):
            out += ctl.GetTextureData(desc.resourceId, rd.Subresource(m, s, 0))
    return out


def dump(ctl, tex, buf, out, eid, program, action):
    out.mkdir(parents=True, exist_ok=True)
    ctl.SetFrameEvent(eid, False)
    st = ctl.GetPipelineState()
    used = [("cb", u) for u in st.GetConstantBlocks(CS)] + [("ro", u) for u in st.GetReadOnlyResources(CS)] + \
           [("rw", u) for u in st.GetReadWriteResources(CS)]
    entries = []
    for cls, u in used:
        d = u.descriptor
        k = str(d.resource)
        if k not in tex and k not in buf:
            continue
        e = {"class": cls, "heap": u.access.arrayElement, "format": d.format.Name(), "file": f"{cls}_{u.access.arrayElement}"}
        if k in tex:
            t = tex[k]
            e.update(kind="texture", type=str(d.textureType), width=max(1, t.width >> d.firstMip),
                     height=max(1, t.height >> d.firstMip), depth=max(1, t.depth >> d.firstMip),
                     layers=1 if t.depth > 1 else d.numSlices, mips=d.numMips, resource_format=t.format.Name())
        else:
            e.update(kind="buffer", offset=d.byteOffset, size=d.byteSize, element=d.elementByteSize)
        entries.append((e, d, k))

    def save(suffix):
        for e, d, k in entries:
            if e["class"] != "rw" and suffix == "_after":
                continue
            data = texture_bytes(ctl, tex[k], d) if k in tex else ctl.GetBufferData(d.resource, d.byteOffset, d.byteSize)
            (out / (e["file"] + suffix)).write_bytes(data)

    ctl.SetFrameEvent(eid - 1, True)
    save("")
    ctl.SetFrameEvent(eid, True)
    save("_after")
    manifest = {"eid": eid, "program": program, "groups": list(action.dispatchDimension),
                "descriptors": [e for e, _, _ in entries]}
    (out / "manifest.json").write_text(json.dumps(manifest, indent=1))
    print(f"eid {eid} {program}: {len(entries)} descriptors", flush=True)


def main():
    cap_path, out_dir, targets = sys.argv[1], Path(sys.argv[2]), [t.split(":") for t in sys.argv[3:]]
    rd.InitialiseReplay(rd.GlobalEnvironment(), [])
    cap = rd.OpenCaptureFile()
    assert cap.OpenFile(cap_path, "", None) == rd.ResultCode.Succeeded
    res, ctl = cap.OpenCapture(rd.ReplayOptions(), None)
    assert res == rd.ResultCode.Succeeded, res
    tex = {str(t.resourceId): t for t in ctl.GetTextures()}
    buf = {str(b.resourceId): b for b in ctl.GetBuffers()}
    actions = {}

    def walk(a):
        actions[a.eventId] = a
        for c in a.children:
            walk(c)

    for a in ctl.GetRootActions():
        walk(a)
    for eid, program in targets:
        dump(ctl, tex, buf, out_dir / eid, int(eid), program, actions[int(eid)])
    ctl.Shutdown()
    cap.Shutdown()
    rd.ShutdownReplay()


main()
