# MSM2 harness log

## 2026-09-30 15:45 — Headless boot to free roam, save file

- `harness/run-msm2.sh`: own headless gamescope on the RTX 5090 (`--prefer-vk-device 10de:2b85`,
  `DXVK_FILTER_DEVICE_NAME`/`VKD3D_FILTER_DEVICE_NAME="RTX 5090"`; before this the game picked the RTX
  3060 because gamescope's output sits there), `WINEDLLOVERRIDES=version=n,b`, and `-nolauncher`
  (flag found in the exe strings; skips the Nixxes launcher).
- `harness/msm2.py`: `start/info/shot/key/hold/stop`. Our gamescope is the tmux pane PID (command is
  `exec`'d so fish does not stay in between); the Wayland socket and Xwayland display are read from the
  environment of gamescope's child processes. With GTA running at the same time: MSM2 got
  `gamescope-0`/`:0`, GTA `gamescope-1`/`:1` (checked from both gamescopes' child environments).
- Game log (`<prefix>/drive_c/users/steamuser/Documents/Marvel's Spider-Man 2/Marvel's Spider-Man 2.log`)
  reports `Build: v1.131.0.0`.
- Save: savegameworld.com "PC Marvel's Spider-Man 2 SaveGame 100%" (author Di16_18,
  `https://www.savegameworld.com/download/Marvel-s_Spider-Man_2_steam.rar`), made on v1.212.1.0 by Steam
  user 76561199822000428. Kept in `data/saves/savegameworld/`. Copying only `slot1-autosave.save` into our
  user folder `Documents/Marvel's Spider-Man 2/76561200107749375/` works: the menu shows CONTINUE GAME and
  the save loads. So saves are not tied to the Steam ID, and a newer-version save loads in v1.131.
  (Our folder id 76561200107749375 differs from `AccountId` in `steam_emu.ini`; the game uses the folder it
  created.)
- The save puts the player in free roam as Miles on a rooftop in Brooklyn (`data/screenshots/load_6.png`).
- First-run timings (manual): launch 15:41:53, CONTINUE menu 15:42:34 (41 s), gameplay within 10 s of
  pressing Return. The Game Data consent screen only appears on the first run (answer stored in prefs).
- Keyboard via xdotool on our Xwayland display reaches gameplay: W + Space + Shift made Miles run up a
  wall (`data/screenshots/kb_swing2.png`).
- Input stack from the exe: no XInput import. Pads are read through raw HID (SetupDi + HID.DLL, log line
  `[XInput] Enumerating available xusb hid devices`), libScePad (DualSense, not present under Wine),
  and Windows.Gaming.Input; keyboard/mouse through Raw Input (`GetRawInputData`). Engine classes:
  `nx::NxInputImpl`, `nx::Input::NxGamepad`, `NxKeyboardDevice`, `NxMouseDevice`,
  `NxHumanInterfaceDevice`, `NxJoystickDevice`; Insomniac side `PadSystem` (`s_NxActionInput`).
