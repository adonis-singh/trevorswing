"""Frame captures of MSM2 through RenderDoc's target control.

The take runs with MSM2_ENV='ENABLE_VULKAN_RENDERDOC_CAPTURE=1 DISABLE_GAMESCOPE_WSI=1' (harness/msm2.py start), so
RenderDoc's layer (the installed renderdoc 1.45 package) is in every Vulkan process of it and each listens on a
target-control port from 38920 (the Steam runtime container drops LD_PRELOAD, so nothing is injected). This connects to
the process running Spider-Man2.exe, captures COUNT frames one after another and copies each to OUT_DIR/msm2_<frame>.rdc.

Usage: msm2_capture.py OUT_DIR [COUNT]  (python3 with the RenderDoc 1.45 module built in ~/Games/tools/renderdoc/build/lib,
docs/ENVIRONMENT.md)
"""
import os
import sys
import time
from pathlib import Path

LIB = Path.home() / "Games/tools/renderdoc/build/lib"
sys.path.insert(0, str(LIB))
os.environ["LD_LIBRARY_PATH"] = str(LIB)
import renderdoc as rd  # noqa: E402


def game_target():
    ident = rd.EnumerateRemoteTargets("", 0)
    while ident:
        tc = rd.CreateTargetControl("", ident, "trevorswing", True)
        if tc:
            pid = tc.GetPID()
            if b"Spider-Man2.exe" in Path(f"/proc/{pid}/cmdline").read_bytes().split(b"\0")[0]:
                return tc
            tc.Shutdown()
        ident = rd.EnumerateRemoteTargets("", ident)
    sys.exit("no RenderDoc target runs Spider-Man2.exe")


def main():
    out = Path(sys.argv[1]).resolve()
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    out.mkdir(parents=True, exist_ok=True)
    rd.InitialiseReplay(rd.GlobalEnvironment(), [])
    tc = game_target()
    while not tc.GetAPI():
        msg = tc.ReceiveMessage(None)
        if msg.type == rd.TargetControlMessageType.Disconnected:
            sys.exit("game disconnected before its device was up")
        time.sleep(0.5)
    print(f"connected to {tc.GetTarget()} pid {tc.GetPID()} api {tc.GetAPI()}", flush=True)
    T = rd.TargetControlMessageType
    for _ in range(count):
        tc.TriggerCapture(1)
        copied = None
        while copied is None:
            msg = tc.ReceiveMessage(None)
            if msg.type == T.Disconnected:
                sys.exit("game disconnected")
            if msg.type == T.NewCapture:
                c = msg.newCapture
                path = out / f"msm2_{c.frameNumber}.rdc"
                print(f"frame {c.frameNumber}: {c.byteSize} bytes, copying to {path}", flush=True)
                tc.CopyCapture(c.captureId, str(path))
            if msg.type == T.CaptureCopied:
                copied = msg.newCapture.path
                print(f"copied {copied}", flush=True)
    tc.Shutdown()
    rd.ShutdownReplay()


if __name__ == "__main__":
    main()
