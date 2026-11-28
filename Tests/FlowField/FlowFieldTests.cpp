#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "Sim/FlowField/FlowField.h"
#include "Sim/FlowField/NavGrid.h"

using namespace Sim;

namespace
{

float Octile(Cell a, Cell b)
{
    const float dx = static_cast<float>(std::abs(a.x - b.x));
    const float dy = static_cast<float>(std::abs(a.y - b.y));
    return std::max(dx, dy) + (std::sqrt(2.0f) - 1.0f) * std::min(dx, dy);
}

} // namespace

TEST(NavGrid, WorldToCellCellCenterRoundTrip)
{
    const NavGrid grid(10, 7, 0.5f, Vec2{-3.0f, -2.25f});
    for (int y = 0; y < grid.Height(); ++y)
        for (int x = 0; x < grid.Width(); ++x)
        {
            const Cell c{x, y};
            EXPECT_EQ(grid.WorldToCell(grid.CellCenter(c)), c);
        }
    EXPECT_EQ(grid.CellCenter({0, 0}), (Vec2{-2.75f, -2.0f}));
    // Min corner belongs to cell 0; just below it is out of bounds (floor, not truncation).
    EXPECT_EQ(grid.WorldToCell({-3.0f, -2.25f}), (Cell{0, 0}));
    EXPECT_EQ(grid.WorldToCell({-3.01f, -2.26f}), (Cell{-1, -1}));
    EXPECT_FALSE(grid.InBounds({-1, 0}));
    EXPECT_TRUE(grid.IsBlocked({-1, 0}));
    EXPECT_TRUE(grid.IsBlocked({10, 0}));
    EXPECT_FALSE(grid.IsBlocked({9, 6}));
}

TEST(NavGrid, VersionIncrementsOnChange)
{
    NavGrid        grid(4, 4, 1.0f, {});
    const uint64_t v0 = grid.Version();
    grid.SetBlocked({1, 1}, true);
    EXPECT_EQ(grid.Version(), v0 + 1);
    EXPECT_TRUE(grid.IsBlocked({1, 1}));
    grid.SetBlocked({1, 1}, true); // no change
    EXPECT_EQ(grid.Version(), v0 + 1);
    grid.SetBlocked({1, 1}, false);
    EXPECT_EQ(grid.Version(), v0 + 2);
    grid.SetBlocked({-5, 2}, true); // out of bounds: ignored
    EXPECT_EQ(grid.Version(), v0 + 2);
    grid.SetBlocked({2, 2}, true);
    grid.Clear();
    EXPECT_GT(grid.Version(), v0 + 3);
    EXPECT_FALSE(grid.IsBlocked({2, 2}));
}

TEST(FlowField, EmptyGridMatchesOctileDistance)
{
    const NavGrid grid(20, 15, 1.0f, {});
    FlowField     field;
    const Cell    target{6, 9};
    field.Compute(grid, target);
    for (int y = 0; y < grid.Height(); ++y)
        for (int x = 0; x < grid.Width(); ++x)
            EXPECT_NEAR(field.Integration({x, y}), Octile({x, y}, target), 1e-3f) << x << "," << y;
    EXPECT_EQ(field.Integration(target), 0.0f);
    EXPECT_EQ(field.Direction(target), Vec2{});
    EXPECT_NEAR(field.MaxFiniteIntegration(), Octile({19, 0}, target), 1e-3f);
    EXPECT_EQ(field.Target(), target);
}

TEST(FlowField, WallWithGapForcesPathThroughGap)
{
    NavGrid grid(20, 20, 1.0f, {});
    for (int y = 0; y < 20; ++y)
        if (y != 17) // gap at y = 17
            grid.SetBlocked({10, y}, true);
    FlowField field;
    field.Compute(grid, {15, 2});

    const Cell start{5, 2};
    const float straight = Octile(start, {15, 2});
    // No corner cutting: the 1-cell gap can only be crossed straight, (9,17) -> (10,17) -> (11,17).
    const float viaGap = Octile(start, {9, 17}) + 2.0f + Octile({11, 17}, {15, 2});
    EXPECT_GT(field.Integration(start), straight + 5.0f);
    EXPECT_NEAR(field.Integration(start), viaGap, 1e-3f);

    // Following the direction field from the start passes through the gap.
    Cell c       = start;
    bool viaHole = false;
    for (int guard = 0; guard < 200 && !(c == field.Target()); ++guard)
    {
        const Vec2 d = field.Direction(c);
        c            = {c.x + static_cast<int>(std::lround(d.x)), c.y + static_cast<int>(std::lround(d.y))};
        ASSERT_FALSE(grid.IsBlocked(c));
        viaHole |= (c == Cell{10, 17});
    }
    EXPECT_EQ(c, field.Target());
    EXPECT_TRUE(viaHole);
}

TEST(FlowField, NoCornerCuttingBetweenDiagonalBlockers)
{
    // . X
    // X .   two diagonal blockers: (0,0)<->(1,1) must not connect directly.
    NavGrid grid(2, 2, 1.0f, {});
    grid.SetBlocked({1, 0}, true);
    grid.SetBlocked({0, 1}, true);
    FlowField field;
    field.Compute(grid, {0, 0});
    EXPECT_TRUE(std::isinf(field.Integration({1, 1})));
    EXPECT_EQ(field.Direction({1, 1}), Vec2{});

    // Single corner blocker: the diagonal step is forbidden, path goes around (cost 2, not sqrt 2).
    NavGrid grid2(3, 3, 1.0f, {});
    grid2.SetBlocked({1, 0}, true);
    field.Compute(grid2, {0, 0});
    EXPECT_NEAR(field.Integration({1, 1}), 2.0f, 1e-5f);
    // (2,0) can't step diagonally to (1,1) either (corner (1,0) blocked): it goes via (2,1).
    EXPECT_NEAR(field.Integration({2, 0}), 4.0f, 1e-5f);
    EXPECT_EQ(field.Direction({1, 1}), (Vec2{-1.0f, 0.0f}));
}

