#include <gtest/gtest.h>

#include <cmath>

#include "Sim/FlowField/AgentSystem.h"
#include "Sim/FlowField/FlowField.h"
#include "Sim/FlowField/NavGrid.h"

using namespace Sim;

namespace
{

constexpr float kDt = 1.0f / 30.0f;

// 32x32, cell 1, origin (-16,-16). Wall at x = 16 from y = 0..27 (gap at y >= 28).
NavGrid MakeWallGrid()
{
    NavGrid grid(32, 32, 1.0f, Vec2{-16.0f, -16.0f});
    for (int y = 0; y < 28; ++y)
        grid.SetBlocked({16, y}, true);
    return grid;
}

void ExpectNoneBlocked(const NavGrid& grid, const AgentSystem& agents, int step)
{
    for (size_t i = 0; i < agents.Count(); ++i)
    {
        const Vec2 p = agents.Positions()[i];
        ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y)) << "agent " << i << " step " << step;
        ASSERT_FALSE(grid.IsBlocked(grid.WorldToCell(p))) << "agent " << i << " step " << step << " at " << p.x << "," << p.y;
    }
}

} // namespace

TEST(AgentSystem, SpawnOnWalkableCellsWithVariation)
{
    NavGrid grid = MakeWallGrid();
    AgentSystem agents(7);
    agents.Spawn(grid, 500);
    ASSERT_EQ(agents.Count(), 500u);
    ExpectNoneBlocked(grid, agents, 0);
    ASSERT_EQ(agents.Velocities().size(), 500u);
    ASSERT_EQ(agents.Headings().size(), 500u);
    ASSERT_EQ(agents.AnimTimes().size(), 500u);
    for (size_t i = 0; i < agents.Count(); ++i)
    {
        EXPECT_GE(agents.AnimSpeeds()[i], 0.85f);
        EXPECT_LE(agents.AnimSpeeds()[i], 1.15f);
        EXPECT_GE(agents.SpeedScales()[i], 0.8f);
        EXPECT_LE(agents.SpeedScales()[i], 1.2f);
    }
    EXPECT_NE(agents.AnimTimes()[0], agents.AnimTimes()[1]); // phases vary
}

TEST(AgentSystem, SpawnWithFieldUsesReachableCells)
{
    NavGrid grid(16, 16, 1.0f, {});
    for (int i = 0; i < 16; ++i) // wall splitting the grid in two
        grid.SetBlocked({8, i}, true);
    FlowField field;
    field.Compute(grid, {2, 2});
    AgentSystem agents(3);
    agents.Spawn(grid, field, 300);
    ASSERT_EQ(agents.Count(), 300u);
    for (const Vec2& p : agents.Positions())
        EXPECT_TRUE(field.IsReachable(grid.WorldToCell(p)));
}

TEST(AgentSystem, AgentsConvergeAroundWallAndNeverEnterBlockedCells)
{
    const NavGrid grid = MakeWallGrid();
    FlowField     field;
    const Cell    target{24, 2}; // right of the wall, far from the gap
    field.Compute(grid, target);

    AgentSystem agents(42);
    agents.Spawn(grid, field, 200);
    AgentParams p;
    p.RespawnOnArrive = false;
    p.ArriveRadius    = 0.5f;

    const Vec2 tc       = grid.CellCenter(target);
    const int  maxSteps = static_cast<int>(60.0f / kDt); // 60 simulated seconds
    int        step     = 0;
    for (; step < maxSteps && agents.ArrivedTotal() < agents.Count(); ++step)
    {
        agents.Update(kDt, grid, field, p);
        ExpectNoneBlocked(grid, agents, step);
        if (HasFatalFailure())
            return;
    }
    std::printf("[ converge ] all %zu agents arrived after %.1f s\n", agents.Count(), step * kDt);
    EXPECT_EQ(agents.ArrivedTotal(), agents.Count());
    for (const Vec2& pos : agents.Positions())
        EXPECT_LT((pos - tc).Length(), 1.0f);
}

TEST(AgentSystem, SeparationKeepsAgentsOutOfBlockedCells)
{
    const NavGrid grid = MakeWallGrid();
    FlowField     field;
    field.Compute(grid, {24, 2});
    AgentSystem agents(5);
    agents.Spawn(grid, field, 400);
    AgentParams p;
    p.SeparationRadius   = 0.6f;
    p.SeparationStrength = 1.5f;
    for (int step = 0; step < 600; ++step)
    {
        agents.Update(kDt, grid, field, p);
        ExpectNoneBlocked(grid, agents, step);
        if (HasFatalFailure())
            return;
    }
    EXPECT_EQ(agents.Count(), 400u);
    EXPECT_GT(agents.ArrivedTotal(), 0u);
}

