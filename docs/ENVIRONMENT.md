# Environment (set up and tested on 2026-09-30 before handoff; reinstalled 2026-10-10, see `.agent/OMARCHY-MIGRATION.md`)

The machine was reinstalled on 2026-10-10 as Omarchy/Hyprland (hostname `adi-pc-oma`); a desktop session is logged in, and games still run headless.

Machine: `adi-pc-oma` (Omarchy, was `adi-pc-cachy` on CachyOS). RTX 5090 32 GB + RTX 3060 12 GB, 32 threads, 62 GB RAM, ~2.2 TB free on
`/home`. A desktop session is logged in (Hyprland), so games run under headless gamescope and never open windows on the user's desktop.

## Games

| | Path | Version | Notes |
|---|---|---|---|
| Marvel's Spider-Man 2 | `~/Games/MSM2`, exe `Spider-Man2.exe` | v1.131.0.0 (FitGirl repack of RUNE; crack included) | All 240 files verified by MD5 after install. The repack installs v1.130.1; v1.131.0.0 comes from copying `~/Games/MSM2/_Update to v1.131.0/Spider-Man2.exe` and `.rne` over the install (`~/Games/install-msm2.sh` does it) |
| GTA V Enhanced | `~/Games/GTAV`, launch `PlayGTAV.exe` (starts `GTA5_Enhanced.exe`) | 1.0.1158.13 (RUNE + RUNE crackfix) | Story mode only, offline. Installed with `~/Games/install-gta5.sh` from the ISO's files extracted with 7z (no mount), then the Crackfix's `RUNE/` files and ScriptHookV's `bin/` files copied in |
| ScriptHookV | in `~/Games/GTAV` (`ScriptHookV.dll`, `dinput8.dll`, `xinput1_4.dll`, `args.txt`, `NativeTrainer.asi`) | 3889.0 / 1158.13 | Loads: `~/Games/GTAV/ScriptHookV.log` shows scripts registering |
| ScriptHookV SDK | `~/Games/tools/scripthookv/sdk` (`inc/`, `lib/ScriptHookV.lib`) | 1.0.617.1a | For the C++ plugin |

`NativeTrainer.asi` is ScriptHookV's sample trainer; remove it once your own plugin works.

## Running a game headless (both tested)

- The harness launchers are `harness/run-msm2.sh` and `gta/harness/run-gta5.sh`; both play into the silent audio sink
  `trevorswing_games`. They start the game under `gamescope --backend headless` (1920x1080, 60 Hz) with GE-Proton 11-3
  through `umu-run`. Prefixes: `~/Games/prefixes/msm2`,
  `~/Games/prefixes/gta5`. Proton logs: `~/Games/logs/steam-<appid>.log`.
- GTA needs `WINEDLLOVERRIDES="dinput8=n,b;xinput1_4=n,b;version=n,b"` (in the script) so ScriptHookV's
  loaders and the crack's `version.dll` load. The same mechanism works for your own hook DLL in MSM2
  (a proxy DLL next to `Spider-Man2.exe` plus an override).
- Run them in tmux sessions. Stop a game with `tmux kill-session`, then
  `WINEPREFIX=<prefix>/pfx wineserver -k` and `pkill -f "gamescope --backend headless"`.
- First-run screens seen: MSM2 shows the Nixxes launcher (Play highlighted), then the Insomniac logo, then
  a "Game Data" consent screen (choose LIMITED). GTA shows "Display Calibration" (Enter to confirm).

## Seeing and controlling the game

- Screenshot: `XDG_RUNTIME_DIR=/run/user/1000 GAMESCOPE_WAYLAND_DISPLAY=gamescope-0 gamescopectl screenshot out.png`
  (the socket name is the `gamescope-N` entry in `/run/user/1000`). Read the PNG to see the screen.
- Keyboard input works with xdotool against gamescope's Xwayland display (find it with
  `ps -eo args | grep '^Xwayland'`, usually `:0`): `DISPLAY=:0 xdotool key Return` pressed Play in the MSM2
  launcher. Mouse input should work the same way.
- A virtual gamepad is possible: the user is in the `input` group, `/dev/uinput` is group-writable, and
  `python-evdev` is installed. Test whether gamescope's headless backend picks it up before relying on it;
  if not, feed controller state from inside the game via your hook DLL.

## Tools installed

