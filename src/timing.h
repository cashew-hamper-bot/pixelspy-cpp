#pragma once
#include <chrono>
#include <cstdio>
#include <cstdlib>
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
