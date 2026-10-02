using System;
using System.IO;
using System.Linq;
using CodeWalker.GameFiles;

// MoVE network (.mrf) tool for GTA V Enhanced, on CodeWalker.Core (~/Games/tools/CodeWalker).
//   mrftool list <gta_dir>                          every .mrf: size and RPF path
//   mrftool grep <gta_dir> <hex u32>...             .mrf files whose raw data contain all the given u32 values (LE)
//   mrftool dump <gta_dir> <name> <out_dir>         <name>.mrf raw, CodeWalker XML, tree and state DOT graphs
//   mrftool clipnames <gta_dir> <path substring>    clip short names and dictionary names of every .ycd under the path
//   mrftool clipinfo <gta_dir> <dict>...            joaat-keyed clip durations, tags and properties of the named clip dictionaries
//   mrftool clipsets <gta_dir>                      every clip set: `clipset <set> <dictionary> <fallback set or 0> {<move network flag>}`,
//                                                   from the clip_sets.ymt/.xml files in RPF load order (later ones win)
//   mrftool findclip <gta_dir> <hex clip hash>...   every .ycd holding a clip whose short name has one of the hashes
//   mrftool extract <gta_dir> <path substring> <out_dir>   every RPF file whose path contains the substring
static class Program
{
    static RpfManager Rpfs(string gta)
    {
        GTA5Keys.GenerateV2(File.ReadAllBytes(Path.Combine(gta, "GTA5_Enhanced.exe")), null);
        GTA5Keys.LoadFromPath(gta, true, Convert.ToBase64String(GTA5Keys.PC_AES_KEY));
        var m = new RpfManager();
        m.Init(gta, true, _ => { }, e => Console.Error.WriteLine("rpf error: " + e));
        return m;
    }

    static RpfFileEntry[] Mrfs(RpfManager m) =>
        m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>().Where(e => e.NameLower.EndsWith(".mrf")).ToArray();

    static string Attrs(ClipProperty p) => string.Join(" ",
        (p.Attributes?.data_items ?? Array.Empty<ClipPropertyAttribute>()).Select(a => a switch
        {
            ClipPropertyAttributeBool b => $"{(uint)a.NameHash:x8}={b.Value}",
            ClipPropertyAttributeFloat f => $"{(uint)a.NameHash:x8}={f.Value:R}",
            ClipPropertyAttributeInt i => $"{(uint)a.NameHash:x8}={i.Value}",
            ClipPropertyAttributeHashString h => $"{(uint)a.NameHash:x8}=#{(uint)h.Value:x8}",
            _ => $"{(uint)a.NameHash:x8}=?{a.Type}",
        }));

    static bool Contains(byte[] d, uint v)
    {
        for (int i = 0; i + 4 <= d.Length; i++)
            if (BitConverter.ToUInt32(d, i) == v) return true;
        return false;
    }

