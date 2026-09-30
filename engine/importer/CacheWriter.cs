using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

// Writer for the engine cache container (docs/engine/CACHE_FORMAT.md, engine/include/tse/cache_format.h):
//   "TSECACHE" u32 version u32 sectionCount, then sectionCount x {char name[24]; u64 offset; u64 size; u64 count; u64 elemSize},
//   then section payloads, each aligned to 64 bytes. Every section is streamed to a temp file while importing.
sealed class Section
{
    public readonly string Name;
    public readonly int ElemSize;
    public readonly string TempPath;
    public readonly BinaryWriter W;
    public long Count;

    public Section(string name, int elemSize, string tempPath)
    {
        Name = name; ElemSize = elemSize; TempPath = tempPath;
        W = new BinaryWriter(new FileStream(tempPath, FileMode.Create, FileAccess.Write, FileShare.None, 1 << 20));
    }

    // Call once per element written; checks that exactly ElemSize bytes were written since the previous call.
    long mark;
    public void End()
    {
        long pos = W.BaseStream.Position;
        if (ElemSize > 0 && pos - mark != ElemSize)
            throw new Exception($"section {Name}: element {Count} wrote {pos - mark} bytes, expected {ElemSize}");
        mark = pos;
        Count++;
    }

    public void F(float v) => W.Write(v);
    public void U(uint v) => W.Write(v);
    public void I(int v) => W.Write(v);
    public void F3(SharpDX.Vector3 v) { W.Write(v.X); W.Write(v.Y); W.Write(v.Z); }
    public void F4(SharpDX.Vector4 v) { W.Write(v.X); W.Write(v.Y); W.Write(v.Z); W.Write(v.W); }
    // Row-major 3x4 (rows are the x, y, z outputs; column 3 is translation) from a SharpDX row-vector matrix.
    public void M34(SharpDX.Matrix m)
    {
        W.Write(m.M11); W.Write(m.M21); W.Write(m.M31); W.Write(m.M41);
        W.Write(m.M12); W.Write(m.M22); W.Write(m.M32); W.Write(m.M42);
        W.Write(m.M13); W.Write(m.M23); W.Write(m.M33); W.Write(m.M43);
    }
}

sealed class Strings
{
    readonly Dictionary<string, uint> offsets = new Dictionary<string, uint>();
    readonly Section sec;
    uint size;
    public Strings(Section s) { sec = s; Get(""); }
    public uint Get(string s)
    {
        s ??= "";
        if (offsets.TryGetValue(s, out var o)) return o;
        o = size;
        var b = Encoding.UTF8.GetBytes(s);
        sec.W.Write(b); sec.W.Write((byte)0);
        size += (uint)b.Length + 1;
        sec.Count = size;
        offsets[s] = o;
        return o;
    }
}

sealed class CacheFile
{
    public const uint Version = 1;
    readonly string path;
    readonly List<Section> sections = new List<Section>();
    public readonly Strings Str;

    public CacheFile(string path)
    {
        this.path = path;
        Str = new Strings(Add("strings", 0));
    }

    public Section Add(string name, int elemSize)
    {
        if (name.Length >= 24) throw new Exception("section name too long: " + name);
        var s = new Section(name, elemSize, path + "." + name + ".tmp");
        sections.Add(s);
        return s;
    }

    public void Finish()
    {
        foreach (var s in sections) s.W.Flush();
        const int headerEntry = 24 + 8 * 4;
        long offset = 16 + sections.Count * headerEntry;
        offset = (offset + 63) & ~63L;
        var offs = new List<long>();
        foreach (var s in sections)
        {
            offs.Add(offset);
            offset += s.W.BaseStream.Length;
            offset = (offset + 63) & ~63L;
        }
        // Written next to the target and renamed over it, so processes that have the old file mapped keep reading it.
        var tmp = path + ".tmp";
        using (var fs = new FileStream(tmp, FileMode.Create, FileAccess.Write, FileShare.None, 1 << 20))
        using (var w = new BinaryWriter(fs))
        {
            w.Write(Encoding.ASCII.GetBytes("TSECACHE"));
            w.Write(Version);
            w.Write((uint)sections.Count);
            for (int i = 0; i < sections.Count; i++)
            {
                var s = sections[i];
                var nb = new byte[24];
                Encoding.ASCII.GetBytes(s.Name).CopyTo(nb, 0);
                w.Write(nb);
                w.Write((ulong)offs[i]);
                w.Write((ulong)s.W.BaseStream.Length);
                w.Write((ulong)s.Count);
                w.Write((ulong)s.ElemSize);
            }
            for (int i = 0; i < sections.Count; i++)
            {
                var s = sections[i];
                w.Flush();
                while (fs.Position < offs[i]) fs.WriteByte(0);
                s.W.Close();
                using (var src = new FileStream(s.TempPath, FileMode.Open, FileAccess.Read, FileShare.None, 1 << 20)) src.CopyTo(fs);
                File.Delete(s.TempPath);
            }
        }
        File.Move(tmp, path, true);
    }
}
