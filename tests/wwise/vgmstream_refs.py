"""Writes the reference set for wwise_wem_test: every Wwise Vorbis (fmt 0xFFFF) and Wwise Opus (0x3041) medium of the
hero traversal, foley and footstep soundbanks, whole (the streamed asset
0xE000000000000000 | media id when the bank holds only a prefetch, else the bank's copy), and the decode of a
vgmstream-cli built with FFmpeg (its Opus decoder).
data/venv/bin/python tests/wwise/vgmstream_refs.py  ->  data/audio/vgmstream/<media id>.wem, .wav"""
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "assets"))
from msm2lib.core import extract_by_name, toc  # noqa: E402

BANKS = ["chr_playable_traversal_shared", "chr_playable_traversal_spiderpete", "chr_playable_traversal_spidermiles",
         "chr_playable_foley_shared", "chr_playable_vanity_foot_spih", "chr_playable_vanity_foot_spim_classic"]
VGMSTREAM = ROOT / "data/tools/vgmstream/build/cli/vgmstream-cli"
OUT = ROOT / "data/audio/vgmstream"


def bank_media(bank):
    """{media id: bytes} from DIDX {u32 id, u32 offset in DATA, u32 size} and DATA."""
    raw = extract_by_name(f"sound\\banks\\{bank}.soundbank")
    p, chunks = raw.find(b"BKHD"), {}
    while p + 8 <= len(raw):
        size = struct.unpack_from("<I", raw, p + 4)[0]
        chunks[raw[p:p + 4]] = raw[p + 8:p + 8 + size]
        p += 8 + size
    didx = chunks.get(b"DIDX", b"")
    return {i: chunks[b"DATA"][o:o + n] for i, o, n in (struct.unpack_from("<III", didx, k) for k in range(0, len(didx), 12))}


OUT.mkdir(parents=True, exist_ok=True)
t = toc()
media = {}
for b in BANKS:
    media.update(bank_media(b))
media = {i: e for i, e in media.items() if struct.unpack_from("<H", e, 0x14)[0] in (0xFFFF, 0x3041)}
streamed = 0
for mid, embedded in sorted(media.items()):
    entry = t.find(0xE000000000000000 | mid)
    if entry:
        body = t.extract(entry[0])
        body = body[body.find(b"RIFF"):]
        streamed += 1
    else:
        body = embedded
    wem = OUT / f"{mid}.wem"
    wem.write_bytes(body)
    subprocess.run([str(VGMSTREAM), "-i", "-o", str(OUT / f"{mid}.wav"), str(wem)], check=True, capture_output=True)
print(f"{len(media)} media ({streamed} streamed) in {OUT}")
