# TrevorSwing (Linux Beta)

TrevorSwing brings Marvel's Spider-Man 2 traversal, combat, camera, animations, web wings, and audio into Grand Theft Auto V Enhanced Story Mode on Linux under Proton.

Run GTA V Enhanced in offline Story Mode only with `-nobattleye`, and never enter GTA Online with mods installed. This repository contains no game files or assets; the setup tool generates every tuning file, animation pack, collision cache, swing volume, ledge path, web-wings mesh, and FX texture locally from your own installations of GTA V Enhanced and Marvel's Spider-Man 2 PC.

## Requirements

This beta targets Linux with Proton and a controller (DualSense, Xbox, or XInput). Native Windows packaging will come later.

You need both games installed on the same machine:

- Grand Theft Auto V Enhanced (`GTA5_Enhanced.exe`)
- Marvel's Spider-Man 2 PC (`Spider-Man2.exe`, `toc`, `dag`, and archives, used both during asset generation and at runtime for Wwise audio)

You also need ScriptHookV Enhanced from [dev-c.com/gtav/scripthookv](https://www.dev-c.com/gtav/scripthookv/), with `ScriptHookV.dll` and `dinput8.dll` copied into your GTA V Enhanced folder.

Asset generation runs once on Linux and needs:

- Python 3.11+ with `numpy`, `scipy`, `pillow`, `shapely`, and `scikit-image` (or `volumes/.venv`)
- `.NET 10` runtime (`dotnet`)
- ImageMagick (`magick`)

If you build from source instead of downloading a release tarball, you also need `cmake`, `ninja`, `g++`, and `x86_64-w64-mingw32-g++`.

## Install

### From a release tarball

Download `trevorswing-linux.tar.gz` from [Releases](https://github.com/adonis-singh/trevorswing/releases), unpack it, and run the setup commands from the extracted folder:

```bash
tar -xzf trevorswing-linux.tar.gz
cd trevorswing-linux
./trevorswing.py detect
./trevorswing.py build --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
./trevorswing.py install --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
```

If both games live in your Steam libraries, you can omit `--gta` and `--msm2`.

### From source

```bash
./release/build-release.sh
./release/trevorswing.py build --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
./release/trevorswing.py install --gta /path/to/GTAV_Enhanced --msm2 /path/to/Spider-Man2
```

`build-release.sh` compiles `TrevorSwing.asi`, `TrevorSwingCore.dll`, `TrevorSwingExeTls.dll`, `RageOpenV.asi`, and the Linux helper tools into `dist/trevorswing-linux/` and packages `dist/trevorswing-linux.tar.gz`.

### What `build` and `install` write

`build` stages generated runtime files under `~/.cache/trevorswing/stage` (override with `--stage <dir>`) and checkpoints each step so an interrupted run can resume.

`install` places the following files in your GTA V Enhanced folder:

- `TrevorSwing.asi`
- `TrevorSwing/` (`TrevorSwingCore.dll`, `TrevorSwingExeTls.dll`, `volumes.tsvol`, `ledgepaths.tslp`, `tuning/`, `anim/graph/`, `cache/`, `logs/`, `install-manifest.json`)
- `TrevorSwing.ini` (kept as-is if already present)
- `newmods/dlcpacks/trevorswing/dlc.rpf`
- `newmods/common/data/dlclist.xml` (adds `<Item>dlcpacks:/trevorswing/</Item>` to your existing `dlclist.xml`, or extracts a fresh base from `update/update.rpf`)
- `RageOpenV.asi` and `RageOpenV.ini` (copied only when absent)

Existing GTA saves (`SGTA5*`), `settings.xml`, ScriptHookV files, and other mods in `newmods/` are left untouched.

## Launch

In Steam, open **Grand Theft Auto V Enhanced -> Properties -> Launch Options** and set:

```text
WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye
```

You can also launch directly from a terminal with `./launch.sh` (from a release tarball) or `./release/launch.sh` (from source).

Load Story Mode and switch to Trevor. With the default `control=fists` setting, switching to unarmed fists enables Spider-Man traversal and combat, and equipping any GTA weapon hands control back to GTA.

## Controls

Controls follow Marvel's Spider-Man 2:

| Input | Action |
| --- | --- |
| `RT` | Web swing, wall run, sprint |
| `A` | Jump, swing jump, charge jump, air dodge |
| `Y` | Web wings toggle (in air), web strike, web throw (in combat) |
| `X` | Melee, air combat, hold for launcher or swing kick |
| `B` | Dodge, roll, dive cancel |
| `LB + RB` | Point launch, web zip to perch |
| `RB` | Web shooter |
| `L3 + R3` or `F8` | Open the in-game settings overlay |

## Settings

Changes made in the in-game overlay save to `<GTAV>/TrevorSwing.ini`:

| Key | Values | Default | Effect |
| --- | --- | --- | --- |
| `control` | `fists`, `traversal`, `off` | `fists` | `fists` activates when unarmed, `traversal` stays active, `off` disables the mod |
| `all_perks` | `1`, `0` | `1` | Enables all traversal and combat perks |
| `wings_mesh` | `1`, `0` | `1` | Renders the web wings mesh on Trevor during glide |
| `rumble` | `msm2`, `off` | `msm2` | Plays controller haptics from Spider-Man 2 events |
| `audio_volume` | `0`..`100` (step `10`) | `100` | Sets Wwise audio volume |
| `notices` | `1`, `0` | `1` | Shows on-screen status notices |
| `msm2_dir` | path | auto | Points to your Marvel's Spider-Man 2 installation |

## Uninstall

```bash
./trevorswing.py uninstall --gta /path/to/GTAV_Enhanced
```

Uninstall removes only the files listed in `TrevorSwing/install-manifest.json` and strips `<Item>dlcpacks:/trevorswing/</Item>` from `newmods/common/data/dlclist.xml`, leaving saves, ScriptHookV, other `newmods/` packs, and any pre-existing `RageOpenV.asi` intact. Pass `--purge-config` to remove `TrevorSwing.ini` as well.

## Troubleshooting

Run `./trevorswing.py status --gta /path/to/GTAV_Enhanced` to verify all installed files and prerequisites.

Runtime logs go to `<GTAV>/TrevorSwing/logs/TrevorSwing.log` and `<GTAV>/TrevorSwing/logs/wwise.log`. Startup failures write to `<GTAV>/TrevorSwing.error.txt`. If the plugin never loads, confirm `ScriptHookV.dll` and `dinput8.dll` are in `<GTAV>` and that your Steam launch options contain `WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b" %command% -nobattleye`.

## License

Licensed under the GNU General Public License v3.0. See [LICENSE](LICENSE).
