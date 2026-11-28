#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>

#include "Sim/FlowField/AgentSystem.h"
#include "Sim/FlowField/FlowField.h"
#include "Sim/FlowField/NavGrid.h"

using namespace Sim;

namespace
{

using Clock = std::chrono::steady_clock;

double Ms(Clock::duration d)
{
    return std::chrono::duration<double, std::milli>(d).count();
}

// 256x256 with scattered wall segments (~15% blocked), deterministic.
NavGrid MakePerfGrid()
{
    NavGrid  grid(256, 256, 0.25f, Vec2{-32.0f, -32.0f});
    uint32_t s = 777;
    for (int k = 0; k < 400; ++k)
    {
        s           = s * 1664525u + 1013904223u;
        const int x = static_cast<int>((s >> 8) % 256u);
        s           = s * 1664525u + 1013904223u;
        const int y = static_cast<int>((s >> 8) % 256u);
        const bool horiz = (s >> 4) & 1u;
        for (int i = 0; i < 24; ++i)
            grid.SetBlocked(horiz ? Cell{x + i, y} : Cell{x, y + i}, true);
    }
    grid.SetBlocked({128, 128}, false);
    return grid;
}

} // namespace

// Prints timings only (no tight asserts: Debug builds are much slower).
TEST(FlowFieldPerf, Compute256AndUpdate10k)
{
    const NavGrid grid = MakePerfGrid();
    FlowField     field;

    field.Compute(grid, {128, 128}); // warm-up
    constexpr int kComputeRuns = 20;
    const auto    t0           = Clock::now();
    for (int r = 0; r < kComputeRuns; ++r)
        field.Compute(grid, {128 + (r % 3), 128});
    const double computeMs = Ms(Clock::now() - t0) / kComputeRuns;
    field.Compute(grid, {128, 128});

    for (const float sepRadius : {0.0f, 0.3f})
    {
        AgentSystem agents(1);
        agents.Spawn(grid, field, 10000);
        AgentParams p;
        p.SeparationRadius = sepRadius;
        constexpr float kDt = 1.0f / 60.0f;
        for (int i = 0; i < 30; ++i) // warm-up (also grows hash buffers)
            agents.Update(kDt, grid, field, p);
        constexpr int kFrames = 200;
        const auto    t1      = Clock::now();
        for (int i = 0; i < kFrames; ++i)
            agents.Update(kDt, grid, field, p);
        const double updateMs = Ms(Clock::now() - t1) / kFrames;
        std::printf("[   perf   ] Update 10k agents (separation radius %.2f): %.3f ms\n", sepRadius, updateMs);
        EXPECT_EQ(agents.Count(), 10000u);
    }
    std::printf("[   perf   ] Compute 256x256 (integration + direction): %.3f ms\n", computeMs);
}
