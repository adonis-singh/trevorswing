using System;
using CodeWalker.GameFiles;

// Textures the renderer binds by name rather than through a material: cloudnoise (gCSMCloudTexture, the cloud shadow
// map fn_426470 looks up for cascadeshadows), distant_light (LOD light sprite, fn_b405d0) and waternoise (the sprite
// twinkle noise, fn_354500 -> 0x142fa95c0) from graphics.ytd; basePerlinNoise3Channel, NOISE16_p and dither (the
// sky_system noiseTexture, highDetailNoiseTex, ditherTex and moonTex, looked up in the skydome dictionary by fn_b745e0);
// corona (CCoronas +0xcc08, hash 0xbe35467d, fn_b3af10); starfield (starFieldTex, skydome dictionary, fn_b745e0);
// blue_noise_64 (g_BlueNoise of the ssdo effect, graphics.ytd, fn_c01120 -> 0x1442e26b8, layer 0).
// Same layout as textures.tsc ("textures" fmt::Texture, "texdata"), in the order of Names.
sealed class FxTextureImport
{
    const string Graphics = "update\\update.rpf\\x64\\textures\\graphics.ytd";
    const string Skydome = "x64a.rpf\\textures\\skydome.ytd";
    public static readonly (string ytd, string name)[] Names = {
        (Graphics, "cloudnoise"), (Graphics, "distant_light"), (Graphics, "waternoise"),
        (Skydome, "basePerlinNoise3Channel"), (Skydome, "NOISE16_p"), (Skydome, "dither"), (Skydome, "moon-new"),
        (Graphics, "corona"), (Skydome, "starfield"), (Graphics, "blue_noise_64"),
    };
    readonly string path;
    public FxTextureImport(string path) { this.path = path; }

    public void Run()
    {
        var f = new CacheFile(path);
        var tex = f.Add("textures", 64);
        var texdata = f.Add("texdata", 1);
        long bytes = 0;
        foreach (var (rel, name) in Names)
        {
            var entry = Program.Rpf.GetEntry(rel) as RpfFileEntry ?? throw new Exception("missing " + rel);
            var ytd = Program.Rpf.GetFile<YtdFile>(entry) ?? throw new Exception("cannot load " + rel);
            var t = ytd.TextureDict.Lookup(JenkHash.GenHash(name.ToLowerInvariant())) ?? throw new Exception(name + " not in " + rel);
            var fmt = t.G9_Format;
            uint vk = DrawableImport.VkFormat(fmt, out var swz);
            if (vk == 0) throw new Exception($"{name}: unsupported format {fmt}");
            if (t.G9_Dimension != TextureDimensionG9.Texture2D) throw new Exception($"{name}: not 2D");
            // of an array (blue_noise_64, 32 layers) the shaders read layer 0, the first layer of the data
            if (t.Depth != 1 && t.Levels != 1) throw new Exception($"{name}: mipped array");
            long size = 0;
            for (int m = 0; m < t.Levels; m++) size += DrawableImport.MipBytes(fmt, Math.Max(1, t.Width >> m), Math.Max(1, t.Height >> m));
            var data = t.Data.FullData;
            if (data.Length < size) throw new Exception($"{name}: data {data.Length} < {size}");
            tex.U(t.NameHash); tex.U(f.Str.Get(t.Name)); tex.U(JenkHash.GenHash(rel.ToLowerInvariant())); tex.U(f.Str.Get(rel));
            tex.U(vk); tex.U((uint)fmt); tex.U(swz);
            tex.U(t.Width); tex.U(t.Height); tex.U(t.Levels); tex.U((uint)t.Usage); tex.U(0);
            tex.W.Write((ulong)bytes); tex.W.Write((ulong)size);
            tex.End();
            texdata.W.Write(data, 0, (int)size);
            bytes += size;
            texdata.Count = bytes;
            Program.Log($"{name}: {fmt} {t.Width}x{t.Height} {t.Levels} mips");
        }
        f.Finish();
    }
}
