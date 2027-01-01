// PixelSpy (C++): fastest first light, then structure.
//
// Invariant: the shortest path from launch to first image on
// screen stays available as features accrete.  Loader thread
// starts before QApplication, decodes the first command-line
// image, creates a native GL context sharing with Qt's, pushes
// the texture.  Main thread builds QApplication + QOpenGLWidget
// in parallel.  QMainWindow plumbing, menus, embedded Python:
// all after first light, none intercepting this flow.
//
// Usage: pixelspy [image.jpg] [more files...]
// Env: PIXELSPY_EXIT_AFTER_FIRST_LIGHT=1 exits after first paint
// (for launch timing); waypoints always print to stdout.

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <semaphore>
#include <algorithm>
#include <thread>

// Raw GL entry points, loaded at runtime: Windows SDK ships only
// GL 1.1 headers (no glcorearb.h), so declare the few functions
// the loader thread needs and resolve them after context creation.
using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLsync = struct __GLsync*;
inline constexpr GLenum GL_TEXTURE_2D = 0x0DE1;
inline constexpr GLenum GL_TEXTURE_MIN_FILTER = 0x2801;
inline constexpr GLenum GL_TEXTURE_MAG_FILTER = 0x2800;
inline constexpr GLenum GL_LINEAR = 0x2601;
inline constexpr GLenum GL_UNPACK_ALIGNMENT = 0x0CF5;
inline constexpr GLenum GL_RGB = 0x1907;
inline constexpr GLenum GL_UNSIGNED_BYTE = 0x1401;
inline constexpr GLenum GL_SYNC_GPU_COMMANDS_COMPLETE = 0x9117;
inline constexpr GLenum GL_SYNC_FLUSH_COMMANDS_BIT = 0x00000001;
inline constexpr unsigned long long GL_TIMEOUT_IGNORED = ~0ull;
struct RawGl {
    void (*GenTextures)(GLsizei, GLuint*);
    void (*BindTexture)(GLenum, GLuint);
    void (*TexParameteri)(GLenum, GLenum, GLint);
    void (*PixelStorei)(GLenum, GLint);
    void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei,
                       GLint, GLenum, GLenum, const void*);
    GLsync (*FenceSync)(GLenum, unsigned int);
    void (*Flush)();
    GLenum (*ClientWaitSync)(GLsync, unsigned int,
                             unsigned long long);
    void (*DeleteSync)(GLsync);
    void (*Finish)();
};
RawGl load_raw_gl();

#include <QApplication>
#include <QMainWindow>
#include <QSurfaceFormat>
#include "shader_source.h"
#include <QFontDatabase>
#include "ui_vimage.h"
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QOpenGLWidget>
#if defined(__linux__)
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qopenglcontext_platform.h>
#include <GL/glx.h>
#elif defined(_WIN32)
#include <QtGui/qguiapplication_platform.h>
#include <QtGui/qopenglcontext_platform.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX  // windows.h min/max macros break std::min
#endif
#include <windows.h>
#endif

#include "image_widget_gl.h"
#include "jpeg_load.h"
#include "native_gl.h"

using Clock = std::chrono::steady_clock;



RawGl load_raw_gl() {
    RawGl gl{};
#if defined(__linux__)
    auto get = [](const char* name) {
        return glXGetProcAddressARB(
            reinterpret_cast<const unsigned char*>(name));
    };
#elif defined(_WIN32)
    auto get = [](const char* name) -> void* {
        // wglGetProcAddress serves extension entry points only;
        // core functions (glGenTextures et al.) live in
        // opengl32.dll and need GetProcAddress.  Its failure
        // values are 0, 1, 2, 3 and -1, not just nullptr.
        void* proc = reinterpret_cast<void*>(
            wglGetProcAddress(name));
        auto bits = reinterpret_cast<intptr_t>(proc);
        if (bits == 0 || bits == 1 || bits == 2 || bits == 3 ||
            bits == -1) {
            static HMODULE opengl32 =
                LoadLibraryA("opengl32.dll");
            proc = reinterpret_cast<void*>(
                GetProcAddress(opengl32, name));
        }
        return proc;
    };
#endif
#define LOAD(field) \
    gl.field = reinterpret_cast<decltype(gl.field)>( \
        get("gl" #field))
    LOAD(GenTextures); LOAD(BindTexture); LOAD(TexParameteri);
    LOAD(PixelStorei); LOAD(TexImage2D); LOAD(FenceSync);
    LOAD(Flush); LOAD(ClientWaitSync); LOAD(DeleteSync);
    LOAD(Finish);
#undef LOAD
    return gl;
}

int main(int argc, char** argv) {
    pixelspy_timing::entry() = Clock::now();
    std::setvbuf(stderr, nullptr, _IONBF, BUFSIZ);
    const char* path = argc > 1 ? argv[1] : nullptr;
    const bool exit_after_first_light =
        std::getenv("PIXELSPY_EXIT_AFTER_FIRST_LIGHT") != nullptr;

    mark("main entry");
    NativeGlContext native;
    unsigned int texture = 0;
    bool loader_ok = false;
    std::binary_semaphore qt_ready{0};
    void* share_handle = nullptr;
    void* qt_display = nullptr;
    int image_w = 0, image_h = 0;
    std::thread loader([&] {
#if defined(_WIN32) && defined(PIXELSPY_QT_PLUGIN_DIR)
        // Preload platform plugin in parallel with QApplication
        // construction: page in qwindows.dll + Qt6OpenGL early.
        if (std::getenv("PIXELSPY_PRELOAD_QT")) {
            LoadLibraryA(PIXELSPY_QT_PLUGIN_DIR
                         "/platforms/qwindows.dll");
            LoadLibraryA("Qt6OpenGL.dll");
            mark("Qt plugin preloaded (loader)");
        }
#endif
        if (!path) { loader_ok = true; return; }
        DecodedImage image = load_jpeg_rgb(path);
        image_w = image.width; image_h = image.height;
        mark("decoded (loader thread)");
        if (!image.ok) return;
        // Native context shares with Qt's global share context at
        // the GLX/WGL level.  Creating it before QApplication and
        // adopting via fromNative failed on GLX (drawable creation
        // on a foreign Display); sharing the native handle works
        // and still keeps context creation + texture push in the
        // loader thread, parallel with widget construction.
        qt_ready.acquire();
        native = native_gl_create_and_make_current(share_handle,
                                                   qt_display);
        mark("native context current (loader)");
        if (!native.ok) return;
        RawGl gl = load_raw_gl();
        if (!gl.GenTextures || !gl.TexImage2D || !gl.FenceSync) {
            std::fprintf(stderr, "raw GL entry points missing\n");
            return;
        }
        gl.GenTextures(1, &texture);
        gl.BindTexture(GL_TEXTURE_2D, texture);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                        GL_LINEAR);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                        GL_LINEAR);
        gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image.width,
                     image.height, 0, GL_RGB, GL_UNSIGNED_BYTE,
                     image.pixels.data());
        GLsync fence =
            gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        gl.Flush();
        gl.ClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT,
                         GL_TIMEOUT_IGNORED);
        gl.DeleteSync(fence);
        gl.BindTexture(GL_TEXTURE_2D, 0);
        gl.Finish();
        mark("texture pushed (loader, native GL)");
        native_gl_done_current(native);
        loader_ok = true;
    });
    mark("loader started");

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    // OpenGL 4.1 core, same as python PixelSpy (macOS ceiling,
    // GLSL #version 410 in glsl/).
    QSurfaceFormat fmt;
    fmt.setVersion(4, 1);
    fmt.setProfile(QSurfaceFormat::CoreProfile);
    QSurfaceFormat::setDefaultFormat(fmt);
    mark("before QApplication");
    QApplication app(argc, argv);
    mark("QApplication constructed");
    std::fprintf(stderr, "  platform: %s, font families: %lld\n",
        qPrintable(QGuiApplication::platformName()),
        (long long)QFontDatabase::families().size());
    mark("platform + font database probed");
