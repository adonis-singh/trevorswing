using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using CodeWalker.GameFiles;
using SharpDX;

// First-launch importer: reads the player's GTA V Enhanced RPFs through CodeWalker.Core and writes the engine cache
// (world.tsc, drawables.tsc, textures.tsc, collision.tsc, timecycle.tsc, heightmap.tsc, fxtextures.tsc, import_report.json) for a
// world-space XY region.
// Usage: tsimport <gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax> <exe_dump> <outfit.json>
//        (outfit.json: the player ped and its components, engine/tools/gta_outfit.py; writes peds.tsc too)
//        tsimport --timecycle <gta_dir> <out_dir> <exe_dump>   (rewrites timecycle.tsc only)
//        tsimport --paths <gta_dir> <out_dir>                  (writes paths.tsc only)
//        tsimport --heightmap <gta_dir> <out_dir>              (writes heightmap.tsc only)
//        tsimport --fx-textures <gta_dir> <out_dir>            (writes fxtextures.tsc only)
//        tsimport --files <gta_dir> <out_dir>                  (writes files/ only: what GTA's boot reads, Files.cs)
//        tsimport --collision <gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax>
//                                     (world.tsc, collision.tsc and empty drawables.tsc/textures.tsc: what the Phase 1 host's map queries read)
static class Program
{
    public static GameFileCache Gfc;
    public static RpfManager Rpf;
    public static Report Rep = new Report();
    public static readonly DateTime T0 = DateTime.Now;
    public static void Log(string s) => Console.WriteLine($"[{(DateTime.Now - T0).TotalSeconds,7:F1}s] {s}");
    public static string Name(uint h) { var s = JenkIndex.TryGetString(h); return string.IsNullOrEmpty(s) ? "0x" + h.ToString("X8") : s; }

    static void Init(string gta)
    {
        GTA5Keys.GenerateV2(File.ReadAllBytes(Path.Combine(gta, "GTA5_Enhanced.exe")), null);
        GTA5Keys.LoadFromPath(gta, true, Convert.ToBase64String(GTA5Keys.PC_AES_KEY));
        // A DLC name that is not in dlclist makes InitDlc visit every DLC (and fill DlcSubpacks), which StoryMode needs.
        Gfc = new GameFileCache(8L * 1024 * 1024 * 1024, 3600, gta, true, "__all__", false, "");
        Gfc.LoadVehicles = false; Gfc.LoadPeds = true; Gfc.LoadAudio = false;
        var initErrors = new List<string>();
        Gfc.Init(s => { if (!s.Contains('\\')) Log(s); }, s => initErrors.Add(s));
        Gfc.SelectedDlc = Gfc.DlcNameList.Last();
        StoryMode.Apply(Gfc);
        BoundsMaterialTypes.Init(Gfc);
        Rpf = Gfc.RpfMan;
        Rep.Set("init", new Dictionary<string, object> {
            ["dlc_count"] = Gfc.DlcNameList.Count, ["ymap"] = Gfc.YmapDict.Count, ["ydr"] = Gfc.YdrDict.Count,
            ["ydd"] = Gfc.YddDict.Count, ["yft"] = Gfc.YftDict.Count, ["ybn"] = Gfc.YbnDict.Count, ["ytd"] = Gfc.YtdDict.Count,
            ["errors"] = initErrors.Count });
        Log($"init: {Gfc.DlcNameList.Count} dlc, init errors {initErrors.Count}");
        if (initErrors.Count != 0) throw new Exception("CodeWalker init errors: " + string.Join("; ", initErrors.Take(10)));
    }

