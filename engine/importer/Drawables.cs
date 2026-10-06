using System;
using System.Collections.Generic;
using System.Linq;
using CodeWalker.GameFiles;
using SharpDX;

sealed class DrawableImport
{
    readonly CacheFile df, tf;
    readonly Section drw, mdl, geo, mat, par, val, vtx, idx, lit, uv2, uv2geo, tex, texdata;
    readonly Dictionary<string, uint> texIndex = new Dictionary<string, uint>();
    static readonly Dictionary<uint, YddFile> ydds = new Dictionary<uint, YddFile>();
    readonly LinkedList<(uint, YtdFile)> ytdLru = new LinkedList<(uint, YtdFile)>();
    readonly HashSet<uint> missingYtd = new HashSet<uint>();
    YtdFile[] globalTxds;
    uint nVerts, nIdx;
    long texBytes;

    public DrawableImport(string drawablesPath, string texturesPath)
    {
        df = new CacheFile(drawablesPath);
        drw = df.Add("drawables", 96); mdl = df.Add("models", 64); geo = df.Add("geoms", 48);
        mat = df.Add("materials", 32); par = df.Add("params", 28); val = df.Add("values", 16);
        vtx = df.Add("vertices", 48); idx = df.Add("indices", 2); lit = df.Add("lights", 216);
        uv2 = df.Add("uv2", 8); uv2geo = df.Add("uv2geoms", 8);
        tf = new CacheFile(texturesPath);
        tex = tf.Add("textures", 64); texdata = tf.Add("texdata", 1);
    }

    YtdFile Ytd(uint h)
    {
        if (h == 0 || missingYtd.Contains(h)) return null;
        for (var n = ytdLru.First; n != null; n = n.Next)
            if (n.Value.Item1 == h) { ytdLru.Remove(n); ytdLru.AddFirst(n); return n.Value.Item2; }
        var e = Program.Gfc.GetYtdEntry(h);
        if (e == null) { missingYtd.Add(h); return null; }
        var y = Program.Rpf.GetFile<YtdFile>(e);
        if (y?.TextureDict == null) throw new Exception("ytd failed to load: " + e.Path);
        ytdLru.AddFirst((h, y));
        if (ytdLru.Count > 96) ytdLru.RemoveLast();
        return y;
    }

    // CodeWalker Renderer order: HD dictionary of the asset, archetype txd (+HD), gtxd parent chain (+HD), then the
    // globally resident dictionaries (mapdetail, vehshare), then the drawable's embedded dictionary.
    List<YtdFile> Chain(Archetype a)
    {
        var gfc = Program.Gfc; var l = new List<YtdFile>();
        void Add(uint h) { var y = Ytd(h); if (y != null && !l.Contains(y)) l.Add(y); }
        bool hdOk = (a._BaseArchetypeDef.flags & 16) == 0;  // archetype flag 16: Suppress HD TXDs
        uint asset = a._BaseArchetypeDef.assetName;
        uint hd = gfc.TryGetHDTextureHash(asset); if (hdOk && hd != asset) Add(hd);
        uint txd = a.TextureDict.Hash;
        if (txd != 0)
        {
            uint thd = gfc.TryGetHDTextureHash(txd); if (hdOk && thd != txd) Add(thd);
            Add(txd);
            for (uint p = gfc.TryGetParentYtdHash(txd); p != 0; p = gfc.TryGetParentYtdHash(p))
            {
                uint phd = gfc.TryGetHDTextureHash(p); if (hdOk && phd != p) Add(phd);
                Add(p);
            }
        }
        l.AddRange(globalTxds);
        return l;
    }

