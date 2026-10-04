"""Consume an audited native Present/image map without timestamp interpolation."""
import hashlib
import json
from pathlib import Path


SOURCE_FILES = ('rec.bin', 'session.json', 'video.mp4', 'video_frames.csv')


def validate_map(data: dict, hashes: dict) -> dict[int, int]:
    """Validate the frozen source and complete encoded sequence; gaps stay gaps."""
    if data.get('version') != 1:
        raise RuntimeError('unsupported native presentation map')
    if any(data.get('source_hashes', {}).get(name) != hashes[name] for name in SOURCE_FILES):
        raise RuntimeError('native presentation map belongs to a different recording/video')
    for key in ('native_present_identity_proven', 'primary_camera_clock_proven', 'pad_phase_proven'):
        if data.get(key) is not True:
            raise RuntimeError(f'native presentation map has no {key} proof')
    if set(data.get('proof_hashes', {})) != {'native_image', 'primary_camera', 'pad_phase'}:
        raise RuntimeError('native presentation map lacks its source proof identities')
    if any(len(v) != 64 or any(c not in '0123456789abcdef' for c in v)
           for v in data['proof_hashes'].values()):
        raise RuntimeError('invalid native presentation proof hash')
    images = data.get('images', [])
    if not images or len(images) != data.get('encoded_images'):
        raise RuntimeError('incomplete native encoded image sequence')
    if [r['video_frame'] for r in images] != list(range(len(images))):
        raise RuntimeError('native encoded image sequence is missing or repeated')
    start, count = data['script_start_frame'], data['actual_pad_rows']
    vmap, basis = {}, {}
    for row in images:
        if row['device_id'] <= 0 or row['present_seq'] <= 0 or row['present_tid'] <= 0:
            raise RuntimeError('native presentation identity is unavailable')
        pose = row['basis_hex']
        if len(pose) != 128 or any(c not in '0123456789abcdef' for c in pose):
            raise RuntimeError('native presentation camera basis is unavailable')
        frame = row['script_frame']
        if frame is None:
            if row['pad_frame'] is not None or row['native_tick'] >= data['native_script_start_tick']:
                raise RuntimeError('native presentation hides an in-script image as setup')
            continue
        if frame != row['pad_frame'] - start:
            raise RuntimeError('native presentation script phase differs from its audited clock')
        if 0 <= frame < count:
            if frame in basis and basis[frame] != pose:
                raise RuntimeError('native presentation has ambiguous camera bases')
            basis[frame] = pose
            vmap.setdefault(frame, row['video_frame'])
    missing = [i for i in range(count) if i not in vmap]
    if data.get('missing_script_images') != missing:
        raise RuntimeError('native presentation map conceals missing script images')
    return vmap


def native_video_map(source: Path) -> dict[int, int] | None:
    """Prefer measured ID evidence when present; reject a stale proof without fallback."""
    path = source / 'video_present_map.json'
    if not path.exists():
        return None
    hashes = {name: hashlib.file_digest((source/name).open('rb'), 'sha256').hexdigest()
              for name in SOURCE_FILES}
    return validate_map(json.loads(path.read_text()), hashes)