    // Diagnostic: which texture dictionaries anywhere in the game contain the given texture names.
    // Usage: tsimport --find-textures <gta_dir> <out.tsv> name...
    static int FindTextures(string gta, string outPath, string[] names)
    {
        Init(gta);
        var want = names.ToDictionary(n => JenkHash.GenHash(n.ToLowerInvariant()), n => n);
        var hits = new System.Collections.Concurrent.ConcurrentBag<string>();
        var entries = Gfc.YtdDict.Values.ToList();
        int done = 0;
        var broken = new List<string>();
        foreach (var e in entries)
        {
            YtdFile y;
            try { y = Rpf.GetFile<YtdFile>(e); }
            catch (Exception ex) { broken.Add($"{e.Path}\tBROKEN\t{ex.Message}"); continue; }
            var hs = y?.TextureDict?.TextureNameHashes?.data_items;
            if (hs != null) foreach (var h in hs) if (want.TryGetValue(h, out var n)) hits.Add($"{n}\t{e.Path}");
            if (++done % 5000 == 0) Log($"scanned {done}/{entries.Count}");
        }
        var found = hits.Select(h => h.Split('\t')[0]).ToHashSet();
        File.WriteAllLines(outPath, hits.OrderBy(h => h).Concat(want.Values.Where(n => !found.Contains(n)).Select(n => $"{n}\tNOT_FOUND")).Concat(broken));
        Log($"{found.Count}/{want.Count} names found in {entries.Count} ytds, {broken.Count} ytds failed to parse");
        return 0;
    }