TEST(FlowField, EnclosedRegionIsUnreachable)
{
    NavGrid grid(12, 12, 1.0f, {});
    for (int i = 6; i <= 10; ++i)
    {
        grid.SetBlocked({i, 6}, true);
        grid.SetBlocked({i, 10}, true);
        grid.SetBlocked({6, i}, true);
        grid.SetBlocked({10, i}, true);
    }
    FlowField field;
    field.Compute(grid, {1, 1});
    for (int y = 7; y <= 9; ++y)
        for (int x = 7; x <= 9; ++x)
        {
            EXPECT_TRUE(std::isinf(field.Integration({x, y})));
            EXPECT_FALSE(field.IsReachable({x, y}));
            EXPECT_EQ(field.Direction({x, y}), Vec2{});
            EXPECT_EQ(field.SampleDirection(grid, grid.CellCenter({x, y})), Vec2{});
        }
    EXPECT_TRUE(std::isinf(field.Integration({6, 6}))); // blocked
    EXPECT_TRUE(std::isinf(field.Integration({-1, 0}))); // out of bounds
    EXPECT_TRUE(field.IsReachable({11, 11}));
}

TEST(FlowField, BlockedTargetMakesEverythingUnreachable)
{
    NavGrid grid(8, 8, 1.0f, {});
    grid.SetBlocked({3, 3}, true);
    FlowField field;
    field.Compute(grid, {3, 3});
    EXPECT_FALSE(field.TargetReachable());
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
        {
            EXPECT_TRUE(std::isinf(field.Integration({x, y})));
            EXPECT_EQ(field.Direction({x, y}), Vec2{});
        }
    EXPECT_EQ(field.MaxFiniteIntegration(), 0.0f);

    field.Compute(grid, {-1, 2}); // out-of-bounds target too
    EXPECT_TRUE(std::isinf(field.Integration({0, 2})));
}

TEST(FlowField, DirectionPointsToStrictlyLowerNeighbour)
{
    // Pseudo-random obstacle field (fixed LCG so the test is deterministic).
    NavGrid  grid(40, 30, 1.0f, {});
    uint32_t s = 12345;
    for (int y = 0; y < grid.Height(); ++y)
        for (int x = 0; x < grid.Width(); ++x)
        {
            s = s * 1664525u + 1013904223u;
            if ((s >> 24) < 70) // ~27%
                grid.SetBlocked({x, y}, true);
        }
    const Cell target{20, 15};
    grid.SetBlocked(target, false);
    FlowField field;
    field.Compute(grid, target);

    int reachable = 0;
    for (int y = 0; y < grid.Height(); ++y)
        for (int x = 0; x < grid.Width(); ++x)
        {
            const Cell c{x, y};
            if (!field.IsReachable(c) || c == target)
                continue;
            ++reachable;
            const Vec2 d = field.Direction(c);
            ASSERT_NEAR(d.Length(), 1.0f, 1e-5f);
            const int  dx = d.x > 0.1f ? 1 : (d.x < -0.1f ? -1 : 0);
            const int  dy = d.y > 0.1f ? 1 : (d.y < -0.1f ? -1 : 0);
            const Cell n{x + dx, y + dy};
            ASSERT_FALSE(grid.IsBlocked(n));
            if (n.x != x && n.y != y) // no corner cut
            {
                ASSERT_FALSE(grid.IsBlocked({n.x, y}));
                ASSERT_FALSE(grid.IsBlocked({x, n.y}));
            }
            ASSERT_LT(field.Integration(n), field.Integration(c)) << x << "," << y;
        }
    EXPECT_GT(reachable, 100);
}

TEST(FlowField, TargetMoveRecomputes)
{
    const NavGrid grid(16, 16, 1.0f, {});
    FlowField     field;
    field.Compute(grid, {0, 0});
    EXPECT_NEAR(field.Integration({15, 0}), 15.0f, 1e-4f);
    field.Compute(grid, {15, 0});
    EXPECT_EQ(field.Integration({15, 0}), 0.0f);
    EXPECT_NEAR(field.Integration({0, 0}), 15.0f, 1e-4f);
    EXPECT_EQ(field.Direction({0, 0}), (Vec2{1.0f, 0.0f}));
}

TEST(FlowField, SampleDirectionIsSmoothAndUnit)
{
    const NavGrid grid(16, 16, 2.0f, Vec2{-16.0f, -16.0f});
    FlowField     field;
    field.Compute(grid, {8, 8});
    const Vec2 tc = grid.CellCenter({8, 8});
    for (float z = -15.5f; z < 16.0f; z += 0.73f)
        for (float x = -15.5f; x < 16.0f; x += 0.73f)
        {
            const Vec2 d = field.SampleDirection(grid, {x, z});
            ASSERT_NEAR(d.Length(), 1.0f, 1e-4f) << x << "," << z;
            // Always roughly toward the target on an empty grid.
            EXPECT_GT(Dot(d, (tc - Vec2{x, z}).Normalized()), 0.6f) << x << "," << z;
        }
    // Field computed for another grid size: no data.
    const NavGrid other(8, 8, 1.0f, {});
    EXPECT_EQ(field.SampleDirection(other, {1.0f, 1.0f}), Vec2{});
    // Default-constructed field: no data.
    EXPECT_EQ(FlowField{}.SampleDirection(grid, {1.0f, 1.0f}), Vec2{});
}