TEST(AgentSystem, UnreachableAgentsStandStill)
{
    NavGrid grid(16, 16, 1.0f, {});
    for (int i = 0; i < 16; ++i)
        grid.SetBlocked({8, i}, true);
    FlowField field;
    field.Compute(grid, {2, 2});
    AgentSystem agents(9);
    agents.Spawn(grid, 200); // anywhere walkable, including the unreachable half
    const auto before = agents.Positions();
    AgentParams p;
    for (int step = 0; step < 60; ++step)
        agents.Update(kDt, grid, field, p);
    int stuck = 0;
    for (size_t i = 0; i < agents.Count(); ++i)
        if (!field.IsReachable(grid.WorldToCell(before[i])))
        {
            ++stuck;
            EXPECT_EQ(agents.Positions()[i], before[i]);
            EXPECT_EQ(agents.Velocities()[i], Vec2{});
        }
    EXPECT_GT(stuck, 0);
}

TEST(AgentSystem, ObstaclePlacedOnAgentsEjectsThem)
{
    NavGrid   grid(16, 16, 1.0f, {});
    FlowField field;
    field.Compute(grid, {1, 1});
    AgentSystem agents(11);
    agents.Spawn(grid, field, 300);
    for (int y = 4; y < 12; ++y)
        for (int x = 4; x < 12; ++x)
            grid.SetBlocked({x, y}, true);
    field.Compute(grid, {1, 1});
    agents.Update(kDt, grid, field, AgentParams{});
    ExpectNoneBlocked(grid, agents, 0);
}

TEST(AgentSystem, RespawnOnArriveKeepsCountAndCountsArrivals)
{
    const NavGrid grid(16, 16, 1.0f, {});
    FlowField     field;
    field.Compute(grid, {8, 8});
    AgentSystem agents(21);
    agents.Spawn(grid, field, 100);
    AgentParams p;
    p.RespawnOnArrive = true;
    for (int step = 0; step < 900; ++step)
    {
        agents.Update(kDt, grid, field, p);
        ASSERT_EQ(agents.Count(), 100u);
    }
    EXPECT_GT(agents.ArrivedTotal(), 100u); // most agents arrived more than once
    ExpectNoneBlocked(grid, agents, 900);
}

TEST(AgentSystem, ResizeGrowsAndShrinks)
{
    const NavGrid grid(16, 16, 1.0f, {});
    AgentSystem   agents;
    agents.Resize(grid, 50);
    EXPECT_EQ(agents.Count(), 50u);
    const Vec2 first = agents.Positions()[0];
    agents.Resize(grid, 120);
    EXPECT_EQ(agents.Count(), 120u);
    EXPECT_EQ(agents.Positions()[0], first); // growing keeps existing agents
    agents.Resize(grid, 10);
    EXPECT_EQ(agents.Count(), 10u);
    EXPECT_EQ(agents.Positions()[0], first);
    EXPECT_EQ(agents.Headings().size(), 10u);
    EXPECT_EQ(agents.AnimSpeeds().size(), 10u);
    agents.Resize(grid, -3);
    EXPECT_EQ(agents.Count(), 0u);
    agents.Spawn(grid, 5);
    agents.Clear();
    EXPECT_EQ(agents.Count(), 0u);
    EXPECT_TRUE(agents.Positions().empty());
}

TEST(AgentSystem, DeterministicForSameSeed)
{
    const NavGrid grid = MakeWallGrid();
    FlowField     field;
    field.Compute(grid, {24, 2});
    AgentParams p;
    p.SeparationRadius = 0.5f;

    AgentSystem a(1234), b(1234), c(999);
    a.Spawn(grid, field, 300);
    b.Spawn(grid, field, 300);
    c.Spawn(grid, field, 300);
    for (int step = 0; step < 100; ++step)
    {
        a.Update(kDt, grid, field, p);
        b.Update(kDt, grid, field, p);
        c.Update(kDt, grid, field, p);
    }
    ASSERT_EQ(a.Count(), b.Count());
    for (size_t i = 0; i < a.Count(); ++i)
    {
        EXPECT_EQ(a.Positions()[i], b.Positions()[i]);
        EXPECT_EQ(a.Headings()[i], b.Headings()[i]);
        EXPECT_EQ(a.AnimTimes()[i], b.AnimTimes()[i]);
    }
    EXPECT_EQ(a.ArrivedTotal(), b.ArrivedTotal());
    EXPECT_NE(a.Positions()[0], c.Positions()[0]);
}

TEST(AgentSystem, HeadingAndAnimationFollowVelocity)
{
    const NavGrid grid(32, 1, 1.0f, {}); // 1-cell corridor: flow is exactly +X
    FlowField     field;
    field.Compute(grid, {31, 0});
    AgentSystem agents(2);
    agents.Spawn(grid, field, 20);
    std::vector<float> anim0 = agents.AnimTimes();
    AgentParams        p;
    p.RespawnOnArrive = false;
    for (int step = 0; step < 15; ++step)
        agents.Update(kDt, grid, field, p);
    for (size_t i = 0; i < agents.Count(); ++i)
    {
        if (agents.Velocities()[i].Length() < 0.5f)
            continue;
        // Moving toward +X: heading atan2(vx, vz) ~ +pi/2.
        EXPECT_NEAR(agents.Headings()[i], 1.5707963f, 0.3f) << i;
        EXPECT_GT(agents.AnimTimes()[i], anim0[i]);
    }
}
