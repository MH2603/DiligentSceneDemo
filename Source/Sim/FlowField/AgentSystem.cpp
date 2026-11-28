#include "Sim/FlowField/AgentSystem.h"

#include <algorithm>
#include <cmath>

namespace Sim
{

namespace
{

constexpr float kPi = 3.14159265358979f;

bool FieldMatches(const NavGrid& grid, const FlowField& field)
{
    return field.IsValid() && field.Width() == grid.Width() && field.Height() == grid.Height();
}

} // namespace

// ---------------------------------------------------------------------------
// RNG

AgentSystem::Rng::Rng(uint64_t seed)
{
    // Standard PCG32 seeding with a fixed stream.
    Inc   = (0xda3e39cb94b95bdbULL << 1u) | 1u;
    State = 0;
    Next();
    State += seed;
    Next();
}

uint32_t AgentSystem::Rng::Next()
{
    const uint64_t old = State;
    State              = old * 6364136223846793005ULL + Inc;
    const uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
    const uint32_t rot        = static_cast<uint32_t>(old >> 59u);
    return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
}

float AgentSystem::Rng::Uniform01()
{
    return static_cast<float>(Next() >> 8) * (1.0f / 16777216.0f); // 24 bits
}

// ---------------------------------------------------------------------------

AgentSystem::AgentSystem(uint32_t seed) : m_Rng{seed} {}

void AgentSystem::Spawn(const NavGrid& grid, int count)
{
    SpawnImpl(grid, nullptr, count);
}

void AgentSystem::Spawn(const NavGrid& grid, const FlowField& field, int count)
{
    SpawnImpl(grid, FieldMatches(grid, field) ? &field : nullptr, count);
}

void AgentSystem::Clear()
{
    m_Positions.clear();
    m_Velocities.clear();
    m_Headings.clear();
    m_AnimTimes.clear();
    m_AnimSpeeds.clear();
    m_SpeedScales.clear();
    m_Arrived.clear();
}

void AgentSystem::Resize(const NavGrid& grid, int count)
{
    count = std::max(count, 0);
    if (static_cast<size_t>(count) > Count())
        Spawn(grid, count - static_cast<int>(Count()));
    else
    {
        const size_t n = static_cast<size_t>(count);
        m_Positions.resize(n);
        m_Velocities.resize(n);
        m_Headings.resize(n);
        m_AnimTimes.resize(n);
        m_AnimSpeeds.resize(n);
        m_SpeedScales.resize(n);
        m_Arrived.resize(n);
    }
}

void AgentSystem::Resize(const NavGrid& grid, const FlowField& field, int count)
{
    count = std::max(count, 0);
    if (static_cast<size_t>(count) > Count())
        Spawn(grid, field, count - static_cast<int>(Count()));
    else
        Resize(grid, count);
}

void AgentSystem::SpawnImpl(const NavGrid& grid, const FlowField* field, int count)
{
    for (int k = 0; k < count; ++k)
    {
        Cell c;
        if (!PickCell(grid, field, c))
            return; // no walkable cell at all
        m_Positions.push_back(RandomPointInCell(grid, c));
        m_Velocities.push_back({});
        m_Headings.push_back(m_Rng.Range(-kPi, kPi));
        m_AnimTimes.push_back(m_Rng.Range(0.0f, 10.0f));
        m_AnimSpeeds.push_back(m_Rng.Range(0.85f, 1.15f));
        m_SpeedScales.push_back(m_Rng.Range(0.8f, 1.2f));
        m_Arrived.push_back(0);
    }
}

// Random cell satisfying, in order of preference: reachable and at least
// 2 cells from the target (field given), reachable, walkable.
bool AgentSystem::PickCell(const NavGrid& grid, const FlowField* field, Cell& out)
{
    const int  n       = grid.CellCount();
    const auto accept  = [&](int idx, int level) {
        const Cell c = grid.CellAt(idx);
        if (grid.IsBlocked(c))
            return false;
        if (field == nullptr || level >= 2)
            return true;
        const float v = field->Integration(c);
        return level == 0 ? (v != FlowField::Unreachable && v >= 2.0f) : v != FlowField::Unreachable;
    };

    for (int attempt = 0; attempt < 64; ++attempt)
    {
        const int idx = m_Rng.Below(n);
        if (accept(idx, 0))
        {
            out = grid.CellAt(idx);
            return true;
        }
    }
    // Sparse case: deterministic scan from a random start.
    const int start = m_Rng.Below(n);
    for (int level = 0; level < 3; ++level)
    {
        for (int k = 0; k < n; ++k)
        {
            const int idx = (start + k) % n;
            if (accept(idx, level))
            {
                out = grid.CellAt(idx);
                return true;
            }
        }
    }
    return false;
}

Vec2 AgentSystem::RandomPointInCell(const NavGrid& grid, Cell c)
{
    const float j = 0.4f * grid.CellSize();
    return grid.CellCenter(c) + Vec2{m_Rng.Range(-j, j), m_Rng.Range(-j, j)};
}

void AgentSystem::RespawnAgent(size_t i, const NavGrid& grid, const FlowField& field)
{
    Cell c;
    if (!PickCell(grid, &field, c))
        return;
    m_Positions[i]  = RandomPointInCell(grid, c);
    m_Velocities[i] = {};
    m_Arrived[i]    = 0;
}

// An obstacle was placed on top of the agent: move it to the nearest walkable
// (preferably reachable) cell within a few rings, else respawn anywhere.
void AgentSystem::EjectFromBlocked(size_t i, const NavGrid& grid, const FlowField& field)
{
    const Vec2 p      = m_Positions[i];
    const Cell own    = grid.WorldToCell(p);
    const bool useFld = FieldMatches(grid, field);
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool needReach = useFld && pass == 0;
        for (int r = 1; r <= 4; ++r)
        {
            float bestD = 0;
            Cell  best{};
            bool  found = false;
            for (int y = own.y - r; y <= own.y + r; ++y)
            {
                for (int x = own.x - r; x <= own.x + r; ++x)
                {
                    if (std::max(std::abs(x - own.x), std::abs(y - own.y)) != r)
                        continue; // ring only
                    const Cell c{x, y};
                    if (grid.IsBlocked(c) || (needReach && !field.IsReachable(c)))
                        continue;
                    const float d = (grid.CellCenter(c) - p).LengthSq();
                    if (!found || d < bestD)
                    {
                        found = true;
                        bestD = d;
                        best  = c;
                    }
                }
            }
            if (found)
            {
                m_Positions[i]  = grid.CellCenter(best);
                m_Velocities[i] = {};
                return;
            }
        }
    }
    Cell c;
    if (PickCell(grid, useFld ? &field : nullptr, c))
        m_Positions[i] = RandomPointInCell(grid, c);
    m_Velocities[i] = {};
}

