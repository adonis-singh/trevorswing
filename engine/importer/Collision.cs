using System;
using System.Collections.Generic;
using System.Linq;
using System.Xml.Linq;
using CodeWalker.GameFiles;
using SharpDX;

// Bounds are stored as flattened composites: one BoundPart per leaf, with its part-to-bound transform, and
// geometry parts keeping GTA's polygon primitives (triangles, boxes, spheres, capsules, cylinders) untessellated.
sealed class CollisionImport
{
    readonly CacheFile f;
    readonly Section bnd, part, poly, vert, matn;
    public CollisionImport(string path)
    {
        f = new CacheFile(path);
        bnd = f.Add("bounds", 60); part = f.Add("parts", 116); poly = f.Add("polys", 32); vert = f.Add("verts", 12);
        matn = f.Add("materialnames", 4);
        mats = f.Add("collisionmaterials", 16);
        ybnRes = f.Add("ybnresources", 32); ybnBytes = f.Add("ybndata", 1);
    }
    readonly Section mats, ybnRes, ybnBytes;

    // The static bound's .ybn as the game file holds it (decompressed body: system pages, then graphics pages), for
    // GTA's own placement in the engine (docs/re-gta/bounds.md).
    void Resource(uint bound, RpfFileEntry entry)
    {
        var re = (RpfResourceFileEntry)entry;
        var data = entry.File.ExtractFile(entry);
        if (data.Length != re.SystemSize + re.GraphicsSize)
            throw new Exception($"{entry.Path}: {data.Length} bytes, pages {re.SystemSize} + {re.GraphicsSize}");
        ybnRes.U(bound); ybnRes.U(re.SystemFlags.Value); ybnRes.U(re.GraphicsFlags.Value); ybnRes.U(0);
        ybnRes.W.Write((ulong)ybnBytes.Count); ybnRes.W.Write((ulong)data.Length);
        ybnRes.End();
        ybnBytes.W.Write(data);
        ybnBytes.Count += data.Length;
    }

    // Analytic parts: material type MaterialIndex, phMaterial flags low byte UnkFlags, high byte PolyFlags (the bound
    // header's material word, as BoundMaterial_s.Flags packs them).
    void Part(Matrix x, uint type, uint tf, uint inf, Bounds b, float[] p) =>
        Part(x, type, tf, inf, b.MaterialIndex, (uint)(b.UnkFlags | (b.PolyFlags << 8)), p);

    void Part(Matrix x, uint type, uint tf, uint inf, uint mat, uint matFlags, float[] p, uint vs = 0, uint vc = 0, uint ps = 0, uint pc = 0)
    {
        part.M34(x); part.U(type); part.U(tf); part.U(inf); part.U(mat); part.U(matFlags);
        part.U(vs); part.U(vc); part.U(ps); part.U(pc);
        for (int i = 0; i < 8; i++) part.F(i < p.Length ? p[i] : 0);
        part.End();
        Program.Rep.Count("collision_parts", ((PartType)type).ToString());
    }
    enum PartType : uint { Geometry = 0, Box = 1, Sphere = 2, Capsule = 3, Cylinder = 4, Disc = 5 }

