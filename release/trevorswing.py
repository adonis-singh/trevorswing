#!/usr/bin/env python3
"""TrevorSwing Linux (Proton + Controller) asset builder, installer, and uninstaller.

Builds all required runtime assets and tuning files directly from the player's own
GTA V Enhanced and Marvel's Spider-Man 2 PC installations (zero recordings, zero
redistributed game files), installs non-destructively into GTA V Enhanced with a
tracked manifest, and cleanly uninstalls without touching saves or other mods.

Usage:
  trevorswing.py detect  [--gta <dir>] [--msm2 <dir>]
  trevorswing.py build   [--gta <dir>] [--msm2 <dir>] [--stage <dir>] [--jobs N] [--force]
  trevorswing.py install [--gta <dir>] [--msm2 <dir>] [--stage <dir>] [--bin-dir <dir>] [--reuse-assets <dir>]
  trevorswing.py uninstall [--gta <dir>] [--purge-config]
  trevorswing.py status  [--gta <dir>]
"""
from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
# Works both inside a git checkout (<repo>/release/trevorswing.py) and inside a staged release bundle (<dist>/trevorswing.py).
REPO = HERE.parent if (HERE.parent / "anim").is_dir() else HERE

MANIFEST_REL = Path("TrevorSwing/install-manifest.json")
DLC_ENTRY = "dlcpacks:/trevorswing/"

STEAM_APP_GTAV_ENHANCED = "3240220"
STEAM_APP_MSM2 = "2651280"

RAGEOPENV_DEFAULT_INI = """[config]
console=false
[log]
info=true
mods=true
rpf=true
device=true
"""

DEFAULT_TREVORSWING_INI_TEMPLATE = """# TrevorSwing settings (the in-game menu: L3 + R3 or F8)
control=fists
all_perks=1
wings_mesh=1
rumble=msm2
audio_volume=100
notices=1
msm2_dir={msm2_dir}
"""


# ---------------------------------------------------------------------------
# Steam / game install detection
# ---------------------------------------------------------------------------

def _steam_library_roots() -> list[Path]:
    roots: list[Path] = []
    candidates = [
        Path.home() / ".local/share/Steam",
        Path.home() / ".steam/steam",
        Path.home() / ".steam/root",
        Path.home() / ".var/app/com.valvesoftware.Steam/.local/share/Steam",
    ]
    seen: set[Path] = set()
    for base in candidates:
        vdf = base / "steamapps/libraryfolders.vdf"
        if base.is_dir():
            rb = base.resolve()
            if rb not in seen:
                seen.add(rb)
                roots.append(rb)
        if vdf.is_file():
            text = vdf.read_text(encoding="utf-8", errors="ignore")
            for m in re.finditer(r'"path"\s+"([^"]+)"', text):
                p = Path(m.group(1).replace("\\\\", "/")).expanduser()
                if p.is_dir():
                    rp = p.resolve()
                    if rp not in seen:
                        seen.add(rp)
                        roots.append(rp)
    return roots


def detect_gta(override: str | None = None) -> Path | None:
    if override:
        p = Path(override).expanduser().resolve()
        if not (p / "GTA5_Enhanced.exe").is_file():
            raise SystemExit(f"GTA5_Enhanced.exe not found in {p}")
        return p
    if env := os.environ.get("GTA_DIR"):
        p = Path(env).expanduser().resolve()
        if (p / "GTA5_Enhanced.exe").is_file():
            return p
    for root in _steam_library_roots():
        for folder in ("Grand Theft Auto V Enhanced", "Grand Theft Auto V"):
            cand = root / "steamapps/common" / folder
            if (cand / "GTA5_Enhanced.exe").is_file():
                return cand.resolve()
    for fallback in (Path.home() / "Games/GTAV", Path.home() / "Games/GTAV_Enhanced"):
        if (fallback / "GTA5_Enhanced.exe").is_file():
            return fallback.resolve()
    return None


def _is_msm2_dir(p: Path) -> bool:
    return (p / "Spider-Man2.exe").is_file() and (p / "toc").is_file()