    internal static uint VkFormat(TextureFormatG9 f, out uint swizzle)
    {
        swizzle = 0;
        switch (f)
        {
            case TextureFormatG9.BC1_UNORM: return 133;
            case TextureFormatG9.BC1_UNORM_SRGB: return 134;
            case TextureFormatG9.BC2_UNORM: return 135;
            case TextureFormatG9.BC2_UNORM_SRGB: return 136;
            case TextureFormatG9.BC3_UNORM: return 137;
            case TextureFormatG9.BC3_UNORM_SRGB: return 138;
            case TextureFormatG9.BC4_UNORM: return 139;
            case TextureFormatG9.BC5_UNORM: return 141;
            case TextureFormatG9.BC6H_UF16: return 143;
            case TextureFormatG9.BC7_UNORM: return 145;
            case TextureFormatG9.BC7_UNORM_SRGB: return 146;
            case TextureFormatG9.R8G8B8A8_UNORM: return 37;
            case TextureFormatG9.R8G8B8A8_UNORM_SRGB: return 43;
            case TextureFormatG9.B8G8R8A8_UNORM: return 44;
            case TextureFormatG9.B8G8R8A8_UNORM_SRGB: return 50;
            case TextureFormatG9.B5G5R5A1_UNORM: return 8;   // A1R5G5B5_UNORM_PACK16: same bit layout
            case TextureFormatG9.R8_UNORM: return 9;
            // VK_COMPONENT_SWIZZLE_ZERO=1, R=3: sample (0,0,0,r) like D3D A8
            case TextureFormatG9.A8_UNORM: swizzle = 1u | 1u << 8 | 1u << 16 | 3u << 24; return 9;
            case TextureFormatG9.R8G8_UNORM: return 16;
            case TextureFormatG9.R16_UNORM: return 70;
            case TextureFormatG9.R16_FLOAT: return 76;
            case TextureFormatG9.R16G16B16A16_UNORM: return 91;
            case TextureFormatG9.R16G16B16A16_FLOAT: return 97;
            case TextureFormatG9.R32_FLOAT: return 100;
            case TextureFormatG9.R32G32B32A32_FLOAT: return 109;
            case TextureFormatG9.R10G10B10A2_UNORM: return 64;
            case TextureFormatG9.R11G11B10_FLOAT: return 122;
            default: return 0;
        }
    }

    internal static long MipBytes(TextureFormatG9 f, int w, int h)
    {
        uint bs = TextureBase.GetBlockStride(f), bp = TextureBase.GetBlockPixelCount(f);
        long bx = Math.Max(1, (w + bp - 1) / bp), by = Math.Max(1, (h + bp - 1) / bp);
        return bx * by * bs;
    }

    uint WriteTexture(Texture t, string owner)
    {
        string key = owner + "|" + t.NameHash;
        if (texIndex.TryGetValue(key, out var ti)) return ti;
        var rep = Program.Rep;
        var fmt = t.G9_Format;
        uint vk = VkFormat(fmt, out var swz);
        if (vk == 0) { rep.Fail("texture_format_unsupported", $"{owner} {t.Name} {fmt}"); return texIndex[key] = fmtTexUnresolved; }
        long expect = 0;
        for (int m = 0; m < t.Levels; m++) expect += MipBytes(fmt, Math.Max(1, t.Width >> m), Math.Max(1, t.Height >> m));
        expect *= Math.Max((ushort)1, t.Depth);
        var data = t.Data?.FullData;
        if (data == null || data.Length < expect) { rep.Fail("texture_data_short", $"{owner} {t.Name} {fmt} {t.Width}x{t.Height}x{t.Levels} have {data?.Length} need {expect}"); return texIndex[key] = fmtTexUnresolved; }
        if (t.Depth != 1 || t.G9_Dimension != TextureDimensionG9.Texture2D) { rep.Fail("texture_not_2d", $"{owner} {t.Name} {t.G9_Dimension} depth {t.Depth}"); return texIndex[key] = fmtTexUnresolved; }
        ti = (uint)tex.Count;
        var S = tf.Str;
        tex.U(t.NameHash); tex.U(S.Get(t.Name)); tex.U(JenkHash.GenHash(owner.ToLowerInvariant())); tex.U(S.Get(owner));
        tex.U(vk); tex.U((uint)fmt); tex.U(swz);
        tex.U(t.Width); tex.U(t.Height); tex.U(t.Levels); tex.U((uint)t.Usage); tex.U(0);
        tex.W.Write((ulong)texBytes); tex.W.Write((ulong)expect);
        tex.End();
        texdata.W.Write(data, 0, (int)expect);
        texBytes += expect;
        texdata.Count = texBytes;
        rep.Count("texture_formats", fmt.ToString());
        return texIndex[key] = ti;
    }
    const uint fmtTexUnresolved = 0xFFFFFFFFu, fmtTexNull = 0xFFFFFFFEu;

