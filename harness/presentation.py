"""Consume an audited native Present/image map without timestamp interpolation."""
import hashlib
import json
from pathlib import Path


SOURCE_FILES = ('rec.bin', 'session.json', 'video.mp4', 'video_frames.csv')


def validate_map(data: dict, hashes: dict) -> dict[int, int]:
    """Validate the frozen source and complete encoded sequence; gaps stay gaps."""
    version = data.get('version')
    if version not in (1, 2, 3):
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
    unavailable = data.get('unavailable_images', [])
    if version == 1 and unavailable:
        raise RuntimeError('legacy native map cannot hide unavailable images')
    if not images or len(images) + len(unavailable) != data.get('encoded_images'):
        raise RuntimeError('incomplete native encoded image sequence')
    if [r['video_frame'] for r in images + unavailable] != list(range(data['encoded_images'])):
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
        if version == 3 and row['native_tick'] != data['native_script_start_tick'] + frame:
            raise RuntimeError('native presentation clock differs from its audited input phase')
        if 0 <= frame < count:
            if frame in basis and basis[frame] != pose:
                raise RuntimeError('native presentation has ambiguous camera bases')
            basis[frame] = pose
            vmap.setdefault(frame, row['video_frame'])
    missing = [i for i in range(count) if i not in vmap]
    if data.get('missing_script_images') != missing:
        raise RuntimeError('native presentation map conceals missing script images')
    if unavailable:
        # Recorder stops before video EOS; measured later IDs remain visible as
        # unavailable suffixes, never as a fabricated final camera/PAD sample.
        end = data.get('recording_end', {})
        last_tick = data['native_script_start_tick'] + count - 1
        first_missing = missing[0] if missing else count
        suffix_tick = data['native_script_start_tick'] + first_missing if version == 3 else last_tick
        expected_missing = list(range(first_missing, count)) if version == 3 else [count - 1]
        if (end.get('qpc', 0) <= 0 or end.get('file_size', 0) <= 0 or
                end.get('complete_bytes') != end['file_size'] or
                end.get('final_pad_frame') != start + count - 1 or
                end.get('final_captured_present_tick') != suffix_tick - 1 or
                max(r['native_tick'] for r in images) != suffix_tick - 1 or
                not missing or missing != expected_missing):
            raise RuntimeError('unavailable native suffix lacks its complete recording boundary')
        for row in unavailable:
            if (row.get('reason') != 'Present after hook recording ended' or
                    row.get('native_tick', -1) < suffix_tick or
                    row.get('observed_qpc_low', 0) <= end['qpc'] or
                    row.get('observed_qpc_high', 0) <= row['observed_qpc_low'] or
                    row.get('device_id', 0) <= 0 or row.get('present_tid', 0) <= 0 or
                    any(row.get(k) is not None for k in ('basis_hex', 'pad_frame', 'script_frame', 'present_seq'))):
                raise RuntimeError('unavailable native suffix contains an inferred camera/PAD identity')
        if version == 3:
            # The 7399 capture ends two inputs before video EOS. Every missing
            # input needs its own measured later Present; a range alone is no proof.
            ticks = [r['native_tick'] for r in unavailable]
            qpcs = [r['observed_qpc_low'] for r in unavailable]
            devices = [r['device_id'] for r in images + unavailable]
            threads = {r['present_tid'] for r in images}
            if (not set(range(suffix_tick, last_tick + 1)).issubset(ticks) or
                    ticks != sorted(ticks) or qpcs != sorted(qpcs) or
                    len(set(devices)) != len(devices) or
                    any(r['present_tid'] not in threads for r in unavailable)):
                raise RuntimeError('unavailable native suffix lacks measured ordered input Presents')
    elif version == 3:
        raise RuntimeError('native suffix map lacks its unavailable Present evidence')
    return vmap


def native_video_map(source: Path) -> dict[int, int] | None:
    """Prefer measured ID evidence when present; reject a stale proof without fallback."""
    path = source / 'video_present_map.json'
    if not path.exists():
        return None
    hashes = {name: hashlib.file_digest((source/name).open('rb'), 'sha256').hexdigest()
              for name in SOURCE_FILES}
    return validate_map(json.loads(path.read_text()), hashes)