    static int Main(string[] args)
    {
        if (args[0] == "--find-textures") return FindTextures(args[1], args[2], args.Skip(3).ToArray());
        if (args[0] == "--find-files")
        {
            // Diagnostic: every archive entry (active or not) whose name matches, and whether the active dictionaries use it.
            Init(args[1]);
            var want = args.Skip(2).Select(n => n.ToLowerInvariant()).ToHashSet();
            foreach (var r in Rpf.AllRpfs)
                foreach (var e in r.AllEntries)
                    if (want.Contains(e.NameLower) && e is RpfFileEntry fe)
                        Console.WriteLine($"{e.NameLower}\t{e.Path}\tactive_ytd={(Gfc.YtdDict.TryGetValue(fe.ShortNameHash, out var a) && a == fe)}");
            return 0;
        }
        if (args[0] == "--list")
        {
            // Diagnostic: every archive entry whose path contains the substring, with its size (resources: and their
            // system / graphics page flags).
            Init(args[1]);
            var sub = args[2].ToLowerInvariant();
            foreach (var r in Rpf.AllRpfs)
                foreach (var e in r.AllEntries)
                    if (e is RpfFileEntry fe && e.Path.ToLowerInvariant().Contains(sub))
                        Console.WriteLine($"{e.Path}\t{fe.FileSize}\t{fe.GetType().Name}" + (fe is RpfResourceFileEntry re
                            ? $"\tsystem {re.SystemFlags.Value:x8} {re.SystemSize}\tgraphics {re.GraphicsFlags.Value:x8} {re.GraphicsSize}" : ""));
            return 0;
        }
        if (args[0] == "--extract")
        {
            // Diagnostic: writes the (decrypted, decompressed) bytes of the entries whose path contains the substring.
            Init(args[1]);
            var sub = args[2].ToLowerInvariant();
            var dst = args[3];
            foreach (var r in Rpf.AllRpfs)
                foreach (var e in r.AllEntries)
                    if (e is RpfFileEntry fe && e.Path.ToLowerInvariant().Contains(sub))
                    {
                        var data = r.ExtractFile(fe);
                        if (data == null) { Console.WriteLine($"FAILED {e.Path}"); continue; }
                        var p = Path.Combine(dst, e.Path.Replace('\\', '/'));
                        Directory.CreateDirectory(Path.GetDirectoryName(p));
                        File.WriteAllBytes(p, data);
                        Console.WriteLine($"{e.Path}\t{data.Length}");
                    }
            return 0;
        }
        if (args[0] == "--bounds-near")
        {
            // Diagnostic: static bounds store items and MLO instances within r of (x, y), with interior / map-group membership.
            Init(args[1]);
            float x = float.Parse(args[2]), y = float.Parse(args[3]), r = float.Parse(args[4]);
            var interiors = new Dictionary<uint, string>();
            foreach (var man in Gfc.AllManifests)
                if (man.Interiors != null)
                    foreach (var it in man.Interiors)
                        if (it.Bounds != null) foreach (var b in it.Bounds) interiors[b] = Name(it.Interior.Name);
            foreach (var cf in Gfc.AllCacheFiles)
                foreach (var it in cf.AllBoundsStoreItems)
                    if (it.Min.X <= x + r && it.Max.X >= x - r && it.Min.Y <= y + r && it.Max.Y >= y - r)
                        Console.WriteLine($"bound\t{Name(it.Name)}\t{it.Min}\t{it.Max}\tlayer={it.Layer}\tinterior={(interiors.TryGetValue(it.Name, out var n) ? n : "-")}\tactive_ybn={(Gfc.YbnDict.TryGetValue(it.Name, out var e) ? e.Path : "-")}");
            foreach (var kv in Gfc.YmapDict)
            {
                var ym = Rpf.GetFile<YmapFile>(kv.Value);
                if (ym?.AllEntities == null) continue;
                foreach (var e in ym.AllEntities)
                    if (e.IsMlo && Math.Abs(e.Position.X - x) < r && Math.Abs(e.Position.Y - y) < r)
                        Console.WriteLine($"mlo\t{e.Name}\t{e.Position}\tymap={kv.Value.Path}\tscripted={ym.IsScripted}");
            }
            return 0;
        }
        if (args[0] == "--entities-at")
        {
            // Diagnostic: per point, every entity of every .ymap in the archives (mounted by story mode or not) whose
            // archetype box (MLOs: the rooms' boxes) holds it in xy and within 15 m in z, with its ymap, whether
            // story mode's YmapDict uses that file, the ymap's scripted flag and map group, and the archetype's bound.
            Init(args[1]);
            var pts = new List<Vector3>();
            for (int i = 2; i + 2 < args.Length; i += 3) pts.Add(new Vector3(float.Parse(args[i]), float.Parse(args[i + 1]), float.Parse(args[i + 2])));
            var groups = new Dictionary<uint, string>();
            foreach (var man in Gfc.AllManifests)
                if (man.MapDataGroups != null) foreach (var g in man.MapDataGroups) groups[g.Name] = Name(g.Name);
            BoundingBox Box(Vector3 mn, Vector3 mx, Quaternion q, Vector3 t) => BoundingBox.FromPoints(new BoundingBox(mn, mx).GetCorners().Select(c => t + Vector3.Transform(c, q)).ToArray());
            foreach (var r in Rpf.AllRpfs)
                foreach (var fe in r.AllEntries.OfType<RpfFileEntry>().Where(e => e.NameLower.EndsWith(".ymap")))
                {
                    YmapFile ym;
                    try { ym = Rpf.GetFile<YmapFile>(fe); } catch { continue; }
                    if (ym?.AllEntities == null) continue;
                    uint yh = JenkHash.GenHash(fe.NameLower[..^5]);
                    bool active = Gfc.YmapDict.TryGetValue(yh, out var ae) && ae == fe;
                    foreach (var e in ym.AllEntities)
                    {
                        var a = Gfc.GetArchetype(e._CEntityDef.archetypeName);
                        if (a == null) continue;
                        BoundingBox wb;
                        if (a is MloArchetype ma)
                        {
                            var rooms = (ma.rooms ?? Array.Empty<MCMloRoomDef>()).Where(rm => rm._Data.bbMin != rm._Data.bbMax).ToArray();
                            if (rooms.Length == 0) continue;
                            wb = Box(rooms.Select(rm => rm._Data.bbMin).Aggregate(Vector3.Min), rooms.Select(rm => rm._Data.bbMax).Aggregate(Vector3.Max), e.Orientation, e.Position);
                        }
                        else wb = Box(a.BBMin * e.Scale, a.BBMax * e.Scale, e.Orientation, e.Position);
                        foreach (var p in pts)
                        {
                            if (p.X < wb.Minimum.X || p.X > wb.Maximum.X || p.Y < wb.Minimum.Y || p.Y > wb.Maximum.Y || p.Z < wb.Minimum.Z - 15 || p.Z > wb.Maximum.Z + 15) continue;
                            if (e._CEntityDef.lodLevel is not (rage__eLodType.LODTYPES_DEPTH_HD or rage__eLodType.LODTYPES_DEPTH_ORPHANHD)) continue;
                            string bound = a is MloArchetype ? "mlo" : DrawableImport.Find(a).bound?.GetType().Name ?? "none";
                            Console.WriteLine($"point {p}\t{a.Name}\t{fe.Path}\tactive={active}\tscripted={ym.IsScripted}\tgroup={(groups.TryGetValue(yh, out var gn) ? gn : "-")}\tlod={e._CEntityDef.lodLevel}\tbound={bound}\tbox {wb.Minimum} {wb.Maximum}");
                        }
                    }
                }
            return 0;
        }
        if (args[0] == "--ybn-plane")
        {
            // Diagnostic: per geometry child of every ybn whose path contains the substring, the vertices with |y - Y| < tol.
            Init(args[1]);
            var sub = args[2].ToLowerInvariant();
            float py = float.Parse(args[3]), tol = float.Parse(args[4]);
            foreach (var r in Rpf.AllRpfs)
                foreach (var e in r.AllEntries)
                    if (e is RpfFileEntry fe && e.Path.ToLowerInvariant().Contains(sub) && e.NameLower.EndsWith(".ybn"))
                    {
                        var ybn = Rpf.GetFile<YbnFile>(fe);
                        var ch = (ybn.Bounds as BoundComposite)?.Children?.data_items ?? new[] { ybn.Bounds };
                        for (int i = 0; i < ch.Length; i++)
                            if (ch[i] is BoundGeometry g)
                            {
                                var vs = g.Vertices.Select(v => v + g.CenterGeom).Where(v => Math.Abs(v.Y - py) < tol).ToArray();
                                Console.WriteLine($"{e.Path}\tchild {i}\t{g.Vertices.Length} verts\t{vs.Length} on plane" +
                                                  (vs.Length > 0 ? $"\tz {vs.Min(v => v.Z)}..{vs.Max(v => v.Z)}\tx {vs.Min(v => v.X)}..{vs.Max(v => v.X)}" : ""));
                            }
                    }
            return 0;
        }
        if (args[0] == "--ped")
        {
            // Diagnostic: drawables.tsc, textures.tsc and peds.tsc holding only the player ped, in <out_dir>.
            Init(args[1]);
            Directory.CreateDirectory(args[2]);
            new DrawableImport(Path.Combine(args[2], "drawables.tsc"), Path.Combine(args[2], "textures.tsc"))
                .Run(new WorldImport(new Region(0, 0, 0, 0)), null, di => new PedImport(args[3], Path.Combine(args[2], "peds.tsc")).Run(di));
            Rep.Write(Path.Combine(args[2], "import_report_ped.json"));
            Log($"ped written; failures {Rep.FailureCount}");
            return 0;
        }
        if (args[0] == "--clips")
        {
            // tsimport --clips <gta_dir> <out_dir> <dict|file.ycd>...: writes <out_dir>/clips.tsc.
            Init(args[1]);
            var ci = new ClipImport(Path.Combine(args[2], "clips.tsc"));
            foreach (var d in args.Skip(3)) ci.Add(d);
            ci.Finish();
            Rep.Write(Path.Combine(args[2], "import_report_clips.json"));
            Log("clips written");
            return 0;
        }
        if (args[0] == "--paths")
        {
            // tsimport --paths <gta_dir> <out_dir>: writes <out_dir>/paths.tsc (every nodes<area>.ynd).
            Init(args[1]);
            Directory.CreateDirectory(args[2]);
            var pi = new PathsImport(Path.Combine(args[2], "paths.tsc"));
            pi.Run();
            pi.Finish();
            Rep.Write(Path.Combine(args[2], "import_report_paths.json"));
            Log("paths written");
            return 0;
        }
        if (args[0] == "--vehicles")
        {
            // tsimport --vehicles <gta_dir> <out_dir>: writes <out_dir>/vehicles.tsc (handling.meta, engine/importer/Vehicles.cs).
            Init(args[1]);
            Directory.CreateDirectory(args[2]);
            new VehicleImport(Path.Combine(args[2], "vehicles.tsc")).Run();
            Rep.Write(Path.Combine(args[2], "import_report_vehicles.json"));
            return 0;
        }
        if (args[0] == "--vehmodels")
        {
            // tsimport --vehmodels <gta_dir> <out_dir> <model>...: drawables.tsc/textures.tsc with only these vehicles
            // and <out_dir>/vehmodels.tsc (engine/importer/VehicleModels.cs).
            Init(args[1]);
            Directory.CreateDirectory(args[2]);
            new DrawableImport(Path.Combine(args[2], "drawables.tsc"), Path.Combine(args[2], "textures.tsc"))
                .Run(new WorldImport(new Region(0, 0, 0, 0)), null, di => new VehicleModelImport(Path.Combine(args[2], "vehmodels.tsc"), args.Skip(3).ToArray()).Run(di));
            Rep.Write(Path.Combine(args[2], "import_report_vehmodels.json"));
            return 0;
        }
        if (args[0] == "--timecycle")
        {
            Init(args[1]);
            new TimecycleImport(Path.Combine(args[2], "timecycle.tsc"), args[3]).Run();
            Rep.Write(Path.Combine(args[2], "import_report_timecycle.json"));
            Log($"timecycle written; failures {Rep.FailureCount}");
            return 0;
        }
        if (args[0] == "--heightmap")
        {
            Init(args[1]);
            new HeightmapImport(Path.Combine(args[2], "heightmap.tsc")).Run();
            Log("heightmap written");
            return 0;
        }
        if (args[0] == "--fx-textures")
        {
            Init(args[1]);
            new FxTextureImport(Path.Combine(args[2], "fxtextures.tsc")).Run();
            Log("fx textures written");
            return 0;
        }
        if (args[0] == "--cloudhats")
        {
            Init(args[1]);
            new CloudHatImport(Path.Combine(args[2], "cloudhats.tsc")).Run();
            Log("cloud hats written");
            return 0;
        }
        if (args[0] == "--files")
        {
            Init(args[1]);
            FilesImport.Run(args[2]);
            return 0;
        }
        if (args[0] == "--collision")
        {
            Init(args[1]);
            var dir = args[2];
            var r = new Region(float.Parse(args[3]), float.Parse(args[4]), float.Parse(args[5]), float.Parse(args[6]));
            Directory.CreateDirectory(dir);
            var w = new WorldImport(r);
            w.Run();
            Log($"world: {w.Ymaps.Count} ymaps, {w.Entities.Count} entities, {w.Archetypes.Count} archetypes");
            var ci = new CollisionImport(Path.Combine(dir, "collision.tsc"));
            ci.RunStatic(w, r);
            ci.RunInteriors(w);
            ci.RunWater(r);
            Log("static collision done");
            DrawableImport.RunBounds(w, ci);
            Log("prop collision done");
            ci.Finish();
            w.Write(Path.Combine(dir, "world.tsc"));
            // No drawables or textures: the files exist (tse::Cache maps every file) with empty sections.
            new DrawableImport(Path.Combine(dir, "drawables.tsc"), Path.Combine(dir, "textures.tsc")).Finish();
            Rep.Set("region_xy", new[] { r.X0, r.X1, r.Y0, r.Y1 });
            Rep.Set("entity_margin", Region.Margin);
            Rep.Set("game", "GTA V Enhanced 1.0.1158.13");
            Rep.Set("format_version", CacheFile.Version);
            Rep.Set("seconds", (DateTime.Now - T0).TotalSeconds);
            Rep.Write(Path.Combine(dir, "import_report.json"));
            Log($"done; failures total {Rep.FailureCount}");
            return 0;
        }
        if (args[0] == "--sky")
        {
            Init(args[1]);
            new SkyImport(Path.Combine(args[2], "sky.tsc")).Run();
            Log("sky dome written");
            return 0;
        }
        var gta = args[0]; var outDir = args[1];
        var region = new Region(float.Parse(args[2]), float.Parse(args[3]), float.Parse(args[4]), float.Parse(args[5]));
        Directory.CreateDirectory(outDir);

        Init(gta);

        var world = new WorldImport(region);
        world.Run();
        Log($"world: {world.Ymaps.Count} ymaps, {world.Entities.Count} entities, {world.Archetypes.Count} archetypes");

        var collision = new CollisionImport(Path.Combine(outDir, "collision.tsc"));
        collision.RunStatic(world, region);
        collision.RunInteriors(world);
        collision.RunWater(region);
        Log("static collision done");
        new DrawableImport(Path.Combine(outDir, "drawables.tsc"), Path.Combine(outDir, "textures.tsc"))
            .Run(world, collision, di =>
            {
                new PedImport(args[7], Path.Combine(outDir, "peds.tsc")).Run(di);
                new VehicleModelImport(Path.Combine(outDir, "vehmodels.tsc"), VehicleModelImport.EngineModels()).Run(di);
            });
        Log("drawables + textures + prop collision + player ped + vehicles written");
        collision.Finish();

        world.Write(Path.Combine(outDir, "world.tsc"));
        Log("world written");

        new TimecycleImport(Path.Combine(outDir, "timecycle.tsc"), args[6]).Run();
        Log("timecycle written");

        new HeightmapImport(Path.Combine(outDir, "heightmap.tsc")).Run();
        Log("heightmap written");

        new FxTextureImport(Path.Combine(outDir, "fxtextures.tsc")).Run();
        Log("fx textures written");

        FilesImport.Run(outDir);

        Rep.Set("region_xy", new[] { region.X0, region.X1, region.Y0, region.Y1 });
        Rep.Set("entity_margin", Region.Margin);
        Rep.Set("game", "GTA V Enhanced 1.0.1158.13");
        Rep.Set("format_version", CacheFile.Version);
        Rep.Set("seconds", (DateTime.Now - T0).TotalSeconds);
        Rep.Write(Path.Combine(outDir, "import_report.json"));
        Log($"done; failures total {Rep.FailureCount}");
        return 0;
    }
}

