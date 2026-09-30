using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.Json;
using CodeWalker.GameFiles;
using SharpDX;

// Extracts GTA V static map collision (exterior .ybn) and embedded collision of ymap-placed entities
// inside a world-space XY rectangle into one world-space triangle soup (collision.npz) plus index.json.
// Usage: cwextract <gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax> <min_prop_height>

enum Prim : byte { Triangle = 0, Box = 1, Sphere = 2, Capsule = 3, Cylinder = 4, Disc = 5 }

class LocalMesh
{
    public List<Vector3> V = new List<Vector3>();
    public List<int> T = new List<int>();
    public List<byte> Mat = new List<byte>();
    public List<ushort> MatFlags = new List<ushort>();
    public List<uint> TypeFlags = new List<uint>();
    public List<uint> IncludeFlags = new List<uint>();
    public List<byte> PrimKind = new List<byte>();
    public Dictionary<string, int> BoundTypes = new Dictionary<string, int>();
    public List<(byte kind, Vector3 a, Vector3 b, float r, byte mat, uint tf)> Prims = new List<(byte, Vector3, Vector3, float, byte, uint)>();
    public int TriCount => Mat.Count;
}

static class Tess
{
    const int Seg = 12;

    static void AddTri(LocalMesh m, int a, int b, int c, byte mat, ushort mflags, uint tf, uint inf, Prim p)
    {
        m.T.Add(a); m.T.Add(b); m.T.Add(c);
        m.Mat.Add(mat); m.MatFlags.Add(mflags); m.TypeFlags.Add(tf); m.IncludeFlags.Add(inf); m.PrimKind.Add((byte)p);
    }

    public static void Box(LocalMesh m, Vector3 corner, Vector3 e1, Vector3 e2, Vector3 e3, Matrix x, byte mat, ushort mf, uint tf, uint inf)
    {
        int b = m.V.Count;
        for (int i = 0; i < 8; i++)
        {
            var p = corner + (((i & 1) != 0) ? e1 : Vector3.Zero) + (((i & 2) != 0) ? e2 : Vector3.Zero) + (((i & 4) != 0) ? e3 : Vector3.Zero);
            m.V.Add(Vector3.TransformCoordinate(p, x));
        }
        int[] q = { 0,2,3,1, 4,5,7,6, 0,1,5,4, 2,6,7,3, 0,4,6,2, 1,3,7,5 };
        for (int f = 0; f < 6; f++)
        {
            AddTri(m, b + q[f*4], b + q[f*4+1], b + q[f*4+2], mat, mf, tf, inf, Prim.Box);
            AddTri(m, b + q[f*4], b + q[f*4+2], b + q[f*4+3], mat, mf, tf, inf, Prim.Box);
        }
    }

    static void Frame(Vector3 axis, out Vector3 u, out Vector3 w)
    {
        var n = Vector3.Normalize(axis);
        var t = Math.Abs(n.Z) < 0.9f ? Vector3.UnitZ : Vector3.UnitX;
        u = Vector3.Normalize(Vector3.Cross(n, t));
        w = Vector3.Cross(n, u);
    }

