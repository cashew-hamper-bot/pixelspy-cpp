// Native (non-Qt) OpenGL context, created before QApplication
// exists, to be adopted by Qt via QOpenGLContext::fromNative and
// shared with subsequent QOpenGLContexts.
//
// Why: first GL work (context creation, texture push) might get
// juice from running in the loader thread before Qt startup.
// Piece 3 measured Qt context creation as the rate limiter, so
// this piece measures the native equivalent.
//
// Linux: GLX.  Windows: WGL.  macOS: not yet.
#pragma once

struct NativeGlContext {
    void* context = nullptr;  // GLXContext / HGLRC
    void* display = nullptr;  // Display* (GLX) / HDC (WGL)
    void* window = nullptr;   // HWND (WGL) / Window (GLX)
    void* visual_info = nullptr;  // XVisualInfo* (GLX only)
    bool ok = false;
};

// Create a 3.3 core context, make it current on this thread.
// Call from the thread that will push textures.
NativeGlContext native_gl_create_and_make_current(
    void* share_context = nullptr, void* display = nullptr);
void native_gl_done_current(NativeGlContext& ctx);
