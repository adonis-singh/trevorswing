using System;
using System.Collections.Generic;
using System.Linq;
using CodeWalker.GameFiles;
using SharpDX;

// Vehicle models (<model>.yft) for the engine's vehicles: the fragment's main drawable and its physics children's
// drawables go into drawables.tsc, vehmodels.tsc lists them per model. Parts are placed as CodeWalker's
// Renderer.RenderFragment / Renderable do: a child's models use the physics LOD's frag transform of that child
// plus the LOD's position offset (instead of their own model transforms), wheel children without geometry draw the
// front (wheel_lf/rf) or rear wheel drawable, and right-hand wheels get the rotation diag(-1, 1, -1) (180 degrees
// about the forward axis).
// Skinned body models are drawn in their bind pose (doors, bonnet and boot closed). Textures: <model>+hi.ytd,
// <model>.ytd and its gtxd parents, then vehshare.
sealed class VehicleModelImport
{
    readonly string path;
    readonly string[] names;

    public VehicleModelImport(string path, string[] names) { this.path = path; this.names = names; }

    static readonly HashSet<ushort> FrontWheel = new() { 27922, 26418 };
    static readonly HashSet<ushort> RearWheel = new() { 29921, 29922, 29923, 27902, 5857, 5858, 5859, 26398 };
    static readonly HashSet<ushort> RightWheel = new() { 26418, 5857, 5858, 5859, 26398 };

    public const uint PartWheel = 1, PartRightWheel = 2;

    // The vehicles the engine uses (player and traffic): engine/tools/vehicle/models.txt, one model name per line.
    public static string[] EngineModels() =>
        System.IO.File.ReadAllLines(System.IO.Path.Combine(AppContext.BaseDirectory, "..", "..", "..", "..", "engine", "tools", "vehicle", "models.txt"))
            .Select(l => l.Trim()).Where(l => l.Length != 0 && l[0] != '#').ToArray();

    public void Run(DrawableImport di)
    {
        var gfc = Program.Gfc; var rep = Program.Rep;
        var vf = new CacheFile(path);
        var S = vf.Str;
        var mdl = vf.Add("models", 32); var prt = vf.Add("parts", 64);
        var vehshare = di.Dictionary("vehshare");
        foreach (var name in names)
        {
            uint h = JenkHash.GenHash(name.ToLowerInvariant());
            if (!gfc.YftDict.TryGetValue(h, out var e)) throw new Exception("no yft for vehicle " + name);
            var yft = Program.Rpf.GetFile<YftFile>(e);
            var f = yft?.Fragment ?? throw new Exception("yft failed to load: " + e.Path);
            var chain = new List<YtdFile>();
            void Add(uint th) { if (gfc.YtdDict.TryGetValue(th, out var te)) { var y = Program.Rpf.GetFile<YtdFile>(te); if (y != null && !chain.Contains(y)) chain.Add(y); } }
            Add(JenkHash.GenHash(name.ToLowerInvariant() + "+hi"));
            Add(h);
            for (uint p = gfc.TryGetParentYtdHash(h); p != 0; p = gfc.TryGetParentYtdHash(p)) Add(p);
            if (!chain.Any(y => y.Name == vehshare.Name)) chain.Add(vehshare);
            Func<ShaderFX, uint, TextureBase, uint> Tex(DrawableBase d, string src) =>
                (s, ph, tb) => di.Resolve(tb, d, src, chain, $"{name} {Program.Name(s.Name)}.{Program.Name(ph)}");

            foreach (var m in f.Drawable.AllModels)
                if (m.HasSkin != 0) rep.Count("vehmodels", "skinned_body_models_bind_pose");
            uint body = di.WriteDrawable(f.Drawable, h, name, e.Path, 2, Tex(f.Drawable, e.Path), null);

            uint partStart = (uint)prt.Count;
            var pl1 = f.PhysicsLODGroup?.PhysicsLOD1 ?? throw new Exception(e.Path + ": no physics LOD 1");
            var children = pl1.Children?.data_items ?? Array.Empty<FragPhysTypeChild>();
            var xf = pl1.FragTransforms?.Matrices;
            FragDrawable wheelF = null, wheelR = null;
            foreach (var c in children)
                if (c.Drawable1 != null && c.Drawable1.AllModels.Length != 0)
                {
                    if (FrontWheel.Contains(c.BoneTag)) wheelF = c.Drawable1;
                    else if (RearWheel.Contains(c.BoneTag)) wheelR = c.Drawable1;
                }
            var written = new Dictionary<FragDrawable, uint>();
            uint Write(FragDrawable d, string what)
            {
                if (!written.TryGetValue(d, out var idx))
                    written[d] = idx = di.WriteDrawable(d, h, name + "/" + what, e.Path + "#" + what, 2, Tex(d, e.Path + "#" + what), null);
                return idx;
            }
            for (int i = 0; i < children.Length; i++)
            {
                var c = children[i];
                bool front = FrontWheel.Contains(c.BoneTag), rear = RearWheel.Contains(c.BoneTag);
                FragDrawable d = c.Drawable1;
                if (front || rear)
                {
                    if (wheelF == null && wheelR == null) d = null;
                    else if (d == null || d.AllModels.Length == 0) d = front ? (wheelF ?? wheelR) : (wheelR ?? wheelF);
                }
                if (d != null && d.AllModels.Length != 0)
                {
                    if (xf == null || i >= xf.Length) throw new Exception($"{e.Path}: child {i} without frag transform");
                    var m = xf[i];
                    if (RightWheel.Contains(c.BoneTag))
                    {
                        m.M11 = -1; m.M12 = 0; m.M13 = 0; m.M21 = 0; m.M22 = 1; m.M23 = 0; m.M31 = 0; m.M32 = 0; m.M33 = -1;
                    }
                    m.Row4 += new Vector4(pl1.PositionOffset, 0);
                    uint flags = (front || rear ? PartWheel : 0) | (RightWheel.Contains(c.BoneTag) ? PartRightWheel : 0);
                    prt.U(c.BoneTag); prt.U(Write(d, $"child{i}")); prt.U(flags); prt.U((uint)i);
                    prt.M34(m);
                    prt.End();
                    rep.Count("vehmodels", front || rear ? "wheel_parts" : "child_parts");
                }
                if (c.Drawable2 != null && c.Drawable2.AllModels.Length != 0) rep.Count("vehmodels", "damaged_child_drawables_skipped");
            }
            mdl.U(h); mdl.U(S.Get(name)); mdl.U(body); mdl.U(partStart); mdl.U((uint)prt.Count - partStart);
            mdl.U((uint)(f.Drawable.Skeleton?.Bones?.Items?.Length ?? 0)); mdl.U(S.Get(e.Path)); mdl.U(0);
            mdl.End();
            rep.Count("vehmodels", "models");
            Program.Log($"vehicle {name}: {e.Path}, body drawable {body}, {prt.Count - partStart} parts, textures {string.Join(",", chain.Select(y => y.Name))}");
        }
        vf.Finish();
    }
}
