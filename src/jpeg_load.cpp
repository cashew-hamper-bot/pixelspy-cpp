#include "jpeg_load.h"

#include <cstdio>
#include <vector>

#include <jpeglib.h>
#include <setjmp.h>

namespace {

struct ErrorMgr {
    jpeg_error_mgr pub;
    jmp_buf jump;
};

void error_exit(j_common_ptr cinfo) {
    auto* err = reinterpret_cast<ErrorMgr*>(cinfo->err);
    char message[JMSG_LENGTH_MAX];
    (*cinfo->err->format_message)(cinfo, message);
    std::fprintf(stderr, "libjpeg: %s\n", message);
    longjmp(err->jump, 1);
}

std::vector<unsigned char> read_file(const char* path) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) return {};
    std::fseek(f, 0, SEEK_END);
    long size = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<unsigned char> data(static_cast<size_t>(size));
    size_t got = std::fread(data.data(), 1, data.size(), f);
    std::fclose(f);
    data.resize(got);
    return data;
}

}  // namespace

DecodedImage load_jpeg_rgb(const char* path) {
    DecodedImage image;
    std::vector<unsigned char> jpeg_bytes = read_file(path);
    if (jpeg_bytes.empty()) {
        std::fprintf(stderr, "cannot read %s\n", path);
        return image;
    }
    image.jpeg_bytes = jpeg_bytes.size();

    jpeg_decompress_struct cinfo;
    ErrorMgr err;
    cinfo.err = jpeg_std_error(&err.pub);
    err.pub.error_exit = error_exit;
    if (setjmp(err.jump)) {
        jpeg_destroy_decompress(&cinfo);
        return image;
    }
    jpeg_create_decompress(&cinfo);
    jpeg_mem_src(&cinfo, jpeg_bytes.data(),
                 static_cast<unsigned long>(jpeg_bytes.size()));
    jpeg_read_header(&cinfo, TRUE);
    cinfo.out_color_space = JCS_RGB;
    jpeg_start_decompress(&cinfo);

    image.width = static_cast<int>(cinfo.output_width);
    image.height = static_cast<int>(cinfo.output_height);
    image.components = cinfo.output_components;
    const size_t stride =
        static_cast<size_t>(image.width) * image.components;
    image.pixels.resize(stride * image.height);
    while (cinfo.output_scanline < cinfo.output_height) {
        JSAMPROW row =
            image.pixels.data() + cinfo.output_scanline * stride;
        jpeg_read_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_decompress(&cinfo);
    jpeg_destroy_decompress(&cinfo);
    image.ok = true;
    return image;
}
