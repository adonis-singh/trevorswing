using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml.Linq;
using CodeWalker.GameFiles;

// handling.meta into vehicles.tsc. Every record is written in the layout GTA holds in memory after loading
// (CHandlingData 0x170 bytes, sub-handling objects, CAdvancedData), member offsets from rage's parser tables
// (HandlingMembers.cs), then the post-load conversions GTA applies: 0xe1eb40 on CHandlingData and the sub-handling
// vf+0x18 (bike 0xe1e9f0, flying 0xe1ea40, car 0xe1ea60, special flight 0xe1eaa0).
// Load order: update.rpf's common/data/handling.meta (it replaces common.rpf's), then each active DLC's file, or
// update.rpf's dlc_patch/<pack>/ copy when there is one; a name defined earlier is not replaced.
// As rage's parser does: a member given twice takes its first occurrence, every child of an array is an element
// whatever its tag, and unknown members are skipped.
// Pointer slots hold indices: CHandlingData +0x158 = first subhandling element, +0x160 u16 count/capacity;
// CCarHandlingData +0x40 = first advanced element, +0x48 u16 count/capacity; +0x0 of a sub element = its handling type
// (vf+0x10: -2 NULL slot, -1 CBaseSubHandlingData, 0 bike .. 10 special flight). +0x150 (AI handling) is resolved by
// the engine from the hash at +0x13c. CVehicleWeaponHandlingData bodies (fixed arrays) are not imported yet.
sealed class VehicleImport
{
    readonly CacheFile cf;
    readonly Section handling, subs, advanced;

    public VehicleImport(string path)
    {
        cf = new CacheFile(path);
        handling = cf.Add("handling", 0x170); subs = cf.Add("subhandling", 0x100); advanced = cf.Add("advanced", 0x18);
    }

    static readonly Dictionary<string, int> SubType = new()
    {
        ["CBaseSubHandlingData"] = -1, ["CBikeHandlingData"] = 0, ["CBoatHandlingData"] = 3, ["CSeaPlaneHandlingData"] = 4,
        ["CSubmarineHandlingData"] = 5, ["CTrailerHandlingData"] = 7, ["CCarHandlingData"] = 8,
        ["CVehicleWeaponHandlingData"] = 9, ["CSpecialFlightHandlingData"] = 10,
    };
    static readonly Dictionary<string, int> Enums = new() { ["HANDLING_TYPE_FLYING"] = 1, ["HANDLING_TYPE_VERTICAL_FLYING"] = 2 };

    // Constructor values of members that are absent from some items (read from the live objects).
    static readonly Dictionary<string, (int, float)[]> Defaults = new()
    {
        ["CHandlingData"] = new[] { (0x108, 0.5f), (0x11c, 1.25f), (0x120, 70f), (0x168, 0.5f) },
        ["CCarHandlingData"] = new[] { (0x2c, -1f), (0x30, 1f), (0x34, 1f) },
        ["CBoatHandlingData"] = new[] { (0x98, 1f), (0x9c, 1f), (0xa0, 1f) },
        ["CFlyingHandlingData"] = new[] { (0xb4, 0.5f), (0xb8, 4f), (0xbc, 0.2f), (0xc0, 0.3f) },
        ["CSpecialFlightHandlingData"] = new[] { (0x54, 45f), (0x58, 1.5f), (0x5c, 25f), (0x64, 10f), (0x68, 2000f), (0x74, 100f),
            (0x78, 40000f), (0x80, -5f), (0x84, -5f), (0x94, 1000f), (0xa0, 1f), (0xa4, 10f) },
    };

    public static uint Joaat(string s)
    {
        uint h = 0;
        foreach (var c in Encoding.ASCII.GetBytes(s.ToLowerInvariant()))
        {
            h += c; h += h << 10; h ^= h >> 6;
        }
        h += h << 3; h ^= h >> 11; return h + (h << 15);
    }

    static readonly Regex Num = new(@"^\s*[-+]?(\d+\.?\d*([eE][-+]?\d+)?|\.\d+([eE][-+]?\d+)?)");
    // C atof: the longest numeric prefix ("-30.0f" occurs in the data).
    static double Atof(string t)
    {
        var m = Num.Match(t ?? "");
        return m.Success ? double.Parse(m.Value, CultureInfo.InvariantCulture) : 0.0;
    }

    static float G(byte[] d, int o) => BitConverter.ToSingle(d, o);
    static void P(byte[] d, int o, float v) => BitConverter.GetBytes(v).CopyTo(d, o);
    static void PU(byte[] d, int o, uint v) => BitConverter.GetBytes(v).CopyTo(d, o);

