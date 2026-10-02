using System;
using System.Collections.Generic;
using System.Linq;
using System.Reflection;
using System.Text.RegularExpressions;
using System.Xml;
using CodeWalker.GameFiles;

// The RPFs GTA story mode mounts, and CodeWalker's file dictionaries rebuilt from them.
// CodeWalker's InitDlc skips patchday27ng and applies every content change set of every DLC, the MP map (GROUP_MAP)
// included. Story mode mounts each DLC's RPF dataFiles that are not disabled, then runs the change set groups of
// setup2.xml except GROUP_MAP (entering MP) and GROUP_ON_DEMAND (scripts). Groups run for all DLCs in turn, DLCs in
// setup2.xml order; a file name in a later RPF replaces the same name in an earlier one.
static class StoryMode
{
    static readonly string[] Groups = {
        "GROUP_STARTUP", "GROUP_EARLY_ON", "GROUP_TITLEUPDATE_STARTUP", "GROUP_UPDATE_DLC_PATCH",
        "GROUP_UPDATE_DLC_METADATA", "GROUP_UPDATE_STREAMING", "GROUP_UPDATE_TEXT", "GROUP_UPDATE_WEAPON_PATCH",
        "GROUP_POST_DLC_PATCH" };
    static readonly HashSet<string> NotRun = new HashSet<string> { "GROUP_MAP", "GROUP_ON_DEMAND" };

    // The RPFs in the order GTA registers their files with the streaming stores (docs/re-gta/bounds.md, Slots): title
    // update images.meta's RPF_FILE_PRE_INSTALL items, then its other items, then the RPFs mounted from DLC packs in
    // the reverse of their mount order.
    public static List<RpfFile> ImageOrder;

