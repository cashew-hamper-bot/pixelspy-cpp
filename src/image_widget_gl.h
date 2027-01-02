#pragma once
// ImageWidgetGL: the OpenGL image view.  Name matches the
// promoted widget in ui/vimage.ui (adopted from python PixelSpy).
#include <QOpenGLWidget>
#include <QColor>
#include <QMouseEvent>
#include <QWheelEvent>
#include <cmath>
#include <QOpenGLFunctions_4_1_Core>
#include <QOpenGLVersionFunctionsFactory>
#include "shader_compile.h"
#include "timing.h"
#include <algorithm>
#include <utility>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <chrono>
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
    void set_image_data(std::vector<unsigned char> pixels,
                        int w, int h) {
        pending_pixels_ = std::move(pixels);
        image_w_ = w; image_h_ = h;
        update();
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
        QColor bg = palette().color(backgroundRole());
        gl->glClearColor(bg.redF(), bg.greenF(), bg.blueF(), 1.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        if (!texture_ && !pending_pixels_.empty()) {
            gl->glGenTextures(1, &texture_);
            gl->glBindTexture(GL_TEXTURE_2D, texture_);
            gl->glTexParameteri(GL_TEXTURE_2D,
                GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            gl->glTexParameteri(GL_TEXTURE_2D,
                GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image_w_,
                image_h_, 0, GL_RGB, GL_UNSIGNED_BYTE,
                pending_pixels_.data());
            pending_pixels_.clear();
            pending_pixels_.shrink_to_fit();
            mark("texture uploaded (main thread, post-light)");
        }
        double disp_scale = 1.0;
        if (texture_ && image_w_ > 0 && image_h_ > 0)
            disp_scale = std::min(double(width()) / image_w_,
                                  double(height()) / image_h_)
                         * zoom_;
        if (texture_) {
            gl->glUseProgram(program_);
            float sx = float(image_w_ * disp_scale / width());
            float sy = float(image_h_ * disp_scale / height());
            gl->glUniform2f(gl->glGetUniformLocation(
                program_, "view_scale"), sx, sy);
            gl->glUniform2f(gl->glGetUniformLocation(
                program_, "view_offset"),
                float(2.0 * pan_x_ / width()),
                float(-2.0 * pan_y_ / height()));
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

protected:
    void wheelEvent(QWheelEvent* e) override {
        double factor = std::pow(1.10,
            e->angleDelta().y() / 120.0);
        // Anchor image point under cursor.
        double cx = e->position().x() - width() / 2.0 - pan_x_;
        double cy = e->position().y() - height() / 2.0 - pan_y_;
        zoom_ *= factor;  // no zoom cap, ever
        pan_x_ -= cx * (factor - 1.0);
        pan_y_ -= cy * (factor - 1.0);
        update();
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton) {
            dragging_ = true;
            last_pos_ = e->pos();
            setCursor(Qt::ClosedHandCursor);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (dragging_) {
            pan_x_ += e->pos().x() - last_pos_.x();
            pan_y_ += e->pos().y() - last_pos_.y();
            last_pos_ = e->pos();
            update();
        }
    }
    void mouseReleaseEvent(QMouseEvent*) override {
        dragging_ = false;
        setCursor(Qt::ArrowCursor);
    }
    void mouseDoubleClickEvent(QMouseEvent*) override {
        zoom_ = 1.0; pan_x_ = pan_y_ = 0.0; update();
    }
private:
    double zoom_ = 1.0;
    double pan_x_ = 0.0, pan_y_ = 0.0;
    bool dragging_ = false;
    QPoint last_pos_;
    unsigned int texture_ = 0;
    std::vector<unsigned char> pending_pixels_;
    int image_w_ = 0;
    int image_h_ = 0;
    GLuint program_ = 0;
    GLuint vao_ = 0;
    bool painted_once_ = false;
    int paint_count_ = 0;
    int swap_count_ = 0;
};