    void Walk(Bounds b, Matrix parent, uint tf, uint inf, string what)
    {
        if (b == null) return;
        var x = b.Transform * parent;
        switch (b)
        {
            case BoundComposite comp:
                var ch = comp.Children?.data_items;
                if (ch == null) return;
                for (int i = 0; i < ch.Length; i++)
                {
                    uint ctf = tf, cinf = inf;
                    if (comp.ChildrenFlags1 != null && i < comp.ChildrenFlags1.Length)
                    { ctf = (uint)comp.ChildrenFlags1[i].Flags1; cinf = (uint)comp.ChildrenFlags1[i].Flags2; }
                    Walk(ch[i], x, ctf, cinf, what);
                }
                return;
            case BoundGeometry g:
            {
                if (g.Polygons == null || g.Vertices == null) { Program.Rep.Fail("collision_geometry_empty", what); return; }
                var c = g.CenterGeom;
                uint vs = (uint)vert.Count, ps = (uint)poly.Count;
                foreach (var v in g.Vertices) { vert.F3(v + c); vert.End(); }
                for (int i = 0; i < g.Polygons.Length; i++)
                {
                    var pg = g.Polygons[i];
                    if (pg == null) { Program.Rep.Fail("collision_poly_null", what); continue; }
                    var m = g.GetMaterial(i);
                    uint t; uint a = 0, bb = 0, cc = 0, d = 0; float r = 0;
                    switch (pg)
                    {
                        case BoundPolygonTriangle tri: t = 0; a = (uint)tri.vertIndex1; bb = (uint)tri.vertIndex2; cc = (uint)tri.vertIndex3; break;
                        case BoundPolygonBox box: t = 1; a = (uint)box.boxIndex1; bb = (uint)box.boxIndex2; cc = (uint)box.boxIndex3; d = (uint)box.boxIndex4; break;
                        case BoundPolygonSphere sp: t = 2; a = (uint)sp.sphereIndex; r = sp.sphereRadius; break;
                        case BoundPolygonCapsule cap: t = 3; a = (uint)cap.capsuleIndex1; bb = (uint)cap.capsuleIndex2; r = cap.capsuleRadius; break;
                        case BoundPolygonCylinder cy: t = 4; a = (uint)cy.cylinderIndex1; bb = (uint)cy.cylinderIndex2; r = cy.cylinderRadius; break;
                        default: Program.Rep.Fail("collision_poly_unhandled", what + " " + pg.GetType().Name); continue;
                    }
                    poly.U(t); poly.U((uint)m.Type); poly.U((uint)m.Flags); poly.U(a); poly.U(bb); poly.U(cc); poly.U(d); poly.F(r);
                    poly.End();
                    Program.Rep.Count("collision_polys", t switch { 0 => "tri", 1 => "box", 2 => "sphere", 3 => "capsule", _ => "cylinder" });
                }
                Part(x, 0, tf, inf, 0, 0, Array.Empty<float>(), vs, (uint)vert.Count - vs, ps, (uint)poly.Count - ps);
                return;
            }
            case BoundBox bx:
                Part(x, 1, tf, inf, bx, new[] { bx.BoxMin.X, bx.BoxMin.Y, bx.BoxMin.Z, bx.BoxMax.X, bx.BoxMax.Y, bx.BoxMax.Z });
                return;
            case BoundSphere s:
                Part(x, 2, tf, inf, s, new[] { s.SphereCenter.X, s.SphereCenter.Y, s.SphereCenter.Z, s.SphereRadius });
                return;
            case BoundCapsule cp:
                Part(x, 3, tf, inf, cp, new[] { cp.SphereCenter.X, cp.SphereCenter.Y, cp.SphereCenter.Z, cp.SphereRadius - cp.Margin, cp.Margin });
                return;
            case BoundCylinder cy2:
            {
                var e = cy2.BoxMax - cy2.BoxMin;
                Part(x, 4, tf, inf, cy2, new[] { cy2.SphereCenter.X, cy2.SphereCenter.Y, cy2.SphereCenter.Z, e.Y * 0.5f, e.X * 0.5f });
                return;
            }
            case BoundDisc dc:
                Part(x, 5, tf, inf, dc, new[] { dc.SphereCenter.X, dc.SphereCenter.Y, dc.SphereCenter.Z, dc.Margin, dc.SphereRadius });
                return;
            default:
                Program.Rep.Fail("collision_bound_unhandled", what + " " + b.Type);
                return;
        }
    }

    void Bound(uint hash, string name, string src, uint kind, uint layer, uint flags, string group, Bounds b)
    {
        uint ps = (uint)part.Count;
        Walk(b, Matrix.Identity, 0, 0, src);
        var S = f.Str;
        bnd.U(hash); bnd.U(S.Get(name)); bnd.U(S.Get(src)); bnd.U(kind); bnd.U(layer); bnd.U(flags); bnd.U(S.Get(group));
        bnd.U(ps); bnd.U((uint)part.Count - ps);
        bnd.F3(b.BoxMin); bnd.F3(b.BoxMax);
        bnd.End();
    }

    public uint AddArchetype(Archetype a, Bounds b, string src)
    {
        uint i = (uint)bnd.Count;
        Bound(a.Hash, a.Name, src, 1, 0, 0, null, b);
        Program.Rep.Count("collision", "archetype_bounds");
        return i;
    }