    public static void Apply(GameFileCache gfc)
    {
        var rpf = gfc.RpfMan;
        var active = new List<KeyValuePair<string, RpfFile>>();
        void Mount(string key, RpfFile f) { active.RemoveAll(kv => kv.Key == key); active.Add(new KeyValuePair<string, RpfFile>(key, f)); }

        // Base title, keyed as CodeWalker's InitActiveMapRpfFiles does (x64?.rpf/levels/... -> x64/levels/...).
        foreach (var b in gfc.BaseRpfs)
        {
            var p = b.Path.Replace('\\', '/');
            int s = p.IndexOf('/');
            Mount(p == "common.rpf" ? "common" : s > 0 ? "x64" + p.Substring(s) : p, b);
        }
        Mount("update/update.rpf", rpf.FindRpfFile("update\\update.rpf"));

        RpfFile Physical(string file, DlcSetupFile setup)
        {
            var dev = setup.deviceName.ToLowerInvariant();
            // <device>CRC: is the same pack, mounted a second time for the files MP checksums.
            var kpath = GameFileCache.GetDlcPlatformPath(file).Replace(dev + "crc:", dev + ":");
            foreach (var pack in new[] { setup.DlcFile }.Concat(setup.DlcSubpacks ?? new List<RpfFile>()))
            {
                var p = kpath.Replace(dev + ":", pack.Path).Replace("x64:", pack.Path + "\\x64").Replace('/', '\\');
                if (rpf.FindRpfFile(p) != null) return rpf.FindRpfFile(gfc.GetDlcPatchedPath(p));
            }
            throw new Exception($"{setup.DlcFile.Path}: no RPF for {file}");
        }

        // content.xml items with a platform attribute without x64 (console-only _bvh RPFs); CodeWalker's parser drops it.
        var consoleOnly = new HashSet<string>();
        foreach (var setup in gfc.DlcSetupFiles)
        {
            var xml = rpf.GetFileXml(gfc.GetDlcPatchedPath(setup.DlcFile.Path + "\\" + setup.datFile));
            foreach (XmlNode n in xml.SelectNodes("//*[@platform]"))
                if (!n.Attributes["platform"].Value.Split('|').Contains("x64"))
                    consoleOnly.Add(GameFileCache.GetDlcPlatformPath((n.SelectSingleNode("filename") ?? n).InnerText));
        }

        foreach (var setup in gfc.DlcSetupFiles)
            foreach (var kv in setup.ContentFile.RpfDataFiles)
                if (!kv.Value.disabled && !consoleOnly.Contains(kv.Key)) Mount(kv.Key, Physical(kv.Value.filename, setup));

        var cacheFiles = new List<string>();
        var runs = new Dictionary<string, int>();
        foreach (var setup in gfc.DlcSetupFiles)
            foreach (var g in setup.contentChangeSetGroups)
                if (!Groups.Contains(g.NameHash) && !NotRun.Contains(g.NameHash))
                    throw new Exception($"{setup.DlcFile.Path}: change set group {g.NameHash} not placed in story mode's order");
        foreach (var group in Groups)
            foreach (var setup in gfc.DlcSetupFiles)
            {
                var content = setup.ContentFile;
                var dlc = setup.DlcFile.Path.Split('\\')[^2].ToLowerInvariant();
                // patchday26ng defines CCS_PATCHDAY26_NG_INIT twice (neither enables an RPF).
                foreach (var cs in setup.contentChangeSetGroups.Where(g => g.NameHash == group).SelectMany(g => g.ContentChangeSets)
                    .SelectMany(name => content.contentChangeSets.Where(c => string.Equals(c.changeSetName, name, StringComparison.OrdinalIgnoreCase))))
                {
                    var name = cs.changeSetName;
                    if (cs.mapChangeSetData != null && cs.mapChangeSetData.Count != 0)
                        throw new Exception($"{dlc}: change set {name} in {group} has map change set data");
                    foreach (var f in cs.filesToDisable ?? new List<string>())
                        active.RemoveAll(kv => kv.Key == GameFileCache.GetDlcPlatformPath(f));
                    foreach (var f in cs.filesToEnable ?? new List<string>())
                        if (!consoleOnly.Contains(GameFileCache.GetDlcPlatformPath(f)) && content.RpfDataFiles.TryGetValue(GameFileCache.GetDlcPlatformPath(f), out var df))
                            Mount(GameFileCache.GetDlcPlatformPath(f), Physical(df.filename, setup));
                    if (cs.useCacheLoader)
                        cacheFiles.Add(gfc.GetDlcPatchedPath($"{setup.DlcFile.Path}\\x64\\data\\cacheloaderdata_dlc\\{dlc}_{JenkHash.GenHash(cs.changeSetName.ToLowerInvariant())}_cache_y.dat"));
                    runs[group] = runs.GetValueOrDefault(group) + 1;
                }
            }

        // Every RPF outside the DLC packs, then each DLC's dlc*.rpf and the mounted RPFs (with the RPFs inside them) in
        // mount order, so CodeWalker's last-wins dictionaries pick the file GTA streams.
        static bool InPack(RpfFile f) => f.Path.Contains("\\dlcpacks\\", StringComparison.OrdinalIgnoreCase)
            || f.Path.StartsWith("update\\update.rpf\\dlc_patch\\", StringComparison.OrdinalIgnoreCase);
        var all = gfc.AllRpfs.Where(f => !InPack(f)).ToList();
        var seen = new HashSet<RpfFile>(all);
        var mounted = new List<RpfFile>();
        void Add(RpfFile f) { if (!seen.Add(f)) return; all.Add(f); mounted.Add(f); foreach (var c in f.Children ?? new List<RpfFile>()) Add(c); }
        foreach (var setup in gfc.DlcSetupFiles)
            foreach (var pack in new[] { setup.DlcFile }.Concat(setup.DlcSubpacks ?? new List<RpfFile>()))
                if (seen.Add(pack)) all.Add(pack);
        foreach (var kv in active) Add(kv.Value);

        var basePath = all.Where(f => Regex.IsMatch(f.Path, @"^x64[a-z]\.rpf\\", RegexOptions.IgnoreCase))
            .ToLookup(f => f.Path.Substring(f.Path.IndexOf('\\') + 1).ToLowerInvariant());
        var images = rpf.GetFileXml("update\\update.rpf\\common\\data\\levels\\gta5\\images.meta")
            .SelectNodes("//Item").Cast<XmlNode>()
            .Select(n => (file: n["filename"].InnerText, type: n["fileType"].InnerText)).ToList();
        foreach (var im in images)
            if (im.type != "RPF_FILE" && im.type != "RPF_FILE_PRE_INSTALL") throw new Exception($"images.meta {im.file}: fileType {im.type}");
        RpfFile Image(string file) => basePath[file.Replace("platform:/", "").Replace('/', '\\').ToLowerInvariant()].Single();
        ImageOrder = images.Where(im => im.type == "RPF_FILE_PRE_INSTALL").Concat(images.Where(im => im.type == "RPF_FILE"))
            .Select(im => Image(im.file)).Concat(Enumerable.Reverse(mounted)).ToList();

        gfc.ActiveMapRpfFiles = active.ToDictionary(kv => kv.Key, kv => kv.Value);
        gfc.DlcCacheFileList = cacheFiles;
        typeof(GameFileCache).GetProperty("AllRpfs").SetValue(gfc, all);
        foreach (var init in new[] { "InitGlobalDicts", "InitMapDicts", "InitManifestDicts", "InitGtxds", "InitMapCaches", "InitArchetypeDicts" })
            typeof(GameFileCache).GetMethod(init, BindingFlags.NonPublic | BindingFlags.Instance).Invoke(gfc, null);

        Program.Rep.Set("story_mode", new Dictionary<string, object> {
            ["active_rpfs"] = active.Count, ["rpfs"] = all.Count, ["rpfs_skipped"] = gfc.RpfMan.AllRpfs.Count - all.Count,
            ["cache_files"] = cacheFiles.Count, ["change_sets_run"] = runs });
        Program.Log($"story mode: {active.Count} mounted RPFs, {all.Count} of {gfc.RpfMan.AllRpfs.Count} RPFs indexed, {cacheFiles.Count} cache files");
    }
}
