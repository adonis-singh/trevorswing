#!/usr/bin/env python3
"""Records the differential test set.

  record_testset.py              record every harness/testset/*.json session into data/recordings/testset.new/,
                                 rename it to testset.<MMDD-HHMM>, point the data/recordings/testset symlink
                                 at it and rewrite tests/testset.txt (the 3 newest sets stay on disk, and
                                 older ones that a gta/harness/sbs config uses as its MSM2 reference)
  MSM2_OWNER=<you> record_testset.py --dev NAME [SPEC...] [--changed] [--as OUT] [--retake] [--from-load]
                                 record session NAME into data/recordings/dev/OUT (default NAME; no swap), for
                                 tuning; the MSM2 lock is taken as MSM2_OWNER. SPEC (e.g. wallrun.spec) limits
                                 the union to those test set specs plus DEV_SPECS; --changed adds every spec
                                 committed since data/recordings/testset was recorded. A dev recording that a
                                 gta/harness/sbs config uses as its MSM2 reference is replaced only with --retake;
                                 --from-load records from the main menu on (msm2.py record --from-load)
  record_testset.py --check      fail if the committed specs do not merge; exit 1 if they differ from those
                                 the current test set used
  harness/testset_daily.sh       record the set every day at 00:05 on msm2b (tmux session harness-rec; log
                                 data/scratch/harness/testset.log)

Every session is recorded with the union of the harness/hook/specs/testset/*.spec files committed at HEAD
(msm2.merge_specs), merged once at the start of the run into testset.new/union.spec so every session has the
same hooks even if spec files change during the run. A run that dies (earlyoom, a boot or screenshot timeout)
is continued by starting record_testset.py again: testset.new/spec_blobs.json keeps the run's specs, finished
sessions are kept, a session recorded but not checked is only checked. Delete testset.new to start over
with the HEAD specs. Every session also captures video.mp4 with its frame map (harness/video.py).
Session file:
  {"save": <data/saves dir>, "pad": <pad script>, "pad_ms": [<game ms of each pad line>] (harness/pad_ms.py),
   "hero": "miles"|"peter", "stall": "<period>:<ms>,...",
   "expect_states": {<hero state class>: <minimum times entered>}, "covers": <text>}
The run fails if a hook cannot be installed (the DLL exits the game; the error shows the hook log's FATAL
line). A session whose hero enters a state fewer times than expected, or ends up swimming, is recorded again
(up to TRIES times in all, and TRIES more after all other sessions); if every try fails, the last one is
kept in the set directory but left out of tests/testset.txt and listed under problems.sessions_failed (the pads are not
deterministic; one bad session should not throw away the others). Hooks never called
in any session and dumps unreadable in every call are listed under "problems" in summary.json and printed.
The MSM2 lock is taken for each recording and released after it, so other workstreams can get in between;
each session joins the lock queue right behind its head (msm2.queue_ahead second=True), so test set
sessions alternate with other workstreams' sessions. While a run is active, the other MSM2 instance takes
no new session (msm2.testset_run_instance).
"""
import json
import os
import shutil
import sys
import tempfile
import time
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msm2
import recording
import states

REPO = msm2.REPO
OWNER = "msm2-harness"
SESSIONS = REPO / "harness/testset"
SPEC_DIR = REPO / "harness/hook/specs/testset"
REC = msm2.RECORDINGS
TESTSET_TXT = REPO / "tests/testset.txt"


DEV_SPECS = ("frame.spec", "state.spec")  # frame_dt plays the pad; hero_update/state_enter feed the state check


def spec_sources():
    """[(repo path, git blob hash)] of the test set spec files committed at HEAD (uncommitted edits and
    new files are not part of the test set until committed)."""
    out = msm2.sh("git", "-C", str(REPO), "ls-tree", "HEAD", str(SPEC_DIR.relative_to(REPO)) + "/")
    rows = [l.split(None, 3) for l in out.splitlines()]
    return sorted((path, blob) for _, _, blob, path in rows if path.endswith(".spec"))


