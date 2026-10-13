# The user's play session (item 5 of the final Phase 1 scope): notes as they come

## Verbatim (the user, 2026-10-13 late night, first start of gta/harness/play.sh)
The game doesn't work when I am alt tabbed to any other workspace other than it

## Triage (lead's reading; not the user's words)
- P1: the game stands still while its window is not the focused one. Found [read]: GTA's settings.xml in the prefix has
  `<PauseOnFocusLoss value="1" />` (GTA's default; the harness's headless display never loses focus, so it never showed). play.sh
  now sets it to 0 before every start (2d2ce1c4e). NOT verified in the game: the user's game was running, so no test start was made.
- Not ruled out: Xwayland gives a window on a hidden workspace no frame callbacks, and a vsynced game can then drop to about one
  frame a second. A measurement with a test window was not made (this Hyprland's dispatch syntax refused the command). If the game
  still crawls on another workspace after P1, this is next (Hyprland's renderunfocused rule for the game's window, or a nested gamescope).
