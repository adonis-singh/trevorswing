using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using CodeWalker.GameFiles;
using SharpDX;

// First-launch importer: reads the player's GTA V Enhanced RPFs through CodeWalker.Core and writes the engine cache
// (world.tsc, drawables.tsc, textures.tsc, collision.tsc, timecycle.tsc, import_report.json) for a world-space XY region.
// Usage: tsimport <gta_dir> <out_dir> <xmin> <xmax> <ymin> <ymax> <exe_dump>
//        tsimport --timecycle <gta_dir> <out_dir> <exe_dump>   (rewrites timecycle.tsc only)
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
        // A DLC name that is not in dlclist makes CodeWalker mount every DLC in order (same as volumes/cwextract).
        Gfc = new GameFileCache(8L * 1024 * 1024 * 1024, 3600, gta, true, "__all__", false, "");
        Gfc.LoadVehicles = false; Gfc.LoadPeds = false; Gfc.LoadAudio = false;
        var initErrors = new List<string>();
        Gfc.Init(s => { if (!s.Contains('\\')) Log(s); }, s => initErrors.Add(s));
        Gfc.SelectedDlc = Gfc.DlcNameList.Last();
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
            // Diagnostic: every archive entry whose path contains the substring, with its size.
            Init(args[1]);
            var sub = args[2].ToLowerInvariant();
            foreach (var r in Rpf.AllRpfs)
                foreach (var e in r.AllEntries)
                    if (e is RpfFileEntry fe && e.Path.ToLowerInvariant().Contains(sub))
                        Console.WriteLine($"{e.Path}\t{fe.FileSize}\t{fe.GetType().Name}");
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
        if (args[0] == "--timecycle")
        {
            Init(args[1]);
            new TimecycleImport(Path.Combine(args[2], "timecycle.tsc"), args[3]).Run();
            Rep.Write(Path.Combine(args[2], "import_report_timecycle.json"));
            Log($"timecycle written; failures {Rep.FailureCount}");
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
        Log("static collision done");
        new DrawableImport(Path.Combine(outDir, "drawables.tsc"), Path.Combine(outDir, "textures.tsc")).Run(world, collision);
        Log("drawables + textures + prop collision written");
        collision.Finish();

        world.Write(Path.Combine(outDir, "world.tsc"));
        Log("world written");

        new TimecycleImport(Path.Combine(outDir, "timecycle.tsc"), args[6]).Run();
        Log("timecycle written");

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
