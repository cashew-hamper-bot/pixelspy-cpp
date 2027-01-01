#pragma once
// Shader source provider, mirroring python PixelSpy's vmg/glsl/.
// Development: read glsl/<name> from disk (hot-editable, searched
// relative to cwd and exe dir).  Release: embedded copy generated
// at build time from the same files (CMake, glsl_embedded.h), so
// the two codebases' GLSL stays byte-identical in spirit.
#include <QCoreApplication>
#include <QFile>
#include <QString>
#include <cstdio>
#if defined(PIXELSPY_EMBED_SHADERS)
#include "glsl_embedded.h"
#endif
inline QString shader_source(const char* name) {
#if defined(PIXELSPY_EMBED_SHADERS)
    for (const auto& e : kEmbeddedShaders)
        if (QString::fromLatin1(e.name) == name)
            return QString::fromUtf8(e.source);
    std::fprintf(stderr, "embedded shader missing: %s\n", name);
    return {};
#else
    const QStringList roots = {
        QStringLiteral("src/glsl/"),
        QCoreApplication::applicationDirPath() + "/src/glsl/",
        QCoreApplication::applicationDirPath() + "/../../src/glsl/",
    };
    for (const QString& root : roots) {
        QFile f(root + name);
        if (f.open(QIODevice::ReadOnly))
            return QString::fromUtf8(f.readAll());
    }
    std::fprintf(stderr, "shader file not found: %s\n", name);
    return {};
#endif
}