    static int Main(string[] args)
    {
        var m = Rpfs(args[1]);
        switch (args[0])
        {
            case "list":
                foreach (var e in Mrfs(m)) Console.WriteLine($"{e.GetFileSize()}\t{e.Path}");
                return 0;
            case "grep":
            {
                var want = args.Skip(2).Select(a => Convert.ToUInt32(a, 16)).ToArray();
                foreach (var e in Mrfs(m))
                {
                    var d = m.GetFileData(e.Path);
                    int n = want.Count(w => Contains(d, w));
                    if (n > 0) Console.WriteLine($"{n}/{want.Length}\t{e.Path}");
                }
                return 0;
            }
            case "clipnames":
            {
                var names = new System.Collections.Generic.SortedSet<string>();
                foreach (var e in m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>()
                             .Where(x => x.NameLower.EndsWith(".ycd") && x.Path.ToLowerInvariant().Contains(args[2])))
                {
                    var y = m.GetFile<YcdFile>(e);
                    foreach (var c in y?.ClipMapEntries ?? Array.Empty<ClipMapEntry>())
                        if (c.Clip?.ShortName != null) names.Add(c.Clip.ShortName);
                    names.Add(Path.GetFileNameWithoutExtension(e.Name));
                }
                foreach (var n in names) Console.WriteLine(n);
                return 0;
            }
            case "clipinfo":
            {
                // clip <dict> <clip> <duration s>; tag <dict> <clip> <tag> <start phase> <end phase> {<attr>=<value>};
                // prop <dict> <clip> <property> {<attr>=<value>}
                foreach (var dict in args.Skip(2))
                {
                    var e = m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>()
                        .Last(x => x.NameLower == dict.ToLowerInvariant() + ".ycd");
                    var y = m.GetFile<YcdFile>(e);
                    uint dh = JenkHash.GenHash(dict.ToLowerInvariant());
                    foreach (var c in y.ClipMapEntries)
                    {
                        uint ch = JenkHash.GenHash(c.Clip.ShortName.ToLowerInvariant());
                        float dur = c.Clip switch
                        {
                            ClipAnimation a => (a.EndTime - a.StartTime) / a.Rate,
                            ClipAnimationList l => l.Duration,
                            _ => throw new InvalidDataException(c.Clip.GetType().Name),
                        };
                        Console.WriteLine($"clip {dh:x8} {ch:x8} {dur:R} {c.Clip.ShortName}");
                        foreach (var t in c.Clip.Tags?.AllTags ?? Array.Empty<ClipTag>())
                            Console.WriteLine($"tag {dh:x8} {ch:x8} {(uint)t.NameHash:x8} {t.StartPhase:R} {t.EndPhase:R} {Attrs(t)}");
                        foreach (var p in c.Clip.Properties?.AllProperties ?? Array.Empty<ClipProperty>())
                            Console.WriteLine($"prop {dh:x8} {ch:x8} {(uint)p.NameHash:x8} {Attrs(p)}");
                    }
                }
                return 0;
            }
            case "clipsets":
            {
                uint Hash(string s) => s.StartsWith("hash_") ? Convert.ToUInt32(s[5..], 16)
                                     : s.Length == 0 ? 0 : JenkHash.GenHash(s.ToLowerInvariant());
                var sets = new System.Collections.Generic.SortedDictionary<uint, (uint dict, uint fallback, string flags)>();
                foreach (var e in m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>()
                             .Where(x => x.NameLower == "clip_sets.ymt" || x.NameLower == "clip_sets.xml"))
                {
                    var data = m.GetFileData(e.Path);
                    string xml;
                    if (e.NameLower.EndsWith(".ymt"))
                    {
                        var pso = new PsoFile();
                        pso.Load(data);
                        xml = PsoXml.GetXml(pso);
                    }
                    else xml = System.Text.Encoding.UTF8.GetString(data);
                    var doc = System.Xml.Linq.XDocument.Parse(xml.TrimStart('\uFEFF'));
                    foreach (var s in doc.Descendants("Item").Where(i => ((string)i.Attribute("type") ?? "").StartsWith("fwClipSet")))
                        sets[Hash((string)s.Attribute("key"))] =
                            (Hash((string)s.Element("clipDictionaryName")), Hash((string)s.Element("fallbackId")),
                             string.Concat((s.Element("moveNetworkFlags")?.Elements("Item") ?? Enumerable.Empty<System.Xml.Linq.XElement>())
                                 .Select(f => $" {Hash((string)f):x8}")));
                }
                foreach (var (k, v) in sets) Console.WriteLine($"clipset {k:x8} {v.dict:x8} {v.fallback:x8}{v.flags}");
                return 0;
            }
            case "findclip":
            {
                var want = args.Skip(2).Select(a => Convert.ToUInt32(a, 16)).ToHashSet();
                foreach (var e in m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>()
                             .Where(x => x.NameLower.EndsWith(".ycd")))
                {
                    var y = m.GetFile<YcdFile>(e);
                    foreach (var c in y?.ClipMapEntries ?? Array.Empty<ClipMapEntry>())
                        if (c.Clip?.ShortName != null && want.Contains(JenkHash.GenHash(c.Clip.ShortName.ToLowerInvariant())))
                            Console.WriteLine($"{JenkHash.GenHash(c.Clip.ShortName.ToLowerInvariant()):x8} {Path.GetFileNameWithoutExtension(e.Name)} {c.Clip.ShortName} {e.Path}");
                }
                return 0;
            }
            case "dump":
            {
                var e = Mrfs(m).Last(x => x.NameLower == args[2].ToLowerInvariant() + ".mrf");
                var d = m.GetFileData(e.Path);
                var mrf = new MrfFile();
                mrf.Load(d, e);
                Directory.CreateDirectory(args[3]);
                string b = Path.Combine(args[3], args[2]);
                File.WriteAllBytes(b + ".mrf", d);
                File.WriteAllText(b + ".mrf.xml", MrfXml.GetXml(mrf));
                File.WriteAllText(b + ".tree.dot", mrf.DebugTreeGraph ?? "");
                File.WriteAllText(b + ".state.dot", mrf.DebugStateGraph ?? "");
                // raw node flags (bits the XML drops, e.g. N-way bits 7..18 = per-child immutable mask): <type> <name> <flags>
                File.WriteAllLines(b + ".flags", mrf.AllNodes.OfType<MrfNodeWithFlagsBase>()
                    .Select(n => $"{n.NodeType} {(uint)n.Name.Hash:x8} {n.Flags:x8}"));
                Console.WriteLine($"{e.Path} nodes={mrf.AllNodes.Length}");
                return 0;
            }
            case "extract":
            {
                Directory.CreateDirectory(args[3]);
                foreach (var e in m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>()
                             .Where(x => x.Path.ToLowerInvariant().Contains(args[2])))
                {
                    var o = Path.Combine(args[3], e.Path.Replace('\\', '_'));
                    File.WriteAllBytes(o, m.GetFileData(e.Path));
                    Console.WriteLine(o);
                }
                return 0;
            }
        }
        throw new ArgumentException(args[0]);
    }
}
