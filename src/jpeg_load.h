// Decode a JPEG file into one tightly packed RGB buffer.
// The memory-block boundary: callers adopt pixels, never libjpeg
// structures.
#pragma once

#include <cstddef>
#include <vector>

struct DecodedImage {
    int width = 0;
    int height = 0;
    int components = 0;  // always 3 (RGB)
    std::vector<unsigned char> pixels;
    std::size_t jpeg_bytes = 0;
    bool ok = false;
};

// Reads and decodes; ok=false on any failure (message on stderr).
DecodedImage load_jpeg_rgb(const char* path);