Packages come from Arch through Omarchy. Install with `sudo pacman -S --needed <pkg>`, never `pacman -Syu` (system
updates are `omarchy update`, the user's call). Installed for this project on 2026-10-10: wine, winetricks, umu-launcher,
gamescope, ghidra, cmake, ninja, clang, mingw-w64-gcc (for building Windows DLLs), ccache, shaderc, renderdoc, xdotool,
innoextract, clamav, xorg-server-xvfb (`xvfb-run`), uv, 7zip, aria2, sdl3, vulkan-headers, ffmpeg, imagemagick,
g++, blender, gst-plugins-good and gst-plugins-bad (`matroskamux`, `h264parse`), cuda (for GStreamer's
`cudaconvertscale` in `harness/capture.py`), and python: evdev, unicorn (x86 emulator, `engine/tools/boot/guards.py`),
capstone, pillow, pefile, matplotlib, scipy, pytest, numpy, lz4. GE-Proton 11-3 (`~/.local/share/Steam/compatibilitytools.d`)
runs the games. `dotnet` on PATH is Omarchy's runtime; the project SDK is `data/tools/dotnet10`. More via `sudo pacman -S --needed`
is allowed.

Deleting: the user's interactive bash aliases `rm` to `~/.local/bin/rm-to-trash`, which moves files to
`~/.local/share/Trash` and frees no space; `command rm` or `\rm` deletes for real. Scripts and agent tool shells get the
real `rm`, so a delete there is permanent. The trash is the user's; do not empty it.

dxil-spirv (github.com/HansKristian-Work/dxil-spirv, built in `~/Games/tools/dxil-spirv/build`) translates D3D12
shaders to SPIR-V: engine/tools/shaders/decompile.py uses its CLI for GTA's shaders, and msm2programs (port/programs)
links its C API (`libdxil-spirv-c-shared.so`) to translate MSM2's own programs from the install at run time (the
material graphs' passes, and the oracle for the lifted programs in tests/render). The game's vkd3d-proton (GE-Proton11-3,
build 3dfc6f07) bundles dxil-spirv 7ecda135; source in `~/Games/tools/vkd3d-proton`.

Native D3D12/DXGI provider (the platform boundary under MSM2's ported graphics code; engine target `tse_d3d12`,
`tse::d3d12::Host()` in engine/include/tse/d3d12.h, details in docs/log/claude-d3d.md): DXVK 1a5919b7 (the DXGI
GE-Proton11-3 ships) built natively with the SDL3 WSI in `~/Games/tools/dxvk/install-native` (`libdxvk_dxgi.so`; an
SDL_Window* is the HWND), and vkd3d-proton 3dfc6f07 in `~/Games/tools/vkd3d-proton-native/install`
(`libvkd3d-proton-d3d12.so` + `libvkd3d-proton-d3d12core.so`), both with the patches in engine/third_party/d3d12-native
(16-bit WCHAR in DXVK, EDID from DRM for the SDL3 WSI, the native adapter -> device path, VKD3D_PROGRAM_NAME);
engine/third_party/d3d12-native/build.sh rebuilds both. Headers: mingw-w64-headers 14 (`d3d12.h`) over DXVK's native
shim. `Host()` loads the libraries by path and sets `DXVK_WSI_DRIVER=SDL3`, `DXVK_CONFIG="dxgi.hideNvidiaGpu = False"`
(the real NVIDIA vendor; DXVK's default spoofs AMD), `VKD3D_PROGRAM_NAME=Spider-Man2.exe` and the pipeline cache path.
NVIDIA cannot present to a VK_EXT_headless_surface: a DXGI swapchain needs a compositor; headless, that is
`gamescope --backend headless` (as for the shipped game; its output has no EDID, so 0.5/270 nits as the game logged).

RenderDoc 1.45: the pacman package (`renderdoc`) supplies the capture layer (`ENABLE_VULKAN_RENDERDOC_CAPTURE=1`);
its python module is built from the v1.45 tag in `~/Games/tools/renderdoc/build/lib` (`-DENABLE_PYRENDERDOC=ON
-DENABLE_QRENDERDOC=OFF`, GL off). tests/render/capture/msm2_capture.py takes MSM2 frame captures with it;
dump_dispatch.py replays one (run it through tools/heavy.sh, HEAVY_MAX_GB=24) and dumps dispatches into
data/render/captures/<frame>/<eid> (inputs, outputs before and after, the game's compiled program and push constants),
capture_bindings.py maps them onto a lifted program's bindings and onto vkd3d-proton's heap layout, and
`msm2_lighting_test <dirs>` runs the game's program, MSM2's DXIL and the lifted program against the game's output.
Shader modules, push constants and device/pipeline create infos can be read from a capture's structured data without a
replay (`CaptureFile.GetStructuredData()`, ~10 GB, 20 s for a 4 GB capture).

Community tools for Insomniac's formats, not installed: Overstrike and its Modding Tool
(github.com/Tkachov/Overstrike), ALERT (github.com/Tkachov/ALERT, Python, reads models, animation and
node graphs), WebWorks (github.com/okangel12345/InsomniacToolbox).

## Network

NordVPN is installed and logged in, but it was disconnected on 2026-10-10 with default settings; the old Tailscale
allowlist entries are gone (`tailscale-nord-fix.service` runs instead). Connecting it and its settings are the user's.
The user reaches this machine over Tailscale. qBittorrent is not installed on the reinstalled machine.

## Codex agents (migrated at user request 2026-10-03)

Lead and workers run `codex exec` with model `gpt-6.1-sol` and `model_reasoning_effort="xhigh"`, using the
existing ChatGPT login. The runner ignores user config and unsets API-key environment variables to avoid
starting unrelated MCP services or routing through paid API credentials. `tools/supervise.sh` delegates
to `swarm/run.sh lead` (tmux `lead`); workers use `swarm/spawn.sh <name>` (tmux `swarm-<name>`).
Each uses its existing worktree, an initial `.agent/.../handoff.md`, and a persistent `codex_session_id`.
Old Cursor `chat_id` and logs are kept as provenance; they are not Codex thread IDs. No Cursor agents
should be restarted. `agent` on this machine is the unrelated Grok CLI. The Codex swarm has been stopped since
2026-10-05, and the saved session ids do not resume after the 2026-10-10 reinstall.

The user expanded the swarm to ten total owners including lead. `swarm/roster.json` is the enforced
roster and lists current scopes. The existing five retain their sessions; vehicle-runtime,
world-population, physics-runtime, character-audio and host-integration receive scoped handoffs and
preserved source worktrees. Spawn/run reject unlisted names and count lead toward the ten-agent cap.
No paid API route or auth/billing changes; existing ChatGPT login only.

Agent tool shells and scripts get the real `rm` (the user's bash alias to Trash does not apply; see Tools installed).
