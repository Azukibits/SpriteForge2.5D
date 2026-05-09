#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "anim_classifier.h"
#include "frame_detector.h"
#include "frame_sequence.h"
#include "manifest.h"
#include "native_gui.h"
#include "png_io.h"
#include "trim.h"
#include "video_encoder.h"

namespace fs = std::filesystem;

namespace {

struct Args {
    std::string input;
    std::string frames_dir;
    std::string anim_name = "idle";
    std::string outdir = "out";
    forge::DetectorParams det;
    std::string row_map;
    std::string fps_map;
    std::string loop_map;
    bool trim_frames = true;
    bool preview = true;
    bool write_video = false;
    bool gui = false;
    bool selftest = false;
    std::string write_test_sheet;
};

[[noreturn]] void usage_and_exit(int code) {
    std::cerr <<
        "spritemotion                  open native folder picker, encode video, then open it\n"
        "spritemotion --gui            same as above\n"
        "\n"
        "spritemotion --frames-dir <dir> [-o <outdir=out>] [--anim idle]\n"
        "      [--fps idle=6,walk=10] [--loop idle=1,attack=0]\n"
        "      [--threshold N=16] [--no-trim] [--no-preview] [--video]\n"
        "\n"
        "legacy sheet mode:\n"
        "spritemotion <input.png> [-o <outdir=out>]\n"
        "      [--threshold N=16] [--min-pixels N=8] [--merge-gap N=2]\n"
        "      [--row-map idle=0,walk=1,attack=2]\n"
        "      [--fps walk=8,attack=12]\n"
        "      [--selftest]\n"
        "      [--write-test-sheet <path.png>]   write a built-in synthetic sheet for testing\n";
    std::exit(code);
}

Args parse_args(int argc, char** argv) {
    Args a;
    if (argc == 1) {
        a.gui = true;
        return a;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string s = argv[i];
        auto need_val = [&](const char* flag) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << flag << " requires a value\n";
                usage_and_exit(2);
            }
            return std::string(argv[++i]);
        };
        if (s == "-h" || s == "--help") usage_and_exit(0);
        else if (s == "-o")             a.outdir = need_val("-o");
        else if (s == "--frames-dir")   a.frames_dir = need_val("--frames-dir");
        else if (s == "--anim")         a.anim_name = need_val("--anim");
        else if (s == "--threshold")    a.det.alpha_threshold = static_cast<std::uint8_t>(std::stoi(need_val("--threshold")));
        else if (s == "--min-pixels")   a.det.min_pixels      = std::stoi(need_val("--min-pixels"));
        else if (s == "--merge-gap")    a.det.merge_gap       = std::stoi(need_val("--merge-gap"));
        else if (s == "--row-map")      a.row_map             = need_val("--row-map");
        else if (s == "--fps")          a.fps_map             = need_val("--fps");
        else if (s == "--loop")         a.loop_map            = need_val("--loop");
        else if (s == "--no-trim")      a.trim_frames         = false;
        else if (s == "--no-preview")   a.preview             = false;
        else if (s == "--video")        a.write_video         = true;
        else if (s == "--gui")          a.gui                 = true;
        else if (s == "--selftest")     a.selftest            = true;
        else if (s == "--write-test-sheet") a.write_test_sheet = need_val("--write-test-sheet");
        else if (!s.empty() && s[0] == '-') {
            std::cerr << "unknown flag: " << s << "\n";
            usage_and_exit(2);
        }
        else if (a.input.empty())       a.input = s;
        else { std::cerr << "unexpected positional: " << s << "\n"; usage_and_exit(2); }
    }
    if (!a.gui && !a.selftest && a.write_test_sheet.empty() && a.input.empty() && a.frames_dir.empty()) usage_and_exit(2);
    return a;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) { out.push_back(cur); cur.clear(); }
        else cur.push_back(c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::map<std::string, std::string> parse_kv_arg(const std::string& s) {
    std::map<std::string, std::string> out;
    if (s.empty()) return out;
    for (const auto& tok : split(s, ',')) {
        const auto eq = tok.find('=');
        if (eq == std::string::npos) {
            throw std::runtime_error("expected key=value, got: " + tok);
        }
        out[tok.substr(0, eq)] = tok.substr(eq + 1);
    }
    return out;
}

std::map<std::string, int> parse_fps_arg(const std::string& s) {
    std::map<std::string, int> out;
    for (const auto& [name, value] : parse_kv_arg(s)) {
        const int fps = std::stoi(value);
        if (fps <= 0) throw std::runtime_error("fps must be > 0 for animation: " + name);
        out[name] = fps;
    }
    return out;
}

std::map<std::string, bool> parse_loop_arg(const std::string& s) {
    std::map<std::string, bool> out;
    for (const auto& [name, value] : parse_kv_arg(s)) {
        out[name] = (value == "1" || value == "true" || value == "yes" || value == "y");
    }
    return out;
}

// Build a synthetic 96x80 RGBA sheet with 12 frames in 3 rows
// (4 frames per row): row 0 = idle (red, small), row 1 = walk (green),
// row 2 = attack (blue, wider). Used by --selftest and --write-test-sheet.
forge::Image make_selftest_sheet() {
    constexpr int W = 96, H = 80;
    std::vector<std::uint8_t> rgba(static_cast<std::size_t>(W) * H * 4, 0);
    auto fill = [&](int x0, int y0, int w, int h, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        for (int y = y0; y < y0 + h; ++y)
            for (int x = x0; x < x0 + w; ++x) {
                const std::size_t i = (static_cast<std::size_t>(y) * W + x) * 4;
                rgba[i+0] = r; rgba[i+1] = g; rgba[i+2] = b; rgba[i+3] = 255;
            }
    };
    // row 0: idle, 8x10 red, 4 frames
    for (int c = 0; c < 4; ++c) fill(4 + c * 22,  4, 8, 10, 200, 50, 50);
    // row 1: walk, 10x14 green, 4 frames
    for (int c = 0; c < 4; ++c) fill(4 + c * 22, 30, 10, 14, 50, 200, 50);
    // row 2: attack, 14x14 blue, 4 frames
    for (int c = 0; c < 4; ++c) fill(4 + c * 22, 58, 14, 14, 50, 80, 220);
    return forge::image_from_rgba(rgba.data(), W, H);
}

int run_selftest() {
    auto sheet = make_selftest_sheet();
    auto frames = forge::detect_frames(sheet);
    const int rows  = forge::row_count(frames);
    const int total = static_cast<int>(frames.size());
    std::cout << "[selftest] frames=" << total << " rows=" << rows << "\n";
    if (total != 12 || rows != 3) {
        std::cerr << "[selftest] FAIL: expected 12 frames / 3 rows\n";
        return 1;
    }
    int row0_count = 0;
    int last_x = -1;
    for (const auto& f : frames) {
        if (f.row == 0) {
            ++row0_count;
            if (f.bbox.x <= last_x) {
                std::cerr << "[selftest] FAIL: row 0 not sorted by x\n";
                return 1;
            }
            last_x = f.bbox.x;
        }
    }
    if (row0_count != 4) {
        std::cerr << "[selftest] FAIL: row 0 expected 4 frames, got " << row0_count << "\n";
        return 1;
    }
    std::cout << "[selftest] OK\n";
    return 0;
}

std::string pad2(int n) {
    char buf[8];
    std::snprintf(buf, sizeof(buf), "%02d", n);
    return buf;
}

int run_pipeline(const Args& a) {
    using namespace forge;
    const Image sheet = load_png(a.input);
    std::cout << "loaded " << a.input << " (" << sheet.w << "x" << sheet.h << ")\n";

    const auto frames = detect_frames(sheet, a.det);
    const int rows = row_count(frames);
    std::cout << "detected " << frames.size() << " frames across " << rows << " row(s)\n";
    if (frames.empty()) {
        std::cerr << "ERROR: no frames detected. Try --threshold lower or --min-pixels lower.\n";
        return 1;
    }

    fs::create_directories(fs::path(a.outdir) / "frames");

    // Global canvas = max(w, h) over every detected frame. All saved frames
    // share this canvas so a single fixed-size QuadMesh in Godot can host
    // any frame without distortion.
    int canvas_w = 0;
    int canvas_h = 0;
    for (const auto& f : frames) {
        if (f.bbox.w > canvas_w) canvas_w = f.bbox.w;
        if (f.bbox.h > canvas_h) canvas_h = f.bbox.h;
    }

    std::vector<ManifestEntry> entries;
    entries.reserve(frames.size());
    for (const auto& f : frames) {
        const Image cropped = crop(sheet, f.bbox);
        const Image padded  = pad_bottom_center(cropped, canvas_w, canvas_h);
        const std::string fname = "frames/frame_r" + pad2(f.row) + "_c" + pad2(f.col) + ".png";
        save_png((fs::path(a.outdir) / fname).string(), padded);
        ManifestEntry e;
        e.filename = fname;
        e.row  = f.row;
        e.col  = f.col;
        e.bbox = f.bbox;
        entries.push_back(std::move(e));
    }

    const auto row_anims = classify_animations(rows, a.row_map, a.fps_map);

    const auto manifest_path = (fs::path(a.outdir) / "manifest.json").string();
    write_manifest(manifest_path, a.input, sheet.w, sheet.h, canvas_w, canvas_h, entries, row_anims);
    std::cout << "wrote " << manifest_path << "\n";
    for (const auto& ra : row_anims) {
        std::cout << "  row " << ra.row << " -> " << ra.name
                  << " (fps=" << ra.fps << " loop=" << (ra.loop ? "y" : "n") << ")\n";
    }
    return 0;
}

int run_frame_sequence_pipeline(const Args& a) {
    using namespace forge;
    const auto sources = discover_frame_sources(a.frames_dir, a.anim_name);
    std::cout << "loaded frame directory " << a.frames_dir
              << " (" << sources.size() << " png frame(s))\n";

    SequenceParams params;
    params.alpha_threshold = a.det.alpha_threshold;
    params.trim_transparent = a.trim_frames;
    params.write_preview_sheet = a.preview;

    const auto result = build_frame_sequence(sources,
                                             a.outdir,
                                             params,
                                             parse_fps_arg(a.fps_map),
                                             parse_loop_arg(a.loop_map));
    const auto manifest_path = (fs::path(a.outdir) / "manifest.json").string();
    write_manifest(manifest_path,
                   a.frames_dir,
                   0,
                   0,
                   result.canvas_w,
                   result.canvas_h,
                   result.entries,
                   result.animations);

    std::cout << "wrote " << manifest_path << "\n";
    std::cout << "canvas " << result.canvas_w << "x" << result.canvas_h << "\n";
    if (!result.preview_file.empty()) {
        std::cout << "wrote " << (fs::path(a.outdir) / result.preview_file).string() << "\n";
    }
    if (a.write_video) {
        VideoEncodeOptions video_options;
        video_options.fps = result.animations.empty() ? 8 : result.animations.front().fps;
        video_options.first_row = result.animations.empty() ? 0 : result.animations.front().row;
        const fs::path video_path = fs::path(a.outdir) / "animation.mp4";
        encode_video_mp4(a.outdir, result.entries, video_path, video_options);
        std::cout << "wrote " << video_path.string() << "\n";
    }
    for (const auto& anim : result.animations) {
        int count = 0;
        for (const auto& e : result.entries) {
            if (e.row == anim.row) ++count;
        }
        std::cout << "  " << anim.name << ": " << count << " frame(s), fps="
                  << anim.fps << ", loop=" << (anim.loop ? "y" : "n") << "\n";
    }
    return 0;
}

int run_native_gui_pipeline(const Args& a) {
    fs::path input_dir;
    if (!forge::pick_folder(input_dir)) {
        std::cout << "cancelled\n";
        return 0;
    }

    Args run = a;
    run.frames_dir = input_dir.string();
    if (run.outdir == "out") {
        run.outdir = (fs::current_path() / "out").string();
    }

    using namespace forge;
    const auto sources = discover_frame_sources(run.frames_dir, run.anim_name);
    std::cout << "loaded frame directory " << run.frames_dir
              << " (" << sources.size() << " image frame(s))\n";

    SequenceParams params;
    params.alpha_threshold = run.det.alpha_threshold;
    params.trim_transparent = run.trim_frames;
    params.write_preview_sheet = run.preview;

    const auto result = build_frame_sequence(sources,
                                             run.outdir,
                                             params,
                                             parse_fps_arg(run.fps_map),
                                             parse_loop_arg(run.loop_map));
    const auto manifest_path = (fs::path(run.outdir) / "manifest.json").string();
    write_manifest(manifest_path,
                   run.frames_dir,
                   0,
                   0,
                   result.canvas_w,
                   result.canvas_h,
                   result.entries,
                   result.animations);

    const fs::path video_path = fs::path(run.outdir) / "animation.mp4";
    VideoEncodeOptions video_options;
    video_options.fps = result.animations.empty() ? 8 : result.animations.front().fps;
    video_options.first_row = result.animations.empty() ? 0 : result.animations.front().row;
    encode_video_mp4(run.outdir, result.entries, video_path, video_options);

    std::cout << "wrote " << manifest_path << "\n";
    std::cout << "wrote " << video_path.string() << "\n";
    std::cout << "opening video\n";
    open_file_with_default_app(video_path);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        const Args a = parse_args(argc, argv);
        if (a.gui) return run_native_gui_pipeline(a);
        if (a.selftest) return run_selftest();
        if (!a.write_test_sheet.empty()) {
            const auto sheet = make_selftest_sheet();
            forge::save_png(a.write_test_sheet, sheet);
            std::cout << "wrote synthetic test sheet to " << a.write_test_sheet
                      << " (" << sheet.w << "x" << sheet.h << ")\n";
            return 0;
        }
        if (!a.frames_dir.empty()) return run_frame_sequence_pipeline(a);
        return run_pipeline(a);
    } catch (const std::exception& ex) {
        std::cerr << "ERROR: " << ex.what() << "\n";
        return 1;
    }
}
