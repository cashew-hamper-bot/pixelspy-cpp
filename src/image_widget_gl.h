#pragma once
// ImageWidgetGL: the OpenGL image view.  Name matches the
// promoted widget in ui/vimage.ui (adopted from python PixelSpy).
#include <QOpenGLWidget>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLVersionFunctionsFactory>
#include <algorithm>
#include <cstdio>
#include <chrono>
namespace pixelspy_timing {
inline std::chrono::steady_clock::time_point& entry() {
    static auto t = std::chrono::steady_clock::now();
    return t;
}
inline void mark(const char* label) {
    std::fprintf(stderr, "  entry -> %-34s %8.3f ms\n", label,
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - entry()).count());
    std::fflush(stderr);
}
}
using pixelspy_timing::mark;
class ImageWidgetGL : public QOpenGLWidget {
    Q_OBJECT
public:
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
        mark("initializeGL: shaders+vao done");
    }

    void paintGL() override {
        auto* gl = QOpenGLVersionFunctionsFactory::get<
            QOpenGLFunctions_3_3_Core>(context());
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
};