    // capsule / cylinder between p1 and p2 (local), radius r; hemispheres if capped.
    public static void Tube(LocalMesh m, Vector3 p1, Vector3 p2, float r, bool hemis, Matrix x, byte mat, ushort mf, uint tf, uint inf, Prim prim)
    {
        var axis = p2 - p1;
        m.Prims.Add(((byte)prim, Vector3.TransformCoordinate(p1, x), Vector3.TransformCoordinate(p2, x), r, mat, tf));
        if (axis.LengthSquared() < 1e-12f) axis = Vector3.UnitZ * 1e-4f;
        Frame(axis, out var u, out var w);
        var n = Vector3.Normalize(axis);
        int rings = hemis ? 3 : 0;
        var rows = new List<(Vector3 c, float rad)>();
        for (int i = rings; i >= 1; i--) { float a = (float)(Math.PI / 2 * i / (rings + 1)); rows.Add((p1 - n * r * (float)Math.Sin(a), r * (float)Math.Cos(a))); }
        rows.Add((p1, r)); rows.Add((p2, r));
        for (int i = 1; i <= rings; i++) { float a = (float)(Math.PI / 2 * i / (rings + 1)); rows.Add((p2 + n * r * (float)Math.Sin(a), r * (float)Math.Cos(a))); }
        int b = m.V.Count;
        foreach (var (c, rad) in rows)
            for (int s = 0; s < Seg; s++)
            {
                double a = 2 * Math.PI * s / Seg;
                m.V.Add(Vector3.TransformCoordinate(c + u * (float)(rad * Math.Cos(a)) + w * (float)(rad * Math.Sin(a)), x));
            }
        for (int ri = 0; ri + 1 < rows.Count; ri++)
            for (int s = 0; s < Seg; s++)
            {
                int a0 = b + ri * Seg + s, a1 = b + ri * Seg + (s + 1) % Seg, b0 = a0 + Seg, b1 = a1 + Seg;
                AddTri(m, a0, a1, b1, mat, mf, tf, inf, prim); AddTri(m, a0, b1, b0, mat, mf, tf, inf, prim);
            }
        var bot = rows[0].c - (hemis ? n * 0 : Vector3.Zero); var top = rows[rows.Count - 1].c;
        int cb = m.V.Count; m.V.Add(Vector3.TransformCoordinate(hemis ? p1 - n * r : bot, x));
        int ct = m.V.Count; m.V.Add(Vector3.TransformCoordinate(hemis ? p2 + n * r : top, x));
        int last = b + (rows.Count - 1) * Seg;
        for (int s = 0; s < Seg; s++)
        {
            AddTri(m, cb, b + (s + 1) % Seg, b + s, mat, mf, tf, inf, prim);
            AddTri(m, ct, last + s, last + (s + 1) % Seg, mat, mf, tf, inf, prim);
        }
    }

    public static void Sphere(LocalMesh m, Vector3 c, float r, Matrix x, byte mat, ushort mf, uint tf, uint inf)
    {
        Tube(m, c, c, r, true, x, mat, mf, tf, inf, Prim.Sphere);
    }
}

static class BoundWalker
{
    public static int Unhandled;

    static void Count(LocalMesh m, string k) { m.BoundTypes[k] = m.BoundTypes.TryGetValue(k, out var c) ? c + 1 : 1; }

    public static void Walk(Bounds b, Matrix parent, uint tf, uint inf, LocalMesh m)
    {
        if (b == null) return;
        var x = b.Transform * parent;
        switch (b)
        {
            case BoundComposite comp:
                Count(m, "Composite");
                var ch = comp.Children?.data_items;
                if (ch == null) return;
                for (int i = 0; i < ch.Length; i++)
                {
                    uint ctf = tf, cinf = inf;
                    if (comp.ChildrenFlags1 != null && i < comp.ChildrenFlags1.Length)
                    {
                        ctf = (uint)comp.ChildrenFlags1[i].Flags1;
                        cinf = (uint)comp.ChildrenFlags1[i].Flags2;
                    }
                    Walk(ch[i], x, ctf, cinf, m);
                }
                return;
            case BoundGeometry g:
                Count(m, g is BoundBVH ? "GeometryBVH" : "Geometry");
                Geometry(g, x, tf, inf, m);
                return;
            case BoundBox bb:
                Count(m, "Box");
                var ext = bb.BoxMax - bb.BoxMin;
                Tess.Box(m, bb.BoxMin, new Vector3(ext.X, 0, 0), new Vector3(0, ext.Y, 0), new Vector3(0, 0, ext.Z), x, bb.MaterialIndex, 0, tf, inf);
                return;
            case BoundSphere bs:
                Count(m, "Sphere");
                Tess.Sphere(m, bs.SphereCenter, bs.SphereRadius, x, bs.MaterialIndex, 0, tf, inf);
                return;
            case BoundCapsule bc:
                Count(m, "Capsule");
                float e = bc.SphereRadius - bc.Margin;
                Tess.Tube(m, bc.SphereCenter - new Vector3(0, e, 0), bc.SphereCenter + new Vector3(0, e, 0), bc.Margin, true, x, bc.MaterialIndex, 0, tf, inf, Prim.Capsule);
                return;
            case BoundCylinder cy:
                Count(m, "Cylinder");
                var cext = cy.BoxMax - cy.BoxMin;
                Tess.Tube(m, cy.SphereCenter - new Vector3(0, cext.Y * 0.5f, 0), cy.SphereCenter + new Vector3(0, cext.Y * 0.5f, 0), cext.X * 0.5f, false, x, cy.MaterialIndex, 0, tf, inf, Prim.Cylinder);
                return;
            case BoundDisc bd:
                Count(m, "Disc");
                Tess.Tube(m, bd.SphereCenter - new Vector3(bd.Margin, 0, 0), bd.SphereCenter + new Vector3(bd.Margin, 0, 0), bd.SphereRadius, false, x, bd.MaterialIndex, 0, tf, inf, Prim.Disc);
                return;
            default:
                Count(m, b.Type.ToString());
                Unhandled++;
                return;
        }
    }