    uint ResolveTexture(TextureBase tb, DrawableBase d, string dsrc, List<YtdFile> chain, string what, bool shadowOnly)
    {
        if (tb == null) return fmtTexNull;
        if (tb is Texture t && t.Data?.FullData != null) return WriteTexture(t, dsrc);
        foreach (var y in chain)
        {
            var found = y.TextureDict.Lookup(tb.NameHash);
            if (found != null) return WriteTexture(found, y.RpfFileEntry.Path);
        }
        var emb = d.ShaderGroup?.TextureDictionary?.Lookup(tb.NameHash);
        if (emb != null) return WriteTexture(emb, dsrc);
        Program.Rep.Fail(shadowOnly ? "texture_unresolved_shadow_only_archetype" : tb.Name == "givemechecker" ? "texture_unresolved_givemechecker" : "texture_unresolved", $"{what} {tb.Name}");
        Program.Rep.Count("texture_unresolved_names", tb.Name ?? tb.NameHash.ToString());
        return fmtTexUnresolved;
    }

    public static (DrawableBase d, string src, uint kind, Bounds bound) Find(Archetype a)
    {
        var gfc = Program.Gfc; var rep = Program.Rep;
        if (a.DrawableDict != 0)
        {
            if (!ydds.TryGetValue(a.DrawableDict, out var ydd))
            {
                if (!gfc.YddDict.TryGetValue(a.DrawableDict, out var e)) { rep.Fail("drawable_ydd_missing", $"{a.Name} ydd {Program.Name(a.DrawableDict)}"); return (null, null, 0, null); }
                ydd = Program.Rpf.GetFile<YddFile>(e);
                if (ydd?.Dict == null) throw new Exception("ydd failed to load: " + e.Path);
                ydds[a.DrawableDict] = ydd;
                if (ydds.Count > 64) ydds.Remove(ydds.Keys.First(k => k != a.DrawableDict));
            }
            if (!ydd.Dict.TryGetValue(a.Hash, out var dd)) { rep.Fail("drawable_ydd_no_entry", $"{a.Name} in {ydd.RpfFileEntry.Path}"); return (null, null, 0, null); }
            return (dd, ydd.RpfFileEntry.Path + "#" + a.Name, 1, dd.Bound);
        }
        if (gfc.YdrDict.TryGetValue(a.Hash, out var dre))
        {
            var ydr = Program.Rpf.GetFile<YdrFile>(dre);
            if (ydr?.Drawable == null) throw new Exception("ydr failed to load: " + dre.Path);
            return (ydr.Drawable, dre.Path, 0, ydr.Drawable.Bound);
        }
        if (gfc.YftDict.TryGetValue(a.Hash, out var fte))
        {
            var yft = Program.Rpf.GetFile<YftFile>(fte);
            if (yft?.Fragment?.Drawable == null) throw new Exception("yft failed to load: " + fte.Path);
            return (yft.Fragment.Drawable, fte.Path, 2, yft.Fragment.PhysicsLODGroup?.PhysicsLOD1?.Bound ?? yft.Fragment.Drawable.Bound);
        }
        rep.Fail("drawable_no_asset", a.Name);
        return (null, null, 0, null);
    }

