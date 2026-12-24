"""Smoke test: run HMAWL.exe for N vblanks, screenshot its window on the way, print the log summary.

    python tools/smoke.py [vblanks=3000] [seconds between shots=5] [timeout=50] [input script]

Shots and a contact sheet go to out/smoke/. An input script holds lines "<vblank> <pad buttons hex> [lx ly rx ry, decimal, 128 centred]";
buttons are active low: FFFF nothing, BFFF Cross, FFF7 Start.
"""
import ctypes
import os
import re
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "out" / "smoke"
EXE = ROOT / "out" / "build" / "release" / "HMAWL.exe"
LOGS = EXE.parent / "logs"
u32, gdi = ctypes.windll.user32, ctypes.windll.gdi32
for f in (u32.GetDC, gdi.CreateCompatibleDC, gdi.CreateCompatibleBitmap, gdi.SelectObject):
    f.restype = ctypes.c_void_p
u32.GetDC.argtypes = [wintypes.HWND]
u32.ReleaseDC.argtypes = [wintypes.HWND, ctypes.c_void_p]
u32.PrintWindow.argtypes = [wintypes.HWND, ctypes.c_void_p, wintypes.UINT]
gdi.CreateCompatibleDC.argtypes = gdi.DeleteDC.argtypes = gdi.DeleteObject.argtypes = [ctypes.c_void_p]
gdi.CreateCompatibleBitmap.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
gdi.SelectObject.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
gdi.GetDIBits.argtypes = [ctypes.c_void_p, ctypes.c_void_p, wintypes.UINT, wintypes.UINT,
                          ctypes.c_void_p, ctypes.c_void_p, wintypes.UINT]


def window_of(pid):
    best = [0, 0]

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def each(hwnd, _):
        owner, r = wintypes.DWORD(), wintypes.RECT()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and u32.IsWindowVisible(hwnd):
            u32.GetClientRect(hwnd, ctypes.byref(r))
            if r.right * r.bottom > best[1]:
                best[:] = [hwnd, r.right * r.bottom]
        return True

    u32.EnumWindows(each, 0)
    return best[0]


def shoot(hwnd, path):
    r = wintypes.RECT()
    u32.GetClientRect(hwnd, ctypes.byref(r))
    w, h = r.right, r.bottom
    if w <= 0 or h <= 0:
        return
    dc = u32.GetDC(hwnd)
    mem = gdi.CreateCompatibleDC(dc)
    bmp = gdi.CreateCompatibleBitmap(dc, w, h)
    gdi.SelectObject(mem, bmp)
    u32.PrintWindow(hwnd, mem, 3)  # PW_CLIENTONLY | PW_RENDERFULLCONTENT
    info = (ctypes.c_uint32 * 10)(40, w, ctypes.c_uint32(-h).value, 1 | 32 << 16, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi.GetDIBits(mem, bmp, 0, h, buf, info, 0)
    gdi.DeleteObject(bmp)
    gdi.DeleteDC(mem)
    u32.ReleaseDC(hwnd, dc)
    Image.frombuffer("RGB", (w, h), buf, "raw", "BGRX", 0, 1).save(path)


def main():
    arg = sys.argv[1:] + [None] * 4
    vblanks, every, limit = int(arg[0] or 3000), float(arg[1] or 5), float(arg[2] or 50)
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("shot_*.png"):
        old.unlink()
    env = dict(os.environ, PS2_AUTO_START="1", PS2_LOG_VERBOSE="1")
    if arg[3]:
        env["PS2_INPUT_SCRIPT"] = str(Path(arg[3]).resolve())
    # PrintWindow only sees a composed window; borderless goes straight to the screen and comes back black
    settings = EXE.parent / "settings.toml"
    ours = not settings.exists()
    if ours:
        settings.write_text("display_mode = 'windowed'\nwidth = 1280\nheight = 720\n")
    start = time.time()
    p = subprocess.Popen([str(EXE), "--renderer", "vulkan", "--no-vsync", "--max-vblanks", str(vblanks)],
                         cwd=EXE.parent, env=env, stdin=subprocess.DEVNULL)
    due = every
    while p.poll() is None and time.time() - start < limit:
        time.sleep(0.2)
        if time.time() - start >= due:
            due += every
            if hwnd := window_of(p.pid):
                shoot(hwnd, OUT / f"shot_{int(time.time() - start):03d}.png")
    timed_out = p.poll() is None
    if timed_out:
        p.kill()  # our own child
        p.wait()
    newest = max(LOGS.glob("hmawl*.log"), key=lambda f: f.stat().st_mtime)
    log = newest.read_text(encoding="utf-8", errors="replace").splitlines()
    bad = [l for l in log if re.search(r"\[(error|fatal)\]|crash|unhandled|unimpl|cannot play|EE interp|BAD", l, re.I)]
    if ours:
        settings.unlink()
    shots = [Image.open(f) for f in sorted(OUT.glob("shot_*.png"))]
    if shots:
        w, h = 480, 480 * shots[0].height // shots[0].width
        sheet = Image.new("RGB", (w * 4, h * ((len(shots) + 3) // 4)))
        for i, s in enumerate(shots):
            sheet.paste(s.resize((w, h)), (i % 4 * w, i // 4 * h))
        sheet.save(OUT / "sheet.png")
    print(newest)
    print(f"rc={p.returncode} timed_out={timed_out} seconds={time.time() - start:.1f} log_lines={len(log)}")
    print("\n".join(bad[:30]))
    print("--- tail\n" + "\n".join(log[-25:]))
    return 1 if timed_out or p.returncode else 0


if __name__ == "__main__":
    sys.exit(main())