def detect_msm2(override: str | None = None) -> Path | None:
    if override:
        p = Path(override).expanduser().resolve()
        if not _is_msm2_dir(p):
            raise SystemExit(f"Spider-Man2.exe and toc not found in {p}")
        return p
    if env := os.environ.get("MSM2_DIR"):
        p = Path(env).expanduser().resolve()
        if _is_msm2_dir(p):
            return p
    for root in _steam_library_roots():
        cand = root / "steamapps/common/Marvel's Spider-Man 2"
        if _is_msm2_dir(cand):
            return cand.resolve()
    for fallback in (Path.home() / "Games/MSM2", Path.home() / "Games/Spider-Man2"):
        if _is_msm2_dir(fallback):
            return fallback.resolve()
    return None


def detect_dotnet() -> str | None:
    if env := os.environ.get("DOTNET"):
        if Path(env).is_file():
            return env
    for local in (REPO / "bin/dotnet/dotnet", REPO / "data/tools/dotnet10/dotnet"):
        if local.is_file():
            return str(local)
    return shutil.which("dotnet")


def _find_tool(name: str, candidates: list[Path], env_var: str | None = None) -> Path:
    if env_var and os.environ.get(env_var):
        p = Path(os.environ[env_var]).expanduser().resolve()
        if p.exists():
            return p
    for c in candidates:
        if c.exists():
            return c.resolve()
    raise SystemExit(f"Required tool '{name}' not found. Checked: {[str(c) for c in candidates]}")


def _resolve_bins(bin_dir: Path | None) -> dict[str, Path]:
    b = bin_dir.resolve() if bin_dir else None
    def pick(name: str, rels: list[Path], env_var: str | None = None) -> Path:
        cands = ([b / name] if b else []) + rels
        return _find_tool(name, cands, env_var)

    return {
        "TrevorSwing.asi": pick("TrevorSwing.asi", [REPO / "bin/TrevorSwing.asi", REPO / "gta/plugin/build/TrevorSwing.asi"]),
        "TrevorSwingCore.dll": pick("TrevorSwingCore.dll", [REPO / "bin/TrevorSwingCore.dll", REPO / "gta/plugin/build/TrevorSwingCore.dll"]),
        "TrevorSwingExeTls.dll": pick("TrevorSwingExeTls.dll", [REPO / "bin/TrevorSwingExeTls.dll", REPO / "gta/plugin/build/TrevorSwingExeTls.dll"]),
        "RageOpenV.asi": pick("RageOpenV.asi", [REPO / "bin/RageOpenV.asi", REPO / "data/anim/build/RageOpenV.asi"], "TS_RAGEOPENV_ASI"),
    }


def _resolve_build_tools(bin_dir: Path | None) -> dict[str, Path]:
    b = bin_dir.resolve() if bin_dir else None
    def pick(name: str, rels: list[Path], env_var: str | None = None) -> Path:
        cands = ([b / name] if b else []) + rels
        return _find_tool(name, cands, env_var)

    return {
        "msm2_defaults": pick("msm2_defaults", [REPO / "bin/msm2_defaults", REPO / "release/build/msm2_defaults", REPO / "data/scratch/release/msm2_defaults"]),
        "tse_msm2_extract": pick("tse_msm2_extract", [REPO / "bin/tse_msm2_extract", REPO / "build/engine/tse_msm2_extract", REPO / "data/build-head/latest/build/engine/tse_msm2_extract"], "TS_MSM2_EXTRACT"),
        "ycdtool.dll": pick("ycdtool.dll", [REPO / "bin/ycdtool/ycdtool.dll", REPO / "data/gta/ycdtool/ycdtool.dll"], "YCDTOOL_DLL"),
        "tsimport.dll": pick("tsimport.dll", [REPO / "bin/tsimport/tsimport.dll", REPO / "data/engine/bin/tsimport/tsimport.dll"], "TSIMPORT_DLL"),
        "cwextract.dll": pick("cwextract.dll", [REPO / "bin/cwextract/cwextract.dll", REPO / "volumes/cwextract/bin/Release/net10.0/cwextract.dll"], "CWEXTRACT_DLL"),
    }


# ---------------------------------------------------------------------------
# Non-destructive dlclist.xml & TrevorSwing.ini helpers
# ---------------------------------------------------------------------------

