using System;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;
using CodeWalker.GameFiles;

// Vehicle data tool for GTA V Enhanced, on CodeWalker.Core (~/Games/tools/CodeWalker).
//   vehtool list <gta_dir> <path regex>              every archive entry whose lowercase path matches: size and path
//   vehtool extract <gta_dir> <path regex> <out_dir> extracted file data (decrypted, decompressed), named by RPF path;
//                                                    prints size, path and, for resources, system and graphics page flags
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

    static RpfFileEntry[] Match(RpfManager m, string pattern)
    {
        var re = new Regex(pattern);
        return m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>().Where(e => re.IsMatch(e.Path.ToLowerInvariant()))
            .ToArray();
    }

    static int Main(string[] args)
    {
        var m = Rpfs(args[1]);
        var entries = Match(m, args[2]);
        switch (args[0])
        {
            case "list":
                foreach (var e in entries) Console.WriteLine($"{e.GetFileSize()}\t{e.Path}");
                return 0;
            case "extract":
                Directory.CreateDirectory(args[3]);
                foreach (var e in entries)
                {
                    var data = e.File.ExtractFile(e) ?? throw new Exception("extract failed: " + e.Path);
                    var name = e.Path.ToLowerInvariant().Replace('\\', '_').Replace('/', '_');
                    File.WriteAllBytes(Path.Combine(args[3], name), data);
                    var flags = e is RpfResourceFileEntry r ? $"\t{r.SystemFlags.Value:x8}\t{r.GraphicsFlags.Value:x8}" : "";
                    Console.WriteLine($"{data.Length}\t{e.Path}{flags}");
                }
                return 0;
        }
        throw new Exception("unknown command " + args[0]);
    }
}
