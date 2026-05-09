#include "frame_detector.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace forge {

namespace {

// Union-find with path compression + union-by-rank.
struct DSU {
    std::vector<int> parent;
    std::vector<int> rank_;

    explicit DSU(int n) : parent(n), rank_(n, 0) {
        for (int i = 0; i < n; ++i) parent[i] = i;
    }
    int find(int x) {
        while (parent[x] != x) {
            parent[x] = parent[parent[x]];
            x = parent[x];
        }
        return x;
    }
    void unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return;
        if (rank_[a] < rank_[b]) std::swap(a, b);
        parent[b] = a;
        if (rank_[a] == rank_[b]) ++rank_[a];
    }
};

// 4-connected component labelling on an alpha mask.
// Returns per-pixel labels (0 = background) and number of labels.
std::vector<int> label_cc(const Image& sheet, std::uint8_t threshold, int& out_label_count) {
    const int W = sheet.w;
    const int H = sheet.h;
    std::vector<int> labels(static_cast<std::size_t>(W) * H, 0);

    DSU dsu(1); // index 0 reserved for background
    int next_label = 1;

    auto opaque = [&](int x, int y) {
        return sheet.alpha_at(x, y) > threshold;
    };

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            if (!opaque(x, y)) continue;
            const int up    = (y > 0) ? labels[(y - 1) * W + x] : 0;
            const int left  = (x > 0) ? labels[y * W + (x - 1)] : 0;
            int lbl;
            if (up == 0 && left == 0) {
                lbl = next_label++;
                dsu.parent.push_back(lbl);
                dsu.rank_.push_back(0);
            } else if (up == 0) {
                lbl = left;
            } else if (left == 0) {
                lbl = up;
            } else {
                lbl = std::min(up, left);
                dsu.unite(up, left);
            }
            labels[y * W + x] = lbl;
        }
    }

    std::vector<int> remap(next_label, 0);
    int dense = 0;
    for (int i = 1; i < next_label; ++i) {
        const int root = dsu.find(i);
        if (remap[root] == 0) remap[root] = ++dense;
    }
    for (int& l : labels) {
        if (l != 0) l = remap[dsu.find(l)];
    }
    out_label_count = dense;
    return labels;
}

struct Component {
    BBox bbox;
    int  pixel_count = 0;
};

std::vector<Component> components_from_labels(const std::vector<int>& labels,
                                              int W, int H, int label_count) {
    std::vector<Component> out(label_count);
    for (auto& c : out) {
        c.bbox.x = W;
        c.bbox.y = H;
        c.bbox.w = 0;
        c.bbox.h = 0;
    }
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const int l = labels[y * W + x];
            if (l == 0) continue;
            auto& c = out[l - 1];
            if (x < c.bbox.x) c.bbox.x = x;
            if (y < c.bbox.y) c.bbox.y = y;
            // temporarily store right/bottom in w/h
            if (x + 1 > c.bbox.w) c.bbox.w = x + 1;
            if (y + 1 > c.bbox.h) c.bbox.h = y + 1;
            ++c.pixel_count;
        }
    }
    for (auto& c : out) {
        c.bbox.w -= c.bbox.x;
        c.bbox.h -= c.bbox.y;
    }
    return out;
}

bool y_overlaps(const BBox& a, const BBox& b) {
    return !(a.bottom() <= b.y || b.bottom() <= a.y);
}

float y_overlap_ratio(const BBox& a, const BBox& b) {
    const int top    = std::max(a.y, b.y);
    const int bottom = std::min(a.bottom(), b.bottom());
    const int inter  = std::max(0, bottom - top);
    const int min_h  = std::min(a.h, b.h);
    return min_h > 0 ? static_cast<float>(inter) / static_cast<float>(min_h) : 0.0f;
}

BBox bbox_union(const BBox& a, const BBox& b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    const int x = std::min(a.x, b.x);
    const int y = std::min(a.y, b.y);
    const int r = std::max(a.right(),  b.right());
    const int bt = std::max(a.bottom(), b.bottom());
    return BBox{x, y, r - x, bt - y};
}