    // Bone-to-drawable transforms, as CodeWalker's Renderable computes them (skeleton transforms or fragment pose);
    // null without a skeleton.
    static Func<int, Matrix> BoneTransforms(DrawableBase d)
    {
        var sk = d.Skeleton;
        Matrix[] mt = sk?.Transformations;
        bool usepose = false;
        if (sk != null && d is FragDrawable fd)
        {
            var pose = fd.OwnerFragment?.BoneTransforms?.Items;
            if (pose != null)
            {
                mt ??= new Matrix[pose.Length];
                for (int i = 0; i < Math.Min(pose.Length, mt.Length); i++)
                {
                    var p = pose[i];
                    mt[i] = new Matrix(p.Row1.X, p.Row2.X, p.Row3.X, 0, p.Row1.Y, p.Row2.Y, p.Row3.Y, 0, p.Row1.Z, p.Row2.Z, p.Row3.Z, 0, p.Row1.W, p.Row2.W, p.Row3.W, 1);
                }
                usepose = true;
            }
        }
        if (mt == null) return null;
        return b =>
        {
            var trans = b < mt.Length ? mt[b] : Matrix.Identity;
            if (usepose) return trans;
            trans.Column4 = Vector4.UnitW;
            var pinds = sk.ParentIndices;
            short pi = pinds != null && b < pinds.Length ? pinds[b] : (short)-1;
            while (pi >= 0 && pi < pinds.Length)
            {
                var pt = pi < mt.Length ? mt[pi] : Matrix.Identity;
                pt.Column4 = Vector4.UnitW;
                trans = Matrix.Multiply(trans, pt);
                pi = pinds[pi];
            }
            return trans;
        };
    }

    // Model-to-drawable transforms.
    static Matrix[] ModelTransforms(DrawableBase d, DrawableModel[] models)
    {
        var bones = BoneTransforms(d);
        var res = new Matrix[models.Length];
        for (int mi = 0; mi < models.Length; mi++)
            res[mi] = bones == null || models[mi].HasSkin != 0 ? Matrix.Identity : bones(models[mi].BoneIndex);
        return res;
    }

    // Lights of a drawable (ydr/ydd) or of the fragment that owns it (yft), as CodeWalker's Renderable finds them.
    void WriteLights(DrawableBase d, uint drawable)
    {
        var rep = Program.Rep;
        var lights = (d as Drawable)?.LightAttributes?.data_items;
        if (lights == null && d is FragDrawable fd && fd.OwnerFragment?.Drawable == fd) lights = fd.OwnerFragment.LightAttributes?.data_items;
        if (lights == null) return;
        var bones = BoneTransforms(d);
        foreach (var l in lights)
        {
            var bm = Matrix.Identity;
            if (bones != null && d.Skeleton.BonesMap != null && d.Skeleton.BonesMap.TryGetValue(l.BoneId, out var bone)) bm = bones(bone.Index);
            else if (bones != null) rep.Count("lights", "bone_not_found");
            lit.U(drawable); lit.U(0);
            lit.F3(l.Position); lit.U(0);
            lit.W.Write(l.ColorR); lit.W.Write(l.ColorG); lit.W.Write(l.ColorB); lit.W.Write(l.Flashiness);
            lit.F(l.Intensity); lit.U(l.Flags);
            lit.W.Write(l.BoneId); lit.W.Write((byte)l.Type); lit.W.Write(l.GroupId);
            lit.U(l.TimeFlags); lit.F(l.Falloff); lit.F(l.FalloffExponent);
            lit.F3(l.CullingPlaneNormal); lit.F(l.CullingPlaneOffset);
            lit.W.Write(l.ShadowBlur); lit.W.Write(l.Unknown_45h); lit.W.Write(l.Unknown_46h); lit.U(l.Unknown_48h);
            lit.F(l.VolumeIntensity); lit.F(l.VolumeSizeScale);
            lit.W.Write(l.VolumeOuterColorR); lit.W.Write(l.VolumeOuterColorG); lit.W.Write(l.VolumeOuterColorB); lit.W.Write(l.LightHash);
            lit.F(l.VolumeOuterIntensity); lit.F(l.CoronaSize); lit.F(l.VolumeOuterExponent);
            lit.W.Write(l.LightFadeDistance); lit.W.Write(l.ShadowFadeDistance); lit.W.Write(l.SpecularFadeDistance); lit.W.Write(l.VolumetricFadeDistance);
            lit.F(l.ShadowNearClip); lit.F(l.CoronaIntensity); lit.F(l.CoronaZBias);
            lit.F3(l.Direction); lit.F3(l.Tangent);
            lit.F(l.ConeInnerAngle); lit.F(l.ConeOuterAngle);
            lit.F3(l.Extent); lit.U((uint)l.ProjectedTextureHash); lit.U(l.Unknown_A4h);
            lit.M34(bm);
            lit.End();
            rep.Count("lights", "type_" + (int)l.Type);
            rep.Count("lights_flashiness", l.Flashiness.ToString());
        }
    }

