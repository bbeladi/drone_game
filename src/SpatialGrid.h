#ifndef SPATIAL_GRID_H
#define SPATIAL_GRID_H

#include <cmath>
#include <vector>
#include "utils.h"

// Uniform grid over a fixed world rectangle, stored as flat arrays.
// build() is a counting sort, so entries in each cell are in ascending index
// order (stable and deterministic). Queries allocate nothing and are safe to
// call concurrently from many threads once build() has returned.
class SpatialGrid {
public:
    void configure(float worldW, float worldH, float cellSize);

    // Indexes positions[0..count). Points outside the world clamp to edge cells.
    void build(const Vector2* positions, int count);

    // Calls f(index, distSquared) for every indexed point within `radius` of p.
    template <class F>
    void forEachInRadius(const Vector2& p, float radius, F&& f) const {
        const int cx0 = cellX(p.x - radius), cx1 = cellX(p.x + radius);
        const int cy0 = cellY(p.y - radius), cy1 = cellY(p.y + radius);
        const float r2 = radius * radius;
        for (int cy = cy0; cy <= cy1; ++cy) {
            for (int cx = cx0; cx <= cx1; ++cx) {
                const int c = cy * cols_ + cx;
                for (int k = cellStart_[c], end = cellStart_[c + 1]; k < end; ++k) {
                    const int j = items_[k];
                    const float d2 = Vector2::distanceSquared(p, positions_[j]);
                    if (d2 <= r2) f(j, d2);
                }
            }
        }
    }

    float cellSize() const { return cellSize_; }
    int cols() const { return cols_; }
    int rows() const { return rows_; }

private:
    int cellX(float x) const { return clampCell(static_cast<int>(std::floor(x * invCell_)), cols_); }
    int cellY(float y) const { return clampCell(static_cast<int>(std::floor(y * invCell_)), rows_); }
    static int clampCell(int c, int n) { return c < 0 ? 0 : (c >= n ? n - 1 : c); }

    float cellSize_ = 32.0f, invCell_ = 1.0f / 32.0f;
    int cols_ = 1, rows_ = 1;
    const Vector2* positions_ = nullptr;
    std::vector<int> cellStart_;   // size cols*rows + 1 (prefix sums)
    std::vector<int> items_;       // point indices sorted by cell
    std::vector<int> cellOf_;      // scratch: cell of each point
};

#endif