    static void Geometry(BoundGeometry g, Matrix x, uint tf, uint inf, LocalMesh m)
    {
        if (g.Polygons == null || g.Vertices == null) return;
        var c = g.CenterGeom;
        int vb = m.V.Count;
        foreach (var v in g.Vertices) m.V.Add(Vector3.TransformCoordinate(v + c, x));
        for (int i = 0; i < g.Polygons.Length; i++)
        {
            var poly = g.Polygons[i];
            if (poly == null) continue;
            var mat = g.GetMaterial(i);
            byte mt = (byte)mat.Type;
            ushort mf = (ushort)mat.Flags;
            switch (poly)
            {
                case BoundPolygonTriangle t:
                    m.T.Add(vb + t.vertIndex1); m.T.Add(vb + t.vertIndex2); m.T.Add(vb + t.vertIndex3);
                    m.Mat.Add(mt); m.MatFlags.Add(mf); m.TypeFlags.Add(tf); m.IncludeFlags.Add(inf); m.PrimKind.Add((byte)Prim.Triangle);
                    break;
                case BoundPolygonBox pb:
                    var p1 = g.GetVertex(pb.boxIndex1) + c; var p2 = g.GetVertex(pb.boxIndex2) + c;
                    var p3 = g.GetVertex(pb.boxIndex3) + c; var p4 = g.GetVertex(pb.boxIndex4) + c;
                    var a1 = ((p3 + p4) - (p1 + p2)) * 0.5f;
                    Tess.Box(m, p1, a1, p3 - a1 - p1, p4 - a1 - p1, x, mt, mf, tf, inf);
                    break;
                case BoundPolygonSphere ps:
                    Tess.Sphere(m, g.GetVertex(ps.sphereIndex) + c, ps.sphereRadius, x, mt, mf, tf, inf);
                    break;
                case BoundPolygonCapsule pc:
                    Tess.Tube(m, g.GetVertex(pc.capsuleIndex1) + c, g.GetVertex(pc.capsuleIndex2) + c, pc.capsuleRadius, true, x, mt, mf, tf, inf, Prim.Capsule);
                    break;
                case BoundPolygonCylinder pcy:
                    Tess.Tube(m, g.GetVertex(pcy.cylinderIndex1) + c, g.GetVertex(pcy.cylinderIndex2) + c, pcy.cylinderRadius, false, x, mt, mf, tf, inf, Prim.Cylinder);
                    break;
                default:
                    Unhandled++;
                    break;
            }
        }
    }
}

static class Npz
{
    static byte[] Npy(string descr, int[] shape, byte[] data)
    {
        var sh = shape.Length == 1 ? $"({shape[0]},)" : "(" + string.Join(", ", shape) + ")";
        var header = $"{{'descr': '{descr}', 'fortran_order': False, 'shape': {sh}, }}";
        int total = 10 + header.Length + 1;
        int pad = (64 - total % 64) % 64;
        header = header + new string(' ', pad) + "\n";
        var ms = new MemoryStream();
        ms.Write(new byte[] { 0x93, (byte)'N', (byte)'U', (byte)'M', (byte)'P', (byte)'Y', 1, 0 });
        ms.Write(BitConverter.GetBytes((ushort)header.Length));
        ms.Write(Encoding.ASCII.GetBytes(header));
        ms.Write(data);
        return ms.ToArray();
    }

    static byte[] Bytes<T>(List<T> l) where T : struct
    {
        var arr = l.ToArray();
        var span = System.Runtime.InteropServices.MemoryMarshal.AsBytes(arr.AsSpan());
        return span.ToArray();
    }

    public static void Write(string path, List<(string name, string descr, int[] shape, byte[] data)> arrays)
    {
        if (File.Exists(path)) File.Delete(path);
        using var zip = ZipFile.Open(path, ZipArchiveMode.Create);
        foreach (var a in arrays)
        {
            var e = zip.CreateEntry(a.name + ".npy", CompressionLevel.Fastest);
            using var s = e.Open();
            s.Write(Npy(a.descr, a.shape, a.data));
        }
    }

