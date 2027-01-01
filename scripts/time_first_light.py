#!/usr/bin/env python3
"""Time launch -> first light for any image viewer (Windows).

First light, operationally: the app's first visible top-level
window whose client area is no longer a uniform blank -- i.e.
something (image, chrome, splash) has actually painted.  We poll
window enumeration + a tiny screen grab of the window centre.

This is an outside-the-process clock: t0 is just before
CreateProcess, so it includes interpreter/packaging tax, DLL
loading, everything the user waits through.  Compare apps with
the same image, same machine, warm (run 1 reported separately as
cold-ish).

Usage:
    python time_first_light.py --runs 5 -- "C:\\path\\i_view64.exe" image.jpg
    python time_first_light.py --runs 5 -- pixelspy.exe image.jpg

For pixelspy, set PIXELSPY_EXIT_AFTER_FIRST_LIGHT=1 in the
environment and the app exits itself after first paint; other
apps are terminated after each run.
"""

import argparse
import os
import ctypes
import re
import statistics
import threading
import subprocess
import sys
import time
from ctypes import wintypes

DEBUG = False
user32 = ctypes.windll.user32
gdi32 = ctypes.windll.gdi32


def visible_windows_for_pid(pid):
    found = []

    @ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    def callback(hwnd, _lparam):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            rect = wintypes.RECT()
            user32.GetWindowRect(hwnd, ctypes.byref(rect))
            if rect.right - rect.left > 50 and rect.bottom - rect.top > 50:
                found.append((hwnd, rect))
        return True

    user32.EnumWindows(callback, 0)
    return found


def sample_colours(rect):
    """Grid colours via one BitBlt; GetPixel on screen DC costs
    ~19 ms/pixel here (473 ms for 25), BitBlt+memDC is fast."""
    # Centre 128x128 only: full-window BitBlt still ~30 ms.
    w = min(128, rect.right - rect.left)
    h = min(128, rect.bottom - rect.top)
    x0 = (rect.left + rect.right - w) // 2
    y0 = (rect.top + rect.bottom - h) // 2
    screen = user32.GetDC(0)
    mem = gdi32.CreateCompatibleDC(screen)
    bmp = gdi32.CreateCompatibleBitmap(screen, w, h)
    old = gdi32.SelectObject(mem, bmp)
    try:
        gdi32.BitBlt(mem, 0, 0, w, h, screen, x0, y0,
                     0x00CC0020)  # SRCCOPY
        colours = set()
        for fy in (0.2, 0.35, 0.5, 0.65, 0.8):
            for fx in (0.2, 0.35, 0.5, 0.65, 0.8):
                colours.add(gdi32.GetPixel(
                    mem, int(w * fx), int(h * fy)))
        return colours
    finally:
        gdi32.SelectObject(mem, old)
        gdi32.DeleteObject(bmp)
        gdi32.DeleteDC(mem)
        user32.ReleaseDC(0, screen)


def time_one(command, timeout=30.0):
    t0 = time.perf_counter()
    env = dict(os.environ)
    env["PIXELSPY_T0_QPC_MS"] = repr(t0 * 1000.0)
    proc = subprocess.Popen(command, stderr=subprocess.PIPE,
                            text=True, env=env)
    stderr_lines = []
    def drain():
        for line in proc.stderr:
            stderr_lines.append(line.rstrip())
    threading.Thread(target=drain, daemon=True).start()
    window_at = None
    hwnd = None
    last_debug = -1000.0
    try:
        while time.perf_counter() - t0 < timeout:
            if proc.poll() is not None and window_at is None:
                # App exited before painting (or self-exited after
                # first light faster than we polled).
                return None, (time.perf_counter() - t0) * 1000, stderr_lines
            # Cache the hwnd: EnumWindows with a Python callback
            # over every top-level window is slow enough (~0.5 s)
            # to be the measurement.  Enumerate until found,
            # then poll just that window.  Re-enumerate if it
            # vanishes (reparenting/enveloping swaps top-level).
            if hwnd is None or not user32.IsWindow(hwnd):
                found = visible_windows_for_pid(proc.pid)
                hwnd = found[0][0] if found else None
            if hwnd is not None:
                rect = wintypes.RECT()
                user32.GetWindowRect(hwnd, ctypes.byref(rect))
                if window_at is None:
                    window_at = (time.perf_counter() - t0) * 1000
                pre = (time.perf_counter() - t0) * 1000
                colours = sample_colours(rect)
                now = (time.perf_counter() - t0) * 1000
                if DEBUG:
                    print(f"  poll t={pre:.0f} sample took "
                          f"{now - pre:.0f} ms colours={len(colours)}")
                if DEBUG and now - last_debug > 100:
                    last_debug = now
                    print(f"  t={now:.0f} rect=({rect.left},{rect.top})"
                          f"-({rect.right},{rect.bottom}) "
                          f"colours={len(colours)} "
                          f"{sorted(hex(c) for c in colours)[:6]}")
                if len(colours) > 4:
                    return window_at, now, stderr_lines
            time.sleep(0.002)
        return window_at, None, stderr_lines
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--debug-colours", action="store_true")
    parser.add_argument("command", nargs=argparse.REMAINDER)
    args = parser.parse_args()
    global DEBUG
    DEBUG = args.debug_colours
    command = args.command[1:] if args.command[:1] == ["--"] \
        else args.command
    if not command:
        parser.error("give the viewer command after --")
    print("command:", " ".join(command))
    lights = []
    for i in range(args.runs):
        window_at, light_at, stderr_lines = time_one(command)
        print(f"run {i + 1}: window "
              f"{window_at and round(window_at)} ms, first light "
              f"{light_at and round(light_at)} ms")
        for line in stderr_lines:
            if "entry ->" in line:
                print("   ", line.strip())
        if light_at is not None and i > 0:  # run 1 is cold-ish
            lights.append(light_at)
        time.sleep(0.3)
    if lights:
        print(f"warm first light: min {min(lights):.0f} ms, "
              f"median {statistics.median(lights):.0f} ms "
              f"({len(lights)} runs)")


if __name__ == "__main__":
    if sys.platform != "win32":
        sys.exit("Windows only: window enumeration via user32")
    main()
