using System;
using System.Collections.Generic;
using System.Linq;
using System.Xml.Linq;
using CodeWalker.GameFiles;
using SharpDX;

// Cloud hats: common.rpf/data/clouds.xml (CloudHatManager: frags, their layers and the manager settings) and the layer
// drawables of x64b.rpf/levels/gta5/cloudhats/v_clouds.rpf (effects clouds_fast/anim/animsoft/soft/altitude). Textures
// are looked up by name in the drawable's own dictionary, then in every v_clouds.rpf ytd.
//   "hatmanager" 1: desiredTransitionTimeSec, camPositionScaler xyz, altitudeScrollScaler
//   "hatfrags":  name, layerStart, layerCount, position, rotation, scale, transitionAlphaRange, transitionMidPoint, enabled,
//                angularVelocity, animBlendWeights, uvVelocity[3] (xy), animMode[3], showLayer[3], enableAnimations
//   "hatlayers": frag, filename, materialStart, materialCount, geomStart, geomCount, costFactor, rotationScale,
//                camPositionScalerAdjust, transitionIn/OutTimePercent, transitionIn/OutDelayPercent, heightTigger,
//                heightFadeRange, pad
//   "hatmaterials": effect (Effects index), textures[6] (Samplers order, index into "textures" or ~0), gRescaleUV1..3,
//                gUVOffset1..3, cloudLayerAnimScale1..3 (xy each), gSoftParticleRange, 0xD02B61DF.x, pad
//   "hatgeoms":  layer, material (global), firstIndex, indexCount, vertexOffset
//   "hatverts":  position, colour (unorm), normal, texcoord, tangent (16 floats); "hatindices" u32
//   "textures"/"texdata" as in textures.tsc
//   "hatsets":   common.rpf/data/cloudkeyframes.xml SettingsMap: name, joaat(name), keyStart[11], keyCount[11] for the
//                keyframed fields in fn_b2cd00's output order (KeyFields)
//   "hatkeys":   time (hours), value xyzw
sealed class CloudHatImport
{
    const string Dir = "x64b.rpf\\levels\\gta5\\cloudhats\\v_clouds.rpf\\";
    public static readonly string[] Effects = { "clouds_fast", "clouds_anim", "clouds_animsoft", "clouds_soft", "clouds_altitude" };
    static readonly string[] Samplers = { "DensitySampler", "NormalSampler", "DetailDensitySampler", "DetailNormalSampler",
                                          "DetailDensity2Sampler", "DetailNormal2Sampler" };
    static readonly string[] Vec2Params = { "gRescaleUV1", "gRescaleUV2", "gRescaleUV3", "gUVOffset1", "gUVOffset2", "gUVOffset3",
                                            "cloudLayerAnimScale1", "cloudLayerAnimScale2", "cloudLayerAnimScale3" };
    // gSoftParticleRange (clouds_fast names it softparticlerange); 0xD02B61DF is unnamed, 0.75 in every material.
    static readonly uint SoftRange = JenkHash.GenHash("gsoftparticlerange"), SoftRangeFast = JenkHash.GenHash("softparticlerange");
    const uint EnvAlpha = 0xD02B61DF;
    static readonly string[] KeyFields = {
        "CloudPiercingLightPower_Strength_NormalStrength_Thickness", "CloudScaleDiffuseFillAmbient_WrapAmount",
        "CloudScaleFillColors", "CloudLightColor", "CloudColor", "CloudAmbientColor", "CloudSkyColor", "CloudBounceColor",
        "CloudEastColor", "CloudWestColor", "CloudDensityShift_Scale_ScatteringConst_Scale" };
    readonly string path;
    public CloudHatImport(string path) { this.path = path; }

    static float Val(XElement e, string n) => float.Parse(e.Element(n).Attribute("value").Value);
    static Vector3 V3(XElement e, string n) { var x = e.Element(n); return new Vector3(float.Parse(x.Attribute("x").Value), float.Parse(x.Attribute("y").Value), float.Parse(x.Attribute("z").Value)); }
    static float[] Nums(XElement e, string n) => e.Element(n).Value.Split(new[] { ' ', '\t', '\n', '\r' }, StringSplitOptions.RemoveEmptyEntries).Select(float.Parse).ToArray();