    public void RunStatic(WorldImport world, Region region)
    {
        var rep = Program.Rep;
        // GTA builds the DLC map change sets from the DLC's own dlc.rpf/content.xml. CodeWalker reads the content.xml
        // in update.rpf/dlc_patch/<dlc>/ instead, which also swaps in RPFs only that patch carries (mpheist kt1_08:
        // hei_kt1_08_0.ybn). Those patch-only RPFs stay inactive in GTA, and the base RPFs they would replace stay
        // in use.
        const string patchDir = "update\\update.rpf\\dlc_patch\\";
        var listed = new Dictionary<string, HashSet<string>>();
        HashSet<string> Listed(string dlc)
        {
            if (listed.TryGetValue(dlc, out var s)) return s;
            var fe = (RpfFileEntry)Program.Rpf.GetEntry($"update\\x64\\dlcpacks\\{dlc}\\dlc.rpf\\content.xml");
            var xml = XDocument.Load(new System.IO.MemoryStream(fe.File.ExtractFile(fe)));
            s = xml.Descendants("dataFiles").Elements("Item").Select(i => i.Element("filename").Value)
                .Select(n => n.Substring(n.IndexOf(":/") + 2).Replace("%PLATFORM%", "x64").Replace('/', '\\').ToLowerInvariant())
                .ToHashSet();
            listed[dlc] = s;
            return s;
        }
        bool PatchOnly(RpfFile r)
        {
            var p = r.Path.ToLowerInvariant();
            if (!p.StartsWith(patchDir)) return false;
            var rest = p.Substring(patchDir.Length);
            int slash = rest.IndexOf('\\');
            return !Listed(rest.Substring(0, slash)).Contains(rest.Substring(slash + 1));
        }
        static string LevelPath(string rpfPath) { var p = rpfPath.ToLowerInvariant(); return p.Substring(p.IndexOf("\\levels\\") + 1); }
        var restored = new HashSet<string>();
        foreach (var r in Program.Rpf.AllRpfs)
            if (r.Path.ToLowerInvariant().Contains("\\levels\\") && PatchOnly(r)) restored.Add(LevelPath(r.Path));
        rep.Count("collision", "patch_only_rpfs", restored.Count);
        // Base-game ybns inside the RPFs a patch-only RPF would have replaced (absent from CodeWalker's YbnDict).
        var superseded = new Dictionary<uint, RpfFileEntry>();
        var invalidated = new HashSet<uint>();
        foreach (var r in Program.Rpf.AllRpfs)
        {
            bool keep = !r.Path.ToLowerInvariant().StartsWith("update\\") && r.Path.ToLowerInvariant().Contains("\\levels\\") && restored.Contains(LevelPath(r.Path));
            foreach (var e in r.AllEntries)
                if (e is RpfFileEntry fe && e.NameLower.EndsWith(".ybn") && !Program.Gfc.YbnDict.ContainsKey(fe.ShortNameHash))
                    if (keep) superseded[fe.ShortNameHash] = fe; else invalidated.Add(fe.ShortNameHash);
        }
        foreach (var it in world.BoundsItems.Values.OrderBy(i => (uint)i.Name))
        {
            if (!region.Overlaps(it.Min, it.Max)) continue;
            if (world.InteriorBounds.Contains(it.Name)) { rep.Count("collision", "interior_ybn_skipped"); continue; }
            uint flags = 0;
            if (Program.Gfc.YbnDict.TryGetValue(it.Name, out var entry))
            {
                if (PatchOnly(entry.File)) { rep.Count("collision", "patch_only_ybn_skipped"); continue; }
            }
            else
            {
                if (!superseded.TryGetValue(it.Name, out entry))
                {
                    if (invalidated.Contains(it.Name)) rep.Count("collision", "invalidated_ybn_skipped");
                    else rep.Fail("collision_cache_item_without_ybn", Program.Name(it.Name));
                    continue;
                }
                flags |= 16;
                rep.Count("collision", "superseded_ybn");
            }
            var ybn = Program.Rpf.GetFile<YbnFile>(entry);
            if (ybn?.Bounds == null) { rep.Fail("collision_ybn_load", entry.Path); continue; }
            if (world.GroupOfBound.TryGetValue(it.Name, out var g)) flags |= 2;
            if (entry.NameLower.StartsWith("hi@")) flags |= 4;
            if (entry.NameLower.StartsWith("ma@")) flags |= 8;
            Resource((uint)bnd.Count, entry);
            Bound(it.Name, entry.Name, entry.Path, 0, it.Layer, flags, g, ybn.Bounds);
            rep.Count("collision", "static_ybn");
        }
    }

    public void Finish()
    {
        foreach (var m in BoundsMaterialTypes.Materials)
        {
            matn.U(f.Str.Get(m.Name)); matn.End();
            // materials.dat columns SeeThru, ShootThru, ShootThruFX, NoDecal, Porous, HeatsTyre (0/1 each)
            var cols = new[] { m.SeeThru, m.ShootThru, m.ShootThruFX, m.NoDecal, m.Porous, m.HeatsTyre };
            uint flags = 0;
            for (int i = 0; i < cols.Length; i++)
            {
                if (cols[i] != "0" && cols[i] != "1") throw new Exception($"materials.dat {m.Name}: flag column {i} = '{cols[i]}'");
                if (cols[i] == "1") flags |= 1u << i;
            }
            mats.U(f.Str.Get(m.Name)); mats.U(f.Str.Get(m.Filter)); mats.U(f.Str.Get(m.FXGroup)); mats.U(flags); mats.End();
        }
        Program.Rep.Count("collision", "polys", poly.Count);
        Program.Rep.Count("collision", "verts", vert.Count);
        f.Finish();
    }
}
