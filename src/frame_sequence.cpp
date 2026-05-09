#include "frame_sequence.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "png_io.h"
#include "trim.h"

namespace fs = std::filesystem;

namespace forge {

namespace {

struct LoadedFrame {
    FrameSource source;
    Image image;
    BBox content_bbox;
};

std::string lower_copy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return s;
}

bool is_png(const fs::path& p) {
    return lower_copy(p.extension().string()) == ".png";
}

std::vector<fs::path> sorted_pngs_in(const fs::path& dir) {
    std::vector<fs::path> out;
    if (!fs::exists(dir) || !fs::is_directory(dir)) return out;
    for (const auto& entry : fs::directory_iterator(dir)) {
        if (entry.is_regular_file() && is_png(entry.path())) {
            out.push_back(entry.path());
        }
    }
    std::sort(out.begin(), out.end(), [](const fs::path& a, const fs::path& b) {
        return lower_copy(a.filename().string()) < lower_copy(b.filename().string());
    });
    return out;
}

BBox alpha_bbox(const Image& image, std::uint8_t threshold) {
    BBox bbox{image.w, image.h, 0, 0};
    bool found = false;
    for (int y = 0; y < image.h; ++y) {
        for (int x = 0; x < image.w; ++x) {
            if (image.alpha_at(x, y) <= threshold) continue;
            found = true;
            bbox.x = std::min(bbox.x, x);
            bbox.y = std::min(bbox.y, y);
            bbox.w = std::max(bbox.w, x + 1);
            bbox.h = std::max(bbox.h, y + 1);
        }
    }
    if (!found) return BBox{0, 0, image.w, image.h};
    bbox.w -= bbox.x;
    bbox.h -= bbox.y;
    return bbox;
}

int default_fps_for(const std::string& name) {
    if (name == "idle") return 4;
    if (name == "attack") return 12;
    return 8;
}

bool default_loop_for(const std::string& name) {
    return name != "attack";
}

std::string pad2(int n) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d", n);
    return buf;
}

std::string safe_name(std::string name) {
    for (char& c : name) {
        const bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-';
        if (!ok) c = '_';
    }
    return name.empty() ? "anim" : name;
}

void blit(Image& dst, const Image& src, int ox, int oy) {
    for (int y = 0; y < src.h; ++y) {
        if (oy + y < 0 || oy + y >= dst.h) continue;
        for (int x = 0; x < src.w; ++x) {
            if (ox + x < 0 || ox + x >= dst.w) continue;
            const std::size_t si = (static_cast<std::size_t>(y) * src.w + x) * 4;
            const std::size_t di = (static_cast<std::size_t>(oy + y) * dst.w + (ox + x)) * 4;
            dst.px[di + 0] = src.px[si + 0];
            dst.px[di + 1] = src.px[si + 1];
            dst.px[di + 2] = src.px[si + 2];
            dst.px[di + 3] = src.px[si + 3];
        }
    }
}

void write_preview_sheet(const fs::path& path,
                         const std::vector<ManifestEntry>& entries,
                         const fs::path& outdir,
                         int canvas_w,
                         int canvas_h) {
    if (entries.empty()) return;
    int max_col = 0;
    int max_row = 0;
    for (const auto& e : entries) {
        max_col = std::max(max_col, e.col);
        max_row = std::max(max_row, e.row);
    }
    Image sheet;
    sheet.w = (max_col + 1) * canvas_w;
    sheet.h = (max_row + 1) * canvas_h;
    sheet.px.assign(static_cast<std::size_t>(sheet.w) * sheet.h * 4, 0);

    for (const auto& e : entries) {
        const Image frame = load_png((outdir / e.filename).string());
        blit(sheet, frame, e.col * canvas_w, e.row * canvas_h);
    }
    save_png(path.string(), sheet);
}

} // namespace