def merge_dlclist(xml_text: str) -> str:
    if DLC_ENTRY in xml_text:
        return xml_text
    m = re.search(r"([ \t]*)</Paths>", xml_text)
    if not m:
        raise ValueError("dlclist.xml is missing </Paths>")
    indent = m.group(1)
    item_indent = indent + ("\t" if "\t" in indent or not indent else "  ")
    return xml_text[: m.start()] + f"{item_indent}<Item>{DLC_ENTRY}</Item>\n" + xml_text[m.start() :]


def unmerge_dlclist(xml_text: str) -> str:
    return re.sub(r"[ \t]*<Item>\s*dlcpacks:/trevorswing/\s*</Item>\r?\n?", "", xml_text)


def update_ini_msm2_dir(ini_path: Path, msm2_dir: Path) -> bool:
    """Create or update TrevorSwing.ini with msm2_dir while preserving all existing user settings.
    Returns True if the file was newly created."""
    msm2_str = str(msm2_dir)
    if not ini_path.exists():
        ini_path.write_text(DEFAULT_TREVORSWING_INI_TEMPLATE.format(msm2_dir=msm2_str), encoding="utf-8")
        return True
    lines = ini_path.read_text(encoding="utf-8").splitlines(keepends=True)
    replaced = False
    out = []
    for line in lines:
        if re.match(r"^\s*msm2_dir\s*=", line):
            out.append(f"msm2_dir={msm2_str}\n")
            replaced = True
        else:
            out.append(line)
    if not replaced:
        if out and not out[-1].endswith("\n"):
            out[-1] += "\n"
        out.append(f"msm2_dir={msm2_str}\n")
    ini_path.write_text("".join(out), encoding="utf-8")
    return False


# ---------------------------------------------------------------------------
# Resumable asset & tuning build pipeline (zero recordings)
# ---------------------------------------------------------------------------

def _run(cmd: list[str], env: dict[str, str], cwd: Path | None = None) -> None:
    print("  $", " ".join(cmd), flush=True)
    subprocess.run(cmd, env=env, cwd=str(cwd) if cwd else None, check=True)


