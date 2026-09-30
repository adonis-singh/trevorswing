#!/usr/bin/env python3
"""One-off test: does a python-evdev uinput Xbox 360 pad reach MSM2 under headless gamescope + Proton?

Creates the device, switches the hook's pad injection off (so the game's XInputGetState goes to Wine's
xinput), probes XInput pads 0-3 from inside the game, nudges the right stick (camera only, because the
device is visible to every Wine process on the machine, including GTA), screenshots, then removes the device.
"""
import sys
import time
from pathlib import Path

from evdev import AbsInfo, UInput, ecodes as e

sys.path.insert(0, str(Path(__file__).resolve().parent))
import msm2  # noqa: E402
from ctl import Ctl  # noqa: E402

REPO = Path(__file__).resolve().parent.parent
stick = AbsInfo(0, -32768, 32767, 16, 128, 0)
trig = AbsInfo(0, 0, 255, 0, 0, 0)
hat = AbsInfo(0, -1, 1, 0, 0, 0)
caps = {
    e.EV_KEY: [e.BTN_A, e.BTN_B, e.BTN_X, e.BTN_Y, e.BTN_TL, e.BTN_TR, e.BTN_SELECT, e.BTN_START,
               e.BTN_MODE, e.BTN_THUMBL, e.BTN_THUMBR],
    e.EV_ABS: [(e.ABS_X, stick), (e.ABS_Y, stick), (e.ABS_RX, stick), (e.ABS_RY, stick),
               (e.ABS_Z, trig), (e.ABS_RZ, trig), (e.ABS_HAT0X, hat), (e.ABS_HAT0Y, hat)],
}

c = Ctl()
print("before:", c.cmd("probe"))
c.cmd("pad off")
ui = UInput(caps, name="Microsoft X-Box 360 pad", vendor=0x045E, product=0x028E, version=0x110,
            bustype=e.BUS_USB)
print("uinput device:", ui.device.path)
try:
    for t in range(10):
        time.sleep(1)
        print(f"t+{t + 1}s:", c.cmd("probe"))
    msm2.shot(REPO / "data/screenshots/uinput_before.png")
    ui.write(e.EV_ABS, e.ABS_RX, 32767)
    ui.syn()
    time.sleep(0.2)
    print("stick held:", c.cmd("probe"))
    time.sleep(0.8)
    ui.write(e.EV_ABS, e.ABS_RX, 0)
    ui.syn()
    time.sleep(0.3)
    msm2.shot(REPO / "data/screenshots/uinput_after.png")
finally:
    ui.close()
    c.cmd("pad on")
print("after close:", c.cmd("probe"))
