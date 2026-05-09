#pragma once
#include "frame_detector.h"
#include "png_io.h"

namespace forge {

// Crop a frame's bbox out of the sheet into a fresh RGBA image.
Image crop(const Image& sheet, const BBox& bbox);

// Pad `src` into a target canvas. Content is anchored bottom-center
// (typical for character sprites that share a ground plane). New pixels
// are fully transparent.
//   tgt_w / tgt_h must be >= src dimensions.
Image pad_bottom_center(const Image& src, int tgt_w, int tgt_h);

} // namespace forge