def cmd_build(args: argparse.Namespace) -> int:
    gta = detect_gta(args.gta)
    msm2 = detect_msm2(args.msm2)
    if not gta:
        raise SystemExit("GTA V Enhanced not found. Pass --gta <path-to-GTAV-Enhanced>.")
    if not msm2:
        raise SystemExit("Marvel's Spider-Man 2 not found. Pass --msm2 <path-to-Spider-Man2>.")
    dotnet = detect_dotnet()
    if not dotnet:
        raise SystemExit(".NET 10 runtime ('dotnet') not found in PATH or DOTNET env var.")
    tools = _resolve_build_tools(Path(args.bin_dir) if args.bin_dir else None)

    stage = Path(args.stage).expanduser().resolve()
    work = stage / "work"
    re_dir = work / "re"
    data_dir = work / "data"
    tuning_dir = stage / "tuning"
    graph_dir = stage / "anim/graph"
    cache_dir = stage / "cache"
    wings_dir = work / "webwings"
    fx_dir = work / "spidersense"
    world_root = work / "gta_world"
    markers = work / "markers"
    for d in (work, re_dir, data_dir, tuning_dir, graph_dir, cache_dir, wings_dir, fx_dir, world_root, markers):
        d.mkdir(parents=True, exist_ok=True)

    env = dict(os.environ)
    env.update(
        {
            "GTA_DIR": str(gta),
            "MSM2_DIR": str(msm2),
            "DOTNET": dotnet,
            "TS_RE_DATA": str(re_dir),
            "TS_DATA_DIR": str(data_dir),
            "TS_SKIP_CLIPS_TSC": "1",
            "TS_MSM2_EXTRACT": str(tools["tse_msm2_extract"]),
            "YCDTOOL_DLL": str(tools["ycdtool.dll"]),
            "TSIMPORT_DLL": str(tools["tsimport.dll"]),
            "CWEXTRACT_DLL": str(tools["cwextract.dll"]),
            "TS_WINGS_DIR": str(wings_dir),
            "TS_FX_DIR": str(fx_dir),
            "TS_PACK_BUILD": str(work / "pack_tmp"),
            "TS_GTA_ROOT": str(world_root),
            "VOL_PYTHON": sys.executable,
        }
    )

    def step(name: str, fn) -> None:
        m = markers / f"{name}.done"
        if m.exists() and not args.force:
            print(f"[build] skipping {name} (already complete; pass --force to rebuild)", flush=True)
            return
        print(f"\n[build] === Step: {name} ===", flush=True)
        fn()
        m.write_text(datetime.now(timezone.utc).isoformat() + "\n", encoding="utf-8")

    # 1. Reflection + all 28 recording-free tuning files
    def do_tuning():
        _run(
            [
                sys.executable,
                str(REPO / "release/build_tuning.py"),
                "--msm2",
                str(msm2),
                "--out",
                str(tuning_dir),
                "--work",
                str(work),
                "--defaults-bin",
                str(tools["msm2_defaults"]),
            ],
            env,
        )

    # 2. Animation graphs (peter.tsag, hunter.tsag, swinganims.tsal)
    def do_animgraph():
        (data_dir / "anim/graph").mkdir(parents=True, exist_ok=True)
        _run([sys.executable, str(REPO / "anim/graph_data.py"), "peter", str(data_dir / "anim/graph/peter.tsag")], env)
        _run([sys.executable, str(REPO / "anim/graph_data.py"), "hunter", str(data_dir / "anim/graph/hunter.tsag")], env)
        _run([sys.executable, str(REPO / "anim/swing_anim_list.py"), str(data_dir / "anim/graph/swinganims.tsal")], env)
        for fn in ("peter.tsag", "hunter.tsag", "swinganims.tsal"):
            shutil.copy2(data_dir / "anim/graph" / fn, graph_dir / fn)

    # 3. Skeletons (Trevor from GTA + Peter/Hunter from MSM2)
    def do_skeletons():
        (data_dir / "anim").mkdir(parents=True, exist_ok=True)
        _run([dotnet, str(tools["ycdtool.dll"]), "skeleton", str(gta), "player_two.yft", str(data_dir / "anim/gta_skeleton_player_two.json")], env)
        _run([sys.executable, str(REPO / "assets/extract_skeleton.py"), "--no-render", "peter_spiderman", "hunter"], env)

    # 4. Retargeted .ycd clips (Peter + Hunter + Fire overlays)
    def do_anims():
        _run([sys.executable, str(REPO / "assets/extract_anims.py"), "--npz-only", "peter", "hunter"], env)
        _run([sys.executable, str(REPO / "anim/bake_classes.py"), str(data_dir)], env)
        _run([sys.executable, str(REPO / "anim/bake_classes.py"), "--actor", "hunter", str(data_dir)], env)
        _run([sys.executable, str(REPO / "anim/bake_fire.py"), str(data_dir)], env)
        for fn in ("peter_clips.tsv", "hunter_clips.tsv", "peter_fire_clips.tsv"):
            shutil.copy2(data_dir / "anim/graph" / fn, graph_dir / fn)

    # 5. Web wings ped drawable + spider-sense & web-shell FX dictionary
    def do_fx():
        _run([sys.executable, str(REPO / "gta/plugin/tools/webwings.py"), str(gta), str(wings_dir)], env)
        _run([sys.executable, str(REPO / "gta/plugin/tools/spidersense_fx.py"), "--web-from-msm2", "--out", str(fx_dir)], env)

    # 6. DLC RPF (trevorswing/dlc.rpf)
    def do_dlc():
        ycds = sorted((data_dir / "anim/ycd").glob("trevorswing@*.ycd"))
        if not ycds:
            raise SystemExit(f"No trevorswing@*.ycd dictionaries found in {data_dir / 'anim/ycd'}")
        _run([sys.executable, str(REPO / "anim/pack.py"), "build", str(stage / "dlc.rpf"), *[str(y) for y in ycds]], env)

    # 7. World collision cache (collision.tsc + world.tsc)
    def do_collision():
        _run([dotnet, str(tools["tsimport.dll"]), "--collision", str(gta), str(cache_dir), "-16000", "16000", "-16000", "16000"], env)

    # 8. Whole-map swing volumes & ledge paths (volumes.tsvol + ledgepaths.tslp)
    def do_world():
        _run(["bash", str(REPO / "volumes/run_world.sh"), str(args.jobs)], env)
        shutil.copy2(world_root / "volumes/gta_swing_volumes_world.tsvol", stage / "volumes.tsvol")
        shutil.copy2(world_root / "ledgepaths/gta_ledgepaths_world.tslp", stage / "ledgepaths.tslp")

    step("tuning", do_tuning)
    step("animgraph", do_animgraph)
    step("skeletons", do_skeletons)
    step("anims", do_anims)
    step("fx", do_fx)
    step("dlc", do_dlc)
    step("collision", do_collision)
    step("world", do_world)

    print(f"\n[build] Complete! Staged runtime assets in {stage}")
    return 0


