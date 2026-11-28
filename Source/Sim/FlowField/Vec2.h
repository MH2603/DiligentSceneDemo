#pragma once

// Minimal 2D vector for the CPU flow-field simulation. Standard library only
// (no Diligent types in Source/Sim). The simulation plane is world X/Z, stored
// as Vec2{x, z}: Vec2::x = world X, Vec2::y = world Z.

#include <cmath>

namespace Sim
{

struct Vec2
{
    float x = 0;
    float y = 0;

    constexpr Vec2() = default;
    constexpr Vec2(float x_, float y_) : x{x_}, y{y_} {}

    constexpr Vec2  operator+(Vec2 o) const { return {x + o.x, y + o.y}; }
    constexpr Vec2  operator-(Vec2 o) const { return {x - o.x, y - o.y}; }
    constexpr Vec2  operator-() const { return {-x, -y}; }
    constexpr Vec2  operator*(float s) const { return {x * s, y * s}; }
    constexpr Vec2  operator/(float s) const { return {x / s, y / s}; }
    constexpr Vec2& operator+=(Vec2 o) { x += o.x; y += o.y; return *this; }
    constexpr Vec2& operator-=(Vec2 o) { x -= o.x; y -= o.y; return *this; }
    constexpr Vec2& operator*=(float s) { x *= s; y *= s; return *this; }
    constexpr bool  operator==(const Vec2&) const = default;

    constexpr float LengthSq() const { return x * x + y * y; }
    float           Length() const { return std::sqrt(LengthSq()); }

    // Unit vector in the same direction; zero vector stays zero.
    Vec2 Normalized() const
    {
        const float len = Length();
        return len > 1e-12f ? Vec2{x / len, y / len} : Vec2{};
    }
};

constexpr Vec2  operator*(float s, Vec2 v) { return v * s; }
constexpr float Dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline float    Length(Vec2 v) { return v.Length(); }
inline Vec2     Normalize(Vec2 v) { return v.Normalized(); }

} // namespace Sim
