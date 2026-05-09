#include "anim_classifier.h"

#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace forge {

namespace {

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

std::unordered_map<std::string, std::string> parse_kv(const std::string& s) {
    std::unordered_map<std::string, std::string> out;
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

struct DefaultAnim { const char* name; int fps; bool loop; };
constexpr DefaultAnim kDefaults[] = {
    {"idle",   4,  true},
    {"walk",   8,  true},
    {"attack", 12, false},
};

} // namespace

std::vector<RowAnim> classify_animations(int row_count,
                                         const std::string& row_map_arg,
                                         const std::string& fps_arg) {
    std::vector<RowAnim> out(row_count);
    for (int i = 0; i < row_count; ++i) {
        out[i].row = i;
        if (i < 3) {
            out[i].name = kDefaults[i].name;
            out[i].fps  = kDefaults[i].fps;
            out[i].loop = kDefaults[i].loop;
        } else {
            out[i].name = "anim_" + std::to_string(i);
            out[i].fps  = 8;
            out[i].loop = true;
        }
    }

    // Apply --row-map override (name=row_index): assigns name to that row.
    for (const auto& [name, val] : parse_kv(row_map_arg)) {
        const int row = std::stoi(val);
        if (row < 0 || row >= row_count) continue; // silently ignore out-of-range
        out[row].name = name;
        // Pick reasonable defaults when the user reassigns a known animation name.
        if      (name == "idle")   { out[row].fps = 4;  out[row].loop = true;  }
        else if (name == "walk")   { out[row].fps = 8;  out[row].loop = true;  }
        else if (name == "attack") { out[row].fps = 12; out[row].loop = false; }
    }

    // Apply --fps override (name=fps): looks up rows by current name.
    for (const auto& [name, val] : parse_kv(fps_arg)) {
        const int fps = std::stoi(val);
        for (auto& a : out) if (a.name == name) a.fps = fps;
    }

    return out;
}

}
