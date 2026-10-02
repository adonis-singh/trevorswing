using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text.Json;
using CodeWalker.GameFiles;
using SharpDX;

// The player ped with the save's outfit (outfit.json from engine/tools/gta_outfit.py: GET_ENTITY_MODEL and
// GET_PED_DRAWABLE/TEXTURE/PALETTE_VARIATION of components 0-11). Component drawables go into drawables.tsc (diffuse
// from the chosen *_diff_* ytd, other textures embedded), skeleton and per-vertex skin weights into peds.tsc.
// Files are resolved like CodeWalker's Ped.SetComponentDrawable: the ped's variation ymt maps (component, drawable,
// texture) to <comp>_<ddd>_<u|r|m>.ydd and <comp>_diff_<ddd>_<letter>_<race>.ytd in the ped's streamed folder.
sealed class PedImport
{
    readonly string outfitPath, pedsPath;

    public PedImport(string outfitPath, string pedsPath) { this.outfitPath = outfitPath; this.pedsPath = pedsPath; }

    sealed class Comp { public int component, drawable, texture, palette; }

    public void Run(DrawableImport di)
    {
        var gfc = Program.Gfc; var rep = Program.Rep;
        var js = JsonDocument.Parse(File.ReadAllText(outfitPath)).RootElement;
        uint model = Convert.ToUInt32(js.GetProperty("model").GetString(), 16);
        foreach (var p in js.GetProperty("props").EnumerateArray())
            if (p.GetProperty("index").GetInt32() >= 0) throw new Exception($"outfit prop anchor {p.GetProperty("anchor").GetInt32()} set; props are not imported");
        var comps = js.GetProperty("components").EnumerateArray().Select(c => new Comp {
            component = c.GetProperty("component").GetInt32(), drawable = c.GetProperty("drawable").GetInt32(),
            texture = c.GetProperty("texture").GetInt32(), palette = c.GetProperty("palette").GetInt32() }).ToList();

        if (!gfc.PedVariationsDict.TryGetValue(model, out var ymt)) throw new Exception($"no variation ymt for ped model 0x{model:X8}");
        var vi = ymt.VariationInfo ?? throw new Exception("ped ymt without variation info: " + ymt.RpfFileEntry.Path);
        var drwFiles = gfc.PedDrawableDicts[model]; var texFiles = gfc.PedTextureDicts[model];
        if (!gfc.YftDict.TryGetValue(model, out var yftEntry)) throw new Exception($"no yft for ped model 0x{model:X8}");
        var yft = Program.Rpf.GetFile<YftFile>(yftEntry);
        var skel = yft?.Fragment?.Drawable?.Skeleton ?? throw new Exception("ped yft without skeleton: " + yftEntry.Path);
        var bones = skel.Bones.Items;
        Program.Log($"ped {Program.Name(model)}: ymt {ymt.RpfFileEntry.Path}, skeleton {bones.Length} bones");

        var pf = new CacheFile(pedsPath);
        var S = pf.Str;
        var hdr = pf.Add("ped", 24); var bon = pf.Add("bones", 100); var cmp = pf.Add("components", 32); var skin = pf.Add("skin", 12);
        var bflags = pf.Add("boneflags", 4);

        foreach (var b in bones)
        {
            var inv = skel.TransformationsInverted[b.Index];
            bon.U(b.Tag); bon.U(S.Get(b.Name)); bon.I(b.ParentIndex);
            bon.F(b.Rotation.X); bon.F(b.Rotation.Y); bon.F(b.Rotation.Z); bon.F(b.Rotation.W);
            bon.F3(b.Translation); bon.F3(b.Scale);
            bon.M34(inv);
            bon.End();
            bflags.U((uint)b.Flags);
            bflags.End();
        }

        var pedByTag = bones.ToDictionary(b => b.Tag, b => (int)b.Index);
        uint vstart = di.VertexCount;
        uint hDiffuse = JenkHash.GenHash("diffusesampler");
        var shared = new List<YtdFile> { di.Dictionary("comp_peds_generic") };  // ENVEFF_Gray, long_hair_noise
        var wornByName = new Dictionary<uint, uint>();  // drawable name hash -> component; expressions share the names
        foreach (var c in comps)
        {
            var cd = vi.GetComponentData(c.component);
            uint cacheDrw = 0xFFFFFFFFu, diffuse = 0xFFFFFFFFu; string file = "", texFile = "";
            if (cd?.DrawblData3 != null)
            {
                var item = cd.DrawblData3[c.drawable];
                file = item.GetDrawableName(0); texFile = item.GetTextureName(c.texture);
                var ydd = Program.Rpf.GetFile<YddFile>(drwFiles[JenkHash.GenHash(file)]);
                var ytd = Program.Rpf.GetFile<YtdFile>(texFiles[JenkHash.GenHash(texFile)]);
                if (ydd.Drawables.Length != 1) throw new Exception($"{ydd.RpfFileEntry.Path}: {ydd.Drawables.Length} drawables");
                if (ytd.TextureDict.Textures.data_items.Length != 1) throw new Exception($"{ytd.RpfFileEntry.Path}: {ytd.TextureDict.Textures.data_items.Length} textures");
                var d = ydd.Drawables[0]; var src = ydd.RpfFileEntry.Path;
                diffuse = di.Texture(ytd.TextureDict.Textures.data_items[0], ytd.RpfFileEntry.Path);
                foreach (var m in new[] { d.DrawableModels?.High, d.DrawableModels?.Med, d.DrawableModels?.Low, d.DrawableModels?.VLow }.Where(x => x != null).SelectMany(x => x))
                    if (m.HasSkin == 0) throw new Exception($"{src}: unskinned model on bone {m.BoneIndex}");
                cacheDrw = di.WriteDrawable(d, JenkHash.GenHash(file), file, src, 1,
                    (s, h, tb) => h == hDiffuse ? diffuse : di.Resolve(tb, d, src, shared, $"{file} {Program.Name(s.Name)}.{Program.Name(h)}"),
                    g => WriteSkin(g, skin, d.Skeleton ?? skel, pedByTag, src));
                wornByName[JenkHash.GenHash(file)] = (uint)c.component;
                rep.Count("ped", "components");
                Program.Log($"ped component {c.component}: {file} + {texFile}");
            }
            cmp.U((uint)c.component); cmp.I(c.drawable); cmp.I(c.texture); cmp.I(c.palette);
            cmp.U(cacheDrw); cmp.U(S.Get(file)); cmp.U(S.Get(texFile)); cmp.U(diffuse);
            cmp.End();
        }
        var init = gfc.PedsInitDict[model];
        var expr = pf.Add("expressions", 20); var edof = pf.Add("exprdofs", 4);
        foreach (var dictName in new[] { init.ExpressionDictionaryName.ToLowerInvariant(), "default" })
        {
            var yed = Program.Rpf.GetFile<YedFile>(gfc.YedDict[JenkHash.GenHash(dictName)]);
            var names = yed.ExpressionDictionary.ExpressionNameHashes.data_items;
            var exprs = yed.ExpressionDictionary.Expressions.data_items;
            for (int i = 0; i < exprs.Length; i++)
            {
                var tracks = exprs[i].Tracks.data_items ?? Array.Empty<ExpressionTrack>();  // null: no tracks
                uint wornBy = dictName == "default" || !wornByName.TryGetValue(names[i].Hash, out uint c) ? 0xFFFFFFFFu : c;
                expr.U(S.Get(dictName)); expr.U(names[i].Hash); expr.U(wornBy); expr.U((uint)edof.Count); expr.U((uint)tracks.Length);
                expr.End();
                foreach (var t in tracks)
                {
                    edof.W.Write(t.BoneId); edof.W.Write(t.Track); edof.W.Write(t.Format);
                    edof.End();
                }
            }
            Program.Log($"ped expressions {yed.RpfFileEntry.Path}: {exprs.Length}");
        }

        uint vcount = di.VertexCount - vstart;
        if (skin.Count != vcount) throw new Exception($"ped skin {skin.Count} entries for {vcount} vertices");
        hdr.U(model); hdr.U(S.Get(Program.Name(model))); hdr.U((uint)bones.Length); hdr.U((uint)comps.Count); hdr.U(vstart); hdr.U(vcount);
        hdr.End();
        pf.Finish();
        rep.Count("ped", "vertices", vcount);
    }

