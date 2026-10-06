using System;
using System.Collections.Generic;
using System.Linq;
using System.Xml;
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
        slots = f.Add("boundslots", 8);
    }
    readonly Section mats, ybnRes, ybnBytes, slots;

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

    void Bound(uint hash, string name, string src, uint kind, uint layer, uint flags, string group, Bounds b) =>
        Bound(hash, name, src, kind, layer, flags, group, b, Matrix.Identity);

    // place: bound space to the bound's own space in the cache (an interior's MLO instance matrix; else identity)
    void Bound(uint hash, string name, string src, uint kind, uint layer, uint flags, string group, Bounds b, Matrix place)
    {
        uint ps = (uint)part.Count;
        Walk(b, place, 0, 0, src);
        var S = f.Str;
        bnd.U(hash); bnd.U(S.Get(name)); bnd.U(S.Get(src)); bnd.U(kind); bnd.U(layer); bnd.U(flags); bnd.U(S.Get(group));
        bnd.U(ps); bnd.U((uint)part.Count - ps);
        var box = BoundingBox.FromPoints(new BoundingBox(b.BoxMin, b.BoxMax).GetCorners().Select(c => Vector3.TransformCoordinate(c, place)).ToArray());
        bnd.F3(box.Minimum); bnd.F3(box.Maximum);
        bnd.End();
    }

    public uint AddArchetype(Archetype a, Bounds b, string src)
    {
        uint i = (uint)bnd.Count;
        uint flags = b is BoundComposite c ? 16u | (c.ChildrenFlags1 != null ? 32u : 0u) : 0u;
        Bound(a.Hash, a.Name, src, 1, 0, flags, null, b);
        Program.Rep.Count("collision", "archetype_bounds");
        return i;
    }

    public void RunStatic(WorldImport world, Region region)
    {
        var rep = Program.Rep;
        foreach (var it in world.BoundsItems.Values.OrderBy(i => (uint)i.Name))
        {
            if (!region.OverlapsWithMargin(it.Min, it.Max)) continue;
            if (world.InteriorBounds.Contains(it.Name)) continue;
            uint flags = 0;
            if (!Program.Gfc.YbnDict.TryGetValue(it.Name, out var entry)) { rep.Fail("collision_cache_item_without_ybn", Program.Name(it.Name)); continue; }
            var ybn = Program.Rpf.GetFile<YbnFile>(entry);
            if (ybn?.Bounds == null) { rep.Fail("collision_ybn_load", entry.Path); continue; }
            if (world.GroupOfBound.TryGetValue(it.Name, out var g)) flags |= 2;
            if (entry.NameLower.StartsWith("hi@")) flags |= 4;
            if (entry.NameLower.StartsWith("ma@")) flags |= 8;
            resourceOf[(uint)it.Name] = (uint)ybnRes.Count;
            Resource((uint)bnd.Count, entry);
            Bound(it.Name, entry.Name, entry.Path, 0, it.Layer, flags, g, ybn.Bounds);
            rep.Count("collision", "static_ybn");
        }
        Slots();
    }
    readonly Dictionary<uint, uint> resourceOf = new Dictionary<uint, uint>();

    // The .ybns the manifests list for the interior of each MLO instance in the region, in world space at the instance
    // (GTA places them with the instance's matrix when the interior is active; their store slots carry bit 14, so the
    // store's factory does not insert them; docs/re-gta/bounds.md, Interiors).
    public void RunInteriors(WorldImport world)
    {
        var rep = Program.Rep;
        foreach (var (yh, e) in world.MloInstances)
        {
            if (!world.InteriorBoundsOf.TryGetValue(e._CEntityDef.archetypeName, out var ybns))
            {
                rep.Count("collision", "mlo_instances_without_interior_bounds");
                continue;
            }
            var place = Matrix.RotationQuaternion(e.Orientation) * Matrix.Translation(e.Position);
            uint flags = 1;
            if (world.GroupOfYmap.TryGetValue(yh, out var g)) flags |= 2;
            foreach (uint h in ybns)
            {
                if (!Program.Gfc.YbnDict.TryGetValue(h, out var entry)) { rep.Fail("interior_ybn_missing", Program.Name(h)); continue; }
                var ybn = Program.Rpf.GetFile<YbnFile>(entry);
                if (ybn?.Bounds == null) { rep.Fail("collision_ybn_load", entry.Path); continue; }
                Bound(h, entry.Name, entry.Path, 0, 0, flags, g, ybn.Bounds, place);
                rep.Count("collision", "interior_ybn");
            }
        }
    }

    // GTA's water.xml quads (CWaterQuad: the ocean at z 0, the Alamo Sea, the reservoirs; minX..maxY at height z; Type 0
    // the rectangle, 1-4 one of its halves, the corners CodeWalker's RenderableWaterQuad takes) that meet the region, as
    // one static bound "water.xml" of one geometry part: triangles facing up, material WATER, type MapRiver and include
    // 0x3e00000 as the river parts of the static ybns (GTA's other water surfaces), which no ped probe includes. GTA's
    // water outside the quads (the ocean past x -4000..4500, y -4000..8000) is not in the file and not here.
    public void RunWater(Region region)
    {
        const string rel = "common.rpf\\data\\levels\\gta5\\water.xml";
        var doc = Program.Rpf.GetFileXml(rel) ?? throw new Exception("missing " + rel);
        uint mat = (uint)BoundsMaterialTypes.Materials.FindIndex(m => m.Name == "WATER");
        if (mat == uint.MaxValue) throw new Exception("materials.dat has no WATER");
        uint vs = (uint)vert.Count, ps = (uint)poly.Count;
        var mn = new Vector3(float.MaxValue); var mx = new Vector3(float.MinValue);
        foreach (XmlNode it in doc.DocumentElement.SelectNodes("WaterQuads/Item"))
        {
            float F(string k) => float.Parse(it.SelectSingleNode(k).Attributes["value"].Value, System.Globalization.CultureInfo.InvariantCulture);
            float x0 = F("minX"), x1 = F("maxX"), y0 = F("minY"), y1 = F("maxY"), z = F("z");
            int type = (int)F("Type");
            if (!region.OverlapsWithMargin(new Vector3(x0, y0, z), new Vector3(x1, y1, z))) continue;
            var c = new[] { new Vector3(x0, y0, z), new Vector3(x1, y0, z), new Vector3(x0, y1, z), new Vector3(x1, y1, z) };
            int[][] tris = type switch
            {
                0 => new[] { new[] { 0, 1, 3 }, new[] { 0, 3, 2 } },
                1 => new[] { new[] { 0, 1, 2 } },
                2 => new[] { new[] { 0, 3, 2 } },
                3 => new[] { new[] { 1, 3, 2 } },
                4 => new[] { new[] { 0, 1, 3 } },
                _ => throw new Exception($"water.xml quad type {type}")
            };
            uint b = (uint)vert.Count - vs;
            foreach (var p in c) { vert.F3(p); vert.End(); mn = Vector3.Min(mn, p); mx = Vector3.Max(mx, p); }
            foreach (var t in tris)
            {
                // Counter-clockwise seen from above: the face normal is +z.
                var (i, j, k) = Vector3.Cross(c[t[1]] - c[t[0]], c[t[2]] - c[t[0]]).Z > 0 ? (t[0], t[1], t[2]) : (t[0], t[2], t[1]);
                poly.U(0); poly.U(mat); poly.U(0); poly.U(b + (uint)i); poly.U(b + (uint)j); poly.U(b + (uint)k); poly.U(0); poly.F(0);
                poly.End();
            }
            Program.Rep.Count("collision", "water_quads");
        }
        if (poly.Count == ps) return;
        uint part0 = (uint)part.Count;
        Part(Matrix.Identity, 0, 0x8000000, 0x3e00000, 0, 0, Array.Empty<float>(), vs, (uint)vert.Count - vs, ps, (uint)poly.Count - ps);
        var S = f.Str;
        bnd.U(JenkHash.GenHash("water.xml")); bnd.U(S.Get("water.xml")); bnd.U(S.Get(rel)); bnd.U(0); bnd.U(0); bnd.U(0); bnd.U(S.Get(null));
        bnd.U(part0); bnd.U(1);
        bnd.F3(mn); bnd.F3(mx);
        bnd.End();
    }

    // The static bounds store's file slots (docs/re-gta/bounds.md, Slots): each .ybn name the first time it occurs, in
    // each RPF's entry order over StoryMode.ImageOrder; per slot the name hash and its ybnresources row (~0 if the
    // region has none).
    void Slots()
    {
        var registered = new HashSet<uint>();
        foreach (var rpf in StoryMode.ImageOrder)
            foreach (var e in rpf.AllEntries.OfType<RpfFileEntry>().Where(e => e.NameLower.EndsWith(".ybn")))
            {
                uint h = JenkHash.GenHash(e.NameLower[..^4]);
                if (!registered.Add(h)) continue;
                slots.U(h); slots.U(resourceOf.TryGetValue(h, out var r) ? r : ~0u); slots.End();
            }
        Program.Rep.Count("collision", "bound_slots", slots.Count);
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