# ---------------------------------------------------------------------------
# Non-destructive manifest-tracked installer & uninstaller
# ---------------------------------------------------------------------------

def _validate_stage(stage: Path) -> None:
    required = [
        stage / "volumes.tsvol",
        stage / "ledgepaths.tslp",
        stage / "dlc.rpf",
        stage / "cache/collision.tsc",
        stage / "cache/world.tsc",
        stage / "anim/graph/peter.tsag",
        stage / "anim/graph/hunter.tsag",
        stage / "anim/graph/swinganims.tsal",
        stage / "anim/graph/peter_clips.tsv",
        stage / "anim/graph/hunter_clips.tsv",
        stage / "anim/graph/peter_fire_clips.tsv",
        stage / "tuning/high_swings.tst",
        stage / "tuning/high_swings.tsair20",
        stage / "tuning/camera.tct5",
        stage / "tuning/buttons.tbc",
    ]
    missing = [str(p) for p in required if not p.is_file()]
    if missing:
        raise SystemExit(
            f"Staged asset directory {stage} is incomplete. Run 'trevorswing.py build --stage {stage}' first.\n"
            f"Missing: {missing[:6]}{' ...' if len(missing) > 6 else ''}"
        )


def _stage_from_reuse(reuse_dir: Path, stage: Path) -> None:
    """Populate a stage dir by symlinking/copying pre-built assets from a checkout data/ directory (for testing)."""
    stage.mkdir(parents=True, exist_ok=True)
    mapping = [
        (reuse_dir / "gta/volumes/gta_swing_volumes_world.tsvol", stage / "volumes.tsvol"),
        (reuse_dir / "gta/ledgepaths/gta_ledgepaths_world.tslp", stage / "ledgepaths.tslp"),
        (reuse_dir / "anim/pack/dlc.rpf", stage / "dlc.rpf"),
        (reuse_dir / "engine/cache_host_world/collision.tsc", stage / "cache/collision.tsc"),
        (reuse_dir / "engine/cache_host_world/world.tsc", stage / "cache/world.tsc"),
    ]
    for src, dst in mapping:
        if not dst.exists() and src.is_file():
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
    for sub_src, sub_dst in [
        (reuse_dir / "anim/graph", stage / "anim/graph"),
        (reuse_dir / "gta/tuning", stage / "tuning"),
    ]:
        if sub_src.is_dir() and not sub_dst.exists():
            shutil.copytree(sub_src, sub_dst)


