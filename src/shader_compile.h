#pragma once
// Mirror of python vmg/shader_exception.py compile_shader():
// multiple source strings concatenated by glShaderSource (the
// "#pragma include" lines in glsl/ are reminders of this, not a
// preprocessor), error log parsed back to (file, line), then
// emitted in Visual Studio's clickable format:
//   C:\path\glsl\tile_rect.frag(42): error C1503: ...
// Double-click in the VS Output window jumps to that line.
// Sent to both stderr and OutputDebugString (VS debug output).
#include <QDir>
#include <QOpenGLFunctions_4_1_Core>
#include <QRegularExpression>
#include <QStringList>
#include <cstdio>
#include <vector>
#include "shader_source.h"
#if defined(_WIN32)
#include <windows.h>
#endif
inline void emit_vs_error(const QString& path, int line,
                          const QString& message) {
    QString text = QStringLiteral("%1(%2): error: %3\n")
        .arg(QDir::toNativeSeparators(
                 QDir::current().absoluteFilePath(path)))
        .arg(line).arg(message);
    std::fprintf(stderr, "%s", qPrintable(text));
    std::fflush(stderr);
#if defined(_WIN32)
    OutputDebugStringA(qPrintable(text));
#endif
}
inline GLuint compile_shader(QOpenGLFunctions_4_1_Core* gl,
                             const QStringList& file_names,
                             GLenum shader_type) {
    std::vector<QByteArray> storage;
    std::vector<const char*> sources;
    for (const QString& name : file_names) {
        storage.push_back(shader_source(qPrintable(name)).toUtf8());
        sources.push_back(storage.back().constData());
    }
    GLuint shader = gl->glCreateShader(shader_type);
    gl->glShaderSource(shader, GLsizei(sources.size()),
                       sources.data(), nullptr);
    gl->glCompileShader(shader);
    GLint status = GL_FALSE;
    gl->glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
    if (status == GL_TRUE) return shader;
    GLint len = 0;
    gl->glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    QByteArray log(len, '\0');
    gl->glGetShaderInfoLog(shader, len, nullptr, log.data());
    // NVIDIA: 1(28) : error C1503: undefined variable "foo"
    // ANGLE:  ERROR: 0:12: 'foo' : undeclared identifier
    static const QRegularExpression nv(
        R"((\d+)\((\d+)\)\s*:\s*error\s+(\w+):\s*(.*))");
    static const QRegularExpression angle(
        R"(ERROR:\s+(\d+):(\d+):\s*(.*))");
    bool matched = false;
    for (const QString& line :
         QString::fromUtf8(log).split('\n')) {
        auto m = nv.match(line);
        if (m.hasMatch()) {
            int idx = m.captured(1).toInt();
            if (idx >= 0 && idx < file_names.size()) {
                emit_vs_error("src/glsl/" + file_names[idx],
                              m.captured(2).toInt(),
                              m.captured(3) + ": " +
                                  m.captured(4).trimmed());
                matched = true;
            }
            continue;
        }
        m = angle.match(line);
        if (m.hasMatch()) {
            int idx = m.captured(1).toInt();
            if (idx >= 0 && idx < file_names.size()) {
                emit_vs_error("src/glsl/" + file_names[idx],
                              m.captured(2).toInt(),
                              m.captured(3).trimmed());
                matched = true;
            }
        }
    }
    if (!matched)
        std::fprintf(stderr, "shader compile failed:\n%s\n",
                     log.constData());
    return shader;
}
