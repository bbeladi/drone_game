#include "SpatialGrid.h"

void SpatialGrid::configure(float worldW, float worldH, float cellSize) {
    cellSize_ = cellSize;
    invCell_ = 1.0f / cellSize;
    cols_ = static_cast<int>(std::ceil(worldW / cellSize));
    rows_ = static_cast<int>(std::ceil(worldH / cellSize));
    if (cols_ < 1) cols_ = 1;
    if (rows_ < 1) rows_ = 1;
    cellStart_.assign(static_cast<size_t>(cols_) * rows_ + 1, 0);
}

void SpatialGrid::build(const Vector2* positions, int count) {
    positions_ = positions;
    const int cells = cols_ * rows_;
    cellOf_.resize(count);
    items_.resize(count);
    std::fill(cellStart_.begin(), cellStart_.end(), 0);

    // 1) count per cell (stored shifted by one for the prefix sum)
    for (int i = 0; i < count; ++i) {
        const int c = cellY(positions[i].y) * cols_ + cellX(positions[i].x);
        cellOf_[i] = c;
        ++cellStart_[c + 1];
    }
    // 2) exclusive prefix sum -> start offset of each cell
    for (int c = 0; c < cells; ++c) cellStart_[c + 1] += cellStart_[c];

    // 3) scatter in ascending index order (stable)
    //    cellStart_[c] is used as a write cursor here and restored in step 4.
    for (int i = 0; i < count; ++i) {
        items_[cellStart_[cellOf_[i]]++] = i;
    }
    // 4) restore starts (each was advanced by its count -> now equals next start)
    for (int c = cells; c > 0; --c) cellStart_[c] = cellStart_[c - 1];
    cellStart_[0] = 0;
}
