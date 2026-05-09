#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "anim_classifier.h"
#include "manifest.h"

namespace forge {

struct FrameSource {
    std::string animation;
    std::filesystem::path path;
    int index = 0;
};

struct SequenceParams {
    std::uint8_t alpha_threshold = 16;
    bool trim_transparent = true;
    bool write_preview_sheet = true;
};

struct SequenceBuildResult {
    int canvas_w = 0;
    int canvas_h = 0;
    std::vector<ManifestEntry> entries;
    std::vector<RowAnim> animations;
    std::string preview_file;
};

// Discover PNG frames from a directory. If the directory contains child
// directories with PNGs, each child directory becomes one animation. Otherwise
// direct PNG files become a single animation named default_animation.
std::vector<FrameSource> discover_frame_sources(const std::filesystem::path& input_dir,
                                                const std::string& default_animation);

SequenceBuildResult build_frame_sequence(const std::vector<FrameSource>& sources,
                                         const std::filesystem::path& outdir,
                                         const SequenceParams& params,
                                         const std::map<std::string, int>& fps_overrides,
                                         const std::map<std::string, bool>& loop_overrides);

} // namespace forge