    public void Run()
    {
        var xml = XDocument.Parse(Program.Rpf.GetFileUTF8Text("common.rpf\\data\\clouds.xml")).Root;
        var f = new CacheFile(path);
        var S = f.Str;
        var man = f.Add("hatmanager", 20);
        var frags = f.Add("hatfrags", 136);
        var layers = f.Add("hatlayers", 64);
        var mats = f.Add("hatmaterials", 112);
        var geoms = f.Add("hatgeoms", 20);
        var verts = f.Add("hatverts", 64);
        var idx = f.Add("hatindices", 4);
        var tex = f.Add("textures", 64);
        var texdata = f.Add("texdata", 1);

        var cp = V3(xml, "mCamPositionScaler");
        man.F(Val(xml, "mDesiredTransitionTimeSec")); man.F3(cp); man.F(Val(xml, "mAltitudeScrollScaler")); man.End();

        var dicts = Program.Rpf.EntryDict.Values.OfType<RpfFileEntry>()
            .Where(e => e.Path.StartsWith(Dir, StringComparison.OrdinalIgnoreCase) && e.Path.EndsWith(".ytd"))
            .Select(e => (e.Path, Program.Rpf.GetFile<YtdFile>(e) ?? throw new Exception("cannot load " + e.Path))).ToArray();
        var texIndex = new Dictionary<uint, uint>();
        long bytes = 0;
        uint Texture(TextureBase p, TextureDictionary own, string src)
        {
            uint h = JenkHash.GenHash(p.Name.ToLowerInvariant());
            if (texIndex.TryGetValue(h, out var i)) return i;
            string from = src;
            var t = own?.Lookup(h);
            if (t == null)
                foreach (var (dp, y) in dicts)
                    if ((t = y.TextureDict.Lookup(h)) != null) { from = dp; break; }
            if (t == null) throw new Exception($"{src}: texture {p.Name} not found");
            var fmt = t.G9_Format;
            uint vk = DrawableImport.VkFormat(fmt, out var swz);
            if (vk == 0) throw new Exception($"{p.Name}: unsupported format {fmt}");
            if (t.Depth != 1 || t.G9_Dimension != TextureDimensionG9.Texture2D) throw new Exception($"{p.Name}: not 2D");
            long size = 0;
            for (int m = 0; m < t.Levels; m++) size += DrawableImport.MipBytes(fmt, Math.Max(1, t.Width >> m), Math.Max(1, t.Height >> m));
            var data = t.Data.FullData;
            if (data.Length < size) throw new Exception($"{p.Name}: data {data.Length} < {size}");
            tex.U(t.NameHash); tex.U(S.Get(t.Name)); tex.U(JenkHash.GenHash(from.ToLowerInvariant())); tex.U(S.Get(from));
            tex.U(vk); tex.U((uint)fmt); tex.U(swz);
            tex.U(t.Width); tex.U(t.Height); tex.U(t.Levels); tex.U((uint)t.Usage); tex.U(0);
            tex.W.Write((ulong)bytes); tex.W.Write((ulong)size);
            tex.End();
            texdata.W.Write(data, 0, (int)size);
            bytes += size;
            texdata.Count = bytes;
            i = (uint)(tex.Count - 1);
            texIndex[h] = i;
            return i;
        }

        uint fragIdx = 0;
        foreach (var fr in xml.Element("mCloudHatFrags").Elements("Item"))
        {
            var ls = fr.Element("mLayers").Elements("Item").ToArray();
            uint layerStart = (uint)layers.Count;
            foreach (var l in ls)
            {
                string fn = l.Element("mFilename").Value.Trim().ToLowerInvariant();
                string rel = Dir + fn + ".ydr";
                var entry = Program.Rpf.GetEntry(rel) as RpfFileEntry ?? throw new Exception("missing " + rel);
                var d = (Program.Rpf.GetFile<YdrFile>(entry) ?? throw new Exception("cannot load " + rel)).Drawable;
                var own = d.ShaderGroup?.TextureDictionary;
                uint matStart = (uint)mats.Count, geomStart = (uint)geoms.Count;
                var shaders = d.ShaderGroup.Shaders.data_items;
                foreach (var s in shaders)
                {
                    int eff = Array.IndexOf(Effects, Program.Name(s.Name));
                    if (eff < 0) throw new Exception($"{rel}: effect {Program.Name(s.Name)}");
                    var pl = s.ParametersList;
                    var ps = Enumerable.Range(0, pl.Parameters.Length).ToDictionary(i => (uint)pl.Hashes[i], i => pl.Parameters[i]);
                    mats.U((uint)eff);
                    foreach (var sm in Samplers)
                        mats.U(ps.TryGetValue(JenkHash.GenHash(sm.ToLowerInvariant()), out var p) && p.Data is TextureBase tb
                            ? Texture(tb, own, rel) : 0xFFFFFFFFu);
                    foreach (var n in Vec2Params)
                    {
                        var v = (Vector4)ps[JenkHash.GenHash(n.ToLowerInvariant())].Data;
                        mats.F(v.X); mats.F(v.Y);
                    }
                    mats.F(((Vector4)ps[eff == 0 ? SoftRangeFast : SoftRange].Data).X); mats.F(((Vector4)ps[EnvAlpha].Data).X); mats.U(0);
                    mats.End();
                }
                var models = d.DrawableModels.High;
                if (models.Length != 1) throw new Exception($"{rel}: {models.Length} high models");
                foreach (var g in models[0].Geometries)
                {
                    var vd = g.VertexData; var info = vd.Info;
                    int[] comp = { 0, 4, 3, 6, 14 };
                    if (comp.Any(c => ((info.Flags >> c) & 1) == 0)) throw new Exception($"{rel}: vertex flags {info.Flags:x}");
                    uint vbase = (uint)verts.Count;
                    var b = vd.VertexBytes;
                    int[] width = { 3, 4, 3, 2, 4 };
                    for (int v = 0; v < vd.VertexCount; v++)
                    {
                        int o = v * vd.VertexStride;
                        for (int c = 0; c < comp.Length; c++)
                            for (int k = 0; k < width[c]; k++)
                                verts.F(DrawableImport.Comp(b, o + info.GetComponentOffset(comp[c]), info.GetComponentType(comp[c]), k));
                        verts.End();
                    }
                    var ib = g.IndexBuffer.Indices;
                    geoms.U((uint)layers.Count); geoms.U(matStart + g.ShaderID); geoms.U((uint)idx.Count); geoms.U(g.IndicesCount); geoms.U(vbase);
                    geoms.End();
                    for (int i = 0; i < (int)g.IndicesCount; i++) { idx.U(ib[i]); idx.End(); }
                }
                layers.U(fragIdx); layers.U(S.Get(fn)); layers.U(matStart); layers.U((uint)mats.Count - matStart);
                layers.U(geomStart); layers.U((uint)geoms.Count - geomStart);
                foreach (var n in new[] { "mCostFactor", "mRotationScale", "mCamPositionScalerAdjust", "mTransitionInTimePercent",
                                          "mTransitionOutTimePercent", "mTransitionInDelayPercent", "mTransitionOutDelayPercent",
                                          "mHeightTigger", "mHeightFadeRange" })
                    layers.F(Val(l, n));
                layers.U(0);
                layers.End();
            }
            frags.U(S.Get(fr.Element("mName").Value)); frags.U(layerStart); frags.U((uint)ls.Length);
            frags.F3(V3(fr, "mPosition")); frags.F3(V3(fr, "mRotation")); frags.F3(V3(fr, "mScale"));
            frags.F(Val(fr, "mTransitionAlphaRange")); frags.F(Val(fr, "mTransitionMidPoint"));
            frags.U(fr.Element("mEnabled").Attribute("value").Value == "true" ? 1u : 0u);
            frags.F3(V3(fr, "mAngularVelocity")); frags.F3(V3(fr, "mAnimBlendWeights"));
            var uv = Nums(fr, "mUVVelocity"); var mode = Nums(fr, "mAnimMode");
            var show = fr.Element("mShowLayer").Elements("Item").Select(e => e.Attribute("value").Value == "true").ToArray();
            if (uv.Length != 6 || mode.Length != 3 || show.Length != 3) throw new Exception($"frag {fragIdx}: uv {uv.Length} mode {mode.Length} show {show.Length}");
            foreach (var u in uv) frags.F(u);
            foreach (var m in mode) frags.U((uint)m);
            foreach (var s in show) frags.U(s ? 1u : 0u);
            frags.U(fr.Element("mEnableAnimations").Attribute("value").Value == "true" ? 1u : 0u);
            frags.End();
            Program.Log($"frag {fragIdx} {fr.Element("mName").Value}: {ls.Length} layers");
            fragIdx++;
        }
        Program.Log($"{frags.Count} frags, {layers.Count} layers, {mats.Count} materials, {geoms.Count} geometries, {verts.Count} vertices, {tex.Count} textures ({bytes >> 20} MB)");

        var kxml = XDocument.Parse(Program.Rpf.GetFileUTF8Text("common.rpf\\data\\cloudkeyframes.xml")).Root;
        var sets = f.Add("hatsets", 96);
        var keys = f.Add("hatkeys", 20);
        foreach (var it in kxml.Element("SettingsMap").Elements("Item"))
        {
            string name = it.Element("Name").Value.Trim();
            var st = it.Element("Settings");
            var start = new uint[KeyFields.Length]; var count = new uint[KeyFields.Length];
            for (int k = 0; k < KeyFields.Length; k++)
            {
                var kd = st.Element(KeyFields[k]).Element("keyData");
                var v = Nums(kd, "keyEntryData");
                int n = (int)Val(kd, "numKeyEntries");
                if (n == 0 || v.Length != n * 5) throw new Exception($"{name}.{KeyFields[k]}: {n} keys, {v.Length} floats");
                start[k] = (uint)keys.Count; count[k] = (uint)n;
                for (int i = 0; i < n; i++)
                {
                    for (int j = 0; j < 5; j++) keys.F(v[i * 5 + j]);
                    keys.End();
                }
            }
            sets.U(S.Get(name)); sets.U(JenkHash.GenHash(name.ToLowerInvariant()));
            foreach (var s in start) sets.U(s);
            foreach (var c in count) sets.U(c);
            sets.End();
            Program.Log($"cloud settings {name}");
        }
        f.Finish();
    }
}
