using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using CodeWalker.GameFiles;
using SharpDX;

// Animation clips into clips.tsc: every bone track of every clip of the given dictionaries, sampled at each frame of
// its animation (CodeWalker Animation.EvaluateVector4/EvaluateQuaternion, no interpolation). Dictionaries are named
// game ycds (resolved like CodeWalker's GetYcd) or .ycd files on disk (the retargeted trevorswing@* clips).
// A clip is one animation (ClipAnimation) or several evaluated together (ClipAnimationList), each with its own
// start/end/rate (CodeWalker GetPlaybackTime).
sealed class ClipImport
{
    readonly CacheFile cf;
    readonly Section clips, anims, tracks, values;

    public ClipImport(string path)
    {
        cf = new CacheFile(path);
        clips = cf.Add("clips", 28); anims = cf.Add("anims", 28); tracks = cf.Add("tracks", 16); values = cf.Add("values", 16);
    }

    public void Add(string dict)
    {
        YcdFile y; string dictName;
        if (dict.EndsWith(".ycd"))
        {
            var data = File.ReadAllBytes(dict);
            var entry = RpfFile.CreateResourceFileEntry(ref data, 0);
            y = new YcdFile();
            y.Load(ResourceBuilder.Decompress(data), entry);
            dictName = Path.GetFileNameWithoutExtension(dict);
        }
        else
        {
            if (!Program.Gfc.YcdDict.TryGetValue(JenkHash.GenHash(dict), out var e)) throw new Exception("no clip dictionary " + dict);
            y = Program.Rpf.GetFile<YcdFile>(e);
            dictName = dict;
        }
        var S = cf.Str;
        int n = 0;
        foreach (var kv in y.ClipMap.OrderBy(k => k.Value.Clip.ShortName))
        {
            var clip = kv.Value.Clip;
            string name = clip.ShortName;
            float duration;
            uint astart = (uint)anims.Count;
            switch (clip)
            {
                case ClipAnimation ca:
                    duration = (ca.EndTime - ca.StartTime) / ca.Rate;
                    WriteAnim(ca.Animation, ca.StartTime, ca.EndTime, ca.Rate);
                    break;
                case ClipAnimationList cl:
                    duration = cl.Duration;
                    foreach (var e in cl.Animations.Data) WriteAnim(e.Animation, e.StartTime, e.EndTime, e.Rate);
                    break;
                default: throw new Exception($"{dictName}/{name}: {clip.GetType().Name} clips are not supported");
            }
            clips.U(JenkHash.GenHash(dictName)); clips.U(S.Get(dictName)); clips.U(JenkHash.GenHash(name.ToLowerInvariant())); clips.U(S.Get(name));
            clips.F(duration); clips.U(astart); clips.U((uint)anims.Count - astart);
            clips.End();
            n++;
        }
        Program.Rep.Count("clips", dictName, n);
        Program.Log($"clips {dictName}: {n}");
    }

    void WriteAnim(Animation a, float start, float end, float rate)
    {
        uint tstart = (uint)tracks.Count;
        for (int i = 0; i < a.BoneIds.data_items.Length; i++)
        {
            var bid = a.BoneIds.data_items[i];
            bool quat = bid.Unk0 == 1;
            tracks.U(bid.BoneId); tracks.U(bid.Track); tracks.U(quat ? 1u : 0u); tracks.U((uint)values.Count);
            tracks.End();
            for (int f = 0; f < a.Frames; f++)
            {
                var fp = new Animation.FramePosition { Frame0 = f, Frame1 = f + 1, Alpha0 = 1, Alpha1 = 0 };
                if (quat) { var q = a.EvaluateQuaternion(fp, i, false); values.F(q.X); values.F(q.Y); values.F(q.Z); values.F(q.W); }
                else values.F4(a.EvaluateVector4(fp, i, false));
                values.End();
            }
        }
        anims.F(start); anims.F(end); anims.F(rate); anims.F(a.Duration); anims.U(a.Frames); anims.U(tstart); anims.U((uint)tracks.Count - tstart);
        anims.End();
    }

    public void Finish() => cf.Finish();
}
