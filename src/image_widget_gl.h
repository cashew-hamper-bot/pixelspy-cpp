#pragma once
// ImageWidgetGL: the OpenGL image view.  Name matches the
// promoted widget in ui/vimage.ui (adopted from python PixelSpy).
#include <QOpenGLWidget>
#include <QOpenGLFunctions_4_1_Core>
#include <QOpenGLVersionFunctionsFactory>
#include "shader_compile.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <chrono>
namespace pixelspy_timing {
inline std::chrono::steady_clock::time_point& entry() {
    static auto t = std::chrono::steady_clock::now();
    return t;
}
inline double t0_offset_ms() {
    // Shared objective clock: launcher passes its
    // QueryPerformanceCounter t0 (ms) in PIXELSPY_T0_QPC_MS;
    // steady_clock on Windows is QPC-based, same epoch.
    static double offset = [] {
        const char* env = std::getenv("PIXELSPY_T0_QPC_MS");
        if (!env) return 0.0;
        double entry_qpc_ms =
            std::chrono::duration<double, std::milli>(
                entry().time_since_epoch()).count();
        return entry_qpc_ms - std::atof(env);
    }();
    return offset;
}
inline void mark(const char* label) {
    std::fprintf(stderr, "  entry -> %-34s %8.3f ms\n", label,
        t0_offset_ms() +
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - entry()).count());
    std::fflush(stderr);
}
}
using pixelspy_timing::mark;
class ImageWidgetGL : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit ImageWidgetGL(QWidget* parent = nullptr)
        : QOpenGLWidget(parent) {
        connect(this, &QOpenGLWidget::frameSwapped, this, [this] {
            if (++swap_count_ <= 6) {
                char buf[64];
                std::snprintf(buf, sizeof(buf),
                              "frameSwapped #%d", swap_count_);
                mark(buf);
            }
        });
    }
    void set_texture(unsigned int texture, int w, int h) {
        texture_ = texture; image_w_ = w; image_h_ = h;
        update();
    }
signals:
    void painted();

protected:
    void initializeGL() override {
        mark("initializeGL entered");
        auto* gl = QOpenGLVersionFunctionsFactory::get<
            QOpenGLFunctions_4_1_Core>(context());
        program_ = gl->glCreateProgram();
        gl->glAttachShader(program_, compile_shader(
            gl, {"letterbox.vert"}, GL_VERTEX_SHADER));
        gl->glAttachShader(program_, compile_shader(
            gl, {"letterbox.frag"}, GL_FRAGMENT_SHADER));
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
        mark("initializeGL: shaders+vao done");
    }

    void paintGL() override {
        auto* gl = QOpenGLVersionFunctionsFactory::get<
            QOpenGLFunctions_4_1_Core>(context());
        gl->glViewport(0, 0, width(), height());
        gl->glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        if (texture_ && image_w_ > 0 && image_h_ > 0) {
            // Letterbox: largest aspect-preserving viewport.
            double scale = std::min(
                double(width()) / image_w_,
                double(height()) / image_h_);
            int vw = int(image_w_ * scale);
            int vh = int(image_h_ * scale);
            gl->glViewport((width() - vw) / 2,
                           (height() - vh) / 2, vw, vh);
        }
        if (texture_) {
            gl->glUseProgram(program_);
            gl->glUniform1i(
                gl->glGetUniformLocation(program_, "tex"), 0);
            gl->glActiveTexture(GL_TEXTURE0);
            gl->glBindTexture(GL_TEXTURE_2D, texture_);
            gl->glBindVertexArray(vao_);
            gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            ++paint_count_;
            if (paint_count_ <= 6) {
                char buf[64];
                std::snprintf(buf, sizeof(buf),
                              "paintGL #%d %dx%d", paint_count_,
                              width(), height());
                mark(buf);
            }
            if (!painted_once_) {
                painted_once_ = true;
                mark("first paint with texture");
                emit painted();
            }
        }
    }

private:
    unsigned int texture_ = 0;
    int image_w_ = 0;
    int image_h_ = 0;
    GLuint program_ = 0;
    GLuint vao_ = 0;
    bool painted_once_ = false;
    int paint_count_ = 0;
    int swap_count_ = 0;
};