// Merge y-overlapping components whose horizontal gap is small (head/scarf detached from torso).
std::vector<BBox> coalesce(const std::vector<Component>& comps, int merge_gap, int min_pixels) {
    std::vector<BBox> raw;
    raw.reserve(comps.size());
    for (const auto& c : comps) {
        if (c.pixel_count >= min_pixels && !c.bbox.empty()) raw.push_back(c.bbox);
    }
    // Sort by x for greedy left-to-right fusion.
    std::sort(raw.begin(), raw.end(), [](const BBox& a, const BBox& b) {
        if (a.x != b.x) return a.x < b.x;
        return a.y < b.y;
    });

    std::vector<BBox> fused;
    std::vector<bool> consumed(raw.size(), false);

    for (std::size_t i = 0; i < raw.size(); ++i) {
        if (consumed[i]) continue;
        BBox cur = raw[i];
        bool merged_this_pass = true;
        // Iterate until no neighbour is absorbed.
        while (merged_this_pass) {
            merged_this_pass = false;
            for (std::size_t j = 0; j < raw.size(); ++j) {
                if (i == j || consumed[j]) continue;
                const BBox& other = raw[j];
                if (!y_overlaps(cur, other)) continue;
                const int gap_x = (other.x >= cur.right())
                                      ? other.x - cur.right()
                                      : (cur.x >= other.right() ? cur.x - other.right() : 0);
                if (gap_x <= merge_gap) {
                    cur = bbox_union(cur, other);
                    consumed[j] = true;
                    merged_this_pass = true;
                }
            }
        }
        consumed[i] = true;
        fused.push_back(cur);
    }
    return fused;
}

// Cluster bboxes into rows by y-band overlap. Returns per-bbox row index.
std::vector<int> row_cluster(const std::vector<BBox>& boxes, float min_ratio) {
    const int n = static_cast<int>(boxes.size());
    std::vector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        return boxes[a].y < boxes[b].y;
    });

    std::vector<int> row_of(n, -1);
    std::vector<BBox> row_band; // running y-band per row

    for (int idx : order) {
        const BBox& b = boxes[idx];
        int chosen = -1;
        for (std::size_t r = 0; r < row_band.size(); ++r) {
            if (y_overlap_ratio(b, row_band[r]) >= min_ratio) {
                chosen = static_cast<int>(r);
                break;
            }
        }
        if (chosen < 0) {
            chosen = static_cast<int>(row_band.size());
            row_band.push_back(b);
        } else {
            row_band[chosen] = bbox_union(row_band[chosen], b);
        }
        row_of[idx] = chosen;
    }
    return row_of;
}

} // namespace

std::vector<Frame> detect_frames(const Image& sheet, const DetectorParams& params) {
    if (sheet.empty()) return {};
    int label_count = 0;
    const auto labels = label_cc(sheet, params.alpha_threshold, label_count);
    if (label_count == 0) return {};

    const auto comps = components_from_labels(labels, sheet.w, sheet.h, label_count);
    auto fused = coalesce(comps, params.merge_gap, params.min_pixels);
    if (fused.empty()) return {};

    const auto row_of = row_cluster(fused, params.row_overlap_ratio);

    std::vector<Frame> frames;
    frames.reserve(fused.size());
    for (std::size_t i = 0; i < fused.size(); ++i) {
        Frame f;
        f.row = row_of[i];
        f.bbox = fused[i];
        frames.push_back(f);
    }

    // Sort by (row, x) and assign per-row col index.
    std::sort(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) {
        if (a.row != b.row) return a.row < b.row;
        return a.bbox.x < b.bbox.x;
    });
    int last_row = -1;
    int col = 0;
    for (auto& f : frames) {
        if (f.row != last_row) { col = 0; last_row = f.row; }
        f.col = col++;
    }

    std::vector<int> row_keys;
    for (const auto& f : frames) {
        if (std::find(row_keys.begin(), row_keys.end(), f.row) == row_keys.end()) {
            row_keys.push_back(f.row);
        }
    }
    // Sort row_keys by mean y of their frames.
    std::sort(row_keys.begin(), row_keys.end(), [&](int ra, int rb) {
        long long ya = 0, yb = 0; int na = 0, nb = 0;
        for (const auto& f : frames) {
            if (f.row == ra) { ya += f.bbox.y; ++na; }
            if (f.row == rb) { yb += f.bbox.y; ++nb; }
        }
        return (na ? ya / na : 0) < (nb ? yb / nb : 0);
    });
    for (auto& f : frames) {
        f.row = static_cast<int>(std::find(row_keys.begin(), row_keys.end(), f.row) - row_keys.begin());
    }
    // Resort with compacted rows + recompute cols.
    std::sort(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) {
        if (a.row != b.row) return a.row < b.row;
        return a.bbox.x < b.bbox.x;
    });
    last_row = -1; col = 0;
    for (auto& f : frames) {
        if (f.row != last_row) { col = 0; last_row = f.row; }
        f.col = col++;
    }
    return frames;
}

int row_count(const std::vector<Frame>& frames) {
    int max_r = -1;
    for (const auto& f : frames) if (f.row > max_r) max_r = f.row;
    return max_r + 1;
}

}
