#pragma once
#include <string>
#include <unordered_map>
#include <vector>

namespace forge {

struct RowAnim {
    int row = 0;
    std::string name;
    int fps = 8;
    bool loop = true;
};

// Build the per-row animation map for `row_count` rows.
//   row_map_arg: e.g. "idle=0,walk=1,attack=2"; empty = use defaults
//   fps_arg:     e.g. "walk=10,attack=12";       empty = use defaults
std::vector<RowAnim> classify_animations(int row_count,
                                         const std::string& row_map_arg,
                                         const std::string& fps_arg);

} // namespace forge
