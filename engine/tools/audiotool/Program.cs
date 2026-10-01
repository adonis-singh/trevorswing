using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using CodeWalker.GameFiles;
using SharpDX;

// GTA V audio data through CodeWalker.Core (docs/re-gta/audio.md).
// Usage: audiotool survey <gta_dir> <out.json> <xmin> <xmax> <ymin> <ymax>
//   every .rel file with its item counts by type; the ambient zones, rules and static emitters around the region;
//   the sound trees under them down to the wave containers.
static class Program
{
    static readonly DateTime T0 = DateTime.Now;
    static void Log(string s) => Console.WriteLine($"[{(DateTime.Now - T0).TotalSeconds,7:F1}s] {s}");
    static string Name(uint h) { var s = JenkIndex.TryGetString(h); return string.IsNullOrEmpty(s) ? "0x" + h.ToString("X8") : s; }
    static float[] V(Vector3 v) => new[] { v.X, v.Y, v.Z };

    static GameFileCache Init(string gta)
    {
        GTA5Keys.GenerateV2(File.ReadAllBytes(Path.Combine(gta, "GTA5_Enhanced.exe")), null);
        GTA5Keys.LoadFromPath(gta, true, Convert.ToBase64String(GTA5Keys.PC_AES_KEY));
        var gfc = new GameFileCache(2L * 1024 * 1024 * 1024, 3600, gta, true, "__all__", false, "");
        gfc.LoadArchetypes = false; gfc.LoadVehicles = false; gfc.LoadPeds = false; gfc.LoadAudio = true;
        var errors = new List<string>();
        gfc.Init(s => { if (!s.Contains('\\')) Log(s); }, s => errors.Add(s));
        if (errors.Count != 0) throw new Exception("CodeWalker init errors: " + string.Join("; ", errors.Take(10)));
        return gfc;
    }

    static int Main(string[] args)
    {
        if (args.Length == 7 && args[0] == "survey")
            return Survey(args[1], args[2], float.Parse(args[3]), float.Parse(args[4]), float.Parse(args[5]), float.Parse(args[6]));
        if (args.Length == 3 && args[0] == "export")
            return Export(args[1], args[2]);
        Console.Error.WriteLine("usage: audiotool survey <gta_dir> <out.json> <xmin> <xmax> <ymin> <ymax>\n" +
                                "       audiotool export <gta_dir> <out_dir>");
        return 2;
    }

    // Every .rel file as stored, in CodeWalker's load order (audio_rel.rpf, update.rpf, then the active DLC rpfs),
    // as <out_dir>/<n>.rel, plus <out_dir>/manifest.json with each file's path, type and sizes.
    static int Export(string gta, string outDir)
    {
        var gfc = Init(gta);
        Directory.CreateDirectory(outDir);
        var manifest = new List<Dictionary<string, object>>();
        foreach (var (f, n) in gfc.AudioDatRelFiles.Select((f, n) => (f, n)))
        {
            File.WriteAllBytes(Path.Combine(outDir, $"{n}.rel"), f.RawFileData);
            manifest.Add(new Dictionary<string, object> {
                ["file"] = $"{n}.rel", ["path"] = f.RpfFileEntry.Path, ["type"] = (uint)f.RelType,
                ["type_name"] = f.RelType.ToString(), ["data_length"] = f.DataLength, ["objects"] = f.IndexCount });
        }
        File.WriteAllText(Path.Combine(outDir, "manifest.json"),
                          JsonSerializer.Serialize(manifest, new JsonSerializerOptions { WriteIndented = true }));
        Log($"{manifest.Count} rel files, {manifest.Sum(m => (long)(uint)m["data_length"])} data bytes -> {outDir}");
        return 0;
    }

