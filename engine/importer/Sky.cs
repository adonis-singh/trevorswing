using System;
using System.Linq;
using CodeWalker.GameFiles;

// The sky dome mesh of x64a.rpf/models/skydome.ydd (the drawable fn_b1cca0 draws through sky + 0x650 with the
// sky_system effect). "skyverts": position, TEXCOORD0, TEXCOORD1 (7 floats); "skyindices": u32 triangle list.
sealed class SkyImport
{
    readonly string path;
    public SkyImport(string path) { this.path = path; }

    public void Run()
    {
        const string rel = "x64a.rpf\\models\\skydome.ydd";
        var entry = Program.Rpf.GetEntry(rel) as RpfFileEntry ?? throw new Exception("missing " + rel);
        var ydd = Program.Rpf.GetFile<YddFile>(entry) ?? throw new Exception("cannot load " + rel);
        var drawables = ydd.Drawables ?? throw new Exception(rel + ": no drawables");
        foreach (var d in drawables)
            Program.Log($"drawable {d.Name}: {d.DrawableModels?.High?.Length ?? 0} high models");
        if (drawables.Length != 1) throw new Exception($"{rel}: {drawables.Length} drawables");
        var models = drawables[0].DrawableModels.High;
        var geoms = models.SelectMany(m => m.Geometries).ToArray();
        if (geoms.Length != 1) throw new Exception($"{rel}: {geoms.Length} geometries");
        var g = geoms[0];
        var vd = g.VertexData; var info = vd.Info;
        Program.Log($"geometry: {vd.VertexType}, {vd.VertexCount} vertices, {g.IndicesCount} indices, flags {info.Flags:x}");
        if (((info.Flags >> 0) & 1) == 0 || ((info.Flags >> 6) & 1) == 0 || ((info.Flags >> 7) & 1) == 0)
            throw new Exception($"{rel}: needs position, TEXCOORD0, TEXCOORD1 (flags {info.Flags:x})");
        int oP = info.GetComponentOffset(0), oT0 = info.GetComponentOffset(6), oT1 = info.GetComponentOffset(7);
        var tP = info.GetComponentType(0); var tT0 = info.GetComponentType(6); var tT1 = info.GetComponentType(7);
        var f = new CacheFile(path);
        var vtx = f.Add("skyverts", 28);
        var idx = f.Add("skyindices", 4);
        var b = vd.VertexBytes;
        for (int v = 0; v < vd.VertexCount; v++)
        {
            int o = v * vd.VertexStride;
            for (int k = 0; k < 3; k++) vtx.F(DrawableImport.Comp(b, o + oP, tP, k));
            for (int k = 0; k < 2; k++) vtx.F(DrawableImport.Comp(b, o + oT0, tT0, k));
            for (int k = 0; k < 2; k++) vtx.F(DrawableImport.Comp(b, o + oT1, tT1, k));
            vtx.End();
        }
        var ib = g.IndexBuffer.Indices;
        for (int i = 0; i < (int)g.IndicesCount; i++) { idx.U(ib[i]); idx.End(); }
        f.Finish();
    }
}
