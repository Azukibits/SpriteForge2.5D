#include "png_io.h"

#include <stdexcept>
#include <string>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace forge {

Image load_png(const std::string& path) {
    int w = 0;
    int h = 0;
    int ch = 0;
    std::uint8_t* data = stbi_load(path.c_str(), &w, &h, &ch, 4);
    if (!data) {
        throw std::runtime_error("failed to load PNG: " + path + " (" +
                                 (stbi_failure_reason() ? stbi_failure_reason() : "unknown") + ")");
    }
    Image img;
    img.w = w;
    img.h = h;
    img.px.assign(data, data + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(data);
    return img;
}

void save_png(const std::string& path, const Image& img) {
    if (img.empty()) {
        throw std::runtime_error("save_png: empty image (" + path + ")");
    }
    const int stride = img.w * 4;
    const int rc = stbi_write_png(path.c_str(), img.w, img.h, 4, img.px.data(), stride);
    if (rc == 0) {
        throw std::runtime_error("failed to write PNG: " + path);
    }
}

Image image_from_rgba(const std::uint8_t* data, int w, int h) {
    Image img;
    img.w = w;
    img.h = h;
    img.px.assign(data, data + static_cast<std::size_t>(w) * h * 4);
    return img;
}

} // namespace forge
