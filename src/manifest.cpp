#include "manifest.h"

#include <fstream>
#include <stdexcept>

#include "json.hpp"

namespace forge {

BBox row_envelope(const std::vector<ManifestEntry>& entries, int target_row) {
    BBox env{0, 0, 0, 0};
    bool init = false;
    auto absorb = [&](const BBox& b) {
        if (!init) { env = b; init = true; return; }
        const int x = std::min(env.x, b.x);
        const int y = std::min(env.y, b.y);
        const int r = std::max(env.right(),  b.right());
        const int bt= std::max(env.bottom(), b.bottom());
        env = BBox{x, y, r - x, bt - y};
    };
    for (const auto& e : entries) {
        if (e.row == target_row) absorb(e.bbox);
    }
    if (!init) {
        for (const auto& e : entries) absorb(e.bbox);
    }
    return env;
}

void write_manifest(const std::string& path,
                    const std::string& sheet_path,
                    int sheet_w,
                    int sheet_h,
                    int canvas_w,
                    int canvas_h,
                    const std::vector<ManifestEntry>& entries,
                    const std::vector<RowAnim>& row_anims) {
    nlohmann::ordered_json j;
    j["schema"] = "spritemotion.manifest.v1";
    j["sheet"] = {
        {"path", sheet_path},
        {"width", sheet_w},
        {"height", sheet_h},
    };
    j["canvas"] = {
        {"width", canvas_w},
        {"height", canvas_h},
    };

    auto frames_array = nlohmann::ordered_json::array();
    for (const auto& e : entries) {
        nlohmann::ordered_json f;
        f["file"] = e.filename;
        if (!e.source_path.empty()) f["source"] = e.source_path;
        if (!e.animation.empty()) f["animation"] = e.animation;
        f["row"]  = e.row;
        f["col"]  = e.col;
        f["bbox"] = {
            {"x", e.bbox.x},
            {"y", e.bbox.y},
            {"w", e.bbox.w},
            {"h", e.bbox.h},
        };
        frames_array.push_back(std::move(f));
    }
    j["frames"] = std::move(frames_array);

    auto anims = nlohmann::ordered_json::array();
    for (const auto& a : row_anims) {
        nlohmann::ordered_json item;
        item["row"]  = a.row;
        item["name"] = a.name;
        item["fps"]  = a.fps;
        item["loop"] = a.loop;
        anims.push_back(std::move(item));
    }
    j["animations"] = std::move(anims);

    std::ofstream ofs(path);
    if (!ofs) throw std::runtime_error("cannot open manifest for write: " + path);
    ofs << j.dump(2) << '\n';
}

} // namespace forge