def cmd_install(args: argparse.Namespace) -> int:
    gta = detect_gta(args.gta)
    msm2 = detect_msm2(args.msm2)
    if not gta:
        raise SystemExit("GTA V Enhanced not found. Pass --gta <path-to-GTAV-Enhanced>.")
    if not msm2:
        raise SystemExit("Marvel's Spider-Man 2 not found. Pass --msm2 <path-to-Spider-Man2>.")

    stage = Path(args.stage).expanduser().resolve()
    if args.reuse_assets:
        _stage_from_reuse(Path(args.reuse_assets).expanduser().resolve(), stage)
    _validate_stage(stage)
    bins = _resolve_bins(Path(args.bin_dir) if args.bin_dir else None)

    manifest_path = gta / MANIFEST_REL
    prev_manifest = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.is_file() else {}

    ts_dir = gta / "TrevorSwing"
    ts_dir.mkdir(parents=True, exist_ok=True)
    (ts_dir / "logs").mkdir(parents=True, exist_ok=True)

    # 1. Plugin binaries
    shutil.copy2(bins["TrevorSwing.asi"], gta / "TrevorSwing.asi")
    shutil.copy2(bins["TrevorSwingCore.dll"], ts_dir / "TrevorSwingCore.dll")
    shutil.copy2(bins["TrevorSwingExeTls.dll"], ts_dir / "TrevorSwingExeTls.dll")

    # 2. Runtime assets (volumes, ledgepaths, tuning, anim/graph, cache)
    shutil.copy2(stage / "volumes.tsvol", ts_dir / "volumes.tsvol")
    shutil.copy2(stage / "ledgepaths.tslp", ts_dir / "ledgepaths.tslp")
    for sub in ("tuning", "anim/graph", "cache"):
        dst = ts_dir / sub
        if dst.exists():
            shutil.rmtree(dst)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copytree(stage / sub, dst)

    # 3. Non-destructive newmods/ DLC installation
    mods = gta / "newmods"
    dlc_dest = mods / "dlcpacks/trevorswing/dlc.rpf"
    dlc_dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(stage / "dlc.rpf", dlc_dest)

    dlclist_path = mods / "common/data/dlclist.xml"
    dlclist_path.parent.mkdir(parents=True, exist_ok=True)
    if dlclist_path.is_file():
        created_dlclist = prev_manifest.get("created_dlclist", False)
        base_xml = dlclist_path.read_text(encoding="utf-8")
    else:
        created_dlclist = True
        if args.base_dlclist:
            base_xml = Path(args.base_dlclist).read_text(encoding="utf-8")
        else:
            dotnet = detect_dotnet()
            if not dotnet:
                raise SystemExit(".NET 10 runtime required to extract dlclist.xml from update/update.rpf")
            ycdtool_dll = _resolve_build_tools(Path(args.bin_dir) if args.bin_dir else None)["ycdtool.dll"]
            tmp_xml = ts_dir / ".base_dlclist.xml"
            subprocess.run(
                [dotnet, str(ycdtool_dll), "extract", str(gta), "update/update.rpf/common/data/dlclist.xml", str(tmp_xml)],
                check=True,
                stdout=subprocess.DEVNULL,
            )
            base_xml = tmp_xml.read_text(encoding="utf-8")
            tmp_xml.unlink(missing_ok=True)
    dlclist_path.write_text(merge_dlclist(base_xml), encoding="utf-8")

    # 4. RageOpenV (only install if absent; track ownership so uninstall never deletes user's existing RageOpenV)
    rage_asi = gta / "RageOpenV.asi"
    rage_ini = gta / "RageOpenV.ini"
    installed_rage_asi = prev_manifest.get("installed_rageopenv_asi", False)
    installed_rage_ini = prev_manifest.get("installed_rageopenv_ini", False)
    if not rage_asi.exists():
        shutil.copy2(bins["RageOpenV.asi"], rage_asi)
        installed_rage_asi = True
    if not rage_ini.exists():
        rage_ini.write_text(RAGEOPENV_DEFAULT_INI, encoding="utf-8")
        installed_rage_ini = True

    # 5. TrevorSwing.ini (create or update msm2_dir only)
    ini_path = gta / "TrevorSwing.ini"
    created_ini = update_ini_msm2_dir(ini_path, msm2) or prev_manifest.get("created_ini", False)

    # 6. Write install manifest
    manifest = {
        "schema": 1,
        "installed_at": datetime.now(timezone.utc).isoformat(),
        "gta_dir": str(gta),
        "msm2_dir": str(msm2),
        "created_dlclist": created_dlclist,
        "installed_rageopenv_asi": installed_rage_asi,
        "installed_rageopenv_ini": installed_rage_ini,
        "created_ini": created_ini,
        "owned_paths": [
            "TrevorSwing.asi",
            "TrevorSwing",
            "newmods/dlcpacks/trevorswing",
        ],
    }
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    print(f"\n[install] TrevorSwing installed into {gta}")
    print(f"  MSM2 path : {msm2}")
    print(f"  Config    : {ini_path}")
    print(f"  Manifest  : {manifest_path}")
    if not (gta / "ScriptHookV.dll").is_file() or not (gta / "dinput8.dll").is_file():
        print("\n  [!] Prerequisite needed: install ScriptHookV (ScriptHookV.dll + dinput8.dll) into")
        print(f"      {gta} (download from https://www.dev-c.com/gtav/scripthookv/).")
    print("\n  Steam Launch Options for GTA V Enhanced (Story Mode / offline only):")
    print('    WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye')
    return 0


