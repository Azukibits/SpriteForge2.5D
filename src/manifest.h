#pragma once
#include <string>
#include <vector>

#include "anim_classifier.h"
#include "frame_detector.h"

namespace forge {

struct ManifestEntry {
    std::string filename; // e.g. "frames/frame_r01_c03.png"
    std::string source_path;
    std::string animation;
    int row = 0;
    int col = 0;
    BBox bbox;            // original sheet bbox (untrimmed coords)
};

// Compute the bbox envelope (union) of all frames in `target_row`.
// If target_row has no frames, falls back to the union across all frames.
BBox row_envelope(const std::vector<ManifestEntry>& entries, int target_row);

// Write manifest JSON to disk.
// sheet_path is the original input filename (for traceability).
// canvas_w / canvas_h is the uniform per-frame canvas size every saved PNG
// has been padded to (used by the Godot assembler to size the QuadMesh).
void write_manifest(const std::string& path,
                    const std::string& sheet_path,
                    int sheet_w,
                    int sheet_h,
                    int canvas_w,
                    int canvas_h,
                    const std::vector<ManifestEntry>& entries,
                    const std::vector<RowAnim>& row_anims);

} // namespace forge
