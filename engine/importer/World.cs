using System;
using System.Collections.Generic;
using System.Linq;
using CodeWalker.GameFiles;
using SharpDX;

sealed class ImpYmap
{
    public uint Hash; public YmapFile File; public int Index; public uint Flags; public string Group;
    public int EntityStart, EntityCount, TcStart, TcCount;
}

sealed class ImpEntity
{
    public ImpYmap Ymap; public YmapEntityDef Def; public int Archetype; public int Parent = -1; public bool InRegion;
    // An MLO instance's room entity (CMloArchetypeDef entities, Def at its world placement, Def.Index past the ymap's
    // own entities): its CEntityDef rotation composed with the instance's (Rotation), no LOD parent.
    public bool MloRoom; public Quaternion Rotation;
}

sealed class ImpArchetype
{
    public Archetype Arch; public uint Drawable = uint.MaxValue; public uint Collision = uint.MaxValue;
    public List<int> Users = new List<int>();
}

sealed class WorldImport
{
    readonly Region region;
    public readonly List<ImpYmap> Ymaps = new List<ImpYmap>();
    public readonly List<ImpEntity> Entities = new List<ImpEntity>();
    public readonly List<ImpArchetype> Archetypes = new List<ImpArchetype>();
    readonly Dictionary<uint, int> archIndex = new Dictionary<uint, int>();
    readonly List<(ImpYmap y, CTimeCycleModifier m)> tcmods = new List<(ImpYmap, CTimeCycleModifier)>();
    readonly List<(ImpYmap y, YmapLODLights l, YmapDistantLODLights d)> lodLights = new List<(ImpYmap, YmapLODLights, YmapDistantLODLights)>();
    readonly List<ImpYmap> occluderYmaps = new List<ImpYmap>();
    public readonly Dictionary<uint, string> GroupOfYmap = new Dictionary<uint, string>();
    public readonly Dictionary<uint, string> GroupOfBound = new Dictionary<uint, string>();
    public readonly HashSet<uint> InteriorBounds = new HashSet<uint>();
    public readonly Dictionary<uint, MetaHash[]> InteriorBoundsOf = new Dictionary<uint, MetaHash[]>();
    public readonly List<(uint ymap, YmapEntityDef e)> MloInstances = new List<(uint, YmapEntityDef)>();
    public readonly Dictionary<uint, BoundsStoreItem> BoundsItems = new Dictionary<uint, BoundsStoreItem>();
    readonly HashSet<uint> cacheNodes = new HashSet<uint>();

    public WorldImport(Region r) { region = r; }