def _rmdir_if_empty(p: Path) -> None:
    try:
        if p.is_dir() and not any(p.iterdir()):
            p.rmdir()
    except OSError:
        pass


def cmd_uninstall(args: argparse.Namespace) -> int:
    gta = detect_gta(args.gta)
    if not gta:
        raise SystemExit("GTA V Enhanced not found. Pass --gta <path-to-GTAV-Enhanced>.")

    manifest_path = gta / MANIFEST_REL
    if not manifest_path.is_file():
        raise SystemExit(f"No TrevorSwing install manifest found at {manifest_path}.")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))

    # 1. Remove TrevorSwing's own plugin + data + DLC pack
    (gta / "TrevorSwing.asi").unlink(missing_ok=True)
    (gta / "TrevorSwing.error.txt").unlink(missing_ok=True)
    shutil.rmtree(gta / "TrevorSwing", ignore_errors=True)
    shutil.rmtree(gta / "newmods/dlcpacks/trevorswing", ignore_errors=True)

    # 2. Cleanly remove ONLY TrevorSwing's line from newmods/common/data/dlclist.xml
    mods = gta / "newmods"
    dlclist_path = mods / "common/data/dlclist.xml"
    dlcpacks = mods / "dlcpacks"
    other_packs = [p for p in dlcpacks.iterdir()] if dlcpacks.is_dir() else []

    if dlclist_path.is_file():
        if manifest.get("created_dlclist") and not other_packs:
            dlclist_path.unlink(missing_ok=True)
        else:
            dlclist_path.write_text(unmerge_dlclist(dlclist_path.read_text(encoding="utf-8")), encoding="utf-8")

    # Prune empty newmods subdirectories without ever deleting non-empty user directories
    for d in (mods / "dlcpacks", mods / "common/data", mods / "common", mods):
        _rmdir_if_empty(d)

    # 3. Remove RageOpenV ONLY if TrevorSwing installed it AND no other mods remain in newmods/
    if not mods.exists():
        if manifest.get("installed_rageopenv_asi"):
            (gta / "RageOpenV.asi").unlink(missing_ok=True)
            (gta / "RageOpenV.log").unlink(missing_ok=True)
        if manifest.get("installed_rageopenv_ini"):
            (gta / "RageOpenV.ini").unlink(missing_ok=True)

    # 4. Config file
    if args.purge_config:
        (gta / "TrevorSwing.ini").unlink(missing_ok=True)

    print(f"[uninstall] Removed TrevorSwing from {gta} (existing saves and other mods untouched).")
    if not args.purge_config and (gta / "TrevorSwing.ini").is_file():
        print(f"  Kept {gta / 'TrevorSwing.ini'} (pass --purge-config to remove it).")
    return 0


def cmd_detect(args: argparse.Namespace) -> int:
    gta = detect_gta(args.gta)
    msm2 = detect_msm2(args.msm2)
    dotnet = detect_dotnet()
    print(f"GTA V Enhanced : {gta or 'NOT FOUND'}")
    if gta:
        shv = (gta / "ScriptHookV.dll").is_file() and (gta / "dinput8.dll").is_file()
        print(f"  ScriptHookV  : {'installed' if shv else 'MISSING (install ScriptHookV.dll + dinput8.dll)'}")
    print(f"Spider-Man 2   : {msm2 or 'NOT FOUND'}")
    print(f".NET runtime   : {dotnet or 'NOT FOUND'}")
    print(f"ImageMagick    : {shutil.which('magick') or 'NOT FOUND (needed for webwings build)'}")
    return 0