def write_union(path, sources):
    """Union of the committed spec files (msm2.merge_specs) written to path."""
    tmp = path.parent / (path.name + ".src")
    tmp.mkdir()
    files = []
    for p, blob in sources:
        f = tmp / Path(p).name
        f.write_text(msm2.sh("git", "-C", str(REPO), "cat-file", "blob", blob))
        files.append(f)
    path.write_text(msm2.merge_specs(files))
    shutil.rmtree(tmp)


def committed_specs_changed():
    """True if the committed test set specs differ from the ones data/recordings/testset was recorded with."""
    summary = REC / "testset/summary.json"
    return not summary.exists() or json.loads(summary.read_text())["spec_blobs"] != dict(spec_sources())


TRIES = 3
ROUNDS = 2  # sessions failing all TRIES are retaken once more after the others (load comes and goes)


def record_session(name, union, sources):
    """A session failing its state check is recorded again, up to TRIES times (the replays drift: the same pad
    can end in the water). So is a recording that fails (the game dies, a boot timeout, a video frame
    count mismatch), except on a hook DLL FATAL, which would fail every time."""
    session_dir = f"testset.new/{name}"
    attempt = 1
    while True:
        try:
            meta = record_one(name, session_dir, union, sources, attempt)
        except msm2.HookFatal:
            raise
        except Exception as e:
            if attempt >= TRIES:
                raise
            print(f"{name}: try {attempt} failed: {e!r}", flush=True)
            attempt += 1
            continue
        if not meta["check_failed"] or meta["try"] >= TRIES:
            return meta
        attempt = meta["try"] + 1
        shutil.rmtree(REC / session_dir)


