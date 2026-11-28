#include "Sim/FlowField/NavGrid.h"

#include <algorithm>
#include <cmath>

namespace Sim
{

NavGrid::NavGrid(int width, int height, float cellSize, Vec2 origin) :
    m_Width{std::max(width, 1)},
    m_Height{std::max(height, 1)},
    m_CellSize{cellSize > 0.0f ? cellSize : 1.0f},
    m_Origin{origin},
    m_Blocked(static_cast<size_t>(m_Width) * static_cast<size_t>(m_Height), uint8_t{0})
{
}

void NavGrid::SetBlocked(Cell c, bool blocked)
{
    if (!InBounds(c))
        return;
    uint8_t&      v = m_Blocked[static_cast<size_t>(Index(c))];
    const uint8_t n = blocked ? 1 : 0;
    if (v != n)
    {
        v = n;
        ++m_Version;
    }
}

void NavGrid::Clear()
{
    std::fill(m_Blocked.begin(), m_Blocked.end(), uint8_t{0});
    ++m_Version;
}

Cell NavGrid::WorldToCell(Vec2 p) const
{
    return {static_cast<int>(std::floor((p.x - m_Origin.x) / m_CellSize)),
            static_cast<int>(std::floor((p.y - m_Origin.y) / m_CellSize))};
}

Vec2 NavGrid::CellCenter(Cell c) const
{
    return {m_Origin.x + (static_cast<float>(c.x) + 0.5f) * m_CellSize,
            m_Origin.y + (static_cast<float>(c.y) + 0.5f) * m_CellSize};
}

} // namespace Sim
