# Startup first-light measurements

Outside-the-process, `scripts/time_first_light.py`, Christopher's
Windows box (Cyberbear, RTX 3050), warm median, `test/hopper.jpg`
517x606 unless noted.  Harness precision note: early numbers were
inflated ~473 ms by GetPixel sampling; table below is post-fix
(BitBlt centre, shared QPC clock).

## 2027-01-01

| Viewer | First light (ms) | Notes |
|---|---:|---|
| JPEGView | 92 | native Win32 |
| IrfanView | 94 | native Win32 |
| pixelspy-cpp | 756 | Qt 6.8.3, envelop after first frameSwapped |
| pixelspy-cpp (pre-fix) | 913 | envelop on paint preempted swap |
| pixelspy-py (PyInstaller CI build) | 3238 | |

pixelspy-cpp internal waypoints (shared QPC epoch, typical warm):
main entry ~18, decoded ~21, QApplication constructed ~360,
texture pushed ~405, initializeGL ~670, first paint ~695,
widget shown ~715, first light pre-envelop ~730,
MainWindow enveloped ~880.

Qt tax decomposition: QApplication ~340, widget GL context gap
~185, envelop show ~90 (after first light).  Image decode ~3 ms.
Pre-main Qt DLL paging negligible warm (probes ~8 ms);
preload/platform-env no effect (medians).

## Python PixelSpy, 2026-12-31 (CI runner, Grace_Hopper.jpg)

| Build | Warm total | Evidence |
|---|---:|---:|
| dev | ~1.24 s | ~0.53 s |
| packaged no-UPX | ~1.24 s | ~0.51 s |
| packaged UPX | ~2.99 s | ~2.11 s |
| MSIX | ~1.58 s | ~0.70 s |

Installed app on Christopher's box ~5 s by counting (UPX +
cold cache); native splash evidence ~40 ms first-Python->splash.