def record_one(name, session_dir, union, sources, attempt=1, owner=OWNER, from_load=False):
    """Record and check one session. A session.json with a check result is a session finished earlier in this
    run; one without is a finished recording whose check did not run."""
    cfg = json.loads((SESSIONS / f"{name}.json").read_text())
    done = REC / session_dir / "session.json"
    if done.exists():
        meta = json.loads(done.read_text())
        if "check_failed" in meta:
            meta.setdefault("try", 1)
            print(f"{name}: recorded earlier in this run (try {meta['try']}), {meta['check_failed'] or 'ok'}")
            return meta
    else:
        shutil.rmtree(REC / session_dir, ignore_errors=True)
        while not msm2.try_lock(owner, second=True):
            time.sleep(30)
        os.environ["MSM2_OWNER"] = owner
        try:
            meta = msm2.record(session_dir, cfg["save"], REPO / cfg["pad"], cfg["pad_ms"], [union], cfg.get("stall"),
                               cfg["hero"], video=True, from_load=from_load)
        finally:
            if msm2.game_started():
                msm2.stop()
            msm2.unlock()
    start = meta["script_start_frame"] if meta.get("from_load") else 0
    counts = Counter(s.removeprefix("Hero::") for _, s in states.hero_states(
        recording.load(REC / session_dir, states.HOOKS), start))
    meta["specs"] = [p for p, _ in sources]
    meta["spec_blobs"] = dict(sources)
    meta["covers"] = cfg["covers"]
    meta.setdefault("try", attempt)
    meta["hero_states"] = dict(counts.most_common())
    (REC / session_dir / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    short = {s: counts[s] for s, n in cfg["expect_states"].items() if counts[s] < n}
    meta["check_failed"] = (f"states entered fewer times than expected {cfg['expect_states']}: {short}" if short
                            else "the hero ended up in the water" if counts["HeroStateSwim"] else None)
    (REC / session_dir / "session.json").write_text(json.dumps(meta, indent=2) + "\n")
    print(f"{name}: {meta['check_failed'] or 'ok'}, states {dict(counts.most_common(8))}")
    return meta


def check_set(metas):
    """Per-hook totals over the set, plus problems: hooks never called in any session (wrong RVA, or a path
    the pads never reach) and dumps unreadable in every call of their hook (wrong address expression)."""
    total = {}
    for m in metas.values():
        for h, v in m["hooks"].items():
            t = total.setdefault(h, {"calls": 0, "records_pre": 0, "records_post": 0, "bytes": 0, "unreadable": Counter()})
            for k in ("calls", "records_pre", "records_post", "bytes"):
                t[k] += v[k]
            t["unreadable"].update(v["unreadable"])
    uncalled = [h for h, t in total.items() if t["calls"] == 0]
    dead = [f"{h}: {lab}" for h, t in total.items() for lab, n in t["unreadable"].items()
            if n == t["records_post" if lab.startswith("post") else "records_pre"]]
    return ({h: {**t, "unreadable": dict(t["unreadable"])} for h, t in total.items()},
            {"hooks_never_called": uncalled, "dumps_never_readable": dead})


KEEP_SETS = 3


def set_dir(summary):
    recorded = time.strptime(json.loads(summary.read_text())["recorded"], "%Y-%m-%d %H:%M:%S")
    return REC / f"testset.{time.strftime('%m%d-%H%M', recorded)}"


def publish(new, cur):
    """new becomes testset.<MMDD-HHMM> and the testset symlink switches to it in one rename. The sets it
    replaces stay on disk (a reader that resolved the link keeps reading one consistent set). Older sets
    require the normal reference/job audit and 30-minute board notice before deletion."""
    final = set_dir(new / "summary.json")
    new.rename(final)
    if cur.exists() and not cur.is_symlink():
        cur.rename(set_dir(cur / "summary.json"))
    link = REC / ".testset.link"
    link.unlink(missing_ok=True)
    link.symlink_to(final.name)
    os.replace(link, cur)
    refs = {d.parent for d in msm2.sbs_references()}
    for old in sorted(REC.glob("testset.[0-9]*"))[:-KEEP_SETS]:
        if old.resolve() not in refs:
            print(f"cleanup review: {old} (reference/job audit and 30-minute board notice required)", flush=True)


def main():
    args = sys.argv[1:]
    if args in (["--help"], ["-h"]):
        print(__doc__)
        return
    if args and args != ["--check"] and args[0] != "--dev":
        print("usage: record_testset.py [--check | --dev NAME ... | --help]", file=sys.stderr)
        sys.exit(2)
    sources = spec_sources()
    scratch = REPO / "data/scratch" / OWNER
    scratch.mkdir(parents=True, exist_ok=True)
    if sys.argv[1:2] == ["--check"]:
        with tempfile.TemporaryDirectory(prefix="spec-check-", dir=scratch) as stage:
            write_union(Path(stage) / "union.spec", sources)
        changed = committed_specs_changed()
        print("committed specs changed since the test set was recorded" if changed else "test set is current")
        sys.exit(1 if changed else 0)
    if sys.argv[1:2] == ["--dev"]:
        import argparse
        ap = argparse.ArgumentParser(prog="record_testset.py --dev")
        ap.add_argument("session")
        ap.add_argument("specs", nargs="*")
        ap.add_argument("--as", dest="out")
        ap.add_argument("--retake", action="store_true")
        ap.add_argument("--changed", action="store_true")
        ap.add_argument("--from-load", action="store_true")
        a = ap.parse_args(sys.argv[2:])
        out = a.out or a.session
        if a.changed:
            recorded = json.loads((REC / "testset/summary.json").read_text())["spec_blobs"]
            a.specs += [Path(p).name for p, b in sources if recorded.get(p) != b]
            assert a.specs, "no spec changed since data/recordings/testset was recorded"
            print(f"specs changed since the test set: {a.specs}")
        if a.specs:
            missing = set(a.specs) - {Path(p).name for p, _ in sources}
            assert not missing, f"not committed test set specs: {sorted(missing)}"
            sources = [(p, b) for p, b in sources if Path(p).name in {*a.specs, *DEV_SPECS}]
        ref = msm2.sbs_references().get((REC / "dev" / out).resolve())
        assert a.retake or not ref, f"dev/{out} is the MSM2 reference of gta/harness/sbs/{ref}: --as another name, " \
                                    f"or --retake to replace it"
        shutil.rmtree(REC / "dev" / out, ignore_errors=True)
        # msm2.record retains the exact merged text in the capture's spec.spec, including failed takes.
        with tempfile.TemporaryDirectory(prefix="dev-spec-", dir=scratch) as stage:
            union = Path(stage) / "union.spec"
            write_union(union, sources)
            record_one(a.session, f"dev/{out}", union, sources, owner=os.environ["MSM2_OWNER"], from_load=a.from_load)
        return
    run_lock()
    record_set(sources)


RUN_LOCK = msm2.TESTSET_RUN


def run_lock():
    """One full test set run at a time (a second one would delete the first one's testset.new). The lock
    directory's file "run" holds the PID and the instance (msm2.testset_run_instance keeps the other instance
    free meanwhile); it is released at exit and taken over only if that PID is gone."""
    import atexit
    try:
        RUN_LOCK.mkdir()
    except FileExistsError:
        pid = int((RUN_LOCK / "run").read_text().split()[0])
        assert not Path(f"/proc/{pid}").exists(), f"another test set run is active (pid {pid})"
        shutil.rmtree(RUN_LOCK)
        RUN_LOCK.mkdir()
    tmp = RUN_LOCK / ".run"
    tmp.write_text(f"{os.getpid()} {msm2.INSTANCE}\n")
    os.replace(tmp, RUN_LOCK / "run")
    atexit.register(shutil.rmtree, RUN_LOCK)


def record_set(sources):
    import evidence
    names = sorted(p.stem for p in SESSIONS.glob("*.json"))
    new, cur = REC / "testset.new", REC / "testset"
    union, blobs = new / "union.spec", new / "spec_blobs.json"
    if blobs.exists():
        sources = sorted(json.loads(blobs.read_text()).items())
        print(f"resuming the unfinished run in {new} with its own specs")
    else:
        shutil.rmtree(new, ignore_errors=True)
        new.mkdir()
        write_union(union, sources)
        blobs.write_text(json.dumps(dict(sources), indent=2) + "\n")
    t0 = time.time()
    metas = {name: record_session(name, union, sources) for name in names}
    for _ in range(ROUNDS - 1):
        failed = [n for n in names if metas[n]["check_failed"]]
        if not failed:
            break
        print(f"retaking the sessions that failed every try: {failed}", flush=True)
        for n in failed:
            shutil.rmtree(new / n)
            metas[n] = record_session(n, union, sources)
    hooks, problems = check_set(metas)
    problems["sessions_failed"] = {n: m["check_failed"] for n, m in metas.items() if m["check_failed"]}
    passed = [n for n in names if not metas[n]["check_failed"]]
    assert passed, "no session passed its state checks"
    summary = {
        "problems": problems,
        "recorded": time.strftime("%Y-%m-%d %H:%M:%S"), "minutes": round((time.time() - t0) / 60, 1),
        "spec_blobs": dict(sources),
        "sessions": {n: {k: m[k] for k in ("frames", "rec_bytes", "uncalled_hooks", "check_failed")}
                        | {"video_fps": m["video"]["fps"]}
                     for n, m in metas.items()},
        "hooks": hooks,
    }
    (new / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
    publish(new, cur)
    TESTSET_TXT.write_text(
        "# Recording sessions (directories under data/recordings/) that every differential test runs on.\n"
        "# A system is verified only when its test passes on every session listed here.\n"
        "# Written by harness/record_testset.py; sessions are defined in harness/testset/*.json.\n"
        + "".join(f"testset/{n}\n" for n in passed))
    frames = sum(m["frames"] for m in metas.values())
    print(f"test set: {len(names)} sessions ({len(passed)} in {TESTSET_TXT.name}), {frames} frames, "
          f"{sum(m['rec_bytes'] for m in metas.values()) / 1e9:.2f} GB in {cur}")
    for h, t in sorted(hooks.items(), key=lambda kv: -kv[1]["bytes"]):
        print(f"  {h:28s} {t['calls']:9d} calls  {t['bytes'] / frames / 1e3:7.1f} KB/frame")
    for k, v in problems.items():
        if v:
            print(f"WARNING {k}: {v}")
    for n in names:
        evidence.evidence(cur / n)


if __name__ == "__main__":
    try:
        main()
    except msm2.HookFatal as e:
        print(str(e), file=sys.stderr, flush=True)
        sys.exit(78)  # The daily launcher must not retry the same invalid hook union.
