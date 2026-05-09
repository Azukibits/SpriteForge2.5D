#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace forge {

struct Image {
    int w = 0;
    int h = 0;
    std::vector<std::uint8_t> px; // RGBA8, row-major, size = w*h*4

    [[nodiscard]] bool empty() const { return w <= 0 || h <= 0 || px.empty(); }
    [[nodiscard]] std::uint8_t alpha_at(int x, int y) const {
        return px[(static_cast<std::size_t>(y) * w + x) * 4 + 3];
    }
};

// Load a PNG (or any stb-supported format) as RGBA8.
// Throws std::runtime_error on failure.
Image load_png(const std::string& path);

// Save an RGBA8 image as PNG. Throws std::runtime_error on failure.
void save_png(const std::string& path, const Image& img);

// Build an RGBA8 image from a contiguous buffer (used by --selftest).
Image image_from_rgba(const std::uint8_t* data, int w, int h);

} // namespace forge
