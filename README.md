# TrevorSwing (Linux Beta)

Port of Marvel's Spider-Man 2 traversal, combat, camera, animations, web wings, and audio running inside **Grand Theft Auto V Enhanced** (Story Mode) on Linux via Proton.

> **Offline Story Mode only.** Always launch with `-nobattleye`. Never enter GTA Online with mods installed.
>
> **No game assets are redistributed.** Every tuning file, animation dictionary, collision cache, swing volume, ledge path, web-wings mesh, and FX texture is generated locally on your machine from your own legitimate installations of **GTA V Enhanced** and **Marvel's Spider-Man 2 PC**.

---

## Target Platform & Requirements

This beta targets **Linux (Proton + Controller)**. Native Windows packaging is planned separately.

- **Games (owned locally on the same machine):**
  - **Grand Theft Auto V Enhanced** (`GTA5_Enhanced.exe`)
  - **Marvel's Spider-Man 2 PC** (`Spider-Man2.exe` + `toc`/`dag`/archives — required both during setup and at runtime for Wwise audio/dialogue/SFX)
- **ScriptHookV** (not bundled): download from [dev-c.com/gtav/scripthookv](https://www.dev-c.com/gtav/scripthookv/) and copy `ScriptHookV.dll` and `dinput8.dll` into your GTA V Enhanced folder.
- **Controller:** DualSense / Xbox / XInput gamepad (controls follow Marvel's Spider-Man 2).
- **Linux tools needed for one-time asset generation:**
  - Python 3.11+ with `numpy`, `scipy`, `pillow`, `shapely`, `scikit-image` (or the repo's `volumes/.venv`)
  - `.NET 10` runtime (`dotnet`)
  - `ImageMagick` (`magick`)
  - Building from source additionally needs `cmake`, `ninja`, `g++`, and `x86_64-w64-mingw32-g++`

---

## Quick Start (Linux)

### 1. Check detected installs

```bash
./release/trevorswing.py detect
```

Pass `--gta <path>` and/or `--msm2 <path>` to any command if either game is outside your Steam libraries.

### 2. Build the binaries (from a source checkout)

```bash
./release/build-release.sh
```

This compiles `TrevorSwing.asi`, `TrevorSwingCore.dll`, `TrevorSwingExeTls.dll`, `RageOpenV.asi`, and the Linux asset-generation tools, and stages a self-contained bundle under `dist/trevorswing-linux/`.

### 3. Generate local runtime assets (one-time, resumable)

```bash
./release/trevorswing.py build --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
```

All generated files are written to `~/.cache/trevorswing/stage` (override with `--stage <dir>`). Each stage checkpoints on completion so an interrupted build resumes cleanly.

### 4. Install into GTA V Enhanced (non-destructive)

```bash
./release/trevorswing.py install --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
```

What `install` writes:
- `<GTAV>/TrevorSwing.asi`
- `<GTAV>/TrevorSwing/` (`TrevorSwingCore.dll`, `TrevorSwingExeTls.dll`, `volumes.tsvol`, `ledgepaths.tslp`, `tuning/`, `anim/graph/`, `cache/`, `logs/`, `install-manifest.json`)
- `<GTAV>/TrevorSwing.ini` (preserves your existing settings if already present)
- `<GTAV>/newmods/dlcpacks/trevorswing/dlc.rpf`
- `<GTAV>/newmods/common/data/dlclist.xml` (merges `<Item>dlcpacks:/trevorswing/</Item>` into your existing `dlclist.xml`, or extracts a fresh base from `update/update.rpf` if none exists)
- `<GTAV>/RageOpenV.asi` and `RageOpenV.ini` (only if not already installed)

Your GTA saves (`SGTA5*`), `settings.xml`, ScriptHookV files, and any existing mods in `newmods/` are never deleted or overwritten.

### 5. Launch GTA V Enhanced (Story Mode)

In Steam, set **GTA V Enhanced -> Properties -> Launch Options** to:

```text
WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye
```

Or launch directly with the included helper:

```bash
./release/launch.sh
```

Load Story Mode as **Trevor** (or switch to Trevor). With default `control=fists`, switching to unarmed fists activates Spider-Man traversal & combat; equipping any GTA weapon hands control back to GTA.

---

## Controls & In-Game Settings

Press **`L3 + R3`** (controller) or **`F8`** (keyboard) in-game to open the settings overlay. Settings are saved to `<GTAV>/TrevorSwing.ini`:

| Key | Values | Description |
| --- | --- | --- |
| `control` | `fists` / `traversal` / `off` | `fists`: active when unarmed (default). `traversal`: always active. `off`: disabled. |
| `all_perks` | `1` / `0` | Enable all traversal & combat skill perks (default `1`). |
| `wings_mesh` | `1` / `0` | Render web wings mesh on Trevor during glide (default `1`). |
| `rumble` | `msm2` / `off` | Controller haptics from Spider-Man 2 events (default `msm2`). |
| `audio_volume` | `0..100` (step `10`) | Wwise audio volume (default `100`). |
| `notices` | `1` / `0` | On-screen status notices (default `1`). |
| `msm2_dir` | path | Path to your Marvel's Spider-Man 2 installation. |

Core controller actions mirror Marvel's Spider-Man 2:
- **RT**: Web swing / wall run / sprint
- **A**: Jump / swing jump / charge jump / air dodge
- **Y**: Web wings toggle (in air) / web strike / web throw (in combat)
- **X**: Melee / air combat / hold for launcher or swing kick
- **B**: Dodge / roll / dive cancel
- **LB + RB**: Point launch / web zip to perch
- **RB**: Web shooter

---

## Uninstall

```bash
./release/trevorswing.py uninstall --gta /path/to/GTAV_Enhanced
```

Removes only files recorded in `TrevorSwing/install-manifest.json` and strips only `<Item>dlcpacks:/trevorswing/</Item>` from `newmods/common/data/dlclist.xml`. Existing saves, ScriptHookV, other `newmods/` packs, and pre-existing `RageOpenV.asi` are preserved. Pass `--purge-config` to also remove `TrevorSwing.ini`.

---

## Troubleshooting

- **Check installation state:** `./release/trevorswing.py status --gta /path/to/GTAV_Enhanced`
- **Logs:** `<GTAV>/TrevorSwing/logs/TrevorSwing.log` and `<GTAV>/TrevorSwing/logs/wwise.log`
- **Startup errors:** `<GTAV>/TrevorSwing.error.txt`
- **Plugin didn't load:** verify `ScriptHookV.dll` + `dinput8.dll` are in `<GTAV>` and Steam Launch Options include `WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye`.
