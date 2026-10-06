using System;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Xml;
using CodeWalker.GameFiles;

// Clip dictionary (.ycd) and RPF tool for GTA V Enhanced, on CodeWalker.Core (the build in ~/Games/tools/CodeWalker).
//   ycdtool list   <gta_dir> <dict>                 clips of <dict>.ycd from the game RPFs
//   ycdtool export <gta_dir> <dict> <out_dir>       <dict>.ycd (re-saved RSC7 resource) + <dict>.ycd.xml
//   ycdtool import <in.ycd.xml> <out.ycd>           XML -> resource
//   ycdtool info   <file.ycd>                       clips of a loose .ycd
//   ycdtool xml    <file.ycd> <out.xml>             loose .ycd -> XML
//   ycdtool find / extract / skeleton               see Main
//   ycdtool rpf    <out.rpf> <OPEN|NONE|NG> <archive_path>=<file> ...   new RPF; archive_path may contain '/'
//   ycdtool add    <gta_dir> <rpf rel. to gta_dir> <nested rpf inside it | .> <file>...   writes into the game RPF
//   ycdtool toxml  <gta_dir> <out_dir> <archive path>...  game resources/metas (.ydd .ytd .ymt ...) as CodeWalker XML
//                                                     (+ its textures as .dds in <out_dir>/<name>/)
//   ycdtool fromxml <in.<ext>.xml> <out file>         CodeWalker XML -> the file, resources written in Enhanced's
//                                                     gen9 layout (ydd 159, ytd 5; shaders by ShadersGen9Conversion.xml)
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

    static RpfFileEntry Find(RpfManager m, string dict)
    {
        string name = dict.ToLowerInvariant() + ".ycd";
        var hits = m.AllRpfs.SelectMany(r => r.AllEntries ?? new()).OfType<RpfFileEntry>().Where(e => e.NameLower == name).ToList();
        if (hits.Count == 0) throw new Exception("not found: " + name);
        foreach (var h in hits) Console.WriteLine("found " + h.Path);
        return hits.Last();
    }

    static void Print(YcdFile y)
    {
        Console.WriteLine($"clips={y.ClipMapEntries.Length} anims={y.AnimMapEntries.Length}");
        foreach (var c in y.ClipMapEntries.OrderBy(c => c.Clip?.ShortName))
        {
            string extra = c.Clip is ClipAnimation ca
                ? $" start={ca.StartTime:0.###} end={ca.EndTime:0.###} frames={ca.Animation?.Frames} dur={ca.Animation?.Duration:0.###}"
                : " " + c.Clip?.GetType().Name;
            Console.WriteLine($"  {c.Clip?.ShortName}{extra}");
        }
    }

    static string F(float v) => v.ToString("R", System.Globalization.CultureInfo.InvariantCulture);

    // Bones in skeleton order: tag (the bone id clips address), parent index, flags, local bind TRS; plus the
    // skeleton's own bind (Transformations) and inverse bind matrices, row-major as stored.
    static void WriteSkeleton(Skeleton s, string source, string outPath)
    {
        var sb = new System.Text.StringBuilder();
        sb.Append("{\"source\": \"").Append(source.Replace("\\", "/")).Append("\", \"bones\": [\n");
        var bones = s.Bones.Items;
        for (int i = 0; i < bones.Length; i++)
        {
            var b = bones[i];
            sb.Append($"  {{\"index\": {b.Index}, \"name\": \"{b.Name}\", \"tag\": {b.Tag}, \"parent\": {b.ParentIndex}, " +
                      $"\"next_sibling\": {b.NextSiblingIndex}, \"flags\": {(int)b.Flags}, " +
                      $"\"t\": [{F(b.Translation.X)}, {F(b.Translation.Y)}, {F(b.Translation.Z)}], " +
                      $"\"r\": [{F(b.Rotation.X)}, {F(b.Rotation.Y)}, {F(b.Rotation.Z)}, {F(b.Rotation.W)}], " +
                      $"\"s\": [{F(b.Scale.X)}, {F(b.Scale.Y)}, {F(b.Scale.Z)}]");
            string Mat(SharpDX.Matrix mm) => "[" + string.Join(", ", mm.ToArray().Select(F)) + "]";
            if (s.Transformations != null) sb.Append($", \"bind\": {Mat(s.Transformations[i])}");
            if (s.TransformationsInverted != null) sb.Append($", \"inv_bind\": {Mat(s.TransformationsInverted[i])}");
            sb.Append(i + 1 < bones.Length ? "},\n" : "}\n");
        }
        sb.Append("]}\n");
        File.WriteAllText(outPath, sb.ToString());
        Console.WriteLine($"wrote {outPath}: {bones.Length} bones");
    }

    static int Main(string[] a)
    {
        switch (a[0])
        {
            case "list":
            {
                var m = Rpfs(a[1]);
                Print(m.GetFile<YcdFile>(Find(m, a[2])));
                return 0;
            }
            case "export":
            {
                var m = Rpfs(a[1]);
                var e = Find(m, a[2]);
                Directory.CreateDirectory(a[3]);
                var y = m.GetFile<YcdFile>(e);
                File.WriteAllBytes(Path.Combine(a[3], e.Name), y.Save());
                File.WriteAllText(Path.Combine(a[3], e.Name + ".xml"), YcdXml.GetXml(y));
                Print(y);
                return 0;
            }
            case "import":
            {
                var doc = new XmlDocument();
                doc.Load(a[1]);
                var y = XmlYcd.GetYcd(doc);
                File.WriteAllBytes(a[2], y.Save());
                Console.WriteLine($"wrote {a[2]} {new FileInfo(a[2]).Length} bytes");
                return 0;
            }
            case "info":
            {
                var data = File.ReadAllBytes(a[1]);
                var entry = RpfFile.CreateResourceFileEntry(ref data, 0);
                var y = new YcdFile();
                y.Load(ResourceBuilder.Decompress(data), entry);
                Console.WriteLine($"version={entry.Version}");
                Print(y);
                return 0;
            }
            case "xml":
            {
                var data = File.ReadAllBytes(a[1]);
                var entry = RpfFile.CreateResourceFileEntry(ref data, 0);
                var y = new YcdFile();
                y.Load(ResourceBuilder.Decompress(data), entry);
                File.WriteAllText(a[2], YcdXml.GetXml(y));
                Console.WriteLine($"wrote {a[2]}");
                return 0;
            }
            case "find":
            {
                var m = Rpfs(a[1]);
                var rx = new System.Text.RegularExpressions.Regex(a[2], System.Text.RegularExpressions.RegexOptions.IgnoreCase);
                foreach (var p in m.EntryDict.Keys.Where(k => rx.IsMatch(k)).OrderBy(k => k)) Console.WriteLine(p);
                return 0;
            }
            case "extract":
            {
                var m = Rpfs(a[1]);
                var e = (RpfFileEntry)m.EntryDict[a[2].ToLowerInvariant().Replace('/', '\\')];
                File.WriteAllBytes(a[3], e.File.ExtractFile(e));
                Console.WriteLine($"wrote {a[3]} {new FileInfo(a[3]).Length} bytes from {e.Path}");
                return 0;
            }
            case "skeleton":
            {
                var m = Rpfs(a[1]);
                var hits = m.EntryDict.Values.OfType<RpfFileEntry>().Where(e => e.NameLower == a[2].ToLowerInvariant()).ToList();
                foreach (var h in hits) Console.WriteLine("found " + h.Path);
                var yft = m.GetFile<YftFile>(hits.Last());
                WriteSkeleton(yft.Fragment.Drawable.Skeleton, hits.Last().Path, a[3]);
                return 0;
            }
            case "add":
            {
                // add <gta_dir> <rpf path relative to gta_dir> <nested rpf path inside it, or .> <file>...
                var m = Rpfs(a[1]);
                RpfManager.IsGen9 = true;
                // Writing NG-encrypted TOCs needs the encryption tables, derived from the decryption tables.
                var dec = GTA5Keys.PC_NG_DECRYPT_TABLES;
                GTA5Keys.PC_NG_ENCRYPT_TABLES = new uint[17][][];
                GTA5Keys.PC_NG_ENCRYPT_LUTs = new GTA5NGLUT[17][];
                GTA5Keys.PC_NG_ENCRYPT_TABLES[0] = RandomGauss.Solve(dec[0]);
                GTA5Keys.PC_NG_ENCRYPT_TABLES[1] = RandomGauss.Solve(dec[1]);
                for (int k = 2; k <= 15; k++) GTA5Keys.PC_NG_ENCRYPT_LUTs[k] = LookUpTableGenerator.BuildLUTs2(dec[k]);
                GTA5Keys.PC_NG_ENCRYPT_TABLES[16] = RandomGauss.Solve(dec[16]);
                var outer = m.AllRpfs.First(r => r.Path.Equals(a[2].Replace('/', '\\'), StringComparison.OrdinalIgnoreCase));
                var target = a[3] == "." ? outer
                    : m.AllRpfs.First(r => r.Path.Equals(outer.Path + "\\" + a[3].Replace('/', '\\'), StringComparison.OrdinalIgnoreCase));
                foreach (var src in a.Skip(4))
                {
                    RpfFile.CreateFile(target.Root, Path.GetFileName(src), File.ReadAllBytes(src));
                    Console.WriteLine($"added {target.Path}\\{Path.GetFileName(src)} <- {src}");
                }
                return 0;
            }
            case "toxml":
            {
                var m = Rpfs(a[1]);
                Directory.CreateDirectory(a[2]);
                foreach (var path in a.Skip(3))
                {
                    var e = (RpfFileEntry)m.EntryDict[path.ToLowerInvariant().Replace('/', '\\')];
                    var xml = MetaXml.GetXml(e, e.File.ExtractFile(e), out string fn, a[2]);
                    File.WriteAllText(Path.Combine(a[2], fn), xml);
                    Console.WriteLine($"wrote {Path.Combine(a[2], fn)} from {e.Path}");
                }
                return 0;
            }
            case "fromxml":
            {
                RpfManager.IsGen9 = true;
                var doc = new XmlDocument();
                doc.Load(a[1]);
                var format = XmlMeta.GetXMLFormat(a[1].ToLowerInvariant(), out int trim);
                // Textures are read from <dir>/<name without extensions>/ (CodeWalker ExploreForm's import).
                var stem = Path.GetFullPath(a[1])[..^trim];
                var data = XmlMeta.GetData(doc, format, Path.Combine(Path.GetDirectoryName(stem), Path.GetFileNameWithoutExtension(stem)));
                if (data == null) throw new Exception("CodeWalker wrote nothing for " + a[1]);
                File.WriteAllBytes(a[2], data);
                Console.WriteLine($"wrote {a[2]} {data.Length} bytes ({format})");
                return 0;
            }
            case "rpf":
            {
                string path = Path.GetFullPath(a[1]);
                var enc = Enum.Parse<RpfEncryption>(a[2]);
                if (File.Exists(path)) File.Delete(path);
                File.Create(path).Dispose();
                var rpf = new RpfFile(path, Path.GetFileName(path));
                using (var fs = File.Open(path, FileMode.Open, FileAccess.ReadWrite))
                using (var bw = new BinaryWriter(fs))
                    typeof(RpfFile).GetMethod("WriteNewArchive", BindingFlags.NonPublic | BindingFlags.Instance)!.Invoke(rpf, new object[] { bw, enc });
                foreach (var spec in a.Skip(3))
                {
                    var (inner, src) = (spec.Split('=')[0], spec.Split('=')[1]);
                    var dir = rpf.Root;
                    var parts = inner.Split('/');
                    foreach (var d in parts.Take(parts.Length - 1))
                        dir = dir.Directories.FirstOrDefault(x => x.NameLower == d.ToLowerInvariant()) ?? RpfFile.CreateDirectory(dir, d);
                    RpfFile.CreateFile(dir, parts.Last(), File.ReadAllBytes(src));
                    Console.WriteLine($"added {inner} <- {src}");
                }
                Console.WriteLine($"wrote {path} {new FileInfo(path).Length} bytes encryption={enc}");
                return 0;
            }
        }
        throw new Exception("unknown command " + a[0]);
    }
}