    public static (string, string, int[], byte[]) F32(string n, List<float> l, int cols) => (n, "<f4", cols == 1 ? new[] { l.Count } : new[] { l.Count / cols, cols }, Bytes(l));
    public static (string, string, int[], byte[]) I32(string n, List<int> l, int cols) => (n, "<i4", cols == 1 ? new[] { l.Count } : new[] { l.Count / cols, cols }, Bytes(l));
    public static (string, string, int[], byte[]) U32(string n, List<uint> l) => (n, "<u4", new[] { l.Count }, Bytes(l));
    public static (string, string, int[], byte[]) U16(string n, List<ushort> l) => (n, "<u2", new[] { l.Count }, Bytes(l));
    public static (string, string, int[], byte[]) U8(string n, List<byte> l) => (n, "|u1", new[] { l.Count }, Bytes(l));
}

static class Program
{
    static List<float> Verts = new List<float>();
    static List<int> Tris = new List<int>();
    static List<int> TriRec = new List<int>();
    static List<byte> TriMat = new List<byte>();
    static List<ushort> TriMatFlags = new List<ushort>();
    static List<uint> TriTypeFlags = new List<uint>();
    static List<uint> TriIncludeFlags = new List<uint>();
    static List<byte> TriPrim = new List<byte>();
    static List<float> PrimA = new List<float>(), PrimB = new List<float>(), PrimR = new List<float>();
    static List<byte> PrimKind = new List<byte>(), PrimMat = new List<byte>();
    static List<uint> PrimTypeFlags = new List<uint>();
    static List<int> PrimRec = new List<int>();
    static List<Dictionary<string, object>> Records = new List<Dictionary<string, object>>();

    // bit i of tri_type_flags / tri_include_flags (GTA V ArchetypeFlags; CodeWalker's enum labels are shifted)
    static readonly string[] GtaArchetypeFlags = {
        "UNUSED_0", "MAP_WEAPON", "MAP_MOVER", "MAP_HORSE", "MAP_COVER", "MAP_VEHICLE", "VEHICLE_NON_BVH", "VEHICLE_BVH",
        "VEHICLE_BOX", "PED", "RAGDOLL", "HORSE", "HORSE_RAGDOLL", "OBJECT", "ENVCLOTH_OBJECT", "PLANT",
        "PROJECTILE", "EXPLOSION", "PICKUP", "FOLIAGE", "FORKLIFT_FORKS", "WEAPON_TEST", "CAMERA_TEST", "AI_TEST",
        "SCRIPT_TEST", "WHEEL_TEST", "GLASS", "RIVER", "SMOKE", "UNSMASHED", "STAIR_SLOPE", "DEEP_SURFACE" };

    static float[] V3(Vector3 v) => new[] { v.X, v.Y, v.Z };

    static (Vector3 mn, Vector3 mx) Append(LocalMesh m, Func<Vector3, Vector3> xf, Dictionary<string, object> rec)
    {
        int vb = Verts.Count / 3, tb = TriMat.Count;
        var mn = new Vector3(float.MaxValue); var mx = new Vector3(float.MinValue);
        foreach (var v in m.V)
        {
            var w = xf(v);
            Verts.Add(w.X); Verts.Add(w.Y); Verts.Add(w.Z);
            mn = Vector3.Min(mn, w); mx = Vector3.Max(mx, w);
        }
        foreach (var i in m.T) Tris.Add(vb + i);
        int id = Records.Count;
        for (int i = 0; i < m.TriCount; i++) TriRec.Add(id);
        TriMat.AddRange(m.Mat); TriMatFlags.AddRange(m.MatFlags); TriTypeFlags.AddRange(m.TypeFlags);
        TriIncludeFlags.AddRange(m.IncludeFlags); TriPrim.AddRange(m.PrimKind);
        foreach (var pr in m.Prims)
        {
            var a = xf(pr.a); var b = xf(pr.b);
            PrimA.AddRange(new[] { a.X, a.Y, a.Z }); PrimB.AddRange(new[] { b.X, b.Y, b.Z }); PrimR.Add(pr.r);
            PrimKind.Add(pr.kind); PrimMat.Add(pr.mat); PrimTypeFlags.Add(pr.tf); PrimRec.Add(id);
        }
        rec["id"] = id;
        rec["vert_start"] = vb; rec["vert_count"] = m.V.Count;
        rec["tri_start"] = tb; rec["tri_count"] = m.TriCount;
        rec["bbox_min"] = V3(mn); rec["bbox_max"] = V3(mx);
        rec["bound_types"] = new Dictionary<string, int>(m.BoundTypes);
        Records.Add(rec);
        return (mn, mx);
    }