    static int Survey(string gta, string outPath, float xmin, float xmax, float ymin, float ymax)
    {
        var gfc = Init(gta);
        var files = gfc.AudioDatRelFiles.Select(f => new Dictionary<string, object> {
            ["path"] = f.RpfFileEntry?.Path, ["type"] = f.RelType.ToString(), ["items"] = f.RelDatas.Length,
            ["by_type"] = f.RelDatas.GroupBy(d => d.GetType().Name).OrderByDescending(g => g.Count())
                                    .ToDictionary(g => g.Key, g => g.Count()) }).ToList();
        Log($"{files.Count} rel files, {gfc.AudioGameDict.Count} game items, {gfc.AudioSoundsDict.Count} sounds");

        bool Near(Vector3 c, Vector3 size) =>
            c.X + size.Length() >= xmin && c.X - size.Length() <= xmax && c.Y + size.Length() >= ymin && c.Y - size.Length() <= ymax;
        var game = gfc.AudioGameDict.Values;
        var zones = game.OfType<Dat151AmbientZone>().Where(z => Near(z.ActivationZoneCentre, z.ActivationZoneSize)).ToList();
        var emitters = game.OfType<Dat151StaticEmitter>().Where(e => Near(e.Position, new Vector3(e.MaxDistance))).ToList();
        var ruleNames = zones.SelectMany(z => z.Rules ?? Array.Empty<MetaHash>()).Select(h => (uint)h).Distinct().ToList();
        var rules = ruleNames.Select(h => gfc.AudioGameDict.TryGetValue(h, out var d) ? d as Dat151AmbientRule : null).ToList();

        // Sound trees: every sound reachable from the rules, the zones' directional ambiences and the emitters.
        var soundTypes = new Dictionary<string, int>();
        var containers = new Dictionary<string, int>();
        var seen = new HashSet<uint>();
        int missing = 0;
        void Walk(uint h)
        {
            if (h == 0 || !seen.Add(h)) return;
            if (!gfc.AudioSoundsDict.TryGetValue(h, out var d)) { missing++; return; }
            var t = d is Dat54Sound s ? s.Type.ToString() : d.GetType().Name;
            soundTypes[t] = soundTypes.GetValueOrDefault(t) + 1;
            if (d is RelSound rs)
            {
                foreach (var c in rs.AudioContainers ?? Array.Empty<MetaHash>()) containers[Name(c)] = containers.GetValueOrDefault(Name(c)) + 1;
                foreach (var c in rs.ChildSoundsHashes ?? Array.Empty<MetaHash>()) Walk(c);
            }
        }
        foreach (var r in rules.Where(r => r != null)) Walk(r.ChildSound);
        foreach (var z in zones) foreach (var a in z.DirAmbiences ?? Array.Empty<Dat151AmbientZone.DirAmbience>()) Walk(a.Name);
        foreach (var e in emitters) Walk(e.ChildSound);

        var report = new Dictionary<string, object> {
            ["region_xy"] = new[] { xmin, xmax, ymin, ymax },
            ["rel_files"] = files,
            ["counts"] = new Dictionary<string, int> {
                ["ambient_zones"] = game.OfType<Dat151AmbientZone>().Count(), ["ambient_rules"] = game.OfType<Dat151AmbientRule>().Count(),
                ["static_emitters"] = game.OfType<Dat151StaticEmitter>().Count(), ["zone_lists"] = game.OfType<Dat151AmbientZoneList>().Count(),
                ["zones_in_region"] = zones.Count, ["rules_in_region"] = rules.Count(r => r != null), ["rules_missing"] = rules.Count(r => r == null),
                ["emitters_in_region"] = emitters.Count, ["sounds_reached"] = seen.Count - missing, ["sounds_missing"] = missing },
            ["sound_types"] = soundTypes.OrderByDescending(p => p.Value).ToDictionary(p => p.Key, p => p.Value),
            ["containers"] = containers.OrderByDescending(p => p.Value).ToDictionary(p => p.Key, p => p.Value),
            ["zone_lists"] = game.OfType<Dat151AmbientZoneList>().Select(l => new Dictionary<string, object> {
                ["name"] = Name(l.NameHash), ["zones"] = l.ZoneCount }).ToList(),
            ["zones"] = zones.Select(z => new Dictionary<string, object> {
                ["name"] = Name(z.NameHash), ["flags"] = z.Flags.Value, ["shape"] = z.Shape.ToString(),
                ["activation"] = new Dictionary<string, object> { ["centre"] = V(z.ActivationZoneCentre), ["size"] = V(z.ActivationZoneSize),
                    ["offset"] = V(z.ActivationZonePostRotationOffset), ["scale"] = V(z.ActivationZoneSizeScale), ["angle"] = z.ActivationZoneRotationAngle },
                ["positioning"] = new Dictionary<string, object> { ["centre"] = V(z.PositioningZoneCentre), ["size"] = V(z.PositioningZoneSize),
                    ["offset"] = V(z.PositioningZonePostRotationOffset), ["scale"] = V(z.PositioningZoneSizeScale), ["angle"] = z.PositioningZoneRotationAngle },
                ["built_up"] = z.BuiltUpFactor, ["ped_density"] = new[] { z.MinPedDensity, z.MaxPedDensity },
                ["ped_density_tod"] = Name(z.PedDensityTOD), ["wind"] = new[] { z.MinWindInfluence, z.MaxWindInfluence },
                ["environment_rule"] = Name(z.EnvironmentRule), ["audio_scene"] = Name(z.AudioScene),
                ["ped_walla"] = Name(z.PedWallaSettings), ["rules_to_play"] = z.NumRulesToPlay,
                ["rules"] = (z.Rules ?? Array.Empty<MetaHash>()).Select(h => Name(h)).ToList(),
                ["dir_ambiences"] = (z.DirAmbiences ?? Array.Empty<Dat151AmbientZone.DirAmbience>()).Select(a => new object[] { Name(a.Name), a.Volume }).ToList(),
            }).ToList(),
            ["rules"] = rules.Where(r => r != null).Select(r => new Dictionary<string, object> {
                ["name"] = Name(r.NameHash), ["flags"] = r.Flags.Value, ["position"] = V(r.Position), ["sound"] = Name(r.ChildSound),
                ["category"] = Name(r.Category), ["weight"] = r.Weight, ["dist"] = new[] { r.MinDist, r.MaxDist },
                ["minutes"] = new[] { r.MinTimeMinutes, r.MaxTimeMinutes }, ["repeat"] = new[] { r.MinRepeatTime, r.MinRepeatTimeVariance },
                ["spawn_height"] = r.SpawnHeight, ["explicit_spawn"] = r.ExplicitSpawn.ToString(),
                ["instances"] = new[] { r.MaxLocalInstances, r.MaxGlobalInstances }, ["bank"] = new object[] { r.DynamicBankID, r.DynamicSlotType },
                ["conditions"] = (r.Conditions ?? Array.Empty<Dat151AmbientRule.Condition>())
                    .Select(c => new object[] { Name(c.Name), c.Value, c.ConditionType, c.BankLoading }).ToList(),
            }).ToList(),
            ["emitters"] = emitters.Select(e => new Dictionary<string, object> {
                ["name"] = Name(e.NameHash), ["flags"] = e.Flags.Value, ["position"] = V(e.Position), ["sound"] = Name(e.ChildSound),
                ["radio"] = Name(e.RadioStation), ["dist"] = new[] { e.MinDistance, e.MaxDistance }, ["volume"] = e.EmittedVolume,
                ["minutes"] = new[] { e.MinTimeMinutes, e.MaxTimeMinutes }, ["interior"] = Name(e.Interior),
            }).ToList(),
        };
        File.WriteAllText(outPath, JsonSerializer.Serialize(report, new JsonSerializerOptions { WriteIndented = true }));
        Log($"{zones.Count} zones, {rules.Count} rules, {emitters.Count} emitters, {seen.Count - missing} sounds, {containers.Count} containers -> {outPath}");
        return 0;
    }
}
