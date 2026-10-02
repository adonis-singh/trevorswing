using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using CodeWalker.GameFiles;

// Animation clips into clips.tsc (engine/include/tse/cache_format.h). Dictionaries are named game ycds (resolved like
// CodeWalker's GetYcd) or .ycd files on disk (the retargeted trevorswing@* clips). A clip is one animation
// (ClipAnimation) or several evaluated together (ClipAnimationList), each with its own start/end/rate.
// Animations keep rage's compressed form: each sequence's 32-byte header and data verbatim (what crAnimation
// evaluation reads, engine/src/core/anim.cpp), plus per sequence and track the channel ops in the 6-byte layout of
// the sequence's root motion refs {u8 channel type, u8 component (cached quaternions: quat index), u16 data dword
// offset, u16 frame bit offset}, in channel type order. Where a sequence has root motion refs, the ops built here for
// the mover tracks must equal them.
sealed class ClipImport
{
    readonly CacheFile cf;
    readonly Section clips, anims, tracks, seqs, trackOps, ops, seqData;
    long seqBytes;
    int refsChecked;

    public ClipImport(string path)
    {
        cf = new CacheFile(path);
        clips = cf.Add("clips", 32); anims = cf.Add("anims", 48); tracks = cf.Add("tracks", 12); seqs = cf.Add("seqs", 16);
        trackOps = cf.Add("trackops", 8); ops = cf.Add("ops", 6); seqData = cf.Add("seqdata", 16);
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
            uint kind;
            uint astart = (uint)anims.Count;
            string what = dictName + "/" + name;
            switch (clip)
            {
                case ClipAnimation ca:
                    duration = (ca.EndTime - ca.StartTime) / ca.Rate;
                    kind = 1;
                    WriteAnim(ca.Animation, ca.StartTime, ca.EndTime, ca.Rate, what);
                    break;
                case ClipAnimationList cl:
                    duration = cl.Duration;
                    kind = 2;
                    foreach (var e in cl.Animations.Data) WriteAnim(e.Animation, e.StartTime, e.EndTime, e.Rate, what);
                    break;
                default: throw new Exception($"{what}: {clip.GetType().Name} clips are not supported");
            }
            clips.U(JenkHash.GenHash(dictName)); clips.U(S.Get(dictName)); clips.U(JenkHash.GenHash(name.ToLowerInvariant())); clips.U(S.Get(name));
            clips.F(duration); clips.U(astart); clips.U((uint)anims.Count - astart); clips.U(kind);
            clips.End();
            n++;
        }
        Program.Rep.Count("clips", dictName, n);
        Program.Log($"clips {dictName}: {n}, mover tracks matching their root motion refs so far {refsChecked}");
    }

    void WriteAnim(Animation a, float start, float end, float rate, string what)
    {
        var bones = a.BoneIds.data_items;
        uint tstart = (uint)tracks.Count, sstart = (uint)seqs.Count;
        foreach (var bid in bones)
        {
            if (bid.Unk0 > 2) throw new Exception($"{what}: track {bid.Track}/{bid.BoneId} of type {bid.Unk0}");
            tracks.U(bid.BoneId); tracks.U(bid.Track); tracks.U(bid.Unk0);
            tracks.End();
        }
        foreach (var s in a.Sequences.data_items)
        {
            seqs.U((uint)seqBytes); seqs.U(32 + s.DataLength); seqs.U((uint)trackOps.Count); seqs.U(0);
            seqs.End();
            WriteSequence(s);
            for (int i = 0; i < bones.Length; i++)
            {
                uint ostart = (uint)ops.Count;
                var built = new List<byte[]>();
                var chans = i < s.Sequences.Length ? s.Sequences[i].Channels : null;
                if (chans != null)
                    foreach (var c in chans.Where(c => c != null).OrderBy(c => (int)c.Type))
                    {
                        var op = new byte[6];
                        op[0] = (byte)c.Type;
                        op[1] = (byte)c.GetReferenceIndex();
                        op[2] = (byte)c.DataOffset; op[3] = (byte)(c.DataOffset >> 8);
                        op[4] = (byte)c.FrameOffset; op[5] = (byte)(c.FrameOffset >> 8);
                        built.Add(op);
                        ops.W.Write(op);
                        ops.End();
                    }
                trackOps.U(ostart); trackOps.U((uint)ops.Count - ostart);
                trackOps.End();
                var b = bones[i];
                if (b.BoneId == 0 && (b.Track == 5 || b.Track == 6))
                {
                    var refs = b.Track == 5 ? s.RootPositionRefs : s.RootRotationRefs;
                    if (refs != null && !refs.Select(r => r.Bytes).SequenceEqual(built, ByteArrayEq.I))
                        throw new Exception($"{what}: mover track {b.Track} ops differ from the sequence's root motion refs");
                    if (refs != null) refsChecked++;
                }
            }
        }
        anims.F(start); anims.F(end); anims.F(rate); anims.F(a.Duration);
        anims.U(a.Frames); anims.U(a.SequenceFrameLimit); anims.U(a.Unknown_10h | (uint)a.Unknown_11h << 8);
        anims.U(sstart); anims.U((uint)seqs.Count - sstart); anims.U(tstart); anims.U((uint)bones.Length); anims.U(0);
        anims.End();
    }

    // The sequence block as rage holds it in memory: header, then Data, padded to 16 bytes.
    void WriteSequence(Sequence s)
    {
        var ms = new MemoryStream();
        var w = new BinaryWriter(ms);
        w.Write((uint)s.Unknown_00h); w.Write(s.DataLength); w.Write(s.Unused_08h); w.Write(s.FrameOffset);
        w.Write(s.RootMotionRefsOffset); w.Write(s.Unused_14h); w.Write(s.NumFrames); w.Write(s.FrameLength);
        w.Write(s.IndirectQuantizeFloatNumInts); w.Write(s.QuantizeFloatValueBits); w.Write(s.ChunkSize);
        w.Write(s.RootMotionRefCounts); w.Write(s.Data);
        if (ms.Length != 32 + s.DataLength) throw new Exception("sequence header is not 32 bytes");
        while (ms.Length % 16 != 0) w.Write((byte)0);
        var bytes = ms.ToArray();
        for (int o = 0; o < bytes.Length; o += 16)
        {
            seqData.W.Write(bytes, o, 16);
            seqData.End();
        }
        seqBytes += bytes.Length;
    }

    sealed class ByteArrayEq : IEqualityComparer<byte[]>
    {
        public static readonly ByteArrayEq I = new ByteArrayEq();
        public bool Equals(byte[] x, byte[] y) => x.AsSpan().SequenceEqual(y);
        public int GetHashCode(byte[] b) => b.Length;
    }

    public void Finish() => cf.Finish();
}
