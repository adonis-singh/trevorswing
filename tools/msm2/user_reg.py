#!/usr/bin/env python3
"""engine/config/msm2-user.reg from the user's Proton prefix registry (pfx/user.reg): the HKCU keys Wine's win32u
system parameters live in (sysparams.c parameter_key_names), copied verbatim in Wine's .reg format (keys relative to
HKCU), as the shipped game reads them through SystemParametersInfo.

  python3 tools/msm2/user_reg.py ~/Games/prefixes/msm2/pfx/user.reg > engine/config/msm2-user.reg
"""
import sys

B = "\\\\"  # a backslash as .reg files write one in a key name
KEYS = [B.join(["Control Panel", "Colors"]), B.join(["Control Panel", "Desktop"]), B.join(["Control Panel", "Keyboard"]),
        B.join(["Control Panel", "Mouse"]), B.join(["Control Panel", "Desktop", "WindowMetrics"]),
        B.join(["Control Panel", "Sound"]), B.join(["Software", "Microsoft", "Windows NT", "CurrentVersion", "Windows"]),
        B.join(["Control Panel", "Accessibility", "ShowSounds"]),
        B.join(["Control Panel", "Accessibility", "Keyboard Preference"]),
        B.join(["Control Panel", "Accessibility", "Blind Access"]),
        B.join(["Control Panel", "Accessibility", "AudioDescription"])]

lines = open(sys.argv[1], encoding="utf-8").read().split("\n")
out = ["WINE REGISTRY Version 2", ";; All keys relative to " + B + "Registry" + B + "User" + B + "<user>",
       ";; Wine's system parameter keys of the user's GE-Proton prefix (tools/msm2/user_reg.py).", ""]
keep = False
for line in lines:
    if line.startswith("["):
        name = line[1:line.index("]")]
        keep = any(name.upper() == k.upper() for k in KEYS)
    if keep:
        out.append(line)
sys.stdout.write("\n".join(out) + "\n")