    public void Run()
    {
        var gfc = Program.Gfc; var rep = Program.Rep;
        foreach (var man in gfc.AllManifests)
        {
            if (man.Interiors != null)
                foreach (var it in man.Interiors)
                    if (it.Bounds != null)
                    {
                        InteriorBoundsOf[it.Interior.Name] = it.Bounds;
                        foreach (var b in it.Bounds) InteriorBounds.Add(b);
                    }
            if (man.MapDataGroups != null)
                foreach (var g in man.MapDataGroups)
                {
                    GroupOfYmap[g.Name] = Program.Name(g.Name);
                    if (g.Bounds != null) foreach (var b in g.Bounds) GroupOfBound[b] = Program.Name(g.Name);
                }
        }
        foreach (var cf in gfc.AllCacheFiles)
        {
            foreach (var it in cf.AllBoundsStoreItems) BoundsItems[it.Name] = it;
            foreach (var n in cf.AllMapNodes) cacheNodes.Add(n.Name);
        }

        // Every ymap of the RPFs story mode mounts (StoryMode.Apply rebuilt YmapDict).
        var files = new Dictionary<uint, YmapFile>();
        foreach (var kv in Program.Gfc.YmapDict.OrderBy(k => k.Key))
        {
            var y = Program.Rpf.GetFile<YmapFile>(kv.Value);
            if (y == null) { rep.Fail("ymap_load", kv.Value.Path); continue; }
            files[kv.Key] = y;
        }
        Program.Log($"loaded {files.Count} ymaps");
        rep.Count("world", "ymaps_active", files.Count);

        (uint, int)? ParentOf(uint yh, int i)
        {
            var y = files[yh];
            var d = y.AllEntities[i];
            int pind = d._CEntityDef.parentIndex;
            if (pind < 0) return null;
            bool isroot = pind >= y.AllEntities.Length || d.LodInParentYmap;
            if (!isroot)
            {
                var p = y.AllEntities[pind];
                if (p._CEntityDef.lodLevel <= d._CEntityDef.lodLevel ||
                    (p._CEntityDef.lodLevel == rage__eLodType.LODTYPES_DEPTH_ORPHANHD && d._CEntityDef.lodLevel != rage__eLodType.LODTYPES_DEPTH_ORPHANHD))
                    isroot = true;
                else return (yh, pind);
            }
            uint ph = y._CMapData.parent;
            if (ph == 0 || !files.TryGetValue(ph, out var py) || py.AllEntities == null || pind >= py.AllEntities.Length)
            {
                rep.Fail("entity_parent_missing", $"{Program.Name(yh)}[{i}] {d.Name} parent ymap {Program.Name(ph)} index {pind}");
                return null;
            }
            return (ph, pind);
        }

        // Entities in region (+margin), every LOD / SLOD1-4 entity of the map (what GTA draws in the distance and
        // what replaces a SLOD parent near the region), and their LOD ancestor chains. MLO instances (interiors) are
        // not entities here; the region's give their interior collision (CollisionImport.RunInteriors) and their rooms'
        // entities (below).
        var include = new HashSet<(uint, int)>();
        var inRegion = new HashSet<(uint, int)>();
        foreach (var (yh, y) in files)
        {
            if (y.AllEntities == null) continue;
            for (int i = 0; i < y.AllEntities.Length; i++)
            {
                var e = y.AllEntities[i];
                bool inside = region.ContainsWithMargin(e.Position);
                var lod = e._CEntityDef.lodLevel;
                bool lowLod = lod != rage__eLodType.LODTYPES_DEPTH_HD && lod != rage__eLodType.LODTYPES_DEPTH_ORPHANHD;
                if (!inside && !lowLod) continue;
                if (e.IsMlo) { if (inside) MloInstances.Add((yh, e)); rep.Count("world", "mlo_instances"); continue; }
                if (inside) inRegion.Add((yh, i));
                else rep.Count("world", "low_lod_outside_region");
                (uint, int)? k = (yh, i);
                while (k != null && include.Add(k.Value)) k = ParentOf(k.Value.Item1, k.Value.Item2);
            }
        }

        bool Scripted(uint h)
        {
            for (int depth = 0; h != 0 && depth < 16; depth++)
            {
                if (!files.TryGetValue(h, out var y)) return false;
                if (y.IsScripted) return true;
                h = y._CMapData.parent;
            }
            return false;
        }

        var ymapOf = new Dictionary<uint, ImpYmap>();
        ImpYmap GetYmap(uint h)
        {
            if (ymapOf.TryGetValue(h, out var iy)) return iy;
            iy = new ImpYmap { Hash = h, File = files[h] };
            if (Scripted(h)) iy.Flags |= fmtYmapScripted;
            if (GroupOfYmap.TryGetValue(h, out var g)) { iy.Flags |= fmtYmapMapGroup; iy.Group = g; }
            if (cacheNodes.Contains(h)) iy.Flags |= fmtYmapInCacheDat;
            ymapOf[h] = iy;
            return iy;
        }

        foreach (var (yh, y) in files)
        {
            if (y.CTimeCycleModifiers == null) continue;
            foreach (var m in y.CTimeCycleModifiers)
                if (region.Overlaps(m.minExtents, m.maxExtents)) tcmods.Add((GetYmap(yh), m));
        }

        // Occluders of the ymaps that stream in over the region: a loaded ymap's boxOccluders and occludeModels join the
        // occlusion lists (fn_c59ab0 -> fn_2aa9f0 / fn_2aaad0).
        foreach (var (yh, y) in files)
        {
            if ((y.CBoxOccluders?.Length ?? 0) == 0 && (y.COccludeModels?.Length ?? 0) == 0) continue;
            if (region.Overlaps(y._CMapData.streamingExtentsMin, y._CMapData.streamingExtentsMax)) occluderYmaps.Add(GetYmap(yh));
        }
        rep.Count("world", "occluder_ymaps", occluderYmaps.Count);

        // LOD lights of the whole map (GTA draws them up to 2500 m): positions and colours live in the parent ymap.
        foreach (var (yh, y) in files)
        {
            if (y.LODLights == null) continue;
            uint ph = y._CMapData.parent;
            var d = files[ph].DistantLODLights;
            int n = d.positions.Length;
            var l = y.LODLights;
            if (l.direction.Length != n || l.falloff.Length != n || l.falloffExponent.Length != n || l.timeAndStateFlags.Length != n ||
                l.hash.Length != n || l.coneInnerAngle.Length != n || l.coneOuterAngleOrCapExt.Length != n || l.coronaIntensity.Length != n ||
                d.colours.Length != n)
                throw new Exception($"lod light arrays of {Program.Name(yh)} / {Program.Name(ph)} differ in length");
            GetYmap(ph);
            lodLights.Add((GetYmap(yh), l, d));
            rep.Count("lodlights", $"category_{d.CDistantLODLight.category}", n);
        }

        foreach (var g in include.GroupBy(k => k.Item1).OrderBy(g => g.Key))
        {
            var iy = GetYmap(g.Key);
            foreach (var (_, i) in g.OrderBy(k => k.Item2))
            {
                var d = iy.File.AllEntities[i];
                var ie = new ImpEntity { Ymap = iy, Def = d, InRegion = inRegion.Contains((g.Key, i)) };
                var arch = Program.Gfc.GetArchetype(d._CEntityDef.archetypeName);
                if (arch == null)
                {
                    rep.Fail("entity_no_archetype", $"{Program.Name(g.Key)}[{i}] {Program.Name(d._CEntityDef.archetypeName)}");
                    continue;
                }
                if (!archIndex.TryGetValue(arch.Hash, out var ai))
                {
                    ai = Archetypes.Count; archIndex[arch.Hash] = ai;
                    Archetypes.Add(new ImpArchetype { Arch = arch });
                }
                ie.Archetype = ai;
                Archetypes[ai].Users.Add(Entities.Count);
                Entities.Add(ie);
                rep.Count("entities_by_lod", d._CEntityDef.lodLevel.ToString());
            }
        }
        // The rooms' entities of the region's MLO instances, placed as CodeWalker's MloInstanceData places them (the
        // instance's position plus its orientation applied to the entity's offset; orientation the instance's times the
        // entity's inverted CEntityDef rotation). The entity sets (script-toggled props) are left out, as their default
        // state is off.
        foreach (var (yh, e) in MloInstances)
        {
            if (Program.Gfc.GetArchetype(e._CEntityDef.archetypeName) is not MloArchetype ma)
                throw new Exception($"MLO instance {e.Name} in {Program.Name(yh)}: archetype is not a CMloArchetypeDef");
            var iy = GetYmap(yh);
            var ents = ma.entities ?? Array.Empty<MCEntityDef>();
            for (int k = 0; k < ents.Length; k++)
            {
                var d = new YmapEntityDef(e, ents[k], files[yh].AllEntities.Length + k);
                var arch = Program.Gfc.GetArchetype(ents[k]._Data.archetypeName);
                if (arch == null)
                {
                    rep.Fail("mlo_room_entity_no_archetype", $"{e.Name} {Program.Name(ents[k]._Data.archetypeName)}");
                    continue;
                }
                if (!archIndex.TryGetValue(arch.Hash, out var ai))
                {
                    ai = Archetypes.Count; archIndex[arch.Hash] = ai;
                    Archetypes.Add(new ImpArchetype { Arch = arch });
                }
                var q = d.Orientation == Quaternion.Identity ? Quaternion.Identity : Quaternion.Normalize(Quaternion.Invert(d.Orientation));
                Archetypes[ai].Users.Add(Entities.Count);
                Entities.Add(new ImpEntity { Ymap = iy, Def = d, InRegion = true, MloRoom = true, Rotation = q, Archetype = ai });
                rep.Count("world", "mlo_room_entities");
            }
        }
        rep.Count("world", "entities_in_region_margin", inRegion.Count);
        rep.Count("world", "entities_imported", Entities.Count);
        rep.Count("world", "archetypes", Archetypes.Count);
        rep.Count("world", "tc_modifier_boxes", tcmods.Count);

        // Order ymaps by hash, entities grouped per ymap; resolve LOD parents to entity indices.
        var ordered = ymapOf.Values.OrderBy(y => y.Hash).ToList();
        for (int i = 0; i < ordered.Count; i++) { ordered[i].Index = i; Ymaps.Add(ordered[i]); }
        Entities.Sort((a, b) => a.Ymap.Index != b.Ymap.Index ? a.Ymap.Index.CompareTo(b.Ymap.Index) : a.Def.Index.CompareTo(b.Def.Index));
        var entIndex = new Dictionary<(uint, int), int>();
        for (int i = 0; i < Entities.Count; i++) entIndex[(Entities[i].Ymap.Hash, Entities[i].Def.Index)] = i;
        foreach (var a in Archetypes) a.Users.Clear();
        for (int i = 0; i < Entities.Count; i++)
        {
            var e = Entities[i];
            Archetypes[e.Archetype].Users.Add(i);
            if (e.MloRoom) continue;
            var p = ParentOf(e.Ymap.Hash, e.Def.Index);
            if (p != null) e.Parent = entIndex[p.Value];
        }
        foreach (var y in Ymaps) { y.EntityStart = Entities.FindIndex(e => e.Ymap == y); y.EntityCount = Entities.Count(e => e.Ymap == y); if (y.EntityStart < 0) y.EntityStart = 0; }
        tcmods.Sort((a, b) => a.y.Index.CompareTo(b.y.Index));
        foreach (var y in Ymaps) { y.TcStart = tcmods.FindIndex(t => t.y == y); y.TcCount = tcmods.Count(t => t.y == y); if (y.TcStart < 0) y.TcStart = 0; }
        lodLights.Sort((a, b) => a.y.Index.CompareTo(b.y.Index));

        // Diagnostic: the same archetype at the same position from two ymaps would mean an overlay was loaded twice.
        var dup = Entities.Where(e => e.InRegion).GroupBy(e => (e.Def._CEntityDef.archetypeName.Hash, e.Def.Position)).Count(g => g.Select(e => e.Ymap).Distinct().Count() > 1);
        rep.Count("world", "duplicate_placements_across_ymaps", dup);
    }