    internal static float Comp(byte[] b, int off, VertexComponentType t, int k)
    {
        switch (t)
        {
            case VertexComponentType.Float: case VertexComponentType.Float2: case VertexComponentType.Float3: case VertexComponentType.Float4:
                return BitConverter.ToSingle(b, off + 4 * k);
            case VertexComponentType.Half2: case VertexComponentType.Half4:
                return (float)BitConverter.ToHalf(b, off + 2 * k);
            case VertexComponentType.Colour: case VertexComponentType.UByte4:
                return b[off + k] / 255f;
            case VertexComponentType.RGBA8SNorm:
                return Math.Max(-1f, (sbyte)b[off + k] / 127f);
            default: throw new Exception("vertex component type " + t);
        }
    }

    static short Sn16(float v) => (short)Math.Round(Math.Clamp(v, -1f, 1f) * 32767f);
    static sbyte Sn8(float v) => (sbyte)Math.Round(Math.Clamp(v, -1f, 1f) * 127f);

    // billboard (trees_lod2): uv0 holds the corner offset (uv0 - 0.5) * uv2, col1 the float bits of uv2.x and tan
    // those of uv3.x, the inputs of VS_PropFoliageDeferredLod2 / VS_Cascade_PropFoliageLod2 (fxdb 01275, 01281).
    // withUv2 (grass_fur_mask, VS_FurTransformD 01126): uv2 per vertex in the uv2 section, the geometry and its first
    // row in uv2geoms
    bool WriteGeometry(DrawableGeometry g, uint material, bool billboard, bool withUv2, string what)
    {
        var rep = Program.Rep;
        var vd = g.VertexData; var ib = g.IndexBuffer?.Indices;
        if (vd?.VertexBytes == null || vd.Info == null || ib == null) { rep.Fail("geometry_no_buffers", what); return false; }
        var info = vd.Info; uint flags = info.Flags;
        bool Has(int s) => ((flags >> s) & 1) != 0;
        if (!Has(0)) { rep.Fail("geometry_no_position", what); return false; }
        if (billboard && !(Has(6) && Has(8) && Has(9))) throw new Exception($"trees_lod2 vertex flags {flags:x} in {what}");
        if (withUv2 && !Has(8)) throw new Exception($"grass_fur_mask vertex flags {flags:x} in {what}");
        int stride = vd.VertexStride, n = vd.VertexCount;
        var b = vd.VertexBytes;
        int oP = info.GetComponentOffset(0), oN = info.GetComponentOffset(3), oC0 = info.GetComponentOffset(4), oC1 = info.GetComponentOffset(5);
        int oT0 = info.GetComponentOffset(6), oT1 = info.GetComponentOffset(7), oTg = info.GetComponentOffset(14);
        var tP = info.GetComponentType(0); var tN = info.GetComponentType(3); var tC0 = info.GetComponentType(4); var tC1 = info.GetComponentType(5);
        var tT0 = info.GetComponentType(6); var tT1 = info.GetComponentType(7); var tTg = info.GetComponentType(14);
        int oT2 = info.GetComponentOffset(8), oT3 = info.GetComponentOffset(9);
        var tT2 = info.GetComponentType(8); var tT3 = info.GetComponentType(9);
        bool normalUnorm = tN == VertexComponentType.Colour || tN == VertexComponentType.UByte4;
        bool tanUnorm = tTg == VertexComponentType.Colour || tTg == VertexComponentType.UByte4;
        var mn = new Vector3(float.MaxValue); var mx = new Vector3(float.MinValue);
        uint vstart = nVerts;
        for (int v = 0; v < n; v++)
        {
            int o = v * stride;
            var p = new Vector3(Comp(b, o + oP, tP, 0), Comp(b, o + oP, tP, 1), Comp(b, o + oP, tP, 2));
            mn = Vector3.Min(mn, p); mx = Vector3.Max(mx, p);
            vtx.F3(p);
            if (Has(3))
            {
                float nx = Comp(b, o + oN, tN, 0), ny = Comp(b, o + oN, tN, 1), nz = Comp(b, o + oN, tN, 2);
                if (normalUnorm) { nx = nx * 2 - 1; ny = ny * 2 - 1; nz = nz * 2 - 1; }
                vtx.W.Write(Sn16(nx)); vtx.W.Write(Sn16(ny)); vtx.W.Write(Sn16(nz)); vtx.W.Write((short)0);
            }
            else { vtx.W.Write((short)0); vtx.W.Write((short)0); vtx.W.Write((short)32767); vtx.W.Write((short)0); }
            if (Has(6))
            {
                float u = Comp(b, o + oT0, tT0, 0), w = Comp(b, o + oT0, tT0, 1);
                if (float.IsNaN(u) || float.IsNaN(w)) rep.Count("vertex_source_nan", $"uv0 {tT0}");
                if (billboard) { u = (u - 0.5f) * Comp(b, o + oT2, tT2, 0); w = (w - 0.5f) * Comp(b, o + oT2, tT2, 1); }
                vtx.F(u); vtx.F(w);
            }
            else { vtx.F(0); vtx.F(0); }
            if (Has(7)) { vtx.F(Comp(b, o + oT1, tT1, 0)); vtx.F(Comp(b, o + oT1, tT1, 1)); } else { vtx.F(0); vtx.F(0); }
            if (Has(4)) vtx.W.Write(b, o + oC0, 4); else vtx.U(0xFFFFFFFF);
            if (billboard) { vtx.F(Comp(b, o + oT2, tT2, 0)); vtx.F(Comp(b, o + oT3, tT3, 0)); }
            else
            {
                if (Has(5)) vtx.W.Write(b, o + oC1, 4); else vtx.U(0xFFFFFFFF);
                if (Has(14))
                {
                    float x = Comp(b, o + oTg, tTg, 0), y = Comp(b, o + oTg, tTg, 1), z = Comp(b, o + oTg, tTg, 2), w = Comp(b, o + oTg, tTg, 3);
                    if (tanUnorm) { x = x * 2 - 1; y = y * 2 - 1; z = z * 2 - 1; w = w * 2 - 1; }
                    vtx.W.Write(Sn8(x)); vtx.W.Write(Sn8(y)); vtx.W.Write(Sn8(z)); vtx.W.Write(Sn8(w));
                }
                else vtx.U(0);
            }
            vtx.End();
        }
        if (withUv2)
        {
            uv2geo.U((uint)geo.Count); uv2geo.U((uint)uv2.Count); uv2geo.End();
            for (int v = 0; v < n; v++) { uv2.F(Comp(b, v * stride + oT2, tT2, 0)); uv2.F(Comp(b, v * stride + oT2, tT2, 1)); uv2.End(); }
        }
        nVerts += (uint)n;
        int icount = (int)g.IndicesCount;
        if (icount > ib.Length) { rep.Fail("geometry_index_short", what); return false; }
        for (int i = 0; i < icount; i++)
        {
            if (ib[i] >= n) throw new Exception($"index {ib[i]} >= vertex count {n} in {what}");
            idx.W.Write(ib[i]); idx.End();
        }
        geo.U(material); geo.U(vstart); geo.U((uint)n); geo.U(nIdx); geo.U((uint)icount); geo.U((uint)vd.VertexType);
        geo.F3(mn); geo.F3(mx);
        geo.End();
        nIdx += (uint)icount;
        rep.Count("vertex_types", vd.VertexType.ToString());
        return true;
    }

