# PixelSpy C++

C++ PixelSpy, built one piece at a time with (python)PixelSpy as
the north star.  Digression started 2027-01-01: hybrid sketch is a
native app with an embedded Python interpreter, Pillow as fallback
format supporter, GUI on the main thread, worker threads for first
image load and Python spin-up.

License: Apache 2.0, same as (python)PixelSpy.  See LICENSE.

## Piece 1: launch -> JPEG loaded in memory

`pixelspy_load_jpeg` reads a JPEG, decodes it with libjpeg-turbo
into one RGB buffer, and prints labelled clocks: external t0 (when
the launcher stamps `PIXELSPY_T0_EPOCH_MS`) -> entry -> decoded.

## Piece 2: QApplication + loader QThread

`pixelspy_qt_load` starts the loader QThread before constructing
QApplication, so decode races GUI startup; the result is delivered
to the GUI thread by queued signal.  Clocks: entry -> loader
started -> QApplication -> decoded (thread) -> delivered (GUI).

## Piece 3: shared GL contexts, texture pushed from loader thread

`pixelspy_gl_load`: loader thread decodes immediately; main thread
creates a QOpenGLContext; loader creates a shared context and
pushes the texture (fence-waited); QOpenGLWidget paints it;
screenshot saved.  It works in C++ -- the thing that failed in
Python.  Two traps measured on the way:

- QOpenGLContext constructed before QApplication segfaults in
  create().  Construct it after; loader holds pointer-to-pointer.
- The main context must join Qt's global share group
  (setShareContext(globalShareContext()) under
  AA_ShareOpenGLContexts), or the widget samples the loader
  texture as black while isTexture and size look correct.

Warm VM numbers (software GL under Xvfb, so context costs are
inflated): decoded ~3 ms, QApplication ~63 ms, main context
~78 ms, shared context current ~165 ms, texture pushed ~168 ms
(push itself ~2 ms), first paint ~180-200 ms.  Context creation,
not texture push, is the rate limiter here.

## Build

Windows, libjpeg-turbo64, Qt 6 (paths are non-advanced CMake
variables, visible in cmake-gui):

    cmake -S . -B build -DJPEG_INCLUDE_DIR=C:/libjpeg-turbo64/include -DJPEG_LIBRARY=C:/libjpeg-turbo64/lib/jpeg.lib -DCMAKE_PREFIX_PATH=C:/Qt/6.x/msvc2022_64
    cmake --build build --config Release
    build\Release\pixelspy_load_jpeg.exe test\hopper.jpg
    build\Release\pixelspy_qt_load.exe test\hopper.jpg

Test (python, stamps external t0, cold/warm separate):

    python test\test_load_hopper.py build\Release\pixelspy_load_jpeg.exe test\hopper.jpg

`test/hopper.jpg` is Grace Hopper, 517x606, 73,746 bytes -- the
same golden-path image as the Python startup CI.

## First numbers (Linux VM, warm)

Piece 1: external t0 -> entry ~2.3 ms, entry -> decoded ~2.7 ms
(decode itself ~2.5 ms), launch -> exit wall median ~5.1 ms.

Piece 2: entry -> loader started ~0.17 ms, QApplication ~2.5 ms,
decoded in thread ~3.2 ms, delivered to GUI ~3.5 ms.  Starting the
loader after QApplication instead cost ~21 ms to decoded -- order
matters more than thread overhead.

Compare Python dev: splash evidence ~40 ms from first Python,
total ~2.0 s on Christopher's box.  His machine is the reliable
stopwatch; these VM numbers are shape, not verdict.

## Piece 4: native GL context, shared into Qt

`pixelspy_native_gl_load`: loader thread decodes before
QApplication; then creates a native GLX/WGL context sharing with
Qt's global share context at the native handle level, pushes the
texture with raw GL calls; widget paints; screenshot saved.

Adopting a pre-Qt native context via
QOpenGLContext::fromNative failed on GLX (drawable creation on a
foreign Display, texture sampled black).  Sharing the native
handle into a loader-thread context created after QApplication
works, and keeps context creation + push off the GUI thread.

Warm VM: native context current ~85 ms, texture pushed ~87 ms,
first paint ~168 ms -- vs piece 3 pushed ~168 ms, paint
~180-200 ms.  Native context creation ~17 ms vs Qt shared-context
creation ~85 ms on this stack.  Juice: real here, verify on
Windows/RTX.
