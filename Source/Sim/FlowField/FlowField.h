#pragma once

// Integration + direction field toward a single target cell.
// Pure CPU, standard library only.

#include <cstdint>
#include <limits>
#include <vector>

#include "Sim/FlowField/NavGrid.h"
#include "Sim/FlowField/Vec2.h"

namespace Sim
{

class FlowField
{
public:
    static constexpr float Unreachable = std::numeric_limits<float>::infinity();

    // Full recompute. 8-neighbour uniform-cost search (Dijkstra) from the target:
    // straight step cost 1, diagonal sqrt(2); no corner cutting (a diagonal step
    // is allowed only if both adjacent orthogonal cells are walkable).
    // A blocked or out-of-bounds target makes everything unreachable.
    void Compute(const NavGrid& grid, Cell target);

    // Distance to target in cells; +infinity if unreachable/blocked/out of bounds.
    float Integration(Cell c) const;
    bool  IsReachable(Cell c) const { return Integration(c) != Unreachable; }

    // Unit vector toward the lowest-cost allowed neighbour; zero at the target
    // and at unreachable cells.
    Vec2 Direction(Cell c) const;

    // Smooth direction: bilinear blend of the 2x2 cell directions around worldPos
    // (unreachable cells and diagonal cells hidden behind a blocked corner are
    // ignored; the target cell contributes the direction toward its center),
    // renormalized. Zero if the agent's own cell is unreachable or no data.
    Vec2 SampleDirection(const NavGrid& grid, Vec2 worldPos) const;

    Cell  Target() const { return m_Target; }
    float MaxFiniteIntegration() const { return m_MaxFinite; }

    int      Width() const { return m_Width; }
    int      Height() const { return m_Height; }
    bool     IsValid() const { return m_Width > 0; }       // Compute() has run
    bool     TargetReachable() const { return m_TargetOk; } // target was walkable
    uint64_t GridVersion() const { return m_GridVersion; } // NavGrid::Version() at Compute()

    // Row-major raw data (index = y * Width + x), for heat-map / arrow rendering.
    const std::vector<float>& IntegrationData() const { return m_Integration; }
    const std::vector<Vec2>&  DirectionData() const { return m_Direction; }

private:
    bool InField(Cell c) const { return c.x >= 0 && c.y >= 0 && c.x < m_Width && c.y < m_Height; }

    struct HeapNode
    {
        float Cost;
        int   Index;
    };

    int                m_Width  = 0;
    int                m_Height = 0;
    Cell               m_Target;
    bool               m_TargetOk    = false;
    float              m_MaxFinite   = 0.0f;
    uint64_t           m_GridVersion = 0;
    std::vector<float> m_Integration;
    std::vector<Vec2>  m_Direction;
    std::vector<HeapNode> m_Heap; // reused across Compute() calls
};

} // namespace Sim
