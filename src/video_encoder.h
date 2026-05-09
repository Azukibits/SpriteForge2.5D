#pragma once

#include <filesystem>
#include <vector>

#include "manifest.h"

namespace forge {

struct VideoEncodeOptions {
    int fps = 8;
    int first_row = 0;
    bool all_rows = false;
};

// Encodes normalized frame PNGs into an MP4 video via ffmpeg.
// Throws std::runtime_error if ffmpeg cannot be found or encoding fails.
void encode_video_mp4(const std::filesystem::path& outdir,
                      const std::vector<ManifestEntry>& entries,
                      const std::filesystem::path& video_path,
                      const VideoEncodeOptions& options);

} // namespace forge
