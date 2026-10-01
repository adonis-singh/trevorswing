using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using CodeWalker.GameFiles;

// Path node regions (nodes<area>.ynd) into paths.tsc (engine/include/tse/paths_format.h). Each region's arrays are
// written verbatim in the layout CPathFind holds in memory (CPathRegion resource: 0x28-byte nodes, 8-byte links,
// 12-byte junctions, heightmap bytes, 8-byte junction refs), so the engine and GTA's own code read identical bytes.
// File choice per area: every candidate is reported; the active one is the last of base x64e, update.rpf, then
// active DLC rpfs in mount order.
sealed class PathsImport
{
    readonly CacheFile cf;
    readonly Section regions, nodes, links, juncs, hmap, jrefs;

    public PathsImport(string path)
    {
        cf = new CacheFile(path);
        regions = cf.Add("regions", 64); nodes = cf.Add("nodes", 0x28); links = cf.Add("links", 8);
        juncs = cf.Add("junctions", 12); hmap = cf.Add("heightmap", 1); jrefs = cf.Add("junctionrefs", 8);
    }

    static int AreaOf(string nameLower) => int.Parse(nameLower.Replace("nodes", "").Replace(".ynd", ""));

    public void Run()
    {
        var cands = new SortedDictionary<int, List<RpfFileEntry>>();
        void Add(RpfFile rpf)
        {
            foreach (var e in rpf.AllEntries)
                if (e is RpfFileEntry fe && e.NameLower.StartsWith("nodes") && e.NameLower.EndsWith(".ynd"))
                {
                    int a = AreaOf(e.NameLower);
                    if (!cands.TryGetValue(a, out var l)) cands[a] = l = new List<RpfFileEntry>();
                    l.Add(fe);
                }
        }
        foreach (var r in Program.Rpf.AllRpfs.Where(r => r.Path.ToLowerInvariant() == "x64e.rpf\\levels\\gta5\\paths.rpf")) Add(r);
        foreach (var r in Program.Rpf.AllRpfs.Where(r => r.Path.ToLowerInvariant() == "update\\update.rpf\\x64\\levels\\gta5\\paths.rpf")) Add(r);
        foreach (var d in Program.Gfc.DlcActiveRpfs)
            foreach (var r in Program.Rpf.AllRpfs.Where(r => r.Path.StartsWith(d.Path + "\\") && r.Path.ToLowerInvariant().EndsWith("paths.rpf"))) Add(r);
        var S = cf.Str;
        foreach (var kv in cands)
        {
            var fe = kv.Value.Last();
            foreach (var c in kv.Value) Program.Rep.Count("paths_candidates", c.Path.Substring(0, c.Path.LastIndexOf('\\')));
            var y = Program.Rpf.GetFile<YndFile>(fe);
            var nd = y.NodeDictionary;
            if (nd.Unk24 != 0 || nd.Unk34 != 0 || nd.Unk4C != 0 || nd.Unk5C != 0 || nd.Unk68 != 0 || nd.Unk6C != 0 ||
                nd.JunctionRefsCount0 != nd.JunctionRefsCount1)
                throw new Exception($"{fe.Path}: unexpected NodeDictionary header fields");
            regions.U((uint)kv.Key); regions.U(S.Get(fe.Path)); regions.U((uint)kv.Value.Count);
            regions.U(nd.NodesCount); regions.U(nd.NodesCountVehicle); regions.U(nd.NodesCountPed);
            regions.U(nd.LinksCount); regions.U(nd.JunctionsCount); regions.U(nd.JunctionHeightmapBytesCount);
            regions.U(nd.JunctionRefsCount0); regions.U(nd.Unk48);
            regions.U((uint)nodes.Count); regions.U((uint)links.Count); regions.U((uint)juncs.Count);
            regions.U((uint)hmap.Count); regions.U((uint)jrefs.Count);
            regions.End();
            foreach (var n in nd.Nodes ?? Array.Empty<Node>())
            {
                nodes.U(n.Unused0); nodes.U(n.Unused1); nodes.U(n.Unused2); nodes.U(n.Unused3);
                nodes.W.Write(n.AreaID); nodes.W.Write(n.NodeID); nodes.U(n.StreetName.Hash); nodes.W.Write(n.Unused4);
                nodes.W.Write(n.LinkID); nodes.W.Write(n.PositionX); nodes.W.Write(n.PositionY);
                nodes.W.Write(n.Flags0.Value); nodes.W.Write(n.Flags1.Value); nodes.W.Write(n.PositionZ);
                nodes.W.Write(n.Flags2.Value); nodes.W.Write(n.LinkCountFlags.Value); nodes.W.Write(n.Flags3.Value);
                nodes.W.Write(n.Flags4.Value);
                nodes.End();
            }
            foreach (var l in nd.Links ?? Array.Empty<NodeLink>())
            {
                links.W.Write(l.AreaID); links.W.Write(l.NodeID); links.W.Write(l.Flags0.Value); links.W.Write(l.Flags1.Value);
                links.W.Write(l.Flags2.Value); links.W.Write(l.LinkLength.Value);
                links.End();
            }
            foreach (var j in nd.Junctions ?? Array.Empty<NodeJunction>())
            {
                juncs.W.Write(j.MaxZ); juncs.W.Write(j.PositionX); juncs.W.Write(j.PositionY); juncs.W.Write(j.MinZ);
                juncs.W.Write(j.HeightmapPtr); juncs.W.Write(j.HeightmapDimX); juncs.W.Write(j.HeightmapDimY);
                juncs.End();
            }
            foreach (var b in nd.JunctionHeightmapBytes ?? Array.Empty<byte>()) { hmap.W.Write(b); hmap.End(); }
            foreach (var r in nd.JunctionRefs ?? Array.Empty<NodeJunctionRef>())
            {
                jrefs.W.Write(r.AreaID); jrefs.W.Write(r.NodeID); jrefs.W.Write(r.JunctionID); jrefs.W.Write(r.Unk0);
                jrefs.End();
            }
            Program.Rep.Count("paths", "regions");
            Program.Rep.Count("paths", "nodes", nd.NodesCount);
            Program.Rep.Count("paths", "vehicle_nodes", nd.NodesCountVehicle);
            Program.Rep.Count("paths", "links", nd.LinksCount);
            Program.Rep.Count("paths", "junctions", nd.JunctionsCount);
            if (kv.Value.Count > 1) Program.Rep.Count("paths", "areas_with_several_files");
        }
        Program.Log($"paths: {regions.Count} regions, {nodes.Count} nodes, {links.Count} links, {juncs.Count} junctions");
    }

    public void Finish() => cf.Finish();
}
