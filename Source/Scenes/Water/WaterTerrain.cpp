#include "Scenes/Water/WaterTerrain.h"

#include <algorithm>
#include <cmath>

namespace Water
{
namespace
{

constexpr float kPi = 3.14159265358979f;

float Saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }
float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float SmoothStep(float e0, float e1, float x)
{
    const float t = Saturate((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

// River centre line x = c(z), flowing towards +z, and its derivative.
float CenterX(float z) { return 1.3f * std::sin(0.5f * z) + 0.35f * std::sin(1.2f * z + 1.0f); }
float CenterDX(float z) { return 0.65f * std::cos(0.5f * z) + 0.42f * std::cos(1.2f * z + 1.0f); }
float HalfWidth(float z) { return 1.55f + 0.2f * std::sin(0.8f * z); }

// Distance to the centre line, measured perpendicular to the local tangent
// (good enough for the gentle curvature used here).
float ChannelDistance(float x, float z)
{
    const float dx = CenterDX(z);
    return std::abs(x - CenterX(z)) / std::sqrt(1.0f + dx * dx);
}

// A wide pool on the outer side of a bend, where the eddy lives.
constexpr float kPoolZ = 0.6f;
constexpr float kPoolR = 1.25f;
float PoolX() { return CenterX(kPoolZ) + 1.75f; }

struct Rock
{
    float Along;  // z
    float Offset; // x offset from the centre line
    float Radius;
    float Top;    // height of the top above the water plane
};
constexpr Rock kRocks[] = {
    {-2.6f, -0.45f, 0.30f, 0.16f},
    {-0.9f, 0.55f, 0.24f, 0.10f},
    {2.7f, 0.35f, 0.34f, 0.18f},
    {4.3f, -0.65f, 0.22f, 0.08f},
};

float RockX(const Rock& r) { return CenterX(r.Along) + r.Offset; }

} // namespace

float TerrainHeight(float x, float z)
{
    const float w = HalfWidth(z);
    const float d = ChannelDistance(x, z);

    const float bank = 0.13f + 0.05f * std::sin(x * 1.7f) * std::cos(z * 1.3f) + 0.025f * std::sin(3.1f * x + 2.0f * z);
    const float bed  = -0.55f - 0.15f * Saturate(1.0f - (d / w) * (d / w)) + 0.03f * std::sin(2.3f * x) * std::sin(1.9f * z);
    float       h    = Lerp(bank, bed, 1.0f - SmoothStep(0.45f * w, 1.1f * w, d));

    const float pr       = std::hypot(x - PoolX(), z - kPoolZ);
    const float poolMask = 1.0f - SmoothStep(0.5f * kPoolR, 1.05f * kPoolR, pr);
    const float poolBed  = -0.5f - 0.25f * Saturate(1.0f - pr / kPoolR);
    h                    = std::min(h, Lerp(h, poolBed, poolMask));

    for (const Rock& r : kRocks)
    {
        const float dx  = x - RockX(r);
        const float dz  = z - r.Along;
        const float ang = std::atan2(dz, dx);
        const float rad = r.Radius * (1.0f + 0.15f * std::sin(3.0f * ang + r.Along)); // lumpy outline
        const float q   = (dx * dx + dz * dz) / (rad * rad);
        h               = std::max(h, r.Top - 1.6f * q * std::sqrt(q));
    }
    return h;
}

void FlowVelocity(float x, float z, float& vx, float& vz)
{
    const float h = TerrainHeight(x, z);

    // Downstream along the centre line, fastest in the middle.
    const float tx  = CenterDX(z);
    const float inv = 1.0f / std::sqrt(1.0f + tx * tx);
    const float w   = HalfWidth(z);
    const float d   = ChannelDistance(x, z) / (1.05f * w);
    const float s   = 0.9f * Saturate(1.0f - d * d);
    vx              = tx * inv * s;
    vz              = inv * s;

    // Eddy in the pool: a Gaussian vortex, the channel flow fades out inside it.
    const float px       = x - PoolX();
    const float pz       = z - kPoolZ;
    const float pr2      = (px * px + pz * pz) / (kPoolR * kPoolR);
    const float poolMask = 1.0f - SmoothStep(0.5f * kPoolR, 1.05f * kPoolR, std::sqrt(px * px + pz * pz));
    const float vortex   = 1.9f * std::exp(-pr2) / kPoolR;
    vx                   = vx * (1.0f - 0.6f * poolMask) - pz * vortex;
    vz                   = vz * (1.0f - 0.6f * poolMask) + px * vortex;

    // Rocks: remove the velocity component pointing into the rock and slow down at its foot,
    // so the flow splits and wraps around it.
    for (const Rock& r : kRocks)
    {
        const float dx   = x - RockX(r);
        const float dz   = z - r.Along;
        const float dist = std::max(std::sqrt(dx * dx + dz * dz), 1e-4f);
        const float nx = dx / dist, nz = dz / dist;
        const float vn   = vx * nx + vz * nz;
        const float fall = Saturate(1.0f - (dist - r.Radius) / (1.5f * r.Radius));
        if (vn < 0.0f)
        {
            vx -= vn * nx * fall;
            vz -= vn * nz * fall;
        }
        const float slow = SmoothStep(0.7f * r.Radius, 1.3f * r.Radius, dist);
        vx *= slow;
        vz *= slow;
    }

    // Calm in the shallows, nothing on dry land.
    const float shore = Saturate(-h / 0.15f);
    vx *= shore;
    vz *= shore;

    const float len = std::sqrt(vx * vx + vz * vz);
    if (len > 1.0f)
    {
        vx /= len;
        vz /= len;
    }
}

std::vector<uint8_t> BuildFlowMap(uint32_t size)
{
    std::vector<uint8_t> data(size_t{size} * size * 4);
    auto                 toByte = [](float v01) { return static_cast<uint8_t>(std::lround(Saturate(v01) * 255.0f)); };
    for (uint32_t j = 0; j < size; ++j)
    {
        for (uint32_t i = 0; i < size; ++i)
        {
            // Texel centres span the basin; texture u -> world x, v -> world z.
            const float x = ((i + 0.5f) / size * 2.0f - 1.0f) * kHalfSize;
            const float z = ((j + 0.5f) / size * 2.0f - 1.0f) * kHalfSize;
            float       vx, vz;
            FlowVelocity(x, z, vx, vz);
            uint8_t* p = &data[(size_t{j} * size + i) * 4];
            p[0]       = toByte(vx * 0.5f + 0.5f);
            p[1]       = toByte(vz * 0.5f + 0.5f);
            p[2]       = toByte(-TerrainHeight(x, z) / kMaxDepth);
            p[3]       = 255;
        }
    }
    return data;
}

std::vector<std::vector<uint8_t>> BuildNormalMapMips(uint32_t size)
{
    // Height field = sum of sine waves with integer wave vectors, so it tiles exactly.
    struct Wave
    {
        float Kx, Ky, Amp, Phase;
    };
    std::vector<Wave> waves;
    uint32_t          rng  = 0x9E3779B9u; // fixed seed: identical texture on every run/backend
    auto              next = [&rng]() {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return (rng & 0xFFFFFF) / float(0x1000000);
    };
    while (waves.size() < 48)
    {
        const int kx = static_cast<int>(next() * 25.0f) - 12;
        const int ky = static_cast<int>(next() * 25.0f) - 12;
        const float k = std::sqrt(float(kx * kx + ky * ky));
        if (k < 2.0f || k > 12.5f)
            continue;
        waves.push_back({float(kx), float(ky), 1.0f / std::pow(k, 1.3f), next() * 2.0f * kPi});
    }

    const size_t       n = size_t{size} * size;
    std::vector<float> nx(n), ny(n), nz(n), hgt(n);
    float              hMin = 1e9f, hMax = -1e9f;
    for (uint32_t j = 0; j < size; ++j)
    {
        for (uint32_t i = 0; i < size; ++i)
        {
            const float u = float(i) / size, v = float(j) / size;
            float       hh = 0, du = 0, dv = 0;
            for (const Wave& w : waves)
            {
                const float a = 2.0f * kPi * (w.Kx * u + w.Ky * v) + w.Phase;
                hh += w.Amp * std::sin(a);
                const float c = w.Amp * 2.0f * kPi * std::cos(a);
                du += c * w.Kx;
                dv += c * w.Ky;
            }
            // Slope scale: one texture tile spans ~1 world unit; keep slopes moderate.
            constexpr float kSlope = 0.035f;
            const float     sx = -du * kSlope, sy = -dv * kSlope;
            const float     inv = 1.0f / std::sqrt(sx * sx + sy * sy + 1.0f);
            const size_t    idx = size_t{j} * size + i;
            nx[idx]             = sx * inv;
            ny[idx]             = sy * inv;
            nz[idx]             = inv;
            hgt[idx]            = hh;
            hMin                = std::min(hMin, hh);
            hMax                = std::max(hMax, hh);
        }
    }
    for (float& h : hgt)
        h = (h - hMin) / (hMax - hMin);

    std::vector<std::vector<uint8_t>> mips;
    auto toByte = [](float v01) { return static_cast<uint8_t>(std::lround(Saturate(v01) * 255.0f)); };
    for (uint32_t s = size;; s >>= 1)
    {
        std::vector<uint8_t> level(size_t{s} * s * 4);
        for (size_t i = 0; i < size_t{s} * s; ++i)
        {
            level[i * 4 + 0] = toByte(nx[i] * 0.5f + 0.5f);
            level[i * 4 + 1] = toByte(ny[i] * 0.5f + 0.5f);
            level[i * 4 + 2] = toByte(nz[i] * 0.5f + 0.5f);
            level[i * 4 + 3] = toByte(hgt[i]);
        }
        mips.push_back(std::move(level));
        if (s == 1)
            break;

        // 2x2 box filter of the float data, renormalized (averaged normals shorten).
        const uint32_t     h = s / 2;
        std::vector<float> mx(size_t{h} * h), my(mx.size()), mz(mx.size()), mh(mx.size());
        for (uint32_t j = 0; j < h; ++j)
        {
            for (uint32_t i = 0; i < h; ++i)
            {
                float ax = 0, ay = 0, az = 0, ah = 0;
                for (uint32_t q = 0; q < 4; ++q)
                {
                    const size_t src = size_t{2 * j + (q >> 1)} * s + (2 * i + (q & 1));
                    ax += nx[src];
                    ay += ny[src];
                    az += nz[src];
                    ah += hgt[src];
                }
                const float  inv = 1.0f / std::max(std::sqrt(ax * ax + ay * ay + az * az), 1e-6f);
                const size_t dst = size_t{j} * h + i;
                mx[dst] = ax * inv;
                my[dst] = ay * inv;
                mz[dst] = az * inv;
                mh[dst] = ah * 0.25f;
            }
        }
        nx.swap(mx);
        ny.swap(my);
        nz.swap(mz);
        hgt.swap(mh);
    }
    return mips;
}

} // namespace Water
