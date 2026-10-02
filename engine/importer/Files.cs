using System;
using System.IO;
using CodeWalker.GameFiles;

// The files GTA's own boot code reads through its file devices (translated in engine/src/boot), exported as the bytes
// GTA's packfile device delivers (decrypted, decompressed) under <out_dir>/files/common/..., the loose layout GTA mounts
// as common:/ when it has no common.rpf (0x4f72f0). common:/ resolves as in the game: update.rpf overrides common.rpf.
sealed class FilesImport
{
    static readonly string[] Common = { "data/gameconfig.xml" };

    public static void Run(string outDir)
    {
        foreach (var rel in Common)
        {
            var win = rel.Replace('/', '\\');
            var entry = Program.Rpf.GetEntry("update\\update.rpf\\common\\" + win) ?? Program.Rpf.GetEntry("common.rpf\\" + win)
                ?? throw new Exception("missing game file common:/" + rel);
            var fe = (RpfFileEntry)entry;
            var data = fe.File.ExtractFile(fe) ?? throw new Exception("extract failed: " + fe.Path);
            var dst = Path.Combine(outDir, "files", "common", rel);
            Directory.CreateDirectory(Path.GetDirectoryName(dst));
            File.WriteAllBytes(dst, data);
            Program.Log($"common:/{rel} <- {fe.Path} ({data.Length} bytes)");
        }
    }
}
