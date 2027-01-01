// Piece 3: shared OpenGL contexts across threads.
//
// Sequence, as specified:
//   1. Loader thread starts loading the image immediately.
//   2. Main thread creates an OpenGL context.
//   3. Loader thread creates a shared QOpenGLContext.
//   4. QOpenGLWidget shares the same context group.
//   5. Loader thread pushes the texture.
//   6. QOpenGLWidget paints the image.
//   7. Screenshot saved (test/screenshot.png by default).
//
// In Python, QOpenGLWidget sharing a pre-existing context failed.
// This piece finds out whether C++ does better, and measures
// first texture push, a possible rate-limiting step.
//
// Clocks: entry -> loader started -> QApplication -> main context
// -> decoded -> shared context (loader) -> texture pushed ->
// first paint -> screenshot saved.
//
// Usage: pixelspy_gl_load [image.jpg] [screenshot.png]

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <QApplication>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <QOpenGLWidget>
#include <QSemaphore>
#include <QThread>

#include "jpeg_load.h"

namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point g_entry;
double ms_since_entry(Clock::time_point t = Clock::now()) {
    return std::chrono::duration<double, std::milli>(t - g_entry)
        .count();
}
void mark(const char* label) {
    std::printf("  entry -> %-28s %8.3f ms\n", label,
                ms_since_entry());
}
}  // namespace

class Loader : public QObject {
    Q_OBJECT
public:
    Loader(QString path, QOpenGLContext** share_with,
           QSemaphore* main_context_ready)
        : path_(std::move(path)), share_with_(share_with),
          main_context_ready_(main_context_ready) {}

public slots:
    void run() {
        DecodedImage image =
            load_jpeg_rgb(path_.toLocal8Bit().constData());
        mark("decoded (loader thread)");
        if (!image.ok) {
            emit failed();
            return;
        }

        // Shared context, created in the loader thread, after the
        // main context exists to share with.
        main_context_ready_->acquire();
        QOpenGLContext context;
        context.setShareContext(*share_with_);
        if (!context.create()) {
            std::fprintf(stderr, "shared context create failed\n");
            emit failed();
            return;
        }
        QOffscreenSurface surface;
        surface.setFormat(context.format());
        surface.create();
        if (!context.makeCurrent(&surface)) {
            std::fprintf(stderr, "shared makeCurrent failed\n");
            emit failed();
            return;
        }
        mark("shared context current (loader)");

        auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(&context);
        gl->initializeOpenGLFunctions();
        GLuint texture = 0;
        gl->glGenTextures(1, &texture);
        gl->glBindTexture(GL_TEXTURE_2D, texture);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                            GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                            GL_LINEAR);
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image.width,
                         image.height, 0, GL_RGB, GL_UNSIGNED_BYTE,
                         image.pixels.data());
        // Fence + finish: "pushed" means the GPU has it, not that
        // the call returned.
        GLsync fence = gl->glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        gl->glFlush();
        gl->glClientWaitSync(fence, GL_SYNC_FLUSH_COMMANDS_BIT,
                             GL_TIMEOUT_IGNORED);
        gl->glDeleteSync(fence);
        mark("texture pushed (loader thread)");
        gl->glBindTexture(GL_TEXTURE_2D, 0);
        gl->glFinish();
        context.doneCurrent();
        emit texture_ready(texture, image.width, image.height);
    }

signals:
    void texture_ready(unsigned int texture, int width, int height);
    void failed();

private:
    QString path_;
    QOpenGLContext** share_with_;
    QSemaphore* main_context_ready_;
};

class ImageWidget : public QOpenGLWidget {
    Q_OBJECT
public:
    void set_texture(unsigned int texture, int width, int height) {
        texture_ = texture;
        image_width_ = width;
        image_height_ = height;
        update();
    }

signals:
    void painted();

protected:
    void initializeGL() override {
        auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context());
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
        auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(context());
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
    int image_width_ = 0;
    int image_height_ = 0;
    GLuint program_ = 0;
    GLuint vao_ = 0;
    bool painted_once_ = false;
};

int main(int argc, char** argv) {
    g_entry = Clock::now();
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    const char* path = argc > 1 ? argv[1] : "test/hopper.jpg";
    const char* shot = argc > 2 ? argv[2] : "test/screenshot.png";

    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // Loader decode starts before QApplication.  The main context
    // object itself must be constructed after QApplication (it
    // crashes otherwise -- measured), so the loader holds a
    // pointer to a pointer, filled in before the semaphore opens.
    QOpenGLContext* main_context_ptr = nullptr;
    QThread loader_thread;
    QSemaphore main_context_ready;
    Loader loader(QString::fromLocal8Bit(path), &main_context_ptr,
                  &main_context_ready);
    loader.moveToThread(&loader_thread);
    QObject::connect(&loader_thread, &QThread::started, &loader,
                     &Loader::run);
    loader_thread.start();
    mark("loader started");

    QApplication app(argc, argv);
    mark("QApplication");

    QOpenGLContext main_context;
    main_context_ptr = &main_context;
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    main_context.setFormat(format);
    // Join Qt's global share group, which QOpenGLWidget contexts
    // belong to under AA_ShareOpenGLContexts.  Without this the
    // loader texture exists in a different group: isTexture true,
    // correct size, samples black.  (Measured.)
    main_context.setShareContext(
        QOpenGLContext::globalShareContext());
    if (!main_context.create()) {
        std::fprintf(stderr, "main context create failed\n");
        return 1;
    }
    QOffscreenSurface main_surface;
    main_surface.setFormat(main_context.format());
    main_surface.create();
    main_context.makeCurrent(&main_surface);
    mark("main context current");
    main_context.doneCurrent();

    ImageWidget widget;
    widget.resize(517, 606);
    QObject::connect(&loader, &Loader::texture_ready, &widget,
                     &ImageWidget::set_texture, Qt::QueuedConnection);
    widget.show();
    mark("widget shown");
    QObject::connect(&loader, &Loader::failed, &app,
                     [&] { app.exit(1); }, Qt::QueuedConnection);
    QObject::connect(&widget, &ImageWidget::painted, &app, [&] {
        QImage image = widget.grabFramebuffer();
        if (image.save(QString::fromLocal8Bit(shot))) {
            mark("screenshot saved");
            std::printf("screenshot: %s (%dx%d)\n", shot,
                        image.width(), image.height());
        } else {
            std::fprintf(stderr, "screenshot save failed\n");
        }
        loader_thread.quit();
        app.exit(0);
    }, Qt::QueuedConnection);

    main_context_ready.release();
    const int rc = app.exec();
    loader_thread.wait();
    return rc;
}

#include "gl_main.moc"
