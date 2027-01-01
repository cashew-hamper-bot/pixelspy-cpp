// Piece 4: native non-Qt OpenGL context first, shared into Qt.
//
// Loader thread (std::thread, before QApplication exists):
// decode JPEG, create native GLX/WGL context, push texture.
// Main thread: QApplication, adopt native context via
// QOpenGLContext::fromNative, QOpenGLWidget in its share group
// paints, screenshot saved.
//
// Question: does first GL work in a separate thread, before Qt,
// buy juice over piece 3's Qt-created contexts?
//
// Usage: pixelspy_native_gl_load [image.jpg] [screenshot.png]

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <semaphore>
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
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX  // windows.h min/max macros break std::min
#include <windows.h>
#endif

#include "jpeg_load.h"
#include "native_gl.h"

namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point g_entry;
void mark(const char* label) {
    std::fprintf(stderr, "  entry -> %-34s %8.3f ms\n", label,
                std::chrono::duration<double, std::milli>(
                    Clock::now() - g_entry)
                    .count());
    std::fflush(stderr);
}
}  // namespace

class ImageWidget : public QOpenGLWidget {
    Q_OBJECT
public:
    void set_texture(unsigned int texture) {
        texture_ = texture;
        update();
    }
signals:
    void painted();

protected:
    void initializeGL() override {
        auto* gl = QOpenGLVersionFunctionsFactory::get<
            QOpenGLFunctions_3_3_Core>(context());
        const char* vertex_src =
            "#version 330 core\n"
            "layout(location=0) in vec2 pos;\n"
            "out vec2 uv;\n"
            "void main(){ uv = pos*0.5+0.5; "
            "gl_Position = vec4(pos,0.0,1.0); }\n";
        const char* fragment_src =
            "#version 330 core\n"
            "in vec2 uv;\n"
            "uniform sampler2D tex;\n"
            "out vec4 color;\n"
            "void main(){ color = texture(tex, vec2(uv.x, 1.0-uv.y));"
            " }\n";
        auto compile = [&](GLenum type, const char* src) {
            GLuint shader = gl->glCreateShader(type);
            gl->glShaderSource(shader, 1, &src, nullptr);
            gl->glCompileShader(shader);
            return shader;
        };
        program_ = gl->glCreateProgram();
        gl->glAttachShader(program_,
                           compile(GL_VERTEX_SHADER, vertex_src));
        gl->glAttachShader(program_,
                           compile(GL_FRAGMENT_SHADER, fragment_src));
        gl->glLinkProgram(program_);
        const float quad[] = {-1, -1, 1, -1, -1, 1, 1, 1};
        gl->glGenVertexArrays(1, &vao_);
        gl->glBindVertexArray(vao_);
        GLuint vbo = 0;
        gl->glGenBuffers(1, &vbo);
        gl->glBindBuffer(GL_ARRAY_BUFFER, vbo);
        gl->glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad,
                         GL_STATIC_DRAW);
        gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0,
                                  nullptr);
        gl->glEnableVertexAttribArray(0);
        mark("widget initializeGL");
    }

    void paintGL() override {
        auto* gl = QOpenGLVersionFunctionsFactory::get<
            QOpenGLFunctions_3_3_Core>(context());
        gl->glViewport(0, 0, width(), height());
        gl->glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        if (texture_) {
            gl->glUseProgram(program_);
            gl->glUniform1i(
                gl->glGetUniformLocation(program_, "tex"), 0);
            gl->glActiveTexture(GL_TEXTURE0);
            gl->glBindTexture(GL_TEXTURE_2D, texture_);
            gl->glBindVertexArray(vao_);
            gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            if (!painted_once_) {
                painted_once_ = true;
                mark("first paint with texture");
                emit painted();
            }
        }
    }

private:
    unsigned int texture_ = 0;
    GLuint program_ = 0;
    GLuint vao_ = 0;
    bool painted_once_ = false;
};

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
    g_entry = Clock::now();
    std::setvbuf(stderr, nullptr, _IONBF, BUFSIZ);
    const char* path = argc > 1 ? argv[1] : "test/hopper.jpg";
    const char* shot = argc > 2 ? argv[2] : "test/screenshot.png";

    NativeGlContext native;
    unsigned int texture = 0;
    bool loader_ok = false;
    std::binary_semaphore qt_ready{0};
    void* share_handle = nullptr;
    void* qt_display = nullptr;
    std::thread loader([&] {
        DecodedImage image = load_jpeg_rgb(path);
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
    QApplication app(argc, argv);
    mark("QApplication");
#if defined(__linux__)
    if (auto* iface = QOpenGLContext::globalShareContext()
            ->nativeInterface<QNativeInterface::QGLXContext>())
        share_handle = iface->nativeContext();
    if (auto* x11 = app.nativeInterface<
            QNativeInterface::QX11Application>())
        qt_display = x11->display();
#endif
    qt_ready.release();

    loader.join();
    if (!loader_ok) return 1;

    // Adopt the native context into Qt and share it onwards.
#if defined(__linux__)
    QOpenGLContext* adopted =
        QNativeInterface::QGLXContext::fromNative(
            static_cast<GLXContext>(native.context),
            native.visual_info,
            QOpenGLContext::globalShareContext());
#elif defined(_WIN32)
    QOpenGLContext* adopted =
        QNativeInterface::QWGLContext::fromNative(
            static_cast<HGLRC>(native.context),
            static_cast<HWND>(native.window),
            QOpenGLContext::globalShareContext());
#else
    QOpenGLContext* adopted = nullptr;
#endif
    if (!adopted) {
        std::fprintf(stderr, "fromNative adoption failed\n");
        return 1;
    }
    mark("native context adopted by Qt");

    ImageWidget widget;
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
    mark("main QOpenGLContext sharing native");

    QObject::connect(&widget, &ImageWidget::painted, &app, [&] {
        mark("painted signal delivered");
        QImage image = widget.grab().toImage();
        if (image.save(QString::fromLocal8Bit(shot))) {
            mark("screenshot saved");
            std::printf("screenshot: %s (%dx%d)\n", shot,
                        image.width(), image.height());
        }
        app.exit(0);
    }, Qt::QueuedConnection);

    widget.set_texture(texture);
    widget.show();
    mark("widget shown");

    return app.exec();
}

#include "native_gl_main.moc"