    static byte[] Build(XElement item, string cls, int size, Action<byte[], XElement, int> array)
    {
        var d = new byte[size];
        if (Defaults.TryGetValue(cls, out var defs)) foreach (var (o, v) in defs) P(d, o, v);
        var members = HandlingMembers.All[cls];
        var done = new HashSet<string>();
        foreach (var el in item.Elements())
        {
            if (!done.Add(el.Name.LocalName)) continue;
            if (!members.TryGetValue(el.Name.LocalName, out var m))
            {
                Program.Rep.Count("vehicle_unknown_members", $"{cls}.{el.Name.LocalName}");
                continue;
            }
            var val = (string)el.Attribute("value");
            switch (m.Type)
            {
                case 7: P(d, m.Off, (float)Atof(val)); break;
                case 2: d[m.Off] = (byte)(int)Atof(val); break;
                case 5: case 6: PU(d, m.Off, (uint)(int)Atof(val)); break;
                case 20:
                    {
                        float x = (float)Atof((string)el.Attribute("x"));
                        P(d, m.Off, x); P(d, m.Off + 4, (float)Atof((string)el.Attribute("y")));
                        P(d, m.Off + 8, (float)Atof((string)el.Attribute("z"))); P(d, m.Off + 12, x);
                        break;
                    }
                case 11: PU(d, m.Off, Joaat(el.Value.Trim())); break;
                case 14: PU(d, m.Off, (uint)Enums[el.Value.Trim()]); break;
                case 13: array(d, el, m.Off); break;
                default: throw new Exception($"{cls}.{el.Name.LocalName}: parser type {m.Type}");
            }
        }
        return d;
    }

    static void Pair(byte[] d, int o)
    {
        float x = G(d, o);
        P(d, o, x + x); P(d, o + 4, (1f - x) + (1f - x));
    }

    // 0xe1eb40
    static void PostLoad(byte[] d, XElement item)
    {
        float db = G(d, 0x48);
        if (0.1f <= db)
        {
            if (db <= 0.9f) Pair(d, 0x48);
            else { P(d, 0x48, 1f); P(d, 0x4c, 0f); }
        }
        else { P(d, 0x48, 0f); P(d, 0x4c, 1f); }
        Pair(d, 0x74); Pair(d, 0xb0); Pair(d, 0xd4); Pair(d, 0xe0);
        PU(d, 0x124, Convert.ToUInt32(item.Element("strModelFlags").Value.Trim(), 16));
        PU(d, 0x128, Convert.ToUInt32(item.Element("strHandlingFlags").Value.Trim(), 16));
        PU(d, 0x12c, Convert.ToUInt32(item.Element("strDamageFlags").Value.Trim(), 16));
        P(d, 0x44, 100f / G(d, 0x40));
        float tmax = G(d, 0x88);
        float lat = G(d, 0x98) * 0.017453292f;
        P(d, 0x98, lat); P(d, 0x9c, 1f / lat);
        P(d, 0xa4, 1f / G(d, 0xa0));
        P(d, 0x8c, 0f < tmax ? 1f / tmax : 1e8f);
        P(d, 0x94, G(d, 0x90) < tmax ? 1f / (tmax - G(d, 0x90)) : 1e8f);
        P(d, 0xc0, G(d, 0xc0) * 0.1f); P(d, 0xc4, G(d, 0xc4) * 0.1f);
        P(d, 0x10, G(d, 0x10) * 0.0001f);
        float v = G(d, 0x68) * 0.2777778f;
        P(d, 0x68, v); P(d, 0x64, v * 1.2f);
        if (d[0x50] > 10) d[0x50] = 10;
        float s = G(d, 0x80) * 0.017453292f;
        P(d, 0x80, s); P(d, 0x84, 1f / s);
    }

    static void SubPostLoad(byte[] d, string cls, XElement item)
    {
        const float D2R = 0.017453292f;
        switch (cls)
        {
            case "CBikeHandlingData":
                {
                    float v = G(d, 0x18) * D2R;
                    P(d, 0x20, 1f / v); P(d, 0x18, v);
                    foreach (var o in new[] { 0x1c, 0x34, 0x38, 0x50 }) P(d, o, G(d, o) * D2R);
                    break;
                }
            case "CFlyingHandlingData":
                foreach (var o in new[] { 0x80, 0x84, 0x88, 0x8c }) P(d, o, G(d, o) * D2R);
                break;
            case "CCarHandlingData":
            case "CSpecialFlightHandlingData":
                {
                    var (tag, o) = cls == "CCarHandlingData" ? ("strAdvancedFlags", 0x3c) : ("strFlags", 0xb8);
                    var t = item.Element(tag)?.Value.Trim() ?? "";
                    if (t != "") PU(d, o, Convert.ToUInt32(t, 16));
                    break;
                }
        }
    }

