using System;
using System.IO;
using System.Linq;
using CodeWalker.GameFiles;

// MoVE network (.mrf) tool for GTA V Enhanced, on CodeWalker.Core (~/Games/tools/CodeWalker).
//   mrftool list <gta_dir>                          every .mrf: size and RPF path
//   mrftool grep <gta_dir> <hex u32>...             .mrf files whose raw data contain all the given u32 values (LE)
//   mrftool dump <gta_dir> <name> <out_dir>         <name>.mrf raw, CodeWalker XML, tree and state DOT graphs
//   mrftool clipnames <gta_dir> <path substring>    clip short names and dictionary names of every .ycd under the path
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
                Console.WriteLine($"{e.Path} nodes={mrf.AllNodes.Length}");
                return 0;
            }
        }
        throw new ArgumentException(args[0]);
    }
}
