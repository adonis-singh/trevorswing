using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Xml;
using CodeWalker.GameFiles;

// Timecycle and weather data. Paths follow the game's "common:" resolution: update.rpf overrides common.rpf.
// Parsed tables: time samples, per-weather keyframes [region][var][sample], timecycle modifiers, visualsettings.dat,
// the lens artefacts (lensartefacts.ymt).
// weather.xml and time.xml are also kept losslessly as flattened (path, text) pairs ("xmlkv") for later systems.
// The game's own variable table ("tcvartable": code index order, default, modifier blend type) is read from a runtime
// dump of GTA5_Enhanced.exe 1.0.1158.13, whose on-disk image is encrypted (docs/engine/LIGHTING_CONSTANTS.md).
sealed class TimecycleImport
{
    const ulong ImageBase = 0x140000000;
    const uint VarTableRva = 0x293E7A0, VarCount = 0x1AD;
    const string LensPath = "x64a.rpf\\data\\effects\\lensartefacts.ymt";
    readonly CacheFile f;
    readonly string exeDump;
    public TimecycleImport(string path, string exeDump) { f = new CacheFile(path); this.exeDump = exeDump; }

    void VarTable()
    {
        var b = File.ReadAllBytes(exeDump);
        int pe = BitConverter.ToInt32(b, 0x3C), nsec = BitConverter.ToUInt16(b, pe + 6), opt = BitConverter.ToUInt16(b, pe + 20);
        int Off(ulong rva)
        {
            for (int i = 0; i < nsec; i++)
            {
                int h = pe + 24 + opt + 40 * i;
                uint vs = BitConverter.ToUInt32(b, h + 8), va = BitConverter.ToUInt32(b, h + 12), rs = BitConverter.ToUInt32(b, h + 16), rp = BitConverter.ToUInt32(b, h + 20);
                if (rva >= va && rva < va + Math.Max(vs, rs)) return (int)(rp + (rva - va));
            }
            throw new Exception($"rva 0x{rva:X} outside the image");
        }
        var t = f.Add("tcvartable", 12);
        for (uint i = 0; i < VarCount; i++)
        {
            int e = Off(VarTableRva + 32 * i);
            if (BitConverter.ToUInt32(b, e) != i) throw new Exception($"timecycle var table entry {i} has index {BitConverter.ToUInt32(b, e)}");
            int n = Off(BitConverter.ToUInt64(b, e + 8) - ImageBase);
            string name = System.Text.Encoding.ASCII.GetString(b, n, Array.IndexOf(b, (byte)0, n) - n);
            t.U(f.Str.Get(name)); t.F(BitConverter.ToSingle(b, e + 0x10)); t.U(BitConverter.ToUInt32(b, e + 0x1C)); t.End();
        }
    }

    static string Common(string rel)
    {
        var upd = "update\\update.rpf\\common\\" + rel;
        if (Program.Rpf.GetEntry(upd) != null) return upd;
        var com = "common.rpf\\" + rel;
        if (Program.Rpf.GetEntry(com) != null) return com;
        throw new Exception("missing game file common:/" + rel);
    }

    static float Fl(string s) => s == "true" ? 1f : s == "false" ? 0f : float.Parse(s, NumberStyles.Float, CultureInfo.InvariantCulture);