    static List<RpfFileEntry> Files()
    {
        RpfFileEntry Get(string path) =>
            (RpfFileEntry)Program.Rpf.GetEntry(path) ?? throw new Exception("missing " + path);
        var files = new List<RpfFileEntry> { Get("update\\update.rpf\\common\\data\\handling.meta") };
        foreach (var dlc in Program.Gfc.DlcActiveRpfs)
        {
            var own = dlc.Path + "\\common\\data\\handling.meta";
            if (Program.Rpf.GetEntry(own) == null) continue;
            var pack = dlc.Path.Split('\\')[^2].ToLowerInvariant();
            var patch = Program.Rpf.GetEntry($"update\\update.rpf\\dlc_patch\\{pack}\\common\\data\\handling.meta");
            files.Add((RpfFileEntry)patch ?? Get(own));
        }
        return files;
    }

    public void Run()
    {
        var seen = new HashSet<uint>();
        int skippedNames = 0, weapon = 0;
        foreach (var fe in Files())
        {
            var xml = XDocument.Load(new MemoryStream(fe.File.ExtractFile(fe)));
            int added = 0;
            foreach (var item in xml.Root.Element("HandlingData").Elements())
            {
                if ((string)item.Attribute("type") != "CHandlingData") throw new Exception($"{fe.Path}: item type {(string)item.Attribute("type")}");
                var name = item.Element("handlingName").Value.Trim();
                if (!seen.Add(Joaat(name))) { skippedNames++; continue; }
                added++;
                var subItems = item.Element("SubHandlingData")?.Elements().ToList() ?? new List<XElement>();
                var d = Build(item, "CHandlingData", 0x170, (_, el, off) => { if (el.Name != "SubHandlingData") throw new Exception("CHandlingData array " + el.Name); });
                PostLoad(d, item);
                BitConverter.GetBytes((ulong)subs.Count).CopyTo(d, 0x158);
                BitConverter.GetBytes((ushort)subItems.Count).CopyTo(d, 0x160);
                BitConverter.GetBytes((ushort)subItems.Count).CopyTo(d, 0x162);
                handling.W.Write(d); handling.End();
                foreach (var si in subItems) WriteSub(si, ref weapon);
                Program.Rep.Count("vehicle_handling_names", fe.Path);
            }
            Program.Log($"handling: {fe.Path}: {added} new");
        }
        Program.Rep.Set("vehicles", new Dictionary<string, object> {
            ["handling"] = handling.Count, ["subhandling"] = subs.Count, ["advanced"] = advanced.Count,
            ["names_defined_earlier"] = skippedNames, ["weapon_handling_unimported"] = weapon });
        Program.Log($"handling {handling.Count}, subhandling {subs.Count}, advanced {advanced.Count}, names defined earlier {skippedNames}");
        cf.Finish();
    }

    void WriteSub(XElement si, ref int weapon)
    {
        var t = (string)si.Attribute("type");
        var d = new byte[0x100];
        if (t == "NULL")
        {
            BitConverter.GetBytes(-2).CopyTo(d, 0);
        }
        else
        {
            var cls = string.IsNullOrEmpty(t) ? "CBaseSubHandlingData" : t;
            if (cls == "CVehicleWeaponHandlingData") weapon++;
            else if (cls != "CBaseSubHandlingData")
            {
                d = Build(si, cls, 0x100, (b, el, off) =>
                {
                    if (cls != "CCarHandlingData") throw new Exception($"{cls} array {el.Name}");
                    var items = el.Elements().ToList();
                    BitConverter.GetBytes((ulong)advanced.Count).CopyTo(b, off);
                    foreach (var a in items)
                    {
                        var ad = Build(a, "CAdvancedData", 0x18, (_, e2, o2) => throw new Exception("CAdvancedData array"));
                        advanced.W.Write(ad); advanced.End();
                    }
                    BitConverter.GetBytes((ushort)items.Count).CopyTo(b, off + 8);
                    BitConverter.GetBytes((ushort)items.Count).CopyTo(b, off + 10);
                });
                SubPostLoad(d, cls, si);
            }
            BitConverter.GetBytes(cls == "CFlyingHandlingData" ? BitConverter.ToInt32(d, 0xc8) : SubType[cls]).CopyTo(d, 0);
        }
        subs.W.Write(d); subs.End();
    }
}