    // Blend indices map through the geometry's BoneIds (CodeWalker Renderable.UpdateBoneTransforms) to bones of the
    // component's own skeleton, which stand for the ped skeleton's bones with the same tag (CodeWalker RenderPed).
    static void WriteSkin(DrawableGeometry g, Section skin, Skeleton own, Dictionary<ushort, int> pedByTag, string src)
    {
        var vd = g.VertexData; var info = vd.Info;
        if (((info.Flags >> 1) & 1) == 0 || ((info.Flags >> 2) & 1) == 0) throw new Exception($"{src}: geometry without blend weights/indices");
        int oW = info.GetComponentOffset(1), oI = info.GetComponentOffset(2);
        if (info.GetComponentType(1) != VertexComponentType.Colour || info.GetComponentType(2) != VertexComponentType.Colour)
            throw new Exception($"{src}: blend components {info.GetComponentType(1)}/{info.GetComponentType(2)}");
        var ids = g.BoneIds; var b = vd.VertexBytes;
        for (int v = 0; v < vd.VertexCount; v++)
        {
            int o = v * vd.VertexStride;
            for (int k = 0; k < 4; k++)
            {
                int bi = b[o + oI + k];
                int ob = ids != null ? ids[bi] : bi;
                if (ob >= own.Bones.Items.Length) throw new Exception($"{src}: blend index {bi} -> bone {ob} of {own.Bones.Items.Length}");
                ushort tag = own.Bones.Items[ob].Tag;
                if (!pedByTag.TryGetValue(tag, out int bone)) throw new Exception($"{src}: component bone tag {tag} not in the ped skeleton");
                skin.W.Write((ushort)bone);
            }
            skin.W.Write(b, o + oW, 4);
            skin.End();
        }
    }
}