// ---------------------------------------------------------------------------
// Separation

void AgentSystem::BuildSpatialHash(const NavGrid& grid, float radius)
{
    const Vec2  ext = grid.WorldMax() - grid.WorldMin();
    // Bucket >= radius so a 3x3 bucket query is exact; cap the bucket count.
    m_HashCell   = std::max(radius, std::max(ext.x, ext.y) / 512.0f);
    m_HashOrigin = grid.WorldMin();
    m_HashW      = static_cast<int>(std::ceil(ext.x / m_HashCell)) + 1;
    m_HashH      = static_cast<int>(std::ceil(ext.y / m_HashCell)) + 1;

    const size_t buckets = static_cast<size_t>(m_HashW) * static_cast<size_t>(m_HashH);
    const size_t n       = Count();
    m_BucketStart.assign(buckets + 1, 0u);
    m_AgentBucket.resize(n);
    m_Sorted.resize(n);
    m_SortedPos.resize(n);

    const float inv = 1.0f / m_HashCell;
    for (size_t i = 0; i < n; ++i)
    {
        const Vec2 rel = m_Positions[i] - m_HashOrigin;
        const int  bx  = std::clamp(static_cast<int>(std::floor(rel.x * inv)), 0, m_HashW - 1);
        const int  by  = std::clamp(static_cast<int>(std::floor(rel.y * inv)), 0, m_HashH - 1);
        const auto b   = static_cast<uint32_t>(by * m_HashW + bx);
        m_AgentBucket[i] = b;
        ++m_BucketStart[b + 1];
    }
    for (size_t b = 0; b < buckets; ++b)
        m_BucketStart[b + 1] += m_BucketStart[b];
    m_BucketCursor.assign(m_BucketStart.begin(), m_BucketStart.end() - 1);
    for (size_t i = 0; i < n; ++i)
    {
        const uint32_t k = m_BucketCursor[m_AgentBucket[i]]++;
        m_Sorted[k]      = static_cast<uint32_t>(i);
        m_SortedPos[k]   = m_Positions[i]; // contiguous copy: neighbour scans stay in cache
    }
}

Vec2 AgentSystem::SeparationForce(size_t i, float radius) const
{
    const Vec2  pi  = m_Positions[i];
    const int   b   = static_cast<int>(m_AgentBucket[i]);
    const int   bx  = b % m_HashW;
    const int   by  = b / m_HashW;
    const float r2  = radius * radius;
    const float inv = 1.0f / radius;
    Vec2        f;
    for (int y = std::max(by - 1, 0); y <= std::min(by + 1, m_HashH - 1); ++y)
    {
        for (int x = std::max(bx - 1, 0); x <= std::min(bx + 1, m_HashW - 1); ++x)
        {
            const size_t bucket = static_cast<size_t>(y * m_HashW + x);
            for (uint32_t k = m_BucketStart[bucket]; k < m_BucketStart[bucket + 1]; ++k)
            {
                if (m_Sorted[k] == i)
                    continue;
                const Vec2  d  = pi - m_SortedPos[k];
                const float d2 = d.LengthSq();
                if (d2 >= r2)
                    continue;
                if (d2 < 1e-12f)
                {
                    // Coincident: push apart along a deterministic per-pair direction.
                    const float a = static_cast<float>((i * 2654435761u) % 6283u) * 0.001f;
                    f += Vec2{std::cos(a), std::sin(a)};
                    continue;
                }
                const float dist = std::sqrt(d2);
                f += d * ((1.0f - dist * inv) / dist);
            }
        }
    }
    return f;
}

