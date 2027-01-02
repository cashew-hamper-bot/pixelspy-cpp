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
    QApplication app(argc, argv);
    mark("QApplication constructed");
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    mark("AA_ShareOpenGLContexts set after QApplication");
    QThread builder;
    QObject worker;
    worker.moveToThread(&builder);
    QObject::connect(&builder, &QThread::started, &worker, [] {
        mark("builder thread started");
        QOpenGLContext ctx;
        ctx.setShareContext(QOpenGLContext::globalShareContext());
        QOffscreenSurface surf;
        surf.create();
        bool ok = ctx.create();
        mark(ok ? "builder context created" : "builder FAILED");
        if (ok && ctx.makeCurrent(&surf))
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
