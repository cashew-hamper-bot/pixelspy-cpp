// Piece 2: QApplication on the main (GUI) thread, JPEG decode on
// a separate QThread, result delivered back by queued signal.
//
// This is the hybrid sketch's skeleton minus Python and minus
// OpenGL: GUI thread races to construct QApplication while the
// loader thread decodes.  Clocks: external t0 -> entry ->
// QApplication constructed -> loader started -> decoded (loader
// thread) -> delivered (GUI thread).
//
// Next piece, deliberately not here: QOpenGLWidget sharing a
// pre-existing GL context, so first texture push can happen from
// the loader thread.  In Python that sharing failed; C++ may do
// better, and first texture push may be a rate-limiting step.
//
// Usage: pixelspy_qt_load [image.jpg]   (default test/hopper.jpg)

#include <chrono>
#include <cstdio>
#include <cstdlib>

#include <QApplication>
#include <QObject>
#include <QThread>

#include "jpeg_load.h"

namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point g_entry;
double ms_since_entry(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(t - g_entry)
        .count();
}
}  // namespace

class Loader : public QObject {
    Q_OBJECT
public:
    explicit Loader(QString path) : path_(std::move(path)) {}

public slots:
    void run() {
        DecodedImage image =
            load_jpeg_rgb(path_.toLocal8Bit().constData());
        const auto t_decoded = Clock::now();
        unsigned long long checksum = 0;
        for (unsigned char byte : image.pixels) checksum += byte;
        emit decoded(image.ok, image.width, image.height, checksum,
                     ms_since_entry(t_decoded));
    }

signals:
    void decoded(bool ok, int width, int height,
                 unsigned long long checksum, double decoded_ms);

private:
    QString path_;
};

int main(int argc, char** argv) {
    g_entry = Clock::now();
    const char* path = argc > 1 ? argv[1] : "test/hopper.jpg";

    double external_offset_ms = -1.0;
    if (const char* t0_env = std::getenv("PIXELSPY_T0_EPOCH_MS")) {
        double now_ms = std::chrono::duration<double, std::milli>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        external_offset_ms = now_ms - std::atof(t0_env);
    }

    // Loader thread starts BEFORE QApplication construction:
    // decode races GUI startup instead of queueing behind it.
    QThread loader_thread;
    Loader loader(QString::fromLocal8Bit(path));
    loader.moveToThread(&loader_thread);
    QObject::connect(&loader_thread, &QThread::started, &loader,
                     &Loader::run);
    loader_thread.start();
    const auto t_loader_started = Clock::now();

    QApplication app(argc, argv);
    const auto t_qapp = Clock::now();
    QObject::connect(
        &loader, &Loader::decoded, &app,
        [&](bool ok, int width, int height,
            unsigned long long checksum, double decoded_ms) {
            const auto t_delivered = Clock::now();
            std::printf("%s: %dx%dx3, checksum %llu, ok=%d\n", path,
                        width, height, checksum, ok ? 1 : 0);
            if (external_offset_ms >= 0.0)
                std::printf("  external t0 -> entry:      %8.3f ms\n",
                            external_offset_ms);
            std::printf("  entry -> QApplication:     %8.3f ms\n",
                        ms_since_entry(t_qapp));
            std::printf("  entry -> decoded (thread): %8.3f ms\n",
                        decoded_ms);
            std::printf("  entry -> delivered (GUI):  %8.3f ms\n",
                        ms_since_entry(t_delivered));
            loader_thread.quit();
            app.exit(ok ? 0 : 1);
        },
        Qt::QueuedConnection);

    std::printf("  entry -> loader started:   %8.3f ms\n",
                ms_since_entry(t_loader_started));
    const int rc = app.exec();
    loader_thread.wait();
    return rc;
}

#include "qt_main.moc"
