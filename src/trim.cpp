#include "trim.h"

#include <algorithm>
#include <cstring>

namespace forge {

Image pad_bottom_center(const Image& src, int tgt_w, int tgt_h) {
    Image out;
    if (tgt_w <= 0 || tgt_h <= 0) return out;
    out.w = tgt_w;
    out.h = tgt_h;
    out.px.assign(static_cast<std::size_t>(tgt_w) * tgt_h * 4, 0);
    if (src.empty()) return out;
    const int off_x = std::max(0, (tgt_w - src.w) / 2);
    const int off_y = std::max(0, tgt_h - src.h); // anchor bottom
    for (int y = 0; y < src.h && (off_y + y) < tgt_h; ++y) {
        const std::uint8_t* s = src.px.data() + static_cast<std::size_t>(y) * src.w * 4;
        std::uint8_t* d = out.px.data() + (static_cast<std::size_t>(off_y + y) * tgt_w + off_x) * 4;
        std::memcpy(d, s, static_cast<std::size_t>(src.w) * 4);
    }
    return out;
}

Image crop(const Image& sheet, const BBox& bbox) {
    Image out;
    if (bbox.empty() || sheet.empty()) return out;
    const int x0 = std::max(0, bbox.x);
    const int y0 = std::max(0, bbox.y);
    const int x1 = std::min(sheet.w, bbox.right());
    const int y1 = std::min(sheet.h, bbox.bottom());
    out.w = x1 - x0;
    out.h = y1 - y0;
    if (out.w <= 0 || out.h <= 0) {
        out.w = out.h = 0;
        return out;
    }
    out.px.resize(static_cast<std::size_t>(out.w) * out.h * 4);
    for (int y = 0; y < out.h; ++y) {
        const std::uint8_t* src = sheet.px.data() + (static_cast<std::size_t>(y0 + y) * sheet.w + x0) * 4;
        std::uint8_t* dst       = out.px.data()  + static_cast<std::size_t>(y) * out.w * 4;
        std::memcpy(dst, src, static_cast<std::size_t>(out.w) * 4);
    }
    return out;
}

} // namespace forge