    static bool Overlap2D(Vector3 mn, Vector3 mx, float x0, float x1, float y0, float y1) =>
        mx.X >= x0 && mn.X <= x1 && mx.Y >= y0 && mn.Y <= y1;

    static string Name(uint h) { var s = JenkIndex.TryGetString(h); return string.IsNullOrEmpty(s) ? "0x" + h.ToString("X8") : s; }

    static int Main(string[] args)
    {
        var gta = args[0]; var outDir = args[1];
        float x0 = float.Parse(args[2]), x1 = float.Parse(args[3]), y0 = float.Parse(args[4]), y1 = float.Parse(args[5]);
        float minPropHeight = float.Parse(args[6]);
        Directory.CreateDirectory(outDir);
        var t0 = DateTime.Now;
        void Log(string s) => Console.WriteLine($"[{(DateTime.Now - t0).TotalSeconds,7:F1}s] {s}");

        GTA5Keys.GenerateV2(File.ReadAllBytes(Path.Combine(gta, "GTA5_Enhanced.exe")), null);
        GTA5Keys.LoadFromPath(gta, true, Convert.ToBase64String(GTA5Keys.PC_AES_KEY));

        // A DLC name that is not in dlclist makes CodeWalker mount every DLC in order.
        var gfc = new GameFileCache(4L * 1024 * 1024 * 1024, 3600, gta, true, "__all__", false, "");
        gfc.LoadVehicles = false; gfc.LoadPeds = false; gfc.LoadAudio = false;
        var errors = new List<string>();
        gfc.Init(s => { if (!s.Contains('\\')) Log(s); }, s => errors.Add(s));
        gfc.SelectedDlc = gfc.DlcNameList.Last();
        Log($"init done: {gfc.DlcNameList.Count} dlc, ybn {gfc.YbnDict.Count}, ymap {gfc.YmapDict.Count}, ydr {gfc.YdrDict.Count}, ydd {gfc.YddDict.Count}, yft {gfc.YftDict.Count}, init errors {errors.Count}");
        BoundsMaterialTypes.Init(gfc);
        var rpf = gfc.RpfMan;


        // interiors (local-space bounds) and togglable map-data groups from manifests
        var interiorBounds = new HashSet<uint>();
        var groupOfBound = new Dictionary<uint, string>();
        var groupOfYmap = new Dictionary<uint, (string name, ushort flags, uint hours)>();
        foreach (var man in gfc.AllManifests)
        {
            if (man.Interiors != null)
                foreach (var it in man.Interiors)
                    if (it.Bounds != null) foreach (var b in it.Bounds) interiorBounds.Add(b);
            if (man.MapDataGroups != null)
                foreach (var g in man.MapDataGroups)
                {
                    groupOfYmap[g.Name] = (Name(g.Name), g.Flags, g.HoursOnOff);
                    if (g.Bounds != null) foreach (var b in g.Bounds) groupOfBound[b] = Name(g.Name);
                }
        }

        var boundsItems = new Dictionary<uint, BoundsStoreItem>();
        var mapNodes = new Dictionary<uint, MapDataStoreNode>();
        foreach (var cf in gfc.AllCacheFiles)
        {
            foreach (var it in cf.AllBoundsStoreItems) boundsItems[it.Name] = it;
            foreach (var n in cf.AllMapNodes) mapNodes[n.Name] = n;
        }
        Log($"cache: {boundsItems.Count} bounds items, {mapNodes.Count} map nodes, {interiorBounds.Count} interior bounds, {groupOfYmap.Count} map groups");

        // ---- static exterior ybns ----
        int nYbn = 0;
        foreach (var it in boundsItems.Values.OrderBy(i => (uint)i.Name))
        {
            if (interiorBounds.Contains(it.Name)) continue;
            if (!Overlap2D(it.Min, it.Max, x0, x1, y0, y1)) continue;
            if (!gfc.YbnDict.TryGetValue(it.Name, out var entry)) continue;
            if (entry.NameLower.Contains('@')) continue; // hi@ = weapon-only detail duplicate, ma@ = no type flags
            var ybn = rpf.GetFile<YbnFile>(entry);
            var m = new LocalMesh();
            BoundWalker.Walk(ybn.Bounds, Matrix.Identity, 0, 0, m);
            var rec = new Dictionary<string, object>
            {
                ["kind"] = "ybn",
                ["name"] = entry.Name,
                ["source"] = entry.Path,
                ["layer"] = it.Layer,
                ["map_group"] = groupOfBound.TryGetValue(it.Name, out var gname) ? gname : null,
                ["cache_min"] = V3(it.Min), ["cache_max"] = V3(it.Max),
            };
            Append(m, v => v, rec);
            nYbn++;
        }
        Log($"ybn: {nYbn} files, {TriMat.Count} tris");

        // ---- entities from ymaps ----
        var ymapCache = new Dictionary<uint, YmapFile>();
        YmapFile LoadYmap(uint h)
        {
            if (ymapCache.TryGetValue(h, out var y)) return y;
            var e = gfc.GetYmapEntry(h);
            y = e == null ? null : rpf.GetFile<YmapFile>(e);
            ymapCache[h] = y;
            return y;
        }
        string ScriptedReason(uint h)
        {
            for (int depth = 0; h != 0 && depth < 8; depth++)
            {
                var y = LoadYmap(h);
                if (y == null) return null;
                if (y.IsScripted) return Name(h);
                h = y._CMapData.parent;
            }
            return null;
        }

        var drawableCache = new Dictionary<uint, (LocalMesh mesh, string asset, string source)>();
        (LocalMesh, string, string) PropMesh(Archetype a)
        {
            if (drawableCache.TryGetValue(a.Hash, out var c)) return c;
            var m = new LocalMesh();
            string asset = null, source = null;
            var at = a._BaseArchetypeDef.assetType;
            if (a.DrawableDict != 0 && gfc.YddDict.TryGetValue(a.DrawableDict, out var dde))
            {
                var ydd = rpf.GetFile<YddFile>(dde);
                if (ydd?.Dict != null && ydd.Dict.TryGetValue(a.Hash, out var d) && d.Bound != null)
                { BoundWalker.Walk(d.Bound, Matrix.Identity, 0, 0, m); asset = "ydd"; source = dde.Path; }
            }
            else if (gfc.YdrDict.TryGetValue(a.Hash, out var dre))
            {
                var ydr = rpf.GetFile<YdrFile>(dre);
                if (ydr?.Drawable?.Bound != null) { BoundWalker.Walk(ydr.Drawable.Bound, Matrix.Identity, 0, 0, m); asset = "ydr"; source = dre.Path; }
            }
            else if (gfc.YftDict.TryGetValue(a.Hash, out var fte))
            {
                var yft = rpf.GetFile<YftFile>(fte);
                var fb = yft?.Fragment?.PhysicsLODGroup?.PhysicsLOD1?.Bound;
                var db = yft?.Fragment?.Drawable?.Bound;
                if (fb != null) { BoundWalker.Walk(fb, Matrix.Identity, 0, 0, m); asset = "yft_physics"; source = fte.Path; }
                else if (db != null) { BoundWalker.Walk(db, Matrix.Identity, 0, 0, m); asset = "yft_drawable"; source = fte.Path; }
            }
            c = (m, asset, source);
            drawableCache[a.Hash] = c;
            return c;
        }

        const float margin = 60f;
        int nYmaps = 0, nEnt = 0, nEntKept = 0, nNoArch = 0, nNoColl = 0, nShort = 0, nLod = 0, nFlag4 = 0, nPhysDict = 0;
        var scaledEnts = 0;
        int nYmapsScripted = 0, nYmapsGroup = 0, nSuperseded = 0;
        var noColl = new Dictionary<string, int>();
        var placements = new List<Dictionary<string, object>>();
        foreach (var node in mapNodes.Values.OrderBy(n => (uint)n.Name))
        {
            if (!Overlap2D(node.entitiesExtentsMin, node.entitiesExtentsMax, x0 - margin, x1 + margin, y0 - margin, y1 + margin)) continue;
            // cache nodes of files superseded by DLC (e.g. dt1_00_strm_0 -> hei_dt1_00_strm_0) are not in YmapDict
            if (!gfc.YmapDict.ContainsKey(node.Name)) { nSuperseded++; continue; }
            var ymap = LoadYmap(node.Name);
            if (ymap?.RootEntities == null) continue;
            nYmaps++;
            var scripted = ScriptedReason(node.Name);
            string ymapName = Name(node.Name);
            string ymapGroup = groupOfYmap.TryGetValue(node.Name, out var gi) ? gi.name : null;
            if (scripted != null) nYmapsScripted++;
            if (ymapGroup != null) nYmapsGroup++;
            foreach (var ent in ymap.RootEntities)
            {
                if (ent.IsMlo) continue;
                var p = ent.Position;
                if (p.X < x0 - margin || p.X > x1 + margin || p.Y < y0 - margin || p.Y > y1 + margin) continue;
                nEnt++;
                var cd = ent._CEntityDef;
                if (cd.lodLevel != rage__eLodType.LODTYPES_DEPTH_HD && cd.lodLevel != rage__eLodType.LODTYPES_DEPTH_ORPHANHD) { nLod++; continue; }
                var arch = gfc.GetArchetype(cd.archetypeName);
                if (arch == null) { nNoArch++; continue; }
                var bd = arch._BaseArchetypeDef;
                placements.Add(new Dictionary<string, object>
                {
                    ["name"] = arch.Name, ["ymap"] = ymapName, ["scripted"] = scripted, ["map_group"] = ymapGroup,
                    ["position"] = V3(p), ["rotation_xyzw"] = new[] { ent.Orientation.X, ent.Orientation.Y, ent.Orientation.Z, ent.Orientation.W },
                    ["scale_xy_z"] = new[] { cd.scaleXY, cd.scaleZ }, ["entity_flags"] = cd.flags, ["archetype_flags"] = bd.flags,
                    ["bb_min"] = V3(bd.bbMin), ["bb_max"] = V3(bd.bbMax), ["bs_centre"] = V3(bd.bsCentre), ["bs_radius"] = bd.bsRadius,
                    ["lod_dist"] = cd.lodDist, ["asset_type"] = bd.assetType.ToString(),
                });
                if ((cd.flags & 4) != 0) { nFlag4++; continue; }
                if (arch._BaseArchetypeDef.physicsDictionary != 0) nPhysDict++;
                var (mesh, asset, source) = PropMesh(arch);
                if (mesh.TriCount == 0)
                {
                    nNoColl++;
                    var key = arch.Name + " physdict=" + (arch._BaseArchetypeDef.physicsDictionary != 0 ? Name(arch._BaseArchetypeDef.physicsDictionary) + (gfc.YbnDict.ContainsKey(arch._BaseArchetypeDef.physicsDictionary) ? "(ybn)" : "(missing)") : "-") + " asset=" + asset;
                    noColl[key] = noColl.TryGetValue(key, out var nc) ? nc + 1 : 1;
                    continue;
                }
                var ori = ent.Orientation;
                Func<Vector3, Vector3> xf = v => p + Vector3.Transform(v, ori);
                float zmin = float.MaxValue, zmax = float.MinValue;
                foreach (var v in mesh.V) { var w = xf(v); zmin = Math.Min(zmin, w.Z); zmax = Math.Max(zmax, w.Z); }
                if (zmax - zmin < minPropHeight) { nShort++; continue; }
                if (Math.Abs(cd.scaleXY - 1) > 1e-3 || Math.Abs(cd.scaleZ - 1) > 1e-3) scaledEnts++;
                var rec = new Dictionary<string, object>
                {
                    ["kind"] = "entity",
                    ["name"] = arch.Name,
                    ["source"] = source,
                    ["asset"] = asset,
                    ["ymap"] = ymapName,
                    ["ymap_source"] = ymap.RpfFileEntry?.Path,
                    ["scripted"] = scripted,
                    ["map_group"] = ymapGroup,
                    ["position"] = V3(p),
                    ["rotation_xyzw"] = new[] { ori.X, ori.Y, ori.Z, ori.W },
                    ["scale_xy_z"] = new[] { cd.scaleXY, cd.scaleZ },
                    ["entity_flags"] = cd.flags,
                    ["archetype_flags"] = arch._BaseArchetypeDef.flags,
                    ["lod_level"] = cd.lodLevel.ToString(),
                    ["physics_dictionary"] = arch._BaseArchetypeDef.physicsDictionary != 0 ? Name(arch._BaseArchetypeDef.physicsDictionary) : null,
                };
                Append(mesh, xf, rec);
                nEntKept++;
            }
        }
        Log($"ymaps scripted {nYmapsScripted}, in map groups {nYmapsGroup}, superseded cache nodes skipped {nSuperseded}");
        Log($"ymaps {nYmaps}, entities in region {nEnt}, kept {nEntKept}, lod-skipped {nLod}, flag4 {nFlag4}, no-archetype {nNoArch}, no-collision {nNoColl}, shorter-than-{minPropHeight} {nShort}, scaled {scaledEnts}, physdict {nPhysDict}, unhandled bound parts {BoundWalker.Unhandled}");

        File.WriteAllText(Path.Combine(outDir, "entities.json"), JsonSerializer.Serialize(placements));
        File.WriteAllLines(Path.Combine(outDir, "no_collision_archetypes.txt"), noColl.OrderByDescending(k => k.Value).Select(k => $"{k.Value}\t{k.Key}"));
        Npz.Write(Path.Combine(outDir, "collision.npz"), new List<(string, string, int[], byte[])>
        {
            Npz.F32("vertices", Verts, 3),
            Npz.I32("triangles", Tris, 3),
            Npz.I32("tri_record", TriRec, 1),
            Npz.U8("tri_material", TriMat),
            Npz.U16("tri_material_flags", TriMatFlags),
            Npz.U32("tri_type_flags", TriTypeFlags),
            Npz.U32("tri_include_flags", TriIncludeFlags),
            Npz.U8("tri_prim", TriPrim),
            Npz.U8("prim_kind", PrimKind),
            Npz.F32("prim_a", PrimA, 3),
            Npz.F32("prim_b", PrimB, 3),
            Npz.F32("prim_radius", PrimR, 1),
            Npz.U8("prim_material", PrimMat),
            Npz.U32("prim_type_flags", PrimTypeFlags),
            Npz.I32("prim_record", PrimRec, 1),
        });
        var index = new Dictionary<string, object>
        {
            ["format"] = "trevorswing-gta-collision-v1",
            ["game"] = "GTA V Enhanced 1.0.1158.13",
            ["region_xy"] = new[] { x0, x1, y0, y1 },
            ["min_prop_height"] = minPropHeight,
            ["selected_dlc"] = gfc.SelectedDlc,
            ["dlc_count"] = gfc.DlcNameList.Count,
            ["materials"] = BoundsMaterialTypes.Materials.Select(mm => mm.Name).ToArray(),
            ["prim_kinds"] = Enum.GetNames(typeof(Prim)),
            ["type_flag_bits"] = GtaArchetypeFlags,
            ["map_groups"] = groupOfYmap.Values.Select(g => new Dictionary<string, object> { ["name"] = g.name, ["flags"] = g.flags, ["hours_on_off"] = g.hours }).ToArray(),
            ["stats"] = new Dictionary<string, object>
            {
                ["ybn_files"] = nYbn, ["ymaps"] = nYmaps, ["ymaps_scripted"] = nYmapsScripted, ["ymaps_in_map_groups"] = nYmapsGroup, ["superseded_map_nodes_skipped"] = nSuperseded, ["entities_in_region"] = nEnt, ["entities_kept"] = nEntKept,
                ["entities_lod_skipped"] = nLod, ["entities_flag4_skipped"] = nFlag4, ["entities_no_archetype"] = nNoArch,
                ["entities_no_collision"] = nNoColl, ["entities_too_short"] = nShort, ["entities_scaled"] = scaledEnts,
                ["archetypes_with_physics_dictionary"] = nPhysDict, ["unhandled_bound_parts"] = BoundWalker.Unhandled,
                ["vertices"] = Verts.Count / 3, ["triangles"] = TriMat.Count, ["init_errors"] = errors.Count,
            },
            ["records"] = Records,
        };
        File.WriteAllText(Path.Combine(outDir, "index.json"), JsonSerializer.Serialize(index, new JsonSerializerOptions { WriteIndented = false }));
        File.WriteAllLines(Path.Combine(outDir, "init_errors.txt"), errors);
        Log($"wrote {Verts.Count / 3} verts, {TriMat.Count} tris, {Records.Count} records to {outDir}");
        return 0;
    }
}
