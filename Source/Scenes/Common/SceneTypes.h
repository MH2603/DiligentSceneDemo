#pragma once

#include <array>
#include <cstdint>

#include "Common/interface/BasicMath.hpp"

// Small value types shared by the application, the scene manager and scenes.

struct FrameTime
{
    float    Delta = 0;  // seconds since the previous frame (the fixed step under --fixed-dt)
    double   Total = 0;  // seconds since the scene was entered
    uint64_t Index = 0;  // frames since the scene was entered
};

// Explicitly counted by whoever submits draws (spec §8.5): scenes, and
// Renderer::DrawGltf for glTF models.
struct FrameStats
{
    uint32_t DrawCalls = 0;
    uint64_t Triangles = 0;
    uint64_t Instances = 0;

    // Scene-specific counters shown in the overlay (e.g. "Agents", "Particles").
    struct Counter
    {
        const char* Name  = nullptr; // static string
        double      Value = 0;
    };
    std::array<Counter, 8> Custom{};
    uint32_t               CustomCount = 0;

    void AddCounter(const char* name, double value)
    {
        if (CustomCount < Custom.size())
            Custom[CustomCount++] = Counter{name, value};
    }
};

// Pointer input forwarded to a scene in "Interact" mode.
struct PointerEvent
{
    enum class Type
    {
        Down,
        Move,
        Up
    };
    Type  Kind = Type::Move;
    float X = 0, Y = 0;          // render-surface pixels, origin top-left
    Diligent::float3 RayOrigin;  // world-space camera ray through (X, Y)
    Diligent::float3 RayDir;     // normalized
};

enum class QualityPreset
{
    Low,
    Medium,
    High
};
