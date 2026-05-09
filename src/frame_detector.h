#pragma once
#include <cstdint>
#include <vector>

#include "png_io.h"

namespace forge {

struct BBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;

    [[nodiscard]] int right()  const { return x + w; }
    [[nodiscard]] int bottom() const { return y + h; }
    [[nodiscard]] bool empty() const { return w <= 0 || h <= 0; }
};

struct Frame {
    int row = 0;       // animation row index (0 = top row)
    int col = 0;       // intra-row index (0 = leftmost)
    BBox  bbox;        // tight bbox of opaque pixels
};

struct DetectorParams {
    std::uint8_t alpha_threshold = 16;  // alpha > threshold counts as opaque
    int min_pixels = 8;                 // drop components smaller than this
    int merge_gap  = 2;                 // x-gap (px) below which two y-overlapping components fuse into one frame
    float row_overlap_ratio = 0.5f;     // y-overlap ratio for row clustering
};

// Run the full detection pipeline. Returns frames sorted by (row, col).
std::vector<Frame> detect_frames(const Image& sheet, const DetectorParams& params = {});

// Number of distinct rows present in a frame list.
int row_count(const std::vector<Frame>& frames);

} // namespace forge