def cmd_status(args: argparse.Namespace) -> int:
    gta = detect_gta(args.gta)
    if not gta:
        raise SystemExit("GTA V Enhanced not found. Pass --gta <path-to-GTAV-Enhanced>.")
    manifest_path = gta / MANIFEST_REL
    if not manifest_path.is_file():
        print(f"TrevorSwing is NOT installed in {gta}")
        return 1
    m = json.loads(manifest_path.read_text(encoding="utf-8"))
    print(f"TrevorSwing installed in {gta} (at {m.get('installed_at')})")
    checks = [
        ("TrevorSwing.asi", (gta / "TrevorSwing.asi").is_file()),
        ("TrevorSwing/TrevorSwingCore.dll", (gta / "TrevorSwing/TrevorSwingCore.dll").is_file()),
        ("TrevorSwing/TrevorSwingExeTls.dll", (gta / "TrevorSwing/TrevorSwingExeTls.dll").is_file()),
        ("TrevorSwing/volumes.tsvol", (gta / "TrevorSwing/volumes.tsvol").is_file()),
        ("TrevorSwing/ledgepaths.tslp", (gta / "TrevorSwing/ledgepaths.tslp").is_file()),
        ("TrevorSwing/tuning/camera.tct5", (gta / "TrevorSwing/tuning/camera.tct5").is_file()),
        ("newmods/dlcpacks/trevorswing/dlc.rpf", (gta / "newmods/dlcpacks/trevorswing/dlc.rpf").is_file()),
        ("dlclist.xml entry", (gta / "newmods/common/data/dlclist.xml").is_file() and DLC_ENTRY in (gta / "newmods/common/data/dlclist.xml").read_text(encoding="utf-8")),
        ("RageOpenV.asi", (gta / "RageOpenV.asi").is_file()),
        ("TrevorSwing.ini", (gta / "TrevorSwing.ini").is_file()),
        ("ScriptHookV.dll", (gta / "ScriptHookV.dll").is_file()),
        ("dinput8.dll", (gta / "dinput8.dll").is_file()),
    ]
    ok = True
    for label, present in checks:
        print(f"  [{'OK' if present else 'MISSING'}] {label}")
        ok = ok and present
    return 0 if ok else 1


def main() -> int:
    ap = argparse.ArgumentParser(description="TrevorSwing Linux installer & asset builder")
    sub = ap.add_subparsers(dest="cmd", required=True)

    default_stage = str(Path.home() / ".cache/trevorswing/stage")

    p_det = sub.add_parser("detect", help="Detect GTA V Enhanced, Spider-Man 2, and tool dependencies")
    p_det.add_argument("--gta", help="GTA V Enhanced install directory")
    p_det.add_argument("--msm2", help="Marvel's Spider-Man 2 install directory")
    p_det.set_defaults(func=cmd_detect)

    p_bld = sub.add_parser("build", help="Build all runtime tuning & asset files from local game installs")
    p_bld.add_argument("--gta", help="GTA V Enhanced install directory")
    p_bld.add_argument("--msm2", help="Marvel's Spider-Man 2 install directory")
    p_bld.add_argument("--stage", default=default_stage, help=f"Output staging directory (default: {default_stage})")
    p_bld.add_argument("--bin-dir", help="Directory containing compiled helper binaries")
    p_bld.add_argument("--jobs", type=int, default=3, help="Parallel tiles for world volume/ledgepath generation")
    p_bld.add_argument("--force", action="store_true", help="Rebuild completed steps")
    p_bld.set_defaults(func=cmd_build)

    p_ins = sub.add_parser("install", help="Non-destructively install TrevorSwing into GTA V Enhanced")
    p_ins.add_argument("--gta", help="GTA V Enhanced install directory")
    p_ins.add_argument("--msm2", help="Marvel's Spider-Man 2 install directory")
    p_ins.add_argument("--stage", default=default_stage, help=f"Staged asset directory (default: {default_stage})")
    p_ins.add_argument("--bin-dir", help="Directory containing compiled plugin binaries")
    p_ins.add_argument("--reuse-assets", help="Populate stage from an existing data/ directory")
    p_ins.add_argument("--base-dlclist", help="Optional base dlclist.xml path (used when testing against mock installs)")
    p_ins.set_defaults(func=cmd_install)

    p_uni = sub.add_parser("uninstall", help="Cleanly remove TrevorSwing without touching saves or other mods")
    p_uni.add_argument("--gta", help="GTA V Enhanced install directory")
    p_uni.add_argument("--purge-config", action="store_true", help="Also remove TrevorSwing.ini")
    p_uni.set_defaults(func=cmd_uninstall)

    p_st = sub.add_parser("status", help="Verify installation status")
    p_st.add_argument("--gta", help="GTA V Enhanced install directory")
    p_st.set_defaults(func=cmd_status)

    args = ap.parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
