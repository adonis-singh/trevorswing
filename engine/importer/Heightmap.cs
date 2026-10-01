using System;
using System.IO;
using CodeWalker.GameFiles;

// World height map, common:/data/levels/gta5/heightmap.dat (50 m cells, per cell a max and a min height byte scaled into
// the file's z bounds; rows stored as runs). Written decoded: "grid" (fmt::HeightmapGrid) and "minheights" (one byte per
// cell, row-major from the min corner; cells outside a row's run are 0, which the game reads as the min z as well).
// The game merges heightmapheistisland.dat into the same grid (.data 0x1442ebdd8: 201 x 308 cells from (-4050, -7000));
// that merge is not reproduced, island cells read 0.
sealed class HeightmapImport
{
    readonly string path;
    public HeightmapImport(string path) { this.path = path; }

    public void Run()
    {
        const string rel = "update\\update.rpf\\common\\data\\levels\\gta5\\heightmap.dat";
        var hm = new HeightmapFile();
        hm.Load(Program.Rpf.GetFileData(rel) ?? throw new Exception("missing " + rel), null);
        if (hm.Compressed == 0) throw new Exception("heightmap.dat is not run-compressed");
        var f = new CacheFile(path);
        var g = f.Add("grid", 32);
        g.U(hm.Width); g.U(hm.Height); g.F3(hm.BBMin); g.F3(hm.BBMax); g.End();
        var m = f.Add("minheights", 1);
        foreach (var b in hm.MinHeights) { m.W.Write(b); m.End(); }
        f.Finish();
        Program.Rep.Count("heightmap", "cells", hm.MinHeights.Length);
    }
}
