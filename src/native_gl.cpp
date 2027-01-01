#include "native_gl.h"

#include <cstdio>

#if defined(__linux__)

#include <GL/glx.h>
#include <X11/Xlib.h>

NativeGlContext native_gl_create_and_make_current(
    void* share_context, void* display_arg) {
    NativeGlContext result;
    Display* display = display_arg
        ? static_cast<Display*>(display_arg)
        : XOpenDisplay(nullptr);
    if (!display) {
        std::fprintf(stderr, "XOpenDisplay failed\n");
        return result;
    }
    static int visual_attrs[] = {GLX_RGBA, GLX_DOUBLEBUFFER, None};
    XVisualInfo* visual =
        glXChooseVisual(display, DefaultScreen(display), visual_attrs);
    if (!visual) {
        std::fprintf(stderr, "glXChooseVisual failed\n");
        return result;
    }
    auto create_attribs = reinterpret_cast<GLXContext (*)(
        Display*, GLXFBConfig, GLXContext, Bool, const int*)>(
        glXGetProcAddressARB(
            reinterpret_cast<const GLubyte*>(
                "glXCreateContextAttribsARB")));
    int fb_attrs[] = {GLX_RENDER_TYPE, GLX_RGBA_BIT,
                      GLX_DRAWABLE_TYPE, GLX_WINDOW_BIT, None};
    int fb_count = 0;
    GLXFBConfig* fb_configs = glXChooseFBConfig(
        display, DefaultScreen(display), fb_attrs, &fb_count);
    if (!create_attribs || !fb_configs || fb_count == 0) {
        std::fprintf(stderr, "GLX FBConfig/attribs unavailable\n");
        return result;
    }
    int context_attrs[] = {GLX_CONTEXT_MAJOR_VERSION_ARB, 4,
                           GLX_CONTEXT_MINOR_VERSION_ARB, 1,
                           GLX_CONTEXT_PROFILE_MASK_ARB,
                           GLX_CONTEXT_CORE_PROFILE_BIT_ARB, None};
    GLXContext context = create_attribs(
        display, fb_configs[0],
        static_cast<GLXContext>(share_context), True,
        context_attrs);
    if (!context) {
        std::fprintf(stderr, "glXCreateContextAttribsARB failed\n");
        return result;
    }
    Window root = RootWindow(display, visual->screen);
    XSetWindowAttributes window_attrs{};
    window_attrs.colormap = XCreateColormap(
        display, root, visual->visual, AllocNone);
    Window window = XCreateWindow(
        display, root, 0, 0, 1, 1, 0, visual->depth, InputOutput,
        visual->visual, CWColormap, &window_attrs);
    if (!glXMakeCurrent(display, window, context)) {
        std::fprintf(stderr, "glXMakeCurrent failed\n");
        return result;
    }
    result.context = context;
    result.display = display;
    result.window = reinterpret_cast<void*>(window);
    result.visual_info = visual;
    result.ok = true;
    return result;
}

void native_gl_done_current(NativeGlContext& ctx) {
    if (ctx.display)
        glXMakeCurrent(static_cast<Display*>(ctx.display), None,
                       nullptr);
}

#elif defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX  // windows.h min/max macros break std::min
#endif
#include <windows.h>
#include <GL/gl.h>

NativeGlContext native_gl_create_and_make_current(
    void* share_context, void*) {
    NativeGlContext result;
    // Hidden window + dummy context to load wglCreateContextAttribsARB,
    // then the real 3.3 core context.  Standard WGL dance.
    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandle(nullptr);
    wc.lpszClassName = "PixelSpyNativeGl";
    RegisterClassA(&wc);
    HWND window = CreateWindowA(wc.lpszClassName, "", 0, 0, 0, 1, 1,
                                nullptr, nullptr, wc.hInstance,
                                nullptr);
    HDC dc = GetDC(window);
    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL |
                  PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    int format = ChoosePixelFormat(dc, &pfd);
    SetPixelFormat(dc, format, &pfd);
    HGLRC dummy = wglCreateContext(dc);
    wglMakeCurrent(dc, dummy);
    auto create_attribs = reinterpret_cast<HGLRC(WINAPI*)(
        HDC, HGLRC, const int*)>(
        wglGetProcAddress("wglCreateContextAttribsARB"));
    if (!create_attribs) {
        std::fprintf(stderr, "wglCreateContextAttribsARB missing\n");
        return result;
    }
    const int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
    const int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
    const int WGL_CONTEXT_PROFILE_MASK_ARB = 0x9126;
    const int WGL_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
    int attrs[] = {WGL_CONTEXT_MAJOR_VERSION_ARB, 4,
                   WGL_CONTEXT_MINOR_VERSION_ARB, 1,
                   WGL_CONTEXT_PROFILE_MASK_ARB,
                   WGL_CONTEXT_CORE_PROFILE_BIT_ARB, 0};
    HGLRC context = create_attribs(
        dc, static_cast<HGLRC>(share_context), attrs);
    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(dummy);
    if (!context || !wglMakeCurrent(dc, context)) {
        std::fprintf(stderr, "WGL context create/current failed\n");
        return result;
    }
    result.context = context;
    result.display = dc;
    result.window = window;
    result.ok = true;
    return result;
}

void native_gl_done_current(NativeGlContext& ctx) {
    wglMakeCurrent(nullptr, nullptr);
}

#else

NativeGlContext native_gl_create_and_make_current(
    void* share_context, void*) {
    std::fprintf(stderr, "native GL context: platform not yet\n");
    return {};
}
void native_gl_done_current(NativeGlContext&) {}

#endif
