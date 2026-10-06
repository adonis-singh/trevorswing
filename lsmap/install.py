"""Install / remove the lsmap mod: a raw archive d/mods/lsmap plus a patched toc, in a hard-linked copy of the MSM2
install (~/Games/MSM2-lsmap, made by `cp -al ~/Games/MSM2 ~/Games/MSM2-lsmap`). The shipped install is never written:
the copy's toc is unlinked before the patched one is written, and the source assets are read from the shipped toc.
Run the copy with MSM2_ENV=MSM2_GAME_DIR=$HOME/Games/MSM2-lsmap (harness/run-msm2.sh).
"""
import hashlib
import os

from dat1 import Asset
from toc import Toc

SHIPPED = os.path.expanduser('~/Games/MSM2')
GAME = os.path.expanduser('~/Games/MSM2-lsmap')
SHIPPED_SHA1 = '318f4345f3a1e8604f2abdb4b3d266ee82cbcc32'  # v1.130.0.0 toc (Overstrike's table)
ARCHIVE = 'd\\mods\\lsmap'


def sha1(path):
    return hashlib.sha1(open(path, 'rb').read()).hexdigest()


def install(assets, texture_meta):
    shipped_toc = os.path.join(SHIPPED, 'toc')
    assert sha1(shipped_toc) == SHIPPED_SHA1, 'the shipped toc changed'
    assert os.path.isdir(GAME), f'make the hard-linked copy first: cp -al {SHIPPED} {GAME}'
    t = Toc(shipped_toc)
    arch = t.add_archive(ARCHIVE)
    os.makedirs(os.path.join(GAME, 'd', 'mods'), exist_ok=True)
    with open(os.path.join(GAME, 'd', 'mods', 'lsmap'), 'wb') as f:
        for asset_id, blob in sorted(assets.items()):
            a = Asset(blob)
            body = a.body()
            while f.tell() % 16:
                f.write(b'\0')
            off = f.tell()
            f.write(body)
            t.put(asset_id, arch, off, len(body), a.header())
    for asset_id, meta in texture_meta.items():
        t.put_texture_meta(asset_id, meta)
    toc_path = os.path.join(GAME, 'toc')
    os.remove(toc_path)  # it is a hard link to the shipped toc until now
    t.save(toc_path)
    print('installed', len(assets), 'assets,', len(texture_meta), 'textures; archive',
          os.path.getsize(os.path.join(GAME, 'd', 'mods', 'lsmap')), 'bytes, in', GAME)


def remove():
    toc_path = os.path.join(GAME, 'toc')
    os.remove(toc_path)
    os.link(os.path.join(SHIPPED, 'toc'), toc_path)
    p = os.path.join(GAME, 'd', 'mods', 'lsmap')
    if os.path.exists(p):
        os.remove(p)
    print('removed; the copy\'s toc is the shipped one again')
