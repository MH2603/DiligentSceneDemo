#pragma once

// Crowd of agents following a FlowField. Structure-of-arrays storage, pure CPU,
// standard library only. Deterministic for a given seed and call sequence
// (own PCG32 generator; no std distributions, whose output is library-specific).

#include <cstddef>
#include <cstdint>
#include <vector>

#include "Sim/FlowField/FlowField.h"
#include "Sim/FlowField/NavGrid.h"
#include "Sim/FlowField/Vec2.h"

namespace Sim
{

struct AgentParams
{
    float MaxSpeed           = 2.0f; // world units / s
    float Acceleration       = 8.0f; // world units / s^2: how fast velocity turns toward desired
    float SeparationRadius   = 0.0f; // 0 = off; else agent-agent separation via a uniform spatial hash
    float SeparationStrength = 1.0f;
    float ArriveRadius       = 0.5f; // within this of the target cell center an agent "arrives"
    bool  RespawnOnArrive    = true; // arrived agents respawn at a random reachable cell
};

class AgentSystem
{
public:
    explicit AgentSystem(uint32_t seed = 1);

    // Appends `count` agents at random walkable cells (jittered inside the cell),
    // with random heading, animation phase, animation speed and speed scale.
    void Spawn(const NavGrid& grid, int count);
    // Same, but only on cells reachable in `field` (falls back to walkable if none).
    void Spawn(const NavGrid& grid, const FlowField& field, int count);
    void Clear();
    // Grow (spawn) or shrink (drop last) to `count`.
    void Resize(const NavGrid& grid, int count);
    void Resize(const NavGrid& grid, const FlowField& field, int count);

    void Update(float dt, const NavGrid& grid, const FlowField& field, const AgentParams& p);

    size_t Count() const { return m_Positions.size(); }

    // Read-only SoA views for rendering.
    const std::vector<Vec2>&  Positions() const { return m_Positions; }   // world X/Z
    const std::vector<Vec2>&  Velocities() const { return m_Velocities; }
    const std::vector<float>& Headings() const { return m_Headings; }     // yaw, atan2(vel.x, vel.y): 0 = +Z, +pi/2 = +X
    const std::vector<float>& AnimTimes() const { return m_AnimTimes; }   // seconds
    const std::vector<float>& AnimSpeeds() const { return m_AnimSpeeds; } // ~[0.85, 1.15]
    const std::vector<float>& SpeedScales() const { return m_SpeedScales; } // ~[0.8, 1.2]
    uint32_t                  ArrivedTotal() const { return m_ArrivedTotal; }

private:
    // PCG32 (O'Neill), XSH-RR variant.
    struct Rng
    {
        uint64_t State = 0;
        uint64_t Inc   = 1;
        explicit Rng(uint64_t seed);
        uint32_t Next();
        float    Uniform01(); // [0, 1)
        float    Range(float lo, float hi) { return lo + (hi - lo) * Uniform01(); }
        int      Below(int n) { return static_cast<int>(Next() % static_cast<uint32_t>(n)); }
    };

    void SpawnImpl(const NavGrid& grid, const FlowField* field, int count);
    bool PickCell(const NavGrid& grid, const FlowField* field, Cell& out);
    Vec2 RandomPointInCell(const NavGrid& grid, Cell c);
    void RespawnAgent(size_t i, const NavGrid& grid, const FlowField& field);
    void BuildSpatialHash(const NavGrid& grid, float radius);
    Vec2 SeparationForce(size_t i, float radius) const;
    void MoveWithCollision(size_t i, const NavGrid& grid, float dt);
    void EjectFromBlocked(size_t i, const NavGrid& grid, const FlowField& field);

    Rng m_Rng;

    std::vector<Vec2>    m_Positions;
    std::vector<Vec2>    m_Velocities;
    std::vector<float>   m_Headings;
    std::vector<float>   m_AnimTimes;
    std::vector<float>   m_AnimSpeeds;
    std::vector<float>   m_SpeedScales;
    std::vector<uint8_t> m_Arrived; // only used when RespawnOnArrive == false
    uint32_t             m_ArrivedTotal = 0;

    // Spatial hash (counting sort into uniform buckets), reused every Update.
    int                   m_HashW = 0, m_HashH = 0;
    float                 m_HashCell = 1.0f;
    Vec2                  m_HashOrigin;
    std::vector<uint32_t> m_BucketStart;  // size buckets + 1
    std::vector<uint32_t> m_BucketCursor; // scratch, size buckets
    std::vector<uint32_t> m_AgentBucket;  // per agent
    std::vector<uint32_t> m_Sorted;       // agent indices grouped by bucket
    std::vector<Vec2>     m_SortedPos;    // positions in m_Sorted order
};

} // namespace Sim