#if defined(__linux__)
    if (auto* iface = QOpenGLContext::globalShareContext()
            ->nativeInterface<QNativeInterface::QGLXContext>())
        share_handle = iface->nativeContext();
    if (auto* x11 = app.nativeInterface<
            QNativeInterface::QX11Application>())
        qt_display = x11->display();
#elif defined(_WIN32)
    if (auto* iface = QOpenGLContext::globalShareContext()
            ->nativeInterface<QNativeInterface::QWGLContext>())
        share_handle = iface->nativeContext();
#endif
    qt_ready.release();

    loader.join();
    if (!loader_ok) return 1;
    if (!path) {
        ImageWidgetGL widget;
        widget.setWindowTitle("PixelSpy");
        widget.resize(800, 600);
        widget.show();
        mark("first light (no image)");
        if (exit_after_first_light) return 0;
        return app.exec();
    }

    // No fromNative adoption: the native context already shares
    // with Qt's global share context at the GLX/WGL level, so the
    // texture is visible to any widget context in that group.
    // (Adoption failed on Windows: QWindowsGLContext could not
    // describe the hidden window's pixel format.)
    QOpenGLContext* adopted =
        QOpenGLContext::globalShareContext();
    ImageWidgetGL widget;
    widget.resize(517, 606);
    // Widget context shares with the adopted native context via
    // the global share group: make adopted the global share.
    // (AA_ShareOpenGLContexts + setShareContext on a context that
    // then creates the widget's group.)
    QOpenGLContext main_context;
    main_context.setShareContext(adopted);
    main_context.setFormat(adopted->format());
    if (!main_context.create()) {
        std::fprintf(stderr, "main context create failed\n");
        return 1;
    }
    mark("main QOpenGLContext in share group");

    widget.setWindowTitle(
        QString("PixelSpy - %1").arg(QString::fromLocal8Bit(path)));
    QMainWindow* main_window = nullptr;
    QObject::connect(&widget, &ImageWidgetGL::painted, &app, [&] {
        mark("first paint (pre-envelop)");
        if (exit_after_first_light) { app.exit(0); return; }
    }, Qt::QueuedConnection);
    // Envelop only after first frame actually swaps to screen:
    // enveloping on paint preempts the swap, screen stays grey
    // until post-envelop swap (~190 ms later).  First light
    // should be pre-envelop.
    bool enveloped = false;
    QObject::connect(&widget, &QOpenGLWidget::frameSwapped, &app, [&] {
        if (enveloped || exit_after_first_light) return;
        enveloped = true;
        mark("first light (frame swapped, pre-envelop)");
        // Golden path complete: now envelop the GL widget in the
        // MainWindow from vimage.ui.  Reparenting recreates the
        // widget context; the texture lives in the share group
        // and survives.  Interactable from here on.
        main_window = new QMainWindow;
        Ui::MainWindow ui;
        ui.setupUi(main_window);
        mark("setupUi done");
        auto* placeholder = ui.imageWidgetGL;
        auto* layout = placeholder->parentWidget()->layout();
        layout->replaceWidget(placeholder, &widget);
        delete placeholder;
        main_window->setWindowTitle(widget.windowTitle());
        main_window->resize(900, 700);
        mark("widget reparented");
        main_window->show();
        mark("MainWindow enveloped, interactable");
    }, Qt::QueuedConnection);

    widget.set_texture(texture, image_w, image_h);
    widget.show();
    mark("widget shown");

    return app.exec();
}