// ---------------------------------------------------------------------------
// Movement

void AgentSystem::MoveWithCollision(size_t i, const NavGrid& grid, float dt)
{
    Vec2&      p    = m_Positions[i];
    Vec2&      v    = m_Velocities[i];
    const Vec2 disp = v * dt;
    const float len = disp.Length();
    if (len <= 0.0f)
        return;

    // Sub-step so no step crosses more than one cell boundary per axis.
    const int  steps = std::clamp(static_cast<int>(std::ceil(len / (0.45f * grid.CellSize()))), 1, 64);
    const Vec2 step  = disp / static_cast<float>(steps);

    const auto canMove = [&grid](Vec2 from, Vec2 to) {
        const Cell a = grid.WorldToCell(from);
        const Cell b = grid.WorldToCell(to);
        if (grid.IsBlocked(b))
            return false;
        // Diagonal transition: no squeezing between two blocked corners.
        if (a.x != b.x && a.y != b.y)
            return !grid.IsBlocked({b.x, a.y}) || !grid.IsBlocked({a.x, b.y});
        return true;
    };

    for (int s = 0; s < steps; ++s)
    {
        const Vec2 cand = p + step;
        if (canMove(p, cand))
            p = cand;
        else if (step.x != 0.0f && canMove(p, {cand.x, p.y}))
        {
            p.x = cand.x;
            v.y = 0.0f;
        }
        else if (step.y != 0.0f && canMove(p, {p.x, cand.y}))
        {
            p.y = cand.y;
            v.x = 0.0f;
        }
        else
        {
            v = {};
            return;
        }
    }
}

void AgentSystem::Update(float dt, const NavGrid& grid, const FlowField& field, const AgentParams& prm)
{
    const size_t n = Count();
    if (n == 0 || !(dt > 0.0f))
        return;

    const bool  fieldOk    = FieldMatches(grid, field) && field.TargetReachable();
    const float radius     = prm.SeparationRadius;
    const bool  separation = fieldOk && radius > 0.0f;
    const Vec2  targetPos  = grid.CellCenter(field.Target());
    const float maxDv      = std::max(prm.Acceleration, 0.0f) * dt;
    const float maxSpeed   = std::max(prm.MaxSpeed, 0.0f);
    const float cellSize   = grid.CellSize();

    if (separation)
        BuildSpatialHash(grid, radius);

    // Pass 1: steering. Reads positions only and writes the agent's own velocity,
    // so the visiting order does not affect results; with separation we visit in
    // bucket order for cache locality.
    for (size_t k = 0; k < n; ++k)
    {
        const size_t i = separation ? m_Sorted[k] : k;
        const Vec2 pos     = m_Positions[i];
        Vec2       desired = {};
        if (fieldOk)
        {
            const float distT = (pos - targetPos).Length();
            if (m_Arrived[i] && distT > 2.0f * prm.ArriveRadius + cellSize)
                m_Arrived[i] = 0; // target moved away: resume
            const Cell c = grid.WorldToCell(pos);
            if (!m_Arrived[i] && field.IsReachable(c))
            {
                const float speed = maxSpeed * m_SpeedScales[i];
                float       scale = speed;
                if (c == field.Target()) // arrive: slow down inside the target cell
                    scale *= std::clamp(distT / cellSize, 0.25f, 1.0f);
                desired = field.SampleDirection(grid, pos) * scale;
                if (separation)
                {
                    desired += SeparationForce(i, radius) * (prm.SeparationStrength * speed);
                    const float l = desired.Length();
                    if (l > speed)
                        desired *= speed / l;
                }
            }
        }

        Vec2&       v    = m_Velocities[i];
        Vec2        diff = desired - v;
        const float dl   = diff.Length();
        if (dl > maxDv)
            diff *= maxDv / dl;
        v += diff;
    }

    // Pass 2: integrate, collide, animate, arrive.
    const float invMax = maxSpeed > 0.0f ? 1.0f / maxSpeed : 0.0f;
    for (size_t i = 0; i < n; ++i)
    {
        if (grid.IsBlocked(grid.WorldToCell(m_Positions[i])))
            EjectFromBlocked(i, grid, field);

        MoveWithCollision(i, grid, dt);

        const Vec2  v     = m_Velocities[i];
        const float speed = v.Length();
        if (speed > 1e-3f)
            m_Headings[i] = std::atan2(v.x, v.y);
        m_AnimTimes[i] += dt * m_AnimSpeeds[i] * (speed * invMax);

        if (fieldOk && !m_Arrived[i] && (m_Positions[i] - targetPos).LengthSq() < prm.ArriveRadius * prm.ArriveRadius)
        {
            ++m_ArrivedTotal;
            if (prm.RespawnOnArrive)
                RespawnAgent(i, grid, field);
            else
            {
                m_Arrived[i]    = 1;
                m_Velocities[i] = {};
            }
        }
    }
}

} // namespace Sim