std::vector<FrameSource> discover_frame_sources(const fs::path& input_dir,
                                                const std::string& default_animation) {
    if (!fs::exists(input_dir) || !fs::is_directory(input_dir)) {
        throw std::runtime_error("input directory does not exist: " + input_dir.string());
    }

    std::vector<FrameSource> sources;
    std::vector<fs::path> anim_dirs;
    for (const auto& entry : fs::directory_iterator(input_dir)) {
        if (entry.is_directory() && !sorted_pngs_in(entry.path()).empty()) {
            anim_dirs.push_back(entry.path());
        }
    }
    std::sort(anim_dirs.begin(), anim_dirs.end(), [](const fs::path& a, const fs::path& b) {
        return lower_copy(a.filename().string()) < lower_copy(b.filename().string());
    });

    if (!anim_dirs.empty()) {
        for (const auto& dir : anim_dirs) {
            const std::string anim = dir.filename().string();
            const auto pngs = sorted_pngs_in(dir);
            for (int i = 0; i < static_cast<int>(pngs.size()); ++i) {
                sources.push_back(FrameSource{anim, pngs[i], i});
            }
        }
        return sources;
    }

    const auto pngs = sorted_pngs_in(input_dir);
    for (int i = 0; i < static_cast<int>(pngs.size()); ++i) {
        sources.push_back(FrameSource{default_animation, pngs[i], i});
    }
    return sources;
}

SequenceBuildResult build_frame_sequence(const std::vector<FrameSource>& sources,
                                         const fs::path& outdir,
                                         const SequenceParams& params,
                                         const std::map<std::string, int>& fps_overrides,
                                         const std::map<std::string, bool>& loop_overrides) {
    if (sources.empty()) {
        throw std::runtime_error("no input frames found");
    }

    std::vector<LoadedFrame> loaded;
    loaded.reserve(sources.size());
    int canvas_w = 0;
    int canvas_h = 0;

    for (const auto& src : sources) {
        LoadedFrame lf;
        lf.source = src;
        lf.image = load_png(src.path.string());
        lf.content_bbox = params.trim_transparent ? alpha_bbox(lf.image, params.alpha_threshold)
                                                  : BBox{0, 0, lf.image.w, lf.image.h};
        canvas_w = std::max(canvas_w, lf.content_bbox.w);
        canvas_h = std::max(canvas_h, lf.content_bbox.h);
        loaded.push_back(std::move(lf));
    }

    if (canvas_w <= 0 || canvas_h <= 0) {
        throw std::runtime_error("cannot build animation from empty frames");
    }

    fs::create_directories(outdir / "frames");

    std::map<std::string, int> row_by_anim;
    std::vector<RowAnim> animations;
    std::vector<ManifestEntry> entries;
    entries.reserve(loaded.size());

    for (const auto& lf : loaded) {
        auto [it, inserted] = row_by_anim.emplace(lf.source.animation, static_cast<int>(row_by_anim.size()));
        if (inserted) {
            RowAnim a;
            a.row = it->second;
            a.name = lf.source.animation;
            a.fps = default_fps_for(a.name);
            a.loop = default_loop_for(a.name);
            if (const auto fps = fps_overrides.find(a.name); fps != fps_overrides.end()) {
                a.fps = fps->second;
            }
            if (const auto loop = loop_overrides.find(a.name); loop != loop_overrides.end()) {
                a.loop = loop->second;
            }
            animations.push_back(std::move(a));
        }

        const int row = it->second;
        const Image cropped = params.trim_transparent ? crop(lf.image, lf.content_bbox) : lf.image;
        const Image padded = pad_bottom_center(cropped, canvas_w, canvas_h);
        const std::string fname = "frames/" + safe_name(lf.source.animation) + "_" + pad2(lf.source.index) + ".png";
        save_png((outdir / fname).string(), padded);

        ManifestEntry e;
        e.filename = fname;
        e.row = row;
        e.col = lf.source.index;
        e.bbox = lf.content_bbox;
        e.source_path = lf.source.path.string();
        e.animation = lf.source.animation;
        entries.push_back(std::move(e));
    }

    SequenceBuildResult result;
    result.canvas_w = canvas_w;
    result.canvas_h = canvas_h;
    result.entries = std::move(entries);
    result.animations = std::move(animations);

    if (params.write_preview_sheet) {
        result.preview_file = "preview_sheet.png";
        write_preview_sheet(outdir / result.preview_file,
                            result.entries,
                            outdir,
                            result.canvas_w,
                            result.canvas_h);
    }
    return result;
}

} // namespace forge