    public uint VertexCount => nVerts;

    // One drawables.tsc record with its materials, models and geometries. texture(shader, param hash, texture) gives
    // the textures.tsc index of a texture parameter; geom, when set, is called after each geometry is written.
    public uint WriteDrawable(DrawableBase d, uint hash, string name, string src, uint kind, Func<ShaderFX, uint, TextureBase, uint> texture,
                              Action<DrawableGeometry> geom)
    {
        var rep = Program.Rep; var S = df.Str;
        uint matStart = (uint)mat.Count;
        // Fragment child drawables (vehicle wheels) have no shader group; their geometries index the main drawable's
        // (CodeWalker FragType.AssignChildrenShaders).
        var shaders = (d.ShaderGroup ?? (d as FragDrawable)?.OwnerDrawable?.ShaderGroup)?.Shaders?.data_items ?? Array.Empty<ShaderFX>();
        foreach (var s in shaders)
        {
            uint pstart = (uint)par.Count;
            var pl = s.ParametersList;
            int np = pl?.Parameters?.Length ?? 0;
            for (int i = 0; i < np; i++)
            {
                var p = pl.Parameters[i]; uint h = (uint)pl.Hashes[i];
                par.U(h); par.U(S.Get(Program.Name(h)));
                if (p.DataType == 0)
                {
                    var tb = p.Data as TextureBase;
                    par.U(0); par.U(texture(s, h, tb));
                    par.U(S.Get(tb?.Name)); par.U(0); par.U(0);
                    rep.Count("texture_params", Program.Name(h));
                }
                else
                {
                    Vector4[] vs = p.Data switch { Vector4 v => new[] { v }, Vector4[] arr => arr, _ => throw new Exception($"param data {p.Data?.GetType()} in {src}") };
                    par.U(1); par.U(fmtTexNull); par.U(0); par.U((uint)val.Count); par.U((uint)vs.Length);
                    foreach (var v in vs) { val.F4(v); val.End(); }
                }
                par.End();
            }
            mat.U(s.Name); mat.U(S.Get(Program.Name(s.Name))); mat.U(s.FileName); mat.U(S.Get(Program.Name(s.FileName)));
            mat.U(s.RenderBucket); mat.U(pstart); mat.U((uint)np); mat.U((uint)drw.Count);
            mat.End();
            rep.Count("shaders", Program.Name(s.Name));
        }

        var lods = new[] { d.DrawableModels?.High, d.DrawableModels?.Med, d.DrawableModels?.Low, d.DrawableModels?.VLow };
        var lodDist = new[] { d.LodDistHigh, d.LodDistMed, d.LodDistLow, d.LodDistVlow };
        var mStart = new uint[4]; var mCount = new uint[4];
        for (int l = 0; l < 4; l++)
        {
            mStart[l] = (uint)mdl.Count;
            var models = lods[l];
            if (models == null) continue;
            var xf = ModelTransforms(d, models);
            for (int mi = 0; mi < models.Length; mi++)
            {
                var m = models[mi];
                uint gstart = (uint)geo.Count;
                foreach (var g in m.Geometries ?? Array.Empty<DrawableGeometry>())
                {
                    if (g.ShaderID >= shaders.Length) { rep.Fail("geometry_bad_shader", $"{src} shader {g.ShaderID}/{shaders.Length}"); continue; }
                    string effect = Program.Name(shaders[g.ShaderID].Name);
                    if (WriteGeometry(g, matStart + g.ShaderID, effect == "trees_lod2", effect == "grass_fur_mask", $"{src} lod{l} model{mi}")) geom?.Invoke(g);
                    rep.Count("drawables", "geometries");
                }
                mdl.M34(xf[mi]); mdl.U(gstart); mdl.U((uint)geo.Count - gstart); mdl.U(m.RenderMaskFlags); mdl.U(m.HasSkin != 0 ? 1u : 0u);
                mdl.End();
            }
            mCount[l] = (uint)models.Length;
        }
        uint index = (uint)drw.Count;
        drw.U(hash); drw.U(S.Get(name)); drw.U(S.Get(src)); drw.U(kind);
        foreach (var x in lodDist) drw.F(x);
        foreach (var x in mStart) drw.U(x);
        foreach (var x in mCount) drw.U(x);
        drw.U(matStart); drw.U((uint)mat.Count - matStart);
        drw.F3(d.BoundingBoxMin); drw.F3(d.BoundingBoxMax);
        drw.End();
        WriteLights(d, index);
        rep.Count("drawables", "imported");
        rep.Count("drawables_by_kind", kind == 0 ? "ydr" : kind == 1 ? "ydd" : "yft");
        return index;
    }

