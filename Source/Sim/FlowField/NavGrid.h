#pragma once

// Obstacle grid for the flow-field simulation. Cell (x, y) covers world
// X in [origin.x + x*cellSize, +cellSize) and world Z in
// [origin.y + y*cellSize, +cellSize). Pure CPU, standard library only.

#include <cstdint>
#include <vector>

#include "Sim/FlowField/Vec2.h"

namespace Sim
{

struct Cell
{
    int x = 0;
    int y = 0;

    constexpr bool operator==(const Cell&) const = default;
};

class NavGrid
{
public:
    // origin = world position (X, Z) of cell (0,0)'s min corner.
    // Width/height are clamped to >= 1; a non-positive cellSize becomes 1.
    NavGrid(int width, int height, float cellSize, Vec2 origin);

    int   Width() const { return m_Width; }
    int   Height() const { return m_Height; }
    float CellSize() const { return m_CellSize; }
    Vec2  Origin() const { return m_Origin; }
    int   CellCount() const { return m_Width * m_Height; }

    bool InBounds(Cell c) const { return c.x >= 0 && c.y >= 0 && c.x < m_Width && c.y < m_Height; }
    int  Index(Cell c) const { return c.y * m_Width + c.x; } // caller guarantees InBounds
    Cell CellAt(int index) const { return {index % m_Width, index / m_Width}; }

    // Out of bounds counts as blocked.
    bool IsBlocked(Cell c) const { return !InBounds(c) || m_Blocked[static_cast<size_t>(Index(c))] != 0; }
    bool IsWalkable(Cell c) const { return !IsBlocked(c); }

    // Out-of-bounds cells are ignored. Version() increments only if the value changes.
    void SetBlocked(Cell c, bool blocked);
    // Makes every cell walkable. Always increments Version().
    void Clear();

    Cell WorldToCell(Vec2 p) const; // floor; may be out of bounds
    Vec2 CellCenter(Cell c) const;
    Vec2 WorldMin() const { return m_Origin; }
    Vec2 WorldMax() const { return m_Origin + Vec2{m_Width * m_CellSize, m_Height * m_CellSize}; }

    // Increments on every change; lets the scene know when to recompute the field.
    uint64_t Version() const { return m_Version; }

    // Row-major (index = y * Width + x), 1 = blocked. For rendering obstacles.
    const std::vector<uint8_t>& BlockedData() const { return m_Blocked; }

private:
    int                  m_Width    = 1;
    int                  m_Height   = 1;
    float                m_CellSize = 1.0f;
    Vec2                 m_Origin;
    std::vector<uint8_t> m_Blocked;
    uint64_t             m_Version = 0;
};

} // namespace Sim
