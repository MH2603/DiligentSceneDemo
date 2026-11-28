#include "Sim/FlowField/FlowField.h"

#include <algorithm>
#include <cmath>

namespace Sim
{

namespace
{

constexpr float kSqrt2 = 1.41421356237f;

struct Step
{
    int   dx, dy;
    float cost;
};

// Orthogonal steps first so ties in the direction field prefer straight moves.
constexpr Step kSteps[8] = {
    {1, 0, 1.0f}, {-1, 0, 1.0f}, {0, 1, 1.0f}, {0, -1, 1.0f},
    {1, 1, kSqrt2}, {-1, 1, kSqrt2}, {1, -1, kSqrt2}, {-1, -1, kSqrt2},
};

// A move from walkable cell c by (dx, dy) is allowed if the destination is
// walkable and, for diagonals, both orthogonally adjacent cells are walkable.
// Moves are symmetric, so the same test serves the reverse search.
inline bool CanStep(const NavGrid& grid, Cell c, int dx, int dy)
{
    if (grid.IsBlocked({c.x + dx, c.y + dy}))
        return false;
    if (dx != 0 && dy != 0)
        return !grid.IsBlocked({c.x + dx, c.y}) && !grid.IsBlocked({c.x, c.y + dy});
    return true;
}

} // namespace

void FlowField::Compute(const NavGrid& grid, Cell target)
{
    m_Width       = grid.Width();
    m_Height      = grid.Height();
    m_Target      = target;
    m_GridVersion = grid.Version();
    m_MaxFinite   = 0.0f;

    const size_t count = static_cast<size_t>(grid.CellCount());
    m_Integration.assign(count, Unreachable);
    m_Direction.assign(count, Vec2{});

    m_TargetOk = !grid.IsBlocked(target);
    if (!m_TargetOk)
        return;

    // Dijkstra with a binary min-heap and lazy deletion.
    const auto greater = [](const HeapNode& a, const HeapNode& b) { return a.Cost > b.Cost; };
    m_Heap.clear();
    const int targetIdx       = grid.Index(target);
    m_Integration[targetIdx] = 0.0f;
    m_Heap.push_back({0.0f, targetIdx});

    const int w = m_Width;
    while (!m_Heap.empty())
    {
        std::pop_heap(m_Heap.begin(), m_Heap.end(), greater);
        const HeapNode node = m_Heap.back();
        m_Heap.pop_back();
        if (node.Cost > m_Integration[node.Index])
            continue; // stale entry

        const Cell c{node.Index % w, node.Index / w};
        for (const Step& s : kSteps)
        {
            if (!CanStep(grid, c, s.dx, s.dy))
                continue;
            const int   ni = node.Index + s.dy * w + s.dx;
            const float nc = node.Cost + s.cost;
            if (nc < m_Integration[ni])
            {
                m_Integration[ni] = nc;
                m_Heap.push_back({nc, ni});
                std::push_heap(m_Heap.begin(), m_Heap.end(), greater);
            }
        }
    }

    // Direction field: point at the cheapest allowed neighbour.
    for (int i = 0; i < static_cast<int>(count); ++i)
    {
        const float self = m_Integration[i];
        if (self == Unreachable)
            continue;
        m_MaxFinite = std::max(m_MaxFinite, self);
        if (i == targetIdx)
            continue;

        const Cell c{i % w, i / w};
        float      best = self;
        const Step* bestStep = nullptr;
        for (const Step& s : kSteps)
        {
            if (!CanStep(grid, c, s.dx, s.dy))
                continue;
            const float v = m_Integration[i + s.dy * w + s.dx];
            if (v < best)
            {
                best     = v;
                bestStep = &s;
            }
        }
        if (bestStep != nullptr)
            m_Direction[i] = Vec2{static_cast<float>(bestStep->dx), static_cast<float>(bestStep->dy)}.Normalized();
    }
}

float FlowField::Integration(Cell c) const
{
    return InField(c) ? m_Integration[static_cast<size_t>(c.y * m_Width + c.x)] : Unreachable;
}

Vec2 FlowField::Direction(Cell c) const
{
    return InField(c) ? m_Direction[static_cast<size_t>(c.y * m_Width + c.x)] : Vec2{};
}

Vec2 FlowField::SampleDirection(const NavGrid& grid, Vec2 worldPos) const
{
    if (grid.Width() != m_Width || grid.Height() != m_Height)
        return {};

    const Cell own = grid.WorldToCell(worldPos);
    if (!IsReachable(own))
        return {};

    const Vec2 targetCenter = grid.CellCenter(m_Target);
    if (own == m_Target)
        return (targetCenter - worldPos).Normalized();

    // Bilinear stencil over the 2x2 cell centers surrounding worldPos.
    const float inv = 1.0f / grid.CellSize();
    const float fx  = (worldPos.x - grid.Origin().x) * inv - 0.5f;
    const float fy  = (worldPos.y - grid.Origin().y) * inv - 0.5f;
    const float flx = std::floor(fx);
    const float fly = std::floor(fy);
    const int   x0  = static_cast<int>(flx);
    const int   y0  = static_cast<int>(fly);
    const float tx  = fx - flx;
    const float ty  = fy - fly;

    Vec2 sum;
    for (int j = 0; j < 2; ++j)
    {
        for (int i = 0; i < 2; ++i)
        {
            const Cell  s{x0 + i, y0 + j};
            const float wgt = (i ? tx : 1.0f - tx) * (j ? ty : 1.0f - ty);
            if (wgt <= 0.0f || !IsReachable(s))
                continue;
            const int dx = s.x - own.x;
            const int dy = s.y - own.y;
            // A diagonal stencil cell hidden behind a blocked corner would pull the agent into the corner.
            if (dx != 0 && dy != 0 && (grid.IsBlocked({own.x + dx, own.y}) || grid.IsBlocked({own.x, own.y + dy})))
                continue;
            const Vec2 d = (s == m_Target) ? (targetCenter - worldPos).Normalized() : Direction(s);
            sum += d * wgt;
        }
    }

    if (sum.LengthSq() < 1e-6f)
        return Direction(own); // opposing directions cancelled: fall back to the own cell
    return sum.Normalized();
}

} // namespace Sim