sealed class Region
{
    public const float Margin = 60f;  // same margin as the Phase 1 collision extraction (volumes/cwextract)
    public readonly float X0, X1, Y0, Y1;
    public Region(float x0, float x1, float y0, float y1) { X0 = x0; X1 = x1; Y0 = y0; Y1 = y1; }
    public bool ContainsWithMargin(Vector3 p) => p.X >= X0 - Margin && p.X <= X1 + Margin && p.Y >= Y0 - Margin && p.Y <= Y1 + Margin;
    public bool Overlaps(Vector3 mn, Vector3 mx) => mx.X >= X0 && mn.X <= X1 && mx.Y >= Y0 && mn.Y <= Y1;
    public bool OverlapsWithMargin(Vector3 mn, Vector3 mx) =>
        mx.X >= X0 - Margin && mn.X <= X1 + Margin && mx.Y >= Y0 - Margin && mn.Y <= Y1 + Margin;
}

// Import report: counts per stage and every failure with its reason. Failures are expected to be 0 or explained.
sealed class Report
{
    readonly Dictionary<string, object> root = new Dictionary<string, object>();
    readonly Dictionary<string, List<string>> failures = new Dictionary<string, List<string>>();
    readonly Dictionary<string, Dictionary<string, long>> counters = new Dictionary<string, Dictionary<string, long>>();
    public int FailureCount => failures.Values.Sum(l => l.Count);
    public void Set(string k, object v) => root[k] = v;
    public void Fail(string category, string item)
    {
        if (!failures.TryGetValue(category, out var l)) failures[category] = l = new List<string>();
        l.Add(item);
    }
    public void Count(string group, string key, long n = 1)
    {
        if (!counters.TryGetValue(group, out var d)) counters[group] = d = new Dictionary<string, long>();
        d[key] = d.TryGetValue(key, out var c) ? c + n : n;
    }
    public void Write(string path)
    {
        root["counts"] = counters.ToDictionary(k => k.Key, k => (object)k.Value.OrderByDescending(x => x.Value).ToDictionary(x => x.Key, x => x.Value));
        root["failure_counts"] = failures.ToDictionary(k => k.Key, k => k.Value.Count);
        root["failures"] = failures.ToDictionary(k => k.Key, k => (object)k.Value.Take(2000).ToList());
        File.WriteAllText(path, JsonSerializer.Serialize(root, new JsonSerializerOptions { WriteIndented = true }));
    }
}
