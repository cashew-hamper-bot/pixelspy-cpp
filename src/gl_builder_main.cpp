// Probe: can a builder QThread create the shared GL context
// (paying AA_ShareOpenGLContexts cost) while main thread builds
// MainWindow, so GL-first window shows fast without flicker?
#include <QApplication>
#include <QMainWindow>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLWidget>
#include <QThread>
#include <cstdio>
#include "timing.h"
using pixelspy_timing::mark;
int main(int argc, char** argv) {
    pixelspy_timing::entry() = std::chrono::steady_clock::now();
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    mark("QApplication constructed (AA share before)");
    auto* surf = new QOffscreenSurface;
    surf->create();
    mark("offscreen surface created (gui thread)");
    QThread builder;
    QObject worker;
    worker.moveToThread(&builder);
    QObject::connect(&builder, &QThread::started, &worker, [surf] {
        mark("builder thread started");
        QOpenGLContext ctx;
        ctx.setShareContext(QOpenGLContext::globalShareContext());
        bool ok = ctx.create();
        mark(ok ? "builder context created" : "builder FAILED");
        if (ok && ctx.makeCurrent(surf))
            mark("builder context current");
    });
    builder.start();
    QMainWindow win;
    auto* gl = new QOpenGLWidget;
    win.setCentralWidget(gl);
    win.resize(667, 700);
    QObject::connect(gl, &QOpenGLWidget::frameSwapped, &app,
        [] { mark("GL first frameSwapped"); },
        Qt::SingleShotConnection);
    win.show();
    mark("window shown");
    int rc = app.exec();
    builder.quit(); builder.wait();
    return rc;
}
