#!/usr/bin/env python3
"""engine/config/msm2-machine.reg from the user's Proton prefix registry (pfx/system.reg): the HKLM keys of the display
adapter, monitor and input devices, the WinRT activatable classes, the time zones as Wine keeps them for the shipped game on this machine (the device tree, their classes, the
display/monitor device interfaces, the video keys), copied verbatim in Wine's .reg format (keys relative to HKLM),
plus the volatile interface links Wine's win32u makes each session (link_device), which system.reg does not hold.

  python3 tools/msm2/machine_reg.py ~/Games/prefixes/msm2/pfx/system.reg > engine/config/msm2-machine.reg
"""
import sys

B = "\\\\"  # a backslash as .reg files write one in a key name
PREFIXES = [B.join(["System", "ControlSet001", "Enum", "DISPLAY", ""]),
            B.join(["System", "ControlSet001", "Enum", "PCI", ""]),
            B.join(["System", "ControlSet001", "Control", "Class", "{4D36E968-E325-11CE-BFC1-08002BE10318}"]),
            B.join(["System", "ControlSet001", "Control", "Class", "{4D36E96E-E325-11CE-BFC1-08002BE10318}"]),
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{1CA05180-A699-450A-9A0C-DE4FBE3DDD89}"]),
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{5B45201D-F2F2-4F3B-85BB-30FF1F953599}"]),
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{E6F07B5F-EE97-4A90-B076-33F57BF4EAA7}"]),
            B.join(["System", "ControlSet001", "Control", "Video", ""]),
            # input devices: the mouse, keyboard and HID interface classes and the HID/WINEBUS device tree
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{378DE44C-56EF-11D1-BC8C-00A0C91405DD}"]),
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{884B96C3-56EF-11D1-BC8C-00A0C91405DD}"]),
            B.join(["System", "ControlSet001", "Control", "DeviceClasses", "{4D1E55B2-F16F-11CF-88CB-001111000030}"]),
            B.join(["System", "ControlSet001", "Enum", "HID", ""]),
            B.join(["System", "ControlSet001", "Enum", "WINEBUS", ""]),
            B.join(["System", "ControlSet001", "Control", "Keyboard Layouts", ""]),
            B.join(["System", "ControlSet001", "Control", "Nls", "Sorting", "Ids"]),
            # WinRT activatable classes (combase RoGetActivationFactory's DllPath)
            B.join(["Software", "Microsoft", "WindowsRuntime", "ActivatableClassId", ""]),
            # Windows time zones (ntdll's get_timezone_info matches the host's rules against them)
            B.join(["Software", "Microsoft", "Windows NT", "CurrentVersion", "Time Zones"])]
# The devices present in the platform's sessions: the RTX 5090 (instance 00000000), gamescope's monitor, and the
# input devices Wine's winebus always makes (its virtual mouse 845E:0001 and keyboard 845E:0002; the user's own HID
# devices are not part of the platform); link_device makes DeviceClasses\{class}\##?#<instance>#{class}\#
# (SymbolicLink) and its Control subkey (Linked = 1).
LINKS = [("{5B45201D-F2F2-4F3B-85BB-30FF1F953599}", ["PCI", "VEN_10DE&DEV_2B85&SUBSYS_00000000&REV_00", "00000000"]),
         ("{1CA05180-A699-450A-9A0C-DE4FBE3DDD89}", ["PCI", "VEN_10DE&DEV_2B85&SUBSYS_00000000&REV_00", "00000000"]),
         ("{E6F07B5F-EE97-4A90-B076-33F57BF4EAA7}", ["DISPLAY", "Default_Monitor", "0000&0000"]),
         ("{378DE44C-56EF-11D1-BC8C-00A0C91405DD}", ["HID", "VID_845E&PID_0001", "0&0000&0&0&0"]),
         ("{4D1E55B2-F16F-11CF-88CB-001111000030}", ["HID", "VID_845E&PID_0001", "0&0000&0&0&0"]),
         ("{884B96C3-56EF-11D1-BC8C-00A0C91405DD}", ["HID", "VID_845E&PID_0002", "0&0000FFFFFFFF0002845E&0&0&0"]),
         ("{4D1E55B2-F16F-11CF-88CB-001111000030}", ["HID", "VID_845E&PID_0002", "0&0000FFFFFFFF0002845E&0&0&0"])]

lines = open(sys.argv[1], encoding="utf-8").read().split("\n")
out = ["WINE REGISTRY Version 2", ";; All keys relative to " + B + "Registry" + B + "Machine",
       ";; The display adapter, monitor and input device keys of the user's GE-Proton prefix (tools/msm2/machine_reg.py).", ""]
keep = False
for line in lines:
    if line.startswith("["):
        name = line[1:line.index("]")]
        keep = any(name.upper().startswith(p.upper()) for p in PREFIXES)
    if keep:
        out.append(line)
out.append(";; Volatile in Wine (win32u link_device, each session):")
for cls, instance in LINKS:
    flat = "#".join(instance)
    key = B.join(["System", "ControlSet001", "Control", "DeviceClasses", cls, "##?#" + flat + "#" + cls, "#"])
    out += ["[" + key + "]", '"SymbolicLink"="' + B + B + "?" + B + flat + "#" + cls + '"', "",
            "[" + key + B + "Control]", '"Linked"=dword:00000001', ""]
sys.stdout.write("\n".join(out) + "\n")
