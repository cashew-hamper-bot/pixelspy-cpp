// Piece 1 of C++ PixelSpy: load a JPEG into memory as fast as
// possible, and measure launch -> loaded.  No Qt, no threads.
//
// Clocks: external t0 (PIXELSPY_T0_EPOCH_MS, stamped by the
// launcher) -> entry (first line of main) -> decoded.
//
// Usage: pixelspy_load_jpeg [image.jpg]   (default test/hopper.jpg)

#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "jpeg_load.h"

namespace {
using Clock = std::chrono::steady_clock;
double ms_since(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}
}  // namespace

int main(int argc, char** argv) {
    const auto t_entry = Clock::now();
    const char* path = argc > 1 ? argv[1] : "test/hopper.jpg";

    double external_offset_ms = -1.0;
    if (const char* t0_env = std::getenv("PIXELSPY_T0_EPOCH_MS")) {
        double now_ms = std::chrono::duration<double, std::milli>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        external_offset_ms = now_ms - std::atof(t0_env);
    }

    DecodedImage image = load_jpeg_rgb(path);
    const auto t_decoded = Clock::now();
    if (!image.ok) return 1;

    unsigned long long checksum = 0;
    for (unsigned char byte : image.pixels) checksum += byte;

    std::printf("%s: %dx%dx%d, %zu jpeg bytes, checksum %llu\n",
                path, image.width, image.height, image.components,
                image.jpeg_bytes, checksum);
    if (external_offset_ms >= 0.0)
        std::printf("  external t0 -> entry:   %8.3f ms\n",
                    external_offset_ms);
    std::printf("  entry -> decoded:       %8.3f ms\n",
                ms_since(t_entry, t_decoded));
    return 0;
}
