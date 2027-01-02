// Raster first-light probe: QApplication + QWidget QImage paint,
// no OpenGL anywhere.  Tests whether nomacs/XnView ~350 ms is
// "Qt without GL context creation".
#include "timing.h"
#include "jpeg_load.h"

#include <QApplication>
#include <QImage>
#include <QPainter>
#include <QTimer>
#include <QWidget>

#include <cstdio>
#include <cstdlib>
#include <thread>

class RasterWidget : public QWidget {
public:
    QImage image;
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.fillRect(rect(), QColor(128, 128, 128));  // python bg 0.5
        if (!image.isNull()) {
            QSize s = image.size();
            s.scale(size(), Qt::KeepAspectRatio);
            QRect r(QPoint((width() - s.width()) / 2,
                           (height() - s.height()) / 2), s);
            p.drawImage(r, image);
        }
        if (!painted_) {
            painted_ = true;
            mark("raster first paint");
            if (std::getenv("PIXELSPY_EXIT_AFTER_FIRST_LIGHT"))
                QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        }
    }
private:
    bool painted_ = false;
};

int main(int argc, char** argv) {
    mark("main entry");
    const char* path = argc > 1 ? argv[1] : "test/hopper.jpg";
    DecodedImage decoded;
    std::thread loader([&] {
        decoded = load_jpeg_rgb(path);
        mark("decoded (loader thread)");
    });
    mark("loader started");
    if (std::getenv("PIXELSPY_SHARE_GL"))
        QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    mark("QApplication constructed");
    loader.join();
    RasterWidget widget;
    widget.image = QImage(decoded.pixels.data(), decoded.width,
                          decoded.height, decoded.width * 3,
                          QImage::Format_RGB888).copy();
    widget.resize(decoded.width, decoded.height);
    widget.setWindowTitle(QString("PixelSpy raster - %1").arg(path));
    widget.show();
    mark("widget shown");
    return app.exec();
}