    const uint fmtYmapScripted = 1, fmtYmapMapGroup = 2, fmtYmapInCacheDat = 4;

    public void Write(string path)
    {
        var f = new CacheFile(path);
        var S = f.Str;
        var ys = f.Add("ymaps", 64);
        foreach (var y in Ymaps)
        {
            var md = y.File._CMapData;
            ys.U(S.Get(Program.Name(y.Hash))); ys.U(y.Hash);
            ys.U(md.parent != 0 && Ymaps.Any(o => o.Hash == md.parent) ? (uint)Ymaps.First(o => o.Hash == md.parent).Index : uint.MaxValue);
            ys.U(y.Flags); ys.U(S.Get(y.Group)); ys.U(S.Get(y.File.RpfFileEntry?.Path));
            ys.U((uint)y.EntityStart); ys.U((uint)y.EntityCount); ys.U((uint)y.TcStart); ys.U((uint)y.TcCount);
            ys.F3(md.entitiesExtentsMin); ys.F3(md.entitiesExtentsMax);
            ys.End();
        }
        var ar = f.Add("archetypes", 96);
        foreach (var a in Archetypes)
        {
            var bd = a.Arch._BaseArchetypeDef;
            ar.U(a.Arch.Hash); ar.U(S.Get(a.Arch.Name)); ar.U(a.Arch is TimeArchetype ? 1u : 0u); ar.U(a.Drawable);
            ar.U(bd.textureDictionary); ar.U(S.Get(bd.textureDictionary != 0 ? Program.Name(bd.textureDictionary) : ""));
            ar.U(bd.physicsDictionary); ar.U(bd.flags); ar.U((uint)bd.assetType);
            ar.U(a.Arch is TimeArchetype ta ? ta.TimeFlags : 0u); ar.U(bd.specialAttribute); ar.U(a.Collision);
            ar.F(bd.lodDist); ar.F(bd.hdTextureDist);
            ar.F3(bd.bbMin); ar.F3(bd.bbMax); ar.F3(bd.bsCentre); ar.F(bd.bsRadius);
            ar.End();
        }
        var ae = f.Add("archetypeeffects", 4);
        foreach (var a in Archetypes)
        {
            ae.U((uint)(a.Arch.Extensions?.Length ?? 0));
            ae.End();
        }
        var es = f.Add("entities", 92);
        foreach (var e in Entities)
        {
            var cd = e.Def._CEntityDef; var r = e.MloRoom ? new Vector4(e.Rotation.X, e.Rotation.Y, e.Rotation.Z, e.Rotation.W) : cd.rotation;
            var bd = Archetypes[e.Archetype].Arch._BaseArchetypeDef;
            es.U((uint)e.Archetype); es.U((uint)e.Ymap.Index); es.I(e.Parent); es.U(cd.numChildren);
            es.F3(e.Def.Position); es.F(r.X); es.F(r.Y); es.F(r.Z); es.F(r.W);
            es.F(cd.scaleXY); es.F(cd.scaleZ); es.F(cd.lodDist); es.F(cd.childLodDist);
            es.U(cd.flags); es.U((uint)cd.lodLevel); es.U((uint)cd.priorityLevel);
            es.I(cd.ambientOcclusionMultiplier); es.I(cd.artificialAmbientOcclusion); es.U(cd.tintValue); es.U(cd.guid);
            es.U((e.InRegion ? 1u : 0u) | ((bd.flags & 0x200) != 0 && bd.clipDictionary != 0 ? 2u : 0u));
            es.End();
        }
        var el = f.Add("entitylights", 216);
        for (int i = 0; i < Entities.Count; i++)
            foreach (var x in Entities[i].Def.Extensions ?? Array.Empty<MetaWrapper>())
                if (x is MCExtensionDefLightEffect le)
                    foreach (var l in le.instances)
                    {
                        el.U((uint)i); el.U(0);
                        el.F3(l.posn); el.U(0);
                        el.W.Write(l.colour.b0); el.W.Write(l.colour.b1); el.W.Write(l.colour.b2); el.W.Write(l.flashiness);
                        el.F(l.intensity); el.U(l.flags);
                        el.W.Write(l.boneTag); el.W.Write(l.lightType); el.W.Write(l.groupId);
                        el.U(l.timeFlags); el.F(l.falloff); el.F(l.falloffExponent);
                        el.F(l.cullingPlane.X); el.F(l.cullingPlane.Y); el.F(l.cullingPlane.Z); el.F(l.cullingPlane.W);
                        el.W.Write(l.shadowBlur); el.W.Write(l.padding1); el.W.Write(l.padding2); el.U(l.padding3);
                        el.F(l.volIntensity); el.F(l.volSizeScale);
                        el.W.Write(l.volOuterColour.b0); el.W.Write(l.volOuterColour.b1); el.W.Write(l.volOuterColour.b2); el.W.Write(l.lightHash);
                        el.F(l.volOuterIntensity); el.F(l.coronaSize); el.F(l.volOuterExponent);
                        el.W.Write(l.lightFadeDistance); el.W.Write(l.shadowFadeDistance); el.W.Write(l.specularFadeDistance); el.W.Write(l.volumetricFadeDistance);
                        el.F(l.shadowNearClip); el.F(l.coronaIntensity); el.F(l.coronaZBias);
                        el.F3(l.direction); el.F3(l.tangent);
                        el.F(l.coneInnerAngle); el.F(l.coneOuterAngle);
                        el.F3(l.extents); el.U(l.projectedTextureKey); el.U(0);
                        el.M34(Matrix.Identity);
                        el.End();
                        Program.Rep.Count("lights", "entity_light_effects");
                    }
        var om = f.Add("occludermaps", 48);
        var bo = f.Add("boxoccluders", 16);
        var mo = f.Add("occludemodels", 48);
        var od = f.Add("occludedata", 1);
        uint nbox = 0, nmodel = 0, ndata = 0;
        foreach (var y in occluderYmaps.OrderBy(y => y.Index))
        {
            var md = y.File._CMapData;
            var boxes = y.File.CBoxOccluders ?? Array.Empty<BoxOccluder>();
            var models = y.File.OccludeModels ?? Array.Empty<YmapOccludeModel>();
            om.U((uint)y.Index); om.F3(md.streamingExtentsMin); om.F3(md.streamingExtentsMax);
            om.U(nbox); om.U((uint)boxes.Length); om.U(nmodel); om.U((uint)models.Length); om.U(md.flags);
            om.End();
            foreach (var b in boxes)
            {
                bo.W.Write(b.iCenterX); bo.W.Write(b.iCenterY); bo.W.Write(b.iCenterZ); bo.W.Write(b.iCosZ);
                bo.W.Write(b.iLength); bo.W.Write(b.iWidth); bo.W.Write(b.iHeight); bo.W.Write(b.iSinZ);
                bo.End();
            }
            foreach (var m in models)
            {
                var c = m._OccludeModel;
                if (m.Data.Length != c.dataSize) throw new Exception($"occlude model {Program.Name(y.Hash)}[{m.Index}] data {m.Data.Length} != {c.dataSize}");
                mo.F3(c.bmin); mo.F3(c.bmax); mo.U(c.dataSize); mo.U(ndata);
                mo.W.Write(c.numVertsInBytes); mo.W.Write(c.numTris); mo.U(c.flags); mo.U(0); mo.U(0);
                mo.End();
                od.W.Write(m.Data);
                ndata += c.dataSize;
            }
            nbox += (uint)boxes.Length; nmodel += (uint)models.Length;
        }
        od.Count = ndata;
        Program.Rep.Count("world", "box_occluders", nbox);
        Program.Rep.Count("world", "occlude_models", nmodel);
        var tc = f.Add("tcmods", 52);
        foreach (var (y, m) in tcmods)
        {
            tc.U(S.Get(Program.Name(m.name))); tc.U(m.name); tc.U((uint)y.Index);
            tc.F3(m.minExtents); tc.F3(m.maxExtents); tc.F(m.percentage); tc.F(m.range); tc.U(m.startHour); tc.U(m.endHour);
            tc.End();
        }
        var ll = f.Add("lodlights", 56);
        foreach (var (y, l, d) in lodLights)
            for (int i = 0; i < d.positions.Length; i++)
            {
                ll.U((uint)y.Index); ll.F3(d.positions[i].ToVector3()); ll.F3(l.direction[i].ToVector3());
                ll.F(l.falloff[i]); ll.F(l.falloffExponent[i]); ll.U(l.timeAndStateFlags[i]); ll.U(l.hash[i]); ll.U(d.colours[i]);
                ll.U((uint)(l.coneInnerAngle[i] | l.coneOuterAngleOrCapExt[i] << 8 | l.coronaIntensity[i] << 16 |
                            (i < d.CDistantLODLight.numStreetLights ? 1 : 0) << 24));
                ll.U(d.CDistantLODLight.category);
                ll.End();
            }
        f.Finish();
    }
}