    public uint Texture(Texture t, string owner) => WriteTexture(t, owner);
    public uint Resolve(TextureBase tb, DrawableBase d, string src, List<YtdFile> chain, string what) => ResolveTexture(tb, d, src, chain, what, false);
    public YtdFile Dictionary(string name) => Ytd(JenkHash.GenHash(name)) ?? throw new Exception("no texture dictionary " + name);

    // The embedded collision of the archetypes the engine collision world places (an HD or orphan-HD user: LOD
    // entities carry no collision), without writing drawables or textures (tsimport --collision).
    public static void RunBounds(WorldImport world, CollisionImport collision)
    {
        var order = Enumerable.Range(0, world.Archetypes.Count)
            .Where(i => world.Archetypes[i].Users.Any(u => world.Entities[u].Def._CEntityDef.lodLevel is rage__eLodType.LODTYPES_DEPTH_HD or rage__eLodType.LODTYPES_DEPTH_ORPHANHD))
            .OrderBy(i => world.Archetypes[i].Arch.DrawableDict.Hash).ToList();
        int done = 0;
        foreach (var ai in order)
        {
            var ia = world.Archetypes[ai];
            if (++done % 5000 == 0) Program.Log($"bounds {done}/{order.Count}");
            var (d, src, _, bound) = Find(ia.Arch);
            if (d != null && bound != null) ia.Collision = collision.AddArchetype(ia.Arch, bound, src);
        }
        Program.Rep.Count("collision", "archetypes_with_hd_users", order.Count);
    }