    public void Run()
    {
        var rep = Program.Rep; var S = f.Str;
        VarTable();
        var kv = f.Add("xmlkv", 8);
        void Flatten(string file, XmlNode n, string path)
        {
            var counts = new Dictionary<string, int>();
            if (n.Attributes != null)
                foreach (XmlAttribute a in n.Attributes) { kv.U(S.Get(file + ":" + path + "@" + a.Name)); kv.U(S.Get(a.Value)); kv.End(); }
            bool hasElem = false;
            foreach (XmlNode c in n.ChildNodes)
            {
                if (c.NodeType != XmlNodeType.Element) continue;
                hasElem = true;
                counts[c.Name] = counts.TryGetValue(c.Name, out var k) ? k + 1 : 1;
                Flatten(file, c, path + "/" + c.Name + "[" + (counts[c.Name] - 1) + "]");
            }
            if (!hasElem && !string.IsNullOrWhiteSpace(n.InnerText)) { kv.U(S.Get(file + ":" + path)); kv.U(S.Get(n.InnerText.Trim())); kv.End(); }
        }

        var timePath = Common("data\\levels\\gta5\\time.xml");
        var timeXml = Program.Rpf.GetFileXml(timePath).DocumentElement;
        Flatten("time.xml", timeXml, "");
        var smp = f.Add("samples", 16);
        foreach (XmlNode s in timeXml.SelectNodes("sample"))
        {
            smp.U(S.Get(s.Attributes["name"].Value)); smp.F(Fl(s.Attributes["hour"].Value)); smp.F(Fl(s.Attributes["duration"].Value));
            smp.U(S.Get(s.Attributes["uw_tc_mod"]?.Value)); smp.End();
        }
        int nSamples = (int)smp.Count;

        var weatherPath = Common("data\\levels\\gta5\\weather.xml");
        var wx = Program.Rpf.GetFileXml(weatherPath).DocumentElement;
        Flatten("weather.xml", wx, "");

        // keyframe tables of every weather type, over the union of variable names
        var types = wx.SelectNodes("WeatherTypes/Item").Cast<XmlNode>().ToList();
        var tables = new List<(string name, string file, List<(string, float)> fields, Dictionary<string, Dictionary<string, float[]>> regions)>();
        var varNames = new List<string>(); var varSet = new HashSet<string>();
        var regionNames = new List<string>();
        foreach (var t in types)
        {
            string name = t.SelectSingleNode("Name").InnerText.Trim();
            var fields = new List<(string, float)>();
            foreach (XmlNode c in t.ChildNodes)
                if (c.NodeType == XmlNodeType.Element && c.Attributes?["value"] != null) fields.Add((c.Name, Fl(c.Attributes["value"].Value)));
            string tcfile = t.SelectSingleNode("TimeCycleFilename").InnerText.Trim();
            var rel = tcfile.ToLowerInvariant().Replace("common:/", "").Replace('/', '\\');
            var doc = Program.Rpf.GetFileXml(Common(rel)).DocumentElement;
            var cycle = doc.ChildNodes.Cast<XmlNode>().Single(n => n.NodeType == XmlNodeType.Element);
            var regions = new Dictionary<string, Dictionary<string, float[]>>();
            foreach (XmlNode r in cycle.ChildNodes)
            {
                if (r.NodeType != XmlNodeType.Element) continue;
                var vars = new Dictionary<string, float[]>();
                foreach (XmlNode v in r.ChildNodes)
                {
                    if (v.NodeType != XmlNodeType.Element) continue;
                    var kf = v.InnerText.Trim().Split(' ', StringSplitOptions.RemoveEmptyEntries).Select(Fl).ToArray();
                    if (kf.Length != nSamples) { rep.Fail("timecycle_sample_count", $"{tcfile} {v.Name} has {kf.Length}, time.xml has {nSamples}"); continue; }
                    vars[v.Name] = kf;
                    if (varSet.Add(v.Name)) varNames.Add(v.Name);
                }
                regions[r.Attributes["name"].Value] = vars;
            }
            foreach (var r in regions.Keys) if (!regionNames.Contains(r)) regionNames.Add(r);
            tables.Add((name, tcfile, fields, regions));
            rep.Count("timecycle", "weather_types");
        }
        var reg = f.Add("regions", 4);
        foreach (var r in regionNames) { reg.U(S.Get(r)); reg.End(); }
        var tv = f.Add("tcvars", 4);
        foreach (var v in varNames) { tv.U(S.Get(v)); tv.End(); }
        var wt = f.Add("weathers", 24); var wf = f.Add("weatherfields", 8); var vals = f.Add("tcvalues", 4);
        foreach (var (name, file, fields, regions) in tables)
        {
            wt.U(S.Get(name)); wt.U(JenkHash.GenHash(name.ToLowerInvariant())); wt.U(S.Get(file));
            wt.U((uint)wf.Count); wt.U((uint)fields.Count); wt.U((uint)vals.Count); wt.End();
            foreach (var (k, v) in fields) { wf.U(S.Get(k)); wf.F(v); wf.End(); }
            foreach (var r in regionNames)
                foreach (var v in varNames)
                {
                    float[] a = regions.TryGetValue(r, out var rv) && rv.TryGetValue(v, out var x) ? x : null;
                    if (a == null) rep.Count("timecycle", "missing_region_var_values");
                    for (int s = 0; s < nSamples; s++) { vals.F(a == null ? float.NaN : a[s]); vals.End(); }
                }
        }
        rep.Count("timecycle", "vars", varNames.Count);

        // timecycle modifiers: base, update, then every DLC file (later definitions replace earlier ones, as CodeWalker does)
        var modFiles = new List<string>();
        for (int i = 1; i <= 4; i++)
            foreach (var p in new[] { $"common.rpf\\data\\timecycle\\timecycle_mods_{i}.xml", $"update\\update.rpf\\common\\data\\timecycle\\timecycle_mods_{i}.xml" })
                if (Program.Rpf.GetEntry(p) != null) modFiles.Add(p);
        foreach (var dlc in Program.Gfc.DlcActiveRpfs)
            foreach (var e in dlc.AllEntries)
                if (e.NameLower.StartsWith("timecycle_mods_") && e.NameLower.EndsWith(".xml")) modFiles.Add(e.Path);
        var mods = new Dictionary<string, (int numMods, int userFlags, List<(string, float, float)> values)>();
        var modOrder = new List<string>();
        foreach (var p in modFiles)
        {
            var doc = Program.Rpf.GetFileXml(p).DocumentElement;
            foreach (XmlNode m in doc.ChildNodes)
            {
                if (m.NodeType != XmlNodeType.Element) continue;
                var mv = new List<(string, float, float)>();
                foreach (XmlNode v in m.ChildNodes)
                {
                    if (v.NodeType != XmlNodeType.Element) continue;
                    var parts = v.InnerText.Trim().Split(' ', StringSplitOptions.RemoveEmptyEntries);
                    if (parts.Length != 2) { rep.Fail("timecycle_mod_value", $"{p} {m.Attributes["name"].Value}.{v.Name} '{v.InnerText}'"); continue; }
                    mv.Add((v.Name, Fl(parts[0]), Fl(parts[1])));
                }
                var nm = m.Attributes["name"].Value;
                if (!mods.ContainsKey(nm)) modOrder.Add(nm); else rep.Count("timecycle", "mods_overridden");
                mods[nm] = (int.Parse(m.Attributes["numMods"].Value), int.Parse(m.Attributes["userFlags"]?.Value ?? "0"), mv);
            }
        }
        var md = f.Add("mods", 24); var mvs = f.Add("modvalues", 12);
        foreach (var nm in modOrder)
        {
            var (n, uf, mv) = mods[nm];
            md.U(S.Get(nm)); md.U(JenkHash.GenHash(nm.ToLowerInvariant())); md.U((uint)n); md.U((uint)uf); md.U((uint)mvs.Count); md.U((uint)mv.Count); md.End();
            foreach (var (k, a, b) in mv) { mvs.U(S.Get(k)); mvs.F(a); mvs.F(b); mvs.End(); }
        }
        rep.Count("timecycle", "mod_files", modFiles.Count);
        rep.Count("timecycle", "mods", modOrder.Count);

        // visualsettings.dat: "key value [value...]" lines, '#' comments
        var visPath = Common("data\\visualsettings.dat");
        var text = System.Text.Encoding.UTF8.GetString(Program.Rpf.GetFileData(visPath));
        var vis = f.Add("visual", 12); var vv = f.Add("visualvalues", 4);
        foreach (var raw in text.Split('\n'))
        {
            var line = raw.Split('#')[0].Split("//")[0].Trim();
            if (line.Length == 0) continue;
            var parts = line.Split((char[])null, StringSplitOptions.RemoveEmptyEntries);
            var nums = new List<float>();
            foreach (var p in parts.Skip(1))
            {
                if (!float.TryParse(p.TrimEnd('f'), NumberStyles.Float, CultureInfo.InvariantCulture, out var x)) { rep.Fail("visualsettings_value", line); nums = null; break; }
                nums.Add(x);
            }
            if (nums == null) continue;
            vis.U(S.Get(parts[0])); vis.U((uint)vv.Count); vis.U((uint)nums.Count); vis.End();
            foreach (var x in nums) { vv.F(x); vv.End(); }
        }
        rep.Count("timecycle", "visualsettings", vis.Count);

        // lensartefacts.ymt (platform:/data/effects), big-endian PSO: PMAP lists the blocks, the root block holds the
        // artefact array (pointer +0x08: block id low 12 bits, offset above; count u16 at +0x10), 0x40 bytes each.
        // Field offsets from the live LensArtefactsParams of each ghost (gta_postfx_peek.py --lens, 10-02).
        var lens = Program.Rpf.GetFileData(LensPath);
        uint Be(int o) => (uint)(lens[o] << 24 | lens[o + 1] << 16 | lens[o + 2] << 8 | lens[o + 3]);
        float Bf(int o) => BitConverter.Int32BitsToSingle((int)Be(o));
        int pmap = (int)Be(4);
        if (Be(0) != 0x5053494E || Be(pmap) != 0x504D4150) throw new Exception(LensPath + ": not a PSIN/PMAP file");
        int Block(uint id) => (int)Be(pmap + 16 + 16 * ((int)id - 1) + 4);
        int root = Block(Be(pmap + 8));
        uint ptr = Be(root + 8);
        int rec = Block(ptr & 0xFFF) + (int)(ptr >> 12), count = lens[root + 0x10] << 8 | lens[root + 0x11];
        var la = f.Add("lensartefacts", 48);
        for (int i = 0; i < count; i++, rec += 0x40)
        {
            la.U(Be(rec + 0x0C)); la.F(Bf(rec + 0x10)); la.F(Bf(rec + 0x14)); la.F(Bf(rec + 0x18)); la.F(Bf(rec + 0x1C));
            la.U(Be(rec + 0x20)); la.F(Bf(rec + 0x24)); la.U(Be(rec + 0x28)); la.F(Bf(rec + 0x2C)); la.F(Bf(rec + 0x30));
            la.U(Be(rec + 0x34)); la.U(lens[rec + 0x38]); la.End();
        }
        rep.Count("timecycle", "lensartefacts", count);
        rep.Set("timecycle_sources", new Dictionary<string, object> { ["time"] = timePath, ["weather"] = weatherPath, ["visualsettings"] = visPath, ["lensartefacts"] = LensPath, ["mods"] = modFiles });
        f.Finish();
    }
}