    public void Run(WorldImport world, CollisionImport collision, Action<DrawableImport> ped)
    {
        var rep = Program.Rep; var S = df.Str;
        globalTxds = new[] { "mapdetail", "vehshare" }.Select(n => Ytd(JenkHash.GenHash(n))).Where(y => y != null).ToArray();
        // group archetypes by texture dictionary so the ytd LRU stays hot
        var order = Enumerable.Range(0, world.Archetypes.Count).OrderBy(i => world.Archetypes[i].Arch.TextureDict.Hash).ThenBy(i => world.Archetypes[i].Arch.DrawableDict.Hash).ToList();
        int done = 0;
        foreach (var ai in order)
        {
            var ia = world.Archetypes[ai]; var a = ia.Arch;
            if (++done % 2000 == 0) Program.Log($"drawables {done}/{order.Count}, verts {nVerts}, textures {tex.Count} ({texBytes >> 20} MiB)");
            var (d, src, kind, bound) = Find(a);
            if (d == null) continue;
            if (bound != null) ia.Collision = collision.AddArchetype(a, bound, src);
            var chain = Chain(a);
            bool shadowOnly = (a._BaseArchetypeDef.flags & 2048) != 0;
            ia.Drawable = WriteDrawable(d, a.Hash, a.Name, src, kind, (s, h, tb) => ResolveTexture(tb, d, src, chain, $"{a.Name} {Program.Name(s.Name)}.{Program.Name(h)}", shadowOnly), null);
        }
        ped?.Invoke(this);
        rep.Count("drawables", "vertices", nVerts);
        rep.Count("drawables", "indices", nIdx);
        rep.Count("drawables", "models", mdl.Count);
        rep.Count("drawables", "materials", mat.Count);
        rep.Count("textures", "count", tex.Count);
        rep.Count("textures", "bytes", texBytes);
        rep.Count("textures", "missing_ytd_hashes", missingYtd.Count);
        Finish();
    }

    public void Finish()
    {
        df.Finish();
        tf.Finish();
    }
}
